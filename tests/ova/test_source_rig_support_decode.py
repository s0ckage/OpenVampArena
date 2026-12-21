# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent quantized support decoding, including the original eight-leg rig."""
from pathlib import Path
from hashlib import sha256
from copy import deepcopy
import sys,unittest
sys.path[:0]=[str(Path(__file__).resolve().parent),str(Path(__file__).resolve().parents[2]/'tools/ova')]
from test_audit_md3_motion import fixture
from prepare_hq_models import HEADER
from verify_source_rig_sole import verify


def three_surfaces(model):
    h=list(model.header);h[6]=3;h[11]=h[10]+3*len(model.surfaces[0][1])
    return HEADER.pack(*h)+model.frames+model.tags+model.surfaces[0][1]*3


class SupportDecodeTests(unittest.TestCase):
    def setUp(self):
        rest=((0,0,0),(3,0,0),(0,4,0));raised=tuple((x,y,z+.5) for x,y,z in rest)
        self.original=three_surfaces(fixture([rest,rest]));self.clip=three_surfaces(fixture([rest,raised]))
        self.roles=[f'leg{i:02}' for i in range(1,9)]
        self.report={'model':'arachna','support_type':'original eight jointed spider legs',
          'source_mesh_sha256':{'lower':sha256(self.original).hexdigest()},'files':{'lower_dance.md3':sha256(self.clip).hexdigest()},
          'source_frames':{'lower':0},'foot_regions':{r:[{'surface':i//3,'vertex':i%3}] for i,r in enumerate(self.roles)},
          'sole_errors':{r:0 for r in self.roles},'contacts':[{'frame':f,**{r:[0,0,offset] for r in self.roles}} for f,offset in ((0,0),(1,.5))]}
    def test_all_eight_actual_support_trajectories_are_decoded(self):
        result=verify(self.original,self.clip,self.report)
        self.assertEqual(result['status'],'PASS');self.assertEqual(set(result['maximum_error']),set(self.roles))
        self.assertEqual(max(result['maximum_error'].values()),0)
    def test_cached_zero_cannot_hide_a_real_contact_error(self):
        self.report['contacts'][1]['leg08'][2]=0
        result=verify(self.original,self.clip,self.report)
        self.assertEqual(result['status'],'FAIL');self.assertEqual(result['maximum_error']['leg08'],.5)
    def test_eight_legs_not_accepted_for_a_humanoid(self):
        self.report['model']='major'
        with self.assertRaisesRegex(ValueError,'support region'):verify(self.original,self.clip,self.report)
    def test_wrong_anatomical_role_is_not_accepted(self):
        self.report['support_type']='biped'
        with self.assertRaisesRegex(ValueError,'support region'):verify(self.original,self.clip,self.report)
    def test_missing_leg_is_rejected(self):
        del self.report['foot_regions']['leg08']
        with self.assertRaisesRegex(ValueError,'support region'):verify(self.original,self.clip,self.report)
    def test_overlapping_original_support_vertices_are_rejected(self):
        self.report['foot_regions']['leg08']=deepcopy(self.report['foot_regions']['leg01'])
        with self.assertRaisesRegex(ValueError,'Overlapping'):verify(self.original,self.clip,self.report)
    def test_original_and_authored_hashes_are_both_required(self):
        for key in ('source_mesh_sha256','files'):
            report=deepcopy(self.report);report[key][next(iter(report[key]))]='0'*64
            with self.assertRaisesRegex(ValueError,'Wrong'):verify(self.original,self.clip,report)

if __name__=='__main__':unittest.main()