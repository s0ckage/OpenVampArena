# SPDX-License-Identifier: GPL-2.0-or-later
"""Asset, preference and stream checks which do not require a running game."""
from hashlib import sha256
import json
from pathlib import Path
import re
import runpy
import unittest

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "tools/ova"


class DesktopText(unittest.TestCase):
    def test_atlas_matches_generator_and_approved_bytes(self):
        source = runpy.run_path(str(TOOLS / "build_console_font.py"))
        approved = json.loads((TOOLS / "release_asset_origins.json").read_bytes())
        for name, height in (("ova_sans", 1024), ("ova_board", 512)):
            path = "gfx/openvamparena/ui/" + name + ".tga"
            data = (ROOT / "gamecode/assets" / path).read_bytes()
            self.assertEqual(len(data), 18 + height * 4096)
            self.assertEqual(sha256(data).hexdigest(), approved["gamecode_assets"][path]["sha256"])
            self.assertGreater(max(data[21::4]), 240)
        metrics = (ROOT / "gamecode/code/cgame/ova_sans_metrics.h").read_text()
        widths = re.findall(r"\d+", metrics.split("ovaSansAdvance[] = {")[1].split("};")[0])
        self.assertEqual(len(widths), len(source["LETTERS"]))
        self.assertGreater(int(widths[ord("W")-32]), int(widths[ord("i")-32]))

    def test_catalog_lookup_order_and_placeholders(self):
        code = (TOOLS / "launcher/launcher_strings.h").read_text(encoding="utf-8-sig")
        rows = code.split("strings[][5]={")[1].split("};")[0]
        rows = [json.loads("[" + row.strip().rstrip(",")[1:-1] + "]") for row in rows.splitlines() if row.strip()]
        self.assertEqual([row[0] for row in rows], sorted(set(row[0] for row in rows)))
        for row in rows:
            self.assertEqual(len(row), 5)
            for translation in row:
                self.assertTrue(translation.strip())
                self.assertTrue(all(32 <= ord(c) <= 255 for c in translation), translation)
                self.assertEqual(re.findall(r"%\w", row[0]), re.findall(r"%\w", translation))

    def test_title_is_consumed_on_valid_game_entry(self):
        code = (ROOT / "code/client/cl_main.c").read_text()
        self.assertEqual(code.count("S_EndMenuIntro();"), 2)
        start = code.index("S_EndMenuIntro();", code.index("void CL_Connect_f("))
        self.assertIn("NET_StringToAdr", code[code.index("void CL_Connect_f("):start])
        sound = (ROOT / "code/client/snd_main.c").read_text()
        end = sound.split("void S_EndMenuIntro( void )")[1].split("\n}")[0]
        self.assertIn('Cvar_Set( "ova_startupIntroState", "2" )', end)
        self.assertIn("s_ovaIntroPlaying && si.StopBackgroundTrack", end)


if __name__ == "__main__":
    unittest.main()
