#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake original, repeatable impact spatters into the OVA Gauntlet UV atlas."""

from pathlib import Path
from math import ceil, cos, floor, sin
from random import Random
from struct import pack, pack_into, unpack_from
from zlib import compress, crc32

from PIL import Image


ROOT = Path(__file__).resolve().parents[2] / "gamecode/assets"
MODELS = ROOT / "models/ova/weapons"
MATERIALS = ("brushed_alloy", "graphite", "gunmetal", "red_armor")
LAYOUTS = ((1.8, -1.4, .60), (-1.5, -1.9, -.79), (.5, -2.4, .20))
BLADE_COVERAGE = (1.12, 1.36, 1.63, 1.94)
STAIN_COUNT = len(LAYOUTS) * len(BLADE_COVERAGE)
# The opaque albedo carries the high-frequency edge. The 512 px response maps
# keep all twelve existing skins within a smaller resident texture budget.
RESPONSE_SIZE = (512, 512)
STAIN_F0 = 10
STAIN_SMOOTHNESS = 153


def read_tga(path):
    raw = path.read_bytes()
    width, height, depth, flags = unpack_from("<HHBB", raw, 12)
    assert raw[2] == 10 and depth == 24 and flags == 32, path
    pixels = bytearray()
    offset = 18 + raw[0]
    while len(pixels) < width * height * 3:
        code = raw[offset]
        count = (code & 127) + 1
        offset += 1
        size = 3 if code & 128 else 3 * count
        packet = raw[offset:offset + size]
        pixels.extend(packet * count if code & 128 else packet)
        offset += size
    assert len(pixels) == width * height * 3
    pixels[0::3], pixels[2::3] = pixels[2::3], pixels[0::3]
    return width, height, pixels


def write_png(path, width, height, pixels):
    def chunk(name, data):
        return pack(">I", len(data)) + name + data + pack(">I", crc32(name + data))
    stride = width * 3
    rows = b"".join(b"\0" + pixels[i:i + stride] for i in range(0, len(pixels), stride))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" +
                     chunk(b"IHDR", pack(">2I5B", width, height, 8, 2, 0, 0, 0)) +
                     chunk(b"IDAT", compress(rows, 9)) + chunk(b"IEND", b""))


def surfaces(data):
    offset = unpack_from("<i", data, 100)[0]
    for _ in range(unpack_from("<i", data, 84)[0]):
        fields = unpack_from("<i64s10i", data, offset)
        end = offset + fields[-1]
        yield fields, data[offset:end]
        offset = end
    assert offset == len(data)


def material(surface, fields):
    offset = fields[8]
    return surface[offset:offset + 64].split(b"\0")[0].decode()


def atlas_triangles(path, width, height, blade):
    for fields, surface in surfaces(path.read_bytes()):
        if not material(surface, fields).endswith(MATERIALS):
            continue
        coords = [unpack_from("<2f", surface, fields[9] + i * 8) for i in range(fields[5])]
        points = [tuple(value / 64 for value in unpack_from("<3h", surface, fields[10] + i * 8))
                  for i in range(fields[5])]
        for face in range(fields[6]):
            ids = unpack_from("<3i", surface, fields[7] + face * 12)
            world = [points[i] for i in ids]
            if not blade and max(row[0] for row in world) < 5.25:
                continue
            uv = [(coords[i][0] * width - .5, coords[i][1] * height - .5) for i in ids]
            yield uv, world


def droplets(variant, blade, coverage=1.0):
    y, z, angle = LAYOUTS[variant]
    rng = Random(10331 + variant * 493 + blade)
    if blade:
        # Give each blade pattern a clear central mark, a separate hit near
        # the opposite tip, and elongated streaks between the smaller drops.
        major = [(y, z, 1.25, .61), (y * .45, z * .95, .84, .40),
                 (-y * .8 + .15, 2.40 - .20 * variant, .92, .46),
                 (y * .24 - .5, 1.45 + .40 * variant, .69, .30),
                 (-2.48 + .22 * variant, -.86 + .34 * variant, .90, .43),
                 (2.50 - .21 * variant, .93 - .45 * variant, .85, .40)]
        satellites = 49
    else:
        # Project the housing around its blade-facing edge, with much sparser
        # flecks than the blade itself.
        y, z = y * .75 + 2.4, 2.65 + .18 * variant
        major = [(y, z, .38, .16)]
        satellites = 17
    specs = [(u, v, a, b, angle, .90 if blade else .62) for u, v, a, b in major]
    for _ in range(satellites):
        u = y + rng.gauss(0, 1.36 if blade else .79)
        v = z + rng.gauss(0, 1.12 if blade else .59)
        radius = rng.uniform(.045, .26 if blade else .21) * (1 if blade else .78)
        specs.append((u, v, radius * rng.uniform(1.1, 2), radius, angle + rng.uniform(-1, 1),
                      rng.uniform(.38, .78)))
    return [(u, v, a * coverage, b * coverage, cos(theta), sin(theta), opacity)
            for u, v, a, b, theta, opacity in specs]


def splatter(pattern, u, v):
    peak = 0.0
    ragged = .065 * sin(39 * u + 22 * v) + .051 * sin(72 * v - 48 * u)
    for x, y, major, minor, c, s, opacity in pattern:
        dx, dy = u - x, v - y
        if abs(dx) > major * 1.1 or abs(dy) > major * 1.1:
            continue
        along = (dx * c + dy * s) / major
        across = (dy * c - dx * s) / minor
        distance = along * along + across * across + ragged
        if distance < 1.0:
            peak = max(peak, opacity * min(1.0, (1.0 - distance) * 5.5))
    return peak


def paint(mask, triangles, pattern, blade, width, height):
    for (a, b, c), world in triangles:
        det = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(det) < .000001:
            continue
        for y in range(max(0, ceil(min(a[1], b[1], c[1]))), min(height, floor(max(a[1], b[1], c[1])) + 1)):
            for x in range(max(0, ceil(min(a[0], b[0], c[0]))), min(width, floor(max(a[0], b[0], c[0])) + 1)):
                u = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / det
                v = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / det
                weight = 1 - u - v
                if min(u, v, weight) < -.00001:
                    continue
                forward, side, up = (u * world[0][i] + v * world[1][i] + weight * world[2][i] for i in range(3))
                if blade:
                    alpha = splatter(pattern, side + .15 * forward, up)
                else:
                    gate = max(0, min(1, (forward - 5.25) / 2.4))
                    if gate == 0:
                        continue
                    alpha = gate * splatter(pattern, side + .30 * forward, up + .08 * forward)
                index = y * width + x
                mask[index] = max(mask[index], round(255 * alpha))


def inject_shader_variants(path):
    """Only patch the MD3 shader tables and offsets. Keep every mesh byte."""
    data = path.read_bytes()
    original_end = unpack_from("<i", data, 104)[0]
    assert original_end == len(data)
    start = unpack_from("<i", data, 100)[0]
    output = bytearray(data[:start])
    for fields, surface in surfaces(data):
        shader = material(surface, fields)
        if shader.endswith(MATERIALS):
            insertion = fields[8] + 68
            previous_end = fields[8] + fields[4] * 68
            extra = b"".join(pack("<64si", f"{shader}_stain{i}".encode(), 0)
                             for i in range(1, STAIN_COUNT + 1))
            delta = len(extra) - (previous_end - insertion)
            current = bytearray(surface[:insertion] + extra + surface[previous_end:])
            pack_into("<i", current, 76, STAIN_COUNT + 1)
            for field in (7, 9, 10, 11):
                value = fields[field]
                if value >= previous_end:
                    pack_into("<i", current, 68 + (field - 2) * 4, value + delta)
            output.extend(current)
        else:
            output.extend(surface)
    pack_into("<i", output, 104, len(output))
    if output != data:
        path.write_bytes(output)


def write_stain_materials(index, dimensions, coverage, clean_specular, clean_pbr):
    mask = Image.frombytes("L", dimensions, bytes(coverage)).resize(RESPONSE_SIZE, Image.Resampling.BOX)
    wet_specular = Image.new("RGBA", RESPONSE_SIZE, (STAIN_F0, STAIN_F0, STAIN_F0, STAIN_SMOOTHNESS))
    specular = Image.composite(wet_specular, clean_specular, mask)
    wet_pbr = Image.new("RGB", RESPONSE_SIZE, (STAIN_SMOOTHNESS, 0, 0))
    pbr = Image.composite(wet_pbr, clean_pbr, mask)
    pbr = Image.merge("RGB", (pbr.getchannel("R"), pbr.getchannel("G"), clean_pbr.getchannel("B")))
    specular.save(MODELS / f"gauntlet_stain_{index}_specular.png", compress_level=6)
    pbr.save(MODELS / f"gauntlet_stain_{index}_pbr.png", compress_level=6)


def main():
    width, height, original = read_tga(MODELS / "gauntlet_baked.tga")
    blade = list(atlas_triangles(MODELS / "gauntlet_barrel.md3", width, height, True))
    housing = list(atlas_triangles(MODELS / "gauntlet.md3", width, height, False))
    with Image.open(MODELS / "gauntlet_specular.png") as image:
        # Specular alpha stores gloss. Filter it independently of reflectance.
        clean_specular = Image.merge("RGBA", [band.resize(RESPONSE_SIZE, Image.Resampling.BOX) for band in image.split()])
    with Image.open(MODELS / "gauntlet_pbr.png") as image:
        clean_pbr = image.resize(RESPONSE_SIZE, Image.Resampling.BOX)
    for index in range(STAIN_COUNT):
        stage, variant = divmod(index, len(LAYOUTS))
        pixels = bytearray(original)
        material_mask = bytearray(width * height)
        for geometry, is_blade, color in ((blade, True, (88, 11, 18)), (housing, False, (86, 16, 19))):
            mask = bytearray(width * height)
            coverage = BLADE_COVERAGE[stage] if is_blade else 1.0
            paint(mask, geometry, droplets(variant, is_blade, coverage), is_blade, width, height)
            assert sum(bool(alpha) for alpha in mask) > 100
            for texel, alpha in enumerate(mask):
                if not alpha:
                    continue
                material_mask[texel] = max(material_mask[texel], alpha)
                base = texel * 3
                for channel in range(3):
                    pixels[base + channel] = (pixels[base + channel] * (255 - alpha) + color[channel] * alpha) // 255
        write_png(MODELS / f"gauntlet_stain_{index+1}.png", width, height, pixels)
        write_stain_materials(index + 1, (width, height), material_mask, clean_specular, clean_pbr)
    shader = "// Original OVA Gauntlet splatter variants. The clean shaders are unchanged.\n"
    for suffix in MATERIALS:
        for variant in range(1, STAIN_COUNT + 1):
            shader += (f"models/ova/weapons/gauntlet_{suffix}_stain{variant}\n{{\n    {{\n"
                       "        stage diffuseMap\n"
                       f"        clampmap models/ova/weapons/gauntlet_stain_{variant}.png\n"
                       "        rgbGen lightingDiffuse\n    }\n"
                       "    {\n        stage normalMap\n"
                       "        clampmap models/ova/weapons/gauntlet_normal.png\n    }\n"
                       "    {\n        stage specularMap\n"
                       f"        clampmap models/ova/weapons/gauntlet_stain_{variant}_specular.png\n    }}\n"
                       "    {\n        stage pbrMap\n"
                       f"        clampmap models/ova/weapons/gauntlet_stain_{variant}_pbr.png\n    }}\n}}\n\n")
    (ROOT / "scripts/ova_gauntlet_stains.shader").write_text(shader.rstrip() + "\n", encoding="ascii", newline="\n")
    for path in sorted(MODELS.glob("gauntlet*.md3")):
        inject_shader_variants(path)


if __name__ == "__main__":
    main()
