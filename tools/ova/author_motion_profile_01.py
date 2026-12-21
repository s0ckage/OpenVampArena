#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Torso gestures for Anarki's one-handed original stance."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "anarki"
STOCK_DIGESTS = {
    "": "c8f796d78024f967bc81576a0958d196659e6834c9fa7c5f2a1d531516c418a5",
    "_1": "feeb66442f23ee17066b693a8296be823c1a1a8743b238ef834c805ed012bc7a",
    "_2": "18bac35ba0b3775b10f507cacfb6306e6ddfd6fbf991428ddbb3fe0290a33ccb",
}

KEYS = {
    # Slash across the front with the free elbow, then turn the muzzle forward.
    "offensive": [
        (0, IDENTITY), (7, (8, -9, -20, 3, 10, -8, 22, -26, 17)),
        (13, (-11, 14, 22, -5, -15, 14, -25, -17, -37)),
        (20, (-15, 16, 26, -8, -19, 21, -30, -20, -42)),
        (29, (4, 6, 12, -5, -7, 10, 9, -8, -15)),
        (36, (3, 3, 6, -2, -5, 5, 6, -4, -5)), (45, IDENTITY),
    ],
    # Duck behind a high guard, then peek out on alternating beats.
    "defensive": [
        (0, IDENTITY), (8, (-14, 17, -8, 8, 9, -12, 14, -34, -31)),
        (15, (-18, 20, -4, 11, 8, -15, 21, -43, -40)),
        (21, (-11, 12, 18, 9, -3, 14, 22, -40, -38)),
        (27, (-14, 17, -5, 12, 6, -10, 19, -38, -30)),
        (33, (-6, 10, 18, 7, -3, 13, 12, -27, -23)), (45, IDENTITY),
    ],
    # Lean through a slalom, then throw both shoulders back on the last beat.
    "dance": [
        (0, IDENTITY), (7, (22, -7, -18, -15, 9, 16, 25, 8, 13)),
        (14, (-23, 7, 20, 18, -11, -15, -28, -15, -17)),
        (21, (24, -4, -22, -17, 10, 18, 29, 15, 18)),
        (28, (-24, 6, 24, 20, -13, -19, -32, -10, -23)),
        (36, (3, -20, 4, -4, -18, 5, 6, -29, -17)),
        (43, (1, -6, 2, -2, -7, 3, 4, -13, -8)), (47, IDENTITY),
    ],
    # Offer a crooked bow, pause, and dismiss the opponent with a side flick.
    "mockery": [
        (0, IDENTITY), (9, (14, 16, 7, -13, -7, 4, -8, 18, -14)),
        (17, (18, 27, 9, -16, -14, 7, -11, 23, -21)),
        (24, (15, 24, 8, -13, -11, 6, -9, 19, -18)),
        (29, (-9, -10, 15, 6, 8, -10, 31, -22, 36)),
        (36, (-8, -6, 11, 4, 4, -8, 23, -15, 26)), (43, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon = y < -1.4
    pivot = (-0.8, -5.0 if weapon else 4.0, 10.8)
    reach = max(abs(y + 1.4) - 3.3, x - 3.5, -x - 5.3)
    weight = smooth(reach / 4.8) * smooth((15.3 - z) / 5.1)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon else angles[6:9], weight)
    body = rotation(angles[:3], max(smooth((z + 0.6) / 12.0), weight * 0.72))
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), pivot))
    return rotate(displaced, body), arm, body
