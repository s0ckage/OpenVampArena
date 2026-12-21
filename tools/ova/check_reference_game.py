#!/usr/bin/env python3
"""Stage an isolated v0.9.7.6 compatibility fixture and run a local map."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import time
import zipfile


WINDOWS_BETA_CLIENT = Path(r"D:\OpenVampArena_NEXT\BETA\openvamparena.x64.exe")


def check_windows_beta_launch(executable, cwd):
    """The existing Windows firewall rule covers this executable identity only."""
    exe = Path(executable)
    cwd = Path(cwd)
    if (exe != WINDOWS_BETA_CLIENT or cwd != WINDOWS_BETA_CLIENT.parent
            or exe.resolve() != WINDOWS_BETA_CLIENT or cwd.resolve() != cwd):
        raise ValueError(f"Use {WINDOWS_BETA_CLIENT} in its own directory. "
                         "Local Windows server fixtures use that client with +set dedicated 1.")


def sha256(path):
    with path.open("rb") as handle:
        return hashlib.file_digest(handle, "sha256").hexdigest()


def stage(archive, base, *, private_race=False):
    files = []
    with zipfile.ZipFile(archive) as package:
        for entry in package.infolist():
            parts = entry.filename.split("/")
            if entry.is_dir() or len(parts) != 2:
                continue
            directory, name = parts
            if "/" in name or "\\" in name or ":" in name or name in (".", ".."):
                raise ValueError(f"Invalid package member: {entry.filename}")
            selected = (
                directory == "baseoa" and name.endswith(".pk3")
                or directory == "openvamparena"
                and (name in ("openvamparena.pk3", "map_ova_oacmp.pk3")
                     or name.endswith(".cfg")
                     or private_race and name == "map_ova_mg1_race.pk3")
            )
            if selected:
                target = base / directory / name
                target.parent.mkdir(exist_ok=True)
                with package.open(entry) as source, target.open("xb") as output:
                    shutil.copyfileobj(source, output)
                files.append({"path": entry.filename, "sha256": sha256(target)})
    if not (base / "openvamparena" / "openvamparena.pk3").is_file():
        raise ValueError("Missing published beta core PK3")
    return files


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as local:
        local.bind(("127.0.0.1", 0))
        return local.getsockname()[1]


def run(args):
    if os.name == "nt":
        check_windows_beta_launch(args.engine, args.engine.parent)
    args.output.mkdir(parents=True)
    base = args.output / "base"
    home = args.output / "home"
    base.mkdir()
    home.mkdir()
    files = stage(args.archive, base)
    port = free_port()
    command = [
        str(args.engine), "+set", "fs_basepath", str(base),
        "+set", "fs_homepath", str(home), "+set", "fs_steampath", "",
        "+set", "fs_basegame", "baseoa", "+set", "fs_game", "openvamparena",
        "+set", "net_ip", "127.0.0.1", "+set", "net_enabled", "1",
        "+set", "net_port", str(port), "+set", "dedicated", "1",
        "+set", "sv_pure", "1", "+set", "logfile", "2",
        "+map", "oacmpdm1",
    ]
    log = home / "openvamparena" / "qconsole.log"
    response = None
    startup_info = None
    if os.name == "nt":
        startup_info = subprocess.STARTUPINFO()
        startup_info.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startup_info.wShowWindow = subprocess.SW_HIDE
    with (args.output / "process.log").open("wb") as console:
        cwd = args.engine.parent if os.name == "nt" else base
        process = subprocess.Popen(command, cwd=cwd, stdout=console,
                                   stderr=subprocess.STDOUT, startupinfo=startup_info)
        try:
            deadline = time.monotonic() + 18
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client:
                client.settimeout(0.25)
                while time.monotonic() < deadline and process.poll() is None:
                    client.sendto(b"\xff\xff\xff\xffgetinfo ova-qa", ("127.0.0.1", port))
                    try:
                        payload, peer = client.recvfrom(4096)
                    except (TimeoutError, ConnectionResetError):
                        continue
                    if (peer == ("127.0.0.1", port) and b"\\challenge\\ova-qa" in payload
                            and b"\\mapname\\oacmpdm1" in payload):
                        response = payload.decode("utf-8", "backslashreplace")
                        break
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=5)
    if log.is_file():
        shutil.copyfile(log, args.output / "engine.log")
    receipt = {
        "scope": "published beta GAME QVM, isolated loopback server startup",
        "server_executable": str(args.engine),
        "archive_sha256": sha256(args.archive),
        "engine_sha256": sha256(args.engine),
        "staged_files": files,
        "command": command,
        "response": response,
    }
    (args.output / "result.json").write_text(json.dumps(receipt, indent=2) + "\n",
                                            encoding="utf-8")
    print(response or "No valid map info response. See runtime logs.")
    return 0 if response else 1


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", type=lambda value: Path(value).resolve())
    parser.add_argument("archive", type=lambda value: Path(value).resolve())
    parser.add_argument("output", type=lambda value: Path(value).resolve())
    raise SystemExit(run(parser.parse_args()))

