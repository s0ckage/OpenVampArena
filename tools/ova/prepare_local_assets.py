#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare the optional client caches before gameplay begins."""

from argparse import ArgumentParser
from concurrent.futures import ProcessPoolExecutor
from contextlib import nullcontext, redirect_stdout
import multiprocessing
import os
from pathlib import Path
import re
import sys
from zipfile import BadZipFile, ZipFile

if sys.version_info < (3, 10):
    sys.exit("OpenVampArena base game setup needs Python 3.10 or newer.")

# The engine starts Python in isolated mode. Import only the packaged tools.
sys.path.insert(0, str(Path(__file__).resolve().parent))
import author_local_taunts
import prepare_local_hq
import prepare_ql_weapon_materials
from prepare_local_maps import prepare_maps
from local_asset_cache import CacheNeedsPreparation, cache_lock, save_status


def available_memory():
    if sys.platform == "win32":
        import ctypes

        class MemoryStatus(ctypes.Structure):
            _fields_ = [("length", ctypes.c_uint32), ("load", ctypes.c_uint32),
                        ("total", ctypes.c_uint64), ("available", ctypes.c_uint64),
                        ("paging_total", ctypes.c_uint64), ("paging_available", ctypes.c_uint64),
                        ("virtual_total", ctypes.c_uint64), ("virtual_available", ctypes.c_uint64),
                        ("extended_available", ctypes.c_uint64)]

        status = MemoryStatus()
        status.length = ctypes.sizeof(status)
        return status.available if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status)) else 0
    try:
        return os.sysconf("SC_AVPHYS_PAGES") * os.sysconf("SC_PAGE_SIZE")
    except (AttributeError, OSError, ValueError):
        return 0


def worker_count():
    cpu = getattr(os, "process_cpu_count", os.cpu_count)() or 1
    if hasattr(os, "sched_getaffinity"):
        cpu = min(cpu, len(os.sched_getaffinity(0)))
    gib = 1024 ** 3
    return max(1, min(6, (cpu - 1) // 2, (available_memory() - gib) // gib))


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path)
    parser.add_argument("directory", type=Path)
    parser.add_argument("job")
    parser.add_argument("--verify-only", action="store_true")
    parser.add_argument("--base-only", action="store_true", help="Compatibility flag for older engines; a preparation includes HQ models")
    parser.add_argument("--maps-only", action="store_true", help="Prepare only locally owned map packages")
    parser.add_argument("--legacy-map-directory", type=Path)
    parser.add_argument("--jobs", type=int, choices=range(1, 7), help="Limit concurrent model generation")
    options = parser.parse_args()
    map_directory = options.directory / "maps"
    legacy = [Path(__file__).resolve().parents[2] / "baseoa"]
    if options.legacy_map_directory:
        if not options.legacy_map_directory.is_absolute():
            parser.error("The legacy map directory must be an absolute path")
        legacy.append(options.legacy_map_directory)
    if not options.directory.is_absolute() or not re.fullmatch(r"[0-9a-f]{16}", options.job):
        parser.error("Invalid private cache directory or job marker")

    os.umask(0o077)
    if hasattr(os, "nice"):
        os.nice(10)
    workers = 1 if options.verify_only or options.maps_only else min(worker_count(), options.jobs or 6)
    models = sorted(author_local_taunts.RECIPES)
    total = 1 if options.maps_only else 1 + len(models) * 4 + len(prepare_local_hq.WEAPON_PARTS)
    done = 0
    hq_ready = False

    def status(phase, asset=""):
        if not options.verify_only:
            save_status(options.directory, f"{options.job} {phase} {done} {total} {asset or '-'}\n")

    def reporters(build_phase):
        def report(event, asset):
            nonlocal done
            if event == "finished":
                done += 1
            phase = {"checking": 2, "generating": build_phase, "finished": build_phase,
                     "validating": 5, "saving": 6}[event]
            status(phase, asset)
        return report

    try:
        with cache_lock(options.directory, verify_only=options.verify_only):
            log_path = Path(os.devnull) if options.verify_only else options.directory / "preparation.log"
            with log_path.open("w", encoding="utf8") as log, redirect_stdout(log):
                try:
                    source = options.installation / "baseq3/pak00.pk3"
                    def stage_maps(archive):
                        if not options.verify_only:
                            map_directory.mkdir(parents=True, exist_ok=True)
                        return prepare_maps(archive, map_directory, legacy, verify_only=options.verify_only)

                    with ZipFile(source) as archive:
                        inventory = () if options.maps_only else tuple(prepare_ql_weapon_materials.stock_materials(archive))
                        total += len(inventory)
                        status(2, "maps")
                        if options.maps_only:
                            count = stage_maps(archive)
                            if not count:
                                raise ValueError("No stock map packages match the local Steam archive")
                            done = 1
                            status(7)
                            return 4
                        if not any(name.startswith("models/players/") for name in archive.namelist()):
                            raise ValueError("No supported player model paths in the source archive")
                        try:
                            stage_maps(archive)
                        except PermissionError as error:
                            print(f"Local map staging requires write access: {error}. Continuing with player assets.")
                        done += 1
                        status(2)
                    print(f"Model preparation workers: {workers}.")
                    pool = (ProcessPoolExecutor(max_workers=workers, mp_context=multiprocessing.get_context("spawn"))
                            if workers > 1 else nullcontext())
                    with pool as executor:
                        settings = dict(cache_dir=options.directory, executor=executor, workers=workers)
                        taunts = author_local_taunts.prepare(options.installation, options.directory, models,
                                                         report=reporters(4), **settings)
                        if not any("fallback" not in entry for entry in taunts["exports"].values()):
                            raise ValueError("No supported taunt models could be prepared")
                        doom_hq_join = taunts["exports"].get("doom", {}).get("hq_join")
                        hq = prepare_local_hq.prepare(options.installation, options.directory, models,
                                                         report=reporters(3), doom_hq_join=doom_hq_join, **settings)
                        materials = prepare_ql_weapon_materials.prepare(
                            options.installation, options.directory, inventory, reporters(9),
                            executor=executor, workers=workers)
                    print(f"Local weapon materials: {materials['generated']} baked, "
                          f"{len(materials['exports']) - materials['generated']} verified or resumed.")
                    hq_ready = any("fallback" not in entry for entry in hq["exports"].values())
                    print(f"Private owner test. Taunts {taunts['generated']} generated.")
                    status(7)
                except (OSError, RuntimeError, ValueError, BadZipFile, KeyError) as error:
                    print(f"Steam asset preparation failed: {error}")
                    status(8)
                    return 1
    except CacheNeedsPreparation:
        return 3
    except OSError as error:
        parser.exit(1, f"Steam asset cache unavailable: {error}\n")
    return 0 if hq_ready else 4


if __name__ == "__main__":
    multiprocessing.freeze_support()
    raise SystemExit(main())
