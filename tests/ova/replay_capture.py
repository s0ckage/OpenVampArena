#!/usr/bin/env python3
"""Exercise the server replay writer with a real loopback dedicated match."""
import argparse
import json
import os
from pathlib import Path
import socket
import shutil
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "ova"))
from check_reference_game import free_port, sha256
from check_reference_client import PROFILES
from inspect_replay import inspect

import secrets
LOCAL_PASSWORD = secrets.token_hex(24)
OOB = b"\xff\xff\xff\xff"


def wait_for(probe, timeout, description, process):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline and process.poll() is None:
        result = probe()
        if result:
            return result
        time.sleep(.2)
    raise RuntimeError(f"{description}. Dedicated process status {process.poll()}")


def run(engine, base, output, scenario, profile):
    output.mkdir(parents=True)
    home = output / "home"
    data = home / "openvamparena"
    data.mkdir(parents=True)
    replays = data / "replays"
    if scenario == "storage-failure":
        replays.write_text("QA fixture occupying the replay directory path\n", encoding="ascii")
    port = free_port()
    address = ("127.0.0.1", port)
    complete_match = scenario in ("complete", "publication-retry")
    fraglimit = "2" if complete_match else "1000"
    map_name, gametype, gameplay, movement = PROFILES[profile]
    teams = profile in ("vamp", "classic")
    command = [
        str(engine), "+set", "fs_basepath", str(base), "+set", "fs_homepath", str(home),
        "+set", "fs_steampath", "", "+set", "protocol", "71", "+set", "net_ip", address[0],
        "+set", "net_enabled", "1", "+set", "net_port", str(port), "+set", "dedicated", "1",
        "+set", "sv_pure", "1", "+set", "logfile", "2", "+set", "sv_replay", str(int(scenario != "disabled")),
        "+set", "g_gametype", str(gametype), "+set", "g_doWarmup", "0",
        "+set", "g_gameplayProfile", gameplay, "+set", "g_movementProfile", movement,
        "+set", "g_startWhenReady", "0", "+set", "capturelimit", "1",
        "+set", "fraglimit", fraglimit, "+set", "bot_enable", "1", "+set", "sv_maxclients", "8",
        "+set", "rconPassword", LOCAL_PASSWORD, "+map", map_name,
        "+addbot", "sarge", "4", *(["red"] if teams else []),
        "+addbot", "major", "4", *(["blue"] if teams else []),
    ]
    (output / "command.json").write_text(json.dumps(command, indent=2) + "\n", encoding="utf-8")
    qconsole = data / "qconsole.log"
    publication = None

    def log_contains(*markers):
        if not qconsole.is_file():
            return False
        log = qconsole.read_bytes()
        return all(marker in log for marker in markers)

    startup = None
    if os.name == "nt":
        startup = subprocess.STARTUPINFO()
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = subprocess.SW_HIDE

    def rcon(sock, text):
        sock.sendto(OOB + f"rcon {LOCAL_PASSWORD} {text}".encode("ascii"), address)

    def server_tick_rate(sock):
        sock.settimeout(2)
        sock.sendto(OOB + b"getstatus ova-replay-rate", address)
        packet, peer = sock.recvfrom(8192)
        response, info, *_ = packet.split(b"\n")
        assert peer == address and response == OOB + b"statusResponse"
        fields = info.lstrip(b"\\").split(b"\\")
        values = dict(zip(fields[::2], fields[1::2]))
        assert values[b"challenge"] == b"ova-replay-rate"
        return int(values[b"sv_fps"])

    def files(suffix):
        return sorted(replays.glob("*." + suffix))

    with (output / "process.log").open("wb") as log, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        process = subprocess.Popen(command, cwd=engine.parent, startupinfo=startup,
                                   stdout=log, stderr=subprocess.STDOUT)
        graceful = False
        try:
            wait_for(lambda: log_contains(b"ClientBegin: 0", b"ClientBegin: 1"), 55, "Both bots did not enter", process)
            tick_hz = server_tick_rate(sock)
            if complete_match:
                if scenario == "publication-retry":
                    partial = wait_for(lambda: next((path for path in files("partial")
                                                   if not path.name.endswith("-0.ovareplay.partial")), None), 20,
                                       "No active replay file", process)
                    final = partial.with_suffix("")
                    # Occupy only the final name. Keep the open writer and its
                    # directory usable so the normal DONE/flush path succeeds.
                    final.mkdir()
                if teams:
                    rcon(sock, "set capturelimit 1")
                if scenario == "publication-retry":
                    wait_for(lambda: log_contains(b"sealed recording(s) queued for publication retry")
                             or log_contains(b"OVA_REPLAY: writer failed"), 180,
                             "Neither publication result was reported", process)
                    assert log_contains(b"sealed recording(s) queued for publication retry"), (
                        "Sealed file was not queued after a blocked final name"
                    )
                    assert final.is_dir()
                    sealed_copy = output / "sealed-before-publication.ovareplay"
                    shutil.copyfile(partial, sealed_copy)
                    sealed = inspect(sealed_copy)
                    assert sealed["complete"] and sealed["archive_match"] > 0
                    final.rmdir()
                    wait_for(final.is_file, 10, "Sealed replay was not published after recovery", process)
                    assert not partial.exists()
                    publication = {"sealed_sha256": sealed["sha256"],
                                   "published_sha256": sha256(final)}
                    assert publication["sealed_sha256"] == publication["published_sha256"]
                wait_for(lambda: files("ovareplay"), 180, "Replay did not complete", process)
                wait_for(lambda: log_contains(b"completed recording(s)"), 10, "Completion was not observed", process)
            elif scenario == "abort":
                wait_for(lambda: any(p.stat().st_size > 2048 for p in files("partial")), 15,
                         "No live recording to interrupt", process)
                assert not files("ovareplay")
                rcon(sock, "map_restart 0")
                wait_for(lambda: len(files("partial")) >= 2 and log_contains(b"Rcon from 127.0.0.1: map_restart"),
                         20, "Map restart did not create a new replay epoch", process)
            elif scenario == "storage-failure":
                wait_for(lambda: log_contains(b"OVA_REPLAY: writer failed", b"Kill:"), 180,
                         "Writer error or later gameplay missing", process)
            else:
                wait_for(lambda: log_contains(b"Kill:"), 180, "Gameplay did not advance with recording disabled", process)
        finally:
            if process.poll() is None:
                rcon(sock, "quit")
                try:
                    graceful = process.wait(timeout=10) == 0
                except subprocess.TimeoutExpired:
                    process.terminate()
                    process.wait(timeout=10)
    assert graceful, "Dedicated did not exit normally"

    records = []
    if complete_match:
        complete = files("ovareplay")
        assert len(complete) == 1
        record = inspect(complete[0], expected_tick_hz=tick_hz)
        assert record["complete"] and record["players_seen"] == [0, 1]
        assert record["gametype"] == gametype and record["map"] == map_name
        assert record["changed_player_positions"] > 0 and record["frames"] > 80 and len(record["checkpoints"]) > 1
        assert record["damage_events"] > 0 and record["shot_events"] > 0
        if not teams:
            assert record["projectile_slots"]
        assert LOCAL_PASSWORD.encode() not in complete[0].read_bytes()
        records.append({"file": complete[0].name, **record})
    else:
        assert not files("ovareplay")
        if scenario == "abort":
            partial = [p for p in files("partial") if p.stat().st_size > 2048]
            assert partial
            record = inspect(partial[0], allow_incomplete=True)
            assert not record["complete"] and record["frames"] > 0
            records.append({"file": partial[0].name, **record})
        if scenario == "disabled":
            assert not replays.exists()

    receipt = {"scenario": scenario, "profile": profile, "dedicated_sha256": sha256(engine),
               "core_qvm_package_sha256": sha256(base / "openvamparena/pak_ova_gamecode.pk3"),
               "clean_exit": graceful, "tick_hz": tick_hz, "records": records}
    if publication is not None:
        receipt["publication_retry"] = publication
    (output / "result.json").write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(receipt, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ("engine", "base", "output"):
        parser.add_argument(argument, type=lambda value: Path(value).resolve())
    parser.add_argument("scenario", choices=("complete", "abort", "storage-failure", "disabled", "publication-retry"))
    parser.add_argument("--profile", choices=("quiet", "vamp", "classic"), default="quiet")
    run(**vars(parser.parse_args()))
