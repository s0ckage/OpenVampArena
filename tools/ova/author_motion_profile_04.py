#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four torso gestures for the locally installed Bones."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "bones"
STOCK_DIGESTS = {
    "": "c791a0e35c0d38efc185135c236727889bac70e8695be59ecce75098923d5228",
    "_1": "0b77f869edd5e787b3c38cebb8b0fb56616d2ce10fc10a5b7db55a58fcbf495d",
}

# Torso, weapon shoulder and free shoulder roll/pitch/yaw.
KEYS = {
    # Wind back and throw the free forearm sideways in a single sharp challenge.
    "offensive": [
        (0, IDENTITY), (7, (-11, -6, 23, -6, -4, 13, 25, -28, -14)),
        (14, (6, 13, -24, 8, 8, -13, -35, -39, 36)),
        (19, (9, 14, -26, 12, 8, -17, -42, -32, 43)),
        (29, (3, 6, -10, 6, 5, -8, -18, -18, 26)), (43, IDENTITY),
    ],
    # Recoil twice behind a raised shoulder while keeping the weapon steady.
    "defensive": [
        (0, IDENTITY), (5, (17, -16, 13, -11, 14, -8, 20, -30, -5)),
        (12, (8, -7, 8, -6, 8, -4, 14, -17, -7)),
        (19, (21, -20, 16, -16, 18, -12, 27, -42, -4)),
        (30, (11, -9, 7, -7, 9, -5, 15, -23, -2)), (42, IDENTITY),
    ],
    # A staggered rib-cage roll starts low and ends with a shoulder pop.
    "dance": [
        (0, IDENTITY), (6, (-12, 20, 9, -10, -6, 9, 16, -8, -4)),
        (12, (-18, 4, -7, -12, -3, 7, -14, -13, 12)),
        (18, (-5, -19, -13, 0, 13, -4, -22, 2, 15)),
        (25, (16, -9, -3, 11, -8, 3, 15, 6, -8)),
        (32, (19, 12, 17, 13, -4, -8, 29, -20, -8)),
        (37, (4, 1, 3, 3, 0, -2, 6, -3, -2)), (44, IDENTITY),
    ],
    # Three uneven laughter jolts with a free hand drawn in against the ribs.
    "mockery": [
        (0, IDENTITY), (6, (5, 12, 11, -2, -2, 4, 18, -29, -25)),
        (10, (12, 24, 10, -6, 2, -1, 23, -35, -33)),
        (15, (7, 11, 8, -1, -5, 4, 16, -26, -29)),
        (20, (14, 26, 13, -8, 2, -3, 27, -38, -37)),
        (26, (5, 8, 8, -2, -6, 4, 13, -24, -30)),
        (29, (9, 22, 13, -4, 0, -3, 21, -35, -34)),
        (36, (5, 9, 6, -2, -2, 0, 10, -18, -15)), (44, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < 0
    shoulder = (0.1, -3.4 if weapon_side else 3.1, 13.7)
    influence = smooth((abs(y) - 2.4) / 3.5) * smooth((16.9 - z) / 5.5)
    if attachment:
        influence = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], influence)
    body_weight = 0.72 if attachment == b"tag_weapon" else smooth((z + 1.0) / 12.0)
    body = rotation(angles[:3], body_weight)
    relative = tuple(value - center for value, center in zip((x, y, z), shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), shoulder))
    return rotate(displaced, body), arm, body
