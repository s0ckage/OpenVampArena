"""Serve sealed OVA replays for participants during the current and next map."""
import argparse
from collections import OrderedDict
from threading import Lock
from stat import S_ISREG
from struct import unpack_from
from zlib import crc32
from hashlib import sha256
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from os import fstat
from pathlib import Path
import re
import shutil


_cache = OrderedDict()
_lock = Lock()


def descriptor(source, info, match):
    """Check and hash the same open, sealed replay used for media delivery."""
    if not S_ISREG(info.st_mode) or not 144 <= info.st_size <= 1024 ** 3:
        return None
    identity = (source.name, info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns, match)
    with _lock:
        if identity in _cache:
            return _cache[identity]
    header = source.read(96)
    if (len(header) != 96 or header[:8] != b"OVAREP02" or
            unpack_from("<HH", header, 24) != (52, 117) or
            crc32(header[:92]) != unpack_from("<I", header, 92)[0]):
        return None
    digest = sha256()
    digest.update(header)
    frames, previous = 0, -1
    while True:
        chunk = source.read(16)
        if len(chunk) != 16:
            return None
        kind, stamp, size, check = unpack_from("<4sIII", chunk)
        if size > 384 * 1024 or stamp < previous or stamp > 0x78000000:
            return None
        payload = source.read(size)
        if len(payload) != size or crc32(payload) != check:
            return None
        digest.update(chunk)
        digest.update(payload)
        if kind == b"DONE":
            if (not frames or size != 4 or int.from_bytes(payload, "little") != frames or
                    source.tell() != info.st_size or source.read(1)):
                return None
            break
        if size < 12 or stamp == previous or (kind != b"KEYF" and (not frames or kind != b"DELT")):
            return None
        frames += 1
        previous = stamp
    data = json.dumps({"schema": 1, "id": match, "server": "match", "replay": {
        "format": "OVAREP02", "bytes": info.st_size, "sha256": digest.hexdigest()}}).encode("ascii")
    with _lock:
        _cache[identity] = data
        if len(_cache) > 64:
            _cache.popitem(last=False)
    return data


TRANSFER_ROUTES = {
    "/ova-transfer/descriptor": (".ovareplay", True),
    "/ova-transfer/media": (".ovareplay", False),
    "/ova-transfer/highlight/descriptor": ("-highlight.ovareplay", True),
    "/ova-transfer/highlight/media": ("-highlight.ovareplay", False),
}
for candidate in range(1, 4):
    TRANSFER_ROUTES[f"/ova-transfer/arena/{candidate}/descriptor"] = (f"-arena{candidate}.ovareplay", True)
    TRANSFER_ROUTES[f"/ova-transfer/arena/{candidate}/media"] = (f"-arena{candidate}.ovareplay", False)


def send_replay(handler, path, source, stat, match, is_descriptor, body):
    data = descriptor(source, stat, match)
    if data is None:
        handler.send_error(404)
        return
    if not is_descriptor:
        data = None
        source.seek(0)
    handler.send_response(200)
    handler.send_header("Content-Type", "application/json" if is_descriptor else "application/octet-stream")
    handler.send_header("X-Content-Type-Options", "nosniff")
    handler.send_header("Cache-Control", "no-store")
    handler.send_header("Content-Length", str(len(data) if data is not None else stat.st_size))
    handler.end_headers()
    if body:
        if data is None:
            shutil.copyfileobj(source, handler.wfile, 256 * 1024)
        else:
            handler.wfile.write(data)


def serve_replay(handler, roots, body=True):
    if len(handler.headers.get_all("Authorization", [])) != 1:
        handler.send_error(404)
        return True
    race = re.fullmatch(r"/ova-transfer/race/(descriptor|media)", handler.path)
    if race:
        auth = re.fullmatch(r"Bearer ([0-9a-f]{32})", handler.headers.get("Authorization", ""))
        if auth:
            for root in roots:
                path = root / f"race-{auth[1]}.ovareplay"
                if path.is_symlink():
                    continue
                try:
                    with path.open("rb") as source:
                        stat = fstat(source.fileno())
                        if not 96 < stat.st_size <= 1024 * 1024 * 1024:
                            continue
                        send_replay(handler, path, source, stat, 1, race[1] == "descriptor", body)
                        return True
                except FileNotFoundError:
                    continue
                except (BrokenPipeError, ConnectionResetError):
                    return True
        handler.send_error(404)
        return True
    route = TRANSFER_ROUTES.get(handler.path)
    if route is None:
        round_clip = re.fullmatch(r"/ova-transfer/round/([1-9][0-9]{0,4})/(descriptor|media)", handler.path)
        if round_clip is None or int(round_clip[1]) > 65535:
            return False
        route = (f"-round{round_clip[1]}.ovareplay", round_clip[2] == "descriptor")
    suffix, is_descriptor = route
    auth = re.fullmatch(r"Bearer ([0-9a-f]{32})", handler.headers.get("Authorization", ""))
    if auth:
        for root in roots:
            try:
                epochs = (root / "current").read_text("ascii").split()
                for epoch in epochs[:2]:
                    if not re.fullmatch(r"[0-9a-f]{8}", epoch):
                        continue
                    for path in root.glob(epoch + "-*-" + auth[1] + suffix):
                        fields = path.name[:-len(suffix)].split("-")
                        if (len(fields) != 3 or not re.fullmatch(r"[0-9]{1,10}", fields[1]) or
                                not 1 <= int(fields[1]) <= 2147483646 or path.is_symlink() or not path.is_file()):
                            continue
                        with path.open("rb") as source:
                            stat = fstat(source.fileno())
                            if suffix != ".ovareplay" and stat.st_size > 8 * 1024 * 1024:
                                continue
                            send_replay(handler, path, source, stat, int(fields[1]), is_descriptor, body)
                            return True
            except FileNotFoundError:
                continue
            except (BrokenPipeError, ConnectionResetError):
                return True
    handler.send_error(404)
    return True


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", required=True, type=int)
    parser.add_argument("roots", nargs="+", type=Path)
    args = parser.parse_args()

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if not serve_replay(self, args.roots):
                self.send_error(404)

    ThreadingHTTPServer(("", args.port), Handler).serve_forever()
