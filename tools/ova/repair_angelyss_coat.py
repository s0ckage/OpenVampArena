# SPDX-License-Identifier: GPL-2.0-or-later
"""Regenerate the Angelyss LOD 1 Offensive coat correction from the OA rig.

Run with Blender 3.6, using the media from the fff31a63 client as input.
Writes a replacement integrated-taunts PK3 for private package staging.
"""
from argparse import ArgumentParser
from collections import defaultdict
from hashlib import sha256
from pathlib import Path
import sys
from zipfile import ZipFile
import zlib

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
from author_angelyss_challenge import MODEL_INPUTS, STOCK_SHA, bake_clearance
from author_oa_integrated_taunts import frame_points, point_positions
from author_oa_taunt_model import VERTEX, samples
from author_smarine_taunts import arm_transforms, choreography
from oa_integrated_rig import bind_original_pose
from prepare_hq_models import load_model, require
from prepare_integrated_taunts import ENTRY, TAG_FLOATS, pack_pose
from prepare_player_lods import Atlas
from prepare_taunt_model import surface_sections
from rigged_md3 import bind_lod_skin_weights, remap_frame_skin_weights
from smarine_reference_rig import retarget


STEM = "models/players/angelyss/lower_1"
LOD_SHA = "386b81a1a7a4128e4b1c13ee403ba49a98be5d49c7211bf29f04a76ea867630f"
ATLAS_SHA = "a9223420538df981f877a64cc119c73c5a86e962bf834d31eac0be853fa63227"
BIND_FRAME = 181
CROUCH_WALK = range(93, 101)
COAT_SURFACE = 1
COAT_SEAM = (283, 286, 287, 290)


def coat_binding(lod, weights):
    surface = lod.surfaces[COAT_SURFACE]
    require(surface_sections(surface)[0] == b"l_clothes", "Unexpected coat surface")
    points = [tuple(point) for point in point_positions(frame_points(surface, BIND_FRAME))]
    seam = {points[i] for i in COAT_SEAM}
    neighbors = {points[i] for face in surface[2] if seam.intersection(points[i] for i in face) for i in face}
    shared = defaultdict(float)
    for point in sorted(seam):
        for bone, weight in weights[point].items():
            shared[bone] += weight / len(seam)
    # The seam joins vertices with different right-thigh and pelvis influences.
    # Smooth their source weights across the seam and fade across one face ring.
    corrected = weights.copy()
    for point in sorted(neighbors):
        amount = .35 if point in seam else .35 * .35
        previous = weights[point]
        corrected[point] = {
            bone: previous.get(bone, 0.) * (1. - amount) + shared.get(bone, 0.) * amount
            for bone in sorted(previous.keys() | shared.keys())
        }
    return corrected, [i for i, point in enumerate(points) if point in neighbors]


def bake_coat(rig_path, primary, lod):
    _, rig_hash, meshes = MODEL_INPUTS["angelyss"]
    require(sha256(rig_path.read_bytes()).hexdigest() == rig_hash, "Unexpected Angelyss source rig")
    bpy.ops.wm.open_mainfile(filepath=str(rig_path), use_scripts=False)
    rig = bpy.data.objects["MainArmature"]
    rig.animation_data.action = bpy.data.actions["StandardAnim"]
    scene = bpy.context.scene
    scene.frame_set(BIND_FRAME + 1)
    reference = bind_original_pose(rig, primary, BIND_FRAME, meshes)
    weights, _ = bind_lod_skin_weights(primary, lod, BIND_FRAME, reference.weights)
    corrected, vertices = coat_binding(lod, weights)
    motion = [arm_transforms(key) for key in samples(choreography["offensive"])]
    poses = {}
    for frame in CROUCH_WALK:
        scene.frame_set(frame + 1)
        source = bind_original_pose(rig, primary, frame, meshes)
        transforms, _, _ = retarget(source, reference, motion, arm_clearance="angelyss")
        weights = remap_frame_skin_weights(lod, BIND_FRAME, frame, corrected)
        poses[frame] = load_model(bake_clearance(lod, frame, weights, transforms))
        print(f"Angelyss LOD 1 coat pose {frame}", flush=True)
    return poses, vertices


def replace_coat(stock, lod, original, poses, vertices):
    atlas = Atlas(stock, original, lod)
    samples = atlas.offensive_samples
    preceding_vertices = sum(surface[0][5] for surface in lod.surfaces[:COAT_SURFACE])
    surface_vertices = lod.surfaces[COAT_SURFACE][0][5]
    start = (TAG_FLOATS + VERTEX.size * preceding_vertices) * samples
    lane_width = surface_vertices * samples
    payload_start = atlas.index[0][2]
    index_start = payload_start - len(atlas.index) * ENTRY.size
    end = payload_start
    entries, blocks = [], []
    replaced = set()
    vertex_set = set(vertices)
    for frame, gesture, offset, length in atlas.index:
        block = original[offset:offset + length]
        if gesture == 0 and frame in poses:
            raw = bytearray(atlas.decode(gesture, offset, length))
            authored = pack_pose(lod, frame, poses[frame], samples + 2)
            xyz = surface_sections(poses[frame].surfaces[COAT_SURFACE])[3]
            for index, coordinates in enumerate(VERTEX.iter_unpack(xyz)):
                if index % surface_vertices in vertex_set:
                    require(all(atlas.header[10 + axis] <= value / 64. <= atlas.header[13 + axis]
                                for axis, value in enumerate(coordinates[:3])),
                            "Coat patch exceeds existing animation bounds")
            for lane in range(VERTEX.size):
                for vertex in vertices:
                    begin = start + lane * lane_width + vertex * samples
                    raw[begin:begin + samples] = authored[begin:begin + samples]
            compressor = zlib.compressobj(6, zlib.DEFLATED, -15)
            block = compressor.compress(raw) + compressor.flush()
            replaced.add(frame)
        entries.append(ENTRY.pack(frame, gesture, end, len(block)))
        blocks.append(block)
        end += len(block)
    require(replaced == set(CROUCH_WALK), "Incomplete crouch-walk frames in input atlas")
    result = original[:index_start] + b"".join(entries + blocks)
    Atlas(stock, result, lod)
    return result


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--rig", type=Path, required=True)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    require(not args.output.exists(), "Output already exists")
    stock_path = args.assets / "baseoa/pak6-patch088.pk3"
    require(sha256(stock_path.read_bytes()).hexdigest() == STOCK_SHA, "Unexpected OpenArena stock package")
    with ZipFile(stock_path) as archive:
        stock = archive.read(STEM + ".md3")
        primary = load_model(archive.read("models/players/angelyss/lower.md3"))
    require(sha256(stock).hexdigest() == LOD_SHA, "Unexpected Angelyss LOD 1")
    lod = load_model(stock)
    media = args.assets / "openvamparena/zzz_ova_integrated_taunts.pk3"
    with ZipFile(media) as before:
        original = before.read(STEM + ".ovat")
        require(sha256(original).hexdigest() == ATLAS_SHA, "Unexpected Angelyss LOD 1 atlas")
        poses, vertices = bake_coat(args.rig, primary, lod)
        patched = replace_coat(stock, lod, original, poses, vertices)
        with ZipFile(args.output, "x") as after:
            for member in before.infolist():
                content = patched if member.filename == STEM + ".ovat" else before.read(member)
                after.writestr(member, content)
    print("Angelyss LOD 1 atlas SHA-256", sha256(patched).hexdigest(), flush=True)


if __name__ == "__main__":
    main()
