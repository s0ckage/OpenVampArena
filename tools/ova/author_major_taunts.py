#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake four OpenArena Major gestures from the stock armored stance."""

from hashlib import sha256
from pathlib import Path

from prepare_hq_models import load_model, require
from author_oa_taunt_model import IDENTITY, export_model, rotate, rotation, smooth


# Torso, weapon arm and free shoulder roll/pitch/yaw.
KEYS = {
    # Plant the shoulders and snap into a long, level challenge.
    "offensive": [
        (0, IDENTITY), (7, (3, -5, 17, 4, -9, 14, -4, 7, 5)),
        (12, (-8, 14, -17, -10, -10, -26, 11, 12, -8)),
        (26, (-8, 11, -19, -8, -9, -22, 10, 11, -8)),
        (35, (-3, 3, -7, -3, -3, -8, 4, 5, -4)), (44, IDENTITY),
    ],
    # Duck behind the gauntlet, then look left and right over the guard.
    "defensive": [
        (0, IDENTITY), (8, (14, 21, 5, 12, -32, -7, -16, -19, 9)),
        (15, (14, 24, -15, 15, -41, -8, -18, -23, 10)),
        (24, (12, 24, 15, 13, -41, -6, -17, -23, 11)),
        (31, (9, 18, 2, 9, -26, -4, -12, -14, 7)), (43, IDENTITY),
    ],
    # Alternate two sharp shoulder locks, then settle into a double beat.
    "dance": [
        (0, IDENTITY), (5, (-19, 2, -11, -16, -4, 12, 17, -5, 9)),
        (10, (-17, 2, -12, -14, -4, 12, 16, -4, 9)),
        (16, (17, 5, 16, 13, 9, -9, -18, 10, -10)),
        (20, (17, 4, 15, 14, 8, -9, -16, 10, -10)),
        (26, (-13, 10, -9, -10, 16, 8, 12, 7, 7)),
        (30, (1, -10, 0, 0, -9, 0, 0, -12, 0)),
        (35, (11, 9, 9, 10, 13, -9, -11, 8, -4)), (44, IDENTITY),
    ],
    # Snap a sideways salute, hold it, then dismiss it with a slow shrug.
    "mockery": [
        (0, IDENTITY), (6, (-5, -6, -12, -8, -31, 16, 3, 0, 2)),
        (12, (-12, -10, -21, -19, -48, 29, 9, 5, -5)),
        (23, (-12, -9, -22, -17, -45, 27, 10, 5, -5)),
        (30, (10, 4, 18, 17, -6, -26, -12, 11, 15)),
        (36, (6, 2, 8, 6, 0, -10, -5, 6, 8)), (43, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < 0
    shoulder = (-1.4, -5.6 if weapon_side else 4.1, 11.7)
    side = -y if weapon_side else y
    influence = smooth((side - 3.5) / 3.4) * smooth((15.6 - z) / 6.5)
    if attachment:
        influence = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], influence)
    body = rotation(angles[:3], smooth((z + 1.2) / 12.5) if attachment != b"tag_weapon" else 0.8)
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), shoulder))
    return rotate(displaced, body), arm, body


def approved_offensive(suffix):
    require(not suffix, "The pinned OpenArena Major has one native upper LOD")
    clip = Path(__file__).with_name("references") / "torso-motion-reference.md3"
    data = clip.read_bytes()
    require(sha256(data).hexdigest() == "4c88468f0104d873d79199d0b6e3cc65487a36088e1cadfaa0e56e985fd02f2c",
            "Major offensive reference does not match the approved clip")
    return load_model(data), 50


if __name__ == "__main__":
    export_model("major", 165, 174, (b"tag_weapon", b"tag_head"), ("",), KEYS, pose,
                 offensive_reference=approved_offensive)
