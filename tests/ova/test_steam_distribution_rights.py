import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/ova'))
from prepare_steam_depots import verify_distribution_rights, verify_public_build


class SteamDistributionRightsTest(unittest.TestCase):
    def test_public_depot_requires_separate_asset_profile_and_runtime(self):
        for metadata in ({}, {'localQuakeLiveImport': True}, {'localQuakeLiveImport': 0}):
            with self.assertRaisesRegex(ValueError, 'without the local Quake Live provider'):
                verify_public_build('windows', metadata, {})

        metadata = {'localQuakeLiveImport': False}
        for name in ('Tools/VCRUNTIME140_1.DLL', 'steam_api64.dll', 'bin/libsteam_api.so'):
            with self.subTest(name=name):
                with self.assertRaisesRegex(ValueError, 'separately licensed runtime'):
                    verify_public_build('windows', metadata, {name: {}})
        verify_public_build('windows', metadata, {'OpenAL64.dll': {}})

    def test_rights_match_every_file_and_its_exact_bytes(self):
        source = 'a' * 40
        digest = 'b' * 64
        groups = {'shared': ['openvamparena/data.pk3'], 'windows': [], 'linux': []}
        files = {'windows': {'openvamparena/data.pk3': {'sha256': digest}}, 'linux': {}}
        row = {'status': 'approved', 'sha256': digest, 'license': 'CC0-1.0', 'evidence': 'review fixture'}
        with TemporaryDirectory() as folder:
            manifest = Path(folder) / 'rights.json'
            review = {'schema': 1, 'source': source, 'depots': {
                'shared': {'openvamparena/data.pk3': row}, 'windows': {}, 'linux': {}}}
            manifest.write_text(json.dumps(review))
            verify_distribution_rights(manifest, source, groups, files)
            for changes in ({'status': 'open'}, {'sha256': 'c' * 64}, {'evidence': ''}):
                with self.subTest(changes=changes):
                    review['depots']['shared']['openvamparena/data.pk3'] = {**row, **changes}
                    manifest.write_text(json.dumps(review))
                    with self.assertRaisesRegex(ValueError, 'rights unverified'):
                        verify_distribution_rights(manifest, source, groups, files)
            review['depots']['shared'].clear()
            manifest.write_text(json.dumps(review))
            with self.assertRaisesRegex(ValueError, 'cover every file'):
                verify_distribution_rights(manifest, source, groups, files)
