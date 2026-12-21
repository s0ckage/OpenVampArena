#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake Beret's OpenArena upper-body gestures and twist in Blender."""

from collections import defaultdict
from hashlib import sha256
import math
from pathlib import Path
import sys

import bpy
from mathutils import Euler, Vector
from mathutils.kdtree import KDTree

sys.path.insert(0, str(Path(__file__).resolve().parent))

from author_oa_taunt_model import IDENTITY, TAG, VERTEX, export_model, rotate, rotation, smooth, surface_sections
from prepare_hq_models import require
from rigged_md3 import skin_pose, solve_leg, translation


# Torso, weapon arm and free arm roll/pitch/yaw.
KEYS = {
    # Two sharp outward chops, the second with a forward shoulder drive.
    "offensive": [
        (0, IDENTITY), (6, (-4, -6, 10, 3, 6, -5, 18, -41, -8)),
        (11, (7, 10, -15, -5, 9, 9, -12, -16, 48)),
        (17, (-6, -7, 12, 4, 1, -6, 27, -45, -14)),
        (23, (9, 15, -20, -6, 10, 13, -18, -21, 54)),
        (30, (5, 7, -11, -2, 7, 6, -8, -13, 32)), (40, IDENTITY),
    ],
    # Keep the weapon shouldered while the free arm signals stop.
    "defensive": [
        (0, IDENTITY), (7, (3, -6, 9, -6, 4, 2, 28, -23, -8)),
        (14, (7, -11, 14, -13, 12, 4, 48, -63, -26)),
        (25, (7, -11, 14, -13, 12, 4, 48, -63, -26)),
        (34, (4, -5, 8, -6, 7, 2, 24, -27, -11)), (43, IDENTITY),
    ],
    # A deliberately exaggerated salute, a dismissive turn and a drop.
    "mockery": [
        (0, IDENTITY), (6, (0, -5, 5, 1, 4, -3, 20, -37, -16)),
        (13, (-5, 11, 11, 3, 9, -4, 46, -87, -33)),
        (21, (-7, 15, 21, 5, 9, -7, 48, -83, -30)),
        (27, (8, -5, -18, -6, 3, 9, 33, -45, 33)),
        (33, (5, -3, -8, -4, 2, 4, 16, -13, 20)), (42, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    shoulder = (-2.4, -6.2 if y < 0 else 6.0, 13.0)
    arm = smooth((abs(y) - 5.3) / 3.6) * smooth((17.1 - z) / 4.3)
    if attachment:
        arm = 1.0 if attachment == b"tag_weapon" else 0.0
    limb = rotation(angles[3:6] if y < 0 else angles[6:9], arm)
    body = rotation(angles[:3], smooth((z + 2.0) / 11.0))
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, limb), shoulder))
    return rotate(displaced, body), limb, body


ZERO = (0, 0, 0)
UPPER_IDLE = 153
RIG_SHA256 = "1f4097acc9b5e3db023755b18e622d9df2b5e0642b8d44707e56cd77ad79ed41"
ARM_BONES = ("Bras.001_L.001", "Bone.001_L.002", "Bone.001_L.003")


def twist(chest=ZERO, wrist=ZERO, head=ZERO):
    return chest + wrist + head


# Turn through the chest, sweep the free hand across the eyeline, and
# reverse the sweep on the opposite beat. The weapon stays in its stock grip.
KEYS["dance"] = [
    (0, twist()),
    (6, twist(chest=(4,-3,-8), wrist=(.2,4.5,4.25), head=(-3,1,3))),
    (12, twist(chest=(6,-4,11), wrist=(.7,11.7,10.4), head=(-4,-3,-7))),
    (15, twist(chest=(6,-4,11), wrist=(.7,11.7,10.4), head=(-4,-3,-7))),
    (21, twist(chest=(-6,4,-17), wrist=(2.0,6.7,10.25), head=(5,-2,13))),
    (25, twist(chest=(-8,3,-15), wrist=(1.5,6.05,9.5), head=(5,-2,10))),
    (31, twist(chest=(7,0,19), wrist=(.5,11.4,10.1), head=(-5,-3,-15))),
    (35, twist(chest=(6,1,16), wrist=(.45,11.05,9.85), head=(-5,-2,-12))),
    (37, twist(chest=(5,1,13), wrist=(.5,7.8,7.3), head=(-4,-2,-9))),
    (40, twist(chest=(2,1,7), wrist=(.4,4.05,4.7), head=(-2,0,-5))),
    (42, twist(chest=(1,0,3), wrist=(.2,1.75,2.1), head=(0,0,-2))),
    (45, twist()),
]


def pivot(angles, center):
    matrix = Euler(tuple(math.radians(value) for value in angles)).to_matrix().to_4x4()
    return translation(center) @ matrix @ translation(-Vector(center))


def bind_dance_upper(stock, *, refinement=None):
    # The released upper idle is frame 154 in the original Blender rig.
    bpy.context.scene.frame_set(154)
    graph = bpy.context.evaluated_depsgraph_get()
    armature = bpy.data.objects["Armature"].evaluated_get(graph)
    bones = armature.pose.bones
    shoulder, elbow, wrist = (armature.matrix_world @ bones[name].head for name in ARM_BONES)
    stride = stock.header[5] * TAG.size
    tags = {tag[0].partition(b"\0")[0]: tag[1:4] for tag in TAG.iter_unpack(
        stock.tags[UPPER_IDLE*stride:(UPPER_IDLE+1)*stride])}

    bindings = defaultdict(list)
    for surface in stock.surfaces:
        name, _, _, stream, _ = surface_sections(surface)
        original = bpy.data.objects[name.decode("ascii")]
        posed = original.evaluated_get(graph)
        require(len(original.data.vertices)==len(posed.data.vertices),f"{name!r}: modified rig topology")
        tree = KDTree(len(posed.data.vertices))
        for vertex in posed.data.vertices:
            tree.insert(posed.matrix_world @ vertex.co, vertex.index)
        tree.balance()
        stride = surface[0][5] * VERTEX.size
        unique = {tuple(value/64 for value in row[:3]) for row in VERTEX.iter_unpack(
            stream[UPPER_IDLE*stride:(UPPER_IDLE+1)*stride])}
        for point in sorted(unique):
            _, index, distance = tree.find(Vector(point))
            require(distance < .045, f"{name!r} diverges from the released mesh at {point}")
            weights = defaultdict(float)
            for group in original.data.vertices[index].groups:
                joint = original.vertex_groups[group.group].name
                if joint not in bones or not group.weight:
                    continue
                if joint == ARM_BONES[0]:
                    target = "arm"
                elif joint.startswith("Bone.001_L."):
                    target = "forearm"
                elif joint == "Vertebrale1" or joint in ("Bone.001", "Bone.005"):
                    target = "waist"
                else:
                    target = "chest"
                weights[target] += group.weight
            mass = sum(weights.values())
            require(mass > 0, f"{name!r} has an unbound vertex at {point}")
            bindings[point].append({joint:weight/mass for joint,weight in weights.items()})

    weights, mobility = {}, {}
    for point, rows in bindings.items():
        # MD3 splits a position at texture seams. Reuse one skin binding
        # across those copies so the boundary remains closed in motion.
        joints = sorted({joint for row in rows for joint in row})
        row = {joint:sum(part.get(joint,0.0) for part in rows)/len(rows) for joint in joints}
        weights[point] = row
        mobility[point] = max(4*value*(1-value) for value in row.values())

    def transforms(key):
        chest = pivot(key[:3], (0,0,2.2))
        arm,forearm,_ = solve_leg(shoulder,elbow,wrist,Vector(ZERO),Vector(key[3:6]))
        return {"waist":translation(ZERO),"chest":chest,"arm":chest@arm,"forearm":chest@forearm,
                b"tag_head":chest@pivot(key[6:9],tags[b"tag_head"]),b"tag_weapon":chest}

    return (refinement or skin_pose)(stock,UPPER_IDLE,weights,transforms,mobility)


if __name__ == "__main__":
    rig = Path(bpy.data.filepath)
    require(rig.is_file() and sha256(rig.read_bytes()).hexdigest()==RIG_SHA256,
            "Load the pinned OpenArena Beret 19-3f-anim.blend before export")
    export_model("beret", UPPER_IDLE, 172, (b"tag_weapon", b"tag_head"), ("",), KEYS, pose,
                 pose_factories={"dance": bind_dance_upper},
                 argv=sys.argv[sys.argv.index("--")+1:])
