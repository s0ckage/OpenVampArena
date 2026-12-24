#!/usr/bin/env python3
"""Release verifier acceptance checks using only generated archive contents."""

from hashlib import sha256
from io import BytesIO
import gzip
import json
from pathlib import Path
import stat
import struct
import subprocess
import sys
import tarfile
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile, ZipInfo, ZIP_STORED

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/ova"))
from verify_release import GAMECODE_PACKAGE, verify, verify_release_tools, verify_software_maps


def make_zip(entries):
    buffer = BytesIO()
    with ZipFile(buffer, "w", compression=ZIP_STORED) as package:
        for name, data in entries:
            package.writestr(name, data)
    return buffer.getvalue()


def make_tar(name, contents):
    buffer = BytesIO()
    with tarfile.open(fileobj=buffer, mode="w") as package:
        member = tarfile.TarInfo(name)
        member.size = len(contents)
        package.addfile(member, BytesIO(contents))
    return gzip.compress(buffer.getvalue(), mtime=0)


class ReleaseVerification(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)

    def verify(self, archive, expected, *, name="release.zip", excluded=(), download_hash=None,
               stock_excluded=(), shared_stock=None, direct_shared=()):
        path = self.root / name
        path.write_bytes(archive)
        manifest = self.root / "manifest.json"
        manifest.write_text(json.dumps({
            "schema": 1, "source": "a" * 40,
            "files": {name: {"bytes": len(data), "sha256": sha256(data).hexdigest(),
                             "provenance": "Generated release verifier fixture",
                             **({"shared_stock": shared_stock[name]} if shared_stock and name in shared_stock else {}),
                             **({"shared_stock_member": True} if name in direct_shared else {})}
                      for name, data in expected},
        }))
        return verify(path, manifest, download_hash or sha256(archive).hexdigest(),
                      set(excluded), stock_excluded=set(stock_excluded))

    def test_zip_with_pk3_records_every_file(self):
        entries = [("baseoa/assets.pk3", make_zip([("models/a.md3", b"model fixture")])),
                   ("COPYING.txt", b"license fixture")]
        receipt = self.verify(make_zip(entries), entries)
        self.assertEqual(set(receipt["files"]), {name for name, _ in entries})
        self.assertEqual(receipt["files"][entries[0][0]]["members"], [
            {"path": "models/a.md3", "bytes": 13, "sha256": sha256(b"model fixture").hexdigest()},
        ])

    def test_tar_gzip_with_pk3(self):
        nested = make_zip([("models/a.md3", b"model fixture")])
        package = make_tar("baseoa/assets.pk3", nested)
        self.assertIn("baseoa/assets.pk3", self.verify(
            package, [("baseoa/assets.pk3", nested)], name="linux.tar.gz")["files"])

    def test_stock_courses_require_a_client_for_each_install_layout(self):
        stock = {"baseoa/pak_ova_stock_courses.pk3": {
            "asset_origin": "OpenArena provenance fixture",
            "members": [{"path": "maps/oa_dm1.bsp"}],
        }}
        for executable in ("openvamparena.x64.exe", "openvamparena.x64", "bin/openvamparena.x64"):
            with self.subTest(executable=executable):
                verify_software_maps({**stock, executable: {}})
        with self.assertRaisesRegex(ValueError, "Additional map content"):
            verify_software_maps({**stock, "bin/openvamparena.ded.x64": {}})
        stock_path = "baseoa/pak_ova_stock_courses.pk3"
        installer = {**stock, "bin/openvamparena.ded.x64": {}, "INSTALL-MANIFEST.json": {}}
        installer[stock_path] = dict(stock[stock_path], sha256="0" * 64)
        with self.assertRaisesRegex(ValueError, "Additional map content"):
            verify_software_maps(installer)
        installer[stock_path]["sha256"] = "4c97751a7b82e268175a7404306e8f6ecbdebdad95d6635455331efe098b2c97"
        verify_software_maps(installer)

    def test_legacy_race_pack_is_not_an_exception_to_map_exclusion(self):
        path = "openvamparena/map_ova_free_race.pk3"
        members = [{"path": "maps/ova_race_circuit.bsp"}, {"path": "maps/ova_race_slalom.bsp"}]
        for executable in ("openvamparena.x64.exe", "bin/openvamparena.ded.x64"):
            for entries in (members, members[:1], members + [{"path": "maps/other.bsp"}]):
                for origin in ({}, {"asset_origin": "CC0 generator fixture"}):
                    with self.subTest(executable=executable, entries=entries, origin=origin):
                        with self.assertRaisesRegex(ValueError, "Additional map content"):
                            verify_software_maps({path: dict(origin, members=entries), executable: {}})

    def test_hud_preview_exemption_is_member_and_origin_specific(self):
        preview = {"path": "maps/ova_hud_preview.bsp", "asset_origin": "fixture"}
        verify_software_maps({GAMECODE_PACKAGE: {"members": [preview]}})
        for entry in ({"path": preview["path"]}, dict(preview, path="maps/other.bsp")):
            with self.assertRaisesRegex(ValueError, "Additional map content"):
                verify_software_maps({GAMECODE_PACKAGE: {"members": [entry]}})

    def test_packaged_tool_hash_matches_declared_commit(self):
        tool = "tools/ova/prepare_local_assets.py"
        source_bytes = b"print('prepare')\n"
        path = self.root / tool
        path.parent.mkdir(parents=True)
        path.write_bytes(source_bytes)
        subprocess.run(["git", "init", "--quiet", self.root], check=True)
        git = ["git", "-C", str(self.root), "-c", "user.name=QA", "-c", "user.email=qa@example.invalid",
               "-c", "commit.gpgsign=false", "-c", "core.autocrlf=false"]
        subprocess.run([*git, "add", "--", tool], check=True)
        subprocess.run([*git, "commit", "--quiet", "-m", "Pin release tool"], check=True)
        source = subprocess.check_output([*git, "rev-parse", "HEAD"], text=True).strip()

        stale = b"print('old')\n"
        path.write_bytes(stale)
        verify_release_tools(self.root, source, {tool: {"sha256": sha256(source_bytes).hexdigest()}})
        with self.assertRaisesRegex(ValueError, "Release tool differs"):
            verify_release_tools(self.root, source, {tool: {"sha256": sha256(stale).hexdigest()}})

    def test_packaged_map_generator_requires_its_tracked_modules_and_config(self):
        main = "tools/ova/mapgen/src/main.py"
        dependency = "tools/ova/mapgen/src/race_centerline.py"
        config = "tools/ova/mapgen/config/race.json"
        tracked = {main: b"import race_centerline\n", dependency: b"COURSE = 71\n", config: b"{}\n"}
        for name, data in tracked.items():
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        subprocess.run(["git", "init", "--quiet", self.root], check=True)
        git = ["git", "-C", str(self.root), "-c", "user.name=QA", "-c", "user.email=qa@example.invalid",
               "-c", "commit.gpgsign=false", "-c", "core.autocrlf=false"]
        subprocess.run([*git, "add", "--", *tracked], check=True)
        subprocess.run([*git, "commit", "--quiet", "-m", "Pin the generator runtime"], check=True)
        source = subprocess.check_output([*git, "rev-parse", "HEAD"], text=True).strip()
        manifest = {name: {"sha256": sha256(data).hexdigest()} for name, data in tracked.items()}

        verify_release_tools(self.root, source, manifest)
        for omitted in (dependency, config):
            with self.subTest(omitted=omitted), self.assertRaisesRegex(ValueError, "Incomplete packaged map generator"):
                verify_release_tools(self.root, source, {name: entry for name, entry in manifest.items() if name != omitted})

    def test_wrong_download_hash(self):
        entries = [("COPYING.txt", b"license")]
        with self.assertRaisesRegex(ValueError, "Downloaded archive SHA-256"):
            self.verify(make_zip(entries), entries, download_hash="0" * 64)

    def test_unapproved_and_missing_members(self):
        entries = [("COPYING.txt", b"license")]
        with self.assertRaisesRegex(ValueError, "Unapproved member"):
            self.verify(make_zip(entries + [("extra.txt", b"extra")]), entries)
        with self.assertRaisesRegex(ValueError, "Missing approved"):
            self.verify(make_zip([]), entries)
        with self.assertRaisesRegex(ValueError, "Unapproved content"):
            self.verify(make_zip([("COPYING.txt", b"changed")]), entries)

    def test_private_path_even_when_hash_is_approved(self):
        for private in ("baseq3/pak00.pk3", "cache/OVA/QL/mesh.md3"):
            with self.subTest(private=private):
                data = [(private, b"fixture")]
                with self.assertRaisesRegex(ValueError, "Private Steam path"):
                    self.verify(make_zip(data), data)
                entries = [("renamed.pk3", make_zip(data))]
                with self.assertRaisesRegex(ValueError, "Private Steam path"):
                    self.verify(make_zip(entries), entries)

    def test_private_binding_in_renamed_pk3(self):
        for binding in (b"ova-taunt-v1:abcdef12:123", b"ova-hq-v1:abcdef12:123"):
            with self.subTest(binding=binding):
                entry = ZipInfo("models/a.md3")
                entry.comment = binding
                entries = [("renamed.pk3", make_zip([(entry, b"fixture")]))]
                with self.assertRaisesRegex(ValueError, "Private Steam cache binding"):
                    self.verify(make_zip(entries), entries)

    def test_excluded_asset_even_under_new_name(self):
        forbidden = b"excluded data"
        entries = [("renamed.pk3", make_zip([("models/new-name.md3", forbidden)]))]
        with self.assertRaisesRegex(ValueError, "Excluded asset"):
            self.verify(make_zip(entries), entries, excluded=[sha256(forbidden).hexdigest()])

    def test_shared_free_asset_approval_is_bound_to_package_path_and_hash(self):
        payload = b"independently authored shared fixture"
        digest = sha256(payload).hexdigest()
        pack = "free.pk3"
        path = "textures/free.tga"
        approval = {pack: {path: {"sha256": digest, "provenance": "Free source manifest"}}}
        entries = [(pack, make_zip([(path, payload)]))]
        nested = self.verify(make_zip(entries), entries, stock_excluded=[digest],
                             shared_stock=approval)["files"][pack]["members"]
        self.assertEqual(nested[0]["shared_stock_provenance"], "Free source manifest")
        with self.assertRaisesRegex(ValueError, "Excluded asset"):
            self.verify(make_zip(entries), entries, stock_excluded=[digest], excluded=[digest],
                        shared_stock=approval)
        for member, data, message in (
            ("textures/renamed.tga", payload, "Excluded asset"),
            (path, b"different contents", "approval does not match"),
            ("textures/unrelated.tga", b"different contents", "Unused shared stock approval"),
        ):
            with self.subTest(member=member, message=message):
                changed = [(pack, make_zip([(member, data)]))]
                with self.assertRaisesRegex(ValueError, message):
                    self.verify(make_zip(changed), changed, stock_excluded=[digest], shared_stock=approval)
        copy = entries + [("other.pk3", entries[0][1])]
        with self.assertRaisesRegex(ValueError, "Excluded asset"):
            self.verify(make_zip(copy), copy, stock_excluded=[digest], shared_stock=approval)

    def test_direct_pk3_uses_member_provenance_for_approved_stock_overlap(self):
        member = "textures/free.tga"
        payload = b"independently authored shared fixture"
        digest = sha256(payload).hexdigest()
        entries = [(member, payload)]
        archive = make_zip(entries)
        receipt = self.verify(archive, entries, name="free.pk3", stock_excluded=[digest],
                              direct_shared=[member])
        self.assertEqual(receipt["files"][member]["shared_stock_provenance"],
                         "Generated release verifier fixture")
        for options, error in (
            ({"name": "free.zip", "stock_excluded": [digest]}, "Invalid direct shared"),
            ({"name": "free.pk3"}, "approval does not match"),
            ({"name": "free.pk3", "stock_excluded": [digest], "excluded": [digest]}, "Unapproved content"),
        ):
            with self.subTest(options=options):
                with self.assertRaisesRegex(ValueError, error):
                    self.verify(archive, entries, direct_shared=[member], **options)
        renamed = entries + [("textures/copied.tga", payload)]
        with self.assertRaisesRegex(ValueError, "Unapproved content"):
            self.verify(make_zip(renamed), renamed, name="free.pk3", stock_excluded=[digest],
                        direct_shared=[member])

    def test_unrecognized_archive_inside_pk3(self):
        for path in ("renamed.txt", "nested.zip"):
            with self.subTest(path=path):
                hidden = make_zip([("anything.txt", b"fixture")])
                entries = [("media.pk3", make_zip([(path, hidden)]))]
                with self.assertRaisesRegex(ValueError, "Archive payload|Unexpected archive"):
                    self.verify(make_zip(entries), entries)

    def test_bad_paths_and_links_inside_pk3(self):
        link = ZipInfo("models/model.md3")
        link.create_system = 3
        link.external_attr = (stat.S_IFLNK | 0o777) << 16
        cases = [
            ([("../model.md3", b"file")], "Invalid archive path"),
            ([("models/aux.md3", b"file")], "Invalid archive path"),
            ([("A.md3", b"file"), ("a.md3", b"file")], "Duplicate archive path"),
            ([("models", b"file"), ("models/model.md3", b"file")], "File conflicts"),
            ([(link, b"link target")], "not an ordinary file"),
        ]
        for nested, message in cases:
            with self.subTest(message=message):
                entries = [("media.pk3", make_zip(nested))]
                with self.assertRaisesRegex(ValueError, message):
                    self.verify(make_zip(entries), entries)

    def test_tampered_nested_crc(self):
        marker = b"stored crc fixture"
        nested = make_zip([("models/a.md3", marker)]).replace(marker, b"x" + marker[1:], 1)
        entries = [("media.pk3", nested)]
        from zipfile import BadZipFile
        with self.assertRaisesRegex(BadZipFile, "Bad CRC"):
            self.verify(make_zip(entries), entries)

    def test_tampered_gzip_crc_and_second_archive(self):
        entries = [("COPYING.txt", b"license")]
        package = make_tar(*entries[0])
        crc, size = struct.unpack("<II", package[-8:])
        with self.assertRaisesRegex(gzip.BadGzipFile, "CRC check failed"):
            self.verify(package[:-8] + struct.pack("<II", crc ^ 1, size), entries, name="release.tar.gz")
        with self.assertRaisesRegex(ValueError, "Unexpected data after tar members"):
            self.verify(package + make_tar("extra.txt", b"extra"), entries, name="release.tar.gz")


if __name__ == "__main__":
    unittest.main(verbosity=2)
