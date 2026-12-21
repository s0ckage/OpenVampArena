import sys
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "ova" / "launcher"))
from copy_legacy_profile import copy_portable_profile


class LauncherProfileTests(unittest.TestCase):
    def test_preserves_identity_and_replay_boards_from_either_profile_folder(self):
        for select_game_directory in (False, True):
            with self.subTest(select_game_directory=select_game_directory), TemporaryDirectory() as temp:
                old = Path(temp) / "Old OVA + Profile" / "userdata"
                new = Path(temp) / "New OVA + Profile" / "userdata"
                game = old / "openvamparena"
                data = {
                    "qkey": bytes(range(256)) * 8,
                    "openvamparena/q3config.cfg": b'seta name "^2Existing player"\n',
                    "openvamparena/AimPractice.cfg": b"bind mouse1 +attack\n",
                    "openvamparena/configs/Practice.cfg": b"exec AimPractice.cfg\n",
                    "openvamparena/servercache.dat": b"favourite servers fixture",
                    "openvamparena/replays/round.ovareplay": b"round replay fixture",
                    "openvamparena/replays/round.ovaboards": b"replay scoreboard fixture",
                }
                for name, payload in data.items():
                    path = old / name
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_bytes(payload)
                (new / "openvamparena").mkdir(parents=True)
                active = new / "openvamparena/q3config.cfg"
                active.write_bytes(b"active configuration")
                selection = game if select_game_directory else old
                results = list(copy_portable_profile(selection, new))
                self.assertEqual(len(results), len(data))
                for name, payload in data.items():
                    self.assertEqual((old / name).read_bytes(), payload)
                    if name != "openvamparena/q3config.cfg":
                        self.assertEqual((new / name).read_bytes(), payload)
                self.assertEqual(active.read_bytes(), b"active configuration")

                existing_key = new / "qkey"
                existing_key.write_bytes(b"x" * 2048)
                repeated = list(copy_portable_profile(selection, new))
                self.assertTrue(all(entry["result"] == "exists" for entry in repeated))
                self.assertEqual(existing_key.read_bytes(), b"x" * 2048)
                self.assertEqual((old / "qkey").read_bytes(), data["qkey"])


if __name__ == "__main__":
    unittest.main()
