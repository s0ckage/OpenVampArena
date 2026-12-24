#!/usr/bin/env python3
"""Start Race with the local, versioned map compiler worker."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from main import ROOT, CompilerUnavailable, find_compiler, sha
from map_id import ID
from server_worker import bootstrap, write_receipt


def report_stopped_worker(queue):
    job = queue / "working"
    receipt = queue / "receipt"
    try:
        with job.open(encoding="ascii") as stream:
            code = stream.read(33).strip()
        if ID.fullmatch(code) and not receipt.exists():
            write_receipt(receipt, f"{code} FAIL\n")
        job.unlink(missing_ok=True)
    except FileNotFoundError:
        pass
    except (OSError, UnicodeError) as error:
        print(f"Map generator stopped: {error}", file=sys.stderr, flush=True)


def wait_for_server(server, worker, queue):
    while worker.poll() is None:
        try:
            return server.wait(timeout=1)
        except subprocess.TimeoutExpired:
            continue
    print("Map generator stopped. The current server stays active.", file=sys.stderr, flush=True)
    report_stopped_worker(queue)
    return server.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("race",))
    parser.add_argument("--profile", type=Path)
    parser.add_argument("--compiler", type=Path)
    parser.add_argument("--port", type=int, default=27979)
    parser.add_argument("--map")
    parser.add_argument("--dedicated", action="store_true")
    args = parser.parse_args()
    if not 1024 <= args.port <= 65535:
        parser.error("Invalid port")
    base = ROOT.parents[1] if ROOT.parent.name == "runtime" else ROOT.parents[2]
    executable_paths = (
        ("bin/openvamparena.ded.x64.exe", "openvamparena.ded.x64.exe") if os.name == "nt" else
        ("bin/openvamparena.ded.x64", "openvamparena.ded.x64", "openvamparena.ded.x86_64")
    )
    executable = next((base / name for name in executable_paths if (base / name).is_file()), None)
    if executable is None:
        parser.error(f"Missing dedicated executable under {base}")
    if args.dedicated and args.profile is None:
        args.profile = Path(os.environ.get("LOCALAPPDATA",Path.home())) / "OpenVampArenaServer" / str(args.port)
    profile = (args.profile or (Path(os.environ.get("LOCALAPPDATA",Path.home())) /
                                "OpenVampArenaMapgen" / str(args.port))).resolve()
    # The engine joins argv and tokenizes it once more.
    def engine_path(path):
        if any(ch in str(path) for ch in '"\r\n'):
            parser.error("Invalid characters in server path")
        return str(path) if os.name == "nt" else f'"{path}"'
    if args.map and (not args.map.isascii() or not args.map.replace("_","").replace("-","").isalnum()):
        parser.error("Invalid starting map name")
    game = profile/"openvamparena"
    queue = game/"mapgen"
    queue.mkdir(parents=True,exist_ok=True)
    lock = queue/"server.lock"
    try:
        fd = os.open(lock,os.O_CREAT | os.O_EXCL | os.O_WRONLY)
    except FileExistsError:
        parser.error(f"A map server already owns {game}.")
    os.close(fd)
    rules = "RACE"
    worker = None
    server = None
    try:
        try:
            compiler, _ = find_compiler(args.compiler, tools_dir=queue / "tools")
        except CompilerUnavailable:
            if not args.map or args.compiler is not None:
                raise
            compiler = None
            print("No q3map2 installed. Only installed Race maps are available.", flush=True)
        for name in ("request","receipt","working","request.tmp"):
            (queue/name).unlink(missing_ok=True)
        start = args.map
        if start is None:
            start = bootstrap(game, compiler)
        if compiler is not None:
            worker = subprocess.Popen([sys.executable, "-I", "-B", Path(__file__).with_name("server_worker.py"),
                                       "--game",game,"--compiler",compiler,"--compiler-sha256",sha(compiler)])
        settings = dict(fs_basepath=engine_path(base),fs_homepath=engine_path(profile),sv_fps=100,fs_game="openvamparena",fs_basegame="baseoa",
                        net_ip="127.0.0.1",net_port=args.port,dedicated=1,sv_public=0,sv_pure=1,
                        sv_allowDownload=1,sv_ovaMapGenerate=int(compiler is not None),bot_enable=0,g_allowVote=1,
                        g_voteNames="*",g_gametype=2,g_gameplayProfile=rules)
        if args.dedicated:
            settings.pop("net_ip")
            settings.pop("sv_public")
            private = base.with_name(base.name+"-private-ql")
            if (private/"private-ql-maps.json").is_file():
                settings.update(sv_ovaAssetPolicy="ql",fs_ovaPrivateQLPath=engine_path(private))
        print(f"Race on port {args.port}. Starting {start}.",flush=True)
        server = subprocess.Popen([executable,*[item for k,v in settings.items() for item in ("+set",k,str(v))],
                                   *(["+exec", "modules/server.cfg"] if args.dedicated else []),
                                   "+map",start],cwd=base)
        return wait_for_server(server, worker, queue) if worker is not None else server.wait()
    except KeyboardInterrupt:
        return 0
    finally:
        for process in (server,worker):
            if process is not None and process.poll() is None:
                process.terminate()
                process.wait()
        lock.unlink(missing_ok=True)


if __name__=="__main__":
    raise SystemExit(main())
