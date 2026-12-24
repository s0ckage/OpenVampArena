# SPDX-License-Identifier: GPL-2.0-or-later
import re
import runpy
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
UI = ROOT / "gamecode/code/q3_ui"


class GraphicsTransition(unittest.TestCase):
    def test_preset_strengths(self):
        editor = runpy.run_path(str(ROOT / "tools/ova/launcher/desktop_editor.py"))
        native = (ROOT / "code/qcommon/graphics_profiles.def").read_text()
        rows = [line for line in native.splitlines() if 'Strength"' in line]
        self.assertGreaterEqual(len(rows), 9)
        for line in rows:
            name, *values = re.findall(r'"([^"]*)"', line)
            for backend in ("VK", "GL2"):
                if "GFX_" + backend in line:
                    table = editor["graphics_slot"](True, backend)[0]
                    base=values[:5]
                    if backend=="VK" and len(values)>5:base[-1]=values[5]
                    self.assertEqual(table[name], base+[values[6] if len(values)>6 else base[-1]], name)
                    self.assertTrue(all(float(value) > 0 for value in table[name]))

    def test_graphics_apply_restart(self):
        self.assertIn("vid_restart ova_apply", (UI / "ui_video.c").read_text())
        self.assertIn('Q_stricmp( Cmd_Argv( 1 ), "ova_apply" )',
                      (ROOT / "code/client/cl_main.c").read_text())

    def test_intro_initial_poses(self):
        scene = (UI / "ova_title_scene.inc").read_text()
        for part, pose in (("torso", "TORSO_STAND"), ("legs", "LEGS_RUN")):
            self.assertIn(f"{part}.oldFrame=introPlayer.{part}.frame=introPlayer.animations[{pose}].firstFrame", scene)

    def test_card_budget(self):
        vote = (UI / "ui_votemenu_map.c").read_text()
        cache = (UI / "ova_rx0972_map_preview.inc").read_text()
        self.assertIn("ovaGridDrawing && ovaShotLoads>=1", cache)
        self.assertLess(cache.index("return ovaShots[key].shader"), cache.index("ovaShotLoads>=1"))
        self.assertIn("return !ovaShotLoads && !ovaShotOnline;", cache)
        self.assertNotIn("UI_GetArenaInfoByNumber", cache)
        for picker in (vote, (UI / "ui_startserver.c").read_text()):
            self.assertIn("UI_DrawMapGrid(", picker)
            self.assertIn("!UI_MapGridCanPrefetch() ? -1 : UI_MapPreviewNeighbor", picker)
        self.assertNotIn("UI_MapPreview(picname[i])", vote)


if __name__ == "__main__":
    unittest.main()
