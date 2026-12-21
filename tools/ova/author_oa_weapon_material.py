#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake OpenArena weapon materials on verified original MD3 UV charts."""

import argparse
from hashlib import file_digest, sha256
from io import BytesIO
from pathlib import Path
from zipfile import ZipFile

import numpy as np
from PIL import Image

from author_ova_weapon_channels import rasterize_triangle
from prepare_hq_models import load_model
from prepare_taunt_model import surface_sections


PK3_HASH = "5bf50ed038fe8098f32e2e9bec7184a763ae2030c8feccef1e8448f6bd7d027f"
PATCH_PK3_HASH = "a4c3827c7e7e0d7572240d67026e6045db9263bc6c2ca31a704ae96d8516419c"
TA_PK3_HASH = "17f6657d9e59e1afc2333474483786e9b2f9f530855d3bb36428780781fe54aa"
TA_WEAPONS = {"nailgun", "proxmine", "vulcan"}
WEAPONS = {
    "plasma": ("",),
    "railgun": ("", "_1", "_2"),
    "rocketl": ("",),
    "grenadel": ("", "_1", "_2"),
    "shotgun": ("", "_1", "_2"),
    "lightning": ("", "_1", "_2"),
    "machinegun": ("",),
    "gauntlet": ("",),
    "bfg": ("",),
    "grapple": ("",),
    "nailgun": ("",),
    "proxmine": ("",),
    "vulcan": ("",),
}
GUIDE_IMAGE = {"grenadel": "newgren.tga", "shotgun": "skinoa.tga", "lightning": "skinlightning.tga",
               "machinegun": "mgun.tga", "gauntlet": "gauntlet2.TGA", "bfg": "bfgbody.tga", "grapple": "hookgun.tga", "nailgun": "nailgun.tga", "proxmine": "prox.tga"}
BODY_SHADER = {"grenadel": "newgren.tga", "shotgun": "skinoa", "lightning": "skinlightning",
               "gauntlet": "gauntlet2", "bfg": "bfgbody", "grapple": "hookgun", "nailgun": "nailgun", "proxmine": "prox"}
BARREL_GUIDE = {"machinegun": ("mgun", "mgun.tga"), "gauntlet": ("gauntlet1", "gauntlet1.TGA"),
                "bfg": ("bfgbody", "bfgbody.tga"), "grapple": ("hook", "hook.tga"), "vulcan": ("skin", "skin.tga")}
GRAIN_SEEDS = {"plasma": 87231, "railgun": 87197, "rocketl": 89033, "grenadel": 90217,
               "shotgun": 91453, "lightning": 92311, "machinegun": 93053,
               "gauntlet": 94439, "bfg": 95227, "grapple": 96001,
               "nailgun": 97303, "proxmine": 98047, "vulcan": 99401}
MASTER_SIZE = 2048
RUNTIME_SIZE = 1024


def weapon_directory(weapon):
    return f"models/{'weapons' if weapon in TA_WEAPONS else 'weapons2'}/{weapon}"


def source_members(pack, weapon, part="body"):
    with pack.open("rb") as stream:
        expected = TA_PK3_HASH if weapon in TA_WEAPONS else PATCH_PK3_HASH if weapon == "grapple" else PK3_HASH
        if file_digest(stream, "sha256").hexdigest() != expected:
            raise ValueError("Expected the approved stock OpenArena archive for this weapon")
    with ZipFile(pack) as source:
        prefix = weapon_directory(weapon) + "/"
        suffixes = ("_barrel",) if part == "barrel" else WEAPONS[weapon]
        members = {f"{weapon}{suffix}.md3": source.read(f"{prefix}{weapon}{suffix}.md3") for suffix in suffixes}
        guide = BARREL_GUIDE[weapon][1] if part == "barrel" else GUIDE_IMAGE.get(weapon, "skin.tga")
        return members, source.read(prefix + guide)


def shader_name(path):
    return path.encode("ascii").ljust(64, b"\0")


def to_rgb(values):
    return np.rint(255.0 * np.clip(values, 0.0, 1.0)).astype(np.uint8)


def skin_surfaces(md3, weapon, part="body"):
    model = load_model(md3)
    leaf = BARREL_GUIDE[weapon][0] if part == "barrel" else BODY_SHADER.get(weapon, "skin")
    material_shader = f"{weapon_directory(weapon)}/{leaf}".encode("ascii")
    position = model.header[10]
    matches = []
    for surface in model.surfaces:
        header = surface[0]
        fields = surface_sections(surface)
        if fields[1][:64].partition(b"\0")[0].replace(b"\\", b"/") == material_shader:
            matches.append((position + header[8], fields))
        position += header[11]
    if not matches:
        raise ValueError(f"No matching stock skin surface for {weapon}")
    return matches


def model_triangles(models, weapon, part):
    for index, md3 in enumerate(models.values()):
        for sub_index, (_, (_, _, coords, points, faces)) in enumerate(skin_surfaces(md3, weapon, part)):
            uv = np.frombuffer(coords, dtype="<f4").reshape(-1, 2)
            xyz = np.frombuffer(points, dtype="<i2").reshape(-1, 4)[:, :3] / 64.0
            for face in faces:
                indices = list(face)
                yield index + sub_index, uv[indices], xyz[indices]


def bake(models, reference, weapon, part="body"):
    size = MASTER_SIZE
    colors = np.asarray(Image.open(BytesIO(reference)).convert("RGB").resize((size, size), Image.Resampling.BICUBIC))
    normal = np.full((size, size, 3), (128, 128, 255), np.uint8)
    albedo = np.zeros((size, size, 3), np.uint8)
    material = np.zeros_like(albedo)
    emission = np.zeros_like(albedo)
    specular = np.zeros((size, size, 4), np.uint8)
    occupied = np.zeros((size, size), dtype=bool)

    rng = np.random.default_rng(GRAIN_SEEDS[weapon] + (7 if part == "barrel" else 0))
    frequencies = rng.normal(size=(10, 3)) * (1.0, 6.5, 4.2)
    frequencies[:2] *= 0.28
    phases = rng.uniform(0.0, 2.0 * np.pi, size=10)
    height = np.array([0.024, 0.014, 0.006, 0.006, 0.004, 0.004, 0.004, 0.002, 0.002, 0.002])

    for lod, uv, xyz in model_triangles(models, weapon, part):
        result = rasterize_triangle(uv, xyz, size)
        if result is None:
            continue
        region, mask, position, tangent, bitangent = result
        # Author LOD0 first. Additional LOD triangles only fill atlas texels
        # absent from the finer chart so identical UVs retain one finish.
        if lod:
            uncovered = ~occupied[region][mask]
            if not uncovered.any():
                continue
            mask[mask] = uncovered
            position = position[uncovered]
        guide = colors[region][mask].astype(np.float32) / 255.0
        red, green, blue = guide.T
        luma = guide @ np.array([0.2126, 0.7152, 0.0722])
        # Keep the stock copper panels, blue power cells and dark grip mapped
        # to their original UV regions. The finish itself is made in 3D.
        copper = np.clip((red - blue) * 6.0, 0.0, 1.0)
        if weapon == "plasma":
            cell = np.clip((blue - red - 0.095) * 5.5, 0.0, 1.0)
        elif weapon == "railgun":
            # Green inscription and indicator pixels only. The animated
            # user-colored energy and translucent glass keep stock shaders.
            cell = np.clip((green - np.maximum(blue, red) - .11) * 6.5, 0.0, 1.0)
        elif weapon == "lightning":
            # Teal conductive strips and small cyan components can emit.
            # The large cobalt-painted panels remain ordinary painted metal.
            cell = np.clip((np.minimum(blue, green) - red - .12) * 5.1, 0.0, 1.0)
        elif weapon == "proxmine":
            cell = np.clip((red - np.maximum(blue, green) - .21) * 5.0, 0.0, 1.0)
        else:
            cell = np.zeros_like(luma)
        if weapon == "shotgun":
            copper = np.clip((green - blue) * 7.3, 0.0, 0.93)
        elif weapon == "lightning":
            copper = np.clip((blue - red) * 3.6, 0.0, 0.91)
        elif weapon in ("machinegun", "grapple"):
            copper = np.clip((blue + green - 2.0 * red) * 4.0, 0.0, 0.85)
        polymer = np.clip((0.24 - luma) * 4.0, 0.0, 1.0) * (1.0 - copper) * (1.0 - cell)
        phase = position @ frequencies.T + phases
        grain = np.sin(phase[:, 2:]).mean(axis=1)
        gradient = (np.cos(phase) * height) @ frequencies
        gradient *= (1.0 - 0.72 * cell + 0.36 * polymer)[:, None]
        slope = np.stack((-gradient @ tangent, -gradient @ bitangent, np.ones(len(position))), axis=1)
        slope /= np.linalg.norm(slope, axis=1, keepdims=True)
        normal[region][mask] = to_rgb(0.5 + slope * 0.5)

        edge = np.clip((luma - 0.24) * 2.1, 0.0, 0.55)
        wear = edge * np.clip((grain - 0.28) * 1.6, 0.0, 0.38)
        steel = np.array([0.26, 0.30, 0.35]) * (0.55 + 1.7 * luma[:, None])
        coat = np.array([0.47, 0.236, 0.145]) * (0.54 + 1.32 * luma[:, None])
        if weapon == "railgun":
            # Keep the cool oxide band and yellow hazard markings as painted
            # regions of the stock rail body while adding directional relief.
            oxide = np.clip((green + blue - 2.0 * red) * 3.3, 0.0, 0.88)
            steel = steel * (1.0 - oxide[:, None]) + oxide[:, None] * np.array([.21, .40, .38])
            warning = np.clip((np.minimum(red, green) - blue - .18) * 4.0, 0.0, 0.92)
            coat = coat * (1.0 - warning[:, None]) + warning[:, None] * np.array([.68, .53, .074])
        if weapon in ("rocketl", "grenadel"):
            # Stock colors identify the lacquer mask. Use fresh object-space
            # grain, cast pores and edge wear over the dark original body.
            steel *= (0.74 if weapon == "rocketl" else 0.92)
            palette = (0.43, 0.265, 0.163) if weapon == "rocketl" else (0.51, 0.328, 0.097)
            coat = np.array(palette) * (0.59 + 1.52 * luma[:, None])
        elif weapon == "shotgun":
            steel *= 0.83
            coat = np.array([.245, .275, .146]) * (0.66 + 1.45 * luma[:, None])
        elif weapon == "lightning":
            steel *= 0.86
            coat = np.array([.098, .218, .366]) * (0.59 + 1.78 * luma[:, None])
        elif weapon == "machinegun":
            steel *= .87
            coat = np.array([.19, .261, .31]) * (.62 + 1.51 * luma[:, None])
        elif weapon == "gauntlet":
            steel *= 1.05 if part == "barrel" else .76
            coat = np.array([.40, .25, .12]) * (.61 + 1.48 * luma[:, None])
        elif weapon == "bfg":
            steel *= .68
            coat = np.array([.28, .36, .15]) * (.63 + 1.40 * luma[:, None])
        elif weapon == "grapple":
            steel *= .91
            coat = np.array([.17, .29, .35]) * (.56 + 1.66 * luma[:, None])
        elif weapon == "nailgun":
            steel *= .80
            coat = np.array([.38, .25, .173]) * (.59 + 1.50 * luma[:, None])
        elif weapon == "proxmine":
            steel = np.array([.163, .221, .30]) * (.54 + 1.67 * luma[:, None])
            coat = np.array([.30, .211, .137]) * (.65 + 1.55 * luma[:, None])
        elif weapon == "vulcan":
            steel = np.array([.278, .293, .321]) * (.59 + 1.66 * luma[:, None])
            copper *= .2
        body = steel * (1.0 - copper[:, None]) + coat * copper[:, None]
        body *= (1.0 - 0.32 * polymer + 0.20 * grain)[:, None]
        body += wear[:, None] * np.array([0.25, 0.27, 0.30])
        cell_color = (0.075, 0.20, 0.34) if weapon == "plasma" else (0.19, 0.32, 0.068)
        if weapon == "lightning":
            cell_color = (.053, .29, .35)
        elif weapon == "proxmine":
            cell_color = (.45, .074, .029)
        body = body * (1.0 - cell[:, None]) + cell[:, None] * np.array(cell_color)
        # Small relief-light contribution survives the GL1 baked path.
        body *= (0.94 + 0.11 * slope[:, 0] + 0.06 * slope[:, 1] + 0.08 * edge)[:, None]
        albedo[region][mask] = to_rgb(body)
        light_color = (0.035, 0.20, 0.36) if weapon == "plasma" else (0.08, 0.21, 0.021)
        if weapon == "lightning":
            light_color = (.038, .31, .37)
        elif weapon == "proxmine":
            light_color = (.47, .053, .015)
        emission[region][mask] = to_rgb(cell[:, None] * np.array(light_color))

        gloss = np.clip(0.51 - 0.25 * polymer - 0.14 * copper + 0.26 * cell + grain * 0.09, 0.1, 0.86)
        metal = np.clip(0.77 * (1.0 - copper) * (1.0 - polymer) * (1.0 - cell) + 0.30 * wear, 0.0, 0.94)
        cavity = np.clip((0.24 - luma) * 1.9 + 0.08 * (1.0 - slope[:, 2]), 0.0, 0.38)
        material[region][mask] = to_rgb(np.stack((gloss, metal, cavity), axis=1))
        reflectance = 0.045 + metal * 0.20 + cell * 0.04
        specular[region][mask] = to_rgb(np.stack((reflectance, reflectance, reflectance, gloss), axis=1))
        occupied[region][mask] = True

    charts = int(occupied.sum())
    if charts < size * size // (128 if part == "barrel" else 8):
        raise ValueError("Insufficient covered stock UV area")
    textures = dict(albedo=albedo, normal=normal, pbr=material, specular=specular)
    if weapon in ("plasma", "railgun", "lightning", "proxmine"):
        textures["emission"] = emission
    for _ in range(8):
        old = occupied.copy()
        for dst, src in (
            (np.s_[1:, :], np.s_[:-1, :]), (np.s_[:-1, :], np.s_[1:, :]),
            (np.s_[:, 1:], np.s_[:, :-1]), (np.s_[:, :-1], np.s_[:, 1:]),
        ):
            fill = old[src] & ~occupied[dst]
            for layer in textures.values():
                layer[dst][fill] = layer[src][fill]
            occupied[dst][fill] = True
    return textures, charts


def main(default="plasma"):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stock_pk3", type=Path)
    parser.add_argument("runtime", type=Path)
    parser.add_argument("masters", type=Path)
    parser.add_argument("--weapon", choices=tuple(WEAPONS), default=default)
    args = parser.parse_args()
    args.runtime.mkdir(parents=True, exist_ok=True)
    args.masters.mkdir(parents=True, exist_ok=True)
    parts = ("body", "barrel") if args.weapon in BARREL_GUIDE else ("body",)
    for part in parts:
        models, guide = source_members(args.stock_pk3, args.weapon, part)
        textures, charts = bake(models, guide, args.weapon, part)
        material = "barrel_material" if part == "barrel" else "material"
        prefix = "barrel_" if part == "barrel" else ""
        new_shader = shader_name(f"models/ova/oa/{args.weapon}/{material}")
        for name, data in models.items():
            retargeted = bytearray(data)
            old_slots = [(offset, fields[1][:64]) for offset, fields in skin_surfaces(data, args.weapon, part)]
            for offset, old_shader in old_slots:
                assert retargeted[offset:offset + 64] == old_shader
                retargeted[offset:offset + 64] = new_shader
            output = bytes(retargeted)
            for offset, old_shader in old_slots:
                retargeted[offset:offset + 64] = old_shader
            assert bytes(retargeted) == data
            (args.runtime / name).write_bytes(output)
            print(f"Stock {name} SHA-256 {sha256(data).hexdigest()}")
        for purpose, pixels in textures.items():
            image = Image.fromarray(pixels)
            image.save(args.masters / f"{prefix}{purpose}.png")
            reduced = image.resize((RUNTIME_SIZE, RUNTIME_SIZE), Image.Resampling.LANCZOS)
            if purpose == "normal":
                direction = np.asarray(reduced).astype(np.float32) / 127.5 - 1.0
                direction /= np.maximum(np.linalg.norm(direction, axis=2, keepdims=True), 1e-5)
                reduced = Image.fromarray(to_rgb(direction * 0.5 + 0.5))
            reduced.save(args.runtime / f"{prefix}{purpose}.png")
        print(f"Covered {part} master texels {charts} of {MASTER_SIZE ** 2}")


if __name__ == "__main__":
    main()
