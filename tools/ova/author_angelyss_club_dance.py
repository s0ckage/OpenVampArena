# SPDX-License-Identifier: GPL-2.0-or-later
"""Export original-weight Angelyss ClubSideStep using fixed anatomical chains.

Offline only. Use Blender3.6 with --disable-autoexec and the original free
rig. Angelyss and Neko use distinct independently authored profiles through
the same source-weight/hinge/MD3 pipeline. Runtime/artistic QA is separate.
"""
from pathlib import Path
from types import SimpleNamespace
import bpy,sys,json,hashlib,math
from mathutils import Matrix,Vector,Euler
S=Path(__file__).resolve().parent;sys.path.insert(0,str(S))
from md3_blender_rig import animation_rows,tag_matrix,Assets
from prepare_hq_models import load_model,HEADER,require
from prepare_taunt_model import surface_sections,validate_clip_frames
from author_oa_taunt_model import author_clip,VERTEX,TAG,FRAME,smooth
from rigged_md3 import bind_posed_uv_weights,solve_leg,translation
from audit_md3_motion import audit
from zipfile import ZipFile
from argparse import ArgumentParser
from author_oa_integrated_taunts import MODEL_INPUTS
parser=ArgumentParser(description=__doc__)
parser.add_argument('--model',choices=tuple(MODEL_INPUTS),default='angelyss')
parser.add_argument('--rig',type=Path,required=True)
parser.add_argument('--assets',type=Path,required=True)
parser.add_argument('--output',type=Path,required=True)
parser.add_argument('--lods',action='store_true',help='Export available original reduced source rigs; HQ follows in the existing Python packaging stage')
args=parser.parse_args(sys.argv[sys.argv.index('--')+1:])
generator_sha=hashlib.sha256(Path(__file__).read_bytes()).hexdigest()
dependency_sha={n:hashlib.sha256(Path(__file__).with_name(n).read_bytes()).hexdigest() for n in ('oa_integrated_rig.py','rigged_md3.py','author_oa_integrated_taunts.py')}
dance_name='ClubSideStep' if args.model=='angelyss' else 'HouseSideTap'
O=args.output;O.mkdir(parents=True,exist_ok=False)
rigfile=args.rig;stock=args.assets/'baseoa/pak6-patch088.pk3'
rig_sha=MODEL_INPUTS[args.model][1];require(hashlib.sha256(rigfile.read_bytes()).hexdigest()==rig_sha,'Wrong original rig')
require(hashlib.sha256(stock.read_bytes()).hexdigest()=='a4c3827c7e7e0d7572240d67026e6045db9263bc6c2ca31a704ae96d8516419c','Wrong stock')
A=Assets('oa',args.assets)
model_root='models/players/'+args.model+'/'
with ZipFile(stock) as z:lo=load_model(z.read(model_root+'lower.md3'))
upperData=A.read(model_root+'upper.md3');require(hashlib.sha256(upperData).hexdigest()=='ecd753afb0752a1face5d232953d1301b04f77115786b41b0cf976da40989e2a','Wrong original upper part');up=load_model(upperData);rows=animation_rows(A.read(model_root+'animation.cfg'))
require(not up.surfaces,'This trial requires the original tag-only upper part')
bpy.ops.wm.open_mainfile(filepath=str(rigfile),use_scripts=False);rig=bpy.data.objects['MainArmature'];require(rig.data.pose_position=='POSE','Original pose not active')
action=bpy.data.actions['StandardAnim']
if rig.animation_data.action!=action:rig.animation_data.action=action
bpy.context.scene.frame_set(182);bpy.context.view_layer.update()
from author_oa_integrated_taunts import evaluated_mesh,bind_surface
from oa_integrated_rig import bind_original_pose, descendants as source_descendants, solve_source_chain
binding=bind_original_pose(rig,lo,181,MODEL_INPUTS[args.model][2])
weights=binding.weights;joints=binding.joints;sourceFits=binding.fits;ignoredGroups=binding.ignored;parents=binding.parents

def descendants(name):return source_descendants(parents,name)
upper=descendants('abdomen');side=(joints['Bone_L.003']-joints['Bone_R.003']);side.z=0;side.normalize()
# Own neutral4-second side-step/club choreography. Timing and support-transfer
# interpretation reference the privately viewed Howcast hip-hop sequence;
# no frame/rig/geometry data are extracted from the video.
# frame,sway,drop,Lside,Llift,Rside,Rlift,yaw,LhandX,LhandY,LhandZ,RhandX,RhandY,RhandZ
keys=[(0,0,0,0,0,0,0,0,0,0,0,0,0,0),(12,-1.8,-.7,0,0,0,0,-4,1,1,3,0,0,.5),(24,-2.4,-1.1,1,2,0,0,-6,2,3,6,.5,0,1),(36,-.6,-.8,2,0,0,0,-2,2,2,4,.5,0,.5),(48,2.4,-1.1,2,0,-1,2,6,2,-1,3,1,0,1),(60,1.8,-1.1,2,0,-2,0,5,1,-2,2,.5,0,.5),(72,.6,-.8,2,0,-2,0,2,2,1,4,0,0,0),(84,-2.4,-1.1,1,2,-2,0,-6,2,3,6,.5,0,1),(96,-1.8,-1,0,0,-2,0,-5,2,2,4,.5,0,.5),(108,2.4,-1.1,0,0,-1,2,6,2,-1,3,1,0,1),(120,1.8,-.9,0,0,0,0,5,1,-2,2,.5,0,.5),(132,.4,-.6,0,0,0,0,2,1,1,3,0,0,0),(144,.2,-.3,0,0,0,0,1,.5,.5,1.5,0,0,0),(159,0,0,0,0,0,0,0,0,0,0,0,0,0)]
if args.model=='neko':
 # Independent HouseSideTap: shorter planted side taps, slow torso bounce,
 # alternating feline free-hand challenges. No imported video/mocap frames.
 keys=[(0,0,0,0,0,0,0,0,0,0,0,0,0,0),
       (12,-1.2,-.5,0,0,0,0,-3,1,1,3,0,0,2),
       (24,-1.4,-.8,.9,.8,0,0,-5,3,1,8,1,-1,5),
       (36,-.5,-.5,1.8,0,0,0,-2,4,1,11,1,-1,6),
       (48,.8,-.7,.8,.7,0,0,3,2,0,6,3,-1,8),
       (60,1.4,-.8,0,0,-.9,.8,5,1,1,5,3,-1,10),
       (72,.6,-.5,0,0,-1.8,0,2,2,1,7,2,-1,8),
       (84,-.8,-.7,0,0,-.8,.7,-3,3,1,10,1,-1,5),
       (96,-1.4,-.8,.9,.8,0,0,-5,4,1,11,1,-1,6),
       (108,-.4,-.5,1.8,0,0,0,-2,2,1,7,3,-1,9),
       (120,.8,-.7,.8,.7,0,0,3,1,1,5,3,-1,10),
       (132,.4,-.4,0,0,0,0,2,1,1,4,1,-1,4),
       (144,.1,-.2,0,0,0,0,1,.5,.5,2,.5,-.5,2),
       (159,0,0,0,0,0,0,0,0,0,0,0,0,0)]

def sampled(n):
 for a,b in zip(keys,keys[1:]):
  if a[0]<=n<=b[0]:
   t=smooth((n-a[0])/(b[0]-a[0]));return [x+(y-x)*t for x,y in zip(a[1:],b[1:])]
 raise ValueError(n)
footGroups={s:descendants('ikfoot'+s.lower()) for s in ('L','R')}
solePoints={s:[xyz for xyz,row in weights.items() if sum(row.get(k,0) for k in footGroups[s])>.5 and xyz[2]<-18] for s in ('L','R')};require(all(solePoints.values()),'No source sole vertices');soles={s:min(p[2] for p in pts) for s,pts in solePoints.items()}
def smooth_support_ceiling(current,limit,width):
 require(math.isfinite(current) and math.isfinite(limit) and math.isfinite(width) and width>=0,'Invalid support envelope')
 return .5*(current+limit-math.sqrt((current-limit)**2+width*width))

def solve_leg(hip,knee,ankle,hip_offset,foot_offset):
 # This new choreography explicitly opts into a carried elbow/knee hinge.
 # The shared helper's default retains older exports unchanged.
 return solve_source_chain(hip,knee,ankle,hip_offset,foot_offset,carry_hinge=True)
transforms={};contacts=[];maxLimbError=0.;pivot=joints['abdomen'];I=Matrix.Identity(3)
for n in range(160):
 sway,drop,ls,ll,rs,rl,yaw,*hands=sampled(n);sway*=1.45;ls*=1.7;rs*=1.7;ll*=1.6;rl*=1.6;yaw*=1.35;hands=[v*1.4 for v in hands];root=side*sway+Vector((0,0,drop));body=translation(root)@translation(pivot)@Euler((0,0,math.radians(yaw)),'XYZ').to_matrix().to_4x4()@translation(-pivot)
 footOffsets={'L':side*ls+Vector((0,0,ll)),'R':side*rs+Vector((0,0,rl))};planted={'L':ll==0,'R':rl==0};residual={}
 requestedRootZ=root.z
 for iteration in range(12):
  root.z=requestedRootZ
  # Lower the actual source pelvis only as required for both fixed-length
  # leg chains to reach their planted/lifted targets. Never lengthen a limb.
  for sideName in ('L','R'):
   hip,knee,ankle=[joints['Bone_'+sideName+suffix] for suffix in ('.001','.002','.003')]
   reach=(ankle-hip).length  # never straighten farther than the real source idle chain
   target=ankle+footOffsets[sideName];dx=hip.x+root.x-target.x;dy=hip.y+root.y-target.y
   require(reach*reach>dx*dx+dy*dy,'Step exceeds original lateral leg reach')
   limit=target.z+math.sqrt(reach*reach-dx*dx-dy*dy)-hip.z
   activation=smooth(min(1,n/12,(159-n)/15))
   width=.04*min((knee-hip).length,(ankle-knee).length)*activation
   # Smooth conservative support envelope, always below the exact reach
   # ceiling; original endpoints remain exact. This avoids a hard min cusp
   # driving a nearly straight original knee at the landing transition.
   root.z=smooth_support_ceiling(root.z,limit,width)
  body=translation(root)@translation(pivot)@Euler((0,0,math.radians(yaw)),'XYZ').to_matrix().to_4x4()@translation(-pivot)
  m={k:(body if k in upper else translation(root)) for k in joints}
  for s in ('L','R'):
   h,k,a=[joints['Bone_'+s+suffix] for suffix in ('.001','.002','.003')];th,sh,fo=solve_leg(h,k,a,root,footOffsets[s]);
   for name in descendants('Bone_'+s+'.001'):m[name]=th
   for name in descendants('Bone_'+s+'.002'):m[name]=sh
   for name in footGroups[s]:m[name]=fo
   for name in descendants('Bone_'+s):m[name]=th
   posed=(th@h,sh@k,fo@a);maxLimbError=max(maxLimbError,abs((posed[1]-posed[0]).length-(k-h).length),abs((posed[2]-posed[1]).length-(a-k).length))
  for s,hand in zip(('L','R'),(Vector(hands[:3]),Vector(hands[3:]))):
   h,k,a=[body@joints['Bone.002_'+s+suffix] for suffix in ('.001','.002','.003')];th,sh,fo=solve_leg(h,k,a,Vector((0,0,0)),hand)
   for name in descendants('Bone.002_'+s+'.001'):m[name]=th@body
   for name in descendants('Bone.002_'+s+'.002'):m[name]=sh@body
   for name in descendants('ikhand'+s.lower()):m[name]=sh@body
   posed=(th@h,sh@k,sh@a);maxLimbError=max(maxLimbError,abs((posed[1]-posed[0]).length-(k-h).length),abs((posed[2]-posed[1]).length-(a-k).length))
  residual={s:soles[s]-min(sum(((m[k]@Vector(xyz))*w for k,w in weights[xyz].items()),Vector((0,0,0)))[2] for xyz in solePoints[s]) for s in ('L','R') if planted[s]}
  if all(abs(e)<.002 for e in residual.values()):break
  for s,e in residual.items():footOffsets[s].z+=max(-.3,min(.3,e))
 m[b'tag_torso']=m['Bone.002_R.003'];transforms[n]=m;contacts.append({'frame':n,'root':list(root),'left':list(footOffsets['L']),'right':list(footOffsets['R']),'planted':planted,'residual':residual})
from author_oa_integrated_taunts import evaluated_mesh,bind_pose,bake as bake_original_rig
from oa_integrated_rig import evaluated_source_meshes

def bake_source_rig(model,mesh_names):
 with evaluated_source_meshes(mesh_names):
  graph=bpy.context.evaluated_depsgraph_get();baseline={name:evaluated_mesh(name,graph) for name in mesh_names};foot_masks={}
  for name in mesh_names:
   obj=bpy.data.objects[name];groups={g.index for g in obj.vertex_groups if g.name.startswith(('Bone_L.','Bone_R.'))}
   foot_masks[name]={v.index for v in obj.data.vertices if sum(g.weight for g in v.groups if g.group in groups)>=.999}
  source_binding=bind_pose(model,181,mesh_names,baseline,foot_masks,uv_objects=True)
  data,receipt=bake_original_rig(model,181,mesh_names,'dance',[(n,(float(n),)) for n in range(159)]+[(159,(0.,))],
                                baseline,source_binding,False,(),matrix_frames=transforms,full_body=True,frame_interval=25)
  return data,receipt

lower_raw,rig_receipt=bake_source_rig(lo,MODEL_INPUTS[args.model][2]);lower=load_model(lower_raw)

def bytes_md3(model):return HEADER.pack(*model.header)+model.frames+model.tags+b''.join(s[1] for s in model.surfaces)
(O/'lower_dance.md3').write_bytes(bytes_md3(lower))
upperFiles={};T0=tag_matrix(lo,181,'tag_torso')
for stance in (11,12):
 frame=int(rows[stance][0]);H0=T0@tag_matrix(up,frame,'tag_head');native_tags=list(TAG.iter_unpack(up.tags[frame*up.header[5]*TAG.size:(frame+1)*up.header[5]*TAG.size]));frames=[];tagRows=[]
 for n in range(160):
  if n in (0,159):tagRows.extend(TAG.pack(*v) for v in native_tags)
  else:
   T=tag_matrix(lower,n,'tag_torso');head=(T.inverted()@transforms[n]['head']@H0)
   for v in native_tags:
    if v[0].split(b'\0')[0]==b'tag_head':tagRows.append(TAG.pack(v[0],*head.translation,*(head[row][col] for col in range(3) for row in range(3))))
    else:tagRows.append(TAG.pack(*v))
  frames.append(FRAME.pack(*(0.,)*10,b'dance'))
 header=list(up.header);header[4]=160;header[8]=HEADER.size;header[9]=header[8]+len(b''.join(frames));header[10]=header[9]+sum(map(len,tagRows));header[11]=header[10]
 model=load_model(HEADER.pack(*header)+b''.join(frames)+b''.join(tagRows));validate_clip_frames(model,'tag-only dance');name='upper_dance'+('_gauntlet' if stance==12 else '')+'.md3';(O/name).write_bytes(bytes_md3(model));upperFiles[name]=frame
actualContact=[]
for contact in contacts:
 n=contact['frame'];points={}
 for old,new in zip(lo.surfaces,lower.surfaces):
  count=old[0][5];a=surface_sections(old)[3];b=surface_sections(new)[3]
  raw=list(VERTEX.iter_unpack(a[181*count*VERTEX.size:182*count*VERTEX.size]));posed=list(VERTEX.iter_unpack(b[n*count*VERTEX.size:(n+1)*count*VERTEX.size]))
  for o,v in zip(raw,posed):points[tuple(c/64 for c in o[:3])]=tuple(c/64 for c in v[:3])
 errors={side:abs(min(points[p][2] for p in solePoints[side])-soles[side]) for side,planted in contact['planted'].items() if planted}
 actualContact.append({'frame':n,'planted_errors':errors})
require(max(e for row in actualContact for e in row['planted_errors'].values())<=1/64+.002,'Quantized planted foot lost ground contact')
for old,new in zip(lo.surfaces,lower.surfaces):
 stride=old[0][5]*VERTEX.size;original=surface_sections(old)[3][181*stride:182*stride];stream=surface_sections(new)[3]
 require(stream[:stride]==original and stream[-stride:]==original,'Native endpoints changed')
lodReports={}
if args.lods:
 from author_oa_integrated_taunts import bake_lod
 for suffix in ('_1','_2'):
  path=model_root+'lower'+suffix+'.md3'
  if not A.has(path):
   lodReports[suffix]={'status':'MISSING - retain explicit highest-available fallback'}
   continue
  raw=A.read(path);original=load_model(raw)
  if suffix in ('_1','_2'):
   ending='.001' if suffix=='_1' else '.002'
   names={surface_sections(surface)[0]:mesh for surface,mesh in zip(lo.surfaces,MODEL_INPUTS[args.model][2])}
   mesh_names=tuple(names[surface_sections(surface)[0]]+ending for surface in original.surfaces)
   data,receipt=bake_source_rig(original,mesh_names)
   receipt['original_source_meshes']=mesh_names
  else:
   data,receipt=bake_lod(original,lo,lower,181,'dance',preserve_feet=False,frame_interval=25)
  authored=load_model(data);motion=audit(original,authored,0,original.header[4])
  require(motion['mechanical_deformation']=='PASS','LOD'+suffix+' failed full-motion audit')
  (O/('lower_dance'+suffix+'.md3')).write_bytes(data)
  lodReports[suffix]={'status':'EXPORTED - visible/native qualification still required','source_sha256':hashlib.sha256(raw).hexdigest(),'transfer':receipt,'audit':motion}
check=audit(lo,lower,0,lo.header[4]);require(check['mechanical_deformation']=='PASS','Authored geometry failed motion audit');report={'scope':args.model+' '+dance_name+' from original free source rig. Fixed chain lengths and carried hinge axes, actual sole/endpoints and mechanical audit. Runtime/artistic acceptance separate; native upper genuinely tag-only.','model':args.model,'source_rig_sha256':hashlib.sha256(rigfile.read_bytes()).hexdigest(),'source_stock_sha256':hashlib.sha256(stock.read_bytes()).hexdigest(),'original_upper_sha256':hashlib.sha256(upperData).hexdigest(),'generator_sha256':generator_sha,'dependency_sha256':dependency_sha,'dance_name':dance_name,'hq_status':'PENDING - package with verified original sparse HQ generator','source_rig_fits':sourceFits,'ignored_non_deforming_source_groups':ignoredGroups,'frames':160,'frame_msec':25,'lower_native_frame':181,'original_upper_stances':upperFiles,'quantized_contacts':actualContact,'joint_refinement':'Actual original source Armature modifier; no post-skin relaxation','original_rig_fk':rig_receipt,'lods':lodReports,'max_limb_length_error':maxLimbError,'sole_contacts':contacts,'audit':check,'keys':keys,'reference':'PrivateHowcastBartSimpson body/knee/side-transfer sequence, reference only; new independent ClubSideStep keys, no video extraction','files':{p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in O.glob('*.md3')}};(O/'RESULT.json').write_bytes((json.dumps(report,indent=2)+'\n').encode());print('INTEGRATED_SOURCE_DANCE',args.model,maxLimbError,check,flush=True)

A.close()
require(hashlib.sha256(rigfile.read_bytes()).hexdigest()==rig_sha,'Original source rig changed')
