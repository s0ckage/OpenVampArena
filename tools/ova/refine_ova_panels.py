#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Rebuild the OVA weapon panels from the static pre-panel authoring meshes.

Run offline. Positions are integer MD3 units (1/64). The source directory
contains the original base, _1 and _2 shapes. HQ is derived from the base
so no material island, attachment or inward-facing detail gets a second
round of chamfers. Do not use the output as the source.
"""
from argparse import ArgumentParser
from collections import defaultdict
from pathlib import Path
import math

from align_ova_weapon_normals import continuous_normals, seat_plasma_insert
from prepare_hq_models import load_model, HEADER, require, split_surface
from prepare_local_hq import VERTEX, UV, expanded_frame_bounds, bevel_charts

WEAPONS = ("gauntlet", "gauntlet_barrel", "machinegun", "shotgun", "grenadel",
           "rocketl", "lightning", "railgun", "plasma")


def islands(model):
    """Weld only for panel identification. Retain every UV split in the export."""
    parent, edges, tris = {}, {}, {}

    def root(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    for slot, (h, data, faces) in enumerate(model.surfaces):
        name = data[h[8]:h[8]+64].split(b"\0")[0]
        require(name.startswith(b"models/ova/weapons/"), "unexpected material")
        vs = list(VERTEX.iter_unpack(data[h[10]:h[11]]))
        for j, f in enumerate(faces):
            key = slot, j
            parent[key] = key
            points = tuple(vs[i][:3] for i in f)
            tris[key] = name, points
            for p in points:
                if (name,p) in edges:
                    parent[root(edges[name,p])] = root(key)
                edges[name,p] = key
    groups = defaultdict(list)
    for key,(name,points) in tris.items():
        groups[name,root(key)].append(key)
    for (name,_), faces in groups.items():
        points = {p for key in faces for p in tris[key][1]}
        bounds = tuple(v for axis in zip(*points) for v in (min(axis),max(axis)))
        yield name, bounds, faces, points


def collar(points):
    """Open the two shoulders of each rolled octagon corner symmetrically."""
    rings = defaultdict(set)
    for x,y,z in points:
        rings[x,y>0,z>176,abs(y)>abs(z-176)].add((y,z))
    corrections = {}
    for (x,right,top,side), section in rings.items():
        if len(section) != 3:
            continue
        a,b,c = sorted(section, key=lambda yz: abs(yz[1]-176) if side else abs(yz[0]))
        if math.dist(a,c) > 10:
            continue
        dy, dz = (1 if right else -1), (1 if top else -1)
        # The outside faces stay on the original envelope. The angled
        # return gains two wider strips instead of a subpixel line.
        corrections[x,*a] = (x,a[0]-(0 if side else dy*7),a[1]-(dz*7 if side else 0))
        corrections[x,*b] = (x,b[0]-dy,b[1]-dz)
        corrections[x,*c] = (x,c[0]+(5 if not side else -5)*dy,c[1]+(5 if side else -5)*dz)
    return corrections


def panel(weapon, number, pos):
    x,y,z = pos
    sign = 1 if y>0 else -1 if y<0 else 0
    if weapon == "gauntlet" and number in (2,3):
        # Stop both trims before the outer shell rises through the tip.
        if x >= 224:
            x -= round((x-224)*.065)
            y += sign*round((x-224)*.05)
            z += round((x-224)*.22)
    elif weapon == "gauntlet_barrel" and number in (1,2,3,4):
        # Keep each blade clear of the teal carrier and the adjoining tooth.
        x = round(1.35*x)+8
    elif weapon == "machinegun":
        if number in (30,31,0,1,2,3,4,5):
            y += sign*6
        elif number == 34 and x>=643:
            y = round(y*.88)
            z = round(171+(z-171)*.91)
        elif number == 40 and x>=745:
            # Inner bore, under the perforated outer shroud.
            y = round(y*.968)
            z = round(171+(z-171)*.968) + (1 if z==218 else 0)
    elif weapon == "shotgun":
        if number == 19:
            y += sign*5 if abs(y)>65 else 0
            z -= 3
        elif number == 10 and x>940:
            y = round(.92*y)
        elif number == 5 and x>=1488:
            x += 5
    elif weapon == "grenadel":
        # Mill a bevel around both openings with shared edge positions.
        if number in (11,12,23) and z==415 and abs(y)<=60:
            for centre in (733.5,825.5):
                if abs(x-centre)<24:
                    x += round((x-centre)*.20)
                    y += sign*4
        if number == 30:
            z -= 17
        if number == 27:
            z -= 9
        if number == 32 and x<=441:
            x -= 10
        if number == 14 and x>=538:
            y = round(y*.97)
    elif weapon == "railgun":
        if number in (2,3,17,18,19,20,21,22):
            y += sign*8
        if number in (27,28):
            y += sign*9
            z += 4
        if number == 30:
            y += sign*6
            z += 8
        if number == 23:
            x -= 10
            y = round(y*.96)
    elif weapon == "plasma":
        if number in (17,18):
            # Extend the nose in both directions around the unchanged muzzle.
            weight = max(0., min(1., (x-720)/357))
            stretch = max(0., min(1., (x-1077)/217))
            x += round(-46*weight+70*stretch)
            y += sign*round(weight*abs(y)*.06)
            z += round((11 if number==18 else -11)*weight)
        elif number in (70,71):
            y += sign*8
        elif number == 67:
            x = round((x+78)*1.15)-78
            y = round(y*1.19)
        elif number == 55:
            z += 10
            y = round(1.10*y)
        elif number in (53,54):
            z -= 5
        elif number == 41:
            z -= 8
        elif number == 69:
            x -= 5
    return x,y,z


def build(model, parts):
    header = list(model.header)
    require(0 < len(parts) <= 32, "surface count")
    header[6] = len(parts)
    header[-1] = header[-2] + sum(map(len,parts))
    return HEADER.pack(*header) + expanded_frame_bounds(model.frames,parts) + model.tags + b"".join(parts)


def reshape(weapon, raw, reference):
    mesh = load_model(raw)
    require(mesh.header[4] == 1, "animated mesh")
    buffers = [bytearray(b) for _,b,_ in mesh.surfaces]
    for name, bounds, faces, points in islands(mesh):
        distance, index = min((math.dist(bounds, bb),i) for i,(mat,bb) in enumerate(reference) if mat==name)
        if distance > 30:
            continue
        correction = {}
        if weapon=="rocketl" and index in (10,15,19,20,22,23):
            correction = collar(points)
        for slot, j in faces:
            h, data, tris = mesh.surfaces[slot]
            for i in tris[j]:
                offset = h[10]+8*i
                v = VERTEX.unpack_from(data,offset)
                xyz = correction.get(v[:3],panel(weapon,index,v[:3]))
                VERTEX.pack_into(buffers[slot],offset,*xyz,v[3])
                if weapon=="gauntlet" and index==9:
                    # Plain dark cuff. The central 8x8 square is inside an
                    # empty black 32x32 tile in the original 1024px atlas.
                    UV.pack_into(buffers[slot],h[9]+8*i,(80+xyz[1]/48)/1024,(16+xyz[2]/48)/1024)
    updated = build(mesh,buffers)
    if weapon=="plasma":
        updated = seat_plasma_insert(updated)
    return continuous_normals(updated)


def beveled_variant(result):
    mesh = load_model(result)
    # The pre-bevelled original includes narrow edge returns. Subdivide
    # only resolved convex lips and never use the previous HQ as input.
    charts = bevel_charts(mesh.surfaces,width=5.5,min_span=14)
    parts = [p for chart in charts for p in split_surface(*chart)]
    hq = build(mesh,parts)
    return hq


def generate(source, target, weapon):
    raw = (source/(weapon+".md3")).read_bytes()
    groups = [(mat,box) for mat,box,_,_ in islands(load_model(raw))]
    for suffix in ("","_1","_2"):
        name = weapon+suffix+".md3"
        original = (source/name).read_bytes()
        result = reshape(weapon,original,groups)
        (target/name).write_bytes(result)
        if suffix:
            continue
        hq = beveled_variant(result)
        (target/(weapon+"_hq.md3")).write_bytes(hq)
        print(weapon, len(groups), sum(len(f) for _,_,f in load_model(hq).surfaces))


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("source",type=Path)
    parser.add_argument("target",type=Path)
    args = parser.parse_args()
    require(args.source.resolve()!=args.target.resolve(),"separate output required")
    args.target.mkdir(parents=True,exist_ok=True)
    for name in WEAPONS:
        generate(args.source,args.target,name)
