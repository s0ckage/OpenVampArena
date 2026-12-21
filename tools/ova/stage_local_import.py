#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage the public client's local import recipes, without source or generated game assets."""

from argparse import ArgumentParser
from hashlib import file_digest, sha256
from pathlib import Path
from shutil import copyfile


CLIENT_ASSET_ROOT = "runtime/local-assets/"

# Python sources and OVA-authored motion recipes needed by the offline generator.
# Enumerating them keeps local references, caches and extracted models outside the archive.
RECIPES = """
approved_come_here.py
approved_articulated_motion.py
audit_md3_motion.py
author_local_come_here.py
author_major_taunts.py
author_oa_taunt_model.py
author_motion_profile_01.py
author_local_articulated.py
author_motion_profile_02.py
author_motion_profile_03.py
author_motion_profile_04.py
author_motion_profile_05.py
author_motion_profile_06.py
author_motion_profile_07.py
author_motion_profile_08.py
author_motion_profile_09.py
author_motion_profile_10.py
author_motion_profile_11.py
author_motion_profile_12.py
author_motion_profile_13.py
author_motion_profile_14.py
author_motion_profile_15.py
author_motion_profile_16.py
author_motion_profile_17.py
author_motion_profile_18.py
author_motion_profile_19.py
author_motion_profile_20.py
author_motion_profile_21.py
author_local_offensive.py
author_motion_profile_22.py
author_local_taunts.py
author_motion_profile_23.py
author_motion_profile_24.py
author_motion_profile_25.py
bake_articulated_motion.py
ARTICULATED_MOTION_PROVENANCE.md
come_here_controls.json
torso_motion_reference.json
torso_motion.py
articulated_offensive_motion.py
md3_articulation.py
md3_clips.py
md3_motion_bind.py
prepare_hq_models.py
prepare_local_maps.py
prepare_local_hq.py
prepare_local_assets.py
prepare_ql_weapon_materials.py
audit_map_resources.py
prepare_taunt_model.py
local_asset_cache.py
local_finger_taunts.py
local_map_layout.json
reduce_player_md3.py
references/torso-motion-reference.md3
repair_taunt_edges.py
retarget_anarki.json
retarget_biker.json
retarget_bitterman.json
retarget_crash.json
retarget_grunt.json
retarget_hunter.json
retarget_james.json
retarget_janet.json
retarget_klesk.json
retarget_major.json
retarget_mynx.json
retarget_ranger.json
retarget_razor.json
retarget_santa.json
retarget_sarge.json
retarget_slash.json
retarget_sorlag.json
retarget_uriel.json
retarget_visor.json
rigid_motion.py
taunt_choreography.py
taunt_lod_transfer.py
""".split()

# File names and SHA-256 digests of the reviewed, licensed CPython distribution.
PYTHON_TREE_SHA256 = "c4d8a21d0a1a288335e3a7fa04d7c1d589f49d56c2fd2e99fe30410f3b7825a1"


def stage(destination, python=None):
    source = Path(__file__).resolve().parent
    tools = destination / CLIENT_ASSET_ROOT
    from author_local_taunts import RECIPES as model_recipes
    required = {name for recipe in model_recipes.values() for name in getattr(recipe, "LOCAL_INPUTS", ())}
    if missing := required.difference(RECIPES):
        raise ValueError(f"Missing generator recipe inputs: {sorted(missing)}")
    entries = [(source / name, tools / name) for name in RECIPES]
    if python is not None:
        signature = sha256()
        runtime = sorted((p for p in python.rglob("*") if p.is_file()),
                         key=lambda p: p.relative_to(python).as_posix())
        for path in runtime:
            name = path.relative_to(python).as_posix()
            with path.open("rb") as stream:
                signature.update(name.encode() + b"\x00" + file_digest(stream, "sha256").digest())
            entries.append((path, destination / "runtime/python" / name))
        if signature.hexdigest() != PYTHON_TREE_SHA256:
            raise ValueError("Bundled Python distribution does not match the reviewed tree")
    if tools.exists() or (python is not None and (destination / "runtime/python").exists()):
        raise FileExistsError(f"Stage into a fresh client tree: {destination}")
    for src, dst in entries:
        dst.parent.mkdir(parents=True, exist_ok=True)
        copyfile(src, dst)


def verify(destination):
    source = Path(__file__).resolve().parent
    tools = destination / CLIENT_ASSET_ROOT
    for name in RECIPES:
        staged = tools / name
        if not staged.is_file() or staged.read_bytes() != (source / name).read_bytes():
            raise ValueError(f"Missing or mismatched local import recipe: {name}")


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--windows-python", type=Path)
    action.add_argument("--verify", action="store_true", help="Compare a staged recipe set against this source tree")
    args = parser.parse_args()
    if args.verify:
        verify(args.destination)
    else:
        stage(args.destination, args.windows_python)
