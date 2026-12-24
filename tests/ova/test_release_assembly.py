#!/usr/bin/env python3
"""Exercise archive assembly and the release verifier through the same manifest."""

from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess
import sys
from tarfile import open as tar
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[2]/"tools/ova"))
from assemble_release import OA_PATCH_088_SHA256, RETIRED_SERGEI_PACKS, assemble, paired_pure_files
from release_asset_policy import AssetPolicy
from verify_release import verify_client_launcher_layout, verify_release_tools


class ReleaseAssembly(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.stage = self.root/"stage"
        self.stage.mkdir()
        self.binary = self.stage/"bin/client.x64"
        self.binary.parent.mkdir()
        self.binary.write_bytes(b"client fixture")
        self.asset = self.stage/"data.pk3"
        with ZipFile(self.asset, "w") as bundle:
            bundle.writestr("models/model.md3", b"asset fixture")
        self.manifest = self.root/"approved.json"
        files = {}
        for path in (self.binary, self.asset):
            data = path.read_bytes()
            files[path.relative_to(self.stage).as_posix()] = {
                "bytes":len(data),"sha256":sha256(data).hexdigest(),"provenance":"Generated test data",
                "executable":path == self.binary,
            }
        self.manifest.write_text(json.dumps({"schema":1,"source":"a"*40,"files":files}),encoding="utf8")

        self.policy = AssetPolicy({"data.pk3": {"sha256": files["data.pk3"]["sha256"],
                                  "origin": "Independent synthetic data", "terms": "Fixture only"}}, {})

    def assemble(self, output, exclusions=()):
        return assemble(self.stage, self.manifest, output, exclusions, asset_policy=self.policy)

    def test_repeatable_zip_and_tar_and_executable_modes(self):
        for suffix in (".zip", ".tar.gz"):
            with self.subTest(suffix=suffix):
                original = self.root/("original"+suffix)
                second = self.root/("second"+suffix)
                first_receipt = self.assemble(original)
                os.utime(self.binary,(1000000000,1000000000))
                (self.stage/"local-only.txt").touch()
                second_receipt = self.assemble(second)
                self.assertEqual(first_receipt["sha256"],second_receipt["sha256"])
                self.assertEqual(original.read_bytes(),second.read_bytes())
                if suffix == ".zip":
                    with ZipFile(original) as package:
                        self.assertEqual(package.getinfo("bin/client.x64").external_attr>>16 & 0o777,0o755)
                else:
                    with tar(original,"r:gz") as package:
                        self.assertEqual(package.getmember("bin/client.x64").mode,0o755)
                        self.assertEqual(package.getmember("data.pk3").mode,0o644)

    def test_no_publish_on_unapproved_bytes(self):
        self.binary.write_bytes(b"other fixture!")
        for suffix in (".zip",".tar.gz"):
            destination=self.root/("test"+suffix)
            with self.subTest(suffix=suffix), self.assertRaisesRegex(ValueError,"SHA-256|Unapproved content"):
                self.assemble(destination)
            self.assertFalse(destination.exists())

    def test_windows_client_relocates_native_runtime_beside_the_engine(self):
        data = json.loads(self.manifest.read_text())
        fixtures = {
            "openvamparena-launcher.x64.exe": b"launcher",
            "openvamparena.x64.exe": b"engine",
            "openvamparena.ded.x64.exe": b"local server",
            "SDL264.dll": b"SDL library",
        }
        original_assets = {}
        for name in ("logo.bmp", "small.bmp", "text.bmp"):
            path = "launcher-assets/" + name
            fixtures[path] = name.encode()
            original_assets[path] = {"sha256": sha256(fixtures[path]).hexdigest(),
                                     "origin": "Independent synthetic data", "terms": "Fixture only"}
        fixtures["launcher-assets/NotoSans-OFL.txt"] = b"license"
        for name, content in fixtures.items():
            (self.stage / name).parent.mkdir(parents=True, exist_ok=True)
            (self.stage / name).write_bytes(content)
            data["files"][name] = dict(bytes=len(content), sha256=sha256(content).hexdigest(), provenance="Fixture")
        self.manifest.write_text(json.dumps(data))
        archive = self.root / "OVA-Windows-Client.zip"
        resolved = self.root / "resolved.json"
        original_assets["data.pk3"] = {"sha256": data["files"]["data.pk3"]["sha256"],
                                       "origin": "Independent synthetic data", "terms": "Fixture only"}
        assemble(self.stage, self.manifest, archive, (), asset_policy=AssetPolicy(original_assets, {}),
                 resolved_manifest=resolved)
        with ZipFile(archive) as package:
            self.assertEqual(package.read("OpenVampArena.exe"), fixtures["openvamparena-launcher.x64.exe"])
            self.assertNotIn("SDL264.dll", package.namelist())
            self.assertEqual(package.read("bin/SDL264.dll"), fixtures["SDL264.dll"])
            self.assertIn(b"Copyright (C) 1997-2019 Sam Lantinga", package.read("LICENSES/SDL2/SDL.txt"))
            for name in ("openvamparena.x64.exe", "openvamparena.ded.x64.exe"):
                self.assertNotIn(name, package.namelist())
                self.assertEqual(package.read("bin/" + name), fixtures[name])
        self.assertIn("bin/SDL264.dll", json.loads(resolved.read_text())["files"])

    def test_excluded_nested_asset_prevents_publish(self):
        destination=self.root/"test.zip"
        with self.assertRaisesRegex(ValueError,"Excluded asset"):
            self.assemble(destination, {sha256(b"asset fixture").hexdigest()})
        self.assertFalse(destination.exists())

    def test_linux_launcher_requires_executable_startup_and_sibling_artwork(self):
        files = {"bin/openvamparena.x64": {"executable": True}}
        with self.assertRaisesRegex(ValueError, "executable play.sh"):
            verify_client_launcher_layout(files, launcher_source=True)
        files.update({name: {"executable": True} for name in ("play.sh", "bin/openvamparena-launcher.x64")})
        with self.assertRaisesRegex(ValueError, "launcher artwork"):
            verify_client_launcher_layout(files)
        files.update({"bin/launcher-assets/" + name: {} for name in
                      ("logo.bmp", "small.bmp", "text.bmp", "NotoSans-OFL.txt")})
        verify_client_launcher_layout(files)
        files["bin/openvamparena-launcher.x64"]["executable"] = False
        with self.assertRaisesRegex(ValueError, "executable bin/openvamparena-launcher.x64"):
            verify_client_launcher_layout(files)

    def test_pinned_launcher_source_rejects_legacy_windows_and_linux_layouts(self):
        checkout = self.root / "checkout"
        checkout.mkdir()
        git = ["git", "-C", str(checkout)]
        subprocess.run([*git, "init", "--quiet"], check=True)
        commit = [*git, "-c", "user.name=Fixture", "-c", "user.email=fixture@example.com",
                  "commit", "--quiet", "-m"]
        subprocess.run([*commit, "Historical fixture", "--allow-empty"], check=True)
        old = subprocess.check_output([*git, "rev-parse", "HEAD"], text=True).strip()
        launcher = checkout / "tools/ova/launcher/build_linux.sh"
        launcher.parent.mkdir(parents=True)
        launcher.write_text("#!/bin/sh\n")
        subprocess.run([*git, "add", "."], check=True)
        subprocess.run([*commit, "Standalone launcher fixture"], check=True)
        new = subprocess.check_output([*git, "rev-parse", "HEAD"], text=True).strip()
        for legacy, error in (("openvamparena.x64.exe", "single root launcher"),
                              ("bin/openvamparena.x64", "executable play.sh")):
            files = {legacy: {"executable": True}}
            verify_release_tools(checkout, old, files)
            with self.assertRaisesRegex(ValueError, error):
                verify_release_tools(checkout, new, files)

    def test_binary_archive_rejects_maps_even_with_independent_asset_approval(self):
        data = json.loads(self.manifest.read_text())
        record = data["files"].pop("data.pk3")
        for pathname, member in (("map_addon.pk3", "scripts/map.shader"),
                                 ("data.pk3", "maps/addon.bsp")):
            with self.subTest(pathname=pathname, member=member):
                bundle_path = self.stage / pathname
                with ZipFile(bundle_path, "w") as bundle:
                    bundle.writestr(member, b"approved fixture")
                digest = sha256(bundle_path.read_bytes()).hexdigest()
                files = dict(data["files"], **{pathname: dict(record, bytes=bundle_path.stat().st_size, sha256=digest)})
                self.manifest.write_text(json.dumps(dict(data, files=files)), encoding="utf8")
                self.policy = AssetPolicy({pathname: {"sha256": digest, "origin": "Fixture", "terms": "Fixture"}}, {})
                output = self.root / "build.zip"
                with self.assertRaisesRegex(ValueError, "Additional map content"):
                    self.assemble(output)
                self.assertFalse(output.exists())

    def test_pinned_openarena_content_requires_repaired_player_materials(self):
        for material in (None, "0" * 64):
            data = json.loads(self.manifest.read_text())
            record = dict(data["files"]["data.pk3"])
            data["files"]["baseoa/pak6-patch088.pk3"] = dict(record, sha256=OA_PATCH_088_SHA256)
            if material is not None:
                data["files"]["openvamparena/zzz_ova_oa_player_materials.pk3"] = dict(record, sha256=material)
            self.manifest.write_text(json.dumps(data))
            with self.subTest(material=material), self.assertRaisesRegex(ValueError, "OpenArena player materials"):
                self.assemble(self.root/"candidate.zip")
            self.assertFalse((self.root/"candidate.zip").exists())

    def test_obsolete_taunt_package_cannot_enter_fresh_assembly(self):
        for digest in RETIRED_SERGEI_PACKS:
            data = json.loads(self.manifest.read_text())
            data["files"]["data.pk3"]["sha256"] = digest
            self.manifest.write_text(json.dumps(data))
            with self.subTest(digest=digest), self.assertRaisesRegex(ValueError, "Sergei native and HQ"):
                self.assemble(self.root/"candidate.zip")
            self.assertFalse((self.root/"candidate.zip").exists())

    def test_dedicated_package_requires_country_data_in_the_game_search_path(self):
        templates = Path(__file__).resolve().parents[2]/"tools/ova"
        manifest = json.loads(self.manifest.read_text())
        for member, template in (("openvamparena/default.cfg", "dedicated_default.cfg"),
                                 ("README-Dedicated.txt", "dedicated_readme.txt")):
            content = (templates/template).read_bytes()
            staged = self.stage/member
            staged.parent.mkdir(parents=True, exist_ok=True)
            staged.write_bytes(content)
            manifest["files"][member] = {
                "bytes": len(content), "sha256": sha256(content).hexdigest(), "provenance": template,
            }
        self.manifest.write_text(json.dumps(manifest), encoding="utf8")
        for name in ("OVA-0.9.8.6-Dedicated-Linux-x64.tar.gz", "OVA-0.9.8.6-Windows-x64-Dedicated.zip",
                     "OVA-0.9.8.6-Linux-x64-Dedicated.tar.gz"):
            destination = self.root / name
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "openvamparena/geoip/ova_ipv4.bin"):
                self.assemble(destination)
            self.assertFalse(destination.exists())

    def test_dedicated_pure_files_match_the_client(self):
        approved = json.loads(self.manifest.read_text())
        names = ("baseoa/pak0.pk3", "openvamparena/pak_ova_gamecode.pk3", "LICENSES/OpenArena/COPYING")
        for name in names:
            target = self.stage / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(b"paired fixture")
            approved["files"][name] = dict(bytes=14, sha256=sha256(b"paired fixture").hexdigest(),
                                            provenance="Paired fixture")
        self.manifest.write_text(json.dumps(approved), encoding="utf-8")
        dedicated = {}
        paired = paired_pure_files(self.stage, self.manifest, "a" * 40, dedicated)
        self.assertEqual(set(paired), set(names))
        self.assertEqual(set(dedicated), set(names))
        with self.assertRaisesRegex(ValueError, "same source commit"):
            paired_pure_files(self.stage, self.manifest, "b" * 40, {})
        dedicated[names[0]] = dict(dedicated[names[0]], sha256="0" * 64)
        with self.assertRaisesRegex(ValueError, "differs from the paired client"):
            paired_pure_files(self.stage, self.manifest, "a" * 40, dedicated)

    def test_dedicated_workers_and_dependencies_are_installed_from_the_pinned_commit(self):
        checkout = self.root / "checkout"
        git = ["git", "-C", str(checkout), "-c", "user.name=QA", "-c", "user.email=qa@example.invalid",
               "-c", "commit.gpgsign=false", "-c", "core.autocrlf=false"]
        checkout.mkdir()
        subprocess.run([*git, "init", "--quiet"], check=True)
        workers = ("mapgen/LICENSE.txt", "mapgen/RANDOM-MAPS.md", "mapgen/src/server_worker.py",
                   "mapgen/src/race.py", "mapgen/config/race.json", "replay_transfer.py")
        modules = tuple("server/modules/" + item.name for item in
                        (Path(__file__).resolve().parents[2] / "tools/ova/server/modules").glob("*.cfg"))
        self.assertEqual(len(modules), 11)
        layouts = tuple("server/layouts/" + item.name for item in
                        (Path(__file__).resolve().parents[2] / "tools/ova/server/layouts").glob("*.layout"))
        self.assertEqual(len(layouts), 16)
        for template in (*workers, *modules, *layouts, "server/LAYOUTS.md", "dedicated_default.cfg", "dedicated_readme.txt", "install_dedicated.py",
                         "server/race/votemaps.cfg", "server/vamp-classic/votemaps.cfg",
                         "run_windows_dedicated.cmd", "run_linux_dedicated.sh", "prepare_dedicated_assets.py",
                         "prepare_local_maps.py", "local_map_layout.json", "configure_linux_fleet.py", "LINUX-FLEET.md"):
            path = checkout / "tools/ova" / template
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(f"fixture for {template}\n".encode())
        subprocess.run([*git, "add", "tools"], check=True)
        subprocess.run([*git, "commit", "--quiet", "-m", "Pin Dedicated tools"], check=True)
        source = subprocess.check_output([*git, "rev-parse", "HEAD"], text=True).strip()
        stage = self.root / "dedicated"
        stage.mkdir()

        def stage_file(directory, files, name, data):
            path = directory / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
            files[name] = dict(bytes=len(data), sha256=sha256(data).hexdigest(), provenance="Fixture only")

        pure = {}
        for member, assets in (("baseoa/pak0.pk3", ("scripts/fixture.shader",)),
                               ("openvamparena/pak_ova_gamecode.pk3", ("vm/cgame.qvm", "vm/qagame.qvm", "vm/ui.qvm"))):
            archive = self.root / Path(member).name
            with ZipFile(archive, "w") as bundle:
                for asset in assets:
                    bundle.writestr(asset, f"fixture for {asset}\n")
            stage_file(self.stage, pure, member, archive.read_bytes())
        stage_file(self.stage, pure, "LICENSES/OpenArena/COPYING", b"license fixture")
        paired_manifest = self.root / "paired.json"
        paired_manifest.write_text(json.dumps(dict(schema=1, source=source, files=pure)), encoding="utf-8")
        policy = AssetPolicy({"baseoa/pak0.pk3": dict(pure["baseoa/pak0.pk3"], origin="Fixture", terms="Fixture")}, {})
        files = {}
        for member, template in (("openvamparena/default.cfg", "dedicated_default.cfg"),
                                 ("README-Dedicated.txt", "dedicated_readme.txt")):
            stage_file(stage, files, member, (checkout / "tools/ova" / template).read_bytes())
        stage_file(stage, files, "BUILD-INFO.json", json.dumps(dict(sourceCommit=source)).encode())
        for member in ("COPYING.txt", "openvamparena/geoip/ova_ipv4.bin", "openvamparena/geoip/ATTRIBUTION.txt",
                       "openvamparena/geoip/SOURCE.json", "openvamparena.ded.x64", "openvamparena.ded.x64.exe"):
            stage_file(stage, files, member, b"fixture")
        self.manifest.write_text(json.dumps(dict(schema=1, source=source, files=files)), encoding="utf-8")

        (checkout / "tools/ova/replay_transfer.py").write_bytes(b"later uncommitted changes")
        for extension in (".zip", ".tar.gz"):
            archive = self.root / ("OVA-Dedicated" + extension)
            resolved = self.root / ("resolved" + extension + ".json")
            receipt = assemble(stage, self.manifest, archive, (), asset_policy=policy, source_checkout=checkout,
                               resolved_manifest=resolved, paired_client=(self.stage, paired_manifest))
            members = {f"tools/ova/{template}" for template in workers}
            self.assertTrue(members.issubset(receipt["files"]))
            self.assertIn("LAYOUTS.md", receipt["files"])
            for layout in layouts:
                self.assertIn("openvamparena/layouts/" + Path(layout).name, receipt["files"])
            for module in modules:
                self.assertIn("openvamparena/modules/" + Path(module).name, receipt["files"])
            for category in ("race", "vamp-classic"):
                member = f"openvamparena/{category}/votemaps.cfg"
                expected = f"fixture for server/{category}/votemaps.cfg\n".encode()
                self.assertEqual(receipt["files"][member]["sha256"], sha256(expected).hexdigest())
            self.assertEqual(receipt["files"]["tools/ova/replay_transfer.py"]["sha256"],
                             sha256(b"fixture for replay_transfer.py\n").hexdigest())
            manifest = json.loads(resolved.read_text(encoding="utf-8"))["files"]
            verify_release_tools(checkout, source, manifest)
            del manifest["tools/ova/replay_transfer.py"]
            with self.assertRaisesRegex(ValueError, "Incomplete Dedicated workers"):
                verify_release_tools(checkout, source, manifest)

    def test_existing_output_is_preserved(self):
        destination=self.root/"test.zip"
        destination.write_bytes(b"original")
        with self.assertRaises(FileExistsError):
            self.assemble(destination)
        self.assertEqual(destination.read_bytes(),b"original")


    def test_a_fresh_manifest_cannot_authorize_converted_assets(self):
        with ZipFile(self.asset, "w") as bundle:
            bundle.writestr("models/renamed.md3", b"changed asset absent from the stock denylist")
        data = json.loads(self.manifest.read_text())
        data["files"]["data.pk3"].update(bytes=self.asset.stat().st_size,
                                        sha256=sha256(self.asset.read_bytes()).hexdigest())
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "Missing independent asset approval"):
            self.assemble(self.root/"converted.zip")
        self.assertFalse((self.root/"converted.zip").exists())

    def test_media_magic_prevents_a_loose_asset_disguised_as_text(self):
        data = json.loads(self.manifest.read_text())
        hidden = b"IDP3test"
        (self.stage/"readme.txt").write_bytes(hidden)
        data["files"]["readme.txt"] = {"bytes": len(hidden), "sha256": sha256(hidden).hexdigest(),
                                       "provenance": "Written by staging"}
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "Missing independent asset approval"):
            self.assemble(self.root/"disguised.zip")


if __name__ == "__main__":
    unittest.main()
