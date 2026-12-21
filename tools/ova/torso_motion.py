# SPDX-License-Identifier: GPL-2.0-or-later
"""Retarget Keel's authored Taunt2 to Doom's locally installed torso."""

from heapq import heappop, heappush
import json
from itertools import combinations
from math import acos, dist, exp, inf, radians, sqrt
from pathlib import Path

from approved_articulated_motion import _closest_triangle_weights, approved_offensive, audit_approved_attachments
from author_oa_taunt_model import TAG, VERTEX, author_clip, decode_normal, encode_normal, smooth
from prepare_hq_models import load_model, require
from prepare_local_hq import (FRAME, adaptive_edges, animation_safe_edges, curvature_offset,
                                 curvature_vertex, expanded_frame_bounds, generate, normal_curve,
                                 retains_winding)
from prepare_taunt_model import surface_sections
from repair_taunt_edges import constrain_edges
from taunt_lod_transfer import basis, weighted
from rigid_motion import (IDENTITY, REST, add, apply, around, between, blend_transforms,
                          cross, dot, length, matrixq, mm, mv, qaxis, qmatrix, qslerp, scale,
                          sub, transpose, unit)

DOOM_PLATE = set(range(95, 110)) - {97, 100, 106}
DOOM_WRIST = set(range(90, 94))
DOOM_HAND = set(range(110, 121))
DOOM_FIXED = DOOM_PLATE | DOOM_WRIST | DOOM_HAND
DOOM_SEAM_CONSTRAINTS = {"temporal_weight": .85, "face_floor": .60}
DOOM_TORSO_FIT = {"": (.9, .65), "_hq": (1.5, .65), "_1": (2.5, .7), "_2": (.9, .65)}

# The two LOD 1 cloth strips beside the rigid plates. Bind coincident UV splits
# by their neutral positions so the contact adjustments cannot split an edge.
_LOD1_FREE_CONTACT = ((457, 454, 797), (359, -134, 828), (188, 11, 1026))
_LOD1_WEAPON_CONTACT = ((-446, -118, 251), (-226, -421, 1074), (-181, -368, 157))
# Center key, falloff width, and displacement in MD3 coordinate units.
_LOD1_FREE_CURVES = (
    (8, 3.5, ((2.51949629, .29984219, 5.87556237),) * 3),
    (13, 2, ((.89473676, .09190785, 2.05148704),) * 3),
)
_LOD1_WEAPON_CURVES = (
    (15, 2, ((-1.68607344, -1.46814513, -.13894687),) * 3),
    (8, 3.5, ((-4.85384886, -4.15100289, -.41149270),) * 3),
    (15, 3.5, ((-3.14441203, -2.73799059, -.25912644),
               (-4.35115316, -3.78875805, -.35857223),
               (-6.02677556, -5.24780296, -.49665784))),
    (11, 3.5, ((-3.03366724, -2.52340268, -.24352042),
               (-4.38546065, -3.64782367, -.35203241),
               (-6.20105506, -5.15803405, -.49777493))),
)


def doom_rest_points(clip, indices):
    vertices = dict.fromkeys(vertex[:3] for surface in clip.surfaces
                             for vertex in VERTEX.iter_unpack(
                                 surface_sections(surface)[3][:surface[0][5]*VERTEX.size]))
    require(len(vertices) == 179, "Unknown Doom seam vertex binding")
    return {point for number, point in enumerate(vertices) if number in indices}


def doom_fixed_points(clip):
    """Return the authored plate, wrist and hand anchors for LOD transfer."""
    return doom_rest_points(clip, DOOM_FIXED)


def doom_hq_vertices(compiled, first, count):
    """Transport the HQ curvature offsets in the rigid armour's own frame."""
    plate = doom_rest_points(load_model(compiled), DOOM_PLATE)

    def bind(surface):
        _, name, _, _, _, size, *_ = surface[0]
        name = name.split(b'\0', 1)[0]
        if name not in (b'u_larm', b'u_rarm'):
            return None
        stream = surface_sections(surface)[3]
        stride = size * VERTEX.size
        rest = tuple(VERTEX.iter_unpack(stream[first * stride:(first + 1) * stride]))
        anchors = {i for i, vertex in enumerate(rest) if name == b'u_rarm' or vertex[:3] in plate}
        start, end = max(combinations(sorted(anchors), 2), key=lambda pair: dist(rest[pair[0]][:3], rest[pair[1]][:3]))
        axis = sub(rest[end][:3], rest[start][:3])
        third = max(sorted(anchors), key=lambda i: sum(v * v for v in cross(axis, sub(rest[i][:3], rest[start][:3]))))
        keys = start, end, third
        reference = transpose(basis([rest[i][:3] for i in keys]))
        rotations = []
        for frame in range(first, first + count):
            vertices = tuple(VERTEX.iter_unpack(stream[frame * stride:(frame + 1) * stride]))
            rotations.append(mm(basis([vertices[i][:3] for i in keys]), reference))

        def vertex_at(frame, vertices, a, b):
            left, right = vertices[a], vertices[b]
            if not (first < frame < first + count - 1 and a in anchors and b in anchors):
                return curvature_vertex(left, right, False)
            offset = mv(rotations[frame - first], curvature_offset(rest[a], rest[b], False))
            position = tuple(round((left[i] + right[i]) * .5 + offset[i]) for i in range(3))
            require(all(-32768 <= value <= 32767 for value in position), "Doom plate midpoint outside MD3 range")
            return position

        return vertex_at

    return bind


def _guard_stock_hq_edges(surface, selected, stances):
    safe = animation_safe_edges(*surface, selected.copy(), continuous=True)
    linear = selected - safe

    def vertex_at(frame, vertices, a, b):
        left, right = vertices[a], vertices[b]
        curved = curvature_vertex(left, right, False)
        if (a, b) not in linear:
            return curved
        weight = smooth(max(0., 1. - min(abs(frame - f) for f in stances) / 4.))
        mid = tuple((x + y) * .5 for x, y in zip(left[:3], right[:3]))
        return tuple(round(x + (y - x) * weight) for x, y in zip(mid, curved))

    guarded = animation_safe_edges(*surface, selected.copy(), continuous=True, vertex_at=vertex_at)
    return guarded, vertex_at


def doom_hq_edge_plan(compiled, stock, stances, vertex_factory):
    """Keep the same validated subdivisions across stock and taunt playback."""
    clip = [surface for surface in load_model(compiled).surfaces if surface[2]]
    original = [surface for surface in stock.surfaces if surface[2]]
    result = []
    for taunt, surface in zip(clip, original, strict=True):
        require(taunt[2] == surface[2], "Doom HQ taunt topology does not match stock")
        selected = adaptive_edges(*taunt, False)
        while selected:
            taunt_safe = animation_safe_edges(*taunt, selected.copy(), continuous=True,
                                              vertex_at=vertex_factory(taunt))
            stock_safe, _ = _guard_stock_hq_edges(surface, taunt_safe, stances)
            if stock_safe == selected:
                break
            selected = stock_safe
        result.append(sorted(selected))
    return result


def doom_stock_hq(raw, join):
    stock = load_model(raw)
    surfaces = [surface for surface in stock.surfaces if surface[2]]
    edge_plan, stances = join["edges"], join["stances"]
    require(len(edge_plan) == len(surfaces), "Doom HQ edge plan does not match stock")
    require(len(stances) == 2 and all(0 <= f < stock.header[4] for f in stances),
            "Doom HQ transition frames do not match stock")
    edges = [set(map(tuple, pairs)) for pairs in edge_plan]
    vertices = {}
    for surface, selected in zip(surfaces, edges, strict=True):
        allowed = {tuple(sorted(pair)) for face in surface[2]
                   for pair in zip(face, face[1:] + face[:1])}
        require(selected <= allowed, "Doom HQ edge plan contains an unknown stock edge")
        guarded, vertex_at = _guard_stock_hq_edges(surface, selected, stances)
        require(guarded == selected,
                "Doom HQ edge plan loses winding during stock animation")
        vertices[surface[0][1]] = vertex_at
    return generate(raw, vertex_factory=lambda surface: vertices[surface[0][1]], edge_plan=edges)


def _torso_surfaces(model, first, count):
    offset = model.header[10]
    result = {}
    for surface in model.surfaces:
        name, _, _, packed, faces = surface_sections(surface)
        stride = surface[0][5] * VERTEX.size
        frames = tuple(tuple(VERTEX.iter_unpack(packed[frame * stride:(frame + 1) * stride]))
                       for frame in range(first, first + count))
        result[b"_".join(name.split(b"_")[:2])] = frames, faces, offset + surface[0][10] + first * stride
        offset += surface[0][-1]
    return result


def _torso_fit_weights(source, model, plate):
    torso, faces, _ = model[b"u_torso"]
    points = [v[:3] for v in torso[0]]
    panels = {name: frames for name, (frames, _, _) in model.items() if name != b"u_torso"}
    attached = {v[:3] for frames in panels.values() for v in frames[0]}
    original, original_faces, _ = source[b"u_larm"]
    original_points = [v[:3] for v in original[0]]
    plate = {scale(v, 1 / 64) for v in plate}
    arm_triangles = [tuple(scale(original_points[i], 1 / 64) for i in face) for face in original_faces]
    torso_triangles = [tuple(scale(points[i], 1 / 64) for i in face) for face in faces]

    attachments = []
    for name in (b"u_larm", b"u_rarm"):
        rest_points = {v[:3]: i for i, v in reversed(tuple(enumerate(panels[name][0])))}
        for point, index in rest_points.items():
            point = scale(point, 1 / 64)
            if name == b"u_larm":
                (_, weights), triangle = min(((_closest_triangle_weights(point, *tri), tri)
                                               for tri in arm_triangles), key=lambda result: result[0][0])
                if sum(w for w, vertex in zip(weights, triangle) if vertex in plate) < .95:
                    continue
            face_index, (distance_squared, weights) = min(
                ((i, _closest_triangle_weights(point, *tri)) for i, tri in enumerate(torso_triangles)),
                key=lambda result: result[1][0])
            if distance_squared <= 4:
                attachments.append((panels[name], index, faces[face_index], weights, sqrt(distance_squared)))

    inner = {points[i] for _, _, face, _, _ in attachments for i in face}
    nearby = {points[i] for face in faces if any(points[j] in inner for j in face) for i in face}
    columns = {point: i for i, point in enumerate(sorted(nearby - attached))}
    links = {tuple(sorted((points[i], points[j]))) for a, b, c in faces for i, j in ((a, b), (b, c), (c, a))
             if points[i] != points[j] and (points[i] in columns or points[j] in columns)}
    return points, columns, attachments, sorted(links)


def _torso_factor(matrix):
    for i, row in enumerate(matrix):
        for j in range(i + 1):
            value = row[j] - sum(row[k] * matrix[j][k] for k in range(j))
            row[j] = sqrt(value) if i == j else value / matrix[j][j]


def _torso_solve(factor, rhs):
    for i, row in enumerate(factor):
        for j in range(i):
            rhs[i] = sub(rhs[i], scale(rhs[j], row[j]))
        rhs[i] = scale(rhs[i], 1 / row[i])
    for i in reversed(range(len(factor))):
        for j in range(i + 1, len(factor)):
            rhs[i] = sub(rhs[i], scale(rhs[j], factor[j][i]))
        rhs[i] = scale(rhs[i], 1 / factor[i][i])
    return rhs


def _torso_edge_contacts(sections, targets, rest, faces):
    contacts = []
    rest_faces = [tuple(rest[i] for i in face) for face in faces]
    for name in (b"u_larm", b"u_rarm"):
        frames, triangles, _ = sections[name]
        anchors = {index for arm, index, *_ in targets if arm is frames}
        edges = {tuple(sorted((a, b))) for face in triangles
                 for a, b in combinations(face, 2) if a in anchors and b in anchors}
        for a, b in sorted(edges):
            midpoint = tuple((scale(add(frame[a][:3], frame[b][:3]), .5),) for frame in frames)
            distance_squared = min(_closest_triangle_weights(midpoint[0][0], *tri)[0] for tri in rest_faces)
            if distance_squared <= (2 * 64) ** 2:
                contacts.append((midpoint, 0, None, None, sqrt(distance_squared), None))
    return contacts


def _torso_refit_contacts(poses, targets, faces, points, columns, regularizer, *,
                          gain=.95, limit=.56, clearance_reduction=0.):
    """Follow the cloth contact as a plate crosses a triangle edge."""
    clearance_floor = max(.75, .82 - clearance_reduction) * 64
    zero = (0., 0., 0.)
    offsets = [[zero] * len(columns) for _ in poses]
    face_columns = [tuple(columns.get(points[vertex]) for vertex in face) for face in faces]
    for frame, pose in enumerate(poses[1:-1], 1):
        triangles = [tuple(pose[i] for i in face) for face in faces]
        factor = [row.copy() for row in regularizer]
        rhs = offsets[frame]
        for arm, index, _, _, rest_clearance, _ in targets:
            anchor = arm[frame][index][:3]
            (distance2, weights), controls, tri = min(
                ((_closest_triangle_weights(anchor, *tri), cols, tri)
                 for cols, tri in zip(face_columns, triangles)),
                key=lambda hit: hit[0][0])
            clearance = max(rest_clearance - clearance_reduction * 64, clearance_floor)
            if distance2 <= clearance * clearance:
                continue
            displacement = sub(anchor, weighted(tri, weights))
            distance = sqrt(distance2)
            shift = scale(displacement, 1 - clearance / distance)
            # Give the largest local gaps more influence when contacts share a cloth vertex.
            pressure = 1 + min(2.0, .42 * (distance - clearance) / 64)
            for i, a in zip(controls, weights):
                if i is None:
                    continue
                rhs[i] = add(rhs[i], scale(shift, a * pressure))
                for j, b in zip(controls, weights):
                    if j is not None:
                        factor[i][j] += a * b * pressure
        _torso_factor(factor)
        _torso_solve(factor, rhs)

    revised = [poses[0]]
    for frame, pose in enumerate(poses[1:-1], 1):
        moves = [scale(add(scale(offsets[frame][i], .6),
                           scale(add(offsets[frame - 1][i], offsets[frame + 1][i]), .2)), gain)
                 for i in range(len(columns))]
        revised.append(tuple(tuple(round(p + min(limit * 64, max(-limit * 64, d)))
                                   for p, d in zip(vertex, moves[columns[anchor]]))
                             if anchor in columns else vertex for anchor, vertex in zip(points, pose)))
    revised.append(poses[-1])
    return revised


def _torso_retains_winding(old, new, faces):
    for i in range(1, len(old)):
        for face in faces:
            before = normal_curve(old[i - 1], old[i], face)
            after = normal_curve(new[i - 1], new[i], face)
            if before != after and not retains_winding(before, after):
                return False
    return True


def _doom_lod1_contact_curves(poses, points, columns):
    """Keep the two cloth strips under the moving corners of the plates."""
    groups = ((_LOD1_FREE_CONTACT, _LOD1_FREE_CURVES), (_LOD1_WEAPON_CONTACT, _LOD1_WEAPON_CURVES))
    if len(poses) != 45 or any(point not in columns for anchors, _ in groups for point in anchors):
        return poses

    result = list(poses)
    for anchors, curves in groups:
        for center, width, offsets in curves:
            moves = dict(zip(anchors, offsets))
            for frame in range(1, len(poses) - 1):
                weight = exp(-((frame - center) / width) ** 2)
                result[frame] = tuple(
                    tuple(round(pos + weight * delta) for pos, delta in zip(vertex, moves[anchor]))
                    if anchor in moves else vertex
                    for anchor, vertex in zip(points, result[frame])
                )
    return result


def fit_doom_torso(raw, primary, first, count, detail):
    """Close both plate seams by moving adjacent cloth while keeping shared vertices pinned."""
    original = load_model(raw)
    sections = _torso_surfaces(original, first, count)
    torso, faces, offset = sections[b"u_torso"]
    reference = load_model(primary)
    points, columns, attachments, links = _torso_fit_weights(
        _torso_surfaces(reference, first, 1), sections, doom_rest_points(reference, DOOM_PLATE))
    size = len(columns)
    stiffness, strength = DOOM_TORSO_FIT[detail]
    matrix = [[0.0] * size for _ in range(size)]
    for i in range(size):
        matrix[i][i] = .16

    def accumulate(matrix, row, weight):
        for i, a in row.items():
            for j, b in row.items():
                matrix[i][j] += weight * a * b

    for a, b in links:
        row = {columns[point]: sign for point, sign in ((a, 1), (b, -1)) if point in columns}
        accumulate(matrix, row, stiffness / max(.125, dist(a, b) / 64))
    contact_stiffness = (.65 if detail == '_1' else .48) / stiffness
    regularizer = [[contact_stiffness * value for value in row] for row in matrix]
    for i, row in enumerate(regularizer):
        row[i] += .16 * (1 - contact_stiffness)
    if detail == '_1':
        regularizer = [[.70 * value for value in row] for row in regularizer]
    targets = []
    for arm, index, face, weights, clearance in attachments:
        row = {}
        for i, w in zip(face, weights):
            point = points[i]
            if point in columns:
                col = columns[point]
                row[col] = row.get(col, 0) + w
        accumulate(matrix, row, 1)
        targets.append((arm, index, face, weights, (clearance + .12) * 64, row))

    # Factor the same positive-definite system once for all gesture frames.
    _torso_factor(matrix)

    result = bytearray(raw)
    old = tuple(tuple(v[:3] for v in frame) for frame in torso)
    revised = [old[0]]
    changed_faces = [face for face in faces if any(points[i] in columns for i in face)]
    for frame in range(1, count - 1):
        rhs = [[0., 0., 0.] for _ in columns]
        for arm, index, face, weights, clearance, row in targets:
            shift = sub(arm[frame][index][:3], weighted([old[frame][j] for j in face], weights))
            reach = length(shift)
            if reach > max(clearance, .9 * 64):
                fraction = 1 - max(clearance, .9 * 64) / reach
                for col, weight in row.items():
                    rhs[col] = add(rhs[col], scale(shift, fraction * weight))
        _torso_solve(matrix, rhs)
        new = tuple(tuple(round(pos + min(.55*64, max(-.55*64, delta*strength))) for pos, delta in
                          zip(vertex, rhs[columns[anchor]])) if anchor in columns else vertex
                    for anchor, vertex in zip(points, old[frame]))
        revised.append(new)

    revised.append(old[-1])
    if not _torso_retains_winding(old, revised, changed_faces):
        return raw
    if detail == '_1':
        refined = _torso_refit_contacts(revised, targets, faces, points, columns, regularizer)
        if (_torso_retains_winding(revised, refined, changed_faces) and
                _torso_retains_winding(old, refined, changed_faces)):
            revised = refined
            # A seam edge can lift away between two supported endpoints.
            contacts = _torso_edge_contacts(sections, targets, old[0], faces)
            if contacts:
                fitted_edges = _torso_refit_contacts(revised, targets + contacts, faces, points, columns,
                                                     regularizer, gain=.80, limit=.34)
                if (_torso_retains_winding(revised, fitted_edges, changed_faces) and
                        _torso_retains_winding(old, fitted_edges, changed_faces)):
                    revised = fitted_edges
                    # The coarse shoulder seam has few cloth controls. Give
                    # the remaining contact error more weight at those points.
                    contact_regularizer = [[.34 * value for value in row] for row in regularizer]
                    fitted_contact = _torso_refit_contacts(revised, targets + contacts, faces, points, columns,
                                                           contact_regularizer, gain=.88, limit=.78,
                                                           clearance_reduction=.21)
                    if (_torso_retains_winding(revised, fitted_contact, changed_faces) and
                            _torso_retains_winding(old, fitted_contact, changed_faces)):
                        revised = fitted_contact
        local_contacts = _doom_lod1_contact_curves(revised, points, columns)
        if (_torso_retains_winding(revised, local_contacts, changed_faces) and
                _torso_retains_winding(old, local_contacts, changed_faces)):
            revised = local_contacts
    else:
        contacts = _torso_edge_contacts(sections, targets, old[0], faces)
        fitted_contact = _torso_refit_contacts(revised, targets + contacts, faces, points, columns,
                                               regularizer, gain=.92, limit=.63, clearance_reduction=.13)
        if (_torso_retains_winding(revised, fitted_contact, changed_faces) and
                _torso_retains_winding(old, fitted_contact, changed_faces)):
            revised = fitted_contact

    for frame, new in enumerate(revised[1:-1], 1):
        before_normals = [(0., 0., 0.)] * len(new)
        after_normals = before_normals.copy()
        for a, b, c in changed_faces:
            before = cross(sub(old[frame][b], old[frame][a]), sub(old[frame][c], old[frame][a]))
            after = cross(sub(new[b], new[a]), sub(new[c], new[a]))
            for i in (a, b, c):
                before_normals[i] = add(before_normals[i], before)
                after_normals[i] = add(after_normals[i], after)
        for i, vertex in enumerate(new):
            a, b = before_normals[i], after_normals[i]
            normal = torso[frame][i][3]
            if a != b and length(a) and length(b):
                normal = encode_normal(mv(between(a, b), decode_normal(normal)))
            VERTEX.pack_into(result, offset + (frame * len(new) + i) * VERTEX.size, *vertex, normal)

    surfaces = []
    cursor = original.header[10]
    for _, data, _ in original.surfaces:
        surfaces.append(result[cursor:cursor + len(data)])
        cursor += len(data)
    frames = expanded_frame_bounds(original.frames, surfaces)
    start = (first + 1) * FRAME.size
    end = (first + count - 1) * FRAME.size
    result[original.header[8] + start:original.header[8] + end] = frames[start:end]
    return bytes(result)


def mesh_distances(edges, positions, anchors):
    distances = dict.fromkeys(anchors, 0.)
    pending = [(0., anchor) for anchor in sorted(anchors)]
    while pending:
        distance, vertex = heappop(pending)
        if distance != distances[vertex]:
            continue
        for adjacent in sorted(edges[vertex]):
            step = distance + dist(positions[vertex], positions[adjacent])
            if step < distances.get(adjacent, inf):
                distances[adjacent] = step
                heappush(pending, (step, adjacent))
    return distances


def approved_doom(stock, frame, first, stop):
    vertices, edges = {}, {}
    for surface in stock.surfaces:
        name, _, _, stream, faces = surface_sections(surface)
        stride = surface[0][5] * VERTEX.size
        ids = []
        for vertex in VERTEX.iter_unpack(stream[frame * stride:(frame + 1) * stride]):
            point = tuple(value / 64 for value in vertex[:3])
            ids.append(vertices.setdefault(point, len(vertices)))
        if name == b"u_larm":
            edges = {i: set() for i in ids}
            for face in faces:
                a, b, c = (ids[i] for i in face)
                edges[a].update((b, c))
                edges[b].update((c, a))
                edges[c].update((a, b))
    require(len(vertices) == 179 and len(edges) == 61, "Unknown Doom body binding")
    positions = list(vertices)

    def center(indices):
        return tuple(sum(positions[i][axis] for i in indices) / len(indices) for axis in range(3))

    shoulder = center((95, 96, 98, 101, 103, 108))
    elbow = center((61, 62, 66, 67, 68, 70, 73, 74, 75, 77, 78, 97, 100, 106))
    wrist = center((90, 91, 92, 93))
    fingertips = center((110, 113, 115, 116))
    gun_shoulder = center((165, 166, 170, 172, 176))
    tag_stride = stock.header[5] * TAG.size
    tags = {name.split(b"\0", 1)[0]: values
            for name, *values in TAG.iter_unpack(stock.tags[frame * tag_stride:(frame + 1) * tag_stride])}
    head = tags[b"tag_head"]
    head_x = unit(head[3:6])
    head_z = unit(cross(head_x, head[6:9]))
    head_y = cross(head_z, head_x)
    joints = {
        "spine": tuple(tags[b"tag_torso"][:3]),
        "neck": tuple(head[:3]),
        "head_axis_0": head_x,
        "head_axis_1": head_y,
        "head_axis_2": head_z,
        "lshoulder": shoulder,
        "lelbow": elbow,
        "lwrist": wrist,
        "lhand_axis_end": fingertips,
    }
    poses = list(approved_offensive(joints))

    plate = DOOM_PLATE
    hand_ring = DOOM_WRIST
    to_plate = mesh_distances(edges, positions, plate)
    to_hand = mesh_distances(edges, positions, hand_ring)
    skin = {}
    for i, point in enumerate(positions):
        if i < 60:
            chest = smooth((point[2] - 2.5) / 4.5)
            shoulder_share = smooth((point[1] - 2.) / 5.) * smooth((point[2] - 8.) / 5.)
            row = {"spine": chest * (1. - shoulder_share), "waist": 1. - chest,
                   "shoulder": chest * shoulder_share}
        elif i >= 121:
            row = {"gun": 1.}
        elif i >= 110:
            row = {"lhand": 1.}
        elif i in plate:
            row = {"shoulder": 1.}
        elif i in hand_ring:
            row = {"lradial": .55, "lhand": .45}
        elif i in {84, 85, 86, 87}:
            row = {"lradial": 1.}
        else:
            # The sleeve is folded in the stock gun stance. Follow the welded
            # surface to locate its elbow and cuff rather than a straight ray.
            along = to_plate[i] / (to_plate[i] + to_hand[i])
            forearm = smooth((along - .34) / .12)
            pronation = smooth((along - .35) / .21)
            plate_seam = smooth((.23 - along) / .12)
            row = {"shoulder": (1. - forearm) * plate_seam,
                   "lupperarm": (1. - forearm) * (1. - plate_seam), "lforearm": forearm * (1. - pronation),
                   "lradial": forearm * pronation}
        skin[point] = {name: weight for name, weight in row.items() if weight > 0.}

    # Keep Doom's existing weapon-arm rotation and attachment through the new
    # free-arm gesture. The shared choreography drives the shoulder and head.
    gun_track = json.loads(Path(__file__).with_name("torso_motion_reference.json").read_text())["frames"]
    require(len(gun_track) == len(poses), "Doom grip track length differs from Keel Taunt2")
    samples = []
    upper_length = dist(shoulder, elbow)
    rest_upper = sub(elbow, shoulder)
    rest_fore = sub(wrist, elbow)
    rest_fingers = sub(fingertips, wrist)
    hand_back = sub(center((110, 111, 114, 118)), center((113, 116, 117, 120)))
    for frame_index, (pose, legacy) in enumerate(zip(poses, gun_track)):
        pose["waist"] = REST
        point_phase = smooth(min((frame_index - 2.) / 5., (18. - frame_index) / 5.))
        throat_phase = smooth(min((frame_index - 24.) / 6., (40. - frame_index) / 6.))
        body_axes, body_offset = pose["spine"]
        pose["spine"] = body_axes, add(body_offset, (.55 * throat_phase, 0., 0.))
        neck = joints["neck"]
        head_back = qmatrix(qaxis((0., 1., 0.), -.17 * throat_phase))
        neck_at = add(apply(pose["head"], neck), (-1.25 * throat_phase, 0., .28 * throat_phase))
        pose["head"] = around(mm(head_back, pose["head"][0]), neck, neck_at)
        shoulder_at = apply(pose["lupperarm"], shoulder)
        # Give the armour and chest-side attachment one shared pivot.
        shoulder_at = add(shoulder_at, (.85 * point_phase, 0., 0.))
        shoulder_at = add(shoulder_at, (throat_phase * (shoulder[0] - 1.5 - shoulder_at[0]), 0., 0.))
        arm_axes = pose["lupperarm"][0]
        fore_axes = pose["lforearm"][0]
        hand_axes = pose["lhand"][0]
        # Preserve Keel's timing. Pull from the elbow across the front of
        # the neck using Doom's own upper-arm and forearm lengths.
        if throat_phase > 0.:
            reach = add(neck_at, (7.55, 4.8, -1.6))
            pull = smooth((frame_index - 28.) / 6.)
            upper_goal = scale(unit((.65 - 1.25 * pull, 9., .38)), upper_length)
            elbow_goal = add(shoulder_at, upper_goal)
            aimed_upper = mm(between(mv(arm_axes, rest_upper), upper_goal), arm_axes)
            fore_direction = unit(sub(reach, elbow_goal))
            aimed_fore = mm(between(mv(fore_axes, rest_fore), fore_direction), fore_axes)
            arm_axes = qmatrix(qslerp(matrixq(arm_axes), matrixq(aimed_upper), throat_phase))
            fore_axes = qmatrix(qslerp(matrixq(fore_axes), matrixq(aimed_fore), throat_phase))
            aimed_fingers = unit(add(fore_direction, (-.49, 0., .10)))
            finger_turn = between(rest_fingers, aimed_fingers)
            aimed_back = cross(aimed_fingers, cross(mv(finger_turn, hand_back), aimed_fingers))
            upright = cross(aimed_fingers, cross((0., 0., 1.), aimed_fingers))
            palm_down = mm(between(aimed_back, upright), finger_turn)
            hand_axes = qmatrix(qslerp(matrixq(hand_axes), matrixq(palm_down), throat_phase))
        if point_phase > 0.:
            upper = mv(arm_axes, rest_upper)
            lowered = sub(upper, (0., 0., 1.1 * point_phase))
            arm_axes = mm(between(upper, lowered), arm_axes)
            # Follow the pointing line from the upper arm. A small inward
            # bend keeps the elbow unlocked without raising the wrist.
            line = unit(add(lowered, (0., -.55, -.22)))
            aimed_fore = mm(between(mv(fore_axes, rest_fore), line), fore_axes)
            aimed_hand = mm(between(mv(hand_axes, rest_fingers), line), hand_axes)
            fore_axes = qmatrix(qslerp(matrixq(fore_axes), matrixq(aimed_fore), point_phase))
            hand_axes = qmatrix(qslerp(matrixq(hand_axes), matrixq(aimed_hand), point_phase))
        pose["lupperarm"] = around(arm_axes, shoulder, shoulder_at)
        elbow_at = apply(pose["lupperarm"], elbow)
        # The return crosses the breastplate before the throat gesture.
        # Guide the wrist in front of the armour, turning at the elbow
        # with the original forearm length and attached cuff.
        clearance = smooth(min((frame_index - 17.) / 4., (41. - frame_index) / 4.))
        fore = mv(fore_axes, rest_fore)
        if clearance and elbow_at[0] + fore[0] < 10.4:
            length = dist(wrist, elbow)
            forward = min(length * .92, fore[0] + clearance * (10.4 - elbow_at[0] - fore[0]))
            side = scale(unit((0., fore[1], fore[2])), sqrt(length * length - forward * forward))
            turn = between(fore, add((forward, 0., 0.), side))
            fore_axes = mm(turn, fore_axes)
            hand_axes = mm(turn, hand_axes)
        radial_axes = mm(fore_axes, mm(transpose(pose["lforearm"][0]), pose["lradial"][0]))
        pose["lforearm"] = around(fore_axes, elbow, elbow_at)
        pose["lradial"] = around(radial_axes, elbow, elbow_at)
        # Avoid the inherited wrist kink while the free hand folds in or
        # lowers. Keep the finger direction within the forearm's bend range.
        finger_direction = unit(mv(hand_axes, rest_fingers))
        fore_direction = unit(mv(radial_axes, rest_fore))
        wrist_bend = acos(max(-1., min(1., dot(finger_direction, fore_direction))))
        if wrist_bend > radians(34.):
            align = between(finger_direction, fore_direction)
            limit = qmatrix(qslerp((1., 0., 0., 0.), matrixq(align), 1. - radians(34.) / wrist_bend))
            hand_axes = mm(limit, hand_axes)
        pose["lhand"] = around(hand_axes, wrist, apply(pose["lradial"], wrist))
        # Doom's plate rides the shoulder joint. It follows a small part of
        # the arm lift and turns from the side toward the back during the pull.
        swing = between(mv(body_axes, rest_upper), mv(arm_axes, rest_upper))
        shoulder_axes = mm(qmatrix(qslerp((1., 0., 0., 0.), matrixq(swing), .14)), body_axes)
        side_turn = smooth((frame_index - 23.) / 5.)
        rear_turn = smooth((frame_index - 28.) / 6.)
        release = smooth((43. - frame_index) / 8.)
        plate_yaw = radians(release * (17. * side_turn + 24. * rear_turn))
        shoulder_axes = mm(shoulder_axes, qmatrix(qaxis((0., 0., 1.), plate_yaw)))
        pose["shoulder"] = around(shoulder_axes, shoulder, shoulder_at)
        pose["gun"] = around(qmatrix(legacy[1]), gun_shoulder, mv(qmatrix(legacy[0]), gun_shoulder))
        samples.append((pose, {point: blend_transforms(pose, row) for point, row in skin.items()}))

    def apply_frame(point, angles, attachment=None):
        pose, geometry = samples[round(angles[0])]
        if attachment is None:
            motion = geometry[tuple(point)]
        else:
            motion = pose.get({b"tag_weapon": "gun", b"tag_head": "head"}.get(attachment), REST)
        return apply(motion, point), motion[0], IDENTITY

    keys = [(i, (i,)) for i in range(len(samples))]
    audit_approved_attachments(joints, [pose for pose, _ in samples])
    radial_shell = {i for i in edges if skin[positions[i]].get("lradial", 0.) > .99}
    upper_shell = {i for i in edges if skin[positions[i]].get("lupperarm", 0.) > .99}
    def rest_points(indices):
        return {tuple(round(value * 64) for value in positions[i]) for i in indices}

    shells = [rest_points(group) for group in (upper_shell, radial_shell)]
    # Keep the authored rigid plate and fit the surrounding sleeve and chest seam.
    # The plate, wrist and fingers follow their authored paths across the repair.
    return constrain_edges(stock, author_clip(stock, "offensive", frame, keys, apply_frame),
                           first, stop, preserve_static=True, fixed_rest_points=rest_points(DOOM_FIXED),
                           rigid_rest_groups=shells, **DOOM_SEAM_CONSTRAINTS)
