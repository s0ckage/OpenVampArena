# SPDX-License-Identifier: GPL-2.0-or-later
"""Original-source Skelebot piston challenge and mechanical lock-step.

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

RIG_SHA='883365edd1b8ccd154f97340865c1da5599b7670bdd9bb58265f12f2213f5561'
# The original right-hand weapon tag stays on its actual chain. The free
# LEFT arm rises as a piston, holds, advances deliberately, locks, recovers.
OFF_KEYS=((0,0,0,0,0,0),(4,3,1,9,1,-1),(8,11,2,24,3,-3),
 (10,11,2,24,3,-3),(13,15,2,24,4,-3),(15,15,2,24,4,-3),
 (18,6,1,13,1,-1),(20,6,1,13,1,-1),(23,0,0,0,0,0))
# Alternating lift/plant and lateral locks, with short still holds at each
# endpoint. This is deliberate robot timing, not anatomical joint spinning.
DANCE_KEYS=((0,0,0,0,0,0,0),(12,1,1,1,0,0,0),(20,1,1,1,0,0,0),
 (32,0,2,0,0,-1,0),(40,0,2,0,0,-1,0),(52,0,0,0,1,-1,1),
 (60,0,0,0,1,-1,1),(72,0,1,0,0,-2,0),(80,0,1,0,0,-2,0),
 (92,-1,1,1,0,0,0),(100,-1,1,1,0,0,0),(112,0,2,0,0,-1,0),
 (120,0,2,0,0,-1,0),(132,0,0,0,-1,-1,1),(140,0,0,0,-1,-1,1),
 (151,0,0,0,0,0,0),(159,0,0,0,0,0,0))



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
    # tag_weapon is genuinely parented to Hand_R in the original model.
    # The free left arm does the challenge; never swap based on world Y.
    h,k,a=[body@joints[n] for n in ('Arm_L.001','Arm_L.002','Hand_L')]
    target=a+offset;direction=target-h;length=direction.length
    u=(k-h).length;l=(a-k).length;minimum=abs(u-l)+1/64;maximum=u+l-1/64
    require(minimum<maximum and length>0,'Degenerate original mechanical arm')
    target=h+direction*(max(minimum,min(maximum,length))/length)
    first,second,_=solve_source_chain(h,k,a,Vector((0,0,0)),target-a,carry_hinge=True)
    require(max(abs((first@k-first@h).length-(k-h).length),
                abs((second@a-second@k).length-(a-k).length),
                (first@k-second@k).length)<1e-4,'Source arm length or elbow attachment changed')
    for name in descendants(parents,'Arm_L.001'):matrices[name]=first@body
    for name in descendants(parents,'Arm_L.002'):matrices[name]=second@body
    for name in descendants(parents,'Hand_L'):matrices[name]=second@body
    return matrices


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('rig',type=Path);parser.add_argument('assets',type=Path);parser.add_argument('output',type=Path)
    args=parser.parse_args(sys.argv[sys.argv.index('--')+1:]);require(not args.output.exists(),'Use a new output directory')
    require(sha256(args.rig.read_bytes()).hexdigest()==RIG_SHA,'Wrong original free Skelebot source')
    args.output.mkdir(parents=True);bpy.ops.wm.open_mainfile(filepath=str(args.rig),use_scripts=False)
    with evaluated_source_meshes(('Armature','Armature.001','u_arms','u_torso','l_legs','tag_torso','tag_head','tag_weapon')):
        for obj in bpy.data.objects:
            for modifier in obj.modifiers:
                if modifier.type=='EDGE_SPLIT':modifier.show_viewport=False
        assets=Assets('oa',args.assets);root='models/players/skelebot/';models={name:load_model(assets.read(root+name+'.md3')) for name in ('lower','upper')}
        rows=animation_rows(assets.read(root+'animation.cfg'));lower_frame=int(rows[22][0]-rows[13][0]+rows[6][0]);files={};reports={}
        lower_rig=bpy.data.objects['Armature'];upper_rig=bpy.data.objects['Armature.001']
        lower_rig.data.pose_position='POSE';bpy.context.scene.frame_set(lower_frame+1);bpy.context.view_layer.update()
        joints=original_joints(lower_rig);transforms=[];contacts=[]
        matrix,baseline,binding,fit=register_source_pose(models['lower'],lower_frame,('l_legs',),refine_uv=True)
        native_to_source=matrix.to_3x3().inverted()
        signs={side:1 if (matrix@joints['Foot_'+side]).y>0 else -1 for side in ('L','R')}
        require(set(signs.values())=={-1,1},'Original foot support regions overlap')
        parents={b.name:b.parent.name if b.parent else None for b in lower_rig.pose.bones}
        lower_obj=bpy.data.objects['l_legs'];group_names={g.index:g.name for g in lower_obj.vertex_groups}
        leg_groups={side:descendants(parents,'Legs_'+side) for side in ('L','R')}
        vertex_side={}
        for vertex in lower_obj.data.vertices:
            mass={side:sum(g.weight for g in vertex.groups if group_names[g.group] in names) for side,names in leg_groups.items()}
            if max(mass.values())>0 and abs(mass['L']-mass['R'])>1e-6:vertex_side[vertex.index]=max(mass,key=mass.get)
        soles={side:min(point.z for point,_,index,_ in binding[0][1] if vertex_side.get(index)==side) for side in ('L','R')}
        foot_regions={side:[i for i,(_,_,index,_) in enumerate(binding[0][1]) if vertex_side.get(index)==side] for side in ('L','R')}
        require(all(index in vertex_side for point,_,index,_ in binding[0][1] if point.z<min(soles.values())+3),'Unclassified original shoe support vertex')
        cross_midline=[{'native_vertex':i,'source_vertex':index,'point':list(point),'actual_leg':vertex_side[index]}
                       for i,(point,_,index,_) in enumerate(binding[0][1])
                       if index in vertex_side and point.z<min(soles.values())+1 and point.y*signs[vertex_side[index]]<0]
        print('SKELEBOT_ORIGINAL_SHOE_CROSS_MIDLINE',len(cross_midline),flush=True)

        with temporary_fk_pose(lower_rig) as apply:
            for n in range(160):
                lx,ly,lz,rx,ry,rz=sample(DANCE_KEYS,n);ease=smooth(min(1,n/12,(159-n)/15))
                root_shift=native_to_source@Vector((0,-.6*(lz-rz),-.6*ease));offsets={'L':Vector((3.0*lx,ly,3.0*lz)),'R':Vector((3.0*rx,ry,3.0*rz))}
                original_offsets={side:value.copy() for side,value in offsets.items()}
                for iteration in range(12):
                    matrices={name:translation(root_shift) for name in joints}
                    for side,offset in offsets.items():
                        h,k,a=[joints[n] for n in ('Legs_'+side,'Legs_'+side+'.001','Foot_'+side)]
                        first,second,foot=solve_source_chain(h,k,a,root_shift,native_to_source@offset,carry_hinge=True)
                        for bone in descendants(parents,'Legs_'+side):matrices[bone]=first
                        for bone in descendants(parents,'Legs_'+side+'.001'):matrices[bone]=second
                        for bone in descendants(parents,'Foot_'+side):matrices[bone]=foot
                    apply(matrices);deformed=evaluated_mesh('l_legs',bpy.context.evaluated_depsgraph_get())
                    minima={side:float('inf') for side in signs}
                    for point,_,index,_ in binding[0][1]:
                        changed=point+(matrix@deformed[index][0])-baseline['l_legs'][index][0]
                        z=round(changed.z*64)/64
                        side=vertex_side.get(index)
                        if side is not None:minima[side]=min(minima[side],z)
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
        raw,report=bake_armature_clip(models['lower'],lower_frame,('l_legs',),lower_rig,transforms,name='dance',frame_msec=25,refine_uv=True)
        files['lower_dance.md3']=raw;reports['lower_dance.md3']=report
        lower_rig.data.pose_position='REST'
        for stance,suffix in ((11,''),(12,'_gauntlet')):
            frame=int(rows[stance][0]);bpy.context.scene.frame_set(frame+1);bpy.context.view_layer.update();joints=original_joints(upper_rig)
            upper_matrix,_,_,_=register_source_pose(models['upper'],frame,('u_arms','u_torso'),refine_uv=True)
            to_source=upper_matrix.to_3x3().inverted()
            require(bpy.data.objects['tag_weapon'].parent_bone=='Hand_R','Original weapon hand changed')
            for kind,count in (('offensive',24),('dance',160)):
                transforms=[]
                for n in range(count):
                    if kind=='offensive':x,y,z,lean,yaw=sample(OFF_KEYS,n)
                    else:
                        lx,ly,lz,rx,ry,rz=sample(DANCE_KEYS,n);ease=smooth(min(1,n/12,(159-n)/15));x=7*ease+(lx-rx)*2;y=3*ease+(ly-ry);z=10*ease+(lz-rz)*3;lean=(lz-rz)*2;yaw=(ly-ry)*2
                    pivot=upper_matrix@joints['vertebral2'];native_body=translation(pivot)@Euler((0,math.radians(lean),math.radians(yaw)),'XYZ').to_matrix().to_4x4()@translation(-pivot)
                    body=upper_matrix.inverted()@native_body@upper_matrix
                    pose=arm_pose(upper_rig,joints,to_source@Vector((x,y,z)),body)
                    transforms.append(pose)
                name='upper_'+kind+suffix+'.md3';raw,report=bake_armature_clip(models['upper'],frame,('u_arms','u_torso'),upper_rig,transforms,name=kind,frame_msec=90 if kind=='offensive' else 25,refine_uv=True);files[name]=raw;reports[name]=report
        audits={name:audit(models['lower'] if name.startswith('lower') else models['upper'],load_model(raw),0,(models['lower'] if name.startswith('lower') else models['upper']).header[4]) for name,raw in files.items()}
        for name,raw in files.items():(args.output/name).write_bytes(raw)
        result={'provider':'OpenArena','model':'skelebot','source_rig_url':'https://openarena.ws/svn/source/assets/models/skelebot/robodeath-armature1.blend','source_mesh_sha256':{part:sha256(assets.read(root+part+'.md3')).hexdigest() for part in ('lower','upper')},'sole_errors':{side:max(abs(c['native_quantized_sole_errors'][side]) for c in contacts) for side in ('L','R')},'foot_region_y_sign':signs,'foot_regions':foot_regions,'original_shoe_cross_midline':cross_midline,'source_rig_sha256':RIG_SHA,'source_unchanged':sha256(args.rig.read_bytes()).hexdigest()==RIG_SHA,'scope':'Actual original Armature skinning, temporary original hidden graph activation, actual native/source orientation, rigid UV refinement, deliberate mechanical pauses; source-weight foot regions, exact native endpoints; technical/artistic/runtime acceptance separate','source_frames':{'lower':lower_frame,'upper':int(rows[11][0]),'upper_gauntlet':int(rows[12][0])},'choreography':{'offensive':'PistonChallenge','dance':'MechanicalLockStep'},'keys':{'offensive':OFF_KEYS,'dance':DANCE_KEYS},'files':{name:sha256(raw).hexdigest() for name,raw in files.items()},'reports':reports,'audits':audits,'contacts':contacts,'generator_sha256':sha256(Path(__file__).read_bytes()).hexdigest(),'tools_sha256':{name:sha256(Path(__file__).with_name(name).read_bytes()).hexdigest() for name in ('source_armature_clip.py','oa_integrated_rig.py','author_oa_integrated_taunts.py','md3_blender_rig.py','rigged_md3.py','rigid_motion.py','author_oa_taunt_model.py','prepare_hq_models.py','prepare_taunt_model.py','audit_md3_motion.py')}}
        (args.output/'AUTHORING.json').write_text(json.dumps(result,indent=2)+'\n');assets.close();print(json.dumps({name:r['mechanical_deformation'] for name,r in audits.items()}));require(all(r['mechanical_deformation']=='PASS' for r in audits.values()),'Mechanical failures retained; no acceptance')



if __name__=='__main__':main()
