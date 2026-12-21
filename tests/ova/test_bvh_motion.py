#!/usr/bin/env python3
import sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools/ova"))
from bvh_motion import parse

SAMPLE=b"""HIERARCHY
ROOT hip {
OFFSET 0 0 0
CHANNELS 6 Xposition Yposition Zposition Zrotation Xrotation Yrotation
JOINT arm {
 OFFSET 1 0 0
 CHANNELS 3 Zrotation Xrotation Yrotation
 End Site { OFFSET 1 0 0 }
}
}
MOTION
Frames: 2
Frame Time: 0.01
0 0 0 0 0 0 0 0 0
2 0 0 90 0 0 90 0 0
"""
class BvhMotionTests(unittest.TestCase):
 def test_parent_rotation_and_local_channel_order(self):
  m=parse(SAMPLE);a,_=m.world(0);b,_=m.world(1)
  self.assertEqual(a[2],(2,0,0));self.assertAlmostEqual(b[1][0],2);self.assertAlmostEqual(b[1][1],1)
  self.assertAlmostEqual(b[2][0],1);self.assertAlmostEqual(b[2][1],1)
 def test_reject_unbounded_or_invalid_data(self):
  for data in (SAMPLE.replace(b"Frames: 2",b"Frames: 999999999"),SAMPLE.replace(b"0.01",b"0"),SAMPLE.replace(b"90 0 0 90",b"nan 0 0 90"),SAMPLE+b"1 2 3\n",SAMPLE.replace(b"Zrotation",b"invalid",1),SAMPLE.replace(b"JOINT arm",b"JOINT hip"),SAMPLE+b"\0"):
   with self.subTest(data=data[-40:]):
    with self.assertRaises(ValueError):parse(data)
 def test_bounds(self):
  m=parse(SAMPLE)
  for n in (-1,2):
   with self.assertRaises(IndexError):m.world(n)
if __name__=="__main__":unittest.main()
