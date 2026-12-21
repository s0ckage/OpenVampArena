#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Fit the OVA machinegun receiver and rocket shroud on the shipped MD3 UVs."""

from argparse import ArgumentParser
from collections import defaultdict
import math
from pathlib import Path

from prepare_hq_models import load_model
from prepare_local_hq import VERTEX, cross, dot, face_normal, normal, unit


def ramp(low, high, value):
    value = min(1.0, max(0.0, (value - low) / (high - low)))
    return value * value * (3.0 - 2.0 * value)


def machinegun_position(material, vertex):
    x, y, z = vertex
    if material == "brushed_alloy":
        # Give the rear receiver plate room over the stock collar.
        rear = 1.0 - ramp(-62, 142, x)
        z += round(14 * rear * ramp(226, 253, z))
    if material == "graphite":
        # The steering spine runs just below the perforated fore-end sleeve.
        nose = ramp(440, 590, x) * (1.0 - ramp(663, 810, x))
        z -= round(15 * nose * ramp(240, 284, z))
    return x, y, z


def rocket_position(material, vertex):
    x, y, z = vertex
    if material == "red_armor" and 430 < x < 810 and abs(y) < 120 and z > 250:
        # Keep the buried lip seated. Raise the outside of the wedge and
        # widen its tiny chamfer into the top face, where the UVs already run.
        if abs(y) <= 109:
            inset = round(9 * ramp(295, 330, z))
            y -= int(math.copysign(inset, y)) if y else 0
        z += round(11 * ramp(268, 291, z))
    return x, y, z


def encoded_normal(direction):
    x, y, z = direction
    azimuth = round(math.atan2(y, x) * 256 / math.tau) & 255
    polar = round(math.atan2(math.hypot(x, y), z) * 256 / math.tau) & 255
    return azimuth * 256 + polar


def rotate_normal(direction, before, after):
    axis = cross(before, after)
    cosine = dot(before, after)
    twist = cross(axis, direction)
    swing = cross(axis, twist)
    return unit(tuple(v + d + w / (1 + cosine) for v, d, w in zip(direction, twist, swing)))


def reshape_surface(surface, stem, position):
    header, data, faces = surface
    original = list(VERTEX.iter_unpack(data[header[10]:header[11]]))
    material = data[header[8]:header[8] + 64].split(b"\0", 1)[0].decode().rsplit("/", 1)[-1]
    material = material.removeprefix(stem + "_")
    updated = [position(material, point[:3]) for point in original]
    if all(a[:3] == b for a, b in zip(original, updated)):
        return data
    old_normals, new_normals = defaultdict(list), defaultdict(list)
    for face in faces:
        old_pts = tuple(original[i][:3] for i in face)
        new_pts = tuple(updated[i] for i in face)
        before = face_normal(*old_pts)
        after = face_normal(*new_pts)
        if dot(before, after) <= 0.0:
            raise ValueError(f"{stem} {material}: collapsed or reversed triangle {face}")
        for index in face:
            old_normals[original[index]].append(before)
            new_normals[original[index]].append(after)
    vertices = []
    for old, new in zip(original, updated):
        before = unit(tuple(map(sum, zip(*old_normals[old])))) if old_normals[old] else (0, 0, 0)
        after = unit(tuple(map(sum, zip(*new_normals[old])))) if new_normals[old] else (0, 0, 0)
        value = (encoded_normal(rotate_normal(normal(old[3]), before, after))
                 if dot(before, after) > .5 and before != after else old[3])
        vertices.append(VERTEX.pack(*new, value))
    return data[:header[10]] + b"".join(vertices)


def reshape_model(raw, stem):
    model = load_model(raw)
    if model.header[4] != 1:
        raise ValueError("Expected a static weapon MD3")
    position = machinegun_position if stem == "machinegun" else rocket_position
    # Vertex and face counts are unchanged, so the layout and tag block are preserved.
    output = raw[:model.header[10]] + b"".join(reshape_surface(s, stem, position) for s in model.surfaces)
    load_model(output)
    return output


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.output.resolve() == args.source.resolve():
        parser.error("Use a distinct output directory")
    args.output.mkdir(parents=True, exist_ok=True)
    for stem in ("machinegun", "rocketl"):
        for lod in ("", "_1", "_2"):
            filename = f"{stem}{lod}.md3"
            data = reshape_model((args.source / filename).read_bytes(), stem)
            (args.output / filename).write_bytes(data)
