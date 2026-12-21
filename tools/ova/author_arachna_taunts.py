#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four torso gestures for OpenArena's Arachna."""

from author_oa_taunt_model import IDENTITY, export_model, rotate, rotation, smooth


STOCK_PACKAGE = "b54e8e6cefdad8b7d3ceb4d10669e6393f205e007116538bd45c19bfdcb80bd8"

# Torso, weapon arm, and free arm angles in roll, pitch, yaw order.
KEYS = {
    # Lean back to gather momentum, then lunge shoulder-first twice.
    "offensive": [
        (0, IDENTITY), (7, (-4, -17, -15, 6, 13, 18, -12, -15, -24)),
        (13, (11, 19, 23, -8, -12, -9, 20, -10, 24)),
        (21, (3, -1, 8, -3, -4, -7, 8, -7, 13)),
        (27, (9, 16, 18, -9, -15, -15, 23, -14, 28)),
        (34, (7, 10, 13, -5, -8, -10, 11, -8, 14)), (43, IDENTITY),
    ],
    # Sink sideways behind a raised forearm before returning slowly to guard.
    "defensive": [
        (0, IDENTITY), (9, (15, 12, -5, -11, 3, -7, 29, -24, 21)),
        (17, (23, 16, -11, -14, 7, -12, 46, -32, 23)),
        (25, (23, 16, -11, -14, 7, -12, 46, -32, 23)),
        (32, (13, 9, -7, -7, 3, -8, 23, -15, 13)),
        (39, (5, 3, -3, -2, 1, -4, 10, -6, 5)), (45, IDENTITY),
    ],
    # A slow torso spiral resolves into two alternating shoulder accents.
    "dance": [
        (0, IDENTITY), (8, (7, 12, 18, -13, -5, 12, 25, -12, 21)),
        (15, (17, -4, 29, -12, 11, 15, 29, 7, -18)),
        (22, (-5, -16, -7, 12, 16, -19, -15, 12, -21)),
        (29, (-17, 8, -26, 19, -14, -20, -28, -15, 13)),
        (35, (14, -7, 13, -13, 12, 12, 18, 6, -14)),
        (40, (-8, 5, -8, 6, -7, -5, -10, -5, 7)), (44, IDENTITY),
    ],
    # Angle the head towards the opponent and give a deliberate double shrug.
    "mockery": [
        (0, IDENTITY), (10, (-15, -6, 17, -4, 7, 11, -11, -12, 10)),
        (18, (-17, 7, 22, 11, -13, -6, 19, -19, -17)),
        (23, (-11, -5, 17, -5, 6, 10, -8, -9, 8)),
        (29, (-17, 12, 20, 12, -16, -7, 21, -23, -19)),
        (36, (-8, 3, 11, 4, -6, -2, 7, -8, -9)), (43, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon = y < -0.35
    pivot = (-1.1, -4.0 if weapon else 4.3, 12.0)
    reach = max(abs(y + 0.35) - 3.2, x - 5.5, -x - 6.0)
    weight = smooth(reach / 4.1) * smooth((19.0 - z) / 6.8)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon else angles[6:9], weight)
    body = rotation(angles[:3], 0.78 if attachment else smooth((z + 2.2) / 13.5))
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), pivot))
    return rotate(displaced, body), arm, body


if __name__ == "__main__":
    tags = {"": (b"tag_weapon", b"tag_head"), "_1": (b"tag_weapon",), "_2": (b"tag_weapon",)}
    export_model("arachna", 165, (171, 181, 181), tags, tuple(tags),
                 KEYS, pose, stock_package=STOCK_PACKAGE)
