# SPDX-License-Identifier: GPL-2.0-or-later
from pathlib import Path
import sys
import unittest
sys.path[:0] = [str(Path(__file__).resolve().parent),
               str(Path(__file__).resolve().parents[2]/'tools/ova')]
from test_audit_md3_motion import fixture
from md3_clips import extract_clip
from prepare_taunt_model import surface_sections, FRAME_BYTES, TAG_BYTES
from prepare_hq_models import HEADER, POINT_BYTES


def raw(model):
    return HEADER.pack(*model.header)+model.frames+model.tags+b''.join(s[1] for s in model.surfaces)


class ClipPreservationTests(unittest.TestCase):
    def setUp(self):
        self.model = fixture([((n,0,0),(n+3,0,0),(n,4,0)) for n in range(6)])

    def test_approved_frames_normals_tags_and_topology_are_byte_preserved(self):
        clip = extract_clip(self.model, 1, 3)
        self.assertEqual(clip.header[4], 3)
        self.assertEqual(clip.frames, self.model.frames[FRAME_BYTES:4*FRAME_BYTES])
        stride = self.model.header[5]*TAG_BYTES
        self.assertEqual(clip.tags, self.model.tags[stride:4*stride])
        for old, new in zip(self.model.surfaces, clip.surfaces):
            a, b = surface_sections(old), surface_sections(new)
            self.assertEqual((a[:3],a[4]), (b[:3],b[4]))
            stride = old[0][5]*POINT_BYTES
            self.assertEqual(b[3],a[3][stride:4*stride])
        self.assertEqual(raw(extract_clip(clip,1,2)),raw(extract_clip(self.model,2,2)))

    def test_full_interval_roundtrips_and_last_frame_is_not_dropped(self):
        self.assertEqual(raw(extract_clip(self.model,0,6)),raw(self.model))
        last = extract_clip(self.model,5,1)
        self.assertEqual(last.frames,self.model.frames[5*FRAME_BYTES:])
        self.assertEqual(last.tags,self.model.tags[5*self.model.header[5]*TAG_BYTES:])

    def test_invalid_intervals_fail_without_mutating_source(self):
        original = raw(self.model)
        for start,count in ((-1,2),(0,0),(0,-1),(5,2),(6,1),(1.0,2),(0,True),(True,2),(0,10**18)):
            with self.assertRaises(ValueError):extract_clip(self.model,start,count)
        self.assertEqual(raw(self.model),original)

if __name__ == '__main__':unittest.main()
