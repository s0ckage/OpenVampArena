# SPDX-License-Identifier: GPL-2.0-or-later
"""Run against a disposable staged Windows tree with matching client and server."""
from pathlib import Path
import os
import re
import socket
import subprocess
import tempfile
import time
import unittest

STAGE = os.environ.get("OVA_PRACTICE_STAGE")


def unused_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


@unittest.skipUnless(STAGE and os.name == "nt", "set OVA_PRACTICE_STAGE to a staged Windows tree")
class Practice(unittest.TestCase):
    def setUp(self):
        self.root = Path(STAGE).resolve()
        profiles = tempfile.TemporaryDirectory()
        self.addCleanup(profiles.cleanup)
        self.profiles = Path(profiles.name)
        self.tasks = {}
        self.port = unused_port()
        self.addCleanup(self.shutdown)

    def shutdown(self):
        for task in self.tasks.values():
            if task.poll() is None:
                task.terminate()
                task.wait(timeout=10)

    def folder(self, slot):
        return self.profiles / str(slot) / "openvamparena"

    def log(self, slot=0):
        log = self.folder(slot) / "qconsole.log"
        return log.read_text(errors="replace") if log.exists() else ""

    def expect(self, pattern, slot=0, count=1):
        deadline = time.monotonic() + 35
        while time.monotonic() < deadline:
            if len(re.findall(pattern, self.log(slot))) >= count:
                return
            self.assertIsNone(self.tasks[slot].poll(), f"process {slot} exited")
            time.sleep(.2)
        self.fail(f"process {slot} did not report {pattern!r} {count} times")

    def start(self, slot, commands):
        folder = self.folder(slot)
        folder.mkdir(parents=True)
        if slot:
            (folder / "practice.cfg").write_text("wait 8; exec practice.cfg\n")
        exe = self.root / "bin" / ("openvamparena.x64.exe" if slot else "openvamparena.ded.x64.exe")
        # All services are bound to loopback. Only this disposable server allows
        # four local clients on the same IP. Public limits stay untouched.
        cmd = (f'+set fs_basepath "{self.root}" +set fs_homepath "{folder.parent}" '
               '+set fs_game openvamparena +set logfile 2 +set developer 1 '
               f'+set net_enabled 1 +set net_ip 127.0.0.1 +set net_port {unused_port() if slot else self.port} ')
        options = subprocess.STARTUPINFO()
        options.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        options.wShowWindow = subprocess.SW_HIDE
        self.tasks[slot] = subprocess.Popen(
            f'"{exe}" {cmd}{commands}', cwd=exe.parent if slot else self.root,
            env=dict(os.environ, APPDATA=str(self.profiles), SDL_AUDIODRIVER="dummy", ALSOFT_DRIVERS="null"),
            startupinfo=options)
        if slot:
            self.expect("execing practice.cfg", slot)

    def join(self, slot):
        self.start(slot, "+set cl_renderer vulkan +set in_mouse 0 +set r_fullscreen 0 +set r_mode 3 "
                   "+set s_useOpenAL 0 +set com_maxfps 50 +set com_maxfpsUnfocused 50 +set com_maxfpsMinimized 50 "
                   "+set ova_assetSetupDone 1 +set ova_assetMode oa +set ova_namePromptDone 1 "
                   f"+set cl_ovaFirstRunWindow 0 +set name Guest{slot} +connect 127.0.0.1:{self.port} "
                   "+wait 100 +exec practice.cfg")

    def action(self, slot, command):
        cfg = self.folder(slot) / "practice.cfg"
        tmp = cfg.with_suffix(".tmp")
        for line in (command + "; wait 90; exec practice.cfg", "wait 8; exec practice.cfg"):
            tmp.write_text(line + "\n", encoding="ascii")
            tmp.replace(cfg)
            time.sleep(.6)

    def scenario(self, profile, loser):
        self.start(0, "+set dedicated 1 +set sv_pure 1 +set sv_maxclientsPerIP 5 +set bot_enable 1 "
                   "+set bot_practiceOpponent 1 +set bot_minplayers 0 +set g_allowVote 1 "
                   "+set g_voteNames /map/clientkick/normalwarmup/ +set g_gametype 8 "
                   f"+set g_gameplayProfile {profile} +set g_doWarmup 1 +set g_startWhenReady 1 +map slimefac")
        self.expect("BOT ADDED")
        self.join(1)
        time.sleep(3)
        self.action(1, "callvote clientkick 0")
        self.expect("ClientDisconnect: 0")
        time.sleep(2)
        self.assertEqual(self.log().count("BOT ADDED"), 1)
        self.action(1, "disconnect")
        self.expect("BOT ADDED", count=2)
        self.tasks[1].terminate()
        self.tasks[1].wait(timeout=10)
        self.join(2)
        self.join(3)
        self.expect("ClientDisconnect: 0", count=2)
        self.join(4)
        self.expect("1v1 WARMUP.*FIGHT!", 2)
        self.assertIn("Next up: ^3Guest4", self.log(2))
        self.action(loser, "kill")
        self.expect("OVA_DUEL: loser=")
        self.expect("1v1 WARMUP.*FIGHT!", 2, 2)
        self.assertIn(f"Next up: ^3Guest{loser}", self.log(2))
        self.action(5-loser, "callvote normalwarmup")
        self.action(4, "vote yes")
        self.expect("OVA_DUEL: normal warmup")
        time.sleep(2)
        self.assertEqual(self.log().count("OVA_DUEL: red="), 2)
        self.action(4, "disconnect")
        time.sleep(1)
        self.tasks[4].terminate()
        self.tasks[4].wait(timeout=10)
        self.join(5)
        self.expect("OVA_DUEL: red=", count=3)
        self.join(6)
        self.expect("OVA_DUEL: normal warmup", count=2)
        self.assertNotIn("OVA_READY_START", self.log())

    def test_vamp(self):
        self.scenario("OVA_COMPETITIVE", 2)

    def test_classic(self):
        self.scenario("QL_VANILLA", 3)


if __name__ == "__main__":
    unittest.main()
