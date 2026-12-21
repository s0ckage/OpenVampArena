"""Profile engine cadence and GPU work in a controlled offline Vulkan scene."""
import argparse
import csv
import hashlib
import json
import os
import statistics
import subprocess
from contextlib import contextmanager
from pathlib import Path
from zipfile import ZipFile

BETA = Path(r"D:\OpenVampArena_NEXT\BETA")
EXE = "openvamparena.x64.exe"


@contextmanager
def stage(archive, evidence):
    if os.name != "nt" or BETA.resolve() != BETA or evidence.drive.lower() != BETA.drive.lower():
        raise RuntimeError("A local Windows test directory on the BETA volume is required")
    if BETA == evidence or BETA in evidence.parents:
        raise RuntimeError("Store evidence outside BETA")
    incoming = evidence / "extracted"
    previous = BETA.with_name("BETA-before-archive-test")
    if previous.exists() or incoming.exists() or not (BETA / ".ova-beta-managed.json").is_file():
        raise RuntimeError("Staging conflict; preserve both directories for recovery")
    running = subprocess.check_output(["tasklist", "/FO", "CSV", "/NH"], text=True, errors="replace")
    if any(row and row[0].lower() in (EXE, "openvamparena.ded.x64.exe") for row in csv.reader(running.splitlines())):
        raise RuntimeError("An OVA client or server is running")
    incoming.mkdir()
    with ZipFile(archive) as z:
        paths = set()
        for item in z.infolist():
            path = (incoming / item.filename).resolve()
            if incoming not in path.parents or path in paths or ":" in item.filename:
                raise ValueError("Unexpected archive path: " + item.filename)
            paths.add(path)
        z.extractall(incoming)
    if not (incoming / EXE).is_file():
        raise RuntimeError("Missing root-level release client")
    # BETA is never overlaid. A retained sibling also prevents concurrent staging.
    BETA.rename(previous)
    try:
        incoming.rename(BETA)
        try:
            yield BETA
        finally:
            BETA.rename(incoming)
    finally:
        previous.rename(BETA)


def measure(runtime, evidence, width, height, repetition):
    home = evidence / f"{width}x{height}-{repetition}"
    game = home / "openvamparena"
    game.mkdir(parents=True)
    (game / "q3config.cfg").write_text("seta ova_assetSetupDone 1\nseta ova_namePromptDone 1\n")
    (game / "capture.cfg").write_text(
        "team free\nwait 900\nsetviewpos 0 0 120 0\nwait 700\n"
        "frameTrace 4000\nwait 4050\nframeTrace save\nscreenshotJPEG measured\nwait 20\nquit\n"
    )
    values = dict(fs_basepath=runtime, fs_homepath=home, fs_steampath="", fs_qlPath=home/"absent",
                  fs_game="openvamparena", fs_basegame="baseoa", ova_assetMode="oa",
                  developer=1, net_enabled=0, net_ip="127.0.0.1", sv_public=0, r_fullscreen=1, r_mode=-1, r_modeFullscreen="-1",
                  r_customWidth=width, r_customHeight=height, r_swapInterval=0, cl_renderer="vulkan",
                  com_maxfps=0, com_maxfpsUnfocused=0, r_ext_multisample=2,
                  r_ext_texture_filter_anisotropic=1, r_ext_max_anisotropy=8,
                  logfile=2, s_initsound=0, activeAction="exec capture.cfg")
    args = [runtime / EXE]
    for k, v in values.items():
        args.extend(("+set", k, str(v)))
    args.extend(("+devmap", "oacmpdm1"))
    with (home/"stdout.log").open("wb") as log:
        subprocess.run(args, cwd=runtime, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=120,
                       env=dict(os.environ, APPDATA=str(home/"roam"), LOCALAPPDATA=str(home/"local")))
    log = (game/"qconsole.log").read_text(errors="replace")
    if f"{width} x {height} fullscreen" not in log or "Active renderer: vulkan" not in log or "CL_InitCGame:" not in log:
        raise RuntimeError("Map or Vulkan startup failed")
    with next((game/"qa").glob("frame-trace-*.csv")).open() as f:
        rows = list(csv.DictReader(f))
    if not all(int(r["focused"]) for r in rows) or len(rows) != 4000:
        raise RuntimeError("Invalid focus or sample count")
    return dict(width=width, height=height, run=repetition, **trace_metrics(rows))


def trace_metrics(rows):
    def duration(row, phase):
        start = int(row[phase + "_begin_us"])
        end = int(row[phase + "_end_us"])
        return end - start if start >= 0 and end >= start else None

    def metric(values):
        samples = sorted(values)
        if not samples:
            return None
        return [statistics.median(samples), samples[(len(samples) * 99 - 1) // 100]]

    intervals = [int(row["interval_us"]) for row in rows[1:]]
    work = [int(row["work_us"]) for row in rows]
    gpu = [int(row["gpu_ns"]) / 1000 for row in rows if int(row["gpu_ns"]) >= 0]
    presents = []
    acquire_without_submit = 0
    fence_without_acquire = 0
    for i, row in enumerate(rows):
        present = duration(row, "present")
        acquire = duration(row, "acquire")
        if present is not None:
            presents.append((present, i))
        elif acquire is not None and duration(row, "submit") is None:
            acquire_without_submit += 1
        elif acquire is None and duration(row, "fence") is not None:
            fence_without_acquire += 1

    present_times = metric(present for present, _ in presents)
    longest, index = max(presents, default=(None, len(rows) - 1))
    following_interval = int(rows[index + 1]["interval_us"]) if index + 1 < len(rows) else None
    return dict(
        interval_us=metric(intervals), work_us=metric(work), gpu_us=metric(gpu),
        frames=len(rows), present_calls=len(presents),
        present_wait_us=present_times[0] if present_times else None,
        present_p99_us=present_times[1] if present_times else None,
        present_max_us=longest, present_max_following_interval_us=following_interval,
        acquire_without_submit=acquire_without_submit, fence_without_acquire=fence_without_acquire,
    )



def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive",type=Path)
    parser.add_argument("evidence",type=Path)
    parser.add_argument("sha256")
    args = parser.parse_args()
    with args.archive.open("rb") as f:
        if hashlib.file_digest(f,"sha256").hexdigest() != args.sha256.lower():
            raise ValueError("Archive hash does not match")
    evidence = args.evidence.resolve()
    evidence.mkdir(parents=True,exist_ok=True)
    results = []
    with stage(args.archive,evidence) as runtime:
        for i,(width,height) in enumerate(((1280,720),(1920,1080),(1920,1080),(1280,720))):
            results.append(measure(runtime,evidence,width,height,i))
            (evidence/"metrics.json").write_text(json.dumps(results,indent=2))


if __name__ == "__main__":
    main()



