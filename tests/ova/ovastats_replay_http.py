#!/usr/bin/env python3
"""Check replay metadata delivery using an actual dedicated match and its archive."""
import argparse
from contextlib import closing
from functools import partial
from hashlib import sha256
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
from secrets import token_urlsafe
import shutil
import subprocess
import sys
from threading import Thread

from ovastats_http import SERVICE, initialize_db, open_db, request, start, stop

sys.path.insert(0, str(SERVICE.parents[1] / "tools" / "ova"))
from inspect_replay import inspect


def run(match_home, output):
    output = output.resolve()
    output.mkdir(parents=True)
    source_archive = match_home / "ova_matches" / "v1"
    replays = match_home / "replays"
    replay_file, = sorted(replays.glob("*.ovareplay"))
    replay = inspect(replay_file)
    match_id = replay["archive_match"]
    records = sorted(source_archive.glob(f"{match_id}_*.dat"))
    assert replay["complete"] and match_id > 0 and records
    archive = output / "archive"
    archive.mkdir()
    for record in records:
        shutil.copyfile(record, archive / record.name)
    database = output / "stats.sqlite3"
    with closing(open_db(database)) as db:
        db.execute("PRAGMA journal_mode=WAL")
        initialize_db(db)
    writer, other, reader = (token_urlsafe(32) for _ in range(3))
    tokens = {"writers": {"vamp-lab": sha256(writer.encode()).hexdigest(),
                           "other-lab": sha256(other.encode()).hexdigest()},
              "read_token_sha256": sha256(reader.encode()).hexdigest()}
    metadata = {key: replay[key] for key in ("sha256", "bytes", "frames", "map", "map_checksum")}
    metadata["format"] = "OVAREP02"
    metadata["duration_msec"] = replay["last_server_time"] - replay["first_server_time"]
    archive_path = f"/v1/ingest/vamp-lab/{match_id}"
    ingest_path = f"{archive_path}/replay"
    instance_path = "/v1/ingest/vamp-lab/instance"
    detail_path = f"/v1/matches/vamp-lab/{match_id}"
    replay_path = f"{detail_path}/replay"
    env = dict(os.environ, OVA_STATS_TOKEN=writer)

    def post(base, data, expected=200, token=writer):
        return request(base, ingest_path, token, json.dumps(data).encode("ascii"), expected,
                       content_type="application/json")

    def collector(base, *extra):
        command = [sys.executable, "-B", str(SERVICE / "import_archive.py"),
                   "--spool", str(archive), "--endpoint", base, "--server", "vamp-lab",
                   "--receipts", str(output / "receipts.sqlite3"), *extra]
        process = subprocess.run(command, env=env, capture_output=True, text=True, timeout=30)
        if process.returncode:
            raise RuntimeError(process.stdout + process.stderr)
        return process.stdout

    backup = output / "early-stats.sqlite3"
    backup_command = [sys.executable, "-B", str(SERVICE / "api.py"),
                      "--db", str(database), "--backup", str(backup)]
    published = output / "published"
    media = published / "vamp-lab" / f"{metadata['sha256']}.ovareplay"
    publish = ("--replays", str(replays), "--publish-replays", str(published))
    server, thread, base = start(database, tokens)
    try:
        port = server.server_port
        instance = request(base, instance_path, writer)["instance"]
        request(base, instance_path, other, expected=401)
        request(base, instance_path, reader, expected=401)
        post(base, metadata, expected=401, token=other)
        post(base, metadata, expected=409)
        with closing(open_db(database)) as reader_snapshot:
            reader_snapshot.execute("BEGIN")
            assert reader_snapshot.execute("SELECT count(*) FROM events").fetchone()[0] == 0
            assert request(base, archive_path, writer, records[0].read_bytes())["sequence"] == 1
            assert database.with_name(database.name + "-wal").stat().st_size > 0
            subprocess.run(backup_command, check=True, capture_output=True, timeout=30)
        backup_digest = sha256(backup.read_bytes()).hexdigest()
        assert not list(output.glob("early-stats.sqlite3-*"))
        assert "complete" in collector(base)
        duplicate = subprocess.run(backup_command, capture_output=True, timeout=30)
        assert duplicate.returncode == 1 and b"Backup already exists" in duplicate.stderr
        assert sha256(backup.read_bytes()).hexdigest() == backup_digest
        assert request(base, detail_path, reader)["replay"] is None
        request(base, replay_path, reader, expected=404)
        post(base, dict(metadata, map="other-map"), expected=409)
        post(base, dict(metadata, bytes=2 ** 30 + 1), expected=400)
        assert metadata["sha256"] in collector(base, "--replays", str(replays))
        assert collector(base, "--replays", str(replays)) == ""
        assert request(base, detail_path, reader)["replay"] == metadata
        assert post(base, metadata)["replay"] == metadata
        request(base, replay_path, other, expected=401)
        assert request(base, replay_path, reader) == {
            "schema": 1, "server": "vamp-lab", "id": match_id, "replay": metadata
        }
        # Publication can be enabled after metadata-only collection.
        assert metadata["sha256"] in collector(base, *publish)
        assert collector(base, *publish) == ""
        assert sha256(media.read_bytes()).hexdigest() == metadata["sha256"]
        # Restore a deleted media file from the authoritative recording.
        media.unlink()
        assert metadata["sha256"] in collector(base, *publish)
        assert collector(base, *publish) == ""
        # Corruption of the same length also needs a fresh, verified copy.
        original = media.read_bytes()
        damaged = original[:-1] + bytes([original[-1] ^ 1])
        (output / "damaged-media.ovareplay").write_bytes(damaged)
        media.write_bytes(damaged)
        assert media.stat().st_size == metadata["bytes"]
        collector(base, *publish)
        assert sha256(media.read_bytes()).hexdigest() == metadata["sha256"]
        assert collector(base, *publish) == ""
        # A forced import verifies the media even with its mtime restored.
        before_damage = media.stat()
        media.write_bytes(damaged)
        os.utime(media, ns=(before_damage.st_atime_ns, before_damage.st_mtime_ns))
        assert metadata["sha256"] in collector(base, *publish, "--match", str(match_id))
        assert sha256(media.read_bytes()).hexdigest() == metadata["sha256"]
        post(base, dict(metadata, sha256="0" * 64), expected=409)
    finally:
        stop(server, thread)

    # A routine restart at the same URL reconciles the receipt without
    # resending metadata when the API still has the same association.
    published_before = media.stat()
    server, thread, base = start(database, tokens, port)
    try:
        resumed_instance = request(base, instance_path, writer)["instance"]
        assert resumed_instance != instance
        assert request(base, detail_path, reader)["replay"] == metadata
        checked = collector(base, *publish)
        assert "complete" in checked and " replay " not in checked
        assert collector(base, *publish) == ""
        assert metadata["sha256"] in collector(base, *publish, "--match", str(match_id))
    finally:
        stop(server, thread)

    # Keep the local receipts and media, and restore only the central DB.
    # The backup predates the remaining events and the replay association.
    database = output / "restored-stats.sqlite3"
    shutil.copyfile(backup, database)
    server, thread, base = start(database, tokens, port)
    try:
        assert request(base, instance_path, writer)["instance"] != resumed_instance
        assert request(base, archive_path, writer)["sequence"] == 1
        request(base, replay_path, reader, expected=404)
        delivered = collector(base, *publish)
        assert "complete" in delivered and metadata["sha256"] in delivered, delivered
        assert collector(base, *publish) == ""
        assert request(base, replay_path, reader)["replay"] == metadata
        complete = request(base, archive_path, writer)
        assert complete["status"] == "complete" and complete["sequence"] == len(records)
        expected = [(event["sequence"], event["sha256"])
                    for event in (json.loads(path.read_bytes()) for path in records)]
        with closing(open_db(database)) as db:
            rows = db.execute("SELECT sequence,sha FROM events WHERE server=? AND match_id=? ORDER BY sequence",
                              ("vamp-lab", match_id))
            assert [tuple(row) for row in rows] == expected
            assert db.execute("SELECT count(*) FROM replays").fetchone()[0] == 1
        published_after = media.stat()
        assert (published_before.st_ino, published_before.st_mtime_ns) == (
            published_after.st_ino, published_after.st_mtime_ns)
    finally:
        stop(server, thread)

    server, thread, base = start(database, tokens)
    try:
        with ThreadingHTTPServer(("127.0.0.1", 0), partial(SimpleHTTPRequestHandler, directory=published)) as media_server:
            media_thread = Thread(target=media_server.serve_forever)
            media_thread.start()
            try:
                profile = output / "client"
                url = f"http://127.0.0.1:{media_server.server_port}"
                cmd = [sys.executable, "-B", str(SERVICE / "download_replay.py"), "--stats", base,
                       "--media", url, "--server", "vamp-lab", "--match", str(match_id),
                       "--profile", str(profile)]
                environment = dict(os.environ, OVA_STATS_READ_TOKEN=reader)
                result = subprocess.run(cmd, env=environment, capture_output=True, text=True, timeout=30)
                assert result.returncode == 0, result.stderr
                download = Path(result.stdout.strip())
                assert download.parent == profile / "openvamparena" / "replays"
                assert inspect(download)["sha256"] == metadata["sha256"]
                assert len(download.stem) <= 46
                duplicate = subprocess.run(cmd, env=environment, capture_output=True, text=True, timeout=30)
                assert duplicate.returncode == 0 and Path(duplicate.stdout.strip()) == download
                assert inspect(download)["sha256"] == metadata["sha256"]
                published_data = media.read_bytes()
                try:
                    media.write_bytes(published_data[:-1] + bytes([published_data[-1] ^ 1]))
                    cmd[-1] = str(output / "invalid-client")
                    invalid = subprocess.run(cmd, env=environment, capture_output=True, text=True, timeout=30)
                    assert invalid.returncode == 1 and "published digest" in invalid.stderr
                    assert not list((output / "invalid-client").rglob("*.ovareplay"))
                finally:
                    media.write_bytes(published_data)
            finally:
                stop(media_server, media_thread)
    finally:
        stop(server, thread)
    assert not list(published.rglob(".replay-*"))
    receipt = {"scope": "Dedicated replay association, publication, repair and HTTP return download",
               "archive_match": match_id, "replay": metadata, "client_file": download.relative_to(output).as_posix(),
               "database_snapshot": {"sha256": backup_digest, "wal": True, "overwrite_refused": True},
               "database_restore": {"same_endpoint": True, "event_rows": len(records),
                                    "replay_rows": 1, "publication_reused": True}}
    (output / "result.json").write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(receipt, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("match_home", type=Path)
    parser.add_argument("output", type=Path)
    run(**vars(parser.parse_args()))
