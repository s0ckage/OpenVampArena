#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Reduce MD3 geometry while preserving stock UVs, frame data and attachments."""

from collections import Counter
import math
import struct

from prepare_hq_models import FACE, HEADER, POINT_BYTES, SURFACE, UV_BYTES, load_model, require, subset

XYZ = struct.Struct("<3h")
UV = struct.Struct("<2f")


def points_by_frame(surface):
    info, data, _ = surface
    stride = info[5] * POINT_BYTES
    return [tuple(XYZ.unpack_from(data, start + i * POINT_BYTES) for i in range(info[5]))
            for start in (info[10] + frame * stride for frame in range(info[3]))]


def normal(points, face):
    a, b, c = (points[i] for i in face)
    ux, uy, uz = (b[i] - a[i] for i in range(3))
    vx, vy, vz = (c[i] - a[i] for i in range(3))
    return uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx


def uv_area(points, face):
    (ax, ay), (bx, by), (cx, cy) = (points[i] for i in face)
    return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)


def preserves_faces(changes, frames, uv):
    for before, after in changes:
        start, end = uv_area(uv, before), uv_area(uv, after)
        if abs(start) > 1e-10 and end / start < .2:
            return False
        for frame in frames:
            a, b = normal(frame, before), normal(frame, after)
            aa, bb = sum(x*x for x in a), sum(x*x for x in b)
            dp = sum(x*y for x,y in zip(a,b))
            # Preserve winding, prevent very thin replacement triangles, and
            # reject a large normal change in any stored pose.
            if not aa or bb * 25 < aa or dp <= 0 or dp*dp*4 < aa*bb:
                return False
    return True


def reduce_surface(sources, fraction, animated, *, max_edge=None):
    info, raw, faces = sources[0]
    uv_data = raw[info[9]:info[9] + info[5]*UV_BYTES]
    require(all(s[2] == faces and s[0][5] == info[5]
                and s[1][s[0][9]:s[0][9] + info[5]*UV_BYTES] == uv_data for s in sources),
            "Model and gesture companion topologies differ")
    uv = tuple(UV.iter_unpack(uv_data))
    require(all(math.isfinite(c) for v in uv for c in v), "Invalid MD3 UV")
    if not faces:
        return tuple(range(info[5])), faces
    frames = [frame for surface in sources for frame in points_by_frame(surface)]
    target = max(8, math.ceil(len(faces)*fraction))
    while len(faces) > target:
        edges, neighbours, incidence = Counter(), {}, {}
        for i, (a,b,c) in enumerate(faces):
            for v in (a,b,c):
                incidence.setdefault(v,[]).append(i)
                neighbours.setdefault(v,set())
            for u,v in ((a,b),(b,c),(a,c)):
                if u != v:
                    neighbours[u].add(v)
                    neighbours[v].add(u)
                    edges[min(u,v),max(u,v)] += 1
        # Boundary edges include UV seams, material borders and split
        # normals. Keep their original endpoints and their incident edges.
        boundary = {v for edge,n in edges.items() if n!=2 for v in edge}
        candidates = sorted((math.dist(frames[0][u],frames[0][v]),u,v)
                            for (u,v),count in edges.items()
                            if count==2 and u not in boundary and v not in boundary
                            and u not in animated and v not in animated)
        face_keys = {tuple(sorted(face)) for face in faces}
        used, deleted, changed = set(), set(), {}
        for length,u,v in candidates:
            if max_edge is not None and length > max_edge:
                break
            if u in used or v in used:
                continue
            ring = neighbours[u] | neighbours[v] | {u,v}
            if ring & used or len(neighbours[u] & neighbours[v])!=2:
                continue
            for src,dst in ((v,u),(u,v)):
                nearby = incidence[src]
                dropped = [i for i in nearby if dst in faces[i]]
                changes = {i:tuple(dst if x==src else x for x in faces[i])
                           for i in nearby if i not in dropped}
                if len(dropped)!=2 or not changes or any(x in animated for i in nearby for x in faces[i]):
                    continue
                keys = [tuple(sorted(face)) for face in changes.values()]
                if len(set(keys)) != len(keys) or any(key in face_keys for key in keys):
                    continue
                if not preserves_faces(((faces[i],new) for i,new in changes.items()), frames, uv):
                    continue
                changed.update(changes)
                deleted.update(dropped)
                used.update(ring)
                break
            if len(faces)-len(deleted)<=target:
                break
        if not deleted:
            break
        faces = tuple(changed.get(i,face) for i,face in enumerate(faces) if i not in deleted)
    vertices = tuple(sorted({i for face in faces for i in face}))
    compact = dict(zip(vertices,range(len(vertices)),strict=True))
    return vertices, tuple(tuple(compact[i] for i in face) for face in faces)


def encode_model(model, mappings):
    surfaces = []
    for (info, data, _), (vertices, faces) in zip(model.surfaces, mappings, strict=True):
        if not faces:
            surfaces.append(data)
            continue
        indices = b"".join(FACE.pack(*face) for face in faces)
        shaders = data[info[8]:info[8] + 68*info[4]]
        texcoords = subset(data, info[9], UV_BYTES, vertices)
        points = b"".join(subset(data, info[10] + n*info[5]*POINT_BYTES, POINT_BYTES, vertices)
                          for n in range(info[3]))
        offsets = [SURFACE.size]
        for block in (indices,shaders,texcoords,points):
            offsets.append(offsets[-1]+len(block))
        surfaces.append(SURFACE.pack(*info[:5],len(vertices),len(faces),*offsets)
                        + indices + shaders + texcoords + points)
    header=list(model.header)
    header[8] = HEADER.size
    header[9] = header[8] + len(model.frames)
    header[10] = header[9] + len(model.tags)
    header[11] = header[10] + sum(map(len,surfaces))
    encoded = HEADER.pack(*header)+model.frames+model.tags+b"".join(surfaces)
    load_model(encoded)
    return encoded
