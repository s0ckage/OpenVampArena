# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage a verified Dedicated archive next to the running installation."""
import argparse
import hashlib
import json
import io
import re
import os
from pathlib import Path
import stat
import sys
import tarfile
import tempfile
import time
import zipfile

if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parent))
import update_client as trust

INVENTORY = "runtime/INSTALL-MANIFEST.json"
BUILD = "runtime/BUILD-INFO.json"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def version(text):
    parts = [int(n) for n in text.split(".")]
    require(text == ".".join(map(str, parts)), "Invalid version")
    return trust.version_tuple(parts)


def installed(current):
    platform = "Windows" if trust.WINDOWS else "Linux"
    old = json.loads(trust.checked(current, BUILD).read_bytes())
    require(trust.OVA and trust.PROJECT == "OpenVampArena" and old["role"] == "Dedicated"
            and old["platform"] == platform, "Invalid current server")
    return version(old["version"])


def verify_offer(current, name, data):
    old = installed(current)
    platform = "Windows" if trust.WINDOWS else "Linux"
    suffix = ".zip" if trust.WINDOWS else ".tar.gz"
    require("delegation" not in data, "Dedicated approval must come from the owner")
    trust.verify_ed25519(data, trust.PUBLIC_KEY)
    v = trust.version_tuple(data["version"])
    text = ".".join(map(str, data["version"]))
    expected = f"{trust.PROJECT}-v{text}-{platform}-x64-Dedicated{suffix}"
    require(data["type"] == "archive-release-v2" and data["project"] == trust.PROJECT and
            data["repo"] == trust.REPO and data["platform"] == platform and
            data["name"] == expected == name and v > old and
            v >= trust.version_tuple(trust.VERSION) and 0 < data["size"] <= trust.MAX_BYTES and
            data["issued"] <= time.time() < data["expires"] <= data["issued"]+90*86400,
            "Wrong, stale or non-increasing server release")
    return text


def latest(current, destination=None):
    """Fetch only a stable, immutable owner release for this server platform."""
    current = current.resolve(strict=True)
    old = installed(current)
    suffix = "-Windows-x64-Dedicated.zip" if trust.WINDOWS else "-Linux-x64-Dedicated.tar.gz"
    pattern = re.compile(re.escape(trust.PROJECT) + r"-v([0-9]+(?:\.[0-9]+){1,3})" + re.escape(suffix))
    index = io.BytesIO()
    trust.request("?per_page=50", index, 8*1024**2)
    options = {}
    for row in json.loads(index.getvalue()):
        if row.get("draft", True) or row.get("prerelease", True) or row.get("immutable") is not True:
            continue
        assets = [a for a in row["assets"] if a.get("state") == "uploaded"]
        for archive in assets:
            match = pattern.fullmatch(archive["name"])
            if not match or row["tag_name"] != "v"+match[1]:
                continue
            candidate = version(match[1])
            if candidate <= old:
                continue
            signatures = [a for a in assets if a["name"] == trust.SUMS]
            require(len(signatures) == 1 and candidate not in options, "Inconsistent server release")
            options[candidate] = (archive, signatures[0])
    if not options:
        return None
    archive, signature = options[max(options)]
    require(0 < signature["size"] <= trust.SUMS_LIMIT, "Invalid server signature size")
    with tempfile.TemporaryDirectory(prefix=".ova-download-", dir=current.parent) as folder:
        side = Path(folder) / signature["name"]
        target = Path(folder) / archive["name"]
        trust.download(signature, side, False)
        data = json.loads(trust.release_record(side.read_bytes(), target.name))
        text = verify_offer(current, target.name, data)
        require(archive["size"] == data["size"] and archive["digest"] == "sha256:"+data["sha256"],
                "Server download differs from signed metadata")
        if destination is None:
            return text
        require(destination.parent.resolve(strict=True) == current.parent and not os.path.lexists(destination),
                "Choose an unused sibling directory")
        trust.download(archive, target, False)
        return stage(current, target, destination)


def stage(current, archive, destination):
    current = current.resolve(strict=True)
    platform = "Windows" if trust.WINDOWS else "Linux"
    require(destination.parent.resolve(strict=True) == current.parent and
            not os.path.lexists(destination), "Choose a new sibling directory")
    side = archive.with_name(trust.SUMS)
    require(side.is_file() and not side.is_symlink() and side.stat().st_size <= trust.SUMS_LIMIT,
            "Missing server release signature")
    data = json.loads(trust.release_record(side.read_bytes(), archive.name))
    text = verify_offer(current, archive.name, data)
    require(archive.is_file() and not archive.is_symlink() and archive.stat().st_size == data["size"],
            "Missing or incomplete server package")
    with tempfile.TemporaryDirectory(dir=current.parent, prefix=".ova-verify-") as tmp:
        root = Path(tmp)/"server"
        root.mkdir()
        records, names = {}, set()
        total = 0
        def accept(name, size, mode, src):
            nonlocal total
            target = trust.checked(root, name)
            total += size
            require(size >= 0 and total <= trust.MAX_BYTES and len(names)<20000 and
                    name.casefold() not in names and mode in (0o644,0o755), "Unsafe server member")
            names.add(name.casefold())
            target.parent.mkdir(parents=True,exist_ok=True)
            h = hashlib.sha256()
            with target.open("xb") as dst:
                left = size
                while left:
                    buf = src.read(min(left,trust.CHUNK))
                    require(buf, "Truncated server member")
                    h.update(buf)
                    dst.write(buf)
                    left -= len(buf)
                require(not src.read(1), "Oversized server member")
            target.chmod(mode)
            records[name]=dict(bytes=size,sha256=h.hexdigest(),executable=bool(mode & 0o111))

        # Verify a private copy before processing any path or running any code.
        copy = Path(tmp)/"archive"
        with archive.open("rb") as src, copy.open("xb") as dst:
            left = data["size"]
            while left:
                buf = src.read(min(left,trust.CHUNK))
                require(buf, "Server archive truncated")
                dst.write(buf)
                left -= len(buf)
            require(not src.read(1), "Server archive grew")
        require(trust.sha(copy)==data["sha256"], "Incorrect server digest")
        if trust.WINDOWS:
            with zipfile.ZipFile(copy) as z:
                for item in z.infolist():
                    mode = item.external_attr >> 16
                    require(stat.S_ISREG(mode) and item.orig_filename==item.filename, "Invalid ZIP member")
                    with z.open(item) as src:
                        accept(item.filename,item.file_size,stat.S_IMODE(mode),src)
        else:
            with tarfile.open(copy, "r|gz") as t:
                for item in t:
                    require(item.isfile() and not item.issparse(), "Invalid TAR member")
                    with t.extractfile(item) as src:
                        accept(item.name,item.size,item.mode,src)
        require(INVENTORY in records and BUILD in records and "install-server.py" in records and
                ("bin/openvamparena.ded.x64"+(".exe" if trust.WINDOWS else "")) in records,
                "Incomplete Dedicated installation")
        records.pop(INVENTORY)
        inventory=json.loads((root/INVENTORY).read_bytes())
        build=json.loads((root/BUILD).read_bytes())
        require(inventory["schema"] == 1 and inventory["files"] == records and
                inventory["source"] == build["sourceCommit"] and inventory["platform"]==platform.lower()
                and build["role"]=="Dedicated" and build["platform"]==platform and
                build["version"]==text, "Wrong inventory or server metadata")
        require(not os.path.lexists(destination), "Destination now exists")
        root.rename(destination)
    return text


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("current",type=Path)
    parser.add_argument("archive",type=Path,nargs="?")
    parser.add_argument("destination",type=Path,nargs="?")
    group=parser.add_mutually_exclusive_group()
    group.add_argument("--check",action="store_true",help="Check the public channel without downloading a server")
    group.add_argument("--latest",type=Path,metavar="NEW_DIRECTORY",help="Stage the newest signed server")
    args=parser.parse_args()
    if args.check or args.latest:
        if args.archive or args.destination:
            parser.error("Do not mix online and offline updates")
        result = latest(args.current, args.latest)
        print(("Available " if args.check else "Staged ")+result if result else "No newer public release found")
    elif args.archive and args.destination:
        print("Staged",stage(args.current,args.archive,args.destination))
    else:
        parser.error("Choose --check, --latest NEW_DIRECTORY or ARCHIVE NEW_DIRECTORY")
