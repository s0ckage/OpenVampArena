#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four authored gestures for the locally installed Razor."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "razor"
STOCK_DIGESTS = {
    "": "4d02967dc2e16e654980cc5488a9fcbb531aeaa1885c653ddffbb373c2b5d662",
    "_1": "9a007f61ab5395fb079885e88080faf6aabbfd32501c3302b4f6ab5695fb3956",
    "_2": "e8bbb64bb08f6a86bd414b1b5a09321ba033e302bca81039846f7d7dadd79813",
}

# Torso, weapon arm and free arm angles, in roll/pitch/yaw order.
KEYS = {
    # Wind up, drive the weapon shoulder forward, then hold the challenge.
    "offensive": [
        (0, IDENTITY),
        (6, (-12, -13, 24, 13, -20, 17, -8, -9, 12)),
        (13, (-16, -15, 28, 20, -26, 26, -16, -20, 17)),
        (19, (12, 20, -28, -19, 14, -44, 14, 12, -14)),
        (30, (13, 19, -22, -17, 15, -37, 12, 12, -13)),
        (38, (5, 7, -8, -7, 8, -13, 7, 5, -5)),
        (45, IDENTITY),
    ],
    # Raise the guard, pivot under it, and open the opposite shoulder.
    "defensive": [
        (0, IDENTITY),
        (8, (11, 10, -10, -7, -16, 19, 10, -22, -9)),
        (15, (19, 22, -16, -14, -35, 27, 18, -29, -17)),
        (25, (-10, 18, 28, 15, -25, -16, -12, 8, 11)),
        (33, (-14, 11, 19, 16, -11, -15, -14, 4, 13)),
        (39, (-6, 6, 9, 7, -4, -7, -5, 2, 7)),
        (46, IDENTITY),
    ],
    # Alternate elbow pumps with two quick shoulder drops.
    "dance": [
        (0, IDENTITY),
        (5, (19, 8, -12, -16, 9, 19, 21, -18, -23)),
        (11, (-21, -6, 18, 18, -18, -19, -18, 9, 18)),
        (17, (14, 8, -12, -12, 12, 13, 30, -16, -29)),
        (25, (-15, 6, 23, 17, -17, -29, -20, 9, 21)),
        (33, (1, 16, -4, -2, -16, 4, 21, -31, -8)),
        (38, (10, 5, -13, -11, 2, 14, 12, -14, -17)),
        (47, IDENTITY),
    ],
    # Lean closer with a crooked salute, then let the weapon arm drop away.
    "mockery": [
        (0, IDENTITY),
        (8, (14, 16, -20, -17, -22, 24, 14, -7, 7)),
        (15, (15, 21, -27, -26, -42, 37, 21, -16, 10)),
        (24, (16, 18, -24, -25, -36, 34, 21, -13, 8)),
        (31, (-9, -11, 15, 15, 16, -21, -6, 8, -5)),
        (39, (-3, -4, 7, 7, 10, -10, -4, 5, -4)),
        (45, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -2.0
    pivot = (-3.2, -6.9 if weapon_side else 5.6, 13.9)
    reach = max(abs(y + 2.0) - 4.0, (x + 0.8) * 0.7 - 4.3)
    weight = smooth(reach / 4.9) * smooth((17.6 - z) / 7.5)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    limb = rotation(angles[3:6] if weapon_side else angles[6:9], weight)
    body_weight = 0.77 if attachment == b"tag_weapon" else smooth(z / 15.2)
    body = rotation(angles[:3], body_weight)
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, limb), pivot))
    return rotate(displaced, body), limb, body
