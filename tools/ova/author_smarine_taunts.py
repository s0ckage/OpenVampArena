#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake four upper-body OpenArena SMarine gestures with Blender 3.6.23."""

from argparse import ArgumentParser
from collections import defaultdict
from hashlib import sha256
import json
import math
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

import bpy
from mathutils import Euler, Matrix, Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))

from author_oa_taunt_model import author_clip, clip_interval, smooth, VERTEX
from prepare_hq_models import load_model, require, write_entry
from prepare_taunt_model import CLIPS, compile_clips, surface_sections
from rigged_md3 import bind_uv_weights, correct_joints, surface_constraints, translation

STOCK_PACKAGE = "3b78aa386ecc2ff98c1af0d468f4e54dc2b290968f8eed44a0c5d3a2094c41a8"
RIG_SHA256 = "daf502f9cd6d1a16b34e8c2829b6125a669841ec7b349b3731b91012a5d7319a"
UPPER_IDLE_FRAME = 82

ID = Matrix.Identity(3)
ZERO = (0, 0, 0)


def pose(*, spine=ZERO, reach=ZERO, swivel=0, wrist=ZERO, head=ZERO, weapon=ZERO, claw=ZERO, shoulder=ZERO):
    return spine + reach + wrist + head + weapon + (swivel,) + claw + shoulder


idle = pose()

# Reach offsets are local to the torso. Keep the free claw readable against
# open space and use the gun arm as a counterweight to the torso.
point_forward = pose(spine=(-5, -5, -8), reach=(17.4, 3, 16), swivel=-28,
                     wrist=(-10, -4, 3), head=(0, -3, 5), weapon=(0, 13, -11),
                     claw=(.99, .14, 0), shoulder=(1.15, -.15, .85))
# Extend the opening reach across the collar while keeping the claw at
# the height of the earlier sweep.
throat_across = pose(spine=(-1, 8, -7), reach=(5.01, -12.48, 14.8), swivel=-2,
                     wrist=(12.58, 3.15, -12.70), head=(0, -20, 3), weapon=(0, 2, -7),
                     claw=(.31, -.95, -.03), shoulder=(2.55, -3.55, -.65))
throat_center = pose(spine=(-1, 8, -3), reach=(3.6, -1.8, 14.7), swivel=-18,
                     wrist=(-5, 9, 3), head=(0, -20, 0), weapon=(0, 2, -7),
                     claw=(0, -1, 0), shoulder=(.75, -1.7, -.35))
throat_out = pose(spine=(-1, 8, 2), reach=(3.45, 1.05, 14.35), swivel=-34,
                  wrist=(-11, 5, -2), head=(0, -20, -2), weapon=(0, 2, -7),
                  claw=(0, -1, 0), shoulder=(.75, -1.7, -.35))

# Keep the free claw over the abdomen as the chest rises and folds.
# The first burst tips the helmet back. The last settles into a forward lean.
laugh_open = pose(spine=(-3, -15, 2), reach=(7.55, -5.6, 4.7), swivel=-22,
                  wrist=(9, -5, -2), head=(-1, -17, 0), weapon=(1, 14, -4),
                  claw=(-.20, -.97, -.12), shoulder=(0, 0, .9))
laugh_drop = pose(spine=(1, 5, -1), reach=(7.55, -5.6, 4.7), swivel=-24,
                  wrist=(9, -5, -2), head=(0, -2, 1), weapon=(1, 1, -4),
                  claw=(-.20, -.97, -.12))
laugh_rebound = pose(spine=(-2, -10, 0), reach=(7.55, -5.6, 4.7), swivel=-22,
                     wrist=(9, -5, -2), head=(0, -11, 0), weapon=(1, 10, -4),
                     claw=(-.20, -.97, -.12), shoulder=(0, 0, .7))
laugh_fold = pose(spine=(4, 20, 2), reach=(7.55, -5.6, 4.7), swivel=-25,
                  wrist=(9, -5, -2), head=(0, 7, -1), weapon=(1, 5, -4),
                  claw=(-.20, -.97, -.12))
laugh_release = pose(spine=(2, 8, 1), reach=(4.7, -2.2, 2.8), swivel=-14,
                     wrist=(4, -3, -1), head=(0, 1, 0), weapon=(0, 3, -2))


# A held disco point and a pair of syncopated shoulder dips. Wind the torso
# in the direction opposite the raised claw before beginning the repeat.
disco_high = pose(spine=(-15, -9, 16), reach=(4, 13, 31), swivel=-56,
                  wrist=(-9, -5, 10), head=(11, -12, 22), weapon=(12, 18, -11),
                  claw=(.12, .46, .88))
disco_cross = pose(spine=(15, 8, -25), reach=(10, -5, 9), swivel=-16,
                   wrist=(6, 9, -9), head=(-12, 11, -16), weapon=(-14, 2, -12),
                   claw=(.52, -.78, -.34))
disco_check = pose(spine=(-3, 0, 6), reach=(6, 10, 16), swivel=-28,
                   head=(6, -3, 10), weapon=(6, 11, -7), claw=(.31, .82, .49))
disco_return = pose(spine=(8, 6, -13), reach=(6, 1, 6), swivel=-18,
                    head=(-5, 6, -8), weapon=(-7, 6, -9))

# An exaggerated salute gives the bow a separate, readable setup.
bow_salute = pose(spine=(-6, -7, 3), reach=(7, 3, 26), swivel=-44,
                  wrist=(7, -9, 7), head=(2, -6, 5), weapon=(0, 10, -13),
                  claw=(.1, -.97, .2))
bow_low = pose(spine=(8, 36, -8), reach=(1, 17.5, 13), swivel=-44,
               wrist=(6, -8, 7), head=(-4, 12, 8), weapon=(0, 4, -13))


choreography = {
    "offensive": [
        (0, idle), (8, point_forward), (15, point_forward),
        (22, throat_across), (26, throat_across), (29, throat_center),
        # Arm, chest and head settle together after the sweep.
        (32, throat_out), (44, idle),
    ],
    "defensive": [
        (0, idle), (9, laugh_open), (14, laugh_drop), (19, laugh_rebound),
        (24, laugh_drop), (28, laugh_rebound), (35, laugh_fold),
        (40, laugh_release), (44, idle),
    ],
    "dance": [
        (0, idle), (8, disco_high), (13, disco_high), (21, disco_cross),
        (27, disco_check), (34, disco_cross), (40, disco_return), (44, idle),
    ],
    "mockery": [
        (0, idle), (10, bow_salute), (15, bow_salute),
        (24, bow_low), (32, bow_low), (44, idle),
    ],
}


def angles(values):
    return Euler(tuple(math.radians(value) for value in values)).to_matrix()


def pivot(position, rotation):
    return translation(position) @ rotation.to_4x4() @ translation(-Vector(position))


def solve_free_arm(shoulder, elbow, wrist, offset, swivel):
    rest_upper, rest_lower = elbow - shoulder, wrist - elbow
    rest_axis = (wrist - shoulder).normalized()
    upper_length, lower_length = rest_upper.length, rest_lower.length
    target = wrist + offset
    aim = target - shoulder
    distance = aim.length
    require(abs(upper_length - lower_length) < distance < upper_length + lower_length,
            "SMarine wrist target exceeds arm reach")
    axis = aim / distance
    swing = rest_axis.rotation_difference(axis)

    # Carry the stock elbow plane along the wrist arc. Projecting the stock
    # upper arm onto the new axis can flip the elbow as the wrist rises.
    rest_normal = rest_upper.cross(rest_lower).normalized()
    normal = Quaternion(axis, math.radians(swivel)) @ (swing @ rest_normal)
    bend = axis.cross(normal)
    along = (upper_length**2 + distance**2 - lower_length**2) / (2 * distance)
    posed_elbow = shoulder + along * axis + math.sqrt(upper_length**2 - along**2) * bend

    def frame(segment, plane_normal):
        direction = segment.normalized()
        return Matrix((direction, plane_normal.cross(direction), plane_normal)).transposed()

    def rotate(segment, posed, joint, posed_joint):
        rotation = frame(posed, normal) @ frame(segment, rest_normal).transposed()
        return translation(posed_joint) @ rotation.to_4x4() @ translation(-joint)

    return (rotate(rest_upper, posed_elbow - shoulder, shoulder, shoulder),
            rotate(rest_lower, target - posed_elbow, elbow, posed_elbow))


def arm_transforms(values):
    root, reach, wrist, head, weapon = (values[i:i+3] for i in range(0, 15, 3))
    body = pivot(ZERO, angles(root))
    weapon_root = body @ pivot((.93,-9.09,9.93), angles(weapon))
    reach = Vector(reach)
    swivel = values[15]
    shoulder = Vector(values[19:22])
    upper, lower = ID.to_4x4(), ID.to_4x4()
    if reach.length_squared or swivel or shoulder.length_squared:
        upper, lower = solve_free_arm(Vector((1.4, 11.79, 12.9)),
                                      Vector((1.6, 14, 2.8)),
                                      Vector((2.5, 10.9, -5.7)), reach - shoulder, swivel)
    shoulder_rotation = ID.to_quaternion().slerp(upper.to_quaternion(), .6).to_matrix()
    # Move the shoulder and arm chain together while the wrist keeps its target.
    if shoulder.length_squared:
        offset = translation(shoulder)
        upper, lower = offset @ upper, offset @ lower
    else:
        offset = ID.to_4x4()
    pauldron = body @ offset @ pivot((.46, 9.47, 11.32), shoulder_rotation)
    arm = body @ upper
    forearm = body @ lower
    hand_pivot = Vector((2.5, 10.9, -5.7))
    hand = lower @ pivot(hand_pivot, angles(wrist))
    aim = Vector(values[16:19])
    if aim.length_squared:
        # Point the actual claw tip into the gesture while limiting wrist
        # correction and fading it with the interpolated direction vector.
        tip = hand.to_3x3() @ Vector((-1.4, -2.4, -5.4))
        turn = tip.rotation_difference(aim)
        if turn.angle:
            limit = min(1, math.radians(35) / turn.angle)
            turn = ID.to_quaternion().slerp(turn, limit * min(1, aim.length))
            hand = pivot(lower @ hand_pivot, turn.to_matrix()) @ hand
    hand = body @ hand
    fingers = hand @ pivot((1.7,9.8,-8.4), angles((wrist[0]*.22,wrist[1]*.35,wrist[2]*.15)))
    return {
        "Spine": body,
        "Shoulder.1_L": pauldron,
        "Arm.1_L": arm,
        "Arm.2_L": forearm,
        "Hand.1_L": hand,
        "Hand.2_L": fingers,
        "GunArm_R": weapon_root,
        "GunArm.2_R": weapon_root,
        b"tag_head": body @ pivot((2.3, 0, 10.41), angles(head)),
        b"tag_weapon": weapon_root,
    }


def joint_mobility(point):
    _, y, z = point
    # Weld the arm bands across texture seams while keeping the breastplate,
    # the centre of the pauldron and the weapon arm on their authored pivots.
    if y <= 5.0:
        return 0.0
    elbow = smooth((z+2.0)/3.5) * smooth((8.0-z)/3.5)
    wrist = smooth((z+9.4)/2.6) * smooth((-1.0-z)/2.6)
    return max(elbow, wrist) * smooth((y-5.0)/3.0)


def binding(model, frame, source_weights):
    # Smooth weights on welded geometry so duplicated UV vertices follow
    # the same arm pose.
    weights = {tuple(point): row for point, row in source_weights}
    adjacency = defaultdict(set)
    for surface in model.surfaces:
        count = surface[0][5]
        stream = surface_sections(surface)
        start = frame*count*VERTEX.size
        vertices = [tuple(v/64 for v in values[:3]) for values in
                    VERTEX.iter_unpack(stream[3][start:start+count*VERTEX.size])]
        for a,b,c in stream[4]:
            for i,j in ((a,b),(b,c),(c,a)):
                if vertices[i] != vertices[j]:
                    adjacency[vertices[i]].add(vertices[j])
                    adjacency[vertices[j]].add(vertices[i])
    for _ in range(3):
        result = {}
        for point,row in weights.items():
            others = sorted(adjacency[point])
            if not others:
                result[point] = row
                continue
            next_weights = defaultdict(float, {name: step*.55 for name,step in row.items()})
            for neighbour in others:
                for name,weight in weights[neighbour].items():
                    next_weights[name] += .45*weight/len(others)
            result[point] = dict(sorted(next_weights.items()))
        weights = result
    matrices = {}
    def deform(point, key, attachment=None):
        transforms = matrices.get(key)
        if transforms is None:
            transforms = arm_transforms(key)
            matrices[key] = transforms
        if attachment:
            xform = transforms[attachment]
            return tuple(xform@Vector(point)),xform.to_3x3(),ID
        row = weights[point]
        normal = Matrix(((0,0,0),(0,0,0),(0,0,0)))
        position = Vector((0,0,0))
        for name,amount in row.items():
            xform = transforms[name]
            position += (xform@Vector(point))*amount
            normal += xform.to_3x3()*amount
        return tuple(position),normal,ID
    faces, edges = surface_constraints(model, frame, relative_margin=.12)
    mobility = {point: joint_mobility(point) for point in weights}
    last_key = None
    last_pose = None
    def deform_pose(point, key, attachment=None):
        nonlocal last_key, last_pose
        if attachment:
            return deform(point,key,attachment)
        if last_key != key:
            last_key = key
            # Guide the armor edges through the deeper elbow bend.
            last_pose = correct_joints({p: deform(p,key) for p in weights}, faces, edges, mobility, None,
                                       iterations=64, min_edge_projection=.65)
        position, normal = last_pose[point]
        return position, normal, ID
    return deform_pose


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("rig", type=Path, help="Pinned OpenArena space maween9.blend")
    parser.add_argument("stock", type=Path, help="Pinned OpenArena pak6-patch085.pk3")
    parser.add_argument("output", type=Path, help="New standalone OA companion PK3")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    require(not args.output.exists(), "Use a fresh output path")
    require(sha256(args.stock.read_bytes()).hexdigest() == STOCK_PACKAGE, "Unexpected OVA source package")
    require(sha256(args.rig.read_bytes()).hexdigest() == RIG_SHA256, "Unexpected SMarine Blender source")
    bpy.ops.wm.open_mainfile(filepath=str(args.rig.resolve()), use_scripts=False)
    bpy.context.scene.frame_set(1)
    bpy.context.view_layer.update()

    base = "models/players/smarine/"
    with ZipFile(args.stock) as package:
        stock = load_model(package.read(base + "upper.md3"))
    skin = bind_uv_weights(bpy.data.objects["badnormals_final"], stock, UPPER_IDLE_FRAME)
    deform = binding(stock, UPPER_IDLE_FRAME, skin["weights"])
    clips = [author_clip(stock, name, UPPER_IDLE_FRAME, choreography[name], deform)
             for name in CLIPS]
    model, ranges = compile_clips(stock, clips)
    payloads = {base + "upper_taunt.md3": model}
    payloads[base + "upper_taunt.cfg"] = ("OVA_TAUNT_2\n" + "".join(
        f"{name} {value['first']} {value['count']} {clip_interval(value['count'])}\n"
        for name, value in ranges.items())).encode()
    payloads["ova/taunts/smarine-source.json"] = (json.dumps({
        "stock_sha256": STOCK_PACKAGE, "rig_sha256": RIG_SHA256,
        "weights_sha256": sha256((json.dumps({"upper": skin}, indent=2)+"\n").encode()).hexdigest(),
        "parts": {"upper": ranges},
    }, indent=2)+"\n").encode()
    with TemporaryDirectory(dir=args.output.parent) as temp:
        pending = Path(temp) / args.output.name
        with ZipFile(pending, "x") as package:
            for name, data in sorted(payloads.items()):
                write_entry(package, name, data)
        with ZipFile(pending) as package:
            require(package.testzip() is None, "SMarine package CRC failure")
        os.link(pending, args.output)
    print(json.dumps({"upper": ranges}, indent=2))


if __name__ == "__main__":
    main()
