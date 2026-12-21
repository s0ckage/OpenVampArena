#!/usr/bin/env python3
"""Extract the procedural OVA stain coverage and generate a tapered contact smear."""
import argparse
from hashlib import sha256
from io import BytesIO
import json
from math import sin
from pathlib import Path
from zipfile import ZipFile

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
INPUT_NAME = "gfx/ova_gore/user_blood/neutral_{:02}.tga"
TEXTURES = Path("gfx/ova_gore/contact")
SCRIPT = Path("scripts/ova_contact_blood.shader")


def smear_mask():
    mask = Image.new("L", (128, 256))
    pixels = []
    for y in range(mask.height):
        t = y / (mask.height - 1)
        taper = sin(t * 3.1415926535) ** 0.68
        center = 0.49 + .065 * sin(10 * t) - .035 * sin(26 * t)
        width = (0.32 + .045 * sin(31 * t) + .025 * sin(61 * t)) * taper
        for x in range(mask.width):
            distance = abs(x / (mask.width - 1) - center)
            coverage = max(0, min(1, (width - distance) / .16))
            coverage = coverage * coverage * (3.0 - 2.0 * coverage)
            detail = .9 + .08 * sin(.19 * x + .041 * y) * sin(.083 * y)
            pixels.append(round(255 * coverage * taper * detail))
    mask.putdata(pixels)
    return mask


def write_coverage(output, name, coverage):
    relative = TEXTURES / (name + ".tga")
    target = output / relative
    target.parent.mkdir(parents=True, exist_ok=True)
    texture = Image.new("RGBA", coverage.size, (255, 255, 255, 255))
    texture.putalpha(coverage)
    texture.save(target)
    return relative.as_posix()


def generate(source, output):
    basis = json.loads((ROOT / "tools/ova/release_asset_origins.json").read_bytes())
    approved = basis["gamecode_assets"]
    variants = {}
    with ZipFile(source) as package:
        for i in range(1, 9):
            name = INPUT_NAME.format(i)
            raw = package.read(name)
            if sha256(raw).hexdigest() != approved[name]["sha256"]:
                raise ValueError(f"Unexpected stain source: {name}")
            coverage = Image.open(BytesIO(raw)).convert("RGBA").getchannel("A")
            basename = f"stain_{i:02}"
            variants[basename] = write_coverage(output, basename, coverage)
    for i in range(1, 4):
        basename = f"pool_{i:02}"
        mask = ROOT / "gamecode/assets/gfx/ova_gore/pools" / f"wet_round_{i:02}.tga"
        coverage = Image.open(mask).convert("RGBA").getchannel("A")
        variants[basename] = write_coverage(output, basename, coverage)
    variants["smear"] = write_coverage(output, "smear", smear_mask())
    shader = output / SCRIPT
    shader.parent.mkdir(parents=True, exist_ok=True)
    shader.write_text("\n".join(f"""ova/blood/contact_{name}
{{
    polygonOffset
    sort decal
    surfaceparm trans
    surfaceparm nonsolid
    {{
        clampmap {texture}
        blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
        rgbGen vertex
        alphaGen vertex
    }}
}}
""" for name, texture in variants.items()), encoding="ascii", newline="\n")
    return [*variants.values(), SCRIPT.as_posix()]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Core PK3 with current procedural masks")
    parser.add_argument("output", type=Path, help="Destination asset tree")
    args = parser.parse_args()
    generate(args.source, args.output)
