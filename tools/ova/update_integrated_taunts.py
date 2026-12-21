# SPDX-License-Identifier: GPL-2.0-or-later
"""Replace one gesture in the existing lossless OVAT1 cache, offline only.

Other gestures retain their exact compressed payload bytes. Original stock
fingerprints, topology and runtime memory limits stay unchanged.
"""
from hashlib import sha256
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
import math, struct, zlib
from prepare_integrated_taunts import (HEADER, ENTRY, MAX_ARCHIVE, pack_pose,
                                       stock_fingerprint, check_stock)
from prepare_hq_models import load_model, require, FRAME_BYTES


def replace_gesture(stock_data, atlas_data, replacements, *, gesture=0, cadence=None):
    require(type(gesture) is int and 0<=gesture<4,'Invalid gesture index')
    require(HEADER.size<=len(atlas_data)<=MAX_ARCHIVE,'Invalid atlas length')
    stock=load_model(stock_data);check_stock(stock)
    header=list(HEADER.unpack_from(atlas_data));magic,version,size,fingerprint,frames,samples,interval,surfaces,count,block=header[:10]
    require(magic==b'OVAT' and version in (1,2,3,4),'Expected OVAT atlas')
    kinds = 4 if version in (1,3) else 3
    require(gesture < kinds, "Gesture missing from original atlas")
    require(size==len(stock_data) and fingerprint==stock_fingerprint(stock_data) and frames==stock.header[4],'Atlas/stock identity mismatch')
    require(3<=samples<=64 and 8<=interval<=200 and samples*interval<=2294,'Invalid atlas cadence')
    require(surfaces==len(stock.surfaces) and 0<count<=frames*kinds and count%kinds==0,'Invalid atlas dimensions')
    require(block==(samples-2)*(48+8*sum(s[0][5] for s in stock.surfaces)) and block<=512*1024,'Invalid decoded block budget')
    require(all(math.isfinite(x) for x in header[10:]) and all(-512<=header[10+i]<=header[13+i]<=512 for i in range(3)),'Invalid atlas bounds')
    counts=atlas_data[HEADER.size:HEADER.size+4*surfaces]
    require(counts==struct.pack('<'+'I'*surfaces,*(s[0][5] for s in stock.surfaces)),'Atlas surface counts differ from stock')
    start=HEADER.size+len(counts);extra=b""
    offensive_samples,offensive_interval=samples,interval
    stride=48+8*sum(s[0][5] for s in stock.surfaces)
    if version>=3:
        require(start+8<=len(atlas_data),'Missing Offensive cadence')
        extra=atlas_data[start:start+8];start+=8
        offensive_samples,offensive_interval=struct.unpack("<II",extra)
        require(3<=offensive_samples<=64 and 8<=offensive_interval<=200 and
                offensive_samples*offensive_interval<=2294,'Invalid original Offensive cadence')
    original_offensive_block=(offensive_samples-2)*stride
    require(original_offensive_block<=1024*1024,'Original Offensive exceeds runtime block budget')
    payload=start+ENTRY.size*count
    require(payload<=len(atlas_data),'Truncated atlas index')
    entries=[];offset=payload;previous=-1
    for i in range(count):
        frame,kind,where,length=ENTRY.unpack_from(atlas_data,start+i*ENTRY.size)
        require(frame<frames and kind==i%kinds and (frame>previous if not kind else frame==previous),'Invalid frame/gesture order')
        require(where==offset and length>0 and length<=len(atlas_data)-offset,'Invalid compressed span')
        compressed=atlas_data[offset:offset+length]
        size=original_offensive_block if kind==0 else block
        decoder=zlib.decompressobj(-15);decoded=decoder.decompress(compressed,size+1)
        require(len(decoded)==size and decoder.eof and not decoder.unconsumed_tail and not decoder.unused_data,'Invalid bounded compressed payload')
        entries.append((frame,kind,compressed));offset+=length;previous=frame
    require(offset==len(atlas_data),'Trailing atlas bytes')
    expected={frame for frame,kind,_ in entries if kind==gesture}
    require(set(replacements)==expected and all(type(frame) is int for frame in replacements),'Replacement poses do not cover exact atlas frames')
    if cadence is not None:
        require(gesture == 0, "Only Offensive has an independent cadence")
        offensive_samples, offensive_interval = cadence
        require(3 <= offensive_samples <= 64 and 8 <= offensive_interval <= 200 and
                offensive_samples*offensive_interval <= 2294, "Invalid Offensive cadence")
        if version<3:
            header[1] = version + 2
            payload += 8
        extra = struct.pack("<II", offensive_samples, offensive_interval)
    if gesture==0:
        samples=offensive_samples
        block=(samples-2)*stride
        require(block<=1024*1024,'Offensive exceeds runtime block budget')
    low,high=list(header[10:13]),list(header[13:16]);new=[];kept=[];changed=[]
    for frame,kind,compressed in entries:
        if kind==gesture:
            pose=load_model(replacements[frame]);raw=bytes(pack_pose(stock,frame,pose,samples))
            require(len(raw)==block,'Replacement block dimensions changed')
            compressed=zlib.compress(raw,6,wbits=-15);changed.append(frame)
            for i in range(0,len(pose.frames),FRAME_BYTES):
                bounds=struct.unpack_from('<6f',pose.frames,i)
                for axis in range(3):low[axis]=min(low[axis],bounds[axis]);high[axis]=max(high[axis],bounds[axis+3])
        else:kept.append(sha256(compressed).hexdigest())
        new.append((frame,kind,compressed))
    require(all(-512<=low[i]<=high[i]<=512 for i in range(3)),'Replacement bounds exceed runtime limit')
    header[10:]=low+high;offset=payload;index=[]
    for frame,kind,compressed in new:
        index.append(ENTRY.pack(frame,kind,offset,len(compressed)));offset+=len(compressed)
    require(offset<=MAX_ARCHIVE,'Updated atlas exceeds runtime limit')
    output=HEADER.pack(*header)+counts+extra+b''.join(index)+b''.join(row[2] for row in new)
    return output,{'format':header[1],'gesture':gesture,'replaced_frames':changed,'unchanged_compressed_blocks':len(kept),
                   'unchanged_compressed_sha256':kept,'original_sha256':sha256(atlas_data).hexdigest(),
                   'updated_sha256':sha256(output).hexdigest(),'bytes':len(output)}


def main():
    from argparse import ArgumentParser
    import json, os, tempfile
    from pathlib import Path
    from prepare_taunt_model import CLIPS
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('stock',type=Path);parser.add_argument('atlas',type=Path)
    parser.add_argument('poses',type=Path);parser.add_argument('output',type=Path)
    parser.add_argument('--lod',choices=('', '_1', '_2', '_hq'),default='')
    parser.add_argument('--gesture',choices=CLIPS,default='offensive')
    args=parser.parse_args();kind=CLIPS.index(args.gesture)
    receipt=json.loads((args.poses/'RESULT.json').read_bytes())
    require(receipt.get('leg_motion')=='stock','Generator receipt does not preserve native legs')
    replacements={}
    for frame,row in receipt['poses'].items():
        path=args.poses/f'frame-{int(frame):03d}-{args.gesture}{args.lod}.md3'
        raw=path.read_bytes()
        require(sha256(raw).hexdigest()==row['variants'][args.lod]['sha256'],'Pose generator receipt mismatch')
        require(row['variants'][args.lod]['audit']['mechanical_deformation']=='PASS','Pose deformation is not qualified')
        replacements[int(frame)]=raw
    result,report=replace_gesture(args.stock.read_bytes(),args.atlas.read_bytes(),replacements,gesture=kind)
    require(not args.output.exists(),'Output exists; preserve original and prior QA files')
    with tempfile.NamedTemporaryFile(dir=args.output.parent,prefix='.ova-gait-replace-',delete=False) as stream:
        pending=Path(stream.name)
        try:
            stream.write(result);stream.flush();os.fsync(stream.fileno());stream.close()
            os.link(pending,args.output)
        finally:
            stream.close();pending.unlink(missing_ok=True)
    print(json.dumps(report,indent=2))


if __name__=='__main__':main()
