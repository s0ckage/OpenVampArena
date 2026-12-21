#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Smooth the Plasma Gun shoulder in a staged Blender master."""

import argparse
from pathlib import Path
import sys

import bpy
from mathutils import Vector


def square_accent_lip(accent, upper):
    inverse = accent.matrix_world.inverted()
    shell_inverse = upper.matrix_world.inverted()
    for vertex in accent.data.vertices:
        point = accent.matrix_world @ vertex.co
        if point.x <= 15.45:
            continue
        if point.z > 4:
            y = point.y
            found, location, _, _ = upper.ray_cast(
                shell_inverse @ Vector((point.x, y, 10)),
                shell_inverse.to_3x3() @ Vector((0, 0, -1)))
            if not found:
                raise ValueError("The Plasma accent extends beyond the forward shell")
            point.z = (upper.matrix_world @ location).z + .17
        else:
            # Bring the buried front edge up to the face instead of the
            # original long undercut. The back and sides use their own shape.
            point.x += .245
        vertex.co = inverse @ point
    accent.data.update()


def refine():
    scene = bpy.context.scene
    upper = scene.objects["Bullnose upper shell"]
    overlap = scene.objects["Forward armor crown"]
    if upper.data.materials[0] != overlap.data.materials[0]:
        raise ValueError("Expected two overlapping pieces of the same alloy")
    bpy.data.objects.remove(overlap, do_unlink=True)

    # Use the existing shoulder faces for the rise into the forward shell.
    # Drawing the rise out along the barrel softens the transition at the back
    # while retaining the lower seam and the forward plasma assembly.
    inverse = upper.matrix_world.inverted()
    adjusted = 0
    for vertex in upper.data.vertices:
        point = upper.matrix_world @ vertex.co
        if not (9.60 < point.x < 11.52 and point.z > 2.65):
            continue
        along = max(0.0, 1.0 - abs(point.x - 10.43) / 1.10)
        height = min(1.0, (point.z - 2.65) / 1.20)
        point.x -= .26 * along * height
        point.z -= .23 * along * height
        point.y *= 1.0 - .06 * along * height
        vertex.co = inverse @ point
        adjusted += 1
    if not adjusted:
        raise ValueError("The shoulder is missing from the upper shell")
    upper.data.update()
    bpy.context.view_layer.update()
    square_accent_lip(scene.objects["Forward top red saddle"], upper)
    print(f"Plasma shoulder: {adjusted} vertices in the continuous upper shell")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    if args.output.resolve() == Path(bpy.data.filepath).resolve():
        parser.error("Use a separate output path for the refined master.")
    refine()
    bpy.ops.wm.save_as_mainfile(filepath=str(args.output.resolve()), compress=True)
