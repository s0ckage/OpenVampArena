#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Refine bright wear on the existing OVA albedo charts."""

from argparse import ArgumentParser
from hashlib import sha256
import json
from pathlib import Path

import numpy as np
from PIL import Image

from author_ova_weapon_channels import (
    FINISHES, WEAPONS, collect_bevel_edges, rasterize_triangle, surface_chart,
)
from prepare_hq_models import load_model


LUMA = np.array([.2126, .7152, .0722], dtype=np.float32)


def wear_maps(models, weapon, size):
    owners = np.zeros((size, size), dtype=np.uint8)
    edges = np.zeros((size, size), dtype=np.float32)
    finishes = {finish: value for value, finish in enumerate(FINISHES, 1)}
    parts = (weapon, "gauntlet_barrel") if weapon == "gauntlet" else (weapon,)
    for part in parts:
        mesh = load_model((models / (part + ".md3")).read_bytes())
        charts = [surface_chart(surface, weapon) for surface in mesh.surfaces]
        folds = collect_bevel_edges(charts, {"convex": 0, "concave": 0}, wear_finishes=FINISHES)
        for surface, (_, finish, uv, vertices, faces) in enumerate(charts):
            material = finishes.get(finish, 255)
            for face, triangle in enumerate(faces):
                inds = list(triangle)
                points = vertices[inds, :3] / 64.0
                raster = rasterize_triangle(uv[inds], points, size)
                if raster is None:
                    continue
                region, mask, positions, _, _ = raster
                owners[region][mask] = material
                coverage = np.zeros(len(positions), dtype=np.float32)
                for opposite, normal, adjacent in folds.get((surface, face), ()):
                    a, b = points[(opposite + 1) % 3], points[(opposite + 2) % 3]
                    if adjacent @ (points[opposite] - a) >= 0:
                        continue
                    tangent = (b - a) / np.linalg.norm(b - a)
                    depth = np.abs((positions - a) @ np.cross(normal, tangent))
                    coverage = np.maximum(coverage, np.clip(1 - depth / .90, 0, 1))
                edges[region][mask] = coverage
    return owners, edges, finishes


def refine(original, owners, edges, finishes, weapon):
    edited = original.copy()
    report = {}
    for finish, material in finishes.items():
        mask = owners == material
        if not mask.any():
            continue
        colors = original[mask].astype(np.float32)
        luminance = colors @ LUMA
        fold = edges[mask]
        typical = np.median(colors[fold < .05], axis=0) if (fold < .05).any() else np.median(colors, axis=0)
        excess = luminance - typical @ LUMA
        shroud = weapon == "rocketl" and finish == "red_armor"
        # Retain grain and softer chips. Reduce the brighter shoulders of the
        # wear band, with an extra pass over strong projected paint wear.
        onset, extent = (3, 13) if shroud else (7, 33)
        bright = np.clip((excess - onset) / extent, 0, 1)
        bright = bright * bright * (3 - 2 * bright)
        band = (1 - .55 * fold) if shroud else (.35 + .65 * fold)
        reduction = bright * band * (.85 if shroud else .54)
        target = typical + np.minimum(excess, 0)[:, None]
        pixels = np.rint(colors + (target - colors) * reduction[:, None]).clip(0, 255).astype(np.uint8)
        edited[mask] = pixels
        report[finish] = {
            "changedTexels": int(np.count_nonzero(np.any(pixels != colors, axis=1))),
            "peakLumaBefore": round(float(luminance.max()), 2),
            "peakLumaAfter": round(float((pixels @ LUMA).max()), 2),
        }

    # Mirror the correction into mip gutters without sampling a neighbouring
    # chart, changing unlit paint or disturbing the existing gutter colour.
    occupied = owners > 0
    tested = occupied.copy()
    correction = edited.astype(np.int16) - original
    for _ in range(5):
        previous = tested.copy()
        for dst, src in ((np.s_[1:, :], np.s_[:-1, :]), (np.s_[:-1, :], np.s_[1:, :]),
                         (np.s_[:, 1:], np.s_[:, :-1]), (np.s_[:, :-1], np.s_[:, 1:])):
            add = previous[src] & ~tested[dst]
            correction[dst][add] = correction[src][add]
            tested[dst][add] = True
    assert not correction[owners == 255].any(), weapon
    return (original + correction).clip(0, 255).astype(np.uint8), report


def main(models, output):
    if models.resolve() == output.resolve():
        raise ValueError("Use a separate output directory")
    output.mkdir(parents=True, exist_ok=True)
    report = {}
    for weapon in WEAPONS:
        filename = f"{weapon}_baked.tga"
        with Image.open(models / filename) as source:
            original = np.asarray(source.convert("RGB"))
        assert original.shape[0] == original.shape[1], filename
        owners, edges, finishes = wear_maps(models, weapon, original.shape[0])
        edited, statistics = refine(original, owners, edges, finishes, weapon)
        result = output / filename
        Image.fromarray(edited).save(result, compression="tga_rle", orientation=1)
        report[weapon] = {"materials": statistics, "sha256": sha256(result.read_bytes()).hexdigest()}
    (output / "edge-wear.json").write_text(json.dumps(report, indent=2) + "\n", encoding="ascii")


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("models", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    main(args.models, args.output)
