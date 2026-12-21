#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
import sys,math,unittest,io
from pathlib import Path
from zipfile import ZipFile
sys.path[:0]=[str(Path(__file__).resolve().parent),str(Path(__file__).resolve().parents[2]/"tools/ova")]
from test_audit_md3_motion import fixture
from md3_articulation import *

def retag(model,entries):
 tags=b''.join(TAG.pack(name,*position,1,0,0,0,1,0,0,0,1) for name,position in entries)*model.header[4]
 h=list(model.header);h[5]=len(entries);h[9]=h[8]+len(model.frames);h[10]=h[9]+len(tags);surfaces=b''.join(s[1] for s in model.surfaces);h[11]=h[10]+len(surfaces)
 return load_model(HEADER.pack(*h)+model.frames+tags+surfaces)
def raw(model):return HEADER.pack(*model.header)+model.frames+model.tags+b''.join(s[1] for s in model.surfaces)
class LocalExportTests(unittest.TestCase):
 def setUp(self):
  local=((0,0,0),(3,0,0),(0,4,0));models=[retag(fixture([local,local]),entries) for entries in ([(b'tag_torso',(0,0,10))],[(b'tag_head',(0,0,8)),(b'tag_weapon',(1,2,3))],[])]
  self.c=Character({i:p for offset in (0,3,6) for i,p in ((offset+n,(x,y,z+(0 if offset==0 else 10 if offset==3 else 18))) for n,(x,y,z) in enumerate(local))},[Part(name,model,0,(IDENTITY,(0,0,z)),[[offset+n for n in range(3)]],[[(0,0,1)]*3]) for name,model,z,offset in zip(('lower','upper','head'),models,(0,10,18),(0,3,6))],{},[])
  self.bind={i:{'pelvis' if i<3 else 'spine' if i<6 else 'head':1.} for i in range(9)}
  body=around(qmatrix(qaxis((0,1,0),math.pi/6)),(0,0,10))
  self.rest={'pelvis':REST,'spine':REST,'head':REST,'rhand':REST};self.bent={'pelvis':REST,'spine':body,'head':body,'rhand':body}
 def point(self,model,frame,index):
  stream=surface_sections(model.surfaces[0])[3];stride=3*VERTEX.size;v=VERTEX.unpack_from(stream,frame*stride+index*VERTEX.size);return tuple(x/64 for x in v[:3])
 def test_upper_only_gesture_keeps_body_when_native_legs_are_used(self):
  out=export_clip(self.c,self.bind,[self.rest,self.bent],'offensive',torso_in_lower=False)
  self.assertEqual(tag_transform(out['lower'],1,'tag_torso'),self.c.parts[1].world)
  actual=apply(self.c.parts[1].world,self.point(out['upper'],1,1));expected=apply(self.bent['spine'],self.c.points[4])
  self.assertLess(math.dist(actual,expected),.02)
  self.assertEqual(self.point(out['lower'],1,1),self.c.points[1])
 def test_paired_dance_assembles_to_the_same_world_pose(self):
  out=export_clip(self.c,self.bind,[self.rest,self.bent],'dance',torso_in_lower=True)
  self.assertEqual(self.point(out['upper'],1,1),(3,0,0))
  actual=apply(tag_transform(out['lower'],1,'tag_torso'),self.point(out['upper'],1,1));self.assertLess(math.dist(actual,apply(self.bent['spine'],self.c.points[4])),.00001)
  for part in self.c.parts[:2]:
   a,b=surface_sections(part.model.surfaces[0]),surface_sections(out[part.name].surfaces[0]);self.assertEqual(a[:3],b[:3]);self.assertEqual(a[4],b[4])
 def test_incomplete_bindings_and_short_clips_fail(self):
  with self.assertRaisesRegex(ValueError,'Incomplete'):export_clip(self.c,{},[self.rest,self.bent],'offensive')
  with self.assertRaisesRegex(ValueError,'Too few'):export_clip(self.c,self.bind,[self.rest],'offensive')
 def test_slow_head_export_preserves_body_legs_weapon_and_input_poses(self):
  poses=[dict(self.bent) for _ in range(45)];before=[dict(p) for p in poses]
  standard=export_clip(self.c,self.bind,poses,'offensive',torso_in_lower=False)
  out=export_clip(self.c,self.bind,poses,'offensive',torso_in_lower=False,head_gaze=True)
  self.assertEqual(poses,before)
  self.assertEqual(raw(out['lower']),raw(standard['lower']))
  self.assertEqual(surface_sections(out['upper'].surfaces[0])[3],surface_sections(standard['upper'].surfaces[0])[3])
  parent=self.c.parts[1].world
  for n in range(45):
   self.assertEqual(tag_transform(out['upper'],n,'tag_weapon'),tag_transform(standard['upper'],n,'tag_weapon'))
   h=compose(parent,tag_transform(out['upper'],n,'tag_head'))
   self.assertLess(length(sub(h[1],apply(self.bent['spine'],self.c.parts[2].world[1]))),1e-4)
   if 26<=n<=32:self.assertAlmostEqual(math.degrees(math.asin(mv(h[0],(1,0,0))[2])),5,places=4)
  for n in (*range(16),44):self.assertEqual(tag_transform(out['upper'],n,'tag_head'),tag_transform(standard['upper'],n,'tag_head'))
 def test_head_export_profile_is_explicit_and_full_length(self):
  with self.assertRaisesRegex(ValueError,'requires45frames'):export_clip(self.c,self.bind,[self.rest]*2,'offensive',head_gaze=True)
  with self.assertRaisesRegex(ValueError,'Invalid head-gaze'):export_clip(self.c,self.bind,[self.rest]*45,'offensive',head_gaze='true')
 def test_source_path_and_animation_table_are_validated(self):
  with self.assertRaisesRegex(ValueError,'Invalid character'):read_character(None,'../keel')
  memory=io.BytesIO()
  with ZipFile(memory,'w') as z:
   z.writestr('models/players/fixture/animation.cfg','0 2 0 20\n'*25)
   for part in self.c.parts:z.writestr('models/players/fixture/'+part.name+'.md3',raw(part.model))
  with ZipFile(io.BytesIO(memory.getvalue())) as z:
   character=read_character(z,'fixture');self.assertEqual(len(character.parts),3);self.assertEqual(character.parts[1].world,self.c.parts[1].world)
 def test_weapon_stance_uses_original_vertex_correspondence(self):
  from unittest.mock import patch
  j={'lshoulder':(0,8,28),'lelbow':(0,10,18),'lwrist':(6,8,10),'lfinger':(8,4,4),'rshoulder':(0,-8,28),'relbow':(0,-10,18),'rwrist':(6,-8,10),'rfinger':(8,-4,4),'neck':(0,0,32),'head':(0,0,40),'chest':(0,0,28)}
  target=Character(self.c.points,[Part(p.name,p.model,1 if p.name=='upper' else p.frame,p.world,[([5,3,4] if p.name=='upper' else row) for row in p.indices],p.normals) for p in self.c.parts],{},[])
  shift=(IDENTITY,(2,0,0));observed={'frame_ids':[1],'groups':[{'transforms':[shift]} for _ in range(4)]}
  detail={'source_group_bones':{'upper':{0:'lupperarm',1:'lforearm',2:'rupperarm',3:'rforearm'}}};bindings={**self.bind,3:{'lupperarm':1.},4:{'rupperarm':1.},5:{'spine':1.}}
  with patch('md3_articulation.fit_observations',return_value=observed):new,weights,report=transfer_source_stance(self.c,target,j,bindings,detail)
  self.assertEqual(new['lelbow'],(2,10,18));self.assertEqual(weights[5],{'lupperarm':1.});self.assertEqual(weights[3],{'rupperarm':1.});self.assertEqual(report['target_upper_frame'],1)
  with patch('md3_articulation.fit_observations',return_value={'frame_ids':[]}),self.assertRaisesRegex(ValueError,'not covered'):transfer_source_stance(self.c,target,j,bindings,detail)
if __name__=='__main__':unittest.main()
