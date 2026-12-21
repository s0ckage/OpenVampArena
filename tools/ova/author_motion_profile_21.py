#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four authored torso gestures for the locally installed Sorlag."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "sorlag"
STOCK_DIGESTS = {
    "": "8bab7e7e3caebd6ac8099a57777c14615fefa43350b0a1b2f22c29423da36e30",
    "_1": "b0b3a41b3fc9db2d1fc063777b148f69769050349fb811b85bd0e590f3097764",
    "_2": "edecaf1ff6df4412cd5467baa6247c8f84da5a4d8f3f2929046cb259cc0b767c",
}

# Torso, weapon arm and free arm angles, in roll/pitch/yaw order.
KEYS = {
    # Wind the neck back, then lunge with two low claw rakes.
    "offensive": [
        (0, IDENTITY), (7, (9, -13, -18, 8, -14, -7, -18, -12, 18)),
        (14, (-12, 19, 22, -5, 7, 10, 21, 16, -39)),
        (21, (6, -5, -12, 4, -9, -6, -18, -15, 17)),
        (27, (-10, 17, 29, -8, 6, 12, 27, 12, -47)),
        (35, (-6, 8, 15, -3, 3, 6, 13, 5, -23)), (45, IDENTITY),
    ],
    # Curl the shoulders round the snout, then thrust the guard out.
    "defensive": [
        (0, IDENTITY), (8, (-7, 11, -16, -9, -16, 19, 21, -23, -21)),
        (17, (-11, 17, -23, -15, -24, 28, 27, -35, -35)),
        (25, (5, -11, 7, 9, 6, -10, -8, 9, 13)),
        (32, (6, -8, 5, 8, 5, -8, -7, 6, 9)),
        (39, (2, -2, 2, 3, 3, -4, -3, 3, 4)), (46, IDENTITY),
    ],
    # Slither through a low figure eight, ending with a lifted snout.
    "dance": [
        (0, IDENTITY), (6, (17, 9, 18, -7, -10, -14, 20, 6, 14)),
        (13, (11, 20, -13, 10, 12, -8, 4, -13, -25)),
        (19, (-19, 8, -22, 14, 3, 15, -20, 10, -12)),
        (26, (-8, -12, 14, -12, -12, 9, 5, 22, 25)),
        (33, (13, 9, -18, 7, 10, -15, 13, -15, -20)),
        (40, (1, -22, 3, -8, -14, 5, -4, -30, -11)), (47, IDENTITY),
    ],
    # Peer down the snout, then shake it from side to side in disdain.
    "mockery": [
        (0, IDENTITY), (8, (11, 19, 13, -7, 3, 4, -9, 12, -20)),
        (16, (15, 25, 14, -8, 6, 6, -13, 17, -23)),
        (22, (-9, -9, -18, 5, -6, -9, -5, 8, -12)),
        (28, (9, -10, 22, -4, -5, 10, -5, 7, -15)),
        (34, (-9, -8, -16, 4, -3, -7, -4, 5, -10)),
        (40, (5, -3, 7, -2, -2, 3, -2, 2, -4)), (44, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon = y < -5.5
    pivot = (1.7, -12.2 if weapon else 5.2, 14.4)
    reach = max(abs(y + 5.5) - 5.5, x - 10.0, -x - 6.8)
    weight = smooth(reach / 7.4) * smooth((20.7 - z) / 9.3)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon else angles[6:9], weight)
    body = rotation(angles[:3], max(smooth((z + 2.0) / 20.0), weight * 0.64))
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), pivot))
    return rotate(displaced, body), arm, body
