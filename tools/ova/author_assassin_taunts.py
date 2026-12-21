
#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Author four torso gestures for OpenArena's Assassin."""

from author_oa_taunt_model import IDENTITY, export_model, rotate, rotation, smooth


# Torso, weapon arm and free arm roll/pitch/yaw.
# Offensive: coil into a low feint, then sweep the free arm horizontally.
# Defensive: turn the shoulder in and raise the free forearm as a guard.
# Dance: alternating shoulder rolls with a held off-axis finish.
# Mockery: half-bow, lift one hand and give two small dismissive flicks.
KEYS = {
    "offensive": [
        (0, IDENTITY), (6, (-8, 19, -14, -3, 9, -8, 8, 17, 26)),
        (11, (-13, 23, -28, -8, 8, -12, 12, 2, 48)),
        (16, (7, 8, 25, 4, -6, 10, 17, -11, -48)),
        (21, (10, 2, 17, 4, -3, 8, 12, -7, -29)),
        (29, (3, 4, 5, 0, 0, 3, 4, 3, -8)), (37, IDENTITY),
    ],
    "defensive": [
        (0, IDENTITY), (7, (2, 5, 12, 4, -8, 3, 17, -12, -13)),
        (14, (-6, -5, 28, 16, -12, 12, 36, -42, -28)),
        (23, (-6, -7, 24, 13, -10, 8, 40, -47, -22)),
        (30, (-4, -4, 16, 9, -6, 4, 26, -34, -16)), (41, IDENTITY),
    ],
    "dance": [
        (0, IDENTITY), (6, (6, -8, 8, -11, -5, 3, 13, -18, -8)),
        (12, (19, 0, 12, -28, -10, -14, 32, -26, -16)),
        (18, (8, 14, -6, -14, -25, -6, 20, -8, 12)),
        (24, (-16, 3, -17, -37, -9, 11, -5, -33, 19)),
        (30, (-7, -12, -4, -16, 2, 7, 22, -35, -6)),
        (36, (11, -5, 14, -6, -18, -10, 35, -38, -16)),
        (42, (11, -5, 14, -6, -18, -10, 35, -38, -16)), (51, IDENTITY),
    ],
    "mockery": [
        (0, IDENTITY), (7, (3, 17, -8, -3, 8, -4, 10, -5, 3)),
        (13, (7, 26, -11, -4, 11, -5, 22, -26, -8)),
        (20, (-5, -8, 6, 2, 1, 4, 39, -49, 24)),
        (25, (-4, -5, 5, 1, 0, 3, 42, -42, -13)),
        (30, (-5, -8, 6, 2, 1, 4, 37, -52, 27)),
        (34, (-3, -5, 4, 1, 0, 2, 31, -33, -12)), (43, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    shoulder = (-0.9, -6.4 if y < 0 else 6.4, 9.0)
    arm = smooth((abs(y) - 5.2) / 3.3) * smooth((14.5 - z) / 3.2)
    if attachment:
        arm = 1.0 if attachment == b"tag_weapon" else 0.0
    limb = rotation(angles[3:6] if y < 0 else angles[6:9], arm)
    torso = rotation(angles[:3], smooth((z + 9.5) / 16.0))
    relative = (x - shoulder[0], y - shoulder[1], z - shoulder[2])
    pivoted = tuple(a + b for a, b in zip(rotate(relative, limb), shoulder))
    return rotate(pivoted, torso), limb, torso


if __name__ == "__main__":
    export_model("assassin", 155, 190, (b"tag_weapon", b"tag_head"), ("",), KEYS, pose)

