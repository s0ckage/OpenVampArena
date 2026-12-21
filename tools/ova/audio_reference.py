#!/usr/bin/env python3
"""Measure a fixed, local Windows audio reference with an isolated OVA profile."""

import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import statistics
import subprocess


def read_text(path):
    return path.read_text(encoding="utf-8", errors="replace") if path.is_file() else ""


def metrics(path, expected):
    with path.open(newline="") as source:
        rows = list(csv.DictReader(source))
    if len(rows) != expected:
        raise ValueError(f"Expected {expected} frames, recorded {len(rows)}")
    intervals = sorted(int(row["interval_us"]) for row in rows if int(row["interval_us"]) > 0)
    if len(intervals) < expected - 1:
        raise ValueError("Missing positive frame intervals")

    def percentile(p):
        return intervals[(p * len(intervals) - 1) // 1000] / 1000

    return {
        "frames": len(rows),
        "focusedFrames": sum(int(row["focused"]) for row in rows),
        "averageFps": 1_000_000 / statistics.mean(intervals),
        "onePercentLowFps": 1000 / percentile(990),
        "pointOnePercentLowFps": 1000 / percentile(999),
        "p95FrameMs": percentile(950),
        "p99FrameMs": percentile(990),
    }


def measure(runtime, output, mode, frames):
    home = output / mode
    game = home / "openvamparena"
    game.mkdir(parents=True)
    (game / "q3config.cfg").write_text(
        "seta ova_assetSetupDone 1\nseta ova_namePromptDone 1\nseta ova_titleIntroDone 1\n",
        encoding="ascii",
    )
    (game / "audio-reference.cfg").write_text(
        "team free\nwait 160\ns_info\n"
        f"frameTrace {frames}\nplay sound/items/n_health.wav\nwait 45\n"
        "play sound/items/n_health.wav\nwait 45\nplay sound/items/n_health.wav\n"
        f"wait {frames}\nframeTrace save\nwait 20\nquit\n",
        encoding="ascii",
    )
    binary = runtime / "openvamparena.x64.exe"
    values = dict(
        fs_basepath=runtime, fs_homepath=home, fs_homeconfigpath=home, fs_homedatapath=home,
        fs_homestatepath=home, fs_game="openvamparena", fs_basegame="baseoa", ova_assetMode="oa",
        fs_qlSteamRoot=home / "absent-steam", developer=1, logfile=2, net_enabled=0, sv_public=0,
        cl_renderer="vulkan", r_fullscreen=0, r_mode=3, r_swapInterval=0, com_maxfps=125,
        com_maxfpsUnfocused=125, s_volume=.15, s_musicVolume=0, activeAction="exec audio-reference.cfg",
    )
    if mode != "default":
        values.update(s_useOpenAL=0, s_driver="dsound" if mode == "directsound" else "wasapi")
    if mode == "wasapi-48k":
        values["s_khz"] = 48
    options = [argument for key, value in values.items() for argument in ("+set", key, str(value))]
    env = dict(os.environ, APPDATA=str(home / "roam"), LOCALAPPDATA=str(home / "local"),
               ALSOFT_LOGLEVEL="3", ALSOFT_LOGFILE=str(home / "openal.log"))
    with (home / "client.log").open("wb") as log:
        subprocess.run([binary, *options, "+devmap", "oa_dm1"], cwd=runtime, env=env,
                       stdout=log, stderr=subprocess.STDOUT, timeout=90, check=True)
    console = read_text(game / "qconsole.log")
    if "Sound initialization successful" not in console or "CL_InitCGame:" not in console:
        raise RuntimeError(f"{mode} did not initialize audio and enter the test map")
    receipt_prefixes = ("Output rate:", "OpenVampArena OpenAL:", "Version:", "Device:", "WASAPI stream latency",
                        "WASAPI buffer", "Using WASAPI", "Using DirectSound", "Using SDL")
    openal_terms = ("Selected backend", "Using playback backend", "Opened device", "Update size", "Buffer size",
                    "pre-reset", "post-reset", "Got min period", "mix format", "WASAPI", "HRTF disabled", "device period")
    return {
        "requestedMode": mode,
        "console": list(dict.fromkeys(line.strip() for line in console.splitlines()
                                      if line.lstrip("^5 ").startswith(receipt_prefixes)
                                      or line.strip().partition(" ")[2] in ("samples", "speed"))),
        "openal": [line for line in read_text(home / "openal.log").splitlines()
                   if any(term.lower() in line.lower() for term in openal_terms)],
        "frameTrace": metrics(next((game / "qa").glob("frame-trace-*.csv")), frames),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runtime", type=lambda value: Path(value).resolve())
    parser.add_argument("output", type=lambda value: Path(value).resolve())
    parser.add_argument("--mode", action="append", choices=("default", "wasapi", "wasapi-48k", "directsound"))
    parser.add_argument("--frames", type=int, default=1200)
    args = parser.parse_args()
    if os.name != "nt" or args.frames < 1000:
        parser.error("A Windows client and at least 1,000 frames per run are required")
    args.output.mkdir(parents=True)
    results = {"engineSha256": hashlib.sha256((args.runtime / "openvamparena.x64.exe").read_bytes()).hexdigest(),
               "latencyMeaning": "Backend-reported stream/buffer values and engine frame timings. No physical latency measurement.",
               "runs": []}
    for mode in args.mode or ("default", "wasapi", "wasapi-48k", "directsound"):
        results["runs"].append(measure(args.runtime, args.output, mode, args.frames))
        (args.output / "result.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
