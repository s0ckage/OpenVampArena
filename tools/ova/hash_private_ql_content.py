#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Hash local Steam content for the existing release verification gate."""

from argparse import ArgumentParser
from hashlib import file_digest
from pathlib import Path
from zipfile import ZipFile

from verify_release import MAX_MEMBERS, MAX_UNPACKED_BYTES


def collect(archive_path: Path) -> set[str]:
    with archive_path.open("rb") as stream:
        digests = {file_digest(stream, "sha256").hexdigest()}
        stream.seek(0)
        with ZipFile(stream) as archive:
            files = [entry for entry in archive.infolist() if not entry.is_dir()]
            if len(files) > MAX_MEMBERS or sum(entry.file_size for entry in files) > MAX_UNPACKED_BYTES:
                raise ValueError(f"Archive exceeds verification bounds: {archive_path.name}")
            for entry in files:
                if entry.file_size == 0:
                    continue
                with archive.open(entry) as source:
                    digests.add(file_digest(source, "sha256").hexdigest())
    return digests


def main() -> None:
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--private-cache", type=Path, action="append", default=[])
    args = parser.parse_args()
    base = args.installation / "baseq3"
    if not (base / "pak00.pk3").is_file():
        parser.error("Expected baseq3/pak00.pk3 in the local base game installation.")
    archives = sorted(base.glob("*.pk3")) + args.private_cache
    digests: set[str] = set()
    for path in archives:
        digests.update(collect(path))
    with args.output.open("x", encoding="ascii") as output:
        output.write("".join(f"{value}\n" for value in sorted(digests)))
    print(f"{len(digests)} content hashes from {len(archives)} local archives")


if __name__ == "__main__":
    main()
