from hashlib import sha256
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

TOOLS = Path(__file__).resolve().parents[2] / "tools" / "ova"
sys.path.insert(0, str(TOOLS))
from assemble_release_set import (
    GAMECODE_MODULES, GAMECODE_PACKAGE, OPENAL_COPYING_SHA256, OPENAL_LICENSES, OPENAL_LICENSE_DIGESTS,
    OPENAL_PATCH, OPENAL_SOURCE, OPENAL_SOURCE_SHA256, PACKAGE_ROLES, ROLES, WINDOWS_CRT,
    check_audio, check_paired_clients, check_windows_python, fresh_install, WINDOWS_PYTHON,
)


class ReleaseSetTests(unittest.TestCase):
    def test_offline_archive_roles_match_updater_layout(self):
        self.assertEqual(len(ROLES), len(PACKAGE_ROLES) + 1)
        for role, suffix in zip(PACKAGE_ROLES, ROLES):
            platform, kind = role.split("-")
            label = "Update" if kind == "Client" else "Dedicated"
            ext = "zip" if platform == "Windows" else "tar.gz"
            self.assertEqual(suffix, f"{platform}-x64-{label}.{ext}")
        self.assertEqual(ROLES[-1], "Source.tar.gz")

    def test_windows_portable_python_requires_versioned_interpreter_dll(self):
        files = {WINDOWS_PYTHON + name: {} for name in ("python.exe", "python3.dll", "LICENSE.txt")}
        with self.assertRaisesRegex(ValueError, "versioned CPython DLL"):
            check_windows_python(Path("."), files)

    def test_windows_audio_checks_license_patch_and_app_local_dependencies(self):
        library, patch = "OpenAL64.dll", "b" * 64
        files = {name: {"sha256": checksum} for name, checksum in {
            library: "a" * 64, OPENAL_SOURCE: OPENAL_SOURCE_SHA256, OPENAL_PATCH: patch,
            OPENAL_LICENSES + "COPYING": OPENAL_COPYING_SHA256, **OPENAL_LICENSE_DIGESTS,
        }.items()}
        files.update({name.lower(): {} for name in WINDOWS_CRT})
        files["LICENSES/Microsoft-VC143/Redist.txt"] = {}
        build = {"audioRuntime": {"version": "1.25.2", "librarySha256": "a" * 64,
                                 "upstreamSourceSha256": OPENAL_SOURCE_SHA256, "patchSha256": patch}}
        self.assertEqual(check_audio(files, build, "", True, patch, "Windows-Client")["library"], library)
        files.pop("msvcp140_atomic_wait.dll")
        with self.assertRaisesRegex(ValueError, "msvcp140_atomic_wait.dll"):
            check_audio(files, build, "", True, patch, "Windows-Client")

    def test_paired_gate_checks_the_bytes_in_both_clients(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            stages, files, builds = {}, {}, {}
            expected = {name: sha256(name.encode()).hexdigest() for name in GAMECODE_MODULES}
            for role in PACKAGE_ROLES:
                stage = root / role
                stages[role] = stage, None
                builds[role] = {"qvmSha256": expected.copy(), "gamecodeSha256": "a" * 64}
                files[role] = {GAMECODE_PACKAGE: {"sha256": "a" * 64}}
                if role.endswith("Client"):
                    package = stage / GAMECODE_PACKAGE
                    package.parent.mkdir(parents=True)
                    with ZipFile(package, "w") as archive:
                        for name in GAMECODE_MODULES:
                            archive.writestr(name, name.encode())
            self.assertEqual(check_paired_clients(stages, builds, files), expected)
            linux = stages["Linux-Client"][0] / GAMECODE_PACKAGE
            with ZipFile(linux, "w") as archive:
                for name in GAMECODE_MODULES:
                    archive.writestr(name, b"changed" if name == "vm/ui.qvm" else name.encode())
            builds["Linux-Client"]["qvmSha256"]["vm/ui.qvm"] = sha256(b"changed").hexdigest()
            with self.assertRaisesRegex(ValueError, "byte-identical"):
                check_paired_clients(stages, builds, files)

    def test_fresh_install_runs_the_shipped_cli_and_checks_repeat_refusal(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            source = "a" * 40
            contents = {
                "runtime/BUILD-INFO.json": json.dumps({"sourceCommit": source}).encode(),
                "install-server.py": (TOOLS / "install_dedicated.py").read_bytes(),
                "bin/openvamparena.ded.x64.exe": b"native binary fixture",
                "run-server.cmd": b"server wrapper fixture",
                "openvamparena/default.cfg": b"server configuration fixture",
            }
            manifest = {"schema": 1, "platform": "windows", "source": source,
                        "files": {name: {"bytes": len(content), "sha256": sha256(content).hexdigest()}
                                  for name, content in contents.items()}}
            path = root / "Windows-Dedicated.zip"
            with ZipFile(path, "w") as archive:
                for name, content in contents.items():
                    archive.writestr(name, content)
                archive.writestr("runtime/INSTALL-MANIFEST.json", json.dumps(manifest))
            result = fresh_install(path, source, root)
            self.assertEqual(result["files"], len(contents))
            self.assertTrue(result["repeatRefused"])


if __name__ == "__main__":
    unittest.main()
