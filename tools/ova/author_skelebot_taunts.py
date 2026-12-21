
#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Author four mechanical torso gestures for the OpenArena Skelebot."""

from author_oa_taunt_model import IDENTITY, export_model, rotate, rotation, smooth


# Torso, weapon arm and free arm roll/pitch/yaw.
# Offensive: wind up, snap the free arm forward, then lock it in place.
# Defensive: raise the weapon side across the chest and square up.
# Dance: three abrupt machine-lock poses and a slow reset.
# Mockery: tilt back and perform two short free-arm shrugs.
KEYS = {
    "offensive": [
        (0, IDENTITY), (5, (0, -6, -14, 4, -6, -12, 2, -27, 26)),
        (9, (-5, -8, -23, 7, -11, -16, 6, -46, 39)),
        (12, (2, 7, 14, -4, 5, 11, -16, -22, -52)),
        (15, (2, 7, 14, -4, 5, 11, -16, -22, -52)),
        (22, (2, 4, 10, -3, 3, 7, -8, -16, -31)),
        (27, (0, 3, -3, 1, 2, -2, -2, -7, 8)), (35, IDENTITY),
    ],
    "defensive": [
        (0, IDENTITY), (6, (5, 8, 8, -13, -27, 29, 9, -8, -8)),
        (12, (-2, 14, 10, -24, -59, 38, 15, -22, -10)),
        (22, (-2, 14, 10, -24, -59, 38, 15, -22, -10)),
        (28, (2, 4, -7, -19, -45, 29, 23, -17, -5)),
        (35, (0, 4, -3, -8, -21, 10, 11, -7, 0)), (40, IDENTITY),
    ],
    "dance": [
        (0, IDENTITY), (5, (9, 0, 19, -7, -26, -12, -13, 4, -7)),
        (9, (9, 0, 19, -7, -26, -12, -13, 4, -7)),
        (13, (-9, 3, -19, -4, 3, 9, 10, -42, 10)),
        (18, (-9, 3, -19, -4, 3, 9, 10, -42, 10)),
        (23, (5, -12, 2, -19, -37, 18, 22, -38, -21)),
        (29, (5, -12, 2, -19, -37, 18, 22, -38, -21)),
        (35, (-4, -4, 0, -8, -16, 4, 14, -11, -5)),
        (40, (-3, 3, -5, 1, 0, -2, 5, 5, 2)), (46, IDENTITY),
    ],
    "mockery": [
        (0, IDENTITY), (6, (-8, -18, 10, 4, -6, -5, 12, -8, 29)),
        (12, (-11, -23, 7, 2, -6, 0, 38, -24, 12)),
        (16, (-7, -15, 10, 4, -5, -3, 14, -5, 25)),
        (20, (-10, -24, 7, 3, -5, 1, 42, -28, 9)),
        (25, (-9, -15, 11, 3, -6, -3, 18, -8, 28)),
        (30, (-5, -8, 7, 2, -3, -2, 8, 2, 13)), (38, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    shoulder = (-3.8, -6.3 if y < 0 else 6.3, 10.8)
    arm = smooth((abs(y) - 4.8) / 2.7) * smooth((17.0 - z) / 4.0)
    if attachment:
        arm = 1.0 if attachment == b"tag_weapon" else 0.0
    limb = rotation(angles[3:6] if y < 0 else angles[6:9], arm)
    body = rotation(angles[:3], smooth((z + 11.0) / 17.0))
    relative = (x - shoulder[0], y - shoulder[1], z - shoulder[2])
    pivoted = tuple(a + b for a, b in zip(rotate(relative, limb), shoulder))
    return rotate(pivoted, body), limb, body


if __name__ == "__main__":
    export_model("skelebot", 155, 175, (b"tag_weapon", b"tag_head"), ("",), KEYS, pose)

