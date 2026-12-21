# SPDX-License-Identifier: GPL-2.0-or-later
import sys, struct, unittest, zlib, tempfile, subprocess, json, hashlib
from pathlib import Path
sys.path[:0]=[str(Path(__file__).resolve().parent),str(Path(__file__).resolve().parents[2]/'tools/ova')]
from test_audit_md3_motion import fixture
from prepare_hq_models import HEADER as MD3_HEADER
from prepare_integrated_taunts import HEADER,ENTRY,pack_pose,stock_fingerprint
from prepare_player_lods import Atlas
from update_integrated_taunts import replace_gesture


def packed(model):return MD3_HEADER.pack(*model.header)+model.frames+model.tags+b''.join(s[1] for s in model.surfaces)


class AtlasReplacementTests(unittest.TestCase):
    def setUp(self):
        rest=((0,0,0),(3,0,0),(0,4,0));self.stock=fixture([rest,rest]);self.data=packed(self.stock)
        self.old=fixture([rest,tuple((x+1,y,z) for x,y,z in rest),rest])
        self.new=fixture([rest,tuple((x+2,y,z) for x,y,z in rest),rest])
        blobs=[zlib.compress(pack_pose(self.stock,frame,self.old,3),6,wbits=-15) for frame in range(2) for kind in range(4)]
        self.payload=HEADER.size+4+8*ENTRY.size;offset=self.payload;index=[]
        for i,blob in enumerate(blobs):index.append(ENTRY.pack(i//4,i%4,offset,len(blob)));offset+=len(blob)
        self.atlas=HEADER.pack(b'OVAT',1,len(self.data),stock_fingerprint(self.data),2,3,90,1,8,72,-1,-1,-1,5,5,1)+struct.pack('<I',3)+b''.join(index)+b''.join(blobs)
        self.replacements={i:packed(self.new) for i in range(2)}

    def blocks(self,data):
        return [data[o:o+n] for _,_,o,n in (ENTRY.unpack_from(data,HEADER.size+4+i*ENTRY.size) for i in range(8))]

    def test_replaces_requested_gesture_and_preserves_other_payloads_exactly(self):
        data,receipt=replace_gesture(self.data,self.atlas,self.replacements)
        old,new=self.blocks(self.atlas),self.blocks(data)
        for i,(a,b) in enumerate(zip(old,new)):
            self.assertEqual(a,b) if i%4 else self.assertNotEqual(a,b)
        self.assertEqual(receipt['unchanged_compressed_blocks'],6)
        for frame in range(2):self.assertEqual(zlib.decompress(new[frame*4],-15),pack_pose(self.stock,frame,self.new,3))

    def test_independent_offensive_timing_preserves_legacy_blocks(self):
        rest=((0,0,0),(3,0,0),(0,4,0))
        pose=fixture([rest,tuple((x+2,y,z) for x,y,z in rest),rest,rest])
        replacements={frame:packed(pose) for frame in range(2)}
        data,report=replace_gesture(self.data,self.atlas,replacements,cadence=(4,50))
        self.assertEqual(report['format'],3)
        self.assertEqual(HEADER.unpack_from(data)[5:7],(3,90))
        self.assertEqual(struct.unpack_from('<II',data,HEADER.size+4),(4,50))
        old=self.blocks(self.atlas)
        for i in range(8):
            frame,kind,offset,size=ENTRY.unpack_from(data,HEADER.size+12+i*ENTRY.size)
            payload=data[offset:offset+size]
            if kind:
                self.assertEqual(payload,old[i])
            else:
                self.assertEqual(zlib.decompress(payload,-15),pack_pose(self.stock,frame,pose,4))

    def test_lod_atlas_preserves_independent_cadence_and_every_gesture(self):
        rest = ((0, 0, 0), (3, 0, 0), (0, 4, 0))
        pose = fixture([rest, tuple((x+2, y, z) for x, y, z in rest), rest, rest])
        data, _ = replace_gesture(self.data, self.atlas, dict.fromkeys(range(2), packed(pose)), cadence=(4, 50))
        atlas = Atlas(self.data, data, self.stock)
        self.assertEqual(atlas.pose_samples(0), 2)
        self.assertEqual(atlas.pose_samples(3), 1)
        self.assertEqual(atlas.animated_vertices(), [{0, 1, 2}])
        projected = atlas.project(self.data, [(range(3), None)])
        self.assertEqual(projected, data)

    def test_rejects_missing_or_extra_source_frames(self):
        for rows in ({0:packed(self.new)},{**self.replacements,2:packed(self.new)}):
            with self.assertRaises(ValueError):replace_gesture(self.data,self.atlas,rows)

    def test_rejects_wrong_stock_and_overlapping_or_truncated_input(self):
        wrong=bytearray(self.atlas);wrong[12]^=1
        overlap=bytearray(self.atlas);struct.pack_into('<I',overlap,HEADER.size+4+8,self.payload-1)
        for data in (wrong,overlap,self.atlas[:-1],self.atlas+b'extra'):
            with self.assertRaises(ValueError):replace_gesture(self.data,data,self.replacements)

    def test_rejects_nonfinite_bounds_and_excess_decoded_output(self):
        bad=bytearray(self.atlas);struct.pack_into('<f',bad,40,float('nan'))
        with self.assertRaises(ValueError):replace_gesture(self.data,bad,self.replacements)
        big=zlib.compress(b'X'*100000,6,wbits=-15);entry=ENTRY.pack(0,0,self.payload,len(big))
        data=bytearray(self.atlas);data[HEADER.size+4:HEADER.size+4+ENTRY.size]=entry
        data=bytes(data[:self.payload])+big
        with self.assertRaises(ValueError):replace_gesture(self.data,data,self.replacements)

    def test_actual_isolated_cli_writes_new_output_and_preserves_existing_files(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);stock=root/'original.md3';atlas=root/'original.ovat';poses=root/'poses';poses.mkdir();output=root/'updated.ovat'
            stock.write_bytes(self.data);atlas.write_bytes(self.atlas);rows={}
            for frame,raw in self.replacements.items():
                (poses/f'frame-{frame:03d}-offensive.md3').write_bytes(raw)
                rows[str(frame)]={'variants':{'':{'sha256':hashlib.sha256(raw).hexdigest(),'audit':{'mechanical_deformation':'PASS'}}}}
            (poses/'RESULT.json').write_bytes(json.dumps({'leg_motion':'stock','poses':rows}).encode())
            tool=Path(__file__).resolve().parents[2]/'tools/ova/update_integrated_taunts.py'
            command=[sys.executable,'-I','-B',str(tool),str(stock),str(atlas),str(poses),str(output)]
            first=subprocess.run(command,capture_output=True,text=True)
            self.assertEqual(first.returncode,0,first.stderr)
            expected,_=replace_gesture(self.data,self.atlas,self.replacements)
            self.assertEqual(output.read_bytes(),expected)
            again=subprocess.run(command,capture_output=True,text=True)
            self.assertNotEqual(again.returncode,0)
            self.assertEqual(output.read_bytes(),expected);self.assertEqual(stock.read_bytes(),self.data);self.assertEqual(atlas.read_bytes(),self.atlas)
            self.assertFalse(list(root.glob('.ova-gait-replace-*')))

    def test_rejects_different_pose_topology(self):
        bad=packed(fixture([((0,0,0),(3,0,0),(0,4,0))]*3,face=(0,2,1)))
        with self.assertRaises(ValueError):replace_gesture(self.data,self.atlas,{0:bad,1:bad})


if __name__=='__main__':unittest.main()
