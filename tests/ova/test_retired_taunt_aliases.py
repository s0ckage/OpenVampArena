# SPDX-License-Identifier: GPL-2.0-or-later
"""Explicit removed-action ABI aliases; active-motion guards stay strict."""
from pathlib import Path
import sys,unittest
sys.path[:0]=[str(Path(__file__).resolve().parent),str(Path(__file__).resolve().parents[2]/'tools/ova')]
from test_audit_md3_motion import fixture
from prepare_taunt_model import compile_clips
from md3_clips import extract_clip
from prepare_hq_models import load_model
from prepare_taunt_model import surface_sections

class RetiredAliasTests(unittest.TestCase):
    def setUp(self):
        self.rest=((0,0,0),(3,0,0),(0,4,0));self.stock=fixture([self.rest]*2)
        self.pose=lambda distance:fixture([self.rest,tuple((x+distance,y,z) for x,y,z in self.rest)])
        self.off=self.pose(1);self.dance=self.pose(3);self.aliases={'defensive':'offensive','mockery':'offensive'}
        self.clips=[self.off,self.off,self.dance,self.off]
    def compile(self,clips,**options):return compile_clips(self.stock,clips,required_tags=(b'tag_torso',),**options)
    def test_no_implicit_duplicate_exception(self):
        with self.assertRaisesRegex(ValueError,'duplicate frame'):self.compile(self.clips)
    def test_explicit_aliases_preserve_exact_normal_and_gauntlet_sources(self):
        gaunt=self.pose(5);banks=[gaunt,gaunt,self.pose(7),gaunt]
        raw,ranges=self.compile(self.clips,gauntlet_clips=banks,retired_aliases=self.aliases);out=load_model(raw)
        for suffix,source in (('',self.off),('_gauntlet',gaunt)):
            for name in ('defensive','mockery'):
                first,count=ranges[name+suffix]['first'],ranges[name+suffix]['count'];actual=extract_clip(out,first,count)
                self.assertEqual(actual.frames,source.frames);self.assertEqual(actual.tags,source.tags)
                self.assertEqual(surface_sections(actual.surfaces[0]),surface_sections(source.surfaces[0]))
    def test_active_offensive_and_dance_must_still_differ(self):
        with self.assertRaisesRegex(ValueError,'duplicate frame'):self.compile([self.off]*4,retired_aliases=self.aliases)
    def test_unknown_mapping_rejected(self):
        with self.assertRaisesRegex(ValueError,'Unsupported retired'):self.compile(self.clips,retired_aliases={'defensive':'dance','mockery':'offensive'})
    def test_declared_alias_must_be_exact(self):
        with self.assertRaisesRegex(ValueError,'Retired alias differs'):self.compile([self.off,self.pose(2),self.dance,self.off],retired_aliases=self.aliases)
    def test_gauntlet_alias_cannot_use_normal_bank_source(self):
        gaunt=[self.pose(5),self.off,self.pose(7),self.pose(5)]
        with self.assertRaisesRegex(ValueError,'Retired alias differs'):self.compile(self.clips,gauntlet_clips=gaunt,retired_aliases=self.aliases)

if __name__=='__main__':unittest.main()
