# SPDX-License-Identifier: GPL-2.0-or-later
"""Original-source Tony palm dismissal and club two-step.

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

RIG_SHA='0f1525a3963a28ab7223b6dc1b6897b80ca256e1f3f4eb57efc37d8aafc45176'
# Release the crossed LEFT support hand below the weapon, dismiss outwards,
# then beckon deliberately. The actual RIGHT hand keeps its weapon chain.
OFF_KEYS=((0,0,0,0,0,0),(4,0,4,-2,0,-1),(8,3,10,7,2,-3),
 (12,7,12,8,3,-4),(16,2,9,8,2,-3),(20,1,4,3,1,-1),(23,0,0,0,0,0))
# Original club two-step keys: side plant, gather, opposite side plant,
# gather, then forward/back variations. No sinusoidal vertex displacement.
DANCE_KEYS=((0,0,0,0,0,0,0),(16,0,4,1,0,0,0),(32,0,4,0,0,0,0),
 (48,0,0,0,0,-4,1),(64,0,0,0,0,-4,0),(80,0,0,0,0,0,0),
 (96,1,3,1,0,0,0),(112,1,3,0,0,0,0),(128,0,0,0,-1,-3,1),
 (144,0,0,0,-1,-3,0),(159,0,0,0,0,0,0))
FINGER_KEYS=((0,0),(4,.2),(8,.8),(12,.9),(16,.4),(20,.2),(23,0))



def sample(keys,n):
    for a,b in zip(keys,keys[1:]):
        if a[0]<=n<=b[0]:
            t=smooth((n-a[0])/(b[0]-a[0]));return tuple(x+(y-x)*t for x,y in zip(a[1:],b[1:]))
    raise ValueError('Outside authored phase')


def original_joints(rig):
    return {b.name:rig.matrix_world@b.head for b in rig.pose.bones}


def arm_pose(rig,joints,offset,body):
    parents={b.name:b.parent.name if b.parent else None for b in rig.pose.bones}
    upper=set(joints);matrices={n:body if n in upper else Matrix.Identity(4) for n in joints}
    # tag_weapon is genuinely parented to Bone.001_R.003 in the original model.
    # The free left arm does the challenge; never swap based on world Y.
    h,k,a=[body@joints[n] for n in ('Bras.001_L.001','Bone.001_L.002','Bone.001_L.003')]
    target=a+offset;direction=target-h;length=direction.length
    u=(k-h).length;l=(a-k).length;minimum=abs(u-l)+1/64;maximum=u+l-1/64
    require(minimum<maximum and length>0,'Degenerate original original arm')
    target=h+direction*(max(minimum,min(maximum,length))/length)
    first,second,_=solve_source_chain(h,k,a,Vector((0,0,0)),target-a,carry_hinge=True)
    require(max(abs((first@k-first@h).length-(k-h).length),
                abs((second@a-second@k).length-(a-k).length),
                (first@k-second@k).length)<1e-4,'Source arm length or elbow attachment changed')
    # The actual collar joint participates in a raised/outward arm motion.
    # Fixing it to the torso stretched the original inner-shoulder seam.
    # Carry a quarter of the measured upper-arm swing through the genuine
    # clavicle, then solve the same hand target from that shifted shoulder.
    pivot=body@joints['Omoplate.001_L']
    collar_rotation=Quaternion((1,0,0,0)).slerp(first.to_quaternion(),.25)
    collar=translation(pivot)@collar_rotation.to_matrix().to_4x4()@translation(-pivot)
    base=collar@body;h,k,a=[base@joints[n] for n in ('Bras.001_L.001','Bone.001_L.002','Bone.001_L.003')]
    first,second,_=solve_source_chain(h,k,a,Vector((0,0,0)),target-a,carry_hinge=True)
    require((first@k-second@k).length<1e-4,'Moved source collar elbow attachment changed')
    require((second@a-target).length<1e-4,'Moved source collar changed the requested hand target')
    for name in descendants(parents,'Omoplate.001_L'):matrices[name]=base
    for name in descendants(parents,'Bras.001_L.001'):matrices[name]=first@base
    for name in descendants(parents,'Bone.001_L.002'):matrices[name]=second@base
    for name in descendants(parents,'Bone.001_L.003'):matrices[name]=second@base
    return matrices


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('rig',type=Path);parser.add_argument('assets',type=Path);parser.add_argument('output',type=Path)
    args=parser.parse_args(sys.argv[sys.argv.index('--')+1:]);require(not args.output.exists(),'Use a new output directory')
    require(sha256(args.rig.read_bytes()).hexdigest()==RIG_SHA,'Wrong original free Tony source')
    args.output.mkdir(parents=True);bpy.ops.wm.open_mainfile(filepath=str(args.rig),use_scripts=False)
    with evaluated_source_meshes(('Armature','Armature.001','u_body','u_vest','l_belt','l_lower','tag_torso','tag_head','tag_weapon')):
        for obj in bpy.data.objects:
            for modifier in obj.modifiers:
                if modifier.type=='EDGE_SPLIT':modifier.show_viewport=False
        assets=Assets('oa',args.assets);root='models/players/tony/';models={name:load_model(assets.read(root+name+'.md3')) for name in ('lower','upper')}
        rows=animation_rows(assets.read(root+'animation.cfg'));lower_frame=int(rows[22][0]-rows[13][0]+rows[6][0]);files={};reports={}
        lower_rig=bpy.data.objects['Armature.001'];upper_rig=bpy.data.objects['Armature']
        lower_rig.data.pose_position='POSE';bpy.context.scene.frame_set(lower_frame+1);bpy.context.view_layer.update()
        joints=original_joints(lower_rig);transforms=[];contacts=[]
        matrix,baseline,binding,fit=register_source_pose(models['lower'],lower_frame,('l_belt','l_lower'),refine_uv=True)
        native_to_source=matrix.to_3x3().inverted()
        signs={side:1 if (matrix@joints['Bone_'+side+'.002']).y>0 else -1 for side in ('L','R')}
        require(set(signs.values())=={-1,1},'Original foot support regions overlap')
        parents={b.name:b.parent.name if b.parent else None for b in lower_rig.pose.bones}
        records=[];flat=0
        for name,one in zip(('l_belt','l_lower'),binding):
            obj=bpy.data.objects[name];groups={g.index:g.name for g in obj.vertex_groups};sides={}
            for vertex in obj.data.vertices:
                mass={side:sum(g.weight for g in vertex.groups if groups[g.group] in descendants(parents,'Bone_'+side)) for side in ('L','R')}
                if max(mass.values())>0 and abs(mass['L']-mass['R'])>1e-6:sides[vertex.index]=max(mass,key=mass.get)
            for i,(point,_,index,_) in enumerate(one[1]):records.append((flat+i,name,point,index,sides.get(index)))
            flat+=len(one[1])
        soles={side:min(point.z for _,_,point,_,which in records if which==side) for side in ('L','R')}
        foot_regions={side:[{'surface':('l_belt','l_lower').index(name),'vertex':i-sum(len(one[1]) for one in binding[:('l_belt','l_lower').index(name)])} for i,name,_,_,which in records if which==side] for side in ('L','R')}
        require(all(which is not None for _,_,point,_,which in records if point.z<min(soles.values())+3),'Unclassified original shoe support vertex')
        cross_midline=[{'native_vertex':i,'source_vertex':index,'point':list(point),'actual_leg':which}
                       for i,name,point,index,which in records if which is not None and point.z<min(soles.values())+1 and point.y*signs[which]<0]
        print('TONY_ORIGINAL_SHOE_CROSS_MIDLINE',len(cross_midline),flush=True)

        with temporary_fk_pose(lower_rig) as apply:
            for n in range(160):
                lx,ly,lz,rx,ry,rz=sample(DANCE_KEYS,n);ease=smooth(min(1,n/12,(159-n)/15))
                root_shift=native_to_source@Vector((.3*ease,.6*(lz-rz),-1.2*ease));offsets={'L':Vector((3.0*lx,ly,3.0*lz)),'R':Vector((3.0*rx,ry,3.0*rz))}
                original_offsets={side:value.copy() for side,value in offsets.items()}
                for iteration in range(12):
                    matrices={name:translation(root_shift) for name in joints}
                    for side,offset in offsets.items():
                        h,k,a=[joints[n] for n in ('Bone_'+side,'Bone_'+side+'.001','Bone_'+side+'.002')]
                        first,second,foot=solve_source_chain(h,k,a,root_shift,native_to_source@offset,carry_hinge=True)
                        for bone in descendants(parents,'Bone_'+side):matrices[bone]=first
                        for bone in descendants(parents,'Bone_'+side+'.001'):matrices[bone]=second
                        for bone in descendants(parents,'Bone_'+side+'.002'):matrices[bone]=foot
                    apply(matrices);graph=bpy.context.evaluated_depsgraph_get();deformed={name:evaluated_mesh(name,graph) for name in ('l_belt','l_lower')}
                    minima={side:float('inf') for side in signs}
                    for _,name,point,index,which in records:
                        if which is not None:
                            changed=point+(matrix@deformed[name][index][0])-baseline[name][index][0]
                            minima[which]=min(minima[which],round(changed.z*64)/64)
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
        raw,report=bake_armature_clip(models['lower'],lower_frame,('l_belt','l_lower'),lower_rig,transforms,name='dance',frame_msec=25,refine_uv=True)
        files['lower_dance.md3']=raw;reports['lower_dance.md3']=report
        lower_rig.data.pose_position='REST'
        for stance,suffix in ((11,''),(12,'_gauntlet')):
            frame=int(rows[stance][0]);bpy.context.scene.frame_set(frame+1);bpy.context.view_layer.update();joints=original_joints(upper_rig)
            upper_matrix,_,_,_=register_source_pose(models['upper'],frame,('u_body','u_vest'),refine_uv=True)
            to_source=upper_matrix.to_3x3().inverted()
            require(bpy.data.objects['tag_weapon'].parent_bone=='Bone.001_R.003','Original weapon hand changed')
            for kind,count in (('offensive',24),('dance',160)):
                transforms=[]
                for n in range(count):
                    if kind=='offensive':x,y,z,lean,yaw=sample(OFF_KEYS,n)
                    else:
                        lx,ly,lz,rx,ry,rz=sample(DANCE_KEYS,n);ease=smooth(min(1,n/12,(159-n)/15));x=2*ease+(lx-rx);y=8*ease+(ly+ry)*.3;z=5*ease+(lz-rz)*2;lean=(lz-rz)*2;yaw=(ly+ry)*1.2
                    pivot=upper_matrix@joints['Vertebrale1'];native_body=translation(pivot)@Euler((0,math.radians(lean),math.radians(yaw)),'XYZ').to_matrix().to_4x4()@translation(-pivot)
                    body=upper_matrix.inverted()@native_body@upper_matrix
                    pose=arm_pose(upper_rig,joints,to_source@Vector((x,y,z)),body)
                    openness=sample(FINGER_KEYS,n)[0] if kind=='offensive' else .55*smooth(min(1,n/12,(159-n)/15))
                    parents={b.name:b.parent.name if b.parent else None for b in upper_rig.pose.bones}
                    for label in ('Bone.001_L.004','Bone.001_L.005'):
                        bone=upper_rig.pose.bones[label];parent=bone.parent;position,rotation,scale=bone.matrix_basis.decompose()
                        basis=Matrix.LocRotScale(position,rotation.slerp(Quaternion((1,0,0,0)),openness),scale)
                        parent_target=upper_rig.matrix_world.inverted()@pose[parent.name]@upper_rig.matrix_world@parent.matrix
                        desired=bone.bone.convert_local_to_pose(basis,bone.bone.matrix_local,parent_matrix=parent_target,parent_matrix_local=parent.bone.matrix_local)
                        delta=(upper_rig.matrix_world@desired)@(upper_rig.matrix_world@bone.matrix).inverted()
                        correction=delta@pose[label].inverted()
                        for child in descendants(parents,label):pose[child]=correction@pose[child]
                    transforms.append(pose)
                name='upper_'+kind+suffix+'.md3';raw,report=bake_armature_clip(models['upper'],frame,('u_body','u_vest'),upper_rig,transforms,name=kind,frame_msec=90 if kind=='offensive' else 25,refine_uv=True);files[name]=raw;reports[name]=report
        audits={name:audit(models['lower'] if name.startswith('lower') else models['upper'],load_model(raw),0,(models['lower'] if name.startswith('lower') else models['upper']).header[4]) for name,raw in files.items()}
        for name,raw in files.items():(args.output/name).write_bytes(raw)
        result={'provider':'OpenArena','model':'tony','collar_motion':{'original_joint':'Omoplate.001_L','upper_arm_swing_fraction':.25,'same_hand_target_tolerance':1e-4},'source_rig_url':'https://openarena.ws/svn/source/assets/models/gangter/28.blend','source_mesh_sha256':{part:sha256(assets.read(root+part+'.md3')).hexdigest() for part in ('lower','upper')},'sole_errors':{side:max(abs(c['native_quantized_sole_errors'][side]) for c in contacts) for side in ('L','R')},'foot_region_y_sign':signs,'foot_regions':foot_regions,'original_shoe_cross_midline':cross_midline,'source_rig_sha256':RIG_SHA,'source_unchanged':sha256(args.rig.read_bytes()).hexdigest()==RIG_SHA,'scope':'Actual original Armature skinning, temporary original hidden graph activation, actual native/source orientation, rigid UV refinement, two original finger bases with connected descendants, preserved genuine empty surfaces; source-weight foot regions, exact native endpoints; technical/artistic/runtime acceptance separate','source_frames':{'lower':lower_frame,'upper':int(rows[11][0]),'upper_gauntlet':int(rows[12][0])},'choreography':{'offensive':'PalmDismissal','dance':'ClubTwoStep'},'keys':{'offensive':OFF_KEYS,'dance':DANCE_KEYS},'files':{name:sha256(raw).hexdigest() for name,raw in files.items()},'reports':reports,'audits':audits,'contacts':contacts,'generator_sha256':sha256(Path(__file__).read_bytes()).hexdigest(),'tools_sha256':{name:sha256(Path(__file__).with_name(name).read_bytes()).hexdigest() for name in ('source_armature_clip.py','oa_integrated_rig.py','author_oa_integrated_taunts.py','md3_blender_rig.py','rigged_md3.py','rigid_motion.py','author_oa_taunt_model.py','prepare_hq_models.py','prepare_taunt_model.py','audit_md3_motion.py')}}
        (args.output/'AUTHORING.json').write_text(json.dumps(result,indent=2)+'\n');assets.close();print(json.dumps({name:r['mechanical_deformation'] for name,r in audits.items()}));require(all(r['mechanical_deformation']=='PASS' for r in audits.values()),'Mechanical failures retained; no acceptance')



if __name__=='__main__':main()
