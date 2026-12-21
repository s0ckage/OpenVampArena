#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Reproduce the two released OVA flesh textures from their pinned inputs."""

from argparse import ArgumentParser
from hashlib import file_digest, sha256
from io import BytesIO
from pathlib import Path
from zipfile import ZipFile

from PIL import Image

UPSTREAM_ATLAS = "gibs_1/textures/gibs_001_d.png"
ARCHIVE_SHA256 = "9068b82209304c101da7656b75a40f8fdb04ba00f5d409dbf67157a4b02f7577"
OVA_INPUT_SHA256 = "b20d76f0ba8ab5f374ddf8f506a5d3e37affc10b3b64f239bd1f2fe4be4fa2b0"


def write_texture(source, size, factors, destination):
    with Image.open(source) as original:
        image = original.convert("RGBA").resize((size, size), Image.Resampling.LANCZOS)
    channels = image.split()
    rgb = [channel.point([(value * factor + 128) // 256 for value in range(256)])
           for channel, factor in zip(channels[:3], factors, strict=True)]
    with destination.open("xb") as output:
        Image.merge("RGBA", (*rgb, channels[3])).save(output, format="TGA")


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("gibs_archive", type=Path, help="Reviewed Paul Wortmann gibs_1.zip")
    parser.add_argument("destination", type=Path, help="New output directory for the two textures")
    args = parser.parse_args()
    with args.gibs_archive.open("rb") as stream:
        if file_digest(stream, "sha256").hexdigest() != ARCHIVE_SHA256:
            raise ValueError("Unexpected CC0 gib source archive digest")
        stream.seek(0)
        with ZipFile(stream) as archive:
            atlas = archive.read(UPSTREAM_ATLAS)
    flesh = Path(__file__).with_name("flesh_revision").joinpath("flesh_albedo_v2.png").read_bytes()
    if sha256(flesh).hexdigest() != OVA_INPUT_SHA256:
        raise ValueError("Unexpected OVA flesh source digest")
    args.destination.mkdir()
    write_texture(BytesIO(atlas), 1024, (128, 60, 60), args.destination / "flesh_atlas.tga")
    write_texture(BytesIO(flesh), 512, (128, 104, 104), args.destination / "flesh_red.tga")


if __name__ == "__main__":
    main()
