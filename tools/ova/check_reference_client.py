#!/usr/bin/env python3
"""Run local reference client/server startup on each available renderer."""
import argparse
import json
import os
from pathlib import Path
import re
import socket
import subprocess
import time

from check_reference_game import check_windows_beta_launch, free_port, sha256

CLIENT_BEGIN = re.compile(r"^ClientBegin: \d+\b", re.M)

PROFILES = {
    "quiet": ("oacmpdm1", 0, "CUSTOM", "-1"),
    "vamp": ("oacmpdm1", 8, "OVA_COMPETITIVE", "VAMP"),
    "classic": ("oacmpdm1", 8, "QL_VANILLA", "CLASSIC"),
    "race": ("OVA_MG1_0_R_135703447_88663f33", 2, "RACE", "-1"),
}


def logfile(home):
    return home / "openvamparena" / "qconsole.log"


def read_log(path):
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except (FileNotFoundError, PermissionError):
        return ""


def stop(process):
    if process.poll() is None:
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=5)


def spawn(command, bin_dir, output):
    options = {}
    if os.name == "nt":
        check_windows_beta_launch(command[0], bin_dir)
        info = subprocess.STARTUPINFO()
        info.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        info.wShowWindow = subprocess.SW_HIDE
        options["startupinfo"] = info
    with output.open("wb") as raw:
        return subprocess.Popen(command, cwd=bin_dir, stdout=raw,
                                stderr=subprocess.STDOUT, **options)


def run(args):
    suffix = ".exe" if os.name == "nt" else ""
    server = args.bin / f"openvamparena.ded.x64{suffix}"
    client = args.bin / f"openvamparena.x64{suffix}"
    if os.name == "nt":
        check_windows_beta_launch(client, args.bin)
        server = client
    args.output.mkdir(parents=True)
    server_home = args.output / "server"
    server_home.mkdir()
    port = free_port()
    map_name, game_type, gameplay, movement = PROFILES[args.profile]
    shared = [
        "+set", "fs_basepath", str(args.base), "+set", "net_ip", "127.0.0.1",
        "+set", "net_enabled", "1", "+set", "logfile", "2",
        "+set", "protocol", str(args.protocol),
    ]
    server_args = [
        str(server), *shared, "+set", "fs_homepath", str(server_home),
        "+set", "net_port", str(port), "+set", "dedicated", "1", "+set", "sv_pure", "1",
        "+set", "g_gametype", str(game_type), "+set", "g_gameplayProfile", gameplay,
        "+set", "g_movementProfile", movement, "+set", "sv_fps", "40",
        "+set", "bot_enable", "0", "+map", map_name,
    ]
    results = []
    dedicated = spawn(server_args, args.bin, args.output / "server-process.log")
    try:
        map_response = f"\\mapname\\{map_name}".encode().lower()
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
            deadline = time.monotonic() + args.timeout
            probe.settimeout(0.3)
            while time.monotonic() < deadline and dedicated.poll() is None:
                probe.sendto(b"\xff\xff\xff\xffgetinfo ova-client-fixture", ("127.0.0.1", port))
                try:
                    data, peer = probe.recvfrom(4096)
                except (TimeoutError, ConnectionResetError):
                    continue
                if peer[1] == port and map_response in data.lower():
                    break
            else:
                raise RuntimeError("Local dedicated did not reach the test map")
        server_log_path = logfile(server_home)
        used_ports = {port}
        for renderer in args.renderers:
            # Each renderer starts a new client process. Keep its transport
            # identity distinct from a previous client still expiring.
            client_port = free_port()
            while client_port in used_ports:
                client_port = free_port()
            used_ports.add(client_port)
            began_before = len(CLIENT_BEGIN.findall(read_log(server_log_path)))
            home = args.output / renderer
            home.mkdir()

            player = f"OvaQa-{renderer}"
            command = [
                str(client), *shared, "+set", "fs_homepath", str(home),
                "+set", "net_port", str(client_port), "+set", "net_qport", str(client_port),
                "+set", "cl_renderer", renderer, "+set", "r_fullscreen", "0",
                "+set", "r_mode", "-1", "+set", "r_customwidth", str(args.width),
                "+set", "r_customheight", str(args.height), "+set", "com_hunkMegs", "256",
                "+set", "s_initsound", "1" if args.audio else "0",
                "+set", "name", player,
                "+set", "com_maxfps", str(args.fps),
                "+connect", f"127.0.0.1:{port}",
            ]

            if args.lod is not None:
                command[1:1] = ["+set", "developer", "1", "+set", "r_lodbias", str(args.lod)]
            if args.audio:
                command[1:1] = ["+set", "s_alHrtf", str(args.hrtf), "+set", "s_alEFX", str(args.efx)]
            if renderer == "vulkan" and args.vulkan_device is not None:
                command[1:1] = ["+set", "r_device", str(args.vulkan_device)]
            process = spawn(command, args.bin, home / "process.log")
            client_begin = False
            try:
                deadline = time.monotonic() + args.timeout
                while time.monotonic() < deadline and process.poll() is None:
                    log = read_log(logfile(home))
                    client_begin = len(CLIENT_BEGIN.findall(read_log(server_log_path))) > began_before
                    if "CL_InitCGame:" in log and client_begin:
                        if args.lod is not None:
                            time.sleep(2)
                        break
                    time.sleep(0.2)
            finally:
                stop(process)
            log = read_log(logfile(home))
            active = re.findall(r"^Active renderer: (\S+) on (.+)$", log, re.M)
            results.append({
                "requested_backend": renderer,
                "active_backend": active[-1][0] if active else None,
                "active_gpu": active[-1][1] if active else None,
                "client_begin": client_begin,
                "engine_sha256": sha256(client),
                "cgame_init": "CL_InitCGame:" in log,
                "openal_soft": "OpenAL Soft" in log if args.audio else None,
                "selected_log_lines": [
                    line for line in log.splitlines()
                    if re.search(r"CGAME|CL_InitCGame|RENDERER|device|VK_ERROR|Error|pure|OpenAL|HRTF|EFX|MD3 HQ", line, re.I)
                    and "GL_EXTENSIONS:" not in line
                ][-55:],
            })
    finally:
        stop(dedicated)
    server_log = read_log(logfile(server_home))
    expected_type = f"\\g_gametype\\{game_type}\\"
    report = {
        "scope": "isolated Pure loopback startup and client activation",
        "server_executable": str(server),
        "profile": args.profile,
        "protocol": args.protocol,
        "map": map_name,
        "gametype_confirmed": expected_type in server_log,
        "race_timers": "OVA_RACE_TIMERS: valid" in server_log if args.profile == "race" else None,
        "renderers": results,
    }
    serialized = json.dumps(report, indent=2) + "\n"
    (args.output / "result.json").write_text(serialized, encoding="utf-8")
    print(serialized)
    return 0 if report["gametype_confirmed"] and all(
        result["cgame_init"] and result["client_begin"]
        and result["requested_backend"] == result["active_backend"] for result in results
    ) else 1


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ("bin", "base", "output"):
        parser.add_argument(argument, type=lambda value: Path(value).resolve())
    parser.add_argument("renderers", nargs="+", choices=("opengl", "opengl2", "vulkan"))
    parser.add_argument("--profile", choices=PROFILES, default="quiet")
    parser.add_argument("--protocol", choices=(68, 71), type=int, default=71)
    parser.add_argument("--vulkan-device", type=int)
    parser.add_argument("--fps", choices=(250, 500), type=int, default=250)
    parser.add_argument("--timeout", type=int, default=18)
    parser.add_argument("--width", type=int, default=640)
    parser.add_argument("--height", type=int, default=480)
    parser.add_argument("--lod", choices=(-3, -2), type=int)
    parser.add_argument("--audio", action="store_true")
    parser.add_argument("--hrtf", choices=(0, 1), type=int, default=1)
    parser.add_argument("--efx", choices=(0, 1), type=int, default=1)
    raise SystemExit(run(parser.parse_args()))

