# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline OVA weapon atlases. Run in Blender with -- <assets> <output> [weapon]."""
import math
import sys
from pathlib import Path
from collections import defaultdict
import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
from prepare_local_hq import (load_model, repack_surface, VERTEX, UV, HEADER,
                              face_normal, difference, dot, bevel_charts, weapon_charts)
from prepare_hq_models import split_surface


def folds(uv,planes,tol=0.):
    """Reserve front-facing triangles first. Resolve overlap using separating axes."""
    grid=defaultdict(list)
    accepted={}
    rejected=set()
    def order(i):
        n=planes[i]
        return n[0]*.48-n[2],i
    def side(a,b,c):
        return (b.real-a.real)*(c.imag-a.imag)-(b.imag-a.imag)*(c.real-a.real)
    def overlap(a,b):
        for p,q in ((a,b),(b,a)):
            for k,x in enumerate(p):
                if max(side(x,p[k-2],y) for y in q)<=1.e-12+tol*abs(p[k-2]-x):
                    return False
        return True
    for i in sorted(range(len(uv)),key=order):
        tri=uv[i]
        area=side(*tri)
        if abs(area)<1.e-12:
            rejected.add(i)
            continue
        if area<0:
            tri=tri[::-1]
        xs=[int(z.real*96) for z in tri]
        ys=[int(z.imag*96) for z in tri]
        cells=[(x,y) for x in range(min(xs),max(xs)+1) for y in range(min(ys),max(ys)+1)]
        if any(overlap(tri,accepted[j]) for j in {j for cell in cells for j in grid[cell]}):
            rejected.add(i)
        else:
            accepted[i]=tri
            for key in cells:
                grid[key].append(i)
    return rejected


def flatten(points,faces,planes,links):
    """Isometric unfolding using a maximum visibility spanning forest.
    Each join is a rotation and translation only, never a reflection.
    Reject any fold that creates a positive-area intersection."""
    def cross2(x,y):
        return x.real*y.imag-x.imag*y.real
    def intersects(a,b):
        for p,q in ((a,b),(b,a)):
            for i,x in enumerate(p):
                side=p[i-2]-x
                if max(cross2(side,y-x) for y in q)<=1e-6:
                    return False
        return True
    def box(v):
        return min(z.real for z in v),max(z.real for z in v),min(z.imag for z in v),max(z.imag for z in v)
    def clash(a,b):
        lo,hi,bot,top=box(a)
        for _,other,(l,h,d,u) in b:
            if hi>l+1e-7 and lo<h-1e-7 and top>d+1e-7 and bot<u-1e-7 and intersects(a,other):
                return True
        return False
    owner=list(range(len(faces)))
    groups={}
    uv=[]
    area=0.
    for i,(a,b,c) in enumerate(faces):
        x,y,z=points[a],points[b],points[c]
        length=math.dist(x,y)
        t=dot(difference(y,x),difference(z,x))/max(length,.00001)
        height=math.sqrt(max(0.,math.dist(x,z)**2-t*t))
        area+=length*height*.5
        coords=(0j,complex(length),complex(t,height))
        uv.append(coords)
        groups[i]=[(i,coords,box(coords))]
    queue=[]
    for (a,b),pair in links.items():
        if len(pair)!=2:
            continue
        i,j=pair
        cosine=dot(planes[i],planes[j])
        if cosine<-.1:
            continue
        visibility=sum(n[2]-.42*n[0] for n in (planes[i],planes[j]))
        weight=visibility+cosine*1.7+1.1*(cosine>.999)+.07*math.dist(points[a],points[b])
        queue.append((-weight,a,b,i,j))
    for _,a,b,i,j in sorted(queue):
        first,second=owner[i],owner[j]
        if first==second:
            continue
        if len(groups[first])<len(groups[second]):
            first,second,i,j=second,first,j,i
        u,v=(uv[i][faces[i].index(k)] for k in (a,b))
        x,y=(uv[j][faces[j].index(k)] for k in (a,b))
        if abs(y-x)<.00001:
            continue
        turn=(v-u)/(y-x)
        if abs(abs(turn)-1)>.00001:
            continue
        moved=[]
        for index,tri,_ in groups[second]:
            other=tuple((z-x)*turn+u for z in tri)
            if clash(other,groups[first]):
                break
            moved.append((index,other,box(other)))
        else:
            for index,tri,_ in moved:
                owner[index]=first
                uv[index]=tri
            groups[first].extend(moved)
            del groups[second]
    scale=math.sqrt(area)
    # Identical floats join shared loops. A distinct origin per island keeps
    # unrelated incidences of a vertex apart during Blender's packing pass.
    return [item for i,tri in enumerate(uv) for z in tri
            for item in (round(z.real/scale,7)+(owner[i]%32)*2,
                         round(z.imag/scale,7)+(owner[i]//32)*2)]


def unwrap(parts, cutoff, join_materials):
    """Weld by position across compatible panels, retaining per-loop source UVs."""
    points, faces, source, planes = [], [], [], []
    links=defaultdict(list)
    ids={}
    for h,buf,tris in parts:
        if not join_materials:
            ids.clear()
        v=list(VERTEX.iter_unpack(buf[h[10]:h[11]]))
        st=list(UV.iter_unpack(buf[h[9]:h[10]]))
        for tri in tris:
            corners=[]
            for i in tri:
                p=v[i][:3]
                if p not in ids:
                    ids[p]=len(points)
                    points.append(tuple(x/64. for x in p))
                corners.append(ids[p])
                source.append((st[i][0],1.-st[i][1]))
            a,b,c=corners
            planes.append(face_normal(points[a],points[c],points[b]))
            for i,j in ((a,b),(b,c),(c,a)):
                links[tuple(sorted((i,j)))].append(len(faces))
            faces.append(corners)
    mesh=bpy.data.meshes.new('Weapon')
    mesh.from_pydata(points,[],faces)
    mesh.update()
    model=bpy.data.objects.new('Weapon',mesh)
    bpy.context.scene.collection.objects.link(model)
    model.select_set(True)
    bpy.context.view_layer.objects.active=model
    old=mesh.uv_layers.new(name='Source')
    old.data.foreach_set('uv',[v for uv in source for v in uv])
    mesh.uv_layers.new(name='Unwrapped')
    mesh.uv_layers.active_index=1
    # Keep faces towards the camera connected. Unroll round shells from the
    # underside. Sharp breaks between receiver, vents and end caps are cuts.
    for edge in mesh.edges:
        i,j=sorted(edge.vertices)
        pair=links[i,j]
        edge.use_seam=True
        if len(pair)!=2:
            continue
        n,m=(planes[k] for k in pair)
        if cutoff is not None and dot(n,m)<cutoff:
            continue
        if n[2]+m[2] < -1.18 and (n[1]<0)!=(m[1]<0) and dot(n,m)<.9998:
            continue
        if n[0]+m[0] > 1.28 and (n[2]<0)!=(m[2]<0) and dot(n,m)<.9998:
            continue
        edge.use_seam=False
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.select_all(action='SELECT')
    if cutoff is None:
        # Plasma has long continuous authored tubes. Preserve their charts.
        bpy.ops.object.mode_set(mode='OBJECT')
        mesh.uv_layers['Unwrapped'].data.foreach_set('uv',[v for uv in source for v in uv])
        bpy.ops.object.mode_set(mode='EDIT')
        bpy.ops.uv.select_all(action='SELECT')
    else:
        bpy.ops.uv.unwrap(method='ANGLE_BASED',fill_holes=True,margin=.002)
    bpy.ops.uv.average_islands_scale()
    bpy.ops.object.mode_set(mode='OBJECT')
    # Split only folds. Leave the top, breech and visible sides continuous.
    coords=mesh.uv_layers['Unwrapped'].data
    uv=[tuple(complex(*coords[3*i+k].uv) for k in range(3)) for i in range(len(faces))]
    rejected=folds(uv,planes)
    if rejected:
        cut=sorted(rejected)
        local={j:i for i,j in enumerate(cut)}
        seams={key:[local[i] for i in pair] for key,pair in links.items()
               if len(pair)==2 and all(i in rejected for i in pair)}
        new=flatten(points,[faces[i] for i in cut],[planes[i] for i in cut],seams)
        for i,j in enumerate(cut):
            for k in range(3):
                u,v=new[6*i+2*k:6*i+2*k+2]
                coords[3*j+k].uv=(2.+u*.0625,2.+v*.0625)
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.select_all(action='SELECT')
    bpy.ops.uv.average_islands_scale()
    bpy.ops.uv.pack_islands(rotate=True,margin=.0045,margin_method='ADD',shape_method='CONVEX')
    bpy.ops.object.mode_set(mode='OBJECT')
    data=mesh.uv_layers['Unwrapped'].data
    uv=[tuple(complex(*data[3*i+k].uv) for k in range(3)) for i in range(len(faces))]
    # UV loops are float32. Packing can round a shared edge apart by
    # a few ULPs. Resolve actual overlaps as individually padded islands.
    bad=folds(uv,planes,3.e-7)
    if bad:
        for slot,j in enumerate(sorted(bad)):
            for k,z in enumerate(uv[j]):
                data[3*j+k].uv=(z.real+2.+2.*slot,z.imag)
        bpy.ops.object.mode_set(mode='EDIT')
        bpy.ops.mesh.select_all(action='SELECT')
        bpy.ops.uv.select_all(action='SELECT')
        bpy.ops.uv.pack_islands(rotate=False,margin=.0045,margin_method='ADD',shape_method='CONVEX')
        bpy.ops.object.mode_set(mode='OBJECT')
        data=mesh.uv_layers['Unwrapped'].data
        uv=[tuple(complex(*data[3*i+k].uv) for k in range(3)) for i in range(len(faces))]
    if folds(uv,planes,3.e-7):
        raise ValueError('Folded UV island after packing')
    return model


def bake(model, src, dest, weapon):
    # Transfer colour only. The new tangents need fresh lighting maps.
    scene=bpy.context.scene
    image=bpy.data.images.load(str(src/(weapon+'_baked.tga')))
    width=max(image.size[0],2048)
    target=bpy.data.images.new(weapon,width=width,height=width,alpha=False)
    mat=bpy.data.materials.new('Reproject')
    model.data.materials.append(mat)
    mat.use_nodes=True
    nodes=mat.node_tree.nodes
    links=mat.node_tree.links
    tex=nodes.new('ShaderNodeTexImage')
    tex.image=image
    tex.extension='EXTEND'
    coords=nodes.new('ShaderNodeUVMap')
    coords.uv_map='Source'
    links.new(coords.outputs[0],tex.inputs['Vector'])
    emit=nodes.new('ShaderNodeEmission')
    links.new(tex.outputs[0],emit.inputs[0])
    links.new(emit.outputs[0],nodes.get('Material Output').inputs['Surface'])
    nodes.active=nodes.new('ShaderNodeTexImage')
    nodes.active.image=target
    model.data.uv_layers['Unwrapped'].active_render=True
    scene.render.engine='CYCLES'
    scene.cycles.device='CPU'
    scene.cycles.samples=4
    scene.render.threads_mode='FIXED'
    scene.render.threads=5
    bpy.ops.object.bake(type='EMIT',margin=7,margin_type='EXTEND',uv_layer='Unwrapped')
    target.filepath_raw=str(dest/(weapon+'_baked.tga'))
    target.file_format='TARGA'
    target.save()


# Cosine cutoff and whether a continuous shell may cross material slots.
# Choices measured by front/top seam length and atlas occupancy.
UNWRAP={
    "gauntlet": (.43, False), "grenadel": (.43, False),
    "lightning": (.43, True), "machinegun": (.65, True),
    "railgun": (.65, True), "rocketl": (.65, True),
    "shotgun": (.65, True), "plasma": (None, True),
}


def classic(assets,output):
    for f in sorted((assets/'models/ova/oa').rglob('*.md3')):
        if '_' in f.stem and not f.stem.endswith('_barrel'):
            continue
        m=load_model(f.read_bytes())
        dest=output/f.relative_to(assets).with_name(f.stem+'_hq.md3')
        write_model(dest,m,bevel_charts(weapon_charts(m,'panel')))


def export(assets, output, weapon):
    src=assets/'models/ova/weapons'
    dest=output/'models/ova/hq'
    dest.mkdir(parents=True,exist_ok=True)
    names=[weapon]+(['gauntlet_barrel'] if weapon=='gauntlet' else [])
    models=[load_model((src/(n+'.md3')).read_bytes()) for n in names]
    charts=[weapon_charts(m,'panel') for m in models]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mesh=unwrap([c for group in charts for c in group],*UNWRAP[weapon])
    bake(mesh,src,dest,weapon)
    coords=iter(mesh.data.uv_layers['Unwrapped'].data)
    for name,m,group in zip(names,models,charts):
        new=[]
        for h,buf,faces in group:
            v=list(VERTEX.iter_unpack(buf[h[10]:h[11]]))
            ids,verts,uv,tris={},[],[],[]
            for tri in faces:
                face=[]
                for k in tri:
                    s,t=next(coords).uv
                    assert math.isfinite(s+t) and -.001<=s<=1.001 and -.001<=t<=1.001
                    key=v[k],s,t
                    if key not in ids:
                        ids[key]=len(verts)
                        verts.append(v[k])
                        uv.append((s,1-t))
                    face.append(ids[key])
                tris.append(tuple(face))
            buf=bytearray(buf)
            for i in range(h[4]):
                pos=h[8]+i*68
                shader=bytes(buf[pos:pos+64]).split(b'\0')[0]
                shader=shader.replace(b'models/ova/weapons/',b'models/ova/hq/')
                buf[pos:pos+64]=shader.ljust(64,b'\0')
            # The model-space overlay supersedes the legacy stain slots.
            if weapon=='gauntlet' and h[4]>1:
                h=list(h)
                h[4]=1
            new.append(repack_surface(h,buf,verts,uv,tris))
        write_model(dest/(name+'.md3'),m,new)
        write_model(output/'models/ova/weapons'/(name+'_hq.md3'),m,bevel_charts(new))


def write_model(path,m,charts):
    parts=[part for chart in charts for part in split_surface(*chart)]
    assert 0<len(parts)<=32
    header=list(m.header)
    header[6]=len(parts)
    header[11]=header[10]+sum(map(len,parts))
    path.parent.mkdir(parents=True,exist_ok=True)
    data=HEADER.pack(*header)+m.frames+m.tags+b''.join(parts)
    assert load_model(data).tags==m.tags
    path.write_bytes(data)


if __name__=='__main__':
    args=sys.argv[sys.argv.index('--')+1:]
    assets,output=map(Path,args[:2])
    if not args[2:] or 'oa' in args[2:]:
        classic(assets,output)
    for weapon in args[2:] or UNWRAP:
        if weapon=='oa':
            continue
        export(assets,output,weapon)
        print('UNWRAPPED',weapon,flush=True)
