#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four authored chassis gestures for the locally installed Orbb."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "orbb"
STOCK_DIGESTS = {
    "": "d0a7c14e1c5f7e28dc6f1a841b7c7ff4c2627da45bfdcbce2885bd0b75181963",
    "_1": "535e7afe44e6a49d4e8bfb46a9d72efb43d53f15dea5d12c9a6433e20e42a448",
    "_2": "8c0726696de14b385567444537a89ee80a2de09e5d903c40c884dc79d0dd4b15",
}

# Chassis, weapon mount and antenna angles, in roll/pitch/yaw order.
KEYS = {
    # Snap from a charge posture to a locked-on stare with the antenna upright.
    "offensive": [
        (0, IDENTITY), (8, (2, -14, -11, -5, -13, 8, 9, -22, -8)),
        (17, (3, -22, -15, -8, -21, 11, 12, -31, -12)),
        (21, (0, 24, 2, 0, 4, 1, -9, 22, 5)),
        (31, (0, 24, 2, 0, 4, 1, -3, 7, 3)),
        (37, (0, 10, 1, 0, 1, 1, 0, 4, 1)), (45, IDENTITY),
    ],
    # Pull back and counter-rotate the mount through two scanner positions.
    "defensive": [
        (0, IDENTITY), (8, (-6, -19, 11, 13, 11, -14, 19, -5, 16)),
        (16, (-11, -24, 22, 16, 15, -28, 30, -9, 21)),
        (25, (11, -23, -22, -16, 13, 26, -30, -10, -18)),
        (33, (7, -14, -10, -9, 8, 14, -16, -6, -9)),
        (40, (2, -5, -4, -4, 3, 5, -6, -2, -4)), (46, IDENTITY),
    ],
    # Step through square corners while the antenna trails each change of axis.
    "dance": [
        (0, IDENTITY), (6, (20, 1, 17, -11, 4, -13, -24, 8, -12)),
        (11, (21, 1, 18, -11, 4, -14, 17, 6, 19)),
        (15, (0, 17, 22, 4, -15, -17, 23, -21, 13)),
        (21, (-20, 1, -12, 15, -4, 11, 29, -8, 14)),
        (26, (-21, 1, -14, 16, -4, 12, -18, -7, -23)),
        (31, (0, -19, -20, -4, 16, 15, -22, 25, -16)),
        (38, (11, 2, 9, -10, -3, -8, -16, -18, -5)), (47, IDENTITY),
    ],
    # Stay tilted and wag the antenna before a quick, crooked nod.
    "mockery": [
        (0, IDENTITY), (9, (19, -5, 15, -12, 8, -9, -26, 1, -33)),
        (16, (20, -6, 16, -12, 9, -10, 30, -7, 24)),
        (22, (20, -6, 16, -12, 9, -10, -30, 3, -29)),
        (28, (19, -5, 15, -11, 8, -9, 26, -8, 26)),
        (33, (11, 19, 7, -7, -8, -5, 13, 22, 9)),
        (39, (6, 6, 4, -3, -4, -3, 7, 10, 4)), (45, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    antenna = x < -2.7 and y > 2.6
    if attachment:
        antenna = False
    if antenna:
        pivot = (-5.1, 4.2, 3.2)
        weight = smooth((z - 5.0) / 19.0) * smooth((y - 2.6) / 1.1)
        local = rotation(angles[6:9], weight)
    else:
        pivot = (0.0, 0.0, 5.3)
        weight = smooth((z - 3.5) / 5.5) * smooth((x + 2.7) / 3.6)
        if attachment:
            weight = 1.0 if attachment == b"tag_weapon" else 0.0
        local = rotation(angles[3:6], weight)
    chassis = rotation(angles[:3], smooth(abs(z) / 8.0))
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, local), pivot))
    return rotate(displaced, chassis), local, chassis
