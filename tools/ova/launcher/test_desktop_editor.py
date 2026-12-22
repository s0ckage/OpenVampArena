# SPDX-License-Identifier: MIT
"""Regression checks without a display, local game or user profile."""
from pathlib import Path
import tempfile
import unittest
from zipfile import ZipFile
from desktop_editor import Assets, Config, sources


class DesktopProfileTests(unittest.TestCase):
    def test_preserve_existing_settings_and_reject_stale_save(self):
        with tempfile.TemporaryDirectory() as name:
            path = Path(name) / 'ova-profile.cfg'
            prefix = b'// \xff\r\nbind x "+attack"\r\n'
            path.write_bytes(prefix + b'seta model "test"\r\n')
            cfg = Config([path])
            cfg.save({'model': 'new/blue', 'name': '^1Player'})
            self.assertTrue(path.read_bytes().startswith(prefix))
            self.assertEqual(Config([path]).get('model'), 'new/blue')
            self.assertRaises(ValueError, cfg.save, {'name': 'stale'})
            self.assertRaises(ValueError, Config([path]).save, {'name': 'player;quit'})

    def test_only_selected_provider(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            (root / 'baseq3').mkdir()
            with ZipFile(root / 'baseq3/pak00.pk3', 'w') as pk:
                pk.writestr('models/weapons2/rocketl/rocketl.md3', b'')
                pk.writestr('sound/weapons/rocket/rocklf1a.wav', b'')
            for selected in (False, True):
                choices, sounds = sources(Assets(root, root if selected else None, True), 4)
                self.assertEqual(3 in choices, selected)
                self.assertEqual(2 in sounds, selected)


if __name__ == '__main__':
    unittest.main()
