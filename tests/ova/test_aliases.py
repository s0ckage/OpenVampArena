# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with OVA_TEST_CLIENT pointing to an unpacked, local client directory."""
import os
from pathlib import Path
import sys
import tempfile
import unittest


@unittest.skipUnless(os.getenv("OVA_TEST_CLIENT"), "needs a built OVA client with OA data")
class AliasIntegration(unittest.TestCase):
    def test_alias_commands_and_restart(self):
        sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/ova/launcher"))
        self.addCleanup(sys.path.pop, 0)
        from desktop_editor import run_scene

        root = Path(os.environ["OVA_TEST_CLIENT"]).resolve()
        binary = root / "bin" / ("openvamparena.x64.exe" if os.name == "nt" else "openvamparena.x64")
        with tempfile.TemporaryDirectory(prefix="ova-alias-") as tmp:
            game = Path(tmp) / "openvamparena"
            game.mkdir()
            settings = dict(fs_basepath=root, fs_game="openvamparena", fs_homepath=tmp,
                            fs_homeconfigpath=tmp, fs_homedatapath=tmp, fs_homestatepath=tmp,
                            ova_assetSetupDone=1, ova_assetMode="oa", ova_launcherProvider="oa",
                            ova_namePromptDone=1, cl_ovaFirstRunWindow=0, name="Preview",
                            net_enabled=0, s_initsound=0, r_fullscreen=0, r_mode=-1,
                            r_customwidth=800, r_customheight=450, in_mouse=0, cl_renderer="vulkan")
            args = [str(binary)]
            for name, value in settings.items():
                args.extend(("+set", name, str(value)))
            args += ["+devmap", "slimefac", "+wait", "25", "+team", "free",
                     "+wait", "25", "+exec", "alias-test.cfg"]

            def run(autoexec, script, tag):
                (game / "autoexec.cfg").write_text(autoexec, encoding="ascii")
                (game / "alias-test.cfg").write_text(
                    "echo QA_BEGIN\n" + script + f"\necho QA_END\ncondump {tag}.txt\nwait 4\nquit\n",
                    encoding="ascii")
                run_scene(args, dict(os.environ, APPDATA=tmp, HOME=tmp), True)
                log = (game / (tag + ".txt")).read_text("latin1")
                self.assertIn("QA_END", log)
                self.assertNotIn("QA_UNEXPECTED", log)
                return log.split("QA_BEGIN")[-1]

            first = run("""bind MOUSE5 "+testgun"
alias +testgun "weapon 5; wait 2; +attack"
alias -testgun "-attack; wait 2; weapon toggle"
echo QA_UNEXPECTED
""", """give all
weapon 3
wait 45
+testgun 157 1200
wait 30
-testgun 157 1500
wait 10
alias testA "wait 2; testB"
alias testB "testA"
testA
unalias testA
unalias testB
alias +attack "echo BAD"
alias testPersist "echo first"
alias TESTPERSIST "echo second; wait 2; echo third"
testpersist
alias testPersist
writeconfig saved
""", "first")
            self.assertIn("Recursive alias stopped: testA", first)
            self.assertIn("conflicts with existing command or variable +attack", first)
            self.assertIn("second\nthird", first)
            self.assertNotIn("Unknown command", first)
            saved = (game / "saved.cfg").read_bytes()
            self.assertIn(b'alias +testgun "weapon 5; wait 2; +attack"', saved)
            self.assertNotIn(b"alias testB ", saved)
            (game / "ova-profile.cfg").write_bytes(saved)
            second = run("", """bind MOUSE5
testPersist
unaliasall
alias
""", "second")
            self.assertIn('"MOUSE5" = "+testgun"', second)
            self.assertIn("second\nthird", second)
            self.assertIn("0 aliases", second)


if __name__ == "__main__":
    unittest.main()
