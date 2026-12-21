# SPDX-License-Identifier: GPL-2.0-or-later
import hashlib
import math
from pathlib import Path
from types import SimpleNamespace
import sys
import unittest
from unittest.mock import patch

sys.path[:0] = [str(Path(__file__).resolve().parent),
               str(Path(__file__).resolve().parents[2]/'tools/ova')]
from test_audit_md3_motion import fixture
from test_md3_articulation import retag
import author_local_come_here as author
from rigid_motion import REST
from prepare_taunt_model import surface_sections

def subject():
    c=SimpleNamespace(parts=[SimpleNamespace(world=REST),
        SimpleNamespace(world=REST),SimpleNamespace(world=REST)])
    p=dict(joints=dict(shoulder=(0,5,10),elbow=(0,5,4),
        wrist=(6,5,4),knuckle=(8,5,4),finger=(9,5,6)),
        palm_normal=(0,0,1))
    return c,p

class ComeHereReferenceTests(unittest.TestCase):
    def test_two_beckons_and_no_queued_extra_gesture(self):
        phases=[author.phase(i) for i in range(70)]
        peaks=[i for i in range(1,69) if phases[i][2]>phases[i-1][2]
               and phases[i][2]>phases[i+1][2]]
        self.assertEqual(peaks,[20,36])
        self.assertTrue(all(phases[i]==(0.,0.,0.) for i in range(64,70)))

    def test_both_arm_segments_keep_length_and_native_return(self):
        c,p=subject()
        for factor in (1.,1.7):
            p['joints']={k:tuple(factor*x for x in v) for k,v in subject()[1]['joints'].items()}
            poses,checks=author.motion(c,p)
            self.assertEqual(len(poses),70)
            for row in checks:
                self.assertAlmostEqual(math.dist(row['shoulder'],row['elbow']),6*factor)
                self.assertAlmostEqual(math.dist(row['elbow'],row['wrist']),6*factor)
                self.assertLessEqual(abs(row['forearm_roll_degrees']),75+1e-6)
            for first,last in zip(poses[0].values(),poses[-1].values()):
                for a,b in zip(first[0],last[0]):
                    for x,y in zip(a,b):self.assertAlmostEqual(x,y)
                for x,y in zip(first[1],last[1]):self.assertAlmostEqual(x,y)

    def test_reference_track_retargets_phases_without_limb_scaling(self):
        c,p=subject()
        p['reference_tracks']=[dict(envelope=author.phase(n)[0],opened=author.phase(n)[1],
            upper_axis=(1,.1,-.3),lower_axis=(.3,0,1),
            hand_axis=(.2,0,1),palm_normal=(1,0,0)) for n in range(70)]
        poses,checks=author.motion(c,p)
        for row in checks:
            self.assertAlmostEqual(math.dist(row['shoulder'],row['elbow']),6)
            self.assertAlmostEqual(math.dist(row['elbow'],row['wrist']),6)

    def test_incomplete_or_invalid_reference_tracks_are_rejected(self):
        c,p=subject()
        p['reference_tracks']=[]
        with self.assertRaisesRegex(ValueError,'Incomplete'):author.motion(c,p)
        p['reference_tracks']=[dict(envelope=float('nan'),opened=1,
            upper_axis=(1,0,0),lower_axis=(0,0,1),hand_axis=(0,0,1),
            palm_normal=(1,0,0))]*70
        with self.assertRaisesRegex(ValueError,'Invalid reference phase'):author.motion(c,p)

    def test_exact_endpoint_vertices_normals_tags_and_topology(self):
        a=((0,0,0),(3,0,0),(0,4,0))
        b=((0,0,1),(3,0,1),(0,4,1))
        entries=[(b'tag_head',(1,2,3)),(b'tag_weapon',(4,5,6))]
        stock=retag(fixture([a,b]),entries)
        proposed=retag(fixture([a,a,a]),entries)
        out=author.exact_endpoints(stock,proposed,1)
        source=surface_sections(stock.surfaces[0])
        actual=surface_sections(out.surfaces[0])
        stride=3*8
        self.assertEqual(actual[:3],source[:3]);self.assertEqual(actual[4],source[4])
        self.assertEqual(actual[3][:stride],source[3][stride:2*stride])
        self.assertEqual(actual[3][-stride:],source[3][stride:2*stride])
        self.assertEqual(actual[3][stride:2*stride],surface_sections(proposed.surfaces[0])[3][stride:2*stride])
        self.assertEqual(out.tags[:2*112],stock.tags[2*112:4*112])
        self.assertEqual(out.tags[-2*112:],stock.tags[2*112:4*112])

    def test_touching_hand_split_keeps_original_source_mesh(self):
        m=fixture([((0,0,0),(3,0,0),(0,4,0))]*2)
        points={0:(0,0,0),1:(3,0,0),2:(0,4,0)}
        upper=SimpleNamespace(model=m,indices=[[0,1,2]])
        c=SimpleNamespace(points=points,parts=[None,upper],faces={})
        before=author.raw(m)
        p=dict(source_upper=b'source',source_upper_sha256=hashlib.sha256(b'source').hexdigest(),
            character='synthetic',bindings={'0':{'spine':1},'1':{'spine':1},'2':{'spine':1}},
            split_surface_vertices=[{'surface':0,'vertices':[0]}],
            split_bindings={'0':{'lhand':1}})
        with patch.object(author,'read_character',return_value=c):
            result,bindings=author.prepare_character(None,p)
        self.assertEqual(result.points[3],result.points[0])
        self.assertEqual(result.parts[1].indices[0],[3,1,2])
        self.assertEqual(bindings[0],{'spine':1});self.assertEqual(bindings[3],{'lhand':1})
        self.assertEqual(author.raw(m),before)

    def test_source_fingerprint_mismatch_is_rejected(self):
        c,p=subject();p.update(character='synthetic',source_upper=b'a',source_upper_sha256='0'*64)
        with patch.object(author,'read_character',return_value=c):
            with self.assertRaisesRegex(ValueError,'Changed original'):author.prepare_character(None,p)

if __name__=='__main__':unittest.main()