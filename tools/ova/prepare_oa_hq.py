#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the free OpenArena roster's HQ geometry from the pinned OA assets."""

from argparse import ArgumentParser
from contextlib import ExitStack
from functools import partial
from hashlib import sha256
import json
import os
from pathlib import Path
import re
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from prepare_hq_models import index_base, load_model, read_entry, require, write_entry
from prepare_integrated_taunts import prepare as pack_atlas
from prepare_local_hq import generate

INTEGRATED = {"angelyss", "neko"}
ROSTER = Path(__file__).resolve().parents[2] / "gamecode/code/qcommon/ova_character_profile.c"


def player_models():
    table = re.search(r'ovaOAPlayers\[\w+\] = \{([^}]+)\}', ROSTER.read_text(encoding="utf8"))
    require(table is not None, "Cannot read the canonical OpenArena roster")
    return re.findall(r'"([a-z0-9_-]+)"', table[1])


def archive_hash(package):
    with open(package.filename, "rb") as stream:
        digest = sha256()
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
        return digest.hexdigest()


def refine_model(index, stem, package, hashes, refine):
    path = stem + ".md3"
    source, entry = index[path]
    stock_data = read_entry(source, entry)
    stock = load_model(stock_data)
    if not stock.surfaces:
        require(stem.split("/")[2] in INTEGRATED and stem.endswith("/upper"),
                f"No renderable stock surfaces for {path}")
        return {"role": "stock attachment-only torso"}, None

    _, data = refine(stock_data)
    hq = load_model(data)
    require(stock.tags == hq.tags and stock.frames == hq.frames, f"Changed stock bindings for {path}")
    stock_triangles, hq_triangles = (sum(surface[0][6] for surface in model.surfaces) for model in (stock, hq))
    require(stock_triangles < hq_triangles <= stock_triangles * 4, f"Incomplete geometry for {path}")
    name = stem + "_hq.md3"
    write_entry(package, name, data)
    if source.filename not in hashes:
        hashes[source.filename] = archive_hash(source)
    return {
        "path": name, "source_archive": Path(source.filename).name,
        "source_archive_sha256": hashes[source.filename], "source_entry": path,
        "source_md3_sha256": sha256(stock_data).hexdigest(), "sha256": sha256(data).hexdigest(),
        "frames": hq.header[4], "tags": hq.header[5], "triangles": [stock_triangles, hq_triangles],
    }, data


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path, help="Pinned OA/OVA staging root with baseoa and openvamparena")
    parser.add_argument("output", type=Path, help="New OA-only PK3")
    parser.add_argument("--gait-atlas", required=True, type=Path, metavar="DIR",
                        help="Parent directory of gait-angelyss-final and gait-neko-final")
    args = parser.parse_args()
    require(args.output.suffix == ".pk3" and not args.output.exists(), "Use a new PK3 output path")

    models, hashes = {}, {}
    with ExitStack() as stack:
        index = index_base(stack, args.assets, "openarena")
        temp = Path(stack.enter_context(TemporaryDirectory(dir=args.output.parent)))
        pending = temp / args.output.name
        with ZipFile(pending, "w") as package:
            for model in player_models():
                stem = f"models/players/{model}/"
                parts = ("head", "lower", "upper") if model in INTEGRATED else ("head", "lower", "upper", "upper_taunt")
                record = models[model] = {}
                for part in parts:
                    integrated_body = model in INTEGRATED and part == "lower"
                    refine = partial(generate, sparse=True) if integrated_body else generate
                    record[part], data = refine_model(index, stem + part, package, hashes, refine)
                    if integrated_body:
                        atlas_root = args.gait_atlas / f"gait-{model}-final"
                        path = temp / (model + ".ovat")
                        with path.open("w+b") as stream:
                            record["gait_atlas"] = pack_atlas(data, atlas_root, "", stream, refine=refine)
                        payload = path.read_bytes()
                        record["gait_atlas"]["sha256"] = sha256(payload).hexdigest()
                        write_entry(package, stem + "lower_hq.ovat", payload)
                print(f"{model}: exported", flush=True)
            report = {"schema": 1, "source_provider": "OpenArena", "models": models}
            write_entry(package, "ova-oa-player-hq.json", json.dumps(report, indent=2).encode("utf8"))
        with ZipFile(pending) as check:
            require(check.testzip() is None, "OA HQ package CRC check failed")
        os.link(pending, args.output)
    print(f"OpenArena HQ prepared for {len(models)} characters")


if __name__ == "__main__":
    main()
