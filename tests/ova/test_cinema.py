# SPDX-License-Identifier: GPL-2.0-or-later
"""Check material continuity and the named Vulkan profile without game data."""
import math
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/ova"))
from prepare_local_hq import lathe_normal


class Cinema(unittest.TestCase):
    def test_profile(self):
        source = (ROOT / "code/qcommon/graphics_profile.inc").read_text()
        rows = {}
        for line in source.splitlines():
            if "GFX_VK" in line or "GFX_ALL" in line:
                fields = re.findall(r'"([^"]*)"', line)
                if len(fields) == 4:
                    rows[fields[0]] = fields[1:]
        self.assertEqual(rows["r_mapGreyScale"], ["", "", ""])
        for key, value in {
            "r_depthOfFieldStrength": "32",
            "r_dofFocusDistance": "768",
            "r_dofTransitionDistance": "960",
            "r_vkScreenSpaceReflections": "1",
            "r_screenSpaceReflectionStrength": "76",
            "r_adaptiveSharpening": "1",
            "r_lodbias": "-3",
            "r_bloom": "1",
            "r_vkSSRMaterialData": "1",
            "r_vkSSRMaterialRoughness": "1",
        }.items():
            with self.subTest(setting=key):
                self.assertEqual(rows[key][-1], value)

    def test_barrel_seams(self):
        a = lathe_normal("rocketl", (1600, 146, 154), (0, .93, .36))
        b = lathe_normal("rocketl", (1600, 146, 154), (0, .24, .97))
        self.assertIsNotNone(a)
        self.assertEqual(a, b)
        self.assertAlmostEqual(math.sqrt(sum(x*x for x in a)), 1)
        self.assertEqual(lathe_normal("shotgun", (950, -21, 180), (0, .2, .98)), (0, 0, 1))

    def test_legacy_package_migration(self):
        from strip_legacy_reticles import competitive_settings, rail_recharge_shader
        config = b"seta r_mapGreyScale 0.3\r\nset r_greyscale 1\nseta r_gamma 1.2\n"
        self.assertEqual(competitive_settings(config), b"seta r_gamma 1.2\n")
        emitter = (b"models/ova/weapons/railgun_cyan_emitter\n{\n{\n"
                   b"clampmap models/ova/weapons/railgun_baked.tga\nrgbGen identity\n}\n}\n")
        housing = b"housing { rgbGen identity }\n"
        migrated = rail_recharge_shader(housing + emitter)
        self.assertEqual(migrated, housing + emitter.replace(b"identity", b"entity"))
        self.assertEqual(rail_recharge_shader(migrated), migrated)
        for bad in (housing, emitter + emitter):
            with self.assertRaises(ValueError):
                rail_recharge_shader(bad)

    def test_preview_uses_native_material_channels(self):
        from io import BytesIO
        from types import SimpleNamespace
        from PIL import Image
        sys.path.insert(0, str(ROOT / "tools/ova/launcher"))
        from desktop_editor import Turntable

        def pixel_map(color):
            buf = BytesIO()
            Image.new("RGB", (4, 4), color).save(buf, "PNG")
            return buf.getvalue()

        channels = {"wmat/test.n": pixel_map((128, 130, 255)),
                    "wmat/test.p": pixel_map((122, 49, 0)),
                    "wmat/test.a": pixel_map((255, 0, 0)),
                    "wmat/test.m": pixel_map((255, 133, 49))}
        tex = Image.new("RGB", (2, 2))
        tex.info["source"] = "ql/models/weapons2/test_albedo"
        for ova in (True, False):
            assets = SimpleNamespace(ova=ova, data=channels.__getitem__)
            result = Turntable.detail_map(None, assets, tex)
            self.assertEqual(result.size, (4, 4))
            self.assertEqual(result.getpixel((1, 1)), (128, 130, 133, 49))


if __name__ == "__main__":
    unittest.main()
