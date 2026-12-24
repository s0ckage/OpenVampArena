from hashlib import sha256
import json
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest


sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/ova"))
from install_dedicated import MANIFEST, install, publish_installation


class DedicatedInstall(unittest.TestCase):
    @unittest.skipUnless(shutil.which("sh"), "POSIX shell required")
    def test_linux_wrapper_preserves_paths_through_engine_argument_joining(self):
        with TemporaryDirectory() as temporary:
            package = Path(temporary).resolve() / "Fresh install + Demo"
            package.mkdir()
            launcher = package / "run-server.sh"
            shutil.copyfile(Path(__file__).resolve().parents[2] / "tools/ova/run_linux_dedicated.sh", launcher)
            engine = package / "bin/openvamparena.ded.x64"
            engine.parent.mkdir()
            engine.write_text("#!/bin/sh\nprintf '%s\\n' \"$@\"\n", encoding="utf-8", newline="\n")
            engine.chmod(0o755)
            args = [shutil.which("sh"), str(launcher), "+set", "fs_homepath", "Local profile + history",
                    "+set", "fs_homestatepath", '"Already engine quoted"', "+map", "ova_race_circuit"]
            result = subprocess.check_output(args, cwd=temporary, text=True).splitlines()
            self.assertEqual(result[:2], ["+set", "fs_basepath"])
            self.assertTrue(result[2].endswith('/Fresh install + Demo"'), result)
            self.assertEqual(result[3:], ["+set", "fs_basegame", "baseoa", "+set", "fs_game", "openvamparena",
                                          "+set", "dedicated", "1", "+set", "sv_pure", "1",
                                          "+set", "fs_homepath", '"Local profile + history"',
                                          "+set", "fs_homestatepath", '"Already engine quoted"',
                                          "+map", "ova_race_circuit"])
            version = subprocess.check_output(args[:2] + ["--version"], cwd=temporary, text=True)
            self.assertEqual(version.strip(), "--version")

    @unittest.skipUnless(sys.platform in {"linux", "win32"}, "supported installer hosts")
    def test_atomic_publish_preserves_a_concurrently_created_empty_directory(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            staging, target = root / "staging", root / "target"
            staging.mkdir()
            (staging / "engine").write_bytes(b"staged")
            target.mkdir()
            with self.assertRaises(FileExistsError):
                publish_installation(staging, target)
            self.assertEqual(list(target.iterdir()), [])
            self.assertEqual((staging / "engine").read_bytes(), b"staged")

    def test_install_checks_hashes_and_preserves_existing_paths(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            profile = root / "profile"
            profile.mkdir()
            record = profile / "rankings"
            record.write_bytes(b"existing league data")
            for platform, executable, launcher in (
                ("linux", "bin/openvamparena.ded.x64", "run-server.sh"),
                ("windows", "bin/openvamparena.ded.x64.exe", "run-server.cmd"),
            ):
                source = root / platform
                revision = "1" * 40
                files = {"runtime/BUILD-INFO.json": json.dumps(dict(sourceCommit=revision)).encode(), executable: b"executable",
                         launcher: b"launcher", "openvamparena/default.cfg": b"configuration"}
                for name, content in files.items():
                    (source / name).parent.mkdir(parents=True, exist_ok=True)
                    (source / name).write_bytes(content)
                manifest = {name: dict(bytes=len(content), sha256=sha256(content).hexdigest(), executable=name in (launcher, executable))
                            for name, content in files.items()}
                (source / MANIFEST).write_text(json.dumps(dict(schema=1, source=revision, platform=platform, files=manifest)))
                destination = root / (platform + "-runtime")
                self.assertEqual(install(source, destination), revision)
                self.assertEqual((destination / executable).read_bytes(), files[executable])
                with self.assertRaises(FileExistsError):
                    install(source, profile)
                (source / executable).write_bytes(b"damaged")
                failed = root / (platform + "-rejected")
                with self.assertRaisesRegex(ValueError, "verification failed"):
                    install(source, failed)
                self.assertFalse(failed.exists())
            self.assertEqual(record.read_bytes(), b"existing league data")


if __name__ == "__main__":
    unittest.main()
