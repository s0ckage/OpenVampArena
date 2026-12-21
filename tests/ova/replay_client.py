#!/usr/bin/env python3
"""Play a completed server recording through the normal client entry point."""

import argparse
import json
from pathlib import Path
import re
import shutil
import sys
import time
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "ova"))
from check_reference_client import read_log, spawn, stop
from check_reference_game import sha256
from pack_gamecode import MODULES


STATUS = re.compile(
    r"Replay status: time=(\d+) client=(-?\d+) freecam=(\d) paused=(\d) end=(\d) "
    r"speed=([\d.]+) camera=([-\d.,]+) players=(\d+) round=(\d+)"
)
IMAGES = ("follow0", "follow1", "camera", "scores", "end")


def verify_gamecode_fixture(assets, vm_dir):
    package = assets / "openvamparena" / "pak_ova_gamecode.pk3"
    with zipfile.ZipFile(package) as archive:
        for name in MODULES:
            module = f"{name}.qvm"
            if archive.read(f"vm/{module}") != (vm_dir / module).read_bytes():
                raise ValueError(f"{package}: {module} differs from build in {vm_dir}")


def run(args):
    engine, assets, record, output = (
        path.resolve() for path in (args.engine, args.assets, args.record, args.output)
    )
    if not re.fullmatch(r"[A-Za-z0-9_-]{1,46}\.ovareplay", record.name):
        raise ValueError(f"Invalid replay filename: {record.name}")
    vm_dir = args.vm_dir or engine.parent / "vm"
    if args.vm_dir or vm_dir.is_dir():
        verify_gamecode_fixture(assets, vm_dir.resolve())
    profile = output / "openvamparena"
    replays = profile / "replays"
    replays.mkdir(parents=True)
    shutil.copyfile(record, replays / record.name)
    (replays / "unfinished.ovareplay").write_bytes(b"OVAREPLAY")
    (profile / "qa-replay.cfg").write_text(
        f"""replay unfinished
wait 10
replay {record.name}
wait 160
replay pause
replay seek 8.125
wait 12
replay status
screenshotJPEG replay-follow0
wait 12
replay follow 1
wait 12
replay status
screenshotJPEG replay-follow1
wait 12
replay freecam
wait 12
replay status
+forward
wait 50
-forward
replay status
screenshotJPEG replay-camera
wait 12
replay speed 2
replay seek 2.375
wait 12
replay status
replay follow 0
wait 12
+scores
wait 12
screenshotJPEG replay-scores
wait 12
-scores
replay seek 17.275
wait 12
replay status
replay seek 100000
wait 12
replay status
screenshotJPEG replay-end
wait 12
replay pause
wait 12
replay status
echo OVA_REPLAY_QA_DONE
quit
""",
        encoding="ascii",
    )
    command = [
        str(engine), "+set", "fs_basepath", str(assets), "+set", "fs_homepath", str(output),
        "+set", "fs_steampath", "", "+set", "net_enabled", "0", "+set", "protocol", "71",
        "+set", "logfile", "2", "+set", "developer", "1", "+set", "cl_renderer", args.renderer,
        "+set", "r_fullscreen", "0", "+set", "r_mode", "-1", "+set", "r_customwidth", "800",
        "+set", "r_customheight", "600", "+set", "com_maxfps", "125", "+set", "s_initsound", "0",
        "+set", "ova_namePromptDone", "1", "+exec", "qa-replay.cfg",
    ]
    (output / "command.json").write_text(json.dumps(command, indent=2), encoding="utf-8")
    client = spawn(command, engine.parent, output / "process.log")
    try:
        deadline = time.monotonic() + args.timeout
        while client.poll() is None and time.monotonic() < deadline:
            time.sleep(0.15)
    finally:
        stop(client)
    log = read_log(profile / "qconsole.log")
    states = [match.groups() for match in STATUS.finditer(log)]
    screenshots = {name: profile / "screenshots" / f"replay-{name}.jpg" for name in IMAGES}
    checks = {
        "unfinished_rejected": "Replay: invalid or unfinished replay" in log,
        "normal_exit": client.returncode == 0 and "OVA_REPLAY_QA_DONE" in log,
        "seek_and_follow": len(states) == 8 and states[0][:5] == ("8125", "0", "0", "1", "0")
        and states[1][:5] == ("8125", "1", "0", "1", "0") and int(states[0][7]) == args.players,
        "free_camera_moves_while_paused": len(states) == 8 and states[2][:5] == ("8125", "1", "1", "1", "0")
        and states[3][:5] == states[2][:5] and states[2][6] != states[3][6],
        "backward_seek_and_rate": len(states) == 8 and states[4][:6] == ("2375", "1", "1", "1", "0", "2"),
        "seeks_through_combat_effects": len(states) == 8 and states[5][:5] == ("17275", "0", "0", "1", "0"),
        "stops_at_end": len(states) == 8 and states[6][:5] == (str(args.duration), "0", "0", "1", "1"),
        "play_restarts_at_end": len(states) == 8 and 0 < int(states[7][0]) < args.duration
        and states[7][1:6] == ("0", "0", "0", "0", "2"),
        "screenshots": all(path.is_file() and path.stat().st_size > 4096 for path in screenshots.values()),
    }
    result = {
        "engine_sha256": sha256(engine), "record_sha256": sha256(record), "renderer": args.renderer,
        "states": states, "checks": checks,
        "screenshots": {key: sha256(path) for key, path in screenshots.items() if path.is_file()},
        "process_exit": client.returncode,
    }
    (output / "result.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(result, indent=2))
    return all(checks.values())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("engine", "assets", "record", "output"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--renderer", default="opengl")
    parser.add_argument("--vm-dir", type=Path, help="Raw QVMs to match against the fixture package (defaults to vm beside the engine if present)")
    parser.add_argument("--timeout", type=float, default=75)
    parser.add_argument("--players", type=int, required=True)
    parser.add_argument("--duration", type=int, required=True, help="Recording duration in milliseconds")
    sys.exit(0 if run(parser.parse_args()) else 1)
