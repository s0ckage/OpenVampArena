#!/usr/bin/env python3
"""Refine the owner-provided OVA display atlas while retaining its glyph map."""

import argparse
from hashlib import sha256
from pathlib import Path
import re

from PIL import Image, ImageChops, ImageDraw


OWNER_ATLAS_SHA256 = '9982f76790b3df99a9eb923846496fb6ea1a8ba915feb8ea6af93d33dca0c131'
OWNER_ATLAS = Path(__file__).with_name('references') / 'ova-display-owner-atlas.png'
METRICS = Path(__file__).resolve().parents[2] / 'gamecode/code/cgame/ova_beta090_display_metrics.h'
DISTINCT_GLYPHS = {
    # Capital I has matching cap and baseline strokes.
    'I': ((2, 2), (40, 2), (40, 20), (29, 20), (29, 142), (40, 142),
          (40, 160), (2, 160), (2, 142), (13, 142), (13, 20), (2, 20)),
    # Lowercase l has a narrow ascender with a right-facing foot.
    'l': ((8, 2), (25, 2), (25, 130), (28, 139), (36, 143), (36, 160),
          (22, 160), (13, 155), (8, 145)),
    # One has an angled entry and a wider base than capital I.
    '1': ((6, 22), (33, 2), (43, 2), (43, 141), (58, 141), (58, 160),
          (11, 160), (11, 141), (25, 141), (25, 29), (6, 42)),
}


def refine(source, output):
    if sha256(source.read_bytes()).hexdigest() != OWNER_ATLAS_SHA256:
        raise ValueError('The input must be the original OVA owner atlas')
    with Image.open(source) as original:
        atlas = original.convert('RGBA')
    glyphs = re.findall(r'\{(\d+),(\d+),(\d+),(\d+),(\d+),-?\d+,-?\d+,\d+\}',
                        METRICS.read_text(encoding='utf-8'))
    for code, x, y, width, height in (map(int, glyph) for glyph in glyphs):
        character = chr(code)
        if not character.isalnum():
            continue
        box = x, y, x + width, y + height
        glyph = atlas.crop(box)
        if character in DISTINCT_GLYPHS:
            mask = Image.new('L', (width * 4, height * 4))
            ImageDraw.Draw(mask).polygon([(px * 4, py * 4) for px, py in DISTINCT_GLYPHS[character]], fill=255)
            glyph.putalpha(mask.resize((width, height), Image.Resampling.LANCZOS))
        else:
            # Reduce horizontal stroke weight without thinning the crossbars.
            alpha = glyph.getchannel('A')
            left = ImageChops.offset(alpha, -3, 0)
            right = ImageChops.offset(alpha, 3, 0)
            glyph.putalpha(ImageChops.darker(alpha, ImageChops.darker(left, right)))
        atlas.paste(glyph, (x, y))
    atlas.save(output, optimize=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--owner-atlas', type=Path, default=OWNER_ATLAS)
    arguments = parser.parse_args()
    refine(arguments.owner_atlas, arguments.output)
