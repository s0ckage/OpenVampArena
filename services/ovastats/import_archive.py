"""Send existing server match archives to OVAStats from a separate process."""

import argparse
from contextlib import closing
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import sqlite3
from stat import S_ISREG
import sys
from tempfile import NamedTemporaryFile
from urllib.error import HTTPError, URLError
from urllib.parse import urlsplit
from urllib.request import HTTPRedirectHandler, Request, build_opener

from api import MAX_BATCH, MAX_RECORD, MAX_SEQUENCE, SERVER_ID, decode_event

RECORD_NAME = re.compile(r"([1-9][0-9]{0,9})_([0-9]{6})\.dat\Z")
REPLAY_NAME = re.compile(r"[0-9]{1,20}-[0-9]{1,10}-[0-9]{1,10}-([1-9][0-9]{0,9})\.ovareplay\Z")


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *_args, **_kwargs):
        return None


def api_root(value):
    url = urlsplit(value)
    if (url.scheme not in ("http", "https") or not url.hostname or url.username or url.password
            or url.query or url.fragment or (url.scheme == "http" and url.hostname != "127.0.0.1")):
        raise ValueError("Use an HTTPS endpoint or the local 127.0.0.1 HTTP listener")
    return value.rstrip("/")


def request(opener, url, token, payload=None, *, content_type="application/x-ndjson", instance=None):
    headers = {"Authorization": f"Bearer {token}"}
    if payload is not None:
        headers["Content-Type"] = content_type
    with opener.open(Request(url, data=payload, headers=headers), timeout=8) as response:
        if instance is not None and response.headers.get("OVAStats-Instance") != instance:
            raise URLError("Statistics service restarted during collection")
        encoded = response.read(4097)
    if len(encoded) > 4096:
        raise ValueError("Unexpected ingestion response size")
    value = json.loads(encoded)
    if not isinstance(value, dict) or value.get("schema") != 1:
        raise ValueError("Unexpected ingestion response schema")
    if content_type == "application/x-ndjson" and type(value.get("sequence")) is not int:
        raise ValueError("Unexpected ingestion response sequence")
    return value


def service_instance(opener, endpoint, token):
    try:
        result = request(opener, f"{endpoint}/instance", token, content_type="application/json")
    except HTTPError as error:
        error.close()
        if error.code in (400, 404):
            # Older v1 APIs can still be used with direct acknowledgements.
            return None
        raise
    instance = result.get("instance")
    if not isinstance(instance, str) or not re.fullmatch(r"[0-9a-f]{32}", instance):
        raise ValueError("Unexpected statistics service identity")
    return instance


def spool_records(directory, match_id):
    matches = {}
    for path in directory.iterdir():
        parsed = RECORD_NAME.fullmatch(path.name)
        if parsed is None or path.is_symlink() or not path.is_file():
            continue
        identifier, sequence = (int(value) for value in parsed.groups())
        if (identifier > 2147483646 or sequence < 1 or sequence > MAX_SEQUENCE
                or (match_id is not None and match_id != identifier)):
            continue
        matches.setdefault(identifier, {})[sequence] = path
    return matches


def read_event(path, match_id, sequence):
    with path.open("rb") as stream:
        data = stream.read(MAX_RECORD + 1)
    if len(data) > MAX_RECORD or not data.endswith(b"\n"):
        raise ValueError(f"Incomplete or oversized record {path.name}")
    event = decode_event(data[:-1], match_id)
    if event["sequence"] != sequence:
        raise ValueError(f"Record filename does not match sequence {path.name}")
    return data, event


def upload(opener, endpoint, token, match_id, paths, latest, instance):
    url = f"{endpoint}/{match_id}"
    progress = request(opener, url, token, instance=instance)
    sequence = progress["sequence"]
    if sequence:
        if sequence not in paths:
            raise ValueError(f"Archive {match_id} is missing acknowledged record {sequence}")
        _, event = read_event(paths[sequence], match_id, sequence)
        if event["sha256"] != progress["sha"]:
            raise ValueError(f"Archive {match_id} differs from the acknowledged record {sequence}")
    if progress["status"] in ("complete", "aborted"):
        if sequence != latest:
            raise ValueError(f"Archive {match_id} has records after the acknowledged end")
        return progress
    while sequence < latest:
        lines = []
        last = min(sequence + MAX_BATCH, latest)
        for number in range(sequence + 1, last + 1):
            line, event = read_event(paths[number], match_id, number)
            lines.append(line)
        progress = request(opener, url, token, b"".join(lines), instance=instance)
        if progress["sequence"] != last or progress["sha"] != event["sha256"]:
            raise ValueError(f"Unexpected acknowledgement for archive {match_id} record {last}")
        sequence = last
    return progress


def spool_replays(directory, matches):
    by_match = {}
    if directory is None or not directory.exists():
        return by_match
    for path in directory.iterdir():
        parsed = REPLAY_NAME.fullmatch(path.name)
        if parsed and (match_id := int(parsed[1])) in matches and not path.is_symlink() and path.is_file():
            by_match.setdefault(match_id, []).append(path)
    return by_match


def replay_file(directory, digest):
    return directory / f"{digest}.ovareplay"


def file_stamp(info):
    fields = (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns)
    # Windows stat and fstat can expose different meanings for st_ctime.
    if os.name != "nt":
        fields += (info.st_ctime_ns,)
    return ":".join(str(value) for value in fields)


def publication_stamp(target):
    try:
        info = target.lstat()
    except FileNotFoundError:
        return None
    if not S_ISREG(info.st_mode):
        raise ValueError("Published replay target must be a regular file")
    return file_stamp(info)


def verify_publication(target, length, digest):
    stamp = publication_stamp(target)
    if stamp is not None:
        with target.open("rb") as stream:
            info = os.fstat(stream.fileno())
            if file_stamp(info) != stamp or info.st_size != length:
                return None
            checksum = sha256()
            for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                checksum.update(chunk)
            if checksum.hexdigest() == digest and publication_stamp(target) == stamp:
                return stamp
    return None


def publish_replay(path, target, metadata):
    """Publish a verified copy and return the identity of its on-disk bytes."""
    target.parent.mkdir(parents=True, exist_ok=True)
    stamp = verify_publication(target, metadata["bytes"], metadata["sha256"])
    if stamp is not None:
        return stamp
    digest = sha256()
    remaining = metadata["bytes"]
    with NamedTemporaryFile(dir=target.parent, prefix=".replay-", delete=False) as pending:
        temporary = Path(pending.name)
        try:
            with path.open("rb") as stream:
                while remaining:
                    block = stream.read(min(remaining, 1024 * 1024))
                    if not block:
                        raise ValueError("Replay changed during publication")
                    remaining -= len(block)
                    digest.update(block)
                    pending.write(block)
                if stream.read(1) or digest.hexdigest() != metadata["sha256"]:
                    raise ValueError("Replay changed during publication")
            pending.flush()
            os.fsync(pending.fileno())
            pending.close()
            temporary.chmod(0o644)
            # Both a missing target and damaged bytes can be replaced with
            # this verified copy. The rename never exposes a partial file.
            publication_stamp(target)
            os.replace(temporary, target)
            stamp = publication_stamp(target)
            if stamp is None:
                raise ValueError("Published replay disappeared during verification")
            return stamp
        finally:
            pending.close()
            temporary.unlink(missing_ok=True)


def confirm_instance(receipts, endpoint, match_id, kind, instance):
    if instance is not None:
        receipts.execute("INSERT OR REPLACE INTO receipt_instances VALUES(?,?,?,?)",
                         (endpoint, match_id, kind, instance))
    else:
        receipts.execute("DELETE FROM receipt_instances WHERE endpoint=? AND id=? AND kind=?",
                         (endpoint, match_id, kind))


def upload_replay(opener, endpoint, token, receipts, match_id, paths, force, publication,
                  *, instance, remote_digest):
    if len(paths) != 1:
        raise ValueError(f"Replay association requires one finalized file for archive {match_id}")
    path, = paths
    before = path.stat()
    identity = (path.name, str(before.st_ino), before.st_mtime_ns, before.st_size)
    previous = receipts.execute("""SELECT file, inode, mtime, bytes, sha, r.instance
        FROM replay_deliveries AS d LEFT JOIN receipt_instances AS r
        ON r.endpoint=d.endpoint AND r.id=d.id AND r.kind='replay'
        WHERE d.endpoint=? AND d.id=?""", (endpoint, match_id)).fetchone()
    if not force and previous and previous[:4] == identity:
        media_current = publication is None
        if publication is not None:
            target = replay_file(publication, previous[4])
            verified = receipts.execute("SELECT target,stamp FROM replay_publications WHERE endpoint=? AND id=?",
                                        (endpoint, match_id)).fetchone()
            media_current = bool(verified and verified[0] == str(target)
                                 and verified[1] == publication_stamp(target))
        if media_current:
            if instance is not None and instance == previous[5]:
                return
            if remote_digest == previous[4] and instance is not None:
                with receipts:
                    confirm_instance(receipts, endpoint, match_id, "replay", instance)
                return

    # The same verifier is also available to server operators as a standalone tool.
    verifier_path = str(Path(__file__).resolve().parents[2] / "tools" / "ova")
    if verifier_path not in sys.path:
        sys.path.insert(0, verifier_path)
    from inspect_replay import inspect

    summary = inspect(path)
    after = path.stat()
    if (before.st_ino, before.st_mtime_ns, before.st_size) != (after.st_ino, after.st_mtime_ns, after.st_size):
        raise ValueError("Replay changed during verification")
    if summary["archive_match"] != match_id or not summary["complete"]:
        raise ValueError("Replay does not identify this completed archive")
    metadata = {key: summary[key] for key in ("sha256", "bytes", "frames", "map", "map_checksum")}
    metadata["format"] = "OVAREP02"
    metadata["duration_msec"] = summary["last_server_time"] - summary["first_server_time"]
    if publication is not None:
        target = replay_file(publication, metadata["sha256"])
        stamp = publish_replay(path, target, metadata)
    body = json.dumps(metadata, separators=(",", ":")).encode("ascii")
    response = request(opener, f"{endpoint}/{match_id}/replay", token, body,
                       content_type="application/json", instance=instance)
    if response.get("replay") != metadata:
        raise ValueError("Unexpected replay association acknowledgement")
    with receipts:
        receipts.execute("INSERT OR REPLACE INTO replay_deliveries VALUES(?,?,?,?,?,?,?)",
                         (endpoint, match_id, *identity, metadata["sha256"]))
        confirm_instance(receipts, endpoint, match_id, "replay", instance)
        if publication is not None:
            receipts.execute("INSERT OR REPLACE INTO replay_publications VALUES(?,?,?,?)",
                             (endpoint, match_id, str(target), stamp))
    print(f"{match_id} replay {metadata['sha256']}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--spool", type=Path, required=True, help="Server's ova_matches/v1 directory")
    parser.add_argument("--endpoint", required=True, help="OVAStats base URL")
    parser.add_argument("--server", required=True, help="Configured writer ID")
    parser.add_argument("--receipts", type=Path, required=True, help="Local SQLite delivery receipts")
    parser.add_argument("--match", type=int, help="Send a single match ID")
    parser.add_argument("--replays", type=Path, help="Server's finalized replay directory")
    parser.add_argument("--publish-replays", type=Path, help="Static HTTP root for finalized replay media")
    args = parser.parse_args()
    if args.publish_replays is not None and args.replays is None:
        parser.error("--publish-replays requires --replays")
    token = os.environ.get("OVA_STATS_TOKEN", "")
    if not re.fullmatch(r"[A-Za-z0-9_-]{43,128}", token):
        parser.error("OVA_STATS_TOKEN must hold the configured bearer token")
    if not SERVER_ID.fullmatch(args.server):
        parser.error("Invalid server ID")
    publication = None if args.publish_replays is None else args.publish_replays.absolute() / args.server
    try:
        endpoint = f"{api_root(args.endpoint)}/v1/ingest/{args.server}"
        spool = spool_records(args.spool, args.match)
        replays = spool_replays(args.replays, spool)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    if not spool:
        return 0
    opener = build_opener(NoRedirect())
    try:
        instance = service_instance(opener, endpoint, token)
    except (OSError, ValueError) as error:
        print(f"Statistics service unavailable ({error})", file=sys.stderr)
        return 1
    exit_code = 0
    with closing(sqlite3.connect(args.receipts, timeout=2)) as receipts:
        receipts.execute("""CREATE TABLE IF NOT EXISTS deliveries (
            endpoint TEXT NOT NULL, id INTEGER NOT NULL, sequence INTEGER NOT NULL, sha TEXT NOT NULL,
            PRIMARY KEY(endpoint,id)) WITHOUT ROWID""")
        receipts.execute("""CREATE TABLE IF NOT EXISTS replay_deliveries (
            endpoint TEXT NOT NULL, id INTEGER NOT NULL, file TEXT NOT NULL, inode TEXT NOT NULL,
            mtime INTEGER NOT NULL, bytes INTEGER NOT NULL, sha TEXT NOT NULL,
            PRIMARY KEY(endpoint,id)) WITHOUT ROWID""")
        receipts.execute("""CREATE TABLE IF NOT EXISTS replay_publications (
            endpoint TEXT NOT NULL, id INTEGER NOT NULL, target TEXT NOT NULL, stamp TEXT NOT NULL,
            PRIMARY KEY(endpoint,id)) WITHOUT ROWID""")
        receipts.execute("""CREATE TABLE IF NOT EXISTS receipt_instances (
            endpoint TEXT NOT NULL, id INTEGER NOT NULL, kind TEXT NOT NULL, instance TEXT NOT NULL,
            PRIMARY KEY(endpoint,id,kind)) WITHOUT ROWID""")
        for match_id, paths in sorted(spool.items()):
            try:
                latest = max(paths)
                # A receipt confirms the API copy. Recovery still needs the full local prefix.
                if len(paths) != latest:
                    missing = next(number for number in range(1, latest) if number not in paths)
                    raise ValueError(f"Archive {match_id} has a gap at record {missing}")
                status = None
                remote_digest = None
                previous = receipts.execute(
                    "SELECT d.sequence,d.sha,r.instance FROM deliveries AS d "
                    "LEFT JOIN receipt_instances AS r ON r.endpoint=d.endpoint AND r.id=d.id AND r.kind='archive' "
                    "WHERE d.endpoint=? AND d.id=?", (endpoint, match_id)).fetchone()
                if previous is not None:
                    sequence, digest, acknowledged_instance = previous
                    # An older API backup cannot lower our evidence of an already received prefix.
                    if sequence > latest:
                        raise ValueError(f"Archive {match_id} is missing previously acknowledged record {sequence}")
                    _, event = read_event(paths[sequence], match_id, sequence)
                    if event["sha256"] != digest:
                        raise ValueError(f"Archive {match_id} differs from the previously acknowledged record {sequence}")
                    if instance is not None and instance == acknowledged_instance and args.match is None and sequence == latest:
                        status = {"match_end": "complete", "match_abort": "aborted"}.get(event["kind"], "open")
                if status is None:
                    progress = upload(opener, endpoint, token, match_id, paths, latest, instance)
                    status = progress["status"]
                    remote_digest = progress.get("replay_sha")
                    with receipts:
                        receipts.execute("INSERT OR REPLACE INTO deliveries VALUES(?,?,?,?)",
                                         (endpoint, match_id, progress["sequence"], progress["sha"]))
                        confirm_instance(receipts, endpoint, match_id, "archive", instance)
                    print(f"{match_id} {status} {progress['sequence']}")
                if status == "complete" and match_id in replays:
                    upload_replay(opener, endpoint, token, receipts, match_id, replays[match_id],
                                  args.match is not None, publication, instance=instance, remote_digest=remote_digest)
            except HTTPError as error:
                error.close()
                if error.code != 409:
                    print(f"Match {match_id}: ingestion unavailable (HTTP {error.code})", file=sys.stderr)
                    return 1
                # A rejected chain or replay belongs to this match. Keep it
                # pending while allowing later archives to reach the API.
                print(f"Match {match_id}: archive or replay conflict (HTTP 409)", file=sys.stderr)
                exit_code = 1
            except URLError as error:
                print(f"Match {match_id}: ingestion unavailable ({error.reason})", file=sys.stderr)
                return 1
            except (OSError, ValueError) as error:
                print(f"Match {match_id}: {error}", file=sys.stderr)
                exit_code = 1
    return exit_code


if __name__ == "__main__":
    raise SystemExit(main())
