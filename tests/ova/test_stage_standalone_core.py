import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/ova'))
from hashlib import sha256
from gore_resources import ART, DEPOSIT, NEUTRAL, RECORD, reviewed_media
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
                for entry in sorted(NEUTRAL):
                    source.writestr(entry, b'to replace')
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
                self.assertEqual(set(candidate.namelist()), NEUTRAL | DEPOSIT | {RECORD, 'scripts/arena.shader'})
                self.assertEqual(len(candidate.namelist()), len(set(candidate.namelist())))
                catalog = ART.parents[1] / 'tools/ova/release_asset_origins.json'
                origins = json.loads(catalog.read_bytes())['gamecode_assets']
                for name in NEUTRAL | DEPOSIT:
                    self.assertEqual(sha256(candidate.read(name)).hexdigest(), origins[name]['sha256'])
                self.assertEqual(candidate.read('scripts/arena.shader'), b'unchanged')
                self.assertEqual(candidate.comment, b'original archive notice')


    def test_only_text_line_endings_can_change_before_hash_verification(self):
        with tempfile.TemporaryDirectory() as tmp, patch('gore_resources.ART', Path(tmp)):
            for name in ('skin.shader', 'skin.tga'):
                with self.subTest(name=name):
                    origins = {'gamecode_assets': {name: {'sha256': sha256(b'ab\n').hexdigest()}}}
                    path = Path(tmp) / name
                    path.write_bytes(b'ab\r\n')
                    if name.endswith('.shader'):
                        self.assertEqual(reviewed_media(name, origins)[0], b'ab\n')
                    else:
                        with self.assertRaisesRegex(ValueError, 'Unexpected asset'):
                            reviewed_media(name, origins)
                    path.write_bytes(b'ac\n')
                    with self.assertRaisesRegex(ValueError, 'Unexpected asset'):
                        reviewed_media(name, origins)

    def test_release_asset_gate_rejects_unreduced_core(self):
        policy = AssetPolicy.from_file()
        core = 'openvamparena/openvamparena.pk3'
        reduced = '6b819d02e752b0e11ef2f01012f3f7fe57f411a61eab76e6a467f11403c36459'
        self.assertIsNotNone(policy.file(core, reduced))
        with self.assertRaisesRegex(ValueError, 'Missing independent asset approval'):
            policy.file(core, SOURCE_SHA256)

if __name__ == '__main__':
    unittest.main()
