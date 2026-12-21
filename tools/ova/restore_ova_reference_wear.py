#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Restore the actual OVA albedos used in the 6e4f3a67 video captures."""

from argparse import ArgumentParser
from collections import defaultdict
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
from zipfile import ZipFile

import numpy as np
from PIL import Image

from author_ova_weapon_channels import WEAPONS, rasterize_triangle, surface_chart
from prepare_hq_models import load_model


PREFIX = "models/ova/weapons/"
MAX_PROJECTION_DISTANCE = 0.65


def triangles(raw, weapon):
    for surface in load_model(raw).surfaces:
        _, finish, uv, verts, faces = surface_chart(surface, weapon)
        for face in faces:
            indices = list(face)
            yield finish, verts[indices, :3], uv[indices].astype(float)


def triangle_key(xyz):
    return tuple(sorted(map(tuple, xyz)))


class Projection:
    def __init__(self, parts):
        self.exact = {}
        groups = defaultdict(list)
        for finish, xyz, uv in parts:
            key = triangle_key(xyz)
            self.exact.setdefault((finish, key), []).append(dict(zip(map(tuple, xyz), uv)))
            groups[finish].append((xyz / 64.0, uv))
        self.groups = {}
        for finish, pairs in groups.items():
            geometry, uv = (np.asarray(column) for column in zip(*pairs))
            sides = geometry[:, 1:] - geometry[:, :1]
            normals = np.cross(sides[:, 0], sides[:, 1])
            length = np.linalg.norm(normals, axis=1)
            usable = length > 0
            mesh = geometry[usable]
            self.groups[finish] = (mesh, uv[usable], normals[usable] / length[usable, None],
                                   mesh.min(1), mesh.max(1))

    def source_uv(self, finish, xyz, positions):
        points = xyz / 64.0
        key = (finish, triangle_key(xyz))
        if key in self.exact:
            mapping = self.exact[key][0]
            uv = np.asarray([mapping[tuple(vertex)] for vertex in xyz])
            basis = (points[1:] - points[0]).T
            barycentric = (positions - points[0]) @ np.linalg.pinv(basis).T
            return uv[0] + barycentric @ (uv[1:] - uv[0]), np.ones(len(positions)), True

        coordinates = np.zeros((len(positions), 2))
        distances = np.full(len(positions), np.inf)
        if finish not in self.groups:
            return coordinates, np.zeros(len(positions)), False
        mesh, uv, normals, low, high = self.groups[finish]
        axis = np.cross(points[1] - points[0], points[2] - points[0])
        axis /= np.linalg.norm(axis)
        limit = MAX_PROJECTION_DISTANCE
        nearby = ((high >= points.min(0) - limit).all(1) &
                  (low <= points.max(0) + limit).all(1) & (normals @ axis > .45))
        for tri, tex in zip(mesh[nearby], uv[nearby]):
            coords, separation = nearest_triangle(positions, tri, tex)
            better = separation < distances
            coordinates[better] = coords[better]
            distances[better] = separation[better]
        blend = np.clip((limit ** 2 - distances) / (limit ** 2 - .22 ** 2), 0.0, 1.0)
        return coordinates, blend * blend * (3.0 - 2.0 * blend), False


def nearest_triangle(positions, tri, uv):
    """Project onto the face or its nearest edge, preserving its UV chart."""
    sides = (tri[1:] - tri[0]).T
    bary = (positions - tri[0]) @ np.linalg.pinv(sides).T
    closest = tri[0] + bary @ sides.T
    coords = uv[0] + bary @ (uv[1:] - uv[0])
    distance = ((positions - closest) ** 2).sum(1)
    outside = (bary < 0).any(1) | (bary.sum(1) > 1)
    if outside.any():
        q = positions[outside]
        edge_distance = np.full(len(q), np.inf)
        edge_uv = np.empty((len(q), 2))
        for a, b in ((0, 1), (1, 2), (2, 0)):
            side = tri[b] - tri[a]
            f = np.clip((q - tri[a]) @ side / (side @ side), 0, 1)
            d = ((q - tri[a] - f[:, None] * side) ** 2).sum(1)
            better = d < edge_distance
            edge_distance[better] = d[better]
            edge_uv[better] = uv[a] + f[better, None] * (uv[b] - uv[a])
        coords[outside] = edge_uv
        distance[outside] = edge_distance
    return coords, distance


def sample(image, uv):
    xy = np.clip(uv * np.array(image.shape[:2][::-1]) - .5, 0, image.shape[0] - 1)
    x, y = xy.astype(int).T
    next_x, next_y = np.minimum(x + 1, image.shape[1] - 1), np.minimum(y + 1, image.shape[0] - 1)
    u, v = (xy - np.column_stack((x, y))).T[:, :, None]
    return ((1 - v) * ((1 - u) * image[y, x] + u * image[y, next_x]) +
            v * ((1 - u) * image[next_y, x] + u * image[next_y, next_x]))


def transfer(reference, remaster, projection, current):
    size = remaster.shape[0]
    pixels = remaster.copy()
    occupied = np.zeros((size, size), dtype=bool)
    changed = np.zeros_like(occupied)
    exact, projected = 0, 0
    for finish, verts, chart in current:
        raster = rasterize_triangle(chart, verts / 64.0, size)
        if raster is None:
            continue
        region, mask, positions, _, _ = raster
        uv, weight, matched = projection.source_uv(finish, verts, positions)
        fallback = remaster[region][mask]
        original = sample(reference, uv)
        pixels[region][mask] = np.rint(fallback + (original - fallback) * weight[:, None]).astype(np.uint8)
        occupied[region][mask] = True
        changed[region][mask] = weight > 0
        if matched:
            exact += len(weight)
        else:
            projected += np.count_nonzero(weight)
    # Preserve mip gutters around chart boundaries, without painting
    # neighbouring islands or replacing any newly modelled faces.
    for _ in range(5):
        previous = occupied.copy()
        for dst, src in ((np.s_[1:, :], np.s_[:-1, :]), (np.s_[:-1, :], np.s_[1:, :]),
                         (np.s_[:, 1:], np.s_[:, :-1]), (np.s_[:, :-1], np.s_[:, 1:])):
            add = previous[src] & changed[src] & ~occupied[dst]
            pixels[dst][add] = pixels[src][add]
            occupied[dst][add] = True
            changed[dst][add] = True
    return pixels, dict(matchingTexels=exact, projectedTexels=int(projected))


def image(raw):
    with Image.open(BytesIO(raw)) as source:
        return np.asarray(source.convert("RGB"))


def restore(reference, fallback, models, output):
    output.mkdir(parents=True, exist_ok=True)
    report = {}
    for weapon in WEAPONS:
        name = weapon + "_baked.tga"
        original = reference.read(PREFIX + name)
        parts = (weapon, "gauntlet_barrel") if weapon == "gauntlet" else (weapon,)
        old = [reference.read(PREFIX + part + ".md3") for part in parts]
        current = [(models / (part + ".md3")).read_bytes() for part in parts]
        target = output / name
        if current == old:
            target.write_bytes(original)
            result = dict(mode="original", referenceSha256=sha256(original).hexdigest())
        else:
            # Index each part separately. The gauntlet barrel has its own
            # coordinates and must not project onto the handle.
            # Keep all islands in one output atlas and share their gutters.
            old_parts = [(str(i) + "/" + finish, xyz, uv) for i, raw in enumerate(old)
                         for finish, xyz, uv in triangles(raw, weapon)]
            current_parts = [(str(i) + "/" + finish, xyz, uv) for i, raw in enumerate(current)
                             for finish, xyz, uv in triangles(raw, weapon)]
            pixels, result = transfer(image(original), image(fallback.read(PREFIX + name)),
                                      Projection(old_parts), current_parts)
            Image.fromarray(pixels).save(target, compression="tga_rle", orientation=1)
            result.update(mode="transferred", referenceSha256=sha256(original).hexdigest())
        result["sha256"] = sha256(target.read_bytes()).hexdigest()
        report[weapon] = result
        print(weapon, result, flush=True)
    (output / "reference-wear.json").write_text(json.dumps(report, indent=2) + "\n", encoding="ascii")


if __name__ == "__main__":
    args = ArgumentParser(description=__doc__)
    args.add_argument("reference", type=Path, help="PK3 from the 6e4f3a67 recording client")
    args.add_argument("fallback", type=Path, help="Texture-remaster PK3 for newly modelled faces")
    args.add_argument("models", type=Path, help="Current OVA weapon MD3 directory")
    args.add_argument("output", type=Path, help="Destination for the restored albedos")
    options = args.parse_args()
    if options.output.resolve() == options.models.resolve():
        args.error("Use an output folder separate from the source models")
    with ZipFile(options.reference) as reference, ZipFile(options.fallback) as fallback:
        restore(reference, fallback, options.models, options.output)
