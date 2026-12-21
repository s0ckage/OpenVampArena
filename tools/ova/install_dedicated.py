#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Install a verified, extracted OpenVampArena Dedicated package into a new directory."""

from argparse import ArgumentParser
import ctypes
import errno
from hashlib import file_digest
import json
import os
from pathlib import Path, PureWindowsPath
import re
import shutil
import stat
import sys
from tempfile import TemporaryDirectory


MANIFEST = "runtime/INSTALL-MANIFEST.json"


def ordinary(path):
    status = path.lstat()
    return not path.is_symlink() and not getattr(status, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT


def publish_installation(staging, destination):
    if sys.platform != "linux":
        staging.rename(destination)
        return
    # POSIX rename can replace an empty directory created by another installer
    # after the last existence check. Keep the directory commit atomic.
    at_fdcwd, rename_noreplace = -100, 1
    libc = ctypes.CDLL(None, use_errno=True)
    try:
        rename = libc.renameat2
    except AttributeError as error:
        raise OSError(errno.ENOSYS, "Atomic no-replace rename unavailable", destination) from error
    rename.argtypes = (ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_uint)
    rename.restype = ctypes.c_int
    if rename(at_fdcwd, os.fsencode(staging), at_fdcwd, os.fsencode(destination), rename_noreplace):
        error = ctypes.get_errno()
        raise OSError(error, os.strerror(error), destination)


def install(source, destination, pak00=None):
    source = source.resolve(strict=True)
    requested = destination.absolute()
    parent = requested.parent.resolve(strict=True)
    destination = parent / requested.name
    if any(re.search(r"overboom", part, re.IGNORECASE) for part in (*requested.parts, *destination.parts)):
        raise ValueError("Choose an OpenVampArena installation directory.")
    if destination.exists() or destination.is_symlink():
        raise FileExistsError(f"Installation already exists: {destination}")
    if not ordinary(source / "runtime") or not ordinary(source / MANIFEST):
        raise ValueError("The installation manifest must be a regular package file.")
    manifest_bytes = (source / MANIFEST).read_bytes()
    manifest = json.loads(manifest_bytes)
    revision, files = manifest["source"], manifest["files"]
    if manifest.get("schema") != 1 or not re.fullmatch(r"[0-9a-f]{40}", revision):
        raise ValueError("Invalid Dedicated installation manifest.")
    executable = "bin/openvamparena.ded.x64" + (".exe" if manifest["platform"] == "windows" else "")
    launcher = "run-server.cmd" if manifest["platform"] == "windows" else "run-server.sh"
    if manifest["platform"] not in {"windows", "linux"} or not {"runtime/BUILD-INFO.json", "openvamparena/default.cfg", executable, launcher}.issubset(files):
        raise ValueError("The Dedicated archive lacks its engine, launcher or configuration.")

    folders = set()
    with TemporaryDirectory(prefix=".ova-install-", dir=parent) as work:
        staging = Path(work) / "installation"
        staging.mkdir()
        for relative, record in sorted(files.items()):
            parts = relative.split("/")
            if relative.casefold() == MANIFEST.casefold() or any(
                not re.fullmatch(r'[^\x00-\x1f\x7f\\:*?"<>|]+', part) or part.endswith((".", " "))
                or PureWindowsPath(part).is_reserved() for part in parts
            ):
                raise ValueError(f"Invalid Dedicated package path: {relative!r}")
            original = source.joinpath(*parts)
            current = original.parent
            while current != source and current not in folders:
                if not ordinary(current):
                    raise ValueError(f"Unexpected link in the extracted package: {current}")
                folders.add(current)
                current = current.parent
            if not ordinary(original) or not original.is_file():
                raise ValueError(f"Missing or linked package file: {relative}")
            target = staging.joinpath(*parts)
            target.parent.mkdir(parents=True, exist_ok=True)
            with original.open("rb") as content, target.open("xb") as output:
                shutil.copyfileobj(content, output)
            with target.open("rb") as content:
                if target.stat().st_size != record["bytes"] or file_digest(content, "sha256").hexdigest() != record["sha256"]:
                    raise ValueError(f"Dedicated package verification failed: {relative}")
            target.chmod(0o755 if record.get("executable") else 0o644)
        if json.loads((staging / "runtime/BUILD-INFO.json").read_bytes())["sourceCommit"] != revision:
            raise ValueError("The Dedicated build and installation manifest identify different commits.")
        (staging / MANIFEST).write_bytes(manifest_bytes)
        if destination.exists() or destination.is_symlink():
            raise FileExistsError(f"Installation already exists: {destination}")
        if pak00 is not None:
            # Use the verified helper, never a module from the operator's working directory.
            private = destination.with_name(destination.name + "-private-ql")
            helper = staging / "runtime/prepare_dedicated_assets.py"
            if not all("runtime/"+name in files for name in
                       ("prepare_dedicated_assets.py", "local_map_layout.json", "prepare_local_maps.py")):
                raise ValueError("The Steam asset preparation tools are missing.")
            if private.exists() or private.is_symlink():
                raise FileExistsError(f"Private map directory already exists: {private}")
            import subprocess
            result = subprocess.run([sys.executable, "-E", "-s", "-B", str(helper),
                                     str(pak00.resolve(strict=True)), str(private)])
            if result.returncode:
                raise ValueError("Check the path and version of the original pak00.pk3.")
        publish_installation(staging, destination)
    return revision


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path, help="New installation directory, separate from existing server profiles")
    parser.add_argument("--pak00", type=Path, help="Prepare private maps from your own App 282440 baseq3/pak00.pk3")
    args = parser.parse_args()
    try:
        revision = install(Path(__file__).resolve().parent, args.destination, args.pak00)
    except (OSError, KeyError, TypeError, ValueError) as error:
        parser.exit(1, f"Dedicated installation failed: {error}\n")
    if args.pak00:
        print("Private maps are ready. Use run-server with +map campgrounds or your own +exec server.cfg.")
    print(f"Installed Dedicated from {revision} in {args.destination}. Existing profiles and services were not changed.")


if __name__ == "__main__":
    main()
