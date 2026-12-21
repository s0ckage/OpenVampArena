#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four torso gestures for the locally installed Crash."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "crash"
STOCK_DIGESTS = {
    "": "2ce7153069e36af25ba082247926f2fa6f5835fa5c74a97f95311917c6a4152e",
    "_1": "0a48ac59ac6154558717066b62442122ef92a05f20d407dcef956eb4f81bfd2b",
    "_2": "be531552faf6a42bf3febba45e4b243e009983f43230efade0fcda6b719fee89",
}

# Torso, weapon arm and free arm roll/pitch/yaw.
KEYS = {
    # Lean forward and make a single sustained beckoning sweep.
    "offensive": [
        (0, IDENTITY), (8, (-2, 13, -5, -1, 9, 3, 19, -36, -48)),
        (16, (4, 19, 6, -7, 14, 1, 37, -60, -22)),
        (25, (7, 16, 13, -9, 11, -4, 58, -69, 18)),
        (33, (5, 6, 11, -6, 3, -3, 32, -34, 11)), (43, IDENTITY),
    ],
    # Brace diagonally, then sweep the free forearm across the face.
    "defensive": [
        (0, IDENTITY), (7, (-11, 8, -17, 10, 21, -18, -12, -24, -4)),
        (15, (-17, 12, -24, 19, 36, -20, 39, -81, 19)),
        (21, (-14, 10, -20, 17, 32, -16, 53, -93, 8)),
        (28, (-8, 6, -10, 9, 19, -10, 35, -55, 4)), (38, IDENTITY),
    ],
    # Three counted arm pumps with alternating upper-body pivots.
    "dance": [
        (0, IDENTITY), (7, (9, 4, 12, -11, -9, 13, 28, -70, -9)),
        (12, (-6, -5, -8, 5, 9, -7, 14, -23, 22)),
        (19, (-12, 7, -14, 15, -15, -13, -23, -74, 12)),
        (24, (5, -5, 10, -8, 10, 9, 14, -22, -15)),
        (31, (14, 9, 13, -17, -8, 14, 42, -77, -17)),
        (38, (4, -6, 5, -5, 4, 4, 20, -25, -7)), (46, IDENTITY),
    ],
    # Inspect the free glove with a tilted head, then flick it away.
    "mockery": [
        (0, IDENTITY), (8, (-11, 7, 16, 12, 6, -8, 18, -34, -17)),
        (16, (-15, 22, 21, 14, 17, -11, 59, -78, -7)),
        (24, (-19, 25, 28, 14, 19, -14, 64, -85, -12)),
        (30, (7, -9, -15, -5, -9, 7, -26, -45, 40)),
        (35, (5, -5, -7, -4, -3, 5, -14, -25, 28)), (44, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    shoulder = (-1.0, -4.4 if y < 0 else 4.4, 10.6)
    arm = smooth((abs(y) - 3.8) / 3.2) * smooth((13.4 - z) / 3.6)
    if attachment:
        arm = 1.0 if attachment == b"tag_weapon" else 0.0
    limb = rotation(angles[3:6] if y < 0 else angles[6:9], arm)
    torso = rotation(angles[:3], smooth((z + 1.0) / 9.0))
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, limb), shoulder))
    return rotate(displaced, torso), limb, torso
