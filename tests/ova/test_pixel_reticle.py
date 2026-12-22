# SPDX-License-Identifier: GPL-2.0-or-later
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]
HEADERS = ROOT / "gamecode/code/qcommon"


class PixelContract(unittest.TestCase):
    def test_slots_and_wire_format(self):
        schema = (HEADERS / "reticle.h").read_text(encoding="utf-8")
        names = re.findall(r'^    \{"(cg_\w+)"', schema, re.M)
        self.assertEqual(len(names), 20)
        self.assertEqual(len(set(names)), 20)
        self.assertIn("#define AIM_BITS 196", schema)
        self.assertIn("#define AIM_BYTES (2+3*A_COUNT)", schema)
        self.assertIn("drawn.count>=280", schema)
        self.assertIn("cg_aimProfile%d", schema)
        self.assertIn("cg_aimFill%d", schema)
        self.assertIn("cg_aimFrame%d", schema)
        self.assertNotIn("cg_crosshairSize", schema)

    def test_view_and_menu_draw_whole_cells(self):
        code = (HEADERS / "aim_draw.h").read_text(encoding="utf-8")
        self.assertIn("x=floor(x);y=floor(y);", code)
        self.assertIn("Aim_Stencil(weapon)", code)
        self.assertIn("trap_R_SetColor(NULL)", code)
        self.assertNotIn("RegisterShader", code)


class EditorContract(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import runpy
        cls.module = runpy.run_path(str(ROOT / "tools/ova/launcher/desktop_editor.py"))

    def test_fields_match_native_table(self):
        schema = (HEADERS / "reticle.h").read_text(encoding="utf-8")
        rule = r'^    \{"(cg_\w+)","([^"]+)",(\d+),(\d+),(\d+)\}'
        values = re.findall(rule, schema, re.M)
        mod = self.module
        expected = [(mod["aim_name"](k, True), d, f, hi, lo)
                    for k, d, f, hi, lo in mod["AIM_FIELDS"]]
        self.assertEqual([(key, float(d), int(f), int(hi), int(lo))
                          for key, d, f, hi, lo in values], expected)

    def test_per_weapon_round_trip(self):
        encode, decode = self.module["aim_encode"], self.module["aim_decode"]
        settings = dict(T=1, Scale=100, Dot=1, Thickness=0, Red=137/255, DotAlpha=.37)
        code = encode(settings)
        self.assertEqual(len(code), 61)
        self.assertEqual(encode(decode(code)), code)
        self.assertEqual(decode(code)["Scale"], 4)
        self.assertEqual(decode(code)["Thickness"], 1)
        for invalid in (code[:-1], code+"0", "C"+code[1:], code[:-1]+"x"):
            self.assertIsNone(decode(invalid))

    def test_template_has_disjoint_masks(self):
        from PIL import Image
        mod = self.module
        a, b = mod["aim_mask"](mod["aim_template"]())
        self.assertEqual(len(a), 196)
        self.assertEqual(len(b), 196)
        self.assertTrue(int(a, 16) and int(b, 16))
        self.assertEqual(int(a, 16) & int(b, 16), 0)
        for color in ("#ffffff", "#00000000"):
            with self.assertRaises(ValueError):
                mod["aim_mask"](Image.new("RGBA", (28, 28), color))

    def test_pixels_and_t_shape(self):
        mod = self.module
        for width in (1, 2, 5):
            for scale in range(1, 5):
                values = mod["aim_decode"](mod["aim_encode"](
                    dict(T=1, Scale=scale, Thickness=width, Gap=4, Outline=0)))
                image = mod["aim_picture"](values, None, 1, "#000000", size=128)
                self.assertEqual({image.getpixel((x,y)) for x in range(128) for y in range(128)}, {(0,0,0), (255,255,255)})
                self.assertEqual(image.getpixel((64,64-6*scale)), (0,0,0))
                count = sum(image.getpixel((x,64+6*scale))[0] > 0 for x in range(128))
                self.assertEqual(count, width*scale)


if __name__ == "__main__":
    unittest.main()
