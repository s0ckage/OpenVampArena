# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake OVA weapon normal, specular and PBR atlases from the shipped MD3 UV charts."""

import argparse
from collections import defaultdict
from pathlib import Path

import numpy as np
from PIL import Image

from prepare_hq_models import load_model
from prepare_taunt_model import surface_sections


WEAPONS = ("gauntlet", "grenadel", "lightning", "machinegun", "plasma", "railgun", "rocketl", "shotgun")

# Physical width per face, further limited to 7 master texels by the UV chart.
EDGE_WIDTH = 3.0 / 64
EDGE_MASTER_TEXELS = 7
EDGE_FACE_DOT_MAX = np.cos(np.deg2rad(26))
EDGE_FACE_DOT_MIN = np.cos(np.deg2rad(140))
EDGE_VERTEX_DOT_MAX = np.cos(np.deg2rad(14))
EDGE_ANGLE_LIMIT = np.deg2rad(14)
EDGE_PROFILE_POSITIONS = (0.0, 0.23, 0.50, 0.77, 1.0)
EDGE_PROFILE_STRENGTHS = (1.0, 0.86, 0.54, 0.15, 0.0)

# Uniform reflectance and gloss per finish. The edge bake supplies all normal
# variation, so flats stay smooth under direct lights and reflection probes.
FINISHES = {
    "black_polymer": ((.042, .045, .048), .22),
    "brushed_alloy": ((.39, .41, .44), .49),
    "graphite": ((.085, .089, .095), .31),
    "gunmetal": ((.23, .24, .255), .44),
    "orange_armor": ((.062, .061, .060), .38),
    "red_armor": ((.062, .060, .061), .38),
}

# Calibrated per-weapon specular response. Keep the authored painted and
# polymer finishes independent of the exposed metal.
WEAPON_FINISHES = {
    "rocketl": {"gunmetal": ((.30, .31, .33), .57), "brushed_alloy": ((.39, .41, .44), .56)},
    "grenadel": {"gunmetal": ((.20, .21, .23), .38), "brushed_alloy": ((.36, .38, .40), .40)},
    "machinegun": {"gunmetal": ((.21, .22, .24), .39), "brushed_alloy": ((.35, .37, .39), .42)},
    "shotgun": {"gunmetal": ((.23, .24, .255), .39), "brushed_alloy": ((.34, .36, .39), .40)},
}

# Painted metal uses the dielectric response of its outer coating.
METALLIC = {
    "black_polymer": 0.0, "brushed_alloy": 0.96, "graphite": 0.15,
    "gunmetal": 0.80, "orange_armor": 0.0, "red_armor": 0.0,
}


def rasterize_triangle(uv, xyz, size):
    chart = uv * size - .5
    basis = (chart[1:] - chart[0]).T
    if abs(np.linalg.det(basis)) < 1e-9:
        return None
    inverse = np.linalg.inv(basis)
    xmin, ymin = np.maximum(0, np.floor(chart.min(axis=0))).astype(int)
    xmax, ymax = np.minimum(size, np.ceil(chart.max(axis=0) + 1)).astype(int)
    region = np.s_[ymin:ymax, xmin:xmax]
    y, x = np.ogrid[ymin:ymax, xmin:xmax]
    x, y = x - chart[0, 0], y - chart[0, 1]
    u = inverse[0, 0] * x + inverse[0, 1] * y
    v = inverse[1, 0] * x + inverse[1, 1] * y
    inside = (u >= 0) & (v >= 0) & (u + v <= 1)
    if not inside.any():
        return None

    edges = xyz[1:] - xyz[0]
    tangent, uv_bitangent = (edges.T @ inverse).T
    face_normal = np.cross(edges[0], edges[1])
    area = np.linalg.norm(face_normal)
    tangent_length = np.linalg.norm(tangent)
    if min(area, tangent_length) < 1e-9:
        return None
    tangent /= tangent_length
    bitangent = np.cross(face_normal / area, tangent)
    if np.dot(bitangent, uv_bitangent) < 0:
        bitangent = -bitangent
    return region, inside, xyz[0] + u[inside, None] * edges[0] + v[inside, None] * edges[1], tangent, bitangent


def uncompressed_md3_normals(data):
    packed = data[:, 3].astype(np.uint16)
    yaw = (packed >> 8) * (np.pi / 128)
    polar = (packed & 255) * (np.pi / 128)
    return np.stack((np.cos(yaw) * np.sin(polar), np.sin(yaw) * np.sin(polar), np.cos(polar)), axis=1)


def surface_chart(surface, weapon):
    _, shader, coords, points, faces = surface_sections(surface)
    name = shader[:64].split(b"\0")[0].decode("ascii").rsplit("/", 1)[-1]
    finish = name.removeprefix(weapon + "_").removesuffix("_front")
    uv = np.frombuffer(coords, dtype="<f4").reshape(-1, 2)
    vertices = np.frombuffer(points, dtype="<i2", count=len(uv) * 4).reshape(-1, 4)
    return name, finish, uv, vertices, faces


def edge_has_clearance(edge, direction, triangles):
    # A short outward ray excludes intersecting local shells. Check the whole
    # edge at three interior stations; coincident endpoints don't cast a hit.
    corners = triangles[:, 0]
    sides_a, sides_b = (triangles[:, 1:] - corners[:, None]).transpose(1, 0, 2)
    crossed = np.cross(direction, sides_b)
    determinant = np.einsum("ij,ij->i", sides_a, crossed)
    visible = np.abs(determinant) > 1e-9
    a, b = edge
    for step in (.25, .50, .75):
        offset = a + step * (b - a) - corners[visible]
        inv = 1.0 / determinant[visible]
        u = np.einsum("ij,ij->i", offset, crossed[visible]) * inv
        cross = np.cross(offset, sides_a[visible])
        v = (cross @ direction) * inv
        distance = np.einsum("ij,ij->i", sides_b[visible], cross) * inv
        if np.any((u >= -1e-6) & (v >= -1e-6) & (u + v <= 1.000001) &
                  (distance > 1.0 / 64) & (distance <= 3 * EDGE_WIDTH)):
            return False
    return True


def collect_bevel_edges(surfaces, counts, *, wear_finishes=None):
    # MD3 may split a shared endpoint for separate UVs, material surfaces or
    # author normals. Weld only the original quantized position, within one part.
    edge_owners = defaultdict(list)
    triangles = []
    face_normals = []
    face_lit = []
    finishes = FINISHES if wear_finishes is None else wear_finishes
    max_dot = EDGE_FACE_DOT_MAX if wear_finishes is None else .974
    for surface_index, (_, finish, uv, vertices, faces) in enumerate(surfaces):
        xyz = vertices[:, :3]
        unit_normals = uncompressed_md3_normals(vertices)
        for face_index, indices in enumerate(faces):
            indices = list(indices)
            points = xyz[indices].astype(float) / 64.0
            vector = np.cross(points[1] - points[0], points[2] - points[0])
            length = np.linalg.norm(vector)
            if length < 1e-9:
                continue
            face_id = len(triangles)
            triangles.append(points)
            seam_normals = unit_normals[indices]
            vector /= length
            winding = 1 if vector @ seam_normals.sum(axis=0) >= 0 else -1
            face_normals.append(vector * winding)
            tex = uv[indices]
            face_lit.append(finish in finishes and abs(np.linalg.det(tex[1:] - tex[0])) > 1e-10)
            for opposite in range(3):
                i, j = (opposite + 1) % 3, (opposite + 2) % 3
                a, b = tuple(xyz[indices[i]]), tuple(xyz[indices[j]])
                direction = 1 if a < b else -1
                ends = seam_normals[[i, j] if direction > 0 else [j, i]]
                edge_owners[tuple(sorted((a, b)))].append(
                    (surface_index, face_index, opposite, face_id, winding * direction, ends))

    triangles = np.array(triangles)
    bevel_edges = defaultdict(list)
    for edge, owners in edge_owners.items():
        if len(owners) != 2:
            continue
        a, b = owners
        surf_a, index_a, opposite_a, face_a, winding_a, ends_a = a
        surf_b, index_b, opposite_b, face_b, winding_b, ends_b = b
        if winding_a == winding_b or not (face_lit[face_a] and face_lit[face_b]):
            continue
        n_a, n_b = face_normals[face_a], face_normals[face_b]
        agreement = n_a @ n_b
        if not EDGE_FACE_DOT_MIN <= agreement <= max_dot:
            continue
        # Smooth vertex normals can soften rendered lighting without removing a physical edge.
        if wear_finishes is None and np.all(np.einsum("ij,ij->i", ends_a, ends_b) > EDGE_VERTEX_DOT_MAX):
            continue

        edge = np.asarray(edge, dtype=float) / 64.0
        # Compare the opposite corners against the other outward plane. An
        # inconsistent wedge or coplanar overlap isn't a safe shared fold.
        side_a = n_b @ (triangles[face_a, opposite_a] - edge[0])
        side_b = n_a @ (triangles[face_b, opposite_b] - edge[0])
        if min(abs(side_a), abs(side_b)) < 1.0 / 64 or (side_a < 0) != (side_b < 0):
            continue
        bisector = n_a + n_b
        bisector /= np.linalg.norm(bisector)
        if not edge_has_clearance(edge, bisector, triangles):
            continue
        counts["convex" if side_a < 0 else "concave"] += 1
        bevel_edges[surf_a, index_a].append((opposite_a, n_a, n_b))
        bevel_edges[surf_b, index_b].append((opposite_b, n_b, n_a))
    return bevel_edges


def concave_occlusion(position, xyz, edges):
    # Baked contact shadows at inward folds. Leave the material albedo and
    # metallic F0 alone, and use the existing packed material AO channel.
    occlusion = np.zeros(len(position))
    for opposite, normal, adjacent in edges:
        i, j = (opposite + 1) % 3, (opposite + 2) % 3
        if adjacent @ (xyz[opposite] - xyz[i]) <= 0:
            continue
        along = xyz[j] - xyz[i]
        along /= np.linalg.norm(along)
        across = np.cross(normal, along)
        if across @ (xyz[opposite] - xyz[i]) < 0:
            across = -across
        depth = np.abs((position - xyz[i]) @ across)
        darkness = .42 * np.sqrt(max(0,1 - normal @ adjacent) * .5)
        weight = np.clip(1 - depth / .47,0,1)
        occlusion = np.maximum(occlusion,darkness * weight * weight * (3 - 2 * weight))
    return occlusion


def soften_edge_normals(normals, position, uv, xyz, tangent, bitangent, edges, size):
    strength = np.zeros(len(position))
    tilt = np.zeros((len(position), 2))
    for opposite, face_normal, adjacent_normal in edges:
        i, j = (opposite + 1) % 3, (opposite + 2) % 3
        edge = xyz[j] - xyz[i]
        towards_face = np.cross(face_normal, edge)
        towards_face /= np.linalg.norm(towards_face)
        world_altitude = abs((xyz[opposite] - xyz[i]) @ towards_face)
        uv_edge = uv[j] - uv[i]
        uv_offset = uv[opposite] - uv[i]
        uv_altitude = abs(uv_edge[0] * uv_offset[1] - uv_edge[1] * uv_offset[0]) / np.linalg.norm(uv_edge)
        # Preserve the true fold direction and dihedral-dependent strength.
        # Thin facets and short edges retain an undisturbed face interior.
        width = min(EDGE_WIDTH, .24 * np.linalg.norm(edge), .25 * world_altitude,
                    EDGE_MASTER_TEXELS * world_altitude / (uv_altitude * size))
        distance = np.abs((position - xyz[i]) @ towards_face)
        active = distance < width
        slope = np.array((adjacent_normal @ tangent, adjacent_normal @ bitangent))
        slope /= 1.0 + face_normal @ adjacent_normal
        magnitude = np.linalg.norm(slope)
        if magnitude <= 1e-9 or not active.any():
            continue
        weight = np.interp(distance[active] / width, EDGE_PROFILE_POSITIONS, EDGE_PROFILE_STRENGTHS)
        angle = EDGE_ANGLE_LIMIT * np.tanh(np.arctan(magnitude) / EDGE_ANGLE_LIMIT)
        # Prevent one-texel normal spikes on the undersampled rails.
        # A bevel narrower than one runtime pixel is covered by geometry.
        footprint = width * uv_altitude * size / (world_altitude * 2)
        weight *= np.tan(angle) * np.clip((footprint - .8) / 1.6, 0, 1)
        better = weight > strength[active]
        winners = np.flatnonzero(active)[better]
        strength[winners] = weight[better]
        tilt[winners] = strength[winners, None] * slope / magnitude
    normals[:, :2] += tilt


def bake_atlases(model_dir, weapon, size, *, edge_bevel=True, report=None):
    normal = np.full((size, size, 3), (128, 128, 255), dtype=np.uint8)
    specular = np.zeros((size, size, 4), dtype=np.uint8)
    pbr = np.zeros((size, size, 3), dtype=np.uint8)
    covered = np.zeros((size, size), dtype=bool)
    parts = (weapon, "gauntlet_barrel") if weapon == "gauntlet" else (weapon,)
    used = set()
    for part in parts:
        model = load_model((model_dir / (part + ".md3")).read_bytes())
        surfaces = [surface_chart(surface, weapon) for surface in model.surfaces]
        counts = {"convex": 0, "concave": 0}
        bevel_edges = collect_bevel_edges(surfaces, counts) if edge_bevel else {}
        if report is not None:
            report[part] = counts
        for surface_index, (name, finish, uv, vertices, faces) in enumerate(surfaces):
            xyz = vertices[:, :3] / 64.0
            if finish not in FINISHES:
                # Emissive UV islands also occupy the atlas. Keep them neutral.
                if finish not in ("amber_emitter", "cyan_emitter", "plasma_well"):
                    raise ValueError(f"Missing finish profile for {name}")
            for face_index, triangle in enumerate(faces):
                indices = list(triangle)
                geometry = rasterize_triangle(uv[indices], xyz[indices], size)
                if geometry is None:
                    continue
                region, mask, position, tangent, bitangent = geometry
                coverage = covered[region]
                if finish not in FINISHES:
                    coverage[mask] = True
                    continue
                reflectance, gloss = WEAPON_FINISHES.get(weapon, {}).get(finish, FINISHES[finish])
                n = np.zeros((len(position), 3))
                n[:, 2] = 1
                edge_set = bevel_edges.get((surface_index, face_index))
                if edge_set:
                    soften_edge_normals(n, position, uv[indices], xyz[indices], tangent, bitangent, edge_set, size)
                n /= np.linalg.norm(n, axis=1, keepdims=True)
                finish_pixels = np.rint(np.array((*reflectance, gloss)) * 255).astype(np.uint8)
                normal[region][mask] = np.rint((n + 1) * 127.5).astype(np.uint8)
                specular[region][mask] = finish_pixels
                pbr[region][mask, 0] = finish_pixels[3]
                pbr[region][mask, 1] = round((.80 if weapon == "shotgun" and finish == "brushed_alloy" else METALLIC[finish]) * 255)
                if edge_set:
                    pbr[region][mask, 2] = np.rint(255 * concave_occlusion(position,xyz[indices],edge_set)).astype(np.uint8)
                coverage[mask] = True
                used.add(finish)

    # Bleed all channels together into unused chart margins for filtered mips.
    atlases = (normal, specular, pbr)
    for _ in range(max(2, size // 256)):
        occupied = covered.copy()
        for dest, source in (
            (np.s_[1:, :], np.s_[:-1, :]), (np.s_[:-1, :], np.s_[1:, :]),
            (np.s_[:, 1:], np.s_[:, :-1]), (np.s_[:, :-1], np.s_[:, 1:]),
        ):
            new = occupied[source] & ~covered[dest]
            for atlas in atlases:
                atlas[dest][new] = atlas[source][new]
            covered[dest][new] = True
    if not used:
        raise ValueError(f"No lit UV charts for {weapon}")
    return normal, specular, pbr, used


def save_channels(model_dir, runtime, master, weapons=WEAPONS, *, edge_bevel=True):
    runtime.mkdir(parents=True, exist_ok=True)
    master.mkdir(parents=True, exist_ok=True)
    for weapon in weapons:
        size = 2048
        report = {}
        normal, specular, pbr, finishes = bake_atlases(model_dir, weapon, size, edge_bevel=edge_bevel, report=report)
        channels = (("normal", normal), ("specular", specular), ("pbr", pbr))
        for suffix, pixels in channels:
            filename = f"{weapon}_{suffix}.png"
            image = Image.fromarray(pixels)
            image.save(master / filename, compress_level=6)
            reduced = image.resize((1024, 1024), Image.Resampling.LANCZOS)
            if suffix == "normal":
                vectors = np.asarray(reduced).astype(np.float32) / 127.5 - 1
                vectors /= np.maximum(np.linalg.norm(vectors, axis=2, keepdims=True), 1e-5)
                reduced = Image.fromarray(np.rint((vectors + 1) * 127.5).astype(np.uint8))
            reduced.save(runtime / filename, compress_level=6)
        print(weapon, ", ".join(sorted(finishes)), report, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("models", type=Path)
    parser.add_argument("runtime", type=Path)
    parser.add_argument("master", type=Path)
    parser.add_argument("--only", choices=WEAPONS, help="Bake one weapon atlas set.")
    parser.add_argument("--no-edge-bevel", action="store_true", help="Bake smooth normals without microbevels for comparison.")
    args = parser.parse_args()
    save_channels(args.models, args.runtime, args.master, (args.only,) if args.only else WEAPONS,
                  edge_bevel=not args.no_edge_bevel)
