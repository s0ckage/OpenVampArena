import json
import sys
import unittest
from concurrent.futures import ProcessPoolExecutor
from functools import partial
from multiprocessing import get_context
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "ova"))
from local_asset_cache import CacheNeedsPreparation, cache_lock, cache_package


def build_part(name):
    return [(name, name.encode(), b"binding")], {"frames": 1}


class CacheRecoveryTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.package = self.root / "players.pk3"
        self.builds = 0

    def generate(self, name="head"):
        self.builds += 1
        return [(name, b"payload", b"binding")], {"frames": 1}

    def prepare(self, metadata=None):
        return cache_package(self.package, "manifest", [("head", {}, self.generate)],
                             lambda: None, lambda *_: None, metadata)

    def test_tool_fingerprints_follow_file_replacement_within_lock(self):
        from unittest.mock import patch
        from local_asset_cache import fingerprint, tool_inputs

        tool = self.root / "generator.py"
        tool.write_bytes(b"v1")
        with patch("local_asset_cache.fingerprint", wraps=fingerprint) as reads:
            with cache_lock(self.root):
                first = tool_inputs(tool)
                self.assertEqual(first, tool_inputs(tool))
                self.assertEqual(reads.call_count, 1)
                updated = self.root / "replacement"
                updated.write_bytes(b"v2")
                updated.replace(tool)
                self.assertNotEqual(first, tool_inputs(tool))
            with cache_lock(self.root):
                tool_inputs(tool)
            self.assertEqual(reads.call_count, 3)

    def test_generated_members_released_before_next_job(self):
        import weakref

        class Members(list):
            pass

        seen = []

        def generate(name):
            if seen:
                self.assertIsNone(seen[-1]())
            members = Members([(name, b"payload", b"binding")])
            seen.append(weakref.ref(members))
            return members, {"frames": 1}

        jobs = [(name, {}, lambda key=name: generate(key)) for name in ("head", "torso")]
        with cache_lock(self.root):
            result = cache_package(self.package, "manifest", jobs, lambda: None, lambda *_: None)
        self.assertEqual(result["generated"], 2)
        self.assertIsNone(seen[-1]())

    def test_parallel_generation_publishes_in_serial_archive_order(self):
        labels = ("upper", "lower", "head")
        jobs = [(name, {}, partial(build_part, name)) for name in labels]
        with ProcessPoolExecutor(max_workers=2, mp_context=get_context("spawn")) as executor:
            with cache_lock(self.root):
                result = cache_package(self.package, "manifest", jobs, lambda: None, lambda *_: None,
                                       executor=executor, workers=2)
        self.assertEqual(result["generated"], len(labels))
        with ZipFile(self.package) as package:
            self.assertEqual(package.namelist(), [*labels, "manifest"])
        previous = self.package.read_bytes()
        with cache_lock(self.root, verify_only=True):
            result = cache_package(self.package, "manifest", jobs, lambda: None, lambda *_: None)
        self.assertEqual(result["generated"], 0)
        self.assertEqual(self.package.read_bytes(), previous)

    def test_verify_compatible_generator_preserves_archive(self):
        self.prepare()
        before = self.package.read_bytes()
        with cache_lock(self.root, verify_only=True):
            result = cache_package(self.package, "manifest", [("head", {"generator": "new"}, self.generate)],
                                   lambda: None, lambda *_: None, previous_inputs=lambda _: ({},))
        self.assertEqual(result["cache"], "reused")
        self.assertEqual(self.package.read_bytes(), before)

    def test_old_recipe_is_rejected_read_only_and_rebuilt_selectively(self):
        def jobs(recipe):
            return [
                ("head", {"generator": recipe}, self.generate),
                ("torso", {"generator": "unchanged"}, partial(self.generate, "torso")),
            ]

        with cache_lock(self.root):
            cache_package(self.package, "manifest", jobs("v1"), lambda: None, lambda *_: None)
        before = self.package.read_bytes()
        with self.assertRaises(CacheNeedsPreparation), cache_lock(self.root, verify_only=True):
            cache_package(self.package, "manifest", jobs("v2"), lambda: None, lambda *_: None)
        self.assertEqual(self.package.read_bytes(), before)
        self.assertEqual(self.builds, 2)

        with cache_lock(self.root):
            result = cache_package(self.package, "manifest", jobs("v2"), lambda: None, lambda *_: None)
        self.assertEqual((result["generated"], result["reused"]), (1, 1))
        with cache_lock(self.root, verify_only=True):
            result = cache_package(self.package, "manifest", jobs("v2"), lambda: None, lambda *_: None)
        self.assertEqual(result["cache"], "reused")
        self.assertEqual(self.builds, 3)

    def test_changed_metadata_republishes_without_rebaking(self):
        self.prepare({"generated_weapons": ["first"]})
        self.assertEqual(self.prepare({"generated_weapons": ["second"]})["cache"], "updated")
        with ZipFile(self.package) as package:
            self.assertEqual(json.loads(package.read("manifest"))["generated_weapons"], ["second"])
        self.assertEqual(self.prepare({"generated_weapons": ["second"]})["cache"], "reused")
        self.assertEqual(self.builds, 1)

    def test_repair_unreadable_zip_methods_and_flags(self):
        import struct

        self.prepare()
        for name in ("head", "manifest"):
            for method, flags in ((99, 0), (8, 1), (8, 0x40), (8, 0x20)):
                with self.subTest(name=name, method=method, flags=flags):
                    with ZipFile(self.package) as archive:
                        local = archive.getinfo(name).header_offset
                        start = archive.start_dir
                    data = bytearray(self.package.read_bytes())
                    central = data.index(name.encode(), start) - 46
                    self.assertEqual(data[central:central + 4], b"PK\x01\x02")
                    struct.pack_into("<HH", data, local + 6, flags, method)
                    struct.pack_into("<HH", data, central + 8, flags, method)
                    self.package.write_bytes(data)
                    with cache_lock(self.root, verify_only=True), self.assertRaises(CacheNeedsPreparation):
                        self.prepare()
                    self.assertEqual(self.package.read_bytes(), data)
                    self.assertEqual(self.prepare()["generated"], 1)
                    self.assertEqual(self.prepare()["cache"], "reused")

    def test_missing_detail_repaired_after_verification(self):
        self.prepare()
        with ZipFile(self.package) as package:
            raw = json.loads(package.read("manifest"))
            entry, payload = package.getinfo("head"), package.read("head")
        del raw["assets"]["head"]["detail"]
        with ZipFile(self.package, "w") as package:
            package.writestr(entry, payload)
            package.writestr("manifest", json.dumps(raw))
        with cache_lock(self.root, verify_only=True), self.assertRaises(CacheNeedsPreparation):
            self.prepare()
        self.assertEqual(self.prepare()["generated"], 1)
        self.assertEqual(self.prepare()["generated"], 0)

    def test_interrupted_replacement_resumes_from_checkpoint(self):
        self.prepare()
        original = self.package.read_bytes()
        attempts = []
        def part(key):
            attempts.append(key)
            return [(key, key.encode(), b"binding")], {"frames": 1}

        def jobs(interrupt):
            yield "head", {"version": 2}, lambda: part("head")
            if interrupt:
                raise InterruptedError("interrupted while preparing second part")
            yield "torso", {"version": 2}, lambda: part("torso")

        def update(interrupt):
            with cache_lock(self.root):
                return cache_package(self.package, "manifest", jobs(interrupt),
                                     lambda: None, lambda *_: None)

        with self.assertRaises(InterruptedError):
            update(True)
        self.assertEqual(self.package.read_bytes(), original)
        result = update(False)
        self.assertEqual((result["generated"], result["reused"]), (1, 1))
        self.assertEqual(attempts, ["head", "torso"])
        self.assertEqual(update(False)["generated"], 0)

    def test_rejects_empty_success_but_reuses_declared_fallback(self):
        fallback = [("head", {}, lambda: ([], {"fallback": "source mesh missing"}))]
        args = (self.package, "manifest", fallback, lambda: None, lambda *_: None)
        cache_package(*args)
        with cache_lock(self.root, verify_only=True):
            self.assertEqual(cache_package(*args)["cache"], "reused")
        with ZipFile(self.package) as package:
            raw = json.loads(package.read("manifest"))
        raw["assets"]["head"]["detail"] = {"frames": 1}
        with ZipFile(self.package, "w") as package:
            package.writestr("manifest", json.dumps(raw))
        with cache_lock(self.root, verify_only=True), self.assertRaises(CacheNeedsPreparation):
            cache_package(*args)


if __name__ == "__main__":
    unittest.main()
