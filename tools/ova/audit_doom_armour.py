#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measure Doom's rigid armour and the clearance to the animated torso."""
from argparse import ArgumentParser
from itertools import combinations
from pathlib import Path
from zipfile import ZipFile
import json

import numpy as np

from approved_articulated_motion import _closest_triangle_weights
from audit_taunt_playback import clip_ranges, minimum_interpolated_edge, norms
from author_local_taunts import TORSO_STAND, animation_starts
from torso_motion import DOOM_PLATE
from prepare_hq_models import load_model
from prepare_taunt_model import surface_sections

STOCK = 'models/players/doom/'
CLIP = 'ova/ql/taunts/doom/'


def surfaces(package, path, start, count):
    model = load_model(package.read(path))
    result = {}
    for surface in model.surfaces:
        name, _, _, packed, faces = surface_sections(surface)
        name = name.decode('ascii').split('_')
        key = '_'.join(name[:2])
        frames = np.frombuffer(packed, '<i2').reshape(model.header[4], -1, 4)
        result[key] = frames[start:start + count, :, :3].astype(np.float64) / 64, np.asarray(faces)
    return result


def nearest(point, triangles):
    candidates = (_closest_triangle_weights(point, *triangle) for triangle in triangles)
    return min(enumerate(candidates), key=lambda entry: entry[1][0])


def audited_vertices(primary, local, name):
    frames, faces = local[name]
    if name == 'u_rarm':
        # The source recipe assigns the entire weapon arm and its armour
        # one transform. Measure the full rigid shell at each detail level.
        points = range(frames.shape[1])
    else:
        original, source_faces = primary[name]
        ordered = list(dict.fromkeys(tuple(vertex) for surface, _ in primary.values()
                                     for vertex in surface[0]))
        plate = {ordered[index] for index in DOOM_PLATE}
        source_lock = np.array([tuple(point) in plate for point in original[0]])
        points = []
        for index, point in enumerate(frames[0]):
            face, (_, weights) = nearest(point, original[0, source_faces])
            locked = np.dot(source_lock[source_faces[face]], weights)
            if locked >= .95:
                points.append(index)
    points = np.asarray(list(points))
    _, indices = np.unique(frames[0, points], axis=0, return_index=True)
    return np.sort(points[indices])


def rigid_measure(frames, indices):
    edges = np.array(list(combinations(indices, 2)))
    vectors = frames[:, edges[:, 1]] - frames[:, edges[:, 0]]
    vectors = vectors[:, norms(vectors[0]) >= .125]
    lengths = norms(vectors)
    shortest, phase = minimum_interpolated_edge(vectors[:-1].reshape(-1, 3), vectors[1:].reshape(-1, 3))
    shortest, phase = shortest.reshape(lengths[1:].shape), phase.reshape(lengths[1:].shape)
    key_min = lengths / lengths[0]
    i, j = np.unravel_index(np.argmin(key_min), key_min.shape)
    relative = shortest / np.minimum(lengths[:-1], lengths[1:])
    k, m = np.unravel_index(np.argmin(relative), relative.shape)
    return dict(vertices=len(indices), pairs=lengths.shape[1], smallest_key=float(key_min[i, j]),
                largest_key=float(key_min.max()), smallest_blend=float(relative[k, m]),
                blend_frame=int(k), blend_fraction=float(phase[k, m]))


def seam_measure(arm, indices, torso, faces):
    # Use the original nearest torso triangles as material correspondences.
    # This reports stretches at the joint even when the closest face changes.
    facing = torso[0, faces]
    distances, targets, attached = [], [], []
    for index in indices:
        face, (distance2, weights) = nearest(arm[0, index], facing)
        distances.append(np.sqrt(distance2))
        targets.append(np.sum(torso[:, faces[face]] * np.asarray(weights)[None, :, None], axis=1))
        attached.append(index)
    distances = np.asarray(distances)
    near = distances <= 2.0
    relative = arm[:, np.asarray(attached)[near]] - np.stack(targets, axis=1)[:, near]
    paired = norms(relative)
    # Each pair's displacement is linear between keys and its norm is
    # convex, so the exact maximum is at an endpoint.
    i, j = np.unravel_index(np.argmax(paired), paired.shape)
    point = np.asarray(attached)[near][j]
    geometric = np.sqrt(nearest(arm[i, point], torso[i, faces])[1][0])
    return dict(vertices=int(near.sum()), neutral_max=float(distances[near].max()),
                correspondent_max=float(paired[i, j]), frame=int(i), arm_vertex=int(point),
                neutral_correspondent=float(distances[near][j]), nearest_at_worst=float(geometric))


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('stock', type=Path)
    parser.add_argument('stock_hq', type=Path)
    parser.add_argument('cache', type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    report = {}
    with ZipFile(args.stock) as stock, ZipFile(args.stock_hq) as hq, ZipFile(args.cache) as cache:
        stance = animation_starts(stock, STOCK.rstrip('/'), TORSO_STAND)[TORSO_STAND]
        _, first, count, interval = next(clip_ranges(cache.read(CLIP + 'upper_taunt.cfg')))
        primary = surfaces(cache, CLIP + 'upper_taunt.md3', first, count)
        for suffix in ('', '_1', '_2', '_hq'):
            clip = surfaces(cache, CLIP + f'upper_taunt{suffix}.md3', first, count)
            neutral = surfaces(hq if suffix == '_hq' else stock, STOCK + f'upper{suffix}.md3', stance, 1)
            torso, faces = clip['u_torso']
            data = dict(frames=count, interval_ms=interval, stock_stand=stance,
                        endpoints_match={})
            for name, (positions, _) in clip.items():
                reference = {tuple(vertex) for vertex in neutral[name][0][0]}
                start, end = [set(map(tuple, positions[frame])) for frame in (0, -1)]
                data['endpoints_match'][name] = dict(end_equals_start=start == end,
                    stock_vertices_at_start=len(reference & start), stock_vertices=len(reference))
            for name in ('u_larm', 'u_rarm'):
                indices = audited_vertices(primary, clip, name)
                arm, _ = clip[name]
                data[name] = dict(rigid=rigid_measure(arm, indices), seam=seam_measure(arm, indices, torso, faces))
            report[suffix or 'primary'] = data
    with args.output.open('x', encoding='utf-8') as output:
        json.dump(report, output, indent=2)


if __name__ == '__main__':
    main()
