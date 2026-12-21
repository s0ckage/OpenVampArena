#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
import struct,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools/ova"))
from prepare_hq_models import HEADER,SURFACE,FACE,load_model
from author_oa_taunt_model import FRAME,TAG,VERTEX
from audit_md3_motion import audit

def fixture(poses,uv=0.,face=(0,1,2)):
 frames=b''.join(FRAME.pack(*(min(p[i] for p in points) for i in range(3)),*(max(p[i] for p in points) for i in range(3)),0,0,0,100,b'test') for points in poses)
 tags=TAG.pack(b'tag_torso',0,0,0,1,0,0,0,1,0,0,0,1)*len(poses)
 tris=FACE.pack(*face);tex=struct.pack('<6f',uv,0,1,0,0,1)
 xyz=b''.join(VERTEX.pack(*(round(c*64) for c in point),0) for points in poses for point in points)
 start=SURFACE.size;st=start+len(tris);vo=st+len(tex)
 surf=SURFACE.pack(b'IDP3',b'test',0,len(poses),0,3,1,start,st,st,vo,vo+len(xyz))+tris+tex+xyz
 a=HEADER.size;b=a+len(frames);c=b+len(tags)
 return load_model(HEADER.pack(b'IDP3',15,b'neutral-fixture',0,len(poses),1,1,0,a,b,c,c+len(surf))+frames+tags+surf)

class MechanicalAuditTests(unittest.TestCase):
 def setUp(self):self.rest=((0,0,0),(3,0,0),(0,4,0));self.source=fixture([self.rest,self.rest])
 def test_rigid_rotation_and_translation_do_not_count_as_stretch(self):
  moved=tuple((8-y,3+x,z+5) for x,y,z in self.rest)
  result=audit(self.source,fixture([self.rest,moved]),0,2)
  self.assertEqual(result['mechanical_deformation'],'PASS');self.assertEqual(result['violating_edge_frames'],0)
  self.assertTrue(result['visual_quality'].startswith('UNTESTED'))
 def test_long_limb_mesh_edge_is_rejected_even_with_valid_md3(self):
  stretched=((0,0,0),(3,0,0),(0,20,0));result=audit(self.source,fixture([self.rest,stretched]),0,2)
  self.assertEqual(result['mechanical_deformation'],'FAIL');self.assertEqual(result['frames_with_violations'],1)
  self.assertGreater(result['max_edge_error_outside_original_range'],10)
 def test_quantization_noise_is_not_a_large_deformation(self):
  changed=((0,0,0),(3.015625,0,0),(0,4.015625,0))
  self.assertEqual(audit(self.source,fixture([self.rest,changed]),0,2)['mechanical_deformation'],'PASS')
 def test_uv_and_topology_changes_fail_separately(self):
  for candidate in (fixture([self.rest,self.rest],uv=.5),fixture([self.rest,self.rest],face=(0,2,1))):
   with self.assertRaisesRegex(ValueError,'topology, UVs or materials'):audit(self.source,candidate,0,2)
 def test_bad_original_frame_range_is_rejected(self):
  for start,end in ((-1,1),(0,3),(1,1)):
   with self.assertRaises(ValueError):audit(self.source,self.source,start,end)
if __name__=='__main__':unittest.main()
