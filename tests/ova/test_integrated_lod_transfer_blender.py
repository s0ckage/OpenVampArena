# SPDX-License-Identifier: GPL-2.0-or-later
"""Asset-free real LOD transfer guards; no artistic or runtime acceptance."""
from pathlib import Path
import sys,hashlib,unittest
sys.path[:0]=[str(Path(__file__).resolve().parent),str(Path(__file__).resolve().parents[2]/'tools/ova')]
from test_audit_md3_motion import fixture
from author_oa_integrated_taunts import bake_lod
from rigged_md3 import bind_lod_skin_weights, remap_frame_skin_weights
from prepare_hq_models import load_model
from prepare_taunt_model import surface_sections
from author_oa_taunt_model import VERTEX


class LodTransferTests(unittest.TestCase):
    def setUp(self):
        self.points=((0,0,-15),(3,0,-15),(0,4,0))
        self.stock=fixture([self.points]*2)
        moved=tuple((x+1,y,z) for x,y,z in self.points)
        self.clip=fixture([self.points,moved,self.points])

    def test_default_torso_transfer_is_byte_identical(self):
        data,receipt=bake_lod(self.stock,self.stock,self.clip,0,'dance')
        self.assertEqual(hashlib.sha256(data).hexdigest(),'bd94439f13a501d44cd8e70bf35686c35a6fc83ac9700077d774cb17603f9381')
        self.assertEqual(receipt['frame_msec'],90)
        model=load_model(data);stream=surface_sections(model.surfaces[0])[3]
        points=list(VERTEX.iter_unpack(stream))
        self.assertEqual(points[0],points[3]);self.assertEqual(points[1],points[4])
        self.assertNotEqual(points[2],points[5])

    def test_original_weights_follow_vertex_ids_when_animated_positions_cross(self):
        original=((0,0,0),(3,0,0),(0,4,0))
        crossed=(original[1],original[0],original[2])
        model=fixture([original,crossed])
        weights={point:{name:1.} for point,name in zip(original,('forearm','torso','head'))}
        mapped=remap_frame_skin_weights(model,0,1,weights)
        self.assertEqual(mapped[(3.,0.,0.)],{'forearm':1.})
        self.assertEqual(mapped[(0.,0.,0.)],{'torso':1.})
        self.assertEqual(remap_frame_skin_weights(model,0,0,weights),weights)

    def test_invalid_vertex_skin_and_frame_are_rejected(self):
        weights={point:{'bone':1.} for point in self.points}
        for frame in (-1,2):
            with self.assertRaises(ValueError):remap_frame_skin_weights(self.stock,0,frame,weights)
        for bad in ({}, {**weights,self.points[0]:{'bone':float('nan')}}, {**weights,self.points[0]:{'bone':.8}}):
            with self.assertRaises(ValueError):remap_frame_skin_weights(self.stock,0,1,bad)

    def test_explicit_fullbody_transfer_moves_actual_lower_vertices(self):
        data,receipt=bake_lod(self.stock,self.stock,self.clip,0,'dance',preserve_feet=False,frame_interval=25)
        model=load_model(data);stream=surface_sections(model.surfaces[0])[3]
        points=list(VERTEX.iter_unpack(stream))
        for n in range(3):
            self.assertEqual(points[n][0]+64,points[n+3][0])
            self.assertEqual(points[n][1:],points[n+3][1:])
            self.assertEqual(points[n],points[n+6])
        self.assertEqual(receipt['frame_msec'],25)
        self.assertEqual(model.tags,self.clip.tags)

    def test_four_second_dance_is_explicit_and_does_not_extend_offensive(self):
        moved=tuple((x+1,y,z) for x,y,z in self.points)
        clip=fixture([self.points]+[moved]*158+[self.points])
        data,receipt=bake_lod(self.stock,self.stock,clip,0,'dance',preserve_feet=False,frame_interval=25)
        self.assertEqual(load_model(data).header[4],160)
        self.assertEqual(receipt['frame_msec'],25)
        for name,locked in (('offensive',False),('dance',True)):
            with self.assertRaisesRegex(ValueError,'authoritative timer'):
                bake_lod(self.stock,self.stock,clip,0,name,preserve_feet=locked,frame_interval=25)

    def test_same_rest_vertices_retain_exact_original_rig_weights(self):
        weights={p:{bone:1.} for p,bone in zip(self.points,('hip','knee','ankle'))}
        transferred,receipt=bind_lod_skin_weights(self.stock,self.stock,0,weights)
        self.assertEqual(transferred,weights)
        self.assertEqual(receipt['max_stock_binding_error'],0)
        weights.pop(self.points[0])
        with self.assertRaisesRegex(ValueError,'no skin weights'):
            bind_lod_skin_weights(self.stock,self.stock,0,weights)

    def test_invalid_mode_and_cadence_are_rejected(self):
        for options in ({'preserve_feet':0},{'frame_interval':True},{'frame_interval':0},{'frame_interval':201}):
            with self.assertRaises(ValueError):bake_lod(self.stock,self.stock,self.clip,0,'dance',**options)


result=unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(LodTransferTests))
if not result.wasSuccessful():raise RuntimeError('LOD transfer tests failed')
