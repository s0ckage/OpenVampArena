#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake authored torso poses into OpenArena MD3 companions."""

from argparse import ArgumentParser
from hashlib import sha256
import json
import math
from pathlib import Path
import struct
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from prepare_hq_models import FACE, HEADER, SURFACE, load_model, require
from prepare_taunt_model import (
    CLIPS, compile_clips, surface_sections, tag_names,
)

STOCK_PACKAGE = "5021d10cc90ff29158c1750120b8fe0f036c1f20f030a86803313367ca6e3757"
FRAME_MSEC = 50
TAUNT_WINDOW_MSEC = 2294  # OVA_TAUNT_COOLDOWN in bg_public.h
FRAME = struct.Struct("<10f16s")
TAG = struct.Struct("<64s12f")
VERTEX = struct.Struct("<3hH")
IDENTITY = (0, 0, 0, 0, 0, 0, 0, 0, 0)

def clip_interval(count):
    """Fit every authored frame in the existing server gesture window."""
    return min(FRAME_MSEC, TAUNT_WINDOW_MSEC // count)


def smooth(value):
    value = max(0.0, min(1.0, value))
    return value * value * (3.0 - 2.0 * value)


def samples(keys):
    for (first, a), (last, b) in zip(keys, keys[1:]):
        for frame in range(first, last):
            t = smooth((frame - first) / (last - first))
            yield tuple(x + (y - x) * t for x, y in zip(a, b))
    yield keys[-1][1]


def rotation(angles, weight):
    roll, pitch, yaw = (math.radians(value * weight) for value in angles)
    sr, cr = math.sin(roll), math.cos(roll)
    sp, cp = math.sin(pitch), math.cos(pitch)
    sy, cy = math.sin(yaw), math.cos(yaw)
    return (
        (cy * cp, cy * sp * sr - sy * cr, cy * sp * cr + sy * sr),
        (sy * cp, sy * sp * sr + cy * cr, sy * sp * cr - cy * sr),
        (-sp, cp * sr, cp * cr),
    )


def rotate(point, matrix):
    x, y, z = point
    return tuple(a * x + b * y + c * z for a, b, c in matrix)


def decode_normal(value):
    angle = math.tau * (value >> 8) / 256
    polar = math.tau * (value & 255) / 256
    return math.cos(angle) * math.sin(polar), math.sin(angle) * math.sin(polar), math.cos(polar)


def encode_normal(normal):
    x, y, z = normal
    angle = round(math.atan2(y, x) * 256 / math.tau) & 255
    polar = round(math.atan2(math.hypot(x, y), z) * 256 / math.tau) & 255
    return angle * 256 + polar


def compose_surface(surface, frames):
    header = list(surface[0])
    _, shaders, texcoords, _, faces = surface_sections(surface)
    triangles = b"".join(FACE.pack(*face) for face in faces)
    header[3] = len(frames)
    header[7] = SURFACE.size
    header[8] = header[7] + len(triangles)
    header[9] = header[8] + len(shaders)
    header[10] = header[9] + len(texcoords)
    header[11] = header[10] + sum(map(len, frames))
    return SURFACE.pack(*header) + triangles + shaders + texcoords + b"".join(frames)


def author_clip(stock, name, stand_frame, keys, pose):
    surfaces = []
    for surface in stock.surfaces:
        count = surface[0][5]
        stride = count * VERTEX.size
        offset = surface[0][10] + stand_frame * stride
        raw = surface[1][offset:offset + stride]
        vertices = [(tuple(v / 64 for v in (x, y, z)), decode_normal(normal))
                    for x, y, z, normal in VERTEX.iter_unpack(raw)]
        surfaces.append((raw, vertices))
    tag_count = stock.header[5]
    first_tag = stand_frame * tag_count * TAG.size
    tag_data = stock.tags[first_tag:first_tag + tag_count * TAG.size]
    tags = tuple(TAG.iter_unpack(tag_data))
    frame_bytes, tag_bytes = [], []
    vertices_by_surface = [[] for _ in surfaces]
    for angles in samples(keys):
        all_points = []
        for (raw, vertices), output in zip(surfaces, vertices_by_surface):
            if not any(angles):
                output.append(raw)
                all_points.extend(tuple(v / 64 for v in (x, y, z))
                                  for x, y, z, _ in VERTEX.iter_unpack(raw))
                continue
            geometry = bytearray()
            for point, normal in vertices:
                pos, arm, body = pose(point, angles)
                encoded = tuple(round(value * 64) for value in pos)
                all_points.append(tuple(value / 64 for value in encoded))
                geometry.extend(VERTEX.pack(*encoded, encode_normal(rotate(rotate(normal, arm), body))))
            output.append(bytes(geometry))
        low = [min(values) for values in zip(*all_points)]
        high = [max(values) for values in zip(*all_points)]
        frame_bytes.append(FRAME.pack(*low, *high, 0, 0, 0,
                                     max(math.hypot(*p) for p in all_points), name.encode()))
        if not any(angles):
            tag_bytes.append(tag_data)
            continue
        for label, *values in tags:
            pos, arm, body = pose(values[:3], angles, label.split(b"\0", 1)[0])
            axes = [rotate(rotate(values[i:i + 3], arm), body) for i in (3, 6, 9)]
            tag_bytes.append(TAG.pack(label, *pos, *(value for axis in axes for value in axis)))
    frame_data, tag_data = b"".join(frame_bytes), b"".join(tag_bytes)
    data = b"".join(compose_surface(surf, frames) for surf, frames in zip(stock.surfaces, vertices_by_surface))
    header = list(stock.header)
    header[4] = len(frame_bytes)
    header[8] = HEADER.size
    header[9] = header[8] + len(frame_data)
    header[10] = header[9] + len(tag_data)
    header[11] = header[10] + len(data)
    return load_model(HEADER.pack(*header) + frame_data + tag_data + data)


def export_model(model, stand_frame, frames, tags, lods, keys, pose, *, notices=(), stock_package=STOCK_PACKAGE,
                 pose_factories=None, argv=None, offensive_reference=None):
    parser = ArgumentParser(description=f"Export the authored OpenArena {model} torso gestures")
    parser.add_argument("stock", type=Path, help="Pinned OpenArena stock PK3")
    parser.add_argument("output", type=Path, help="New standalone OA companion PK3")
    if offensive_reference:
        parser.add_argument("--previous-companion", type=Path,
                            help="Preserve released non-offensive banks and their frame intervals")
    args = parser.parse_args(argv)
    digest = sha256()
    with args.stock.open("rb") as package:
        for chunk in iter(lambda: package.read(1024 * 1024), b""):
            digest.update(chunk)
    stock_hash = digest.hexdigest()
    require(stock_hash == stock_package, "Unsupported OpenArena source package")
    base = f"models/players/{model}/"
    entries = {}
    report = {"stock_sha256": stock_hash, "model": model, "lods": {}}
    frame_counts = (frames,) * len(lods) if isinstance(frames, int) else frames
    tag_orders = tags if isinstance(tags, dict) else dict.fromkeys(lods, tags)
    with ZipFile(args.stock) as source:
        for suffix, frame_count in zip(lods, frame_counts, strict=True):
            raw = source.read(f"{base}upper{suffix}.md3")
            stock = load_model(raw)
            require(stock.header[4] == frame_count, f"Unexpected {model} torso frame count")
            require(tag_names(stock) == tag_orders[suffix], f"Unexpected {model} attachments")
            poses = {name: factory(stock) for name, factory in (pose_factories or {}).items()}
            clips = []
            intervals = {}
            if offensive_reference and args.previous_companion:
                from md3_clips import extract_clip
                with ZipFile(args.previous_companion) as previous:
                    bank = load_model(previous.read(f"{base}upper_taunt{suffix}.md3"))
                    config = previous.read(f"{base}upper_taunt.cfg").decode("ascii")
                for line in config.splitlines():
                    fields = line.split()
                    if len(fields) == 4 and fields[0] in CLIPS:
                        intervals[fields[0]] = tuple(map(int, fields[1:]))
                require(set(intervals) == set(CLIPS), "Incomplete released companion config")
            for name in CLIPS:
                if name == "offensive" and offensive_reference:
                    reference, reference_msec = offensive_reference(suffix)
                    clips.append(reference)
                elif name in intervals:
                    first, count, _ = intervals[name]
                    clips.append(extract_clip(bank, first, count))
                else:
                    clips.append(author_clip(stock, name, stand_frame, keys[name], poses.get(name, pose)))
            # The runtime resolves attachments from the primary LOD. Preserve
            # the original tag set on each lower LOD.
            compiled, ranges = compile_clips(stock, clips, require_head_tag=not suffix)
            report["lods"][suffix or "primary"] = {
                "stock_sha256": sha256(raw).hexdigest(),
                "compiled_sha256": sha256(compiled).hexdigest(),
                "clips": ranges,
            }
            entries[f"{base}upper_taunt{suffix}.md3"] = compiled
        clips = report["lods"]["primary"]["clips"]
        # Preserve the authored poses and leave the last frame time to render.
        # Most clips keep the default cadence.
        provenance = f"// OpenArena {model} stock archive SHA-256 {stock_hash}\n"
        lines = [provenance + "OVA_TAUNT_2\n"]
        for name, clip in clips.items():
            interval = clip_interval(clip["count"])
            if name in intervals:
                interval = intervals[name][2]
            if offensive_reference and name == "offensive":
                interval = reference_msec
            lines.append(f"{name} {clip['first']} {clip['count']} {interval}\n")
        entries[f"{base}upper_taunt.cfg"] = "".join(lines)
        for notice in notices:
            entries[f"{base}{notice}"] = source.read(f"{base}{notice}")
    entries[f"ova/taunts/{model}-source.json"] = json.dumps(report, indent=2) + "\n"
    with ZipFile(args.output, "x", compression=ZIP_DEFLATED) as package:
        for path, data in sorted(entries.items()):
            entry = ZipInfo(path)
            entry.compress_type = ZIP_DEFLATED
            package.writestr(entry, data)
    print(json.dumps(report, indent=2))
