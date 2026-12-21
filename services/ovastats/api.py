"""Loopback OVAStats API for authoritative match archives and replay metadata."""

import argparse
from contextlib import closing
from hashlib import sha256
from hmac import compare_digest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from itertools import groupby
import json
import os
from pathlib import Path
import re
from secrets import token_hex
import sqlite3
from tempfile import NamedTemporaryFile
from threading import BoundedSemaphore, Lock
from time import monotonic
from urllib.parse import parse_qs, urlsplit

MAX_RECORD = 6144
MAX_BATCH = 64
MAX_SEQUENCE = 16384
MAX_REPLAY_BYTES = 1024 ** 3
MATCH_MODES = ("vamp", "classic", "race", "other")
SERVER_ID = re.compile(r"[a-z0-9][a-z0-9-]{0,47}\Z")
REPLAY_MAP = re.compile(r"[A-Za-z0-9_-]+(?:/[A-Za-z0-9_-]+)*\Z")
DIGEST = re.compile(r"[0-9a-f]{64}\Z")
TRAILER = re.compile(rb',"sha256":"([0-9a-f]{64})"}\Z')
KINDS = {
    "match_start", "top10_before", "membership", "round_start", "round_player",
    "round_end", "balance_swap", "player_rank", "top10_after", "match_end", "match_abort", "score_phase",
    "race_finish",
}

SCHEMA = """
CREATE TABLE IF NOT EXISTS matches (
    server TEXT NOT NULL,
    id INTEGER NOT NULL,
    map TEXT NOT NULL,
    profile TEXT NOT NULL,
    rule_hash TEXT NOT NULL,
    started INTEGER NOT NULL,
    mode TEXT,
    status TEXT NOT NULL DEFAULT 'open',
    sequence INTEGER NOT NULL DEFAULT 0,
    sha TEXT NOT NULL DEFAULT '',
    PRIMARY KEY (server,id)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS events (
    server TEXT NOT NULL,
    match_id INTEGER NOT NULL,
    sequence INTEGER NOT NULL,
    sha TEXT NOT NULL,
    kind TEXT NOT NULL,
    payload TEXT NOT NULL,
    PRIMARY KEY (server,match_id,sequence),
    FOREIGN KEY (server,match_id) REFERENCES matches(server,id)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS replays (
    server TEXT NOT NULL,
    match_id INTEGER NOT NULL,
    metadata TEXT NOT NULL,
    PRIMARY KEY (server,match_id),
    FOREIGN KEY (server,match_id) REFERENCES matches(server,id)
) WITHOUT ROWID;
CREATE INDEX IF NOT EXISTS matches_latest ON matches(status,started DESC,server,id);
CREATE INDEX IF NOT EXISTS matches_profile ON matches(server,profile,status,id DESC);
CREATE INDEX IF NOT EXISTS events_kind ON events(server,match_id,kind,sequence);
CREATE INDEX IF NOT EXISTS events_identity
    ON events(server,json_extract(payload,'$.identityHash'),match_id)
    WHERE kind='membership';
CREATE INDEX IF NOT EXISTS events_race_route
    ON events(server,json_extract(payload,'$.mapChecksum'),json_extract(payload,'$.movementHash'),
              json_extract(payload,'$.entityOverrideHash'),
              json_extract(payload,'$.route'),json_extract(payload,'$.elapsedMsec'))
    WHERE kind='race_finish';
"""


class ApiError(ValueError):
    def __init__(self, status, message):
        super().__init__(message)
        self.status = status


def unique_object(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("Duplicate JSON field")
    return result


def invalid_constant(_):
    raise ValueError("Non-finite JSON number")


def valid_text(value, maximum):
    return isinstance(value, str) and 0 < len(value) <= maximum and value.isprintable()


def integer(value, lower=0, upper=2147483647):
    return type(value) is int and lower <= value <= upper


def is_digest(value):
    return isinstance(value, str) and bool(DIGEST.fullmatch(value))


def event_payload(kind, data, match_id):
    if kind == "match_start":
        return (integer(data.get("matchId"), 1) and data["matchId"] == match_id
                and ("mode" not in data or data["mode"] in MATCH_MODES)
                and valid_text(data.get("map"), 127) and valid_text(data.get("rankProfile"), 399)
                and (data.get("ruleHash") == "" or is_digest(data.get("ruleHash")))
                and integer(data.get("clockSince2000UTC")))
    if kind == "membership":
        return (integer(data.get("player"), 1, 256) and is_digest(data.get("identityHash"))
                and type(data.get("durableIdentity")) is bool and isinstance(data.get("name"), str)
                and len(data["name"]) <= 160)
    if kind in ("round_player", "score_phase"):
        if kind == "round_player" and not integer(data.get("round"), 1, MAX_SEQUENCE):
            return False
        if kind == "score_phase" and not (
            data.get("reason") in ("spectator", "team_change", "balance", "disconnect", "match_end")
            and integer(data.get("team"), 1, 2) and integer(data.get("nextTeam"), 0, 4)
            and integer(data.get("start")) and integer(data.get("end"), data["start"])
            and integer(data.get("score"), -2147483648)
            and all(integer(data.get(key)) for key in ("assists", "damageReceived"))
        ):
            return False
        if not (integer(data.get("player"), 1, 256)
                and all(integer(data.get(key)) for key in ("damage", "kills", "deaths", "shots", "hits"))):
            return False
        weapons = data.get("weapons")
        return isinstance(weapons, list) and len(weapons) <= 64 and all(
            isinstance(weapon, dict) and integer(weapon.get("weapon"), 1, 64)
            and all(integer(weapon.get(key)) for key in ("damage", "shots", "hits"))
            for weapon in weapons)
    if kind == "race_finish":
        return (integer(data.get("player"), 1, 256) and integer(data.get("route"), 0, 127)
                and integer(data.get("elapsedMsec"), 1, 86400000) and integer(data.get("time"))
                and integer(data.get("mapChecksum"), -2147483648) and is_digest(data.get("movementHash"))
                and (data.get("entityOverrideHash") == "" or is_digest(data.get("entityOverrideHash"))))
    if kind == "balance_swap":
        pair = data.get("players")
        return (integer(data.get("afterRound"), 0, MAX_SEQUENCE) and integer(data.get("time"))
                and isinstance(pair, list) and len(pair) == 2 and pair[0] != pair[1]
                and all(integer(player, 1, 256) for player in pair))
    if kind == "player_rank":
        return (integer(data.get("player"), 1, 256) and type(data.get("rated")) is bool
                and (not data["rated"] or integer(data.get("rankAfter"), 100, 3000))
                and all(data.get(key) is None or integer(data[key], -2147483648)
                        for key in ("rankBefore", "rankAfter")))
    if kind in ("match_end", "match_abort"):
        return (data.get("complete") is (kind == "match_end")
                and ("rankEligible" not in data or type(data["rankEligible"]) is bool)
                and ("matchId" not in data or integer(data["matchId"],1) and data["matchId"] == match_id)
                and integer(data.get("redScore"), -2147483648)
                and integer(data.get("blueScore"), -2147483648))
    return True


def decode_event(line, match_id):
    suffix = TRAILER.search(line)
    if not suffix or len(line) >= MAX_RECORD:
        raise ApiError(400, "Malformed archive record")
    digest = sha256(line[:suffix.start()] + b"}").hexdigest()
    if not compare_digest(suffix.group(1).decode("ascii"), digest):
        raise ApiError(400, "Archive record checksum mismatch")
    try:
        event = json.loads(line.decode("utf-8"), object_pairs_hook=unique_object,
                           parse_constant=invalid_constant)
    except (ValueError, RecursionError) as error:
        raise ApiError(400, "Invalid archive JSON") from error
    if not isinstance(event, dict) or set(event) != {"schema", "sequence", "kind", "previous", "data", "sha256"}:
        raise ApiError(400, "Invalid archive record fields")
    sequence, kind, previous, data = (event[k] for k in ("sequence", "kind", "previous", "data"))
    if (type(event["schema"]) is not int or event["schema"] != 1
            or not integer(sequence, 1, MAX_SEQUENCE) or not isinstance(kind, str) or kind not in KINDS
            or (sequence == 1 and (previous != "" or kind != "match_start"))
            or (sequence > 1 and (not is_digest(previous) or kind == "match_start"))
            or not isinstance(data, dict) or not event_payload(kind, data, match_id)):
        raise ApiError(400, "Invalid v1 archive event")
    return event


def open_db(path):
    connection = sqlite3.connect(path, timeout=2)
    connection.row_factory = sqlite3.Row
    connection.execute("PRAGMA foreign_keys=ON")
    return connection


def initialize_db(db):
    db.executescript(SCHEMA)
    # Serialize the column check and migration across service starts.
    with db:
        db.execute("BEGIN IMMEDIATE")
        if not any(column["name"] == "mode" for column in db.execute("PRAGMA table_info(matches)")):
            db.execute("ALTER TABLE matches ADD COLUMN mode TEXT")
        db.execute("CREATE INDEX IF NOT EXISTS events_match_kind ON events(server,match_id,kind,sequence)")
        db.execute("CREATE INDEX IF NOT EXISTS matches_mode_recent "
                   "ON matches(mode,status,started DESC,server,id DESC)")


def match_progress(db, server, match_id):
    row = db.execute("SELECT sequence,sha,status FROM matches WHERE server=? AND id=?",
                     (server, match_id)).fetchone()
    return dict(row) if row else {"sequence": 0, "sha": "", "status": "missing"}


def validate_participant(db, server, match_id, kind, data):
    # A participant number survives reconnects. A changed identity needs a new number.
    if kind not in ("membership", "round_player", "score_phase", "player_rank", "balance_swap"):
        return
    players = data["players"] if kind == "balance_swap" else [data["player"]]
    for player in players:
        row = db.execute("""
            SELECT payload FROM events WHERE server=? AND match_id=? AND kind='membership'
            AND json_extract(payload,'$.player')=? ORDER BY sequence LIMIT 1
            """, (server, match_id, player)).fetchone()
        if not row:
            if kind == "membership":
                continue
            raise ApiError(409, "Unknown participant")
        original = json.loads(row["payload"])
        if kind == "membership":
            if any(data[k] != original[k] for k in ("identityHash","durableIdentity")):
                raise ApiError(409, "Participant identity changed")
        if kind == "player_rank":
            if data["rated"] and not original["durableIdentity"]:
                raise ApiError(409, "Session-only participant cannot be ranked")
            duplicate = db.execute("""
                SELECT 1 FROM events WHERE server=? AND match_id=? AND kind='player_rank'
                AND json_extract(payload,'$.player')=? LIMIT 1
                """, (server, match_id, player)).fetchone()
            if duplicate:
                raise ApiError(409, "Duplicate player ranking")


def ingest(db, server, match_id, events):
    with db:
        db.execute("BEGIN IMMEDIATE")
        progress = match_progress(db, server, match_id)
        sequence, previous, status = (progress[key] for key in ("sequence", "sha", "status"))
        for event in events:
            number, digest, kind, data = (event[key] for key in ("sequence", "sha256", "kind", "data"))
            if number <= sequence:
                existing = db.execute("SELECT sha FROM events WHERE server=? AND match_id=? AND sequence=?",
                                      (server, match_id, number)).fetchone()
                if existing is None or existing["sha"] != digest:
                    raise ApiError(409, "Event ID already has different content")
                continue
            if number != sequence + 1 or event["previous"] != previous or status in ("complete", "aborted"):
                raise ApiError(409, "Archive is closed or the event chain has a gap")
            validate_participant(db, server, match_id, kind, data)
            if kind == "match_end" and data.get("rankEligible") is False:
                rated = db.execute("""SELECT 1 FROM events WHERE server=? AND match_id=?
                        AND kind='player_rank' AND json_extract(payload,'$.rated')=1 LIMIT 1""",
                        (server,match_id)).fetchone()
                if rated:
                    raise ApiError(409, "Unranked match contains a rated result")
            if kind == "match_start":
                db.execute("INSERT INTO matches(server,id,map,profile,rule_hash,started,mode) VALUES(?,?,?,?,?,?,?)",
                           (server, match_id, data["map"], data["rankProfile"], data["ruleHash"],
                            data["clockSince2000UTC"], data.get("mode")))
                status = "open"
            if kind == "race_finish":
                participant = db.execute("""
                    SELECT 1 FROM matches AS m JOIN events AS p
                        ON p.server=m.server AND p.match_id=m.id
                    WHERE m.server=? AND m.id=? AND m.mode='race' AND p.kind='membership'
                        AND json_extract(p.payload,'$.player')=? LIMIT 1
                    """, (server, match_id, data["player"])).fetchone()
                if participant is None:
                    raise ApiError(409, "Race finish must reference a Race session participant")
            db.execute("INSERT INTO events VALUES(?,?,?,?,?,?)",
                       (server, match_id, number, digest, kind, json.dumps(data, separators=(",", ":"))))
            sequence, previous = number, digest
            if kind in ("match_end", "match_abort"):
                status = "complete" if kind == "match_end" else "aborted"
        db.execute("UPDATE matches SET sequence=?,sha=?,status=? WHERE server=? AND id=?",
                   (sequence, previous, status, server, match_id))
    return {"sequence": sequence, "sha": previous, "status": status}


def associate_replay(db, server, match_id, replay):
    fields = {"format", "sha256", "bytes", "frames", "map", "map_checksum", "duration_msec"}
    if (not isinstance(replay, dict) or replay.keys() != fields or replay["format"] != "OVAREP02"
            or not is_digest(replay["sha256"]) or not valid_text(replay["map"], 63)
            or not REPLAY_MAP.fullmatch(replay["map"])
            or not isinstance(replay["map_checksum"], str) or not re.fullmatch("[0-9a-f]{8}", replay["map_checksum"])
            or not integer(replay["bytes"], 144, MAX_REPLAY_BYTES)
            or not integer(replay["frames"], 1, (replay["bytes"] - 116) // 28)
            or not integer(replay["duration_msec"])):
        raise ApiError(400, "Invalid replay metadata")
    metadata = json.dumps(replay, sort_keys=True, separators=(",", ":"))
    with db:
        db.execute("BEGIN IMMEDIATE")
        match = db.execute("SELECT map,status FROM matches WHERE server=? AND id=?", (server, match_id)).fetchone()
        if match is None or match["status"] != "complete" or match["map"] != replay["map"]:
            raise ApiError(409, "Replay must match a completed archive")
        current = db.execute("SELECT metadata FROM replays WHERE server=? AND match_id=?",
                             (server, match_id)).fetchone()
        if current is None:
            db.execute("INSERT INTO replays VALUES(?,?,?)", (server, match_id, metadata))
        elif current["metadata"] != metadata:
            raise ApiError(409, "Match already has a different replay")
    return {"replay": replay}


def recent_matches(db, limit, mode=None):
    mode_clause = "" if mode is None else " AND mode=?"
    params = (limit,) if mode is None else (mode, limit)
    return [dict(row) for row in db.execute(
        "SELECT server,id,map,profile,rule_hash,started,mode FROM matches "
        "WHERE status='complete'" + mode_clause + " ORDER BY started DESC,server,id DESC LIMIT ?", params)]


def match_replay(db, server, match_id):
    row = db.execute("""SELECT r.metadata FROM replays AS r
        JOIN matches AS m ON m.server=r.server AND m.id=r.match_id
        WHERE r.server=? AND r.match_id=? AND m.status='complete'""",
                     (server, match_id)).fetchone()
    if row is None:
        raise ApiError(404, "No replay for this match")
    return {"server": server, "id": match_id, "replay": json.loads(row["metadata"])}


def completed_match(db, server, match_id):
    match = db.execute("SELECT map,profile,rule_hash,started,sequence,mode FROM matches "
                       "WHERE server=? AND id=? AND status='complete'", (server, match_id)).fetchone()
    if not match:
        raise ApiError(404, "Completed match not found")
    return dict(match)


def match_replay_metadata(db, server, match_id):
    replay = db.execute("SELECT metadata FROM replays WHERE server=? AND match_id=?",
                        (server, match_id)).fetchone()
    return json.loads(replay["metadata"]) if replay else None


def match_detail(db, server, match_id, after):
    match = completed_match(db, server, match_id)
    rows = db.execute("SELECT sequence,kind,payload,sha FROM events "
                      "WHERE server=? AND match_id=? AND sequence>? ORDER BY sequence LIMIT ?",
                      (server, match_id, after, MAX_BATCH)).fetchall()
    return {"server": server, "id": match_id, **match,
            "replay": match_replay_metadata(db, server, match_id), "events": [
        {"sequence": row["sequence"], "kind": row["kind"], "sha256": row["sha"],
         "data": json.loads(row["payload"])} for row in rows]}


def display_name(value):
    decoded = value.encode("latin-1", errors="replace").decode("utf-8", errors="replace")
    return "".join(character if character.isprintable() else " " for character in decoded)


def player_match_stats(events, *, detail=False):
    totals = dict.fromkeys(("damage", "kills", "deaths", "shots", "hits"), 0)
    phase_totals = dict.fromkeys(("assists", "damageReceived"), 0)
    weapons = {}
    rating = None
    phases = []
    race_finishes = []
    phase_count = race_count = 0
    for kind, data in events:
        if kind == "race_finish":
            race_count += 1
            if detail:
                race_finishes.append(data)
        elif kind == "player_rank":
            rating = {key: data.get(key) for key in ("rankBefore", "rankAfter", "rated")}
        elif kind == "score_phase":
            phase_count += 1
            if detail:
                phases.append(data)
            for key in phase_totals:
                phase_totals[key] += data[key]
        else:
            for key in totals:
                totals[key] += data[key]
            for weapon in data["weapons"]:
                counts = weapons.setdefault(weapon["weapon"], dict.fromkeys(("damage", "shots", "hits"), 0))
                for key in counts:
                    counts[key] += weapon[key]
    if not phase_count:
        phase_totals = dict.fromkeys(phase_totals)
    result = {**totals, **phase_totals, "rating": rating,
              "accuracy": totals["hits"] / totals["shots"] if totals["shots"] else None,
              "weapons": [{"weapon": key, **counts} for key, counts in sorted(weapons.items())]}
    if detail:
        result.update(scorePhases=phases, raceFinishes=race_finishes)
    else:
        result.update(raceAttempts=race_count)
    return result


def match_scoreboard(db, server, match_id, after, limit):
    match = completed_match(db, server, match_id)
    end = db.execute("SELECT payload FROM events WHERE server=? AND match_id=? AND sequence=? "
                     "AND kind='match_end'", (server, match_id, match["sequence"])).fetchone()
    if end is None:
        raise ApiError(503, "Completed match score is unavailable")
    result = json.loads(end["payload"])
    members = db.execute("""
        WITH latest AS (
            SELECT json_extract(payload,'$.player') AS player, max(sequence) AS sequence
            FROM events WHERE server=? AND match_id=? AND kind='membership'
                AND json_extract(payload,'$.player')>?
            GROUP BY player ORDER BY player LIMIT ?
        )
        SELECT latest.player, m.payload FROM latest JOIN events AS m
            ON m.server=? AND m.match_id=? AND m.sequence=latest.sequence
        ORDER BY latest.player
        """, (server, match_id, after, limit + 1, server, match_id)).fetchall()
    page = members[:limit]
    summaries = {}
    if page:
        # IDs belong to archived participants, including earlier occupants
        # of live client slots. Scan the page's records once.
        ids = [member["player"] for member in page]
        placeholders = ",".join("?" for _ in ids)
        rows = db.execute(
            "SELECT kind,payload,json_extract(payload,'$.player') AS player FROM events "
            "WHERE server=? AND match_id=? AND kind IN ('round_player','player_rank','score_phase','race_finish') "
            f"AND json_extract(payload,'$.player') IN ({placeholders}) ORDER BY player, sequence",
            (server, match_id, *ids),
        )
        for player, events in groupby(rows, key=lambda row: row["player"]):
            summaries[player] = player_match_stats(
                (row["kind"], json.loads(row["payload"])) for row in events)

    players = []
    for member in page:
        player = member["player"]
        data = json.loads(member["payload"])
        identity = data["identityHash"] if data["durableIdentity"] else None
        summary = summaries.get(player) or player_match_stats(())
        players.append({"player": player, "name": display_name(data["name"]), "identity": identity, **summary})
    return {"server": server, "id": match_id, **match, "redScore": result["redScore"],
            "blueScore": result["blueScore"], "replay": match_replay_metadata(db, server, match_id),
            "players": players, "nextAfter": page[-1]["player"] if len(members) > limit else None}


def player_history(db, server, identity, limit, mode=None, *, detail=True):
    matches = db.execute("""
        SELECT m.id,m.map,m.profile,m.started,m.mode,json_extract(p.payload,'$.player') AS player,
               json_extract(p.payload,'$.name') AS name
        FROM events AS p JOIN matches AS m ON m.server=p.server AND m.id=p.match_id
        WHERE p.server=? AND p.kind='membership' AND m.status='complete'
          AND json_extract(p.payload,'$.identityHash')=?
          AND json_extract(p.payload,'$.durableIdentity')=1
          AND p.sequence=(SELECT max(p2.sequence) FROM events AS p2
              WHERE p2.server=p.server AND p2.match_id=p.match_id AND p2.kind='membership'
                AND json_extract(p2.payload,'$.identityHash')=?
                AND json_extract(p2.payload,'$.durableIdentity')=1)
          AND (? IS NULL OR m.mode=?)
        ORDER BY m.started DESC,m.id DESC LIMIT ?
        """, (server, identity, identity, mode, mode, limit)).fetchall()
    history = []
    for match in matches:
        values = dict(match)
        player = values.pop("player")
        values["name"] = display_name(values["name"])
        rows = db.execute("""
            SELECT kind,payload FROM events WHERE server=? AND match_id=?
                AND kind IN ('round_player','player_rank','score_phase','race_finish')
                AND json_extract(payload,'$.player')=?
            ORDER BY sequence
            """, (server, match["id"], player))
        events = ((row["kind"], json.loads(row["payload"])) for row in rows)
        history.append({**values, **player_match_stats(events, detail=detail)})
    return history


def race_courses(db, server, limit, match_id=None):
    scope = "" if match_id is None else " AND f.match_id=?"
    params = (server, limit) if match_id is None else (server, match_id, limit)
    rows = db.execute("""
        SELECT m.map, json_extract(f.payload,'$.mapChecksum') AS map_checksum,
               json_extract(f.payload,'$.movementHash') AS movement_hash,
               json_extract(f.payload,'$.entityOverrideHash') AS entity_override_hash,
               json_extract(f.payload,'$.route') AS route
        FROM events AS f JOIN matches AS m ON m.server=f.server AND m.id=f.match_id
        WHERE f.server=? AND m.status='complete' AND m.mode='race' AND f.kind='race_finish'
        """ + scope + """
        GROUP BY m.map,map_checksum,movement_hash,entity_override_hash,route
        ORDER BY max(m.started) DESC,m.map,map_checksum,movement_hash,entity_override_hash,route
        LIMIT ?
        """, params)
    return [dict(row) for row in rows]


def race_leaderboard(db, server, checksum, movement_hash, override_hash, route, limit):
    rows = db.execute("""
        WITH finishes AS (
            SELECT f.match_id, f.sequence, m.map,
                   json_extract(f.payload,'$.elapsedMsec') AS elapsed_msec,
                   json_extract(p.payload,'$.identityHash') AS identity,
                   json_extract(p.payload,'$.name') AS name
            FROM events AS f JOIN matches AS m ON m.server=f.server AND m.id=f.match_id
            JOIN events AS p ON p.server=f.server AND p.match_id=f.match_id
              AND p.kind='membership' AND p.sequence=(
                  SELECT max(before.sequence) FROM events AS before
                  WHERE before.server=f.server AND before.match_id=f.match_id AND before.kind='membership'
                    AND before.sequence<f.sequence
                    AND json_extract(before.payload,'$.player')=json_extract(f.payload,'$.player'))
            WHERE f.server=? AND m.status='complete' AND m.mode='race' AND f.kind='race_finish'
              AND json_extract(f.payload,'$.mapChecksum')=?
              AND json_extract(f.payload,'$.movementHash')=? AND json_extract(f.payload,'$.entityOverrideHash')=?
              AND json_extract(f.payload,'$.route')=?
              AND json_extract(p.payload,'$.durableIdentity')=1
        ), fastest AS (
            SELECT *, row_number() OVER (PARTITION BY identity ORDER BY elapsed_msec,match_id,sequence) AS place
            FROM finishes
        )
        SELECT match_id,sequence,map,elapsed_msec,identity,name FROM fastest WHERE place=1
        ORDER BY elapsed_msec,identity LIMIT ?
        """, (server, checksum, movement_hash, override_hash, route, limit))
    return [{**dict(row), "name": display_name(row["name"])} for row in rows]


def leaderboard(db, server, profile, rule_hash, limit, mode=None):
    rows = db.execute("""
        WITH ranked AS (
            SELECT json_extract(p.payload,'$.identityHash') AS identity,
                   json_extract(p.payload,'$.name') AS name,
                   json_extract(r.payload,'$.rankAfter') AS rating,
                   r.match_id AS match_id,
                   row_number() OVER (PARTITION BY json_extract(p.payload,'$.identityHash')
                                      ORDER BY r.match_id DESC, r.sequence DESC) AS newest
            FROM matches AS m JOIN events AS r ON r.server=m.server AND r.match_id=m.id
            JOIN events AS p ON p.server=r.server AND p.match_id=r.match_id AND p.kind='membership'
              AND json_extract(p.payload,'$.player')=json_extract(r.payload,'$.player')
            WHERE m.server=? AND m.profile=? AND m.rule_hash=? AND m.status='complete'
              AND (? IS NULL OR m.mode=?)
              AND r.kind='player_rank' AND json_extract(r.payload,'$.rated')=1
              AND json_extract(r.payload,'$.rankAfter') BETWEEN 100 AND 3000
              AND NOT EXISTS (SELECT 1 FROM events AS bad WHERE bad.server=m.server
                  AND bad.match_id=m.id AND bad.kind='match_end'
                  AND json_extract(bad.payload,'$.rankEligible')=0)
              AND json_extract(r.payload,'$.rankAfter') IS NOT NULL
              AND json_extract(p.payload,'$.durableIdentity')=1
              AND p.sequence=(SELECT max(p2.sequence) FROM events AS p2
                  WHERE p2.server=p.server AND p2.match_id=p.match_id AND p2.kind='membership'
                    AND json_extract(p2.payload,'$.player')=json_extract(p.payload,'$.player'))
        )
        SELECT identity,name,rating,match_id FROM ranked WHERE newest=1
        ORDER BY rating DESC,identity LIMIT ?
        """, (server, profile, rule_hash, mode, mode, limit))
    return [{**dict(row), "name": display_name(row["name"])} for row in rows]


class StatsServer(ThreadingHTTPServer):
    daemon_threads = True
    request_queue_size = 32

    def __init__(self, address, database, credentials):
        self.database = database
        # A restarted API may be serving a restored archive database.
        self.instance = token_hex(16)
        self.writers = credentials["writers"]
        self.reader = credentials.get("read_token_sha256")
        self.public_read = credentials.get("public_read") is True
        self.slots = BoundedSemaphore(16)
        self.limits = {}
        self.rate_lock = Lock()
        super().__init__(address, Handler)

    def get_request(self):
        sock, address = super().get_request()
        sock.settimeout(5)
        return sock, address

    def process_request(self, request, address):
        if not self.slots.acquire(blocking=False):
            self.shutdown_request(request)
            return
        try:
            super().process_request(request, address)
        except BaseException:
            self.slots.release()
            raise

    def process_request_thread(self, request, address):
        try:
            super().process_request_thread(request, address)
        finally:
            self.slots.release()

    def allow(self, client):
        minute = int(monotonic()) // 60
        with self.rate_lock:
            window, count = self.limits.get(client, (minute, 0))
            count = count + 1 if minute == window else 1
            self.limits[client] = (minute, count)
        return count <= 300


def requested_mode(args):
    values = args.get("mode")
    if values is None:
        return None
    if len(values) != 1 or values[0] not in MATCH_MODES:
        raise ApiError(400, "Invalid match mode")
    return values[0]


def bounded_number(raw, maximum, minimum=0):
    if not re.fullmatch(r"[0-9]{1,10}", raw) or not minimum <= int(raw) <= maximum:
        raise ApiError(400, "Invalid numeric argument")
    return int(raw)


class Handler(BaseHTTPRequestHandler):
    server_version = "OVAStats/1"
    sys_version = ""

    def log_message(self, *_):
        return

    def respond(self, status, data):
        payload = json.dumps(data, ensure_ascii=True, separators=(",", ":")).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(payload)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("OVAStats-Instance", self.server.instance)
        self.send_header("X-Content-Type-Options", "nosniff")
        self.end_headers()
        self.wfile.write(payload)

    def authorize(self, principal, expected):
        if expected is not None:
            if len(self.headers.get_all("Authorization", [])) != 1:
                raise ApiError(401, "Expected one credential")
            raw = self.headers.get("Authorization", "")
            token = raw.removeprefix("Bearer ")
            if token == raw or not re.fullmatch(r"[A-Za-z0-9_-]{43,128}", token):
                raise ApiError(401, "Bearer authentication required")
            if not compare_digest(sha256(token.encode("ascii")).hexdigest(), expected):
                raise ApiError(401, "Invalid credentials")
        if not self.server.allow(principal):
            raise ApiError(429, "Request rate exceeded")

    def fixed_body(self, content_type, limit):
        if self.headers.get("Transfer-Encoding") or self.headers.get_content_type() != content_type:
            raise ApiError(415, f"Expected fixed-length {content_type}")
        lengths = self.headers.get_all("Content-Length", [])
        if len(lengths) != 1:
            raise ApiError(411, "Content-Length required")
        length = bounded_number(lengths[0], limit, 1)
        body = self.rfile.read(length)
        if len(body) != length:
            raise ApiError(400, "Incomplete request body")
        return body

    def archive_request(self, db, verb, parts):
        if len(parts) not in (4, 5) or not SERVER_ID.fullmatch(parts[2]):
            raise ApiError(404, "Unknown ingestion route")
        server = parts[2]
        if server not in self.server.writers:
            raise ApiError(401, "Unknown writer")
        self.authorize(server, self.server.writers[server])
        if verb == "GET" and len(parts) == 4 and parts[3] == "instance":
            return {"instance": self.server.instance}
        match_id = bounded_number(parts[3], 2147483646, 1)
        if len(parts) == 5:
            if verb != "POST" or parts[4] != "replay":
                raise ApiError(404, "Unknown ingestion route")
            body = self.fixed_body("application/json", 1024)
            try:
                replay = json.loads(body.decode("utf-8"), object_pairs_hook=unique_object,
                                    parse_constant=invalid_constant)
            except (ValueError, RecursionError) as error:
                raise ApiError(400, "Invalid replay JSON") from error
            return associate_replay(db, server, match_id, replay)
        if verb == "GET":
            progress = match_progress(db, server, match_id)
            if progress["status"] == "complete":
                replay = match_replay_metadata(db, server, match_id)
                if replay is not None:
                    progress["replay_sha"] = replay["sha256"]
            return progress
        body = self.fixed_body("application/x-ndjson", MAX_BATCH * MAX_RECORD)
        if not body.endswith(b"\n"):
            raise ApiError(400, "Incomplete NDJSON batch")
        lines = body[:-1].split(b"\n", MAX_BATCH)
        if len(lines) > MAX_BATCH:
            raise ApiError(400, "Too many events in batch")
        events = [decode_event(line, match_id) for line in lines]
        if any(b["sequence"] != a["sequence"] + 1 for a, b in zip(events, events[1:])):
            raise ApiError(400, "Batch sequence must be contiguous")
        return ingest(db, server, match_id, events)

    def route(self, db, verb, target):
        parts = target.path.strip("/").split("/")
        if parts[:2] == ["v1", "ingest"]:
            return self.archive_request(db, verb, parts)
        if verb != "GET":
            raise ApiError(404, "Unknown route")
        if self.server.reader is None and not self.server.public_read:
            raise ApiError(403, "Reader access has not been enabled")
        self.authorize("@reader", self.server.reader)
        args = parse_qs(target.query, keep_blank_values=True, max_num_fields=5)
        if parts == ["v1", "servers"]:
            rows = db.execute("""
                SELECT server,count(*) AS completed_matches,max(started) AS latest_match
                FROM matches WHERE status='complete' GROUP BY server ORDER BY server LIMIT 128
                """)
            return {"servers": [dict(row) for row in rows]}
        if parts == ["v1", "matches"]:
            limit = bounded_number(args.get("limit", ["20"])[0], 100, 1)
            return {"matches": recent_matches(db, limit, requested_mode(args))}
        if parts[:2] == ["v1", "matches"] and len(parts) in (4, 5) and SERVER_ID.fullmatch(parts[2]):
            match_id = bounded_number(parts[3], 2147483646, 1)
            if len(parts) == 4:
                after = bounded_number(args.get("after", ["0"])[0], MAX_SEQUENCE)
                return match_detail(db, parts[2], match_id, after)
            if parts[4] == "replay":
                return match_replay(db, parts[2], match_id)
            if parts[4] == "scoreboard":
                if args.keys() - {"after", "limit"} or any(len(values) != 1 for values in args.values()):
                    raise ApiError(400, "Invalid scoreboard query")
                after = bounded_number(args.get("after", ["0"])[0], 256)
                limit = bounded_number(args.get("limit", ["24"])[0], 32, 1)
                return match_scoreboard(db, parts[2], match_id, after, limit)
        if len(parts) == 4 and parts[:2] == ["v1", "players"]:
            server, identity = parts[2:]
            if not (SERVER_ID.fullmatch(server) and is_digest(identity)):
                raise ApiError(400, "Invalid server or player identity")
            if args.keys() - {"limit", "mode", "view"} or any(len(values) != 1 for values in args.values()):
                raise ApiError(400, "Invalid player history query")
            limit = bounded_number(args.get("limit", ["10"])[0], 50, 1)
            view = args.get("view", ["detail"])[0]
            if view not in ("detail", "summary"):
                raise ApiError(400, "Invalid player history view")
            return {"server": server, "identity": identity,
                    "matches": player_history(db, server, identity, limit, requested_mode(args),
                                              detail=view == "detail")}
        if len(parts) == 4 and parts[:2] == ["v1", "race"] and parts[3] == "courses":
            if not SERVER_ID.fullmatch(parts[2]):
                raise ApiError(400, "Invalid server ID")
            if args.keys() - {"limit", "match"} or any(len(values) != 1 for values in args.values()):
                raise ApiError(400, "Invalid Race course query")
            match = None
            if "match" in args:
                match = bounded_number(args["match"][0], 2147483646, 1)
                if completed_match(db, parts[2], match)["mode"] != "race":
                    raise ApiError(404, "Completed Race session not found")
            limit = bounded_number(args.get("limit", ["20"])[0], 128 if match is not None else 100, 1)
            return {"courses": race_courses(db, parts[2], limit, match)}
        if len(parts) == 3 and parts[:2] == ["v1", "race"]:
            server = parts[2]
            if any(len(values) != 1 for values in args.values()):
                raise ApiError(400, "Duplicate Race query argument")
            checksum = args.get("mapChecksum", [""])[0]
            movement_hash = args.get("movementHash", [""])[0]
            override_hash = args.get("entityOverrideHash", [""])[0]
            if (not SERVER_ID.fullmatch(server) or not re.fullmatch(r"-?[0-9]{1,10}", checksum)
                    or not integer(int(checksum), -2147483648) or not is_digest(movement_hash)):
                raise ApiError(400, "Valid server, mapChecksum and movementHash required")
            if override_hash and not is_digest(override_hash):
                raise ApiError(400, "Invalid entity override hash")
            route = bounded_number(args.get("route", ["0"])[0], 127)
            limit = bounded_number(args.get("limit", ["20"])[0], 100, 1)
            return {"entries": race_leaderboard(db, server, int(checksum), movement_hash, override_hash, route, limit)}
        if parts == ["v1", "leaderboard"]:
            server, profile, rule_hash = (args.get(key, [""])[0] for key in ("server", "profile", "ruleHash"))
            if not (SERVER_ID.fullmatch(server) and valid_text(profile, 399) and is_digest(rule_hash)):
                raise ApiError(400, "server, profile and ruleHash are required")
            limit = bounded_number(args.get("limit", ["20"])[0], 100, 1)
            return {"entries": leaderboard(db, server, profile, rule_hash, limit, requested_mode(args))}
        raise ApiError(404, "Unknown route")

    def handle_route(self, verb):
        try:
            if len(self.path) > 1536:
                raise ApiError(414, "Request target is too long")
            with closing(open_db(self.server.database)) as db:
                data = self.route(db, verb, urlsplit(self.path))
            self.respond(200, {"schema": 1, **data})
        except ApiError as error:
            self.respond(error.status, {"error": str(error)})
        except ValueError:
            self.respond(400, {"error": "Invalid request"})
        except sqlite3.OperationalError:
            self.respond(503, {"error": "Statistics store unavailable"})
        except (TimeoutError, ConnectionError):
            self.close_connection = True

    def do_GET(self):
        self.handle_route("GET")

    def do_POST(self):
        self.handle_route("POST")


def load_credentials(path):
    config = json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique_object)
    if not isinstance(config, dict):
        raise ValueError("Credentials must be a JSON object")
    writers = config.get("writers", {})
    reader = config.get("read_token_sha256")
    if not isinstance(writers, dict) or not 1 <= len(writers) <= 128:
        raise ValueError("Configure at least one writer and at most 128")
    if any(not SERVER_ID.fullmatch(key) or not is_digest(value) for key, value in writers.items()):
        raise ValueError("Invalid writer ID or token digest")
    if set(config) - {"writers", "read_token_sha256", "public_read"}:
        raise ValueError("Unknown credential setting")
    if "public_read" in config and (type(config["public_read"]) is not bool or
                                    config["public_read"] and reader is not None):
        raise ValueError("Choose reader authentication or explicit public reading")
    if reader is not None and not is_digest(reader):
        raise ValueError("Invalid reader token digest")
    if len(set(writers.values())) != len(writers) or reader in writers.values():
        raise ValueError("Each writer and reader requires its own credential")
    return config


def backup_database(database, target):
    """Create an independent, verified SQLite snapshot of the live archive."""
    source_uri = database.resolve(strict=True).as_uri() + "?mode=ro"
    if target.exists() or target.is_symlink():
        raise FileExistsError(f"Backup already exists: {target}")
    deadline = monotonic() + 120

    def check_progress(status, remaining, total):
        if status != sqlite3.SQLITE_DONE and monotonic() >= deadline:
            raise TimeoutError(f"Database backup did not finish ({remaining}/{total} pages left)")

    with NamedTemporaryFile(dir=target.parent, prefix=".ovastats-backup-", delete=False) as stream:
        staging = Path(stream.name)
    try:
        with closing(sqlite3.connect(source_uri, uri=True, timeout=2)) as source:
            with closing(sqlite3.connect(staging, timeout=2)) as snapshot:
                source.backup(snapshot, pages=256, progress=check_progress, sleep=0.05)
                # The verified result is a single portable database file.
                if snapshot.execute("PRAGMA journal_mode=DELETE").fetchone() != ("delete",):
                    raise ValueError("Could not make the backup independent of a WAL")
                tables = {name for name, in snapshot.execute(
                    "SELECT name FROM sqlite_schema WHERE type='table'")}
                if not {"matches", "events", "replays"} <= tables:
                    raise ValueError("This database does not contain an OVAStats archive")
                if (snapshot.execute("PRAGMA integrity_check").fetchall() != [("ok",)]
                        or snapshot.execute("PRAGMA foreign_key_check").fetchone() is not None):
                    raise ValueError("OVAStats backup failed the SQLite integrity checks")
        with staging.open("r+b") as stream:
            os.fsync(stream.fileno())
        os.link(staging, target)
        if os.name == "posix":
            directory = os.open(target.parent, os.O_RDONLY | os.O_DIRECTORY)
            try:
                os.fsync(directory)
            finally:
                os.close(directory)
    finally:
        staging.unlink(missing_ok=True)


def serve(database, port, credentials):
    with closing(open_db(database)) as db:
        db.execute("PRAGMA journal_mode=WAL")
        initialize_db(db)
    with StatsServer(("127.0.0.1", port), database, credentials) as server:
        print(f"OVAStats listening on 127.0.0.1:{server.server_port}", flush=True)
        server.serve_forever()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--db", type=Path, required=True)
    parser.add_argument("--credentials", type=Path)
    parser.add_argument("--port", type=int, default=9178)
    parser.add_argument("--backup", type=Path, metavar="OUTPUT",
                        help="Copy and verify the live database, then exit")
    options = parser.parse_args()
    if options.backup is not None:
        try:
            backup_database(options.db, options.backup)
        except (OSError, ValueError, sqlite3.Error) as error:
            parser.exit(1, f"OVAStats backup: {error}\n")
        print(options.backup)
    else:
        if options.credentials is None:
            parser.error("--credentials is required when serving the API")
        serve(options.db, options.port, load_credentials(options.credentials))
