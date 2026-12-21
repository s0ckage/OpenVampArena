#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four authored gestures for the locally installed Mynx."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "mynx"
STOCK_DIGESTS = {
    "": "e041a86782fe3db19c847c560ed418f8ca7175cceb605021a8cf05d52b9dbc44",
    "_1": "4a2966b0eb77d8b7096f35ff2f2abd4e90710d65aece669b39b835823c106ea8",
    "_2": "1837dd80aa7295a3544f77fbb06755858330f694da6dcc886d92798ee23c0b9c",
}

# Torso, weapon arm and free arm angles, in roll/pitch/yaw order.
KEYS = {
    # Sweep the free hand across the chest, then snap it forward.
    "offensive": [
        (0, IDENTITY),
        (6, (6, -11, -16, -5, 4, 6, -7, -13, 21)),
        (16, (14, -8, -23, -9, 9, 10, 16, -25, 43)),
        (23, (-12, 17, 29, 9, -6, -13, 32, -8, -48)),
        (31, (-9, 10, 17, 5, -4, -8, 24, -3, -36)),
        (40, (-2, 3, 7, 2, -2, -4, 9, 1, -10)),
        (45, IDENTITY),
    ],
    # Turn sideways and cover the face before drawing back the guard.
    "defensive": [
        (0, IDENTITY),
        (9, (-14, 4, 22, 16, -10, 20, -8, -12, -15)),
        (17, (-21, 9, 32, 24, -20, 34, -26, -25, -31)),
        (28, (-17, -3, 19, 17, -14, 25, -25, -22, -21)),
        (38, (-5, 3, 9, 7, -8, 10, -7, -10, -8)),
        (46, IDENTITY),
    ],
    # Trace a shoulder shimmy into a high free-arm circle.
    "dance": [
        (0, IDENTITY),
        (6, (17, 6, -5, -11, 5, 8, 8, -25, -25)),
        (12, (-16, 3, 16, 13, -1, -8, -21, -14, 17)),
        (17, (20, -5, -16, -12, -3, 14, 16, -12, 29)),
        (23, (8, -11, 0, -6, 4, 8, 42, -31, 20)),
        (30, (-13, 4, 21, 16, -12, -11, 31, 16, -28)),
        (38, (-7, 12, 11, 7, -7, -9, -14, 11, -19)),
        (47, IDENTITY),
    ],
    # Offer a small shrug, tip the head, then flick the free wrist outward.
    "mockery": [
        (0, IDENTITY),
        (7, (-9, -4, 19, 5, -3, -8, 18, -9, 21)),
        (16, (-14, -16, 22, 9, 8, -10, 30, -19, 31)),
        (25, (-12, -10, 23, 8, 5, -8, 21, 0, 24)),
        (31, (9, 9, -11, -4, -4, 5, -17, 10, -26)),
        (39, (3, 4, -6, -3, -1, 2, -8, 4, -16)),
        (45, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -2.4
    pivot = (-3.0, -4.8 if weapon_side else 4.0, 10.4)
    reach = max(abs(y + 2.4) - 3.1, (x + 1.0) * 0.74 - 3.6)
    weight = smooth(reach / 4.2) * smooth((13.1 - z) / 6.1)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    limb = rotation(angles[3:6] if weapon_side else angles[6:9], weight)
    body_weight = 0.68 if attachment == b"tag_weapon" else smooth(z / 11.8)
    body = rotation(angles[:3], body_weight)
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, limb), pivot))
    return rotate(displaced, body), limb, body
