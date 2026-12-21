#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Adapt Major's four OpenArena gestures to the local Steam torso."""

from author_major_taunts import KEYS
from author_oa_taunt_model import rotate, rotation, smooth


MODEL = "major"
STOCK_DIGESTS = {
    "": "60511df3d5a0b2baf03dbcd6cec845b2258c62211a7c4c8b1c9ebb461a5928a8",
    "_1": "41d6b13eb291b6f83c2919707bdc173f09eb763c9d43ef41bdd282ce21ea5028",
    "_2": "1720d0bcba101add808ec1a5c7a25cf60bc1d88dcce3cb88fc3cf7ba136b7e4f",
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -0.4
    shoulder = (-2.3, -5.6 if weapon_side else 5.4, 11.3)
    reach = max(abs(y + 0.4) - 4.0, 0.72 * abs(x + 2.3) - 3.8)
    weight = smooth(reach / 5.2) * smooth((14.4 - z) / 6.6)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], weight)
    body = rotation(angles[:3], 0.78 if attachment == b"tag_weapon" else smooth(z / 11.8))
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), shoulder))
    return rotate(displaced, body), arm, body
