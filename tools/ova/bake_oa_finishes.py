#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Author tangent detail and packed contact shading for OpenArena weapon meshes."""
from pathlib import Path
import argparse

import numpy as np
from PIL import Image
from prepare_ql_weapon_materials import contact_visibility, load_model


def gradients(height, step):
    padded = np.pad(height, step, mode="edge")
    y = padded[:-2*step, step:-step] - padded[2*step:, step:-step]
    x = padded[step:-step, :-2*step] - padded[step:-step, 2*step:]
    return x, y


def bake(mesh, destination):
    weapon = mesh.parent.name
    prefix = "barrel_" if mesh.stem.endswith("_barrel_hq") else ""
    name = f"models/ova/oa/{weapon}/{prefix}material"
    src = mesh.with_name(prefix + "albedo.png")
    data = np.asarray(Image.open(src).convert("RGB"), dtype=np.float32)/255.
    h,w,_ = data.shape
    values = contact_visibility([load_model(mesh.read_bytes())], name, 176, 56)
    shadow = Image.fromarray(np.array(values, np.float32).reshape((176,176)))
    ao = np.clip(np.asarray(shadow.resize((w,h), Image.Resampling.BILINEAR)),0.,1.)
    luma = data @ np.array([.2126,.7152,.0722], np.float32)
    chroma = np.ptp(data, axis=2)
    # Soft, band-limited relief. Do not turn a UV border into an extruded rim.
    dx,dy = gradients(luma,1)
    mx,my = gradients(luma,3)
    weight = np.clip((.43-np.maximum(abs(dx),abs(dy)))/.25,0.,1.)
    nx = (1.86*dx+.56*mx)*weight
    ny = (1.86*dy+.56*my)*weight
    inv = 1./np.sqrt(nx*nx+ny*ny+1.)
    normal = (.5+.5*nx*inv, .5+.5*ny*inv, .5+.5*inv)
    # Recesses hold a rough finish. Bare raised steel catches a narrower light.
    metal = np.clip(.25+.59*luma-.69*chroma, .10,.78)
    smooth = np.clip(.37+.33*metal+.15*luma-.24*ao, .2,.79)
    f0 = np.clip(.037+.082*metal-.03*ao,.026,.103)
    cavity = np.clip(.84*ao + .14*np.clip((.22-luma)*4.,0.,1.),0.,.85)
    destination.mkdir(exist_ok=True,parents=True)
    for suffix, channels in (("normal",normal),("pbr",(smooth,metal,cavity)),
                             ("specular",(f0,f0,f0,smooth))):
        pixels = np.rint(255*np.stack(channels,axis=-1)).astype(np.uint8)
        Image.fromarray(pixels).save(destination / (prefix+suffix+".png"))
    print(name,w,h,round(float(ao.max()),3),round(float(ao.mean()),3),flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model_root",type=Path)
    parser.add_argument("destination",type=Path)
    args = parser.parse_args()
    for mesh in sorted(args.model_root.glob("*/*_hq.md3"), key=lambda f: (f.parent.name!="rocketl",f)):
        bake(mesh,args.destination/mesh.parent.name)
