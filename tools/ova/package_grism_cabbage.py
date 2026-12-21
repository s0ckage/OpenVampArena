# SPDX-License-Identifier: GPL-2.0-or-later
"""Assemble free Grism companions through existing MD3/HQ/taunt exporters.

Run with the existing Python3.11+ asset-tool interpreter after Blender authoring.
No source installation is modified. A complete new archive is published atomically.
"""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path
from tempfile import NamedTemporaryFile
from zipfile import ZipFile,ZIP_DEFLATED
import ast,json,math,os,sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from prepare_hq_models import HEADER,load_model,require,write_entry
from prepare_taunt_model import CLIPS,compile_clips
from prepare_local_hq import generate

MAX_MODEL_BYTES=64*1024*1024
RIG_SHA256='c377d401990d3d6ce51b0a45426dd3e728a1d99e6c58d002b64ec77eca98c78d'

def raw(model):
    return HEADER.pack(*model.header)+model.frames+model.tags+b''.join(s[1] for s in model.surfaces)

def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('authored',type=Path);parser.add_argument('output',type=Path)
    args=parser.parse_args()
    require(not args.output.exists(),'Use a fresh output archive')
    entries={};reports={};common_ranges=None
    generator=Path(__file__).with_name('author_grism_cabbage.py')
    generator_sha=sha256(generator.read_bytes()).hexdigest()
    parsed=ast.parse(generator.read_text())
    stock=next(ast.literal_eval(n.value) for n in parsed.body if isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='STOCK_MESH_SHA256' for t in n.targets))
    for suffix in ('','_1','_2'):
        folder=args.authored/(suffix or 'primary')
        with (folder/'AUTHORING.json').open('rb') as stream:metadata=stream.read(1024*1024+1)
        require(len(metadata)<=1024*1024,'Authoring metadata exceeds bounds')
        report=json.loads(metadata)
        require(report.get('provider')=='OpenArena' and report.get('model')=='sarge','Only original free OA Grism input is accepted')
        require(report.get('rig_sha256')==RIG_SHA256 and report.get('generator_sha256')==generator_sha,'Authoring provenance does not match this source')
        require(report.get('lod')==(suffix or 'primary'),'Original LOD mismatch')
        require(report.get('source_meshes_sha256')=={part:stock['models/players/sarge/'+part+suffix+'.md3'] for part in ('upper','lower')},'Original mesh provenance mismatch')
        require(report.get('source_rig_unchanged') is True,'Original source rig was not preserved')
        require(report.get('lower_audit',{}).get('mechanical_deformation')=='PASS' and
                all(report.get('upper_audits',{}).get(str(bank),{}).get(clip,{}).get('mechanical_deformation')=='PASS'
                    for bank in (0,1) for clip in ('offensive','dance')),'Failed source deformation audit')
        errors=report.get('sole_error_units',{})
        require(set(errors)=={'R','L'} and all(type(v) in (int,float) and math.isfinite(v) and 0<=v<=1/64 for v in errors.values()),'Failed actual sole contact check')
        error=report.get('limb_length_max_error')
        require(type(error) in (int,float) and math.isfinite(error) and 0<=error<.0001,'Invalid fixed-limb proof')

        models={}
        names=[f'upper_{clip}_{bank}.md3' for bank in (0,1) for clip in CLIPS]+['lower_dance.md3']
        for name in names:
            with (folder/name).open('rb') as stream:payload=stream.read(MAX_MODEL_BYTES+1)
            require(len(payload)<=MAX_MODEL_BYTES,'Authored model exceeds bounds')
            require(sha256(payload).hexdigest()==report['files'][name],'Authored input integrity failed: '+name)
            model=load_model(payload)
            require(model.header[4]==(160 if 'dance' in name else 45),'Clip frame count mismatch')
            models[name]=model
        compiled,ranges=compile_clips(models['upper_offensive_0.md3'],
            [models['upper_'+name+'_0.md3'] for name in CLIPS],
            gauntlet_clips=[models['upper_'+name+'_1.md3'] for name in CLIPS])
        layout={name:{key:row[key] for key in ('first','count')} for name,row in ranges.items()}
        require(common_ranges is None or common_ranges==layout,'Original LOD animation ranges diverged')
        common_ranges=layout
        report['compiled_ranges']=ranges
        prefix='models/players/sarge/'
        lower=raw(models['lower_dance.md3'])
        entries[prefix+'upper_taunt'+suffix+'.md3']=compiled
        entries[prefix+'lower_dance'+suffix+'.md3']=lower
        if not suffix:
            _,entries[prefix+'upper_taunt_hq.md3']=generate(compiled)
            _,entries[prefix+'lower_dance_hq.md3']=generate(lower)
        reports[suffix or 'primary']=report
    entries['models/players/sarge/upper_taunt.cfg']=('OVA_TAUNT_7\n'+''.join(
        f"{name} {common_ranges[name]['first']} {common_ranges[name]['count']} {25 if name=='dance' else 50}\n" for name in CLIPS)).encode('ascii')
    provenance={'provider':'OpenArena','model':'sarge','format':'Existing OVA_TAUNT_7, shared Dance lower plus two weapon banks',
        'compiled_ranges':common_ranges,'original_lods':reports,
        'packager_inputs_sha256':{name:sha256(Path(__file__).with_name(name).read_bytes()).hexdigest() for name in (
            'package_grism_cabbage.py','prepare_hq_models.py','prepare_taunt_model.py','prepare_local_hq.py')},
        'members_sha256':{name:sha256(data).hexdigest() for name,data in entries.items()},
        'acceptance':'Export and integrity only; actual renderers, multiplayer, visual quality and platforms require separate evidence'}
    entries['ova/taunts/grism-cabbage-source.json']=(json.dumps(provenance,indent=2)+'\n').encode()
    args.output.parent.mkdir(parents=True,exist_ok=True)
    with NamedTemporaryFile(dir=args.output.parent,prefix='.'+args.output.name+'.pending-',suffix='.tmp',delete=False) as stream:
        pending=Path(stream.name)
    require(pending.parent.resolve()==args.output.parent.resolve(),'Pending output escaped destination')
    try:
        with ZipFile(pending,'w',compression=ZIP_DEFLATED) as archive:
            for name,data in sorted(entries.items()):write_entry(archive,name,data)
        with ZipFile(pending) as archive:require(archive.testzip() is None,'Package CRC failed')
        os.link(pending,args.output)
    finally:pending.unlink(missing_ok=True)
    print(json.dumps({'output':str(args.output),'bytes':args.output.stat().st_size,'sha256':sha256(args.output.read_bytes()).hexdigest(),
                      'members':provenance['members_sha256'],'acceptance':provenance['acceptance']},indent=2))

if __name__=='__main__':main()
