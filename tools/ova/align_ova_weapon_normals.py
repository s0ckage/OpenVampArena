# SPDX-License-Identifier: GPL-2.0-or-later
"""Repair triangle shading in owner-authored static OVA weapons, offline."""
from collections import defaultdict
from pathlib import Path
import math

from prepare_local_hq import VERTEX, UV, cross, difference, unit, dot, repack_surface
from prepare_hq_models import HEADER, load_model, require, split_surface


def encode(vector):
    x, y, z = vector
    angle = round(math.atan2(y, x) * 256 / math.tau) & 255
    polar = round(math.atan2(math.hypot(x, y), z) * 256 / math.tau) & 255
    return angle * 256 + polar


def continuous_normals(raw):
    model = load_model(raw)
    require(model.header[4] == 1, "only static meshes are supported")
    edges = defaultdict(list)
    vectors = {}
    groups = {}
    corners = {}

    def root(i):
        while groups[i] != i:
            groups[i] = groups[groups[i]]
            i = groups[i]
        return i

    for part, (header, data, faces) in enumerate(model.surfaces):
        *_, count, _, _, shader, _, xyz, size = header
        material = data[shader:shader + 64].split(b'\0')[0]
        require(material.startswith(b'models/ova/weapons/'), "unexpected weapon material")
        points = [VERTEX.unpack_from(data, xyz + i*8)[:3] for i in range(count)]
        for number, (a, b, c) in enumerate(faces):
            # MD3 uses clockwise winding. The area weights each triangle.
            vector = cross(difference(points[c], points[a]), difference(points[b], points[a]))
            if not any(vector):
                continue
            face = (part, number)
            corners[face] = (points[a], points[b], points[c])
            vectors[face] = vector
            groups[face] = face
            for i, j in ((a, b), (b, c), (c, a)):
                p, q = sorted((points[i], points[j]))
                edges[material, p, q].append(face)

    # The same edge can span separate UV islands and even MD3 partitions.
    # Never join unrelated layers, a hard bevel or different materials.
    normals = {face: unit(v) for face, v in vectors.items()}
    for pair in edges.values():
        if len(pair) != 2:
            continue
        a, b = pair
        if dot(normals[a], normals[b]) >= .997:
            groups[root(b)] = root(a)
    patches = defaultdict(list)
    for face in groups:
        patches[root(face)].append(face)
    fixed = {}
    for patch in patches.values():
        if len(patch) < 2:
            continue
        direction = unit(tuple(map(sum, zip(*(vectors[i] for i in patch)))))
        if any(dot(direction, normals[i]) < .99 for i in patch):
            continue  # a curve made up of many small segments
        for face in patch:
            fixed[face] = encode(direction)

    # Several barrels have a shallow lip along the *internal diagonal* of
    # every modelling triangle. The strip is only one MD3 unit high but
    # tilts by 20 degrees. Follow broad faces into narrow strips, checking
    # every corner against the original plane so the join cannot drift.
    adjacent = defaultdict(list)
    for pair in edges.values():
        if len(pair) == 2:
            a, b = pair
            adjacent[a].append(b)
            adjacent[b].append(a)

    def altitude(face):
        a, b, c = corners[face]
        return math.hypot(*vectors[face]) / max(math.dist(a,b), math.dist(b,c), math.dist(c,a))

    width = {i: altitude(i) for i in vectors}
    assigned = set()
    for seed in sorted(vectors, key=width.get, reverse=True):
        if width[seed] < 10:
            break
        if seed in assigned:
            continue
        axis = normals[seed]
        origin = corners[seed][0]
        todo = list(adjacent[seed])
        while todo:
            face = todo.pop()
            if face == seed or face in assigned:
                continue
            # A broad half of a panel can be entirely surrounded by the
            # narrow edge strips. It needs the same normal as its other
            # half, even when all three vertices are split by UV seams.
            broad = width[face] > 6
            if dot(axis, normals[face]) < (.9995 if broad else .75):
                continue
            if any(abs(dot(axis, difference(pt, origin))) > 1.45 for pt in corners[face]):
                continue
            assigned.add(face)
            fixed[face] = fixed[seed] = encode(axis)
            todo.extend(adjacent[face])

    # A thin chamfer between two panels is often less than a pixel wide.
    # Fit its two rims to the adjoining faces, instead of lighting the whole
    # strip with a third, unrelated highlight. Cross just the short diagonal
    # to find the other half and stay on edges of this material.
    rims = {}
    for face in vectors:
        if width[face] > 10 or face in assigned:
            continue
        for pt in corners[face]:
            near = set(adjacent[face])
            for bridge in adjacent[face]:
                if width[bridge] <= 10 and pt in corners[bridge]:
                    near.update(adjacent[bridge])
            options = [(dot(normals[face], normals[i]), width[i], i) for i in near
                       if width[i] > 10 and pt in corners[i] and i in fixed]
            if options:
                cosine, _, panel = max(options)
                if cosine >= .58:
                    rims[face, pt] = fixed[panel]

    # Split corner records where a vertex also belongs to a bevel. Keep
    # triangle order, positions, material references, UVs and all tags.
    output = []
    vertices, coords, indices, table = [], [], [], {}

    def slot(h, data, faces):
        return h[:5], data[h[8]:h[8]+h[4]*68]

    for part, (h, data, faces) in enumerate(model.surfaces):
        for number, corners in enumerate(faces):
            tri = []
            for i in corners:
                point = VERTEX.unpack_from(data, h[10]+8*i)
                uv = UV.unpack_from(data, h[9]+8*i)
                face = (part, number)
                point = (*point[:3], rims.get((face, point[:3]), fixed.get(face, point[3])))
                key = point, uv
                if key not in table:
                    table[key] = len(vertices)
                    vertices.append(point)
                    coords.append(uv)
                tri.append(table[key])
            indices.append(tuple(tri))
        if part+1 == len(model.surfaces) or slot(h, data, faces) != slot(*model.surfaces[part+1]):
            output.extend(split_surface(*repack_surface(h, data, vertices, coords, indices)))
            vertices, coords, indices, table = [], [], [], {}
    require(len(output) <= 32, "MD3 surface limit")
    header = list(model.header)
    header[6] = len(output)
    header[-1] = header[-2] + sum(map(len, output))
    return HEADER.pack(*header) + raw[HEADER.size:header[-2]] + b''.join(output)


def seat_plasma_insert(raw):
    """Keep the inner light bar below the central cover in all four detail meshes."""
    out = bytearray(raw)
    mesh = load_model(raw)
    offset = mesh.header[-2]
    for h, data, faces in mesh.surfaces:
        if data[h[8]:h[8]+64].split(b'\0')[0] == b'models/ova/weapons/plasma_cyan_emitter':
            for i in range(h[5]):
                address = offset + h[10] + 8*i
                x, y, z, n = VERTEX.unpack_from(out, address)
                # MD3 coordinates in 1/64 units. The casing falls to 347
                # here, while the original tip reaches 349.
                if 400 <= x <= 575 and abs(y) <= 25 and z > 343:
                    VERTEX.pack_into(out, address, x, y, 343, n)
        offset += h[-1]
    return bytes(out)


if __name__ == '__main__':
    from refine_ova_panels import beveled_variant
    folder = Path(__file__).resolve().parents[2] / 'gamecode/assets/models/ova/weapons'
    for path in sorted(folder.glob('*.md3')):
        old = path.read_bytes()
        if path.stem.endswith('_hq'):
            fixed = beveled_variant(path.with_name(path.stem[:-3]+'.md3').read_bytes())
        else:
            fixed = continuous_normals(seat_plasma_insert(old) if path.name.startswith('plasma') else old)
        if old != fixed:
            path.write_bytes(fixed)
            print(path.name)
