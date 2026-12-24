#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Assemble a release archive from pinned staging files and their manifest."""

from argparse import ArgumentParser
import gzip
from hashlib import file_digest, sha256
import json
import os
from pathlib import Path
import re
import stat
import subprocess
import tarfile
from tempfile import TemporaryDirectory
from zipfile import BadZipFile, ZIP_DEFLATED, ZIP_STORED, ZipFile, ZipInfo

from prepare_oa_materials import STOCK_SHA256 as OA_PATCH_088_SHA256
from release_asset_policy import AssetPolicy, DEFAULT_CATALOG
from stage_local_import import CLIENT_ASSET_ROOT, RECIPES
from verify_release import (Budget, SDL_LAUNCHER_NOTICE, SDL_LAUNCHER_NOTICE_SOURCE, checked_path,
                            dedicated_worker_paths, exclusion_hashes, hash_member, manifest_files,
                            release_tool_paths, stock_hashes, verify, verify_client_launcher_layout,
                            verify_release_tools)

PLAYER_ASSETS = "openvamparena/zzz_ova_players.pk3"
PLAYER_ASSET_INPUT = re.compile(r"openvamparena/zzz_ova_(?:[^/]+_taunts|oa_player_hq|oa_player_materials|player_reduced_lods)\.pk3")
PLAYER_MATERIALS = "openvamparena/zzz_ova_oa_player_materials.pk3"
PLAYER_MATERIALS_SHA256 = "013f0eff4d430b9d00dc9d96523a2f11b51176cef9abe3cfb66534882a235cfc"


# These exact asset revisions contain pre-correction native tags or the reversed neck gesture.
RETIRED_SERGEI_PACKS = {
    "e8d43d98b5a88c00bc667f89b02dfea64f6fd50379decbf5bfce465a0b775445",
    "33d15d4464eb7ea15c72b422046b4d2da87811a8737f76663329465b18a56708",
    "a226c18ba2ab598eb4dcd9f3c01d5d8bd0ac3b4ce1cce757920a01566fb97ece",
}


def staged_files(stage, files, generated):
    stage = stage.resolve(strict=True)
    if not stage.is_dir():
        raise ValueError("Expected a staging directory")
    stock = files.get("baseoa/pak6-patch088.pk3")
    if stock and stock["sha256"] == OA_PATCH_088_SHA256 and PLAYER_ASSETS not in files:
        if files.get(PLAYER_MATERIALS, {}).get("sha256") != PLAYER_MATERIALS_SHA256:
            raise ValueError("Generate and include the OpenArena player materials with prepare_oa_materials.py")
    budget = Budget()
    for name, entry in sorted(files.items()):
        budget.account(entry["bytes"])
        executable = entry.get("executable", False)
        if type(executable) is not bool:
            raise ValueError(f"Invalid executable flag: {name!r}")
        if entry["sha256"] in RETIRED_SERGEI_PACKS:
            raise ValueError("Rebuild the Sergei native and HQ packages with package_segmented_offensive.py --shipped-pair")
        path = generated.get(name, stage / name)
        if (name not in generated and not path.resolve(strict=True).is_relative_to(stage)) or not path.is_file():
            raise ValueError(f"Staged file lies outside its directory or is not regular: {name!r}")
        yield name, path, entry, 0o755 if executable else 0o644


def write_zip(path, members):
    with ZipFile(path, "x", compresslevel=6) as package:
        for name, source, entry, mode in members:
            member = ZipInfo(name)
            member.create_system = 3
            member.external_attr = (stat.S_IFREG | mode) << 16
            member.compress_type = ZIP_DEFLATED
            member.file_size = entry["bytes"]
            with source.open("rb") as content, package.open(member, "w") as output:
                if hash_member(content, member.file_size, output) != entry["sha256"]:
                    raise ValueError(f"Staged file SHA-256 does not match: {name!r}")


def write_tar(path, members):
    with path.open("xb") as target, gzip.GzipFile(filename="", fileobj=target, mode="wb", mtime=0,
                                                 compresslevel=9) as compressed:
        with tarfile.open(fileobj=compressed, mode="w", format=tarfile.PAX_FORMAT) as package:
            for name, source, entry, mode in members:
                member = tarfile.TarInfo(name)
                member.size = entry["bytes"]
                member.mode = mode
                with source.open("rb") as content:
                    package.addfile(member, content)
                    if content.read(1):
                        raise ValueError(f"Staged file exceeds manifest size: {name!r}")


def paired_pure_files(stage, manifest, source, files):
    client_source, client_files = manifest_files(manifest)
    if client_source != source:
        raise ValueError("The paired client and Dedicated manifests must use the same source commit")
    stage = stage.resolve(strict=True)
    matched = {}
    for name, entry in client_files.items():
        if not (re.fullmatch(r"(?:baseoa|openvamparena)/[^/]+\.pk3", name) or
                name.startswith(("LICENSES/OpenArena/", "LICENSES/OVA/", "LICENSES/Third-Party-Media/"))):
            continue
        if name.split("/")[-1].lower() == "pak00.pk3" or "map_qlstock_" in name.lower():
            raise ValueError("A private Steam package cannot enter the Dedicated staging tree")
        path = (stage / name).resolve(strict=True)
        if not path.is_relative_to(stage) or not path.is_file():
            raise ValueError(f"Invalid paired client file: {name!r}")
        if name in files and files[name]["sha256"] != entry["sha256"]:
            raise ValueError(f"Dedicated file differs from the paired client: {name!r}")
        files[name] = entry
        matched[name] = path
    if not {"baseoa/pak0.pk3", "openvamparena/pak_ova_gamecode.pk3", "LICENSES/OpenArena/COPYING"}.issubset(matched):
        raise ValueError("The paired client manifest is missing the OpenArena Pure base or its license")
    return matched


def place_windows_launcher(stage, files):
    launcher = "openvamparena-launcher.x64.exe"
    if launcher not in files:
        return {}
    stage = stage.resolve(strict=True)
    relocated = {}
    for original in sorted(files):
        if original == launcher:
            member = "OpenVampArena.exe"
        elif "/" not in original and original.casefold().endswith((".exe", ".dll")):
            member = f"bin/{original}"
        else:
            continue
        path = (stage / original).resolve(strict=True)
        if not path.is_relative_to(stage) or not path.is_file() or member in files:
            raise ValueError(f"Invalid or conflicting launcher staging file: {original!r}")
        relocated[member] = path
        files[member] = files.pop(original)
    return relocated


def consolidate_player_assets(stage, files, generated, target, policy):
    inputs = sorted((name for name in files if PLAYER_ASSET_INPUT.fullmatch(name)), reverse=True)
    if not inputs:
        return
    if PLAYER_ASSETS in files:
        raise ValueError(f"Conflicting staged {PLAYER_ASSETS}")
    if files.get("baseoa/pak6-patch088.pk3", {}).get("sha256") == OA_PATCH_088_SHA256 and (
            files.get(PLAYER_MATERIALS, {}).get("sha256") != PLAYER_MATERIALS_SHA256):
        raise ValueError("The player bundle needs the pinned OpenArena player materials")
    remaining = sorted(name for name in files if name.startswith("openvamparena/") and name.endswith(".pk3")
                       and name not in inputs)
    if remaining and max(remaining) > min(*inputs, PLAYER_ASSETS):
        raise ValueError("Player packs must load above all remaining OVA packages")
    seen = {}
    with ZipFile(target, "x") as output:
        for name in inputs:
            approved = files[name]
            path = (generated[name] if name in generated else stage / name).resolve(strict=True)
            if name not in generated and not path.is_relative_to(stage.resolve()):
                raise ValueError(f"Invalid player pack staging path: {name}")
            with path.open("rb") as content:
                digest = file_digest(content, "sha256").hexdigest()
                if digest != approved["sha256"] or digest in RETIRED_SERGEI_PACKS or approved.get("shared_stock"):
                    raise ValueError(f"Unexpected player pack: {name}")
                policy.file(name, digest)
                content.seek(0)
                with ZipFile(content) as original:
                    for member in original.infolist():
                        if member.is_dir():
                            continue
                        child = ZipInfo(checked_path(member.filename, seen))
                        child.compress_type = ZIP_STORED
                        child.create_system = 3
                        child.external_attr = (stat.S_IFREG | 0o644) << 16
                        child.file_size = member.file_size
                        with original.open(member) as data, output.open(child, "w") as dest:
                            hash_member(data, member.file_size, dest)
    if not seen:
        raise ValueError("The consolidated player pack is empty")
    with target.open("rb") as content:
        digest = file_digest(content, "sha256").hexdigest()
    policy.file(PLAYER_ASSETS, digest)
    for name in inputs:
        files.pop(name)
        generated.pop(name, None)
    generated[PLAYER_ASSETS] = target
    files[PLAYER_ASSETS] = dict(bytes=target.stat().st_size, sha256=digest,
                                provenance="Unchanged resources from " + ", ".join(inputs))


def place_client_asset_tools(stage, files):
    if "tools/ova/prepare_local_assets.py" not in files:
        return {}
    stage = stage.resolve(strict=True)
    relocated = {}
    for name in RECIPES:
        original = "tools/ova/" + name
        member = CLIENT_ASSET_ROOT + name
        path = (stage / original).resolve(strict=True)
        if not path.is_relative_to(stage) or not path.is_file() or member in files:
            raise ValueError(f"Invalid or conflicting local asset tool: {original}")
        relocated[member] = path
        files[member] = files.pop(original)
    return relocated


def assemble(stage, manifest, output, excluded, *, stock_excluded=frozenset(), asset_policy=None,
             source_checkout=None, resolved_manifest=None, paired_client=None):
    if output.exists() or output.is_symlink():
        raise FileExistsError(f"Archive already exists: {output}")
    name = output.name.lower()
    if name.endswith(".zip"):
        writer = write_zip
    elif name.endswith((".tar.gz", ".tgz")):
        writer = write_tar
    else:
        raise ValueError("Expected a .zip or .tar.gz output")
    source, files = manifest_files(manifest)
    relocated = place_windows_launcher(stage, files) if writer is write_zip else {}
    dedicated = bool(re.search(r"(?:^|[ -])dedicated(?=[ .-]|$)", name))
    if not dedicated:
        relocated.update(place_client_asset_tools(stage, files))
        files.pop("Start-Random-Map-Server.cmd", None)
        files.pop("tools/ova/mapgen/Start-Random-Map-Server.cmd", None)
        files.pop("tools/ova/inspect_replay.py", None)
    sdl_notice = None
    if "OpenVampArena.exe" in files:
        if source_checkout is None:
            sdl_notice = Path(__file__).with_name("launcher-sdl2-license.txt").read_bytes()
        else:
            sdl_notice = subprocess.check_output(["git", "-C", str(source_checkout), "show",
                                                  f"{source}:{SDL_LAUNCHER_NOTICE_SOURCE}"])
        digest = sha256(sdl_notice).hexdigest()
        if SDL_LAUNCHER_NOTICE in files and files[SDL_LAUNCHER_NOTICE]["sha256"] != digest:
            raise ValueError("Staged SDL license does not match the release source")
        files[SDL_LAUNCHER_NOTICE] = dict(bytes=len(sdl_notice), sha256=digest,
                                          provenance=f"{source}:{SDL_LAUNCHER_NOTICE_SOURCE}")
    verify_client_launcher_layout(files)
    if source_checkout is not None:
        verify_release_tools(source_checkout, source, files)
    elif "bin/openvamparena-launcher.x64" in files:
        raise ValueError("Linux client assembly requires --source-checkout to pin play.sh")
    def source_tool(template):
        if source_checkout is None:
            return Path(__file__).with_name(template).read_bytes()
        return subprocess.check_output(["git", "-C", str(source_checkout), "show", f"{source}:tools/ova/{template}"])

    if dedicated:
        for member, template in (("openvamparena/default.cfg", "dedicated_default.cfg"),
                                 ("README-Dedicated.txt", "dedicated_readme.txt")):
            entry = files.get(member)
            expected = sha256(source_tool(template)).hexdigest()
            if not entry or entry["sha256"] != expected:
                raise ValueError(f"Dedicated release requires the checked-in {template} at {member}")
        geoip = "openvamparena/geoip/"
        for filename in ("ova_ipv4.bin", "ATTRIBUTION.txt", "SOURCE.json"):
            if geoip + filename not in files:
                raise ValueError(f"Dedicated join-country resource missing: {geoip}{filename}")
        if source_checkout is None:
            raise ValueError("Dedicated assembly needs --source-checkout to pin the installer and launcher")
        engine = "openvamparena.ded.x64.exe" if writer is write_zip else "openvamparena.ded.x64"
        if not {"BUILD-INFO.json", "COPYING.txt", engine}.issubset(files):
            raise ValueError("Dedicated release needs its build identity, license and platform executable")
        if json.loads((stage / "BUILD-INFO.json").read_bytes())["sourceCommit"] != source:
            raise ValueError("Dedicated build metadata does not match the package source commit")
    if dedicated:
        if paired_client is None:
            raise ValueError("Dedicated assembly needs the staged client and manifest from the same release")
        paired = paired_pure_files(*paired_client, source, files)
    else:
        if paired_client is not None:
            raise ValueError("The paired client is used only for Dedicated assembly")
        paired = {}
    if asset_policy is None:
        if not stock_excluded:
            raise ValueError("Release assembly needs the local Steam stock fingerprints")
        asset_policy = AssetPolicy.from_file()
    with TemporaryDirectory(prefix=".ova-archive-", dir=output.parent) as working:
        working = Path(working)
        pending = working / output.name
        generated = dict(paired, **relocated)
        if PLAYER_ASSETS in asset_policy.assets:
            consolidate_player_assets(stage, files, generated, working / Path(PLAYER_ASSETS).name, asset_policy)
        if sdl_notice is not None:
            notice = working / SDL_LAUNCHER_NOTICE
            notice.parent.mkdir(parents=True)
            notice.write_bytes(sdl_notice)
            generated[SDL_LAUNCHER_NOTICE] = notice
        if dedicated:
            platform = "windows" if writer is write_zip else "linux"
            launcher = "run-server.cmd" if platform == "windows" else "run-server.sh"
            launcher_source = f"run_{platform}_dedicated." + ("cmd" if platform == "windows" else "sh")

            def add_file(member, content, provenance, executable=False):
                digest = sha256(content).hexdigest()
                if member in files and files[member]["sha256"] != digest:
                    raise ValueError(f"Staged {member} does not match the Dedicated release commit")
                generated[member] = working / member
                generated[member].parent.mkdir(parents=True, exist_ok=True)
                generated[member].write_bytes(content)
                files[member] = dict(bytes=len(content), sha256=digest,
                                     provenance=provenance, executable=executable)

            for module in ("server", "match", "stats", "balance", "ranking", "race",
                           "presentation", "highlights", "votes", "admin", "persistence"):
                template = f"server/modules/{module}.cfg"
                add_file(f"openvamparena/modules/{module}.cfg", source_tool(template), f"{source}:tools/ova/{template}")
            for view in ("round", "summary", "match", "rank", "board", "final", "accuracy",
                         "race", "records", "balance", "message", "potm", "series", "arena", "live", "chat"):
                template = f"server/layouts/{view}.layout"
                add_file(f"openvamparena/layouts/{view}.layout", source_tool(template), f"{source}:tools/ova/{template}")
            add_file("LAYOUTS.md", source_tool("server/LAYOUTS.md"), f"{source}:tools/ova/server/LAYOUTS.md")
            for category in ("race", "vamp-classic"):
                template = f"server/{category}/votemaps.cfg"
                add_file(f"openvamparena/{category}/votemaps.cfg", source_tool(template), f"{source}:tools/ova/{template}")
            add_file(launcher, source_tool(launcher_source), f"{source}:tools/ova/{launcher_source}", True)
            add_file("install-server.py", source_tool("install_dedicated.py"), f"{source}:tools/ova/install_dedicated.py")
            for template in ("prepare_dedicated_assets.py", "prepare_local_maps.py", "local_map_layout.json"):
                member = "tools/ova/" + template
                add_file(member, source_tool(template), f"{source}:{member}")
            for member in dedicated_worker_paths(release_tool_paths(source_checkout, source)):
                template = member.removeprefix("tools/ova/")
                add_file(member, source_tool(template), f"{source}:{member}")
            if platform == "linux":
                for template in ("configure_linux_fleet.py", "LINUX-FLEET.md"):
                    member = "tools/ova/" + template
                    add_file(member, source_tool(template), f"{source}:{member}")
            install = json.dumps(dict(schema=1, source=source, platform=platform, files=files), sort_keys=True)
            add_file("INSTALL-MANIFEST.json", (install + "\n").encode(), f"Dedicated package from {source}")
            manifest = working / "manifest.json"
            manifest.write_text(json.dumps(dict(schema=1, source=source, files=files)), encoding="utf-8")
        elif relocated or PLAYER_ASSETS in generated:
            manifest = working / "manifest.json"
            manifest.write_text(json.dumps(dict(schema=1, source=source, files=files)), encoding="utf-8")
        writer(pending, staged_files(stage, files, generated))
        with pending.open("rb") as archive:
            digest = file_digest(archive, "sha256").hexdigest()
        receipt = verify(pending, manifest, digest, excluded, stock_excluded=stock_excluded,
                         asset_policy=asset_policy, software_release=True)
        os.link(pending, output)
        if resolved_manifest is not None:
            with resolved_manifest.open("xb") as stream:
                stream.write(manifest.read_bytes())
    return receipt


def main():
    parser = ArgumentParser(description=__doc__)
    for name in ("stage", "manifest", "archive"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--excluded-sha256", required=True, type=Path)
    parser.add_argument("--ql-stock-sha256", type=Path, required=True)
    parser.add_argument("--asset-catalog", type=Path, default=DEFAULT_CATALOG)
    parser.add_argument("--source-checkout", type=Path, help="Check packaged tools against the manifest's Git commit")
    parser.add_argument("--resolved-manifest", type=Path, help="Write the final verification manifest, including generated installer files")
    parser.add_argument("--paired-client", nargs=2, type=Path, metavar=("STAGE", "MANIFEST"),
                        help="For Dedicated, include the matching client's free Pure packages and media notices")
    args = parser.parse_args()
    try:
        excluded = exclusion_hashes(args.excluded_sha256)
        stock = stock_hashes(args.ql_stock_sha256)
        receipt = assemble(args.stage, args.manifest, args.archive, excluded, stock_excluded=stock,
                           asset_policy=AssetPolicy.from_file(args.asset_catalog), source_checkout=args.source_checkout,
                           resolved_manifest=args.resolved_manifest, paired_client=args.paired_client)
        print(json.dumps({"file":receipt["file"],"sha256":receipt["sha256"],
                          "source":receipt["source"],"members":len(receipt["files"])}, sort_keys=True))
    except (BadZipFile, EOFError, OSError, ValueError, RuntimeError, tarfile.TarError) as exc:
        parser.exit(1, f"Archive assembly failed: {exc}\n")


if __name__ == "__main__":
    main()
