# SPDX-License-Identifier: GPL-2.0-or-later
"""Independently decode native MD3 sole trajectories from OA rig receipts.

This checks actual quantized vertices, not only the author's IK targets.
Foot-region anatomy, artistic quality and runtime acceptance remain separate.
"""
from argparse import ArgumentParser
from pathlib import Path
from hashlib import sha256
from zipfile import ZipFile
import json,math,os,re,sys,tempfile
sys.path.insert(0,str(Path(__file__).resolve().parent))
from prepare_hq_models import load_model,require
from prepare_taunt_model import surface_sections
from author_oa_taunt_model import VERTEX


def verify(original,authored,report):
    require(sha256(original).hexdigest()==report['source_mesh_sha256']['lower'],'Wrong original lower source')
    require(sha256(authored).hexdigest()==report['files']['lower_dance.md3'],'Wrong actual authored lower')
    stock=load_model(original);clip=load_model(authored)
    require(len(stock.surfaces)==len(clip.surfaces),'Source surface count changed')
    require(len(report['contacts'])==clip.header[4],'Actual clip/trajectory dimensions differ')
    frame=report['source_frames']['lower'];require(type(frame) is int and 0<=frame<stock.header[4],'Invalid original frame')
    source=[];streams=[];strides=[]
    for a,b in zip(stock.surfaces,clip.surfaces,strict=True):
        before,after=surface_sections(a),surface_sections(b)
        require(before[:3]==after[:3] and before[4]==after[4],'Original topology, UV or material changed')
        stride=a[0][5]*VERTEX.size;strides.append(stride);streams.append(after[3])
        source.append(list(VERTEX.iter_unpack(before[3][frame*stride:(frame+1)*stride])))
    require('foot_regions' in report,'Receipt lacks explicit original-weight foot regions')
    roles=set(report['foot_regions']);require(roles=={'L','R'} or (roles=={'support'} and report.get('model')=='merman' and report.get('support_type')=='original jointed tail') or (roles=={f'leg{i:02}' for i in range(1,9)} and report.get('model')=='arachna' and report.get('support_type')=='original eight jointed spider legs'),'Missing explicit original support region')
    regions={side:[(0,i) if type(i) is int else (i['surface'],i['vertex']) for i in ids] for side,ids in report['foot_regions'].items()}
    require(all(ids and len(set(ids))==len(ids) for ids in regions.values()),'Empty/duplicate foot region')
    all_ids=[index for ids in regions.values() for index in ids];require(len(set(all_ids))==len(all_ids),'Overlapping original support regions')
    require(all(type(s) is int and type(v) is int and 0<=s<len(source) and 0<=v<len(source[s]) for ids in regions.values() for s,v in ids),'Out-of-range foot vertex')
    soles={side:min(source[s][v][2]/64 for s,v in ids) for side,ids in regions.items()};errors={s:[] for s in regions}
    for frame,contact in enumerate(report['contacts']):
        require(contact['frame']==frame,'Trajectory frame order changed')
        points=[list(VERTEX.iter_unpack(raw[frame*stride:(frame+1)*stride])) for raw,stride in zip(streams,strides,strict=True)]
        for side,ids in regions.items():
            offset=contact[side][2];require(type(offset) in (int,float) and math.isfinite(offset),'Invalid intended foot height')
            actual=min(points[s][v][2]/64 for s,v in ids);errors[side].append(actual-soles[side]-offset)
    maxima={side:max(map(abs,values)) for side,values in errors.items()}
    return {'scope':'Independent actual quantized MD3 decode; explicit author-provided original support regions. Flight offsets allowed and reported. Not artistic, anatomical-region or runtime acceptance.',
            'model':report['model'],'source_suffix':report.get('source_suffix',''),'frames':clip.header[4],
            'original_sha256':sha256(original).hexdigest(),'authored_sha256':sha256(authored).hexdigest(),
            'original_sole_z':soles,'maximum_error':maxima,'per_frame_errors':errors,
            'status':'PASS' if all(v<=1/64+1e-7 for v in maxima.values()) else 'FAIL'}


def main():
    p=ArgumentParser(description=__doc__)
    for name in ('assets','authored','output'):p.add_argument(name,type=Path)
    args=p.parse_args();require(not args.output.exists(),'Use a new result path')
    data=(args.authored/'AUTHORING.json').read_bytes();require(len(data)<=1024*1024,'Receipt exceeds byte budget');report=json.loads(data)
    require(report.get('provider')=='OpenArena' and re.fullmatch('[a-z0-9_]+',report['model']),'Expected original OA source receipt')
    suffix=report.get('source_suffix','');require(suffix in ('','_1','_2'),'Invalid original LOD')
    entry='models/players/'+report['model']+'/lower'+suffix+'.md3';original=None
    for folder in ('baseoa','openvamparena'):
        for path in sorted((args.assets/folder).glob('*.pk3'),key=lambda v:v.name.casefold()):
            with ZipFile(path) as archive:
                for info in archive.infolist():
                    if info.filename.casefold()==entry:
                        require(0<info.file_size<=64*1024*1024,'Source entry exceeds byte budget');original=archive.read(info)
    require(original is not None,'Original model missing');path=args.authored/'lower_dance.md3';require(path.stat().st_size<=64*1024*1024,'Authored clip exceeds byte budget')
    result=verify(original,path.read_bytes(),report);result['verifier_sha256']=sha256(Path(__file__).read_bytes()).hexdigest();args.output.parent.mkdir(parents=True,exist_ok=True)
    fd,temp=tempfile.mkstemp(dir=args.output.parent,prefix='.ova-sole-');os.close(fd)
    try:Path(temp).write_bytes((json.dumps(result,indent=2)+'\n').encode());os.link(temp,args.output)
    finally:Path(temp).unlink()
    print(json.dumps({k:result[k] for k in ('model','source_suffix','frames','maximum_error','status')}));require(result['status']=='PASS','Actual quantized sole trajectory differs; FAIL retained')


if __name__=='__main__':main()
