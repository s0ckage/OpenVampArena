#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four torso gestures for the locally installed Klesk."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "klesk"
STOCK_DIGESTS = {
    "": "ee0abe4a41747f74de4ce11e8f83073b18d029a3e9eee2940eca28ffc35997a2",
    "_1": "dbc1252874fe5346eeb827cf5d9621ca87c899d63f1082690ee2204937ac3de4",
    "_2": "42bab3548f45056098223f405b9afca52c22632a53089fb2906ddb21b529763d",
}

KEYS = {
    # Draw both claws in, then snap the free claw low in front of the face.
    "offensive": [
        (0, IDENTITY), (8, (7, -14, -8, -12, 18, 12, 17, -19, -12)),
        (15, (14, -21, -15, -23, 24, 16, 25, -25, -24)),
        (20, (-12, 18, 19, 6, -10, -6, -22, 33, -29)),
        (26, (-9, 12, 12, 5, -7, -4, -15, 27, -24)),
        (35, (-2, 4, 4, 0, -4, 0, -6, 9, -9)), (42, IDENTITY),
    ],
    # Cross the forelimbs, duck behind them, and open the guard slowly.
    "defensive": [
        (0, IDENTITY), (9, (1, 7, -4, 6, -14, 20, -8, -12, -26)),
        (17, (1, 16, 0, 15, -25, 36, -18, -26, -37)),
        (26, (-3, 19, 6, 14, -25, 32, -19, -28, -33)),
        (34, (-1, 12, -4, 6, -19, 21, -8, -21, -24)),
        (40, (0, 4, -2, 3, -6, 8, -4, -7, -8)), (46, IDENTITY),
    ],
    # Four-beat claw parade, with the last beat pulling both claws overhead.
    "dance": [
        (0, IDENTITY), (6, (-17, -4, 9, -7, -19, 14, 21, -31, -7)),
        (12, (4, 4, -9, 13, -15, 6, -5, 16, 11)),
        (19, (16, -4, -6, -21, -28, 5, -7, -18, -13)),
        (26, (-4, 7, 7, 8, 12, -9, 15, -12, 5)),
        (34, (1, -16, 0, -9, -34, -2, 10, -43, 2)),
        (40, (0, -7, 0, -5, -12, 0, 6, -19, 0)), (46, IDENTITY),
    ],
    # Squint sideways, then shoo the opponent away with two outward flicks.
    "mockery": [
        (0, IDENTITY), (8, (-16, 4, -17, 4, 0, 4, -13, -16, -17)),
        (15, (-18, 2, -21, 7, 5, 4, -23, -19, -31)),
        (20, (-10, -4, -13, 4, 0, 2, 25, -7, 29)),
        (26, (-14, 3, -16, 5, 4, 4, -16, -16, -22)),
        (31, (-8, -3, -9, 3, 0, 2, 29, -7, 31)),
        (39, (-3, 0, -4, 1, 0, 1, 10, -1, 11)), (44, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -1.25
    pivot = (1.8, -6.5 if weapon_side else 5.5, 13.5)
    reach = max(abs(y + 1.25) - 4.0, x - 8.3, -x - 8.5)
    arm_weight = smooth(reach / 7.0) * smooth((19.5 - z) / 8.0)
    if attachment:
        arm_weight = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], arm_weight)
    torso_weight = max(smooth((z + 1.5) / 13.0), arm_weight * 0.8)
    body = rotation(angles[:3], torso_weight)
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), pivot))
    return rotate(displaced, body), arm, body
