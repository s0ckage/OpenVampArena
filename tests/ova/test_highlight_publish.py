# SPDX-License-Identifier: GPL-2.0-or-later
"""Highlight publication must not damage an earlier or competing job."""
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/ova/launcher'))
import highlight_export as exporter


class Publication(unittest.TestCase):
    def test_failed_copy_allows_retry(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'input.mp4'
            final = Path(directory) / 'out.mp4'
            source.write_bytes(b'clip')
            with patch.object(exporter.shutil, 'copyfileobj', side_effect=OSError('disk full')):
                with self.assertRaises(OSError):
                    exporter.publish_movie(source, final)
            self.assertEqual(list(source.parent.iterdir()), [source])
            exporter.publish_movie(source, final)
            self.assertEqual(final.read_bytes(), b'clip')

    def test_existing_and_concurrent_export_are_preserved(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'input.mp4'
            final = Path(directory) / 'out.mp4'
            source.write_bytes(b'clip')

            def race(src, dst, size):
                dst.write(src.read())
                final.write_bytes(b'other')

            with patch.object(exporter.shutil, 'copyfileobj', side_effect=race):
                with self.assertRaises(FileExistsError):
                    exporter.publish_movie(source, final)
            with self.assertRaises(FileExistsError):
                exporter.publish_movie(source, final)
            self.assertEqual(final.read_bytes(), b'other')
            self.assertFalse(list(source.parent.glob('*.partial')))


if __name__ == '__main__':
    unittest.main()
