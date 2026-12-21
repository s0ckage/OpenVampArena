#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake Ayumi's four OpenArena gestures, with an upper-body voguing loop."""

import math
from pathlib import Path
import sys

from mathutils import Euler, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))

from author_oa_taunt_model import IDENTITY, TAG, export_model, rotate, rotation, smooth
from rigged_md3 import skin_pose, solve_leg, surface_constraints, translation


STOCK_PACKAGE = "b54e8e6cefdad8b7d3ceb4d10669e6393f205e007116538bd45c19bfdcb80bd8"
KEYS = {
    # Bring the free shoulder forward with a fast feint, then level the weapon.
    "offensive": [
        (0, IDENTITY), (7, (12, -8, 24, -4, 13, 10, 19, -22, -12)),
        (13, (-7, 10, -20, 9, -13, -13, -18, 8, 20)),
        (20, (-3, 5, -12, 5, -8, -9, -8, 4, 11)),
        (29, (-3, 5, -12, 5, -8, -9, -8, 4, 11)),
        (36, (-1, 2, -4, 2, -3, -3, -3, 2, 4)), (43, IDENTITY),
    ],
    # Slip the shoulders to one side, pivot back into a narrow guard and hold.
    "defensive": [
        (0, IDENTITY), (8, (-18, 4, -9, 15, -5, -10, 18, -12, 23)),
        (15, (-13, 14, 18, 12, -13, -18, 34, -27, 10)),
        (23, (-11, 11, 21, 11, -12, -19, 39, -31, 9)),
        (30, (-9, 7, 14, 9, -9, -12, 25, -20, 7)),
        (37, (-3, 3, 6, 4, -4, -6, 12, -9, 3)), (44, IDENTITY),
    ],
    # Offer an exaggerated side bow, then flick the free arm away.
    "mockery": [
        (0, IDENTITY), (9, (-11, 10, 21, 8, 6, 10, 12, -20, 8)),
        (17, (-16, 25, 26, 11, 10, 14, 22, -34, 17)),
        (24, (-17, 22, 20, 11, 8, 13, 24, -31, 16)),
        (30, (7, -5, -11, -9, 6, -8, -16, 15, -22)),
        (37, (3, -2, -4, -3, 2, -3, -6, 6, -9)), (44, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -0.6
    shoulder = (-0.9, -4.2 if weapon_side else 3.8, 11.9)
    reach = max(abs(y + 0.6) - 3.1, abs(x + 0.9) - 4.8)
    influence = smooth(reach / 4.2) * smooth((15.4 - z) / 6.5)
    if attachment:
        influence = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], influence)
    body = rotation(angles[:3], 0.75 if attachment == b"tag_weapon" else smooth((z + 1.1) / 12.7))
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), shoulder))
    return rotate(displaced, body), arm, body


# Joint centres for the free arm in the stock torso pose.
SHOULDER = (-0.3, 4.3, 10.4)
ELBOW = (3.8, 3.8, 2.6)
WRIST = (7.3, -5.85, 1.25)
ZERO = (0, 0, 0)


def beat(*, chest=ZERO, reach=ZERO, head=ZERO, hand=ZERO):
    return chest + reach + head + hand


# Two voguing accents: raise the free hand to frame the face, then turn the
# shoulder and present the wrist outward. Settle back on the closing beat.
KEYS["dance"] = [
    (0, beat()),
    (7, beat(chest=(-5, -5, 9), reach=(-1.4, 6.1, 4.5),
             head=(-2, -2, 6), hand=(4, -8, -8))),
    (14, beat(chest=(-8, -6, 14), reach=(-1.5, 9.7, 12.8),
              head=(-7, -3, 10), hand=(12, -11, -17))),
    (18, beat(chest=(-8, -6, 14), reach=(-1.5, 9.7, 12.8),
              head=(-7, -3, 10), hand=(12, -11, -17))),
    (25, beat(chest=(6, 1, -12), reach=(-.3, 13.15, 10.2),
              head=(4, 4, -11), hand=(4, 13, -9))),
    (30, beat(chest=(8, 3, -15), reach=(1, 10.4, 5.3),
              head=(5, 4, -14), hand=(-10, 12, -6))),
    (35, beat(chest=(7, 4, -14), reach=(.9, 10, 4.4),
              head=(3, 5, -12), hand=(-9, 9, -5))),
    (40, beat(chest=(2, 1, -5), reach=(.8, 5, 1),
              head=(1, 2, -4), hand=(-4, 3, -1))),
    (45, beat()),
]



def joint_rotation(angles, pivot):
    rot = Euler(tuple(math.radians(value) for value in angles)).to_matrix().to_4x4()
    return translation(pivot) @ rot @ translation(-Vector(pivot))


def bind_top(stock):
    shoulder, elbow, wrist = (Vector(joint) for joint in (SHOULDER, ELBOW, WRIST))
    upper_axis = (elbow - shoulder).normalized()
    lower_axis = (wrist - elbow).normalized()
    upper_length = (elbow - shoulder).length
    tag_size = stock.header[5] * TAG.size
    head, weapon = tuple(TAG.iter_unpack(stock.tags[165 * tag_size:166 * tag_size]))
    head_pivot = head[1:4]
    assert head[0].startswith(b"tag_head\0") and weapon[0].startswith(b"tag_weapon\0")
    weights, mobility = {}, {}
    faces, _ = surface_constraints(stock, 165)
    for point in sorted({point for face in faces for point in face}):
        x, y, z = point
        p = Vector(point)
        upper = (p - shoulder).dot(upper_axis)
        lower = (p - elbow).dot(lower_axis)
        a = shoulder + upper_axis * min(upper_length, max(0.0, upper))
        b = elbow + lower_axis * max(0.0, min((wrist-elbow).length + 4.0, lower))
        # A vertex on the far side of the torso or weapon hand cannot
        # belong to the free sleeve, even where the closest joint is shared.
        distance = min((p-a).length, (p-b).length)
        sleeve = smooth((3.15 - distance) / 1.5)
        # The stock forearm crosses the torso. Give its inside sleeve
        # vertices the same support as the more lateral side of the sleeve.
        inner_sleeve = smooth((2.6 - (p-b).length) / 1.7) * smooth((lower+.9) / 2.8)
        sleeve *= max(smooth((y-2.0)/2.2), smooth((x-3.1)/2.4), inner_sleeve)
        # The stock free hand crosses to negative Y in the weapon stance.
        # Anchor its complete mesh to the forearm, including the fingers
        # on the far side of the hand and every duplicate at a UV seam.
        hand = smooth((x-5.3)/2.0) * smooth((5.0-z)/1.2)
        sleeve = max(sleeve, hand)
        along = lower if (p-b).length_squared < (p-a).length_squared else upper-upper_length
        flex = max(hand, smooth((along + 2.3) / 4.6))
        chest = smooth((z+1.0)/5.5)
        weights[point] = {"waist": (1-sleeve)*(1-chest), "chest": (1-sleeve)*chest,
                          "upper": sleeve*(1-flex), "forearm": sleeve*flex*(1-hand),
                          "hand": sleeve*flex*hand}
        mobility[point] = max(4*w*(1-w) for w in weights[point].values())

    # Keep the weapon hand on the same rigid transform as its tag.
    for point in weights:
        x, y, z = point
        if y < -4.7 and z < 4.6 and x < 5.3:
            weights[point] = {"chest": 1.0}
            mobility[point] = 0.0

    def transforms(key):
        chest = joint_rotation(key[:3], (0, 0, 2))
        arm, forearm, _ = solve_leg(shoulder, elbow, wrist, Vector(ZERO), Vector(key[3:6]))
        return {"waist": translation(ZERO), "chest": chest, "upper": chest @ arm,
                "forearm": chest @ forearm,
                "hand": chest @ forearm @ joint_rotation(key[9:12], wrist),
                b"tag_weapon": chest,
                b"tag_head": chest @ joint_rotation(key[6:9], head_pivot)}

    return skin_pose(stock, 165, weights, transforms, mobility)


if __name__ == "__main__":
    export_model("ayumi", 165, 168, (b"tag_head", b"tag_weapon"), ("",),
                 KEYS, pose, stock_package=STOCK_PACKAGE, pose_factories={"dance": bind_top},
                 argv=sys.argv[sys.argv.index("--") + 1:])
