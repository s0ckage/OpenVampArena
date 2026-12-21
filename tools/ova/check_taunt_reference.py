# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the data consumed by the renderer for two MD3 clip intervals."""
import argparse
import json
import math
import struct
from pathlib import Path

from prepare_hq_models import FRAME_BYTES, TAG_BYTES, load_model
from prepare_taunt_model import surface_sections

TAG = struct.Struct("<64s12f")
BOUNDS = struct.Struct("<10f16s")


def slice_frames(data, stride, first, count):
    return data[first * stride:(first + count) * stride]


def compare_clip(reference, candidate, first, target_first, count):
    if count <= 0:
        raise ValueError("Empty reference interval")
    for model, offset in ((reference, first), (candidate, target_first)):
        if offset < 0 or offset + count > model.header[4]:
            raise ValueError("Comparison interval exceeds model")
    same_layout = (len(reference.surfaces) == len(candidate.surfaces)
                   and reference.header[5] == candidate.header[5])
    result = {"frames": count, "layout": same_layout, "pose_exact": False}
    if not same_layout:
        return result
    for left, right in zip(reference.surfaces, candidate.surfaces):
        a = surface_sections(left)
        b = surface_sections(right)
        if left[0][5] != right[0][5] or a[:3] != b[:3] or a[4] != b[4]:
            result["layout"] = False
            return result
        stride = left[0][5] * 8
        if slice_frames(a[3], stride, first, count) != slice_frames(b[3], stride, target_first, count):
            return result
    result["pose_exact"] = True
    tag_stride = reference.header[5] * TAG_BYTES
    ref_tags = TAG.iter_unpack(slice_frames(reference.tags, tag_stride, first, count))
    new_tags = TAG.iter_unpack(slice_frames(candidate.tags, tag_stride, target_first, count))
    tag_error = 0.0
    for a, b in zip(ref_tags, new_tags, strict=True):
        if a[0] != b[0] or not all(math.isfinite(x) for x in (*a[1:], *b[1:])):
            result["valid_tags"] = False
            return result
        tag_error = max(tag_error, *(abs(x-y) for x, y in zip(a[1:], b[1:])))
    result.update(valid_tags=True, max_tag_component_difference=tag_error)
    ref_bounds = BOUNDS.iter_unpack(slice_frames(reference.frames, FRAME_BYTES, first, count))
    new_bounds = BOUNDS.iter_unpack(slice_frames(candidate.frames, FRAME_BYTES, target_first, count))
    result["bounds_exact"] = all(a[:10] == b[:10] for a, b in zip(ref_bounds, new_bounds, strict=True))
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--first", type=int, default=0)
    parser.add_argument("--target-first", type=int, default=0)
    parser.add_argument("--count", type=int, required=True)
    args = parser.parse_args()
    print(json.dumps(compare_clip(load_model(args.reference.read_bytes()),
                                  load_model(args.candidate.read_bytes()),
                                  args.first, args.target_first, args.count), indent=2))
