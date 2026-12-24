#!/usr/bin/env python3
"""Validate an authoritative OVA replay and summarize its timeline."""
import argparse
from collections import Counter
import hashlib
import json
import math
import os
from pathlib import Path
import re
import struct
import zlib

METADATA = struct.Struct("<8s4I2H64sI")
CHUNK = struct.Struct("<4sIII")
FRAME = struct.Struct("<6H")
EVENT_HEADER = struct.Struct("<2i")
DAMAGE = struct.Struct("<6i")
SHOT = struct.Struct("<2i3fi")
CONFIG = struct.Struct("<HH")
U16 = struct.Struct("<H")
U32 = struct.Struct("<I")
MAX_BYTES = 1024 * 1024 * 1024
MAX_PAYLOAD = 384 * 1024
MAX_CONFIG = 24 * 1024
MAX_EVENTS = 2048
MAX_PLAYERS = 64
MAX_ENTITIES = 1022
CONFIGSTRINGS = 736
PLAYER_CONFIG = 544
ROUND_PRESENTATION_CONFIGS = (29, CONFIGSTRINGS)
PUBLIC_PRESENTATION_COMMANDS = {
    CONFIGSTRINGS + 1: b"ova_arenaround ",
    CONFIGSTRINGS + 2: b"ova_roundmvp ",
    CONFIGSTRINGS + 3: b"ova_roundweapons ",
    CONFIGSTRINGS + 4: b"ova_matchmvp ",
    CONFIGSTRINGS + 5: b"ova_mvpweapons ",
    CONFIGSTRINGS + 6: b"ova_replay_cue ",
}
CLASSIC_SWITCH_CONFIG = CONFIGSTRINGS + 7
HIGHLIGHT_CONFIG = CONFIGSTRINGS + 8
HIGHLIGHT_QUEUE_CONFIG = CONFIGSTRINGS + 9
MODULE_POLICY = CONFIGSTRINGS + 10
MODULE_LIMITS = (2047, 10000, 10000, 10000, 5000, 10000, 63, 7)
HIGHLIGHT_METRIC_BOUNDS = {
    4: (1, 254), 5: (2, 2), 6: (105, 65535), 7: (76, 100),
    8: (2, 2), 9: (2, 2), 10: (2, 2), 11: (740, 65535),
    12: (440, 65535), 13: (2, 65535), 14: (75, 65535), 15: (75, 65535),
    16: (3, 3), 17: (2, 3),
}
PUBLIC_CONFIG = frozenset((2, 3, 5, 6, 7, 20, 21, 22, 23, 24, 27,
                           *ROUND_PRESENTATION_CONFIGS, *PUBLIC_PRESENTATION_COMMANDS,
                           CLASSIC_SWITCH_CONFIG, HIGHLIGHT_CONFIG, HIGHLIGHT_QUEUE_CONFIG, MODULE_POLICY))
PLAYER_FIELDS = frozenset((
    b"n", b"t", b"model", b"hmodel", b"g_redteam", b"g_blueteam", b"c1", b"c2", b"hc",
    b"w", b"l", b"tt", b"tl", b"pc", b"g", b"skill", b"bi", b"ov", b"cl", b"os", b"op",
))
ET_MISSILE = 3


class ReplayError(ValueError):
    pass


def read_highlight(value, *, allow_round_end=False):
    if not re.fullmatch(rb"[0-9]{1,10}(?: [0-9]{1,10}){6,8}", value):
        raise ReplayError("Invalid highlight format")
    kind, attacker, victim, start, impact, end, score, *metric = map(int, value.split())
    if not 0 <= attacker < MAX_PLAYERS or not 0 <= start < impact < end <= 0x7fffffff or end - start > 18000:
        raise ReplayError("Highlight metadata outside supported bounds")
    result = dict(kind=kind, attacker=attacker, victim=victim, start=start, impact=impact, end=end, score=score)
    if allow_round_end and kind == 18 and attacker == victim and score == 0 and not metric:
        return result
    if (kind == 19 and 0 <= victim < MAX_PLAYERS and attacker != victim and 1 <= score < 100
            and len(metric) == 2 and metric[0] == 1 and 1 <= metric[1] <= 11):
        return dict(result, metric=1, finish_mod=metric[1])
    if kind not in range(1, 18) or not 0 <= victim < MAX_PLAYERS or attacker == victim or not 100 <= score <= 300:
        raise ReplayError("Highlight metadata outside supported bounds")
    if kind >= 11:
        if len(metric) != 2 or metric[1] not in (1, 3, 6, 8, 10, 11):
            raise ReplayError("Invalid finish weapon for highlight")
        result["finish_mod"] = metric.pop()
    elif len(metric) > 1:
        if kind != 8 or metric[1] != 7:
            raise ReplayError("Unexpected finish weapon for highlight")
        result["finish_mod"] = metric.pop()
    if kind >= 6 and not metric:
        raise ReplayError("Missing highlight metric")
    if metric:
        lower, upper = HIGHLIGHT_METRIC_BOUNDS.get(kind, (1, 65535))
        if not lower <= metric[0] <= upper:
            raise ReplayError("Invalid highlight metric")
        result["metric"] = metric[0]
    return result


def read_highlight_queue(value):
    if not value:
        return []
    fields = value.split(b"|")
    if len(fields) > 3 or any(not field or len(field) >= 80 for field in fields):
        raise ReplayError("Invalid highlight queue")
    return [read_highlight(field) for field in fields]


class FrameReader:
    def __init__(self, payload):
        self.payload = payload
        self.offset = FRAME.size

    def unpack(self, fmt):
        if fmt.size > len(self.payload) - self.offset:
            raise ReplayError("Truncated frame field")
        values = fmt.unpack_from(self.payload, self.offset)
        self.offset += fmt.size
        return values

    def take(self, size):
        if size > len(self.payload) - self.offset:
            raise ReplayError("Truncated frame field")
        begin = self.offset
        self.offset += size
        return self.payload[begin:self.offset]

    def read_config(self, count, configs, keyframe=False):
        previous = -1
        for _ in range(count):
            index, size = self.unpack(CONFIG)
            if index <= previous or not (index in PUBLIC_CONFIG or 32 <= index < CONFIGSTRINGS):
                raise ReplayError("Invalid configstring index")
            value = self.take(size)
            if self.offset - FRAME.size > MAX_CONFIG or b"\0" in value:
                raise ReplayError("Invalid configstring length")
            if index == MODULE_POLICY:
                if not keyframe or not re.fullmatch(rb"1(?: [0-9]{1,5}){8}", value):
                    raise ReplayError("Invalid module policy record")
                if any(int(field) > limit for field, limit in zip(value.split()[1:], MODULE_LIMITS)):
                    raise ReplayError("Module policy field out of range")
            if value and index in ROUND_PRESENTATION_CONFIGS:
                fields = re.fullmatch(rb"([1-9][0-9]{0,9}) ([0-4])", value)
                if not fields or int(fields[1]) > 0x7fffffff:
                    raise ReplayError("Invalid round presentation")
            if value and index in PUBLIC_PRESENTATION_COMMANDS:
                prefix = PUBLIC_PRESENTATION_COMMANDS[index]
                if (len(value) >= 1024 or not value.startswith(prefix)
                        or not re.fullmatch(rb"[0-9a-f -]+", value[len(prefix):])):
                    raise ReplayError("Invalid public presentation")
            if index == CLASSIC_SWITCH_CONFIG and value not in (b"", b"100", b"200"):
                raise ReplayError("Invalid Classic weapon switch duration")
            if value and index == HIGHLIGHT_CONFIG:
                read_highlight(value, allow_round_end=True)
            if index == HIGHLIGHT_QUEUE_CONFIG:
                read_highlight_queue(value)
            if value and PLAYER_CONFIG <= index < PLAYER_CONFIG + MAX_PLAYERS:
                fields = value.split(b"\\")
                if fields[0] or len(fields) % 2 != 1 or any(key not in PLAYER_FIELDS for key in fields[1::2]):
                    raise ReplayError("Nonpublic player data")
                for key, field in zip(fields[1::2], fields[2::2]):
                    if key in (b"os", b"op"):
                        digits = field.removeprefix(b"-") if key == b"os" else field
                        if not (1 <= len(digits) <= 10 and digits.isdigit()):
                            raise ReplayError("Invalid player score phase")
                        number = int(field)
                        if not (-2147483648 <= number <= 2147483647 if key == b"os" else 1 <= number <= 1000000000):
                            raise ReplayError("Invalid player score phase")
            if value:
                configs[index] = value
            else:
                configs.pop(index, None)
            previous = index

    def read_states(self, count, states, words, capacity, keyframe, *, entity=False):
        previous = -1
        for _ in range(count):
            (entry,) = self.unpack(U16)
            index = entry & 0x7fff
            if not previous < index < capacity:
                raise ReplayError("Unsorted or out of range state index")
            previous = index
            if entry & 0x8000:
                if keyframe or index not in states:
                    raise ReplayError("Invalid state removal")
                del states[index]
                continue

            values = states.get(index, (0,) * words)
            values = list(values)
            for base in range(0, words, 32):
                (mask,) = self.unpack(U32)
                if mask >> min(32, words - base):
                    raise ReplayError("Invalid state delta mask")
                while mask:
                    bit = (mask & -mask).bit_length() - 1
                    (values[base + bit],) = self.unpack(U32)
                    mask &= mask - 1
            if entity and values[0] != index:
                raise ReplayError("Entity number differs from state index")
            states[index] = values


def inspect(path, *, allow_incomplete=False, allow_sealed_partial=False, expected_tick_hz=None):
    if expected_tick_hz is not None and not 1 <= expected_tick_hz <= 1000:
        raise ValueError("Expected tick rate must be between 1 and 1000 Hz")
    phase_min = 0
    phase_max = expected_tick_hz - 1 if expected_tick_hz is not None else 0
    partial = path.suffix == ".partial"
    if partial and not (allow_incomplete or allow_sealed_partial):
        raise ReplayError("Unpublished partial replay")
    players, entities, configs = {}, {}, {}
    players_seen, projectile_slots = set(), set()
    damage_by_mod = Counter()
    shots_by_weapon = Counter()
    awards_by_type = Counter()
    position_changes = 0
    damage_events = 0
    health_damage = 0
    armor_damage = 0
    player_peak = 0
    entity_peak = 0
    frame_count = 0
    first_time = previous_time = previous_key = None
    checkpoints = []
    complete = False
    sha = hashlib.sha256()

    with path.open("rb") as stream:
        length = stream.seek(0, 2)
        stream.seek(0)
        if not METADATA.size <= length <= MAX_BYTES:
            raise ReplayError("Invalid replay size")
        raw = stream.read(METADATA.size)
        sha.update(raw)
        magic, protocol, gametype, checksum, match, entity_words, player_words, map_field, crc = METADATA.unpack(raw)
        if magic != b"OVAREP02" or zlib.crc32(raw[:-4]) != crc:
            raise ReplayError("Invalid replay metadata checksum or signature")
        if not 1 <= protocol <= 255 or gametype > 15 or match > 0x7fffffff:
            raise ReplayError("Invalid protocol, game type or match ID")
        if entity_words != 52 or player_words != 117:
            raise ReplayError("Unsupported state layout")
        map_name, separator, padding = map_field.partition(b"\0")
        if not separator or any(padding) or not re.fullmatch(rb"[a-zA-Z0-9_-]+(?:/[a-zA-Z0-9_-]+)*", map_name):
            raise ReplayError("Invalid map name")

        while stream.tell() < length:
            offset = stream.tell()
            header = stream.read(CHUNK.size)
            if len(header) != CHUNK.size:
                raise ReplayError("Truncated chunk header")
            kind, stamp, size, crc = CHUNK.unpack(header)
            if size > MAX_PAYLOAD or size > length - stream.tell() or stamp > 0x7fffffff:
                raise ReplayError("Invalid chunk bounds")
            payload = stream.read(size)
            sha.update(header)
            sha.update(payload)
            if zlib.crc32(payload) != crc:
                raise ReplayError("Invalid chunk checksum")
            if kind == b"DONE":
                if (size != 4 or not frame_count or stamp != previous_time or
                        struct.unpack("<I", payload)[0] != frame_count or stream.tell() != length):
                    raise ReplayError("Invalid replay completion marker")
                complete = True
                break

            keyframe = kind == b"KEYF"
            if not (keyframe or kind == b"DELT") or size < FRAME.size:
                raise ReplayError("Unknown or truncated snapshot chunk")
            if first_time is None:
                if not keyframe:
                    raise ReplayError("Replay must start with a keyframe")
                first_time = stamp
            elif stamp <= previous_time:
                raise ReplayError("Non-monotonic snapshot time")
            if expected_tick_hz is not None:
                # Capture can start on any phase of a fractional tick clock.
                # Require one initial remainder that explains every frame.
                error = (stamp - first_time) * expected_tick_hz - frame_count * 1000
                phase_min = max(phase_min, error)
                phase_max = min(phase_max, error + expected_tick_hz - 1)
                if phase_min > phase_max:
                    raise ReplayError(f"Unexpected snapshot cadence at frame {frame_count}")
            previous_time = stamp
            if keyframe:
                checkpoints.append({"offset": offset, "server_time": stamp})
                previous_key = stamp
                configs, players, entities = {}, {}, {}
            elif stamp - previous_key >= 2000:
                raise ReplayError("Missing seek checkpoint")
            nc, np, ne, event_count, _, _ = FRAME.unpack_from(payload)
            if nc > CONFIGSTRINGS or np > MAX_PLAYERS or ne > MAX_ENTITIES or event_count > MAX_EVENTS:
                raise ReplayError("Snapshot entry count out of range")

            previous_positions = {slot: ps[5:8] for slot, ps in players.items()}
            frame = FrameReader(payload)
            frame.read_config(nc, configs, keyframe)
            frame.read_states(np, players, player_words, MAX_PLAYERS, keyframe)
            frame.read_states(ne, entities, entity_words, MAX_ENTITIES, keyframe, entity=True)
            for _ in range(event_count):
                event_type, game_time = frame.unpack(EVENT_HEADER)
                if not 0 <= game_time <= stamp:
                    raise ReplayError("Invalid event time")
                if event_type == 1:
                    attacker, target, inflictor, mod, health, armor = frame.unpack(DAMAGE)
                    if (not 0 <= attacker < 1024 or not 0 <= target < MAX_PLAYERS or
                            not 0 <= inflictor < 1024 or not 0 <= mod <= 255 or
                            health < 0 or armor < 0 or health + armor == 0):
                        raise ReplayError("Invalid damage event")
                    damage_by_mod[mod] += 1
                    damage_events += 1
                    health_damage += health
                    armor_damage += armor
                elif event_type == 2:
                    client, weapon, x, y, z, reserved = frame.unpack(SHOT)
                    if (not 0 <= client < MAX_PLAYERS or not 1 <= weapon <= 13 or reserved or
                            not all(map(math.isfinite, (x, y, z)))):
                        raise ReplayError("Invalid shot event")
                    shots_by_weapon[weapon] += 1
                elif event_type == 3:
                    client, award, count, r0, r1, r2 = frame.unpack(DAMAGE)
                    if not 0 <= client < MAX_PLAYERS or not 0 <= award < 30 or not 1 <= count <= 255 or any((r0, r1, r2)):
                        raise ReplayError("Invalid award event")
                    awards_by_type[award] += count
                else:
                    raise ReplayError("Unknown event kind")
            if frame.offset != len(payload):
                raise ReplayError("Unexpected bytes after snapshot")
            frame_count += 1
            players_seen.update(players)
            projectile_slots.update(slot for slot, ent in entities.items() if ent[1] == ET_MISSILE)
            position_changes += sum(slot in previous_positions and previous_positions[slot] != ps[5:8]
                                    for slot, ps in players.items())
            player_peak = max(player_peak, len(players))
            entity_peak = max(entity_peak, len(entities))

    if not complete and not allow_incomplete:
        raise ReplayError("Replay has no completion marker")
    highlight = (read_highlight(configs[HIGHLIGHT_CONFIG], allow_round_end=True)
                 if HIGHLIGHT_CONFIG in configs else None)
    if highlight and not first_time <= highlight["start"] < highlight["end"] <= previous_time:
        raise ReplayError("Highlight lies outside the recorded timeline")
    return {
        "highlight": highlight,
        "highlight_queue": [
            cut for cut in read_highlight_queue(configs.get(HIGHLIGHT_QUEUE_CONFIG, b""))
            if first_time <= cut["start"] < cut["end"] <= previous_time
        ],
        "awards_by_type": dict(awards_by_type),
        "sha256": sha.hexdigest(),
        "bytes": length,
        "protocol": protocol,
        "gametype": gametype,
        "map": map_name.decode("ascii"),
        "map_checksum": f"{checksum:08x}",
        "archive_match": match,
        "entity_words": entity_words,
        "player_words": player_words,
        "first_server_time": first_time,
        "last_server_time": previous_time,
        "complete": complete and (not partial or allow_sealed_partial),
        "frames": frame_count,
        "checkpoints": checkpoints,
        "players_seen": sorted(players_seen),
        "peak_players": player_peak,
        "peak_entities": entity_peak,
        "changed_player_positions": position_changes,
        "projectile_slots": sorted(projectile_slots),
        "damage_events": damage_events,
        "damage_by_mod": dict(sorted(damage_by_mod.items())),
        "shot_events": sum(shots_by_weapon.values()),
        "shots_by_weapon": dict(sorted(shots_by_weapon.items())),
        "health_damage": health_damage,
        "armor_damage": armor_damage,
    }


MAX_HIGHLIGHT_BYTES = 8 * 1024 * 1024
HIGHLIGHT_AUDIO_PREROLL = 2500
HIGHLIGHT_AUDIO_POSTROLL = 3500


def extract_highlight(path, destination):
    """Export the selected interval and its decoder checkpoint for offline playback."""
    if destination.suffix != ".ovareplay":
        raise ReplayError("The highlight destination must end in .ovareplay")
    before = path.stat()
    result = inspect(path)
    highlight = result["highlight"]
    if highlight is None:
        raise ReplayError("The completed replay has no selected highlight")
    checkpoint = result["checkpoints"][0]
    for key in result["checkpoints"]:
        if key["server_time"] > highlight["start"] - HIGHLIGHT_AUDIO_PREROLL:
            break
        checkpoint = key
    last_frame = min(result["last_server_time"], highlight["end"] + HIGHLIGHT_AUDIO_POSTROLL)
    fields = ("kind", "attacker", "victim", "start", "impact", "end", "score")
    if "metric" in highlight:
        fields += ("metric",)
    if "finish_mod" in highlight:
        fields += ("finish_mod",)
    selected = " ".join(str(highlight[name]) for name in fields).encode("ascii")

    with path.open("rb") as source:
        current = os.fstat(source.fileno())
        if (not os.path.samestat(before, current) or before.st_size != current.st_size
                or before.st_mtime_ns != current.st_mtime_ns):
            raise ReplayError("Replay changed during validation")
        output = bytearray(source.read(METADATA.size))
        source.seek(checkpoint["offset"])
        count = 0
        while True:
            header = source.read(CHUNK.size)
            if len(header) != CHUNK.size:
                raise ReplayError("Truncated highlight chunk")
            kind, timestamp, size, crc = CHUNK.unpack(header)
            if kind not in (b"KEYF", b"DELT") or not FRAME.size <= size <= MAX_PAYLOAD:
                raise ReplayError("Invalid highlight snapshot")
            if len(output) + size + len(selected) + 2 * CHUNK.size + 8 > MAX_HIGHLIGHT_BYTES:
                raise ReplayError("Highlight exceeds the clip size limit")
            payload = source.read(size)
            if len(payload) != size or zlib.crc32(payload) != crc:
                raise ReplayError("Invalid highlight snapshot checksum")
            count += 1
            if timestamp < last_frame:
                output.extend(header + payload)
                continue
            frame = FrameReader(payload)
            nc = FRAME.unpack_from(payload)[0]
            insert_at = None
            found = False
            for _ in range(nc):
                begin = frame.offset
                index, length = frame.unpack(CONFIG)
                frame.take(length)
                if index == HIGHLIGHT_CONFIG:
                    if payload[begin + CONFIG.size:frame.offset] != selected:
                        raise ReplayError("Conflicting highlight selection")
                    found = True
                elif index > HIGHLIGHT_CONFIG and insert_at is None:
                    insert_at = begin
            if not found:
                entry = CONFIG.pack(HIGHLIGHT_CONFIG, len(selected)) + selected
                if len(payload) + len(entry) > MAX_PAYLOAD or frame.offset - FRAME.size + len(entry) > MAX_CONFIG:
                    raise ReplayError("Highlight metadata exceeds snapshot capacity")
                insert_at = frame.offset if insert_at is None else insert_at
                payload = U16.pack(nc + 1) + payload[2:insert_at] + entry + payload[insert_at:]
            output.extend(CHUNK.pack(kind, timestamp, len(payload), zlib.crc32(payload)) + payload)
            break

    completion = U32.pack(count)
    output.extend(CHUNK.pack(b"DONE", timestamp, len(completion), zlib.crc32(completion)) + completion)
    with destination.open("xb") as stream:
        stream.write(output)
    return {"file": str(destination), "sha256": hashlib.sha256(output).hexdigest(),
            "bytes": len(output), "frames": count, "highlight": highlight}


def recover_publication(path):
    """Publish a sealed replay with the dedicated server stopped."""
    match = re.fullmatch(r"[0-9]+-[0-9]+-[0-9]+-([0-9]+)\.ovareplay\.partial", path.name)
    if match is None:
        raise ReplayError("Expected a server-named .ovareplay.partial file")
    if path.is_symlink() or not path.is_file():
        raise ReplayError("Expected a regular replay file")
    before = path.stat()
    result = inspect(path, allow_sealed_partial=True)
    match_id = int(match[1])
    if not result["complete"] or result["archive_match"] != match_id:
        raise ReplayError("Replay completion or archive identity did not verify")

    target = path.with_suffix("")
    with path.open("r+b") as stream:
        current = os.fstat(stream.fileno())
        if (current.st_dev, current.st_ino, current.st_size, current.st_mtime_ns) != (
                before.st_dev, before.st_ino, before.st_size, before.st_mtime_ns):
            raise ReplayError("Replay changed during validation")
        os.fsync(stream.fileno())
        try:
            os.link(path, target)
        except FileExistsError:
            if target.is_symlink() or not os.path.samestat(current, target.stat()):
                raise ReplayError("Publication target already exists") from None
        if os.name != "nt":
            fd = os.open(path.parent, os.O_RDONLY | os.O_DIRECTORY)
            try:
                os.fsync(fd)
            finally:
                os.close(fd)

    result["published_file"] = target.name
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--allow-incomplete", action="store_true")
    mode.add_argument("--recover-publication", action="store_true",
                      help="Validate and publish a sealed partial with the dedicated server stopped")
    mode.add_argument("--extract-highlight", type=Path, metavar="OUTPUT",
                      help="Export the selected highlight with its nearest decoder checkpoint")
    args = parser.parse_args()
    try:
        if args.extract_highlight:
            result = extract_highlight(args.file, args.extract_highlight)
        elif args.recover_publication:
            result = recover_publication(args.file)
        else:
            result = inspect(args.file, allow_incomplete=args.allow_incomplete)
    except (OSError, ReplayError) as error:
        parser.exit(1, f"{error}\n")
    print(json.dumps(result, indent=2))
