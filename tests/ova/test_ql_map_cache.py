import json
import sys
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
from zipfile import ZipFile
from zlib import crc32

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "ova"))
from prepare_local_maps import prepare_maps
from local_asset_cache import CacheNeedsPreparation


class QLMapCacheTests(unittest.TestCase):
    def test_verification_requires_a_valid_target_without_migrating_files(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            source_path = root / "source.pk3"
            legacy = root / "legacy"
            legacy.mkdir()
            cache = root / "cache"
            name = "map_stock.pk3"
            member = "maps/example.bsp"
            payload = b"test map"
            layout = root / "local_map_layout.json"
            layout.write_text(json.dumps({name: [f"{member}|{crc32(payload)}"]}), encoding="utf8")
            for path in (source_path, legacy / name):
                with ZipFile(path, "w") as archive:
                    archive.writestr(member, payload)

            with patch("prepare_local_maps.__file__", str(root / "prepare_local_maps.py")), ZipFile(source_path) as source:
                with self.assertRaises(CacheNeedsPreparation):
                    prepare_maps(source, cache, [legacy], verify_only=True)
                self.assertFalse(cache.exists())
                self.assertTrue((legacy / name).exists())

                cache.mkdir()
                self.assertEqual(prepare_maps(source, cache, [legacy]), 1)
                self.assertFalse((legacy / name).exists())
                cached = cache / name
                self.assertEqual(prepare_maps(source, cache, [legacy], verify_only=True), 1)

                cached.write_bytes(b"incomplete")
                with self.assertRaises(CacheNeedsPreparation):
                    prepare_maps(source, cache, verify_only=True)
                self.assertEqual(cached.read_bytes(), b"incomplete")
                self.assertEqual(prepare_maps(source, cache), 1)
                with ZipFile(cached) as archive:
                    self.assertEqual(archive.read(member), payload)


if __name__ == "__main__":
    unittest.main()
