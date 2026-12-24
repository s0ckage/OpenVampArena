# SPDX-License-Identifier: GPL-2.0-or-later
"""Local model and graphics checks, no Steam installation required."""
from hashlib import sha256
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/ova"))
import prepare_local_hq as hq


class Graphics(unittest.TestCase):
    def test_duplicate_uv_edges(self):
        points = [(0,0,0,0), (0,8,0,0), (8,0,0,0),
                  (8,0,0,6), (0,8,0,6), (8,8,0,6)]
        buf = b"".join(hq.VERTEX.pack(*p) for p in points)
        header = [0] * 11 + [len(buf)]
        triangles = [(0,1,2), (3,4,5)]
        out = hq.join_weapon_panels([(header, buf, triangles)])
        result = list(hq.VERTEX.iter_unpack(out[0][1]))
        self.assertEqual([p[:3] for p in result], [p[:3] for p in points])
        self.assertEqual(result[1], result[4])
        self.assertEqual(result[2], result[3])
        self.assertEqual(hq.join_weapon_panels(out), out)

    def test_rocket_fin_symmetry(self):
        for y, side in ((144, 1), (-194, -1)):
            p = (1600, y, 150)
            fin = hq.lathe_normal("rocketl", p, (-.46, side*.33, .82))
            bore = hq.lathe_normal("rocketl", p, (0, side*.93, .36))
            self.assertIsNotNone(fin)
            self.assertEqual(fin, bore)
            self.assertIsNone(hq.rocket_fin_normal(p, (1,0,0)))
        left = hq.rocket_fin_normal((1610,-282,125), (-.46,-.33,.82))
        right = hq.rocket_fin_normal((1610,232,125), (-.46,.33,.82))
        self.assertEqual(left, (right[0], -right[1], right[2]))

    def test_cinema(self):
        source = (ROOT / "code/qcommon/graphics_profiles.def").read_text()
        for name, value in (("r_lodbias", "-3"), ("r_specularMapping", "1"),
                            ("r_normalMapping", "1"), ("r_dofFocusDistance", "540")):
            self.assertRegex(source, r'"'+name+r'", [^\n]*GFX_VK[^\n]*"'+value+r'" *\}' if name != "r_lodbias"
                             else r'"r_lodbias", GFX_ALL[^\n]*"'+value+r'" *\}')

    def test_authored_mesh_rebuild(self):
        from refine_ova_panels import beveled_variant
        from align_ova_weapon_normals import continuous_normals, seat_plasma_insert
        folder = ROOT / "gamecode/assets/models/ova/weapons"
        paths = sorted(folder.glob("*.md3"))
        self.assertGreaterEqual(len(paths), 32)
        # The solid launcher inserts and vent rims postdate the general
        # bevel pass. Check every finished LOD against the 1.0.3 meshes.
        finished = {
            "grenadel.md3": "1b0b16c038f2d22c508fe1bacba6a6288c8e80b0e9b1ef75a673f7e445e2f98e",
            "grenadel_1.md3": "79a62e2cb50c75f1b9d91cddcff777f3989e772e3354efecca6406ccaf5373ae",
            "grenadel_2.md3": "b4a2cba4f6fa86a5d28f7fcdd75d5a18007412ac2e6d595ac3de89a4a0ca8e43",
            "grenadel_hq.md3": "b3e0f8a31cd62e783bd54d1d93282c93466c1aa3cafa36b18f203e05e5c2d759",
            "rocketl.md3": "e5683981be83828e811011cd3505da784a8fee52857267adfc12cc3a1183633b",
            "rocketl_1.md3": "db87509522477dff84d1d6b1bbbf2bed100df69ea47645ad838f3dbbc5b682c8",
            "rocketl_2.md3": "1d346b24c2abf780d4684c37f7a2b7b84d1f8d9dd26caa0e9131a4c442075b4d",
            "rocketl_hq.md3": "ac7fe28b4c269272375608a36423934465d06b3539ff8abe8b0430fe4f4a75ac",
        }
        self.assertTrue(finished.keys() <= {path.name for path in paths})
        for path in paths:
            data = path.read_bytes()
            if path.name in finished:
                self.assertEqual(sha256(data).hexdigest(), finished[path.name], path.name)
                continue
            if path.stem.endswith('_hq'):
                source = path.with_name(path.stem[:-3]+'.md3').read_bytes()
                self.assertTrue(data == beveled_variant(source), path.name)
                continue
            self.assertTrue(data == continuous_normals(data), path.name)
            if path.name.startswith("plasma"):
                self.assertTrue(data == seat_plasma_insert(data), path.name)

    def test_launcher_mesh_catalog(self):
        from release_asset_policy import AssetPolicy
        catalog = AssetPolicy.from_file()
        root = ROOT / "gamecode/assets"
        folder = root / "models/ova/weapons"
        assets = [folder / "rocketl_inner.tga"]
        for base in ("rocketl", "grenadel"):
            assets.extend(folder / (base + lod + ".md3") for lod in ("", "_1", "_2", "_hq"))
        self.assertEqual(assets[0].read_bytes(), bytes.fromhex("000002000000000000000000080008001820") + bytes(192))
        for asset in assets:
            catalog.check(catalog.gamecode, asset.relative_to(root).as_posix(), sha256(asset.read_bytes()).hexdigest())

    def test_guide_and_preview(self):
        import json
        import runpy
        folder = ROOT / "tools/ova/launcher"
        editor = runpy.run_path(str(folder / "desktop_editor.py"))
        entries = json.loads((folder / "cvars.json").read_text(encoding="utf8"))
        self.assertEqual(len(editor["EFFECTS"]), 6)
        self.assertIn(("rocketFlame", "Rocket flame", -1), editor["EFFECTS"])
        for name, label, index in editor["EFFECTS"]:
            self.assertEqual(entries["cg_"+name+"Size"][2], "100" if name in ("rocketFlame","explosion") else "50")
            self.assertIn("cg_"+name+"Opacity", entries)
            for sz, alpha in ((0,100), (50,0)):
                self.assertIsNone(editor["effect_sprite"](None,index,sz,alpha,None,0,0))


if __name__ == "__main__":
    unittest.main()
