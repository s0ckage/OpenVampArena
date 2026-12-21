#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake the Sarge choreography against the local Steam torso LODs."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "sarge"
STOCK_DIGESTS = {
    "": "abfff37a62de8a52f3155fc7b45444f01a892a13b60cf8a61166a8c69c6bbfa5",
    "_1": "6ce79e71f4ca440e2d571e3cef165f8ee9aa2ec0bc3a49c2dff7c339bc24a1f3",
    "_2": "0511efae26075f5186db3c0e6bef646ac173d744c22aefa31831ed195af53e1e",
}


KEYS = {
    # Drive the weapon shoulder forward twice, then hold a low challenge.
    "offensive": [
        (0, IDENTITY), (6, (9, -7, 20, -12, 9, 18, 14, 2, 16)),
        (12, (-6, 13, -11, 16, -17, -24, -4, -9, -8)),
        (17, (4, 3, 8, -5, 6, 6, 6, -2, 4)),
        (23, (-7, 15, -16, 20, -19, -27, -7, -12, -10)),
        (32, (-7, 15, -16, 20, -19, -27, -7, -12, -10)),
        (38, (-3, 6, -5, 9, -8, -9, -2, -5, -3)), (44, IDENTITY),
    ],
    # Turn the shoulder in and lift the free arm into a compact block.
    "defensive": [
        (0, IDENTITY), (7, (-14, 7, 20, -12, -9, 10, 31, -16, -24)),
        (14, (-19, 10, 27, -16, -13, 14, 43, -22, -32)),
        (22, (-18, 13, 23, -15, -14, 11, 40, -20, -31)),
        (29, (-11, 6, 18, -9, -7, 8, 23, -12, -18)),
        (37, (-6, 3, 7, -5, -3, 4, 12, -6, -9)), (43, IDENTITY),
    ],
    # Three marching arm beats finish with a squared-shoulder freeze.
    "dance": [
        (0, IDENTITY), (5, (-10, 2, -19, 14, -21, 12, -16, 10, -16)),
        (11, (11, -3, 18, -15, 14, -13, 19, -27, 17)),
        (17, (-13, 4, -17, 18, -23, 14, -17, 12, -18)),
        (24, (12, -5, 13, -13, 12, -9, 17, -24, 13)),
        (32, (1, -11, 0, 9, -16, -12, -9, -14, 12)),
        (38, (1, -11, 0, 9, -16, -12, -9, -14, 12)), (44, IDENTITY),
    ],
    # Give a short salute, let it collapse into a sneer, and brush it aside.
    "mockery": [
        (0, IDENTITY), (9, (10, -6, -15, -5, 4, 6, 21, -31, -14)),
        (16, (13, -8, -19, -6, 3, 7, 36, -45, -22)),
        (22, (14, -7, -21, -7, 4, 8, 35, -43, -21)),
        (28, (-6, 14, 18, 9, -6, -13, -21, 7, 32)),
        (36, (-3, 7, 8, 5, -3, -6, -10, 5, 16)), (45, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -1.0
    shoulder = (-5.8, -6.4 if weapon_side else 5.0, 14.7)
    reach = max(abs(y + 1.0) - 4.1, 0.66 * abs(x + 5.8) - 4.5)
    weight = smooth(reach / 5.4) * smooth((18.6 - z) / 7.6)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    torso_weight = 0.74 if attachment == b"tag_weapon" else smooth(z / 15.2)
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], weight)
    body = rotation(angles[:3], torso_weight)
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), shoulder))
    return rotate(displaced, body), arm, body
