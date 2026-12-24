# SPDX-License-Identifier: GPL-2.0-or-later
"""Regression checks for graphics and desktop settings."""
from pathlib import Path
import runpy
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class GraphicsContract(unittest.TestCase):
    def test_presets_do_not_capture_input(self):
        code = (ROOT / "code/qcommon/graphics_profile.inc").read_text()
        options = (ROOT / "code/qcommon/graphics_profiles.def").read_text()
        for name in ("sensitivity", "cl_mouseAccel", "rate", "com_maxfps", "cg_fov"):
            self.assertNotIn('"' + name + '"', options)
        for slot in ("_customVK", "_customGL1", "_customGL2"):
            self.assertIn(slot, code)

    def test_preserve_bindings_and_concurrent_changes(self):
        config = runpy.run_path(str(ROOT / "tools/ova/launcher/desktop_editor.py"))["Config"]
        with tempfile.TemporaryDirectory() as tmp:
            cfg = Path(tmp) / "ova-profile.cfg"
            base = b'// \xfe\r\nbind MOUSE1 "+attack"\r\nseta r_gamma "1.28"\r\n'
            cfg.write_bytes(base + b'seta model "sarge"\r\n')
            config([cfg]).save({"model": "gargoyle"})
            self.assertEqual(cfg.read_bytes(), base + b'seta model "gargoyle"\r\n')
            stale = config([cfg])
            cfg.write_bytes(base)
            with self.assertRaises(ValueError):
                stale.save({"model": "sarge"})
            self.assertEqual(cfg.read_bytes(), base)

    def test_old_health_offsets_and_independent_popups(self):
        editor = runpy.run_path(str(ROOT / "tools/ova/launcher/desktop_editor.py"))
        for version in ("v1", "v2", "v3", "v4"):
            record = "2801e0641" if version in ("v1", "v2") else "2801e064fffffff"
            for count in (6, 7, 9, 11):
                with self.subTest(version=version, count=count):
                    cfg = editor["Config"]([])
                    cfg.values.update({
                        "cg_hudmatchlayout": version + "28a" + record[3:] + record * (16 if version == "v2" else 15),
                        "cg_hudmatchextra": version + record * count,
                    })
                    rows, save = editor["ova_layout"](cfg, "Match")
                    self.assertEqual(rows[-2]["x"], 385 if count < 11 else 375)
                    health = rows[0].copy()
                    rows[-2].update(visible=False, x=233, y=240)
                    rows[-1].update(visible=True, scale=140, x=555)
                    saved = save()
                    cfg.values.update({k.lower(): v for k, v in saved.items()})
                    again, save_again = editor["ova_layout"](cfg, "Match")
                    self.assertEqual(again[0], health)
                    self.assertEqual(again[-2:], rows[-2:])
                    self.assertEqual(save_again(), saved)


if __name__ == "__main__":
    unittest.main()
