"""Build the OVA CC0 flesh release poses from the original procedural meshes."""

import argparse
import hashlib
import json
import math
import struct
import tempfile
from pathlib import Path

from generate_animated_gore import mesh, write_animated
from obj_to_md3 import cross, enc_normal, sub

MODEL_GROUPS = {
    "animated": (1.0, "head torso arm hand lungs leg heart skull foot"),
    "mini": (0.65, "meat_chunk_01 meat_chunk_02 meat_chunk_03 small_organ bone skull_fragment"),
}
PEEL_WEIGHTS = (0.15, 0.43, 0.76, 1.0, 0.78, 0.45, 0.18)
END_RELEASE_FRAME = 23


def digest(content):
    return hashlib.sha256(content).hexdigest()


def release_point(point, held, anchor, bounds, frame, weight):
    if anchor:
        if frame <= 19:
            return held
        contact = (END_RELEASE_FRAME - frame) / 4.0
        return tuple(round(free + (fixed - free) * contact) for free, fixed in zip(point, held))

    x, y, z = point
    min_x, min_y, min_z, max_x, max_y, max_z = bounds
    width = max_x - min_x
    depth = max_y - min_y
    height = max_z - min_z
    side = (held[0] - min_x) / width
    level = (held[2] - min_z) / height
    middle = math.sin(math.pi * level)
    lift = 0.21 * height * side**2 * (1.0 - level)**1.5
    shear = 0.19 * width * middle * (1.0 - 0.35 * side)
    # The overhanging upper mass pulls a thinner neck behind its torn lip.
    center_y = (min_y + max_y) / 2.0
    waist = 0.12 * middle**2 * (0.4 + 0.6 * side)
    rim = 0.23 * side * (1.0 - level)**2 + 0.08 * level
    sideways = (y - center_y) * (rim - waist) + 0.025 * depth * middle
    return tuple(
        max(lower, min(upper, round(value + weight * offset)))
        for value, offset, lower, upper in zip(
            (x, y, z), (shear, sideways, lift), bounds[:3], bounds[3:]
        )
    )


def rebuild_release(raw):
    surface = struct.unpack_from("<i", raw, 100)[0]
    frame_count, _, vertex_count, triangle_count, triangles_at, _, _, points_at = (
        struct.unpack_from("<8i", raw, surface + 72)
    )
    if frame_count != 32:
        raise ValueError("Expected the original 32-frame OVA gib model")
    triangles = [
        struct.unpack_from("<3i", raw, surface + triangles_at + 12 * index)
        for index in range(triangle_count)
    ]
    points_at += surface
    stride = 8 * vertex_count
    bounds = tuple(round(value * 64) for value in struct.unpack_from("<6f", raw, 108))

    def positions(frame):
        return [
            struct.unpack_from("<3h", raw, points_at + frame * stride + 8 * index)
            for index in range(vertex_count)
        ]

    held = positions(15)
    contact = [point for point in held if point[2] == bounds[2]]
    split = (min(point[0] for point in contact) + max(point[0] for point in contact)) / 2.0
    anchors = {point for point in contact if point[0] <= split}
    if len(anchors) < 3:
        raise ValueError("Expected at least three distinct planted vertices")

    result = bytearray(raw)
    for frame, weight in enumerate(PEEL_WEIGHTS, 16):
        points = [
            release_point(point, prior, prior in anchors, bounds, frame, weight)
            for point, prior in zip(positions(frame), held)
        ]
        normals = [[0.0, 0.0, 0.0] for point in points]
        for triangle in triangles:
            a, b, c = (points[index] for index in triangle)
            # Shipped MD3 indices are clockwise, opposite the source mesh winding.
            normal = cross(sub(c, a), sub(b, a))
            for index in triangle:
                for axis, value in enumerate(normal):
                    normals[index][axis] += value
        for index, (point, normal) in enumerate(zip(points, normals)):
            struct.pack_into(
                "<3hH", result, points_at + frame * stride + 8 * index, *point, enc_normal(normal)
            )
    return bytes(result), len(anchors)


def generate(output):
    entries = {}
    with tempfile.TemporaryDirectory(prefix="ova-gib-original-") as temp:
        original = Path(temp) / "source.md3"
        for directory, (scale, names) in MODEL_GROUPS.items():
            for name in names.split():
                write_animated(original, name, *mesh(scale, name))
                raw = original.read_bytes()
                candidate, anchors = rebuild_release(raw)
                relative = f"models/ova_gore/{directory}/{name}.md3"
                destination = output / relative
                destination.parent.mkdir(parents=True, exist_ok=True)
                destination.write_bytes(candidate)
                entries[relative] = {
                    "basisSha256": digest(raw),
                    "sha256": digest(candidate),
                    "plantedContactVertices": anchors,
                }
    return entries


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--provenance", type=Path)
    args = parser.parse_args()
    entries = generate(args.output)
    if args.provenance:
        source = Path(__file__)
        provenance = {
            "license": "CC0-1.0",
            "basis": "tools/assets/gore_cc0/generate_animated_gore.py",
            "basisSha256": digest(source.with_name("generate_animated_gore.py").read_bytes()),
            "generator": "tools/assets/gore_cc0/generate_release_peel.py",
            "generatorSha256": digest(source.read_bytes()),
            "frames": [16, 17, 18, 19, 20, 21, 22],
            "models": entries,
        }
        args.provenance.parent.mkdir(parents=True, exist_ok=True)
        args.provenance.write_text(json.dumps(provenance, indent=2) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
