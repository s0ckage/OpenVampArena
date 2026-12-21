# SPDX-License-Identifier: GPL-2.0-or-later
"""Rebake owner-authored colors and chipped finishes on existing OVA MD3 UVs."""

from argparse import ArgumentParser
from hashlib import sha256
import json
from pathlib import Path
import sys


def source_materials(directory, receipt, only=None):
    import bpy
    from export_ova_weapon_models import WEAPONS, material_input, material_name

    report = {}
    for name, stem, *_ in WEAPONS:
        if only and stem not in only:
            continue
        path = directory / (name + ".blend")
        bpy.ops.wm.open_mainfile(filepath=str(path.resolve()))
        materials = {mat for obj in bpy.context.scene.objects
                     if obj.type == "MESH" and obj.name != "Stage floor" and not obj.hide_render
                     for mat in obj.data.materials if mat}
        entries = {}
        for material in sorted(materials, key=lambda item: item.name):
            tint, _, _, emitting = material_input(material)
            entries[material_name(material)] = dict(linearTint=tint, emissive=emitting)
        report[stem] = dict(sourceSha256=sha256(path.read_bytes()).hexdigest(), materials=entries)
    receipt.write_text(json.dumps(report, indent=2) + "\n", encoding="ascii")


def runtime_albedo(models, output, receipt, only=None, *, preserve_detail=False):
    import numpy as np
    from PIL import Image
    from author_ova_weapon_channels import collect_bevel_edges, rasterize_triangle, surface_chart, WEAPONS
    from prepare_hq_models import load_model

    manifest = json.loads(receipt.read_text(encoding="ascii"))
    output.mkdir(parents=True, exist_ok=True)
    result = {}
    for weapon in WEAPONS:
        if only and weapon not in only:
            continue
        palette = manifest[weapon]["materials"]
        wear_finishes = {name.removesuffix("_front") for name, material in palette.items()
                         if not material["emissive"]}
        filename = weapon + "_baked.tga"
        with Image.open(models / filename) as image:
            old = np.asarray(image.convert("RGB"))
        size = old.shape[0]
        if size != old.shape[1]:
            raise ValueError(f"Non-square atlas for {weapon}")
        covered = np.zeros((size, size), dtype=bool)
        emitter = np.zeros_like(covered)
        wear_texels = 0
        baked = old.copy() if preserve_detail else np.zeros_like(old)
        parts = (weapon, "gauntlet_barrel") if weapon == "gauntlet" else (weapon,)
        for part in parts:
            model = load_model((models / (part + ".md3")).read_bytes())
            charts = [surface_chart(surface, weapon) for surface in model.surfaces]
            edges = collect_bevel_edges(charts, {"convex": 0, "concave": 0}, wear_finishes=wear_finishes)
            for surface, (name, finish, uv, vertices, faces) in enumerate(charts):
                material = palette.get(name.removeprefix(weapon + "_"), palette.get(finish))
                if material is None:
                    raise ValueError(f"Missing Blender material tint for {name}")
                tint = np.array(material["linearTint"], dtype=float)
                xyz = vertices[:, :3] / 64.0
                for index, triangle in enumerate(faces):
                    points = xyz[list(triangle)]
                    chart = uv[list(triangle)]
                    raster = rasterize_triangle(chart, points, size)
                    if raster is None:
                        continue
                    region, mask, positions, _, _ = raster
                    covered[region][mask] = True
                    if material["emissive"]:
                        emitter[region][mask] = True
                        continue
                    strength = np.zeros(len(positions))
                    for opposite, face_normal, adjacent_normal in edges.get((surface, index), ()):
                        i, j = (opposite + 1) % 3, (opposite + 2) % 3
                        if adjacent_normal @ (points[opposite] - points[i]) >= 0:
                            continue
                        edge = points[j] - points[i]
                        length = np.linalg.norm(edge)
                        tangent = edge / length
                        inward = np.cross(face_normal, tangent)
                        offset = positions - points[i]
                        altitude = abs((points[opposite] - points[i]) @ inward)
                        uv_length = np.linalg.norm(chart[j] - chart[i])
                        uv_offset = chart[opposite] - chart[i]
                        uv_edge = chart[j] - chart[i]
                        uv_altitude = abs(uv_edge[0] * uv_offset[1] - uv_edge[1] * uv_offset[0]) / uv_length
                        # Index damage along the welded edge so chips meet on both UV charts.
                        start = min(tuple(points[i]), tuple(points[j]))
                        distance = np.clip(offset @ tangent, 0, length)
                        if start != tuple(points[i]):
                            distance = length - distance
                        phase = np.dot(start, (.87, 1.43, 2.13))
                        patches = np.clip((np.sin(distance * 1.9 + phase) +
                                           .65 * np.sin(distance * 5.7 - phase) - .15) / .95, 0, 1)
                        chips = np.clip((np.sin(distance * 13 + 2.3 * phase) +
                                         .45 * np.sin(distance * 31 - phase) - .25) / .85, 0, 1)
                        width = min(.72, altitude * .36, altitude * 19 / (size * uv_altitude))
                        width *= .36 + .46 * patches + .18 * chips
                        weight = np.maximum(0, 1 - np.abs(offset @ inward) / width)
                        abrasion = (.07 + .52 * patches + .38 * chips) * weight ** 1.25
                        strength = np.maximum(strength, abrasion)
                    wear_texels += int(np.count_nonzero(strength))
                    # Exposed alloy stays muted. Polymer abrades to grey without a metal glint.
                    if finish == "black_polymer":
                        worn = .32 * tint + np.array((.078, .083, .088))
                    elif finish.endswith("_armor"):
                        worn = .18 * tint + np.array((.28, .29, .30))
                    else:
                        worn = .25 * tint + np.array((.29, .30, .31))
                    if preserve_detail:
                        # Keep the remaster grain and add the exposed finish at the edge.
                        base = old[region][mask].astype(np.float32) / 255.0
                        base = np.where(base <= .04045, base / 12.92, ((base + .055) / 1.055) ** 2.4)
                        delta = np.maximum(worn - tint, 0.03)
                        linear = base + delta * (1.0 - base) * strength[:, None]
                    else:
                        linear = tint + (worn - tint) * strength[:, None]
                    srgb = np.where(linear <= .0031308, 12.92 * linear, 1.055 * linear ** (1 / 2.4) - .055)
                    pixels = np.rint(srgb * 255).astype(np.uint8)
                    if preserve_detail:
                        pixels[strength == 0] = old[region][mask][strength == 0]
                    baked[region][mask] = pixels
        baked[emitter] = old[emitter]
        face_texels = int((covered & ~emitter).sum())
        # Extend nearest chart texels into unused margins for mip filtering.
        for _ in range(3 if preserve_detail else max(8, size // 128)):
            occupied = covered.copy()
            for dst, src in ((np.s_[1:, :], np.s_[:-1, :]), (np.s_[:-1, :], np.s_[1:, :]),
                             (np.s_[:, 1:], np.s_[:, :-1]), (np.s_[:, :-1], np.s_[:, 1:])):
                new = occupied[src] & ~covered[dst]
                baked[dst][new] = baked[src][new]
                covered[dst][new] = True
        final = output / filename
        Image.fromarray(baked).save(final, compression="tga_rle", orientation=1)
        result[weapon] = dict(resolution=size, litMaterialTexels=face_texels,
                              edgeWearTexels=wear_texels, originalEmissiveTexels=int(emitter.sum()),
                              sha256=sha256(final.read_bytes()).hexdigest())
        print(weapon, result[weapon], flush=True)
    (output / "albedo-proof.json").write_text(json.dumps(result, indent=2) + "\n", encoding="ascii")


if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("materials", type=Path, help="Tint receipt produced from the Blender masters")
    parser.add_argument("--source", type=Path, help="Blender master directory. Run this mode through Blender.")
    parser.add_argument("--models", type=Path, help="Existing MD3s and albedo atlases")
    parser.add_argument("--output", type=Path, help="Staging directory for the new albedos")
    parser.add_argument("--only", nargs="+",
                        choices=("gauntlet", "grenadel", "lightning", "machinegun", "plasma", "railgun", "rocketl", "shotgun"),
                        help="Restrict the rebake to these weapon atlases.")
    parser.add_argument("--preserve-detail", action="store_true",
                        help="Add only edge wear to the existing albedo texture.")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else None)
    if args.source:
        source_materials(args.source, args.materials, args.only)
    elif args.models and args.output:
        runtime_albedo(args.models, args.output, args.materials, args.only, preserve_detail=args.preserve_detail)
    else:
        parser.error("provide --source, or both --models and --output")
