# SPDX-License-Identifier: GPL-2.0-or-later
"""Original-source Kyonshi beckon and robe-aware rhythmic side steps.

Offline Blender only. Retains native geometry/UVs and genuine source skin
weights, with fixed anatomical chains and the existing MD3 stream builder.
"""
from argparse import ArgumentParser
from pathlib import Path
from hashlib import sha256
import sys,json,math,bpy
from mathutils import Matrix,Vector,Euler,Quaternion
sys.path.insert(0,str(Path(__file__).resolve().parent))
from md3_blender_rig import Assets,animation_rows
from prepare_hq_models import load_model,require
from source_armature_clip import bake_armature_clip,register_source_pose,evaluated_mesh
from oa_integrated_rig import solve_source_chain,descendants,temporary_fk_pose,evaluated_source_meshes
from rigged_md3 import translation
from author_oa_taunt_model import smooth,VERTEX
from prepare_taunt_model import surface_sections
from audit_md3_motion import audit

RIG_SHA='49f58efe01debf48e369711605abf3c4a1aa883b51858b42e04ee5164e48e7bf'
# Original vampire costume: a deliberate open-hand beckon, with the weapon
# grip retained. The club steps are small under the robe and sway the torso.
OFF_KEYS=((0,0,0,0,0,0),(4,-4,4,16,3,-4),(8,-10,8,38,5,-5),
          (12,-7,7,14,3,-3),(16,-10,8,38,5,-5),(20,-3,3,10,1,0),(23,0,0,0,0,0))
# Four deliberate hopping side steps suit the original jiangshi costume.
# Anticipation and landing bend the real knees before/after each flight.
DANCE_KEYS=((0,0,0,0,0,0,0),(8,0,0,0,0,0,0),
 (16,0,1,2,0,1,2),(24,0,0,0,0,0,0),(32,0,0,0,0,0,0),
 (48,0,0,0,0,0,0),(56,1,-1,2,1,-1,2),(64,0,0,0,0,0,0),(72,0,0,0,0,0,0),
 (88,0,0,0,0,0,0),(96,0,1,2,0,1,2),(104,0,0,0,0,0,0),(112,0,0,0,0,0,0),
 (128,0,0,0,0,0,0),(136,-1,-1,2,-1,-1,2),(144,0,0,0,0,0,0),(152,0,0,0,0,0,0),(159,0,0,0,0,0,0))
ROOT_KEYS=((0,0),(8,-2),(16,4),(24,-2),(32,0),(40,0),
 (48,-2),(56,4),(64,-2),(72,0),(80,0),(88,-2),(96,4),(104,-2),(112,0),(120,0),
 (128,-2),(136,4),(144,-2),(152,0),(159,0))
FINGER_KEYS=((0,0.),(4,.7),(8,1.),(12,.3),(16,1.),(20,.5),(23,0.))
LOWER_MESHES={'':('l_dress','l_lower','l_legs'),
 '_1':('l_legs.002','l_dress.001','l_lower.002'),
 '_2':('l_legs.001','l_dress.002','l_lower.001')}
UPPER_MESHES={'':('u_sleeve','u_torso','u_hands'),
 '_1':('u_torso.003','u_sleeve.001','u_hands.002'),
 '_2':('u_sleeve.002','u_hands.001','u_torso.001')}


def sample(keys,n):
    for a,b in zip(keys,keys[1:]):
        if a[0]<=n<=b[0]:
            t=smooth((n-a[0])/(b[0]-a[0]));return tuple(x+(y-x)*t for x,y in zip(a[1:],b[1:]))
    raise ValueError('Outside authored phase')


def original_joints(rig):
    return {b.name:rig.matrix_world@b.head for b in rig.pose.bones}


def arm_pose(rig,joints,offset,body):
    parents={b.name:b.parent.name if b.parent else None for b in rig.pose.bones}
    matrices={n:body for n in joints}
    h,k,a=[body@joints[n] for n in ('larm','larm2','lwrist')]
    first=translation(h)@Euler((0,math.radians(offset.x),math.radians(offset.y)),'XYZ').to_matrix().to_4x4()@translation(-h)
    elbow=first@k;axis=first.to_3x3()@(k-h).cross(a-k).normalized()
    second=translation(elbow)@Matrix.Rotation(math.radians(offset.z),4,axis)@translation(-elbow)@first
    require((first@k-second@k).length<1e-4,'Original elbow attachment changed')
    for name in descendants(parents,'larm'):matrices[name]=first@body
    for name in descendants(parents,'larm2'):matrices[name]=second@body
    return matrices


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('rig',type=Path);parser.add_argument('assets',type=Path);parser.add_argument('output',type=Path)
    parser.add_argument('--lod',choices=('primary','1','2'),default='primary')
    args=parser.parse_args(sys.argv[sys.argv.index('--')+1:]);suffix='' if args.lod=='primary' else '_'+args.lod;lower_meshes=LOWER_MESHES[suffix];upper_meshes=UPPER_MESHES[suffix];require(not args.output.exists(),'Use a new output directory')
    require(sha256(args.rig.read_bytes()).hexdigest()==RIG_SHA,'Wrong original free Kyonshi source')
    args.output.mkdir(parents=True);bpy.ops.wm.open_mainfile(filepath=str(args.rig),use_scripts=False)
    with evaluated_source_meshes(('Armature','Armature.001','tag_torso','tag_head','tag_weapon',*lower_meshes,*upper_meshes)):
        assets=Assets('oa',args.assets);root='models/players/kyonshi/';models={name:load_model(assets.read(root+name+suffix+'.md3')) for name in ('lower','upper')}
        rows=animation_rows(assets.read(root+'animation.cfg'));lower_frame=int(rows[22][0]-rows[13][0]+rows[6][0]);files={};reports={}
        lower_rig=bpy.data.objects['Armature.001'];upper_rig=bpy.data.objects['Armature']
        lower_rig.data.pose_position='POSE';bpy.context.scene.frame_set(181);bpy.context.view_layer.update()
        joints=original_joints(lower_rig);transforms=[];contacts=[]
        matrix,baseline,binding,fit=register_source_pose(models['lower'],lower_frame,lower_meshes)
        signs={side:1 if (matrix@joints[side.lower()+'foot']).y>0 else -1 for side in ('L','R')}
        require(set(signs.values())=={-1,1},'Original foot support regions overlap')
        parents={b.name:b.parent.name if b.parent else None for b in lower_rig.pose.bones}
        leg_groups={side:descendants(parents,side.lower()+'hip') for side in ('L','R')}
        records=[]
        for surface_index,(name,bound) in enumerate(zip(lower_meshes,binding)):
            obj=bpy.data.objects[name];groups={g.index:g.name for g in obj.vertex_groups};vertex_side={}
            for vertex in obj.data.vertices:
                mass={side:sum(g.weight for g in vertex.groups if groups[g.group] in names) for side,names in leg_groups.items()}
                if max(mass.values())>0 and abs(mass['L']-mass['R'])>1e-6:vertex_side[vertex.index]=max(mass,key=mass.get)
            for native_vertex,(point,_,index,_) in enumerate(bound[1]):
                records.append((surface_index,name,native_vertex,point,index,vertex_side.get(index)))
        soles={side:min(point.z for _,_,_,point,_,which in records if which==side) for side in ('L','R')}
        foot_regions={side:[{'surface':surface,'vertex':native} for surface,_,native,_,_,which in records if which==side] for side in ('L','R')}
        require(all(which is not None for _,_,_,point,_,which in records if point.z<min(soles.values())+1),'Unclassified original shoe support vertex')
        cross_midline=[{'surface':surface,'native_vertex':native,'source_vertex':index,'point':list(point),'actual_leg':which}
                       for surface,_,native,point,index,which in records if which is not None and point.z<min(soles.values())+1 and point.y*signs[which]<0]

        with temporary_fk_pose(lower_rig) as apply:
            for n in range(160):
                lx,ly,lz,rx,ry,rz=sample(DANCE_KEYS,n);ease=smooth(min(1,n/12,(159-n)/15))
                root_shift=Vector((lx+rx,(ly+ry)/2,sample(ROOT_KEYS,n)[0]));offsets={'L':Vector((2*lx,ly,2.5*lz)),'R':Vector((2*rx,ry,2.5*rz))}
                original_offsets={side:value.copy() for side,value in offsets.items()}
                for iteration in range(12):
                    matrices={name:translation(root_shift) for name in joints}
                    for side,offset in offsets.items():
                        h,k,a=[joints[side.lower()+suffix] for suffix in ('leg','leg2','foot')]
                        first,second,foot=solve_source_chain(h,k,a,root_shift,offset,carry_hinge=True)
                        for bone in descendants(parents,side.lower()+'leg'):matrices[bone]=first
                        for bone in descendants(parents,side.lower()+'leg2'):matrices[bone]=second
                        for bone in descendants(parents,side.lower()+'foot'):matrices[bone]=foot
                    apply(matrices);graph=bpy.context.evaluated_depsgraph_get();deformed={name:evaluated_mesh(name,graph) for name in lower_meshes}
                    minima={side:float('inf') for side in signs}
                    for _,name,_,point,index,side in records:
                        if side is not None:
                            changed=point+(matrix@deformed[name][index][0])-baseline[name][index][0]
                            minima[side]=min(minima[side],round(changed.z*64)/64)
                    errors={side:soles[side]+original_offsets[side].z-minima[side] for side in signs}
                    if max(abs(v) for v in errors.values())<=1/64:break
                    # Adjust the actual foot/ankle target and re-solve the fixed
                    # source leg. Never move exported vertices to fake contact.
                    for side,error in errors.items():offsets[side].z+=max(-.3,min(.3,error))
                if max(abs(v) for v in errors.values())>1/64:
                    (args.output/'SOLE-FAILURE.json').write_text(json.dumps({'frame':n,'errors':errors,'minima':minima,'soles':soles,'offsets':{s:list(v) for s,v in offsets.items()},'original_offsets':{s:list(v) for s,v in original_offsets.items()},'root':list(root_shift),'foot_signs':signs,'registration':fit,'original_joints':{k:list(v) for k,v in joints.items()}},indent=2)+'\n')
                require(max(abs(v) for v in errors.values())<=1/64,'Actual original-skin sole contact did not converge')
                transforms.append(matrices);contacts.append({'frame':n,'L':list(original_offsets['L']),'R':list(original_offsets['R']),
                    'adjusted_ankles':{s:list(v) for s,v in offsets.items()},'native_quantized_sole_errors':errors,'iterations':iteration+1})
        raw,report=bake_armature_clip(models['lower'],lower_frame,lower_meshes,lower_rig,transforms,name='dance',frame_msec=25)
        files['lower_dance.md3']=raw;reports['lower_dance.md3']=report
        lower_rig.data.pose_position='REST'
        for stance,weapon_suffix in ((11,''),(12,'_gauntlet')):
            frame=int(rows[stance][0]);bpy.context.scene.frame_set(132 if stance==11 else 139);bpy.context.view_layer.update();joints=original_joints(upper_rig)
            for kind,count in (('offensive',24),('dance',160)):
                transforms=[]
                for n in range(count):
                    if kind=='offensive':x,y,z,lean,yaw=sample(OFF_KEYS,n)
                    else:
                        lx,ly,lz,rx,ry,rz=sample(DANCE_KEYS,n);ease=smooth(min(1,n/12,(159-n)/15));x=-7*ease-(lz+rz);y=5*ease+ly;z=25*ease+(lz+rz)*3;lean=-(lz+rz);yaw=ly*3
                    pivot=joints['spine'];body=translation(pivot)@Euler((0,math.radians(lean),math.radians(yaw)),'XYZ').to_matrix().to_4x4()@translation(-pivot)
                    pose=arm_pose(upper_rig,joints,Vector((x,y,z)),body)
                    # Uncurl the free fingers toward their actual original rest
                    # basis. The hand/wrist stays on the same carried forearm;
                    # no isolated palm-axis rotation is introduced.
                    openness=sample(FINGER_KEYS,n)[0] if kind=='offensive' else .7*smooth(min(1,n/12,(159-n)/15))
                    finger=upper_rig.pose.bones['lfingers'];parent=finger.parent
                    position,rotation,scale=finger.matrix_basis.decompose()
                    basis=Matrix.LocRotScale(position,rotation.slerp(Quaternion((1,0,0,0)),openness),scale)
                    parent_target=upper_rig.matrix_world.inverted()@pose[parent.name]@upper_rig.matrix_world@parent.matrix
                    desired=finger.bone.convert_local_to_pose(basis,finger.bone.matrix_local,parent_matrix=parent_target,parent_matrix_local=parent.bone.matrix_local)
                    pose['lfingers']=(upper_rig.matrix_world@desired)@(upper_rig.matrix_world@finger.matrix).inverted()
                    transforms.append(pose)
                name='upper_'+kind+weapon_suffix+'.md3';raw,report=bake_armature_clip(models['upper'],frame,upper_meshes,upper_rig,transforms,name=kind,frame_msec=90 if kind=='offensive' else 25);files[name]=raw;reports[name]=report
        audits={name:audit(models['lower'] if name.startswith('lower') else models['upper'],load_model(raw),0,(models['lower'] if name.startswith('lower') else models['upper']).header[4]) for name,raw in files.items()}
        for name,raw in files.items():(args.output/name).write_bytes(raw)
        result={'provider':'OpenArena','model':'kyonshi','source_rig_url':'https://openarena.ws/svn/source/assets/models/kyonshi/md3me367.blend','source_mesh_sha256':{part:sha256(assets.read(root+part+suffix+'.md3')).hexdigest() for part in ('lower','upper')},'sole_errors':{side:max(abs(c['native_quantized_sole_errors'][side]) for c in contacts) for side in ('L','R')},'foot_region_y_sign':signs,'foot_regions':foot_regions,'original_shoe_cross_midline':cross_midline,'source_rig_sha256':RIG_SHA,'source_unchanged':sha256(args.rig.read_bytes()).hexdigest()==RIG_SHA,'scope':'Actual original Armature skinning, temporary original hidden graph activation, free-finger rest-basis beckon; source-weight foot regions, exact native endpoints; technical/artistic/runtime acceptance separate','source_frames':{'lower':lower_frame,'upper':int(rows[11][0]),'upper_gauntlet':int(rows[12][0])},'choreography':{'offensive':'VampireBeckon','dance':'VampireHopStep'},'source_suffix':suffix,'source_scene_frames':{'lower':181,'upper':132,'upper_gauntlet':139},'source_meshes':{'lower':lower_meshes,'upper':upper_meshes},'keys':{'offensive':OFF_KEYS,'dance':DANCE_KEYS,'dance_root':ROOT_KEYS},'files':{name:sha256(raw).hexdigest() for name,raw in files.items()},'reports':reports,'audits':audits,'contacts':contacts,'generator_sha256':sha256(Path(__file__).read_bytes()).hexdigest(),'tools_sha256':{name:sha256(Path(__file__).with_name(name).read_bytes()).hexdigest() for name in ('source_armature_clip.py','oa_integrated_rig.py','author_oa_integrated_taunts.py','md3_blender_rig.py','rigged_md3.py','rigid_motion.py','author_oa_taunt_model.py','prepare_hq_models.py','prepare_taunt_model.py','audit_md3_motion.py')}}
        (args.output/'AUTHORING.json').write_text(json.dumps(result,indent=2)+'\n');assets.close();print(json.dumps({name:r['mechanical_deformation'] for name,r in audits.items()}));require(all(r['mechanical_deformation']=='PASS' for r in audits.values()),'Mechanical failures retained; no acceptance')



if __name__=='__main__':main()
