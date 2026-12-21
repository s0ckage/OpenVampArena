# SPDX-License-Identifier: GPL-2.0-or-later
"""Assemble free OA native/HQ offensive companions from the existing per-model approved assignments."""
from pathlib import Path
from contextlib import ExitStack
import json,sys,hashlib,os,shutil
from zipfile import ZipFile
from argparse import ArgumentParser
from tempfile import TemporaryDirectory
from bake_articulated_motion import bake
from functools import partial
from prepare_hq_models import load_model,write_entry,require
from prepare_taunt_model import compile_clips,CLIPS,tag_names,surface_sections
from author_local_taunts import animation_starts

from md3_clips import extract_clip
from package_penguin_rig import raw,endpoint_identity
from package_offensive_gait import retained_vertices
from prepare_local_hq import generate
generate_original_hq=partial(generate, legacy_full=True)
from reduce_player_md3 import encode_model
from taunt_lod_transfer import transfer_lod
from repair_taunt_edges import constrain_edges
from audit_md3_motion import audit
from author_oa_taunt_model import TAG
from prepare_hq_models import HEADER
def reorder_tags(clip,stock):
    names=tag_names(stock);old=tag_names(clip)
    if old==names:return clip
    assert set(names)<=set(old)
    stride=len(old)*TAG.size
    blocks=b''.join(clip.tags[f*stride+old.index(tag)*TAG.size:f*stride+(old.index(tag)+1)*TAG.size] for f in range(clip.header[4]) for tag in names)
    h=list(clip.header);h[5]=len(names);h[10]=h[9]+len(blocks);h[11]=h[10]+sum(len(part[1]) for part in clip.surfaces)
    return load_model(HEADER.pack(*h)+clip.frames+blocks+b''.join(part[1] for part in clip.surfaces))

def package(assets, model, output, *, revised_arm=False):
        root=f'models/players/{model}/'
        work=Path(__file__).with_name('references')/'oa-taunt2'
        track=json.loads((work/(model+'.json')).read_bytes())
        receipts={}
        with ExitStack() as stack:
            index={}
            for folder in ('baseoa','openvamparena'):
                for filename in sorted((assets/folder).glob('*.pk3')):
                    if filename.name.startswith('zzzz_ova_motion_'):continue
                    z=stack.enter_context(ZipFile(filename))
                    for n in z.NameToInfo:
                        if root in n:index[n]=z
            def read(n):return index[n].read(n)
            starts=animation_starts(index[root+'animation.cfg'],root.rstrip('/'),12)
            cfg=read(root+'upper_taunt.cfg').decode().splitlines()
            version=next(l for l in cfg if l.startswith('OVA_TAUNT_'))
            ranges={l.split()[0]:tuple(map(int,l.split()[1:])) for l in cfg if l.split() and l.split()[0] in CLIPS}
            total=max(s+n for s,n,_ in ranges.values());tierlabels={}
            base_raw=read(root+'upper.md3')
            require(hashlib.sha256(base_raw).hexdigest()==track['stock_sha256'],'Unsupported OpenArena model '+model)
            base=load_model(base_raw)
            def author(parameters, stance):
                clip=bake(base,starts[stance],starts[6],starts[12]+1,parameters)
                require(hashlib.sha256(raw(clip)).hexdigest()==parameters['authored_sha256'],'Reference export changed: '+model)
                if revised_arm:
                    from taunt_arm_revision import revise_segmented
                    clip=bake(base,starts[stance],starts[6],starts[12]+1,
                              revise_segmented(parameters,model,base,starts[stance]))
                return clip
            primary=author(track,11)
            alternate=author(json.loads((work/(model+'-gauntlet.json')).read_bytes()),12) if version=='OVA_TAUNT_3' else None
            temp=Path(stack.enter_context(TemporaryDirectory(dir=output.parent)));candidate=temp/output.name
            with ZipFile(candidate,'w') as z:
                targets={k for k in index if k.endswith('.md3') and '/upper_taunt' in k}
                for suffix in ('_1','_2'):
                    if root+'upper'+suffix+'.md3' in index:
                        targets.add(root+'upper_taunt'+suffix+'.md3')
                for n in sorted(targets):
                    stock=load_model(read(n.replace('upper_taunt','upper')));old=load_model(read(n if n in index else root+'upper_taunt.md3'))
                    maps=retained_vertices(base,stock) if n.startswith('ova/player-lods/') else None
                    banks=[];evidence=[]
                    original_bank=load_model(read(root+'upper_taunt.md3'))
                    for bank in range(2 if version=='OVA_TAUNT_3' else 1):
                        st=starts[11+bank]
                        approved=alternate if bank else primary
                        if maps:off=constrain_edges(stock,load_model(encode_model(approved,maps)),starts[6],starts[12]+1)
                        elif n.endswith('_hq.md3'):off=load_model(generate_original_hq(raw(approved))[1])
                        elif n.endswith('upper_taunt.md3'):off=approved
                        else:off=constrain_edges(stock,transfer_lod(approved,stock,st,allow_tag_subset=True),starts[6],starts[12]+1)
                        endpoint_identity(stock,off,st)
                        mech=audit(stock,off,starts[6],starts[12]+1)
                        require(mech['mechanical_deformation']=='PASS',n+' failed edge validation '+str(mech['max_edge_error_outside_original_range']))
                        bankclips=[]
                        for label in CLIPS:
                            if label=='offensive':clip=off
                            elif maps:
                                baseclip=extract_clip(original_bank,bank*total+ranges[label][0],ranges[label][1])
                                clip=load_model(encode_model(baseclip,maps))
                            else:clip=extract_clip(old,bank*total+ranges[label][0],ranges[label][1])
                            if model=='gargoyle' and label!='offensive':
                                source_clip=extract_clip(original_bank,bank*total+ranges[label][0],ranges[label][1])
                                compatible=transfer_lod(source_clip,base,st,allow_tag_subset=True)
                                if n.endswith('_hq.md3'):clip=load_model(generate_original_hq(raw(compatible))[1])
                                elif n.endswith('upper_taunt.md3'):clip=compatible
                                else:clip=transfer_lod(compatible,stock,st,allow_tag_subset=True)
                            bankclips.append(reorder_tags(clip,stock))
                        banks.append(bankclips);evidence.append(mech['mechanical_deformation'])
                    data,positions=compile_clips(stock,banks[0],gauntlet_clips=banks[1] if len(banks)>1 else None,required_tags=tag_names(stock))
                    check=load_model(data)
                    for bank,clips in enumerate(banks):
                        for label,clip in zip(CLIPS,clips):
                            pos=positions[label+('_gauntlet' if bank else '')]
                            assert raw(extract_clip(check,pos['first'],pos['count']))==raw(clip)
                    write_entry(z,n,data);receipts[n]=dict(bytes=len(data),audits=evidence,sha256=hashlib.sha256(data).hexdigest(),clips=positions)
                cfg=version+'\n'+''.join(f"{k} {positions[k]['first']} {positions[k]['count']} {track['frame_msec'] if k=='offensive' else ranges[k][2]}\n" for k in CLIPS)
                write_entry(z,root+'upper_taunt.cfg',cfg.encode())
            with ZipFile(candidate) as z:assert z.testzip() is None
            os.link(candidate,output)
        return receipts

def write_shipped_pack(original, output, generated, replacements, manifest_name, manifest):
    with ZipFile(original) as source, ZipFile(output, "x") as result:
        require(replacements | {manifest_name} <= set(source.namelist()),
                "Missing shipped OpenArena companion or provenance")
        for entry in source.infolist():
            if entry.filename == manifest_name:
                result.writestr(entry, (json.dumps(manifest, indent=2) + "\n").encode())
                continue
            provider = generated if entry.filename in replacements else source
            with provider.open(entry.filename) as reader, result.open(entry, "w") as writer:
                shutil.copyfileobj(reader, writer, 1024 * 1024)
    with ZipFile(output) as check:
        require(check.testzip() is None, "Invalid rebuilt OpenArena package")
    with output.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def update_shipped_pair(assets, model, output):
    """Publish matched native and HQ companions and update their source receipts."""
    if output.exists():
        raise FileExistsError(output)
    shipped = assets / "openvamparena"
    primary_name = f"zzz_ova_{model}_taunts.pk3"
    hq_name = "zzz_ova_oa_player_hq.pk3"
    root = f"models/players/{model}/upper_taunt"
    native_meta = f"ova/taunts/{model}-source.json"
    hq_meta = "ova-oa-player-hq.json"
    with TemporaryDirectory(dir=output.parent) as working:
        stage = Path(working) / "pair"
        stage.mkdir()
        all_clips = Path(working) / "generated.pk3"
        entries = package(assets, model, all_clips)
        with ZipFile(shipped / primary_name) as source:
            native = json.loads(source.read(native_meta))
        with ZipFile(shipped / hq_name) as source:
            hq = json.loads(source.read(hq_meta))
        with ZipFile(all_clips) as clips:
            members = {root + ".cfg"}
            for suffix, record in native["lods"].items():
                member = root + ("" if suffix == "primary" else suffix) + ".md3"
                record.update(compiled_sha256=entries[member]["sha256"], clips=entries[member]["clips"])
                members.add(member)
            primary_hash = write_shipped_pack(shipped / primary_name, stage / primary_name,
                                               clips, members, native_meta, native)
            record = hq["models"][model]["upper_taunt"]
            name = record["path"]
            primary = load_model(clips.read(root + ".md3"))
            refined = load_model(clips.read(name))
            record.update(source_archive_sha256=primary_hash, source_md3_sha256=entries[root + ".md3"]["sha256"],
                          sha256=entries[name]["sha256"], frames=refined.header[4], tags=refined.header[5],
                          triangles=[sum(s[0][6] for s in m.surfaces) for m in (primary, refined)])
            hq_hash = write_shipped_pack(shipped / hq_name, stage / hq_name, clips, {name}, hq_meta, hq)
        stage.rename(output)
    return {primary_name: primary_hash, hq_name: hq_hash}


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('assets',type=Path)
    parser.add_argument('model',choices=sorted(p.stem for p in (Path(__file__).with_name('references')/'oa-taunt2').glob('*.json') if '-' not in p.stem))
    parser.add_argument('output',type=Path)
    parser.add_argument("--shipped-pair", action="store_true",
                        help="Write the matching native and HQ packages into a new directory")
    args=parser.parse_args()
    print(json.dumps((update_shipped_pair if args.shipped_pair else package)(args.assets,args.model,args.output),indent=2))
