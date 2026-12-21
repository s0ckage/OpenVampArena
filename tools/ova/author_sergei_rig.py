# SPDX-License-Identifier: GPL-2.0-or-later
"""Original-source Sergei right-fist challenge and grounded heavy Running Man.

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

RIG_SHA='184e5a7382c1c202282f97cbc4a2eea0f6ea419d085dba0f0bd663adaf55bf92'
# Sergei's genuine weapon tag is LEFT-hand parented. Release the crossed
# RIGHT support fist below the chest, then challenge forward on its own side.
OFF_KEYS=((0,0,0,0,0,0),(4,2,-4,-1,1,2),(8,3,-9,2,3,3),
 (12,8,-10,6,4,4),(16,8,-10,6,3,3),(20,2,-4,1,1,0),(23,0,0,0,0,0))
# Running Man reference: raised forward foot alternates with the sliding
# support foot. The original left/right stance and bone lengths are retained.
DANCE_KEYS=((0,0,0,0,0,0,0),(16,1,0,1,-.8,0,0),
 (36,-.8,0,0,1,0,1),(56,1,0,1,-.8,0,0),(76,-.8,0,0,1,0,1),
 (96,1,0,1,-.8,0,0),(116,-.8,0,0,1,0,1),(136,1,0,1,-.8,0,0),(159,0,0,0,0,0,0))
LOWER_MESHES={'':('l_legs',),'_1':('l_legs.001',),'_2':('l_legs.002',)}
UPPER_MESHES={'':('u_torso',),'_1':('u_torso.001',),'_2':('u_torso.002',)}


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
    h,k,a=[body@joints[n] for n in ('Bone.002_R.001','Bone.002_R.002','Bone.002_R.003')]
    target=a+offset;direction=target-h;length=direction.length
    u=(k-h).length;l=(a-k).length;minimum=abs(u-l)+1/64;maximum=u+l-1/64
    require(minimum<maximum and length>0,'Degenerate original free-arm chain')
    target=h+direction*(max(minimum,min(maximum,length))/length)
    first,second,_=solve_source_chain(h,k,a,Vector((0,0,0)),target-a,carry_hinge=True)
    require((first@k-second@k).length<1e-4,'Original elbow attachment changed')
    for name in descendants(parents,'Bone.002_R.001'):matrices[name]=first@body
    for name in descendants(parents,'Bone.002_R.002'):matrices[name]=second@body
    return matrices


def refine_original_elbow(rig,name,upper,lower,hand,output):
    """Temporary two-bone elbow transition, exactly inverse-bound at C0.

    Preserve actual displayed reference positions. The original source file,
    other normalized skin influences, UVs and bone lengths remain unchanged.
    """
    obj=bpy.data.objects[name];mods=[m for m in obj.modifiers if m.show_viewport]
    require(len(mods)==1 and mods[0].type=='ARMATURE' and mods[0].object==rig and not mods[0].use_deform_preserve_volume and mods[0].use_vertex_groups and not mods[0].use_bone_envelopes and not mods[0].vertex_group,'Unsupported original linear skin')
    before=evaluated_mesh(name,bpy.context.evaluated_depsgraph_get());rest=[v.co.copy() for v in obj.data.vertices];world=obj.matrix_world;inverse=world.inverted();joints=original_joints(rig)
    h,k,a=[joints[n] for n in (upper,lower,hand)];width=.25*min((k-h).length,(a-k).length)
    matrices={b.name:inverse@rig.matrix_world@b.matrix@b.bone.matrix_local.inverted()@rig.matrix_world.inverted()@world for b in rig.pose.bones if b.bone.use_deform}
    groups={g.index:g.name for g in obj.vertex_groups};changes=[]
    def blend(weights):
        total=sum(weights.values());require(total>0,'Unbound original elbow')
        return Matrix(tuple(tuple(sum(value/total*matrices[bone][row][col] for bone,value in weights.items()) for col in range(4)) for row in range(4)))
    original_weights={v.index:{groups[g.group]:g.weight for g in v.groups if g.weight>0 and groups[g.group] in matrices} for v in obj.data.vertices}
    fraction={i:weights.get(lower,0)/(weights.get(upper,0)+weights.get(lower,0)) for i,weights in original_weights.items() if weights.get(upper,0)+weights.get(lower,0)>.5}
    domain={i for i in fraction if (before[i][0]-k).length<2*width};adjacency={i:{} for i in fraction}
    for edge in obj.data.edges:
        a,b=edge.vertices
        if a in fraction and b in fraction:
            weight=1/max((before[a][0]-before[b][0]).length,1/64);adjacency[a][b]=weight;adjacency[b][a]=weight
    # Harmonic weights follow actual mesh connectivity. A spatial signed cut
    # crossed the original rigid elbow cap and compressed its short edges.
    import numpy as np
    unseen=set(domain);target=dict(fraction)
    while unseen:
        seed=min(unseen);component={seed};pending=[seed];unseen.remove(seed)
        while pending:
            v=pending.pop()
            for neighbor in adjacency[v]:
                if neighbor in unseen:unseen.remove(neighbor);component.add(neighbor);pending.append(neighbor)
        nodes=sorted(component);index={v:i for i,v in enumerate(nodes)};matrix=np.zeros((len(nodes),len(nodes)));rhs=np.zeros(len(nodes));anchors=set()
        for v,row in index.items():
            for neighbor,weight in adjacency[v].items():
                matrix[row,row]+=weight
                if neighbor in index:matrix[row,index[neighbor]]-=weight
                else:rhs[row]+=weight*fraction[neighbor];anchors.add(neighbor)
        if anchors:
            solved=np.linalg.solve(matrix,rhs)
            for v,value in zip(nodes,solved):require(-1e-7<=value<=1+1e-7,'Invalid harmonic skin weight');target[v]=max(0.,min(1.,float(value)))
    for vertex in obj.data.vertices:
        if vertex.index not in domain:continue
        weights=original_weights[vertex.index];pair=weights.get(upper,0)+weights.get(lower,0)
        original=vertex.co.copy();expected=inverse@before[vertex.index][0]
        require((blend(weights)@original-expected).length<1e-4,'Original linear skin matrix does not reproduce C0')
        value=target[vertex.index];new=dict(weights);new[lower]=pair*value;new[upper]=pair*(1-value)
        # Some original vertices have totals above1. Blender normalizes them
        # when skinning but clamps individual group.add values to1. Preserve
        # relative influences and avoid that clamp by writing normalized weights.
        total=sum(new.values());new={bone:value/total for bone,value in new.items()};matrix=blend(new)
        require(abs(matrix.determinant())>1e-6,'Degenerate inverse elbow bind')
        corrected=original
        for bone,value in new.items():obj.vertex_groups[bone].add([vertex.index],value,'REPLACE')
        vertex.co=original
        changes.append({'vertex':vertex.index,'old_weight_total':sum(weights.values()),'old_upper':weights.get(upper,0),'old_lower':weights.get(lower,0),'new_upper':new[upper],'new_lower':new[lower],'rest_correction':(corrected-original).length})
    require(changes,'No original elbow transition vertices found');require(obj.data.shape_keys is None,'Shape-key inverse binding requires a separate source recipe')
    mods[0].use_deform_preserve_volume=True
    # Sample the real Blender volume-preserving affine transform for each
    # vertex. Four basis probes include its true scale handling; no guessed
    # quaternion or envelope approximation is used. This is offline only.
    def set_points(points):
        for vertex,point in zip(obj.data.vertices,points,strict=True):vertex.co=point
        obj.data.update();bpy.context.view_layer.update()
    with temporary_fk_pose(rig) as apply:
        identity={b.name:Matrix.Identity(4) for b in rig.pose.bones};apply(identity);probes=[];step=16.
        for point in ((0,0,0),(step,0,0),(0,step,0),(0,0,step)):
            set_points([Vector(point)]*len(rest));probes.append([p.copy() for p,_ in evaluated_mesh(name,bpy.context.evaluated_depsgraph_get())])
        deforms=[]
        for i in range(len(rest)):
            matrix=Matrix.Identity(4)
            for column in range(3):
                axis=(probes[column+1][i]-probes[0][i])/step
                for row in range(3):matrix[row][column]=axis[row]
            matrix.translation=probes[0][i];require(abs(matrix.determinant())>1e-6,'Degenerate actual volume-preserving skin');deforms.append(matrix)
        set_points(rest);actual=evaluated_mesh(name,bpy.context.evaluated_depsgraph_get());prediction_error=max((matrix@point-value[0]).length for matrix,point,value in zip(deforms,rest,actual,strict=True))
        require(prediction_error<1e-4,'Actual Blender skin is not affine at the fixed reference pose '+str(prediction_error))
        corrected=[matrix.inverted()@point for matrix,(point,_) in zip(deforms,before,strict=True)];set_points(corrected)
    for change in changes:change['rest_correction']=(corrected[change['vertex']]-rest[change['vertex']]).length
    actual=evaluated_mesh(name,bpy.context.evaluated_depsgraph_get());error=max((p-q).length for (p,_),(q,_) in zip(before,actual,strict=True))
    if error>=1e-4:(output/'ELBOW-REBIND-FAILURE.json').write_text(json.dumps({'maximum_error':error,'affine_prediction_error':prediction_error,'changes':changes},indent=2)+'\n')
    require(error<1e-4,'Temporary volume-preserving rebind changed displayed original geometry '+str(error))
    return {'scope':'Temporary actual Blender volume-preserving original rig, right-elbow harmonic weights, exact inverse bind; original preferred source file/Standard frames untouched','skinning':'Blender preserve-volume, affine transform independently sampled at fixed C0','affine_prediction_error':prediction_error,'affine_probe_step':step,'weight_method':'harmonic mesh adjacency, inverse-edge-length weights, original rigid anchors','transition_half_width':width,'maximum_displayed_reference_error':error,'maximum_rest_bind_correction':max((a-b).length for a,b in zip(rest,corrected,strict=True)),'changes':changes}


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('rig',type=Path);parser.add_argument('assets',type=Path);parser.add_argument('output',type=Path)
    parser.add_argument('--lod',choices=('primary','1','2'),default='primary')
    args=parser.parse_args(sys.argv[sys.argv.index('--')+1:]);suffix='' if args.lod=='primary' else '_'+args.lod;lower_meshes=LOWER_MESHES[suffix];upper_meshes=UPPER_MESHES[suffix];require(not args.output.exists(),'Use a new output directory')
    require(sha256(args.rig.read_bytes()).hexdigest()==RIG_SHA,'Wrong original free Sergei source')
    args.output.mkdir(parents=True);bpy.ops.wm.open_mainfile(filepath=str(args.rig),use_scripts=False)
    require(bpy.data.objects['tag_weapon'].parent_bone=='Bone.002_L.003','Wrong original weapon-hand tag')
    with evaluated_source_meshes(('Armature','Armature.001','tag_torso','tag_head','tag_weapon',*lower_meshes,*upper_meshes)):
        assets=Assets('oa',args.assets);root='models/players/sergei/';models={name:load_model(assets.read(root+name+suffix+'.md3')) for name in ('lower','upper')}
        rows=animation_rows(assets.read(root+'animation.cfg'));lower_frame=int(rows[22][0]-rows[13][0]+rows[6][0]);files={};reports={}
        lower_rig=bpy.data.objects['Armature'];upper_rig=bpy.data.objects['Armature.001']
        lower_rig.data.pose_position='POSE';bpy.context.scene.frame_set(195);bpy.context.view_layer.update()
        joints=original_joints(lower_rig);transforms=[];contacts=[]
        matrix,baseline,binding,fit=register_source_pose(models['lower'],lower_frame,lower_meshes)
        signs={side:1 if (matrix@joints['Bone_'+side+'.003']).y>0 else -1 for side in ('L','R')}
        require(set(signs.values())=={-1,1},'Original foot support regions overlap')
        parents={b.name:b.parent.name if b.parent else None for b in lower_rig.pose.bones}
        leg_groups={side:descendants(parents,'Bone_'+side) for side in ('L','R')}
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
                root_shift=Vector((-.6*ease,-1.2*(lz-rz),-2.5*ease));offsets={'L':Vector((5*lx,ly,7*lz)),'R':Vector((5*rx,ry,7*rz))}
                original_offsets={side:value.copy() for side,value in offsets.items()}
                for iteration in range(12):
                    matrices={name:translation(root_shift) for name in joints}
                    for side,offset in offsets.items():
                        h,k,a=[joints['Bone_'+side+suffix] for suffix in ('.001','.002','.003')]
                        first,second,foot=solve_source_chain(h,k,a,root_shift,offset,carry_hinge=True)
                        for bone in descendants(parents,'Bone_'+side+'.001'):matrices[bone]=first
                        for bone in descendants(parents,'Bone_'+side+'.002'):matrices[bone]=second
                        for bone in descendants(parents,'Bone_'+side+'.003'):matrices[bone]=foot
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
        lower_rig.data.pose_position='REST';bpy.context.scene.frame_set(156);bpy.context.view_layer.update()
        elbow_rebind=refine_original_elbow(upper_rig,upper_meshes[0],'Bone.002_R.001','Bone.002_R.002','Bone.002_R.003',args.output)
        for stance,weapon_suffix in ((11,''),(12,'_gauntlet')):
            frame=int(rows[stance][0]);bpy.context.scene.frame_set(156);bpy.context.view_layer.update();joints=original_joints(upper_rig)
            for kind,count in (('offensive',24),('dance',160)):
                transforms=[]
                for n in range(count):
                    if kind=='offensive':x,y,z,lean,yaw=sample(OFF_KEYS,n)
                    else:
                        lx,ly,lz,rx,ry,rz=sample(DANCE_KEYS,n);ease=smooth(min(1,n/12,(159-n)/15));x=(3+(lz-rz))*ease;y=-8*ease;z=(2+2*(lz-rz))*ease;lean=4*ease;yaw=(lz-rz)*3
                    pivot=joints['Bone'];body=translation(pivot)@Euler((0,math.radians(lean),math.radians(yaw)),'XYZ').to_matrix().to_4x4()@translation(-pivot)
                    pose=arm_pose(upper_rig,joints,Vector((x,y,z)),body)
                    transforms.append(pose)
                name='upper_'+kind+weapon_suffix+'.md3';raw,report=bake_armature_clip(models['upper'],frame,upper_meshes,upper_rig,transforms,name=kind,frame_msec=90 if kind=='offensive' else 25);files[name]=raw;reports[name]=report
        audits={name:audit(models['lower'] if name.startswith('lower') else models['upper'],load_model(raw),0,(models['lower'] if name.startswith('lower') else models['upper']).header[4]) for name,raw in files.items()}
        for name,raw in files.items():(args.output/name).write_bytes(raw)
        result={'provider':'OpenArena','model':'sergei','elbow_rebind':elbow_rebind,'source_rig_url':'https://openarena.ws/svn/source/assets/models/dmo/dmo-final.blend','source_mesh_sha256':{part:sha256(assets.read(root+part+suffix+'.md3')).hexdigest() for part in ('lower','upper')},'sole_errors':{side:max(abs(c['native_quantized_sole_errors'][side]) for c in contacts) for side in ('L','R')},'foot_region_y_sign':signs,'foot_regions':foot_regions,'original_shoe_cross_midline':cross_midline,'source_rig_sha256':RIG_SHA,'source_unchanged':sha256(args.rig.read_bytes()).hexdigest()==RIG_SHA,'scope':'Actual source Armature with temporary right elbow transition and exact inverse bind; original leg weights, left weapon grip and original hidden graph activation, exact native endpoints; technical/artistic/runtime acceptance separate','source_frames':{'lower':lower_frame,'upper':int(rows[11][0]),'upper_gauntlet':int(rows[12][0])},'choreography':{'offensive':'RightFistChallenge','dance':'HeavyRunningMan'},'source_suffix':suffix,'source_scene_frames':{'lower':195,'upper':156,'upper_gauntlet':156},'source_meshes':{'lower':lower_meshes,'upper':upper_meshes},'original_weapon_hand':'Bone.002_L.003','free_arm':'right','keys':{'offensive':OFF_KEYS,'dance':DANCE_KEYS},'files':{name:sha256(raw).hexdigest() for name,raw in files.items()},'reports':reports,'audits':audits,'contacts':contacts,'generator_sha256':sha256(Path(__file__).read_bytes()).hexdigest(),'tools_sha256':{name:sha256(Path(__file__).with_name(name).read_bytes()).hexdigest() for name in ('source_armature_clip.py','oa_integrated_rig.py','author_oa_integrated_taunts.py','md3_blender_rig.py','rigged_md3.py','rigid_motion.py','author_oa_taunt_model.py','prepare_hq_models.py','prepare_taunt_model.py','audit_md3_motion.py')}}
        (args.output/'AUTHORING.json').write_text(json.dumps(result,indent=2)+'\n');assets.close();print(json.dumps({name:r['mechanical_deformation'] for name,r in audits.items()}));require(all(r['mechanical_deformation']=='PASS' for r in audits.values()),'Mechanical failures retained; no acceptance')



if __name__=='__main__':main()
