#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Repair two player shader scripts from the pinned OpenArena 0.8.8 pack."""

from argparse import ArgumentParser
from hashlib import file_digest, sha256
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from prepare_hq_models import require


STOCK_SHA256 = "a4c3827c7e7e0d7572240d67026e6045db9263bc6c2ca31a704ae96d8516419c"
BERET = "scripts/player_beret.shader"
ANGELYSS = "scripts/player_angelyss.shader"
HAIR_SPECULAR = b"gfx/fx/spec/hairspec.tga"
MISSING_HAIR_SPECULAR = b"models/players/hairspec.tga"


def repair_beret(shader):
    for image, count in (("spec_headcrash1", 1), ("spec_skin1", 3)):
        detail = "\r\n".join((
            "\t{",
            f"\t\tmap models/players/beret/{image}.tga",
            "\t\tblendfunc gl_dst_color gl_dst_alpha",
            "\t\trgbGen lightingDiffuse",
            "\t\talphaGen lightingSpecular",
            "\t\tdetail",
            "\t}",
            "",
        )).encode("ascii")
        require(shader.count(detail) == count, f"Unexpected detail stages for Beret {image}")
        shader = shader.replace(detail, b"")
    return shader


def prepare(stock, output):
    require(output.suffix == ".pk3" and not output.exists(), "Use a fresh output PK3 path")
    with stock.open("rb") as stream:
        digest = file_digest(stream, "sha256").hexdigest()
    require(digest == STOCK_SHA256, "Unexpected OpenArena pak6-patch088.pk3")
    with ZipFile(stock) as package:
        original = {name: package.read(name) for name in (ANGELYSS, BERET)}
        require(HAIR_SPECULAR.decode("ascii") in package.namelist(), "Missing bundled Angelyss hair texture")

    # Other Angelyss variants already use the environment map bundled at this
    # path. Retain their original blend, depth and alpha rules.
    hair = original[ANGELYSS]
    require(hair.count(MISSING_HAIR_SPECULAR) == 2, "Unexpected missing Angelyss hair paths")
    repaired = {
        ANGELYSS: hair.replace(MISSING_HAIR_SPECULAR, HAIR_SPECULAR),
        # The optional specular maps were never included in this pack.
        BERET: repair_beret(original[BERET]),
    }
    manifest = {
        "schema": 1,
        "source_provider": "OpenArena",
        "source_pack": stock.name,
        "source_sha256": digest,
        "members": {name: {
            "source_sha256": sha256(original[name]).hexdigest(),
            "sha256": sha256(data).hexdigest(),
        } for name, data in repaired.items()},
    }
    with TemporaryDirectory(dir=output.parent) as temporary:
        pending = Path(temporary) / output.name
        with ZipFile(pending, "x") as package:
            repaired["ova-oa-player-materials.json"] = json.dumps(manifest, indent=2).encode("utf-8")
            for name, data in repaired.items():
                entry = ZipInfo(name)
                # Use the creator ID of the qualified Windows PK3 on every host.
                entry.create_system = 0
                entry.compress_type = ZIP_DEFLATED
                package.writestr(entry, data)
        with ZipFile(pending) as package:
            require(package.testzip() is None, "OpenArena material PK3 CRC failure")
        os.link(pending, output)


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("stock", type=Path, help="Original OpenArena baseoa/pak6-patch088.pk3")
    parser.add_argument("output", type=Path, help="New OA material override PK3")
    args = parser.parse_args()
    prepare(args.stock, args.output)


if __name__ == "__main__":
    main()
