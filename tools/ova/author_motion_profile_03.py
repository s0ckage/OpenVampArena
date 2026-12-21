#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four authored gestures for the locally installed Bitterman."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth

MODEL = "bitterman"
STOCK_DIGESTS = {
    "": "11abffd2058ca472f895392fa01383d6a90635062c366326ba6dc43438607706",
    "_1": "538151b06d2990427e2b4279ef0593991b12dabf550dd5e1487de6d813281e52",
    "_2": "13743b51412174dffa9ad3495d03d5b1241b8f5f06494b8ef4a5b0bce58e7262",
}

KEYS = {
    # Wind the free shoulder back, then drive the elbow diagonally forward.
    "offensive": [
        (0, IDENTITY), (10, (3, -4, 23, -9, 6, 12, -24, -5, -24)),
        (17, (5, -6, 31, -10, 6, 16, -31, -9, -33)),
        (22, (-14, 10, -22, 8, -11, -15, 24, 20, 31)),
        (26, (-14, 10, -22, 7, -10, -14, 23, 20, 30)),
        (34, (-4, 4, -7, 3, -4, -7, 9, 8, 9)), (43, IDENTITY),
    ],
    # Lean away twice while bracing the weapon close to the vest.
    "defensive": [
        (0, IDENTITY), (8, (9, -13, 9, 11, -27, -12, 17, -5, -21)),
        (16, (13, -18, 14, 16, -35, -15, 25, -5, -25)),
        (22, (4, -5, 4, 6, -14, -5, 8, -2, -11)),
        (28, (-11, -16, -10, 16, -31, -12, 23, -9, -29)),
        (36, (-6, -10, -6, 9, -23, -8, 14, -5, -16)), (46, IDENTITY),
    ],
    # Dip the left shoulder, open both arms, then bow across the body.
    "dance": [
        (0, IDENTITY), (7, (-20, 1, -14, 16, 9, -14, -12, -16, -22)),
        (14, (5, -8, 10, -19, -15, 31, 24, -23, -28)),
        (21, (15, -3, 20, -20, -12, 27, 21, -14, -29)),
        (30, (-6, 19, -14, 8, 10, -8, -24, 11, 20)),
        (39, (2, 6, -2, 3, 4, -5, -5, 3, 6)), (46, IDENTITY),
    ],
    # Flap a free hand in a long yawn, then straighten with a slow head tilt.
    "mockery": [
        (0, IDENTITY), (8, (6, -3, 9, -5, 8, 4, -6, -32, -21)),
        (16, (9, -16, 15, -6, 12, 7, -13, -43, -28)),
        (24, (14, -13, 20, -6, 14, 8, -18, -41, -22)),
        (33, (15, 1, 18, -3, 7, 5, 13, -6, 17)),
        (40, (6, 2, 7, -1, 3, 1, 6, 3, 8)), (45, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -2.0
    pivot = (-1.8, -6.1 if weapon_side else 5.1, 13.8)
    reach = max(abs(y + 2.0) - 4.0, x - 5.4, -x - 5.6)
    arm_weight = smooth(reach / 5.3) * smooth((17.7 - z) / 5.2)
    if attachment:
        arm_weight = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], arm_weight)
    body = rotation(angles[:3], max(smooth((z + 0.4) / 13.3), arm_weight * 0.77))
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), pivot))
    return rotate(displaced, body), arm, body
