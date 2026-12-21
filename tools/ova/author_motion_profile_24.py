#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four torso gestures for the locally installed Visor."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "visor"
STOCK_DIGESTS = {
    "": "8b46342f5bb876f97db4fd78eeb843051a9d89dda669c0c2d01706ea401a6b0e",
    "_1": "ae34e77c412d1a27308f167667022b97233407808fb4cce2b348a912aed4fcc8",
    "_2": "80705e48da374429593d86ad8628a499220f8f50e8bac9226fa7774d4188a78f",
}

# Torso, weapon shoulder and free shoulder roll/pitch/yaw.
KEYS = {
    # Sweep the weapon across the sightline and settle into a precise aim.
    "offensive": [
        (0, IDENTITY), (6, (-6, -4, -27, 3, -9, -19, 8, 7, 2)),
        (14, (2, 5, 18, -4, -12, 22, -5, 8, -8)),
        (20, (1, 8, 7, -4, -14, 9, -5, 9, -4)),
        (30, (1, 8, 7, -4, -14, 9, -5, 9, -4)),
        (37, (0, 2, 4, -2, -4, 6, -1, 4, -2)), (44, IDENTITY),
    ],
    # Step the torso through a narrow guard, raising the free elbow beside the visor.
    "defensive": [
        (0, IDENTITY), (9, (13, 11, -10, -10, 8, -4, 27, -21, 13)),
        (17, (16, 5, -8, -13, 8, -3, 47, -46, 19)),
        (25, (12, -3, 5, -10, 4, 6, 45, -47, 20)),
        (32, (8, 4, 1, -6, 3, 4, 27, -22, 9)), (43, IDENTITY),
    ],
    # Two short mechanical freezes interrupt a continuous figure-eight torso turn.
    "dance": [
        (0, IDENTITY), (5, (-14, -6, 15, 7, 12, -6, 10, -6, 19)),
        (10, (-14, -6, 15, 7, 12, -6, 10, -6, 19)),
        (16, (-6, 15, -20, 11, -12, 9, -22, -16, -7)),
        (22, (16, 9, -12, -7, 5, -15, 31, -13, 11)),
        (26, (16, 9, -12, -7, 5, -15, 31, -13, 11)),
        (33, (9, -14, 22, -11, 14, 11, -15, -8, 13)),
        (38, (2, -6, 11, -5, 7, 6, -7, -4, 5)), (44, IDENTITY),
    ],
    # Examine the opponent with a slow head tilt and give a brief exaggerated bow.
    "mockery": [
        (0, IDENTITY), (11, (-15, -3, -18, 8, -3, 1, -9, -15, -17)),
        (19, (-18, -4, -22, 9, -3, 2, -11, -17, -19)),
        (25, (4, 28, 5, -7, 5, -6, 19, -13, 17)),
        (31, (5, 22, 2, -5, 4, -4, 13, -8, 12)),
        (37, (3, 9, 2, -3, 2, -3, 6, -4, 5)), (43, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    _, y, z = point
    weapon_side = y < 0
    shoulder = (0.3, -5.1 if weapon_side else 4.9, 12.6)
    influence = smooth((abs(y) - 3.7) / 4.3) * smooth((17.5 - z) / 6.4)
    if attachment:
        influence = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], influence)
    body = rotation(angles[:3], 0.8 if attachment == b"tag_weapon" else smooth((z + 1.3) / 12.8))
    relative = tuple(value - center for value, center in zip(point, shoulder))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), shoulder))
    return rotate(displaced, body), arm, body
