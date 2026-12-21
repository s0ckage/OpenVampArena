#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
import math,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools/ova"))
from rigid_motion import *
from taunt_choreography import head_gaze_pose

class HeadGazeTests(unittest.TestCase):
 def setUp(self):
  self.neck=(2.,-1.,31.)
  self.native=qmatrix(qaxis((0,1,0),math.radians(20)))
  self.body=around(qmatrix(qaxis((0,0,1),math.radians(35))),self.neck,(4,3,32))
 def gaze(self,pose):return mv(pose[0],mv(self.native,(1,0,0)))
 def test_visible_pitch_includes_native_pose_and_retains_yaw(self):
  native=self.gaze(self.body);expected_yaw=math.atan2(native[1],native[0])
  for n in (26,29,32):
   p=head_gaze_pose(self.body,self.native,self.neck,n);f=self.gaze(p)
   self.assertAlmostEqual(math.degrees(math.asin(f[2])),5,places=6)
   self.assertAlmostEqual(math.atan2(f[1],f[0]),expected_yaw,places=6)
   self.assertLess(length(sub(apply(p,self.neck),apply(self.body,self.neck))),1e-9)
 def test_rest_pointing_and_return_are_preserved(self):
  for n in (*range(16),44):self.assertEqual(head_gaze_pose(self.body,self.native,self.neck,n),self.body)
  self.assertEqual(head_gaze_pose(self.body,self.native,self.neck,32),head_gaze_pose(self.body,self.native,self.neck,32,rise=(15,22)))
 def test_lift_has_lower_peak_velocity_without_changing_return(self):
  def curve(rise):return [math.degrees(math.asin(self.gaze(head_gaze_pose(self.body,self.native,self.neck,n,rise=rise))[2])) for n in range(45)]
  old,new=curve((15,22)),curve((15,26))
  self.assertLess(max(b-a for a,b in zip(new[:27],new[1:28])),.7*max(b-a for a,b in zip(old[:23],old[1:24])))
  self.assertTrue(all(b>=a-1e-9 for a,b in zip(new[15:26],new[16:27])))
  for n in range(32,45):self.assertAlmostEqual(old[n],new[n],places=8)
 def test_invalid_frames_profiles_and_nonrigid_inputs_fail(self):
  for n in (-1,45,float('nan')):
   with self.assertRaises(ValueError):head_gaze_pose(self.body,self.native,self.neck,n)
  for args in ({'rise':(22,15)},{'settle':(24,44)},{'pitch':float('inf')}):
   with self.assertRaises(ValueError):head_gaze_pose(self.body,self.native,self.neck,22,**args)
  with self.assertRaises(ValueError):head_gaze_pose(self.body,((2,0,0),(0,1,0),(0,0,1)),self.neck,22)
if __name__=='__main__':unittest.main()
