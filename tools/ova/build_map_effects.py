#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate the original OVA additive spiral for the df_jjm2 jump-pad shader."""

from argparse import ArgumentParser
from math import atan2, cos, hypot, pi
from pathlib import Path
from struct import pack
from zipfile import ZIP_STORED, ZipFile, ZipInfo


TEXTURE = "textures/tim/swirl_blue.tga"
SIZE = 128


def smooth(value):
    value = min(1.0, max(0.0, value))
    return value * value * (3.0 - 2.0 * value)


def spiral_image():
    # The material rotates this map twice in opposite directions using
    # additive blending. Black borders contribute zero light at either angle.
    data = bytearray(pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, SIZE, SIZE, 24, 32))
    for row in range(SIZE):
        y = (row + 0.5) / (SIZE / 2) - 1
        for column in range(SIZE):
            x = (column + 0.5) / (SIZE / 2) - 1
            radius = hypot(x, y)
            envelope = smooth((0.94 - radius) / 0.28) * smooth((radius - 0.05) / 0.29)
            phase = 3 * atan2(y, x) - 4.1 * pi * radius
            streak = (0.5 + 0.5 * cos(phase)) ** 5
            core = 0.22 * smooth((0.20 - radius) / 0.20)
            strength = envelope * (0.07 + 0.84 * streak) + core
            data.extend(round(strength * channel) for channel in (204, 112, 38))
    return data


def build(output):
    with ZipFile(output, "x", compression=ZIP_STORED) as archive:
        archive.writestr(ZipInfo(TEXTURE), spiral_image())
        archive.writestr(ZipInfo("licenses/ova-df-tim-swirl.txt"),
                         "OpenVampArena procedural jump-pad spiral. SPDX-License-Identifier: GPL-2.0-or-later\n"
                         "Corresponding source: tools/ova/build_map_effects.py\n")


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    build(parser.parse_args().output)
