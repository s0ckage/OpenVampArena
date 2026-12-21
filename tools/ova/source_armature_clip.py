# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline original-Armature skinning for existing MD3 companion production.

No runtime animation implementation, inferred skin weights or model geometry.
Uses the existing UV binder, temporary FK solver and MD3 stream builder.
"""
import math,struct
import bpy
from mathutils import Matrix,Vector
from mathutils.kdtree import KDTree
from author_oa_integrated_taunts import bind_surface,evaluated_mesh,build_md3
from author_oa_taunt_model import VERTEX,TAG,FRAME,decode_normal,encode_normal
from prepare_taunt_model import surface_sections,validate_clip_frames
from prepare_hq_models import require,load_model
from oa_integrated_rig import temporary_fk_pose
from rigid_motion import matrixq


def register_source_pose(stock,frame,meshes,*,tolerance=.04,refine_uv=False):
    """Measure one rigid original-export frame from unique UV observations.

    NumPy is provided by the offline Blender application. No scale, reflection
    or deforming registration is accepted. Full UV/geometry validation follows.
    """
    import numpy as np
    require(0<=frame<stock.header[4] and len(meshes)==len(stock.surfaces),'Invalid source binding dimensions')
    graph=bpy.context.evaluated_depsgraph_get();original={n:evaluated_mesh(n,graph) for n in meshes}
    pairs=[]
    for surface,name in zip(stock.surfaces,meshes):
        obj=bpy.data.objects[name];layer=obj.data.uv_layers.active
        if not surface[0][5]:
            require(not original[name] and not obj.data.polygons,'Empty native surface has nonempty source geometry')
            continue
        require(layer is not None,'Source UV layer missing')
        uv=[(Vector((layer.data[l.index].uv.x,1-layer.data[l.index].uv.y,0)),l.vertex_index) for l in obj.data.loops]
        tree=KDTree(len(uv))
        for i,(value,_) in enumerate(uv):tree.insert(value,i)
        tree.balance();stride=surface[0][5]*VERTEX.size
        points=VERTEX.iter_unpack(surface_sections(surface)[3][frame*stride:(frame+1)*stride])
        for (u,v),point in zip(struct.iter_unpack('<2f',surface_sections(surface)[2]),points,strict=True):
            candidates={uv[i][1] for _,i,_ in tree.find_range(Vector((u,v,0)),.00001)}
            if len(candidates)==1:pairs.append((tuple(original[name][next(iter(candidates))][0]),tuple(x/64 for x in point[:3])))
    require(len(pairs)>=3,'Not enough independent original UV correspondences')
    x=np.array([a for a,b in pairs]);y=np.array([b for a,b in pairs]);cx=x.mean(axis=0);cy=y.mean(axis=0)
    u,singular,vt=np.linalg.svd((x-cx).T@(y-cy))
    require(singular[1]>1e-6,'Degenerate source registration observations')
    rotation=vt.T@u.T
    if np.linalg.det(rotation)<0:vt[-1,:]*=-1;rotation=vt.T@u.T
    matrix=Matrix(rotation.tolist()).to_4x4();matrix.translation=Vector((cy-rotation@cx).tolist())
    refinement=None
    def transformed(candidate):
        normal_matrix=candidate.to_3x3()
        return {n:[(candidate@p,normal_matrix@normal) for p,normal in values] for n,values in original.items()}
    def bind(candidate,limit):
        source=transformed(candidate)
        return source,[bind_surface(surface,frame,source[name],set(),limit,uv_source=bpy.data.objects[name])
                       if surface[0][5] else (b'',[],0.) for surface,name in zip(stock.surfaces,meshes)]
    if refine_uv:
        # Unique UV anchors can be a small biased subset of an old quantized
        # export. All UV identities then contribute to ONE proper rigid fit.
        # Infinite provisional distance only selects UV-compatible candidates;
        # it never admits a final source pose outside the original tolerance.
        _,initial=bind(matrix,float('inf'))
        observations=sorted(set((tuple(original[name][index][0]),tuple(point))
             for name,binding in zip(meshes,initial) for point,_,index,_ in binding[1]))
        require(len(observations)>=3,'Not enough full UV observations')
        x=np.array([a for a,b in observations]);y=np.array([b for a,b in observations]);cx=x.mean(0);cy=y.mean(0)
        u,singular,vt=np.linalg.svd((x-cx).T@(y-cy));require(singular[1]>1e-6,'Degenerate full UV registration')
        rotation=vt.T@u.T
        if np.linalg.det(rotation)<0:vt[-1,:]*=-1;rotation=vt.T@u.T
        candidate=Matrix(rotation.tolist()).to_4x4();candidate.translation=Vector((cy-rotation@cx).tolist())
        _,candidate_bindings=bind(candidate,float('inf'))
        before=max(row[2] for row in initial);after=max(row[2] for row in candidate_bindings)
        # Retain the original fit if least squares worsens its worst vertex.
        adopted=after<before
        if adopted:matrix=candidate
        refinement={'method':'all UV-compatible observations, one proper rigid SVD',
                    'observations':len(observations),'initial_maximum_error':before,
                    'candidate_maximum_error':after,'adopted':adopted}
    source,bindings=bind(matrix,tolerance)
    receipt={'unique_uv_samples':len(pairs),'source_to_native':[list(row) for row in matrix],'maximum_binding_error':max(row[2] for row in bindings)}
    if refinement is not None:receipt['full_uv_refinement']=refinement
    return matrix,source,bindings,receipt


def bake_armature_clip(stock,frame,meshes,rig,matrices,*,name,frame_msec,refine_uv=False,stable_fk=False,reference_preview=False):
    """Apply original skinning and exact native endpoints.

    reference_preview explicitly permits an up-to-4.5-second offline review clip.
    It does not change the runtime timer or companion-bank validation.
    """
    require(name in ('offensive','dance') and 3<=len(matrices)<=160,'Invalid authored clip')
    require(type(reference_preview) is bool,'Invalid reference-preview flag')
    timing_limit=4500 if reference_preview else 4000 if name=='dance' else 2294
    require(frame_msec in (25,50,90) and len(matrices)*frame_msec<=timing_limit,'Invalid authored timing')
    source_to_native,baseline,bindings,receipt=register_source_pose(stock,frame,meshes,refine_uv=refine_uv)
    tags=list(TAG.iter_unpack(stock.tags[frame*stock.header[5]*TAG.size:(frame+1)*stock.header[5]*TAG.size]))
    objects={label:bpy.data.objects[label.split(b'\0')[0].decode()] for label,*_ in tags}
    graph=bpy.context.evaluated_depsgraph_get();tag_reference={label:obj.evaluated_get(graph).matrix_world.copy() for label,obj in objects.items()}
    streams=[[] for _ in meshes];bounds=[];attachments=[]
    with temporary_fk_pose(rig,evaluated_parents=stable_fk) as apply:
        for phase,pose in enumerate(matrices):
            active=phase not in (0,len(matrices)-1)
            if active:
                for delta in pose.values():
                    require(len(delta)==4 and all(math.isfinite(v) for row in delta for v in row) and
                            max(abs(delta[3][i]-(1 if i==3 else 0)) for i in range(4))<1e-6,'Invalid affine source pose')
                    matrixq(tuple(tuple(delta[r][c] for c in range(3)) for r in range(3)))
                apply(pose)
            graph=bpy.context.evaluated_depsgraph_get();points=[]
            for i,(mesh,binding) in enumerate(zip(meshes,bindings)):
                raw,vertices,_=binding
                if not active:
                    streams[i].append(raw);points.extend(tuple(v/64 for v in row[:3]) for row in VERTEX.iter_unpack(raw));continue
                evaluated=evaluated_mesh(mesh,graph);output=bytearray()
                require(len(evaluated)==len(baseline[mesh]),'Original source topology changed during evaluation')
                for point,normal,index,_ in vertices:
                    before,before_normal=baseline[mesh][index];after,after_normal=evaluated[index]
                    after=source_to_native@after;after_normal=source_to_native.to_3x3()@after_normal
                    position=point+after-before;encoded=tuple(round(v*64) for v in position)
                    packed=normal
                    if (after_normal-before_normal).length_squared>1e-8:
                        turn=before_normal.rotation_difference(after_normal);packed=encode_normal(turn@Vector(decode_normal(normal)))
                    output.extend(VERTEX.pack(*encoded,packed));points.append(tuple(v/64 for v in encoded))
                streams[i].append(bytes(output))
            low=[min(v[a] for v in points) for a in range(3)];high=[max(v[a] for v in points) for a in range(3)]
            bounds.append(FRAME.pack(*low,*high,0,0,0,max(math.hypot(*p) for p in points),name.encode()))
            for label,*values in tags:
                if active:
                    changed=objects[label].evaluated_get(graph).matrix_world
                    delta=source_to_native@changed@tag_reference[label].inverted()@source_to_native.inverted()
                    position=delta@Vector(values[:3]);axes=[delta.to_3x3()@Vector(values[i:i+3]) for i in (3,6,9)]
                    attachments.append(TAG.pack(label,*position,*(v for axis in axes for v in axis)))
                else:attachments.append(TAG.pack(label,*values))
        receipt['original_rig_fk']=dict(apply.statistics)
    raw=build_md3(stock,bounds,b''.join(attachments),streams,frame_interval=frame_msec,duration_limit=timing_limit)
    validate_clip_frames(load_model(raw),'original source rig '+name)
    receipt.update(frames=len(matrices),frame_msec=frame_msec,original_vertex_normal_tag_endpoints=True)
    if reference_preview:receipt['reference_only']='Up-to-4.5-second offline review; existing gameplay Offensive timer unchanged'
    return raw,receipt
