# SPDX-License-Identifier: GPL-2.0-or-later
"""Blender --background --factory-startup --python-exit-code 2 --python this_file.

Synthetic MD3 tag contract against the existing renderer's R_LerpTag behavior:
normalize each stored basis vector; preserve origin and remaining skew.
No game assets, local installation, cache, source rig or network required.
"""
from pathlib import Path
from types import SimpleNamespace
import sys, unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools/ova'))
from md3_blender_rig import tag_matrix
from author_oa_taunt_model import TAG


def model(axes,name=b'tag_torso'):
    return SimpleNamespace(header=(None,None,None,None,1,1),
                           tags=TAG.pack(name,1.,2.,3.,*axes))


class PreviewTagContract(unittest.TestCase):
    def test_exporter_scale_does_not_resize_attached_mesh(self):
        matrix=tag_matrix(model((0,2,0,-3,0,0,0,0,4)),0,'tag_torso')
        self.assertEqual(tuple(tuple(row) for row in matrix),
                         ((0.,-1.,0.,1.),(1.,0.,0.,2.),(0.,0.,1.,3.),(0.,0.,0.,1.)))

    def test_unit_basis_and_translation_are_preserved(self):
        matrix=tag_matrix(model((1,0,0,0,1,0,0,0,1)),0,'tag_torso')
        self.assertEqual(tuple(matrix.translation),(1.,2.,3.))
        self.assertEqual(tuple(tuple(row) for row in matrix.to_3x3()),
                         ((1.,0.,0.),(0.,1.,0.),(0.,0.,1.)))

    def test_skew_is_not_orthogonalized_beyond_renderer_contract(self):
        matrix=tag_matrix(model((2,0,0,2,2,0,0,0,3)),0,'tag_torso')
        columns=matrix.to_3x3().col
        for axis in columns:self.assertAlmostEqual(axis.length,1.,places=6)
        self.assertGreater(columns[0].dot(columns[1]),.7)

    def test_degenerate_or_missing_attachment_is_rejected(self):
        with self.assertRaises(ValueError):tag_matrix(model((0,0,0,0,1,0,0,0,1)),0,'tag_torso')
        with self.assertRaises(ValueError):tag_matrix(model((1,0,0,0,1,0,0,0,1)),0,'absent')


if __name__=='__main__':
    result=unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(PreviewTagContract))
    if not result.wasSuccessful():raise SystemExit(1)
