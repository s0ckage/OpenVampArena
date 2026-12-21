#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Cut the OVA Machinegun's cooling holes and expose its inner barrel."""

import argparse
import json
import math
from pathlib import Path
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector


def mesh_object(name, vertices, faces, material=None):
    data = bpy.data.meshes.new(name)
    data.from_pydata(vertices, [], faces)
    data.update()
    if material:
        data.materials.append(material)
    obj = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(obj)
    bm = bmesh.new()
    try:
        bm.from_mesh(data)
        for face in bm.faces:
            face.material_index = 0
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
        bm.to_mesh(data)
    finally:
        bm.free()
    return obj


def cut(obj, cutter, material=None):
    modifier = obj.modifiers.new("Cooling openings", "BOOLEAN")
    modifier.operation = "DIFFERENCE"
    modifier.solver = "EXACT"
    modifier.object = cutter
    if material and material.name not in obj.data.materials:
        obj.data.materials.append(material)
    try:
        with bpy.context.temp_override(object=obj, active_object=obj):
            bpy.ops.object.modifier_apply(modifier=modifier.name)
        for face in obj.data.polygons:
            if face.material_index >= len(obj.data.materials):
                face.material_index = 0
    finally:
        data = cutter.data
        bpy.data.objects.remove(cutter, do_unlink=True)
        bpy.data.meshes.remove(data)


def barrel(material):
    # Both ends are open. The forward end joins the existing muzzle assembly.
    rings = ((13.5, .78), (21.14, .78), (21.14, .39), (13.5, .39))
    count = 24
    vertices = [(x, radius * math.cos(i * math.tau / count), .15 + radius * math.sin(i * math.tau / count))
                for x, radius in rings for i in range(count)]
    faces = [(ring * count + i, ring * count + (i + 1) % count,
              ((ring + 1) % 4) * count + (i + 1) % count, ((ring + 1) % 4) * count + i)
             for ring in range(4) for i in range(count)]
    mesh_object("Machinegun inner steel barrel", vertices, faces, material)


def trace(objects, x, angle):
    outward = Vector((0, math.sin(angle), math.cos(angle)))
    origin = Vector((x, 0, .15)) + outward * 6
    matches = []
    for obj in objects:
        inverse = obj.matrix_world.inverted()
        hit, point, _, _ = obj.ray_cast(inverse @ origin, inverse.to_3x3() @ -outward)
        if hit:
            matches.append(((obj.matrix_world @ point - origin).length, obj.name))
    return min(matches, default=(0.0, ""))


def refine():
    scene = bpy.context.scene
    if scene.get("ova_machinegun_front") != "A-Octagonal" or scene.get("ova_machinegun_cooling_layout"):
        raise ValueError("Expected the original octagonal Machinegun master")
    sleeve = scene.objects["Brushed alloy"]
    spine = scene.objects["Receiver spine"]
    outer = [sleeve, spine, scene.objects["Black polymer"], scene.objects["Machinegun fore-end lower wrap"]]
    directions = tuple(math.radians(angle) for angle in range(0, 360, 15))
    front_rays = [(x, angle) for x in (21.2, 22.0, 23.0, 23.5, 24.6) for angle in directions]
    front = [trace(outer, x, angle) for x, angle in front_rays]
    gunmetal = bpy.data.materials["Gunmetal Front"]

    # Leave a real air gap between sleeve and barrel, preserving the receiver
    # and octagonal nose outside the short cooling region.
    vertices = [(x, y, z) for x in (13.82, 20.99) for y in (-2.12, 2.12) for z in (-.08, 3.1)]
    faces = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    cut(spine, mesh_object("Cooling channel cutter", vertices, faces))

    positions = ((52, (14.40, 16.14, 17.88, 19.62), .43),
                 (78, (15.27, 17.01, 18.75, 20.49), .40))
    cutters = bmesh.new()
    openings = []
    try:
        for row, stations, radius in positions:
            for side in (-1, 1):
                angle = math.radians(side * row)
                outward = Vector((0, math.sin(angle), math.cos(angle)))
                for x in stations:
                    openings.append((x, angle))
                    center = Vector((x, 0, .15)) + outward * 2.16
                    transform = Matrix.Translation(center) @ Matrix.Rotation(-angle, 4, "X")
                    bmesh.ops.create_cone(cutters, cap_ends=True, cap_tris=False, segments=12,
                                          radius1=radius, radius2=radius, depth=3.0, matrix=transform)
        cutter_data = bpy.data.meshes.new("Round cooling hole cutters")
        for face in cutters.faces:
            face.material_index = 0
        cutter_data.materials.append(gunmetal)
        cutters.to_mesh(cutter_data)
    finally:
        cutters.free()
    cutter = bpy.data.objects.new("Round cooling hole cutters", cutter_data)
    scene.collection.objects.link(cutter)
    cut(sleeve, cutter, gunmetal)
    barrel(gunmetal)
    bpy.context.view_layer.update()
    for (x, angle), (distance, target) in zip(front_rays, front):
        after, name = trace(outer, x, angle)
        if name != target or abs(after - distance) > .001:
            raise ValueError(f"Octagonal front changed at {x}, {angle}")
    barrel_name = "Machinegun inner steel barrel"
    for x, angle in openings:
        if trace([*outer, scene.objects[barrel_name]], x, angle)[1] != barrel_name:
            raise ValueError(f"Cooling aperture does not reach the inner barrel at {x}, {math.degrees(angle)}")

    # Keep the original tints and packed source texture. The flat lit faces
    # use solid color while the exporter adds existing edge-local wear.
    for material in bpy.data.materials:
        if not material.node_tree:
            continue
        for node in material.node_tree.nodes:
            if node.type == "MIX" and node.data_type == "RGBA" and node.inputs[7].is_linked:
                node.inputs[0].default_value = 0
    scene["ova_machinegun_cooling_layout"] = "paired-staggered-round-16-v1"
    return {"round_openings": len(openings), "unchanged_front_rays": len(front_rays), "barrel_hits": len(openings)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    if args.output.resolve() == Path(bpy.data.filepath).resolve():
        parser.error("Use a separate output path for the refined master.")
    print(json.dumps(refine()))
    bpy.ops.wm.save_as_mainfile(filepath=str(args.output.resolve()), compress=True)


if __name__ == "__main__":
    main()
