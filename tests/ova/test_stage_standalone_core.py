from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/ova'))
from release_asset_policy import AssetPolicy
from stage_standalone_core import OMITTED, SOURCE_SHA256, digest, stage_core


class StageStandaloneCoreTest(unittest.TestCase):
    def test_exact_input_and_only_reviewed_members_omitted(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            original = root / 'original.pk3'
            staged = root / 'staged.pk3'
            with ZipFile(original, 'w') as source:
                source.comment = b'original archive notice'
                for entry in sorted(OMITTED):
                    source.writestr(entry, b'to omit')
                source.writestr('scripts/arena.shader', b'unchanged')
            original_sha = digest(original)
            with self.assertRaisesRegex(ValueError, 'Unreviewed'):
                stage_core(original, staged)
            self.assertFalse(staged.exists())

            with patch('stage_standalone_core.SOURCE_SHA256', original_sha):
                result = stage_core(original, staged)
                with self.assertRaises(FileExistsError):
                    stage_core(original, staged)
            self.assertEqual(original_sha, digest(original))
            self.assertEqual(result['sha256'], digest(staged))
            self.assertEqual(set(result['omitted']), OMITTED)
            with ZipFile(staged) as candidate:
                self.assertEqual(candidate.namelist(), ['scripts/arena.shader'])
                self.assertEqual(candidate.read('scripts/arena.shader'), b'unchanged')
                self.assertEqual(candidate.comment, b'original archive notice')


    def test_release_asset_gate_rejects_unreduced_core(self):
        policy = AssetPolicy.from_file()
        core = 'openvamparena/openvamparena.pk3'
        reduced = '32ca45947deee9929847208159d84f216d8be687ad2417b6c284dde2cac1b99a'
        self.assertIsNotNone(policy.file(core, reduced))
        with self.assertRaisesRegex(ValueError, 'Missing independent asset approval'):
            policy.file(core, SOURCE_SHA256)

if __name__ == '__main__':
    unittest.main()
