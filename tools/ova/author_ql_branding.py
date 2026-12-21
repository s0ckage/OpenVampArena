#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Author original OVA wall marks and cloth graphics from geometric primitives."""
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2] / 'gamecode/assets/gfx/openvamparena/branding'
MARK = (
    ('111', '101', '101', '101', '111'),
    ('101', '101', '101', '101', '010'),
    ('010', '101', '111', '101', '101'),
)
RED = (138, 37, 47, 255)
CREAM = (240, 220, 176, 255)
BRASS = (180, 135, 81, 255)
INK = (24, 20, 29, 255)


def monogram(draw, width, y, scale, colors):
    left = (width - 11 * scale) // 2
    for index, glyph in enumerate(MARK):
        for row, letters in enumerate(glyph):
            for col, filled in enumerate(letters):
                if filled == '1':
                    x = left + (index * 4 + col) * scale
                    top = y + row * scale
                    draw.rectangle((x, top, x + scale - 1, top + scale - 1), fill=colors[index])


def cloth(name, height, *, alpha, wide_bottom=False, gold=False):
    width = 128
    image = Image.new('RGBA', (width, height))
    draw = ImageDraw.Draw(image)
    points = [(0, 0), (127, 0), (127, height - (1 if wide_bottom else 25)),
              (64, height - 1), (0, height - (1 if wide_bottom else 25))]
    if not alpha:
        draw.rectangle((0, 0, width - 1, height - 1), INK)
    draw.polygon(points, fill=(85, 55, 33, 255) if gold else RED)
    draw.line((*points, points[0]), fill=BRASS, width=3)
    draw.rectangle((11, 15, 116, height - 35), outline=BRASS, width=2)
    draw.polygon([(64, height // 2 - 56), (113, height // 2), (64, height // 2 + 56),
                  (14, height // 2)], fill=INK, outline=BRASS, width=2)
    monogram(draw, width, height // 2 - 15, 6, (CREAM, BRASS, CREAM))
    image.save(ROOT / name)


def wall(name, size, *, glow=0):
    width, height = size
    image = Image.new('RGB', size, (0, 0, 0) if glow else INK[:3])
    draw = ImageDraw.Draw(image)
    unit = min(width // 22, height // 12)
    if not glow:
        draw.rectangle((width//10, height//7, width*9//10, height*6//7),
                       fill=(46, 34, 42), outline=BRASS[:3], width=max(1, unit//4))
        colors = (CREAM[:3], RED[:3], CREAM[:3])
    else:
        colors = ((210, 157, 85), (170, 37, 51), (210, 157, 85)) if glow == 1 else ((83, 49, 30), (129, 23, 33), (83, 49, 30))
    monogram(draw, width, (height - 5 * unit) // 2, unit, colors)
    if name.endswith('.jpg'):
        image.save(ROOT / name, quality=93, subsampling=0)
    else:
        image.save(ROOT / name)


def build():
    ROOT.mkdir(parents=True, exist_ok=True)
    cloth('cloth_128x256.tga', 256, alpha=True)
    cloth('cloth_128x512.tga', 512, alpha=True, gold=True)
    cloth('cloth_128x128.tga', 128, alpha=True, wide_bottom=True)
    cloth('cloth_opaque_128x512.tga', 512, alpha=False)
    wall('sign_256x64.tga', (256, 64))
    wall('sign_128x128.tga', (128, 128))
    wall('logo_512x256.jpg', (512, 256))
    wall('logo_glow_512x256.jpg', (512, 256), glow=1)
    wall('logo_glow_256x128.jpg', (256, 128), glow=2)
    wall('logo_decal_512x512.tga', (512, 512), glow=1)


if __name__ == '__main__':
    build()
