
#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake Doom's authored gestures into a cache for the local Steam install."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth

MODEL = "doom"
STOCK_DIGESTS = {
    "": "d6fbcf50df2816ceaa720e6e8e9ddddfa728556f08b771bc2129e43efb608ecf",
    "_1": "7dff9c10cb8229502c33130ee9c01c64e6e74db36431cdb7441e98100fb5c65a",
    "_2": "4cd2442ceb5c3ce9c852a52973a3d441d6724095630fbae2a235cda5d618a1dd",
}

# Torso, weapon arm and free arm roll/pitch/yaw.
# Offensive: square up and punch forward with the free fist.
# Defensive: pull the gun into the chest and lower the leading shoulder.
# Dance: two heavy side-to-side shoulder hits with a final shoulder dip.
# Mockery: two short head bobs followed by an emphatic thumbs-down pose.
KEYS = {
    "offensive": [
        (0, IDENTITY), (6, (-4, -9, -19, 4, -6, -8, 22, -17, 37)),
        (11, (4, 16, 21, -8, 12, 9, -8, -34, -53)),
        (16, (7, 19, 20, -9, 13, 8, -15, -31, -48)),
        (20, (5, 10, 12, -6, 7, 6, -2, -20, -34)),
        (26, (-2, -5, -4, 2, -2, -2, 12, -5, -9)), (35, IDENTITY),
    ],
    "defensive": [
        (0, IDENTITY), (6, (6, 10, 5, -12, -21, -13, 13, -11, -10)),
        (12, (13, 17, 8, -23, -47, -22, 29, -37, -25)),
        (21, (16, 15, 9, -28, -43, -24, 34, -41, -28)),
        (28, (11, 14, 12, -23, -34, -17, 27, -34, -17)),
        (34, (7, 7, 4, -14, -14, -8, 12, -15, -8)), (43, IDENTITY),
    ],
    "dance": [
        (0, IDENTITY), (6, (-17, 5, 8, -21, -13, -10, 6, -19, 20)),
        (10, (-17, 5, 8, -21, -13, -10, 6, -19, 20)),
        (16, (17, -7, -12, 7, -31, 16, -33, -16, -19)),
        (20, (17, -7, -12, 7, -31, 16, -33, -16, -19)),
        (26, (-14, 5, 12, -30, -9, -14, 16, -20, 23)),
        (33, (14, -7, -8, 12, -23, 10, -27, -25, -16)),
        (39, (-9, 12, -4, 0, -8, -3, 8, -18, -8)), (49, IDENTITY),
    ],
    "mockery": [
        (0, IDENTITY), (6, (3, 19, -4, -5, 7, -4, 7, -6, 8)),
        (11, (-2, -4, 0, 2, -2, 0, 10, -12, 14)),
        (16, (4, 21, -7, -6, 6, -4, 22, -30, 20)),
        (22, (-6, 3, 14, 4, 1, 3, 47, -38, -32)),
        (28, (-8, 12, 13, 2, 6, 2, 70, -31, -38)),
        (34, (-6, 8, 10, 1, 4, 2, 51, -18, -23)), (44, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    shoulder = (-1.9, -6.3 if y < 0 else 6.3, 12.3)
    arm = smooth((abs(y) - 5.5) / 3.7) * smooth((17.4 - z) / 4.0)
    if attachment:
        arm = 1.0 if attachment == b"tag_weapon" else 0.0
    limb = rotation(angles[3:6] if y < 0 else angles[6:9], arm)
    torso = rotation(angles[:3], smooth((z + 1.0) / 9.0))
    relative = (x - shoulder[0], y - shoulder[1], z - shoulder[2])
    pivoted = tuple(a + b for a, b in zip(rotate(relative, limb), shoulder))
    return rotate(pivoted, torso), limb, torso


if __name__ == "__main__":
    from author_local_taunts import main

    main(default_models=("doom",))
