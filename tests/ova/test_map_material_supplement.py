# SPDX-License-Identifier: GPL-2.0-or-later
import sys
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "ova"))
import audit_map_resources as audit


def arena(shader):
    table = [0] * 34
    fog = audit.BSP_FOG.pack(shader.encode(), 0, 0)
    table[24:26] = [audit.BSP_HEADER.size, len(fog)]
    return audit.BSP_HEADER.pack(b"IBSP", 46, *table) + fog


class MapSupplementTests(unittest.TestCase):
    def inspect(self, shader="textures/test/tile", package="map_test", collision=False, own=False):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            folder = root / "openvamparena"
            folder.mkdir()
            with ZipFile(folder / (package + ".pk3"), "w") as mod:
                mod.writestr("maps/test.bsp", arena(shader))
                if own:
                    mod.writestr("scripts/test.shader", shader + " { { map textures/local/only } }")
            stock = root / "fixture.pk3"
            with ZipFile(stock, "w") as local:
                local.writestr(shader + ".jpg", b"index-only")
                if collision:
                    local.writestr("maps/test.bsp", arena("textures/another/map"))
            return audit.audit([root], ["test"], ql=stock)["maps"]["test"]

    def test_local_supplement(self):
        result = self.inspect()
        self.assertEqual(result["oa"]["missing"], ["image: textures/test/tile"])
        self.assertEqual(result["ql_map_materials"]["missing"], [])

    def test_boundaries(self):
        for options in (dict(package="ova09"), dict(collision=True),
                        dict(shader="models/players/test/skin"), dict(shader="gfx/hud/icon")):
            with self.subTest(options=options):
                result = self.inspect(**options)
                self.assertTrue(result["ql_map_materials"]["missing"])

    def test_custom_definition_has_priority(self):
        self.assertEqual(self.inspect(own=True)["ql_map_materials"]["missing"],
                         ["image: textures/local/only"])


if __name__ == "__main__":
    unittest.main()
