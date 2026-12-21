# SPDX-License-Identifier: GPL-2.0-or-later
"""Assemble original-rig OA body companions through the existing compilers.

Offline only, no original models embedded. Retains the native tag-only upper,
all unchanged atlas gestures, and only available original/HQ LODs. Input
receipts and hidden legacy body clips must match their exact source assets.
"""
from argparse import ArgumentParser
from contextlib import ExitStack
from hashlib import sha256
from pathlib import Path
from zipfile import ZipFile,ZipInfo,ZIP_DEFLATED
import json,os,tempfile,zlib,sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from prepare_hq_models import HEADER,load_model,require
from prepare_integrated_taunts import HEADER as ATLAS_HEADER,ENTRY,pack_pose
from prepare_taunt_model import CLIPS
from md3_clips import extract_clip
from tag_only_taunt_pair import compile_tag_only_pair
from update_integrated_taunts import replace_gesture


def held_tags(stock,frame,count):
    part=extract_clip(stock,frame,1);header=list(part.header);header[4]=count
    frames=part.frames*count;tags=part.tags*count
    header[8]=HEADER.size;header[9]=header[8]+len(frames)
    header[10]=header[9]+len(tags);header[11]=header[10]
    return load_model(HEADER.pack(*header)+frames+tags)


def assemble(args):
    require(sha256((args.assets/'baseoa/pak6-patch088.pk3').read_bytes()).hexdigest()==
            'a4c3827c7e7e0d7572240d67026e6045db9263bc6c2ca31a704ae96d8516419c','Wrong original free OA archive')
    root='models/players/'+args.model+'/'
    with ExitStack() as stack:
        index={}
        for folder in ('baseoa','openvamparena'):
            for path in sorted((args.assets/folder).glob('*.pk3'),key=lambda p:p.name.casefold()):
                archive=stack.enter_context(ZipFile(path))
                for entry in archive.infolist():
                    name=entry.filename.casefold()
                    if name.startswith(root) and (name.endswith(('.md3','.ovat')) or name==root+'animation.cfg'):
                        index[name]=(archive,entry)
        def read(name):
            archive,entry=index[root+name]
            require(0<entry.file_size<=64*1024*1024,'Source asset exceeds existing byte budget')
            with archive.open(entry) as stream:data=stream.read(64*1024*1024+1)
            require(len(data)==entry.file_size,'Truncated source asset')
            return data
        lower_raw=read('lower.md3');lower=load_model(lower_raw)
        upper_raw=read('upper.md3');upper=load_model(upper_raw)
        require(not upper.surfaces,'Only the actual integrated/tag-only model layout is supported')
        cfg=read('animation.cfg').decode('ascii');rows=[]
        for line in cfg.splitlines():
            parts=line.split('//')[0].split()
            if len(parts)>=4 and all(v.lstrip('-').isdigit() for v in parts[:4]):rows.append(tuple(map(int,parts[:4])))
        require(len(rows)>=25,'Missing original animation definitions')
        idle=rows[22][0]-rows[13][0]+rows[6][0]
        off=json.loads((args.offensive/'RESULT.json').read_bytes())
        dance=json.loads((args.dance/'RESULT.json').read_bytes())
        offhq=json.loads((args.offensive_hq/'RESULT.json').read_bytes())
        dancehq=json.loads((args.dance_hq/'RESULT.json').read_bytes())
        require(off['mechanical_status']=='PASS' and not off['failed_pose_files'] and
                off['stock_sha256']==sha256(lower_raw).hexdigest(),'Unqualified original Offensive')
        require(dance['model']==args.model and dance['lower_native_frame']==idle and
                dance['audit']['mechanical_deformation']=='PASS','Unqualified original Dance')
        for receipt,kind in ((offhq,'offensive'),(dancehq,'dance')):
            require(receipt['model']==args.model and receipt['kind']==kind and
                    receipt['mechanical_status']=='PASS' and not receipt['failures'] and
                    receipt['source_stock_sha256']==sha256(lower_raw).hexdigest(),'Unqualified HQ source')
        atlas=read('lower.ovat');header=ATLAS_HEADER.unpack_from(atlas)
        require(header[0]==b'OVAT' and header[1]==1 and 3<=header[5]<=64 and
                0<header[8]<=4096 and 0<header[9]<=512*1024,'Invalid legacy atlas dimensions')
        begin=ATLAS_HEADER.size+4*header[7]
        require(begin>=ATLAS_HEADER.size and begin+ENTRY.size*header[8]<=len(atlas),'Invalid legacy atlas index')
        blocks={}
        for i in range(header[8]):
            frame,kind,offset,size=ENTRY.unpack_from(atlas,begin+i*ENTRY.size)
            require(offset>=begin+ENTRY.size*header[8] and 0<size<=len(atlas)-offset,'Invalid legacy atlas span')
            if frame==idle:
                decoder=zlib.decompressobj(-15);raw=decoder.decompress(atlas[offset:offset+size],header[9]+1)
                require(len(raw)==header[9] and decoder.eof and not decoder.unconsumed_tail and
                        not decoder.unused_data and kind not in blocks,'Invalid bounded legacy atlas block')
                blocks[kind]=raw
        legacy={};bodies={}
        for kind,name in ((1,'defensive'),(3,'mockery')):
            raw=(args.legacy/f'frame-{idle:03d}-{name}.md3').read_bytes()
            bodies[name]=load_model(raw)
            require(bytes(pack_pose(lower,idle,bodies[name],header[5]))==blocks[kind],'Legacy body does not match actual original atlas')
            legacy[name]=sha256(raw).hexdigest()
        raw_off=(args.offensive/f'frame-{idle:03d}-offensive.md3').read_bytes()
        require(sha256(raw_off).hexdigest()==off['poses'][str(idle)]['variants']['']['sha256'],'Offensive receipt mismatch')
        bodies['offensive']=load_model(raw_off)
        raw_dance=(args.dance/'lower_dance.md3').read_bytes()
        require(sha256(raw_dance).hexdigest()==dance['files']['lower_dance.md3'],'Dance receipt mismatch')
        bodies['dance']=load_model(raw_dance);banks=[]
        for stance,suffix in ((11,''),(12,'_gauntlet')):
            clips=[]
            for name in CLIPS:
                if name=='dance':
                    raw=(args.dance/('upper_dance'+suffix+'.md3')).read_bytes()
                    require(sha256(raw).hexdigest()==dance['files']['upper_dance'+suffix+'.md3'],'Upper Dance receipt mismatch')
                    clips.append(load_model(raw))
                else:clips.append(held_tags(upper,rows[stance][0],bodies[name].header[4]))
            banks.append(clips)
        body=[bodies[name] for name in CLIPS]
        data,ranges=compile_tag_only_pair(upper,banks[0],gauntlet_clips=banks[1],paired_body=(lower,body,body))
        entries={root+'upper_taunt.md3':data,root+'upper_taunt.cfg':('OVA_TAUNT_7\n'+''.join(
            f"{n} {ranges[n]['first']} {ranges[n]['count']} {25 if n=='dance' else 90}\n" for n in CLIPS)).encode()}
        atlas_reports={};variants=[]
        for suffix in ('','_1','_2','_hq'):
            stem='lower'+suffix
            if root+stem+'.md3' not in index:
                require(suffix in ('_1','_2'),'Required primary/HQ source is missing')
                continue
            stock=read(stem+'.md3');source=args.offensive_hq if suffix=='_hq' else args.offensive
            replacements={}
            for frame,info in off['poses'].items():
                name=f'frame-{int(frame):03d}-offensive{suffix}.md3';raw=(source/name).read_bytes()
                digest=offhq['poses'][frame]['sha256'] if suffix=='_hq' else info['variants'][suffix]['sha256']
                require(sha256(raw).hexdigest()==digest,'Offensive LOD receipt mismatch')
                replacements[int(frame)]=raw
            updated,report=replace_gesture(stock,read(stem+'.ovat'),replacements)
            entries[root+stem+'.ovat']=updated;atlas_reports[suffix]=report
            source=args.dance_hq if suffix=='_hq' else args.dance
            name='lower_dance'+suffix+'.md3';raw=(source/name).read_bytes()
            digest=next(iter(dancehq['poses'].values()))['sha256'] if suffix=='_hq' else dance['files'][name]
            require(sha256(raw).hexdigest()==digest,'Dance LOD receipt mismatch')
            require(load_model(raw).tags==bodies['dance'].tags,'Dance attachment changed between LODs')
            entries[root+name]=raw;variants.append(suffix)
    report={'model':args.model,'scope':'Original-rig OA integration candidate, mechanical checks only; artistic/runtime/platform acceptance separate',
            'standard_preservation':'No original MD3, skin, animation.cfg or legacy compressed gesture block replaced',
            'original_upper_sha256':sha256(upper_raw).hexdigest(),'original_lower_sha256':sha256(lower_raw).hexdigest(),
            'legacy_body_sha256':legacy,'variants':variants,'ranges':ranges,'atlas_updates':atlas_reports,
            'author_receipts_sha256':{name:sha256((folder/'RESULT.json').read_bytes()).hexdigest()
                for name,folder in (('offensive',args.offensive),('offensive_hq',args.offensive_hq),('dance',args.dance),('dance_hq',args.dance_hq))},
            'tool_sha256':{name:sha256(Path(__file__).with_name(name).read_bytes()).hexdigest()
                for name in ('package_integrated_rig_pair.py','update_integrated_taunts.py','tag_only_taunt_pair.py','prepare_taunt_model.py')},
            'entries':{name:sha256(raw).hexdigest() for name,raw in entries.items()}}
    entries['provenance/'+args.model+'-original-rig-pair.json']=(json.dumps(report,indent=2)+'\n').encode()
    return entries,report


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('--model',choices=('angelyss','neko'),required=True)
    for name in ('assets','offensive','offensive-hq','dance','dance-hq','legacy','output'):parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args();require(not args.output.exists(),'Output already exists')
    entries,report=assemble(args);args.output.parent.mkdir(parents=True,exist_ok=True)
    fd,temp=tempfile.mkstemp(dir=args.output.parent,prefix='.ova-rig-pair-');os.close(fd)
    try:
        with ZipFile(temp,'w',compression=ZIP_DEFLATED,compresslevel=9) as archive:
            for name,raw in sorted(entries.items()):
                info=ZipInfo(name,(2026,11,20,0,0,0));info.compress_type=ZIP_DEFLATED;info.external_attr=0o644<<16
                archive.writestr(info,raw)
        with ZipFile(temp) as archive:require(archive.testzip() is None,'Final package CRC failed')
        os.link(temp,args.output)
    finally:Path(temp).unlink()
    report.update(bytes=args.output.stat().st_size,sha256=sha256(args.output.read_bytes()).hexdigest())
    args.output.with_suffix('.json').write_bytes((json.dumps(report,indent=2)+'\n').encode());print(json.dumps({'output':str(args.output),'bytes':report['bytes'],'sha256':report['sha256']}))


if __name__=='__main__':main()
