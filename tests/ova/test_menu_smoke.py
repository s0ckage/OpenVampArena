# SPDX-License-Identifier: GPL-2.0-or-later
"""Read back actual OVA UI VM pages on an unpacked local Windows client."""
import os
from pathlib import Path
import re
import sys
import tempfile
import unittest


@unittest.skipUnless(os.name == "nt" and os.getenv("OVA_TEST_CLIENT"), "needs a Windows test client")
class MenuSmoke(unittest.TestCase):
    def test_local_pages(self):
        sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/ova/launcher"))
        self.addCleanup(sys.path.pop, 0)
        from desktop_editor import run_scene

        client = Path(os.environ["OVA_TEST_CLIENT"]).resolve()
        groups = [
            [(f"preferences {page}", "GAME OPTIONS") for page in range(4)] +
            [("controls", "CONTROLS"), ("controls 1", "CONTROLS"), ("communication", "COMMUNICATION"),
             ("weaponconfig", "WEAPON CONFIG"), ("weaponassets", "WEAPON ASSETS")],
            [("display", "DISPLAY"), ("display 1", "DISPLAY")] +
            [(f"graphics {section}", "GRAPHICS") for section in range(6)] +
            [("sound" + option, "SOUND") for option in ("", " 1", " 2", " 2 1")],
            [("players", "PLAYER SETTINGS"), ("serverinfo", "SERVER INFO")] +
            # Without an active panel or matching request these events must leave the screen alone.
            [("admin_" + event, "SERVER INFO") for event in ("password", "access", "setting", "bans")],
            [("host " + mode, "SELECT MAP") for mode in ("vamp", "classic", "race")],
        ]
        for pages in groups:
            with self.subTest(group=pages[0][0]), tempfile.TemporaryDirectory() as tmp:
                game = Path(tmp) / "openvamparena"
                game.mkdir()
                settings = dict(fs_basepath=client, fs_game="openvamparena", fs_homepath=tmp,
                                fs_homeconfigpath=tmp, fs_homedatapath=tmp, fs_homestatepath=tmp,
                                ova_assetSetupDone=1, ova_assetMode="oa", ova_launcherProvider="oa",
                                ova_namePromptDone=1, cl_ovaFirstRunWindow=0, name="Preview",
                                net_enabled=0, s_initsound=0, r_fullscreen=0, r_mode=-1,
                                r_customwidth=1280, r_customheight=720, in_mouse=0, cl_renderer="vulkan",
                                logfile=2, com_maxfps=125, com_maxfpsUnfocused=125, com_maxfpsMinimized=125)
                args = [str(client / "bin/openvamparena.x64.exe")]
                for key, value in settings.items():
                    args.extend(("+set", key, str(value)))
                script = ["wait 55", "team free", "wait 30"]
                for cmd, _ in pages:
                    script.extend(("echo QA_UI_BEGIN", "ui_ova_" + cmd, "wait 24",
                                   "ui_ova_inspect", "wait 2", "echo QA_UI_END"))
                (game / "ui-test.cfg").write_text("\n".join(script + ["viewpos", "wait 5", "quit", ""]))
                args.extend(("+devmap", "slimefac", "+exec", "ui-test.cfg"))
                run_scene(args, dict(os.environ, APPDATA=tmp, LOCALAPPDATA=tmp, HOME=tmp), True)
                log = (game / "qconsole.log").read_text("latin1")
                sections = re.findall(r"QA_UI_BEGIN(.*?)QA_UI_END", log, flags=re.S)
                self.assertEqual(len(sections), len(pages))
                for section, (cmd, title) in zip(sections, pages):
                    self.assertIn("OVA_UI_ITEM", section, cmd)
                    if cmd == "preferences 1":
                        self.assertIn("Teammate POI size", section)
                    self.assertIn("name=" + title + "\n", section, cmd)
                    self.assertNotIn("Unknown command", section, cmd)
                self.assertNotIn("menu stack overflow", log)
                self.assertRegex(log, r"(?m)^\(-?\d+ -?\d+ -?\d+\) : -?\d+")


if __name__ == "__main__":
    unittest.main()
