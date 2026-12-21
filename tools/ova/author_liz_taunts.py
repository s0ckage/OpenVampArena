#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake four OpenArena Liz gestures around the stock asymmetric stance."""

from author_oa_taunt_model import IDENTITY, export_model, rotate, rotation, smooth


# Torso, weapon arm and free arm roll/pitch/yaw.
KEYS = {
    # Coil away, then whip the upper body and lead hand across the front.
    "offensive": [
        (0, IDENTITY), (8, (-9, -8, -24, 5, -11, 10, -8, -26, -13)),
        (15, (7, 12, 28, -5, 12, -6, 14, 16, -31)),
        (22, (5, 14, 24, -3, 13, -6, 17, 18, -29)),
        (33, (-3, -4, -5, 2, -3, 2, -3, -5, -5)), (43, IDENTITY),
    ],
    # Recoil and tuck the free elbow before presenting a side-on guard.
    "defensive": [
        (0, IDENTITY), (5, (9, -16, 16, 2, -12, -5, -12, -15, 15)),
        (13, (16, -11, 32, -4, -8, -16, -20, -31, 33)),
        (23, (15, -8, 34, -5, -5, -19, -18, -30, 36)),
        (33, (4, -3, 14, -1, -3, -6, -6, -16, 14)), (44, IDENTITY),
    ],
    # Trace a shoulder circle, then finish with two rising shoulder pops.
    "dance": [
        (0, IDENTITY), (6, (-14, 3, -7, 4, -5, -7, -6, 9, 8)),
        (12, (0, 17, 2, 0, 9, 3, 0, 13, 4)),
        (18, (18, 2, 11, -7, 4, 6, 9, -7, -13)),
        (24, (1, -17, -4, -4, -9, -4, 5, -14, -3)),
        (30, (-17, 6, -12, 9, 8, -9, -12, 11, 15)),
        (37, (-9, 14, 5, 6, 12, 1, -10, 14, 4)), (44, IDENTITY),
    ],
    # Lean in as if listening, then turn away and flick the free shoulder.
    "mockery": [
        (0, IDENTITY), (9, (-12, 15, -16, -5, 6, 5, 17, -14, 24)),
        (19, (-14, 20, -19, -4, 8, 5, 22, -17, 30)),
        (25, (10, -16, 20, 6, -12, -7, -17, 8, -30)),
        (31, (3, -7, 16, 2, -7, -5, -7, 3, -12)),
        (37, (5, 2, 10, 0, 4, -3, -2, 4, -6)), (43, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < 0
    shoulder = (0.3, -6.2 if weapon_side else 4.3, 7.5)
    if weapon_side:
        influence = smooth((-y - 4.7) / 3.0) * smooth((10.8 - z) / 4.5)
    else:
        influence = smooth((y - 3.3) / 3.3) * smooth((10.5 - z) / 4.0)
    if attachment:
        influence = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], influence)
    body_weight = smooth((z + 2.6) / 10.0)
    if attachment == b"tag_weapon":
        body_weight = 1.0
    body = rotation(angles[:3], body_weight)
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), shoulder))
    return rotate(displaced, body), arm, body


if __name__ == "__main__":
    export_model("liz", 57, 200, (b"tag_weapon", b"tag_head"), ("",), KEYS, pose)
