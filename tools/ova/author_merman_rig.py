# SPDX-License-Identifier: GPL-2.0-or-later
"""Original-source Merman claw challenge and jointed aquatic body-wave dance.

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

RIG_SHA='762f19c91079b8e2563fb7573053a7a8d8f0875bb67859b61c77356dcd333fee'
# The genuine lower rig is a jointed tail, not a pair of human legs.
OFF_KEYS=((0,0,0,0,0,0),(4,-4,3,12,2,-3),(8,-9,5,35,4,-5),
 (12,-7,7,18,2,-3),(16,-9,5,35,4,-5),(20,-3,2,10,1,0),(23,0,0,0,0,0))
WAVE_KEYS=((0,0,0),(16,1,-.3),(36,-1,.3),(56,1,.3),(76,-1,-.3),
 (96,1,-.3),(116,-1,.3),(136,1,.3),(159,0,0))
FINGER_KEYS=((0,0.),(4,.6),(8,1.),(12,.4),(16,1.),(20,.5),(23,0.))
TAIL_CHAIN=('Bone','Bone.001','Bone.008','Bone.002','Bone.003','Bone.007','Bone.005','Bone.006')
TAIL_BEND=(.4,1.,1.2,-.6,-1.,-.8,.4,.5)
LOWER_MESHES={'':('l_legs','l_fins'),'_1':('l_legs.001','l_fins.001'),'_2':('l_legs.002','l_fins.002')}
UPPER_MESHES={'':('u_torso','u_brac','u_fins'),
 '_1':('u_torso.001','u_fins.001','u_brac.001'),
 '_2':('u_torso.002','u_brac.002','u_fins.002')}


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
    h,k,a=[body@joints[n] for n in ('Bone_L.001','Bone_L.002','Bone_L.003')]
    first=translation(h)@Euler((0,math.radians(offset.x),math.radians(offset.y)),'XYZ').to_matrix().to_4x4()@translation(-h)
    elbow=first@k;axis=first.to_3x3()@(k-h).cross(a-k).normalized()
    second=translation(elbow)@Matrix.Rotation(math.radians(offset.z),4,axis)@translation(-elbow)@first
    require((first@k-second@k).length<1e-4,'Original elbow attachment changed')
    for name in descendants(parents,'Bone_L.001'):matrices[name]=first@body
    for name in descendants(parents,'Bone_L.002'):matrices[name]=second@body
    return matrices


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('rig',type=Path);parser.add_argument('assets',type=Path);parser.add_argument('output',type=Path)
    parser.add_argument('--lod',choices=('primary','1','2'),default='primary')
    args=parser.parse_args(sys.argv[sys.argv.index('--')+1:]);suffix='' if args.lod=='primary' else '_'+args.lod;lower_meshes=LOWER_MESHES[suffix];upper_meshes=UPPER_MESHES[suffix];require(not args.output.exists(),'Use a new output directory')
    require(sha256(args.rig.read_bytes()).hexdigest()==RIG_SHA,'Wrong original free Merman source')
    args.output.mkdir(parents=True);bpy.ops.wm.open_mainfile(filepath=str(args.rig),use_scripts=False)
    with evaluated_source_meshes(('Armature','Armature.001','tag_torso','tag_head','tag_weapon',*dict.fromkeys(name for meshes in LOWER_MESHES.values() for name in meshes),*upper_meshes)):
        assets=Assets('oa',args.assets);root='models/players/merman/';models={name:load_model(assets.read(root+name+suffix+'.md3')) for name in ('lower','upper')}
        rows=animation_rows(assets.read(root+'animation.cfg'));lower_frame=int(rows[22][0]-rows[13][0]+rows[6][0]);files={};reports={}
        lower_rig=bpy.data.objects['Armature.001'];upper_rig=bpy.data.objects['Armature']
        lower_rig.data.pose_position='POSE';bpy.context.scene.frame_set(175);bpy.context.view_layer.update()
        joints=original_joints(lower_rig);transforms=[];contacts=[]
        matrix,baseline,binding,fit=register_source_pose(models['lower'],lower_frame,lower_meshes)
        parents={b.name:b.parent.name if b.parent else None for b in lower_rig.pose.bones}
        require(tuple(parents[n] for n in TAIL_CHAIN[1:])==TAIL_CHAIN[:-1],'Original articulated tail hierarchy changed')
        supports={}
        for source_suffix,names in LOWER_MESHES.items():
            control=load_model(assets.read(root+'lower'+source_suffix+'.md3'))
            m,base,bound,_=register_source_pose(control,lower_frame,names)
            records=[(surface,name,native,point,index) for surface,(name,rows_) in enumerate(zip(names,bound))
                     for native,(point,_,index,_) in enumerate(rows_[1])]
            supports[source_suffix]={'matrix':m,'baseline':base,'records':records,'sole':min(p.z for _,_,_,p,_ in records)}
        records=supports[suffix]['records']
        foot_regions={'support':[{'surface':surface,'vertex':native} for surface,_,native,_,_ in records]}
        anchor=joints['Bone.005'];all_meshes=tuple(dict.fromkeys(name for meshes in LOWER_MESHES.values() for name in meshes))
        with temporary_fk_pose(lower_rig) as apply:
            for n in range(160):
                envelope=smooth(min(1,n/16,(159-n)/24));matrices={name:Matrix.Identity(4) for name in joints};carry=Matrix.Identity(4)
                for index,bone in enumerate(TAIL_CHAIN):
                    side,forward=sample(WAVE_KEYS,min(159,n+index*3));pivot=carry@joints[bone]
                    turn=translation(pivot)@Euler((math.radians(4*TAIL_BEND[index]*side*envelope),math.radians(2*forward*envelope),0),'XYZ').to_matrix().to_4x4()@translation(-pivot)
                    if bone in ('Bone.005','Bone.006'):
                        # Keep the actual supporting distal-tail orientation;
                        # move its head with the connected parent, as a planted
                        # ankle compensates a bending limb. No vertex edits.
                        carry=translation(pivot-joints[bone])
                    else:carry=turn@carry
                    matrices[bone]=carry
                # The source joint and all3original skins control ONE common
                # root curve. PerLOD roots would separate lower/torso tags.
                correction=Vector((0,0,0))
                for iteration in range(6):
                    pose={name:translation(correction)@delta for name,delta in matrices.items()};apply(pose)
                    graph=bpy.context.evaluated_depsgraph_get();deformed={name:evaluated_mesh(name,graph) for name in all_meshes};errors={};needed=[]
                    for key,control in supports.items():
                        m=control['matrix'];base=control['baseline']
                        actual=min(round((point+(m@deformed[name][index][0])-base[name][index][0]).z*64)/64 for _,name,_,point,index in control['records'])
                        errors[key]=control['sole']-actual;needed.append(errors[key]/m[2][2])
                    current=lower_rig.matrix_world@lower_rig.pose.bones['Bone.005'].head;dx=anchor.x-current.x;dy=anchor.y-current.y
                    if max(map(abs,errors.values()))<=1/64 and max(abs(dx),abs(dy))<=1/64:break
                    if max(needed)-min(needed)>1/32+1e-7:
                        (args.output/'ROOT-SUPPORT-FAILURE.json').write_text(json.dumps({'frame':n,'errors':errors,'needed':needed,'root_correction':list(correction)},indent=2)+'\n')
                    require(max(needed)-min(needed)<=1/32+1e-7,'Original LOD support planes need incompatible root corrections')
                    correction+=Vector((dx,dy,(min(needed)+max(needed))/2))
                require(max(map(abs,errors.values()))<=1/64,'Actual original-skin tail support did not converge across allLODs')
                transforms.append(pose);contacts.append({'frame':n,'support':[0,0,0],'root_correction':list(correction),'native_quantized_sole_errors':{'support':errors[suffix]},'all_lod_quantized_support_errors':errors,'iterations':iteration+1})
        raw,report=bake_armature_clip(models['lower'],lower_frame,lower_meshes,lower_rig,transforms,name='dance',frame_msec=25)
        files['lower_dance.md3']=raw;reports['lower_dance.md3']=report
        lower_rig.data.pose_position='REST'
        for stance,weapon_suffix in ((11,''),(12,'_gauntlet')):
            frame=int(rows[stance][0]);bpy.context.scene.frame_set(175);bpy.context.view_layer.update();joints=original_joints(upper_rig);upper_parents={b.name:b.parent.name if b.parent else None for b in upper_rig.pose.bones}
            for kind,count in (('offensive',24),('dance',160)):
                transforms=[]
                for n in range(count):
                    if kind=='offensive':x,y,z,lean,yaw=sample(OFF_KEYS,n)
                    else:
                        side,forward=sample(WAVE_KEYS,n);ease=smooth(min(1,n/16,(159-n)/24));x=(-6+side)*ease;y=4*ease;z=(23+7*side)*ease;lean=forward*3*ease;yaw=side*3*ease
                    pivot=joints['spinal1'];body=translation(pivot)@Euler((0,math.radians(lean),math.radians(yaw)),'XYZ').to_matrix().to_4x4()@translation(-pivot)
                    pose=arm_pose(upper_rig,joints,Vector((x,y,z)),body)
                    # Uncurl the actual original free-claw finger chains.
                    openness=sample(FINGER_KEYS,n)[0] if kind=='offensive' else .7*smooth(min(1,n/16,(159-n)/24))
                    for name in ('Bone_L.004','Bone_L.008','Bone_L.012','Bone_L.011'):
                        finger=upper_rig.pose.bones[name];parent=finger.parent
                        position,rotation,scale=finger.matrix_basis.decompose()
                        basis=Matrix.LocRotScale(position,rotation.slerp(Quaternion((1,0,0,0)),openness),scale)
                        parent_target=upper_rig.matrix_world.inverted()@pose[parent.name]@upper_rig.matrix_world@parent.matrix
                        desired=finger.bone.convert_local_to_pose(basis,finger.bone.matrix_local,parent_matrix=parent_target,parent_matrix_local=parent.bone.matrix_local)
                        delta=(upper_rig.matrix_world@desired)@(upper_rig.matrix_world@finger.matrix).inverted()
                        # Connected phalanges must follow their original parent;
                        # leaving old child targets would detach a finger chain.
                        for child in descendants(upper_parents,name):pose[child]=delta
                    transforms.append(pose)
                name='upper_'+kind+weapon_suffix+'.md3';raw,report=bake_armature_clip(models['upper'],frame,upper_meshes,upper_rig,transforms,name=kind,frame_msec=90 if kind=='offensive' else 25);files[name]=raw;reports[name]=report
        audits={name:audit(models['lower'] if name.startswith('lower') else models['upper'],load_model(raw),0,(models['lower'] if name.startswith('lower') else models['upper']).header[4]) for name,raw in files.items()}
        for name,raw in files.items():(args.output/name).write_bytes(raw)
        result={'provider':'OpenArena','model':'merman','source_rig_url':'https://openarena.ws/svn/source/assets/models/merman/merman-anim-final-LOD.blend','source_mesh_sha256':{part:sha256(assets.read(root+part+suffix+'.md3')).hexdigest() for part in ('lower','upper')},'sole_errors':{side:max(abs(c['native_quantized_sole_errors'][side]) for c in contacts) for side in ('support',)},'support_type':'original jointed tail','foot_regions':foot_regions,'source_rig_sha256':RIG_SHA,'source_unchanged':sha256(args.rig.read_bytes()).hexdigest()==RIG_SHA,'scope':'Actual original Armature skinning, temporary original hidden graph activation, original claw and actual jointed tail; original lower support region, exact native endpoints; technical/artistic/runtime acceptance separate','source_frames':{'lower':lower_frame,'upper':int(rows[11][0]),'upper_gauntlet':int(rows[12][0])},'choreography':{'offensive':'AquaticClawChallenge','dance':'ArticulatedBodyWave'},'source_suffix':suffix,'source_scene_frames':{'lower':175,'upper':175,'upper_gauntlet':175},'source_meshes':{'lower':lower_meshes,'upper':upper_meshes},'keys':{'offensive':OFF_KEYS,'dance_wave':WAVE_KEYS,'tail_bend':TAIL_BEND},'files':{name:sha256(raw).hexdigest() for name,raw in files.items()},'reports':reports,'audits':audits,'contacts':contacts,'generator_sha256':sha256(Path(__file__).read_bytes()).hexdigest(),'tools_sha256':{name:sha256(Path(__file__).with_name(name).read_bytes()).hexdigest() for name in ('source_armature_clip.py','oa_integrated_rig.py','author_oa_integrated_taunts.py','md3_blender_rig.py','rigged_md3.py','rigid_motion.py','author_oa_taunt_model.py','prepare_hq_models.py','prepare_taunt_model.py','audit_md3_motion.py')}}
        (args.output/'AUTHORING.json').write_text(json.dumps(result,indent=2)+'\n');assets.close();print(json.dumps({name:r['mechanical_deformation'] for name,r in audits.items()}));require(all(r['mechanical_deformation']=='PASS' for r in audits.values()),'Mechanical failures retained; no acceptance')



if __name__=='__main__':main()
