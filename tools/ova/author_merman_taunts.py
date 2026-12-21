#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Export the authored OpenArena Merman torso gestures for all stock LODs."""

from author_oa_taunt_model import IDENTITY, export_model, rotate, rotation, smooth


# Each key contains torso roll/pitch/yaw, then weapon-arm and free-arm
# roll/pitch/yaw. The clips return to the matching stock idle frame.
KEYS = {
    "offensive": [
        (0, IDENTITY), (5, (-7, -14, -16, 8, 12, -6, -19, -21, 11)),
        (10, (12, 22, 14, -11, -13, 8, 33, -71, -16)),
        (14, (9, 16, 10, -8, -9, 5, 31, -58, 8)),
        (18, (-5, -12, -10, 6, 8, -4, -7, -14, 0)),
        (22, (8, 17, 8, -9, -12, 6, 20, -46, -20)),
        (29, (3, 5, 3, -4, -3, 3, 8, -22, -8)), (36, IDENTITY),
    ],
    "defensive": [
        (0, IDENTITY), (7, (3, -6, -5, 22, -16, -22, -33, -24, 15)),
        (13, (-9, -19, 4, 42, -42, -32, -48, -57, 24)),
        (20, (-12, -17, -7, 36, -37, -25, -42, -65, 18)),
        (28, (-1, -15, 6, 31, -32, -17, -39, -57, 17)),
        (35, (3, -6, 0, 12, -9, -8, -20, -22, 7)), (42, IDENTITY),
    ],
    "dance": [
        (0, IDENTITY), (5, (-9, 4, -10, -17, -13, -8, -34, -26, 3)),
        (10, (-19, 1, -21, -44, -38, -11, -52, -54, -10)),
        (15, (3, -9, -3, 23, -58, -14, -12, -69, 13)),
        (20, (18, 6, 17, 41, -21, -10, 26, -45, 8)),
        (25, (7, -5, 16, 15, 9, -16, 42, -10, -22)),
        (31, (-14, 7, -12, -29, -11, 7, -39, -41, -3)),
        (37, (6, -8, 4, 16, -45, -20, -11, -64, 14)),
        (41, (3, 2, 2, 3, -17, -5, 8, -29, 4)), (45, IDENTITY),
    ],
    "mockery": [
        (0, IDENTITY), (7, (3, -11, -5, -3, 7, 3, -26, -33, -21)),
        (12, (-8, 26, 7, 9, -4, -6, 26, -52, -30)),
        (16, (8, 8, 13, -4, 6, 4, 44, -35, 31)),
        (20, (-10, 22, -7, 9, -4, -6, 24, -58, -26)),
        (24, (8, 6, 11, -4, 6, 5, 43, -32, 27)),
        (28, (2, -3, 3, 3, -4, -2, 11, -15, -8)),
        (33, (-3, 12, 6, 4, 0, -2, 6, -11, -4)), (40, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    shoulder = (-1.6, -5.0 if y < 0 else 5.0, 8.5)
    arm = smooth((abs(y) - 4.1) / 3.0) * smooth((11.7 - z) / 3.0)
    if attachment:
        arm = 1.0 if attachment == b"tag_weapon" else 0.0
    torso = rotation(angles[:3], smooth((z + 1.0) / 8.0))
    arm_angles = angles[3:6] if y < 0 else angles[6:9]
    limb = rotation(arm_angles, arm)
    relative = tuple(a - b for a, b in zip((x, y, z), shoulder))
    pivoted = tuple(a + b for a, b in zip(rotate(relative, limb), shoulder))
    return rotate(pivoted, torso), limb, torso


if __name__ == "__main__":
    export_model("merman", 166, 194, (b"tag_head", b"tag_weapon", b"tag_torso"),
                 ("", "_1", "_2"), KEYS, pose, notices=("COPYING",))
