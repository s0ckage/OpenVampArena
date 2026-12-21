#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pack lossless integrated-body taunt poses for one stock model LOD."""

from argparse import ArgumentParser
from array import array
from hashlib import sha256
import json
import math
import os
from pathlib import Path
import struct
import sys
import tempfile
import zlib

from prepare_hq_models import FRAME_BYTES, POINT_BYTES, TAG_BYTES, load_model, require
from prepare_taunt_model import CLIPS, surface_sections, validate_clip_frames

HEADER = struct.Struct("<4s9I6f")
ENTRY = struct.Struct("<4I")
TAG_FLOATS = 12 * 4
MAX_ARCHIVE = 64 * 1024 * 1024
MAX_VERTICES = 4096
MAX_STOCK_FRAMES = 1024
MAX_CLIP_FRAMES = 64
MAX_GESTURE_MSEC = 2294


def stock_fingerprint(data):
    result = 2166136261
    for value in data:
        result = ((result ^ value) * 16777619) & 0xffffffff
    return result


def little_words(data):
    words = array("H")
    words.frombytes(data)
    if sys.byteorder != "little":
        words.byteswap()
    return words


def check_stock(stock):
    require(stock.header[5] == 1 and 0 < stock.header[4] <= MAX_STOCK_FRAMES,
            "Expected one integrated-body stock attachment")
    require(stock.tags[:64].split(b"\0", 1)[0] == b"tag_torso",
            "Stock tag_torso is missing")
    require(0 < sum(surface[0][5] for surface in stock.surfaces) <= MAX_VERTICES,
            "Stock vertex count exceeds integrated-body budget")


def pack_pose(stock, stock_frame, pose, samples):
    require(pose.header[4] == samples and pose.header[5:7] == stock.header[5:7],
            "Pose dimensions differ from stock")
    validate_clip_frames(pose, "pose")
    tag = stock.tags[stock_frame * TAG_BYTES:(stock_frame + 1) * TAG_BYTES]
    require(pose.tags.startswith(tag) and pose.tags.endswith(tag), "Pose endpoints do not match stock tag")
    data = bytearray()
    for start in range(TAG_BYTES, (samples - 1) * TAG_BYTES, TAG_BYTES):
        require(pose.tags[start:start + 64] == tag[:64], "Pose attachment name differs from stock")
        data.extend(pose.tags[start + 64:start + TAG_BYTES])
    stride_samples = samples - 2
    for stock_surface, surface in zip(stock.surfaces, pose.surfaces, strict=True):
        original, authored = map(surface_sections, (stock_surface, surface))
        require(original[:3] == authored[:3] and original[4] == authored[4],
                "Pose topology, materials or UVs differ from stock")
        vertices = surface[0][5]
        stride = vertices * POINT_BYTES
        base = original[3][stock_frame * stride:(stock_frame + 1) * stride]
        require(len(base) == stride and authored[3].startswith(base) and authored[3].endswith(base),
                "Pose endpoints do not match stock geometry")
        words = little_words(authored[3][stride:-stride])
        stock_words = little_words(base)
        # MD3 coordinates wrap modulo 2^16. Preserve packed normals with XOR.
        for sample in range(stride_samples):
            begin = sample * len(stock_words)
            for vertex in range(0, len(stock_words), 4):
                for axis in range(3):
                    index = begin + vertex + axis
                    words[index] = (words[index] - stock_words[vertex + axis]) & 0xffff
                words[begin + vertex + 3] ^= stock_words[vertex + 3]
        if sys.byteorder != "little":
            words.byteswap()
        raw = words.tobytes()
        # Adjacent gesture phases compress together per vertex and byte lane.
        surface_bytes = bytearray(len(raw))
        lane_size = vertices * stride_samples
        for byte_lane in range(POINT_BYTES):
            lane_end = (byte_lane + 1) * lane_size
            for sample in range(stride_samples):
                start = sample * stride + byte_lane
                surface_bytes[byte_lane * lane_size + sample:lane_end:stride_samples] = raw[start:start + stride:POINT_BYTES]
        data.extend(surface_bytes)
    return data


def prepare(stock_data, atlas, suffix, stream, refine=None):
    stock = load_model(stock_data)
    check_stock(stock)
    receipt = json.loads((atlas / "verification.json").read_text(encoding="utf-8"))
    require(receipt.get("leg_motion") == "stock", "Re-export integrated taunts with independent stock legs")
    poses = sorted(receipt["poses"].values(), key=lambda pose: pose["stock_frame"])
    frames = [pose["stock_frame"] for pose in poses]
    require(frames and len(set(frames)) == len(frames) and 0 <= frames[0] <= frames[-1] < stock.header[4],
            "Invalid atlas stock frame index")
    require(set(frames) == {frame for sequence in receipt["stock_animation_frames"].values() for frame in sequence},
            "Atlas frame index does not cover the declared animations")
    first = poses[0]["clips"][CLIPS[0]]
    samples = first["frames"]
    interval = first["frame_msec"]
    require(3 <= samples <= MAX_CLIP_FRAMES and 8 <= interval <= 200
            and samples * interval <= MAX_GESTURE_MSEC, "Invalid gesture cadence")
    surface_count = len(stock.surfaces)
    vertices = sum(surface[0][5] for surface in stock.surfaces)
    block_size = (samples - 2) * (TAG_FLOATS + vertices * POINT_BYTES)
    entries_offset = HEADER.size + 4 * surface_count
    payload_offset = entries_offset + len(frames) * len(CLIPS) * ENTRY.size
    stream.seek(payload_offset)
    entries = []
    low, high = [math.inf] * 3, [-math.inf] * 3
    for pose in poses:
        frame = pose["stock_frame"]
        for clip_number, clip in enumerate(CLIPS):
            fixture = atlas / f"frame-{frame:03d}-{clip}{suffix}.md3"
            raw = fixture.read_bytes()
            info = pose["clips"][clip]
            if suffix:
                info = info["lods"][suffix]
            require(info["frames"] == samples and info["frame_msec"] == interval
                    and sha256(raw).hexdigest() == info["sha256"], f"{fixture.name}: atlas receipt mismatch")
            if refine is not None:
                raw = refine(raw)[1]
            model = load_model(raw)
            data = pack_pose(stock, frame, model, samples)
            require(len(data) == block_size, f"{fixture.name}: wrong block size")
            compressed = zlib.compress(data, 6, wbits=-15)
            offset = stream.tell()
            require(offset + len(compressed) <= MAX_ARCHIVE, "Taunt companion exceeds memory budget")
            stream.write(compressed)
            entries.append((frame, clip_number, offset, len(compressed)))
            for start in range(0, len(model.frames), FRAME_BYTES):
                box = struct.unpack_from("<6f", model.frames, start)
                for axis in range(3):
                    low[axis] = min(low[axis], box[axis])
                    high[axis] = max(high[axis], box[axis + 3])
    end = stream.tell()
    stream.seek(0)
    stream.write(HEADER.pack(b"OVAT", 1, len(stock_data), stock_fingerprint(stock_data),
                             stock.header[4], samples, interval, surface_count, len(entries), block_size,
                             *low, *high))
    for surface in stock.surfaces:
        stream.write(struct.pack("<I", surface[0][5]))
    for entry in entries:
        stream.write(ENTRY.pack(*entry))
    require(stream.tell() == payload_offset, "Incorrect file index size")
    return {"version": 1, "stock_frames": len(frames), "blocks": len(entries), "samples": samples,
            "frame_msec": interval, "decoded_block_bytes": block_size, "bytes": end}


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("stock", type=Path, help="Exact stock lower MD3 for this LOD")
    parser.add_argument("atlas", type=Path, help="Output directory from --gait-atlas")
    parser.add_argument("output", type=Path, help="New lossless integrated-body taunt companion")
    parser.add_argument("--lod", type=int, choices=(0, 1, 2), default=0)
    args = parser.parse_args()
    suffix = f"_{args.lod}" if args.lod else ""
    with tempfile.NamedTemporaryFile(dir=args.output.parent, prefix=".ova-taunt-gait-", delete=False) as stream:
        pending = Path(stream.name)
    try:
        with pending.open("w+b") as stream:
            receipt = prepare(args.stock.read_bytes(), args.atlas, suffix, stream)
        os.link(pending, args.output)
    finally:
        pending.unlink()
    print(json.dumps(receipt, indent=2))


if __name__ == "__main__":
    main()
