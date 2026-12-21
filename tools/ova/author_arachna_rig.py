# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline original-rig Arachna claw challenge and alternating eight-leg weave.

Uses the original Action on its original 19-bone deform armature, restoring
an omitted source-file assignment in memory only. Eight genuine leg chains,
source skin weights, native endpoints, UVs, topology and tags are retained.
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
from oa_integrated_rig import solve_source_chain,descendants,temporary_fk_pose,evaluated_source_meshes
from rigged_md3 import translation
from author_oa_taunt_model import smooth
from audit_md3_motion import audit

RIG_SHA='20d2a762907980a7b03769e55eb0e235937e9165e4cd002e03a0f5e93a1bc584'
OFF_KEYS=((0,0,0,0,0,0),(4,2,2,5,-1,2),(8,6,5,16,-3,4),
          (12,11,7,11,-4,5),(16,11,7,11,-4,5),(20,3,2,4,-1,2),(23,0,0,0,0,0))
LOWER_MESHES={'':('l_spider',),'_1':('l_spider.001',),'_2':('l_spider.002',)}
UPPER_MESHES={'':('u_body','u_jewelry','u_ears','u_hair'),
 '_1':('u_hair.001','u_ears.001','u_jewelry.001','u_body.001'),
 '_2':('u_body.002','u_jewelry.002','u_ears.002','u_hair.002')}
LEGS={f'leg{i+1:02}':tuple(f'leg.{3*i+k:03}' for k in (1,2,3)) for i in range(8)}
GROUP_A={0,2,5,7}


def sample(keys,n):
    for a,b in zip(keys,keys[1:]):
        if a[0]<=n<=b[0]:
            t=smooth((n-a[0])/(b[0]-a[0]));return tuple(x+(y-x)*t for x,y in zip(a[1:],b[1:]))
    raise ValueError('Outside authored phase')


def original_joints(rig):
    return {b.name:rig.matrix_world@b.head for b in rig.pose.bones}


def steps(n):
    # Four stable supports remain planted while the other original four
    # legs lift, sweep and plant. Each half-cycle includes a full settle.
    result={role:Vector((0,0,0)) for role in LEGS}
    for begin,group,direction in ((8,GROUP_A,1),(46,set(range(8))-GROUP_A,-1),
                                  (84,GROUP_A,-1),(122,set(range(8))-GROUP_A,1)):
        t=n-begin
        if not 0<=t<=28:continue
        lift=smooth(t/7) if t<7 else 1. if t<14 else 1-smooth((t-14)/7) if t<21 else 0.
        sweep=smooth(t/14) if t<14 else 1-smooth((t-14)/14)
        for i,role in enumerate(LEGS):
            if i in group:result[role]=Vector((direction*3*sweep,(1 if i<4 else -1)*1.5*sweep,3*lift))
    return result


def arm_pose(rig,joints,offset,body):
    parents={b.name:b.parent.name if b.parent else None for b in rig.pose.bones}
    pose={n:body for n in joints}
    chain=('Bone.002_L.001','Bone.002_L.002','Bone.002_L.003')
    h,k,a=[body@joints[n] for n in chain];target=a+offset;axis=target-h
    # The original elbow cap has a hard 100% upper/forearm weight split.
    # A Cartesian path through the shoulder folded it beyond the original
    # weapon stance and tore native edge330/331. Keep that measured source
    # flexion as the tightest fold; shoulder movement still leads the claw.
    low=max(abs((k-h).length-(a-k).length)+1/64,(a-h).length)
    high=(k-h).length+(a-k).length-1/64
    require(axis.length>0 and low<high,'Invalid original Arachna arm')
    target=h+axis*(max(low,min(high,axis.length))/axis.length)
    first,second,_=solve_source_chain(h,k,a,Vector((0,0,0)),target-a,carry_hinge=True)
    require((first@k-second@k).length<1e-4,'Original elbow disconnected')
    for bone in descendants(parents,chain[0]):pose[bone]=first@body
    for bone in descendants(parents,chain[1]):pose[bone]=second@body
    return pose


def main():
    p=ArgumentParser(description=__doc__)
    for name in ('rig','assets','output'):p.add_argument(name,type=Path)
    p.add_argument('--lod',choices=('primary','1','2'),default='primary')
    args=p.parse_args(sys.argv[sys.argv.index('--')+1:]);require(not args.output.exists(),'Use a new output directory')
    require(sha256(args.rig.read_bytes()).hexdigest()==RIG_SHA,'Wrong original free Arachna source')
    suffix='' if args.lod=='primary' else '_'+args.lod;lo=LOWER_MESHES[suffix];up=UPPER_MESHES[suffix]
    args.output.mkdir(parents=True);bpy.ops.wm.open_mainfile(filepath=str(args.rig),use_scripts=False)
    with evaluated_source_meshes(('Armature','Armature.001','Armature.002',*lo,*up,'tag_torso','tag_head','tag_weapon')):
        for obj in bpy.data.objects:
            for modifier in obj.modifiers:
                if modifier.type in ('EDGE_SPLIT','SOFT_BODY'):modifier.show_viewport=False
        lower_rig=bpy.data.objects['Armature.002'];upper_rig=bpy.data.objects['Armature']
        require(upper_rig.animation_data is None or upper_rig.animation_data.action is None,'Unexpected source action')
        require(bpy.data.objects['Armature.001'].animation_data.action.name=='Action','Original source action changed')
        upper_rig.animation_data_create().action=bpy.data.actions['Action']
        assets=Assets('oa',args.assets);root='models/players/arachna/'
        models={part:load_model(assets.read(root+part+suffix+'.md3')) for part in ('lower','upper')}
        rows=animation_rows(assets.read(root+'animation.cfg'));lower_frame=int(rows[22][0]-rows[13][0]+rows[6][0])
        lower_rig.data.pose_position='POSE';bpy.context.scene.frame_set(lower_frame+1);bpy.context.view_layer.update()
        joints=original_joints(lower_rig);parents={b.name:b.parent.name if b.parent else None for b in lower_rig.pose.bones}
        matrix,baseline,binding,fit=register_source_pose(models['lower'],lower_frame,lo,refine_uv=True)
        to_source=matrix.to_3x3().inverted();obj=bpy.data.objects[lo[0]];names={g.index:g.name for g in obj.vertex_groups}
        groups={role:descendants(parents,bones[0]) for role,bones in LEGS.items()};roles={}
        for vertex in obj.data.vertices:
            mass={role:sum(g.weight for g in vertex.groups if names[g.group] in members) for role,members in groups.items()}
            if max(mass.values())>0:
                ordered=sorted(mass,key=mass.get,reverse=True)
                require(mass[ordered[0]]-mass[ordered[1]]>1e-6,'Ambiguous original spider-leg support')
                roles[vertex.index]=ordered[0]
        regions={role:[i for i,(_,_,index,_) in enumerate(binding[0][1]) if roles.get(index)==role] for role in LEGS}
        require(all(regions.values()),'Missing original spider leg')
        soles={role:min(binding[0][1][i][0].z for i in ids) for role,ids in regions.items()}
        foot_tips={r:lower_rig.matrix_world@lower_rig.pose.bones[bones[2]].tail for r,bones in LEGS.items()}
        transforms=[];contacts=[]
        with temporary_fk_pose(lower_rig) as apply:
            for n in range(160):
                intended=steps(n);offsets={r:v.copy() for r,v in intended.items()}
                envelope=smooth(min(1,n/12,(159-n)/15));root_shift=to_source@Vector((.4*envelope,0,-.5*envelope))
                for iteration in range(16):
                    pose={name:translation(root_shift) for name in joints}
                    for role,(base,second,third) in LEGS.items():
                        # The proximal coxa stays on the body. Solve the two
                        # real distal segments to the original foot-tip tail.
                        h,k=joints[second],joints[third]
                        # Pose-space tail below is captured from the original
                        # source pose before applying temporary FK.
                        a=foot_tips[role]
                        first,last,_=solve_source_chain(h,k,a,root_shift,to_source@offsets[role],carry_hinge=True)
                        for bone in descendants(parents,second):pose[bone]=first
                        for bone in descendants(parents,third):pose[bone]=last
                    apply(pose);deformed=evaluated_mesh(lo[0],bpy.context.evaluated_depsgraph_get());minima={r:float('inf') for r in LEGS}
                    for point,_,index,_ in binding[0][1]:
                        role=roles.get(index)
                        if role is None:continue
                        changed=point+matrix@deformed[index][0]-baseline[lo[0]][index][0]
                        minima[role]=min(minima[role],round(changed.z*64)/64)
                    errors={r:soles[r]+intended[r].z-minima[r] for r in LEGS}
                    if max(abs(v) for v in errors.values())<=1/64:break
                    for role,error in errors.items():offsets[role].z+=max(-.2,min(.2,error))
                if max(abs(v) for v in errors.values())>1/64:
                    (args.output/'SOLE-FAILURE.json').write_text(json.dumps({'frame':n,'errors':errors},indent=2)+'\n')
                require(max(abs(v) for v in errors.values())<=1/64,'Actual eight-leg support did not converge')
                transforms.append(pose);contacts.append({'frame':n,**{r:list(v) for r,v in intended.items()},'native_quantized_sole_errors':errors,'iterations':iteration+1})
        files={};reports={}
        raw,report=bake_armature_clip(models['lower'],lower_frame,lo,lower_rig,transforms,name='dance',frame_msec=25,refine_uv=True)
        files['lower_dance.md3']=raw;reports['lower_dance.md3']=report;lower_rig.data.pose_position='REST'
        for stance,weapon_suffix in ((11,''),(12,'_gauntlet')):
            frame=int(rows[stance][0]);bpy.context.scene.frame_set(frame+1);bpy.context.view_layer.update();joints=original_joints(upper_rig)
            um,_,_,_=register_source_pose(models['upper'],frame,up,refine_uv=True);inverse=um.to_3x3().inverted()
            require(bpy.data.objects['tag_weapon'].parent_bone=='Bone.002_L.005','Original weapon hand changed')
            for kind,count in (('offensive',24),('dance',160)):
                transforms=[]
                for n in range(count):
                    if kind=='offensive':x,y,z,lean,yaw=sample(OFF_KEYS,n)
                    else:
                        offsets=steps(n);beat=sum(v.x for v in offsets.values())/12;lift=sum(v.z for v in offsets.values())/12
                        e=smooth(min(1,n/12,(159-n)/15));x=3*e;y=4*beat;z=7*e+lift;lean=-2*lift;yaw=3*beat
                    pivot=um@joints['abdomen'];native=translation(pivot)@Euler((0,math.radians(lean),math.radians(yaw)),'XYZ').to_matrix().to_4x4()@translation(-pivot)
                    body=um.inverted()@native@um
                    transforms.append(arm_pose(upper_rig,joints,body.to_3x3()@(inverse@Vector((x,y,z))),body))
                name='upper_'+kind+weapon_suffix+'.md3';raw,report=bake_armature_clip(models['upper'],frame,up,upper_rig,transforms,name=kind,frame_msec=90 if kind=='offensive' else 25,refine_uv=True)
                files[name]=raw;reports[name]=report
        audits={name:audit(models['lower'] if name.startswith('lower') else models['upper'],load_model(raw),0,(models['lower'] if name.startswith('lower') else models['upper']).header[4]) for name,raw in files.items()}
        for name,raw in files.items():(args.output/name).write_bytes(raw)
        result={'provider':'OpenArena','model':'arachna','source_rig_url':'https://openarena.ws/svn/source/assets/models/arachna/spid37animLOD.blend','source_mesh_sha256':{part:sha256(assets.read(root+part+suffix+'.md3')).hexdigest() for part in ('lower','upper')},'source_rig_sha256':RIG_SHA,'source_unchanged':sha256(args.rig.read_bytes()).hexdigest()==RIG_SHA,'source_suffix':suffix,'source_frames':{'lower':lower_frame,'upper':int(rows[11][0]),'upper_gauntlet':int(rows[12][0])},'source_meshes':{'lower':lo,'upper':up},'source_action_reconnected':'Existing original Action -> original 19-bone Armature, memory only; source file unchanged','support_type':'original eight jointed spider legs','foot_regions':regions,'sole_errors':{r:max(abs(c['native_quantized_sole_errors'][r]) for c in contacts) for r in LEGS},'choreography':{'offensive':'ArachnidClawChallenge','dance':'AlternatingEightLegWeave'},'scope':'Original rig and original skin weights, eight separately tracked support regions and actual quantized foot trajectory. No anatomy, artistic or runtime acceptance inferred.','keys':{'offensive':OFF_KEYS,'dance':'Four explicit alternating tetrapod lift/sweep/plant/settle phrases; no runtime generation'},'contacts':contacts,'files':{n:sha256(b).hexdigest() for n,b in files.items()},'reports':reports,'audits':audits,'generator_sha256':sha256(Path(__file__).read_bytes()).hexdigest(),'tools_sha256':{n:sha256(Path(__file__).with_name(n).read_bytes()).hexdigest() for n in ('source_armature_clip.py','oa_integrated_rig.py','author_oa_integrated_taunts.py','md3_blender_rig.py','rigged_md3.py','rigid_motion.py','author_oa_taunt_model.py','prepare_hq_models.py','prepare_taunt_model.py','audit_md3_motion.py')}}
        (args.output/'AUTHORING.json').write_text(json.dumps(result,indent=2)+'\n');assets.close();print(json.dumps({n:a['mechanical_deformation'] for n,a in audits.items()}));require(all(a['mechanical_deformation']=='PASS' for a in audits.values()),'Mechanical failures retained; not accepted')


if __name__=='__main__':main()