#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare private QL server map packages from an operator-supplied original."""
import argparse
from hashlib import file_digest
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import BadZipFile, ZipFile

from prepare_local_maps import prepare_maps


def prepare(source, target):
    original = source.resolve(strict=True)
    if original.name.casefold() != "pak00.pk3" or not original.is_file():
        raise ValueError("Supply the original baseq3/pak00.pk3.")
    target = target.parent.resolve(strict=True) / target.name
    if target.exists() or target.is_symlink():
        raise ValueError("Choose a new, private destination directory.")
    with TemporaryDirectory(prefix=".ova-ql-maps-", dir=target.parent) as work:
        stage = Path(work) / "maps"
        stage.mkdir(mode=0o750)
        with ZipFile(original) as archive:
            if not prepare_maps(archive, stage):
                raise ValueError("None of the supported stock map groups match the original package.")
        packages = {}
        for package in sorted(stage.glob("map_qlstock_maps_*.pk3")):
            with ZipFile(package) as archive:
                maps = sorted(Path(name).stem for name in archive.namelist() if name.endswith(".bsp"))
            with package.open("rb") as data:
                packages[package.name] = {"sha256": file_digest(data, "sha256").hexdigest(), "maps": maps}
            package.chmod(0o640)
        report = stage / "private-ql-maps.json"
        report.write_text(json.dumps({"packages": packages}, sort_keys=True, indent=2) + "\n", encoding="utf-8")
        report.chmod(0o640)
        os.rename(stage, target)
    return sum(len(package["maps"]) for package in packages.values())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path, help="Operator-supplied original baseq3/pak00.pk3")
    parser.add_argument("private_directory", type=Path, help="New directory outside the runtime, release and download roots")
    args = parser.parse_args()
    try:
        count = prepare(args.original, args.private_directory)
    except (OSError, ValueError, BadZipFile) as exc:
        parser.exit(1, f"Private Steam asset preparation failed: {exc}\n")
    print(f"Prepared {count} stock maps. Keep this directory private and out of all downloads.")


if __name__ == "__main__":
    main()
