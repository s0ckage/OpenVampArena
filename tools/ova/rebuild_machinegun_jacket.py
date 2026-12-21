# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with Blender 3.6, factory defaults and --disable-autoexec on the v1 master."""
import bpy,bmesh,math,sys
from pathlib import Path
from mathutils import Vector
sys.path.insert(0,str(Path(__file__).resolve().parent))
from refine_ova_machinegun import mesh_object,cut

def rebuild():
    scene=bpy.context.scene
    assert scene.get('ova_machinegun_cooling_layout')=='paired-staggered-round-16-v1'
    obj=scene.objects['Brushed alloy']
    bm=bmesh.new()
    bm.from_mesh(obj.data)
    lo,hi=13.70,21.04
    for x in (lo,hi):
        bmesh.ops.bisect_plane(bm,geom=[*bm.verts,*bm.edges,*bm.faces],dist=1e-5,
                               plane_co=(x,0,0),plane_no=(1,0,0))
    def ring(x,outer):
        verts=[v for v in bm.verts if abs(v.co.x-x)<.0001 and
               (max(abs(v.co.y),abs(v.co.z-.15))>1.6)==outer]
        assert len(verts)==8,len(verts)
        return sorted(verts,key=lambda v:math.atan2(v.co.z-.15,v.co.y))
    ends=[(ring(x,True),ring(x,False)) for x in (lo,hi)]
    bmesh.ops.delete(bm,geom=[f for f in bm.faces if lo<f.calc_center_median().x<hi],context='FACES')
    def bridge(a,b,material):
        for i in range(8):
            f=bm.faces.new((a[i-1],a[i],b[i],b[i-1]))
            f.material_index=material
    bridge(ends[0][0],ends[1][0],0)
    # A thin eight-sided shroud with short transitions at the two solid collars.
    inner=[]
    for (outer,cap),x in zip(ends,(lo+.13,hi-.13)):
        wall=[bm.verts.new((x,v.co.y*.956,.15+(v.co.z-.15)*.956)) for v in outer]
        bridge(wall,cap,1)
        inner.append(wall)
    bridge(inner[0],inner[1],1)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    assert all(e.is_manifold for e in bm.edges)
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()
    # A small chamfer catches light, dark cylindrical walls face the bore.
    vertices=[];faces=[];openings=[]
    for sign in (-1,1):
        for top in (True,False):
            normal=Vector((0,sign*.819,.796)).normalized() if top else Vector((0,sign,0))
            across=normal.cross(Vector((1,0,0)))
            for j in range(4):
                x=(14.48 if top else 15.23)+1.70*j
                p=Vector((x,sign*1.942,2.0805)) if top else Vector((x,sign*2.34,.63))
                openings.append((p,normal))
                radius=.394 if top else .385
                segs=16
                for k,(offset,r) in enumerate([(-.38,radius),(-.056,radius),(.05,radius+.105),(.26,radius+.105)]):
                    start=len(vertices)
                    for i in range(segs):
                        a=i*math.tau/segs
                        vertices.append(p+normal*offset+across*(r*math.sin(a))+Vector((r*math.cos(a),0,0)))
                    if k in (0,3):
                        faces.append(tuple(range(start,start+segs)))
                    if k:
                        for i in range(segs):
                            a=start+i;b=start+(i+1)%segs
                            faces.append((a-segs,b-segs,b,a))
    cut(obj,mesh_object('Jacket vent cutters',vertices,faces,bpy.data.materials['Graphite Front']))
    bpy.context.view_layer.update()
    bm=bmesh.new();bm.from_mesh(obj.data)
    assert all(e.is_manifold for e in bm.edges)
    for f in bm.faces:
        c=f.calc_center_median()
        if not lo<c.x<hi:continue
        for p,n in openings:
            if abs(p.x-c.x)>.55 or (p-c).length>.62:continue
            if abs(f.normal.x)>.01 or abs(f.normal.dot(n))<.92:
                f.material_index=2 if (c-p).dot(n)>-.055 else 1
                break
    bm.to_mesh(obj.data);bm.free();obj.data.update()
    bpy.context.view_layer.update()
    for p,n in openings:
        # Probe the entire clear radius, also at the wide-FOV oblique angle.
        for t in (0,.5,1,1.65):
            direction=(-n+Vector((-t,0,0))).normalized()
            for i in range(9):
                u=p if not i else p+Vector((.136*math.cos(math.pi*i/4),0,0))+n.cross(Vector((1,0,0)))*(.136*math.sin(math.pi*i/4))
                if obj.ray_cast(u-direction*.15,direction,distance=.48)[0]:
                    raise RuntimeError('Blocked vent at '+str(p))
    scene['ova_machinegun_cooling_layout']='centered-thin-jacket-16-v2'
    print('JACKET PASS',len(openings),'openings,',len(obj.data.polygons),'faces')
if __name__=='__main__':
    rebuild()
    output=Path(sys.argv[sys.argv.index('--')+1]).resolve()
    assert output!=Path(bpy.data.filepath).resolve()
    bpy.ops.wm.save_as_mainfile(filepath=str(output),compress=True)
