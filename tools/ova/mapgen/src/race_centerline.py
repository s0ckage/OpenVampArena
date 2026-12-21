"""Deterministic line-first courses with bounded separation and elevation."""
import math

from map_id import RACE_CENTERLINE_REVISION, RACE_COMPACT_REVISION
from randomness import RNG


def _pieces(length, rng):
    """Choose independent curve radii, orientations and intervening distances."""
    size = 0 if length < 12000 else 1 if length < 20000 else 2
    straights = [('plasma_field', rng.between(2800, 3200) + size * 210, ()),
                 ('drop_shaft', rng.between(1080, 1410), ()),
                 ('vertical_lift', rng.between(1080, 1330), ())]
    for n in range(size + 1):
        straights.append((('climb', 'descent')[n % 2], rng.between(880, 1620), ()))
    straights.extend(('vault_gallery', rng.between(650, 1420), ()) for _ in range(size))
    if size or not rng.next(2):
        straights.append(('step_field', rng.between(2330, 2600), ()))
    rng.shuffle(straights)
    count = rng.between((2, 3, 5)[size], (3, 6, 8)[size])
    for n in range(count):
        sign = rng.choose((-1, 1))
        if (n == 0 and count > 2) or rng.next(4) == 0:
            angle = (sign * rng.between(28, 54), -sign * rng.between(30, 62))
            kind = 's_bend'
        else:
            angle = (sign * rng.choose((27, 30, 37, 46, 56, 68, 83, 90, 96)),)
            kind = 'turn90' if abs(angle[0]) >= 68 else 'turn45'
        radius = rng.between(455, 715)
        arc_length = sum(math.radians(abs(a)) * radius for a in angle)
        blend = rng.between(208, 432)
        straights.insert(rng.between(0, len(straights)), (kind, round(arc_length) + blend, angle))
    gallery = ('precision_tunnel', rng.between(1800, 3400) + size * 260, ())
    gap = ('speed_gap', rng.between(1410, 1730), ())
    entry = rng.between(0, len(straights))
    straights[entry:entry] = [gallery, gap]
    target = int(length * rng.between(91, 110) / 100)
    while sum(piece[1] for piece in straights) + 1280 < target:
        straights.insert(rng.between(0, len(straights)), ('straight', rng.between(480, 1560), ()))
    return straights


def _height_and_floor(kind, length, rng):
    """Select the new height level and the stations where the running floor changes."""
    if kind == 'plasma_field':
        runup, runout = rng.between(336, 448), rng.between(350, 464)
        island = rng.between(380, 482)
        span = length - runup - runout - island
        first = round(span * rng.between(43, 57) / 100)
        edges = (runup, runup + first, runup + first + island, length - runout)
        return edges, dict(rise=0, field_cuts=[x / length for x in edges],
                           island_width_fractions=[1.0], island_offset_fractions=[0.0],
                           void_depth=rng.between(920, 1500),
                           gap_lengths_u=[first, span - first], lava=True)
    if kind == 'drop_shaft':
        drop = rng.between(540, 870)
        lip, land = 192, length - 352
        return (lip, land), dict(rise=-drop, gap_start=lip, gap_end=land, void_depth=768,
                                 shaft_height=drop + 560, lava=True)
    if kind == 'speed_gap':
        width = rng.between(760, min(940, length - 660))
        lip = rng.between(260, length - width - 400)
        land = lip + width
        return (lip, land), dict(rise=0, gap_start=lip, gap_end=land, void_depth=920, lava=True)
    if kind == 'step_field':
        runup = rng.between(170, 220)
        platform_depths = [rng.between(194, 240) for _ in range(3)]
        gaps = [rng.between(200, 300) for _ in range(3)]
        cursor = runup
        edges = [cursor]
        for jump, deck in zip(gaps, platform_depths):
            cursor += jump
            edges.append(cursor)
            cursor += deck
            edges.append(cursor)
        edges.append(cursor + 240)
        steps = [rng.between(14, 24) for _ in range(4)]
        offsets = [rng.choose((-.10, -.07, .07, .10)) for _ in range(3)]
        return edges, dict(rise=sum(steps), field_cuts=[x / length for x in edges],
                           island_width_fractions=[.66, .73, .68], island_offset_fractions=offsets,
                           void_depth=820, gap_steps=list(zip(edges[0::2], edges[1::2], steps)))
    if kind == 'vertical_lift':
        rise = rng.between(480, 680)
        return (.50 * length, .65 * length), dict(rise=rise, shaft_height=rise + 560)
    if kind == 'precision_tunnel':
        return tuple(t * length for t in (.12, .32, .68, .88)), dict(rise=0, min_width=rng.between(224, 284))
    if kind in ('climb', 'descent'):
        rise = rng.between(90, min(280, int(length * .20)))
        return tuple(length * j / 10 for j in range(1, 10)), dict(rise=rise if kind == 'climb' else -rise)
    return (.33 * length, .67 * length), dict(rise=0)


def plan(options):
    from race import Node, RaceChapterPlanError, clear_path, cubic_transition_turn, moved, spline_grade

    seed, requested = options['seed'], options['length']
    for attempt in range(60):
        phase = f"race-line-71-{options.get('_layout_retry', 0)}-{attempt}"
        line = RNG(seed, phase)
        elevations = RNG(seed, phase + '-elevation')
        chapters = []
        base = line.choose((336, 360, 384) if options.get("layout_revision") == RACE_COMPACT_REVISION else (448, 480, 512))
        pieces = _pieces(requested, line)
        nodes = [Node(0, 0, 0, 0, base, 0, -1)]
        for distance in (128, 64, 32, 416):
            moved(nodes, distance, module=-1)
        grade_ranges = []
        for index, (kind, length, angles) in enumerate(pieces):
            first = len(nodes) - 1
            station = nodes[-1].s
            detail = RNG(seed, f'{phase}-section-{index}')
            width = base + (64 if kind == 'plasma_field' else 0)
            if angles:
                weights = sum(map(abs, angles))
                lead = 104
                moved(nodes, lead, width=width, module=index)
                for angle in angles:
                    span = (length - 2 * lead) * abs(angle) / weights
                    steps = max(6, math.ceil(abs(angle) / 4))
                    for turn in cubic_transition_turn(angle, steps, .22):
                        moved(nodes, span / steps, turn=turn, module=index)
                moved(nodes, lead, width=base, module=index)
                features = dict(rise=0, curvature_profile='cubic_bezier_ramps')
            else:
                cuts, features = _height_and_floor(kind, length, elevations)
                starts = (0, *cuts)
                for a, b in zip(starts, (*cuts, length)):
                    thickness = width if b < length else base
                    if kind == 'precision_tunnel' and .31 <= b / length <= .69:
                        thickness = features['min_width']
                    moved(nodes, b - a, width=thickness, module=index)
                if kind == 'step_field':
                    for begin, end, rise in features['gap_steps']:
                        grade_ranges.append((first, len(nodes)-1, station + begin, station + end, rise, kind))
                elif features['rise']:
                    begin, end = (cuts[:2] if kind in ('drop_shaft', 'vertical_lift') else (0, length))
                    grade_ranges.append((first, len(nodes)-1, station + begin, station + end, features['rise'], kind))
            chapters.append(dict(id=index, kind=kind, first=first, last=len(nodes)-1, start_s=station,
                                 end_s=nodes[-1].s, length=length, width=width, angle=list(angles),
                                 open_sky=False, side=detail.choose((-1, 1)), variant=detail.next(4), **features))
        for distance in (64, 192, 384):
            moved(nodes, distance, width=base, module=len(chapters))
        if not clear_path(nodes):
            continue
        for first, last, begin, end, rise, kind in grade_ranges:
            for point in nodes[first + 1:last + 1]:
                phase_at_station = max(0, min(1, (point.s - begin) / (end - begin)))
                point.z += rise * (phase_at_station if kind in ('drop_shaft', 'vertical_lift', 'step_field')
                                   else spline_grade(phase_at_station))
            for point in nodes[last + 1:]:
                point.z += rise
        if max(abs(point.z) for point in nodes) > 4600:
            continue
        lengths = [math.dist(a.xyz(), b.xyz()) for a, b in zip(nodes, nodes[1:])]
        return nodes, chapters, dict(planning_attempts=attempt + 1, nominal_width=base,
            max_width=max(p.width for p in nodes), requested_plan_length=requested,
            plan_length=round(nodes[-1].s, 3), length_3d=round(sum(lengths), 3),
            curve_count=sum(bool(piece[2]) for piece in pieces),
            total_drop_u=sum(-m['rise'] for m in chapters if m['kind'] == 'drop_shaft'),
            self_intersection_test='PASS_CONSERVATIVE_2D_SAT', straight_fallbacks=0,
            discontinuity_after=[], centerline_revision=options.get('layout_revision', RACE_CENTERLINE_REVISION))
    raise RaceChapterPlanError('No collision-free chapter plan for centreline Race after 60 attempts.')
