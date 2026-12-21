#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four authored gestures for the locally installed Hunter."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "hunter"
STOCK_DIGESTS = {
    "": "383536126921d17e209e40678117783f2645ce7486f81870b33175694377c86f",
    "_1": "39573c7679ccccee06b31ddf57f76a0ffef0f458390c54fdf112c142a91d90b1",
    "_2": "66edfe652f81565373e58e2708262ac5b61330cf9dcefc6b2a86cbc75f702490",
}

KEYS = {
    # Point across the opponent's path, hold, then pull back to aim.
    "offensive": [
        (0, IDENTITY), (9, (6, -3, -15, 8, 10, 12, -15, 4, 11)),
        (18, (-4, 3, 19, -6, -6, -12, 9, -14, -29)),
        (29, (-6, 5, 23, -7, -6, -14, 12, -17, -34)),
        (36, (-3, 1, 8, -4, -4, -4, 5, -7, -16)), (44, IDENTITY),
    ],
    # Sweep the muzzle to either side while peering over the free forearm.
    "defensive": [
        (0, IDENTITY), (8, (-11, 6, 18, 4, 9, 16, 8, -26, -24)),
        (17, (-14, 7, 22, 7, 14, 25, 11, -35, -27)),
        (28, (13, 7, -21, 8, 9, -22, 11, -35, -28)),
        (35, (9, 5, -14, 7, 5, -12, 7, -20, -13)),
        (42, (3, 1, -4, 3, 2, -5, 3, -9, -5)), (46, IDENTITY),
    ],
    # Lean into a broad arm circle, reverse the arc, then finish high.
    "dance": [
        (0, IDENTITY), (7, (16, 5, 14, -8, 10, 4, 23, 17, -19)),
        (13, (11, -8, 12, -7, -8, 10, 9, -32, -31)),
        (20, (-15, -6, -9, 14, -12, 4, -22, -36, 18)),
        (26, (-14, 3, -11, 12, 9, -4, -17, 23, 24)),
        (34, (7, -6, 7, -7, -14, -5, 16, -38, 7)),
        (40, (4, -2, 3, -3, -7, -3, 7, -16, 3)), (47, IDENTITY),
    ],
    # Listen with a tilted head, then drop the shoulder with two quick nods.
    "mockery": [
        (0, IDENTITY), (9, (-19, -5, 15, 6, 7, 1, -12, -33, -19)),
        (20, (-21, -4, 16, 8, 6, 2, -13, -36, -23)),
        (24, (-12, 16, 11, 5, -2, 1, -6, -20, -15)),
        (29, (-15, -5, 10, 5, 4, 1, -7, -26, -17)),
        (33, (-9, 13, 7, 2, -2, 0, -3, -14, -11)),
        (40, (-3, 3, 4, 0, 0, 0, -1, -4, -4)), (45, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -2.7
    pivot = (-1.2, -6.7 if weapon_side else 3.9, 12.4)
    reach = max(abs(y + 2.7) - 3.1, x - 5.2, -x - 5.4)
    weight = smooth(reach / 5.8) * smooth((15.2 - z) / 5.1)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], weight)
    body = rotation(angles[:3], max(smooth((z + 0.4) / 11.8), weight * 0.73))
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), pivot))
    return rotate(displaced, body), arm, body
