from hashlib import sha1, sha256
import io
import json
from pathlib import Path
import sys
import tarfile
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/ova'))
from pack_corresponding_source import complete_art_package, openarena_art_sources, source_prefix, VERSION_HEADER
from release_asset_policy import AssetPolicy
from verify_source_archive import verify_git_tar


class OpenArenaArtSourceTests(unittest.TestCase):
    def test_bundles_only_the_exact_original_source(self):
        original = b'editable source fixture'
        name = 'openarena_fixture.orig.tar.bz2'
        catalog = {name: {'sha256': sha256(original).hexdigest(), 'bytes': len(original)}}
        commit = 'a' * 40
        prefix = 'OpenVampArena-0.9.8.7/'
        with TemporaryDirectory() as directory:
            root = Path(directory)
            path = root / name
            path.write_bytes(original)
            manifest = json.dumps(catalog).encode()
            with patch('pack_corresponding_source.subprocess.check_output', return_value=manifest) as git:
                data = io.BytesIO()
                with tarfile.open(fileobj=data, mode='w') as archive:
                    openarena_art_sources(root, commit, root, archive, prefix)
                git.assert_called_once()
                with tarfile.open(fileobj=io.BytesIO(data.getvalue())) as archive:
                    staged = archive.extractfile(f'{prefix}third-party/openarena-assets/{name}')
                    self.assertEqual(staged.read(), original)

                path.write_bytes(b'0' * len(original))
                with tarfile.open(fileobj=io.BytesIO(), mode='w') as archive:
                    with self.assertRaisesRegex(ValueError, name):
                        openarena_art_sources(root, commit, root, archive, prefix)
                    self.assertEqual(archive.getmembers(), [])

    def test_prefix_follows_the_packaged_commit_version(self):
        root = Path('.')
        commit = 'a' * 40
        for version in ('0.9.8.6', '0.9.8.7'):
            with self.subTest(version=version):
                version_header = f'#define PRODUCT_VERSION "v{version}"\n'.encode()
                with patch('pack_corresponding_source.subprocess.check_output', return_value=version_header) as git:
                    self.assertEqual(source_prefix(root, commit), f'OpenVampArena-{version}/')
                    git.assert_called_once_with(['git', '-C', str(root), 'show', f'{commit}:{VERSION_HEADER}'])

    def test_completion_appends_originals_to_the_existing_archives_root(self):
        payload = b'art archive fixture'
        name = 'openarena_fixture.orig.tar.bz2'
        catalog = {name: {'sha256': sha256(payload).hexdigest(), 'bytes': len(payload)}}
        with TemporaryDirectory() as directory:
            root = Path(directory)
            (root / name).write_bytes(payload)
            for version in ('0.9.8.6', '0.9.8.7'):
                with self.subTest(version=version):
                    base, final = root / f'{version}.tar', root / f'{version}.tar.gz'
                    prefix = f'OpenVampArena-{version}/'
                    header = tarfile.TarInfo(prefix + VERSION_HEADER)
                    with tarfile.open(base, 'w') as archive:
                        archive.addfile(header, io.BytesIO(b''))
                    complete_art_package(base, catalog, root, final)
                    with tarfile.open(final, 'r:gz') as archive:
                        staged = archive.extractfile(f'{prefix}third-party/openarena-assets/{name}')
                        self.assertEqual(staged.read(), payload)
                        self.assertEqual(len(archive.getmembers()), 2)

    def test_git_tar_rejects_changed_and_excluded_source_bytes(self):
        data = b"exact Git source fixture"
        handle = sha1(f"blob {len(data)}\0".encode() + data, usedforsecurity=False).hexdigest()
        prefix = "OpenVampArena-0.9.8.7/"
        commit = "a" * 40
        with TemporaryDirectory() as directory:
            root = Path(directory)
            path = root / "source.tar"
            member = tarfile.TarInfo(prefix + "COPYING.txt")
            member.size = len(data)
            with tarfile.open(path, "w") as archive:
                archive.addfile(member, io.BytesIO(data))
            with patch("verify_source_archive.source_tree", side_effect=lambda *_: {"COPYING.txt": handle}):
                receipt = verify_git_tar(path, root, commit, prefix, frozenset(), AssetPolicy({}, {}))
                self.assertEqual(receipt, {"commit": commit, "members": 1, "assets": {}})
                excluded = {sha256(data).hexdigest()}
                with self.assertRaisesRegex(ValueError, "differs from the allowed Git blob"):
                    verify_git_tar(path, root, commit, prefix, excluded, AssetPolicy({}, {}))
                with tarfile.open(path, "w") as archive:
                    archive.addfile(member, io.BytesIO(b" " * len(data)))
                with self.assertRaisesRegex(ValueError, "differs from the allowed Git blob"):
                    verify_git_tar(path, root, commit, prefix, frozenset(), AssetPolicy({}, {}))


if __name__ == '__main__':
    unittest.main()
