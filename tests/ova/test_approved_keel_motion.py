# SPDX-License-Identifier: GPL-2.0-or-later
import copy
from pathlib import Path
from types import SimpleNamespace
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'/'ova'))
from approved_articulated_motion import (calibrate_hand,approved_offensive,approved_gauntlet,
                                  _closest_triangle_weights,relax_sparse_wrist,audit_approved_attachments)
from rigid_motion import *


def synthetic_joints():
    return {'spine':(0.,0.,0.),'neck':(0.,0.,8.),'lshoulder':(1.,3.,6.),
            'lelbow':(4.,3.,4.),'lwrist':(7.,3.,4.),'lhand_axis_end':(9.,3.,4.),
            'head_axis_0':(1.,0.,0.),'head_axis_1':(0.,1.,0.),'head_axis_2':(0.,0.,1.)}


def wrist_fixture(offset=0):
    ids=[offset+17*k for k in range(12)]
    coords=[]
    for ring in range(3):
        for k,(y,z) in enumerate(((1,1),(-1,1),(-1,-1),(1,-1))):
            coords.append((0. if ring==0 else 7. if ring==1 else 9.7+.1*k,float(y),float(z)))
    points=dict(zip(ids,coords));faces=[]
    for ring in range(2):
        for k in range(4):
            a,b,c,d=(ids[ring*4+k],ids[ring*4+(k+1)%4],ids[(ring+1)*4+(k+1)%4],ids[(ring+1)*4+k]);faces.extend(((a,b,c),(a,c,d)))
    weights={i:({'lforearm':1.} if k<4 else {'lhand':1.}) for k,i in enumerate(ids)}
    character=SimpleNamespace(points=points,parts=(None,SimpleNamespace(indices=[ids]),None),faces={'upper':faces})
    return character,{'lelbow':(0.,0.,0.),'lwrist':(5.,0.,0.)},weights


class ApprovedMotionTests(unittest.TestCase):
    def test_calibration_recovers_cuff_without_source_vertex_ids(self):
        for offset in (0,31000):
            c,j,w=wrist_fixture(offset);old=copy.deepcopy((c.points,j,w));joints,skin,report=calibrate_hand(c,j,w)
            self.assertEqual(joints['lwrist'],(7.,0.,0.));self.assertEqual(report['hand_vertices'],8)
            self.assertEqual(report['cuff_vertices'],4);self.assertEqual((c.points,j,w),old)
            self.assertTrue(all(abs(sum(row.values())-1)<1e-12 for row in skin.values()))

    def test_missing_hand_fails_without_mutating_input(self):
        c,j,w=wrist_fixture();w={i:{'lforearm':1.} for i in w}
        with self.assertRaisesRegex(ValueError,'distal hand'):calibrate_hand(c,j,w)

    def test_parented_motion_keeps_wrist_elbow_and_neck_attached(self):
        j=synthetic_joints();poses=list(approved_offensive(j));self.assertEqual(len(poses),45)
        for pose in poses:
            self.assertLess(length(sub(apply(pose['lupperarm'],j['lelbow']),apply(pose['lforearm'],j['lelbow']))),1e-7)
            self.assertLess(length(sub(apply(pose['lforearm'],j['lwrist']),apply(pose['lradial'],j['lwrist']))),1e-5)
            self.assertLess(length(sub(apply(pose['lradial'],j['lwrist']),apply(pose['lhand'],j['lwrist']))),1e-7)
            self.assertLess(length(sub(apply(pose['head'],j['neck']),apply(pose['spine'],j['neck']))),1e-7)
            for side in ('l','r'):
                for bone in ('thigh','shin','foot'):self.assertEqual(pose[side+bone],REST)
            self.assertEqual(pose['rhand'],pose['spine'])
        for n in (0,44):
            for transform in poses[n].values():
                self.assertLess(length(transform[1]),1e-6)
                self.assertLess(max(abs(transform[0][a][b]-(a==b)) for a in range(3) for b in range(3)),1e-6)

    def test_identical_stance_retarget_preserves_movement(self):
        j=synthetic_joints();base=list(approved_offensive(j));retarget=list(approved_gauntlet(j,j,{'lupperarm':IDENTITY,'lforearm':IDENTITY,'head':IDENTITY}))
        for a,b in zip(base,retarget):
            for bone in a:
                for point in ((0.,0.,0.),(1.,2.,3.)):
                    self.assertLess(length(sub(apply(a[bone],point),apply(b[bone],point))),1e-5)

    def test_sparse_weight_relaxation_preserves_boundary_and_rigid_hand(self):
        c,j,w=wrist_fixture()
        ids=c.parts[1].indices[0]
        for i in ids[4:8]:w[i]={'lforearm':.9,'lhand':.1}
        before=copy.deepcopy(w);after,report=relax_sparse_wrist(c,w)
        self.assertEqual(w,before);self.assertEqual(report['transition_vertices'],4)
        for i in ids[:4]+ids[8:]:self.assertEqual(after[i],before[i])
        self.assertTrue(all(abs(sum(row.values())-1)<1e-12 for row in after.values()))
        self.assertTrue(any(after[i]['lhand']>before[i]['lhand'] for i in ids[4:8]))

    def test_attachment_audit_rejects_disconnected_hand(self):
        j=synthetic_joints();poses=list(approved_offensive(j));self.assertEqual(audit_approved_attachments(j,poses)['constraints'],'PASS')
        r,t=poses[20]['lhand'];poses[20]['lhand']=(r,add(t,(1.,0.,0.)))
        with self.assertRaisesRegex(ValueError,'disconnected'):audit_approved_attachments(j,poses)

    def test_closest_triangle_interpolation_handles_outside_and_degenerate(self):
        d,w=_closest_triangle_weights((.25,.25,2.),(0,0,0),(1,0,0),(0,1,0))
        self.assertAlmostEqual(d,4.);self.assertEqual(w,(.5,.25,.25))
        d,w=_closest_triangle_weights((2.,0.,0.),(0,0,0),(1,0,0),(0,1,0))
        self.assertAlmostEqual(d,1.);self.assertEqual(w,(0.,1.,0.))
        d,w=_closest_triangle_weights((1.,1.,0.),(0,0,0),(0,0,0),(0,0,0))
        self.assertAlmostEqual(d,2.);self.assertAlmostEqual(sum(w),1.)

if __name__=='__main__':unittest.main()
