"""Build two CC0 OVA Race courses using only procedural geometry and vertex colors.
Derived from the CC0 OVA Race Circuit generator in Work0976.
"""
import hashlib
import json
import math
from pathlib import Path
import struct
import sys
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED


def course(name, title, slalom):
    lumps=[b'' for _ in range(17)]
    entities=[dict(classname='worldspawn',message='OVA Race Circuit'),dict(classname='info_player_deathmatch',origin='0 0 25',angle='0'),dict(classname='race_point',origin='0 0 24',target='checkpoint',angle='0'),dict(classname='race_point',origin='512 0 56',targetname='checkpoint',target='finish'),dict(classname='race_point',origin='1024 0 24',targetname='finish')]
    if slalom:
     entities[0]['message']='OVA Race Slalom'
     entities[3]['origin']='352 144 56'
     entities[3]['target']='second'
     entities.insert(4,dict(classname='race_point',origin='704 -144 56',targetname='second',target='finish'))
    lumps[0]=(''.join('{\n'+''.join(f'"{k}" "{v}"\n' for k,v in ent.items())+'}\n' for ent in entities)+'\0').encode()
    colors=[(66,73,85),(64,210,140),(235,186,52),(81,166,242),(95,105,122)]
    names=['floor','start','checkpoint','finish','wall']
    lumps[1]=b''.join(struct.pack('<64sii',('textures/ova_race/'+n).encode(),0,1) for n in names)
    boxes=[((-192,-224,-32),(1216,224,0),0),((-32,-64,0),(32,64,1),1),((448,-96,0),(576,96,32),2),((992,-64,0),(1056,64,1),3),((-192,-240,0),(1216,-224,128),4),((-192,224,0),(1216,240,128),4),((-208,-240,-32),(-192,240,128),4),((1216,-240,-32),(1232,240,128),4)]
    if slalom:
     boxes[2]=((288,96,0),(416,192,32),2)
     boxes.append(((640,-192,0),(768,-96,32),2))
    planes=[];sides=[];brushes=[];verts=[];indices=[];surfaces=[]
    for lo,hi,shader in boxes:
     first=len(sides)
     for axis in range(3):
      for sign,dist in [(-1,-lo[axis]),(1,hi[axis])]:
       normal=[0.,0.,0.];normal[axis]=sign;pi=len(planes)
       planes.extend([struct.pack('<4f',*normal,dist),struct.pack('<4f',*(-x for x in normal),-dist)])
       sides.append(struct.pack('<ii',pi,shader))
       a,b=(axis+1)%3,(axis+2)%3
       # Q3 surfaces are clockwise when viewed from outside (GL_FRONT culling).
       corners=[(0,0),(1,0),(1,1),(0,1)]
       if sign>0:corners=list(reversed(corners))
       firstvert=len(verts);firstindex=len(indices)
       for u,v in corners:
        p=[0.,0.,0.];p[axis]=hi[axis] if sign>0 else lo[axis];p[a]=(lo[a],hi[a])[u];p[b]=(lo[b],hi[b])[v]
        shade=1.0 if axis==2 and sign>0 else .7
        rgba=[int(c*shade) for c in colors[shader]]+[255]
        verts.append(struct.pack('<10f4B',*p,float(u),float(v),0.,0.,*normal,*rgba))
       indices.extend([0,1,2,0,2,3])
       surfaces.append(struct.pack('<12i12f2i',shader,-1,1,firstvert,4,firstindex,6,-1,0,0,0,0,*([0.]*9+normal),0,0))
     brushes.append(struct.pack('<iii',first,6,shader))
    bounds=[-208,-240,-32,1232,240,256]
    lumps[2]=b''.join(planes)
    # Both half-spaces share a visibility cluster, but each child must own a leaf.
    # The conservative brush and surface lists are identical on either side.
    lumps[3]=struct.pack('<9i',0,-1,-2,*bounds)
    leaf=struct.pack('<12i',0,0,*bounds,0,len(surfaces),0,len(brushes))
    lumps[4]=leaf+leaf
    lumps[5]=struct.pack('<'+'i'*len(surfaces),*range(len(surfaces)))
    lumps[6]=struct.pack('<'+'i'*len(brushes),*range(len(brushes)))
    lumps[7]=struct.pack('<6f4i',*bounds,0,len(surfaces),0,len(brushes))
    lumps[8]=b''.join(brushes);lumps[9]=b''.join(sides);lumps[10]=b''.join(verts)
    # Uniform ambient/directional grid for models, with exact engine grid dimensions.
    grid_count=math.prod(math.floor(bounds[i+3]/step)-math.ceil(bounds[i]/step)+1 for i,step in enumerate((64,64,128)))
    lumps[15]=bytes((70,70,70,35,35,35,0,0))*grid_count
    lumps[11]=struct.pack('<'+'i'*len(indices),*indices);lumps[13]=b''.join(surfaces);lumps[16]=struct.pack('<iiB',1,1,1)
    offset=8+17*8;table=[];payload=b''
    for lump in lumps:
     table.append(struct.pack('<ii',offset,len(lump)));payload+=lump;offset+=len(lump)
    files={f'maps/{name}.bsp':b'IBSP'+struct.pack('<i',46)+b''.join(table)+payload,
     f'scripts/{name}.arena':f'{{\nmap "{name}"\nlongname "{title}"\ntype "race"\n}}\n'.encode(),
     'scripts/ova_race.shader':''.join('textures/ova_race/'+n+'\n{\n {\n  map $whiteimage\n  rgbGen vertex\n }\n}\n' for n in names).encode()}

    return files


def main(directory):
    directory.mkdir(parents=True, exist_ok=True)
    files = course("ova_race_circuit", "OVA Race Circuit", False)
    files.update(course("ova_race_slalom", "OVA Race Slalom", True))
    provenance = {"license": "CC0-1.0", "generator": "tools/ova/build_free_race_maps.py",
                  "materials": "Procedural geometry, vertex colors and engine $whiteimage only.",
                  "sha256": {name: hashlib.sha256(data).hexdigest() for name, data in files.items()}}
    files["licenses/ova_race/SOURCE.json"] = json.dumps(provenance, indent=2).encode()
    with ZipFile(directory / "map_ova_free_race.pk3", "w") as archive:
        for name, data in sorted(files.items()):
            archive.writestr(ZipInfo(name), data, compress_type=ZIP_DEFLATED)


if __name__ == "__main__":
    main(Path(sys.argv[1]))
