# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare generated maps by navigable geometry, independent of appearance."""
from hashlib import sha256
import json
import math

from geometry import Spatial
from map_id import parse

GRID = 15
TRACK_STATIONS = 33
HISTORY_LIMIT = 8
EXACT_HISTORY_LIMIT = 32
HISTORY_BYTES = 1_048_576
RACE_MAX_DISTANCE = .036


class SimilarMapError(ValueError):
    """A random candidate matches a recently published map."""


def race_signature(scene):
    line = scene.metadata['centerline']
    origin, end = line[0], line[-1]
    length = end['s'] - origin['s']
    if length <= 0:
        raise ValueError('Route signature requires a positive distance')
    # The course measures heading clockwise from +Y. Keep X lateral and Y forward.
    heading = math.radians(origin['heading'])
    sinu, cosu = math.sin(heading), math.cos(heading)
    turns = []
    index = 0
    for i in range(TRACK_STATIONS):
        station = origin['s'] + i * length / (TRACK_STATIONS - 1)
        while index < len(line) - 2 and line[index + 1]['s'] < station:
            index += 1
        a, b = line[index], line[index + 1]
        span = b['s'] - a['s']
        t = (station - a['s']) / span if span > 0 else 0.
        x, y, z, width, bank = [a[k] + t * (b[k] - a[k]) for k in ('x', 'y', 'z', 'width', 'bank')]
        dx, dy = x - origin['x'], y - origin['y']
        turns.append([round(value, 5) for value in (
            (cosu * dx - sinu * dy) / length, (sinu * dx + cosu * dy) / length,
            (z - origin['z']) / length, width / length, bank,
        )])
    return dict(line=turns, length=round(length))


def map_signature(scene):
    return race_signature(scene)


def jaccard(a, b):
    common = len(a & b)
    union = len(a) + len(b) - common
    return (union - common) / max(1, union)


def race_distance(a, b):
    def shape(sign):
        return sum(math.sqrt((
            (p[0] - sign * q[0]) ** 2 + (p[1] - q[1]) ** 2
            + 4 * (p[2] - q[2]) ** 2 + (p[3] - q[3]) ** 2
            + .005 * (p[4] - sign * q[4]) ** 2
        )) for p, q in zip(a['line'], b['line'], strict=True)) / TRACK_STATIONS
    length = abs(a['length'] - b['length']) / max(a['length'], b['length'])
    return min(shape(1), shape(-1)) + .08 * length


def _layout_fingerprint(signature, race, orientations=None):
    """Hash the same geometry in a canonical rotation or mirror."""
    if race:
        stations = tuple(tuple(round(value * 100_000) for value in node) for node in signature['line'])
        reflected = tuple((-x, y, z, width, -bank) for x, y, z, width, bank in stations)
        canonical = (signature['length'], min(stations, reflected))
    return sha256(json.dumps(canonical, separators=(',', ':')).encode('ascii')).hexdigest()


class MapHistory:
    """Bounded per-category memory stored beside the local compiler queue."""

    def __init__(self, path, code):
        self.path = path
        _, mode, slot, _ = parse(code)
        self.category = f'{mode}:{slot}'
        self.race = mode == 'race'
        self.maximum = RACE_MAX_DISTANCE
        self.limit = HISTORY_LIMIT

    def _read(self):
        try:
            with self.path.open('rb') as source:
                payload = source.read(HISTORY_BYTES + 1)
            if len(payload) <= HISTORY_BYTES:
                history = json.loads(payload)
                if isinstance(history, dict) and history.get('version') == 1:
                    return history
        except (FileNotFoundError, UnicodeDecodeError, ValueError):
            pass
        return {}

    @staticmethod
    def _buckets(history, name):
        buckets = history.get(name)
        if not isinstance(buckets, dict):
            return {}
        return {key: records for key, records in buckets.items() if isinstance(records, list)}

    def check(self, code, signature):
        stored = self._read()
        history = self._buckets(stored, 'categories').get(self.category, [])
        older = self._buckets(stored, 'fingerprints').get(self.category, [])[-EXACT_HISTORY_LIMIT:-self.limit]
        if not history and not older:
            return
        # The distance is invariant under swapping the two maps. Build the
        # candidate rotations once and reuse them against the entire history.
        orientations = None
        for record in reversed(history[-self.limit:]):
            try:
                previous_id, previous = record['id'], record['signature']
                distance = race_distance(signature, previous)
            except (KeyError, TypeError, ValueError, IndexError, ZeroDivisionError):
                continue
            if distance <= self.maximum:
                raise SimilarMapError(f'Random map {code} resembles {previous_id} '
                                      f'(distance {distance:.4f}, cutoff {self.maximum:.4f})')

        if older:
            exact = _layout_fingerprint(signature, self.race, orientations)
            for record in reversed(older):
                if isinstance(record, dict) and record.get('sha256') == exact:
                    raise SimilarMapError(f"Random map {code} repeats {record.get('id', 'an older map')}")

    def remember(self, code, signature):
        stored = self._read()
        history = self._buckets(stored, 'categories')
        fingerprints = self._buckets(stored, 'fingerprints')
        previous = history.get(self.category, [])[-(self.limit - 1):]
        recent_exact = fingerprints.get(self.category, [])[-(EXACT_HISTORY_LIMIT - 1):]
        history[self.category] = [*previous, dict(id=code, signature=signature)]
        fingerprints[self.category] = [*recent_exact, dict(id=code, sha256=_layout_fingerprint(signature, self.race))]
        pending = self.path.with_suffix('.tmp')
        payload = json.dumps(dict(version=1, categories=history, fingerprints=fingerprints), separators=(',', ':'))
        if len(payload) > HISTORY_BYTES:
            raise ValueError('Map history exceeds its storage limit')
        pending.write_text(payload, encoding='ascii')
        pending.replace(self.path)
