# SPDX-License-Identifier: GPL-2.0-or-later
"""Package original-source OA rig companions through existing MD3/HQ compilers."""
from pathlib import Path
from argparse import ArgumentParser
from contextlib import ExitStack
from hashlib import sha256
from zipfile import ZipFile,ZipInfo,ZIP_DEFLATED
import ast,json,os,sys,tempfile,re,math
sys.path.insert(0,str(Path(__file__).resolve().parent))
from prepare_hq_models import HEADER,load_model,require
from prepare_taunt_model import CLIPS,compile_clips,surface_sections,tag_names
from prepare_local_hq import generate
from md3_clips import extract_clip
from author_oa_taunt_model import VERTEX,TAG


def raw(model):return HEADER.pack(*model.header)+model.frames+model.tags+b''.join(s[1] for s in model.surfaces)


def endpoint_identity(original,clip,frame):
    require(len(original.surfaces)==len(clip.surfaces) and original.header[5]==clip.header[5],'Source dimensions differ')
    tag_size=original.header[5]*TAG.size;expected=original.tags[frame*tag_size:(frame+1)*tag_size]
    require(clip.tags.startswith(expected) and clip.tags.endswith(expected),'Native tag endpoints changed')
    for old,new in zip(original.surfaces,clip.surfaces):
        before,after=surface_sections(old),surface_sections(new)
        require(before[:3]==after[:3] and before[4]==after[4],'Native topology, UVs or material changed')
        size=old[0][5]*VERTEX.size;expected=before[3][frame*size:(frame+1)*size]
        require(after[3].startswith(expected) and after[3].endswith(expected),'Native vertex/normal endpoints changed')


def main():
    parser=ArgumentParser(description=__doc__)
    for name in ('assets','authored','output'):parser.add_argument(name,type=Path)
    parser.add_argument('--model',choices=('penguin','major','liz','kyonshi','merman','sergei','skelebot','tony','gargoyle','arachna'),default='penguin')
    parser.add_argument('--lod',choices=('primary','1','2'),default='primary')
    parser.add_argument('--retired-clips-to-offensive',action='store_true',help='Explicit Gargoyle P5/P6 compatibility: alias removed actions to current Offensive')
    args=parser.parse_args();lod_suffix='' if args.lod=='primary' else '_'+args.lod;require(args.model in ('kyonshi','merman','sergei','gargoyle','arachna') or not lod_suffix,'Original reduced LODs require a matched original source rig');require(not args.output.exists(),'Use a new output archive')
    require(not args.retired_clips_to_offensive or args.model=='gargoyle','Retired-slot remapping is allowed only for the verified Gargoyle P5/P6 mismatch')
    metadata=(args.authored/'AUTHORING.json').read_bytes();require(len(metadata)<=1024*1024,'Metadata exceeds byte budget')
    report=json.loads(metadata);require(report.get('source_suffix','')==lod_suffix,'Authored LOD does not match requested original source');require(report.get('provider')=='OpenArena' and report.get('model')==args.model,'Expected the requested free original-source OA model')
    author=Path(__file__).with_name('author_'+args.model+'_rig.py');tree=ast.parse(author.read_text(encoding='utf8'))
    expected_rig=next(ast.literal_eval(n.value) for n in tree.body if isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='RIG_SHA' for t in n.targets))
    require(report['source_rig_sha256']==expected_rig and report['source_unchanged'],'Original rig provenance failed')
    require(report['generator_sha256']==sha256(author.read_bytes()).hexdigest(),'Stale authoring generator')
    expected={'source_armature_clip.py','oa_integrated_rig.py','author_oa_integrated_taunts.py','md3_blender_rig.py','rigged_md3.py','rigid_motion.py','author_oa_taunt_model.py','prepare_hq_models.py','prepare_taunt_model.py','audit_md3_motion.py'}
    require(set(report['tools_sha256'])==expected and all(sha256(Path(__file__).with_name(n).read_bytes()).hexdigest()==digest for n,digest in report['tools_sha256'].items()),'Stale source-rig dependency')
    require(set(report['sole_errors'])==({f'leg{i:02}' for i in range(1,9)} if args.model=='arachna' else {'support'} if args.model=='merman' else {'L','R'}) and all(type(v) in (int,float) and math.isfinite(v) and 0<=v<=1/64 for v in report['sole_errors'].values()),'Original-skin foot contact failed')
    require(args.model!='merman' or report.get('support_type')=='original jointed tail','Original tail support provenance missing')
    require(args.model!='arachna' or report.get('support_type')=='original eight jointed spider legs','Original eight-leg support provenance missing')
    root='models/players/'+args.model+'/'
    with ExitStack() as stack:
        index={}
        for folder in ('baseoa','openvamparena'):
            for path in sorted((args.assets/folder).glob('*.pk3'),key=lambda p:p.name.casefold()):
                archive=stack.enter_context(ZipFile(path))
                for entry in archive.infolist():
                    if entry.filename.casefold().startswith(root):index[entry.filename.casefold()]=(archive,entry)
        def read(name):
            archive,entry=index[root+name];require(0<entry.file_size<=64*1024*1024,'Source entry exceeds byte budget')
            return archive.read(entry)
        originals={part:read(part+lod_suffix+'.md3') for part in ('lower','upper')}
        require({n:sha256(b).hexdigest() for n,b in originals.items()}==report['source_mesh_sha256'],'Source model provenance mismatch')
        sources={n:load_model(b) for n,b in originals.items()};models={}
        for name,digest in report['files'].items():
            require(name in ('upper_offensive.md3','upper_offensive_gauntlet.md3','upper_dance.md3','upper_dance_gauntlet.md3','lower_dance.md3'),'Unexpected authored file')
            data=(args.authored/name).read_bytes();require(len(data)<=64*1024*1024 and sha256(data).hexdigest()==digest,'Authored file integrity failed')
            require(report['audits'][name]['mechanical_deformation']=='PASS','Authored deformation check failed')
            models[name]=load_model(data);part='lower' if name.startswith('lower') else 'upper';key='upper_gauntlet' if 'gauntlet' in name else part
            endpoint_identity(sources[part],models[name],report['source_frames'][key])
        require(len(models)==5,'Incomplete original-rig export')
        old=load_model(read('upper_taunt'+lod_suffix+'.md3'));definition=read('upper_taunt.cfg');require(len(definition)<16000,'Legacy manifest exceeds budget')
        ranges={}
        for line in definition.decode('ascii').splitlines():
            fields=line.split()
            if fields and fields[0] in CLIPS:
                require(len(fields)==4 and fields[0] not in ranges and all(re.fullmatch('[0-9]+',v) for v in fields[1:]),'Invalid legacy clip definition')
                ranges[fields[0]]=tuple(map(int,fields[1:]))
        require(set(ranges)==set(CLIPS),'Incomplete legacy clips')
        legacy={name:extract_clip(old,*ranges[name][:2]) for name in ('defensive','mockery')}
        banks=[]
        for suffix in ('','_gauntlet'):
            banks.append([models['upper_'+name+suffix+'.md3'] if name in ('offensive','dance') else models['upper_offensive'+suffix+'.md3'] if args.retired_clips_to_offensive else legacy[name] for name in CLIPS])
        # Reduced Gargoyle LODs have no tags; Arachna has only tag_weapon.
        # All three engines interpolate attachments from md3[0]. Preserve
        # native reduced tables and require the complete primary source.
        required_tags=None
        if args.model in ('gargoyle','arachna') and lod_suffix:
            required_tags=() if args.model=='gargoyle' else (b'tag_weapon',)
            require(tag_names(sources['upper'])==required_tags, 'Unexpected original reduced attachment layout')
            require(set(tag_names(load_model(read('upper.md3'))))=={b'tag_head',b'tag_weapon'},
                    'Missing primary attachment source')
        compiled,newranges=compile_clips(sources['upper'],banks[0],gauntlet_clips=banks[1],required_tags=required_tags,retired_aliases={'defensive':'offensive','mockery':'offensive'} if args.retired_clips_to_offensive else None);lower=raw(models['lower_dance.md3'])
        for bank_number,bank in enumerate(banks):
            for name in legacy:
                key=name+('_gauntlet' if bank_number else '');expected=bank[CLIPS.index(name)]
                require(raw(extract_clip(load_model(compiled),newranges[key]['first'],newranges[key]['count']))==raw(expected),'Hidden compatibility clip changed')
        # The original standard/HQ topology is verified against the same
        # existing full generator; no new LOD scheme or source mutation.
        entries={root+'upper_taunt'+lod_suffix+'.md3':compiled,root+'lower_dance'+lod_suffix+'.md3':lower,
                 root+'upper_taunt.cfg':('OVA_TAUNT_7\n'+''.join(f"{n} {newranges[n]['first']} {newranges[n]['count']} {25 if n=='dance' else 90 if n=='offensive' or args.retired_clips_to_offensive else ranges[n][2]}\n" for n in CLIPS)).encode()}
        if not lod_suffix:
            for part in ('lower','upper'):require(generate(originals[part])[1]==read(part+'_hq.md3'),'Original full-HQ source identity mismatch')
            upper_hq=generate(compiled)[1];lower_hq=generate(lower)[1]
            for part,payload in (('upper',upper_hq),('lower',lower_hq)):
                hq=load_model(payload);origin=load_model(read(part+'_hq.md3'))
                for a,b in zip(origin.surfaces,hq.surfaces,strict=True):
                    before,after=surface_sections(a),surface_sections(b);require(before[:3]==after[:3] and before[4]==after[4],'HQ topology,UVs or materials differ')
            entries[root+'upper_taunt_hq.md3']=upper_hq;entries[root+'lower_dance_hq.md3']=lower_hq
    report.update(compiled_ranges=newranges,hidden_legacy_byte_preserved=not args.retired_clips_to_offensive,
                  retired_clip_aliases={n:'offensive' for n in legacy} if args.retired_clips_to_offensive else {},packager_sha256=sha256(Path(__file__).read_bytes()).hexdigest(),
                  legacy_clip_sha256={n:sha256(raw(m)).hexdigest() for n,m in legacy.items()},member_sha256={n:sha256(b).hexdigest() for n,b in entries.items()},
                  acceptance='Original-rig/hashes/mechanical/foot contact only; native platforms/renderers/multiplayer and artistic acceptance separate')
    entries['ova/taunts/'+args.model+'-original-rig'+lod_suffix+'.json']=(json.dumps(report,indent=2)+'\n').encode()
    args.output.parent.mkdir(parents=True,exist_ok=True);fd,temp=tempfile.mkstemp(dir=args.output.parent,prefix='.ova-penguin-rig-');os.close(fd)
    try:
        with ZipFile(temp,'w',compression=ZIP_DEFLATED,compresslevel=9) as archive:
            for name,data in sorted(entries.items()):
                info=ZipInfo(name,(2026,11,20,0,0,0));info.compress_type=ZIP_DEFLATED;info.external_attr=0o644<<16;archive.writestr(info,data)
        with ZipFile(temp) as archive:require(archive.testzip() is None,'Archive CRC failed')
        os.link(temp,args.output)
    finally:Path(temp).unlink()
    print(json.dumps({'output':str(args.output),'bytes':args.output.stat().st_size,'sha256':sha256(args.output.read_bytes()).hexdigest(),'members':report['member_sha256']}))


if __name__=='__main__':main()
