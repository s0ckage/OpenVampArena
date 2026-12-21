# SPDX-License-Identifier: GPL-2.0-or-later
"""Asset-free Blender math checks; no model/choreography acceptance."""
import ast, math, sys, unittest
from pathlib import Path
from mathutils import Matrix, Vector
source=Path(__file__).resolve().parents[2]/'tools/ova/author_angelyss_club_dance.py'
tree=ast.parse(source.read_text())
functions=[node for node in tree.body if isinstance(node,ast.FunctionDef) and node.name=='smooth_support_ceiling']
shared=source.with_name('oa_integrated_rig.py')
functions += [node for node in ast.parse(shared.read_text()).body if isinstance(node,ast.FunctionDef) and node.name=='solve_source_chain']
assert len(functions)==2

def require(condition,reason):
    if not condition:raise ValueError(reason)

env={'math':math,'translation':Matrix.Translation,'require':require,'Matrix':Matrix}
exec(compile(ast.Module(body=functions,type_ignores=[]),str(source),'exec'),env)
solve=env['solve_source_chain'];ceiling=env['smooth_support_ceiling']


class SourceChainTests(unittest.TestCase):
    def setUp(self):
        self.h=Vector((0,0,0));self.k=Vector((1,0,-4));self.a=Vector((0,0,-8));self.zero=Vector((0,0,0))

    def test_source_endpoints_and_fixed_lengths(self):
        for n in range(-50,51):
            offset=Vector((n/50,0,.2));hip=Vector((.2,0,-.5))
            t,s,f=solve(self.h,self.k,self.a,hip,offset)
            self.assertLess(abs(((s@self.k)-(t@self.h)).length-(self.k-self.h).length),1e-5)
            self.assertLess(abs(((f@self.a)-(s@self.k)).length-(self.a-self.k).length),1e-5)
            self.assertLess(((t@self.h)-(self.h+hip)).length,1e-5)
            self.assertLess(((f@self.a)-(self.a+offset)).length,1e-5)

    def test_neutral_matches_original_pose(self):
        t,s,f=solve(self.h,self.k,self.a,self.zero,self.zero)
        for transform,point in ((t,self.h),(t,self.k),(s,self.k),(s,self.a),(f,self.a)):
            self.assertLess(((transform@point)-point).length,1e-5)

    def test_transport_crosses_old_thigh_projection_singularity_continuously(self):
        previous=None
        for n in range(-50,51):
            # The requested limb axis passes through the old thigh axis.
            direction=(self.k-self.h+Vector((n/1000,0,0))).normalized()
            target=direction*7.6;_,s,_=solve(self.h,self.k,self.a,self.zero,target-self.a)
            knee=s@self.k
            if previous is not None:self.assertLess((knee-previous).length,.02)
            previous=knee

    def test_explicit_hinge_mode_carries_one_elbow_axis_for_both_segments(self):
        source=(self.k-self.h).cross(self.a-self.k).normalized()
        for n in range(-50,51):
            t,s,f=solve(self.h,self.k,self.a,self.zero,Vector((n/50,.5,.3)),carry_hinge=True)
            self.assertLess(((t.to_3x3()@source)-(s.to_3x3()@source)).length,1e-5)
            self.assertLess(((t@self.k)-(s@self.k)).length,1e-5)
            self.assertLess(abs(((s@self.a)-(s@self.k)).length-(self.a-self.k).length),1e-5)
        with self.assertRaises(ValueError):solve(self.h,self.k,self.a,self.zero,self.zero,carry_hinge=1)

    def test_nearly_straight_source_chain_retains_orthonormal_rotations(self):
        h=Vector((.5,7.3,1.));k=Vector((-6.5,7.9,-7.2));a=Vector((-13.2,8.49,-15.1))
        for n in range(101):
            t,s,f=solve(h,k,a,self.zero,Vector((n/100,0,n/200)),carry_hinge=True)
            self.assertLess(abs(((s@k)-(t@h)).length-(k-h).length),1e-5)
            self.assertLess(abs(((s@a)-(s@k)).length-(a-k).length),1e-5)
            self.assertLess(((t@k)-(s@k)).length,1e-5)
            self.assertLess(abs(t.to_3x3().determinant()-1),1e-5)
            self.assertLess(abs(s.to_3x3().determinant()-1),1e-5)

    def test_unreachable_target_is_not_hidden_by_limb_stretch(self):
        with self.assertRaises(ValueError):solve(self.h,self.k,self.a,self.zero,Vector((0,0,-10)))

    def test_conservative_support_is_smooth_and_never_exceeds_either_ceiling(self):
        z=[ceiling(n/100,0,.5) for n in range(-100,101)]
        for n,value in zip(range(-100,101),z):
            self.assertLessEqual(value,min(n/100,0)+1e-10)
            self.assertGreaterEqual(value,min(n/100,0)-.25-1e-10)
        self.assertLess(max(abs(c-2*b+a) for a,b,c in zip(z,z[1:],z[2:])),.00011)
        self.assertEqual(ceiling(-2,0,0),-2)
        self.assertEqual(ceiling(0,0,0),0)

    def test_invalid_support_inputs_are_rejected(self):
        for a,b,w in ((0,0,-1),(float('nan'),0,1),(0,float('inf'),1),(0,0,float('nan'))):
            with self.assertRaises(ValueError):ceiling(a,b,w)


suite=unittest.defaultTestLoader.loadTestsFromTestCase(SourceChainTests)
result=unittest.TextTestRunner(verbosity=2).run(suite)
if not result.wasSuccessful():raise RuntimeError('Asset-free Angelyss chain tests failed')
