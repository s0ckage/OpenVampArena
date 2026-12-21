#!/usr/bin/env python3
"""Generate the original OVA damage digits and their baked outline."""
import argparse
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter

DIGITS = (
    ("01110", "11011", "11011", "11011", "11011", "11011", "01110"),
    ("00100", "01100", "00100", "00100", "00100", "00100", "01110"),
    ("01110", "11011", "00011", "00110", "01100", "11000", "11111"),
    ("11110", "00011", "00011", "01110", "00011", "00011", "11110"),
    ("11011", "11011", "11011", "11111", "00011", "00011", "00011"),
    ("11111", "11000", "11000", "11110", "00011", "11011", "01110"),
    ("01110", "11000", "11000", "11110", "11011", "11011", "01110"),
    ("11111", "00011", "00011", "00110", "01100", "01100", "01100"),
    ("01110", "11011", "11011", "01110", "11011", "11011", "01110"),
    ("01110", "11011", "11011", "01111", "00011", "00011", "01110"),
)


def build(output):
    # Ten 48px cells in a power-of-two texture. All cells share cap height
    # and leave enough transparent space for bilinear filtering at their edges.
    result = Image.new('RGBA', (512, 64))
    for digit, rows in enumerate(DIGITS):
        fill = Image.new('L', (48, 64))
        brush = ImageDraw.Draw(fill)
        for row, cells in enumerate(rows):
            for column, visible in enumerate(cells):
                if visible == '1':
                    x, y = 9 + 6 * column, 11 + 6 * row
                    brush.rectangle((x, y, x + 5, y + 5), fill=255)
        contour = fill.filter(ImageFilter.MaxFilter(5))
        digit_image = Image.new('RGBA', fill.size, (0, 0, 0, 0))
        digit_image.putalpha(contour)
        front = Image.new('RGBA', fill.size, (255, 255, 255, 0))
        front.putalpha(fill)
        result.paste(Image.alpha_composite(digit_image, front), (digit * 48, 0))
    result.save(output, optimize=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    options = parser.parse_args()
    build(options.output)
