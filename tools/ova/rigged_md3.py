# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline rig binding and joint refinement for released MD3 meshes."""

from collections import defaultdict
import math
import struct

from mathutils import Matrix, Vector
from mathutils.kdtree import KDTree

from author_oa_taunt_model import VERTEX
from prepare_taunt_model import surface_sections


def bind_uv_weights(obj, model, frame):
    """Match the Blender skin through UVs and resolve mirrored UVs by position."""
    armature = next(modifier.object for modifier in obj.modifiers if modifier.type == "ARMATURE")
    uv_layer = obj.data.uv_layers.active
    samples = []
    for loop in obj.data.loops:
        vertex = obj.data.vertices[loop.vertex_index]
        uv = uv_layer.data[loop.index].uv
        weights = {
            obj.vertex_groups[group.group].name: group.weight
            for group in vertex.groups if group.weight > 0.0001
        }
        if weights:
            samples.append((Vector((uv.x, 1 - uv.y, 0)), obj.matrix_world @ vertex.co, weights))
    tree = KDTree(len(samples))
    for index, (uv, _, _) in enumerate(samples):
        tree.insert(uv, index)
    tree.balance()

    surface, = model.surfaces
    _, _, uv_data, vertices, _ = surface_sections(surface)
    stride = surface[0][5] * VERTEX.size
    positions = tuple(VERTEX.iter_unpack(vertices[frame * stride:(frame + 1) * stride]))
    weights_by_point = defaultdict(list)
    for (u, v), (x, y, z, _) in zip(struct.iter_unpack("<2f", uv_data), positions, strict=True):
        point = (x / 64, y / 64, z / 64)
        matches = tree.find_range(Vector((u, v, 0)), 0.00001)
        if not matches:
            raise ValueError(f"No weighted UV binding for {obj.name} at {point}")
        target = Vector(point)
        index = min((index for _, index, _ in matches),
                    key=lambda i: ((samples[i][1] - target).length_squared, i))
        weights_by_point[point].append(samples[index][2])

    weighted = []
    for point, bindings in sorted(weights_by_point.items()):
        totals = defaultdict(float)
        for weights in bindings:
            for name, weight in weights.items():
                totals[name] += weight
        mass = sum(totals.values())
        if mass <= 0:
            raise ValueError(f"No positive rig weights at {point}")
        weighted.append((point, {name: weight / mass for name, weight in sorted(totals.items())}))

    joints = {
        bone.name: {"head": list(armature.matrix_world @ bone.head),
                    "parent": bone.parent.name if bone.parent else None}
        for bone in armature.pose.bones
    }
    return {"source": obj.name, "input_vertices": len(positions), "weights": weighted, "joints": joints}



def bind_posed_uv_weights(obj, model, frame):
    """Resolve mirrored UVs in the sampled pose without editing source data.

    The ordinary binder intentionally retains its original behaviour. A caller
    that matches a posed MD3 frame can opt into evaluated vertex positions;
    original vertex-group weights and UVs are carried by a temporary mesh.
    """
    import bpy
    visibility = [(modifier, modifier.show_viewport) for modifier in obj.modifiers]
    clone = copied_mesh = sampled = evaluated = None
    try:
        for modifier, _ in visibility:
            if modifier.type != 'ARMATURE':
                modifier.show_viewport = False
        bpy.context.view_layer.update()
        evaluated = obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
        sampled = evaluated.to_mesh()
        if len(sampled.vertices) != len(obj.data.vertices):
            raise ValueError('Posed UV binding requires unchanged source topology')
        clone = obj.copy()
        clone.data = obj.data.copy()
        copied_mesh = clone.data
        for original, posed in zip(copied_mesh.vertices, sampled.vertices):
            original.co = posed.co
        return bind_uv_weights(clone, model, frame)
    finally:
        if sampled is not None:
            evaluated.to_mesh_clear()
        if clone is not None:
            bpy.data.objects.remove(clone)
        if copied_mesh is not None and copied_mesh.users == 0:
            bpy.data.meshes.remove(copied_mesh)
        for modifier, visible in visibility:
            modifier.show_viewport = visible


def translation(vector):
    return Matrix.Translation(Vector(vector))


def solve_leg(hip, knee, ankle, hip_offset, foot_offset):
    thigh, shin = knee-hip, ankle-knee
    upper, lower = thigh.length, shin.length
    new_hip = hip+hip_offset
    new_ankle = ankle+foot_offset
    axis = new_ankle - new_hip
    length = axis.length
    assert abs(upper-lower)+.0001 < length < upper+lower, (length,upper,lower)
    direction = axis / length
    bend = (thigh-direction*thigh.dot(direction)).normalized()
    segment = (upper**2 + length**2 - lower**2)/(2*length)
    new_knee = new_hip + direction*segment + bend*math.sqrt(upper**2-segment**2)
    return (
        translation(new_hip) @ thigh.rotation_difference(new_knee-new_hip).to_matrix().to_4x4() @ translation(-hip),
        translation(new_knee) @ shin.rotation_difference(new_ankle-new_knee).to_matrix().to_4x4() @ translation(-knee),
        translation(foot_offset),
    )


def surface_constraints(model, frame, *, relative_margin=.19):
    # MD3 splits vertices at UV seams. Correct the welded positions and reuse
    # the result for every matching position without changing the UV indices.
    faces = []
    for surface in model.surfaces:
        count = surface[0][5]
        _, _, _, stream, triangles = surface_sections(surface)
        start = frame * count * VERTEX.size
        vertices = [tuple(value / 64 for value in values[:3])
                    for values in VERTEX.iter_unpack(stream[start:start + count * VERTEX.size])]
        faces.extend(tuple(vertices[index] for index in face) for face in triangles)
    edges = {tuple(sorted((a, b))) for face in faces for a, b in zip(face, face[1:] + face[:1]) if a != b}
    constraints = []
    for a, b in sorted(edges):
        length = math.dist(a, b)
        if length >= 0.14:
            margin = max(0.045, relative_margin * length)
            constraints.append((a, b, length - margin, length + margin))
    return faces, constraints


def correct_joints(skin, faces, edges, mobility, floor, *, iterations=11, min_edge_projection=0.0):
    positions = {point: Vector(value[0]) for point, value in skin.items()}
    originals = {point: value.copy() for point, value in positions.items()}
    # Joint-only local edge constraints reduce stretch due to different
    # bone weights on either side of a crease. Interaction stays offline.
    active = [(a, b, lo, hi, mobility[a], mobility[b]) for a, b, lo, hi in edges if mobility[a] or mobility[b]]
    guides = {}
    if min_edge_projection:
        # Length constraints alone allow a compressed edge to expand in the
        # opposite direction on adjacent poses. Use the skinned rest edge as
        # a directional floor to limit folding between authored poses.
        for a, b, lo, hi, _, _ in active:
            rest_edge = Vector(b) - Vector(a)
            axis = ((skin[a][1] + skin[b][1]) @ rest_edge).normalized()
            guides[a, b] = (axis, min_edge_projection * (lo + hi) / 2)
    for iteration in range(iterations):
        for a, b, lo, hi, wa, wb in active if iteration % 2 == 0 else reversed(active):
            delta = positions[b] - positions[a]
            if guides:
                axis, limit = guides[a, b]
                projection = delta.dot(axis)
                if projection < limit:
                    change = axis * ((limit - projection) * .86 / (wa + wb))
                    positions[a] -= change * wa
                    positions[b] += change * wb
                    delta = positions[b] - positions[a]
            length = delta.length
            if length <= 1e-7 or lo <= length <= hi:
                continue
            target = lo if length < lo else hi
            adjustment = delta * ((length - target) * .86 / (length * (wa+wb)))
            positions[a] += adjustment * wa
            positions[b] -= adjustment * wb
        for point, weight in mobility.items():
            if not weight:
                continue
            relative = positions[point] - originals[point]
            # Retain the overall gesture and hide no large posing errors.
            cap = .35 + 1.15*weight
            if relative.length_squared > cap*cap:
                positions[point] = originals[point] + relative.normalized()*cap
            if floor is not None and positions[point].z < floor:
                positions[point].z = floor

    base_normals = {point: Vector((0,0,0)) for point in positions}
    new_normals = {point: Vector((0,0,0)) for point in positions}
    for a,b,c in faces:
        base = (originals[b]-originals[a]).cross(originals[c]-originals[a])
        corrected = (positions[b]-positions[a]).cross(positions[c]-positions[a])
        for point in (a,b,c):
            base_normals[point] += base
            new_normals[point] += corrected
    output = {}
    for point, pos in positions.items():
        normal = skin[point][1]
        if base_normals[point].length_squared > 1e-8 and new_normals[point].length_squared > 1e-8:
            normal = base_normals[point].rotation_difference(new_normals[point]).to_matrix() @ normal
        output[point] = tuple(pos), normal
    return output

def skin_pose(model, frame, weights, transforms, mobility, floor=None, *,
              preserve_volume=False, joint_iterations=11, refine_joints=True):
    """Bind an MD3 exporter callback to a fixed mesh and animated joint chain."""
    if type(preserve_volume) is not bool or type(refine_joints) is not bool or type(joint_iterations) is not int or not 1 <= joint_iterations <= 64:
        raise ValueError('Invalid offline skin refinement options')
    if preserve_volume:
        from rigid_motion import blend_transforms, apply
    faces, edges = surface_constraints(model, frame) if refine_joints else ((), ())
    identity = Matrix.Identity(3)
    previous = vertices = matrices = None

    def pose(point, key, attachment=None):
        nonlocal previous, vertices, matrices
        if key != previous:
            matrices = transforms(key)
            skin = {}
            rigid = ({name: (tuple(tuple(v for v in axis) for axis in matrix.to_3x3()),
                             tuple(matrix.translation))
                      for name, matrix in matrices.items()} if preserve_volume else None)
            for xyz, row in weights.items():
                if preserve_volume:
                    transform = blend_transforms(rigid, row)
                    skin[xyz] = (apply(transform, xyz), Matrix(transform[0]), identity)
                    continue
                position = Vector((0.0, 0.0, 0.0))
                normal = Matrix(((0.0, 0.0, 0.0),) * 3)
                for joint, weight in row.items():
                    matrix = matrices[joint]
                    position += (matrix @ Vector(xyz)) * weight
                    normal += matrix.to_3x3() * weight
                skin[xyz] = (tuple(position), normal, identity)
            vertices = (correct_joints(skin, faces, edges, mobility, floor, iterations=joint_iterations)
                        if refine_joints else {point:(value[0],value[1]) for point,value in skin.items()})
            previous = key
        if attachment:
            matrix = matrices[attachment]
            return tuple(matrix @ Vector(point)), matrix.to_3x3(), identity
        position, normal = vertices[point]
        return position, normal, identity

    return pose


def fit_rigid_samples(rest,samples):
    """Recover rigid shell transforms from original MD3 animation frames.

    Used only offline in Blender. Centred SVD avoids translation-dependent
    conditioning; a reflected solution is explicitly rejected/corrected.
    """
    import numpy as np
    original=np.asarray(rest,dtype=np.float64)
    if original.ndim!=2 or original.shape[1]!=3 or len(original)<3:raise ValueError("Insufficient shell points")
    center=original.mean(axis=0);local=original-center;transforms=[];errors=[]
    for sample in samples:
        target=np.asarray(sample,dtype=np.float64)
        if target.shape!=original.shape or not np.isfinite(target).all():raise ValueError("Invalid shell sample")
        target_center=target.mean(axis=0);u,_,vt=np.linalg.svd(local.T@(target-target_center))
        rotation=vt.T@u.T
        if np.linalg.det(rotation)<0:vt[-1]*=-1;rotation=vt.T@u.T
        translation=target_center-rotation@center
        errors.append(float(np.sqrt(np.mean(np.sum((original@rotation.T+translation-target)**2,axis=1)))))
        transforms.append((rotation,translation))
    return transforms,errors


def fit_articulated_pivot(parent,child,prior):
    """Find a fixed joint shared by two observed rigid source shells.

    A hinge leaves its axial position undetermined. Weak prior regularisation
    retains only those missing dimensions instead of inventing a long lever.
    The residual and observable rank must be inspected by the rigging caller.
    """
    import numpy as np
    if len(parent)!=len(child) or len(parent)<3:raise ValueError("Insufficient articulation samples")
    a=np.concatenate([p[0]-c[0] for p,c in zip(parent,child)],axis=0)
    b=np.concatenate([c[1]-p[1] for p,c in zip(parent,child)],axis=0)
    prior=np.asarray(prior,dtype=np.float64)
    correction,_,rank,_=np.linalg.lstsq(a,b-a@prior,rcond=1e-5)
    result=prior+correction
    residual=float(np.sqrt(np.mean((a@result-b)**2)))
    return tuple(map(float,result)),residual,int(rank)


def bind_lod_skin_weights(primary, lod, frame, source_weights):
    """Transfer original skin weights, not posed vertex deltas, to a stock LOD.

    Decimated vertices can sit off the primary triangle. Applying interpolated
    displacements bends rigid panels differently; interpolated source weights
    preserve the target vertex's own rest position in the same actual rig.
    """
    from collections import defaultdict
    from author_oa_integrated_taunts import lod_binding
    from prepare_hq_models import require
    require(0 <= frame < primary.header[4] and frame < lod.header[4] and
            primary.tags == lod.tags, 'LOD source frame or attachments differ')
    surfaces = {surface_sections(s)[0]: s for s in primary.surfaces}
    gathered = defaultdict(list)
    gaps = []
    roundoff = 0.0
    for target in lod.surfaces:
        name = surface_sections(target)[0]
        require(name in surfaces, 'LOD surface has no original skin source')
        raw, original, _, mapping, gap = lod_binding(surfaces[name], target, frame)
        gaps.append(gap)
        points = [tuple(x/64 for x in v[:3]) for v in VERTEX.iter_unpack(original)]
        require(all(point in source_weights for point in points), 'Original vertex has no skin weights')
        for vertex, (indices, blend) in zip(VERTEX.iter_unpack(raw), mapping, strict=True):
            require(all(math.isfinite(w) and w >= -.0001 for w in blend), 'Invalid barycentric skin weights')
            roundoff = max(roundoff, -min(blend))
            blend = [max(0., float(w)) for w in blend]
            mass = sum(blend)
            require(mass > 0, 'Empty barycentric skin weights')
            row = defaultdict(float)
            for index, weight in zip(indices, blend, strict=True):
                for bone, value in source_weights[points[index]].items():
                    row[bone] += weight * value / mass
            gathered[tuple(x/64 for x in vertex[:3])].append(row)
    weights = {point: {bone: sum(row.get(bone, 0.) for row in rows)/len(rows)
                      for bone in sorted({bone for row in rows for bone in row})
                      if any(row.get(bone, 0.) > 0 for row in rows)}
               for point, rows in gathered.items()}
    require(all(abs(sum(row.values())-1) < .0001 and all(v >= 0 for v in row.values())
                for row in weights.values()), 'Transferred skin weights are not normalized')
    return weights, {'max_stock_binding_error': max(gaps),
                     'max_barycentric_roundoff': roundoff,
                     'mode': 'original rig weights applied to original reduced rest geometry'}


def remap_frame_skin_weights(model, source_frame, target_frame, source_weights):
    """Carry original skin weights through stable MD3 vertex indices.

    Rebinding nearest surfaces on an animated pose can confuse a closed hand
    with the torso or another finger. Bind once in the qualified source pose;
    preserve that vertex identity while changing only its sampled position.
    """
    if not (0 <= source_frame < model.header[4] and 0 <= target_frame < model.header[4]):
        raise ValueError('Skin-weight frame outside original MD3')
    accumulated = defaultdict(list)
    for surface in model.surfaces:
        stride = surface[0][5] * VERTEX.size
        stream = surface_sections(surface)[3]
        old = VERTEX.iter_unpack(stream[source_frame*stride:(source_frame+1)*stride])
        new = VERTEX.iter_unpack(stream[target_frame*stride:(target_frame+1)*stride])
        for a,b in zip(old,new):
            before = tuple(value/64 for value in a[:3])
            after = tuple(value/64 for value in b[:3])
            if before not in source_weights:
                raise ValueError('Missing original vertex skin weights')
            row = source_weights[before]
            if not row or any(not math.isfinite(w) or w < 0 for w in row.values()) or abs(sum(row.values())-1) > 1e-5:
                raise ValueError('Invalid original vertex skin weights')
            accumulated[after].append(row)
    return {point: {key: sum(row.get(key,0) for row in rows)/len(rows)
                    for key in sorted({key for row in rows for key in row})}
            for point,rows in accumulated.items()}
