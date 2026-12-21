#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four authored gestures for the locally installed Lucy."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "lucy"
STOCK_DIGESTS = {
    "": "cf02c237eea43214bcea46085608a142c5dadd3d63931c386fef27d51e93e971",
    "_1": "d62d0448b225349dd667f68e16fbd3443b788ff9cc05fdc5a572128591932498",
    "_2": "4a9bf3cd89addb3ca64db4d270cc93b2fb1a9836c798586c732a5b65065156d3",
}

# Torso, weapon arm and free arm angles, in roll/pitch/yaw order.
KEYS = {
    # Swing the free arm out, hitch it up, and finish with a forward lunge.
    "offensive": [
        (0, IDENTITY), (8, (8, -13, 14, -8, 9, -12, 26, 8, 44)),
        (16, (13, -16, 23, -9, 13, -15, 49, -24, 52)),
        (24, (-15, 22, -21, 17, -5, 18, 27, 12, -41)),
        (31, (-13, 16, -18, 13, -4, 16, 19, 10, -28)),
        (38, (-5, 5, -9, 6, -2, 7, 7, 3, -13)), (45, IDENTITY),
    ],
    # Pull away from a feint and sweep the guard back through centre.
    "defensive": [
        (0, IDENTITY), (6, (-20, -17, -9, 18, -18, 21, -15, 4, 9)),
        (14, (-26, -16, -18, 21, -32, 36, -22, -5, 16)),
        (23, (-16, 3, 12, 8, -38, 10, 14, -21, -17)),
        (30, (10, 12, 24, -11, -16, -21, 29, -27, -27)),
        (39, (7, 5, 13, -7, -6, -12, 12, -13, -15)), (46, IDENTITY),
    ],
    # Roll through three shoulder waves, with a slow outward sweep to finish.
    "dance": [
        (0, IDENTITY), (5, (9, -13, 11, 0, -13, 12, 28, -15, 20)),
        (10, (21, 1, -11, -12, 5, 18, 40, -11, -8)),
        (15, (5, 16, -25, 9, 14, -7, -18, 18, -27)),
        (21, (-20, -5, 3, 21, -12, -15, -33, 3, -10)),
        (28, (-8, -18, 21, 8, -8, 5, 2, -29, 18)),
        (35, (14, -3, 20, -16, 7, 11, 32, -23, 41)),
        (40, (11, 3, 12, -10, 8, 5, 25, -12, 28)), (47, IDENTITY),
    ],
    # Turn a curtsey into an exaggerated chin lift and one dismissive flick.
    "mockery": [
        (0, IDENTITY), (8, (12, 21, -8, -12, 9, 7, 0, 21, -14)),
        (16, (17, 28, -14, -15, 12, 10, 5, 29, -21)),
        (23, (-4, -24, 18, 3, -6, -13, 21, -10, 21)),
        (28, (-9, -21, 27, 7, -13, -18, 45, -28, 44)),
        (33, (5, -9, -9, -4, -8, 7, -17, -9, -24)),
        (40, (3, 0, -5, -3, -3, 4, -7, -2, -10)), (45, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -2.1
    shoulder = (-1.8, -7.5 if weapon_side else 4.6, 10.9)
    reach = max(abs(y + 2.1) - 5.5, abs(x + 1.8) * 0.76 - 5.1)
    weight = smooth(reach / 6.0) * smooth((14.1 - z) / 7.1)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], weight)
    body = rotation(angles[:3], 0.66 if attachment == b"tag_weapon" else smooth(z / 12.8))
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), shoulder))
    return rotate(displaced, body), arm, body
