# SPDX-License-Identifier: GPL-2.0-or-later
"""Two fixed Major reference gestures using the existing original-rig exporter.

Reference review only. No Dance production or model-wide transfer. Both clips
retain the native reference endpoints, original skin and existing MD3 format.
"""
from pathlib import Path
from argparse import ArgumentParser
from hashlib import sha256
import sys,json,math,bpy
from mathutils import Matrix,Vector,Quaternion
sys.path.insert(0,str(Path(__file__).resolve().parent))
from author_major_rig import RIG_SHA,original_joints
from md3_blender_rig import Assets,animation_rows,tag_matrix
from source_armature_clip import register_source_pose,bake_armature_clip
from oa_integrated_rig import descendants,evaluated_source_meshes,temporary_fk_pose,solve_source_chain
from author_oa_integrated_taunts import evaluated_mesh
from prepare_hq_models import load_model,require
from author_oa_taunt_model import smooth,VERTEX
from prepare_taunt_model import surface_sections
from rigged_md3 import translation
from audit_md3_motion import audit

IDENTITY=Quaternion((1,0,0,0))
BICEPS_EXTRA_HOLD_FRAMES=10


def muscle_stage_frame(frame):
    # Insert half a second at the fully flexed pose; retain every later phase.
    return frame if frame<36 else max(36,frame-BICEPS_EXTRA_HOLD_FRAMES)


def frame_rotation(axis,normal):
    a=axis.normalized();b=(normal-a*normal.dot(a)).normalized()
    return Matrix((a,b,a.cross(b))).transposed()


def limb_frames(h,k,w,H,K,W):
    old=(k-h).cross(w-k);new=(K-H).cross(W-K)
    require(old.length>1e-4 and new.length>1e-4,'Undefined anatomical elbow plane')
    upper=frame_rotation(K-H,new)@frame_rotation(k-h,old).transposed()
    lower=frame_rotation(W-K,new)@frame_rotation(w-k,old).transposed()
    require(abs((K-H).length-(k-h).length)<1e-4 and abs((W-K).length-(w-k).length)<1e-4,'Reference limb length changed')
    return upper.to_quaternion(),lower.to_quaternion()


def elbow(h,w,u,l,pole):
    v=w-h;d=v.length
    require(abs(u-l)+1/64<d<u+l-1/64,'Reference hand target outside fixed-length reach')
    a=v/d;b=pole-a*pole.dot(a);require(b.length>1e-4,'Undefined reference elbow direction');b.normalize()
    x=(u*u+d*d-l*l)/(2*d)
    return h+a*x+b*math.sqrt(max(0,u*u-x*x))


def sample(keys,n,*,muscle=False):
    for a,b in zip(keys,keys[1:]):
        if a['frame']<=n<=b['frame']:
            progress=(n-a['frame'])/(b['frame']-a['frame']);t=smooth(progress)
            if muscle and a['phase'] in ('front','recoil') and b['phase']=='contact':
                # Accelerate into impact, then stop on the repeated contact keys.
                t=progress**3
            elif muscle and a['phase']=='contact' and b['phase']=='recoil':
                # Fast release near the chest, increasingly slow toward wind-up.
                t=1-(1-progress)**4
            return a,b,t
    raise ValueError('Outside reference keys')


def original_finger_frame(rig):
    bone=rig.pose.bones['lfing'];hand=rig.pose.bones['lhand']
    wrist=rig.matrix_world@hand.head;knuckle=rig.matrix_world@bone.head
    axis=(knuckle-wrist).normalized();direction=(rig.matrix_world@bone.tail-knuckle).normalized()
    palm=direction-axis*direction.dot(axis)
    require(palm.length>.01,'Original knuckle direction does not define a palm plane')
    palm.normalize();hinge=axis.cross(palm).normalized()
    native_angle=math.atan2(hinge.dot(axis.cross(direction)),axis.dot(direction))
    return palm,axis,hinge,knuckle,direction,1-native_angle/math.radians(90)


def finger_open_pose(rig,pose,amount,frame):
    palm,axis,hinge,knuckle,direction,native=frame
    opened=direction.rotation_difference(axis)
    rotation=Quaternion(hinge,math.radians(90*(1-amount)))@opened
    flex=translation(knuckle)@rotation.to_matrix().to_4x4()@translation(-knuckle)
    pose['lfing']=pose['lhand']@flex


def soften_reference_joint_seams(obj,rig):
    """Smooth only the observed original hard-weight seams, then rebind.

    This is temporary reference authoring. Original files, native endpoints,
    vertex order, UVs and materials remain unchanged. The original stance is
    explicitly restored after each local weight edit by inverse bind.
    """
    names={g.index:g.name for g in obj.vertex_groups}
    groups={g.name:g for g in obj.vertex_groups}
    weights={v.index:{names[g.group]:g.weight for g in v.groups
                     if g.weight>0 and names[g.group] in rig.data.bones
                     and rig.data.bones[names[g.group]].use_deform}
             for v in obj.data.vertices}
    neighbours={v.index:set() for v in obj.data.vertices}
    for edge in obj.data.edges:
        x,y=edge.vertices;neighbours[x].add(y);neighbours[y].add(x)
    baseline=evaluated_mesh(obj.name,bpy.context.evaluated_depsgraph_get())
    matrices={b.name:b.matrix@b.bone.matrix_local.inverted() for b in rig.pose.bones}
    to_rig=rig.matrix_world.inverted()@obj.matrix_world;from_rig=to_rig.inverted()
    edits=[]
    for allowed,branch in (({'lhand','lfing'},'lfing'),({'larm1','lclavicle','spine2'},'larm1')):
        eligible={i for i,row in weights.items() if row and set(row)<=allowed}
        mass=lambda i:sum(weights[i].values())
        side=lambda i:weights[i].get(branch,0)/mass(i)>=.5
        boundary={i for i in eligible if any(k in eligible and side(i)!=side(k) for k in neighbours[i])}
        for i in sorted(boundary):
            near=sorted({i,*[k for k in neighbours[i] if k in eligible]})
            old={k:v/mass(i) for k,v in weights[i].items()}
            blend=.8 if branch=='lfing' else .5
            new={k:(1-blend)*old.get(k,0)+blend*sum(weights[j].get(k,0)/mass(j) for j in near)/len(near) for k in sorted(allowed)}
            def blended(row):
                result=Matrix(((0,0,0,0),)*4)
                for k,v in row.items():result+=matrices[k]*v
                return result
            before=blended(old);after=blended(new)
            point=from_rig@after.inverted()@before@to_rig@obj.data.vertices[i].co
            for name in weights[i]:groups[name].remove([i])
            for name,value in new.items():
                if value>0:groups[name].add([i],value,'REPLACE')
            obj.data.vertices[i].co=point
            edits.append({'source_vertex':i,'before':old,'after':new,'seam':branch})
    obj.data.update();bpy.context.view_layer.update()
    actual=evaluated_mesh(obj.name,bpy.context.evaluated_depsgraph_get())
    error=max((a[0]-b[0]).length for a,b in zip(actual,baseline))
    require(error<.0001,'Seam rebind changed the original native stance')
    return {'method':'One-ring original skin-weight smoothing at measured hard-weight seams; exact inverse rebind to original stance',
            'edits':edits,'original_stance_maximum_displacement':error,
            'scope':'Temporary Major reference rig only, no source file or existing gameplay animation changed'}


def prepare_reference_forearm_twist(obj,rig):
    """Four temporary twist controls preserve the proximal elbow orientation.

    All controls start at the original forearm pose. Existing weights are
    split along that measured segment; no source file or topology is edited.
    """
    baseline=evaluated_mesh(obj.name,bpy.context.evaluated_depsgraph_get())
    parent=rig.pose.bones['larm2'];k=rig.matrix_world@parent.head
    w=rig.matrix_world@rig.pose.bones['lhand'].head;axis=w-k
    bones=[];bpy.context.view_layer.objects.active=rig;rig.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    original=rig.data.edit_bones['larm2']
    for i in range(1,5):
        bone=rig.data.edit_bones.new('ova_forearm_twist_'+str(i));bone.head=original.head;bone.tail=original.tail;bone.roll=original.roll
        bone.parent=original;bone.use_connect=False;bone.use_deform=True;bones.append(bone.name)
    bpy.ops.object.mode_set(mode='OBJECT');bpy.context.view_layer.update()
    source=obj.vertex_groups['larm2'];targets=[source,*[obj.vertex_groups.new(name=name) for name in bones]]
    edits=[]
    for vertex in obj.data.vertices:
        mass=next((group.weight for group in vertex.groups if group.group==source.index),0.)
        if mass<=0:continue
        along=(baseline[vertex.index][0]-k).dot(axis)/axis.length_squared
        fraction=smooth((along-.05)/.8);scaled=fraction*4;lo=min(3,int(scaled));t=scaled-lo
        source.remove([vertex.index]);targets[lo].add([vertex.index],mass*(1-t),'REPLACE')
        targets[lo+1].add([vertex.index],mass*t,'REPLACE')
        edits.append({'source_vertex':vertex.index,'forearm_fraction':along,'twist_fraction':fraction})
    bpy.context.view_layer.update();actual=evaluated_mesh(obj.name,bpy.context.evaluated_depsgraph_get())
    error=max((a[0]-b[0]).length for a,b in zip(actual,baseline))
    require(error<.0001,'Temporary twist controls changed the native source pose')
    return {'bones':bones,'original_stance_maximum_displacement':error,'weights':edits,
        'scope':'Temporary Major reference only; distributed pronation, proximal elbow stable, original topology/UVs/files unchanged'}


def bake_reference_pelvis(assets,rows,count,output):
    """Small source-rig pelvis setback; feet stay planted, legs retain length.

    Offline stationary review only. Native locomotion remains unchanged.
    """
    stock=load_model(assets.read('models/players/major/lower.md3'))
    frame=int(rows[22][0]-rows[13][0]+rows[6][0])
    rig=bpy.data.objects['Armature.001'];rig.data.pose_position='POSE'
    bpy.context.scene.frame_set(frame+1);bpy.context.view_layer.update()
    m,baseline,binding,fit=register_source_pose(stock,frame,('l_lower',));inv=m.inverted()
    j=original_joints(rig);parents={b.name:b.parent.name if b.parent else None for b in rig.pose.bones}
    obj=bpy.data.objects['l_lower'];names={g.index:g.name for g in obj.vertex_groups}
    branches={side:descendants(parents,side+'hip') for side in ('l','r')};vertex_side={}
    for vertex in obj.data.vertices:
        mass={side:sum(g.weight for g in vertex.groups if names[g.group] in bones) for side,bones in branches.items()}
        if max(mass.values())>0 and abs(mass['l']-mass['r'])>1e-6:vertex_side[vertex.index]=max(mass,key=mass.get)
    soles={side:min(point.z for point,_,index,_ in binding[0][1] if vertex_side.get(index)==side) for side in branches}
    pivot=(j['lhip']+j['rhip'])/2;axis=(inv.to_3x3()@Vector((0,1,0))).normalized()
    poses=[];checks=[]
    with temporary_fk_pose(rig) as apply:
        for n in range(count):
            stage=muscle_stage_frame(n)
            pride=smooth((stage-36)/8)*(1-smooth((stage-67)/10))
            shift=inv.to_3x3()@Vector((-.75*pride,0,0))
            pelvis=translation(shift)@translation(pivot)@Quaternion(axis,math.radians(6*pride)).to_matrix().to_4x4()@translation(-pivot)
            pose={name:pelvis.copy() for name in j};errors={};length_error=0.
            for side in branches:
                h,k,w=[j[side+suffix] for suffix in ('thigh','leg','foot')]
                first,second,_=solve_source_chain(h,k,w,pelvis@h-h,Vector(),carry_hinge=True)
                for name in descendants(parents,side+'thigh'):pose[name]=first
                for name in descendants(parents,side+'leg'):pose[name]=second
                for name in descendants(parents,side+'foot'):pose[name]=Matrix.Identity(4)
                length_error=max(length_error,abs((first@k-first@h).length-(k-h).length),
                    abs((second@w-second@k).length-(w-k).length),(first@k-second@k).length,(second@w-w).length)
            require(length_error<1e-4,'Pelvis reference changed leg lengths or ankle contact')
            apply(pose);deformed=evaluated_mesh('l_lower',bpy.context.evaluated_depsgraph_get())
            for side in branches:
                minimum=min(round((point+m@deformed[index][0]-baseline['l_lower'][index][0]).z*64)/64
                    for point,_,index,_ in binding[0][1] if vertex_side.get(index)==side)
                errors[side]=minimum-soles[side]
            require(max(abs(e) for e in errors.values())<=1/64,'Pelvis reference lifted or sank original soles')
            poses.append(pose);checks.append({'frame':n,'pride':pride,'pelvis_setback_native':.75*pride,
                'pelvis_pitch_degrees':6*pride,'length_attachment_error':length_error,'sole_errors':errors})
    payload,receipt=bake_armature_clip(stock,frame,('l_lower',),rig,poses,name='offensive',frame_msec=50,reference_preview=True)
    motion=audit(stock,load_model(payload),0,stock.header[4])
    require(motion['mechanical_deformation']=='PASS','Pelvis reference deformation retained; not accepted')
    (output/'lower_offensive.md3').write_bytes(payload)
    return {'source_stance':frame,'source_fit':fit,'native_endpoint_and_skin':receipt,'mechanical':motion,
        'pose_checks':checks,'sha256':sha256(payload).hexdigest(),
        'scope':'Stationary offline reference pelvis only; original feet planted through fixed-length source-leg IK; native gameplay leg independence not changed'}


def main():
    p=ArgumentParser(description=__doc__);p.add_argument('--gesture',choices=('come-here','muscle-chest'),required=True)
    for n in ('rig','assets','output'):p.add_argument(n,type=Path)
    a=p.parse_args(sys.argv[sys.argv.index('--')+1:]);require(not a.output.exists(),'Use a new reference directory');require(sha256(a.rig.read_bytes()).hexdigest()==RIG_SHA,'Wrong original Major source')
    a.output.mkdir(parents=True);bpy.ops.wm.open_mainfile(filepath=str(a.rig),use_scripts=False)
    with evaluated_source_meshes(('Armature','Armature.001','u_torso','l_lower','tag_torso','tag_head','tag_weapon')):
        assets=Assets('oa',a.assets);stock=load_model(assets.read('models/players/major/upper.md3'));rows=animation_rows(assets.read('models/players/major/animation.cfg'));frame=int(rows[11][0]);rig=bpy.data.objects['Armature'];rig.data.pose_position='POSE';bpy.context.scene.frame_set(frame+1);bpy.context.view_layer.update()
        twist_controls=prepare_reference_forearm_twist(bpy.data.objects['u_torso'],rig) if a.gesture=='muscle-chest' else None
        seam_repair=soften_reference_joint_seams(bpy.data.objects['u_torso'],rig);m,baseline,binding,registration=register_source_pose(stock,frame,('u_torso',));inv=m.inverted();j=original_joints(rig);parents={b.name:b.parent.name if b.parent else None for b in rig.pose.bones}
        h,k,w=[j[n] for n in ('larm1','larm2','lhand')];H0,K0,W0=[m@q for q in (h,k,w)];u=(k-h).length;l=(w-k).length;side=1 if H0.y>(m@j['spine2']).y else -1
        native_up=Vector((0,0,1));native_side=Vector((0,side,0));source_up=(inv.to_3x3()@native_up).normalized();source_lateral=(inv.to_3x3()@Vector((0,1,0))).normalized()
        finger_frame=original_finger_frame(rig);palm=finger_frame[0];collar=j['lclavicle'];root=j['spine'];keys=[];contacts=[]
        obj=bpy.data.objects['u_torso'];group_names={g.index:g.name for g in obj.vertex_groups}
        weights={v.index:{group_names[g.group]:g.weight for g in v.groups} for v in obj.data.vertices}
        chest_ids=[i for i,(_,_,index,_) in enumerate(binding[0][1]) if sum(weights[index].get(b,0) for b in ('spine','spine2','breasts','lclavicle','rclavicle'))>.8]
        hand_ids=[i for i,(_,_,index,_) in enumerate(binding[0][1]) if sum(weights[index].get(b,0) for b in ('lhand','lfing'))>.8]
        straight_wrist=finger_frame[1].rotation_difference((w-k).normalized())
        strike_solution={};strike_sample_stats={}
        if a.gesture=='muscle-chest':
            from mathutils.bvhtree import BVHTree
            surface=binding[0][1];source_points=[row[0] for row in surface]
            chest_faces=[face for face in surface_sections(stock.surfaces[0])[4]
                         if all(index in chest_ids for index in face)]
            require(chest_faces,'Original chest contact surface absent')
            chest_tree=BVHTree.FromPolygons(source_points,chest_faces,all_triangles=True)
            hand_faces=[face for face in surface_sections(stock.surfaces[0])[4]
                        if all(index in hand_ids for index in face)]
            ray_x=max(p.x for p in source_points)+64
            # Keep the raised elbow outside for two same-side upper-
            # chest impact. The free hand makes a short downward approach.
            biceps_direction=Vector((.23,side*.96,-.15)).normalized()
            biceps_direction=(Quaternion(native_up,-side*math.radians(25))@biceps_direction).normalized()
            biceps_azimuth=math.atan2(side*biceps_direction.y,biceps_direction.x)
            baseline_biceps_depression=math.asin(-biceps_direction.z)
            biceps_depression=baseline_biceps_depression-math.radians(5)
            biceps_direction=Vector((math.cos(biceps_depression)*math.cos(biceps_azimuth),
                side*math.cos(biceps_depression)*math.sin(biceps_azimuth),-math.sin(biceps_depression)))
            azimuth=math.radians(45);depression=baseline_biceps_depression+math.radians(10)
            windup_depression=depression+math.radians(5)
            forearm_roll_degrees=90.
            strike_upper=Vector((math.cos(depression)*math.cos(azimuth),
                side*math.cos(depression)*math.sin(azimuth),-math.sin(depression)))
            # Determine the carried elbow plane from the actual sternum
            # surface and the fixed elbow position, rather than wrist twists.
            chest_midline=(m@j['spine2']).y
            sternum_y=chest_midline+side*abs(H0.y-chest_midline)*.55
            pectoral=[]
            for scan in range(17):
                z=(m@j['spine2']).z+(H0.z-(m@j['spine2']).z)*scan/16
                hit,_,_,_=chest_tree.ray_cast(Vector((ray_x,sternum_y,z)),Vector((-1,0,0)))
                if hit is not None:pectoral.append(hit)
            require(pectoral,'Original same-side pectoral surface absent')
            sternum=max(pectoral,key=lambda point:point.x)
            # Compensate the lower elbow with a small forearm lift toward
            # the same upper-pectoral area; target comes from the real chest.
            forearm_lift=u*(math.sin(depression)-math.sin(baseline_biceps_depression))*.5
            contact_direction=(sternum+native_up*forearm_lift-(H0+strike_upper*u)).normalized()
            strike_bend=(contact_direction-strike_upper*contact_direction.dot(strike_upper)).normalized()

        def strike_pose(bend_degrees,*,windup=False):
            upper_axis=(Vector((math.cos(windup_depression)*math.cos(azimuth),
                side*math.cos(windup_depression)*math.sin(azimuth),-math.sin(windup_depression))) if windup else strike_upper)
            angle=math.radians(bend_degrees);K=H0+upper_axis*u;bend_axis=strike_bend
            # Preserve a real elbow hinge while raising the front-view pose.
            # Latest adjustment lowers only the pre-strike upper arm by5deg
            # and raises its forearm another5deg; preserve chest contact.
            lower=load_model(assets.read('models/players/major/lower.md3'))
            lf=int(rows[22][0]-rows[13][0]+rows[6][0]);torso=tag_matrix(lower,lf,'tag_torso').to_quaternion()
            pitch=-7 if windup else -10
            body=(Quaternion(native_up,math.radians(-3*.25))@Quaternion(Vector((0,1,0)),math.radians(-pitch*.7))@
                  Quaternion(native_up,math.radians(-3*.75))@Quaternion(Vector((0,1,0)),math.radians(pitch*1.5)))
            world=Quaternion(Vector((0,1,0)),math.radians(6))@torso@body
            raised=math.radians(37. if windup else 10.318)
            normal=world.inverted()@Vector((0,side*math.sin(raised),math.cos(raised)))
            plane=normal-upper_axis*normal.dot(upper_axis)
            require(plane.length>.001,'Undefined front-view forearm plane');plane.normalize()
            lateral=upper_axis.cross(plane).normalized()
            ratio=-upper_axis.dot(normal)*math.cos(angle)/(math.sin(angle)*plane.dot(normal))
            require(abs(ratio)<1,'Raised front-view forearm outside fixed-hinge reach')
            sign=1 if lateral.dot(bend_axis)>=0 else -1
            bend_axis=plane*ratio+lateral*(sign*math.sqrt(1-ratio*ratio))
            W=K+(upper_axis*math.cos(angle)+bend_axis*math.sin(angle))*l
            qs,qt=limb_frames(h,k,w,inv@H0,inv@K,inv@W)
            qc=IDENTITY.slerp(qs,.2).normalized();C=translation(collar)@qc.to_matrix().to_4x4()@translation(-collar)
            H=C@h
            K=H+qs@(k-h);W=K+qt@(w-k)
            U=translation(H)@qs.to_matrix().to_4x4()@translation(-h)
            F=translation(K)@qt.to_matrix().to_4x4()@translation(-k)
            Hand=translation(W)@(qt@Quaternion((w-k).normalized(),math.radians(forearm_roll_degrees))@straight_wrist).to_matrix().to_4x4()@translation(-w)
            pose={name:Matrix.Identity(4) for name in j}
            for name in descendants(parents,'lclavicle'):pose[name]=C
            for name in descendants(parents,'larm1'):pose[name]=U
            for name in descendants(parents,'larm2'):pose[name]=F
            for i,name in enumerate(twist_controls['bones'],1):
                qtwist=qt@Quaternion((w-k).normalized(),math.radians(forearm_roll_degrees*i/4))
                pose[name]=translation(K)@qtwist.to_matrix().to_4x4()@translation(-k)
            for name in descendants(parents,'lhand'):pose[name]=Hand
            finger_open_pose(rig,pose,0,finger_frame)
            return qc,qs,qt,H,K,W,pose

        def strike_gap(bend_degrees):
            qc,qs,qt,H,K,W,pose=strike_pose(bend_degrees)
            with temporary_fk_pose(rig) as apply:
                apply(pose);actual=evaluated_mesh('u_torso',bpy.context.evaluated_depsgraph_get())
                all_points=[point+m@actual[index][0]-baseline['u_torso'][index][0]
                            for point,_,index,_ in binding[0][1]]
                points={i:all_points[i] for i in hand_ids}
            posed_chest_tree=BVHTree.FromPolygons(all_points,chest_faces,all_triangles=True)
            samples=list(points.values())
            samples.extend(sum((points[i] for i in face),Vector())/3 for face in hand_faces)
            strike_sample_stats.update(low=[min(p[i] for p in samples) for i in range(3)],high=[max(p[i] for p in samples) for i in range(3)])
            gaps=[]
            for point in samples:
                # Keep original triangles intact; clipping faces by centroid
                # removed real chest coverage and exposed the back surface.
                if not (m@j['spine2']).z <= point.z <= H0.z:continue
                if side*(point.y-chest_midline)<.5:continue
                hit,_,_,_=posed_chest_tree.ray_cast(Vector((ray_x,point.y,point.z)),Vector((-1,0,0)))
                if hit is not None:gaps.append(point.x-hit.x)
            return min(gaps) if gaps else None

        def make_strike_key(n,kind,pitch,yaw):
            if not strike_solution:
                previous=None;contact_trace=[]
                for angle in range(65,151):
                    gap=strike_gap(angle);contact_trace.append({'elbow_bend':angle,'gap':gap,**strike_sample_stats})
                    if gap is not None and gap<=.04:
                        require(previous is not None,'No outside pose before fist contact')
                        lo,hi=previous,float(angle)
                        for _ in range(22):
                            mid=(lo+hi)/2;value=strike_gap(mid)
                            if value is None or value>.04:lo=mid
                            else:hi=mid
                        strike_solution.update(bend_degrees=(lo+hi)/2,
                            actual_skin_gap=strike_gap((lo+hi)/2),
                            method='Fixed shoulder; one elbow hinge, actual skinned fist samples ray-tested against original chest triangles')
                        break
                    if gap is not None:previous=float(angle)
                (a.output/'CONTACT-TRACE.json').write_text(json.dumps({'trace':contact_trace,'solution':strike_solution,'chest_faces':len(chest_faces),'sternum':list(sternum),'strike_upper':list(strike_upper),'hand_side':side,'midline':chest_midline},indent=2))
                require(strike_solution and abs(strike_solution['actual_skin_gap']-.04)<.01,'Elbow-only fist contact not found')
            # A right-angle elbow defines the compact pre-strike position.
            bend=strike_solution['bend_degrees'] if kind=='contact' else 90.
            qc,qs,qt,H,K,W,_=strike_pose(bend,windup=kind!='contact')
            if kind=='contact':contacts.append({'key':n,'type':kind,'wrist_target_native':list(m@W),**strike_solution})
            return {'frame':n,'collar':qc,'upper':(qc.inverted()@qs).normalized(),
                'lower':(qs.inverted()@qt).normalized(),
                'body':Quaternion(source_up,math.radians(yaw))@Quaternion(source_lateral,math.radians(pitch)),
                'body_pitch':Quaternion(source_lateral,math.radians(pitch)),
                'body_yaw':Quaternion(source_up,math.radians(yaw)),
                'wrist':straight_wrist.copy(),'look':0.,'phase':kind,'open':0.,'forearm_pronation_degrees':forearm_roll_degrees}

        def make_key(n,kind,pitch=0.,yaw=0.,openness=0.):
            if a.gesture=='muscle-chest' and kind in ('front','recoil','contact'):
                return make_strike_key(n,kind,pitch,yaw)
            if kind=='rest':return {'frame':n,'collar':IDENTITY.copy(),'upper':IDENTITY.copy(),'lower':IDENTITY.copy(),'body':IDENTITY.copy(),'body_pitch':IDENTITY.copy(),'body_yaw':IDENTITY.copy(),'wrist':IDENTITY.copy(),'look':0.,'phase':kind,'open':finger_frame[-1]}
            if kind=='point':
                W=H0+Vector(((u+l)*.97,side*(u+l)*.08,-(u+l)*.1));K=elbow(H0,W,u,l,Vector((0,side*.4,-1)))
            elif kind.startswith('flex-'):
                # Shoulder slightly forward; actual elbow interior narrows
                # gradually from102 through90 to62 degrees. The forearm
                # remains a single straight segment with a carried wrist.
                upper_direction=biceps_direction
                upright=(native_up-upper_direction*native_up.dot(upper_direction)).normalized()
                interior={'flex-initial':102.,'flex-square':90.,'flex-deep':62.}[kind]
                bend=math.radians(180-interior)
                if a.gesture=='muscle-chest':
                    # Forward means +X in the rendered side view. Open the
                    # measured elbow hinge; do not roll the wrist or shoulder.
                    lower=load_model(assets.read('models/players/major/lower.md3'))
                    lf=int(rows[22][0]-rows[13][0]+rows[6][0]);torso=tag_matrix(lower,lf,'tag_torso').to_quaternion()
                    body=(Quaternion(native_up,math.radians(yaw*.25))@Quaternion(Vector((0,1,0)),math.radians(-pitch*.7))@
                          Quaternion(native_up,math.radians(yaw*.75))@Quaternion(Vector((0,1,0)),math.radians(pitch*1.5)))
                    world=torso@body;before=world@(upper_direction*math.cos(bend)+upright*math.sin(bend))
                    target=math.atan2(before.x,before.z)+math.radians(10)
                    normal=world.inverted()@Vector((math.cos(target),0,-math.sin(target)))
                    proposed=math.atan2(-upper_direction.dot(normal),upright.dot(normal))
                    candidates=[proposed+i*math.pi for i in range(-1,3) if 0<proposed+i*math.pi<math.radians(150)]
                    require(candidates,'Biceps side-view target outside the elbow hinge range')
                    bend=min(candidates,key=lambda value:abs(value-bend))
                K=H0+upper_direction*u
                W=K+(upper_direction*math.cos(bend)+upright*math.sin(bend))*l
            else:raise ValueError('Unknown fixed reference phase: '+kind)
            qs,qt=limb_frames(h,k,w,inv@H0,inv@K,inv@W)
            qc=IDENTITY.slerp(qs,.2);C=translation(collar)@qc.to_matrix().to_4x4()@translation(-collar);shift=C@h-h
            H=H0+m.to_3x3()@shift;K+=H-H0;W+=H-H0
            qs,qt=limb_frames(h,k,w,inv@H,inv@K,inv@W)
            twist=0.
            if kind=='point':
                axis=(inv@W-inv@K).normalized();current=qt@palm;current=(current-axis*current.dot(axis)).normalized();wanted=(source_up-axis*source_up.dot(axis)).normalized()
                twist=math.atan2(axis.dot(current.cross(wanted)),current.dot(wanted));require(abs(twist)<math.radians(110),'Palm turn exceeds the reference forearm range')
                qt=Quaternion(axis,twist)@qt
            return {'frame':n,'collar':qc,'upper':qc.inverted()@qs,'lower':qs.inverted()@qt,'body':Quaternion(source_up,math.radians(yaw))@Quaternion(source_lateral,math.radians(pitch)),'body_pitch':Quaternion(source_lateral,math.radians(pitch)),'body_yaw':Quaternion(source_up,math.radians(yaw)),'wrist':straight_wrist.copy() if a.gesture=='muscle-chest' else IDENTITY.copy(),'look':1. if kind.startswith('flex-') else 0.,'phase':kind,'open':openness,'forearm_pronation_degrees':math.degrees(twist)}
        if a.gesture=='come-here':
            for n,kind,op in ((0,'rest',0),(6,'point',.5),(12,'point',1),(16,'point',0),(20,'point',1),(24,'point',0),(28,'point',1),(34,'point',1),(40,'rest',0),(44,'rest',0)):
                keys.append(make_key(n,kind,-1.5,-3.,op))
        else:
            for n,kind,pitch,yaw in ((0,'rest',0,0),(18,'flex-initial',-3,-2),
                (24,'flex-square',-3,-2),(34,'flex-deep',-3,-2),(36,'flex-deep',-3,-2),
                (44,'front',-7,-3),(45,'recoil',-7,-3),(48,'contact',-10,-3),
                (50,'contact',-10,-3),(62,'recoil',-7,-3),(65,'contact',-10,-3),
                (67,'contact',-10,-3),(77,'rest',0,0),(79,'rest',0,0)):
                keys.append(make_key(n+BICEPS_EXTRA_HOLD_FRAMES if n>=36 else n,kind,pitch,yaw,0))
        count=keys[-1]['frame']+1
        if a.gesture=='muscle-chest':
            rh,rk,rw=[j[name] for name in ('rarm1','rarm2','rhand')]
            ru=(rk-rh).length;rl=(rw-rk).length;RH0=m@rh
            relaxed_upper=Vector((-.12,-side*.40,-.91)).normalized()
            # Carry the original hinge while fully extending it; a straight
            # target must not invent a new elbow plane from a zero cross product.
            right_upper=(rk-rh).normalized().rotation_difference((inv.to_3x3()@relaxed_upper).normalized())
            right_local=(rw-rk).normalized().rotation_difference((rk-rh).normalized())
            original_right_interior=math.degrees((rh-rk).angle(rw-rk))
            down_extension_fraction=(170-original_right_interior)/(180-original_right_interior)
        transforms=[];checks=[]
        for n in range(count):
            stage=muscle_stage_frame(n) if a.gesture=='muscle-chest' else n
            x,y,t=sample(keys,n,muscle=a.gesture=='muscle-chest')
            def blend(field):
                q=x[field].copy() if a.gesture=='muscle-chest' and x[field]==y[field] else x[field].slerp(y[field],t)
                # Blender's near-identical SLERP path returned norm0.999981
                # at the contact transition, scaling the limb by0.0003 units.
                # Normalize rotations; retain the strict length tolerance.
                return q.normalized() if a.gesture=='muscle-chest' else q
            qc=blend('collar');qu=qc@blend('upper');qf=qu@blend('lower');qb=blend('body')
            if a.gesture=='muscle-chest':qu.normalize();qf.normalize()
            if a.gesture=='muscle-chest' and 36<stage<44:
                # Move from the raised biceps pose into the compact wind-up.
                phase=smooth((stage-36)/8)
                elevation=biceps_depression+(windup_depression-biceps_depression)*phase;turn=(1-phase)*biceps_azimuth+phase*azimuth
                direction=Vector((math.cos(elevation)*math.cos(turn),
                    side*math.cos(elevation)*math.sin(turn),-math.sin(elevation)))
                actual=(qu@(k-h)).normalized();wanted=(inv.to_3x3()@direction).normalized()
                carry=actual.rotation_difference(wanted)
                qu=(carry@qu).normalized();qf=(carry@qf).normalized()
            # Opposed lumbar/thoracic extension moves the sternum forwards
            # while the upper chest opens; every spine/arm bone stays fixed-length.
            waist=(IDENTITY.slerp(blend('body_yaw'),.25)@IDENTITY.slerp(blend('body_pitch').inverted(),.7)) if a.gesture=='muscle-chest' else qb
            body=translation(root)@waist.to_matrix().to_4x4()@translation(-root)
            pitch_rotation=blend('body_pitch');pitch_axis,pitch_angle=pitch_rotation.to_axis_angle()
            arch=(IDENTITY.slerp(blend('body_yaw'),.75)@Quaternion(pitch_axis,pitch_angle*1.5)) if a.gesture=='muscle-chest' else IDENTITY
            chest=translation(j['spine2'])@arch.to_matrix().to_4x4()@translation(-j['spine2'])
            upper_body=body@chest
            C=translation(collar)@qc.to_matrix().to_4x4()@translation(-collar);H=C@h;K=H+qu@(k-h);W=K+qf@(w-k)
            require(abs((K-H).length-u)<1e-4 and abs((W-K).length-l)<1e-4,f'Interpolated arm proportions changed: frame={n}; lengths={(K-H).length},{(W-K).length}; expected={u},{l}; quaternion norms={qc.magnitude},{qu.magnitude},{qf.magnitude}')
            U=translation(H)@qu.to_matrix().to_4x4()@translation(-h);F=translation(K)@qf.to_matrix().to_4x4()@translation(-k)
            pose={name:body.copy() for name in j}
            for name in descendants(parents,'spine2'):pose[name]=upper_body.copy()
            weapon_checks=None
            if a.gesture=='muscle-chest':
                tension=smooth(min(1,n/10,(count-1-n)/8))
                collar_rotation=Quaternion(source_up,math.radians(-3*tension))
                retract=translation(j['rclavicle'])@collar_rotation.to_matrix().to_4x4()@translation(-j['rclavicle'])
                for name in descendants(parents,'rclavicle'):pose[name]=upper_body@retract
                release=smooth(stage/8)*(1-smooth((stage-67)/10))
                # Keep the original400ms lowering, then unfold the last10deg.
                # Actual sample time continues through the held biceps pose.
                extension_progress=smooth((n-8)/40)
                extension=release*(down_extension_fraction+(1-down_extension_fraction)*extension_progress)
                drift=smooth((n-8)/69)*release
                shoulder_swing=Quaternion(source_lateral,math.radians(-1.5*drift))
                rq=(collar_rotation@shoulder_swing@IDENTITY.slerp(right_upper,release)).normalized()
                rf=(rq@IDENTITY.slerp(right_local,extension)).normalized()
                RH=retract@rh;RK=RH+rq@(rk-rh);RW=RK+rf@(rw-rk)
                RU=translation(RH)@rq.to_matrix().to_4x4()@translation(-rh)
                RF=translation(RK)@rf.to_matrix().to_4x4()@translation(-rk)
                for name in descendants(parents,'rarm1'):pose[name]=upper_body@RU
                for name in descendants(parents,'rarm2'):pose[name]=upper_body@RF
                forearm_axis=(RW-RK).normalized();wrist_axis=(rq@right_local.axis).normalized()
                require(abs(wrist_axis.dot(forearm_axis))<.0001,'Weapon wrist left the carried elbow plane')
                forward_tip=6*smooth((n-40)/37)
                wrist_degrees=-(8+forward_tip)*release
                wrist_turn=translation(RW)@Quaternion(wrist_axis,math.radians(wrist_degrees)).to_matrix().to_4x4()@translation(-RW)
                RHand=wrist_turn@RF
                for name in descendants(parents,'rhand'):pose[name]=upper_body@RHand
                require(abs((RK-RH).length-ru)<1e-4 and abs((RW-RK).length-rl)<1e-4,'Relaxed weapon arm proportions changed')
                weapon_checks={'release':release,'extension_fraction':extension,'extension_progress':extension_progress,'shoulder_forward_drift_degrees':1.5*drift,'wrist_bend_degrees':wrist_degrees,'additional_forward_tip_degrees':forward_tip*release,'elbow_native':list(m@(upper_body@RK)),'upper_length':(RK-RH).length,'forearm_length':(RW-RK).length,
                    'elbow_interior_degrees':math.degrees((RH-RK).angle(RW-RK)),
                    'shoulder_native':list(m@(upper_body@RH)),'hand_native':list(m@(upper_body@RW)),
                    'hand_delta_native':[list(row) for row in (m@upper_body@RHand@inv)]}
            for name in descendants(parents,'lclavicle'):pose[name]=upper_body@C
            for name in descendants(parents,'larm1'):pose[name]=upper_body@U
            for name in descendants(parents,'larm2'):pose[name]=upper_body@F
            look=x['look']+(y['look']-x['look'])*t;head_angles=[0.,0.]
            if a.gesture=='muscle-chest':
                # Head follows the flex gradually, independently of the faster lift.
                look=smooth((stage-12)/18) if stage<30 else 1. if stage<=36 else 1-smooth((stage-36)/8)
            if a.gesture=='muscle-chest':
                pronation=x.get('forearm_pronation_degrees',0)+(y.get('forearm_pronation_degrees',0)-x.get('forearm_pronation_degrees',0))*t
                for i,name in enumerate(twist_controls['bones'],1):
                    qtwist=qf@Quaternion((w-k).normalized(),math.radians(pronation*i/4))
                    pose[name]=upper_body@translation(K)@qtwist.to_matrix().to_4x4()@translation(-k)
                Hand=translation(W)@(qf@Quaternion((w-k).normalized(),math.radians(pronation))@blend('wrist')).to_matrix().to_4x4()@translation(-w)
                for name in descendants(parents,'lhand'):pose[name]=upper_body@Hand
                target=H*.4+K*.6;direction=m.to_3x3()@(target-j['head'])
                yaw=max(-math.radians(35),min(math.radians(35),math.atan2(direction.y,direction.x)))*look
                down=max(0,min(math.radians(7),math.atan2(-direction.z,math.hypot(direction.x,direction.y))))*look
                # The reference chest pose opens the chest and lifts the
                # chin. Ease this in after the biceps look, then recover.
                pride=smooth((stage-36)/8)*(1-smooth((stage-67)/10))
                down-=math.radians(12)*pride
                head_angles=[math.degrees(yaw),math.degrees(down)]
                qlook=Quaternion(source_up,yaw)@Quaternion(source_lateral,down)
                # Major's neck-weighted torso faces are the rigid metal
                # collar, not a deformable human neck. Preserve that collar;
                # use the original separate-head attachment pivot instead.
                Head=translation(j['head'])@qlook.normalized().to_matrix().to_4x4()@translation(-j['head'])
                for name in descendants(parents,'head'):pose[name]=upper_body@Head
            openness=x['open']+(y['open']-x['open'])*t;finger_open_pose(rig,pose,openness,finger_frame);transforms.append(pose);checks.append({'frame':n,'stage_frame':stage,'hand_native':list(m@(upper_body@W)),'finger_open':openness,'phase_start':x['phase'],'phase_end':y['phase'],'phase_progress':t,'weapon_arm':weapon_checks,'head_yaw_down_degrees':head_angles,'elbow_interior_degrees':math.degrees((H-K).angle(W-K)),'forearm_from_upright_degrees':math.degrees((W-K).angle(inv.to_3x3()@native_up)),'shoulder_native':list(m@(upper_body@H)),'shoulder_native_before_torso':list(m@H),'elbow_native':list(m@(upper_body@K)),'forearm_roll_degrees':pronation if a.gesture=='muscle-chest' else 0.,'elbow_native_before_torso':list(m@K),'upper_direction_native':list((m.to_3x3()@(K-H)).normalized()),'upper_azimuth_degrees':math.degrees(math.atan2(side*(m.to_3x3()@(K-H)).y,(m.to_3x3()@(K-H)).x)),'upper_declination_degrees':math.degrees(math.asin(-(m.to_3x3()@(K-H)).normalized().z)),'upper_length':(K-H).length,'forearm_length':(W-K).length,'spine_joint_positions':{bone:list(pose[bone]@j[bone]) for bone in ('spine','spine2','neck','head')}})
        payload,receipt=bake_armature_clip(stock,frame,('u_torso',),rig,transforms,name='offensive',frame_msec=50,reference_preview=a.gesture=='muscle-chest')
        candidate=load_model(payload);motion=audit(stock,candidate,0,stock.header[4]);(a.output/'upper_offensive.md3').write_bytes(payload)
        contact_actual=[]
        stream=surface_sections(candidate.surfaces[0])[3];stride=candidate.surfaces[0][0][5]*VERTEX.size
        for n in ([k['frame'] for k in keys if k['phase']=='contact'] if a.gesture=='muscle-chest' else ()):
            points=[Vector(tuple(v/64 for v in row[:3])) for row in VERTEX.iter_unpack(stream[n*stride:(n+1)*stride])]
            contact_actual.append({'frame':n,'hand_min_x':min(points[i].x for i in hand_ids),'body_front_x':max(points[i].x for i in chest_ids if abs(points[i].y)<3 and abs(points[i].z-(H0.z-u*.25))<u*.3),'note':'Actual quantized MD3 fist/body points; contact must be visibly qualified'})
        lower_posture=bake_reference_pelvis(assets,rows,count,a.output) if a.gesture=='muscle-chest' else None
        metadata={'weapon_motion':{'initial_lowering_msec':400,'elbow_interior_after_lowering_degrees':170,'elbow_interior_after_slow_extension_degrees':180,'slow_extension_complete_msec':2400,'maximum_slow_shoulder_swing_degrees':1.5,'additional_forward_weapon_tip_degrees':6,'weapon_tip_recovery':'Carried wrist returns with the upward arm swing, original native grip/endpoints'},'biceps_adjustment':{'side_view_forearm_forward_degrees':10,'arm_lift_start_msec':0,'weapon_lower_start_msec':0,'forward_additional_degrees':10,'raised_degrees':5,'hold_msec':(2+BICEPS_EXTRA_HOLD_FRAMES)*50,'extra_hold_msec':BICEPS_EXTRA_HOLD_FRAMES*50},'lower_posture':lower_posture,'model':'major','gesture':a.gesture,'source_rig_sha256':RIG_SHA,'source_unchanged':sha256(a.rig.read_bytes()).hexdigest()==RIG_SHA,'source_upper_sha256':sha256(assets.read('models/players/major/upper.md3')).hexdigest(),'source_stance':frame,'frames':count,'frame_msec':50,'key_phases':[{'frame':k['frame'],'phase':k['phase']} for k in keys],'source_fit':registration,'temporary_joint_seam_repair':seam_repair,'temporary_forearm_twist_controls':twist_controls,'original_finger_open_fraction':finger_frame[-1],'native_endpoint_and_skin':receipt,'mechanical':motion,'pose_checks':checks,'contact_key_targets':contacts,'actual_contact_vertices':contact_actual,'elbow_only_strike':strike_solution,'strike_timing':{'attack_ms':150,'impact_hold_ms':100,'recovery_ms':600,'hit_count':2,'side':'left free hand only','windup_elbow_interior_degrees':90,'windup_upper_azimuth_degrees':45,'front_view_target_degrees':{'windup':37,'contact':10.318},'additional_windup_front_view_forearm_lift_degrees':5,'additional_windup_upper_arm_lowering_degrees':5,'windup_upper_arm_lowered_from_original_degrees':15,'contact_upper_arm_lowered_from_original_degrees':10,'forearm_roll_degrees':90,'forearm_roll_view':'clockwise/right looking from elbow toward fist, carried hand; no isolated wrist rotation','approach':'accelerating cubic,150ms then exact contact stop','recovery':'quartic ease-out over600ms, slowing toward outer pose','raised_arm_target_azimuth_degrees':math.degrees(azimuth) if a.gesture=='muscle-chest' else None},'head_look_limits':{'yaw_degrees':35,'down_degrees':7,'start_msec':600,'full_msec':1500,'chest_pose_chin_lift_degrees':12},'body_posture':'Opposed lumbar/thoracic rotation about original spine joints; sternum forwards, upper chest open, belly upright, right shoulder slightly retracted. Fixed bone lengths; actual mesh contact and artistic acceptance separate','key_pronation_degrees':{str(k['frame']):k.get('forearm_pronation_degrees',0) for k in keys},'generator_sha256':sha256(Path(__file__).read_bytes()).hexdigest(),'scope':'Two fixed original-rig reference gestures only. Original finger curl defines palm side, forearm pronation carries the whole hand, original source finger/open grip basis. Local joint quaternion interpolation keeps bone lengths and attachment. Actual contact/visual/native acceptance OPEN.'}
        (a.output/'AUTHORING.json').write_text(json.dumps(metadata,indent=2)+'\n');assets.close();print(a.gesture,motion['mechanical_deformation']);require(motion['mechanical_deformation']=='PASS','Reference deformation retained; not accepted')

if __name__=='__main__':main()
