# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify the shipped startup sprites, model gating and settled title interval."""
from pathlib import Path
import hashlib
import json
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]
UI = ROOT / "gamecode/code/q3_ui"
SCENE = (UI / "ova_title_scene.inc").read_text()


class TitleTests(unittest.TestCase):
    def test_provenance(self):
        listing = json.loads((ROOT / "tools/ova/release_asset_origins.json").read_bytes())
        names = ["stain", "flare"]
        names.extend(f"f{i:02}" for i in range(49))
        for stem in names:
            name = f"gfx/openvamparena/impact/{stem}.tga"
            image = (ROOT / "gamecode/assets" / name).read_bytes()
            self.assertEqual(listing["gamecode_assets"][name]["sha256"], hashlib.sha256(image).hexdigest())

    def test_still_frame(self):
        menu = (UI / "ui_menu.c").read_text()
        hold = int(re.search(r"#define OVA_TITLE_HOLD_END_MS (\d+)", menu)[1])
        self.assertGreaterEqual(hold - 1000*48/24, 350)
        renderer = (ROOT / "tools/assets/render_title.py").read_text()
        self.assertIn("min(240,round(t*120))", renderer)
        self.assertIn("assert history[-1][2]", renderer)

    def test_coverage_and_projection(self):
        shader = (ROOT / "gamecode/assets/scripts/ova_player_materials_v2.shader").read_text()
        stage = shader.split("ova/title/letterMask")[1]
        self.assertIn("clampmap gfx/openvamparena/start.png", stage)
        self.assertIn("blendFunc filter", stage)
        self.assertLess(SCENE.index("IntroStamp(introStain"), SCENE.index("IntroStamp(introMask"))
        self.assertLess(SCENE.index("IntroStamp(introMask"), SCENE.index("IntroStamp(introFilm"))
        self.assertIn("INTRO_FOOT*size", SCENE)
        self.assertIn("if(frame>48)frame=48", SCENE)

    def test_provider_and_no_gore(self):
        setup = SCENE.split("static void IntroPrepare")[1].split("static void IntroRunner")[0]
        self.assertLess(setup.index("UI_OVAActiveProvider"), setup.index("ql-keel/default"))
        self.assertIn("gargoyle/default", setup)
        self.assertLess(setup.index("ova/ql/models/players/keel/lower.md3"), setup.index("ql-keel/default"))
        self.assertIn("keel?WP_SHOTGUN:WP_MACHINEGUN", setup)
        self.assertLess(setup.index("if(introGore)"), setup.index("impact/stain.tga"))
        self.assertIn("if(!introGore || size<1)return;", SCENE)


if __name__ == "__main__":
    unittest.main()
