#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Torso gestures for Steam Biker and Santa's identical geometry."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "biker"
STOCK_DIGESTS = {
    "": "5a518009ff3d209aa4b955b64522175e5ec1db41ce3f638cb243b91dc8398df5",
    "_1": "58e527c37b1dc0cf63d30c89c93b53ad7127fd18d96fc3d66ca55302b190692f",
    "_2": "31ba1171c1395922364169257f17eb6bb83f5abb85df834fdfd65d94b360f17e",
}

KEYS = {
    # Raise the free arm, then bring it down in two heavy overhand strikes.
    "offensive": [
        (0, IDENTITY), (10, (11, -10, -13, 4, 10, -12, 25, -39, 18)),
        (16, (-11, 18, 17, -6, -11, 9, -16, 26, -20)),
        (23, (7, -6, -11, 4, 6, -9, 21, -29, 13)),
        (30, (-10, 17, 19, -8, -9, 13, -20, 25, -21)),
        (36, (-6, 11, 12, -6, -5, 9, -15, 14, -13)), (44, IDENTITY),
    ],
    # Brace against an imaginary shove, then spread the shoulders in defiance.
    "defensive": [
        (0, IDENTITY), (7, (-9, 16, -7, 10, -12, 8, -9, -20, -29)),
        (13, (-14, 22, -8, 15, -14, 10, -14, -33, -38)),
        (20, (8, -12, 8, -12, -3, -23, 19, 8, 31)),
        (29, (10, -15, 8, -13, -5, -26, 22, 10, 34)),
        (36, (5, -7, 4, -7, -1, -15, 11, 6, 19)), (45, IDENTITY),
    ],
    # Roll each shoulder in sequence and hit a wide chest-out finish.
    "dance": [
        (0, IDENTITY), (6, (14, 5, -18, -16, -9, 17, 4, 20, 10)),
        (12, (5, -13, -9, 11, -18, -5, 16, 4, 22)),
        (19, (-19, 7, 17, 9, 8, -21, -22, -16, -9)),
        (25, (-7, -12, 8, -4, -14, -8, 19, -25, 13)),
        (32, (6, 16, -6, -12, 11, 15, -12, 22, 11)),
        (38, (2, -19, 1, -15, -10, -14, 25, -12, 25)), (47, IDENTITY),
    ],
    # Hold the belly with the free arm and rock through three short laughs.
    "mockery": [
        (0, IDENTITY), (8, (4, 12, 6, -8, 6, 8, -12, 6, -35)),
        (14, (9, 22, 8, -10, 13, 10, -16, 12, -42)),
        (20, (4, -7, 5, -7, -4, 6, -12, 4, -37)),
        (25, (9, 20, 8, -10, 11, 9, -15, 10, -41)),
        (30, (4, -6, 5, -7, -3, 6, -12, 4, -36)),
        (35, (8, 16, 7, -9, 9, 8, -13, 8, -38)),
        (40, (4, 6, 4, -5, 2, 5, -8, 3, -20)), (46, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon = y < 0.0
    pivot = (-1.5, -5.1 if weapon else 6.6, 13.8)
    reach = max(abs(y) - (4.6 if weapon else 6.1), x - 4.4, -x - 5.8)
    weight = smooth(reach / 6.5) * smooth((18.4 - z) / 5.9)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon else angles[6:9], weight)
    body = rotation(angles[:3], max(smooth((z + 0.7) / 15.2), weight * 0.74))
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), pivot))
    return rotate(displaced, body), arm, body
