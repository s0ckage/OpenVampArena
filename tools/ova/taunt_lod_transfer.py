# SPDX-License-Identifier: GPL-2.0-or-later
"""Transport an approved torso clip onto its own native LOD surfaces."""
import re

from approved_articulated_motion import _closest_triangle_weights
from author_oa_taunt_model import TAG, VERTEX, compose_surface, decode_normal, encode_normal
from prepare_hq_models import HEADER, load_model, require
from prepare_local_hq import expanded_frame_bounds
from prepare_taunt_model import surface_sections
from rigid_motion import REST, add, compose, cross, dot, length, mm, mv, sub, transpose, unit


def basis(triangle):
    ab = sub(triangle[1], triangle[0])
    normal = cross(ab, sub(triangle[2], triangle[0]))
    if length(normal) < 1e-8:
        return None
    u, n = unit(ab), unit(normal)
    return transpose((u, cross(n, u), n))


def weighted(triangle, weights):
    return tuple(sum(p[k]*w for p,w in zip(triangle,weights)) for k in range(3))


def tag_pose(record):
    return transpose(tuple(record[k:k+3] for k in (4,7,10))), record[1:4]


def tag_rest_offset(source, target):
    """Map the native attachment into the primary tag's rest coordinate system."""
    if source == target:
        return None
    axes, origin = source
    # MD3 tags can contain scale or shear. Transposition inverts only a rotation.
    cofactors = (cross(axes[1], axes[2]), cross(axes[2], axes[0]), cross(axes[0], axes[1]))
    determinant = dot(axes[0], cofactors[0])
    magnitude = length(axes[0]) * length(axes[1]) * length(axes[2])
    require(abs(determinant) > 1e-8 * magnitude, 'Singular primary MD3 attachment basis')
    inv = tuple(tuple(value / determinant for value in row) for row in transpose(cofactors))
    return mm(inv, target[0]), mv(inv, sub(target[1], origin))


def transfer_lod(clip, target, stance, *, allow_tag_subset=False, fixed_source_points=(), fixed_target_points=None):
    count = clip.header[4]
    originals = {surface_sections(s)[0]: surface_sections(s) for s in clip.surfaces}
    surfaces = []
    for surface in target.surfaces:
        name, _, _, native, _ = surface_sections(surface)
        key = re.sub(rb'_[12]$', b'', name)
        require(key in originals, 'Missing matching source surface: '+repr(name))
        _, _, _, animated, faces = originals[key]
        source_count = len(animated)//(VERTEX.size*count)
        stride = surface[0][5]*VERTEX.size
        rest_data = native[stance*stride:(stance+1)*stride]
        native_vertices = list(VERTEX.iter_unpack(rest_data))
        frames = [list(VERTEX.iter_unpack(animated[i*source_count*8:(i+1)*source_count*8])) for i in range(count)]
        rest = frames[0]
        triangles = []
        for face in faces:
            tri = [rest[i][:3] for i in face]
            axes = basis(tri)
            if axes is not None:
                triangles.append((face,tri,transpose(axes)))
        if not native_vertices:
            surfaces.append(compose_surface(surface,[rest_data]*count))
            continue
        require(triangles, 'Empty source surface')
        bindings = []
        for vertex in native_vertices:
            nearest = min((( _closest_triangle_weights(vertex[:3], *tri), face, tri, axes)
                           for face,tri,axes in triangles), key=lambda item:item[0][0])
            (_, weights), face, tri, axes = nearest
            if fixed_target_points is not None:
                locked_weight = sum(weight for index, weight in zip(face, weights)
                                    if rest[index][:3] in fixed_source_points)
                if locked_weight >= .95:
                    fixed_target_points.add(vertex[:3])
            offset = sub(vertex[:3], weighted(tri, weights))
            bindings.append((face,weights,axes,offset,decode_normal(vertex[3])))
        result = [rest_data]
        for frame in frames[1:-1]:
            output = bytearray()
            rotations = {}
            for face, weights, old_axes, offset, normal in bindings:
                if face not in rotations:
                    tri = [frame[i][:3] for i in face]
                    current = basis(tri)
                    rotations[face] = (tri,mm(current,old_axes) if current else REST[0])
                tri, rot = rotations[face]
                pos = add(weighted(tri,weights),mv(rot,offset))
                output.extend(VERTEX.pack(*(round(v) for v in pos),encode_normal(mv(rot,normal))))
            result.append(bytes(output))
        result.append(rest_data)
        surfaces.append(compose_surface(surface,result))

    tag_count = target.header[5]
    require(allow_tag_subset or tag_count == clip.header[5], 'LOD tag count differs from primary')
    tag_stride = tag_count*TAG.size
    native_tags = target.tags[stance*tag_stride:(stance+1)*tag_stride]
    source_stride = clip.header[5]*TAG.size
    native = list(TAG.iter_unpack(native_tags))
    rest = {t[0].split(b'\0', 1)[0]: tag_pose(t)
            for t in TAG.iter_unpack(clip.tags[:source_stride])}
    target_names = {t[0].split(b'\0', 1)[0] for t in native}
    require(target_names <= set(rest) and (allow_tag_subset or target_names == set(rest)),
            'LOD tag names differ from primary')
    # The native rest-to-rest offset is constant over the whole clip.
    offsets = []
    for tag in native:
        name = tag[0].split(b'\0', 1)[0]
        offsets.append((name, tag[0], tag_rest_offset(rest[name], tag_pose(tag))))
    result = bytearray(native_tags)
    for i in range(1, count - 1):
        changed = {t[0].split(b'\0', 1)[0]: tag_pose(t) for t in
                   TAG.iter_unpack(clip.tags[i*source_stride:(i+1)*source_stride])}
        for name, native_name, offset in offsets:
            axes, pos = changed[name] if offset is None else compose(changed[name], offset)
            result.extend(TAG.pack(native_name, *pos, *(v for row in transpose(axes) for v in row)))
    result.extend(native_tags)
    header = list(target.header)
    header[4] = count
    header[8] = HEADER.size
    header[9] = HEADER.size+len(clip.frames)
    header[10] = header[9]+len(result)
    header[11] = header[10]+sum(map(len,surfaces))
    frames = expanded_frame_bounds(clip.frames,surfaces)
    return load_model(HEADER.pack(*header)+frames+result+b''.join(surfaces))
