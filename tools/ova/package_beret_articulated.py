# SPDX-License-Identifier: GPL-2.0-or-later
"""Assemble free Beret companions through the existing MD3/HQ pipeline.

Python3.11+, after Blender authoring. No source rig or input PK3 is modified.
No runtime generation, proprietary input or alternate animation format.
"""
from pathlib import Path
from argparse import ArgumentParser
from hashlib import sha256
from tempfile import NamedTemporaryFile
from zipfile import ZipFile,ZIP_DEFLATED
import ast,json,math,os,sys
if sys.version_info<(3,11):raise SystemExit('Packaging requires Python3.11+; Blender authoring is separate')
sys.path.insert(0,str(Path(__file__).resolve().parent))
from prepare_hq_models import HEADER,load_model,require,write_entry
from prepare_taunt_model import CLIPS,compile_clips
from prepare_local_hq import generate
from md3_clips import extract_clip

RIG_SHA256='1f4097acc9b5e3db023755b18e622d9df2b5e0642b8d44707e56cd77ad79ed41'
LEGACY_SHA256={'defensive':'9af95f53f66a9869e7cef37bfd87b3c745643e810f78eb39b581aa4b0322f904',
               'mockery':'e811ffc3722ca15be27f141951109ad40eeb1cf0250f5ff4163f5ba32af4d18a'}
DEPENDENCIES=('author_beret_taunts.py','rigged_md3.py','rigid_motion.py','md3_blender_rig.py',
              'author_oa_taunt_model.py','prepare_hq_models.py','prepare_taunt_model.py','audit_md3_motion.py')
MAX_MODEL_BYTES=64*1024*1024


def raw(m):return HEADER.pack(*m.header)+m.frames+m.tags+b''.join(s[1] for s in m.surfaces)


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('authored',type=Path);parser.add_argument('output',type=Path)
    args=parser.parse_args();require(not args.output.exists(),'Use a fresh output archive')
    with (args.authored/'AUTHORING.json').open('rb') as f:metadata=f.read(1024*1024+1)
    require(len(metadata)<=1024*1024,'Authoring metadata exceeds bounds');report=json.loads(metadata)
    require(report.get('provider')=='OpenArena' and report.get('model')=='beret','Only original free OA Beret input is accepted')
    author=Path(__file__).with_name('author_beret_articulated.py')
    require(report.get('source_rig_sha256')==RIG_SHA256 and report.get('source_unchanged') is True,'Original free source rig provenance failed')
    require(report.get('generator_sha256')==sha256(author.read_bytes()).hexdigest(),'Authoring does not match current generator')
    tree=ast.parse(author.read_text());stock=next(ast.literal_eval(n.value) for n in tree.body if isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='STOCK_MESH_SHA256' for t in n.targets))
    require(report.get('source_mesh_sha256')==stock,'Original mesh provenance mismatch')
    dependencies=report.get('generator_inputs_sha256',{})
    require(set(dependencies)==set(DEPENDENCIES) and all(dependencies[n]==sha256(Path(__file__).with_name(n).read_bytes()).hexdigest() for n in DEPENDENCIES),'Stale authoring dependency')
    active=('upper_offensive.md3','upper_dance.md3','lower_dance.md3')
    require(all(report.get('audits',{}).get(n,{}).get('mechanical_deformation')=='PASS' for n in active),'Failed source deformation audit')
    error=report.get('limb_length_max_error');require(type(error) in (int,float) and math.isfinite(error) and 0<=error<.0001,'Invalid fixed-limb proof')
    sole=report.get('sole_errors',{});require(set(sole)=={'L','R'} and all(type(v) in (int,float) and math.isfinite(v) and 0<=v<=1/64 for v in sole.values()),'Failed actual sole contact check')
    counts={'offensive':45,'defensive':44,'dance':160,'mockery':43};models={}
    for name in ['upper_'+clip+'.md3' for clip in CLIPS]+['lower_dance.md3']:
        with (args.authored/name).open('rb') as f:payload=f.read(MAX_MODEL_BYTES+1)
        require(len(payload)<=MAX_MODEL_BYTES,'Authored model exceeds bounds')
        require(sha256(payload).hexdigest()==report.get('files',{}).get(name),'Authored input integrity failed: '+name)
        models[name]=load_model(payload);kind=name.split('_')[1].split('.')[0]
        require(models[name].header[4]==counts[kind],'Clip frame count mismatch')
    for clip,expected in LEGACY_SHA256.items():require(sha256(raw(models['upper_'+clip+'.md3'])).hexdigest()==expected,'Hidden legacy clip changed')
    compiled,ranges=compile_clips(models['upper_offensive.md3'],[models['upper_'+n+'.md3'] for n in CLIPS])
    for clip in LEGACY_SHA256:require(raw(extract_clip(load_model(compiled),ranges[clip]['first'],ranges[clip]['count']))==raw(models['upper_'+clip+'.md3']),'Assembly changed hidden legacy clip')
    lower=raw(models['lower_dance.md3']);_,upper_hq=generate(compiled);_,lower_hq=generate(lower)
    prefix='models/players/beret/';entries={prefix+'upper_taunt.md3':compiled,prefix+'upper_taunt_hq.md3':upper_hq,
        prefix+'lower_dance.md3':lower,prefix+'lower_dance_hq.md3':lower_hq,
        prefix+'upper_taunt.cfg':('OVA_TAUNT_6'+chr(10)+''.join(f"{n} {ranges[n]['first']} {ranges[n]['count']} {25 if n=='dance' else 50}"+chr(10) for n in CLIPS)).encode()}
    require(entries[prefix+'upper_taunt.cfg'].count(bytes([10]))==5,'Invalid runtime manifest newlines')
    provenance=dict(report,compiled_ranges=ranges,legacy_hidden_preserved=True,
        packager_inputs_sha256={n:sha256(Path(__file__).with_name(n).read_bytes()).hexdigest() for n in ('package_beret_articulated.py','prepare_hq_models.py','prepare_taunt_model.py','prepare_local_hq.py','md3_clips.py')},
        member_sha256={n:sha256(b).hexdigest() for n,b in entries.items()},acceptance='Offline integrity only; actual renderers, platforms, multiplayer and visual quality require separate evidence')
    entries['ova/taunts/beret-articulated-source.json']=(json.dumps(provenance,indent=2)+chr(10)).encode()
    args.output.parent.mkdir(parents=True,exist_ok=True)
    with NamedTemporaryFile(dir=args.output.parent,prefix='.'+args.output.name+'.pending-',suffix='.tmp',delete=False) as f:pending=Path(f.name)
    require(pending.parent.resolve()==args.output.parent.resolve(),'Pending archive escaped target')
    try:
        with ZipFile(pending,'w',compression=ZIP_DEFLATED) as z:
            for n,b in sorted(entries.items()):write_entry(z,n,b)
        with ZipFile(pending) as z:require(z.testzip() is None,'Package CRC failed')
        os.link(pending,args.output)
    finally:pending.unlink(missing_ok=True)
    print(json.dumps(dict(output=str(args.output),bytes=args.output.stat().st_size,sha256=sha256(args.output.read_bytes()).hexdigest(),members=provenance['member_sha256']),indent=2))


if __name__=='__main__':main()
