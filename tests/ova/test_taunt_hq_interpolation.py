# SPDX-License-Identifier: GPL-2.0-or-later
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/ova'))
from md3_clips import extract_clip, replace_geometry
from prepare_hq_models import HEADER, load_model
from prepare_local_hq import normal_curve, retains_winding
from repair_taunt_edges import _project_face
from test_audit_md3_motion import fixture


class TauntHQWindingTests(unittest.TestCase):
    def test_rejects_winding_flip_between_keys_and_midpoint(self):
        neutral = ((0, 0, 0), (1, 0, 0), (0, 1, 0))
        changed = ((0, 0, 0), (-3, 0, 0), (0, -5, 0))
        face = (0, 1, 2)
        parent = normal_curve(neutral, neutral, face)
        child = normal_curve(neutral, changed, face)
        self.assertGreater(child[0][2], 0.)
        self.assertGreater(child[2][2], 0.)
        self.assertGreater((child[0][2] + 2*child[1][2] + child[2][2]) / 4., 0.)
        self.assertFalse(retains_winding(parent, child))

    def test_accepts_an_interior_subface_under_shared_lerp(self):
        first = ((0, 0, 0), (1, 0, 0), (0, 1, 0), (.5, 0, 0))
        next_pose = ((0, 0, 0), (0, 1, 0), (-1, 0, 0), (0, .5, 0))
        self.assertTrue(retains_winding(normal_curve(first, next_pose, (0, 1, 2)),
                                       normal_curve(first, next_pose, (0, 3, 2))))

    def test_corrects_flipped_seam_without_moving_pinned_vertices(self):
        points = [[0., 0., 0.], [1., 0., 0.], [0., -1., 0.]]
        correction = _project_face(points, (0, 1, 2), (2,), .6, (0., 0., 1.))
        self.assertAlmostEqual(correction, 1.6)
        self.assertEqual(points[:2], [[0., 0., 0.], [1., 0., 0.]])
        self.assertAlmostEqual(points[2][1], .6)

    def test_preserves_an_open_seam_during_small_rotations(self):
        points = [[0., 0., 0.], [1., 0., 0.], [0., .75, .25]]
        original = [point.copy() for point in points]
        self.assertEqual(_project_face(points, (0, 1, 2), (0, 1, 2), .6, (0., 0., 1.)), 0.)
        self.assertEqual(points, original)

    def test_only_replaces_the_selected_frames(self):
        neutral = ((0, 0, 0), (2, 0, 0), (0, 2, 0))
        new_pose = ((0, 0, 0), (1, 0, 1), (0, 2, 0))
        old = fixture((neutral, neutral, neutral))
        patch = fixture((new_pose,))
        raw = HEADER.pack(*old.header) + old.frames + old.tags + old.surfaces[0][1]
        result = load_model(replace_geometry(raw, 1, patch))
        self.assertEqual(extract_clip(result, 1, 1), patch)
        for frame in (0, 2):
            self.assertEqual(extract_clip(result, frame, 1), extract_clip(old, frame, 1))
        self.assertEqual(result.tags, old.tags)
        with self.assertRaisesRegex(ValueError, 'topology'):
            replace_geometry(raw, 1, fixture((new_pose,), face=(0, 2, 1)))


if __name__ == '__main__':
    unittest.main()
