#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Export the eight supplied Blender weapon scenes as renderer-safe MD3 assets.

Run Blender in background with --disable-autoexec and --python-exit-code 1.
The three parameters after -- are the source directory, asset output directory,
and JSON report. The source scenes are not rewritten.
"""
import argparse
from collections import defaultdict
import hashlib
import json
import math
from pathlib import Path
import re
import struct
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'assets/gore_cc0'))
from obj_to_md3 import enc_normal, zstr
sys.path.insert(0, str(Path(__file__).resolve().parent))
from bake_ova_weapon_materials import bake_weapon_materials

# Model-local grips and muzzle positions measured against the supplied geometry.
# The legacy OA view hand MD3 supplies the animated tag_weapon pivot at runtime.
WEAPONS = (
    ('01_Gauntlet', 'gauntlet', 0.90, (-5.3, -1.5, -2.6), (8.0, -1.5, -1.9)),
    ('02_Shotgun', 'shotgun', 0.89, (-4.6, 0.0, -1.9), (24.2, 0.0, 0.48)),
    ('03_Rocket_Launcher', 'rocketl', 0.86, (1.5, 0.0, -3.0), (26.2, 0.0, 0.2)),
    ('04_Machine_Gun', 'machinegun', 0.85, (0.0, 0.0, -3.0), (25.2, 0.0, 0.15)),
    ('05_Grenade_Launcher', 'grenadel', 0.88, (-1.9, 0.0, -3.35), (16.2, 0.0, 1.7)),
    ('06_Plasma_Gun', 'plasma', 0.82, (-3.2, 0.0, -3.1), (22.2, 0.0, 0.25)),
    ('07_Lightning_Gun', 'lightning', 0.94, (-2.8, 0.0, -0.3), (23.2, 0.0, 2.30)),
    ('08_Railgun', 'railgun', 0.87, (-4.9, 0.0, 1.85), (18.2, 0.0, 3.55)),
)
ROOT = 'models/ova/weapons'
MAX_VERTS = 960  # Renderer tessellation limit is 1000, strictly exclusive.
MAX_TRIS = 1800
GAUNTLET_ROTOR = {'Amber rotor ring', 'Raised hub cap',
                  *(f'Swept rotor vane {number}' for number in range(1, 5))}
# The rotor lies in the Blender XY plane. The game spins about the tag's X axis.
GAUNTLET_PIVOT = (4.1735, -1.5, -1.80975)
GAUNTLET_AXES = (0, 0, 1, 0, 1, 0, -1, 0, 0)
IDENTITY = (1, 0, 0, 0, 1, 0, 0, 0, 1)


def gauntlet_rotor_coordinates(vector):
    return Vector((vector.z, vector.y, -vector.x))


def material_name(material):
    return re.sub(r'[^a-z0-9]+', '_', material.name.lower()).strip('_')


def material_input(material):
    nodes = material.node_tree.nodes if material.node_tree else ()
    principled = next((node for node in nodes if node.type == 'BSDF_PRINCIPLED'), None)
    emitter = next((node for node in nodes if node.type == 'EMISSION'), None)
    if not (principled or emitter):
        raise ValueError(f'Unsupported weapon material {material.name}')
    base = (principled.inputs['Base Color'] if principled else emitter.inputs['Color'])
    image = None
    weight = 0.0
    if base.is_linked:
        source = base.links[0].from_node
        if source.type == 'MIX' and source.data_type == 'RGBA':
            base = source.inputs[6]
            image_node = source.inputs[7].links[0].from_node if source.inputs[7].is_linked else None
            if image_node and image_node.type == 'TEX_IMAGE':
                image = image_node.image
                weight = max(0, min(.65, source.inputs[0].default_value))
        elif source.type == 'TEX_IMAGE':
            image = source.image
            weight = 1.0
    if image and weight and not image.packed_file:
        raise ValueError(f'{material.name} references unpacked texture {image.name}')
    return tuple(base.default_value[:3]), image, weight, emitter is not None


def weapon_shader(material, stem):
    shader = f'{ROOT}/{stem}_{material_name(material)}'
    shading = 'identity' if material_input(material)[3] else 'lightingDiffuse'
    if shader == f'{ROOT}/railgun_cyan_emitter':
        shading = 'entity'  # cgame supplies the current recharge level
    texture = f'{ROOT}/{stem}_baked.tga'
    if stem == 'machinegun' and bpy.context.scene.get('ova_machinegun_front') and shading == 'lightingDiffuse':
        stages = [
            f'    {{\n        stage diffuseMap\n        clampmap {texture}\n        rgbGen {shading}\n    }}'
        ]
        for stage, channel in (('normalMap', 'normal'), ('specularMap', 'specular'), ('pbrMap', 'pbr')):
            stages.append(f'    {{\n        stage {stage}\n        clampmap {ROOT}/{stem}_{channel}.png\n    }}')
        return shader, shader + '\n{\n' + '\n'.join(stages) + '\n}\n'
    return shader, f'{shader}\n{{\n    {{\n        clampmap {texture}\n        rgbGen {shading}\n    }}\n}}\n'


def bevel_rocket_muzzle():
    housing = bpy.context.scene.objects['Rounded octagonal primary housing']
    mesh = bmesh.new()
    try:
        mesh.from_mesh(housing.data)
        edges = [edge for edge in mesh.edges
                 if edge.is_manifold and edge.calc_face_angle() > .37
                 and min((housing.matrix_world @ vertex.co).x for vertex in edge.verts) > 23.8]
        if not edges:
            raise ValueError('Rocket launcher muzzle rim is missing')
        bmesh.ops.bevel(mesh, geom=edges, offset=.19, segments=2, profile=.5,
                        affect='EDGES', clamp_overlap=True)
        bmesh.ops.recalc_face_normals(mesh, faces=list(mesh.faces))
        mesh.to_mesh(housing.data)
        housing.data.update()
    finally:
        mesh.free()
    return len(edges)


def bevel_plasma_front():
    count = 0
    for name, width in (('Bullnose upper shell', .19), ('Plasma front bezel', .14)):
        obj = bpy.context.scene.objects[name]
        mesh = bmesh.new()
        try:
            mesh.from_mesh(obj.data)
            edges = [edge for edge in mesh.edges if edge.is_manifold and edge.calc_face_angle() > .45
                     and min((obj.matrix_world @ vertex.co).x for vertex in edge.verts) > 17.5]
            if edges:
                bmesh.ops.bevel(mesh, geom=edges, offset=width, segments=2, profile=.5,
                                affect='EDGES', clamp_overlap=True)
                bmesh.ops.recalc_face_normals(mesh, faces=list(mesh.faces))
                mesh.to_mesh(obj.data)
                obj.data.update()
                count += len(edges)
        finally:
            mesh.free()
    if not count:
        raise ValueError('Plasma launcher front bevel edges are missing')
    return count


def perforate_machinegun_sleeve():
    sleeve = bpy.context.scene.objects['Machinegun side-vent barrel sleeve']
    # Angles run from the crown down each side. Radial cutters affect only
    # the intended side, leaving the muzzle ring and the receiver untouched.
    outer = (15.6, 17.4, 19.2, 21.0, 22.8)
    staggered = (16.5, 18.3, 20.1, 21.9)
    rows = ((0, staggered, .35), (-24, outer, .34), (24, outer, .34),
            (-90, staggered, .36), (90, staggered, .36),
            (-112, outer[1:], .32), (112, outer[1:], .32))
    mesh = bmesh.new()
    openings = []
    try:
        for degrees, stations, radius in rows:
            angle = math.radians(degrees)
            outward = Vector((0, math.sin(angle), math.cos(angle)))
            for x in stations:
                axis = Vector((x, 0, .42))
                start = axis + outward * 6
                hit, old_surface, _, _ = sleeve.ray_cast(start, -outward)
                if not hit:
                    raise ValueError(f'Cooling hole outside sleeve at {x}, {degrees} degrees')
                openings.append((start, outward, old_surface))
                transform = Matrix.Translation(axis + outward * 2.1) @ Matrix.Rotation(-angle, 4, 'X')
                bmesh.ops.create_cone(mesh, cap_ends=True, cap_tris=False, segments=16,
                                      radius1=radius, radius2=radius, depth=3.6, matrix=transform)
        for face in mesh.faces:
            face.material_index = 0
        cutter_data = bpy.data.meshes.new('OVA cooling vent cutter')
        cutter_data.materials.append(sleeve.data.materials[0])
        mesh.to_mesh(cutter_data)
    finally:
        mesh.free()
    cutter = bpy.data.objects.new('OVA cooling vent cutter', cutter_data)
    bpy.context.scene.collection.objects.link(cutter)
    modifier = sleeve.modifiers.new('Recessed barrel cooling holes', 'BOOLEAN')
    modifier.operation = 'DIFFERENCE'
    modifier.solver = 'EXACT'
    modifier.object = cutter
    before = len(sleeve.data.polygons)
    try:
        with bpy.context.temp_override(object=sleeve, active_object=sleeve):
            bpy.ops.object.modifier_apply(modifier=modifier.name)
        delta = len(sleeve.data.polygons) - before
        if delta <= 0:
            raise ValueError('The machine gun sleeve did not acquire cooling holes')
        for start, outward, previous in openings:
            hit, current, _, _ = sleeve.ray_cast(start, -outward)
            if hit and (previous - current).dot(outward) < .45:
                raise ValueError('A cooling row has an obstructed opening')
        return dict(vent_face_delta=delta, vent_openings=len(openings),
                    vent_rows=[{'angle_degrees': a, 'opening_count': len(xs)} for a, xs, _ in rows])
    finally:
        bpy.data.objects.remove(cutter, do_unlink=True)
        bpy.data.meshes.remove(cutter_data)


def machinegun_receiver_roof():
    receiver = bpy.context.scene.objects['Sculpted upper receiver']
    points = [receiver.matrix_world @ vertex.co for vertex in receiver.data.vertices]
    height = max(point.z for point in points)
    roof = [point for point in points if abs(point.z - height) < 1e-5]
    bounds = tuple((min(point[axis] for point in roof), max(point[axis] for point in roof))
                   for axis in range(2))
    return height, bounds


def model_geometry(convert, ratio, *, rotor=False, split_gauntlet=False, machinegun_roof=None):
    mesh_materials = defaultdict(list)
    scene = bpy.context.scene
    hidden_triangles = 0
    for source in sorted(scene.objects, key=lambda obj: obj.name):
        if source.type != 'MESH' or source.hide_render or source.name == 'Stage floor':
            continue
        if split_gauntlet and (source.name in GAUNTLET_ROTOR) != rotor:
            continue
        lod = None
        # Collapsing the machined receiver spine can close the internal
        # channel that shows the barrel through the cooling holes.
        keep_channel = scene.get("ova_machinegun_cooling_layout") and source.name in ("Receiver spine", "Brushed alloy")
        if ratio < 1.0 and len(source.data.polygons) >= 24 and not keep_channel:
            lod = source.modifiers.new("OVA export LOD", 'DECIMATE')
            lod.ratio = ratio
            lod.use_collapse_triangulate = True
        obj = source.evaluated_get(bpy.context.evaluated_depsgraph_get())
        mesh = obj.to_mesh()
        try:
            mesh.calc_loop_triangles()
            mesh.calc_normals_split()
            uv = mesh.uv_layers.active
            normal_matrix = obj.matrix_world.to_3x3().inverted().transposed()
            carry_sight = machinegun_roof is not None and source.name == 'Raised carry sight'
            for tri in mesh.loop_triangles:
                if tri.area <= 1e-10:
                    continue
                if carry_sight:
                    height, bounds = machinegun_roof
                    points = [obj.matrix_world @ mesh.vertices[vertex].co for vertex in tri.vertices]
                    if all(abs(point.z - height) < 1e-5 and
                           all(low <= point[axis] <= high for axis, (low, high) in enumerate(bounds))
                           for point in points):
                        hidden_triangles += 1
                        continue
                material = mesh.materials[tri.material_index]
                records = []
                # MD3 fronts use clockwise indices viewed from their outward normals.
                for i in reversed(tri.loops):
                    loop = mesh.loops[i]
                    spot = convert(obj.matrix_world @ mesh.vertices[loop.vertex_index].co)
                    st = (uv.data[i].uv.x, 1 - uv.data[i].uv.y) if uv else (0.0, 0.0)
                    normal = (normal_matrix @ loop.normal).normalized()
                    if rotor:
                        spot = gauntlet_rotor_coordinates(Vector(spot))
                        normal = gauntlet_rotor_coordinates(normal)
                    xyz = tuple(round(v * 64) for v in spot)
                    records.append((*xyz, enc_normal(normal), *st))
                xyz0, xyz1, xyz2 = (Vector(record[:3]) for record in records)
                if (xyz1 - xyz0).cross(xyz2 - xyz0).length_squared > 0:
                    mesh_materials[material].append(tuple(records))
        finally:
            obj.to_mesh_clear()
            if lod:
                source.modifiers.remove(lod)
    if machinegun_roof is not None and hidden_triangles != 2:
        raise ValueError(f'Expected two coplanar carry-sight triangles, found {hidden_triangles}')
    return mesh_materials


def surfaces(triangles):
    table, indices = {}, []
    for triangle in triangles:
        new_vertices = len(set(triangle) - table.keys())
        if len(table) + new_vertices > MAX_VERTS or len(indices) == MAX_TRIS:
            yield tuple(table), indices
            table, indices = {}, []
        indices.append(tuple(table.setdefault(vertex, len(table)) for vertex in triangle))
    if indices:
        yield tuple(table), indices


def surface_bytes(name, shader, vertices, indices):
    start = 108
    shaders = start + len(indices) * 12
    uv = shaders + 68
    coords = uv + len(vertices) * 8
    end = coords + len(vertices) * 8
    header = struct.pack('<4s64s10i', b'IDP3', zstr(name, 64), 0, 1, 1, len(vertices), len(indices),
                         start, shaders, uv, coords, end)
    return b''.join((
        header,
        b''.join(struct.pack('<3i', *triangle) for triangle in indices),
        struct.pack('<64si', zstr(shader, 64), 0),
        b''.join(struct.pack('<2f', *v[4:]) for v in vertices),
        b''.join(struct.pack('<3hH', *v[:4]) for v in vertices),
    ))


def write_model(model, stem, by_material, material_shaders, tags):
    serialized, points = [], []
    for material, tris in sorted(by_material.items(), key=lambda item: item[0].name):
        shader = material_shaders[material]
        for vertices, indices in surfaces(tris):
            points.extend(tuple(v / 64 for v in record[:3]) for record in vertices)
            serialized.append(surface_bytes(f'{stem}_{len(serialized)}', shader, vertices, indices))
    if not 1 <= len(serialized) <= 32:
        raise ValueError(f'Invalid MD3 surface count for {stem}: {len(serialized)}')
    mins = tuple(min(p[i] for p in points) for i in range(3))
    maxs = tuple(max(p[i] for p in points) for i in range(3))
    radius = max(math.hypot(*point) for point in points)
    frame = struct.pack('<10f16s', *mins, *maxs, 0, 0, 0, radius, zstr('idle', 16))
    tag_data = b''.join(struct.pack('<64s12f', zstr(name, 64), *origin, *axis)
                        for name, origin, axis in tags)
    start = 108 + len(frame) + len(tag_data)
    header = struct.pack('<4si64s9i', b'IDP3', 15, zstr(stem, 64), 0, 1, len(tags), len(serialized), 0,
                         108, 108 + len(frame), start, start + sum(map(len, serialized)))
    model.write_bytes(b''.join([header, frame, tag_data, *serialized]))
    return dict(surfaces=len(serialized), vertices=len(points),
                triangles=sum(map(len, by_material.values())), bounds=[mins, maxs])


def export_weapon(src, output, stem, scale, grip, muzzle):
    bpy.ops.wm.open_mainfile(filepath=str(src), use_scripts=False)
    if bpy.data.libraries:
        raise ValueError(f'Unexpected linked Blender libraries in {src}')
    if 'Stage floor' not in bpy.context.scene.objects:
        raise ValueError(f'Unexpected scene layout in {src}')
    details = {}
    if stem == 'rocketl':
        details['beveled_edges'] = bevel_rocket_muzzle()
    if stem == 'plasma':
        details['beveled_edges'] = bevel_plasma_front()
    machinegun_roof = None
    if stem == 'machinegun':
        front = bpy.context.scene.get('ova_machinegun_front')
        if front:
            details['front'] = front
        else:
            details.update(perforate_machinegun_sleeve())
        machinegun_roof = machinegun_receiver_roof()
        details['hidden_carry_sight_triangles'] = 2
    atlas, edge_texels = bake_weapon_materials(stem, output / ROOT / f'{stem}_baked.tga', material_input)

    def convert(vector):
        return tuple((vector[i] - grip[i]) * scale for i in range(3))

    flash = convert(muzzle)
    tags = [('tag_flash', flash, IDENTITY)]
    split_gauntlet = stem == 'gauntlet'
    rotor_lods = []
    if split_gauntlet:
        if not GAUNTLET_ROTOR.issubset(bpy.context.scene.objects.keys()):
            raise ValueError(f'Gauntlet rotor is incomplete in {src}')
        tags.append(('tag_barrel', convert(GAUNTLET_PIVOT), GAUNTLET_AXES))

    def convert_rotor(vector):
        return tuple((vector[i] - GAUNTLET_PIVOT[i]) * scale for i in range(3))

    lods = []
    shaders, material_shaders = [], {}
    for level, ratio in enumerate((1.0, 0.55, 0.30)):
        # The full-detail carry sight has an upward-facing floor entirely covered
        # by the receiver roof. Keep the original atlas and omit the coplanar floor.
        by_material = model_geometry(convert, ratio, split_gauntlet=split_gauntlet,
                                     machinegun_roof=machinegun_roof if level == 0 else None)
        rotor = model_geometry(convert_rotor, ratio, rotor=True, split_gauntlet=True) if split_gauntlet else {}
        if level == 0:
            for material in sorted(by_material.keys() | rotor.keys(), key=lambda mat: mat.name):
                shader, definition = weapon_shader(material, stem)
                material_shaders[material] = shader
                shaders.append(definition)
        name = f'{stem}_{level}' if level else stem
        lods.append(write_model(output / ROOT / f'{name}.md3', name, by_material, material_shaders, tags))
        if rotor:
            name = f'{stem}_barrel_{level}' if level else f'{stem}_barrel'
            rotor_lods.append(write_model(output / ROOT / f'{name}.md3', name, rotor, material_shaders, ()))
    if not lods[0]['triangles'] > lods[1]['triangles'] > lods[2]['triangles']:
        raise ValueError(f'Model LODs did not reduce geometry for {stem}')
    report = dict(source=src.name, sha256=hashlib.sha256(src.read_bytes()).hexdigest(), lods=lods, muzzle=flash,
                  atlas_size=atlas, edge_mask_texels=edge_texels, **details)
    if split_gauntlet:
        if len(rotor_lods) != len(lods) or not rotor_lods[0]['triangles'] > rotor_lods[1]['triangles'] > rotor_lods[2]['triangles']:
            raise ValueError('The gauntlet rotor requires three progressively lighter meshes')
        report.update(rotor_lods=rotor_lods, rotor_pivot=convert(GAUNTLET_PIVOT))
    return shaders, report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('source', 'assets', 'report'):
        parser.add_argument(key, type=Path)
    parser.add_argument('--only', choices=[entry[1] for entry in WEAPONS], help='Export one weapon to a staging directory.')
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    (args.assets / ROOT).mkdir(parents=True, exist_ok=True)
    (args.assets / 'scripts').mkdir(parents=True, exist_ok=True)
    shaders, reports = [], {}
    for name, stem, *transform in WEAPONS:
        if args.only and stem != args.only:
            continue
        definitions, report = export_weapon(args.source / f'{name}.blend', args.assets, stem, *transform)
        shaders.extend(definitions)
        reports[stem] = report
    (args.assets / 'scripts/ova_weapon_models.shader').write_text('\n'.join(shaders), encoding='ascii')
    args.report.write_text(json.dumps(reports, indent=2) + '\n', encoding='ascii')


if __name__ == '__main__':
    main()
