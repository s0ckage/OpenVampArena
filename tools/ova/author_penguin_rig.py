# SPDX-License-Identifier: GPL-2.0-or-later
"""Original-source Penguin flipper challenge and little Running Man.

Offline Blender only. Retains native geometry/UVs and genuine source skin
weights, with fixed anatomical chains and the existing MD3 stream builder.
"""
from argparse import ArgumentParser
from pathlib import Path
from hashlib import sha256
import sys,json,math,bpy
from mathutils import Matrix,Vector,Euler
sys.path.insert(0,str(Path(__file__).resolve().parent))
from md3_blender_rig import Assets,animation_rows
from prepare_hq_models import load_model,require
from source_armature_clip import bake_armature_clip,register_source_pose,evaluated_mesh
from oa_integrated_rig import solve_source_chain,descendants,temporary_fk_pose
from rigged_md3 import translation
from author_oa_taunt_model import smooth,VERTEX
from prepare_taunt_model import surface_sections
from audit_md3_motion import audit

RIG_SHA='d41d1c06db555ad46f1e82b761408394582b471f3955b76c2da0cf7d23df4170'
# The actual right support hand begins across the weapon, at negative Y,
# while its shoulder lies at positive Y. Release it toward its own side;
# the opposite direction drove its original shoulder seam across the chest.
OFF_KEYS=((0,0,0,0,0,0),(4,-2,4,5,1,-2),(8,-4,10,10,3,-4),
          (11,-4,10,10,3,-4),(15,6,9,7,4,3),(18,6,9,7,4,3),
          (20,1,5,4,1,1),(23,0,0,0,0,0))
# Slow recognisable Running Man: alternating knee lifts and backward
# support-foot slides on half-second beats, with an explicit idle closure.
DANCE_KEYS=((0,0,0,0,0,0,0),(20,1,0,1,-1,0,0),
            (40,-1,0,0,1,0,1),(60,1,0,1,-1,0,0),
            (80,-1,0,0,1,0,1),(100,1,0,1,-1,0,0),
            (120,-1,0,0,1,0,1),(140,1,0,1,-1,0,0),(159,0,0,0,0,0,0))



def sample(keys,n):
    for a,b in zip(keys,keys[1:]):
        if a[0]<=n<=b[0]:
            t=smooth((n-a[0])/(b[0]-a[0]));return tuple(x+(y-x)*t for x,y in zip(a[1:],b[1:]))
    raise ValueError('Outside authored phase')


def original_joints(rig):
    return {b.name:rig.matrix_world@b.head for b in rig.pose.bones}


def arm_pose(rig,joints,offset,body):
    parents={b.name:b.parent.name if b.parent else None for b in rig.pose.bones}
    upper=descendants(parents,'Spine2');matrices={n:body if n in upper else Matrix.Identity(4) for n in joints}
    # tag_weapon is genuinely parented to L_Hand in the original model.
    # The free right flipper does the challenge; never swap based on world Y.
    h,k,a=[body@joints[n] for n in ('R_Shoulder','R_Arm2','R_Hand')]
    target=a+offset;direction=target-h;length=direction.length
    u=(k-h).length;l=(a-k).length;minimum=abs(u-l)+1/64;maximum=u+l-1/64
    require(minimum<maximum and length>0,'Degenerate original flipper')
    target=h+direction*(max(minimum,min(maximum,length))/length)
    first,second,_=solve_source_chain(h,k,a,Vector((0,0,0)),target-a,carry_hinge=True)
    require(max(abs((first@k-first@h).length-(k-h).length),
                abs((second@a-second@k).length-(a-k).length),
                (first@k-second@k).length)<1e-4,'Source flipper length or elbow attachment changed')
    for name in descendants(parents,'R_Shoulder'):matrices[name]=first@body
    for name in descendants(parents,'R_Arm2'):matrices[name]=second@body
    for name in descendants(parents,'R_Hand'):matrices[name]=second@body
    return matrices


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('rig',type=Path);parser.add_argument('assets',type=Path);parser.add_argument('output',type=Path)
    args=parser.parse_args(sys.argv[sys.argv.index('--')+1:]);require(not args.output.exists(),'Use a new output directory')
    require(sha256(args.rig.read_bytes()).hexdigest()==RIG_SHA,'Wrong original free Penguin source')
    args.output.mkdir(parents=True);bpy.ops.wm.open_mainfile(filepath=str(args.rig),use_scripts=False)
    assets=Assets('oa',args.assets);root='models/players/penguin/';models={name:load_model(assets.read(root+name+'.md3')) for name in ('lower','upper')}
    rows=animation_rows(assets.read(root+'animation.cfg'));lower_frame=int(rows[22][0]-rows[13][0]+rows[6][0]);files={};reports={}
    lower_rig=bpy.data.objects['Armature'];upper_rig=bpy.data.objects['Armature.001']
    lower_rig.data.pose_position='POSE';bpy.context.scene.frame_set(lower_frame+1);bpy.context.view_layer.update()
    joints=original_joints(lower_rig);transforms=[];contacts=[]
    matrix,baseline,binding,fit=register_source_pose(models['lower'],lower_frame,('l_legs',))
    signs={side:1 if (matrix@joints[side+'_Foot']).y>0 else -1 for side in ('L','R')}
    require(set(signs.values())=={-1,1},'Original foot support regions overlap')
    soles={side:min(point.z for point,_,_,_ in binding[0][1] if point.y*sign>0) for side,sign in signs.items()}
    parents={b.name:b.parent.name if b.parent else None for b in lower_rig.pose.bones}
    with temporary_fk_pose(lower_rig) as apply:
        for n in range(160):
            lx,ly,lz,rx,ry,rz=sample(DANCE_KEYS,n);ease=smooth(min(1,n/12,(159-n)/15))
            root_shift=Vector((0,0,-1.0*ease));offsets={'L':Vector((3.5*lx,ly,3.0*lz)),'R':Vector((3.5*rx,ry,3.0*rz))}
            original_offsets={side:value.copy() for side,value in offsets.items()}
            for iteration in range(10):
                matrices={name:translation(root_shift) for name in joints}
                for side,offset in offsets.items():
                    h,k,a=[joints[side+suffix] for suffix in ('_Thigh','_Leg','_Foot')]
                    first,second,foot=solve_source_chain(h,k,a,root_shift,offset,carry_hinge=True)
                    for bone in descendants(parents,side+'_Thigh'):matrices[bone]=first
                    for bone in descendants(parents,side+'_Leg'):matrices[bone]=second
                    for bone in descendants(parents,side+'_Foot'):matrices[bone]=foot
                apply(matrices);deformed=evaluated_mesh('l_legs',bpy.context.evaluated_depsgraph_get())
                minima={side:float('inf') for side in signs}
                for point,_,index,_ in binding[0][1]:
                    changed=point+(matrix@deformed[index][0])-baseline['l_legs'][index][0]
                    z=round(changed.z*64)/64
                    for side,sign in signs.items():
                        if point.y*sign>0:minima[side]=min(minima[side],z)
                errors={side:soles[side]+original_offsets[side].z-minima[side] for side in signs}
                if max(abs(v) for v in errors.values())<=1/64:break
                # Adjust the actual foot/ankle target and re-solve the fixed
                # source leg. Never move exported vertices to fake contact.
                for side,error in errors.items():offsets[side].z+=max(-.3,min(.3,error))
            require(max(abs(v) for v in errors.values())<=1/64,'Actual original-skin sole contact did not converge')
            transforms.append(matrices);contacts.append({'frame':n,'L':list(original_offsets['L']),'R':list(original_offsets['R']),
                'adjusted_ankles':{s:list(v) for s,v in offsets.items()},'native_quantized_sole_errors':errors,'iterations':iteration+1})
    raw,report=bake_armature_clip(models['lower'],lower_frame,('l_legs',),lower_rig,transforms,name='dance',frame_msec=25)
    files['lower_dance.md3']=raw;reports['lower_dance.md3']=report
    lower_rig.data.pose_position='REST'
    for stance,suffix in ((11,''),(12,'_gauntlet')):
        frame=int(rows[stance][0]);bpy.context.scene.frame_set(frame+1);bpy.context.view_layer.update();joints=original_joints(upper_rig)
        for kind,count in (('offensive',24),('dance',160)):
            transforms=[]
            for n in range(count):
                if kind=='offensive':x,y,z,lean,yaw=sample(OFF_KEYS,n)
                else:
                    lx,ly,lz,rx,ry,rz=sample(DANCE_KEYS,n);ease=smooth(min(1,n/12,(159-n)/15));x=lx*.5;y=-lx*1.5;z=(lz-rz)*2;lean=lx*2;yaw=lx*4
                pivot=joints['Spine2'];body=translation(pivot)@Euler((0,math.radians(lean),math.radians(yaw)),'XYZ').to_matrix().to_4x4()@translation(-pivot)
                transforms.append(arm_pose(upper_rig,joints,Vector((x,y,z)),body))
            name='upper_'+kind+suffix+'.md3';raw,report=bake_armature_clip(models['upper'],frame,('u_torso',),upper_rig,transforms,name=kind,frame_msec=90 if kind=='offensive' else 25);files[name]=raw;reports[name]=report
    audits={name:audit(models['lower'] if name.startswith('lower') else models['upper'],load_model(raw),0,(models['lower'] if name.startswith('lower') else models['upper']).header[4]) for name,raw in files.items()}
    for name,raw in files.items():(args.output/name).write_bytes(raw)
    result={'provider':'OpenArena','model':'penguin','source_rig_url':'https://openarena.ws/svn/source/assets/models/penguin/penguin11.blend','source_mesh_sha256':{part:sha256(assets.read(root+part+'.md3')).hexdigest() for part in ('lower','upper')},'sole_errors':{side:max(abs(c['native_quantized_sole_errors'][side]) for c in contacts) for side in ('L','R')},'foot_region_y_sign':signs,'source_rig_sha256':RIG_SHA,'source_unchanged':sha256(args.rig.read_bytes()).hexdigest()==RIG_SHA,'scope':'Actual original Armature skinning candidate; original endpoint geometry/normal/tag bytes, no scale; mechanical, contact and artistic/runtime acceptance separate','source_frames':{'lower':lower_frame,'upper':int(rows[11][0]),'upper_gauntlet':int(rows[12][0])},'choreography':{'offensive':'FistChallenge','dance':'LittleRunningMan'},'keys':{'offensive':OFF_KEYS,'dance':DANCE_KEYS},'files':{name:sha256(raw).hexdigest() for name,raw in files.items()},'reports':reports,'audits':audits,'contacts':contacts,'generator_sha256':sha256(Path(__file__).read_bytes()).hexdigest(),'tools_sha256':{name:sha256(Path(__file__).with_name(name).read_bytes()).hexdigest() for name in ('source_armature_clip.py','oa_integrated_rig.py','author_oa_integrated_taunts.py','md3_blender_rig.py','rigged_md3.py','rigid_motion.py','author_oa_taunt_model.py','prepare_hq_models.py','prepare_taunt_model.py','audit_md3_motion.py')}}
    (args.output/'AUTHORING.json').write_text(json.dumps(result,indent=2)+'\n');assets.close();print(json.dumps({name:r['mechanical_deformation'] for name,r in audits.items()}));require(all(r['mechanical_deformation']=='PASS' for r in audits.values()),'Mechanical failures retained; no acceptance')


if __name__=='__main__':main()
