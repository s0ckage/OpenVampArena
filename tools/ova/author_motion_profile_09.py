#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four authored gestures for the locally installed James."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "james"
STOCK_DIGESTS = {
    "": "5be249a01e50989624a9c22631131958e975e5aa11901016723c07047c2eb7da",
    "_1": "3bd7e4a7fdf70eb934719e91d67b9ef84e2dcdf9cf9f322d56fbb3773014a53c",
    "_2": "4c4efdaf0c564fb6a7aea6e249bb5b79dc52ff02bfe81b4d4d14bba5e3244d5f",
}

# Torso, weapon arm and free arm angles, in roll/pitch/yaw order.
KEYS = {
    # Hold the opponent in view, then cut the free arm sharply across the body.
    "offensive": [
        (0, IDENTITY), (10, (7, -8, -23, -14, 8, 17, 24, -20, 27)),
        (17, (9, -9, -26, -15, 7, 18, 35, -29, 40)),
        (22, (-14, 15, 26, 11, -9, -16, 29, 12, -68)),
        (28, (-13, 17, 29, 13, -8, -17, 23, 19, -60)),
        (37, (-3, 6, 11, 4, -4, -7, 9, 7, -26)), (45, IDENTITY),
    ],
    # Give ground under a high forearm cover, then reopen the guard.
    "defensive": [
        (0, IDENTITY), (8, (8, -19, -18, -7, -11, 15, 28, -29, -19)),
        (16, (13, -25, -26, -10, -8, 19, 39, -48, -25)),
        (25, (16, -21, -22, -9, -7, 17, 42, -46, -17)),
        (32, (3, 3, 7, 8, -5, -6, 14, -14, 20)),
        (39, (0, 6, 9, 7, -6, -5, 5, -2, 14)), (46, IDENTITY),
    ],
    # Shoulder pop, inward arm roll, then two beats on the opposite side.
    "dance": [
        (0, IDENTITY), (5, (-16, -4, 10, 17, 11, 7, -14, -17, -24)),
        (11, (2, 12, -13, -7, -19, -17, 26, 10, 12)),
        (16, (15, -4, 4, -17, 7, -4, 49, -23, -19)),
        (20, (7, 8, -19, -10, -11, 20, 39, -11, -28)),
        (26, (-17, -5, 19, 19, 15, -8, -11, -14, 19)),
        (31, (-14, -9, 22, 26, 16, -17, -18, -19, 21)),
        (38, (10, -3, -2, -13, -8, 7, 10, -9, -14)), (47, IDENTITY),
    ],
    # Lean in as if listening, recoil laughing twice, and wave the speaker away.
    "mockery": [
        (0, IDENTITY), (8, (17, 18, -17, -9, -2, 14, 12, -14, -9)),
        (15, (21, 22, -21, -10, -2, 14, 16, -26, -14)),
        (20, (-7, -16, 13, 10, 7, -16, 0, 17, 19)),
        (25, (10, 16, 8, -4, -6, -7, 17, -11, -23)),
        (30, (-11, -17, 18, 12, 6, -13, 26, -15, 43)),
        (38, (3, -7, 11, 4, 4, -8, 8, -11, 20)), (45, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < 0.0
    shoulder = (-3.3, -6.7 if weapon_side else 7.0, 13.1)
    reach = max(abs(y) - 5.3, x - 7.5)
    weight = smooth(reach / 6.0) * smooth((15.8 - z) / 7.0)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], weight)
    torso_weight = 0.62 if attachment in (b"tag_weapon", b"tag_flag") else smooth(z / 16.0)
    body = rotation(angles[:3], torso_weight)
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), shoulder))
    return rotate(displaced, body), arm, body
