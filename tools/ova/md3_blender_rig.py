# SPDX-License-Identifier: GPL-2.0-or-later
"""Temporary Blender rigs for the existing MD3 companion export pipeline.

Source MD3 topology, UVs and animation streams are never edited in place.
The Blender working mesh welds positional seams for a single consistent rig;
source indices are retained so the exporter can restore the original topology.
"""
from dataclasses import dataclass
from pathlib import Path
import hashlib
import math
import re
import struct
from zipfile import ZipFile

import bpy
from mathutils import Matrix, Vector
from prepare_hq_models import load_model, require
from prepare_taunt_model import surface_sections
from author_oa_taunt_model import VERTEX, TAG, decode_normal


class Assets:
    def __init__(self,group,root):
        self.group=group;self.root=Path(root);self.archives=[];self.entries={}
        paths=[self.root/"baseq3/pak00.pk3"] if group=="ql" else [p for folder in ("baseoa","openvamparena") for p in sorted((self.root/folder).glob("*.pk3"))]
        for path in paths:
            archive=ZipFile(path);self.archives.append(archive)
            for name in archive.namelist():
                if name.startswith(("models/players/","textures/","models/mapobjects/")):
                    self.entries[name.lower()]=(archive,name)
    def read(self,name):
        archive,entry=self.entries[name.lower()];info=archive.getinfo(entry)
        require(0<info.file_size<=64*1024*1024,"Source asset exceeds authoring budget")
        return archive.read(entry)
    def has(self,name):return name.lower() in self.entries
    def close(self):
        for archive in self.archives:archive.close()


def tag_matrix(model,frame,name):
    for value in TAG.iter_unpack(model.tags[frame*model.header[5]*TAG.size:(frame+1)*model.header[5]*TAG.size]):
        if value[0].split(b"\0",1)[0].decode("ascii")==name:
            p=value[1:4]
            # MD3 tags can contain exporter scale. R_LerpTag normalizes each
            # stored basis vector; temporary rigs/previews must do the same.
            axes=[Vector(value[4+i*3:7+i*3]) for i in range(3)]
            require(all(axis.length_squared>0 and all(math.isfinite(v) for v in axis)
                        for axis in axes), "Invalid source tag basis")
            for axis in axes:axis.normalize()
            return Matrix(tuple(tuple(axes[col][row] for col in range(3))+(p[row],)
                                for row in range(3))+((0,0,0,1),))
    raise ValueError("Missing source tag "+name)


def animation_rows(data):
    text=re.sub(r"/\*.*?\*/|//[^\r\n]*","",data.decode("ascii",errors="strict"),flags=re.S)
    rows=[]
    for line in text.splitlines():
        fields=line.split()
        if len(fields)==4 and re.fullmatch(r"[0-9]+",fields[0]):rows.append(tuple(float(v) for v in fields))
    require(len(rows)>=25,"Incomplete source animation.cfg")
    return rows


@dataclass
class Part:
    name:str
    model:object
    source:bytes
    frame:int
    world:Matrix
    # surface source vertex -> working mesh vertex
    indices:list


def build_mesh(assets,name,suffix="",texture_directory=None,stance=11,frames=None):
    root="models/players/"+name+"/";rows=animation_rows(assets.read(root+"animation.cfg"))
    lower=load_model(assets.read(root+"lower"+suffix+".md3"));upper=load_model(assets.read(root+"upper"+suffix+".md3"));head=load_model(assets.read(root+"head"+suffix+".md3"))
    lower_frame=int(rows[22][0]-rows[13][0]+rows[6][0]);upper_frame=int(rows[stance][0])
    if frames is not None:lower_frame,upper_frame=frames
    require(0<=lower_frame<lower.header[4] and 0<=upper_frame<upper.header[4],"Idle frame outside source MD3")
    torso=tag_matrix(lower,lower_frame,"tag_torso");head_world=torso@tag_matrix(upper,upper_frame,"tag_head")
    parts=[];points=[];faces=[];lookup={};uvs=[];face_normals=[];material_names=[];face_materials=[]
    for part,model,frame,world in (("lower",lower,lower_frame,Matrix.Identity(4)),("upper",upper,upper_frame,torso),("head",head,0,head_world)):
        source=assets.read(root+part+suffix+".md3");record=Part(part,model,source,frame,world,[]);parts.append(record)
        skin=None
        for variant in ("default","red","blue"):
            if assets.has(root+part+"_"+variant+".skin"):
                skin=assets.read(root+part+"_"+variant+".skin").decode("ascii",errors="replace");break
        require(skin is not None,"No original texture skin for "+name+"/"+part)
        skin_map={a.strip().lower():b.strip() for line in skin.splitlines() if "," in line for a,b in [line.split(",",1)]}
        for surface in model.surfaces:
            surface_name,shaders,texcoords,stream,triangles=surface_sections(surface);count=surface[0][5];stride=count*VERTEX.size;mapping=[];normals=[]
            for x,y,z,normal in VERTEX.iter_unpack(stream[frame*stride:(frame+1)*stride]):
                pos=tuple(world@Vector((x/64,y/64,z/64)));key=tuple(round(v,6) for v in pos)
                if key not in lookup:lookup[key]=len(points);points.append(pos)
                mapping.append(lookup[key]);normals.append(tuple(world.to_3x3()@Vector(decode_normal(normal))))
            record.indices.append(mapping);uv=list(struct.iter_unpack("<2f",texcoords))
            # Match all three engine MD3 loaders before looking up the skin.
            surface_key=surface_name.decode("ascii").lower()
            if len(surface_key)>2 and surface_key[-2]=='_':surface_key=surface_key[:-2]
            shader=skin_map.get(surface_key,shaders[:64].split(b"\0",1)[0].decode("ascii"))
            if shader not in material_names:material_names.append(shader)
            index=material_names.index(shader)
            for triangle in triangles:
                faces.append(tuple(mapping[i] for i in reversed(triangle)));uvs.append(tuple((uv[i][0],1-uv[i][1]) for i in reversed(triangle)));face_materials.append(index);face_normals.append(tuple(normals[i] for i in reversed(triangle)))
    mesh=bpy.data.meshes.new(name+"_source_topology");mesh.from_pydata(points,[],faces);mesh.update();layer=mesh.uv_layers.new(name="OriginalUV")
    for polygon,uv in zip(mesh.polygons,uvs):
        polygon.material_index=face_materials[polygon.index];polygon.use_smooth=True
        for index,coord in zip(polygon.loop_indices,uv):layer.data[index].uv=coord
    mesh.use_auto_smooth=True
    mesh.normals_split_custom_set([normal for face in face_normals for normal in face])
    for shader in material_names:
        material=bpy.data.materials.new(shader);material.use_nodes=True;principled=material.node_tree.nodes.get("Principled BSDF");principled.inputs["Roughness"].default_value=.8
        texture=None
        for path in ((shader,*(str(Path(shader).with_suffix(ext)).replace("\\","/") for ext in (".tga",".jpg",".png"))) if shader else ()):
            if assets.has(path):texture=path;break
        if texture and texture_directory:
            target=Path(texture_directory)/Path(texture).name;target.parent.mkdir(parents=True,exist_ok=True);target.write_bytes(assets.read(texture));node=material.node_tree.nodes.new("ShaderNodeTexImage");node.image=bpy.data.images.load(str(target),check_existing=True);material.node_tree.links.new(node.outputs["Color"],principled.inputs["Base Color"])
        else:principled.inputs["Base Color"].default_value=(.4,.5,.6,1)
        mesh.materials.append(material)
    obj=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(obj)
    obj["ova_md3_clockwise"]=True
    return obj,parts,{"lower_frame":lower_frame,"upper_frame":upper_frame,"torso":torso,"head":head_world,"sources":{p.name:hashlib.sha256(p.source).hexdigest() for p in parts}}


def temporary_rig(obj,parts,landmarks=None,binding=None):
    points=[v.co.copy() for v in obj.data.vertices];low=Vector(tuple(min(p[i] for p in points) for i in range(3)));high=Vector(tuple(max(p[i] for p in points) for i in range(3)));height=high.z-low.z
    require(20<height<160,"Unsupported character scale for anatomical binding")
    torso=parts[1].world.translation.copy();waist=torso.z
    if not low.z+.32*height<waist<low.z+.7*height:waist=low.z+.48*height
    width=min((high.y-low.y)*.48,height*.35);shoulder_z=low.z+height*.76;hip_z=low.z+height*.46
    joints={"pelvis":Vector((0,0,hip_z)),"spine":Vector((0,0,hip_z+height*.19)),"chest":Vector((0,0,shoulder_z)),"neck":Vector((0,0,low.z+height*.86)),"head":Vector((0,0,high.z))}
    for side,sign in (("l",1),("r",-1)):
        shoulder=Vector((0,sign*width*.55,shoulder_z));arm=[p for p in points if sign*p.y>width*.43 and waist<p.z<shoulder_z+2]
        require(arm,"No arm region for "+obj.name)
        far=sorted(arm,key=lambda p:(p-shoulder).length_squared,reverse=True)[:max(3,len(arm)//8)];hand=sum(far,Vector())/len(far)
        feet=[p for p in points if sign*p.y>0 and p.z<low.z+height*.1];foot=sum(feet,Vector())/len(feet) if feet else Vector((1,sign*width*.28,low.z+2));foot.z=low.z+height*.045
        joints[side+"hip"]=Vector((0,sign*width*.28,hip_z));joints[side+"knee"]=Vector((.8,foot.y,(hip_z+foot.z)*.5));joints[side+"ankle"]=foot;joints[side+"toe"]=foot+Vector((height*.09,0,-height*.025))
        axis=hand-shoulder;distance=axis.length;direction=axis.normalized()
        upper_length=max(height*.16,distance*.52);fore_length=max(height*.15,distance*.5)
        along=(upper_length**2-fore_length**2+distance**2)/(2*distance)
        bend=Vector((-.1,sign*.45,-1));bend=(bend-direction*bend.dot(direction)).normalized()
        elbow=shoulder+direction*along+bend*math.sqrt(max(0,upper_length**2-along**2))
        joints[side+"shoulder"]=shoulder;joints[side+"elbow"]=elbow;joints[side+"wrist"]=hand;joints[side+"finger"]=hand+Vector((height*.045,0,0))
    if landmarks:
        for name,point in landmarks.items():joints[name]=Vector(point)
    bones=[("pelvis","pelvis","spine",None),("spine","spine","chest","pelvis"),("neck","chest","neck","spine"),("head","neck","head","neck")]
    for side in ("l","r"):
        bones.extend(((side+"clavicle","chest",side+"shoulder","spine"),(side+"upperarm",side+"shoulder",side+"elbow",side+"clavicle"),(side+"forearm",side+"elbow",side+"wrist",side+"upperarm"),(side+"hand",side+"wrist",side+"finger",side+"forearm"),(side+"thigh",side+"hip",side+"knee","pelvis"),(side+"shin",side+"knee",side+"ankle",side+"thigh"),(side+"foot",side+"ankle",side+"toe",side+"shin")))
    armature=bpy.data.armatures.new(obj.name+"_temporary_rig");rig=bpy.data.objects.new(armature.name,armature);bpy.context.collection.objects.link(rig);bpy.context.view_layer.objects.active=rig;rig.select_set(True);bpy.ops.object.mode_set(mode="EDIT")
    for name,a,b,parent in bones:
        bone=armature.edit_bones.new(name);bone.head=joints[a];bone.tail=joints[b]
        if parent:bone.parent=armature.edit_bones[parent]
    bpy.ops.object.mode_set(mode="OBJECT")
    if binding:
        obj.parent=rig;modifier=obj.modifiers.new("Source motion binding","ARMATURE");modifier.object=rig
        for index,weights in binding.items():
            total=sum(weights.values());require(abs(total-1)<1e-4,"Non-normalized source binding")
            for name,weight in weights.items():
                group=obj.vertex_groups.get(name) or obj.vertex_groups.new(name=name);group.add([int(index)],weight,"REPLACE")
        modifier.use_deform_preserve_volume=True
        require(all(v.groups for v in obj.data.vertices),"Incomplete reconstructed source binding")
        return rig,{"bounds":[list(low),list(high)],"height":height,"joints":{k:list(v) for k,v in joints.items()},"bones":[[name,a,b,parent] for name,a,b,parent in bones],"weighted_vertices":len(obj.data.vertices),"weighting":"Original alive-motion reconstruction with anatomical elbow articulation; dual-quaternion volume preservation"}
    bpy.ops.object.select_all(action="DESELECT");obj.select_set(True);rig.select_set(True);bpy.context.view_layer.objects.active=rig;bpy.ops.object.parent_set(type="ARMATURE_AUTO")
    modifier=next(m for m in obj.modifiers if m.type=="ARMATURE");modifier.use_deform_preserve_volume=True
    missing={v.index for v in obj.data.vertices if not v.groups};rigid_islands=[]
    # Bone heat does not always bind disconnected rigid armour plates. Bind
    # each small disconnected island as one rigid piece, never vertex by vertex.
    require(len(missing)<=max(4,len(obj.data.vertices)//5),"Rig fit left a substantial unweighted region")
    adjacency={i:set() for i in missing}
    for face in obj.data.polygons:
        for i in face.vertices:
            if i in missing:adjacency[i].update(j for j in face.vertices if j in missing)
    def segment_distance(point,bone):
        axis=bone.tail_local-bone.head_local
        t=max(0.,min(1.,(point-bone.head_local).dot(axis)/axis.length_squared))
        return (point-bone.head_local-axis*t).length_squared
    while missing:
        group={missing.pop()};pending=list(group)
        while pending:
            for index in adjacency[pending.pop()]&missing:
                missing.remove(index);group.add(index);pending.append(index)
        center=sum((obj.data.vertices[i].co for i in group),Vector())/len(group)
        bone=min(rig.data.bones,key=lambda b:segment_distance(center,b))
        vertex_group=obj.vertex_groups.get(bone.name) or obj.vertex_groups.new(name=bone.name)
        vertex_group.add(sorted(group),1.,"REPLACE");rigid_islands.append({"vertices":len(group),"bone":bone.name})
    # Split armour is rigid geometry. Heating every disconnected shell
    # against every bone can blend unrelated limbs and shear the plate.
    # Bind small connected shells as whole pieces, with anatomical part/side
    # restrictions. Soft continuous meshes retain their heat weights.
    adjacency_all=[set() for _ in obj.data.vertices]
    for face in obj.data.polygons:
        for i in face.vertices:adjacency_all[i].update(face.vertices)
    pending=set(range(len(obj.data.vertices)));components=[]
    while pending:
        island={pending.pop()};queue=list(island)
        while queue:
            for index in adjacency_all[queue.pop()]&pending:
                pending.remove(index);island.add(index);queue.append(index)
        components.append(island)
    by_part={part.name:{i for surface in part.indices for i in surface} for part in parts}
    rigid_shells=[]
    # Always preserve the separately attached head as a rigid part.
    for index in by_part["head"]:
        for group in obj.vertex_groups:group.remove([index])
        (obj.vertex_groups.get("head") or obj.vertex_groups.new(name="head")).add([index],1.,"REPLACE")
    if len(components)>=15:
        for island in components:
            if island&by_part["head"]:continue
            if len(island)>len(obj.data.vertices)*.4:continue
            center=sum((obj.data.vertices[i].co for i in island),Vector())/len(island)
            ys=[obj.data.vertices[i].co.y for i in island];side="l" if center.y>0 else "r"
            if island<=by_part["lower"]:
                names=("pelvis",side+"thigh",side+"shin",side+"foot")
                if min(ys)<-1 and max(ys)>1:names=("pelvis",)
            else:
                names=("pelvis","spine","neck",side+"clavicle",side+"upperarm",side+"forearm",side+"hand")
                if min(ys)<-2 and max(ys)>2:names=("pelvis","spine","neck")
            bone=min((rig.data.bones[n] for n in names),key=lambda b:segment_distance(center,b))
            for group in obj.vertex_groups:group.remove(sorted(island))
            (obj.vertex_groups.get(bone.name) or obj.vertex_groups.new(name=bone.name)).add(sorted(island),1.,"REPLACE")
            rigid_shells.append({"vertices":len(island),"bone":bone.name})
    require(all(v.groups for v in obj.data.vertices),"Incomplete rig weights")
    return rig,{"bounds":[list(low),list(high)],"height":height,"joints":{k:list(v) for k,v in joints.items()},"bones":[[name,a,b,parent] for name,a,b,parent in bones],"weighted_vertices":len(obj.data.vertices),"rigid_armour_islands":rigid_islands,"rigid_shells":rigid_shells,"weighting":"Blender bone heat; welded positional seams; dual-quaternion volume preservation"}


# Joint pairs refer to captured joints, not a copied proprietary character rig.
MOCAP_BONES={"pelvis":("hip","abdomen"),"spine":("abdomen","chest"),
 "neck":("chest","neck"),"head":("neck","head")}
for _side in ("l","r"):
    for _name,_a,_b in (("clavicle","Collar","Shldr"),("upperarm","Shldr","ForeArm"),
                       ("forearm","ForeArm","Hand"),("hand","Hand","Mid1"),
                       ("thigh","Thigh","Shin"),("shin","Shin","Foot"),("foot","Foot","Foot.end")):
        MOCAP_BONES[_side+_name]=(_side+_a,_side+_b)


def retarget_pose(rig,motion,frame,reference_frame=1,blend=1.):
    """Retarget captured world directions with fixed target-bone lengths.

    Parenting determines joint origins; no stretch constraint or changing bone
    scale is used. Root locomotion is removed, retaining bounded vertical sway.
    Endpoint blending happens in bone rotation space, never by stretching mesh
    vertices between unrelated poses.
    """
    positions,rotations=motion.world(frame);rest,_=motion.world(reference_frame)
    ids={joint.name:i for i,joint in enumerate(motion.joints)}
    # The capture actor can face any world direction. Normalize the pelvis
    # heading before matching bone directions; otherwise arms face the capture
    # camera while the target torso continues to face the opponent.
    left=positions[ids["lThigh"]];right=positions[ids["rThigh"]]
    lateral=Vector((left[2]-right[2],left[0]-right[0],0.))
    require(lateral.length>1e-5,"Ambiguous captured pelvis heading")
    forward=lateral.cross(Vector((0,0,1))).normalized()
    heading=math.atan2(forward.y,forward.x)
    unheading=Matrix.Rotation(-heading,3,"Z")
    def point(name):
        p=positions[ids[name]]
        return unheading@Vector((p[2],p[0],p[1]))
    def reference(name):
        p=rest[ids[name]]
        return Vector((p[2],p[0],p[1]))
    source_leg=sum((reference(a)-reference(b)).length for a,b in (("lThigh","lShin"),("lShin","lFoot")))
    target_leg=sum(rig.data.bones[name].length for name in ("lthigh","lshin"));scale=target_leg/source_leg
    root_sway=point("hip")-reference("hip");root_sway.x=root_sway.y=0
    root_sway.z=max(-target_leg*.15,min(target_leg*.15,root_sway.z*scale))*blend
    targets={};report=[]
    for bone in rig.data.bones:
        parent=bone.parent;head=bone.head_local.copy()
        if parent:
            head=targets[parent.name]@parent.matrix_local.inverted()@head
        else:head+=root_sway
        a,b=MOCAP_BONES[bone.name]
        require(a in ids and b in ids,"Missing capture joint for "+bone.name)
        direction=point(b)-point(a)
        require(direction.length>1e-5,"Zero-length captured bone "+bone.name)
        swing=(bone.tail_local-bone.head_local).rotation_difference(direction)
        rotation=swing.slerp(Matrix.Identity(3).to_quaternion(),1-blend).to_matrix()
        basis=rotation@bone.matrix_local.to_3x3();target=basis.to_4x4();target.translation=head
        targets[bone.name]=target
        if parent:
            basis=bone.convert_local_to_pose(target,bone.matrix_local,parent_matrix=targets[parent.name],parent_matrix_local=parent.matrix_local,invert=True)
        else:basis=bone.convert_local_to_pose(target,bone.matrix_local,invert=True)
        rig.pose.bones[bone.name].matrix_basis=basis
        report.append({"bone":bone.name,"rest_length":bone.length,"posed_length":(target.to_3x3()@Vector((0,bone.length,0))).length})
    bpy.context.view_layer.update()
    for bone in rig.pose.bones:
        error=max(abs(bone.matrix[i][j]-targets[bone.name][i][j]) for i in range(4) for j in range(4))
        require(error<.001,"Blender parent-space pose mismatch for "+bone.name)
    return report
