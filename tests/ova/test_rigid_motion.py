#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
import math,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools/ova"))
from rigid_motion import *
class RigidMotionTests(unittest.TestCase):
 def point(self,a,b):
  for x,y in zip(a,b):self.assertAlmostEqual(x,y,places=6)
 def test_quaternion_matrix_all_axes_and_large_angles(self):
  for axis in ((1,0,0),(0,1,0),(0,0,1),(1,2,3)):
   for degrees in (0,37,90,179,180,240):
    r=qmatrix(qaxis(axis,math.radians(degrees)));back=qmatrix(matrixq(r))
    for a,b in zip(r,back):self.point(a,b)
 def test_rotation_interpolation_uses_short_arc_without_sign_flip(self):
  a=qaxis((0,0,1),math.radians(10));b=qaxis((0,0,1),math.radians(350))
  self.point(mv(qmatrix(qslerp(a,b,.5)),(1,0,0)),(1,0,0))
  self.point(mv(qmatrix(qslerp(a,scale(a,-1),.5)),(1,0,0)),mv(qmatrix(a),(1,0,0)))
  for t in (-1,2,float('nan')):
   with self.assertRaises(ValueError):qslerp(a,b,t)
 def test_antiparallel_rotation_and_transform_inverse(self):
  self.point(mv(between((1,0,0),(-1,0,0)),(1,0,0)),(-1,0,0))
  t=around(qmatrix(qaxis((0,0,1),math.pi/2)),(2,3,4),(4,5,6));self.point(apply(t,(2,3,4)),(4,5,6));self.point(apply(inverse(t),apply(t,(8,2,-3))),(8,2,-3))
 def test_dual_quaternion_preserves_volume_and_translates(self):
  a=(qmatrix(qaxis((0,0,1),math.pi/3)),(0,0,0));b=(qmatrix(qaxis((0,0,1),-math.pi/3)),(0,0,0))
  self.point(apply(blend_transforms({'a':a,'b':b},{'a':.5,'b':.5}),(1,0,0)),(1,0,0))
  self.point(apply(blend_transforms({'a':(IDENTITY,(2,0,0)),'b':(IDENTITY,(4,0,0))},{'a':.75,'b':.25}),(1,0,0)),(3.5,0,0))
 def test_limb_solver_never_changes_segment_lengths(self):
  a,b,c=(0,0,0),(0,0,-3),(4,0,-3);end=(2,1,1);elbow=solve_two_bone(a,b,c,a,end,(0,0,-1))
  self.assertAlmostEqual(length(sub(elbow,a)),3);self.assertAlmostEqual(length(sub(end,elbow)),4)
  with self.assertRaisesRegex(ValueError,'unreachable'):solve_two_bone(a,b,c,a,(100,0,0),(0,0,-1))
 def test_bad_weights_and_nonrigid_transforms_are_rejected(self):
  for weights in ({},{'a':float('nan')},{'a':-1},{'a':1e308,'b':1e308},{'missing':1}):
   with self.assertRaises(ValueError):blend_transforms({'a':REST,'b':REST},weights)
  with self.assertRaisesRegex(ValueError,'Non-rigid'):matrixq(((2,0,0),(0,1,0),(0,0,1)))
if __name__=='__main__':unittest.main()
