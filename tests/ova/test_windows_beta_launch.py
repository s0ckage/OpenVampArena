"""Exercise the Windows reference launch policy without starting any game."""
import os
import sys
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "ova"))
import check_reference_client
import check_reference_game


class BetaLaunchTests(unittest.TestCase):
    def test_fixed_identity_and_cwd(self):
        with TemporaryDirectory() as temp:
            stage = Path(temp).resolve() / "BETA"
            stage.mkdir()
            client = stage / "openvamparena.x64.exe"
            client.touch()
            other = stage.parent / "fresh"
            with patch.object(check_reference_game, "WINDOWS_BETA_CLIENT", client):
                check_reference_game.check_windows_beta_launch(client, stage)
                for exe, cwd in ((other / client.name, other), (client, other),
                                 (stage / "openvamparena.ded.x64.exe", stage),
                                 (Path(client.name), stage)):
                    with self.subTest(exe=exe, cwd=cwd), self.assertRaises(ValueError):
                        check_reference_game.check_windows_beta_launch(exe, cwd)

    @unittest.skipUnless(os.name == "nt", "Windows entry points")
    def test_both_entry_points_refuse_before_file_or_process_creation(self):
        with TemporaryDirectory() as temp, patch("subprocess.Popen") as popen:
            root = Path(temp)
            args = SimpleNamespace(bin=root, engine=root / "openvamparena.ded.x64.exe",
                                   output=root / "result")
            for run in (check_reference_game.run, check_reference_client.run):
                with self.assertRaises(ValueError):
                    run(args)
            for exe in (args.engine, root / "openvamparena.x64.exe"):
                with self.assertRaises(ValueError):
                    check_reference_client.spawn([str(exe)], root, root / "process.log")
            self.assertEqual(list(root.iterdir()), [])
            popen.assert_not_called()
