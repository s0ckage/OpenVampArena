# SPDX-License-Identifier: GPL-2.0-or-later
"""Profile, VM, translation and Vulkan contracts for client effects."""
import json
from pathlib import Path
import runpy
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
LAUNCHER = ROOT / "tools/ova/launcher"
EDITOR = runpy.run_path(str(LAUNCHER / "desktop_editor.py"))


class WeaponEffects(unittest.TestCase):
    def test_empty_trail_pool_and_point_emitters(self):
        trail = (ROOT / "gamecode/code/cgame/ova_fire_missile_trail.inc").read_text()
        draw = trail.split("void CG_AddFireMissileTrails(void)", 1)[1]
        self.assertLess(draw.index("if (!fireTrailsActive) return"), draw.index("for ("))
        self.assertLess(draw.index("fireTrailsActive = qfalse"), draw.index("fireTrailsActive = qtrue"))
        self.assertIn("fireTrailsActive = qtrue", trail.split("trail->updatedAt = cg.time")[0])
        shader = (ROOT / "code/renderervk/shaders/scene_effects.frag").read_text()
        self.assertEqual(shader.count("if(any(notEqual(a.xyz,b.xyz)))"), 2)
        self.assertIn("gap2>6.25*radius*radius", shader)
        self.assertIn("viewDistance(projectedUV(q))", shader)

    def test_surface_contact_and_visibility(self):
        vk = ROOT / "code/renderervk"
        local = (ROOT / "gamecode/code/cgame/cg_localents.c").read_text()
        self.assertIn("CG_FitBlast(&le->blast",local)
        self.assertIn(".16f*re.radius-le->blast.clearance[0]",local)
        self.assertIn("le->blast.normal[0],re.oldorigin",local)
        self.assertIn("VK_PackWeaponReflections",(vk/"weapon_fx.inc").read_text())
        shader = (vk/"shaders/scene_effects.frag").read_text()
        self.assertIn("depth+.25<emitter.z",shader)
        self.assertIn("coverage=sourceRadius/radius",shader)
        self.assertIn("segment ? .33*coverage : .83*coverage*coverage",shader)
        self.assertIn("tint*energy*falloff",shader)

    def test_lighting_roundtrip(self):
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/"isolated.cfg"
            path.write_text('bind MOUSE2 "+zoom"\n')
            for backend in ("VK","GL1","GL2"):
                for light in ("0","1","2"):
                    cfg=EDITOR["Config"]([path])
                    changes={"r_dynamicLight":light}
                    if backend=="VK": changes["r_weaponEffects"]="0"
                    cfg.save(EDITOR["weapon_style_edits"](cfg,"Cinema",changes,backend))
                    state=EDITOR["graphics_values"](EDITOR["Config"]([path]),True,backend,"Custom")
                    for key,value in changes.items():
                        self.assertEqual(state[key],value)
                    self.assertIn('bind MOUSE2 "+zoom"',path.read_text())

    def test_effect_defaults(self):
        guide=json.loads((LAUNCHER/"cvars.json").read_bytes())
        client=(ROOT/"gamecode/code/cgame/cg_main.c").read_text()
        for k,v in [("cg_gibStyle","0"),("cg_modernBlood","1"),("cg_rocketHeat","0"),
                    ("cg_rocketFlameSize","100"),("cg_explosionSize","100")]:
            self.assertEqual(guide[k][2],v)
            self.assertIn('"'+k+'","'+v+'"',client)
        shader=(ROOT/"code/renderervk/shaders/weapon_fx.vert").read_text()
        self.assertIn("if(fx.clock.y==6.) arc*=.105",shader)
        self.assertIn("r_dynamiclight->integer==2",(ROOT/"code/renderervk/weapon_fx.inc").read_text())

    def test_search_persistence(self):
        source = (LAUNCHER / "launcher.c").read_text()
        self.assertIn("finishString(s->serverSearch",source)
        self.assertIn("escapeToml(safeSearch",source)
        self.assertIn("Q_strncpyz(queryDraft,state.serverSearch",source)
        self.assertIn("setup==SETUP_DONE && (searchEdited",source)

    def test_profile_defaults_and_independent_flame(self):
        table = EDITOR["GRAPHICS_TABLES"]
        self.assertEqual(table["VK"]["r_weaponEffects"], ["0", "1", "0", "0", "1", "1"])
        for backend, rows in table.items():
            self.assertNotIn("cg_rocketFlameSize", rows)
            self.assertNotIn("cg_rocketFlameOpacity", rows)
            if backend != "VK":
                self.assertNotIn("r_weaponEffects", rows)

    def test_roundtrip(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "profile.cfg"
            path.write_bytes(b'bind MOUSE1 "+attack"\r\nseta sensitivity "2.35"\r\n')
            cfg = EDITOR["Config"]([path])
            sliders = {"cg_rocketFlameSize": "81", "cg_rocketFlameOpacity": "33"}
            apply = EDITOR["weapon_style_edits"]
            self.assertEqual(apply(cfg, "Cinema", sliders), sliders)
            cfg.save(apply(cfg, "Cinema", dict(sliders, r_weaponEffects="0")))
            saved = EDITOR["Config"]([path])
            custom = EDITOR["graphics_values"](saved, True, "VK", "Custom")
            original = EDITOR["graphics_values"](cfg, True, "VK", "Cinema")
            self.assertEqual(custom, dict(original, r_weaponEffects="0"))
            self.assertEqual(saved.get("sensitivity"), "2.35")
            self.assertIn(b'bind MOUSE1 "+attack"', path.read_bytes())
            self.assertEqual(saved.get("cg_rocketFlameOpacity"), "33")

    def test_guide_and_menu(self):
        guide = json.loads((LAUNCHER / "cvars.json").read_bytes())
        menu = (ROOT / "gamecode/code/q3_ui/ui_preferences.c").read_text()
        client = (ROOT / "gamecode/code/cgame/cg_main.c").read_text()
        for key in ("cg_rocketFlameSize", "cg_rocketFlameOpacity", "r_weaponEffects"):
            self.assertIn(key, client)
            self.assertIn(key, menu)
        self.assertTrue(EDITOR["GRAPHICS_TABLES"]["VK"].keys() <= guide.keys())
        for key in ("cg_rocketFlameSize", "cg_rocketFlameOpacity", "r_weaponEffects",
                    "r_legacyParticles", "r_legacyMaterials", "cg_gibTransition"):
            strings = {EDITOR["guide_description"](guide[key][1], lang)
                       for lang in ("en", "fr", "de", "it", "es")}
            self.assertEqual(len(strings), 5)
            self.assertNotIn("", strings)

    def test_fallback_and_shader_budget(self):
        vk = ROOT / "code/renderervk"
        queue = (vk / "weapon_fx.inc").read_text()
        self.assertIn("!r_weaponEffects->integer", queue)
        self.assertIn("weaponCount>=ARRAY_LEN(weaponDraws)", queue)
        self.assertEqual(queue.count("qvkCmdDraw("), 1)
        self.assertIn("backEnd.refdef.time", queue)
        fragment = (vk / "shaders/weapon_fx.frag").read_text()
        self.assertIn("depthAt(point)", fragment)
        self.assertIn("if(type==10)", fragment)
        self.assertIn("z-eyeZ+w*shell", fragment)
        self.assertIn("RF_OVA_TRAIL_SMOKE", (vk / "tr_surface.c").read_text())
        for path in ("code/renderercommon", "gamecode/code/renderer"):
            self.assertIn("RF_OVA_TRAIL_SMOKE", (ROOT / path / "tr_types.h").read_text())
        self.assertIn("uvec4 bits", fragment)
        self.assertNotIn("fract(v*.1031)", fragment)
        self.assertIn("!r_picmip->integer", (vk / "vk.c").read_text())
        for filename in ("cg_ents.c", "cg_unlagged.c"):
            self.assertIn("CG_AddRocketFireball(&", (ROOT / "gamecode/code/cgame" / filename).read_text())


if __name__ == "__main__":
    unittest.main()
