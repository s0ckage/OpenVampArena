# SPDX-License-Identifier: GPL-2.0-or-later
import sys,struct,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools/ova'))
from prepare_hq_models import HEADER,SURFACE,FACE,load_model
from author_oa_taunt_model import FRAME,TAG,VERTEX
from prepare_local_hq import generate
from complete_integrated_hq import compile_hq_clip


def square(poses):
    frames=b''.join(FRAME.pack(*(min(p[i] for p in xyz) for i in range(3)),*(max(p[i] for p in xyz) for i in range(3)),0,0,0,100,b'square') for xyz in poses)
    tags=TAG.pack(b'tag_torso',0,0,0,1,0,0,0,1,0,0,0,1)*len(poses)
    faces=FACE.pack(0,1,2)+FACE.pack(0,2,3);uv=struct.pack('<8f',0,0,1,0,1,1,0,1)
    points=b''.join(VERTEX.pack(*(round(v*64) for v in xyz),0) for pose in poses for xyz in pose)
    shader=SURFACE.size+len(faces);vertices=shader+len(uv)
    surface=SURFACE.pack(b'IDP3',b'square',0,len(poses),0,4,2,SURFACE.size,shader,shader,vertices,vertices+len(points))+faces+uv+points
    tag=HEADER.size+len(frames);start=tag+len(tags)
    return HEADER.pack(b'IDP3',15,b'independent-square',0,len(poses),1,1,0,HEADER.size,tag,start,start+len(surface))+frames+tags+surface


class IntegratedHqTests(unittest.TestCase):
    def setUp(self):
        self.rest=((0,0,0),(2,0,0),(2,2,0),(0,2,0));self.stock=square([self.rest,self.rest]);self.hq=generate(self.stock,sparse=True)[1]
        self.clip=square([self.rest,tuple((x+1,y,z) for x,y,z in self.rest),self.rest])

    def test_exact_existing_sparse_plan_keeps_topology_and_native_endpoints(self):
        data,report=compile_hq_clip(self.stock,self.hq,self.clip,0)
        model=load_model(data)
        self.assertEqual(model.header[4],3);self.assertEqual(model.surfaces[0][0][5],5);self.assertEqual(model.surfaces[0][0][6],4)
        self.assertEqual(report['mechanical_deformation'],'PASS')

    def test_wrong_original_hq_plan_is_rejected(self):
        wrong=generate(self.stock,sparse=False)[1]
        with self.assertRaisesRegex(ValueError,'Original HQ identity'):compile_hq_clip(self.stock,wrong,self.clip,0)

    def test_changed_native_endpoint_is_rejected(self):
        altered=tuple((x+.125,y,z) for x,y,z in self.rest)
        with self.assertRaisesRegex(ValueError,'endpoints'):compile_hq_clip(self.stock,self.hq,square([altered,self.rest,self.rest]),0)

    def test_source_frame_bounds_are_not_inferred(self):
        for index in (-1,2,True):
            with self.assertRaises(ValueError):compile_hq_clip(self.stock,self.hq,self.clip,index)


if __name__=='__main__':unittest.main()
