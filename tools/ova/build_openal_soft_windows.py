#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build and record the experimental OVA Windows OpenAL Soft runtime."""

from argparse import ArgumentParser
from hashlib import file_digest
import json
from pathlib import Path
from shutil import copy2
import subprocess
from zipfile import ZipFile


SOURCE_SHA256 = "5d30ae769761d294e17f77fa9c7163e665c26b0ecab04ec37520352815444586"
SOURCE_ROOT = "openal-soft-1.25.2"


def digest(path):
    with path.open("rb") as source:
        return file_digest(source, "sha256").hexdigest()


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("source_zip", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--cmake", default="cmake")
    args = parser.parse_args()
    patch = Path(__file__).with_name("openal-soft-1.25.2-wasapi-low-latency.patch").resolve()
    work = args.destination.resolve()
    if digest(args.source_zip) != SOURCE_SHA256:
        parser.error("OpenAL Soft source archive does not match the pinned digest")
    work.mkdir(parents=True)
    with ZipFile(args.source_zip) as archive:
        archive.extractall(work)
    source = work / SOURCE_ROOT
    subprocess.run(["git", "apply", "--check", patch], cwd=source, check=True)
    subprocess.run(["git", "apply", patch], cwd=source, check=True)

    build = work / "build"
    subprocess.run([args.cmake, "-S", source, "-B", build, "-G", "Visual Studio 17 2022", "-A", "x64",
                    "-DALSOFT_REQUIRE_WASAPI=ON", "-DALSOFT_UTILS=OFF", "-DALSOFT_EXAMPLES=OFF",
                    "-DALSOFT_TESTS=OFF"], check=True)
    subprocess.run([args.cmake, "--build", build, "--config", "Release", "--parallel", "4"], check=True)
    dll, = (build / "Release").glob("OpenAL32.dll")
    target = work / "OpenAL64.dll"
    copy2(dll, target)
    (work / "BUILD.json").write_text(json.dumps({
        "version": "1.25.2",
        "platform": "windows-x86_64",
        "upstreamSourceSha256": SOURCE_SHA256,
        "patchSha256": digest(patch),
        "librarySha256": digest(target),
    }, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
