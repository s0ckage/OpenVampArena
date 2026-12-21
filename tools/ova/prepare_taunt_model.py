#!/usr/bin/env python3
"""Compile authored torso clips using the stock MD3 topology."""

from argparse import ArgumentParser
from hashlib import sha256
import json
import math
import os
from pathlib import Path
import struct
import tempfile

from prepare_hq_models import (
    FRAME_BYTES,
    MAX_MODEL_BYTES,
    MAX_SURFACE_TRIANGLES,
    MAX_SURFACE_VERTS,
    HEADER,
    POINT_BYTES,
    SURFACE,
    TAG_BYTES,
    UV_BYTES,
    load_model,
    require,
)

THREE_CLIPS = ("offensive", "defensive", "dance")
CLIPS = (*THREE_CLIPS, "mockery")
MAX_FRAMES = 1024


def tag_names(model):
    count = model.header[5]
    if not count:
        return ()
    names = tuple(model.tags[i:i + 64].split(b"\0", 1)[0]
                  for i in range(0, count * TAG_BYTES, TAG_BYTES))
    require(all(names) and len(set(names)) == count, "MD3 attachment names must be unique")
    for start in range(0, len(model.tags), count * TAG_BYTES):
        for slot, expected in enumerate(names):
            offset = start + slot * TAG_BYTES
            actual = model.tags[offset:offset + 64].split(b"\0", 1)[0]
            require(actual == expected, "MD3 tag order changes between frames")
    return names


def validate_clip_frames(clip, name):
    for offset in range(0, len(clip.frames), FRAME_BYTES):
        numbers = struct.unpack_from("<10f", clip.frames, offset)
        require(all(map(math.isfinite, numbers)) and numbers[-1] >= 0
                and all(low <= high for low, high in zip(numbers[:3], numbers[3:6])),
                f"{name}: invalid frame bounds or radius")
    for offset in range(0, len(clip.tags), TAG_BYTES):
        values = struct.unpack_from("<12f", clip.tags, offset + 64)
        require(all(map(math.isfinite, values)), f"{name}: invalid attachment transform")


def clip_signature(clip, streams, name):
    """Verify that at least one vertex position changes between frames."""
    digest = sha256()
    animated = False
    for surface, stream in zip(clip.surfaces, streams):
        stride = POINT_BYTES * surface[0][5]
        if not stride:
            continue
        first = stream[:stride]
        for start in range(0, len(stream), stride):
            frame = stream[start:start + stride]
            positions = b"".join(frame[i:i + 6] for i in range(0, stride, POINT_BYTES))
            digest.update(positions)
            animated |= any(frame[i:i + 6] != first[i:i + 6] for i in range(0, stride, POINT_BYTES))
    require(animated, f"{name}: no animated geometry")
    return digest.hexdigest()


def surface_sections(surface):
    header, data, faces = surface
    shader_count, vertex_count = header[4:6]
    shader_offset, uv_offset, point_offset = header[8:11]
    return (
        header[1].split(b"\0", 1)[0],
        data[shader_offset:shader_offset + 68 * shader_count],
        data[uv_offset:uv_offset + UV_BYTES * vertex_count],
        data[point_offset:point_offset + POINT_BYTES * vertex_count * header[3]],
        faces,
    )


def compile_clips(stock, clips, *, include_stock=False, require_head_tag=True, required_tags=None,
                  gauntlet_clips=None, retired_aliases=None):
    require(retired_aliases is None or retired_aliases == {'defensive':'offensive','mockery':'offensive'},
            'Unsupported retired-action alias mapping')
    bank_count = len(clips)
    require(bank_count in (len(THREE_CLIPS), len(CLIPS)), "Expected three or four authored clips")
    require(not include_stock or bank_count == len(CLIPS), "Three-clip companions use the compact format")
    require(retired_aliases is None or (bank_count == len(CLIPS) and not include_stock),
            'Retired aliases require the existing four-slot compact layout')
    names = CLIPS[:bank_count]
    if gauntlet_clips is not None:
        require(not include_stock, "Gauntlet poses require compact companions")
        require([clip.header[4] for clip in gauntlet_clips] == [clip.header[4] for clip in clips],
                "Gauntlet poses must use the same clip ranges")
        names = (*names, *(f"{name}_gauntlet" for name in names))
        clips = (*clips, *gauntlet_clips)
    stock_tags = tag_names(stock)
    if required_tags is None:
        required_tags = (b"tag_head", b"tag_weapon") if require_head_tag else (b"tag_weapon",)
    for tag in required_tags:
        require(tag in stock_tags, f"Missing attachment {tag.decode('ascii')}")
    require(any(surface[0][5] > 0 and surface[2] for surface in stock.surfaces),
            "The stock part has no renderable geometry")
    first = stock.header[4] if include_stock else 0
    total = first + sum(clip.header[4] for clip in clips)
    require(total <= MAX_FRAMES, "MD3 frame limit exceeded")
    for name, clip in zip(names, clips):
        require(clip.header[4] >= 2, f"{name}: expected multiple authored frames")
        require(len(clip.surfaces) == len(stock.surfaces), f"{name}: different surface count")
        require(tag_names(clip) == stock_tags, f"{name}: different attachment tags")
        validate_clip_frames(clip, name)

    surfaces = []
    motion = [[] for _ in clips]
    for index, stock_surface in enumerate(stock.surfaces):
        header = list(stock_surface[0])
        name, shaders, texcoords, points, faces = surface_sections(stock_surface)
        require(header[5] <= MAX_SURFACE_VERTS and header[6] <= MAX_SURFACE_TRIANGLES,
                f"Surface {index} exceeds the OVA renderer budget")
        for clip_index, clip in enumerate(clips):
            other_name, other_shaders, other_uv, other_points, other_faces = surface_sections(clip.surfaces[index])
            require((other_name, other_shaders, other_uv, other_faces) == (name, shaders, texcoords, faces),
                    f"{names[clip_index]}: surface {index} topology or material differs")
            motion[clip_index].append(other_points)
        triangle_bytes = b"".join(struct.pack("<3i", *face) for face in faces)
        data = triangle_bytes + shaders + texcoords
        if include_stock:
            data += points
        data += b"".join(m[-1] for m in motion)
        header[3] = total
        header[7] = SURFACE.size
        header[8] = header[7] + len(triangle_bytes)
        header[9] = header[8] + len(shaders)
        header[10] = header[9] + len(texcoords)
        header[11] = SURFACE.size + len(data)
        surfaces.append(SURFACE.pack(*header) + data)

    signatures = [clip_signature(clip, streams, name) for name, clip, streams in zip(names, clips, motion)]
    for start in range(0, len(signatures), bank_count):
        active = [i for i,name in enumerate(CLIPS[:bank_count]) if not retired_aliases or name not in retired_aliases]
        require(len({signatures[start+i] for i in active}) == len(active),
                "Authored clips contain duplicate frame sequences")
        for alias,target in (retired_aliases or {}).items():
            current = clips[start+CLIPS.index(alias)]
            reference = clips[start+CLIPS.index(target)]
            require(current.frames == reference.frames and current.tags == reference.tags and
                    [s[1] for s in current.surfaces] == [s[1] for s in reference.surfaces],
                    "Retired alias differs from its bank-local Offensive source")

    frames = (stock.frames if include_stock else b"") + b"".join(clip.frames for clip in clips)
    tags = (stock.tags if include_stock else b"") + b"".join(clip.tags for clip in clips)
    header = list(stock.header)
    header[4] = total
    header[8] = HEADER.size
    header[9] = header[8] + len(frames)
    header[10] = header[9] + len(tags)
    header[11] = header[10] + sum(map(len, surfaces))
    data = HEADER.pack(*header) + frames + tags + b"".join(surfaces)
    output = load_model(data)
    if include_stock:
        require(output.frames.startswith(stock.frames) and output.tags.startswith(stock.tags),
                "Stock frame or attachment data changed")
        for before, after in zip(stock.surfaces, output.surfaces):
            require(surface_sections(after)[3].startswith(surface_sections(before)[3]),
                    "Stock vertex data changed")
    start = first
    ranges = {}
    for name, clip, signature in zip(names, clips, signatures):
        ranges[name] = {"first": start, "count": clip.header[4], "geometry_sha256": signature}
        start += clip.header[4]
    return data, ranges


def append_clips(stock, clips):
    """Retain the original export format for tooling that requests it."""
    return compile_clips(stock, clips, include_stock=True)


def read_model(path):
    with path.open("rb") as model:
        return load_model(model.read(MAX_MODEL_BYTES + 1))


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("stock", type=Path, help="Stock upper MD3 at the intended LOD")
    parser.add_argument("output", type=Path, help="New offline MD3 path")
    for clip in CLIPS:
        parser.add_argument(f"--{clip}", type=Path, required=clip in THREE_CLIPS)
    parser.add_argument("--compact", action="store_true", help="Omit unused stock frames")
    parser.add_argument("--frame-msec", type=int, nargs="+", metavar="MSEC",
                        help="Generate the matching runtime manifest. One interval per clip in the listed order.")
    parser.add_argument("--manifest", type=Path, help="New runtime manifest path for the primary LOD")
    args = parser.parse_args()
    if bool(args.manifest) != bool(args.frame_msec):
        parser.error("--manifest and --frame-msec must be used together")
    if args.manifest and (args.manifest == args.output or args.manifest.exists()):
        parser.error("The manifest must use a new path")
    names = CLIPS if args.mockery else THREE_CLIPS
    if not args.mockery and not args.compact:
        parser.error("Three-clip companions require --compact")
    if args.frame_msec and len(args.frame_msec) != len(names):
        parser.error("Supply one frame interval per authored clip")
    stock = read_model(args.stock)
    clips = [read_model(getattr(args, name)) for name in names]
    data, ranges = compile_clips(stock, clips, include_stock=not args.compact)
    if args.manifest:
        for name, msec in zip(names, args.frame_msec):
            max_duration = 4900 if name == "offensive" else 3000
            if not 8 <= msec <= 200 or msec * ranges[name]["count"] > max_duration:
                parser.error(f"{name}: frame interval or duration exceeds the runtime limit")
    with tempfile.NamedTemporaryFile(dir=args.output.parent, prefix=".ova-taunt-", delete=False) as output:
        pending = Path(output.name)
    try:
        pending.write_bytes(data)
        os.link(pending, args.output)
    finally:
        pending.unlink()
    if args.manifest:
        for name, msec in zip(names, args.frame_msec):
            ranges[name]["frame_msec"] = msec
        version = (2 if args.compact else 1) if args.mockery else 4
        manifest = f"OVA_TAUNT_{version}\n" + "".join(
            f"{name} {info['first']} {info['count']} {info['frame_msec']}\n"
            for name, info in ranges.items()
        )
        with args.manifest.open("x", encoding="ascii", newline="\n") as output:
            output.write(manifest)
    print(json.dumps({"frames": HEADER.unpack_from(data)[4], "clips": ranges,
                      "sha256": sha256(data).hexdigest()}, indent=2))


if __name__ == "__main__":
    main()
