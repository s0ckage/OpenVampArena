#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four authored gestures for the locally installed Janet."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "janet"
STOCK_DIGESTS = {
    "": "155964dfa6d19eebc6b6032f40c3857d171f9afdd4bd7f7bba8a65aef0f9a151",
    "_1": "858d9732e88e42b2f3e778efc3e6c760a214f4a626a940d86fc1765497d1d832",
    "_2": "b31b60583f9689b4feb3288437efb77230cb256b09137a6e99dcf1af41c0483e",
}

# Torso, weapon arm and free arm angles, in roll/pitch/yaw order.
KEYS = {
    # Raise a challenge overhead, snap down twice, then square the shoulders.
    "offensive": [
        (0, IDENTITY), (7, (13, -10, -8, -14, 11, 12, 34, -24, 14)),
        (13, (17, -17, -16, -17, 14, 15, 58, -42, 6)),
        (19, (-10, 9, 12, 4, -6, -12, -7, 13, -28)),
        (24, (8, -10, -12, -9, 7, 5, 37, -29, 10)),
        (29, (-12, 10, 18, 5, -7, -14, -10, 14, -36)),
        (38, (-4, 2, 6, 2, -3, -4, 4, 1, -12)), (45, IDENTITY),
    ],
    # Brace low behind the weapon and turn out, with the free arm held back.
    "defensive": [
        (0, IDENTITY), (9, (-18, 17, -15, 14, -22, 24, -17, 22, 13)),
        (17, (-22, 24, -26, 24, -31, 39, -24, 30, 25)),
        (24, (-18, 21, -12, 25, -29, 32, -22, 23, 20)),
        (31, (-9, 14, 11, 12, -16, 15, -15, 7, -11)),
        (40, (-3, 5, 8, 4, -6, 7, -5, 2, -7)), (46, IDENTITY),
    ],
    # Three quick overhead beats with a cross-body finish.
    "dance": [
        (0, IDENTITY), (6, (19, 8, -15, -19, 7, 14, 28, -26, 20)),
        (11, (-4, -11, 14, 8, 1, -14, 49, -38, 33)),
        (16, (-18, 9, 25, 28, -8, -19, 20, -24, 13)),
        (21, (11, -11, -15, -18, 6, 15, 52, -39, 28)),
        (26, (17, 10, -22, -17, 11, 19, 24, -24, 10)),
        (31, (-8, -12, 13, 9, -12, -15, 58, -41, 34)),
        (38, (-13, 14, 22, 15, -13, -19, 12, 15, -47)), (47, IDENTITY),
    ],
    # Shrug with a turned head, then flick the hand away over the shoulder.
    "mockery": [
        (0, IDENTITY), (10, (-13, -7, 22, 18, -8, -27, 24, -26, 38)),
        (17, (-16, -13, 32, 22, -10, -36, 31, -36, 46)),
        (24, (-16, -10, 30, 19, -11, -32, 24, -33, 43)),
        (29, (-7, 5, 21, 6, -3, -14, -23, 9, 40)),
        (35, (9, 9, 12, -6, 8, -6, -26, 15, 22)),
        (41, (5, 2, 4, -4, 3, -2, -8, 6, 6)), (45, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < 0.2
    shoulder = (-2.7, -6.0 if weapon_side else 6.1, 9.7)
    reach = max(abs(y - 0.2) - 4.4, x - 2.6)
    weight = smooth(reach / 4.3) * smooth((13.1 - z) / 5.9)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], weight)
    if attachment == b"tag_weapon":
        body_weight = 0.67
    elif attachment == b"tag_flag":
        body_weight = 0.5
    else:
        body_weight = smooth(z / 13.0)
    body = rotation(angles[:3], body_weight)
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), shoulder))
    return rotate(displaced, body), arm, body
