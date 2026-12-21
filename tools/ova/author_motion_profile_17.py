#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four torso gestures for the locally installed Ranger."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "ranger"
STOCK_DIGESTS = {
    "": "9575bb5bd76c2113440727185670bfeec5b467768a3076ae2ff03a7337cc1e2d",
    "_1": "183a0d633c9f8a58adcdca3106a6433dd0d6b3073adfdde87b373b2ed89e2614",
    "_2": "16dbab16a25da8955351c1f27db1b0104139424a8b428a44fdb0fd0337cca11d",
}

# Torso, weapon shoulder and support shoulder roll/pitch/yaw.
KEYS = {
    # Dip the muzzle, jab it upwards and hold a square, forward threat.
    "offensive": [
        (0, IDENTITY), (7, (4, 19, 9, -7, 13, 6, 3, 10, 4)),
        (13, (-3, -10, -12, 5, -28, -7, -4, -23, -5)),
        (18, (0, 2, -6, 1, -11, -4, -1, -9, -3)),
        (28, (0, 2, -6, 1, -11, -4, -1, -9, -3)),
        (36, (0, 3, -3, 1, -5, -2, 0, -3, -1)), (42, IDENTITY),
    ],
    # Pull the weapon across the chest and peek around the opposite shoulder.
    "defensive": [
        (0, IDENTITY), (8, (-15, 7, 16, 20, -13, -29, 23, -17, -24)),
        (16, (-19, 10, 22, 25, -19, -36, 29, -21, -30)),
        (23, (-9, 6, 2, 18, -14, -25, 25, -16, -26)),
        (30, (-13, 9, 14, 19, -12, -27, 24, -16, -24)),
        (37, (-5, 4, 6, 9, -5, -9, 8, -8, -8)), (44, IDENTITY),
    ],
    # Four quick shoulder pops, with a longer leaning finish.
    "dance": [
        (0, IDENTITY), (5, (14, -5, -6, -14, 8, -5, -8, 9, 7)),
        (10, (-11, 5, 5, 15, -7, 4, 8, -8, -8)),
        (15, (16, -6, -8, -17, 11, -7, -9, 12, 8)),
        (20, (-13, 7, 8, 18, -9, 7, 10, -9, -10)),
        (28, (-20, -9, 17, 12, -13, -4, 18, -14, 10)),
        (34, (-20, -9, 17, 12, -13, -4, 18, -14, 10)),
        (39, (-7, -2, 6, 5, -4, -1, 7, -4, 3)), (45, IDENTITY),
    ],
    # Look sideways, then make two distinct laughing shoulder contractions.
    "mockery": [
        (0, IDENTITY), (9, (9, -6, -22, -9, 3, 10, -7, 4, 10)),
        (15, (10, -8, -25, -9, 4, 12, -7, 5, 12)),
        (20, (5, 16, -15, -12, 14, 5, -10, 13, 6)),
        (24, (8, 2, -17, -8, 4, 7, -5, 6, 8)),
        (28, (4, 18, -12, -13, 16, 3, -11, 15, 5)),
        (36, (5, 7, -9, -5, 7, 4, -4, 6, 4)), (43, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -3.0 and x > -1.0
    shoulder = (1.2, -6.4 if weapon_side else 5.8, 13.8)
    reach = max(abs(y + 0.4) - 4.1, x - 6.1)
    influence = smooth(reach / 5.3) * smooth((17.2 - z) / 7.2)
    if attachment:
        weapon_side = attachment == b"tag_weapon"
        influence = float(weapon_side)
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], influence)
    body = rotation(angles[:3], 0.72 if weapon_side and attachment else smooth((z + 2.1) / 14.5))
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), shoulder))
    return rotate(displaced, body), arm, body
