#!/usr/bin/env python3
"""Compile validated OVA map jobs outside the server's frame loop."""
import argparse
from contextlib import redirect_stderr, redirect_stdout
import errno
import secrets
import os
from pathlib import Path
import shutil
import sys
import subprocess
import tempfile
import time
from zipfile import BadZipFile, ZipFile
from zlib import error as DeflateError

sys.path.insert(0, str(Path(__file__).resolve().parent))
from main import build, find_compiler, gameplay_bytes_checksum, sha
from map_id import RACE_ANIMATED_GATE_REVISION, ID, RACE_CURVE_RECIPES, RACE_VARIATION_REVISION, parse
from race import RaceChapterPlanError, RaceSourceProbeError
from map_similarity import MapHistory, SimilarMapError, map_signature
RACE = (
    {"length":8192,"difficulty":"easy","course_style":"arena"},
    {"length":16384,"difficulty":"flow","course_style":"hybrid"},
    {"length":24576,"difficulty":"sport","course_style":"open"},
)
MAX_PACKAGE_SIZE = 64 * 1024 * 1024
MAX_PACKAGE_UNPACKED = 128 * 1024 * 1024
MAX_PACKAGE_ENTRIES = 512


def recipe(code):
    revision, mode, slot, seed = parse(code)
    if mode == "race":
        options = {"seed": seed, "layout_revision": revision, **RACE[slot-1]}
        if revision in (RACE_VARIATION_REVISION, *RACE_CURVE_RECIPES):
            options.update(course_style="auto", variation=(60, 68, 80)[slot-1])
        return "race", options


def keep_existing_package(existing, rebuilt, name, race):
    """Preserve the published BSP when a recompile only changes rendering."""
    if not existing.is_file() or existing.stat().st_size > MAX_PACKAGE_SIZE:
        return False
    bsp, key = f"maps/{name}.bsp", f"maps/{name}.racekey"
    try:
        with ZipFile(existing) as old, ZipFile(rebuilt) as new:
            entries = old.namelist()
            if (len(entries) != len(set(entries)) or set(entries) != set(new.namelist())
                    or old.getinfo(bsp).file_size > MAX_PACKAGE_SIZE
                    or race and old.getinfo(key).file_size != 64):
                return False
            # Bound decompression and reject stale or foreign non-BSP members.
            if any(old.getinfo(member).file_size != new.getinfo(member).file_size
                   for member in entries if member != bsp):
                return False
            original_course = gameplay_bytes_checksum(old.read(bsp))
            if race and old.read(key) != original_course.encode("ascii"):
                return False
            if any(old.read(member) != new.read(member) for member in entries if member not in (bsp, key)):
                return False
    except (BadZipFile, DeflateError, OSError, RuntimeError, ValueError):
        return False
    with ZipFile(rebuilt) as package:
        course = gameplay_bytes_checksum(package.read(bsp))
    if original_course != course:
        raise ValueError(f"Map {name} already has different validated collision geometry. Use a new Map ID.")
    return True


def build_job(game, code, compiler, workspace=None, phase_file=None):
    def progress(stage):
        write_receipt(phase_file, f"{code} {stage}\n")
    mode, options = recipe(code)
    if phase_file is not None:
        progress("GENERATE")
    queue = game / "mapgen"
    marker = queue / "random-request"
    history = None
    try:
        with marker.open("rb") as request:
            if request.read(16) == (code + "\n").encode("ascii"):
                history = MapHistory(queue / "structure-history.json", code)
    except FileNotFoundError:
        pass

    signature = None

    def source_check(scene):
        nonlocal signature
        signature = map_signature(scene)
        history.check(code, signature)

    name = "ova_gen_" + code
    out = game / ("map_" + name + ".pk3")
    with tempfile.TemporaryDirectory(prefix="build-",dir=workspace or game/"mapgen") as temp:
        folder, report = build(mode,options,Path(temp),compiler_path=compiler,
                               no_download=True,quality="draft",server_map=name,
                               progress=progress if phase_file is not None else None,
                               source_check=source_check if history else None)
        pkg = folder / (name + ".pk3")
        if pkg.stat().st_size > MAX_PACKAGE_SIZE:
            raise ValueError("Generated map exceeds 64 MiB")
        try:
            with ZipFile(pkg) as archive:
                entries = archive.infolist()
                if (len(entries) > MAX_PACKAGE_ENTRIES or
                        any(item.file_size > MAX_PACKAGE_SIZE for item in entries) or
                        sum(item.file_size for item in entries) > MAX_PACKAGE_UNPACKED):
                    raise ValueError(f"Generated PK3 exceeds expansion limits for {name}")
                names = [item.filename for item in entries]
                maps = [item for item in names if item.endswith(".bsp")]
                if (maps != [f"maps/{name}.bsp"] or len(set(names)) != len(names)
                        or archive.testzip() is not None):
                    raise ValueError(f"Generated PK3 failed archive validation for {name}")
        except (BadZipFile, DeflateError) as exc:
            raise ValueError(f"Generated PK3 could not be read for {name}") from exc
        if sha(pkg) != report["pk3_sha256"]:
            raise ValueError(f"Generated PK3 checksum changed after validation for {name}")
        if keep_existing_package(out, pkg, name, mode == "race"):
            print(f"OVA MapGenerator: kept the existing BSP for {name}", flush=True)
            digest = sha(out)
        else:
            pkg.replace(out)
            digest = report["pk3_sha256"]
        if history:
            try:
                history.remember(code, signature)
            except (OSError, ValueError) as error:
                print(f"OVA MapGenerator: could not save history for {code}: {error}", flush=True)
        return digest


def bootstrap(game, compiler):
    """Compile before serving. Never restart into a stale or incomplete PK3."""
    queue = game / "mapgen"
    queue.mkdir(parents=True, exist_ok=True)
    config = queue / "race-start.cfg"
    config.unlink(missing_ok=True)
    for _ in range(5):
        code = f"{RACE_ANIMATED_GATE_REVISION}11{1 + secrets.randbelow(2147483646):010d}"
        try:
            build_job(game, code, compiler)
        except (SimilarMapError, RaceChapterPlanError, RaceSourceProbeError):
            continue
        name = "ova_gen_" + code
        write_receipt(config, f"map {name}\n")
        return name
    raise RuntimeError("No valid Race layout after five attempts")


def failed_job(code, error):
    state = "FAIL"
    if isinstance(error, SimilarMapError):
        state = "SIMILAR"
    elif isinstance(error, (RaceChapterPlanError, RaceSourceProbeError)):
        state = "RETRY"
    return f"{code} {state}\n"


def write_receipt(receipt, result):
    pending = receipt.with_suffix(".tmp")
    pending.write_text(result, encoding="ascii", newline="\n")
    # A Windows reader can briefly hold the previous file without delete sharing.
    try:
        for attempt in range(6):
            try:
                pending.replace(receipt)
                return
            except PermissionError as error:
                if getattr(error, "winerror", None) not in (5, 32) or attempt == 5:
                    raise
                time.sleep(0.02)
    finally:
        pending.unlink(missing_ok=True)


def run_local(game, code, compiler=None):
    queue = game / "mapgen"
    queue.mkdir(parents=True, exist_ok=True)
    receipt = queue / "local-receipt"
    workspace = queue / "local-work"
    with (queue / "local.log").open("w", encoding="utf-8") as log:
        with redirect_stdout(log), redirect_stderr(log):
            try:
                recipe(code)
                if workspace.exists():
                    shutil.rmtree(workspace)
                workspace.mkdir()
                if compiler is None:
                    if os.name == "nt":
                        compiler, _ = find_compiler(tools_dir=queue / "tools")
                    else:
                        compiler = Path("/usr/bin/q3map2")
                        if not compiler.is_file():
                            raise RuntimeError("Install q3map2 at /usr/bin/q3map2.")
                digest = build_job(game, code, compiler, workspace=workspace, phase_file=queue/"local-progress")
                result = f"{code} PASS {digest}\n"
            except (RuntimeError, ValueError, OSError, AssertionError, subprocess.SubprocessError) as exc:
                print(f"OVA MapGenerator: {exc}")
                result = failed_job(code, exc)
            finally:
                if workspace.is_dir() and not workspace.is_symlink():
                    workspace.rmdir()
    write_receipt(receipt, result)


def run(game, compiler):
    queue = game / "mapgen"
    queue.mkdir(parents=True, exist_ok=True)
    # Reuse the same lock file across worker restarts.
    with (queue / "worker.lock").open("a+b") as lock:
        lock.seek(0)
        try:
            if os.name == "nt":
                import msvcrt
                msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
            else:
                import fcntl
                fcntl.flock(lock.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError as error:
            if error.errno not in (errno.EACCES, errno.EAGAIN):
                raise
            raise SystemExit("A map generator already serves this profile.") from None
        try:
            serve_requests(game, queue, compiler)
        finally:
            if os.name == "nt":
                msvcrt.locking(lock.fileno(), msvcrt.LK_UNLCK, 1)


def serve_requests(game, queue, compiler):
    request, receipt = queue/"request", queue/"receipt"
    while True:
        job = queue/"working"
        if not job.is_file() and not request.is_file():
            time.sleep(.15)
            continue
        if not job.is_file():
            try:
                request.replace(job)
            except FileNotFoundError:
                # The server can expire an unclaimed request.
                continue
        code = ""
        try:
            if job.stat().st_size > 32:
                continue
            code = job.read_text(encoding="ascii").strip()
            recipe(code)
            digest = build_job(game,code,compiler,phase_file=queue/"progress")
            write_receipt(receipt, f"{code} PASS {digest}\n")
        except (RuntimeError, ValueError, OSError, AssertionError, subprocess.SubprocessError) as exc:
            print(f"OVA MapGenerator: {exc}",flush=True)
            if ID.fullmatch(code):
                write_receipt(receipt, failed_job(code, exc))
        finally:
            job.unlink(missing_ok=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game",type=Path,required=True)
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--once", metavar="MAP_ID")
    action.add_argument("--bootstrap", action="store_true")
    parser.add_argument("--compiler", type=Path)
    parser.add_argument("--compiler-sha256")
    args = parser.parse_args()
    compiler = args.compiler.resolve() if args.compiler else None
    if compiler is not None or args.compiler_sha256 is not None or not args.once:
        if compiler is None or args.compiler_sha256 is None:
            parser.error("Supply --compiler and --compiler-sha256 together")
        if not compiler.is_file() or sha(compiler) != args.compiler_sha256:
            raise SystemExit("Compiler SHA-256 mismatch")
    if args.bootstrap:
        bootstrap(args.game.resolve(), compiler)
    elif args.once:
        run_local(args.game.resolve(), args.once, compiler)
    else:
        run(args.game.resolve(), compiler)
