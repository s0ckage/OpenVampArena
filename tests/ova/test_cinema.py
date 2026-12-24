# SPDX-License-Identifier: GPL-2.0-or-later
"""Check material continuity and the named Vulkan profile without game data."""
import json
import math
import runpy
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/ova"))
from prepare_local_hq import lathe_normal, rocket_fin_normal


class Cinema(unittest.TestCase):
    def test_preview_boot_glows(self):
        sys.path.insert(0, str(ROOT / "tools/ova/launcher"))
        self.addCleanup(sys.path.pop, 0)
        from desktop_editor import is_boot_glow
        for key in ("models/players/ayumi/jettest", "ql/models/players/slash/slashskate.tga",
                    "ql/models/players/slash/sport_skate_red.tga"):
            self.assertTrue(is_boot_glow(key))
        for key in ("models/players/ayumi/boots.tga", "ql/models/players/slash/slash.tga",
                    "models/players/other/skate.tga"):
            self.assertFalse(is_boot_glow(key))

    def test_profile(self):
        source = (ROOT / "code/qcommon/graphics_profiles.def").read_text()
        rows = {}
        for line in source.splitlines():
            if "GFX_VK" in line or "GFX_ALL" in line:
                fields = re.findall(r'"([^"]*)"', line)
                if len(fields) in (6, 7):
                    rows[fields[0]] = fields[1:]
        self.assertEqual(rows["r_mapGreyScale"], [""] * 5)
        for key, value in {
            "r_depthOfFieldStrength": "35",
            "r_dofFocusDistance": "340",
            "r_dofTransitionDistance": "1220",
            "r_vkScreenSpaceReflections": "1",
            "r_screenSpaceReflectionStrength": "66",
            "r_adaptiveSharpening": "1",
            "r_lodbias": "-3",
            "r_bloom": "1",
            "r_vkSSRMaterialData": "1",
            "r_vkSSRMaterialRoughness": "1",
        }.items():
            with self.subTest(setting=key):
                self.assertEqual(rows[key][-1], value)

    def test_parallax_depth_and_reset(self):
        engine = (ROOT / "code/qcommon/graphics_profiles.def").read_text()
        self.assertIn('{ "r_baseParallax", GFX_VK|GFX_GL2, "0", "0", "0.002", "0.002", "0.003" }', engine)
        launcher = ROOT / "tools/ova/launcher"
        guide = json.loads((launcher / "cvars.json").read_bytes())
        self.assertEqual(guide["r_baseParallax"][-1], "0.002")
        editor = runpy.run_path(str(launcher / "desktop_editor.py"))
        for code, backend in (("renderervk", "VK"), ("renderer2", "GL2")):
            with self.subTest(backend=backend):
                init = (ROOT / "code" / code / "tr_init.c").read_text()
                self.assertIn('Cvar_Get( "r_baseParallax", "0.002"', init)
                table, _, sig = editor["graphics_slot"](True, backend)
                self.assertEqual(table["r_baseParallax"], ["0", "0", "0.002", "0.002", "0.003"])
                if backend == "VK":
                    self.assertEqual(sig, "2865382719")
        self.assertNotIn("r_baseParallax", editor["graphics_slot"](True, "GL1")[0])

    def test_legacy_gl2_slot_keeps_lens_and_depth(self):
        editor = runpy.run_path(str(ROOT / "tools/ova/launcher/desktop_editor.py"))
        cfg = editor["Config"]([])
        cfg.values["r_baseparallax"] = "0.009"
        cfg.values["ova_graphicspreset_customgl2"] = ",".join(
            ["2431201740"] + [""] * 46 + ["61", "7"])
        values = editor["graphics_values"](cfg, True, "GL2", "Custom")
        self.assertEqual(values["r_baseParallax"], "0.009")
        self.assertEqual(values["r_dofFocalLength"], "61")
        self.assertEqual(values["r_dofFStop"], "7")
        saved = editor["graphics_edits"](True, "GL2", values)
        cfg.values = {k.lower():v for k, v in saved.items() if "customGL2" in k}
        self.assertEqual(editor["graphics_values"](cfg, True, "GL2", "Custom"), values)

    def test_rocket_fin_normals(self):
        for side, points in ((1, [(1498,160,91), (1561,252,95), (1720,275,95)]),
                             (-1, [(1496,-203,86), (1559,-295,87), (1717,-320,87)])):
            for p in points:
                with self.subTest(point=p):
                    top = rocket_fin_normal(p, (-.45, side*.30, .84))
                    bottom = rocket_fin_normal(p, (-.26, side*.55, -.79))
                    self.assertIsNotNone(top)
                    self.assertEqual(top, bottom)
                    self.assertAlmostEqual(math.hypot(*top), 1)
                    self.assertIsNone(rocket_fin_normal(p, (.94, side*.34, .05)))
                    self.assertIsNone(rocket_fin_normal(p, (0, -side, 0)))
        self.assertIsNone(rocket_fin_normal((1600,146,154), (0,.93,.36)))

    def test_sky_survives_dynamic_light_passes(self):
        backend = (ROOT / "code/renderervk/tr_backend.c").read_text()
        resets = re.findall(r'backEnd\.skyRenderedThisView\s*=\s*qfalse', backend)
        self.assertEqual(len(resets), 1)
        begin = backend.split("void RB_BeginDrawingView(", 1)[1].split("\n}", 1)[0]
        self.assertIn(resets[0], begin)

    def test_lamp_interface(self):
        vk = ROOT / "code/renderervk"
        defs = (vk / "shaders/scene_effects_params.glsl").read_text()
        count = int(re.search(r'SCENE_LAMPS\s*=\s*(\d+)', defs)[1])
        self.assertGreaterEqual(count, 12)  # Two rows on Overkill.
        self.assertLessEqual(count + 2, 16)  # Also UV and solar coverage.
        self.assertRegex((vk / "vk_lamps.h").read_text(), rf'#define VK_SCENE_LAMPS {count}\b')
        for stage in ("vert", "frag"):
            code = (vk / f"shaders/scene_effects.{stage}").read_text()
            self.assertIn("uvec4 screenLights[SCENE_LAMPS]", code)
            self.assertRegex(code, rf'location\s*=\s*{count+1}\).*vec3 sunCoverage;')

    def test_shotgun_laser_hidden_before_skin_override(self):
        shared = (ROOT / "code/renderercommon/skin_lookup.h").read_text()
        self.assertIn('"w_shotgun02"', shared)
        self.assertIn('"/shotgun/shotgun"', shared)
        for renderer in ('renderer', 'renderer2', 'renderervk'):
            code = (ROOT / "code" / renderer / "tr_mesh.c").read_text()
            mesh = code.split("void R_AddMD3Surfaces(", 1)[1]
            self.assertLess(mesh.index("R_SkipMeshSurface("), mesh.index("ent->e.customShader"))

    def test_reflectivity_reporting(self):
        backend = (ROOT / "code/renderervk/tr_backend.c").read_text()
        for prefix, flag in (("", "MODEL"), ("World", "WORLD")):
            line = next(row for row in backend.splitlines() if f'"r_vk{prefix}SpecularMapActive"' in row)
            self.assertIn("MATERIAL_SPECULAR", line)
            self.assertIn(f"VK_{flag}_MATERIAL_EXPLICIT_F0", line)

    def test_partial_sun_occlusion(self):
        source = (ROOT / "code/renderervk/shaders/scene_effects.vert").read_text()
        rays = re.search(r"coverage\.x = skyCoverage\(anchor, aspect \* ([.\d]+), farDepth, (\d+)\)", source)
        disc = re.search(r"vec2 disc = aspect \* ([.\d]+);", source)
        flare = re.search(r"coverage\.y = skyCoverage\(anchor, disc, farDepth, (\d+)\)", source)

        def visibility(radius, samples, half_width):
            visible = total = 0
            for k in range(samples):
                r2 = (k + .5) / samples
                x = radius * math.cos(k * 2.39996323) * math.sqrt(r2)
                weight = 1 - .75 * r2
                total += weight
                if abs(x) > half_width:
                    visible += weight
            return visible / total

        # Central beam occludes the disc but leaves sky on both sides.
        radius, count = float(rays[1]), int(rays[2])
        self.assertEqual(visibility(float(disc[1]), int(flare[1]), .025), 0)
        self.assertGreater(visibility(radius, count, .025), .45)
        self.assertLess(visibility(radius, count, .025), .9)
        self.assertEqual(visibility(radius, count, .15), 0)

    def test_barrel_seams(self):
        for x in (225, 450, 1224):
            self.assertEqual(lathe_normal("shotgun", (x, -21, 180), (0, .2, .98)), (0, 0, 1))
        for side in (-1, 1):
            seam = (0, -24 + side * 197, 202)
            first = lathe_normal("railgun", seam, (0, side, 0))
            self.assertIsNotNone(first)
            self.assertEqual(first, lathe_normal("railgun", seam, (0, side * .98, .2)))
        a = lathe_normal("rocketl", (1600, 146, 154), (0, .93, .36))
        b = lathe_normal("rocketl", (1600, 146, 154), (0, .24, .97))
        self.assertIsNotNone(a)
        self.assertEqual(a, b)
        self.assertAlmostEqual(math.sqrt(sum(x*x for x in a)), 1)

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
