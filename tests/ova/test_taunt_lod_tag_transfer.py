# SPDX-License-Identifier: GPL-2.0-or-later
"""Regression tests for scaled and sheared native MD3 attachment axes."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "ova"))
from rigid_motion import compose
from taunt_lod_transfer import tag_rest_offset


class NativeTagTransfer(unittest.TestCase):
    source = (((2, 0.5, 0), (0, 3, 0), (0, 0, -0.2)), (1, 2, 3))
    native = (((0, 0.2, 0), (4, 1, 0), (0.1, 0, 0.5)), (-1, 12, 0.5))

    def test_identical_rest_attachment_is_copied(self):
        self.assertIsNone(tag_rest_offset(self.source, self.source))

    def test_animated_native_tag_follows_the_same_affine_motion(self):
        motion = (((0, -1, 0), (1, 0, 0), (0, 0, 1)), (3, 6, -7))
        offset = tag_rest_offset(self.source, self.native)
        actual_axes, actual_origin = compose(compose(motion, self.source), offset)
        expected_axes, expected_origin = compose(motion, self.native)
        for actual, expected in zip((*actual_axes, actual_origin), (*expected_axes, expected_origin)):
            for a, b in zip(actual, expected):
                self.assertAlmostEqual(a, b)

    def test_unrecoverable_attachment_is_rejected(self):
        source = (((1, 0, 0), (1, 0, 0), (0, 0, 1)), (0, 0, 0))
        with self.assertRaisesRegex(ValueError, "Singular"):
            tag_rest_offset(source, self.native)


if __name__ == "__main__":
    unittest.main()
