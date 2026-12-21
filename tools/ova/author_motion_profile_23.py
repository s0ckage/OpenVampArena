#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four authored gestures for the locally installed Uriel."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "uriel"
STOCK_DIGESTS = {
    "": "2bdc0242b62243ffd9000f92ff46d63d0c2ee76ad2a44a507a1793568388a14f",
    "_1": "6b393bfd3e1cfe2c59d27f6b7b85def9865c1dc2d6e758468fce548de2f7df76",
    "_2": "f904bce26fabf2479e2349f0efe08a7fd5b0f336088368459b81bedb991f97f4",
}

# Torso and weapon-arm roll/pitch/yaw, right and left wing sweep, wing lift.
KEYS = {
    # Fold the wings behind the chest, snap both open, and hold.
    "offensive": [
        (0, IDENTITY),
        (7, (0, -17, 0, -8, -11, 5, -23, -22, -14)),
        (15, (1, -22, 4, -12, -16, 7, -36, -28, -16)),
        (21, (2, 18, -8, 13, 12, -16, 47, 46, 29)),
        (31, (1, 15, -5, 10, 9, -12, 43, 41, 15)),
        (39, (0, 3, -2, 5, 5, -5, 13, 15, 7)),
        (45, IDENTITY),
    ],
    # Roll to the weapon side and shield the shoulder with a folded wing.
    "defensive": [
        (0, IDENTITY),
        (8, (13, 11, 17, 12, -21, -13, 8, -16, 8)),
        (15, (22, 19, 24, 23, -33, -20, -37, -23, 23)),
        (25, (19, 17, 22, 20, -29, -23, -42, -28, 29)),
        (34, (12, 9, 11, 8, -14, -16, -20, -13, 12)),
        (40, (5, 3, 5, 4, -4, -5, -7, -5, 6)),
        (46, IDENTITY),
    ],
    # Wave from one wing tip to the other, then rise on a double beat.
    "dance": [
        (0, IDENTITY),
        (6, (12, -5, -11, -10, -6, 8, 43, -13, 22)),
        (13, (-13, -4, 11, 11, 3, -6, -26, 39, -11)),
        (20, (9, 4, -11, -8, -4, 10, 39, -22, 17)),
        (26, (-7, -7, 8, 9, 2, -7, -11, 38, 12)),
        (32, (0, 17, 1, 3, 11, 0, 42, 44, 32)),
        (38, (0, -11, 0, -3, -6, 0, -8, -9, -13)),
        (47, IDENTITY),
    ],
    # Hunch into a long mocking bow with one wing held high.
    "mockery": [
        (0, IDENTITY),
        (9, (-10, 14, -16, -4, 8, 12, 25, -20, 12)),
        (18, (-19, 31, -21, -8, 14, 15, 48, -33, 30)),
        (25, (-21, 32, -23, -9, 17, 15, 44, -35, 31)),
        (31, (13, -14, 13, 12, -7, -19, 11, 12, -12)),
        (38, (2, 3, 5, 4, 4, -9, 4, 7, -5)),
        (45, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    side = -1 if y < 2.0 else 1
    behind = smooth((-x - 3.5) / 7.0)
    outside = smooth((y - 5.0) / 8.0) * smooth((4.0 - x) / 8.0)
    wing = max(behind, outside) * smooth((z - 3.0) / 9.0)
    arm = smooth((-y - 5.3) / 5.3) * smooth((16.6 - z) / 8.5)
    if attachment:
        wing = 0.0
        arm = 1.0 if attachment == b"tag_weapon" else 0.0
    if wing > arm:
        sweep = angles[6] if side < 0 else angles[7]
        limb = rotation((side * angles[8], angles[8] * 0.55, side * sweep), wing)
        pivot = (-3.9, -2.8 if side < 0 else 5.1, 12.9)
    else:
        limb = rotation(angles[3:6], arm)
        pivot = (0.2, -8.5, 15.6)
    body_weight = 0.73 if attachment == b"tag_weapon" else smooth(z / 17.4)
    body = rotation(angles[:3], body_weight)
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, limb), pivot))
    return rotate(displaced, body), limb, body
