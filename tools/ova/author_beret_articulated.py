# SPDX-License-Identifier: GPL-2.0-or-later
from pathlib import Path
from types import SimpleNamespace
import bpy,sys,json,hashlib,math
from mathutils import Matrix,Vector
from argparse import ArgumentParser
S=Path(__file__).resolve().parent;sys.path.insert(0,str(S))
parser=ArgumentParser(description='Offline source-rigged Beret challenge and calm four-second Twist; existing MD3 companions only')
parser.add_argument('rig',type=Path);parser.add_argument('assets',type=Path);parser.add_argument('output',type=Path)
args=parser.parse_args(sys.argv[sys.argv.index('--')+1:]);O=args.output.resolve()
if O.exists():raise ValueError('Use a fresh output directory')
from md3_blender_rig import Assets
from prepare_hq_models import load_model,HEADER,require
from prepare_taunt_model import surface_sections
from author_oa_taunt_model import VERTEX,author_clip,smooth
from rigged_md3 import bind_posed_uv_weights,solve_leg,translation
from author_beret_taunts import bind_dance_upper,RIG_SHA256
from audit_md3_motion import audit
rig=args.rig.resolve();guard=hashlib.sha256(rig.read_bytes()).hexdigest();require(guard==RIG_SHA256,'Unexpected original free Beret source rig');O.mkdir(parents=True);bpy.ops.wm.open_mainfile(filepath=str(rig),use_scripts=False)
def include(l):
 l.exclude=False;l.hide_viewport=False
 for child in l.children:include(child)
include(bpy.context.view_layer.layer_collection)
for c in bpy.data.collections:c.hide_viewport=False
for obj in bpy.context.scene.objects:obj.hide_viewport=False;obj.hide_set(False)
A=Assets('oa',args.assets.resolve());prefix='models/players/beret/';lo=load_model(A.read(prefix+'lower.md3'));up=load_model(A.read(prefix+'upper.md3'));require(not any(A.has(prefix+part+suffix+'.md3') for part in ('upper','lower') for suffix in ('_1','_2')),'Additional source LOD requires explicit binding')
STOCK_MESH_SHA256={'lower': '8f9851c2b89d51e52abd03fbf70f8f27cc9a3d0bc18a22747ed52800ae25986b', 'upper': '37deba3a8cf7bbc6d8781b22a196a5fae67937b7db45590e5bdb5d5edb780fcb'}
require(all(hashlib.sha256(A.read(prefix+name+'.md3')).hexdigest()==digest for name,digest in STOCK_MESH_SHA256.items()),'Unsupported original Beret mesh')
bpy.data.objects['Armature.001'].data.pose_position='POSE';bpy.context.scene.frame_set(133);bpy.context.view_layer.update();weight_rows={};joints=None
for surface in lo.surfaces:
 name=surface[0][1].split(b'\0')[0].decode();skin=bind_posed_uv_weights(bpy.data.objects[name],SimpleNamespace(surfaces=[surface]),132)
 these={name:Vector(v['head']) for name,v in skin['joints'].items()}
 if joints is None:joints=these
 for point,weights in skin['weights']:
  row={name:w for name,w in weights.items() if name in these};mass=sum(row.values());require(mass>.99,'Unbound source lower rig vertex');weight_rows.setdefault(tuple(point),[]).append({name:w/mass for name,w in row.items()})
weights={p:{n:sum(v.get(n,0) for v in rows)/len(rows) for n in sorted({n for v in rows for n in v})} for p,rows in weight_rows.items()}
keys=[(0,(0,0,0),(0,0,0),(0,0,0)),(12,(0,-2,-.7),(0,0,0),(0,0,0)),(24,(0,-2,-.9),(2,1,2),(0,0,0)),(36,(0,-1,-.7),(3,1,0),(0,0,0)),(48,(0,2,-.9),(3,1,0),(0,0,0)),(60,(0,2,-.9),(3,1,0),(-1,-1,2)),(72,(0,1,-.7),(3,1,0),(-2,-1,0)),(84,(0,-2,-.9),(3,1,0),(-2,-1,0)),(96,(0,-2,-.9),(1,0,2),(-2,-1,0)),(108,(0,-1,-.7),(0,0,0),(-2,-1,0)),(120,(0,2,-.9),(0,0,0),(-2,-1,0)),(132,(0,2,-.9),(0,0,0),(-1,0,2)),(144,(0,1,-.7),(0,0,0),(0,0,0)),(159,(0,0,0),(0,0,0),(0,0,0))]
def sample(keys,n):
 for a,b in zip(keys,keys[1:]):
  if a[0]<=n<=b[0]:
   t=smooth((n-a[0])/(b[0]-a[0]));return [Vector(a[i]).lerp(Vector(b[i]),t) for i in range(1,len(a))]
 raise ValueError(n)
transforms={};soles={side:min(p[2] for p in weights if (p[1]>0 if side=='L' else p[1]<0)) for side in ('L','R')};limberror=0.;contacts=[]
for n in range(160):
 root,left,right=sample(keys,n);offsets={'L':left.copy(),'R':right.copy()};planted={s:abs(v.z)<1e-7 for s,v in offsets.items()}
 for iteration in range(9):
  m={name:translation(root) for name in joints};m[b'tag_torso']=translation(root)
  for side,offset in offsets.items():
   hip,knee,ankle=[joints['Bone_'+side+suffix] for suffix in ('','.001','.002')];th,sh,fo=solve_leg(hip,knee,ankle,root,offset);m['Bone_'+side]=th;m['Bone_'+side+'.001']=sh;m['Bone_'+side+'.002']=m['Bone_'+side+'.003']=fo;posed=(th@hip,sh@knee,fo@ankle);rest=(hip,knee,ankle);limberror=max(limberror,*[abs((posed[i+1]-posed[i]).length-(rest[i+1]-rest[i]).length) for i in (0,1)])
  minima={s:float('inf') for s in offsets}
  for xyz,row in weights.items():
   side='L' if xyz[1]>0 else 'R';v=Vector((0,0,0))
   for bone,w in row.items():v+=(m[bone]@Vector(xyz))*w
   minima[side]=min(minima[side],v.z)
  errors={s:soles[s]-minima[s] for s in offsets if planted[s]}
  if all(abs(v)<.002 for v in errors.values()):break
  for s,e in errors.items():offsets[s].z+=max(-.3,min(.3,e))
 transforms[n]=m;contacts.append(dict(frame=n,L=list(left),R=list(right),root=list(root),residual=errors))
I=Matrix.Identity(3);previous=None;cached=None
def lower_deform(point,key,attachment=None):
 global previous,cached
 n=round(key[0]);m=transforms[n]
 if attachment:return tuple(m[attachment]@Vector(point)),m[attachment].to_3x3(),I
 if n!=previous:
  cached={}
  for xyz,row in weights.items():
   p=Vector((0,0,0));rotation=Matrix(((0,0,0),)*3)
   for bone,w in row.items():p+=(m[bone]@Vector(xyz))*w;rotation+=m[bone].to_3x3()*w
   cached[xyz]=(tuple(p),rotation,I)
  previous=n
 return cached[point]
frames=[(n,(float(n),)) for n in range(159)]+[(159,(0.,))];lower=author_clip(lo,'dance',132,frames,lower_deform)
# The upper source is exported in its original tag-local reference: lower REST.
bpy.data.objects['Armature.001'].data.pose_position='REST';bpy.context.scene.frame_set(154);bpy.context.view_layer.update();off_deform=bind_dance_upper(up)
from rigged_md3 import skin_pose as existing_skin_pose,surface_constraints
def refine_dance(model,frame,weights,transforms,mobility):
 mobility=mobility.copy();faces,_=surface_constraints(model,frame);adj={p:set() for p in weights}
 for face in faces:
  for p in face:adj[p].update(q for q in face if q!=p)
 for iteration in range(2):
  previous=mobility.copy()
  for p,row in weights.items():
   if row.get('arm',0)+row.get('forearm',0)>.5:mobility[p]=max(previous[p],max((previous[q]*.6 for q in adj[p]),default=0))
 return existing_skin_pose(model,frame,weights,transforms,mobility,joint_iterations=32)
upper_deform=bind_dance_upper(up,refinement=refine_dance)
offkeys=[(0,(0,0,0,0,0,0,0,0,0)),(8,(-1,-2,-5,-.4,6.9,8.5,0,-2,2)),(16,(-2,-3,-6,-.4,6.9,8.5,0,-3,3)),(23,(2,3,5,9,9.5,6.5,0,2,-3)),(30,(2,3,5,9,9.5,6.5,0,2,-3)),(37,(0,0,2,4,5,3,0,0,-1)),(44,(0,0,0,0,0,0,0,0,0))]
def sample_flat(keys,n):
 for a,b in zip(keys,keys[1:]):
  if a[0]<=n<=b[0]:
   t=smooth((n-a[0])/(b[0]-a[0]));return tuple(x+(y-x)*t for x,y in zip(a[1],b[1]))
 raise ValueError(n)
dancekeys=[(0,(0,0,0,0,0,0,0,0,0)),(12,(3,-2,-9,.5,6,6,-2,1,5)),(24,(4,-3,14,.7,10,9,-3,-1,-8)),(36,(3,-1,10,.5,8,7,-2,1,-6)),(48,(-4,2,-16,.5,6,9,3,-1,9)),(60,(-4,3,-14,.5,10,10,3,1,8)),(72,(-2,1,-9,.4,8,8,2,-1,5)),(84,(4,-2,16,.6,6,8,-3,1,-9)),(96,(4,-3,14,.7,10,9,-3,-1,-8)),(108,(2,-1,9,.5,8,7,-2,1,-5)),(120,(-4,2,-16,.5,6,9,3,-1,9)),(132,(-4,3,-14,.5,10,10,3,1,8)),(144,(-2,1,-9,.4,8,8,2,-1,5)),(159,(0,0,0,0,0,0,0,0,0))]
off=author_clip(up,'offensive',153,[(n,sample_flat(offkeys,n)) for n in range(45)],off_deform);dance=author_clip(up,'dance',153,[(n,sample_flat(dancekeys,n)) for n in range(160)],upper_deform)
models={'lower_dance.md3':lower,'upper_offensive.md3':off,'upper_dance.md3':dance}
from author_beret_taunts import KEYS as legacy_keys,pose as legacy_pose
for name in ('defensive','mockery'):models['upper_'+name+'.md3']=author_clip(up,name,153,legacy_keys[name],legacy_pose)
for name,model in models.items():(O/name).write_bytes(HEADER.pack(*model.header)+model.frames+model.tags+b''.join(s[1] for s in model.surfaces))
audits={name:audit(lo if name.startswith('lower') else up,model,0,(lo if name.startswith('lower') else up).header[4]) for name,model in models.items() if name in ('lower_dance.md3','upper_offensive.md3','upper_dance.md3')};actualsoles=[]
for n in range(160):
 points=[tuple(v/64 for v in row[:3]) for surface in lower.surfaces for row in VERTEX.iter_unpack(surface_sections(surface)[3][n*surface[0][5]*VERTEX.size:(n+1)*surface[0][5]*VERTEX.size])];actualsoles.append({s:min(p[2] for p in points if (p[1]>0 if s=='L' else p[1]<0)) for s in ('L','R')})
sole_errors={s:max(abs(row[s]-actualsoles[0][s]) for row,c in zip(actualsoles,contacts) if c[s][2]==0) for s in ('L','R')};report=dict(provider='OpenArena',model='beret',scope='Offline export and mechanical checks only; technical/runtime and visual acceptance are separate',source_rig_sha256=guard,source_unchanged=guard==hashlib.sha256(rig.read_bytes()).hexdigest(),lower_binding='Blender133/native132, lower POSE; upper Blender154/native153 with lower REST/tag-local source reference; original source geometry/UVs/weights and existing fixed-length leg solver',source_mesh_sha256={p:hashlib.sha256(A.read(prefix+p+'.md3')).hexdigest() for p in ('lower','upper')},audits=audits,limb_length_max_error=limberror,sole_errors=sole_errors,contacts=contacts,upper_offensive_keys=offkeys,upper_dance_keys=dancekeys,files={n:hashlib.sha256((O/n).read_bytes()).hexdigest() for n in models});report.update(generator_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),generator_inputs_sha256={name:hashlib.sha256((S/name).read_bytes()).hexdigest() for name in ('author_beret_taunts.py','rigged_md3.py','rigid_motion.py','md3_blender_rig.py','author_oa_taunt_model.py','prepare_hq_models.py','prepare_taunt_model.py','audit_md3_motion.py')});(O/'AUTHORING.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(dict(audits={n:v['mechanical_deformation'] for n,v in audits.items()},sole_errors=sole_errors,limb_error=limberror),indent=2),flush=True);A.close();require(report['source_unchanged'] and limberror<.0001,'Original rig or fixed limb changed');require(max(sole_errors.values())<=1/64 and all(v['mechanical_deformation']=='PASS' for v in audits.values()),'Failed offline export retained; no geometry acceptance')
