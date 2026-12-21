#!/usr/bin/env python3
"""Minimal static OBJ -> Quake 3 MD3 converter.

Designed for OVA gore debris:
- one frame
- one surface
- one shader
- triangulates OBJ polygon faces
- supports v/vt/vn and negative indices
- duplicates OBJ corners where UV/normal indices differ
"""

from __future__ import annotations
import argparse, math, struct
from pathlib import Path

MD3_IDENT = b"IDP3"
MD3_VERSION = 15
MD3_XYZ_SCALE = 1.0 / 64.0

def zstr(s: str, n: int) -> bytes:
    raw = s.encode("ascii", "replace")[: n - 1]
    return raw + b"\0" * (n - len(raw))

def normalize(v):
    l = math.sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2])
    if l <= 1e-12:
        return (0.0, 0.0, 1.0)
    return (v[0]/l, v[1]/l, v[2]/l)

def cross(a,b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])

def sub(a,b):
    return (a[0]-b[0],a[1]-b[1],a[2]-b[2])

def enc_normal(n):
    x,y,z = normalize(n)
    lng = math.acos(max(-1.0, min(1.0, z)))
    lat = math.atan2(y, x)
    if lat < 0:
        lat += 2*math.pi
    lat_b = int(lat * 255.0 / (2*math.pi)) & 255
    lng_b = int(lng * 255.0 / (2*math.pi)) & 255
    return (lat_b << 8) | lng_b

def parse_idx(tok, n):
    if not tok:
        return None
    i = int(tok)
    idx = i-1 if i > 0 else n+i
    if i == 0 or not 0 <= idx < n:
        raise ValueError(f"OBJ index {i} outside {n} entries")
    return idx

def read_obj(path: Path, flip_v=True):
    pos, uv, nor = [], [], []
    corners = []
    tris_raw = []
    mtllibs = []
    materials = []
    current_mtl = None
    for raw in path.read_text(errors="ignore").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        p = line.split()
        if p[0] == "v" and len(p) >= 4:
            pos.append(tuple(map(float,p[1:4])))
        elif p[0] == "vt" and len(p) >= 3:
            u,v = float(p[1]), float(p[2])
            uv.append((u, 1.0-v if flip_v else v))
        elif p[0] == "vn" and len(p) >= 4:
            nor.append(normalize(tuple(map(float,p[1:4]))))
        elif p[0] == "mtllib" and len(p) >= 2:
            mtllibs.append(" ".join(p[1:]))
        elif p[0] == "usemtl" and len(p) >= 2:
            current_mtl = " ".join(p[1:])
            materials.append(current_mtl)
        elif p[0] == "f" and len(p) >= 4:
            face=[]
            for token in p[1:]:
                a=token.split("/")
                vi=parse_idx(a[0],len(pos))
                ti=parse_idx(a[1],len(uv)) if len(a)>1 and a[1] else None
                ni=parse_idx(a[2],len(nor)) if len(a)>2 and a[2] else None
                face.append((vi,ti,ni))
            for i in range(1,len(face)-1):
                tris_raw.append((face[0],face[i],face[i+1]))
    if not pos or not tris_raw:
        raise ValueError(f"No geometry in {path}")
    index={}
    verts=[]
    tex=[]
    norms=[]
    tri=[]
    for t in tris_raw:
        ti=[]
        for key in t:
            if key not in index:
                index[key]=len(verts)
                vi,ui,ni=key
                verts.append(pos[vi])
                tex.append(uv[ui] if ui is not None and 0 <= ui < len(uv) else (0.0,0.0))
                norms.append(nor[ni] if ni is not None and 0 <= ni < len(nor) else None)
            ti.append(index[key])
        tri.append(tuple(ti))
    if any(n is None for n in norms):
        acc=[[0.0,0.0,0.0] for _ in verts]
        for a,b,c in tri:
            fn=normalize(cross(sub(verts[b],verts[a]),sub(verts[c],verts[a])))
            for idx in (a,b,c):
                acc[idx][0]+=fn[0]; acc[idx][1]+=fn[1]; acc[idx][2]+=fn[2]
        for i,n in enumerate(norms):
            if n is None:
                norms[i]=normalize(tuple(acc[i]))
    return verts,tex,norms,tri,mtllibs,list(dict.fromkeys(materials))

def fit_geometry(verts, scale=1.0, target_max_dim=None, center=True):
    mins=[min(v[i] for v in verts) for i in range(3)]
    maxs=[max(v[i] for v in verts) for i in range(3)]
    dims=[maxs[i]-mins[i] for i in range(3)]
    factor=scale
    if target_max_dim:
        m=max(dims)
        if m>1e-9:
            factor*=target_max_dim/m
    ctr=[(mins[i]+maxs[i])*0.5 for i in range(3)] if center else [0,0,0]
    out=[((v[0]-ctr[0])*factor,(v[1]-ctr[1])*factor,(v[2]-ctr[2])*factor) for v in verts]
    return out

def write_md3(path: Path, name: str, shader: str, verts, tex, norms, tri):
    nverts=len(verts); ntris=len(tri)
    if nverts > 4096:
        raise ValueError(f"MD3 surface vertex count too high: {nverts}")
    if ntris > 8192:
        raise ValueError(f"MD3 surface triangle count too high: {ntris}")
    qverts=[]
    for v in verts:
        q=[]
        for x in v:
            iv=round(x/MD3_XYZ_SCALE)
            if not -32768 <= iv <= 32767:
                raise ValueError(f"Vertex coordinate outside MD3 range: {v}")
            q.append(iv)
        qverts.append(tuple(q))
    # Bounds must enclose the serialized, quantized geometry.
    actual = [tuple(x * MD3_XYZ_SCALE for x in v) for v in qverts]
    mins=[min(v[i] for v in actual) for i in range(3)]
    maxs=[max(v[i] for v in actual) for i in range(3)]
    origin=[(mins[i]+maxs[i])*0.5 for i in range(3)]
    radius=max(math.dist(origin,v) for v in actual)

    hdr_size=108
    frame_size=56
    ofs_frames=hdr_size
    ofs_tags=ofs_frames+frame_size
    ofs_surfaces=ofs_tags

    surf_hdr_size=108
    ofs_tri=surf_hdr_size
    ofs_shaders=ofs_tri+ntris*12
    ofs_st=ofs_shaders+68
    ofs_xyzn=ofs_st+nverts*8
    surf_end=ofs_xyzn+nverts*8
    ofs_end=ofs_surfaces+surf_end

    header=struct.pack("<4si64s9i",MD3_IDENT,MD3_VERSION,zstr(name,64),
        0,1,0,1,0,ofs_frames,ofs_tags,ofs_surfaces,ofs_end)
    frame=struct.pack("<3f3f3ff16s",*mins,*maxs,*origin,radius,zstr("frame0",16))
    surf=struct.pack("<4s64s10i",MD3_IDENT,zstr(name,64),
        0,1,1,nverts,ntris,ofs_tri,ofs_shaders,ofs_st,ofs_xyzn,surf_end)

    data=bytearray(header+frame+surf)
    for a,b,c in tri:
        data += struct.pack("<3i",a,b,c)
    data += struct.pack("<64si",zstr(shader,64),0)
    for s,t in tex:
        data += struct.pack("<2f",s,t)
    for v,n in zip(qverts,norms):
        data += struct.pack("<3hH",v[0],v[1],v[2],enc_normal(n))
    if len(data) != ofs_end:
        raise AssertionError((len(data),ofs_end))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument("obj",type=Path)
    ap.add_argument("md3",type=Path)
    ap.add_argument("--shader",required=True)
    ap.add_argument("--scale",type=float,default=1.0)
    ap.add_argument("--target-max-dim",type=float)
    ap.add_argument("--no-center",action="store_true")
    ap.add_argument("--no-flip-v",action="store_true")
    ap.add_argument("--y-up-to-z-up",action="store_true")
    args=ap.parse_args()
    v,st,n,tris,_,_=read_obj(args.obj,flip_v=not args.no_flip_v)
    if args.y_up_to_z_up:
        v=[(x,-z,y) for x,y,z in v]
        n=[(x,-z,y) for x,y,z in n]
    v=fit_geometry(v,args.scale,args.target_max_dim,center=not args.no_center)
    name=args.md3.stem[:63]
    write_md3(args.md3,name,args.shader,v,st,n,tris)
    print(f"MD3 PASS {args.md3} verts={len(v)} tris={len(tris)}")

if __name__=="__main__":
    main()
