"""Loopback HTTP tests against records emitted by the GAME archive fixture."""

import argparse
from contextlib import closing
from hashlib import sha256
import json
import os
from pathlib import Path
from secrets import token_urlsafe
import subprocess
import sys
from threading import Thread
from urllib.error import HTTPError
from urllib.parse import urlencode
from urllib.request import Request, urlopen

SERVICE = Path(__file__).resolve().parents[2] / "services" / "ovastats"
sys.path.insert(0, str(SERVICE))
from api import StatsServer, initialize_db, open_db


def request(base, path, token=None, body=None, expected=200, *, content_type="application/x-ndjson"):
    headers = {"Content-Type": content_type}
    if token is not None:
        headers["Authorization"] = f"Bearer {token}"
    try:
        with urlopen(Request(base + path, data=body, headers=headers), timeout=10) as response:
            status, result = response.status, json.load(response)
    except HTTPError as error:
        with error:
            status, result = error.code, json.load(error)
    assert status == expected, (status, expected, result)
    return result


def first_completed_archive(path):
    events = []
    for line in path.read_bytes().splitlines():
        if not line.startswith(b"ARCHIVE_JSON "):
            continue
        _, name, raw = line.split(b" ", 2)
        event = json.loads(raw)
        if event["sequence"] == 1:
            events = []
        events.append((name.decode("ascii").split("/")[-1], raw + b"\n", event))
        if event["kind"] == "match_end":
            return events
    raise ValueError("No complete archive in GAME fixture")


def start(database, tokens, port=0):
    server = StatsServer(("127.0.0.1", port), database, tokens)
    thread = Thread(target=server.serve_forever)
    thread.start()
    return server, thread, f"http://127.0.0.1:{server.server_port}"


def stop(server, thread):
    server.shutdown()
    thread.join()
    server.server_close()


def run(fixture, output):
    output.mkdir(parents=True)
    database = output / "api.sqlite3"
    with closing(open_db(database)) as db:
        db.execute("PRAGMA journal_mode=WAL")
        initialize_db(db)
    writer, reader, other = (token_urlsafe(32) for _ in range(3))
    tokens = {"writers": {"vamp-lab": sha256(writer.encode()).hexdigest(),
                           "other-lab": sha256(other.encode()).hexdigest()},
              "read_token_sha256": sha256(reader.encode()).hexdigest()}
    server_id = "vamp-lab"
    events = first_completed_archive(fixture)
    info = events[0][2]["data"]
    match_id = info["matchId"]
    ingestion = f"/v1/ingest/{server_id}/{match_id}"
    scoreboard_path = f"/v1/matches/{server_id}/{match_id}/scoreboard"
    spool = output / "spool"
    spool.mkdir()
    for filename, raw, _ in events:
        (spool / filename).write_bytes(raw)
    server, thread, base = start(database, tokens)
    try:
        request(base, ingestion, other, expected=401)
        request(base, "/v1/matches", expected=401)
        assert request(base, ingestion, writer)["sequence"] == 0
        request(base, ingestion, writer, events[0][1].replace(b"oa_qa", b"oa_zz"), expected=400)
        request(base, ingestion, writer, events[1][1], expected=409)
        assert request(base, ingestion, writer, events[0][1])["sequence"] == 1
        assert request(base, ingestion, writer, events[0][1])["sequence"] == 1
        assert request(base, "/v1/matches", reader)["matches"] == []
        request(base, scoreboard_path, reader, expected=404)
    finally:
        stop(server, thread)

    # Restart with the same database, finish via the real collector, then replay a retry.
    server, thread, base = start(database, tokens)
    try:
        assert request(base, ingestion, writer)["sequence"] == 1
        command = [sys.executable, "-B", str(SERVICE / "import_archive.py"),
                   "--spool", str(spool), "--endpoint", base, "--server", server_id,
                   "--receipts", str(output / "receipts.sqlite3")]
        env = dict(os.environ, OVA_STATS_TOKEN=writer)
        imported = subprocess.run(command, env=env, check=True, capture_output=True, text=True)
        assert "complete" in imported.stdout
        second = subprocess.run(command, env=env, check=True, capture_output=True, text=True)
        assert second.stdout == ""
        final = request(base, ingestion, writer, b"".join(raw for _, raw, _ in events))
        assert final["status"] == "complete" and final["sequence"] == len(events)
        index = request(base, "/v1/matches", reader)["matches"]
        assert len(index) == 1 and index[0]["map"] == info["map"]
        servers = request(base, "/v1/servers", reader)["servers"]
        assert len(servers) == 1 and servers[0]["completed_matches"] == 1
        detail = request(base, f"/v1/matches/{server_id}/{match_id}", reader)
        assert detail["events"][-1]["sha256"] == events[-1][2]["sha256"]
        query = urlencode({"server": server_id, "profile": info["rankProfile"], "ruleHash": info["ruleHash"]})
        ranked = request(base, "/v1/leaderboard?" + query, reader)["entries"]
        assert ranked and ranked[0]["rating"] >= ranked[-1]["rating"]
        identity = ranked[0]["identity"]
        history_path = f"/v1/players/{server_id}/{identity}"
        history = request(base, history_path, reader)["matches"]
        summary, = request(base, history_path + "?view=summary", reader)["matches"]
        assert summary == {key: value for key, value in history[0].items()
                           if key not in ("raceFinishes", "scorePhases")} | {"raceAttempts": 0}
        request(base, history_path + "?view=summary", writer, expected=401)
        request(base, history_path + "?view=summary&view=detail", reader, expected=400)
        request(base, history_path + "?view=unknown", reader, expected=400)
        assert len(history) == 1 and len(history[0]["weapons"]) == 13
        assert history[0]["rating"]["rankAfter"] == ranked[0]["rating"]
        request(base, scoreboard_path, expected=401)
        request(base, scoreboard_path, writer, expected=401)
        board = verify_scoreboard(base, scoreboard_path, reader, events)
        assert board["server"] == server_id and board["id"] == match_id
        leader, = [row for row in board["players"] if row["identity"] == identity]
        for key in ("accuracy", "damage", "kills", "deaths", "shots", "hits", "weapons", "rating", "assists", "damageReceived"):
            assert leader[key] == history[0][key], key
        (output / "SCOREBOARD.json").write_text(json.dumps(board, indent=2) + "\n")

        assert history[0]["raceFinishes"] == []
        assert history[0]["scorePhases"] == []  # Older archives retain their original totals.
        assert history[0]["damageReceived"] is None and history[0]["assists"] is None
        assert index[0]["mode"] is None and detail["mode"] is None and history[0]["mode"] is None
        assert request(base, "/v1/matches?mode=vamp", reader)["matches"] == []
        assert request(base, "/v1/leaderboard?" + query + "&mode=vamp", reader)["entries"] == []
        request(base, "/v1/matches?mode=vamp&mode=classic", reader, expected=400)
        request(base, "/v1/matches?mode=", reader, expected=400)
        print(f"HTTP ingestion, restart, retry, ranking and 13-weapon history verified for {len(events)} GAME records")
        check_conflict_recovery(base, server_id, match_id, events, spool, command, env, writer)
        check_missing_spool_records(base, server_id, match_id, events, spool, command, env, writer)
    finally:
        stop(server, thread)


    check_restored_api_with_truncated_spool(
        output / "restore-with-truncated-spool", server_id, tokens, writer, events)


def check_restored_api_with_truncated_spool(output, server_id, tokens, writer, events):
    output.mkdir()
    spool = output / "spool"
    spool.mkdir()
    database = output / "api.sqlite3"
    restored = output / "restored.sqlite3"
    receipts = output / "receipts.sqlite3"
    match = events[0][2]["data"]["matchId"]
    total = len(events)
    remote = f"/v1/ingest/{server_id}/{match}"

    with closing(open_db(database)) as db:
        initialize_db(db)
    for filename, raw, _ in events:
        (spool / filename).write_bytes(raw)

    def collect(*extra):
        return subprocess.run(command + list(extra), env=dict(os.environ, OVA_STATS_TOKEN=writer),
                              capture_output=True, text=True, timeout=30)

    def previous_receipt():
        with closing(open_db(receipts)) as db:
            return tuple(db.execute("SELECT sequence,sha FROM deliveries WHERE id=?", (match,)).fetchone())

    server, thread, base = start(database, tokens)
    port = server.server_port
    command = [sys.executable, "-B", str(SERVICE / "import_archive.py"),
               "--spool", str(spool), "--endpoint", base, "--server", server_id, "--receipts", str(receipts)]
    try:
        prefix = request(base, remote, writer, events[0][1])
        assert prefix["sequence"] == 1
        with closing(open_db(database)) as db, closing(open_db(restored)) as snapshot:
            db.backup(snapshot)
        completed = collect()
        assert completed.returncode == 0 and completed.stdout.splitlines() == [f"{match} complete {total}"]
        final = request(base, remote, writer)
        original = previous_receipt()
        assert original == (total, final["sha"]) and final["status"] == "complete"
        instance = request(base, f"/v1/ingest/{server_id}/instance", writer)["instance"]
    finally:
        stop(server, thread)

    tail = spool / events[-1][0]
    saved = tail.with_suffix(".saved")
    tail.rename(saved)
    later = match + 1
    for name, body in rebase_archive(events, later):
        (spool / name).write_bytes(body)
    server, thread, restarted = start(restored, tokens, port)
    try:
        assert restarted == base and request(base, remote, writer) == prefix
        assert request(base, f"/v1/ingest/{server_id}/instance", writer)["instance"] != instance
        rejected = collect()
        reduced = request(base, remote, writer)
        receipt = previous_receipt()
        print("Restored API with missing local tail:",
              f"collector={rejected.returncode} remote={reduced['sequence']} receipt={receipt[0]}", flush=True)
        assert rejected.returncode == 1
        assert f"Match {match}: Archive {match} is missing previously acknowledged record {total}" in rejected.stderr
        assert rejected.stdout.splitlines() == [f"{later} complete {total}"]
        assert reduced == prefix and receipt == original
        forced = collect("--match", str(match))
        assert forced.returncode == 1 and forced.stderr == rejected.stderr and not forced.stdout
        assert request(base, remote, writer) == prefix
        other = request(base, f"/v1/ingest/{server_id}/{later}", writer)
        assert other["status"] == "complete" and other["sequence"] == total

        saved.rename(tail)
        resumed = collect()
        assert resumed.returncode == 0 and resumed.stdout.splitlines() == [f"{match} complete {total}"]
        assert request(base, remote, writer) == final
        assert request(base, f"/v1/ingest/{server_id}/{later}", writer) == other
        assert previous_receipt() == original
        idle = collect()
        assert idle.returncode == 0 and not idle.stdout and not idle.stderr
        with closing(open_db(restored)) as db:
            records = db.execute("SELECT sequence,sha FROM events WHERE server=? AND match_id=? ORDER BY sequence",
                                 (server_id, match))
            assert [tuple(row) for row in records] == [(event["sequence"], event["sha256"]) for _, _, event in events]
        print("Collector preserved the receipt, isolated the affected match, and restored the exact archive once")
    finally:
        stop(server, thread)


def verify_scoreboard(base, path, reader, events):
    request(base, path + "?limit=33", reader, expected=400)
    request(base, path + "?limit=1&limit=2", reader, expected=400)
    request(base, path + "?after=257", reader, expected=400)
    request(base, path + "?unknown=1", reader, expected=400)
    board = request(base, path, reader)
    for key in ("redScore", "blueScore"):
        assert board[key] == events[-1][2]["data"][key]
    memberships = {row["data"]["player"]: row["data"] for _, _, row in events if row["kind"] == "membership"}
    ids = sorted(memberships)
    assert [row["player"] for row in board["players"]] == ids and board["nextAfter"] is None
    rows = []
    cursor = 0
    for i, player in enumerate(ids):
        page = request(base, f"{path}?limit=1&after={cursor}", reader)
        player_row, = page["players"]
        assert player_row["player"] == player
        assert player_row["identity"] == (memberships[player]["identityHash"] if memberships[player]["durableIdentity"] else None)
        assert page["nextAfter"] == (player if i + 1 < len(ids) else None)
        rows.append(player_row)
        cursor = player
    assert rows == board["players"]
    assert request(base, f"{path}?after={cursor}", reader)["players"] == []
    for row in rows:
        rounds = [event["data"] for _, _, event in events
                  if event["kind"] == "round_player" and event["data"]["player"] == row["player"]]
        for key in ("damage", "kills", "deaths", "hits", "shots"):
            assert row[key] == sum(event[key] for event in rounds)
        assert row["accuracy"] == (row["hits"] / row["shots"] if row["shots"] else None)
    print(f"Scoreboard matches GAME totals across {len(rows)} distinct participants and bounded pages")
    return board


def rebase_archive(events, match_id, *, broken_link=False):
    """Copy fixture data under a new ID and rebuild record digests."""
    previous = ""
    for _, _, event in events:
        sequence = event["sequence"]
        data = dict(event["data"])
        if sequence == 1:
            data["matchId"] = match_id
        if broken_link and sequence == 2:
            previous = "0" * 64
        record = dict(schema=1, sequence=sequence, kind=event["kind"], previous=previous, data=data)
        unsigned = json.dumps(record, separators=(",", ":")).encode("ascii")
        previous = sha256(unsigned).hexdigest()
        record["sha256"] = previous
        yield f"{match_id}_{sequence:06}.dat", json.dumps(record, separators=(",", ":")).encode("ascii") + b"\n"


def check_conflict_recovery(base, server_id, first, events, spool, command, env, writer):
    conflict, later = first + 1, first + 2
    conflict_path = f"/v1/ingest/{server_id}/{conflict}"
    later_path = f"/v1/ingest/{server_id}/{later}"
    for identifier in (conflict, later):
        for filename, payload in rebase_archive(events, identifier, broken_link=identifier == conflict):
            (spool / filename).write_bytes(payload)
    # Keep a real committed prefix so the retry exercises the chain check.
    prefix = (spool / f"{conflict}_000001.dat").read_bytes()
    receipt = request(base, conflict_path, writer, prefix)
    assert receipt["sequence"] == 1

    conflicted = subprocess.run(command, env=env, capture_output=True, text=True, timeout=30)
    assert conflicted.returncode == 1 and f"Match {conflict}: archive or replay conflict (HTTP 409)" in conflicted.stderr
    delivered = request(base, later_path, writer)
    assert delivered["status"] == "complete" and delivered["sequence"] == len(events), delivered
    assert request(base, conflict_path, writer)["sha"] == receipt["sha"]

    retry = subprocess.run(command, env=env, capture_output=True, text=True, timeout=30)
    assert retry.returncode == 1 and retry.stdout == "" and f"Match {conflict}:" in retry.stderr
    assert request(base, later_path, writer) == delivered

    for filename, payload in rebase_archive(events, conflict):
        (spool / filename).write_bytes(payload)
    repaired = subprocess.run(command, env=env, check=True, capture_output=True, text=True, timeout=30)
    assert repaired.stdout.splitlines() == [f"{conflict} complete {len(events)}"]
    assert request(base, conflict_path, writer)["sequence"] == len(events)
    assert request(base, later_path, writer) == delivered
    print("Conflicted match isolated, later match committed once, and repaired chain resumed")

    # A dormant open archive consumes no repeated progress requests. A new
    # suffix still re-enters the normal chain verification and upload path.
    staged = first + 3
    record, *suffix = rebase_archive(events, staged)
    (spool / record[0]).write_bytes(record[1])
    initial = subprocess.run(command, env=env, check=True, capture_output=True, text=True, timeout=30)
    assert initial.stdout.splitlines() == [f"{staged} open 1"]
    idle = subprocess.run(command, env=env, check=True, capture_output=True, text=True, timeout=30)
    assert idle.stdout == ""
    for filename, payload in suffix:
        (spool / filename).write_bytes(payload)
    final = subprocess.run(command, env=env, check=True, capture_output=True, text=True, timeout=30)
    assert final.stdout.splitlines() == [f"{staged} complete {len(events)}"]
    assert request(base, f"/v1/ingest/{server_id}/{staged}", writer)["sequence"] == len(events)
    print("Idle archive receipt reused, appended events delivered and finalized")


def check_missing_spool_records(base, server_id, first, events, spool, command, env, writer):
    unfinished, later = first + 4, first + 5
    incomplete = f"/v1/ingest/{server_id}/{unfinished}"
    completed = f"/v1/ingest/{server_id}/{first}"
    fresh = f"/v1/ingest/{server_id}/{later}"

    unfinished_records = list(rebase_archive(events, unfinished))
    for name, body in unfinished_records[:2]:
        (spool / name).write_bytes(body)
    initial = subprocess.run(command, env=env, check=True, capture_output=True, text=True, timeout=30)
    assert initial.stdout.splitlines() == [f"{unfinished} open 2"]
    prefix = request(base, incomplete, writer)
    previous = request(base, completed, writer)
    assert prefix["sequence"] == 2 and previous["status"] == "complete"

    gaps = ((first, 2), (unfinished, 1))
    for match_id, sequence in gaps:
        path = spool / f"{match_id}_{sequence:06}.dat"
        path.rename(path.with_suffix(".saved"))
    for name, body in unfinished_records[2:] + list(rebase_archive(events, later)):
        (spool / name).write_bytes(body)

    rejected = subprocess.run(command, env=env, capture_output=True, text=True, timeout=30)
    print("Collector with cached complete and partial archive gaps:",
          rejected.returncode, rejected.stdout.splitlines(), rejected.stderr.splitlines(), flush=True)
    assert rejected.returncode == 1
    for match_id, sequence in gaps:
        assert f"Match {match_id}: Archive {match_id} has a gap at record {sequence}" in rejected.stderr
    assert rejected.stdout.splitlines() == [f"{later} complete {len(events)}"]
    assert request(base, completed, writer) == previous
    assert request(base, incomplete, writer) == prefix
    later_receipt = request(base, fresh, writer)
    assert later_receipt["status"] == "complete" and later_receipt["sequence"] == len(events)

    for match_id, sequence in gaps:
        path = spool / f"{match_id}_{sequence:06}.dat"
        path.with_suffix(".saved").rename(path)
    resumed = subprocess.run(command, env=env, check=True, capture_output=True, text=True, timeout=30)
    assert resumed.stdout.splitlines() == [f"{unfinished} complete {len(events)}"]
    assert request(base, completed, writer) == previous
    assert request(base, fresh, writer) == later_receipt
    assert request(base, incomplete, writer)["sequence"] == len(events)
    repeated = subprocess.run(command, env=env, check=True, capture_output=True, text=True, timeout=30)
    assert not repeated.stdout and not repeated.stderr
    print("Local gaps reported for completed and partial archives. Later delivery, repair and retry verified.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("output", type=Path)
    arguments = parser.parse_args()
    run(arguments.fixture, arguments.output)
