# SPDX-License-Identifier: GPL-2.0-or-later
"""Keep retargeted MD3 edges inside the target's observed animation envelope."""
from collections import defaultdict
from math import dist, hypot
from author_oa_taunt_model import VERTEX, compose_surface, decode_normal, encode_normal
from prepare_hq_models import HEADER, load_model, require
from prepare_taunt_model import surface_sections
from prepare_local_hq import expanded_frame_bounds
from rigid_motion import between, cross, dot, mv, sub


def _batch_solver(constraints, pose_points):
    """Project independent edge pairs together across the gesture samples."""
    import numpy as np

    batches=[]
    occupied=[]
    for edge in constraints:
        i,j=edge[:2]
        for group,used in zip(batches,occupied):
            if i not in used and j not in used:
                group.append(edge)
                used.update((i,j))
                break
        else:
            batches.append([edge])
            occupied.append({i,j})
    groups=[]
    for group in batches:
        data=np.asarray(group,dtype=np.float64)
        groups.append((data[:,0].astype(np.intp),data[:,1].astype(np.intp),
                       data[:,2],data[:,3],data[:,4,None]))
    points=np.asarray(pose_points,dtype=np.float64)
    inner=points[1:-1]
    for _ in range(400):
        largest=0.
        for i,j,lo,hi,share in groups:
            delta=inner[:,i]-inner[:,j]
            distance=np.linalg.norm(delta,axis=2)
            error=distance-np.clip(distance,lo,hi)
            active=(np.abs(error)>=1.) & (distance>1.e-8)
            largest=max(largest,float(np.max(np.abs(error))))
            amount=np.divide(error,distance,out=np.zeros_like(error),where=active)
            correction=delta*amount[:,:,None]
            inner[:,i]-=correction*share
            inner[:,j]+=correction*(1.-share)
        if largest<8.:
            break
    return points.tolist()


def _project_face(points, triangle, movable, target, previous_direction):
    """Keep the face open and avoid a fold to the other side of the seam."""
    a, b, c = (points[i] for i in triangle)
    normal = cross(sub(b, a), sub(c, a))
    magnitude = hypot(*normal)
    against_previous = dot(normal, previous_direction)
    if against_previous >= .5 * magnitude and magnitude >= target:
        return 0.
    direction = (tuple(value / magnitude for value in normal)
                 if against_previous > .6 * magnitude else previous_direction)
    deficit = target - dot(normal, direction)
    if deficit <= 0.:
        return 0.
    gradients = (cross(sub(b, c), direction), cross(sub(c, a), direction),
                 cross(sub(a, b), direction))
    denominator = sum(dot(gradients[i], gradients[i]) for i in movable)
    if denominator <= 1.e-8:
        return 0.
    step = deficit / denominator
    for i in movable:
        point = points[triangle[i]]
        for axis in range(3):
            point[axis] += step * gradients[i][axis]
    return deficit / denominator**.5


def constrain_edges(original, clip, first, stop, *, preserve_static=False, fixed_rest_points=(),
                    batch_solver=False, rigid_rest_groups=(), temporal_weight=0., face_floor=0.):
    require(0 <= first < stop <= original.header[4], "Invalid constraint frame interval")
    require(len(original.surfaces) == len(clip.surfaces), "Constraint surface count mismatch")
    trajectories = []
    mapping = {}
    surfaces = []
    edges = set()
    for native, posed in zip(original.surfaces, clip.surfaces):
        src, dst = surface_sections(native), surface_sections(posed)
        require(src[:3] == dst[:3] and src[4] == dst[4], "Constraint topology mismatch")
        count = native[0][5]
        samples = list(VERTEX.iter_unpack(src[3][first*count*8:stop*count*8]))
        verts = list(VERTEX.iter_unpack(dst[3]))
        ids = []
        for i in range(count):
            path = tuple(value[:3] for value in samples[i::count])
            # Weld a seam only when both rest geometry and native motion agree.
            if path not in mapping:
                mapping[path] = len(trajectories)
                trajectories.append(path)
            ids.append(mapping[path])
        triangles = [tuple(ids[i] for i in face) for face in src[4]]
        for a, b, c in triangles:
            for j, k in ((a,b), (b,c), (c,a)):
                if j != k:
                    edges.add((min(j,k), max(j,k)))
        surfaces.append((posed, ids, verts, triangles, []))

    fixed = set()
    if preserve_static or fixed_rest_points:
        for _, ids, vertices, _, _ in surfaces:
            for i,j in enumerate(ids):
                rest = vertices[i][:3]
                if rest in fixed_rest_points or (preserve_static and
                        all(v[:3] == rest for v in vertices[i::len(ids)])):
                    fixed.add(j)

    # Mesh edges alone do not preserve the thickness of a folded sleeve.
    # Cross-brace each rigid shell against its first authored pose.
    braces = {}
    for group in rigid_rest_groups:
        rest = {j: vertices[i][:3] for _, ids, vertices, _, _ in surfaces
                for i, j in enumerate(ids) if vertices[i][:3] in group}
        ordered = sorted(rest)
        for offset, i in enumerate(ordered):
            for j in ordered[offset+1:]:
                braces[i,j] = dist(rest[i],rest[j])
    constraints = []
    for i, j in sorted(edges | braces.keys()):
        distances = [braces[i,j]] if (i,j) in braces else [dist(a,b) for a,b in zip(trajectories[i], trajectories[j])]
        if i in fixed and j in fixed:
            continue
        share_i = 0. if i in fixed else 1. if j in fixed else .5
        constraints.append((i,j,min(distances),max(distances),share_i))

    pose_points=[]
    for frame in range(clip.header[4]):
        points = [None]*len(trajectories)
        for _, ids, vertices, _, _ in surfaces:
            offset = frame*len(ids)
            for i,j in enumerate(ids):
                if points[j] is None:
                    points[j] = list(vertices[offset+i][:3])
        pose_points.append(points)
    solved=_batch_solver(constraints,pose_points) if batch_solver else None
    require(0. <= temporal_weight <= 1. and 0. <= face_floor <= 1.
            and not (batch_solver and (temporal_weight or face_floor)),
            "Temporal and face constraints use the sequential edge solver")
    face_targets = []
    if face_floor:
        for triangle in sorted({t for _, _, _, triangles, _ in surfaces for t in triangles}):
            a, b, c = (pose_points[0][i] for i in triangle)
            area = hypot(*cross(sub(b, a), sub(c, a)))
            movable = tuple(i for i, point in enumerate(triangle) if point not in fixed)
            # Ignore reference faces dominated by MD3's positional quantization.
            if area >= 128. and movable:
                face_targets.append((triangle, movable, area * face_floor))
    previous_correction = None
    previous_normals = []
    for frame,points in enumerate(pose_points):
        before = [tuple(p) for p in points]
        if solved is not None:
            points=solved[frame]
        elif 0 < frame < clip.header[4]-1:
            if temporal_weight and previous_correction is not None:
                # Carry the previous correction relative to each authored
                # pose. Independent solves can fold to opposite sides of a
                # joint even when both poses satisfy their edge constraints.
                proximity = temporal_weight * min(1., (clip.header[4] - 1 - frame) / 3.)
                for i, correction in enumerate(previous_correction):
                    if i not in fixed:
                        for axis in range(3):
                            points[i][axis] += proximity * correction[axis]
            for _ in range(400 if preserve_static else 100):
                largest = 0.
                for i,j,lo,hi,share_i in constraints:
                    a,b = points[i],points[j]
                    dx,dy,dz = a[0]-b[0],a[1]-b[1],a[2]-b[2]
                    length = hypot(dx,dy,dz)
                    error = length-min(hi,max(lo,length))
                    if abs(error)<1. or length<1.e-8:
                        continue
                    largest = max(largest,abs(error))
                    amount = error/length
                    for k,delta in enumerate((dx,dy,dz)):
                        a[k] -= share_i*amount*delta
                        b[k] += (1.-share_i)*amount*delta
                for (triangle, movable, target), prior in zip(face_targets, previous_normals, strict=True):
                    largest = max(largest, _project_face(points, triangle, movable, target, prior))
                if largest < 8.: # One eighth of a game unit.
                    break
            if temporal_weight:
                previous_correction = [sub(point, raw) for point, raw in zip(points, before, strict=True)]
        if face_targets:
            frame_normals = []
            for i, (triangle, _, _) in enumerate(face_targets):
                a, b, c = (points[j] for j in triangle)
                normal = cross(sub(b, a), sub(c, a))
                length = hypot(*normal)
                frame_normals.append(tuple(value/length for value in normal) if length else previous_normals[i])
            previous_normals = frame_normals
        old, new = defaultdict(lambda:[0.,0.,0.]), defaultdict(lambda:[0.,0.,0.])
        for _, _, _, triangles, _ in surfaces:
            for a,b,c in triangles:
                for field,positions in ((old,before),(new,points)):
                    normal = cross(sub(positions[b],positions[a]),sub(positions[c],positions[a]))
                    for i in (a,b,c):
                        for k in range(3):
                            field[i][k] += normal[k]
        rotations = {i:between(old[i],new[i]) for i in old
                     if hypot(*old[i])>1.e-6 and hypot(*new[i])>1.e-6 and old[i]!=new[i]}
        for _, ids, vertices, _, stream in surfaces:
            encoded = bytearray()
            for i,j in enumerate(ids):
                vertex = vertices[frame*len(ids)+i]
                normal = vertex[3]
                if j in rotations and j not in fixed:
                    normal = encode_normal(mv(rotations[j],decode_normal(normal)))
                encoded.extend(VERTEX.pack(*(round(v) for v in points[j]),normal))
            stream.append(bytes(encoded))
    payloads = [compose_surface(surface,stream) for surface,_,_,_,stream in surfaces]
    bounds = expanded_frame_bounds(clip.frames,payloads)
    return load_model(HEADER.pack(*clip.header)+bounds+clip.tags+b''.join(payloads))

