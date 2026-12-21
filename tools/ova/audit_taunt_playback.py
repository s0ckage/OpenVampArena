#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measure the linear MD3 Taunt 2 playback against its neutral geometry.

This offline tool requires NumPy. Use the installed or staged client archives
as input. Steam archives and the generated report stay local.
"""

from argparse import ArgumentParser
from contextlib import ExitStack
import json
from pathlib import Path
import re
from zipfile import ZipFile

import numpy as np

from prepare_hq_models import load_model, require
from prepare_integrated_taunts import TAG_FLOATS
from prepare_player_lods import Atlas
from prepare_taunt_model import CLIPS, surface_sections


COMPANION = re.compile(r'(models/players|ova/ql/taunts)/([^/]+)/upper_taunt(_hq|_[12])?\.md3$')
INTEGRATED = re.compile(r'models/players/(angelyss|neko)/lower(_hq|_[12])?\.ovat$')
GENERATED_BONES_LOD = 'ova/ql/lods/bones/upper_taunt_2.md3'


def norms(vectors):
    return np.sqrt(np.sum(vectors * vectors, axis=-1))


def minimum_interpolated_edge(first, last):
    """The squared length of a componentwise interpolated edge is quadratic."""
    change = last - first
    distance = np.sum(change * change, axis=-1)
    slope = np.sum(first * change, axis=-1)
    t = np.zeros_like(distance)
    np.divide(-slope, distance, out=t, where=distance > 0.)
    np.clip(t, 0., 1., out=t)
    return norms(first + t[:, None] * change), t


def minimum_interpolated_area(a0, b0, a1, b1):
    """Evaluate the endpoints and stationary points of the squared triangle area."""
    a0, b0, a1, b1 = (v.astype(np.float64) for v in (a0, b0, a1, b1))
    da = a1 - a0
    db = b1 - b0
    v0 = np.cross(a0, b0)
    v1 = np.cross(da, b0) + np.cross(a0, db)
    v2 = np.cross(da, db)

    def dot(a, b):
        return np.sum(a * b, axis=-1)

    # The normal is quadratic. The derivative of its squared length is cubic.
    c0 = dot(v0, v1)
    c1 = dot(v1, v1) + 2 * dot(v0, v2)
    c2 = 3 * dot(v1, v2)
    c3 = 2 * dot(v2, v2)

    def derivative(t):
        return ((c3 * t + c2) * t + c1) * t + c0

    def area(t):
        return norms(v0 + t[:, None] * (v1 + t[:, None] * v2))

    # Split the cubic into monotone intervals before isolating its roots.
    # When v2 is zero, the derivative is linear and needs no split.
    discriminant = 4 * c2 * c2 - 12 * c3 * c1
    real = (c3 > 0.) & (discriminant >= 0.)
    q = -c2 - np.copysign(np.sqrt(np.maximum(discriminant, 0.)) / 2., c2)
    split_a = np.divide(q, 3 * c3, out=np.zeros_like(q), where=real)
    split_b = np.divide(c1, q, out=np.zeros_like(q), where=real & (q != 0.))
    limits = [np.zeros_like(q), np.clip(np.minimum(split_a, split_b), 0., 1.),
              np.clip(np.maximum(split_a, split_b), 0., 1.), np.ones_like(q)]
    best, at = area(limits[0]), limits[0].copy()

    def include(t):
        candidate = area(t)
        better = candidate < best
        best[better] = candidate[better]
        at[better] = t[better]

    for lo, hi in zip(limits, limits[1:]):
        include(hi)
        low = derivative(lo)
        high = derivative(hi)
        mask = (lo < hi) & (np.signbit(low) != np.signbit(high))
        if not mask.any():
            continue
        left, right = lo.copy(), hi.copy()
        for _ in range(42):
            mid = (left + right) * .5
            left_side = np.signbit(derivative(mid)) == np.signbit(low)
            left[mask & left_side] = mid[mask & left_side]
            right[mask & ~left_side] = mid[mask & ~left_side]
        include((left + right) * .5)
    return best, at


def update_worst(record, key, ratios, frame, fractions, indices):
    i = np.unravel_index(np.argmin(ratios), ratios.shape)
    if key not in record or ratios[i] < record[key]['ratio']:
        if ratios.ndim == 1:
            phase, element = fractions[i[0]], i[0]
        else:
            phase, element = fractions[i[0]], i[1]
        record[key] = {'ratio': float(ratios[i]), 'frame': frame, 'fraction': float(phase),
                       'vertices': indices[element].tolist()}


def closed_winding(points, faces):
    _, weld = np.unique(points, return_inverse=True, axis=0)
    faces = weld[faces]
    if any(np.any(faces[:, i] == faces[:, (i + 1) % 3]) for i in range(3)):
        return False
    directed = np.concatenate([faces[:, [i, (i+1) % 3]] for i in range(3)])
    _, which, counts = np.unique(np.sort(directed, axis=1), axis=0, return_inverse=True, return_counts=True)
    orientation = np.where(directed[:, 0] < directed[:, 1], 1, -1)
    return np.all(counts == 2) and not np.any(np.bincount(which, weights=orientation))


def signed_volume(a, b, c):
    return np.sum(np.cross(a, b) * c, axis=(-2, -1), dtype=np.float64) / 6.


def audit_surface(frames, faces, frame_msec, *, sample_step=1, measure_volume=True,
                  continuous_area=False):
    volume_faces = faces if measure_volume and closed_winding(frames[0], faces) else None
    index = np.unique(np.sort(np.concatenate((faces[:, [0, 1]], faces[:, [1, 2]], faces[:, [2, 0]])), axis=1), axis=0)
    edge = frames[:, index[:, 1]] - frames[:, index[:, 0]]
    lengths = norms(edge)
    # Ignore tiny reference edges and faces dominated by MD3 quantization.
    valid_edges = lengths[0] >= .125
    edge, lengths, index = edge[:, valid_edges], lengths[:, valid_edges], index[valid_edges]
    side_a = frames[:, faces[:, 1]] - frames[:, faces[:, 0]]
    side_b = frames[:, faces[:, 2]] - frames[:, faces[:, 0]]
    areas = norms(np.cross(side_a, side_b))
    valid_faces = areas[0] >= .03125
    faces, side_a, side_b, areas = faces[valid_faces], side_a[:, valid_faces], side_b[:, valid_faces], areas[:, valid_faces]
    phases = np.arange(1, frame_msec, sample_step, dtype=np.float32) / frame_msec
    weights = phases[:, None, None]
    record = {'edges': int(valid_edges.sum()), 'triangles': int(valid_faces.sum()),
              'frame_pairs': len(frames) - 1, 'intermediate_samples': (len(frames) - 1) * len(phases),
              'phase_resolution_ms': sample_step, 'continuous_triangle_area': continuous_area}
    if volume_faces is not None:
        a, b, c = (frames[:, volume_faces[:, i]] for i in range(3))
        volumes = signed_volume(a, b, c)
        if abs(volumes[0]) >= .125:
            worst = float(min(volumes / volumes[0]))
            for i in range(len(frames)-1):
                intermediate = [xyz[i] + weights * (xyz[i+1] - xyz[i]) for xyz in (a, b, c)]
                worst = min(worst, float(min(signed_volume(*intermediate) / volumes[0])))
            record['minimum_signed_volume_ratio'] = worst
    for i, (begin, end) in enumerate(zip(edge, edge[1:])):
        if not len(end):
            break
        minimum, fraction = minimum_interpolated_edge(begin, end)
        denominator = np.minimum(lengths[i], lengths[i+1])
        update_worst(record, 'edge_vs_neutral', lengths[i] / lengths[0], i, np.zeros_like(minimum), index)
        update_worst(record, 'edge_vs_neutral', lengths[i+1] / lengths[0], i+1, np.zeros_like(minimum), index)
        valid = denominator >= .125
        if valid.any():
            update_worst(record, 'edge_between_keys', minimum[valid] / denominator[valid], i, fraction[valid], index[valid])
    for i in range(len(frames) - 1):
        if not len(faces):
            break
        update_worst(record, 'area_vs_neutral', areas[i] / areas[0], i, np.zeros(len(faces)), faces)
        update_worst(record, 'area_vs_neutral', areas[i+1] / areas[0], i+1, np.zeros(len(faces)), faces)
        denominator = np.minimum(areas[i], areas[i+1])
        valid = denominator >= .03125
        if valid.any():
            if continuous_area:
                minimum, fraction = minimum_interpolated_area(
                    side_a[i, valid], side_b[i, valid], side_a[i + 1, valid], side_b[i + 1, valid])
                update_worst(record, 'area_between_keys', minimum / denominator[valid], i,
                             fraction, faces[valid])
            else:
                a = side_a[i, valid] + weights * (side_a[i+1, valid] - side_a[i, valid])
                b = side_b[i, valid] + weights * (side_b[i+1, valid] - side_b[i, valid])
                ratios = norms(np.cross(a, b)) / denominator[valid]
                update_worst(record, 'area_between_keys', ratios, i, phases, faces[valid])
    return record


def clip_ranges(manifest):
    text = re.sub(r'//[^\n]*|/\*.*?\*/', '', manifest.decode('ascii'), flags=re.DOTALL)
    rows = [line.strip() for line in text.splitlines() if line.strip()]
    name, first, count, msec = rows[1].split()
    if name != 'offensive':
        raise ValueError('Missing Taunt 2 range')
    first, count, msec = int(first), int(count), int(msec)
    if not 0 <= first < 1024 or not 2 <= count <= 1024 or not 8 <= msec <= 200:
        raise ValueError('Invalid Taunt 2 playback range')
    yield 'weapon', first, count, msec
    if rows[0] in ('OVA_TAUNT_3', 'OVA_TAUNT_5', 'OVA_TAUNT_7'):
        end = sum(int(line.split()[2]) for line in rows[1:])
        yield 'gauntlet', first + end, count, msec


def inventory(archives, *, players=(), tiers=(), continuous_area=False):
    entries = {}
    with ExitStack() as handles:
        for path in archives:
            package = handles.enter_context(ZipFile(path))
            for name in package.namelist():
                entries[name.removeprefix('ova/player-lods/')] = (package, name)
        if GENERATED_BONES_LOD in entries:
            entries.setdefault('ova/ql/taunts/bones/upper_taunt_2.md3', entries[GENERATED_BONES_LOD])
        reports = []
        for name, (package, member) in sorted(entries.items()):
            match = COMPANION.fullmatch(name)
            if not match:
                continue
            family, player, tier = match.groups()
            if (players and player not in players) or (tiers and (tier or 'primary') not in tiers):
                continue
            cfg, cfg_name = entries[f'{family}/{player}/upper_taunt.cfg']
            model = load_model(package.read(member))
            if tier == '_hq' or member == GENERATED_BONES_LOD:
                base_suffix = '_1' if member == GENERATED_BONES_LOD else ''
                base, base_member = entries[f'{family}/{player}/upper_taunt{base_suffix}.md3']
                reference = load_model(base.read(base_member))
                binding_matches = model.header[4:6] == reference.header[4:6] and model.tags == reference.tags
            else:
                binding_matches = None
            for stance, start, count, msec in clip_ranges(cfg.read(cfg_name)):
                if start + count > model.header[4]:
                    if binding_matches is False:
                        continue
                    raise ValueError(f'Taunt range exceeds {member}')
                surfaces = {}
                for number, surface in enumerate(model.surfaces):
                    material, _, _, vertices, faces = surface_sections(surface)
                    if not faces:
                        continue
                    pos = np.frombuffer(vertices, dtype='<i2').reshape(model.header[4], -1, 4)
                    clip = pos[start:start+count, :, :3].astype(np.float32) / 64.
                    name = material.decode('ascii', errors='replace')
                    if name in surfaces:
                        name += f' [{number}]'
                    surfaces[name] = audit_surface(clip, np.asarray(faces), msec, continuous_area=continuous_area)
                reports.append({'package': Path(package.filename).name, 'provider': family, 'player': player,
                                'member': member, 'companion_binding_matches': binding_matches,
                                'lod': tier or 'primary', 'stance': stance, 'frames': count, 'interval_ms': msec,
                                'surfaces': surfaces})
    return reports


def record_integrated_sample(summary, rows, **pose):
    summary['samples'] = summary.get('samples', 0) + 1
    for metric in ('edge_vs_neutral', 'area_vs_neutral', 'edge_between_keys', 'area_between_keys'):
        item = rows.get(metric)
        if item and (metric not in summary or item['ratio'] < summary[metric]['ratio']):
            summary[metric] = {**item, **pose}


GAIT_GROUPS = ('sequence', 'loop', 'switch')


def gait_pairs(config, stored_frames):
    """Use the CGAME leg ranges, including reversed walk and crouch-walk."""
    # Match bg_public.h and the leg-frame remap in CG_ParseAnimationFile.
    torso_gesture, walk_crouch, walk, turn = 6, 13, 14, 24
    rows = []
    for line in config.decode("ascii").splitlines():
        fields = line.split("//", 1)[0].split()
        if fields and re.fullmatch(r"-?\d+", fields[0]):
            require(len(fields) >= 4, "Incomplete animation.cfg row")
            rows.append(tuple(map(int, fields[:3])))
    require(len(rows) > turn, "Missing player gait ranges")
    skipped = rows[walk_crouch][0] - rows[torso_gesture][0]
    animations = []
    directions = [(i, False) for i in range(walk_crouch, turn + 1)]
    directions.extend(((walk_crouch, True), (walk, True)))
    for row, reverse in directions:
        first, count, loop = rows[row]
        frames = tuple(range(first - skipped, first - skipped + abs(count)))
        require(frames and 0 <= loop <= len(frames), f"Invalid gait range {row}")
        animations.append((frames[::-1] if reverse or count < 0 else frames, loop))

    def canonical(pairs):
        return sorted({tuple(sorted((a, b))) for a, b in pairs
                       if a != b and a in stored_frames and b in stored_frames})

    return {
        "sequence": canonical((a, b) for frames, _ in animations for a, b in zip(frames, frames[1:])),
        "loop": canonical((frames[-1], frames[-loop]) for frames, loop in animations if loop),
        "switch": canonical((a, other[0]) for index, (frames, _) in enumerate(animations)
                            for next_index, (other, _) in enumerate(animations)
                            if next_index != index for a in frames),
    }


def integrated_inventory(archives, phase_step, adjacent_gait=False, *,
                         gait_groups=(), players=(), tiers=(), continuous_area=False,
                         gait_samples=3, gesture='offensive'):
    gait_fractions = tuple(k / (gait_samples + 1) for k in range(1, gait_samples + 1))
    with ExitStack() as handles:
        entries = {}
        for path in archives:
            package = handles.enter_context(ZipFile(path))
            for name in package.namelist():
                name_key = name.removeprefix('ova/player-lods/')
                entries[name_key] = package, name
        reports = []
        for key, (package, member) in sorted(entries.items()):
            match = INTEGRATED.fullmatch(key)
            if not match:
                continue
            player, tier = match.groups()
            if (players and player not in players) or (tiers and (tier or 'primary') not in tiers):
                continue
            mesh_package, mesh_path = entries[key.removesuffix('.ovat') + '.md3']
            mesh = mesh_package.read(mesh_path)
            model = load_model(mesh)
            atlas = Atlas(mesh, package.read(member), model)
            kind = CLIPS.index(gesture)
            if gesture == 'mockery' and atlas.header[1] in (2, 4):
                kind = CLIPS.index('defensive')
            interval = atlas.header[6]
            if gesture == 'offensive' and atlas.extra_cadence:
                interval = int.from_bytes(atlas.extra_cadence[4:], 'little')
            samples = atlas.pose_samples(kind)
            parts = [surface_sections(surface) for surface in model.surfaces]
            names = []
            for number, part in enumerate(parts):
                name = part[0].decode('ascii', errors='replace')
                names.append(f'{name} [{number}]' if name in names else name)
            stock = [np.frombuffer(part[3], dtype='<i2').reshape(model.header[4], -1, 4) for part in parts]
            results, gait_results = {}, {}
            stored_poses = {}
            previous_frame, previous_surfaces = None, {}
            for frame, block_kind, offset, length in atlas.index:
                if block_kind != kind:
                    continue
                payload = atlas.decode(kind, offset, length)
                surface_start = TAG_FLOATS * samples
                for i, vertices in enumerate(stock):
                    sides = len(vertices[frame])
                    stride = 8 * sides * samples
                    lanes = np.frombuffer(payload, dtype=np.uint8, count=stride, offset=surface_start)
                    surface_start += stride
                    if not parts[i][4]:
                        continue
                    delta = lanes.reshape(8, sides, samples).transpose(2, 1, 0).copy().view('<i2')
                    rest = vertices[frame, :, :3]
                    positions = np.concatenate((rest[None], rest[None] + delta[:, :, :3], rest[None]))
                    name = names[i]
                    positions = positions.astype(np.float32) / 64.
                    faces = np.asarray(parts[i][4])
                    if gait_groups:
                        stored_poses.setdefault(frame, {})[i] = positions
                    rows = audit_surface(positions, faces, interval, sample_step=phase_step,
                                         measure_volume=False, continuous_area=continuous_area)
                    record_integrated_sample(results.setdefault(name, {}), rows, stock_pose=frame)
                    if adjacent_gait:
                        if previous_frame == frame - 1:
                            previous = previous_surfaces[i]
                            for fraction in gait_fractions:
                                # The renderer first lerps the gesture at each gait corner.
                                # Mixing the corners first gives the same positions.
                                mix = previous + (positions - previous) * fraction
                                rows = audit_surface(mix, faces, interval, sample_step=phase_step,
                                                     measure_volume=False, continuous_area=continuous_area)
                                record_integrated_sample(gait_results.setdefault(name, {}), rows,
                                                         stock_pose=previous_frame, next_stock_pose=frame,
                                                         stock_fraction=fraction)
                        previous_surfaces[i] = positions
                previous_frame = frame
            reports.append({'player': player, 'lod': tier or 'primary', 'package': Path(package.filename).name,
                            'gesture': gesture, 'stored_gesture': CLIPS[kind],
                            'surfaces': results, 'interval_ms': interval, 'phase_resolution_ms': phase_step})
            if adjacent_gait:
                reports[-1]['adjacent_gait'] = gait_results
            if gait_groups:
                config_source, config_path = entries[f'models/players/{player}/animation.cfg']
                transitions = gait_pairs(config_source.read(config_path), stored_poses)
                groups = {}
                for kind in gait_groups:
                    pairs = transitions[kind]
                    group, stock_minima = {}, {}
                    for first, last in pairs:
                        for i, before in stored_poses[first].items():
                            after = stored_poses[last][i]
                            faces = np.asarray(parts[i][4])
                            # Check the untaunted blend independently. The
                            # gesture ratios use blended neutral geometry, so
                            # a collapse already in the gait would be masked.
                            a, b, c = before[0, faces].transpose(1, 0, 2)
                            d, e, f = after[0, faces].transpose(1, 0, 2)
                            a0, b0, a1, b1 = b - a, c - a, e - d, f - d
                            neutral_area = np.minimum(norms(np.cross(a0, b0)), norms(np.cross(a1, b1)))
                            usable = neutral_area >= .03125
                            if usable.any():
                                areas, locations = minimum_interpolated_area(
                                    a0[usable], b0[usable], a1[usable], b1[usable])
                                candidate = {}
                                update_worst(candidate, 'minimum_area', areas / neutral_area[usable], first,
                                             locations, faces[usable])
                                minimum = candidate['minimum_area']
                                if names[i] not in stock_minima or minimum['ratio'] < stock_minima[names[i]]['ratio']:
                                    stock_minima[names[i]] = {**minimum, 'next_stock_pose': last}
                            for fraction in gait_fractions:
                                mix = before + (after - before) * fraction
                                rows = audit_surface(mix, faces, interval, sample_step=phase_step,
                                                     measure_volume=False, continuous_area=continuous_area)
                                record_integrated_sample(group.setdefault(names[i], {}), rows,
                                                         stock_pose=first, next_stock_pose=last,
                                                         stock_fraction=fraction)
                    for i, name in enumerate(names):
                        worst = group.get(name, {}).get('area_vs_neutral')
                        if not worst:
                            continue
                        vertices = worst['vertices']
                        before = stored_poses[worst['stock_pose']][i][0, vertices]
                        after = stored_poses[worst['next_stock_pose']][i][0, vertices]
                        triangle = before + (after - before) * worst['stock_fraction']
                        a, b, c = np.stack((before, after, triangle), axis=1)
                        start_area, end_area, blend_area = norms(np.cross(b - a, c - a))
                        reference = min(start_area, end_area)
                        if reference >= .03125:
                            worst['same_triangle_stock_area_ratio'] = float(blend_area / reference)
                    groups[kind] = {'pairs': len(pairs), 'gait_samples_per_pair': gait_samples,
                                    'surfaces': group, 'stock_minima': stock_minima}
                reports[-1]['gait_transitions'] = groups
        return reports


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--integrated', action='store_true', help='Audit the gesture blend at each stored stock gait pose')
    parser.add_argument('--gesture', choices=CLIPS, help='Choose an integrated atlas gesture (default: offensive)')
    parser.add_argument('--adjacent-gait', action='store_true',
                        help='Also sample blends of consecutive atlas frames')
    parser.add_argument('--gait-transitions', action='store_true',
                        help='Sample animation.cfg gait sequences, loop seams and switches to their entry poses')
    parser.add_argument('--gait-kind', action='append', default=[], choices=GAIT_GROUPS,
                        help='Limit the gait transition audit to these groups')
    parser.add_argument('--player', action='append', default=[], help='Limit the audit to this model')
    parser.add_argument('--tier', action='append', default=[], choices=('primary', '_1', '_2', '_hq'))
    parser.add_argument('--phase-step', type=int, choices=range(1, 17), default=1,
                        help='Milliseconds between integrated triangle-area samples')
    parser.add_argument('--gait-samples', type=int, choices=range(1, 16), default=3,
                        help='Number of equally spaced interior gait weights per pose pair')
    parser.add_argument('--continuous-area', action='store_true',
                        help='Find stationary triangle-area minima between gesture keys instead of sampling')
    parser.add_argument('archives', nargs='+', type=Path)
    args = parser.parse_args()
    if args.gesture and not args.integrated:
        parser.error('--gesture requires --integrated')
    if (args.adjacent_gait or args.gait_transitions or args.gait_kind or args.gait_samples != 3) and not args.integrated:
        parser.error('Gait options require --integrated')
    groups = tuple(dict.fromkeys(args.gait_kind)) or (GAIT_GROUPS if args.gait_transitions else ())
    report = (integrated_inventory(args.archives, args.phase_step, args.adjacent_gait,
                                   gait_groups=groups, players=args.player, tiers=args.tier,
                                   continuous_area=args.continuous_area, gait_samples=args.gait_samples,
                                   gesture=args.gesture or 'offensive')
              if args.integrated else inventory(args.archives, players=args.player, tiers=args.tier,
                                          continuous_area=args.continuous_area))
    with args.output.open('x', encoding='utf-8') as output:
        scope = ('OVAT gesture playback. Optional gait results identify the sampled pairs and weights.'
                 if args.integrated else 'MD3 vertex playback. Integrated OVAT and client captures are separate.')
        json.dump({'scope':scope,
                   'variants': report}, output, indent=2)
    print(f'Measured {len(report)} Taunt 2 variants')


if __name__ == '__main__':
    main()
