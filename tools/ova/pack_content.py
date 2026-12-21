# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the numbered release PK3s from the reviewed inputs, in search order."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

BASE = ("pak0", "pak1-maps", "pak2-players-mature", "pak2-players", "pak4-textures",
        "pak5-TA", "pak6-misc", "pak6-patch085", "pak6-patch088", "pak_ova_stock_courses")
GAME = ("openvamparena", "pak_ova_gamecode", "zzz_ova_players")
INPUTS = tuple("baseoa/" + n + ".pk3" for n in BASE) + tuple("openvamparena/" + n + ".pk3" for n in GAME)
OUTPUTS = tuple(name.split("/")[0] + f"/ova{i:02d}.pk3" for i, name in enumerate(INPUTS))
GROUPS = ("Interface and effects", "Map previews", "Players", "Items and scenery",
          "Surfaces and skies", "Weapons", "Audio", "Bots", "Shaders and scripts",
          "Maps and navigation", "Arena content", "Game and UI", "Player materials and animation")


def digest(file):
    with file.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def category(key):
    if key.startswith(("models/weapons", "models/weaphits/", "models/ammo/")):
        return 5
    if key.startswith("models/players/"):
        return 2
    return {"levelshots": 1, "models": 3, "textures": 4, "env": 4, "sound": 6, "music": 6,
            "botfiles": 7, "scripts": 8, "glsl": 8}.get(key.partition("/")[0], 0)


def omit(key, maps):
    if key.startswith("demos/") or key == "video/idlogo.roq" or key.endswith(".cfg.org"):
        return "legacy"
    if key.startswith("levelshots/") and PurePosixPath(key).stem not in maps:
        return "orphan preview"
    return None


# Restrict build overrides to reviewed master files. Never follow archive paths.
RELEASE_ROOT = Path(__file__).resolve().parents[2] / "media/release-masters"
RELEASE_MASTERS = {p.relative_to(RELEASE_ROOT).as_posix(): p for p in RELEASE_ROOT.rglob("*")
                   if p.suffix in {".png", ".tga", ".wav"} and p.is_file()}


def normalize_notice(name, raw):
    """Keep the complete conversion recipe without workstation directories."""
    if name in RELEASE_MASTERS:
        return RELEASE_MASTERS[name].read_bytes()
    if name.lower() != "licenses/ova_gore/drip_sound_source.json":
        return raw
    record = json.loads(raw)
    for row in record["sources"]:
        args = row["conversion"]
        for pos, key in ((0, "member"), (-1, "output")):
            leaf = args[pos].replace("\\", "/").split("/")[-1]
            if not leaf or leaf != PurePosixPath(row[key]).name:
                raise ValueError("Unexpected drip conversion input or output")
            args[pos] = leaf
    return (json.dumps(record, indent=2, ensure_ascii=False) + "\n").encode("utf-8")


def build(source, target, approved):
    if source.resolve() == target.resolve():
        raise ValueError("Build in a separate directory")
    for member in INPUTS:
        if digest(source / member) != approved[member]:
            raise ValueError("Unrecognized input: " + member)
    with ZipFile(source / INPUTS[9]) as z:
        maps = {PurePosixPath(n).stem.lower() for n in z.namelist() if n.endswith(".bsp")}
    active, redundant, removed, notices = {}, [], [], {}
    for i, member in enumerate(INPUTS):
        with ZipFile(source / member) as z:
            seen = set()
            for info in z.infolist():
                if info.is_dir():
                    continue
                n = info.filename
                key = n.lower()
                if key in seen or "\\" in n or ":" in n or n.startswith("/") or ".." in n.split("/"):
                    raise ValueError((member, n))
                seen.add(key)
                raw = normalize_notice(n, z.read(info))
                sha = hashlib.sha256(raw).hexdigest()
                reason = omit(key, maps) if i < 9 else None
                if reason:
                    removed.append((member, n, reason))
                    continue
                if key in active:
                    old = active.pop(key)
                    if any(x in key for x in ("copying", "readme", "credits", "license")):
                        notices[(old[0], old[1])] = old[2]
                    redundant.append((INPUTS[old[0]], old[1], old[2], member))
                active[key] = (i, n, sha)
    missing = maps - {PurePosixPath(n).stem for n in active if n.startswith("levelshots/")}
    if missing:
        raise ValueError(("Missing map preview", missing))
    # Keep the exact order of the effective shader files, including across patches.
    groups = [[] for _ in OUTPUTS]
    for key, entry in sorted(active.items(), key=lambda row: -row[1][0]):
        i = entry[0]
        groups[i if i >= 9 else category(key)].append(entry)
    for (i, n), expected in notices.items():
        path = target / "LICENSES" / "OpenArena" / "originals" / BASE[i] / n
        path.parent.mkdir(parents=True, exist_ok=True)
        with ZipFile(source / INPUTS[i]) as z:
            path.write_bytes(z.read(n))
        if digest(path) != expected:
            raise ValueError("Notice mismatch")
    outputs = {}
    checked = {}
    for index, rows in enumerate(groups):
        dest = target / OUTPUTS[index]
        dest.parent.mkdir(parents=True, exist_ok=True)
        if index in (9, 11, 12):
            # Preserve pure checksums for the maps, VM bundle and player pack.
            import shutil
            shutil.copyfile(source / INPUTS[index], dest)
        else:
            with ZipFile(dest, "w", compression=ZIP_DEFLATED, compresslevel=6) as out:
                for i in range(12, -1, -1):
                    with ZipFile(source / INPUTS[i]) as src:
                        for origin, name, sha in rows:
                            if origin == i:
                                item = ZipInfo(name, (2000, 1, 1, 0, 0, 0))
                                item.create_system = 3
                                item.external_attr = 0o100644 << 16
                                out.writestr(item, normalize_notice(name, src.read(name)), compress_type=ZIP_DEFLATED, compresslevel=6)
        with ZipFile(dest) as z:
            for info in z.infolist():
                if info.is_dir():
                    continue
                key = info.filename.lower()
                sha = hashlib.sha256(z.read(info)).hexdigest()
                if key in checked or active[key][2] != sha:
                    raise ValueError(("Shadowed or changed release asset", key))
                checked[key] = sha
        outputs[OUTPUTS[index]] = dict(sha256=digest(dest), group=GROUPS[index], members=len(rows))
    if checked.keys() != active.keys():
        raise ValueError("Lost release assets")
    return dict(inputs=approved, outputs=outputs, maps=len(maps), active=active,
                superseded=redundant, omitted=removed)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("report", type=Path)
    args = parser.parse_args()
    approved = json.loads(Path(__file__).with_name("content_inputs.json").read_bytes())
    report = build(args.input, args.output, approved)
    args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

