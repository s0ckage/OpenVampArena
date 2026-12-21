#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify a returned OVA release archive against its approved content manifest."""

import argparse
from contextlib import contextmanager
import gzip
from hashlib import file_digest, sha256
import json
from pathlib import Path, PurePosixPath
import re
import stat
import subprocess
import tarfile
from tempfile import SpooledTemporaryFile
from zipfile import BadZipFile, ZipFile, ZIP_DEFLATED, ZIP_STORED

from release_asset_policy import AssetPolicy, DEFAULT_CATALOG, GAMECODE_PACKAGE
from stage_local_import import CLIENT_ASSET_ROOT, RECIPES

SHA256 = re.compile(r"[0-9a-f]{64}")
PORTABLE_COMPONENT = re.compile(r'[^\x00-\x1f\x7f\\:*?"<>|]+')
WINDOWS_DEVICE = re.compile(r"(?i)(?:con|prn|aux|nul|com[1-9¹²³]|lpt[1-9¹²³])(?:\.|$)")
PRIVATE_BINDINGS = (b"ova-hq-v1:", b"ova-taunt-v1:", b"ova-ql-lod-v1:")
ARCHIVE_MAGIC = (b"PK\x03\x04", b"PK\x05\x06", b"\x1f\x8b\x08", b"7z\xbc\xaf\x27\x1c", b"Rar!\x1a\x07")
PK3_SUFFIXES = (".pk3", ".zip")
OTHER_ARCHIVE_SUFFIXES = (".gz", ".tgz", ".tar", ".7z", ".rar", ".xz", ".bz2", ".zst")
CHUNK = 1024 * 1024
MAX_MEMBERS = 65536
MAX_MEMBER_BYTES = 2 * 1024**3
MAX_UNPACKED_BYTES = 16 * 1024**3
EMPTY_SHA256 = sha256(b"").hexdigest()


def checked_path(path, seen, *, directory=False):
    name = path.removesuffix("/") if directory else path
    parts = name.split("/")
    if any(not PORTABLE_COMPONENT.fullmatch(p) or p in (".", "..") or p.endswith((".", " "))
           or WINDOWS_DEVICE.match(p) for p in parts):
        raise ValueError(f"Invalid archive path: {path!r}")
    key = name.casefold()
    if key in seen:
        raise ValueError(f"Duplicate archive path: {path!r}")
    seen[key] = directory

    lower = key.split("/")
    if ("baseq3" in lower or "pak00.pk3" in lower
            or any(part.startswith("map_qlstock_") for part in lower)
            or ("ova", "ql") in zip(lower, lower[1:])):
        raise ValueError(f"Private Steam path: {path!r}")
    return name


def check_tree(paths):
    for name in paths:
        parts = name.split("/")
        for i in range(1, len(parts)):
            if paths.get("/".join(parts[:i])) is False:
                raise ValueError(f"File conflicts with a directory: {name!r}")


def unique_fields(pairs):
    fields = {}
    for key, value in pairs:
        if key in fields:
            raise ValueError(f"Duplicate JSON field: {key!r}")
        fields[key] = value
    return fields


def manifest_files(path, *, direct_pk3=False):
    with path.open(encoding="utf-8-sig") as stream:
        data = json.load(stream, object_pairs_hook=unique_fields)
    if not isinstance(data, dict) or data.get("schema") != 1 or not isinstance(data.get("files"), dict):
        raise ValueError("Expected a schema-1 package manifest with a files object")
    source = data.get("source")
    if not isinstance(source, str) or not re.fullmatch(r"[0-9a-f]{40}", source):
        raise ValueError("Manifest must identify the full Git source commit")
    files = data["files"]
    if not files or len(files) > MAX_MEMBERS:
        raise ValueError("Invalid manifest member count")
    seen = {}
    for name, entry in files.items():
        checked_path(name, seen)
        if name.lower().rsplit("/", 1)[-1] in {
            "q3config.cfg", "ova_client.cfg", "ova_fresh_defaults.cfg", "ova_input_defaults.cfg"
        }:
            raise ValueError(f"Local player configuration in package manifest: {name!r}")
        if not isinstance(entry, dict):
            raise ValueError(f"Invalid manifest record: {name!r}")
        size, digest, provenance = entry.get("bytes"), entry.get("sha256"), entry.get("provenance")
        if (type(size) is not int or not 0 <= size <= MAX_MEMBER_BYTES or
                not isinstance(digest, str) or not SHA256.fullmatch(digest) or
                not isinstance(provenance, str) or not provenance.strip()):
            raise ValueError(f"Invalid size, SHA-256 or provenance: {name!r}")
        if "shared_stock_member" in entry and (
                not direct_pk3 or entry["shared_stock_member"] is not True):
            raise ValueError(f"Invalid direct shared stock approval: {name!r}")
        if "shared_stock" in entry:
            shared = entry["shared_stock"]
            if Path(name).suffix.lower() not in PK3_SUFFIXES or not isinstance(shared, dict):
                raise ValueError(f"Invalid shared stock record: {name!r}")
            shared_paths = {}
            for member, approval in shared.items():
                checked_path(member, shared_paths)
                if (not isinstance(approval, dict) or
                        not isinstance(approval.get("sha256"), str) or
                        not SHA256.fullmatch(approval["sha256"]) or
                        not isinstance(approval.get("provenance"), str) or
                        not approval["provenance"].strip()):
                    raise ValueError(f"Invalid shared stock approval: {name!r}!/{member}")
            check_tree(shared_paths)
    check_tree(seen)
    return source, files


def hash_member(stream, size, output=None, *, prefix=None):
    digest = sha256()
    remaining = size
    first = True
    while remaining:
        block = stream.read(min(CHUNK, remaining))
        if not block:
            raise ValueError("Truncated archive member")
        if first and output is None and block.startswith(ARCHIVE_MAGIC):
            raise ValueError("Archive payload has no supported archive filename")
        if first and prefix is not None:
            prefix.extend(block[:32])
        first = False
        remaining -= len(block)
        digest.update(block)
        if output is not None:
            output.write(block)
    if stream.read(1):
        raise ValueError("Archive member exceeds its declared size")
    return digest.hexdigest()


class Budget:
    def __init__(self):
        self.bytes = 0
        self.members = 0

    def account(self, size):
        self.members += 1
        self.bytes += size
        if (not 0 <= size <= MAX_MEMBER_BYTES or self.bytes > MAX_UNPACKED_BYTES
                or self.members > MAX_MEMBERS):
            raise ValueError("Release archive exceeds inspection bounds")


def zip_members(package, seen, budget):
    for entry in package.infolist():
        if entry.orig_filename != entry.filename:
            raise ValueError(f"ZIP filename contains a null byte: {entry.orig_filename!r}")
        path = checked_path(entry.filename, seen, directory=entry.is_dir())
        mode = stat.S_IFMT(entry.external_attr >> 16) if entry.create_system == 3 else 0
        if mode not in (0, stat.S_IFDIR if entry.is_dir() else stat.S_IFREG):
            raise ValueError(f"ZIP member is not an ordinary file or directory: {path!r}")
        if (entry.flag_bits & 1 or entry.compress_type not in (ZIP_STORED, ZIP_DEFLATED)
                or entry.is_dir() and entry.file_size != 0):
            raise ValueError(f"Unsupported ZIP member: {path!r}")
        if entry.comment.lower().startswith(PRIVATE_BINDINGS):
            raise ValueError(f"Private Steam cache binding: {path!r}")
        budget.account(entry.file_size)
        if not entry.is_dir():
            yield path, entry.file_size, package.open(entry)


def tar_members(package, seen, budget, executable_files):
    for entry in package:
        path = checked_path(entry.name, seen, directory=entry.isdir())
        if not (entry.type in (tarfile.REGTYPE, tarfile.AREGTYPE) or entry.isdir() and entry.size == 0):
            raise ValueError(f"Unsupported tar member: {path!r}")
        budget.account(entry.size)
        if not entry.isdir():
            if path in executable_files and not entry.mode & stat.S_IXUSR:
                raise ValueError(f"Linux client startup file is not executable: {path!r}")
            yield path, entry.size, package.extractfile(entry)


@contextmanager
def open_package(stream, name, seen, budget, *, executable_files=()):
    lower = name.lower()
    if lower.endswith((".zip", ".pk3")):
        with ZipFile(stream) as package:
            yield zip_members(package, seen, budget)
    elif lower.endswith((".tar.gz", ".tgz")):
        with gzip.GzipFile(fileobj=stream, mode="rb") as decoded:
            with tarfile.open(fileobj=decoded, mode="r:") as package:
                yield tar_members(package, seen, budget, executable_files)
                # tarfile stops at the first zero block. Read through gzip EOF
                # for its CRC and reject a second tar or other trailing data.
                decoded.seek(package.offset)
                padding = 0
                while block := decoded.read(CHUNK):
                    padding += len(block)
                    if block.strip(b"\0") or padding > CHUNK:
                        raise ValueError("Unexpected data after tar members")
                if padding < 1024 or padding % 512:
                    raise ValueError("Missing tar end markers")
    else:
        raise ValueError("Expected a ZIP, PK3 or gzip-compressed tar archive")


def verify_contents(package, name, expected, excluded, stock_excluded, asset_policy=None):
    budget = Budget()
    seen, receipts = {}, {}
    executable_files = ("play.sh", "bin/openvamparena.x64", "bin/openvamparena-launcher.x64") \
        if "bin/openvamparena-launcher.x64" in expected else ()
    with open_package(package, name, seen, budget, executable_files=executable_files) as members:
        for path, size, member in members:
            with member:
                approved = expected.get(path)
                if approved is None or approved["bytes"] != size:
                    raise ValueError(f"Unapproved member or size: {path!r}")
                suffix = Path(path).suffix.lower()
                if suffix in OTHER_ARCHIVE_SUFFIXES:
                    raise ValueError(f"Unsupported nested archive: {path!r}")
                origin = None
                if suffix in PK3_SUFFIXES:
                    with SpooledTemporaryFile(max_size=8 * CHUNK) as nested:
                        digest = hash_member(member, size, nested)
                        if digest != approved["sha256"] or digest in excluded or digest in stock_excluded:
                            raise ValueError(f"Unapproved content: {path!r}")
                        if asset_policy is not None and path != GAMECODE_PACKAGE:
                            origin = asset_policy.file(path, digest)
                        if asset_policy is not None:
                            asset_policy.shared_stock(path, approved.get("shared_stock", {}))
                        nested.seek(0)
                        children = verify_pk3(nested, path, budget, excluded, stock_excluded=stock_excluded,
                                              shared_stock=approved.get("shared_stock"))
                else:
                    prefix = bytearray() if asset_policy is not None else None
                    digest = hash_member(member, size, prefix=prefix)
                    if asset_policy is not None:
                        origin = asset_policy.file(path, digest, prefix)
                    children = None
                shared = approved.get("shared_stock_member", False)
                if digest != approved["sha256"] or digest in excluded or (digest in stock_excluded and not shared):
                    raise ValueError(f"Unapproved content: {path!r}")
                receipts[path] = {"bytes": size, "sha256": digest, "provenance": approved["provenance"]}
                if shared:
                    if digest not in stock_excluded or children is not None:
                        raise ValueError(f"Direct shared stock approval does not match: {path!r}")
                    receipts[path]["shared_stock_provenance"] = approved["provenance"]
                if children is not None:
                    receipts[path]["members"] = children
                    if asset_policy is not None and path == GAMECODE_PACKAGE:
                        asset_policy.generated_gamecode({child["path"]: child for child in children})
                if origin is not None:
                    receipts[path]["asset_origin"] = origin
    check_tree(seen)
    if missing := expected.keys() - receipts.keys():
        raise ValueError(f"Missing approved files: {', '.join(sorted(missing))}")
    return receipts


def verify_pk3(stream, package, budget, excluded, *, stock_excluded=frozenset(), shared_stock=None):
    seen, entries = {}, []
    pending = dict(shared_stock or {})
    with ZipFile(stream) as archive:
        for path, size, member in zip_members(archive, seen, budget):
            with member:
                if Path(path).suffix.lower() in PK3_SUFFIXES + OTHER_ARCHIVE_SUFFIXES:
                    raise ValueError(f"Unexpected archive inside {package!r}: {path!r}")
                digest = hash_member(member, size)
                approval = pending.pop(path, None)
                if digest in excluded or (digest in stock_excluded and approval is None):
                    raise ValueError(f"Excluded asset in {package!r}: {path!r}")
                entry = {"path": path, "bytes": size, "sha256": digest}
                if approval is not None:
                    if digest != approval["sha256"] or digest not in stock_excluded:
                        raise ValueError(f"Shared stock approval does not match {package!r}: {path!r}")
                    entry["shared_stock_provenance"] = approval["provenance"]
                entries.append(entry)
    check_tree(seen)
    if pending:
        raise ValueError(f"Unused shared stock approval in {package!r}: {next(iter(pending))!r}")
    return sorted(entries, key=lambda row: row["path"])


def verify_software_maps(files):
    client_paths = {"openvamparena.x64.exe", "bin/openvamparena.x64.exe",
                    "openvamparena.x64", "bin/openvamparena.x64"}
    has_client = not client_paths.isdisjoint(files)
    dedicated_paths = {"openvamparena.ded.x64.exe", "openvamparena.ded.x64", "bin/openvamparena.ded.x64"}
    has_dedicated_installer = "INSTALL-MANIFEST.json" in files and not dedicated_paths.isdisjoint(files)
    openarena_stock_sha = "4c97751a7b82e268175a7404306e8f6ecbdebdad95d6635455331efe098b2c97"
    for path, record in files.items():
        lower = PurePosixPath(path.casefold())
        if lower.suffix == ".bsp" or (lower.suffix == ".pk3" and lower.name.startswith("map_")):
            raise ValueError(f"Additional map content in the software archive: {path!r}")
        for member in record.get("members", ()):
            child = member["path"].casefold()
            if not child.endswith(".bsp"):
                continue
            if path == GAMECODE_PACKAGE and member["path"] == "maps/ova_hud_preview.bsp" and member.get("asset_origin"):
                continue
            if path == "baseoa/pak_ova_stock_courses.pk3" and record.get("asset_origin"):
                if has_client or (has_dedicated_installer and record["sha256"] == openarena_stock_sha):
                    continue
            raise ValueError(f"Additional map content in the software archive: {path!r}!/{child}")


MAPGEN_RUNTIME_PREFIXES = ("tools/ova/mapgen/src/", "tools/ova/mapgen/config/")
DEDICATED_WORKER_TOOLS = (
    "tools/ova/mapgen/LICENSE.txt",
    "tools/ova/mapgen/RANDOM-MAPS.md",
    "tools/ova/mapgen/src/server_worker.py",
    "tools/ova/replay_transfer.py",
)


def release_tool_paths(checkout, source):
    git = ["git", "-C", str(checkout)]
    try:
        return subprocess.check_output(
            [*git, "ls-tree", "--full-tree", "-r", "-z", "--name-only", f"{source}^{{commit}}", "--", "tools/ova"],
            stderr=subprocess.PIPE,
        ).decode("utf-8").split("\0")
    except subprocess.CalledProcessError as error:
        raise ValueError(f"Could not read release tools from Git commit {source}") from error


def dedicated_worker_paths(paths):
    return sorted(set(DEDICATED_WORKER_TOOLS) |
                  {path for path in paths if path.startswith(MAPGEN_RUNTIME_PREFIXES)})


LAUNCHER_ASSETS = ("logo.bmp", "small.bmp", "text.bmp", "NotoSans-OFL.txt")
SDL_LAUNCHER_NOTICE = "LICENSES/SDL2/SDL.txt"
SDL_LAUNCHER_NOTICE_SOURCE = "tools/ova/launcher-sdl2-license.txt"
PROFILE_MIGRATION = "tools/ova/copy_legacy_profile.py"
PROFILE_MIGRATION_SOURCE = "tools/ova/launcher/copy_legacy_profile.py"


def verify_client_launcher_layout(files, *, launcher_source=False):
    assets = {"launcher-assets/" + name for name in LAUNCHER_ASSETS}
    if ("OpenVampArena.exe" in files or "bin/openvamparena.x64.exe" in files
            or (launcher_source and "openvamparena.x64.exe" in files)):
        required = {"OpenVampArena.exe", "bin/openvamparena.x64.exe", "bin/SDL264.dll"}
        root_binaries = {name for name in files if "/" not in name and name.casefold().endswith((".exe", ".dll"))}
        if not required.issubset(files) or root_binaries != {"OpenVampArena.exe"}:
            raise ValueError("Windows client needs its single root launcher and the engine and libraries in bin/")
        if not assets.issubset(files):
            raise ValueError("Windows client needs its launcher artwork beside the launcher")
        if SDL_LAUNCHER_NOTICE not in files:
            raise ValueError("Windows client needs the bundled SDL library license")
    if ("bin/openvamparena-launcher.x64" in files
            or (launcher_source and "bin/openvamparena.x64" in files)):
        for name in ("play.sh", "bin/openvamparena.x64", "bin/openvamparena-launcher.x64"):
            if files.get(name, {}).get("executable") is not True:
                raise ValueError(f"Linux client requires an executable {name}")
        if not {"bin/" + asset for asset in assets}.issubset(files):
            raise ValueError("Linux client needs its launcher artwork beside the launcher")


def verify_release_tools(checkout, source, files):
    """Verify packaged release tools and require a complete map generator."""
    git = ["git", "-C", str(checkout)]
    try:
        paths = release_tool_paths(checkout, source)
        verify_client_launcher_layout(files, launcher_source="tools/ova/launcher/build_linux.sh" in paths)
        launcher_paths = {}
        if "OpenVampArena.exe" in files:
            launcher_paths[SDL_LAUNCHER_NOTICE] = SDL_LAUNCHER_NOTICE_SOURCE
            launcher_paths.update({f"launcher-assets/{name}": f"tools/ova/launcher/assets/{name}"
                                   for name in LAUNCHER_ASSETS})
        if "bin/openvamparena-launcher.x64" in files:
            launcher_paths["play.sh"] = "tools/ova/run_linux_client.sh"
            launcher_paths.update({f"bin/launcher-assets/{name}": f"tools/ova/launcher/assets/{name}"
                                   for name in LAUNCHER_ASSETS})
        if PROFILE_MIGRATION_SOURCE in paths and launcher_paths:
            launcher_paths[PROFILE_MIGRATION] = PROFILE_MIGRATION_SOURCE
        if any(member.startswith(CLIENT_ASSET_ROOT) for member in files):
            expected_tools = {CLIENT_ASSET_ROOT + recipe: "tools/ova/" + recipe for recipe in RECIPES}
            installed_tools = {member for member in files if member.startswith(CLIENT_ASSET_ROOT)}
            if installed_tools != expected_tools.keys() or expected_tools.values() & files.keys():
                raise ValueError("Client local asset tools must use a single complete runtime directory")
            launcher_paths.update(expected_tools)
        for member, path in launcher_paths.items():
            data = subprocess.check_output([*git, "show", f"{source}:{path}"], stderr=subprocess.PIPE)
            digests = {sha256(data).hexdigest()}
            if member.endswith("/NotoSans-OFL.txt"):
                digests.add(sha256(data.replace(b"\n", b"\r\n")).hexdigest())
            if files.get(member, {}).get("sha256") not in digests:
                raise ValueError(f"{member} differs from {source[:8]}: {path}")
        manifest_paths = {path.casefold(): path for path in files}
        if "INSTALL-MANIFEST.json" in files:
            missing = sorted(set(dedicated_worker_paths(paths)) - files.keys())
            if missing:
                raise ValueError("Incomplete Dedicated workers: " + ", ".join(missing))
        elif any(path.startswith(MAPGEN_RUNTIME_PREFIXES) for path in manifest_paths):
            missing = sorted(path for path in paths if path.startswith(MAPGEN_RUNTIME_PREFIXES) and path not in files)
            if missing:
                raise ValueError("Incomplete packaged map generator: " + ", ".join(missing))
        for path in paths:
            member = manifest_paths.get(path.casefold())
            if member is None:
                continue
            data = subprocess.check_output([*git, "show", f"{source}:{path}"], stderr=subprocess.PIPE)
            if member != path or sha256(data).hexdigest() != files[member]["sha256"]:
                raise ValueError(f"Release tool differs from {source[:8]}: {member!r}")
    except subprocess.CalledProcessError as error:
        raise ValueError(f"Could not read release tools from Git commit {source}") from error


def verify(path, manifest, expected_sha256, excluded, *, stock_excluded=frozenset(),
           asset_policy=None, release_path=None, software_release=False, source_checkout=None):
    if not SHA256.fullmatch(expected_sha256):
        raise ValueError("Expected a lowercase SHA-256 for the downloaded archive")
    direct = path.suffix.lower() == ".pk3"
    if direct and software_release:
        raise ValueError("Software release verification expects a ZIP or TAR archive")
    if release_path and (not direct or checked_path(release_path, {}) != release_path):
        raise ValueError("A release path is only supported for a standalone PK3")
    if direct and asset_policy is not None and not release_path:
        raise ValueError("Supply the published game-directory path for a standalone PK3")
    source, files = manifest_files(manifest, direct_pk3=direct)
    if software_release:
        verify_client_launcher_layout(files)
    if source_checkout is not None and not direct:
        verify_release_tools(source_checkout, source, files)
    if direct and asset_policy is not None:
        asset_policy.shared_stock(release_path,
                                 {name: item for name, item in files.items() if item.get("shared_stock_member")})
    with path.open("rb") as archive:
        if file_digest(archive, "sha256").hexdigest() != expected_sha256:
            raise ValueError("Downloaded archive SHA-256 does not match")
        archive.seek(0)
        result = verify_contents(archive, path.name, files, excluded, stock_excluded,
                                 None if direct else asset_policy)
    if software_release:
        verify_software_maps(result)
    receipt = {"schema": 1, "file": path.name, "sha256": expected_sha256,
               "source": source, "files": result}
    if direct and asset_policy is not None:
        if release_path == GAMECODE_PACKAGE:
            asset_policy.generated_gamecode(result)
        else:
            receipt["asset_origin"] = asset_policy.check(asset_policy.assets, release_path, expected_sha256)
    return receipt


def exclusion_hashes(path):
    digests = set(path.read_text(encoding="ascii").split())
    if not digests or any(not SHA256.fullmatch(digest) for digest in digests):
        raise ValueError(f"Expected nonempty exclusion hashes in {path.name!r}")
    return digests


def stock_hashes(path):
    # A zero-byte marker contains no stock content to exclude.
    return exclusion_hashes(path) - {EMPTY_SHA256}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("sha256", help="SHA-256 from the original release artifact")
    parser.add_argument("--excluded-sha256", type=Path, required=True,
                        help="Private, nonempty list of excluded asset SHA-256 values")
    parser.add_argument("--ql-stock-sha256", type=Path, required=True,
                        help="Separate stock hashes when the manifest approves a shared free asset")
    parser.add_argument("--asset-catalog", type=Path, default=DEFAULT_CATALOG)
    parser.add_argument("--release-path", help="Published game-directory path for a standalone PK3")
    parser.add_argument("--software-release", action="store_true",
                        help="Require the software archive to contain only the built-in race maps")
    parser.add_argument("--source-checkout", type=Path, help="Check packaged tools against the manifest's Git commit")
    parser.add_argument("--report", type=Path, required=True, help="New JSON receipt")
    args = parser.parse_args()
    try:
        excluded = exclusion_hashes(args.excluded_sha256)
        stock_excluded = stock_hashes(args.ql_stock_sha256)
        receipt = verify(args.archive, args.manifest, args.sha256, excluded, stock_excluded=stock_excluded,
                         asset_policy=AssetPolicy.from_file(args.asset_catalog), release_path=args.release_path,
                         software_release=args.software_release, source_checkout=args.source_checkout)
        with args.report.open("x", encoding="utf-8") as report:
            json.dump(receipt, report, indent=2, sort_keys=True)
            report.write("\n")
    except (BadZipFile, EOFError, OSError, ValueError, RuntimeError, tarfile.TarError) as exc:
        parser.exit(1, f"Release verification failed: {exc}\n")


if __name__ == "__main__":
    main()
