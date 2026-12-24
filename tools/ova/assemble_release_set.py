#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Assemble five local release archives from approved paired staging manifests."""

import argparse
from hashlib import file_digest, sha256
import json
from pathlib import Path
import os
import re
import subprocess
import sys
import tarfile
from tempfile import TemporaryDirectory
from zipfile import BadZipFile, ZipFile

from assemble_release import assemble
from build_openal_soft_windows import SOURCE_SHA256 as OPENAL_SOURCE_SHA256
from pack_corresponding_source import package, source_prefix
from release_asset_policy import AssetPolicy, DEFAULT_CATALOG, GAMECODE_MODULES, GAMECODE_PACKAGE
from verify_release import exclusion_hashes, manifest_files, stock_hashes


# Keep offline assembly independent of the private delivery environment.
ROLES = ("Windows-x64-Update.zip", "Linux-x64-Update.tar.gz",
         "Windows-x64-Dedicated.zip", "Linux-x64-Dedicated.tar.gz", "Source.tar.gz")
PACKAGE_ROLES = ("Windows-Client", "Linux-Client", "Windows-Dedicated", "Linux-Dedicated")
OPENAL_LICENSES = "LICENSES/OpenAL-Soft/"
OPENAL_SOURCE = OPENAL_LICENSES + "openal-soft-1.25.2-source.zip"
OPENAL_PATCH = OPENAL_LICENSES + "openal-soft-1.25.2-wasapi-low-latency.patch"
OPENAL_LICENSE_DIGESTS = {
    OPENAL_LICENSES + "LICENSE-pffft": "64056328b3e7bc104e24ef96accc1a7abead156f0c02d1b87c97e3f3a28030de",
}
OPENAL_COPYING_SHA256 = "d808ce217e5b611854da622b57ec29fe545584c48bc5352fae72a4b6e5074a15"
WINDOWS_CRT = ("MSVCP140.dll", "MSVCP140_ATOMIC_WAIT.dll", "VCRUNTIME140.dll", "VCRUNTIME140_1.dll")
WINDOWS_PYTHON = "tools/ova/python/"


def digest(path):
    with path.open("rb") as stream:
        return file_digest(stream, "sha256").hexdigest()


def write_json(path, payload):
    with path.open("x", encoding="utf-8") as stream:
        json.dump(payload, stream, indent=2, sort_keys=True)
        stream.write("\n")


def require_files(files, required, role):
    missing = sorted(set(required) - files.keys())
    if missing:
        raise ValueError(f"{role} staging is incomplete: {', '.join(missing)}")


def check_audio(files, build, native, windows, patch_sha256, role):
    library = native + "OpenAL64.dll" if windows else "lib/libopenal.so.1"
    require_files(files, (library, OPENAL_SOURCE, OPENAL_PATCH, *OPENAL_LICENSE_DIGESTS), role)
    audio = build["audioRuntime"]
    if (audio["version"], audio["librarySha256"], audio["upstreamSourceSha256"], audio["patchSha256"]) != (
        "1.25.2", files[library]["sha256"], OPENAL_SOURCE_SHA256, patch_sha256
    ):
        raise ValueError(f"{role} OpenAL build metadata does not match its staged runtime")
    for member, expected in {OPENAL_SOURCE: OPENAL_SOURCE_SHA256, OPENAL_PATCH: patch_sha256,
                             **OPENAL_LICENSE_DIGESTS}.items():
        if files[member]["sha256"] != expected:
            raise ValueError(f"{role} OpenAL source or license SHA-256 mismatch: {member}")
    if not any(files.get(OPENAL_LICENSES + name, {}).get("sha256") == OPENAL_COPYING_SHA256
               for name in ("COPYING", "LICENSE.OpenAL-Soft")):
        raise ValueError(f"{role} needs the OpenAL Soft LGPL notice")

    if windows:
        actual = {member.lower(): member for member in files}
        require_files(actual, ((native + name).lower() for name in WINDOWS_CRT), role)
        if "LICENSES/Microsoft-VC143/Redist.txt" not in files:
            raise ValueError(f"{role} needs app-local Visual C++ redistributable provenance")
    return {**audio, "library": library}


def check_windows_python(staging, files):
    executable = WINDOWS_PYTHON + "python.exe"
    require_files(files, (executable, WINDOWS_PYTHON + "LICENSE.txt"), "Windows portable Python")
    versioned_dlls = [name for name in files if re.fullmatch(WINDOWS_PYTHON + r"python3\d{2}\.dll", name)]
    if len(versioned_dlls) != 1:
        raise ValueError("Windows portable Python needs exactly one versioned CPython DLL")
    for name in (executable, *versioned_dlls):
        if digest(staging / name) != files[name]["sha256"]:
            raise ValueError(f"Portable Python differs from the approved manifest: {name}")
    if os.name == "nt":
        subprocess.run(
            [str((staging / executable).resolve()), "-I", "-B", "-c",
             "import struct, sys, zipfile; assert sys.version_info >= (3, 11) and struct.calcsize('P') == 8"],
            cwd=staging, check=True, timeout=30,
        )


def check_stage(role, staging, manifest, source, version, patch_sha256):
    stage_source, files = manifest_files(manifest)
    require_files(files, ("BUILD-INFO.json", "COPYING.txt"), role)
    build_path = staging / "BUILD-INFO.json"
    build = json.loads(build_path.read_bytes())
    if (stage_source, build["sourceCommit"], build["nativeCommit"], build["version"], build["netcodeProfile"]) != (
        source, source, source, version, "100/100"
    ):
        raise ValueError(f"{role} has different build, release or 100/100 metadata")
    if digest(build_path) != files["BUILD-INFO.json"]["sha256"]:
        raise ValueError(f"{role} build metadata differs from the approved manifest")

    windows = role.startswith("Windows")
    if role.endswith("Dedicated"):
        executable = "openvamparena.ded.x64" + (".exe" if windows else "")
        require_files(files, (executable, "README-Dedicated.txt", "openvamparena/default.cfg"), role)
        return build, files, None

    native = "" if windows and "openvamparena-launcher.x64.exe" in files else "bin/"
    suffix = ".dll" if windows else ".so"
    renderers = (
        native + f"openvamparena_{name}_x86_64" + suffix
        for name in ("opengl", "opengl2", "vulkan")
    )
    require_files(files, (native + "openvamparena.x64" + (".exe" if windows else ""), *renderers,
                          GAMECODE_PACKAGE, "Installation-English.md"), role)
    if build["rendererCommit"] != source or build["gamecodeSha256"] != files[GAMECODE_PACKAGE]["sha256"]:
        raise ValueError(f"{role} renderer or QVM package differs from the staged build")
    if windows:
        check_windows_python(staging, files)
    return build, files, check_audio(files, build, native, windows, patch_sha256, role)


def check_paired_clients(stages, builds, files):
    qvms, pure = [], []
    for role in PACKAGE_ROLES[:2]:
        stage, _ = stages[role]
        with ZipFile(stage / GAMECODE_PACKAGE) as archive:
            modules = {name: sha256(archive.read(name)).hexdigest() for name in sorted(GAMECODE_MODULES)}
        if builds[role]["qvmSha256"] != modules:
            raise ValueError(f"{role} QVM bytes disagree with BUILD-INFO.json")
        qvms.append(modules)
        pure.append({name: item["sha256"] for name, item in files[role].items()
                     if re.fullmatch(r"(?:baseoa|openvamparena)/[^/]+\.pk3", name)})
    if qvms[0] != qvms[1] or pure[0] != pure[1]:
        raise ValueError("Windows and Linux do not have byte-identical QVMs and Pure packages")
    for role in PACKAGE_ROLES[2:]:
        paired = role.replace("Dedicated", "Client")
        if (builds[role]["qvmSha256"] != qvms[0] or
                builds[role]["gamecodeSha256"] != files[paired][GAMECODE_PACKAGE]["sha256"]):
            raise ValueError(f"{role} declares a different QVM set from its paired clients")
    return qvms[0]


def fresh_install(archive, source, output):
    with TemporaryDirectory(prefix=".ova-installer-qa-", dir=output) as scratch:
        root = Path(scratch)
        fresh = root / "Fresh archive + staging"
        if archive.suffix == ".zip":
            with ZipFile(archive) as package:
                package.extractall(fresh)
        else:
            with tarfile.open(archive, "r:gz") as package:
                package.extractall(fresh, filter="data")
        target = root / "New dedicated runtime"
        args = [sys.executable, str(fresh / "install-server.py"), str(target)]
        result = subprocess.run(args, check=True, capture_output=True, text=True)
        metadata = json.loads((target / "runtime" / "BUILD-INFO.json").read_bytes())
        if metadata["sourceCommit"] != source:
            raise ValueError("Fresh Dedicated installation reported a different source commit")
        repeat = subprocess.run(args, capture_output=True, text=True)
        if repeat.returncode == 0 or "already exists" not in repeat.stderr:
            raise ValueError("Dedicated installer did not refuse a repeated installation to the same path")
        manifest = json.loads((target / "runtime" / "INSTALL-MANIFEST.json").read_bytes())
        return {"files": len(manifest["files"]), "repeatRefused": True, "stdout": result.stdout.strip()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("repository", type=Path)
    parser.add_argument("source")
    parser.add_argument("output", type=Path, help="New directory for a local set and reports")
    for role in PACKAGE_ROLES:
        parser.add_argument("--" + role.lower(), metavar=("STAGE", "MANIFEST"), nargs=2, type=Path, required=True)
    parser.add_argument("--asset-catalog", type=Path, default=DEFAULT_CATALOG)
    parser.add_argument("--excluded-sha256", type=Path, required=True)
    parser.add_argument("--ql-stock-sha256", type=Path, required=True)
    parser.add_argument("--openarena-code", type=Path, required=True)
    parser.add_argument("--openarena-art", type=Path, required=True)
    parser.add_argument("--reviewed-media", type=Path, required=True)
    parser.add_argument("--qa-report", type=Path, help="Attach the report for the exact packaged commit")
    parser.add_argument("--check-installers", action="store_true", help="Extract and run both installers locally")
    args = parser.parse_args()
    try:
        if not re.fullmatch(r"[0-9a-f]{40}", args.source):
            raise ValueError("Provide the full Git commit ID.")
        prefix = source_prefix(args.repository, args.source)
        version = prefix.removeprefix("OpenVampArena-").rstrip("/")
        patch = subprocess.check_output(
            ["git", "-C", str(args.repository), "show",
             args.source + ":tools/ova/openal-soft-1.25.2-wasapi-low-latency.patch"]
        )
        patch_sha256 = sha256(patch).hexdigest()
        excluded = exclusion_hashes(args.excluded_sha256)
        stock = stock_hashes(args.ql_stock_sha256)
        asset_policy = AssetPolicy.from_file(args.asset_catalog)
        stages = {role: getattr(args, role.lower().replace("-", "_")) for role in PACKAGE_ROLES}
        builds, manifests, audio = {}, {}, {}
        for role, (stage, manifest) in stages.items():
            builds[role], manifests[role], audio[role] = check_stage(
                role, stage, manifest, args.source, version, patch_sha256
            )
        qvms = check_paired_clients(stages, builds, manifests)
        args.output.mkdir()
        reports = args.output / "Berichte"
        reports.mkdir()
        (reports / "CHANGELOG.md").write_bytes(subprocess.check_output(
            ["git", "-C", str(args.repository), "show", args.source + ":CHANGELOG.md"]
        ))
        if args.qa_report:
            (reports / "QA-Bericht.md").write_bytes(args.qa_report.read_bytes())
        stem = f"OpenVampArena-{version}-{args.source[:8]}"
        hashes, installers = {}, {}
        for role, suffix in zip(PACKAGE_ROLES, ROLES[:-1]):
            output = args.output / f"{stem}-{suffix}"
            paired = stages[role.replace("Dedicated", "Client")] if role.endswith("Dedicated") else None
            receipt = assemble(
                *stages[role], output, excluded, stock_excluded=stock, asset_policy=asset_policy,
                source_checkout=args.repository, resolved_manifest=reports / f"{role}.resolved.json",
                paired_client=paired
            )
            hashes[output.name] = receipt["sha256"]
            write_json(reports / f"{role}.receipt.json", receipt)
            if args.check_installers and paired:
                installers[role] = fresh_install(output, args.source, args.output)

        source = args.output / f"{stem}-{ROLES[-1]}"
        source_tree = package(args.repository, args.source, args.openarena_code, source,
                              art_inputs=args.openarena_art, media_inputs=args.reviewed_media,
                              openal_source=stages["Windows-Client"][0] / OPENAL_SOURCE,
                              asset_policy=asset_policy, exclusions=excluded | stock)
        hashes[source.name] = digest(source)
        write_json(reports / "Quellarchiv-Pruefung.json",
                   {"source": args.source, "sourcePackage": source.name, "sourceSha256": hashes[source.name],
                    "gitTree": source_tree})
        write_json(reports / "Local-Assembly.json",
                   {"source": args.source, "version": version, "qvms": qvms, "audio": audio,
                    "archiveSha256": hashes, "installerFileChecks": installers})
        with (args.output / "SHA256SUMS").open("x", encoding="ascii", newline="\n") as stream:
            for name, checksum in sorted(hashes.items()):
                stream.write(f"{checksum}  {name}\n")
    except (BadZipFile, KeyError, OSError, ValueError, tarfile.TarError, subprocess.SubprocessError) as error:
        parser.exit(1, f"Local release assembly failed: {error}\n")


if __name__ == "__main__":
    main()
