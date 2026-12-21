#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake the original OVA rocket exhaust sprite as a straight-alpha TGA."""

import argparse
import math
from pathlib import Path
import struct


def smooth(low, high, value):
    t = max(0.0, min(1.0, (value - low) / (high - low)))
    return t * t * (3.0 - 2.0 * t)


def color(x, y):
    angle = math.atan2(y, x)
    radius = math.hypot(x, y)
    rim = 0.80 + 0.035 * math.sin(5 * angle + 4 * radius) + 0.028 * math.sin(7 * angle - 5 * radius)
    distance = radius / rim
    turbulence = (
        math.sin(14 * x + 4 * math.sin(5 * y)) *
        math.sin(12 * y - 2 * math.cos(7 * x))
    )
    heat = 1.0 - smooth(0.06, 0.85, distance + 0.095 * turbulence)
    envelope = 1.0 - smooth(0.29, 1.0, distance)
    alpha = envelope * (0.77 + 0.23 * heat) * (0.94 + 0.06 * turbulence)
    red = 0.83 + 0.17 * smooth(0, 0.56, heat)
    green = 0.12 + 0.83 * heat ** 1.5
    blue = 0.035 + 0.76 * heat ** 3
    return bytes(round(channel * 255) for channel in (blue, green, red, alpha))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    size = 128
    header = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, size, size, 32, 0x28)
    pixels = bytearray()
    for row in range(size):
        for col in range(size):
            pixels.extend(color(2 * (col + 0.5) / size - 1, 2 * (row + 0.5) / size - 1))
    args.output.write_bytes(header + pixels)


if __name__ == "__main__":
    main()
