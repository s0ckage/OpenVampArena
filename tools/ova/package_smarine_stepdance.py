# SPDX-License-Identifier: GPL-2.0-or-later
"""Assemble the existing OA MD3 companions from the source-rigged export.

Use Python3.11+ (the existing asset-tool environment), independently of
Blender3.6's Python3.10. No duplicated HQ or runtime animation implementation.
"""
from argparse import ArgumentParser
from hashlib import sha256
import json
from pathlib import Path
import sys
import os
from tempfile import NamedTemporaryFile
from zipfile import ZipFile, ZIP_DEFLATED
if sys.version_info < (3,11):
    raise SystemExit('Packaging requires Python3.11+; Blender performs authoring separately.')
sys.path.insert(0,str(Path(__file__).resolve().parent))
from prepare_hq_models import HEADER, MAX_MODEL_BYTES, load_model, require, write_entry
from prepare_taunt_model import CLIPS, compile_clips
from md3_clips import extract_clip
from prepare_local_hq import generate


def raw(model):
    return HEADER.pack(*model.header)+model.frames+model.tags+b''.join(s[1] for s in model.surfaces)


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('authored',type=Path)
    parser.add_argument('output',type=Path)
    args=parser.parse_args()
    require(not args.output.exists(),'Use a fresh output package')
    report=json.loads((args.authored/'AUTHORING.json').read_bytes())
    require(report.get('provider')=='OpenArena','Expected original free OA authoring')
    models={}
    expected=('upper_offensive.md3','upper_defensive.md3','upper_dance.md3','upper_mockery.md3','lower_dance.md3')
    for name in expected:
        with (args.authored/name).open('rb') as source:payload=source.read(MAX_MODEL_BYTES+1)
        require(len(payload)<=MAX_MODEL_BYTES,'Authored model exceeds bounds')
        require(sha256(payload).hexdigest()==report['authored_inputs_sha256'][name],'Authored input integrity failed: '+name)
        models[name]=load_model(payload)
    require(sha256(raw(models['upper_offensive.md3'])).hexdigest()=='ce27c7a02d9b56abfcdfecadc89341a12b8b01c119be19dfc589360ce5751331','Approved V11 changed')
    require(models['upper_dance.md3'].header[4]==models['lower_dance.md3'].header[4]==160,'Dance bank mismatch')
    compiled,ranges=compile_clips(models['upper_offensive.md3'],[models['upper_'+name+'.md3'] for name in CLIPS])
    require(raw(extract_clip(load_model(compiled),0,45))==raw(models['upper_offensive.md3']),'Assembly changed approved V11')
    lower=raw(models['lower_dance.md3']);_,upper_hq=generate(compiled);_,lower_hq=generate(lower)
    manifest='OVA_TAUNT_6\n'+''.join(f"{name} {ranges[name]['first']} {ranges[name]['count']} {25 if name=='dance' else 50}\n" for name in CLIPS)
    prefix='models/players/smarine/'
    entries={prefix+'upper_taunt.md3':compiled,prefix+'upper_taunt_hq.md3':upper_hq,prefix+'lower_dance.md3':lower,prefix+'lower_dance_hq.md3':lower_hq,prefix+'upper_taunt.cfg':manifest.encode()}
    report.update(packager_inputs_sha256={name:sha256((Path(__file__).parent/name).read_bytes()).hexdigest() for name in ('package_smarine_stepdance.py','prepare_hq_models.py','prepare_taunt_model.py','prepare_local_hq.py','md3_clips.py')},compiled_ranges=ranges,lods='Original primary plus generated HQ; absent original reduced models retain fallback',member_sha256={name:sha256(data).hexdigest() for name,data in entries.items()})
    entries['ova/taunts/smarine-stepdance-source.json']=(json.dumps(report,indent=2)+'\n').encode()
    args.output.parent.mkdir(parents=True,exist_ok=True)
    with NamedTemporaryFile(dir=args.output.parent,prefix='.'+args.output.name+'.pending-',suffix='.tmp',delete=False) as pending_file:
        pending=Path(pending_file.name)
    require(pending.parent.resolve()==args.output.parent.resolve(),'Pending output escaped target directory')
    try:
        with ZipFile(pending,'w',compression=ZIP_DEFLATED) as archive:
            for name,data in sorted(entries.items()):write_entry(archive,name,data)
        with ZipFile(pending) as archive:require(archive.testzip() is None,'Package CRC failed')
        os.link(pending,args.output)  # Atomic publish; never replace an existing output.
    finally:
        pending.unlink(missing_ok=True)
    print(json.dumps({'output':str(args.output),'bytes':args.output.stat().st_size,'sha256':sha256(args.output.read_bytes()).hexdigest(),'members':report['member_sha256'],'visual_acceptance':'Separate technical/visual QA required'},indent=2))


if __name__=='__main__':main()
