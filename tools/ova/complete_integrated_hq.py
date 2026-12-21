# SPDX-License-Identifier: GPL-2.0-or-later
"""Complete integrated OA clips through the existing sparse HQ generator.

Run with the already provided Python3.11+ packaging runtime, after Blender.
No changes to the QL generator/cache recipe and no pose-nearest rebinding.
"""
from pathlib import Path
from hashlib import sha256
from functools import lru_cache
import sys,json
from zipfile import ZipFile
sys.path.insert(0,str(Path(__file__).resolve().parent))
from prepare_local_hq import generate
from prepare_hq_models import load_model,require
from prepare_taunt_model import surface_sections,validate_clip_frames
from author_oa_taunt_model import VERTEX,TAG
from audit_md3_motion import audit


@lru_cache(maxsize=4)
def original_hq(stock_raw):
    return generate(stock_raw,sparse=True)[1]


def compile_hq_clip(stock_raw,stock_hq_raw,clip_raw,source_frame):
    require(original_hq(stock_raw)==stock_hq_raw,'Original HQ identity does not match actual sparse generator')
    stock=load_model(stock_hq_raw);clip=load_model(clip_raw)
    require(type(source_frame) is int and 0<=source_frame<stock.header[4],'Invalid original HQ source frame')
    _,data=generate(clip_raw,sparse=True);candidate=load_model(data)
    require(candidate.header[4]==clip.header[4] and len(candidate.surfaces)==len(stock.surfaces),'HQ clip dimensions changed')
    validate_clip_frames(candidate,'generated HQ clip')
    stride=stock.header[5]*TAG.size;tag=stock.tags[source_frame*stride:(source_frame+1)*stride]
    require(candidate.tags.startswith(tag) and candidate.tags.endswith(tag),'HQ attachment endpoints changed')
    for a,b in zip(stock.surfaces,candidate.surfaces):
        before,after=surface_sections(a),surface_sections(b)
        require(before[:3]==after[:3] and before[4]==after[4],'HQ topology, UV or materials changed')
        step=a[0][5]*VERTEX.size;endpoint=before[3][source_frame*step:(source_frame+1)*step]
        require(after[3].startswith(endpoint) and after[3].endswith(endpoint),'HQ vertex/normal endpoints changed')
    return data,audit(stock,candidate,0,stock.header[4])


def main():
    from argparse import ArgumentParser
    from contextlib import ExitStack
    from prepare_hq_models import index_base
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('assets',type=Path);parser.add_argument('export',type=Path);parser.add_argument('output',type=Path)
    parser.add_argument('--model',choices=('angelyss','neko'),required=True)
    parser.add_argument('--kind',choices=('offensive','dance'),required=True)
    args=parser.parse_args();receipt=json.loads((args.export/'RESULT.json').read_bytes())
    original=args.assets/'baseoa/pak6-patch088.pk3'
    require(sha256(original.read_bytes()).hexdigest()=='a4c3827c7e7e0d7572240d67026e6045db9263bc6c2ca31a704ae96d8516419c','Wrong original OA archive')
    with ZipFile(original) as source:stock=source.read(f'models/players/{args.model}/lower.md3')
    with ExitStack() as stack:
        index=index_base(stack,args.assets,'openarena');archive,entry=index[f'models/players/{args.model}/lower_hq.md3'];hq=archive.read(entry)
    require(original_hq(stock)==hq,'Existing HQ source provenance mismatch')
    if args.kind=='offensive':
        require(receipt.get('mechanical_status')=='PASS' and receipt['stock_sha256']==sha256(stock).hexdigest(),'Original pose stage not qualified')
        jobs=[(int(frame),f'frame-{int(frame):03d}-offensive.md3',row['variants']['']['sha256']) for frame,row in receipt['poses'].items()]
    else:
        require(receipt['model']==args.model and receipt['audit']['mechanical_deformation']=='PASS','Original Dance not qualified')
        jobs=[(receipt['lower_native_frame'],'lower_dance.md3',receipt['files']['lower_dance.md3'])]
    args.output.mkdir(parents=True,exist_ok=False);results={};failures=[]
    for completed,(frame,name,digest) in enumerate(jobs,1):
        raw=(args.export/name).read_bytes();require(sha256(raw).hexdigest()==digest,'Original export receipt mismatch')
        data,check=compile_hq_clip(stock,hq,raw,frame);filename=Path(name).stem+'_hq.md3'
        with (args.output/filename).open('xb') as output:output.write(data)
        results[str(frame)]={'file':filename,'sha256':sha256(data).hexdigest(),'audit':check}
        if check['mechanical_deformation']!='PASS':failures.append(filename)
        print('INTEGRATED_HQ',completed,'of',len(jobs),'source_frame',frame,flush=True)
    result={'scope':'Actual existing sparse HQ generator, original full-stock HQ byte-verified, endpoint/topology/normal and unchanged mechanical checks; not artistic or runtime acceptance',
            'model':args.model,'kind':args.kind,'source_stock_sha256':sha256(stock).hexdigest(),'original_hq_sha256':sha256(hq).hexdigest(),
            'author_receipt_sha256':sha256((args.export/'RESULT.json').read_bytes()).hexdigest(),'generator_sha256':sha256(Path(__file__).read_bytes()).hexdigest(),
            'shared_generator_sha256':sha256(Path(__file__).with_name('prepare_local_hq.py').read_bytes()).hexdigest(),
            'mechanical_status':'FAIL' if failures else 'PASS','failures':failures,'poses':results}
    (args.output/'RESULT.json').write_bytes((json.dumps(result,indent=2)+'\n').encode())
    require(not failures,'HQ mechanical audit failed: '+', '.join(failures))


if __name__=='__main__':main()
