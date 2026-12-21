#!/usr/bin/env python3
"""Download a published OVAStats replay and verify it before installing it."""

from argparse import ArgumentParser
from hashlib import sha256
import json
import os
from pathlib import Path
import re
from tempfile import NamedTemporaryFile
from urllib.error import HTTPError, URLError
from urllib.request import Request, build_opener

from api import MAX_REPLAY_BYTES, SERVER_ID, is_digest
from import_archive import NoRedirect, api_root, verify_publication


def read_detail(opener, url, headers, limit):
    with opener.open(Request(url, headers=headers), timeout=8) as response:
        data = response.read(limit + 1)
    if len(data) > limit:
        raise ValueError("Match details are too large")
    return json.loads(data)


def download(stats_root, replay_root, server, match, profile, token):
    opener = build_opener(NoRedirect())
    headers = {"Authorization": f"Bearer {token}"} if token else {}
    metadata_url = f"{stats_root}/v1/matches/{server}/{match}"
    try:
        detail = read_detail(opener, f"{metadata_url}/replay", headers, 4096)
    except HTTPError as error:
        if error.code != 404:
            raise
        error.close()
        # Accept servers that still expose replay metadata in the match page.
        detail = read_detail(opener, metadata_url, headers, 2 * 1024 * 1024)
    if (not isinstance(detail, dict) or detail.get("schema") != 1
            or detail.get("server") != server or detail.get("id") != match):
        raise ValueError("Unexpected match response identity or schema")
    replay = detail.get("replay")
    if not isinstance(replay, dict) or replay.get("format") != "OVAREP02":
        raise ValueError("No compatible replay for this match")
    digest, length = replay.get("sha256"), replay.get("bytes")
    if not is_digest(digest) or type(length) is not int or not 144 <= length <= MAX_REPLAY_BYTES:
        raise ValueError("Invalid replay digest or size")

    folder = profile / "openvamparena" / "replays"
    folder.mkdir(parents=True, exist_ok=True)
    target = folder / f"{server[:16]}-{match}-{digest[:12]}.ovareplay"
    if target.exists() or target.is_symlink():
        if verify_publication(target, length, digest):
            return target
        raise ValueError("An existing replay differs from the published digest")
    url = f"{replay_root}/{server}/{digest}.ovareplay"
    check = sha256()
    remaining = length
    with NamedTemporaryFile(dir=folder, prefix=".replay-", delete=False) as pending:
        temporary = Path(pending.name)
        try:
            with opener.open(url, timeout=15) as response:
                if response.status != 200:
                    raise ValueError("Replay server did not return a complete response")
                while remaining:
                    block = response.read(min(remaining, 1024 * 1024))
                    if not block:
                        raise ValueError("Replay download ended early")
                    remaining -= len(block)
                    check.update(block)
                    pending.write(block)
                if response.read(1) or check.hexdigest() != digest:
                    raise ValueError("Replay download does not match its published digest or size")
            pending.flush()
            os.fsync(pending.fileno())
            pending.close()
            try:
                os.link(temporary, target)
            except FileExistsError:
                if not verify_publication(target, length, digest):
                    raise
        finally:
            pending.close()
            temporary.unlink()
    return target


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--stats", required=True, help="OVAStats API root")
    parser.add_argument("--media", required=True, help="Published replay HTTPS root")
    parser.add_argument("--server", required=True, help="OVAStats server ID")
    parser.add_argument("--match", required=True, type=int, help="Completed archive match ID")
    parser.add_argument("--profile", required=True, type=Path, help="OVA fs_homepath")
    args = parser.parse_args()
    token = os.environ.get("OVA_STATS_READ_TOKEN", "")
    if token and not re.fullmatch(r"[A-Za-z0-9_-]{43,128}", token):
        parser.error("OVA_STATS_READ_TOKEN is invalid")
    if not SERVER_ID.fullmatch(args.server) or not 1 <= args.match <= 2147483646:
        parser.error("Invalid server or match ID")
    try:
        target = download(api_root(args.stats), api_root(args.media), args.server, args.match, args.profile, token)
    except (OSError, ValueError, URLError) as error:
        parser.exit(1, f"Replay download: {error}\n")
    print(target)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
