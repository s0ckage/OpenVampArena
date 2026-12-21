#!/usr/bin/env python3
"""Reproducible OA/OVA-only material corrections; no QL inputs or model edits."""
from argparse import ArgumentParser
from hashlib import sha256
import json
from pathlib import Path
import struct
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

MASK = "gfx/openvamparena/models/two_tone_mask.tga"
ALPHA = "gfx/openvamparena/models/two_tone_alpha.tga"

def replacements(source):
    raw = source.read(MASK)
    if len(raw)<18: raise ValueError("Missing mask header")
    header = struct.unpack("<BBBHHBHHHHBB",raw[:18])
    width,height=header[8:10]
    if header[:3]!=(0,0,2) or header[10]!=32 or not 0<width<=512 or not 0<height<=512 or len(raw)!=18+width*height*4:
        raise ValueError("Expected bounded, uncompressed owner-authored RGBA mask")
    pixels=bytearray(raw)
    for i in range(18,len(raw),4):
        b,g,r,a=raw[i:i+4]
        if b!=g or g!=r or r not in (0,255) or a!=255: raise ValueError("Expected binary mask")
        pixels[i:i+4]=bytes((255,255,255,r))
    text="// Independently authored OVA material correction. Original entity RGB + same-hue contrast.\n"
    for name,generator in (("playertwotone","entityDarkTone"),("playertwotonebright","entityBrightTone")):
        text+="openvamparena/"+name+"\n{\n nopicmip\n nomipmaps\n surfaceparm nodlight\n {\n map $whiteimage\n rgbGen entity\n }\n {\n clampmap "+ALPHA+"\n tcGen environment\n blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA\n rgbGen "+generator+"\n }\n}\n"
    outline=source.read("scripts/ova_player_outline.shader").decode("utf8")
    outline=outline.replace("Thin0.3-unit","Thin0.6-unit").replace("sin 0.3 0 0 0","sin 0.6 0 0 0")
    return {ALPHA:bytes(pixels),"scripts/ova_player_twotone.shader":text.encode(),"scripts/ova_player_outline.shader":outline.encode()}

def prepare(original,output):
    if original.resolve()==output.resolve(): raise ValueError("Do not modify the original archive")
    with ZipFile(original) as source:
        names=source.namelist()
        if len(names)!=len(set(names)) or any(n.startswith("/") or "\\" in n or ".." in n.split("/") for n in names):
            raise ValueError("Unsafe or duplicate archive member")
        changes=replacements(source)
        with ZipFile(output,"x",compression=ZIP_DEFLATED) as target:
            for entry in source.infolist():
                if entry.filename not in changes: target.writestr(entry,source.read(entry))
            for name,data in sorted(changes.items()):
                entry=ZipInfo(name);entry.compress_type=ZIP_DEFLATED;target.writestr(entry,data)
    with ZipFile(output) as check:
        if check.testzip(): raise ValueError("Output CRC failed")
    return {"source_sha256":sha256(original.read_bytes()).hexdigest(),"output_sha256":sha256(output.read_bytes()).hexdigest(),"changes":{n:sha256(d).hexdigest() for n,d in changes.items()},"new_files_contain_ql_data":False}

if __name__=="__main__":
    parser=ArgumentParser(description=__doc__);parser.add_argument("original",type=Path);parser.add_argument("output",type=Path)
    args=parser.parse_args();print(json.dumps(prepare(args.original,args.output),indent=2))
