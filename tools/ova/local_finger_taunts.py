# SPDX-License-Identifier: GPL-2.0-or-later
"""Add a single extended digit to the fused stock fists during Taunt 2."""
import math
from struct import Struct

from author_oa_taunt_model import VERTEX, encode_normal
from prepare_hq_models import HEADER, SURFACE, load_model
from prepare_local_hq import expanded_frame_bounds
from prepare_taunt_model import surface_sections
from rigid_motion import add, length, scale, sub


PALMS = {"anarki": ((10.5, -4.7, 6.15), 3.3), "slash": ((13.6, -4.9, 2.3), 3.6)}
FACE = Struct("<3i")
SIDES = 6


def raised_amount(phase):
    t = max(0., min(1., phase / .26, (1. - phase) / .28))
    return t * t * (3. - 2. * t)


def extend_finger(raw, stock, stance, first, count, model):
    compiled = load_model(raw)
    center, reach = PALMS[model]
    indexes = [i for i, item in enumerate(stock.surfaces)
               if item[0][1].split(b"\0")[0].startswith(b"u_torso")]
    if len(indexes) != 1:
        raise ValueError(f"{model}: expected one skinned torso surface")
    index = indexes[0]
    base = compiled.surfaces[index]
    _, shaders, uvs, points, faces = surface_sections(base)
    vertices = base[0][5]
    stride = vertices * VERTEX.size
    stock_points = surface_sections(stock.surfaces[index])[3]
    rest = list(VERTEX.iter_unpack(stock_points[stance * stride:(stance + 1) * stride]))
    anchors = []
    for i in sorted(range(vertices), key=lambda j: length(sub(scale(rest[j][:3], 1 / 64), center))):
        if rest[i][:3] not in [rest[j][:3] for j in anchors]:
            anchors.append(i)
        if len(anchors) == 4:
            break
    texel = uvs[anchors[0] * 8:(anchors[0] + 1) * 8]
    rings = ((-.45, .53), (.75, .62), (reach * .69, .49), (reach, .30))
    directions = [(math.cos(i * math.tau / SIDES), math.sin(i * math.tau / SIDES), 0.)
                  for i in range(SIDES)]
    added = 1 + len(rings) * SIDES
    new_faces = list(faces)
    for ring in range(len(rings) - 1):
        for i in range(SIDES):
            a = vertices + ring * SIDES + i
            b = vertices + ring * SIDES + (i + 1) % SIDES
            new_faces.extend(((a, b, b + SIDES), (a, b + SIDES, a + SIDES)))
    for i in range(SIDES):
        a = vertices + (len(rings) - 1) * SIDES + i
        b = vertices + (len(rings) - 1) * SIDES + (i + 1) % SIDES
        new_faces.append((a, b, vertices + added - 1))

    mapped = bytearray()
    for frame in range(compiled.header[4]):
        block = points[frame * stride:(frame + 1) * stride]
        mapped.extend(block)
        palm = [VERTEX.unpack_from(block, i * VERTEX.size)[:3] for i in anchors]
        origin = tuple(sum(col) / (64 * len(anchors)) for col in zip(*palm))
        amount = raised_amount((frame - first) / (count - 1))
        # Fused fingers remain in a fist. The digit collapses inside that fist
        # during all other clips, keeping its silhouette and topology intact.
        for height, radius in rings:
            for direction in directions:
                offset = add(scale(direction, radius), (.17 * height, 0., height))
                xyz = add(origin, scale(offset, amount))
                mapped.extend(VERTEX.pack(*(round(v * 64) for v in xyz), encode_normal(direction)))
        tip = add(origin, scale((.17 * reach, 0., reach + .25), amount))
        mapped.extend(VERTEX.pack(*(round(v * 64) for v in tip), encode_normal((0., 0., 1.))))

    triangles = b"".join(FACE.pack(*face) for face in new_faces)
    uv = uvs + texel * added
    header = list(base[0])
    header[5:7] = [vertices + added, len(new_faces)]
    header[7:12] = [SURFACE.size, SURFACE.size + len(triangles),
                    SURFACE.size + len(triangles) + len(shaders),
                    SURFACE.size + len(triangles) + len(shaders) + len(uv),
                    SURFACE.size + len(triangles) + len(shaders) + len(uv) + len(mapped)]
    payloads = [item[1] for item in compiled.surfaces]
    payloads[index] = SURFACE.pack(*header) + triangles + shaders + uv + mapped
    frames = expanded_frame_bounds(compiled.frames, payloads)
    body = frames + compiled.tags + b"".join(payloads)
    outer = list(compiled.header)
    outer[11] = HEADER.size + len(body)
    result = HEADER.pack(*outer) + body
    load_model(result)
    return result
