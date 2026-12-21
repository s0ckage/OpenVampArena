# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic format guards only; no game assets or artistic acceptance."""
from pathlib import Path
import hashlib, math, struct, sys, unittest
sys.path[:0] = [str(Path(__file__).resolve().parent),
               str(Path(__file__).resolve().parents[2]/'tools/ova')]
from test_audit_md3_motion import fixture
from prepare_hq_models import HEADER, load_model
from author_oa_taunt_model import FRAME, TAG
from prepare_taunt_model import compile_clips
from tag_only_taunt_pair import compile_tag_only_pair


def empty_upper(frames=2, bad=False):
    block = FRAME.pack(*(0.,)*10, b'tag-only-test') * frames
    tags = b''.join(TAG.pack(name, float('nan') if bad else 0,0,0,1,0,0,0,1,0,0,0,1)
                    for _ in range(frames) for name in (b'tag_head', b'tag_weapon'))
    a=HEADER.size; b=a+len(block); c=b+len(tags)
    return load_model(HEADER.pack(b'IDP3',15,b'neutral-test',0,frames,2,0,0,a,b,c,c)+block+tags)


class TagOnlyBodyPairTests(unittest.TestCase):
    def setUp(self):
        self.rest=((0,0,0),(3,0,0),(0,4,0))
        self.body=fixture([self.rest]*2)
        self.clips=[fixture([self.rest,tuple((x+n,y,z) for x,y,z in self.rest)]) for n in (1,2,3)]
        self.upper=empty_upper(); self.upper_clips=[empty_upper() for _ in range(3)]
        self.pair=(self.body,self.clips,None)

    def test_tag_motion_alone_is_never_accepted(self):
        with self.assertRaisesRegex(ValueError,'no renderable geometry'):
            compile_tag_only_pair(self.upper,self.upper_clips)

    def test_real_pair_exports_no_fabricated_geometry_and_preserves_tags(self):
        data,ranges=compile_tag_only_pair(self.upper,self.upper_clips,paired_body=self.pair)
        out=load_model(data)
        self.assertFalse(out.surfaces); self.assertEqual(out.header[4:7],(6,2,0))
        self.assertEqual(out.tags,b''.join(c.tags for c in self.upper_clips))
        _,body_ranges=compile_clips(self.body,self.clips,required_tags=(b'tag_torso',))
        self.assertEqual(ranges,body_ranges)

    def test_ordinary_geometry_export_is_byte_identical(self):
        data,_=compile_clips(self.body,self.clips,required_tags=(b'tag_torso',))
        self.assertEqual(hashlib.sha256(data).hexdigest(),'95b149dc88aea416c63d841b375321136beecd679040d0572bcf0359f4c1620e')

    def test_pair_requires_real_body_geometry(self):
        with self.assertRaisesRegex(ValueError,'Paired body has no renderable geometry'):
            compile_tag_only_pair(self.upper,self.upper_clips,paired_body=(self.upper,self.upper_clips,None))

    def test_body_frame_counts_must_match(self):
        with self.assertRaisesRegex(ValueError,'Paired body clip frames'):
            compile_tag_only_pair(self.upper,[empty_upper(3),*self.upper_clips[1:]],paired_body=self.pair)

    def test_duplicate_or_static_body_motion_is_rejected(self):
        for clips in ([self.clips[0]]*3,[self.body]*3):
            with self.assertRaisesRegex(ValueError,'duplicate|no animated geometry'):
                compile_tag_only_pair(self.upper,self.upper_clips,paired_body=(self.body,clips,None))

    def test_weapon_banks_must_be_paired(self):
        with self.assertRaisesRegex(ValueError,'weapon banks'):
            compile_tag_only_pair(self.upper,self.upper_clips,gauntlet_clips=self.upper_clips,paired_body=self.pair)
        data,_=compile_tag_only_pair(self.upper,self.upper_clips,gauntlet_clips=self.upper_clips,
                             paired_body=(self.body,self.clips,self.clips))
        self.assertEqual(load_model(data).header[4],12)

    def test_invalid_upper_transforms_are_rejected(self):
        with self.assertRaisesRegex(ValueError,'invalid attachment transform'):
            compile_tag_only_pair(self.upper,[empty_upper(bad=True),*self.upper_clips[1:]],paired_body=self.pair)

    def test_pair_is_not_silently_ignored_for_segmented_models(self):
        with self.assertRaisesRegex(ValueError,'does not use a renderable stock part'):
            compile_tag_only_pair(self.body,self.clips,paired_body=self.pair)

    def test_native_parts_are_unchanged(self):
        before=(self.upper.frames,self.upper.tags,self.body.frames,self.body.tags)
        compile_tag_only_pair(self.upper,self.upper_clips,paired_body=self.pair)
        self.assertEqual(before,(self.upper.frames,self.upper.tags,self.body.frames,self.body.tags))


if __name__=='__main__':unittest.main()
