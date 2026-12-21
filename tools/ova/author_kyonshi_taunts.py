#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake four OpenArena Kyonshi gestures around the outstretched sleeves."""

from author_oa_taunt_model import IDENTITY, export_model, rotate, rotation, smooth


# Torso, weapon arm and free arm roll/pitch/yaw.
KEYS = {
    # Draw both sleeves in, then strike out with a stiff double reach.
    "offensive": [
        (0, IDENTITY), (8, (4, -11, -8, 7, -22, -25, -9, -23, 22)),
        (13, (-2, 18, 6, -4, 17, 18, 6, 14, -21)),
        (21, (1, 17, 4, -3, 19, 17, 5, 13, -20)),
        (27, (3, -6, -6, 4, -15, -17, -6, -14, 16)),
        (33, (-2, 10, 4, -2, 10, 9, 4, 9, -11)), (44, IDENTITY),
    ],
    # Lower one sleeve, raise the other, and hold a tilted cross-guard.
    "defensive": [
        (0, IDENTITY), (7, (4, 2, -8, 13, -15, 6, -12, 24, -18)),
        (16, (12, 4, -14, 26, -41, 14, -27, 46, -38)),
        (28, (10, 5, -12, 24, -37, 13, -26, 43, -37)),
        (36, (6, 4, -9, 13, -18, 6, -14, 23, -20)), (43, IDENTITY),
    ],
    # A rigid pendulum dance, with both sleeves following in counterphase.
    "dance": [
        (0, IDENTITY), (7, (-16, -8, -16, 18, -12, 9, -26, 18, 7)),
        (14, (19, 4, 19, -26, 18, -17, 15, -14, -9)),
        (21, (-16, 6, -17, 22, -13, 10, -23, 21, 11)),
        (28, (18, -3, 16, -24, 17, -17, 20, -14, -8)),
        (35, (1, 15, 0, 5, 18, 11, -4, 18, -11)), (45, IDENTITY),
    ],
    # Freeze, sag forward and give three increasingly small nods.
    "mockery": [
        (0, IDENTITY), (7, (6, -12, 12, -3, -6, 5, 7, -8, -4)),
        (14, (9, 30, 14, 7, 24, 6, -8, 23, -7)),
        (18, (6, 1, 10, 1, 1, 4, -2, 3, -4)),
        (23, (7, 22, 10, 5, 18, 4, -6, 18, -5)),
        (27, (4, 4, 7, 2, 4, 2, -3, 5, -2)),
        (32, (4, 15, 7, 4, 11, 3, -4, 12, -3)), (43, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -3.5
    shoulder = (0.8, -5.0 if weapon_side else 4.5, 5.9)
    arm = smooth((x - 2.8) / 7.0)
    if attachment:
        arm = 1.0 if attachment == b"tag_weapon" else 0.0
    limb = rotation(angles[3:6] if weapon_side else angles[6:9], arm)
    body = rotation(angles[:3], smooth((z + 7) / 13.0))
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, limb), shoulder))
    return rotate(displaced, body), limb, body


if __name__ == "__main__":
    export_model("kyonshi", 165, 182, (b"tag_weapon", b"tag_head"),
                 ("", "_1", "_2"), KEYS, pose)
