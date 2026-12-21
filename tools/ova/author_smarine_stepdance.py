# SPDX-License-Identifier: GPL-2.0-or-later
"""Reproduce SMarine StepDance companions offline using the existing OA pipeline.

Run with Blender 3.6.23 --background --factory-startup --disable-autoexec
--python author_smarine_stepdance.py -- RIG ASSET_ROOT FRESH_OUTPUT.
Then package with Python3.11+ tools/ova/package_smarine_stepdance.py.
No runtime geometry generation, proprietary inputs or additional runtime tools.
"""
from pathlib import Path
import bpy,sys,json,hashlib,math,os
from mathutils import Matrix,Vector
from argparse import ArgumentParser
sys.path.insert(0,str(Path(__file__).resolve().parent))
parser=ArgumentParser(description='Offline source-rigged SMarine StepDance; approved V11 Offensive preserved.')
parser.add_argument('rig',type=Path,help='Original free OpenArena space maween9.blend')
parser.add_argument('assets',type=Path,help='OA asset root containing baseoa/openvamparena PK3 files')
parser.add_argument('output',type=Path,help='Fresh output directory; never overwrite original assets')
args=parser.parse_args(sys.argv[sys.argv.index('--')+1:])
O=args.output.resolve()
if O.exists():raise ValueError('Use a fresh output directory')
O.mkdir(parents=True)

from md3_blender_rig import Assets,animation_rows
from rigged_md3 import bind_uv_weights,solve_leg,translation
from author_oa_taunt_model import author_clip,VERTEX,smooth
from author_smarine_taunts import binding,pose,choreography,RIG_SHA256
from prepare_hq_models import load_model,HEADER,require,write_entry
from prepare_taunt_model import surface_sections,CLIPS
from audit_md3_motion import audit
rig=args.rig.resolve();rigsha=hashlib.sha256(rig.read_bytes()).hexdigest();require(rigsha==RIG_SHA256,'Unexpected original SMarine rig');bpy.ops.wm.open_mainfile(filepath=str(rig),use_scripts=False)
def include(layer):
 layer.exclude=False;layer.hide_viewport=False
 for child in layer.children:include(child)
include(bpy.context.view_layer.layer_collection)
for c in bpy.data.collections:c.hide_viewport=False
for o in bpy.context.scene.objects:o.hide_viewport=False;o.hide_set(False)
assets=Assets('oa',args.assets.resolve());prefix='models/players/smarine/';lower=load_model(assets.read(prefix+'lower.md3'));upper=load_model(assets.read(prefix+'upper.md3'))
source_mesh_sha256={part:hashlib.sha256(assets.read(prefix+part+'.md3')).hexdigest() for part in ('upper','lower')}
require(source_mesh_sha256=={'upper':'d7f2375f8abe200f3a0d68ddcb71e33bc6e885e9b3ce1356d842308328bb8350','lower':'1c2dbd0aea776f616ba0919fa522f80e8714b8c2ada7f93608f614fa54a3c7f1'},'Unexpected original SMarine mesh')
require(not any(assets.has(prefix+part+'_'+str(lod)+'.md3') for part in ('upper','lower') for lod in (1,2)),'Additional source LOD needs its own source-rig binding; do not mix clip ranges')
bpy.context.scene.frame_set(174);bpy.context.view_layer.update();obj=bpy.data.objects['l_legs.001'];skin=bind_uv_weights(obj,lower,173);weights={tuple(p):w for p,w in skin['weights']};joints={k:Vector(v['head']) for k,v in skin['joints'].items()}
# Keep each rigid boot sole on its ankle/foot chain. Preserve source weights
# around the ankle; blend only the fitted boot region towards its foot joint.
boot_adjustments=0
for xyz,row in weights.items():
 side='L' if xyz[1]>0 else 'R';ankle=joints['Foot.1_'+side];amount=max(0.,min(1.,(ankle.z-xyz[2])/3.))
 if amount:
  new={bone:w*(1-amount) for bone,w in row.items()};bone='Foot.1_'+side;new[bone]=new.get(bone,0)+amount;weights[xyz]=new;boot_adjustments+=1

# Four deliberate two-beat step/transfer phrases, native stance at both ends.
# XYZ offsets are choreography controls fitted through fixed-length source legs.
keys=[(0,(0,0,0),(0,0,0),(0,0,0)),(12,(0,-2.5,-.8),(0,0,0),(0,0,0)),(26,(1,-2.5,-1),(3,1,3),(0,0,0)),(40,(2,2.5,-.8),(6,2,0),(0,0,0)),(52,(2,3,-1),(6,2,0),(0,0,0)),(66,(3,3,-1),(6,2,0),(3,-1,3)),(80,(4,-2.5,-.8),(6,2,0),(6,-2,0)),(92,(4,-3,-1),(6,2,0),(6,-2,0)),(106,(3,-3,-1),(3,1,3),(6,-2,0)),(120,(2,2.5,-.8),(0,0,0),(6,-2,0)),(132,(2,3,-1),(0,0,0),(6,-2,0)),(146,(1,2.5,-1),(0,0,0),(3,-1,3)),(159,(0,0,0),(0,0,0),(0,0,0))]
def interpolate(n):
 for a,b in zip(keys,keys[1:]):
  if a[0]<=n<=b[0]:
   t=smooth((n-a[0])/(b[0]-a[0]));return [Vector(a[i]).lerp(Vector(b[i]),t) for i in (1,2,3)]
 raise ValueError(n)
transforms={};limb_error=0.;contacts=[]
for n in range(160):
 root,left,right=interpolate(n);m={name:translation(root) for name in joints};m[b'tag_torso']=translation(root)
 for side,foot in (('L',left),('R',right)):
  hip,knee,ankle=[joints[name+'_'+side] for name in ('Leg.1','Leg.2','Foot.1')];thigh,shin,sole=solve_leg(hip,knee,ankle,root,foot)
  m['Leg.1_'+side]=thigh;m['Leg.2_'+side]=shin;m['Foot.1_'+side]=m['Foot.2_'+side]=sole
  moved=[thigh@hip,shin@knee,sole@ankle];rest=(hip,knee,ankle)
  limb_error=max(limb_error,*[abs((moved[i+1]-moved[i]).length-(rest[i+1]-rest[i]).length) for i in (0,1)])
 contacts.append({'frame':n,'root':list(root),'left_offset':list(left),'right_offset':list(right),'at_least_one_native_sole_plane':abs(left.z)<1e-7 or abs(right.z)<1e-7})
 transforms[n]=m
last=None;skin_cache=None;identity=Matrix.Identity(3)
def deform(point,key,attachment=None):
 global last,skin_cache
 n=round(key[0]);matrices=transforms[n]
 if attachment:
  matrix=matrices[attachment];return tuple(matrix@Vector(point)),matrix.to_3x3(),identity
 if last!=n:
  skin_cache={}
  for xyz,row in weights.items():
   pos=Vector((0,0,0));normal=Matrix(((0,0,0),)*3)
   for bone,w in row.items():pos+=(matrices[bone]@Vector(xyz))*w;normal+=matrices[bone].to_3x3()*w
   skin_cache[xyz]=(tuple(pos),normal,identity)
  last=n
 return skin_cache[point]
frames=[(n,(float(n),)) for n in range(159)]+[(159,(0.,))];lower_clip=author_clip(lower,'dance',173,frames,deform)
bpy.context.scene.frame_set(82);bpy.context.view_layer.update();upper_skin=bind_uv_weights(bpy.data.objects['badnormals_final'],upper,82);upper_deform=binding(upper,82,upper_skin['weights'])
upper_keys=[(0,pose()),(12,pose(spine=(1,3,-3),reach=(2,1,3),swivel=-4,head=(0,-2,-2),weapon=(0,2,-3))),(40,pose(spine=(-2,2,4),reach=(8,3,11),swivel=-20,head=(0,-3,2),weapon=(1,4,-4))),(66,pose(spine=(-1,3,3),reach=(5,1,7),swivel=-12,head=(0,-2,2),weapon=(0,3,-3))),(80,pose(spine=(2,2,-4),reach=(7,-2,10),swivel=-18,head=(0,-3,-2),weapon=(-1,4,-4))),(106,pose(spine=(1,3,-3),reach=(5,1,7),swivel=-12,head=(0,-2,-2),weapon=(0,3,-3))),(120,pose(spine=(-2,2,4),reach=(8,3,11),swivel=-20,head=(0,-3,2),weapon=(1,4,-4))),(146,pose(spine=(-1,3,3),reach=(2,1,3),swivel=-4,head=(0,-2,2),weapon=(0,2,-3))),(159,pose())]
upper_clip=author_clip(upper,'dance',82,upper_keys,upper_deform)
def raw(m):return HEADER.pack(*m.header)+m.frames+m.tags+b''.join(s[1] for s in m.surfaces)
for part,model in (('upper',upper_clip),('lower',lower_clip)):(O/(part+'_dance.md3')).write_bytes(raw(model))
def framebytes(m,n):return m.tags[n*m.header[5]*112:(n+1)*m.header[5]*112]+b''.join(surface_sections(s)[3][n*s[0][5]*VERTEX.size:(n+1)*s[0][5]*VERTEX.size] for s in m.surfaces)
report={'status':'OFFLINE EXPORT; visual/runtime acceptance remains separate','rig_sha256':rigsha,'generator_sha256':hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),'generator_inputs_sha256':{name:hashlib.sha256((Path(__file__).parent/name).read_bytes()).hexdigest() for name in ('author_smarine_taunts.py','author_oa_taunt_model.py','rigged_md3.py','md3_blender_rig.py','prepare_hq_models.py','prepare_taunt_model.py','audit_md3_motion.py')},'blender':bpy.app.version_string,'original_mesh_sha256':source_mesh_sha256,'rig_visibility_correction':'Enable excluded view-layer collections in memory. EdgeSplit omitted only for correspondence diagnostics. Original rig unchanged.','source_lower_correspondence':'Pinned original rig frame174, native MD3 frame173; independently verified RMS0.015765 source units','frame_count':160,'interval_ms':25,'duration_ms':4000,'limb_length_max_error':limb_error,'boot_weight_adjustments':boot_adjustments,'foot_targets_have_contact_each_frame':all(c['at_least_one_native_sole_plane'] for c in contacts),'loop_endpoints_exact':{part:framebytes(m,0)==framebytes(m,159) for part,m in (('lower',lower_clip),('upper',upper_clip))},'contacts':contacts,'audit':{part:audit(stock,m,0,stock.header[4]) for part,stock,m in (('lower',lower,lower_clip),('upper',upper,upper_clip))},'offensive':'Approved V11 not regenerated or modified','hashes':{p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(O.glob('*.md3'))}}
assert hashlib.sha256(rig.read_bytes()).hexdigest()==rigsha;assert limb_error<.0001 and report['foot_targets_have_contact_each_frame'] and all(report['loop_endpoints_exact'].values())
require(all(a['mechanical_deformation']=='PASS' for a in report['audit'].values()),'Source-rigged clip exceeded original mesh deformation bounds')
legacy={name:author_clip(upper,name,82,choreography[name],upper_deform) for name in CLIPS if name!='dance'}
require(hashlib.sha256(raw(legacy['offensive'])).hexdigest()=='ce27c7a02d9b56abfcdfecadc89341a12b8b01c119be19dfc589360ce5751331','Approved SMarine V11 Offensive changed')
for name,clip in legacy.items():(O/('upper_'+name+'.md3')).write_bytes(raw(clip))
sole_rows=[]
for n in range(160):
 points=[tuple(v/64 for v in point[:3]) for surface in lower_clip.surfaces for point in VERTEX.iter_unpack(surface_sections(surface)[3][n*surface[0][5]*VERTEX.size:(n+1)*surface[0][5]*VERTEX.size])]
 sole_rows.append({side:min(p[2] for p in points if (p[1]>0 if side=='left' else p[1]<0)) for side in ('left','right')})
sole_errors={side:max(abs(row[side]-sole_rows[0][side]) for n,row in enumerate(sole_rows) if abs(contacts[n][side+'_offset'][2])<1e-7) for side in ('left','right')}
require(max(sole_errors.values())<=1/64,'Baked boot sole lost ground contact')
report.update(approved_v11_offensive_sha256=hashlib.sha256(raw(legacy['offensive'])).hexdigest(),provider='OpenArena',actual_planted_sole_error_units=sole_errors,references=['https://howcast.com/videos/499471-melbourne-shuffle-dance-basics-hip-hop-how-to/','Owner direction: calm military StepDance; fixed-length source joints and foot contacts'],provenance='Independently authored step/weight-transfer keys over original free OA rig; UVs/materials/topology and standard files preserved. No QL asset input.',next_step='Package with Python3.11+ tools/ova/package_smarine_stepdance.py; Blender3.6 Python3.10 performs authoring only.')
report['authored_inputs_sha256']={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(O.glob('*.md3'))}
(O/'AUTHORING.json').write_bytes((json.dumps(report,indent=2)+'\n').encode());assets.close();print(json.dumps({k:v for k,v in report.items() if k not in ('contacts','audit')},indent=2))
