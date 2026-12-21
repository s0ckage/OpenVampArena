
#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Author four Penguin torso gestures on the pinned OpenArena geometry."""

from author_oa_taunt_model import IDENTITY, export_model, rotate, rotation, smooth


# Torso, weapon flipper and free flipper roll/pitch/yaw, in degrees.
# Offensive: lean in and chop down with the free flipper.
# Defensive: pull back and flare both flippers to stand ground.
# Dance: alternate low shoulder dips and high flipper swings.
# Mockery: bow twice, then wave dismissively.
KEYS = {
    "offensive": [
        (0, IDENTITY), (6, (-6, -15, 12, -4, -8, 4, 45, -22, 20)),
        (11, (-12, -21, 16, 4, -3, -5, 66, -32, 13)),
        (14, (11, 23, -12, -6, 9, 11, -28, 28, -38)),
        (18, (8, 19, -8, -4, 6, 6, -35, 22, -30)),
        (24, (4, 6, -3, 0, 0, 2, -15, 8, -10)), (32, IDENTITY),
    ],
    "defensive": [
        (0, IDENTITY), (5, (1, -7, 3, -7, -3, -14, 10, -5, 17)),
        (12, (2, -23, -5, -36, -12, -22, 56, -12, 28)),
        (20, (-3, -19, 6, -28, -7, -25, 49, -10, 33)),
        (26, (3, -20, -3, -33, -9, -20, 52, -11, 29)),
        (34, (1, -8, 0, -13, -3, -8, 25, -4, 12)), (42, IDENTITY),
    ],
    "dance": [
        (0, IDENTITY), (5, (11, 3, 4, -18, 4, 13, -13, 12, -10)),
        (10, (19, 7, -7, -35, 17, 22, 10, 2, -4)),
        (16, (-15, -1, 7, 4, -8, -9, 43, -17, 18)),
        (22, (18, 6, -6, -42, 12, 19, 3, 7, -11)),
        (28, (-19, 3, 6, -5, -13, -11, 48, -8, 17)),
        (34, (12, -6, 13, -34, -6, -17, 34, -6, 17)),
        (39, (-6, 3, -4, -8, 2, 0, 13, 2, 4)), (46, IDENTITY),
    ],
    "mockery": [
        (0, IDENTITY), (6, (3, 26, -2, -5, -7, 3, 4, 8, -6)),
        (11, (-2, 5, 1, 2, 0, 0, 12, 4, 3)),
        (16, (5, 33, 3, -6, -10, 0, 21, 7, 8)),
        (23, (-3, -8, 12, 2, 0, -5, 52, -13, -12)),
        (27, (-7, -4, 4, 1, 0, -3, 48, -21, 23)),
        (32, (-4, -6, 10, 0, 0, -3, 46, -7, -17)),
        (37, (1, 2, 3, 0, 0, 0, 14, 0, -4)), (44, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    # The flippers grow out from the short, wide torso below the head tag.
    shoulder = (-1.7, -4.5 if y < 0 else 4.5, 8.0)
    flipper = smooth((abs(y) - 3.6) / 3.7) * smooth((12.0 - z) / 4.0)
    if attachment:
        flipper = 1.0 if attachment == b"tag_weapon" else 0.0
    body = rotation(angles[:3], smooth((z + 0.5) / 7.0))
    limb = rotation(angles[3:6] if y < 0 else angles[6:9], flipper)
    relative = (x - shoulder[0], y - shoulder[1], z - shoulder[2])
    pivoted = tuple(a + b for a, b in zip(rotate(relative, limb), shoulder))
    return rotate(pivoted, body), limb, body


if __name__ == "__main__":
    export_model("penguin", 151, 200, (b"tag_head", b"tag_weapon"), ("",), KEYS, pose)

