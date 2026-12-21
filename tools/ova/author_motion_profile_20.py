#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four authored gestures for the locally installed Slash."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "slash"
STOCK_DIGESTS = {
    "": "637149127cd501365e5e2e763b8289d77084ff5f4d65110a522766ff44e6eaa5",
    "_1": "965aeca45dc65b95dcdb3fb74840795b93c57f9313e74dcfc51821a378eeee40",
    "_2": "869dec1c194bfa4c7b62b6d12409c52093af3ca5e88c5cd1d1062064a20b0685",
}

# Torso, weapon arm and free arm angles, in roll/pitch/yaw order.
KEYS = {
    # Dip under the arm, then answer with an upward free-arm sweep.
    "offensive": [
        (0, IDENTITY),
        (7, (12, 24, -11, -9, -9, 10, -15, 18, 14)),
        (14, (19, 26, -17, -12, -18, 19, -24, 24, 25)),
        (21, (-14, -18, 29, 9, 8, -22, 26, -44, -36)),
        (28, (-12, -12, 22, 5, 4, -16, 18, -32, -27)),
        (38, (-4, -6, 8, 2, 2, -6, 7, -12, -10)),
        (45, IDENTITY),
    ],
    # Tilt away, coil the free shoulder, then return with a compact brace.
    "defensive": [
        (0, IDENTITY),
        (8, (-23, -8, 19, 18, 7, -21, -25, -15, 29)),
        (17, (-25, -12, 27, 24, 10, -31, -26, -34, 39)),
        (26, (-15, 12, 12, 12, -12, -17, -12, -20, 17)),
        (33, (7, 16, -9, -5, -19, 10, 8, -14, -11)),
        (40, (5, 7, -4, -2, -5, 6, 4, -7, -4)),
        (46, IDENTITY),
    ],
    # Skate through two sweeping upper-body turns and catch the final beat.
    "dance": [
        (0, IDENTITY),
        (6, (-17, 8, -21, 12, 5, 23, -17, 12, -23)),
        (13, (-9, -9, -30, 9, -12, 29, -22, -15, -37)),
        (19, (21, -6, 22, -19, -8, -23, 24, -20, 22)),
        (26, (17, 7, 30, -16, 9, -31, 23, 8, 36)),
        (33, (-11, 16, -12, 14, 10, 14, -16, -24, -17)),
        (39, (-6, 5, -8, 6, 4, 7, -7, -13, -9)),
        (47, IDENTITY),
    ],
    # Shake the head in disbelief, then brush the free hand past the ear.
    "mockery": [
        (0, IDENTITY),
        (7, (10, 9, -26, -8, 4, 10, 9, -13, 9)),
        (13, (-5, 2, 19, 4, -3, -8, 14, -21, 22)),
        (19, (12, 8, -21, -9, 5, 12, 21, -31, 30)),
        (25, (11, -13, 14, -10, -5, -13, 39, -43, 26)),
        (33, (-12, 5, 20, 13, 2, -14, -18, 12, -22)),
        (40, (-4, 3, 6, 4, 1, -6, -7, 4, -11)),
        (45, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -0.75
    pivot = (-2.3, -4.8 if weapon_side else 4.5, 9.8)
    reach = max(abs(y + 0.75) - 3.5, (x - 2.3) * 0.73)
    weight = smooth(reach / 4.7) * smooth((13.5 - z) / 6.8)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    limb = rotation(angles[3:6] if weapon_side else angles[6:9], weight)
    body_weight = 0.72 if attachment == b"tag_weapon" else smooth(z / 12.2)
    body = rotation(angles[:3], body_weight)
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, limb), pivot))
    return rotate(displaced, body), limb, body
