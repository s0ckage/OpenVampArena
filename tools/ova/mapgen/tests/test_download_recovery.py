"""Check the supported offline compiler setup and installed-only Race startup."""
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'src'))
import main
import start_server


class CompilerDownloadRecovery(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.base = Path(tmp.name)
        self.root = self.base / 'runtime/mapgen'
        (self.root / 'config').mkdir(parents=True)
        self.tools = self.root / 'tools'
        self.tools.mkdir()
        self.archive = self.tools / 'netradiant-fixture.zip'
        with zipfile.ZipFile(self.archive, 'w') as archive:
            archive.writestr('bin/q3map2.exe', b'fixture')
        manifest = dict(archive_size_bytes=self.archive.stat().st_size,
                        archive_sha256=main.sha(self.archive), release='fixture',
                        release_url='https://example.invalid', download_url='file.zip',
                        executable='q3map2.exe', executable_sha256=hashlib.sha256(b'fixture').hexdigest())
        (self.root / 'config/q3map2.json').write_text(json.dumps(manifest))
        for module in (main, start_server):
            override = patch.object(module, 'ROOT', self.root)
            override.start()
            self.addCleanup(override.stop)

    @unittest.skipUnless(os.name == 'nt', 'Windows compiler archive')
    def test_pinned_compiler_setup_and_reuse(self):
        path, source = main.find_compiler()
        self.assertEqual(source['source'], 'verified_archive')
        self.assertEqual(path.read_bytes(), b'fixture')
        self.archive.unlink()
        self.assertEqual(main.find_compiler()[0], path)

    @unittest.skipUnless(os.name == 'nt', 'Windows compiler archive')
    def test_bad_archive_fails_closed(self):
        self.archive.write_bytes(b'x' * self.archive.stat().st_size)
        with self.assertRaisesRegex(RuntimeError, 'Pruefsumme'):
            main.find_compiler()
        self.assertFalse((self.tools / 'netradiant-fixture').exists())

    def test_compiler_flags_preserve_quake3_root_and_pinned_arguments(self):
        base = self.base / 'test build' / 'baseq3'
        first = ['-game', 'quake3', '-fs_basepath', str(base.parent)]
        last = ['-fs_homepath', str(base.parent), '-threads', '2']
        explicit = self.base / 'q3map2'
        explicit.write_bytes(b'local installation')
        for info in (main.find_compiler(explicit)[1], {'source': 'system_q3map2'}):
            self.assertEqual(main.compiler_args(base, 2, info), first + last)
        explicit.write_bytes(b'fixture')
        for info in (main.find_compiler(explicit)[1], {'source': 'verified_existing'}, {'source': 'verified_archive'}):
            self.assertEqual(main.compiler_args(base, 2, info), first + ['-fs_basegame', 'baseq3'] + last)

    def test_installed_course_does_not_need_compiler(self):
        binary = self.base / 'bin' / ('openvamparena.ded.x64.exe' if os.name == 'nt' else 'openvamparena.ded.x64')
        binary.parent.mkdir()
        binary.touch()
        profile = self.base / 'profile'
        args = ['start_server.py', 'race', '--profile', str(profile)]
        with patch.object(start_server, 'find_compiler', side_effect=main.CompilerUnavailable), \
                patch.object(start_server.subprocess, 'Popen') as launch:
            with patch.object(sys, 'argv', args), self.assertRaises(main.CompilerUnavailable):
                start_server.main()
            launch.assert_not_called()
            launch.return_value.wait.return_value = 0
            with patch.object(sys, 'argv', args + ['--map', 'fixture']):
                self.assertEqual(start_server.main(), 0)
            launch.assert_called_once()
            command = launch.call_args.args[0]
            self.assertEqual(command[-2:], ['+map', 'fixture'])
            self.assertEqual(command[command.index('sv_ovaMapGenerate')+1], '0')
            self.assertFalse((profile / 'openvamparena/mapgen/server.lock').exists())
        with patch.object(sys, 'argv', args + ['--map', 'fixture', '--compiler', str(self.base / 'missing')]), \
                self.assertRaises(ValueError):
            start_server.main()

    def test_zip_path_safety_in_recovery(self):
        with tempfile.TemporaryDirectory() as d:
            d=Path(d);zip_path=d/'unsafe.zip'
            with zipfile.ZipFile(zip_path,'w') as z:z.writestr('OVA_R-good/../../escape.map','x')
            with self.assertRaises(ValueError):main._load_recovery_folder(zip_path)

