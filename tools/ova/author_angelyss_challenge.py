# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake Angelyss' free-hand challenge against each original locomotion pose.

Offline Blender only. Native legs and the original weapon grip are preserved;
a single rigid thorax/head/weapon transform keeps the original upper tags
valid for every gait. Only the free arm has an additional fixed-length chain.
The hand follows the forearm; no independent axial wrist swivel is authored.
"""
from argparse import ArgumentParser
from hashlib import sha256
import json, math, sys
from pathlib import Path
import bpy
from mathutils import Matrix, Vector, Euler
sys.path.insert(0, str(Path(__file__).resolve().parent))
from prepare_hq_models import HEADER, load_model, require
from author_oa_taunt_model import author_clip, smooth
from author_oa_integrated_taunts import MODEL_INPUTS, locomotion_frames, evaluated_mesh, bind_pose, bake as bake_original_rig, bake_lod
from oa_integrated_rig import bind_original_pose, descendants, solve_source_chain
from rigged_md3 import skin_pose, surface_constraints, translation, bind_lod_skin_weights, remap_frame_skin_weights
from md3_blender_rig import Assets
from audit_md3_motion import audit
from prepare_taunt_model import surface_sections

RIG_SHA = '0e5c4dc43d25a25a9e00c4cf730b06a132983e7dafa04a8a40bbd15ab27e8617'
STOCK_SHA = 'a4c3827c7e7e0d7572240d67026e6045db9263bc6c2ca31a704ae96d8516419c'
MESHES = ('l_clothes', 'l_hair', 'l_body')
# Independently authored preparation, extended challenge, beckon and recovery.
# The final tuple gives local free-hand XYZ offset and thorax lean/yaw degrees.
KEYS = ((0,0,0,0,0,0), (3,3,3,7,-2,-2), (7,12,3,14,-4,-5),
        (10,12,3,14,-4,-5), (13,6,3,15,-4,-4), (16,11,3,14,-3,-4),
        (19,2,1,6,-1,-1), (23,0,0,0,0,0))


NEKO_KEYS = ((0,0,0,0,0,0),(3,3,2,14,2,3),(7,12,-2,12,3,-4),
             (10,10,7,11,3,4),(13,4,2,14,2,3),(16,10,4,10,3,-3),
             (19,1,2,5,1,1),(23,0,0,0,0,0))


def sample(frame, keys=KEYS):
    for a,b in zip(keys,keys[1:]):
        if a[0] <= frame <= b[0]:
            t=smooth((frame-a[0])/(b[0]-a[0]))
            return [x+(y-x)*t for x,y in zip(a[1:],b[1:])]
    raise ValueError('Challenge phase outside authored range')


def transformations(binding, reference, keys=KEYS, *, gait_relative=False):
    joints=binding.joints; upper=(descendants(binding.parents,'abdomen') | descendants(binding.parents,'ikhandl') | descendants(binding.parents,'ikhandr'))
    frames={};maximum=0.;landmarks=[]
    for frame in range(24):
        x,y,z,lean,yaw=sample(frame,keys);pivot=joints['abdomen']
        # Author in the measured original thorax frame, then transport into
        # the current gait. Swimming/landing poses are not upright idle.
        source_frame=binding.bone_frames['thorax'].to_quaternion().to_matrix()
        reference_frame=reference.bone_frames['thorax'].to_quaternion().to_matrix()
        transport=source_frame@reference_frame.transposed()
        local=Euler((0,math.radians(lean),math.radians(yaw)),'XYZ').to_matrix()
        body=translation(pivot)@(transport@local@transport.transposed()).to_4x4()@translation(-pivot)
        matrices={key:body if key in upper else Matrix.Identity(4) for key in joints}
        h,k,a=[body@joints['Bone.002_L'+suffix] for suffix in ('.001','.002','.003')]
        # Override the free-arm pose continuously in the original shoulder
        # space. Adding idle-space offsets directly to an already extended
        # gait arm can demand an impossible reach. Both endpoint vectors are
        # actual source-rig vectors, not estimated body proportions.
        reference_vector=reference.joints['Bone.002_L.003']-reference.joints['Bone.002_L.001']
        activation=smooth(min(1.,frame/7.,(23-frame)/4.))
        if gait_relative:
            # Neko's landing arm is already far from the idle shoulder pose.
            # Carry the authored paw displacement in that actual gait instead
            # of forcing its shoulder skin back toward an unrelated idle arm.
            # Reach is bounded by the measured original segments; one MD3
            # coordinate quantum keeps the solved chain away from singularity.
            offset=body.to_3x3()@transport@Vector((x,y,z))
            target=a+offset
            direction=target-h;distance=direction.length
            upper_length=(k-h).length;lower_length=(a-k).length
            near=abs(upper_length-lower_length)+1/64;far=upper_length+lower_length-1/64
            require(near<far and distance>0,'Degenerate source arm reach')
            target=h+direction*(max(near,min(far,distance))/distance)
        else:
            desired=body.to_3x3()@transport@(reference_vector+Vector((x,y,z)))
            target=h+(a-h).lerp(desired,activation)
        thigh,forearm,_=solve_source_chain(h,k,a,Vector((0,0,0)),target-a,carry_hinge=True)
        for key in descendants(binding.parents,'Bone.002_L.001'):matrices[key]=thigh@body
        for key in descendants(binding.parents,'Bone.002_L.002'):matrices[key]=forearm@body
        for key in descendants(binding.parents,'ikhandl'):matrices[key]=forearm@body
        matrices[b'tag_torso']=body;frames[frame]=matrices
        actual=thigh@h,forearm@k,forearm@a
        maximum=max(maximum,abs((actual[1]-actual[0]).length-(k-h).length),abs((actual[2]-actual[1]).length-(a-k).length))
        landmarks.append({'frame':frame,'shoulder':list(actual[0]),'elbow':list(actual[1]),'wrist':list(actual[2])})
    require(maximum<1e-4,'Source arm segment length changed')
    return frames,maximum,landmarks


def bake(stock,frame,weights,binding,transforms,mesh_names=MESHES,frame_msec=90):
    from oa_integrated_rig import evaluated_source_meshes
    with evaluated_source_meshes(mesh_names):
        rig=bpy.data.objects['MainArmature'];graph=bpy.context.evaluated_depsgraph_get()
        baseline={name:evaluated_mesh(name,graph) for name in mesh_names};foot_masks={}
        for name in mesh_names:
            obj=bpy.data.objects[name]
            groups={group.index for group in obj.vertex_groups if group.name.startswith(('Bone_L.','Bone_R.'))}
            foot_masks[name]={vertex.index for vertex in obj.data.vertices
                              if sum(group.weight for group in vertex.groups if group.group in groups)>=.999}
        source_binding=bind_pose(stock,frame,mesh_names,baseline,foot_masks,uv_objects=True)
        data,receipt=bake_original_rig(stock,frame,mesh_names,'offensive',[(n,(float(n) if n+1<len(transforms) else 0.,)) for n in range(len(transforms))],
                                     baseline,source_binding,False,(),matrix_frames=transforms,frame_interval=frame_msec)
        return data,receipt


def bake_clearance(stock, frame, weights, transforms):
    # The source armature has non-uniform animated scale on some parents.
    # Transport the measured source weights in MD3 space so the new rigid
    # rotations do not introduce a shear into those parent matrices.
    pose=skin_pose(stock,frame,weights,lambda key:transforms[int(key[0])],
                   {},preserve_volume=True,refine_joints=False)
    keys=[(i,(float(i) if i<len(transforms)-1 else 0.,)) for i in range(len(transforms))]
    raw=author_clip(stock,'offensive',frame,keys,pose)
    from repair_taunt_edges import constrain_edges
    clip=constrain_edges(stock,raw,frame,frame+1,preserve_static=True,batch_solver=True)
    return HEADER.pack(*clip.header)+clip.frames+clip.tags+b''.join(s[1] for s in clip.surfaces)


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('--model',choices=tuple(MODEL_INPUTS),default='angelyss')
    parser.add_argument('--rig',type=Path,required=True);parser.add_argument('--assets',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True);parser.add_argument('--gait-atlas',action='store_true')
    parser.add_argument('--frames',help='Explicit original frames, for targeted qualification')
    parser.add_argument('--smarine-reference',type=Path,help='Retarget the approved V11 offensive clip from this PK3')
    parser.add_argument('--arm-clearance',action='store_true',help='Use the model-specific free-arm keys with the V11 torso motion')
    parser.add_argument('--lods',action='store_true',help='Export actual original reduced rigs; HQ is generated at the existing Python packaging stage')
    args=parser.parse_args(sys.argv[sys.argv.index('--')+1:])
    generator_sha=sha256(Path(__file__).read_bytes()).hexdigest()
    dependency_sha={name:sha256(Path(__file__).with_name(name).read_bytes()).hexdigest()
                    for name in ('oa_integrated_rig.py','rigged_md3.py','author_oa_taunt_model.py','author_oa_integrated_taunts.py','smarine_reference_rig.py','repair_taunt_edges.py')}

    require(not(args.gait_atlas and args.frames),'Choose full gait atlas or explicit frames')
    rig_sha=MODEL_INPUTS[args.model][1];meshes_primary=MODEL_INPUTS[args.model][2]
    keys=KEYS if args.model=='angelyss' else NEKO_KEYS
    require(sha256(args.rig.read_bytes()).hexdigest()==rig_sha,'Wrong original free source rig')
    require(sha256((args.assets/'baseoa/pak6-patch088.pk3').read_bytes()).hexdigest()==STOCK_SHA,'Wrong original OA archive')
    args.output.mkdir(parents=True,exist_ok=False)
    assets=Assets('oa',args.assets);root='models/players/'+args.model+'/'
    data=assets.read(root+'lower.md3');stock=load_model(data)
    sequences=locomotion_frames(assets.read(root+'animation.cfg').decode('ascii'))
    indices=sorted({i for cycle in sequences.values() for i in cycle}) if args.gait_atlas else ([int(i) for i in args.frames.split(',')] if args.frames else [181])
    require(indices and len(set(indices))==len(indices) and all(0<=i<stock.header[4] for i in indices),'Invalid source pose range')
    bpy.ops.wm.open_mainfile(filepath=str(args.rig),use_scripts=False)
    rig=bpy.data.objects['MainArmature'];require(rig.data.pose_position=='POSE','Source pose disabled')
    rig.animation_data.action=bpy.data.actions['StandardAnim']
    lods={suffix:load_model(assets.read(root+'lower'+suffix+'.md3')) for suffix in ('_1','_2') if args.lods and assets.has(root+'lower'+suffix+'.md3')}
    bpy.context.scene.frame_set(182);bpy.context.view_layer.update()
    reference=bind_original_pose(rig,stock,181,meshes_primary)
    reference_lods={suffix:bind_lod_skin_weights(stock,lod,181,reference.weights)
                    for suffix,lod in lods.items()} if args.arm_clearance else {}
    source=None
    interval=90
    from smarine_reference_rig import reference_frames, retarget
    if args.smarine_reference:
        source=reference_frames(args.smarine_reference)
        interval=50
    elif args.arm_clearance:
        from author_oa_taunt_model import samples
        from author_smarine_taunts import arm_transforms, choreography
        source=[arm_transforms(params) for params in samples(choreography['offensive'])]
        interval=50
    results={};failures=[]
    for completed,frame in enumerate(indices,1):
        bpy.context.scene.frame_set(frame+1);bpy.context.view_layer.update()
        # These exact legacy source/exporter idle deviations were already
        # measured by the original gait exporter; do not hide new mismatches.
        tolerance=.55 if frame in (185,186,187,189,190,191,192) else .04
        binding=bind_original_pose(rig,stock,frame,meshes_primary,tolerance=tolerance)
        binding.weights=remap_frame_skin_weights(stock,181,frame,reference.weights)
        transforms,error,joints=(retarget(binding,reference,source,arm_clearance=args.model if args.arm_clearance else None) if source else transformations(binding,reference,keys,gait_relative=args.model=='neko'))
        if args.arm_clearance:
            raw=bake_clearance(stock,frame,binding.weights,transforms)
            fk_receipt={'mode':'source-rig skin weights, rigid joint matrices'}
        else:
            raw,fk_receipt=bake(stock,frame,binding.weights,binding,transforms,mesh_names=meshes_primary,frame_msec=interval)
        variants={'':raw};lodReceipts={}
        for suffix,lod in lods.items():
            ending='.001' if suffix=='_1' else '.002'
            meshes=tuple(name+ending for name in ('l_hair','l_clothes','l_body'))
            if args.arm_clearance:
                initial,receipt=reference_lods[suffix]
                weights=remap_frame_skin_weights(lod,181,frame,initial)
                variants[suffix]=bake_clearance(lod,frame,weights,transforms)
            else:
                variants[suffix],receipt=bake(lod,frame,binding.weights,binding,transforms,mesh_names=meshes,frame_msec=interval)
                receipt['original_source_meshes']=meshes
            lodReceipts[suffix]=receipt
        reports={}
        for suffix,raw in variants.items():
            original=lods[suffix] if suffix else stock
            check=audit(original,load_model(raw),0,original.header[4])
            if source and check['mechanical_deformation']!='PASS':
                from repair_taunt_edges import constrain_edges
                corrected=constrain_edges(original,load_model(raw),frame,frame+1,preserve_static=True)
                raw=HEADER.pack(*corrected.header)+corrected.frames+corrected.tags+b''.join(s[1] for s in corrected.surfaces)
                check=audit(original,corrected,0,original.header[4])
            filename=f'frame-{frame:03d}-offensive{suffix}.md3'
            (args.output/filename).write_bytes(raw)
            reports[suffix]={'sha256':sha256(raw).hexdigest(),'audit':check}
            if check['mechanical_deformation']!='PASS':failures.append(filename)
        results[str(frame)]={'frames':len(transforms),'frame_msec':interval,'binding':binding.fits,'max_limb_length_error':error,'landmarks':joints,'variants':reports,'lod_transfer':lodReceipts,'original_rig_fk':fk_receipt}
        print('CHALLENGE_EXPORTED',completed,'of',len(indices),'source_frame',frame,flush=True)
    require(sha256(args.rig.read_bytes()).hexdigest()==rig_sha,'Original rig changed')
    report={'scope':args.model+' original-rig challenge, original locomotion retained; originalLOD stage, not artistic acceptance','model':args.model,'rig_sha256':rig_sha,'stock_sha256':sha256(data).hexdigest(),'generator_sha256':generator_sha,'dependency_sha256':dependency_sha,'leg_motion':'stock','keys':None if source else keys,'source_reference_sha256':sha256(args.smarine_reference.read_bytes()).hexdigest() if args.smarine_reference else None,'stock_animation_frames':sequences,'poses':results,'mechanical_status':'FAIL' if failures else 'PASS','failed_pose_files':failures,'skinning':'Original rig weights with connected arm transforms' if args.arm_clearance else 'Actual original Armature modifier evaluated on rest geometry; static gait vertices pinned during optional native edge correction','hq_status':'PENDING - packager must use existing sparse HQ generator and verify original HQ identity; this stage qualifies original LODs only'}
    (args.output/'RESULT.json').write_text(json.dumps(report,indent=2)+'\n')
    assets.close()
    require(not failures,'Deformation audit failed: '+', '.join(failures))


if __name__=='__main__':main()
