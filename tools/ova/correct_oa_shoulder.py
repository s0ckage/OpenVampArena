#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Correct stock Neko shoulder strain during offline dance export."""

from collections import defaultdict

from mathutils import Vector

from author_oa_taunt_model import VERTEX, decode_normal, encode_normal


def positions(raw):
    return [Vector(row[:3]) / 64 for row in VERTEX.iter_unpack(raw)]


def bind_shoulder(body, adjacent, faces, shoulder_indices):
    rest = positions(body)
    anchored = {tuple(point) for stream in adjacent for point in positions(stream)}
    welded = {}
    indices = [welded.setdefault(tuple(point), len(welded)) for point in rest]
    rest = [Vector(point) for point in welded]
    edges = sorted({tuple(sorted((indices[l], indices[r]))) for f in faces
                    for l, r in zip(f, f[1:] + f[:1]) if indices[l] != indices[r]})
    around = defaultdict(set)
    for l, r in edges:
        around[l].add(r)
        around[r].add(l)
    shoulder = {indices[i] for i in shoulder_indices}
    border = set().union(*(around[ix] for ix in shoulder)) - shoulder
    allowed = dict.fromkeys(shoulder, 1.0)
    allowed.update(dict.fromkeys(border, .40))
    for slot in border:
        for peer in around[slot]:
            allowed.setdefault(peer, .12)
    mobility = [0.0 if tuple(point) in anchored else allowed.get(i, 0.0) for i, point in enumerate(rest)]
    constraints = [(l, r, (rest[l] - rest[r]).length, mobility[l], mobility[r]) for l, r in edges
                   if mobility[l] or mobility[r]]
    return faces, indices, mobility, constraints

def normals(points, faces):
    out = [Vector((0, 0, 0)) for _ in points]
    for u, v, w in faces:
        normal = (points[v] - points[u]).cross(points[w] - points[u])
        for i in (u, v, w):
            out[i] += normal
    return out

def correct_shoulder(raw, faces, indices, mobility, constraints):
    pre = positions(raw)
    goal = [None] * len(mobility)
    for i, slot in enumerate(indices):
        if goal[slot] is None:
            goal[slot] = pre[i]
        elif (goal[slot] - pre[i]).length > .025:
            raise ValueError(f"Torn shoulder seam between duplicated stock vertices, slot {slot}")
    points = [v.copy() for v in goal]
    # Restore local edge lengths within a small tolerance while tethering
    # vertices to the authored pose. The seam and other surfaces stay fixed.
    for _ in range(13):
        for l, r, length, ml, mr in constraints:
            direction = points[r] - points[l]
            size = direction.length
            if size < 1e-6 or length < 1e-6:
                continue
            error = size - min(1.12 * length, max(.88 * length, size))
            if error:
                step = (.8 * error / (size * (ml + mr))) * direction
                points[l] += ml * step
                points[r] -= mr * step
        for i, weight in enumerate(mobility):
            if weight:
                points[i] = points[i].lerp(goal[i], .03)
                offset = points[i] - goal[i]
                if offset.length > 2.0:
                    points[i] = goal[i] + offset.normalized() * 2.0
    # Reject corrections that flatten or turn any originally valid face.
    # Attenuate only the offending vertices and keep welded seams together.
    affected = []
    # Ignore faces whose original area is below the MD3 quantization scale.
    for u, v, w in faces:
        if any(mobility[indices[i]] for i in (u, v, w)):
            reference = (pre[v] - pre[u]).cross(pre[w] - pre[u])
            if reference.length_squared > 1024 / 64**4:
                affected.append((u, v, w, reference))
    for _ in range(12):
        after = [Vector(tuple(round(x * 64) / 64 for x in points[i])) if mobility[i] else pre[v]
                 for v, i in enumerate(indices)]
        rejected = set()
        for u, v, w, reference in affected:
            normal = (after[v] - after[u]).cross(after[w] - after[u])
            if normal.dot(reference) <= 0 or normal.length_squared < .04 * reference.length_squared:
                rejected.update(indices[i] for i in (u, v, w) if mobility[indices[i]])
        if not rejected:
            break
        for i in sorted(rejected):
            points[i] = points[i].lerp(goal[i], .5)
    else:
        return raw
    n0, n1 = normals(pre, faces), normals(after, faces)
    result = bytearray()
    for i, (_, _, _, packed) in enumerate(VERTEX.iter_unpack(raw)):
        normal = packed
        if n0[i].length_squared > 1e-8 and n1[i].length_squared > 1e-8:
            rotation = n0[i].rotation_difference(n1[i])
            if rotation.angle > 1e-4:
                normal = encode_normal(rotation @ Vector(decode_normal(packed)))
        result.extend(VERTEX.pack(*(round(v * 64) for v in after[i]), normal))
    return bytes(result)
