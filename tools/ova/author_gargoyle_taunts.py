#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake four authored wing and torso gestures for the OpenArena Gargoyle."""

from author_oa_taunt_model import IDENTITY, export_model, rotate, rotation, smooth


# Body roll/pitch/yaw, weapon-arm roll/pitch/yaw, left and right wing
# sweep, and shared wing lift. All clips end in the original idle pose.
KEYS = {
    # Spread both wings, thrust the chest and hold a wide threat display.
    "offensive": [
        (0, IDENTITY), (7, (0, -12, 0, -6, -10, 0, -19, -17, -12)),
        (13, (2, 17, 4, 8, 16, -6, 31, 35, 18)),
        (22, (2, 15, 4, 8, 15, -6, 34, 35, 18)),
        (32, (-2, 5, -2, 2, 4, 1, 16, 13, 8)), (41, IDENTITY),
    ],
    # Turn one shoulder inward and draw the wing tips around the body.
    "defensive": [
        (0, IDENTITY), (6, (8, 3, 9, 1, 8, -5, -9, -10, 10)),
        (13, (17, 14, 25, 7, 21, -13, -45, -34, 25)),
        (24, (20, 12, 24, 9, 23, -14, -45, -36, 29)),
        (32, (11, 7, 11, 4, 10, -8, -25, -23, 17)), (43, IDENTITY),
    ],
    # A wing-tip shuffle with two alternating beats and a two-wing finish.
    "dance": [
        (0, IDENTITY), (5, (-9, 0, -9, -8, 4, 5, 32, -22, 6)),
        (11, (13, -3, 13, 7, -8, -5, -26, 31, -7)),
        (17, (-14, 4, -9, -7, 5, 2, 33, -26, 9)),
        (23, (11, -4, 12, 10, -7, -6, -23, 32, -8)),
        (31, (0, 8, 0, 4, 14, 2, 24, 24, 18)),
        (37, (0, -7, 0, -3, -7, 2, 9, 10, -11)), (44, IDENTITY),
    ],
    # Give a deep bow with one wing raised, then snap upright.
    "mockery": [
        (0, IDENTITY), (7, (-5, -5, -11, 7, 7, -3, 26, -15, 7)),
        (14, (-16, 28, -16, -6, 14, 6, 44, -24, 24)),
        (23, (-16, 34, -19, -4, 16, 9, 46, -28, 26)),
        (29, (5, -8, 8, 2, -6, -4, 18, 11, -11)),
        (35, (-5, 7, -5, -4, 4, 2, 7, -6, 5)), (42, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    side = -1 if y < 0 else 1
    body = rotation(angles[:3], smooth((z + 2) / 9))
    wing = smooth((-x - 4.6) / 6.5) * smooth((z - 4.6) / 4.0)
    arm = (1 - wing) * smooth((-y - 4.5) / 3) * smooth((10 - z) / 5)
    if attachment:
        wing = 0
        arm = 1 if attachment == b"tag_weapon" else 0
    if wing:
        sweep = angles[6] if side < 0 else angles[7]
        limb = rotation((side * angles[8], angles[8] * 0.4, side * sweep), wing)
        pivot = (-6.5, side * 5.5, 11.5)
    else:
        limb = rotation(angles[3:6], arm)
        pivot = (-1.0, -5.0, 9.5)
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, limb), pivot))
    return rotate(displaced, body), limb, body


if __name__ == "__main__":
    export_model("gargoyle", 165, (180, 180, 181), (b"tag_head", b"tag_weapon"),
                 ("", "_1", "_2"), KEYS, pose)
