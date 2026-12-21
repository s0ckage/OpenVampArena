# SPDX-License-Identifier: GPL-2.0-or-later
"""Shared offline original-pose skin binding and fixed-length limb math.

Original mesh weights and bone coordinates are read, never inferred from
silhouette proportions. No engine, gameplay or cache-format changes.
"""
import math
from types import SimpleNamespace
import bpy
from mathutils import Matrix, Vector
from prepare_hq_models import require
from rigged_md3 import bind_posed_uv_weights, translation
from author_oa_integrated_taunts import evaluated_mesh, bind_surface


def descendants(parents, name):
    result = {name}
    for _ in range(len(parents)):
        expanded = result | {key for key, parent in parents.items() if parent in result}
        if expanded == result:
            return result
        result = expanded
    raise ValueError('Cyclic original rig hierarchy')


def bind_original_pose(rig, stock, frame, mesh_names, *, tolerance=.04):
    require(len(stock.surfaces) == len(mesh_names), 'Source mesh/surface mismatch')
    graph = bpy.context.evaluated_depsgraph_get()
    by_point, ignored, fits, joints = {}, {}, [], None
    for surface, name in zip(stock.surfaces, mesh_names):
        _, _, fit = bind_surface(surface, frame, evaluated_mesh(name, graph), set(), tolerance)
        fits.append({'surface': name, 'max_source_position_error': fit})
        binding = bind_posed_uv_weights(bpy.data.objects[name], SimpleNamespace(surfaces=[surface]), frame)
        if joints is None:
            joints = {key: Vector(value['head']) for key, value in binding['joints'].items()}
        for point, row in binding['weights']:
            effective = {key: weight for key, weight in row.items()
                         if key in joints and rig.data.bones[key].use_deform}
            for key, weight in row.items():
                if key not in effective:
                    ignored[key] = max(ignored.get(key, 0), weight)
            mass = sum(effective.values())
            require(mass > 0, 'Original vertex has no effective deform bone')
            by_point.setdefault(point, []).append({key: weight/mass for key, weight in effective.items()})
    weights = {point: {key: sum(row.get(key, 0) for row in rows)/len(rows)
                      for key in sorted({key for row in rows for key in row})}
               for point, rows in by_point.items()}
    return SimpleNamespace(joints=joints, weights=weights, fits=fits, ignored=ignored,
                           parents={bone.name: bone.parent.name if bone.parent else None for bone in rig.pose.bones},
                           bone_frames={bone.name:(rig.matrix_world@bone.matrix).copy() for bone in rig.pose.bones})


def solve_source_chain(hip,knee,ankle,hip_offset,foot_offset,*,carry_hinge=False):
 require(type(carry_hinge) is bool,'Invalid limb-axis mode')
 thigh,shin=knee-hip,ankle-knee;upper,lower=thigh.length,shin.length
 new_hip=hip+hip_offset;new_ankle=ankle+foot_offset;axis=new_ankle-new_hip;length=axis.length
 require(abs(upper-lower)+.0001<length<upper+lower,'Target outside fixed source-chain reach')
 direction=axis/length;rest_direction=(ankle-hip).normalized()
 rest_bend=thigh-rest_direction*thigh.dot(rest_direction)
 require(rest_bend.length>.0001,'Original chain has no defined knee/elbow plane')
 # Transport the actual source bend plane with the limb axis. Projecting the
 # old thigh against each new target can flip at its near-zero projection.
 bend=rest_direction.rotation_difference(direction)@rest_bend.normalized()
 if carry_hinge:
  # Re-orthogonalize after the near-straight source projection. Float32
  # cancellation must not turn the two-bone solution into a scaled limb.
  bend=(bend-direction*bend.dot(direction)).normalized()
 segment=(upper*upper+length*length-lower*lower)/(2*length)
 new_knee=new_hip+direction*segment+bend*math.sqrt(max(0,upper*upper-segment*segment))
 if carry_hinge:
  original_axis=thigh.cross(shin).normalized()
  target_axis=(new_knee-new_hip).cross(new_ankle-new_knee).normalized()
  def rotation(old,new):
   # Align both the segment and its anatomical hinge normal. Independent
   # shortest-arc rotations of two segments can silently twist that hinge.
   a=old.normalized();b=new.normalized()
   c=a.cross(original_axis).normalized();normal=c.cross(a).normalized()
   d=b.cross(target_axis).normalized();target_normal=d.cross(b).normalized()
   source=Matrix((a,normal,c)).transposed()
   target=Matrix((b,target_normal,d)).transposed()
   return (target@source.transposed()).to_4x4()
  return (translation(new_hip)@rotation(thigh,new_knee-new_hip)@translation(-hip),
          translation(new_knee)@rotation(shin,new_ankle-new_knee)@translation(-knee),translation(foot_offset))
 return (translation(new_hip)@thigh.rotation_difference(new_knee-new_hip).to_matrix().to_4x4()@translation(-hip),
         translation(new_knee)@shin.rotation_difference(new_ankle-new_knee).to_matrix().to_4x4()@translation(-knee),translation(foot_offset))


from contextlib import contextmanager


@contextmanager
def temporary_fk_pose(rig, *, evaluated_parents=False):
    """Apply world-space deltas through the original temporary source rig.

    A posed MD3 vertex is already a skin blend. Blending per-bone deltas over
    that point again can collapse a shoulder. Let the original Armature
    modifier skin its actual rest mesh instead. No source keys/files edited.
    """
    graph=bpy.context.evaluated_depsgraph_get()
    bpy.context.view_layer.update()
    world={bone.name:(rig.matrix_world@bone.matrix).copy() for bone in rig.pose.bones}
    basis={bone.name:bone.matrix_basis.copy() for bone in rig.pose.bones}
    constraints=[(constraint,constraint.mute) for bone in rig.pose.bones for constraint in bone.constraints]
    def depth(bone):
        result=0
        while bone.parent is not None:result+=1;bone=bone.parent
        return result
    ordered=sorted(rig.pose.bones,key=depth);inverse=rig.matrix_world.inverted()
    stats={'poses':0,'max_requested_bone_matrix_error':0.}
    try:
        for constraint,_ in constraints:constraint.mute=True
        def apply(matrices):
            require(all(bone.name in matrices for bone in ordered),'Missing original rig bone transform')
            target={bone.name:matrices[bone.name]@world[bone.name] for bone in ordered}
            pose={name:inverse@matrix for name,matrix in target.items()}
            for bone in ordered:
                parent=bone.parent
                options=({'parent_matrix':parent.matrix.copy() if evaluated_parents else pose[parent.name],
                          'parent_matrix_local':parent.bone.matrix_local} if parent else {})
                bone.matrix_basis=bone.bone.convert_local_to_pose(pose[bone.name],bone.bone.matrix_local,
                                                                invert=True,**options)
                if evaluated_parents:bpy.context.view_layer.update()
            bpy.context.view_layer.update()
            error=max(abs((rig.matrix_world@bone.matrix)[r][c]-target[bone.name][r][c])
                      for bone in ordered for r in range(4) for c in range(4))
            require(error<.0001,'Temporary original rig matrix error '+str(error))
            stats['poses']+=1;stats['max_requested_bone_matrix_error']=max(stats['max_requested_bone_matrix_error'],error)
        apply.statistics=stats
        yield apply
    finally:
        for bone in rig.pose.bones:bone.matrix_basis=basis[bone.name]
        for constraint,muted in constraints:constraint.mute=muted
        bpy.context.view_layer.update()


@contextmanager
def evaluated_source_meshes(names):
    """Temporarily evaluate original LODs kept in hidden authoring collections.

    Being present in view_layer.objects does not mean an object is evaluated.
    Keep its original collection membership, transforms, weights and modifiers.
    Add only a temporary visible root link; restore it even on export failure.
    """
    root=bpy.context.scene.collection;linked=[]
    try:
        for name in names:
            obj=bpy.data.objects[name]
            require(not obj.hide_viewport and not obj.hide_get(),'Original source object explicitly hidden')
            if not obj.visible_get() and name not in root.objects:
                root.objects.link(obj);linked.append(obj)
        bpy.context.view_layer.update()
        require(all(bpy.data.objects[name].visible_get() for name in names),'Source mesh is not evaluated in current graph')
        yield
    finally:
        for obj in reversed(linked):root.objects.unlink(obj)
        bpy.context.view_layer.update()
