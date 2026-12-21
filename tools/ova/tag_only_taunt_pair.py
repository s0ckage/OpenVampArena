# SPDX-License-Identifier: GPL-2.0-or-later
"""Tag-only upper adapter to the existing MD3 body-clip compiler.

No duplicate animation pipeline: the existing compiler validates every real
lower clip, topology, material, motion signature and weapon bank. This adapter
only assembles the corresponding original upper tags, without fake surfaces.
Keeping this OA-specific adapter separate leaves existing QL recipe inputs
byte-identical and avoids invalidating unrelated private caches.
"""
from prepare_hq_models import HEADER, load_model, require
from prepare_taunt_model import compile_clips, tag_names, validate_clip_frames


def compile_tag_only_pair(stock, clips, *, gauntlet_clips=None, paired_body=None):
    require(not stock.surfaces and stock.header[6] == 0,
            "Tag-only adapter does not use a renderable stock part")
    require(paired_body is not None,
            "The stock part has no renderable geometry; an explicit body pair is required")
    require(isinstance(paired_body, tuple) and len(paired_body) == 3,
            "Expected paired (body stock, clips, gauntlet clips)")
    body, body_clips, body_gauntlet = paired_body
    require(any(surface[0][5] > 0 and surface[2] for surface in body.surfaces),
            "Paired body has no renderable geometry")
    count = len(clips)
    require(len(body_clips) == count and
            [c.header[4] for c in clips] == [c.header[4] for c in body_clips],
            "Paired body clip frames differ from upper clips")
    require((gauntlet_clips is None) == (body_gauntlet is None),
            "Paired body weapon banks differ from upper banks")
    if gauntlet_clips is not None:
        require(len(gauntlet_clips) == count and len(body_gauntlet) == count and
                [c.header[4] for c in gauntlet_clips] == [c.header[4] for c in body_gauntlet],
                "Paired body gauntlet frames differ from upper clips")
    # Includes all original compiler guards and rejects duplicate/static bodies.
    _, ranges = compile_clips(body, body_clips, required_tags=(b'tag_torso',),
                              gauntlet_clips=body_gauntlet)
    tags = tag_names(stock)
    require(b'tag_head' in tags and b'tag_weapon' in tags,
            "Tag-only upper requires original head and weapon attachments")
    ordered = tuple(clips) + (tuple(gauntlet_clips) if gauntlet_clips is not None else ())
    for clip in ordered:
        require(not clip.surfaces and clip.header[6] == 0 and tag_names(clip) == tags,
                "Tag-only clip layout differs from stock")
        validate_clip_frames(clip, 'tag-only upper')
    frames = b''.join(c.frames for c in ordered)
    attachments = b''.join(c.tags for c in ordered)
    header = list(stock.header)
    header[4] = sum(c.header[4] for c in ordered)
    header[8] = HEADER.size
    header[9] = header[8] + len(frames)
    header[10] = header[9] + len(attachments)
    header[11] = header[10]
    data = HEADER.pack(*header) + frames + attachments
    load_model(data)
    return data, ranges
