# SPDX-License-Identifier: GPL-2.0-or-later
"""Negative input/output guards; real export reproducibility is a separate QA run."""
from pathlib import Path
import json
import shutil
import subprocess
import sys
import tempfile
import unittest


class PackageGuards(unittest.TestCase):
    def setUp(self):
        self.temp_root=Path(tempfile.gettempdir()).resolve()
        self.root=Path(tempfile.mkdtemp(prefix='ova-smarine-package-')).resolve()
        self.assertTrue(self.root.is_relative_to(self.temp_root))
        self.authored=self.root/'authored';self.authored.mkdir()
        self.output=self.root/'output.pk3'
        self.script=Path(__file__).resolve().parents[2]/'tools/ova/package_smarine_stepdance.py'

    def tearDown(self):
        self.assertTrue(self.root.resolve().is_relative_to(self.temp_root))
        self.assertTrue(self.root.name.startswith('ova-smarine-package-'))
        shutil.rmtree(self.root)

    def invoke(self):
        return subprocess.run([sys.executable,'-I','-B',str(self.script),str(self.authored),str(self.output)],capture_output=True,text=True)

    def test_tampered_model_is_rejected_before_output_publication(self):
        (self.authored/'AUTHORING.json').write_text(json.dumps({'provider':'OpenArena','authored_inputs_sha256':{'upper_offensive.md3':'0'*64}}))
        source=self.authored/'upper_offensive.md3';source.write_bytes(b'Untrusted altered input')
        result=self.invoke();self.assertNotEqual(result.returncode,0)
        self.assertIn('integrity failed',result.stderr)
        self.assertFalse(self.output.exists());self.assertEqual(source.read_bytes(),b'Untrusted altered input')

    def test_existing_output_is_preserved_even_with_missing_inputs(self):
        self.output.write_bytes(b'Existing protected package')
        result=self.invoke();self.assertNotEqual(result.returncode,0)
        self.assertIn('fresh output',result.stderr)
        self.assertEqual(self.output.read_bytes(),b'Existing protected package')

    def test_ql_provider_cannot_be_packaged_as_free_oa(self):
        (self.authored/'AUTHORING.json').write_text(json.dumps({'provider':'QuakeLive'}))
        result=self.invoke();self.assertNotEqual(result.returncode,0)
        self.assertIn('original free OA',result.stderr);self.assertFalse(self.output.exists())

if __name__=='__main__':unittest.main()
