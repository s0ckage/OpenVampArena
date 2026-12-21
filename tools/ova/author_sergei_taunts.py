#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake four OpenArena Sergei gestures from his stock firing stance."""

from author_oa_taunt_model import IDENTITY, export_model, rotate, rotation, smooth


# Torso, weapon shoulder and free shoulder roll/pitch/yaw.
KEYS = {
    # Draw the weapon in, make two short forward shoulder feints, then recover.
    "offensive": [
        (0, IDENTITY), (6, (-5, -11, -19, 13, -17, -19, 1, -7, -4)),
        (11, (6, 18, 17, -6, 20, 13, -7, 15, 4)),
        (17, (1, 2, 4, 5, -6, -3, -3, 3, 0)),
        (23, (9, 24, 23, -10, 26, 18, -10, 19, 4)),
        (29, (5, 15, 12, -7, 15, 9, -6, 12, 0)), (43, IDENTITY),
    ],
    # Raise the free arm across the chest and make a brief outward parry.
    "defensive": [
        (0, IDENTITY), (8, (5, -8, 8, 5, -3, -4, 22, -24, -18)),
        (16, (12, -4, 16, 8, -9, -10, 35, -37, -24)),
        (24, (-6, 6, -9, -4, 5, 4, -20, -28, 27)),
        (33, (-3, 3, -6, -3, 3, 2, -14, -14, 13)), (43, IDENTITY),
    ],
    # Sweep through a three-beat turn, with the shoulders leading each beat.
    "dance": [
        (0, IDENTITY), (6, (-7, 7, 26, 18, -10, 2, -9, 4, 16)),
        (12, (9, -8, 13, -8, 15, 20, 19, -12, -10)),
        (19, (11, 8, -26, 3, -3, 15, -24, 5, 13)),
        (25, (-9, -9, -14, 17, -13, -8, 11, 8, -16)),
        (33, (2, 12, 15, -12, 13, -12, 17, -18, 2)),
        (38, (-4, 2, 9, 1, 5, -7, 5, -8, 3)), (44, IDENTITY),
    ],
    # A prolonged sideways look followed by two short dismissive elbow flicks.
    "mockery": [
        (0, IDENTITY), (9, (-9, -8, -23, -5, 4, -4, 12, -19, 10)),
        (17, (-10, -6, -26, -5, 4, -6, -19, -24, 28)),
        (22, (-8, -8, -24, -5, 3, -5, 8, -12, 13)),
        (27, (-10, -7, -24, -6, 4, -6, -22, -27, 33)),
        (35, (-5, -3, -12, -2, 2, -3, -8, -10, 13)), (44, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    _, y, z = point
    weapon_side = y > 0
    shoulder = (-1.5, 4.6 if weapon_side else -4.4, 10.8)
    reach = smooth((abs(y) - 3.1) / 4.1)
    influence = reach * smooth((14.9 - z) / 5.7)
    if attachment:
        influence = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], influence)
    body = rotation(angles[:3], 0.77 if attachment == b"tag_weapon" else smooth((z + 1.4) / 12.3))
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), shoulder))
    return rotate(displaced, body), arm, body


if __name__ == "__main__":
    tags = {
        "": (b"tag_weapon", b"tag_torso", b"tag_head"),
        "_1": (b"tag_torso", b"tag_weapon", b"tag_head"),
        "_2": (b"tag_torso", b"tag_weapon", b"tag_head"),
    }
    export_model("sergei", 155, 218, tags, tuple(tags), KEYS, pose)
