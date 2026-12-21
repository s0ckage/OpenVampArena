#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Rebuild the three Neko media packages with the Offensive running-seam correction."""

from argparse import ArgumentParser
from collections import defaultdict
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import zlib

import numpy as np

from prepare_hq_models import load_model, require
from prepare_integrated_taunts import ENTRY, HEADER, TAG_FLOATS
from prepare_player_lods import Atlas
from prepare_taunt_model import surface_sections
from repair_taunt_edges import between, decode_normal, encode_normal, mv

PLAYER = 'models/players/neko/lower'
TIERS = {
    '': ('zzz_ova_integrated_taunts.pk3', (406, 407, 402),
         'f2d83f01f58cab9bc28d9303b076e72176239602419ed6154b2ced06a5d86f95'),
    '_hq': ('zzz_ova_oa_player_hq.pk3', (406, 407, 402),
            '7348d4e35564bbdfbb0e36661d5bfe4c4f14c113d4a76cfd987a89dd10145cdf'),
    '_1': ('zzz_ova_player_reduced_lods.pk3', (384, 385, 380),
           '5977535c90efada9061cb4f83945fe73b4ad8be0fb983c1ba1086f623bca7914'),
    '_2': ('zzz_ova_player_reduced_lods.pk3', (359, 360, 355),
           'fa918a3bae21d2931a3c3fe4ca40f85085f2c7ab505cd6ce3721a4ae6193f378'),
}
GAIT_FRAMES = (111, 126)
# The edge-constrained source bake reverses the shoulder face in the two
# running poses. Move the three welded rest positions through the affected
# part of Offensive, with the start and end of the gesture left at stock.
CORRECTIONS = (
    ((.03163140267133713, .37483811378479004, -.1832890510559082),
     (-.08429950475692749, -.4635311961174011, -.3182000517845154),
     (-.018949083983898163, -.08163658529520035, .4600624442100525)),
    ((.05721597746014595, .5841273069381714, .14786888659000397),
     (-.3913002014160156, -.5415307879447937, -.1506039947271347),
     (-.2615204453468323, -.15830452740192413, .6567757725715637)),
)


def face_normals(positions, faces):
    tri = positions[faces]
    normals = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    accumulated = np.zeros(positions.shape)
    np.add.at(accumulated, faces.ravel(), np.repeat(normals, 3, axis=0))
    return accumulated


def correct_atlas(mesh, data, target):
    model = load_model(mesh)
    atlas = Atlas(mesh, data, model)
    samples = atlas.offensive_samples
    require(samples >= 15, 'Neko Offensive cadence is too short for the correction')
    phases = np.arange(1, samples + 1, dtype=np.float64)
    window = np.clip(np.minimum(phases - 8, 15 - phases), 0, 1)
    amplitude = np.sin(np.pi * phases / (samples + 1)) ** 2 * window ** 2 * (3 - 2 * window)

    offset = TAG_FLOATS * samples
    for surface in model.surfaces:
        name, _, _, packed, faces = surface_sections(surface)
        count = surface[0][5]
        if name == b'Body':
            break
        offset += 8 * count * samples
    require(name == b'Body', 'Neko shoulder surface is missing')
    stock = np.frombuffer(packed, '<i2').reshape(model.header[4], count, 4)
    original = stock[GAIT_FRAMES[0], :, :3]
    groups = [np.flatnonzero(np.all(original == original[vertex], axis=-1)) for vertex in target]
    for group in groups:
        require(np.all(stock[:, group, :3] == stock[:, group[:1], :3]), 'Neko shoulder seam moved')
    faces = np.asarray(faces)
    nearby = faces[np.any(np.isin(faces, np.concatenate(groups)), axis=1)]
    shading = np.unique(nearby)

    index_start = HEADER.size + 4 * len(model.surfaces) + len(atlas.extra_cadence)
    out = bytearray(data[:index_start + len(atlas.index) * ENTRY.size])
    corrected = []
    for i, (frame, gesture, start, size) in enumerate(atlas.index):
        block = data[start:start + size]
        if gesture == 0 and frame in GAIT_FRAMES:
            raw = bytearray(atlas.decode(gesture, start, size))
            lanes = np.frombuffer(raw, 'u1', count=8 * count * samples, offset=offset).reshape(8, count, samples)
            words = lanes.transpose(2, 1, 0).copy().view('<i2')
            positions = words[:, :, :3].astype(np.int32) + stock[frame, :, :3]
            previous = positions.copy()
            for group, delta in zip(groups, CORRECTIONS[GAIT_FRAMES.index(frame)], strict=True):
                shifts = np.rint(amplitude[:, None] * np.asarray(delta)[None] * 64).astype(np.int32)
                positions[:, group] += shifts[:, None]
            deltas = positions - stock[frame, :, :3]
            require(np.all((-32768 <= deltas) & (deltas <= 32767)), 'Neko position delta exceeds OVAT limits')
            require(np.all(positions >= np.asarray(atlas.header[10:13]) * 64) and
                    np.all(positions <= np.asarray(atlas.header[13:16]) * 64), 'Neko pose exceeds OVAT bounds')
            words[:, :, :3] = deltas
            for sample in np.flatnonzero(amplitude):
                old = face_normals(previous[sample], nearby)
                current = face_normals(positions[sample], nearby)
                for vertex in shading:
                    if np.array_equal(old[vertex], current[vertex]) or not min(
                            np.linalg.norm(old[vertex]), np.linalg.norm(current[vertex])):
                        continue
                    packed_normal = int(words[sample, vertex, 3]) & 65535
                    rest_normal = int(stock[frame, vertex, 3]) & 65535
                    rotation = between(tuple(old[vertex]), tuple(current[vertex]))
                    new_normal = encode_normal(mv(rotation, decode_normal(packed_normal ^ rest_normal)))
                    words.view('<u2')[sample, vertex, 3] = new_normal ^ rest_normal
            lanes[:] = words.view('u1').transpose(2, 1, 0)
            codec = zlib.compressobj(9, wbits=-15)
            block = codec.compress(raw) + codec.flush()
            corrected.append(frame)
        ENTRY.pack_into(out, index_start + i * ENTRY.size, frame, gesture, len(out), len(block))
        out.extend(block)
    require(tuple(corrected) == GAIT_FRAMES, 'Missing Neko running poses')
    Atlas(mesh, out, model)
    return out


def build(client, output):
    replacements = defaultdict(dict)
    for suffix, (name, target, digest) in TIERS.items():
        stem = ('ova/player-lods/' if suffix in ('_1', '_2') else '') + PLAYER + suffix
        with ZipFile(client / 'openvamparena' / name) as archive:
            data = archive.read(stem + '.ovat')
            mesh = archive.read(stem + '.md3') if suffix else None
        if mesh is None:
            with ZipFile(client / 'baseoa' / 'pak6-patch088.pk3') as stock:
                mesh = stock.read(stem + '.md3')
        require(sha256(data).hexdigest() == digest, f'Unexpected input atlas {stem}')
        corrected = correct_atlas(mesh, data, target)
        replacements[name][stem + '.ovat'] = corrected
        if suffix == '_hq':
            receipt_name = 'ova-oa-player-hq.json'
            with ZipFile(client / 'openvamparena' / name) as archive:
                receipt = archive.read(receipt_name)
            require(receipt.count(digest.encode('ascii')) == 1, 'Unexpected Neko HQ provenance receipt')
            replacements[name][receipt_name] = receipt.replace(
                digest.encode('ascii'), sha256(corrected).hexdigest().encode('ascii'))

    output.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=output.parent, prefix='neko-poses-') as temp:
        staging = Path(temp) / 'media'
        staging.mkdir()
        for name, members in replacements.items():
            with ZipFile(client / 'openvamparena' / name) as original, ZipFile(staging / name, 'x') as archive:
                for entry in original.infolist():
                    payload = members.get(entry.filename)
                    archive.writestr(entry, original.read(entry) if payload is None else payload)
            with ZipFile(staging / name) as archive:
                require(archive.testzip() is None, f'Corrupt media package {name}')
        require(not output.exists(), 'Use a new output directory')
        staging.rename(output)


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('client', type=Path, help='Extracted client containing the original media packages')
    parser.add_argument('output', type=Path, help='New directory for the three corrected media packages')
    args = parser.parse_args()
    build(args.client, args.output)


if __name__ == '__main__':
    main()
