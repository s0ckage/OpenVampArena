# SPDX-License-Identifier: GPL-2.0-or-later
from pathlib import Path
import sys,unittest
from mathutils import Matrix,Vector
sys.path[:0]=[str(Path(__file__).resolve().parent),str(Path(__file__).resolve().parents[2]/'tools/ova')]
from test_audit_md3_motion import fixture
from rigged_md3 import skin_pose


class OriginalSkinTests(unittest.TestCase):
    def test_unmodified_skin_matches_actual_original_weighted_transform(self):
        points=((0,0,0),(3,0,0),(0,4,0));model=fixture([points,points]);weights={p:{'upper':.25,'lower':.75} for p in points}
        matrices={'upper':Matrix.Translation(Vector((1,2,0))),'lower':Matrix.Translation(Vector((0,-1,3)))}
        pose=skin_pose(model,0,weights,lambda key:matrices,{},refine_joints=False)
        for point in points:
            actual,_,_=pose(point,(1,));expected=(matrices['upper']@Vector(point))*.25+(matrices['lower']@Vector(point))*.75
            self.assertLess((Vector(actual)-expected).length,1e-6)

    def test_default_refinement_remains_opt_in_compatible_and_invalid_flag_rejected(self):
        points=((0,0,0),(3,0,0),(0,4,0));model=fixture([points,points]);weights={p:{'bone':1.} for p in points};m={'bone':Matrix.Identity(4)}
        a=skin_pose(model,0,weights,lambda key:m,{p:0. for p in points})
        b=skin_pose(model,0,weights,lambda key:m,{p:0. for p in points},refine_joints=True)
        for p in points:self.assertEqual(a(p,(1,))[0],b(p,(1,))[0])
        with self.assertRaises(ValueError):skin_pose(model,0,weights,lambda key:m,{},refine_joints=0)


result=unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(OriginalSkinTests))
if not result.wasSuccessful():raise RuntimeError('Original skin regression failed')
