# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline clip preservation using the existing validated MD3 format.

Separate from cache recipe dependencies: assembling free OA companions must
not invalidate unchanged private QL geometry.
"""
from prepare_hq_models import (HEADER, SURFACE, FRAME_BYTES, POINT_BYTES,
                               TAG_BYTES, load_model, require)
from prepare_taunt_model import surface_sections


def extract_clip(model, first, count):
    """Retain approved MD3 frame/normal/tag bytes when replacing another clip.

    The topology, materials and UVs stay byte-preserved. Rebuild only frame
    counts and offsets; no resampling, normal conversion or pose generation.
    """
    require(type(first) is int and type(count) is int and first >= 0 and
            count > 0 and first + count <= model.header[4],
            "Invalid MD3 clip interval")
    surfaces = []
    for original_header, data, _ in model.surfaces:
        header = list(original_header)
        stride = header[5] * POINT_BYTES
        start = header[10] + first * stride
        points = data[start:start + count * stride]
        prefix = data[SURFACE.size:header[10]]
        header[3] = count
        header[11] = header[10] + len(points)
        surfaces.append(SURFACE.pack(*header) + prefix + points)
    frames = model.frames[first * FRAME_BYTES:(first + count) * FRAME_BYTES]
    stride = model.header[5] * TAG_BYTES
    tags = model.tags[first * stride:(first + count) * stride]
    header = list(model.header)
    header[4] = count
    header[8] = HEADER.size
    header[9] = header[8] + len(frames)
    header[10] = header[9] + len(tags)
    header[11] = header[10] + sum(map(len, surfaces))
    return load_model(HEADER.pack(*header) + frames + tags + b''.join(surfaces))


def replace_geometry(raw, first, clip):
    """Replace pose geometry within an existing bank and preserve its bindings."""
    model = load_model(raw)
    count = clip.header[4]
    previous = extract_clip(model, first, count)
    require(previous.tags == clip.tags and len(model.surfaces) == len(clip.surfaces),
            "Replacement clip attachments differ")
    updated = bytearray(raw)
    begin = model.header[8] + first * FRAME_BYTES
    updated[begin:begin + count * FRAME_BYTES] = clip.frames
    surface_offset = model.header[10]
    for source, replacement in zip(model.surfaces, clip.surfaces, strict=True):
        before, after = map(surface_sections, (source, replacement))
        require(before[:3] == after[:3] and before[4] == after[4] and source[0][5] == replacement[0][5],
                "Replacement clip topology differs")
        stride = source[0][5] * POINT_BYTES
        begin = surface_offset + source[0][10] + first * stride
        updated[begin:begin + count * stride] = after[3]
        surface_offset += len(source[1])
    load_model(updated)
    return bytes(updated)
