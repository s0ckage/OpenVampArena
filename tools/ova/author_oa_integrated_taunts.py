#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake gestures against the two OpenArena rigs with integrated upper bodies.

Run with Blender in background mode. The default emits three preview
poses. --gait-atlas emits source data for each stock locomotion frame.
A renderer can use a pair of these frames to interpolate a gesture.
"""

from argparse import ArgumentParser
from hashlib import sha256
import json
import math
from pathlib import Path
import sys
from zipfile import ZipFile

import bpy
from mathutils import Euler, Quaternion, Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

sys.path.insert(0, str(Path(__file__).resolve().parent))

from author_oa_taunt_model import FRAME, TAG, VERTEX, compose_surface, decode_normal, encode_normal, samples
from correct_oa_shoulder import bind_shoulder, correct_shoulder
from prepare_hq_models import HEADER, load_model, require
from prepare_taunt_model import CLIPS, clip_signature, surface_sections, validate_clip_frames

STOCK_SHA = "a4c3827c7e7e0d7572240d67026e6045db9263bc6c2ca31a704ae96d8516419c"

# Each key gives left and right IK target displacement in game units,
# followed by the added local thorax Euler angles in degrees. Both hands
# return to the source pose so a clip can join any retained stock pose.
NEUTRAL = (0,) * 9
CHOREOGRAPHY = {
    "angelyss": {
        # Extend the free hand in a challenge, retract, then flick it out again.
        "offensive": ((0, NEUTRAL), (4, (-3, -1, 7, -1, 0, 1, -3, -5, -9)),
                      (8, (9, -4, 9, -2, 1, 2, 3, 4, 11)),
                      (12, (8, -3, 9, -2, 0, 1, 3, 4, 9)),
                      (15, (0, 0, 6, 0, 0, 1, 0, 0, 2)),
                      (18, (8, -6, 11, -1, 0, 0, 4, 3, 8)), (23, NEUTRAL)),
        # Pull both forearms diagonally inward and hold the guard.
        "defensive": ((0, NEUTRAL), (5, (4, -5, 11, 0, 5, 7, -9, 0, -6)),
                      (9, (6, -8, 15, 1, 7, 9, -14, -3, -4)),
                      (18, (4, -7, 12, 0, 6, 10, -10, 0, -5)), (23, NEUTRAL)),
        # A low cross-body preparation and two held diagonal points.
        # The wrist follows the upper-body gesture above the stock gait.
        "dance": (
            (0, NEUTRAL + (0,)),
            (3, (6,-6,6, 1,-.5,-1, 4,5,-10, .12)),
            (5, (6,-6,6, 1,-.5,-1, 4,5,-10, .12)),
            (9, (4,7,23, .7,.4,-1, -7,-6,11, .9)),
            (12, (4,7,23, .7,.4,-1, -7,-6,11, .9)),
            (15, (5,-5,7, 1.4,-.6,-1, 5,4,-10, .15)),
            (16, (5,-5,7, 1.4,-.6,-1, 5,4,-10, .15)),
            (19, (4,7,23, .7,.4,-1, -7,-6,11, .9)),
            (20, (4,7,23, .7,.4,-1, -7,-6,11, .9)),
            (23, NEUTRAL + (0,)),
        ),
        # Hand to the forehead, a forward laugh and an outward dismissal.
        "mockery": ((0, NEUTRAL), (5, (0, -9, 17, 0, 0, 1, -7, 2, -7)),
                    (9, (2, -8, 16, 0, 1, 3, 9, 5, 5)),
                    (12, (0, -8, 17, 0, 0, 1, -3, 1, -4)),
                    (16, (2, -8, 15, 0, 1, 4, 12, 4, 6)),
                    (19, (5, 3, 8, -1, 0, 0, 2, -3, 4)), (23, NEUTRAL)),
    },
    "neko": {
        # Draw one claw back, sweep across the chest, then rake downward.
        "offensive": ((0, NEUTRAL), (5, (-4, 2, 15, 0, 1, 2, -5, 3, -14)),
                      (9, (4, -10, 13, -1, 1, 1, 5, -5, 14)),
                      (12, (9, -5, 5, 0, 0, 2, 11, -4, 11)),
                      (16, (4, 3, 3, 0, 0, 0, 4, 0, 4)), (23, NEUTRAL)),
        # Recoil into a high, uneven block, then push both hands outward.
        "defensive": ((0, NEUTRAL), (4, (-1, 1, 12, -2, 5, 10, -14, 4, 5)),
                      (9, (3, -6, 17, -1, 4, 14, -10, 4, -8)),
                      (13, (0, -5, 14, 1, 5, 11, -8, 0, -8)),
                      (17, (6, 1, 8, 4, 2, 7, 3, -5, 7)), (23, NEUTRAL)),
        # Lead with the chest, sweep the free paw past eye level,
        # then open on the opposite beat. The weapon hand stays low.
        "dance": (
            (0, NEUTRAL + (0,)),
            (4, (3, 0, 7,   -1, 1, 1,   4, 3, -10,   .2)),
            (6, (5, -2, 14,   -1, 1, 1,   3, 2, -11,   .45)),
            (10, (7, -4, 14,   -1, 1, 0,  -5, -4, 11,   .85)),
            (12, (7, -4, 14,   -1, 1, 0,  -5, -4, 11,   .85)),
            (16, (4, 5, 11,   1, .5, 0,   6, 4, -12,   .5)),
            (18, (4, 5, 11,   1, .5, 0,   6, 4, -12,   .5)),
            (21, (3, 0, 5,    0, 0, 0,   -1, -2, 4,   .15)),
            (23, NEUTRAL + (0,)),
        ),
        # Tip the head toward the curled paw, wag it twice, then shrug.
        "mockery": ((0, NEUTRAL), (5, (1, -7, 15, 0, 0, 0, -3, 9, -9)),
                    (8, (4, -4, 14, 0, 0, 0, 2, -4, 5)),
                    (11, (0, -7, 16, 0, 0, 0, -3, 7, -10)),
                    (14, (4, -4, 14, 0, 0, 0, 0, -4, 5)),
                    (18, (1, 3, 6, 1, -2, 5, -7, 3, 0)), (23, NEUTRAL)),
    },
}

MODEL_INPUTS = {
    "angelyss": ("angelyss-088-reanim.blend", "0e5c4dc43d25a25a9e00c4cf730b06a132983e7dafa04a8a40bbd15ab27e8617",
                 ("l_clothes", "l_hair", "l_body")),
    "neko": ("Neko.blend", "465c43e8f60b1bba76a5819d8010047cf97a69854da8dfe2ee4b6e2c640835ba",
             ("Skirt.002", "Hair.002", "Hands", "Body", "Hair")),
}
SAMPLES = {"idle": 181, "run": 111, "crouch": 197}
FRAME_INTERVAL = 90


def evaluated_mesh(name, graph):
    obj = bpy.data.objects[name].evaluated_get(graph)
    matrix = obj.matrix_world
    normal_matrix = matrix.to_3x3().inverted().transposed()
    return [(matrix @ vertex.co, (normal_matrix @ vertex.normal).normalized()) for vertex in obj.data.vertices]


def bind_surface(surface, frame, source, leg_vertices, tolerance, *, uv_source=None):
    stride = surface[0][5] * VERTEX.size
    raw = surface_sections(surface)[3][stride * frame:stride * (frame + 1)]
    tree = KDTree(len(source))
    for index, (point, _) in enumerate(source):
        tree.insert(point, index)
    tree.balance()
    uv_rows = None
    if uv_source is not None:
        import struct
        layer = uv_source.data.uv_layers.active
        require(layer is not None, "Original source UV layer missing")
        uv_samples = [(Vector((layer.data[loop.index].uv.x, 1-layer.data[loop.index].uv.y, 0)), loop.vertex_index)
                      for loop in uv_source.data.loops]
        uv_tree = KDTree(len(uv_samples))
        for i,(uv,_) in enumerate(uv_samples):uv_tree.insert(uv,i)
        uv_tree.balance()
        uv_rows = tuple(struct.iter_unpack('<2f',surface_sections(surface)[2]))
    stream = []
    max_error = 0
    for vertex,(x, y, z, normal) in enumerate(VERTEX.iter_unpack(raw)):
        position = Vector((x / 64, y / 64, z / 64))
        if uv_rows is None:
            _, index, error = tree.find(position)
        else:
            u,v = uv_rows[vertex]
            matches = uv_tree.find_range(Vector((u,v,0)),.00001)
            require(matches, "Original source UV identity missing")
            candidates = {uv_samples[i][1] for _,i,_ in matches}
            index = min(candidates,key=lambda i: ((source[i][0]-position).length_squared,i))
            error = (source[index][0]-position).length
        max_error = max(max_error, error)
        stream.append((position, normal, index, index in leg_vertices))
    require(max_error < tolerance, f"Stock frame {frame} surface {surface_sections(surface)[0]!r} differs by {max_error:.6f}")
    return raw, stream, max_error


def offset_controller(rig, bone, original, offset):
    # Transform the MD3-space offset
    # into its parent-relative pose basis before adding the translation.
    from_world = (rig.matrix_world @ bone.matrix @ original.inverted()).to_3x3().inverted()
    bone.location += from_world @ Vector(offset)


def align_free_wrist(rig, wrist, amount):
    elbow = rig.pose.bones["Bone.002_L.002"]
    finger = rig.pose.bones["Bone.002_L.009"]
    forearm = wrist.head - elbow.head
    hand = finger.head - wrist.head
    require(forearm.length_squared > 1e-6 and hand.length_squared > 1e-6,
            "Cannot align the free wrist on a collapsed hand")
    alignment = hand.rotation_difference(forearm)
    angle = min(alignment.angle, math.radians(80)) * amount
    swing = Quaternion(alignment.axis, angle)
    basis = wrist.matrix.to_quaternion()
    local_delta = basis.inverted() @ swing @ basis
    wrist.matrix_basis = wrist.matrix_basis @ local_delta.to_matrix().to_4x4()


def bind_pose(stock, frame, objects, source_meshes, foot_masks, *, uv_objects=False):
    tag = bpy.data.objects["tag_torso"]
    tag_raw = stock.tags[frame * TAG.size:(frame + 1) * TAG.size]
    tag_name, *tag_values = TAG.unpack(tag_raw)
    require(tag_name.split(b"\0", 1)[0] == b"tag_torso", "Unexpected stock attachment")
    base = tag.matrix_world.copy()
    # These original idle frames have small differences in legacy
    # IK evaluation between Blender 2.49 and 3.6. Apply the relative
    # rig delta to the shipped positions and axes, including those frames.
    legacy_idle = frame in (185, 186, 187, 189, 190, 191, 192)
    tag_error = (base.translation - Vector(tag_values[:3])).length
    require(tag_error < (0.18 if legacy_idle else 0.002),
            f"Stock frame {frame} weapon attachment differs by {tag_error:.6f}")
    tolerance = 0.55 if legacy_idle else 0.04
    bindings = [bind_surface(surface, frame, source_meshes[name], foot_masks[name], tolerance,
                             uv_source=bpy.data.objects[name] if uv_objects else None)
                for surface, name in zip(stock.surfaces, objects, strict=True)]
    return tag_raw, base, bindings


def wrist_bindings(meshes, bound):
    # Stock hand and cuff vertices sharing a position need the same
    # transform across MD3 surfaces. The Hands material also contains feet.
    hands = bpy.data.objects["Hands"]
    groups = [group.name for group in hands.vertex_groups]
    by_vertex = {}
    for vertex in hands.data.vertices:
        for side in "LR":
            if sum(g.weight for g in vertex.groups if groups[g.group].startswith(f"Bone.002_{side}.")) > .5:
                by_vertex[vertex.index] = side
    shared = {tuple(point): by_vertex[index] for point, _, index, foot in bound[meshes.index("Hands")][1]
              if not foot and index in by_vertex}
    require(set(shared.values()) == {"L", "R"}, "Expected both wrists to have bound mesh vertices")
    return shared


def bake(stock, frame, objects, clip, keys, source_meshes, binding, cancelling, shoulder_indices,
         *, matrix_frames=None, full_body=False, frame_interval=FRAME_INTERVAL,
         _pose_callback=None, _attachment_frames=None):
    require(type(full_body) is bool and type(frame_interval) is int and 8<=frame_interval<=200 and
            (not full_body or clip=="dance" and (matrix_frames is not None or _pose_callback is not None)),
            "Invalid explicit rigged full-body export")
    if matrix_frames is not None:
        from oa_integrated_rig import temporary_fk_pose
        rig = bpy.data.objects['MainArmature']
        with temporary_fk_pose(rig) as apply:
            def posed(phase):apply(matrix_frames[round(phase[0])])
            data, receipt = bake(stock, frame, objects, clip, keys, source_meshes, binding,
                                 cancelling, shoulder_indices, full_body=full_body, frame_interval=frame_interval,
                                 _pose_callback=posed, _attachment_frames=matrix_frames)
            receipt['original_rig_fk'] = dict(apply.statistics)
            return data, receipt

    rig = bpy.data.objects["MainArmature"]
    tag = bpy.data.objects["tag_torso"]
    scene = bpy.context.scene
    controls = tuple(rig.pose.bones[name] for name in ("ikhandl", "ikhandr", "thorax"))
    dance_controls = len(keys[0][1]) > len(NEUTRAL)
    wrist = rig.pose.bones["Bone.002_L.003"] if dance_controls else None
    tag_raw, base, bindings = binding
    tag_name, *tag_values = TAG.unpack(tag_raw)
    wrist_vertices = wrist_bindings(objects, bindings) if dance_controls and "Hands" in objects else {}
    wrists = {side: rig.pose.bones[f"Bone.002_{side}.003"] for side in set(wrist_vertices.values())}
    if wrists:
        scene.frame_set(frame + 1)
    wrist_rest = {side: (rig.matrix_world @ bone.matrix).copy() for side, bone in wrists.items()}
    if shoulder_indices:
        body_surface = objects.index("Body")
        stock_points = [item[0] for item in bindings]
        shoulder = bind_shoulder(stock_points[body_surface],
                                 (data for i, data in enumerate(stock_points) if i != body_surface),
                                 stock.surfaces[body_surface][2], shoulder_indices)
    point_frames = [[] for _ in stock.surfaces]
    frames, tags = [], []
    checked_foot_vertices = sum(foot for _, stream, _ in bindings for _, _, _, foot in stream)
    require(checked_foot_vertices, f"{clip}: no controlled foot vertices in stock frame {frame}")
    # Cancelled gait frames are retained for renderer interpolation.
    # Blend toward the stock pose there while keeping the same timeline.
    strength = .22 if dance_controls and cancelling else 1.0
    for controls_frame in samples(keys):
        if strength < 1.0:
            controls_frame = tuple(strength * v for v in controls_frame)
        if _pose_callback is None:
            scene.frame_set(frame + 1)
        active = any(controls_frame)
        if active:
            if _pose_callback is not None:
                _pose_callback(controls_frame)
            else:
                left, right, torso = controls
                for arm, offset in zip((left, right), (controls_frame[:3], controls_frame[3:6])):
                    original = arm.matrix_basis.copy()
                    offset_controller(rig, arm, original, offset)
                rotation = Euler(tuple(map(math.radians, controls_frame[6:9])), "XYZ")
                torso.matrix_basis = torso.matrix_basis @ rotation.to_matrix().to_4x4()
                bpy.context.view_layer.update()
            if wrist is not None:
                original_wrist = wrist.matrix_basis.copy()
                align_free_wrist(rig, wrist, controls_frame[9])
                bpy.context.view_layer.update()
        graph = bpy.context.evaluated_depsgraph_get()
        wrist_pose = {side: rig.matrix_world @ bone.matrix for side, bone in wrists.items()}
        wrist_delta = {side: (pose.translation, pose.to_quaternion() @ wrist_rest[side].to_quaternion().inverted(),
                              wrist_rest[side].translation) for side, pose in wrist_pose.items()}
        all_points = []
        for sid, (bind, mesh_name) in enumerate(zip(bindings, objects)):
            raw, stream, _ = bind
            if not active:
                point_frames[sid].append(raw)
                all_points.extend(tuple(v / 64 for v in row[:3]) for row in VERTEX.iter_unpack(raw))
                continue
            result = bytearray()
            original = source_meshes[mesh_name]
            deformed = evaluated_mesh(mesh_name, graph)
            for point, packed, index, foot in stream:
                side = wrist_vertices.get(tuple(point)) if wrist_vertices and not foot else None
                if side is not None:
                    # Preserve the original MD3 proportions, including
                    # legacy stock poses that differ from the Blender rig.
                    anchor, rotation, rest = wrist_delta[side]
                    changed = tuple(round(value * 64) for value in anchor + rotation @ (point - rest))
                    normal = encode_normal(rotation @ Vector(decode_normal(packed)))
                    all_points.append(tuple(value / 64 for value in changed))
                    result.extend(VERTEX.pack(*changed, normal))
                    continue
                before, baseline_normal = original[index]
                after, new_normal = deformed[index]
                delta = after - before
                if foot and not full_body:
                    require(delta.length < .002,
                            f"{clip}: stock frame {frame} moved a leg-bound vertex by {delta.length:.6f}")
                    changed = tuple(round(value * 64) for value in point)
                    all_points.append(tuple(value / 64 for value in changed))
                    result.extend(VERTEX.pack(*changed, packed))
                    continue
                changed = tuple(round(value * 64) for value in point + delta)
                normal = packed
                if (new_normal - baseline_normal).length_squared > 1e-8:
                    rotation = baseline_normal.rotation_difference(new_normal)
                    normal = encode_normal(rotation @ Vector(decode_normal(packed)))
                all_points.append(tuple(value / 64 for value in changed))
                result.extend(VERTEX.pack(*changed, normal))
            point_frames[sid].append(bytes(result))
        if active and shoulder_indices:
            body_frames = point_frames[body_surface]
            body_frames[-1] = correct_shoulder(body_frames[-1], *shoulder)
            all_points = [tuple(v / 64 for v in row[:3])
                          for points in point_frames for row in VERTEX.iter_unpack(points[-1])]
        low = [min(axis) for axis in zip(*all_points)]
        high = [max(axis) for axis in zip(*all_points)]
        frames.append(FRAME.pack(*low, *high, 0, 0, 0, max(math.hypot(*p) for p in all_points), clip.encode()))
        if not active:
            tags.append(tag_raw)
        else:
            if _attachment_frames is not None:
                delta = _attachment_frames[round(controls_frame[0])][b'tag_torso']
            else:
                matrix = tag.evaluated_get(graph).matrix_world
                delta = matrix @ base.inverted()
            origin = delta @ Vector(tag_values[:3])
            axes = [delta.to_3x3() @ Vector(tag_values[i:i + 3]) for i in (3, 6, 9)]
            tags.append(TAG.pack(tag_name, *origin, *(v for axis in axes for v in axis)))
            if wrist is not None:
                wrist.matrix_basis = original_wrist
    require(len(set(tags)) > 1, f"{clip}: the stock weapon attachment did not follow the gesture")
    data = build_md3(stock, frames, b"".join(tags), point_frames,
                     frame_interval=frame_interval, duration_limit=4000 if full_body else 2294)
    preview = load_model(data)
    validate_clip_frames(preview, clip)
    return data, {
        "frames": len(frames),
        "frame_msec": frame_interval,
        "max_stock_binding_error": max(row[2] for row in bindings),
        "stationary_foot_vertices": 0 if full_body else checked_foot_vertices,
        "source_leg_vertices": checked_foot_vertices,
        "motion_sha256": clip_signature(preview, list(map(b"".join, point_frames)), clip),
        "sha256": sha256(data).hexdigest(),
    }


def build_md3(stock, frames, tags, streams, *, frame_interval=FRAME_INTERVAL, duration_limit=2294):
    require(type(frame_interval) is int and 8 <= frame_interval <= 200 and
            type(duration_limit) is int and duration_limit in (2294, 4000, 4500), "Invalid MD3 clip timing")
    require(len(frames) * frame_interval <= duration_limit, "Gesture exceeds the authoritative timer")
    require(len(tags) == len(frames) * stock.header[5] * TAG.size, "Wrong attachment stream length")
    header = list(stock.header)
    frame_data = b"".join(frames)
    geometry = b"".join(compose_surface(surface, stream)
                        for surface, stream in zip(stock.surfaces, streams, strict=True))
    header[4] = len(frames)
    header[8] = HEADER.size
    header[9] = header[8] + len(frame_data)
    header[10] = header[9] + len(tags)
    header[11] = header[10] + len(geometry)
    return HEADER.pack(*header) + frame_data + tags + geometry


def frame_points(surface, index):
    stride = surface[0][5] * VERTEX.size
    return surface_sections(surface)[3][stride * index:stride * (index + 1)]


def point_positions(data):
    return [Vector(row[:3]) / 64 for row in VERTEX.iter_unpack(data)]


def weighted(values, indices, weights):
    a, b, c = (values[i] for i in indices)
    u, v, w = weights
    return a * u + b * v + c * w


def lod_binding(primary, lod_surface, frame):
    primary_points = frame_points(primary, frame)
    reference = point_positions(primary_points)
    faces = primary[2]
    tree = BVHTree.FromPolygons(reference, faces, all_triangles=True)
    raw = frame_points(lod_surface, frame)
    mapping = []
    largest_gap = 0.0
    for point in point_positions(raw):
        nearest, _, face, distance = tree.find_nearest(point)
        require(face is not None, "Stock LOD could not be bound to its primary surface")
        indices = faces[face]
        a, b, c = (reference[i] for i in indices)
        ab, ac, offset = b - a, c - a, nearest - a
        aa, bb, cc = ab.dot(ab), ab.dot(ac), ac.dot(ac)
        determinant = aa * cc - bb * bb
        require(determinant > 1e-9, "Degenerate primary face in stock LOD binding")
        inv = 1 / determinant
        v = (cc * offset.dot(ab) - bb * offset.dot(ac)) * inv
        w = (aa * offset.dot(ac) - bb * offset.dot(ab)) * inv
        mapping.append((indices, (1 - v - w, v, w)))
        largest_gap = max(largest_gap, distance)
    require(largest_gap < 2.25, f"Stock LOD binding distance {largest_gap:.3f} exceeds 2.25 units")
    return raw, primary_points, reference, mapping, largest_gap


def bake_lod(stock, primary_stock, primary_clip, frame, clip, *, preserve_feet=True,
             frame_interval=FRAME_INTERVAL):
    require(type(preserve_feet) is bool and type(frame_interval) is int and 8 <= frame_interval <= 200,
            "Invalid LOD transfer options")
    duration_limit = 4000 if clip == "dance" and not preserve_feet else 2294
    require(primary_clip.header[4] * frame_interval <= duration_limit,
            "Gesture exceeds the authoritative timer")
    require(stock.tags == primary_stock.tags, "Stock LOD attachment tables differ")
    primary_surfaces = {surface_sections(s)[0]: (s, c)
                        for s, c in zip(primary_stock.surfaces, primary_clip.surfaces, strict=True)}
    streams, gaps = [], []
    for surface in stock.surfaces:
        primary, animated = primary_surfaces[surface_sections(surface)[0]]
        raw, primary_points, reference, mapping, distance = lod_binding(primary, surface, frame)
        neutral = list(VERTEX.iter_unpack(raw))
        reference_normals = [Vector(decode_normal(row[3])) for row in VERTEX.iter_unpack(primary_points)]
        reference_normals = [weighted(reference_normals, indices, weights)
                             for indices, weights in mapping]
        points = point_positions(raw)
        streams.append([])
        gaps.append(distance)
        for i in range(primary_clip.header[4]):
            pose = frame_points(animated, i)
            if pose == primary_points:
                streams[-1].append(raw)
                continue
            displacements = [new - old for new, old in zip(point_positions(pose), reference)]
            normals = [Vector(decode_normal(row[3])) for row in VERTEX.iter_unpack(pose)]
            output = bytearray()
            for point, original, (indices, weights), base_normal in zip(points, neutral, mapping, reference_normals):
                if preserve_feet and point.z < -13:
                    output.extend(VERTEX.pack(*original))
                    continue
                position = point + weighted(displacements, indices, weights)
                new_normal = weighted(normals, indices, weights)
                rotation = base_normal.rotation_difference(new_normal)
                normal = encode_normal(rotation @ Vector(decode_normal(original[3])))
                output.extend(VERTEX.pack(*(round(value * 64) for value in position), normal))
            streams[-1].append(bytes(output))
    frames = []
    for i in range(primary_clip.header[4]):
        points = [p for stream in streams for p in point_positions(stream[i])]
        low = [min(axis) for axis in zip(*points)]
        high = [max(axis) for axis in zip(*points)]
        frames.append(FRAME.pack(*low, *high, 0, 0, 0, max(p.length for p in points), clip.encode()))
    data = build_md3(stock, frames, primary_clip.tags, streams,
                     frame_interval=frame_interval, duration_limit=duration_limit)
    model = load_model(data)
    validate_clip_frames(model, clip)
    for surface, built in zip(stock.surfaces, model.surfaces, strict=True):
        original = surface_sections(surface)
        output = surface_sections(built)
        require(original[:3] == output[:3] and original[4] == output[4],
                "LOD material or topology changed")
        neutral = frame_points(surface, frame)
        require(frame_points(built, 0) == neutral and frame_points(built, len(frames) - 1) == neutral,
                "LOD gesture did not rejoin the stock pose")
        stride = surface[0][5] * VERTEX.size
        foot_offsets = ([i * VERTEX.size for i, coords in enumerate(VERTEX.iter_unpack(neutral))
                         if coords[2] < -13 * 64] if preserve_feet else [])
        require(all(output[3][i * stride + offset:i * stride + offset + VERTEX.size] ==
                    neutral[offset:offset + VERTEX.size]
                    for i in range(len(frames)) for offset in foot_offsets),
                "LOD foot geometry changed")
    return data, {
        "frames": len(frames),
        "frame_msec": frame_interval,
        "max_stock_binding_error": max(gaps),
        "motion_sha256": clip_signature(model, list(map(b"".join, streams)), clip),
        "sha256": sha256(data).hexdigest(),
    }


def locomotion_frames(config):
    rows = {}
    for line in config.splitlines():
        values, _, comment = line.partition("//")
        name = comment.strip().split(maxsplit=1)
        if name and (name[0].startswith("LEGS_") or name[0] == "TORSO_GESTURE"):
            first, count, _, _ = map(int, values.split())
            require(name[0] not in rows and first >= 0 and count > 0,
                    f"Invalid animation range for {name[0]}")
            rows[name[0]] = first, count
    offset = rows["LEGS_WALKCR"][0] - rows["TORSO_GESTURE"][0]
    frames = {}
    # Crouch and air cancel an active taunt. Retain their last frames
    # for CGAME's ongoing old-frame interpolation when entering a taunt.
    for name, (first, count) in rows.items():
        if name.startswith("LEGS_"):
            frames[name] = list(range(first - offset, first - offset + count))
    require(all(frames.values()), "Missing locomotion range")
    return frames


def bind_neko_shoulder(stock, meshes, idle_frame):
    bpy.context.scene.frame_set(idle_frame + 1)
    bpy.context.view_layer.update()
    surface = stock.surfaces[meshes.index("Body")]
    base = evaluated_mesh("Body", bpy.context.evaluated_depsgraph_get())
    _, stream, _ = bind_surface(surface, idle_frame, base, (), .04)
    obj = bpy.data.objects["Body"]
    groups = [group.name for group in obj.vertex_groups]
    transition = set()
    for i, (_, _, index, _) in enumerate(stream):
        weight = {groups[g.group]: g.weight for g in obj.data.vertices[index].groups}
        if weight.get("Bone.002_L", 0) > .05 and weight.get("Bone.002_L.001", 0) > .15:
            transition.add(i)
    require(transition, "Neko shoulder transition has no bound vertices")
    return transition


def export_poses(stock, lods, meshes, choreography, output, poses, standing_frames, cancelling_frames, atlas):
    foot_masks = {}
    for name in meshes:
        obj = bpy.data.objects[name]
        groups = {group.index for group in obj.vertex_groups if group.name.startswith(('Bone_L.', 'Bone_R.'))}
        foot_masks[name] = {
            v.index for v in obj.data.vertices
            if sum(g.weight for g in v.groups if g.group in groups) >= 0.999
        }
    neko_shoulder = bind_neko_shoulder(stock, meshes, min(standing_frames)) if "Hands" in meshes else ()
    report = {}
    for name, frame in poses.items():
        bpy.context.scene.frame_set(frame + 1)
        graph = bpy.context.evaluated_depsgraph_get()
        baseline = {name: evaluated_mesh(name, graph) for name in meshes}
        binding = bind_pose(stock, frame, meshes, baseline, foot_masks)
        results = {}
        for clip in CLIPS:
            data, receipt = bake(stock, frame, meshes, clip, choreography[clip], baseline, binding,
                                 frame in cancelling_frames,
                                 neko_shoulder if clip == "dance" else ())
            (output / f"{name}-{clip}.md3").write_bytes(data)
            results[clip] = receipt
            if lods:
                primary = load_model(data)
                receipt["lods"] = {}
                for suffix, lod in lods.items():
                    companion, lod_receipt = bake_lod(lod, stock, primary, frame, clip)
                    (output / f"{name}-{clip}{suffix}.md3").write_bytes(companion)
                    receipt["lods"][suffix] = lod_receipt
        require(len({row["motion_sha256"] for row in results.values()}) == len(CLIPS), "Duplicate choreography")
        report[name] = {"stock_frame": frame, "clips": results} if atlas else results
    return report


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("model", choices=MODEL_INPUTS)
    parser.add_argument("rig", type=Path)
    parser.add_argument("stock", type=Path, help="Pinned pak6-patch088.pk3")
    parser.add_argument("out", type=Path)
    parser.add_argument("--gait-atlas", action="store_true", help="Export every stock locomotion frame")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    filename, digest, meshes = MODEL_INPUTS[args.model]
    require(sha256(args.rig.read_bytes()).hexdigest() == digest, f"Expected original {filename}")
    require(sha256(args.stock.read_bytes()).hexdigest() == STOCK_SHA, "Unexpected OpenArena PK3")
    with ZipFile(args.stock) as package:
        base = f"models/players/{args.model}/lower"
        config = package.read(f"models/players/{args.model}/animation.cfg").decode("ascii")
        stock = load_model(package.read(base + ".md3"))
        lods = {suffix: load_model(package.read(base + suffix + ".md3"))
                for suffix in ("_1", "_2") if base + suffix + ".md3" in package.NameToInfo}
    require(len(stock.surfaces) == len(meshes) and stock.header[5] == 1, "Unexpected stock topology")
    bpy.ops.wm.open_mainfile(filepath=str(args.rig), use_scripts=False)
    rig = bpy.data.objects["MainArmature"]
    rig.animation_data.action = bpy.data.actions["StandardAnim"]
    args.out.mkdir()
    frames = locomotion_frames(config)
    standing_frames = frozenset(frames["LEGS_IDLE"])
    cancelling_frames = {index for name in ("LEGS_JUMP", "LEGS_JUMPB", "LEGS_LAND", "LEGS_LANDB",
                                             "LEGS_IDLECR", "LEGS_WALKCR", "LEGS_SWIM")
                         for index in frames[name]} - standing_frames
    if args.gait_atlas:
        indices = sorted({index for cycle in frames.values() for index in cycle})
        require(all(0 <= index < stock.header[4] for index in indices), "Invalid stock gait frame")
        poses = {f"frame-{index:03d}": index for index in indices}
        report = {"leg_motion": "stock", "stock_animation_frames": frames,
                  "poses": export_poses(stock, lods, meshes, CHOREOGRAPHY[args.model], args.out, poses, standing_frames, cancelling_frames, True)}
    else:
        report = export_poses(stock, lods, meshes, CHOREOGRAPHY[args.model], args.out, SAMPLES, standing_frames, cancelling_frames, False)
    (args.out / "verification.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
