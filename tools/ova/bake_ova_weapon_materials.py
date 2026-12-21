# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake solid weapon colors and convex edge wear into an atlas."""

import math

import bmesh
import bpy
import numpy as np


_SOURCE_UV = 'OVA Original UV'
_ATLAS_UV = 'OVA Baked UV'
_WEAR_WIDTH = .13


def _atlas_object(scene, sources):
    vertices, faces, materials, face_materials, smooth, original_uvs = [], [], [], [], [], []
    for obj in sources:
        mesh = obj.data
        offset = len(vertices)
        vertices.extend(obj.matrix_world @ vertex.co for vertex in mesh.vertices)
        uv = mesh.uv_layers.active
        for polygon in mesh.polygons:
            faces.append(tuple(offset + v for v in polygon.vertices))
            material = mesh.materials[polygon.material_index]
            if material not in materials:
                materials.append(material)
            face_materials.append(materials.index(material))
            smooth.append(polygon.use_smooth)
            original_uvs.extend(tuple(uv.data[i].uv) if uv else (0, 0) for i in polygon.loop_indices)

    mesh = bpy.data.meshes.new('OVA baking mesh')
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    assert len(mesh.loops) == len(original_uvs)
    for material in materials:
        mesh.materials.append(material)
    for polygon, slot, shading in zip(mesh.polygons, face_materials, smooth):
        polygon.material_index = slot
        polygon.use_smooth = shading
    source_uv = mesh.uv_layers.new(name=_SOURCE_UV)
    source_uv.data.foreach_set('uv', [value for point in original_uvs for value in point])
    mesh.uv_layers.new(name=_ATLAS_UV)
    mesh.uv_layers.active_index = 1
    atlas = bpy.data.objects.new('OVA baking mesh', mesh)
    scene.collection.objects.link(atlas)
    bpy.ops.object.select_all(action='DESELECT')
    atlas.select_set(True)
    bpy.context.view_layer.objects.active = atlas
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(64), island_margin=.012)
    bpy.ops.object.mode_set(mode='OBJECT')
    return atlas, materials


def _copy_atlas_uvs(atlas, sources):
    coords = [0.0] * (2 * len(atlas.data.loops))
    atlas.data.uv_layers[_ATLAS_UV].data.foreach_get('uv', coords)
    cursor = 0
    for source in sources:
        if source.data.users > 1:
            source.data = source.data.copy()
        mesh = source.data
        size = 2 * len(mesh.loops)
        layer = mesh.uv_layers.new(name=_ATLAS_UV)
        layer.data.foreach_set('uv', coords[cursor:cursor + size])
        mesh.uv_layers.active_index = len(mesh.uv_layers) - 1
        cursor += size
    if cursor != len(coords):
        raise ValueError('Weapon atlas loop count changed')


def _exposed_edges(mesh):
    topology = bmesh.new()
    try:
        topology.from_mesh(mesh)
        result = {}
        for edge in topology.edges:
            if not edge.is_manifold or not edge.is_convex or edge.calc_face_angle() < .40:
                continue
            start, end = (np.array(tuple(vertex.co)) for vertex in edge.verts)
            segment = end - start
            length_squared = segment @ segment
            if length_squared <= 1e-10:
                continue
            for face in edge.link_faces:
                result.setdefault(face.index, []).append((start, segment, length_squared))
        return result
    finally:
        topology.free()


def _wear_mask(atlas, size):
    """Rasterize the distance to a convex edge on its two incident faces."""
    mesh = atlas.data
    exposed = _exposed_edges(mesh)
    uv = mesh.uv_layers[_ATLAS_UV].data
    mask = np.zeros((size, size), dtype=np.float32)
    mesh.calc_loop_triangles()
    for triangle in mesh.loop_triangles:
        edges = exposed.get(triangle.polygon_index)
        if not edges:
            continue
        chart = np.array([tuple(uv[loop].uv) for loop in triangle.loops]) * size - .5
        basis = (chart[1:] - chart[0]).T
        if abs(np.linalg.det(basis)) < 1e-8:
            continue
        inverse = np.linalg.inv(basis)
        xmin, ymin = np.maximum(0, np.floor(chart.min(axis=0) - 1)).astype(int)
        xmax, ymax = np.minimum(size, np.ceil(chart.max(axis=0) + 2)).astype(int)
        y, x = np.ogrid[ymin:ymax, xmin:xmax]
        x, y = x - chart[0, 0], y - chart[0, 1]
        u = inverse[0, 0] * x + inverse[0, 1] * y
        v = inverse[1, 0] * x + inverse[1, 1] * y
        # One texel of bleed keeps the mask continuous at chart borders.
        border = np.linalg.norm(inverse, axis=1)
        inside = ((u >= -border[0]) & (v >= -border[1]) &
                  (u + v <= 1 + np.linalg.norm(inverse.sum(axis=0))))
        if not inside.any():
            continue
        points = np.array([tuple(mesh.vertices[index].co) for index in triangle.vertices])
        position = points[0] + u[inside, None] * (points[1] - points[0]) + v[inside, None] * (points[2] - points[0])
        nearest = np.full(len(position), _WEAR_WIDTH ** 2)
        for start, segment, length_squared in edges:
            relative = position - start
            along = np.clip((relative * segment).sum(axis=1) / length_squared, 0, 1)
            offset = relative - along[:, None] * segment
            nearest = np.minimum(nearest, (offset * offset).sum(axis=1))
        strength = 1 - np.sqrt(nearest) / _WEAR_WIDTH
        region = mask[ymin:ymax, xmin:xmax]
        region[inside] = np.maximum(region[inside], strength * strength)

    pixels = np.empty((size, size, 4), dtype=np.float32)
    pixels[:, :, :3] = mask[:, :, None]
    pixels[:, :, 3] = 1
    image = bpy.data.images.new('OVA convex-edge mask', width=size, height=size, float_buffer=True)
    image.colorspace_settings.name = 'Non-Color'
    image.pixels.foreach_set(pixels.ravel())
    return image, int(np.count_nonzero(mask))


def _material(source, image, edge_image, material_input):
    tint, surface_image, image_weight, glowing = material_input(source)
    material = bpy.data.materials.new('OVA bake ' + source.name)
    material.use_nodes = True
    nodes = material.node_tree.nodes
    links = material.node_tree.links
    nodes.clear()

    output = nodes.new('ShaderNodeOutputMaterial')
    emit = nodes.new('ShaderNodeEmission')
    emit.inputs['Color'].default_value = (*tint, 1)
    links.new(emit.outputs[0], output.inputs['Surface'])
    target = nodes.new('ShaderNodeTexImage')
    target.image = image
    if glowing and surface_image is not None and image_weight > 0:
        uv = nodes.new('ShaderNodeUVMap')
        uv.uv_map = _SOURCE_UV
        texture = nodes.new('ShaderNodeTexImage')
        texture.image = surface_image
        links.new(uv.outputs[0], texture.inputs['Vector'])
        base = nodes.new('ShaderNodeMixRGB')
        base.inputs[0].default_value = image_weight
        base.inputs[1].default_value = (*tint, 1)
        links.new(texture.outputs['Color'], base.inputs[2])
        links.new(base.outputs[0], emit.inputs['Color'])
    else:
        base = nodes.new('ShaderNodeRGB')
        base.outputs[0].default_value = (*tint, 1)

    if not glowing:
        uv = nodes.new('ShaderNodeUVMap')
        uv.uv_map = _ATLAS_UV
        edge = nodes.new('ShaderNodeTexImage')
        edge.image = edge_image
        edge.extension = 'EXTEND'
        links.new(uv.outputs[0], edge.inputs['Vector'])
        polymer = 'polymer' in source.name.lower()
        wear = nodes.new('ShaderNodeMixRGB')
        wear.blend_type = 'SCREEN'
        links.new(edge.outputs['Color'], wear.inputs[0])
        links.new(base.outputs[0], wear.inputs[1])
        wear.inputs[2].default_value = (.018, .018, .018, 1) if polymer else (.072, .072, .072, 1)
        links.new(wear.outputs[0], emit.inputs['Color'])

    nodes.active = target
    target.select = True
    return material


def bake_weapon_materials(stem, output, material_input):
    """Attach atlas UVs in memory and bake tint plus edge-local wear."""
    scene = bpy.context.scene
    sources = sorted((obj for obj in scene.objects if obj.type == 'MESH' and
                      not obj.hide_render and obj.name != 'Stage floor'), key=lambda obj: obj.name)
    atlas, materials = _atlas_object(scene, sources)
    _copy_atlas_uvs(atlas, sources)
    size = 2048 if stem == 'rocketl' else 1024
    edge_mask, edge_texels = _wear_mask(atlas, size)
    image = bpy.data.images.new(stem + ' material atlas', width=size, height=size, alpha=False)
    for slot, material in enumerate(materials):
        atlas.data.materials[slot] = _material(material, image, edge_mask, material_input)
    visibility = [(obj, obj.hide_render) for obj in scene.objects if obj != atlas]
    try:
        for obj, _ in visibility:
            obj.hide_render = True
        scene.render.engine = 'CYCLES'
        scene.cycles.device = 'CPU'
        scene.cycles.samples = 12
        scene.cycles.seed = 0
        scene.render.threads_mode = 'FIXED'
        scene.render.threads = 12
        scene.render.bake.margin = 8
        bpy.context.view_layer.update()
        bpy.ops.object.bake(type='EMIT', margin=8, use_clear=True, use_selected_to_active=False)
        image.filepath_raw = str(output.resolve())
        image.file_format = 'TARGA'
        image.save()
    finally:
        for obj, hidden in visibility:
            obj.hide_render = hidden
        bpy.data.objects.remove(atlas, do_unlink=True)
    return size, edge_texels
