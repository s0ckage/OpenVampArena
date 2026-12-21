#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four authored gestures for the locally installed Grunt."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth

MODEL = "grunt"
STOCK_DIGESTS = {
    "": "89724d52897d5192c3860f6e27edc86064fe5e26f8a13884583fda84e664c89f",
    "_1": "8387709c3511e8f3e76df3a7c47b72ef4dd828f63977b3f30541ceae8c6cc0cf",
    "_2": "956481dae37b4747a63baabe700e2eb1c765a9bb23f75e4d6e5d63d9ffacbba4",
}

KEYS = {
    # Two sharp shoulder checks with an abrupt return to ready.
    "offensive": [
        (0, IDENTITY), (7, (-6, -8, -20, -8, -5, 12, 14, -10, -14)),
        (12, (10, 12, 19, 12, 8, -22, -11, 13, 17)),
        (19, (-8, -4, -16, -13, -6, 15, 14, -12, -14)),
        (24, (15, 14, 25, 16, 11, -24, -16, 18, 21)),
        (34, (6, 5, 11, 7, 4, -7, -4, 6, 6)), (43, IDENTITY),
    ],
    # Raise the free arm as a stop signal, back off and hold that line.
    "defensive": [
        (0, IDENTITY), (9, (-5, -8, -4, -6, -3, 4, 12, -18, 19)),
        (16, (-9, -15, -5, -10, -7, 6, 23, -34, 26)),
        (27, (-12, -19, -3, -11, -6, 8, 26, -38, 24)),
        (35, (-8, -10, -2, -6, -4, 5, 17, -23, 14)),
        (40, (-4, -3, 0, -2, -1, 1, 7, -9, 6)), (44, IDENTITY),
    ],
    # Alternating elbow pumps lead into a brief double salute.
    "dance": [
        (0, IDENTITY), (6, (10, 2, -12, 14, -25, -12, -13, 14, 11)),
        (12, (-11, 4, 12, -12, 11, 7, 17, -26, -10)),
        (18, (11, 4, -9, 15, -27, -14, -14, 12, 12)),
        (25, (-9, 1, 7, -10, 13, 6, 20, -29, -13)),
        (32, (1, -8, 0, 11, -31, -14, -14, -31, 13)),
        (39, (1, -3, 0, 5, -12, -5, -5, -13, 4)), (46, IDENTITY),
    ],
    # Give an exaggerated crooked salute and drop it into a dismissive shrug.
    "mockery": [
        (0, IDENTITY), (9, (5, 2, 7, -3, 2, -2, -11, -27, -25)),
        (16, (14, -5, 12, -7, 4, -4, -16, -40, -34)),
        (25, (18, -4, 17, -8, 6, -5, -17, -38, -32)),
        (30, (-5, 4, 4, 5, -2, 5, 19, 14, 22)),
        (38, (1, 2, -3, 2, -1, 3, 7, 3, 9)), (45, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -1.2
    pivot = (-1.9, -7.0 if weapon_side else 6.4, 13.5)
    reach = max(abs(y + 1.2) - 5.7, x - 6.0, -x - 7.0)
    arm_weight = smooth(reach / 6.6) * smooth((18.1 - z) / 5.3)
    if attachment:
        arm_weight = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], arm_weight)
    body = rotation(angles[:3], max(smooth((z + 0.8) / 14.1), arm_weight * 0.76))
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), pivot))
    return rotate(displaced, body), arm, body
