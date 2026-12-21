#!/usr/bin/env python3
"""Convert one GL2 exportCubemaps DDS into a Vulkan octahedral probe."""

import argparse
import math
import struct
from pathlib import Path


# R_RenderCubemapSide orders faces -X, +X, -Y, +Y, -Z, +Z. Their screen-right
# vectors are the negatives of viewaxis[1], and screen-up is viewaxis[2].
SCREEN_AXES = (
    ((0, 0, 1), (0, 1, 0)),
    ((0, 0, -1), (0, 1, 0)),
    ((-1, 0, 0), (0, 0, -1)),
    ((-1, 0, 0), (0, 0, 1)),
    ((-1, 0, 0), (0, 1, 0)),
    ((1, 0, 0), (0, 1, 0)),
)


def read_gl2_export(path):
    with path.open("rb") as source:
        header = source.read(128)
        if len(header) != 128 or header[:4] != b"DDS ":
            raise ValueError("Expected a GL2 exportCubemaps DDS header")
        fields = struct.unpack_from("<31I", header, 4)
        width = fields[3]
        if (
            fields[:7] != (124, 0x1007, width, width, 0, 0, 0)
            or fields[18:28] != (32, 0x41, 0, 32, 0xFF, 0xFF00, 0xFF0000, 0xFF000000, 0x1008, 0xFE00)
            or not 16 <= width <= 2048
            or width & (width - 1)
        ):
            raise ValueError("Expected six square RGBA8 faces in the GL2 export layout")
        size = 6 * width * width * 4
        pixels = source.read(size + 1)
        if len(pixels) != size:
            raise ValueError("Unexpected DDS face payload length")
    return width, pixels


def octahedral_direction(u, v):
    x, y = 2 * u - 1, 2 * v - 1
    z = 1 - abs(x) - abs(y)
    if z < 0:
        x, y = math.copysign(1 - abs(y), x), math.copysign(1 - abs(x), y)
    return x, y, z


def cube_sample(pixels, size, direction):
    dominant = max(range(3), key=lambda axis: abs(direction[axis]))
    center = abs(direction[dominant])
    face = 2 * dominant + (direction[dominant] >= 0)
    right, up = SCREEN_AXES[face]
    screen_x = sum(value * axis for value, axis in zip(direction, right)) / center
    screen_y = sum(value * axis for value, axis in zip(direction, up)) / center
    x = max(0, min(size - 1, (screen_x + 1) * size / 2 - 0.5))
    y = max(0, min(size - 1, (screen_y + 1) * size / 2 - 0.5))
    left, bottom = int(x), int(y)
    right, top = min(size - 1, left + 1), min(size - 1, bottom + 1)
    fx, fy = x - left, y - bottom
    # GL2 exports glReadPixels rows bottom-up.
    origin = face * size * size * 4
    a, b = origin + (bottom * size + left) * 4, origin + (bottom * size + right) * 4
    c, d = origin + (top * size + left) * 4, origin + (top * size + right) * 4
    return bytes(
        round((1 - fy) * ((1 - fx) * pixels[a + i] + fx * pixels[b + i])
              + fy * ((1 - fx) * pixels[c + i] + fx * pixels[d + i]))
        for i in (2, 1, 0)
    )


def convert(source, output):
    size, pixels = read_gl2_export(source)
    side = max(32, min(512, size * 2))
    payload = bytearray()
    for row in range(side):
        for col in range(side):
            direction = octahedral_direction((col + 0.5) / side, (row + 0.5) / side)
            payload.extend(cube_sample(pixels, size, direction))
    # Type 2, BGR8, top-left origin. Row zero corresponds to shader v=0.
    header = struct.pack("<BBB5xHHHHBB", 0, 0, 2, 0, 0, side, side, 24, 0x20)
    output.write_bytes(header + payload)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Numbered GL2 export such as cubemaps/map/000.dds")
    args = parser.parse_args()
    source = args.source
    if source.suffix.lower() != ".dds" or len(source.stem) != 3 or not source.stem.isascii() or not source.stem.isdigit():
        parser.error("Use a three-digit DDS name matching the zero-based env.json record")
    output = source.with_name(f"{source.stem}-octa.tga")
    try:
        convert(source, output)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    print(output)


if __name__ == "__main__":
    main()
