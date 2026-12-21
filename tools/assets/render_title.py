# SPDX-License-Identifier: GPL-2.0-or-later
# Blender 3.6 Cycles. blender -b --factory-startup -P render_title.py -- frames ova10.pk3
# The Cycles lighting and contact mesh setup are adapted from OverQuake.
import zipfile, struct
import bpy as b, math, os, random, sys
from math import sin, cos, radians as rad, exp, pi
from mathutils import Vector, Matrix
from pathlib import Path
args=sys.argv[sys.argv.index('--')+1:]
out=Path(args[0]).resolve()
out.mkdir(exist_ok=True,parents=True)
b.ops.wm.read_factory_settings(use_empty=True)
S=b.context.scene
S.render.engine='CYCLES'
pr=b.context.preferences.addons['cycles'].preferences
pr.compute_device_type='OPTIX'
pr.get_devices()
for dev in pr.devices:
    dev.use=dev.type=='OPTIX'
    print(dev.name,dev.use)
if any(d.use for d in pr.devices) and not os.environ.get('OVA_CYCLES_CPU'):
    S.cycles.device='GPU'
S.cycles.samples=9
S.cycles.max_bounces=5
S.cycles.diffuse_bounces=1
S.cycles.glossy_bounces=4
S.cycles.use_denoising=True
S.cycles.use_adaptive_sampling=False
S.render.use_persistent_data=True
S.render.resolution_x=1536
S.render.resolution_y=864
S.render.image_settings.file_format='JPEG'
S.render.image_settings.quality=96
S.view_settings.view_transform='Filmic'
S.view_settings.look='Medium High Contrast'
S.world=b.data.worlds.new('Night')
S.world.color=(.004,.003,.003)
def create(name,data,group=None):
    obj=b.data.objects.new(name,data)
    S.collection.objects.link(obj)
    obj.parent=group
    return obj
def alloy(name,c,metal,rough,grain,depth):
    m=b.data.materials.new(name)
    m.use_nodes=True
    tree=m.node_tree
    p=tree.nodes.get('Principled BSDF')
    p.inputs['Base Color'].default_value=(*c,1.)
    p.inputs['Metallic'].default_value=metal
    p.inputs['Roughness'].default_value=rough
    noise=tree.nodes.new('ShaderNodeTexNoise')
    noise.inputs['Scale'].default_value=grain
    noise.inputs['Detail'].default_value=5
    noise.inputs['Roughness'].default_value=.65
    tree.links.new(tree.nodes.new('ShaderNodeTexCoord').outputs['Object'],noise.inputs[0])
    bump=tree.nodes.new('ShaderNodeBump')
    bump.inputs['Distance'].default_value=depth
    bump.inputs['Strength'].default_value=.32
    tree.links.new(noise.outputs[0],bump.inputs['Height'])
    tree.links.new(bump.outputs[0],p.inputs['Normal'])
    r=tree.nodes.new('ShaderNodeMapRange')
    r.inputs[3].default_value=rough-.13
    r.inputs[4].default_value=rough+.13
    tree.links.new(noise.outputs[0],r.inputs[0])
    tree.links.new(r.outputs[0],p.inputs['Roughness'])
    return m
def aim(o,xyz,target=(0,.24,0)):
    o.location=xyz
    z=(Vector(xyz)-Vector(target)).normalized()
    x=Vector((0,1,0)).cross(z).normalized()
    o.rotation_euler=Matrix((x,z.cross(x),z)).transposed().to_euler()
def box(xyz,r,h,color):
    data=b.data.lights.new('Strip','AREA')
    data.color=color
    data.shape='RECTANGLE'
    data.size=r
    data.size_y=h
    o=create('Light',data)
    aim(o,xyz)
    return o
# Camera matches the fitted title in the UI. Units here are metres.
# Only the free effects appear in these transparent frames. The UI draws
# the original title separately and multiplies the stain by its coverage.
S.render.resolution_x=512
S.render.resolution_y=256
S.render.image_settings.file_format='TARGA'
S.render.image_settings.color_mode='RGBA'
S.render.film_transparent=True
S.cycles.samples=24
S.use_nodes=False
S.world.color=(.017,.008,.008)
cam=create('Camera',b.data.cameras.new('Camera'))
S.camera=cam
cam.data.type='ORTHO'
cam.data.ortho_scale=11
aim(cam,(0,3.7,26),(0,1.1,0))
key=box((-2.8,4.2,3.8),3.6,.68,(1,.93,.88))
fill=box((3.1,1.7,2.3),.95,2.7,(1,.36,.19))
rim=box((-.6,2,-2.4),3,.54,(1,.24,.135))
front=box((0,1.1,5),6,1.2,(1,.96,.92))
# Project the actual contact points on the lettering into camera space.
anchors=[(x*.0544,.83875-y*.0544,t) for x,y,t in (
    (-36,-1,.61),(-24,6,1.25),(-14,2,.37),(-10,-5,.95),
    (2,6,.52),(11,3,1.13),(24,-1,.78),(28,5,1.36),
    (40,-1,.46),(-41,4,.93))]
def build(pack):
    blood=alloy('Wet crimson',(.188,.001,.002),.05,.215,9,.006)
    flesh=alloy('Organic',(.235,.006,.011),.05,.36,6,.18)
    chunks=[]
    with zipfile.ZipFile(pack) as z:
        for name in ('arm','heart','lungs','leg','hand','torso','foot'):
            data=z.read('models/ova_gore/animated/'+name+'.md3')
            assert data[:4]==b'IDP3'
            offset=struct.unpack_from('<I',data,100)[0]
            vs,fs=[],[]
            while offset<len(data):
                nv,nt,indices,_,_,points,length=struct.unpack_from('<7I',data,offset+80)
                assert length and offset+length<=len(data)
                fs.extend([tuple(len(vs)+v for v in struct.unpack_from('<3I',data,offset+indices+12*j)[::-1]) for j in range(nt)])
                vs.extend([tuple(x/64 for x in struct.unpack_from('<3h',data,offset+points+8*j)) for j in range(nv)])
                offset+=length
            mesh=b.data.meshes.new(name)
            mesh.from_pydata(vs,[],fs)
            for face in mesh.polygons:face.use_smooth=True
            mesh.materials.append(flesh)
            chunks.append(mesh)
    # Each mesh gets a rigid transform, including rolling around its actual
    # support vertex. Low speed impacts lose spin through wet contact.
    from mathutils import Quaternion
    import bmesh
    for mesh in chunks:
        bm=bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.holes_fill(bm,edges=[e for e in bm.edges if e.is_boundary],sides=0)
        bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
        bm.to_mesh(mesh)
        bm.free()
    tr=flesh.node_tree
    surface=tr.nodes.get('Principled BSDF')
    veins=tr.nodes.new('ShaderNodeTexNoise')
    veins.inputs['Scale'].default_value=5
    veins.inputs['Detail'].default_value=6
    ramp=tr.nodes.new('ShaderNodeValToRGB')
    ramp.color_ramp.elements[0].position=.31
    ramp.color_ramp.elements[0].color=(.021,.0003,.0004,1)
    ramp.color_ramp.elements[1].position=.74
    ramp.color_ramp.elements[1].color=(.58,.127,.071,1)
    ramp.color_ramp.elements.new(.6).color=(.246,.005,.004,1)
    tr.links.new(veins.outputs[0],ramp.inputs[0])
    tr.links.new(ramp.outputs[0],surface.inputs['Base Color'])
    surface.inputs['Roughness'].default_value=.29
    b.ops.mesh.primitive_ico_sphere_add(subdivisions=2,radius=1)
    ball=b.context.object.data
    ball.materials.append(blood)
    for face in ball.polygons:face.use_smooth=True
    b.data.objects.remove(b.context.object,do_unlink=True)
    rng=random.Random(2358)
    r=rng.uniform
    flights=[]
    pools=[]
    def pool(x,z,size,delay):
        phase=r(0,6.28)
        pts=[(0,.011,0)]
        faces=[]
        n=64
        for k in range(3):
            for j in range(n):
                a=j*2*pi/n
                radius=(.73,.97,1)[k]*(1+.18*sin(3*a+phase)+.12*sin(5*a-phase)+.052*cos(11*a+phase)+.036*sin(19*a))
                pts.append((cos(a)*radius,(.009,.007,-.003)[k],sin(a)*radius))
                p=1+k*n+j
                q=1+k*n+(j+1)%n
                faces.append((0,q,p) if k==0 else (p-n,q-n,q,p))
        m=b.data.meshes.new('Spill')
        m.from_pydata(pts,[],faces)
        for poly in m.polygons:poly.use_smooth=True
        m.materials.append(blood)
        obj=create('Spill',m)
        obj.location=(x,.003+r(0,.002),z)
        pools.append((obj,size,r(.45,1),delay))

    # Floor contact uses the rotated support vertex. The incident velocity
    # points out from the runner's chest across a short fan of wet fragments.
    # Once caught, a piece creeps, detaches, rotates, and loses momentum
    # through a short rebound and a friction-limited slide.
    gravity=15.8
    launch_points=anchors
    for j in range(210):
        big=j<23
        cling=j<10 or 23<=j<49
        obj=create('Fragment',chunks[j%7].copy() if big else ball)
        obj.rotation_mode='QUATERNION'
        if big:
            mod=obj.modifiers.new('Smooth','SUBSURF')
            mod.render_levels=1
        radius=r(.092,.144) if big else r(.007,.026)
        start=Vector((r(-.27,.27),r(.62,1.42),r(.22,.5)))
        spin=Vector((r(-11,11),r(-16,16),r(-8,8)))
        rot=Quaternion(Vector((r(-1,1),.78,r(-1,1))).normalized(),r(0,6))
        verts=[v.co*(radius/7) for v in obj.data.vertices] if big else []
        arrival=r(.025,.058)
        hold=0
        target=None
        if cling:
            x,y,hold=launch_points[j%len(launch_points)]
            if not big:
                x+=r(-.08,.08)
                y+=r(-.055,.065)
                hold+=r(-.12,.12)
            target=Vector((x,y,r(.26,.48)))
            velocity=(target-start)/arrival+Vector((0,gravity*.5*arrival,0))
        else:
            velocity=Vector((r(-6.0,5.35),r(-5.6,-1.2) if big and j%3==0 else r(-2.6,6.1),r(-.3,2.4)))
        p=start.copy()
        v=velocity.copy()
        landed=False
        sticking=False
        history=[]
        for k in range(241):
            t=k/120
            if cling and arrival<=t<hold:
                sticking=True
                p=target-Vector((0,.09*((t-arrival)/(hold-arrival))**3,0))
                v=Vector(((target.x-start.x)*.16,-.27/(hold-arrival),.2))
            elif k:
                sticking=False
                if not landed:
                    v.y-=gravity/120
                p+=v/120
                if spin.length>.001:
                    rot=Quaternion(spin.normalized(),spin.length/120)@rot
                depth=radius
                if big and p.y<.4:
                    n=rot.inverted()@Vector((0,-1,0))
                    depth=max(n.dot(pt) for pt in verts)
                if p.y<=depth or landed:
                    p.y=depth
                    if not landed:
                        if big:r(.21,.56)  # retain the original flight sequence
                        v.y=max(0,-v.y*.13) if big else 0
                        v.x*=.28
                        v.z*=.26
                        spin*=.34
                        landed=v.y<.57
                    if landed:
                        v.y=0
                        v*=max(0,1-.079/max(.001,v.length))
                        spin*=.83
            history.append((p.copy(),rot.copy(),landed,sticking))
        if big:
            # Settle onto a broad face. Approximate the actual support
            # plane after subdivision, then check the lowest vertex at
            # each intermediate orientation. Reorient about the contact
            # point so a long mesh cannot balance on one end.
            idx=next(k for k,(_,_,rest,_) in enumerate(history) if rest)
            centre,first,_,_=history[idx]
            down=Vector((0,-1,0))
            def settle_cost(axis):
                n=axis.normalized()
                support=max(n.dot(v) for v in verts)
                tilt=1-(first@n).dot(down)
                return support+.08*radius*tilt
            directions=[Vector((a,b,c)) for a in (-1,0,1) for b in (-1,0,1)
                        for c in (-1,0,1) if a or b or c]
            normal=min(directions,key=settle_cost).normalized()
            for angle in (.30,.12,.055):
                normal=min((normal+i*angle for i in directions+[Vector()]),
                           key=settle_cost).normalized()
            last=(first@normal).rotation_difference(down)@first
            final_x=history[-1][0].x
            end_x=2.10*math.tanh(final_x/2.10)
            depth=.88+.23*sin(j*2.83)
            settle_start=max(18,int(hold*120))
            for k,(p,q,rest,gripped) in enumerate(history):
                f=max(0,min(1,(k-settle_start)/max(1,idx-settle_start)))
                f=f*f*(3-2*f)
                p.x+=(end_x-final_x)*f
                p.z+=(depth-p.z)*f
                if k>=idx:
                    u=min(1,(k-idx)/max(1,min(21,228-idx)))
                    u=1-(1-u)**3
                    q=first.slerp(last,u)
                    p.y=-min((q@v).y for v in verts)*.86
                    history[k]=(p,q,rest,gripped)
            assert history[-1][2] and abs(history[-1][0].y+min((last@v).y for v in verts))<.05
            rng_state=rng.getstate()
            pool(end_x,depth,max(.29,radius*4.6),idx/120)
            rng.setstate(rng_state)
        flights.append((obj,radius,history,big))
    for _ in range(12):
        pool(r(-1.36,1.1),r(.24,1.36),r(.55,1.12),r(.26,.63))
    def frame(t):
        for obj,radius,seq,big in flights:
            pos,rotation,rest,stuck=seq[min(240,round(t*120))]
            obj.location=pos
            obj.rotation_quaternion=rotation
            scale=radius/7 if big else radius
            obj.scale=(scale,scale,scale)
            if stuck:
                obj.scale=(scale*.92,scale*.84,scale*.66)
            if not big and rest:
                obj.rotation_quaternion=(1,0,0,0)
                obj.location.y=.007
                obj.scale=(scale*3.5,.007,scale*2.91)
            if big and rest:
                # Flatten the contact patch, including any post-impact roll.
                obj.location.y-=.005
        for obj,size,aspect,at in pools:
            grow=size*(1-exp(-4.4*max(0,t-at)))**.72
            obj.hide_render=t<=at
            obj.scale=(grow,1,grow*aspect)
    return frame

animate=build(args[1])
for i in (map(int,args[2:]) if len(args)>2 else range(49)):
    t=i/24
    animate(t)
    key.data.energy=242+430*exp(-15*t)
    front.data.energy=127
    rim.data.energy=350+270*exp(-14*t)
    fill.data.energy=94
    S.render.filepath=str(out/('%02d.tga'%i))
    b.ops.render.render(write_still=True)

# Bake wet deposits with the exact material and lights of the landing
# layer. They are clipped by the actual glyph coverage during playback.
if len(args)<=2:
    for obj in S.objects:
        if obj.type=='MESH':
            obj.hide_render=True
    coating=random.Random(453)
    b.ops.mesh.primitive_ico_sphere_add(subdivisions=3,radius=1)
    seed=b.context.object
    seed.data.materials.append(b.data.materials['Wet crimson'])
    for face in seed.data.polygons:
        face.use_smooth=True
    seed.hide_render=True
    for x,y,_ in anchors:
        for k in range(65):
            angle=coating.uniform(-pi,pi)
            d=coating.random()**2
            w=coating.uniform(.012,.069)*(1-.47*d)
            if k==0:w=.119
            obj=create('Deposit',seed.data)
            obj.location=(x+.55*d*cos(angle),y+.32*d*sin(angle),.32+coating.uniform(0,.024))
            obj.scale=(w*coating.uniform(1,1.8),w*.94,w*.57)
            obj.rotation_euler.z=angle*.3
    S.render.filepath=str(out/'stain.tga')
    b.ops.render.render(write_still=True)
