#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
import math,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools/ova"))
from md3_motion_bind import (triangle_transform,rigid_groups,solve_pivot,
                            fit_skin_weights,propagate_skin_weights,rigid_component_bindings,trusted_rigid_anchors,mv,add,sub,scale)
I=((1,0,0),(0,1,0),(0,0,1))
def rot(axis,degrees):
 s,c=math.sin(math.radians(degrees)),math.cos(math.radians(degrees))
 return {0:((1,0,0),(0,c,-s),(0,s,c)),1:((c,0,s),(0,1,0),(-s,0,c)),2:((c,-s,0),(s,c,0),(0,0,1))}[axis]
def around(r,p):return r,sub(p,mv(r,p))
def apply(t,p):return add(mv(t[0],p),t[1])
class SourceBindingTests(unittest.TestCase):
 def assertPoint(self,a,b,tol=1e-5):
  for x,y in zip(a,b):self.assertAlmostEqual(x,y,delta=tol)
 def test_rigid_transform_and_independent_source_groups(self):
  rest={0:(0,0,0),1:(3,0,0),2:(0,2,0),3:(8,0,0),4:(11,0,0),5:(8,2,0)}
  transforms=[(rot(2,angle),(2,-3,1)) for angle in (0,20,60,90)]
  frames=[{i:apply(t,p) if i<3 else p for i,p in rest.items()} for t in transforms]
  r,t=triangle_transform([rest[i] for i in range(3)],[frames[-1][i] for i in range(3)])
  for i in range(3):self.assertPoint(apply((r,t),rest[i]),frames[-1][i])
  groups=rigid_groups(rest,frames,[(0,1,2),(3,4,5)])
  self.assertEqual(len(groups),2)
  self.assertEqual({frozenset(g['vertices']) for g in groups},{frozenset((0,1,2)),frozenset((3,4,5))})
 def test_known_articulated_pivot_and_unobserved_hinge_axis(self):
  pivot=(3,-2,7);child=[around(rot(axis,angle),pivot) for axis,angle in ((0,20),(1,-30),(2,60),(0,75))]
  actual,residual,rank=solve_pivot([(I,(0,0,0))]*4,child,(0,0,0))
  self.assertPoint(actual,pivot);self.assertLess(residual,1e-5);self.assertEqual(rank,3)
  hinge=[around(rot(2,a),pivot) for a in (10,35,70,100)]
  actual,residual,rank=solve_pivot([(I,(0,0,0))]*4,hinge,(0,0,11))
  self.assertPoint(actual,(3,-2,11));self.assertEqual(rank,2);self.assertLess(residual,1e-5)
 def test_original_soft_weights_recovered_from_motion(self):
  a=[(rot(2,t),(0,0,0)) for t in (0,25,60,90)]
  b=[(rot(0,t),(0,1,2)) for t in (0,15,35,55)]
  rest={0:(2,3,4),1:(4,-1,2)};truth={0:.3,1:1.}
  samples=[{i:add(scale(apply(ta,p),truth[i]),scale(apply(tb,p),1-truth[i])) for i,p in rest.items()} for ta,tb in zip(a,b)]
  weights,errors=fit_skin_weights(rest,samples,[{'transforms':a},{'transforms':b}])
  for i in rest:self.assertAlmostEqual(weights[i].get(0,0),truth[i],places=6);self.assertLess(errors[i],1e-6)
 def test_rigid_anchors_survive_topology_only_seam_propagation(self):
  points={0:(0,0,0),1:(2,0,0),2:(0,2,0),3:(2,2,0)}
  weights,report=propagate_skin_weights(points,[(0,1,2),(1,3,2)],{0:{'a':1},3:{'b':1}})
  self.assertEqual(weights[0],{'a':1});self.assertEqual(weights[3],{'b':1})
  for i in (1,2):self.assertAlmostEqual(weights[i]['a'],.5,places=6);self.assertAlmostEqual(sum(weights[i].values()),1)
  self.assertEqual(report['seam_vertices'],2)
  # A nearby vertex in a separate island must never inherit another limb.
  with self.assertRaises(ValueError):propagate_skin_weights({**points,4:(.01,.01,0)},[(0,1,2),(1,3,2)],{0:{'a':1},3:{'b':1}})
 def test_rigid_armour_never_follows_anatomical_projection_across_elbow(self):
  points={0:(0,0,0),1:(2,0,0),2:(0,2,0),3:(3,0,0),4:(5,0,0),5:(3,2,0)}
  bindings,report=rigid_component_bindings(points,[(0,1,2),(3,4,5)],[(0,1,2),(3,4)],['upperarm','forearm'])
  self.assertEqual(bindings,{i:{'upperarm':1.} for i in range(3)})
  self.assertEqual(len(report),1) # Partial observations do not turn skin into a rigid shell.
  with self.assertRaises(ValueError):rigid_component_bindings(points,[(0,1,2)],[(0,1,2),(0,1,2)],['upperarm','forearm'])
 def test_overflowed_weight_sum_is_rejected(self):
  with self.assertRaises(ValueError):propagate_skin_weights({0:(0,0,0)},[],{0:{'a':1e308,'b':1e308}})
 def test_measured_rigid_vertex_is_not_smoothed_into_another_limb(self):
  rows={0:{'thigh':.9993,'foot':.0007},1:{'thigh':.5,'pelvis':.5},2:{'thigh':1.}}
  fixed=trusted_rigid_anchors(rows,{0:.0224,1:.01,2:.2})
  self.assertEqual(fixed,{0:{'thigh':1.}})
  with self.assertRaises(ValueError):trusted_rigid_anchors(rows,{0:float('nan'),1:.01,2:.2})
 def test_invalid_or_unbounded_observations_are_rejected(self):
  for rest,samples in (({},[]),({0:(0,0,0)},[{1:(0,0,0)}]),({0:(float('nan'),0,0)},[{0:(0,0,0)}])):
   with self.assertRaises(ValueError):rigid_groups(rest,samples,[])
  with self.assertRaises(ValueError):solve_pivot([],[],(0,0,0))
  with self.assertRaises(ValueError):fit_skin_weights({0:(0,0,0)},[{0:(0,0,0)}],[{'transforms':[]}])
if __name__=='__main__':unittest.main()
