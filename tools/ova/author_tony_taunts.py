#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four torso gestures for OpenArena's Tony."""

from author_oa_taunt_model import IDENTITY, export_model, rotate, rotation, smooth


KEYS = {
    # Wind up from the waist, then throw a short forward elbow feint.
    "offensive": [
        (0, IDENTITY), (8, (-6, -10, 26, 8, 6, 21, -13, 6, 11)),
        (15, (9, 13, -24, -9, 17, -15, 24, -9, -30)),
        (19, (11, 11, -19, -10, 14, -11, 29, -12, -33)),
        (26, (6, 6, -11, -5, 9, -8, 15, -6, -19)),
        (35, (2, 2, -4, -3, 3, -3, 6, -3, -6)), (44, IDENTITY),
    ],
    # Roll both shoulders inward, brace, then straighten in two stages.
    "defensive": [
        (0, IDENTITY), (9, (2, 21, 4, 11, -15, -13, -16, -25, 17)),
        (16, (5, 27, 0, 16, -20, -17, -25, -35, 22)),
        (23, (5, 27, 0, 16, -20, -17, -25, -35, 22)),
        (29, (-7, 8, 9, 5, -11, -7, -19, -21, 15)),
        (37, (-3, 4, 4, 2, -5, -3, -8, -7, 7)), (43, IDENTITY),
    ],
    # Pump the elbows in a short side-to-side dance, then pause in an open stance.
    "dance": [
        (0, IDENTITY), (7, (15, -7, 15, 15, 13, -19, 27, 5, 29)),
        (13, (9, 4, 9, -12, -8, 14, 18, -13, 22)),
        (19, (-17, -6, -13, 17, 9, 24, -29, 12, -20)),
        (25, (-9, 5, -8, -11, -6, -15, -18, -6, -13)),
        (33, (1, -12, 0, 16, -10, -20, -20, -12, 24)),
        (38, (1, -12, 0, 16, -10, -20, -20, -12, 24)), (45, IDENTITY),
    ],
    # Lean forward with a dismissive sweep of the free elbow and an exaggerated shrug.
    "mockery": [
        (0, IDENTITY), (8, (-12, 17, 12, -6, -6, -11, 17, -15, -21)),
        (15, (-16, 22, 16, -8, -7, -12, 25, -28, -39)),
        (22, (-7, 12, 10, 8, 6, -5, -9, -4, 10)),
        (28, (9, -3, -6, 18, -12, 10, 27, -13, -8)),
        (34, (8, -3, -4, 14, -9, 8, 19, -10, -5)), (43, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < 0.3
    shoulder = (-1.1, -5.3 if weapon_side else 5.4, 13.1)
    reach = max(abs(y - 0.3) - 3.8, -x - 5.5)
    influence = smooth(reach / 4.4) * smooth((17.3 - z) / 6.8)
    if attachment:
        influence = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], influence)
    body = rotation(angles[:3], 0.68 if attachment == b"tag_weapon" else smooth((z + 1.9) / 14.1))
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), shoulder))
    return rotate(displaced, body), arm, body


if __name__ == "__main__":
    export_model("tony", 165, 191, (b"tag_head", b"tag_weapon"), ("",), KEYS, pose)
