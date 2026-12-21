#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Reproduce reviewed OpenArena Taunt 2 corrections from pinned inputs."""

from argparse import ArgumentParser
from contextlib import ExitStack
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from md3_clips import extract_clip, replace_geometry
from package_segmented_offensive import write_shipped_pack
from prepare_hq_models import load_model, require
from prepare_local_hq import generate
from prepare_taunt_model import clip_signature, surface_sections
from repair_taunt_edges import constrain_edges

REDUCED = "zzz_ova_player_reduced_lods.pk3"
HQ_PACKAGE = "zzz_ova_oa_player_hq.pk3"
LIZ_RECIPE = (
    ("zzz_ova_liz_taunts.pk3", "", "",
     "e51180a6401f95eb35d7c46bd6676299dea023a19c85ad731ac98a927ed9bf34", .70, .43),
    (REDUCED, "ova/player-lods/", "_1",
     "6e232d5b3182d08541e17af70c6692b1e5ac87138f4f218dee872be07023c1c2", .85, .60),
    (REDUCED, "ova/player-lods/", "_2",
     "64936c4769240a56302782cc3746305c470fdad85379eb0ec13c0b0a8ab8e5d5", .85, .40),
    (HQ_PACKAGE, "", "_hq",
     "0e2b643aa62f0305b0437084329794e56225c60285ebf1a4a8214096266c0af5", .85, .50),
)
MAJOR_RECIPE = (
    ("zzz_ova_major_taunts.pk3", "", "",
     "3381dcedac73e87e69db86dadd13e558ee2ec035dce26fffc0e664d417b81601", .85, .60),
    (REDUCED, "ova/player-lods/", "_1",
     "49944feda000af898e55e362ffcdff838b61c714335da9bd9e1988c4b5d11069", .85, .60),
    (REDUCED, "ova/player-lods/", "_2",
     "77b0764e78fe47ea3a21c46dca46587c16d7290eccd84884f6caae4358b46bcb", .85, .60),
)
AYUMI_RECIPE = (
    ("zzz_ova_ayumi_taunts.pk3", "", "",
     "10058994fbd51c8bab71f004b340c621895e6e3ae2ce4e0cc3e27606760a0149", .70, .70),
    (REDUCED, "ova/player-lods/", "_1",
     "9081bce1392e88bbd3efcf8cab2efd4333aaf714738bf2b86bddd2b6eecf4bcc", .70, .43),
    (REDUCED, "ova/player-lods/", "_2",
     "01bef2717cc15ddf68ae6d286e15de433ae294766ef2d8298ec98fd30a001a6f", .30, .26),
    (HQ_PACKAGE, "", "_hq",
     "77766288f943310f83707e929b57e1d45395a73930416c67f9567d752f01dc35", .55, .55),
)
BERET_RECIPE = (
    ("zzz_ova_beret_taunts.pk3", "", "",
     "d658e762bdb5cc9f09d96c7b76402b0fc17aa72f600d176e9c836f81bb6c0a49", .40, .68),
    (REDUCED, "ova/player-lods/", "_1",
     "49a2dff27d8f65632fb249979c374ebb60c61c17d181cbc72c16286f891f0f48", .30, .26),
    (REDUCED, "ova/player-lods/", "_2",
     "8850e958d89de729ab1baee70298bb6187b1cc41e6ed082dc6992d4bfa0d9146", .85, .35),
    (HQ_PACKAGE, "", "_hq",
     "f20401541f3ca3e70bf2573f498858174a923345c45d8e08f3d0e98acd863981", .70, .43),
)
SERGEI_PACKAGE = "zzz_ova_sergei_taunts.pk3"
SERGEI_RECIPE = (
    (SERGEI_PACKAGE, "", "",
     "66ba473e5e4d6e99ff9532400c591374c2f33225345293f2a27f950e57de37a3", .85, .35),
    (SERGEI_PACKAGE, "", "_1",
     "cc95c92752acd3184f39e53970ce2b7aeb349da164b6d205991b3feb4ea02f8f", .70, .43),
    (SERGEI_PACKAGE, "", "_2",
     "871f0c7272af63c0eeda73af5a66bbe69c4c8bba59fbba94f194c78bf0d846a4", .30, .26),
    (HQ_PACKAGE, "", "_hq",
     "160dce45efa541922407cc2619fc591ac37fbb80d2988576a8497aafc54b819f", .30, .26),
)
RECIPES = {
    "liz": ("a7f5fb95a7944c19dee4672858eb8922a59ae2094fb970c36777b391ee042a39", LIZ_RECIPE),
    "major": ("3c3aff24988b03ad23cc11d9dcad282bf3a29e964a9c9fc56b1a7fbf91bcbb2e", MAJOR_RECIPE),
    "ayumi": ("3d1e2695c6b413b009196312f8cf5838c9e64734b42fe50731e5c82a384067a6", AYUMI_RECIPE),
    "beret": ("a2e7588606af6a52fc0667105e9450d1b722e0c809fe65bc9c4ddacf90312356", BERET_RECIPE),
    "sergei": ("fafb3e86d9109115d4948c862ee44ccc69b447f1371e19c4746f8074d78db204", SERGEI_RECIPE),
}


def repair(media, player):
    manifest_hash, recipe = RECIPES[player]
    stem = f"models/players/{player}/upper_taunt"
    entries = []
    with ZipFile(media / f"zzz_ova_{player}_taunts.pk3") as source:
        manifest = source.read(f"{stem}.cfg")
    require(sha256(manifest).hexdigest() == manifest_hash, f"Unexpected {player} clip ranges")
    _, start, count, _ = next(line.split() for line in manifest.decode("ascii").splitlines()
                              if line.startswith("offensive "))
    first, frames = int(start), int(count)
    for package, path, suffix, source_hash, temporal_weight, face_floor in recipe:
        member = f"{path}{stem}{suffix}.md3"
        with ZipFile(media / package) as source:
            raw = source.read(member)
            entry = source.getinfo(member)
        require(sha256(raw).hexdigest() == source_hash, f"Unexpected released model: {member}")
        original = extract_clip(load_model(raw), first, frames)
        corrected = constrain_edges(original, original, 0, 1, preserve_static=True,
                                    temporal_weight=temporal_weight, face_floor=face_floor)
        for frame in (0, frames - 1):
            before, after = extract_clip(original, frame, 1), extract_clip(corrected, frame, 1)
            require(before.tags == after.tags and before.surfaces == after.surfaces,
                    f"Correction changed the neutral pose: {member}")
        entries.append((entry, replace_geometry(raw, first, corrected)))
    if player == "major":
        # Major's earlier HQ file had an incompatible frame count and tags.
        # Regenerate its HQ geometry from the current pinned primary animation.
        first_entry, primary = entries[0]
        require(first_entry.filename == f"{stem}.md3", "Missing Major primary geometry")
        _, hq = generate(primary, guard_animation="continuous")
        entries.append((f"{stem}_hq.md3", hq))
    return entries


def write_release_packages(media, output):
    """Rebuild affected release PK3s and their provenance without editing the input tree."""
    with ExitStack() as stack, TemporaryDirectory(dir=output.parent) as working:
        stage = Path(working) / "packages"
        stage.mkdir()
        packages = {f"zzz_ova_{player}_taunts.pk3": (f"ova/taunts/{player}-source.json", {})
                    for player in RECIPES}
        packages[REDUCED] = ("ova/player-stock-lods.json", {})
        packages[HQ_PACKAGE] = ("ova-oa-player-hq.json", {})
        entries = BytesIO()
        generated = stack.enter_context(ZipFile(entries, "w"))
        for player, (_, recipe) in RECIPES.items():
            targets = [row[0] for row in recipe]
            if player == "major":
                targets.append(HQ_PACKAGE)
            for (entry, data), target in zip(repair(media, player), targets, strict=True):
                name = entry if isinstance(entry, str) else entry.filename
                generated.writestr(name, data)
                packages[target][1][name] = player
        generated.close()
        generated = stack.enter_context(ZipFile(entries))

        package_hashes = {}
        native_digests = {}
        for package, (manifest_name, replacements) in packages.items():
            with ZipFile(media / package) as original:
                manifest = json.loads(original.read(manifest_name))
                lineage = {}
                for name, player in replacements.items():
                    raw = generated.read(name)
                    digest = sha256(raw).hexdigest()
                    lineage[name] = {"input_sha256": sha256(original.read(name)).hexdigest(),
                                     "sha256": digest,
                                     "recipe": f"tools/ova/repair_oa_offensive.py:{player}"}
                    if package == HQ_PACKAGE:
                        companion = load_model(raw)
                        primary_name = f"models/players/{player}/upper_taunt.md3"
                        primary = load_model(generated.read(primary_name))
                        require(companion.tags == primary.tags, f"Incorrect HQ attachments: {name}")
                        record = manifest["models"][player]["upper_taunt"]
                        record.update(sha256=digest, frames=companion.header[4], tags=companion.header[5],
                                      triangles=[sum(part[0][6] for part in m.surfaces)
                                                 for m in (primary, companion)])
                        if player == "major":
                            record.update(source_archive_sha256=package_hashes[record["source_archive"]],
                                          source_md3_sha256=native_digests[player])
                    elif package != REDUCED:
                        tier = Path(name).stem.removeprefix("upper_taunt") or "primary"
                        if tier == "primary":
                            native_digests[player] = digest
                        record = manifest["lods"][tier]
                        record["compiled_sha256"] = digest
                        clip = record["clips"]["offensive"]
                        selected = extract_clip(load_model(raw), clip["first"], clip["count"])
                        streams = [surface_sections(part)[3] for part in selected.surfaces]
                        clip["geometry_sha256"] = clip_signature(selected, streams, name)
                manifest["offensive_repairs"] = lineage
            package_hashes[package] = write_shipped_pack(
                media / package, stage / package, generated, set(replacements), manifest_name, manifest)
        if output.exists():
            raise FileExistsError(output)
        stage.rename(output)
    return package_hashes


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("media", type=Path, help="Reviewed OpenArena client's openvamparena directory")
    parser.add_argument("output", type=Path, help="New local QA PK3 or release overlay directory")
    parser.add_argument("--player", choices=RECIPES, default="liz")
    parser.add_argument("--release-packages", action="store_true",
                        help="Write full matching release archives to a new directory")
    args = parser.parse_args()
    if args.release_packages:
        print(json.dumps(write_release_packages(args.media, args.output), indent=2))
        return
    entries = repair(args.media, args.player)
    with ZipFile(args.output, "x") as result:
        for entry, data in entries:
            result.writestr(entry, data)


if __name__ == "__main__":
    main()
