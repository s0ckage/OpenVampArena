#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Refine the Rocket Launcher cap, carry handle and muzzle in a staged master."""

import argparse
import json
from math import sqrt
from pathlib import Path
import sys

import bmesh
import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from refine_ova_machinegun import mesh_object


def hit(obj, point, direction):
    inv = obj.matrix_world.inverted()
    reached, location, _, _ = obj.ray_cast(inv @ Vector(point), inv.to_3x3() @ Vector(direction))
    if not reached:
        raise ValueError(f"Ray misses {obj.name}: {point}")
    return obj.matrix_world @ location


def fit_shroud(original, housing):
    # The Shotgun's swept crown uses broad planes and angled ends. Follow
    # the Rocket Launcher's own octagonal housing under each of those planes.
    # Each section defines the crown width, shoulder width, and rises above
    # the tube at the crown, shoulder, and outer edge.
    profiles = (
        (9.57, .58, 1.58, .15, .142, .092),
        (10.48, .89, 1.98, .45, .31, .14),
        (11.66, .97, 2.12, .62, .39, .15),
        (14.56, .86, 2.02, .57, .37, .14),
        (15.76, .72, 1.87, .37, .27, .11),
        (16.72, .51, 1.48, .12, .085, .043),
    )
    rings = []
    for x, crown, width, top, shoulder, edge in profiles:
        sections = ((-width, edge), (-width * .80, shoulder), (-crown, top),
                    (crown, top), (width * .80, shoulder), (width, edge))
        exposed = [(x, y, hit(housing, (x, y, 10), (0, 0, -1)).z + rise)
                   for y, rise in sections]
        buried = [(x, y, z - edge - .22) for _, y, z in (exposed[-1], exposed[0])]
        rings.append(exposed + buried)

    stride = len(rings[0])
    faces = [tuple(reversed(range(stride)))]
    for row in range(len(rings) - 1):
        for side in range(stride):
            a, b = row * stride + side, row * stride + (side + 1) % stride
            faces.append((a, b, b + stride, a + stride))
    faces.append(tuple(range((len(rings) - 1) * stride, len(rings) * stride)))
    material = original.data.materials[0]
    name = original.name
    bpy.data.objects.remove(original, do_unlink=True)
    shroud = mesh_object(name, [point for ring in rings for point in ring], faces, material)
    bpy.context.view_layer.update()
    return {"sections": len(rings), "faces": len(shroud.data.polygons), "max_height": max(p[3] for p in profiles)}


def refine():
    scene = bpy.context.scene
    if scene.get("ova_rocket_owner_geometry"):
        raise ValueError("Use the original Rocket Launcher master")
    cover = scene.objects["Red shoulder accent"]
    handle = scene.objects["Low carry inset"]
    housing = scene.objects["Rounded octagonal primary housing"]

    shroud = fit_shroud(cover, housing)

    # Retain the opening under the handle. Narrow its cross-section and
    # taper the roof into the mounts, leaving their original seating points.
    inv = handle.matrix_world.inverted()
    for vertex in handle.data.vertices:
        point = handle.matrix_world @ vertex.co
        influence = max(0,min(1,(point.z-3.15)/1.55))
        point.y *= 1 - .27 * influence
        point.z -= .23 * influence
        vertex.co = inv @ point
    mesh = bmesh.new()
    try:
        mesh.from_mesh(handle.data)
        chamfer = [edge for edge in mesh.edges
                   if edge.is_manifold and edge.calc_face_angle() > .5
                   and min((handle.matrix_world @ v.co).z for v in edge.verts)>3.7]
        if chamfer:
            bmesh.ops.bevel(mesh,geom=chamfer,offset=.095,segments=2,profile=.5,
                            affect="EDGES",clamp_overlap=True)
        bmesh.ops.recalc_face_normals(mesh,faces=list(mesh.faces))
        mesh.to_mesh(handle.data)
        handle.data.update()
    finally:
        mesh.free()

    # Widen only the front opening to create a real countersink. The
    # internal barrel depth, outer muzzle outline and tag remain intact.
    inv = housing.matrix_world.inverted()
    aperture = 0
    for vertex in housing.data.vertices:
        point = housing.matrix_world @ vertex.co
        y, z = abs(point.y), abs(point.z-.2)
        radius = max(y,z,(y+z)/sqrt(2))
        if abs(point.x-26.0)<.003 and radius<3.16:
            point.y *= 1.074
            point.z = .2 + (point.z-.2)*1.074
            vertex.co = inv @ point
            aperture += 1
    if aperture!=24:
        raise ValueError(f"Unexpected Rocket Launcher front aperture: {aperture} vertices")
    housing.data.update()
    bpy.context.view_layer.update()
    bore = hit(housing,(30,0,.2),(-1,0,0)).x
    if not 23.2<bore<23.5:
        raise ValueError("The original depth of the bore changed")
    scene["ova_rocket_owner_geometry"] = "octagonal shroud, tapered handle and countersunk muzzle"
    return {"shroud": shroud, "handle_chamfers":len(chamfer),"countersunk_vertices":aperture,"bore_x":bore}


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output",type=Path)
    args=parser.parse_args(sys.argv[sys.argv.index("--")+1:])
    if args.output.resolve()==Path(bpy.data.filepath).resolve():
        parser.error("Use a separate output path for the refined master.")
    print(json.dumps(refine()))
    bpy.ops.wm.save_as_mainfile(filepath=str(args.output.resolve()),compress=True)
