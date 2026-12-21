# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline export of a posed temporary Blender rig into original MD3 parts.

Keeps original surface topology, UVs, material declarations and tag names.
Only new companion files are produced; source animation streams are untouched.
This authoring module is not imported by the client or local cache launcher.
"""
import math
import bpy
from mathutils import Matrix,Vector
from author_oa_taunt_model import VERTEX,TAG,FRAME,compose_surface,encode_normal
from prepare_hq_models import HEADER,load_model,require
from prepare_taunt_model import surface_sections,validate_clip_frames


def encode_tag(label,matrix):
    return TAG.pack(label,*matrix.translation,
                    *(matrix[row][col] for col in range(3) for row in range(3)))


class ClipExporter:
    def __init__(self,obj,parts):
        self.obj=obj;self.parts=parts
        # A source vertex can appear in multiple polygons. Its custom normal
        # is identical at these corners; MD3 already duplicates hard seams.
        self.loops={};cursor=0
        for part in parts:
            rows=[]
            for surface in part.model.surfaces:
                _,_,_,_,triangles=surface_sections(surface);indices={}
                for face in triangles:
                    for index in (reversed(face) if obj.get("ova_md3_clockwise") else face):
                        indices.setdefault(index,cursor);cursor+=1
                rows.append(indices)
            self.loops[part.name]=rows
        require(cursor==len(obj.data.loops),"Source topology changed in Blender")
        self.reset()

    def reset(self):
        self.output={p.name:{"frames":[],"tags":[],"streams":[[] for _ in p.model.surfaces]} for p in self.parts[:2]}

    def sample(self,deforms,label="authored",*,torso_in_lower=True):
        posed=self.obj.evaluated_get(bpy.context.evaluated_depsgraph_get());mesh=posed.to_mesh()
        try:
            require(len(mesh.vertices)==len(self.obj.data.vertices),"Modifier changed source topology")
            mesh.calc_normals_split()
            torso=(deforms["spine"] if torso_in_lower else Matrix.Identity(4))@self.parts[1].world
            head=deforms["head"]@self.parts[2].world
            for part in self.parts[:2]:
                target=self.output[part.name];world=Matrix.Identity(4) if part.name=="lower" else torso
                local=world.inverted();normal_matrix=local.to_3x3();points=[]
                for mapping,loops,stream in zip(part.indices,self.loops[part.name],target["streams"]):
                    data=bytearray()
                    for original,working in enumerate(mapping):
                        point=local@mesh.vertices[working].co
                        require(all(math.isfinite(x) and -511<=x<=511 for x in point),"Posed MD3 exceeds coordinate bounds")
                        normal=normal_matrix@mesh.loops[loops[original]].normal;normal.normalize()
                        encoded=tuple(round(x*64) for x in point);points.append(tuple(x/64 for x in encoded))
                        data.extend(VERTEX.pack(*encoded,encode_normal(normal)))
                    stream.append(bytes(data))
                lo=tuple(min(row[i] for row in points) for i in range(3));hi=tuple(max(row[i] for row in points) for i in range(3))
                target["frames"].append(FRAME.pack(*lo,*hi,0,0,0,max(math.hypot(*p) for p in points),label.encode("ascii")[:15]))
                first=part.frame*part.model.header[5]*TAG.size
                for tag in TAG.iter_unpack(part.model.tags[first:first+part.model.header[5]*TAG.size]):
                    name=tag[0].split(b"\0",1)[0]
                    if name==b"tag_torso":matrix=torso
                    elif name==b"tag_head":matrix=head
                    else:
                        axes=tag[4:];base=Matrix(tuple(tuple(axes[c*3+r] for c in range(3))+(tag[1+r],) for r in range(3))+((0,0,0,1),))
                        attached="rhand" if name==b"tag_weapon" else "spine"
                        matrix=deforms[attached]@part.world@base
                    target["tags"].append(encode_tag(tag[0],local@matrix))
        finally:posed.to_mesh_clear()

    def finish(self):
        result={}
        for part in self.parts[:2]:
            output=self.output[part.name];header=list(part.model.header);frames=b"".join(output["frames"]);tags=b"".join(output["tags"])
            require(2<=len(output["frames"])<=1024,"Invalid authored frame count")
            surfaces=b"".join(compose_surface(s,rows) for s,rows in zip(part.model.surfaces,output["streams"]))
            header[4]=len(output["frames"]);header[8]=HEADER.size;header[9]=header[8]+len(frames);header[10]=header[9]+len(tags);header[11]=header[10]+len(surfaces)
            raw=HEADER.pack(*header)+frames+tags+surfaces;model=load_model(raw);validate_clip_frames(model,part.name)
            for original,after in zip(part.model.surfaces,model.surfaces):
                a,b=surface_sections(original),surface_sections(after)
                require(a[:3]==b[:3] and a[4]==b[4],"Authored part changed original topology, UVs or materials")
            result[part.name]=raw
        return result
