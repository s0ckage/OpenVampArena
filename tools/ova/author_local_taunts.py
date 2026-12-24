#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake supported Steam taunts into a single private OVA profile cache."""

from argparse import ArgumentParser
from functools import partial
from hashlib import sha256
import json
from pathlib import Path
import re
from zipfile import BadZipFile, ZipFile

import author_motion_profile_01
import author_motion_profile_02
import author_motion_profile_03
import author_motion_profile_04
import author_motion_profile_05
import author_motion_profile_06
import author_motion_profile_07
import author_motion_profile_08
import author_motion_profile_09
import author_motion_profile_10
import author_motion_profile_11
import author_motion_profile_12
import author_motion_profile_13
import author_motion_profile_14
import author_motion_profile_15
import author_motion_profile_16
import author_motion_profile_17
import author_motion_profile_18
import author_motion_profile_19
import author_motion_profile_20
import author_motion_profile_21
import author_motion_profile_22
import author_motion_profile_23
import author_motion_profile_24
import author_motion_profile_25
from author_oa_taunt_model import author_clip, clip_interval
from prepare_hq_models import load_model, read_entry, require, write_entry
from prepare_local_hq import generate
from local_asset_cache import cache_lock, cache_package, source_identity, source_inputs, tool_inputs
from prepare_taunt_model import CLIPS, compile_clips, tag_names
from reduce_player_md3 import encode_model, reduce_surface


CACHE_MANIFEST = "ova/ql/taunts/manifest.json"


RECIPES = {
    recipe.MODEL: recipe for recipe in (
        author_motion_profile_01, author_motion_profile_02, author_motion_profile_03,
        author_motion_profile_04, author_motion_profile_05, author_motion_profile_06,
        author_motion_profile_07, author_motion_profile_08, author_motion_profile_09,
        author_motion_profile_10, author_motion_profile_11, author_motion_profile_12,
        author_motion_profile_13, author_motion_profile_14, author_motion_profile_15,
        author_motion_profile_16, author_motion_profile_17, author_motion_profile_18,
        author_motion_profile_19, author_motion_profile_20, author_motion_profile_21,
        author_motion_profile_22, author_motion_profile_23, author_motion_profile_24,
        author_motion_profile_25,
    )
}
RECIPES["santa"] = author_motion_profile_02


TORSO_STAND = 11


def animation_starts(source, stock_root, last_row):
    # Mirror the positional Quake animation.cfg table used by CGAME.
    entry = source.getinfo(f"{stock_root}/animation.cfg")
    require(0 < entry.file_size < 20000, f"Invalid animation.cfg size for {stock_root}")
    text = source.read(entry).decode("ascii", errors="replace")
    text = re.sub(r"/\*.*?\*/|//[^\r\n]*", "", text, flags=re.S)
    first_frames = []
    for line in text.splitlines():
        fields = line.split()
        if not fields:
            continue
        if not first_frames and not fields[0].isdigit():
            continue
        require(len(fields) == 4 and re.fullmatch(r"[0-9]+", fields[0]) and
                re.fullmatch(r"-?[0-9]+", fields[1]) and re.fullmatch(r"[0-9]+", fields[2]) and
                re.fullmatch(r"[0-9]+(?:\.[0-9]+)?", fields[3]),
                f"Invalid animation row {len(first_frames)} for {stock_root}")
        if len(first_frames) == TORSO_STAND:
            require(int(fields[1]) != 0, f"Missing standing frames for {stock_root}")
        first_frames.append(int(fields[0]))
        if len(first_frames) == last_row + 1:
            return first_frames
    raise ValueError(f"Incomplete animation.cfg for {stock_root}, required row {last_row}")


RETARGETED_MODELS = frozenset(('anarki', 'biker', 'bitterman', 'crash', 'grunt', 'hunter', 'james', 'janet', 'klesk', 'major', 'mynx', 'ranger', 'razor', 'santa', 'sarge', 'slash', 'sorlag', 'uriel', 'visor'))
# Apply this calibration to the retargets verified at their original timings and detail tiers.
SEAM_REPAIRED_RETARGETS = frozenset(("anarki", "biker", "bitterman", "crash", "grunt", "hunter",
                                   "james", "janet", "klesk", "major", "ranger", "razor", "santa", "sarge"))
# Each calibration was compared with the installed binding across the full Offensive clip.
# Sparse HQ keeps stable diagonals on these torso shells while still adding geometric detail.
OFFENSIVE_CALIBRATION = {
    "mynx": {"": (.40, .56), "_1": (.18, .40)},
    "sorlag": {"": (.85, .70)},
    "uriel": {"": (.85, .70)},
    "visor": {"": (.85, .70), "_1": (.40, .56)},
}
SPARSE_OFFENSIVE_HQ = frozenset(("mynx", "uriel", "visor"))


def bake_model(source, model, recipe):
    if getattr(recipe, "LOCAL_BAKER", None):
        return recipe.LOCAL_BAKER(source, model, recipe)
    special = {}
    offensive_interval = 50
    if model in ("lucy", "xaero"):
        from approved_come_here import approved_clip
        from taunt_lod_transfer import transfer_lod
        primary = approved_clip(source, model)
        special[""] = primary
        offensive_interval = 60
        stance = animation_starts(source, f"models/players/{model}", TORSO_STAND)[TORSO_STAND]
        for suffix in recipe.STOCK_DIGESTS:
            if suffix:
                path = f"models/players/{model}/upper{suffix}.md3"
                raw = read_entry(source, source.getinfo(path))
                require(sha256(raw).hexdigest() == recipe.STOCK_DIGESTS[suffix],
                        f"Unsupported installed {model} torso {suffix}")
                special[suffix] = transfer_lod(primary, load_model(raw), stance)
    if model == "tankjr":
        special, details = recipe.offensive_reference(source, include_lods=True)
        offensive_interval = details["frame_msec"]
    if model in ("bones", "orbb"):
        from author_local_offensive import bones_clips, orbb_clips
        special = (bones_clips if model == "bones" else orbb_clips)(source)
    stock_root = f"models/players/{model}"
    cache_root = f"ova/ql/taunts/{model}"
    factories = getattr(recipe, "TORSO_POSE_FACTORIES", {})
    last_stance = TORSO_STAND + bool(factories)
    starts = animation_starts(source, stock_root, TORSO_STAND + 1 if (model in ("doom", "lucy", "xaero") or model in RETARGETED_MODELS) else last_stance)
    report, members = {}, []
    doom_reference = None
    for suffix, expected in recipe.STOCK_DIGESTS.items():
        try:
            entry = source.getinfo(f"{stock_root}/upper{suffix}.md3")
            raw = read_entry(source, entry)
            require(sha256(raw).hexdigest() == expected, f"Unsupported installed {model} torso {suffix}")
            stock = load_model(raw)
            require(max(starts[TORSO_STAND:]) < stock.header[4],
                    f"Standing frame outside {model} torso {suffix}")
            require({b"tag_head", b"tag_weapon"}.issubset(tag_names(stock)),
                    f"Missing {model} torso {suffix} attachments")
            if (model == "doom" or model in RETARGETED_MODELS):
                from taunt_lod_transfer import transfer_lod
                from repair_taunt_edges import constrain_edges

                stance = starts[TORSO_STAND]
                first, stop = starts[6], starts[TORSO_STAND + 1] + 1
                seam_constraints = ({"temporal_weight": .85, "face_floor": .60}
                                    if model in SEAM_REPAIRED_RETARGETS else {})
                if model in OFFENSIVE_CALIBRATION:
                    calibration = OFFENSIVE_CALIBRATION[model]
                    temporal, floor = calibration.get(suffix, calibration[""])
                    seam_constraints = {"temporal_weight": temporal, "face_floor": floor}
                if suffix:
                    fixed_points = set()
                    if model == "doom":
                        from torso_motion import DOOM_SEAM_CONSTRAINTS, doom_fixed_points
                        seam_constraints = DOOM_SEAM_CONSTRAINTS
                        lod = transfer_lod(special[""], stock, stance, allow_tag_subset=True,
                                           fixed_source_points=doom_fixed_points(special[""]),
                                           fixed_target_points=fixed_points)
                    else:
                        lod = transfer_lod(special[""], stock, stance, allow_tag_subset=True)
                    special[suffix] = constrain_edges(stock, lod, first, stop,
                                                     fixed_rest_points=fixed_points, **seam_constraints)
                elif model == "doom":
                    from torso_motion import approved_doom
                    special[suffix] = approved_doom(stock, stance, first, stop)
                else:
                    from bake_articulated_motion import bake
                    track = json.loads(Path(__file__).with_name(f"retarget_{model}.json").read_bytes())
                    offensive_interval = track["frame_msec"]
                    special[suffix] = bake(stock, stance, first, stop, track, **seam_constraints)
            if model in ("lucy", "xaero"):
                from repair_taunt_edges import constrain_edges
                special[suffix] = constrain_edges(stock, special[suffix], starts[6], starts[TORSO_STAND + 1] + 1,
                                                  temporal_weight=.85, face_floor=.60)
            banks = []
            for stance in range(TORSO_STAND, last_stance + 1):
                frame = starts[stance]
                clips = []
                for name in CLIPS:
                    if name == "offensive" and suffix in special:
                        clips.append(special[suffix])
                        continue
                    pose = factories[name](stock, frame, starts[last_stance]) if name in factories else recipe.pose
                    clips.append(author_clip(stock, name, frame, recipe.KEYS[name], pose))
                banks.append(clips)
            compiled, ranges = compile_clips(stock, banks[0], gauntlet_clips=banks[1] if factories else None)
            if model in ("anarki", "slash"):
                from local_finger_taunts import extend_finger
                offensive = ranges["offensive"]
                compiled = extend_finger(compiled, stock, starts[TORSO_STAND],
                                         offensive["first"], offensive["count"], model)
        except (KeyError, BadZipFile, ValueError) as error:
            if not suffix:
                raise
            report[suffix] = {"fallback": str(error)}
            continue
        binding = f"ova-taunt-v1:{entry.CRC:08x}:{entry.file_size}".encode("ascii")
        if model == "doom":
            from torso_motion import fit_doom_torso
            offensive = ranges["offensive"]
            if not suffix:
                doom_reference = compiled
            compiled = fit_doom_torso(compiled, doom_reference, offensive["first"], offensive["count"], suffix)
        members.append((f"{cache_root}/upper_taunt{suffix}.md3", compiled, binding))
        if not suffix:
            try:
                guarded = model in ("doom", "lucy", "xaero") or model in OFFENSIVE_CALIBRATION
                if model == "doom":
                    from torso_motion import doom_hq_vertices, doom_hq_edge_plan
                    offensive = ranges["offensive"]
                    vertex_factory = doom_hq_vertices(doom_reference, offensive["first"], offensive["count"])
                    stances = starts[TORSO_STAND:TORSO_STAND + 2]
                    edge_plan = doom_hq_edge_plan(doom_reference, stock, stances, vertex_factory)
                    _, hq = generate(doom_reference, vertex_factory=vertex_factory, edge_plan=edge_plan)
                    hq = fit_doom_torso(hq, doom_reference, offensive["first"], offensive["count"], "_hq")
                    report["hq_join"] = {
                        "edges": [[list(pair) for pair in pairs] for pairs in edge_plan],
                        "stances": stances,
                    }
                else:
                    _, hq = generate(compiled, sparse=model in SPARSE_OFFENSIVE_HQ,
                                     guard_animation="continuous" if guarded else False)
            except ValueError as error:
                report["hq"] = {"fallback": str(error)}
            else:
                members.append((f"{cache_root}/upper_taunt_hq.md3", hq, binding))
            version = 3 if factories else 2
            manifest = f"OVA_TAUNT_{version}\n" + "".join(
                f"{name} {ranges[name]['first']} {ranges[name]['count']} {offensive_interval if name == 'offensive' and special else clip_interval(ranges[name]['count'])}\n"
                for name in CLIPS
            )
            members.append((f"{cache_root}/upper_taunt.cfg", manifest.encode("ascii"), binding))
        report[suffix or "primary"] = {
            "stock_sha256": expected, "compiled_sha256": sha256(compiled).hexdigest(), "clips": ranges,
        }
    if model == "bones":
        compiled = next((raw for path, raw, _ in members if path.endswith("/upper_taunt_1.md3")), None)
        for part in ("head", "lower", "upper"):
            name = f"{part}_2.md3"
            if f"{stock_root}/{name}" in source.NameToInfo:
                continue
            try:
                entry = source.getinfo(f"{stock_root}/{part}_1.md3")
                original = load_model(read_entry(source, entry))
                lods = [original]
                if part == "upper" and compiled:
                    lods.append(load_model(compiled))
                mappings = [reduce_surface(surfaces, .65, set())
                            for surfaces in zip(*(lod.surfaces for lod in lods), strict=True)]
                counts = [sum(len(surface[2]) for surface in original.surfaces),
                          sum(len(faces) for _, faces in mappings)]
                require(0 < counts[1] < counts[0], f"No safe triangle reduction for {name}")
                payloads = [encode_model(lod, mappings) for lod in lods]
            except (KeyError, BadZipFile, ValueError) as error:
                report[name] = {"fallback": str(error)}
                continue
            binding = f"ova-ql-lod-v1:{entry.CRC:08x}:{entry.file_size}".encode("ascii")
            members.append((f"ova/ql/lods/bones/{name}", payloads[0], binding))
            if len(payloads) == 2:
                members.append(("ova/ql/lods/bones/upper_taunt_2.md3", payloads[1], binding))
            report[name] = {"triangles": counts}
    return report, members


def main(default_models=tuple(RECIPES)):
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path, help="Local Steam installation")
    parser.add_argument("profile", type=Path, help="Private offline OVA profile")
    parser.add_argument("--model", choices=RECIPES, action="append")
    args = parser.parse_args()
    with cache_lock(args.profile / "cache/ova/ql"):
        prepare(args.installation, args.profile, sorted(set(args.model or default_models)))


def build_taunt(source_path, model):
    try:
        with ZipFile(source_path) as source:
            detail, members = bake_model(source, model, RECIPES[model])
    except (KeyError, BadZipFile, ValueError) as error:
        return [], {"fallback": str(error)}
    return members, detail


def prepare(installation, profile, models, *, cache_dir=None, report=lambda *_: None, executor=None, workers=1):
    output = (cache_dir or profile / "cache/ova/ql") / "taunts-v1.pk3"
    source_path = installation / "baseq3/pak00.pk3"
    identity = source_identity(source_path)
    location = Path(__file__).parent
    common = tool_inputs(__file__, *(location / name for name in (
        "author_oa_taunt_model.py", "prepare_hq_models.py", "prepare_taunt_model.py",
        "prepare_local_hq.py", "reduce_player_md3.py")))
    with ZipFile(source_path) as source:
        def jobs():
            for model in models:
                report("checking", model)
                recipe = RECIPES[model]
                root = f"models/players/{model}"
                files = [f"{root}/animation.cfg", *(f"{root}/upper{suffix}.md3" for suffix in recipe.STOCK_DIGESTS)]
                if model == "bones":
                    files += [f"{root}/{part}_{level}.md3" for part in ("head", "lower", "upper") for level in (1, 2)]
                specific = [recipe.__file__]
                if getattr(recipe, "LOCAL_BAKER", None):
                    files += [f"{root}/{part}{suffix}.md3" for part in ("lower", "head") for suffix in recipe.STOCK_DIGESTS]
                    specific += [location / name for name in recipe.LOCAL_INPUTS]
                if model in ("bones", "orbb", "tankjr"):
                    files += [f"{root}/{part}{suffix}.md3" for part in ("lower", "head") for suffix in recipe.STOCK_DIGESTS]
                    specific += [location / name for name in ("author_local_offensive.py",
                                 "md3_articulation.py", "md3_motion_bind.py", "rigid_motion.py",
                                 "author_local_come_here.py", "audit_md3_motion.py")]
                if model in ("lucy", "xaero"):
                    files += [f"{root}/lower.md3", f"{root}/head.md3"]
                    specific += [location / name for name in ("approved_come_here.py",
                        "come_here_controls.json", "repair_taunt_edges.py", "taunt_lod_transfer.py", "approved_articulated_motion.py",
                        "md3_articulation.py", "rigid_motion.py", "author_local_come_here.py")]
                if model == "doom":
                    specific += [location / name for name in ("torso_motion.py","torso_motion_reference.json",
                                "repair_taunt_edges.py","taunt_lod_transfer.py","approved_articulated_motion.py",
                                "articulated_offensive_motion.py","md3_articulation.py","taunt_choreography.py",
                                "md3_motion_bind.py","rigid_motion.py")]
                if model in RETARGETED_MODELS:
                    specific += [location / name for name in ("bake_articulated_motion.py", f"retarget_{model}.json",
                                "repair_taunt_edges.py", "taunt_lod_transfer.py", "rigid_motion.py")]
                if model == "major":
                    specific.append(location / "author_major_taunts.py")
                if model in ("anarki", "slash"):
                    specific.append(location / "local_finger_taunts.py")
                inputs = {"model": model, "clips": list(CLIPS), "sources": source_inputs(source, files),
                          "generator": {**common, **tool_inputs(*specific)}}

                yield model, inputs, partial(build_taunt, source_path, model)

        def validate_source():
            require(source_identity(source_path) == identity, "Local source changed during export")

        def previous_inputs(inputs):
            # Weapon-only LOD changes leave the existing body and gesture caches valid.
            for author, hq, reducer in (
                ('4e033454894434ed8f35ea55c0a5bea0b93a50cda38605f143dcd58473f8b64d', 'a76af83baef2f50d4e4c260373b0fe2a078e7a9a2a94492bf37173c95a2323e4', '508e9a360e54770f8e1c7da756f730b50829c9c5892104dea65b04cd2619daf1'),
                ('66dd3fe078aa7fa50a22631c30f4670fb971aa42372ae6879d296a0df7a6c168', '14829244edcbca390838678b291552b98be58e1e3121cbbc3e0da40e418d4eea', '508e9a360e54770f8e1c7da756f730b50829c9c5892104dea65b04cd2619daf1'),
                ('66dd3fe078aa7fa50a22631c30f4670fb971aa42372ae6879d296a0df7a6c168', 'ff8485292fe25442c9da9bb1510e77bdc058e26aae156e44ea2e52bdee4fdb72', '508e9a360e54770f8e1c7da756f730b50829c9c5892104dea65b04cd2619daf1'),
                ("b1cad7934bd1cdd6826e14ec7b04dc8d9c468e85923da675b90f1899935284e6",
                 "bc781c6a12388c5ced87568d7e17d67d8cbffc5554d55f1e597f1a1795a44142",
                 "75bf0bf220ea4c4649bd8cd0832b637755758255235b82958edbe4e9afd60be8"),
                ("772c814886213faed0257725a4058eca57f266572d2933ea8294d43a542974b9",
                 "aa73895e04be0fe45b0b4e9bcb39b0c37adf428bb6c357e8cf765d3ee56f38b7",
                 "8fee2eb61e06a4893456e08e6f6bf9b162fdeb5f28afdbe63df5629d7f2353cd"),
            ):
                yield {**inputs, "generator": {**inputs["generator"], Path(__file__).name: author,
                                               "prepare_local_hq.py": hq, "reduce_player_md3.py": reducer}}
            # Dispatch changed, but the model recipes and generated members did not.
            for author, hq in (
                ("b82ebf44a99d5f433a02f02fab1e6c06c1b3ea157b865d4c38289aaba7c90c1a",
                 "72bfb8b4194f4736b1ad5c7737ad828e05537ce49a07a3b84b4c893cfeec106b"),
                ("cab3faf732d7e3a6052edb09f9fea09298fdbcc33e577f090c28ebbe740e8e58",
                 "330720a1836210a8fe479dabf717bbcc26732326589168b8e1c35e99cb58c916"),
                ("6f28a95a5c51c69e8c67a2591986e40bc6bcacdf92dbaccd1a1327292924d4cc",
                 "b6b252e4c7699f22da85ee1c2e2c637af1936e5cc4bb65094fc082a00b8361d5"),
                ("459b42ccd16c8277e4c6adafa9f7e0cb3f2cf9dff03dd8c389d9222a03dda857",
                 "74d982ed8b1f47877a34b255c02af2e2184e7bc4aa48d40c5926139aba601ae6"),
            ):
                yield {**inputs, "generator": {**inputs["generator"], Path(__file__).name: author,
                                               "prepare_local_hq.py": hq}}
            if inputs["model"] == "doom":
                return
            # Stock HQ preparation now consumes the already validated Doom clip.
            # Previous tools emit the same taunt bytes with either checkout convention.
            for author, hq in (
                ("c76292b24364cd8abd5eb82d87cd2fdeab5018458299c3d944cbab358cfcd556",
                 "5ad2f5e0c4b4b1db5f0626078bb9fc353fa8c647adb038f9fb1ebbd9020d6cc4"),
                ("37d1f828cacf20dae027fa6924d137fb1909e51d09a4cc1a6a4e5921833bb5a4",
                 "ae778b2cd731baeb4bf7ca8825419422bf61f83cf74dc0a1164e262a4f7da3e9"),
            ):
                yield {**inputs, "generator": {**inputs["generator"], Path(__file__).name: author,
                                               "prepare_local_hq.py": hq}}
            if inputs["model"] in ("anarki", "slash", "lucy", "xaero"):
                return
            # The previous helper took no fixed-point input. Both checkout
            # variants yield identical meshes for every other model.
            versions = (
                ("50e3d86c675de38bbe04bb427296b9db3cc294f91ab36dfdc01205cf63dbaba5",
                 "697d111ff4ce6c6b5d9e7f85157b9bdd50fe1db4cdca65510cf2fc3d361638c6"),
                ("dd7f0f2966c7fef89c9d7f1f968f429112ebfdc6cc523d04801d4d78f44dae6b",
                 "9050e1054409c3e4fb32cba2421ab33e05f84c8edadb5f8dc3708f60516285bf"),
                ("7aec71f8d9ada585e4071cde3e553b1290e428965ae31829a5a04a989d9ad232",
                 "158062c7959390a13a239f490c13f134604a522cdc3382a3c9d2bec9fac6502f"),
                ("27d4057dc699f591da3a3c1ba0b068bb168c2222f5d73156c04ce877c855e92e",
                 "121d460337ae66f74a5be00f07da746d25758af2dc906e4be97067c8f46c5733"),
            )
            for author, repair in versions:
                generator = {**inputs["generator"], Path(__file__).name: author}
                if "repair_taunt_edges.py" in generator:
                    generator["repair_taunt_edges.py"] = repair
                yield {**inputs, "generator": generator}

        result = cache_package(output, CACHE_MANIFEST, jobs(), validate_source, report,
                               previous_inputs=previous_inputs, executor=executor, workers=workers)
        print(json.dumps(result, indent=2))
        return result


if __name__ == "__main__":
    main()
