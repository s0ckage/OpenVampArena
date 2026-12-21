# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline Grism/Sarge fist-palm Offensive and source-rigged Cabbage Patch.

Blender3.6.23: --background --factory-startup --disable-autoexec
--python-exit-code 2 --python author_grism_cabbage.py -- RIG OA_ASSETS OUTPUT
The three original LOD meshes and both native weapon stances are preserved.
Only existing MD3 companions are emitted. No QL input or runtime generation.
"""
from pathlib import Path
from argparse import ArgumentParser
import bpy,sys,json,hashlib,math
from mathutils import Matrix,Vector
sys.path.insert(0,str(Path(__file__).resolve().parent))
from md3_blender_rig import Assets
from rigged_md3 import bind_posed_uv_weights,solve_leg,translation,skin_pose,surface_constraints
from author_oa_taunt_model import VERTEX,TAG,author_clip,smooth
from prepare_hq_models import load_model,HEADER,require
from prepare_taunt_model import surface_sections,CLIPS
from audit_md3_motion import audit
import author_sarge_taunts as grism

STOCK_MESH_SHA256={'models/players/sarge/lower.md3': 'd287abbe8ab49440d7d8184d746d45015fcac8bf42560c38bf2cf451f06ff484', 'models/players/sarge/lower_1.md3': '0002d3eb64d32faacf056dfceece0435feb22f306fa63699aed7093fcb4cc0a3', 'models/players/sarge/lower_2.md3': '3e363dd33ee271872b448f7465bd77f6a7b03fc4110ab3c5bbaf1234bb642704', 'models/players/sarge/upper.md3': '4f6b98bd0613f90642eb4fedc38bd9e30db41a661368616df2035afe44635b29', 'models/players/sarge/upper_1.md3': 'fb681c91974337735dbcbae099f149d3f95e12ac297a7bcf306f564c9b4e9534', 'models/players/sarge/upper_2.md3': '92d5b9ac672e98d46fe4b68e513ff49ba67e1266c0b89cf422a19ad057b0b8ae'}

def author_lod(a,suffix,O,rig):
    O.mkdir()
    rigsha=hashlib.sha256(rig.read_bytes()).hexdigest()
    prefix='models/players/sarge/'
    lower=load_model(a.read(prefix+'lower'+suffix+'.md3'))
    upper=load_model(a.read(prefix+'upper'+suffix+'.md3'))
    primary_upper=load_model(a.read(prefix+'upper.md3'))
    bpy.context.scene.frame_set(172);bpy.context.view_layer.update()
    obj=bpy.data.objects['l_legs'+{'':'','_1':'.001','_2':'.002'}[suffix]]
    skin=bind_posed_uv_weights(obj,lower,171)
    joints={k:Vector(v['head']) for k,v in skin['joints'].items()}
    weights={tuple(p):w for p,w in skin['weights']}
    keys=[(0,(0,0,0),(0,0,0),(0,0,0)),(12,(0,2,-1),(0,0,0),(0,0,0)),(20,(0,2,-1.2),(0,0,0),(0,-1,1.5)),(28,(1,1,-.8),(0,0,0),(0,-2,0)),(44,(0,-2,-1.2),(0,0,0),(0,-2,0)),(52,(0,-2,-1.2),(0,1,1.5),(0,-2,0)),(60,(-1,-1,-.8),(0,2,0),(0,-2,0)),(76,(0,2,-1.2),(0,2,0),(0,-2,0)),(84,(0,2,-1.2),(0,2,0),(0,-1,1.5)),(92,(1,1,-.8),(0,2,0),(0,0,0)),(108,(0,-2,-1.2),(0,2,0),(0,0,0)),(116,(0,-2,-1.2),(0,1,1.5),(0,0,0)),(124,(-1,-1,-.8),(0,0,0),(0,0,0)),(140,(0,0,-.7),(0,0,0),(0,0,0)),(159,(0,0,0),(0,0,0),(0,0,0))]
    def sample(keys,n):
     for a,b in zip(keys,keys[1:]):
      if a[0]<=n<=b[0]:
       t=smooth((n-a[0])/(b[0]-a[0]));return [Vector(a[i]).lerp(Vector(b[i]),t) for i in range(1,len(a))]
     raise ValueError(n)
    transforms={};contacts=[];limberror=0
    for n in range(160):
     root,right,left=sample(keys,n);m={name:translation(root) for name in joints};m[b'tag_torso']=translation(root)
     for side,offset in (('R',right),('L',left)):
      hip,knee,ankle=[joints[side+'_'+name] for name in ('Thigh','Leg','Foot')];th,sh,fo=solve_leg(hip,knee,ankle,root,offset);m[side+'_Thigh']=th;m[side+'_Leg']=sh;m[side+'_Foot']=fo;posed=(th@hip,sh@knee,fo@ankle);rest=(hip,knee,ankle);limberror=max(limberror,*[abs((posed[i+1]-posed[i]).length-(rest[i+1]-rest[i]).length) for i in (0,1)])
     transforms[n]=m;contacts.append({'frame':n,'root':list(root),'R':list(right),'L':list(left)})
    # Solve planted sole contact through the existing leg joints, never shift
    # vertices or alter source weights. Compensate actual skinned sole motion.
    sole_height={side:min(p[2] for p in weights if (p[1]>0 if side=='R' else p[1]<0)) for side in ('R','L')};foot_adjustments=[]
    for n in range(160):
     root,right,left=sample(keys,n);offsets={'R':right.copy(),'L':left.copy()};planted={side:abs(v.z)<1e-7 for side,v in offsets.items()}
     for iteration in range(9):
      m={name:translation(root) for name in joints};m[b'tag_torso']=translation(root)
      for side,offset in offsets.items():
       hip,knee,ankle=[joints[side+'_'+name] for name in ('Thigh','Leg','Foot')];th,sh,fo=solve_leg(hip,knee,ankle,root,offset);m[side+'_Thigh']=th;m[side+'_Leg']=sh;m[side+'_Foot']=fo
       posed=(th@hip,sh@knee,fo@ankle);rest=(hip,knee,ankle);limberror=max(limberror,*[abs((posed[i+1]-posed[i]).length-(rest[i+1]-rest[i]).length) for i in (0,1)])
      minima={side:float('inf') for side in offsets}
      for xyz,row in weights.items():
       side='R' if xyz[1]>0 else 'L';p=Vector((0,0,0))
       for bone,t in row.items():p+=(m[bone]@Vector(xyz))*t
       minima[side]=min(minima[side],p.z)
      residuals={side:sole_height[side]-minima[side] for side in offsets if planted[side]}
      if all(abs(v)<.002 for v in residuals.values()):break
      for side,error in residuals.items():offsets[side].z+=max(-.3,min(.3,error))
     transforms[n]=m;foot_adjustments.append({'frame':n,'iterations':iteration+1,'sole_residual':residuals,'foot_z_adjustment':{side:offsets[side].z-(right.z if side=='R' else left.z) for side in offsets}})
    last=None;cache=None;I=Matrix.Identity(3)
    def deform(point,key,attachment=None):
     nonlocal last,cache
     n=round(key[0]);m=transforms[n]
     if attachment:return tuple(m[attachment]@Vector(point)),m[attachment].to_3x3(),I
     if n!=last:
      cache={}
      for xyz,w in weights.items():
       pos=Vector((0,0,0));normal=Matrix(((0,0,0),)*3)
       for b,t in w.items():pos+=(m[b]@Vector(xyz))*t;normal+=m[b].to_3x3()*t
       cache[xyz]=(tuple(pos),normal,I)
      last=n
     return cache[point]
    frames=[(n,(float(n),)) for n in range(159)]+[(159,(0.,))];low=author_clip(lower,'dance',171,frames,deform)
    # Explicit horizontal crank keys, coordinated torso lean, two calm circles.
    armkeys=[(0,(0,0,0,0,0,0,0)),(12,(1,0,0,1,0,3,0)),(28,(1,2.5,3,0,-2,4,-8)),(44,(1,0,0,-.5,2,3,0)),(60,(1,-2.5,-3,0,2,4,8)),(76,(1,0,0,1,-2,3,0)),(92,(1,2.5,3,0,-2,4,-8)),(108,(1,0,0,-.5,2,3,0)),(124,(1,-2.5,-3,0,2,4,8)),(140,(1,0,0,1,0,3,0)),(159,(0,0,0,0,0,0,0))]
    def body(values,arms,tags):
     n=round(values[0]);v=sample(armkeys,n)[0];amount,dx,dy,dz,roll,pitch,yaw=v
     lateral=(arms['R'][0]-arms['L'][0]);lateral.z=0;lateral.normalize();front=Vector((lateral.y,-lateral.x,0));nativeyaw=math.degrees(math.atan2(front.y,front.x));untwist=-nativeyaw*amount;chest=grism.rotate_at((0,0,2),(roll,pitch,yaw*1.4+untwist));mean=(arms['R'][0]+arms['L'][0])*.5;reach=min((x[1]-x[0]).length+(x[2]-x[1]).length for x in arms.values());center=mean+front*(reach*.78+dx*1.4)+lateral*(dy*1.6)+Vector((0,0,-3+dz));parts={}
     for side,sign in (('R',1),('L',-1)):
      shoulder=arms[side][0];wrist=center+lateral*(sign*3.2);contact=wrist+front*3+Vector((0,0,-.35));first,second,hand=grism.arm_to(arms[side],wrist,contact,amount,Vector((0,sign,-1)),tags['weapon_direction'] if side=='L' else None);plate=translation(shoulder)@I.to_quaternion().slerp(first.to_quaternion(),.55).to_matrix().to_4x4()@translation(-shoulder)
      parts.update({side+'_upper':chest@first,side+'_forearm':chest@second,side+'_hand':chest@second,side+'_plate':chest@plate})
     parts.update(chest=chest);parts[b'tag_head']=chest@grism.rotate_at(tags[b'tag_head'],(0,-pitch*.3,-yaw*.4-untwist));parts[b'tag_weapon']=parts['L_hand'];return parts
    reports={};exported={'lower_dance.md3':low}
    for bank,stand in enumerate((151,152)):
     w,_,_=grism.anatomy(upper,stand);_,arms,tags=grism.anatomy(primary_upper,stand)
     mobility={p:max((4*t*(1-t) for t in row.values()),default=0) for p,row in w.items()}
     faces,_=surface_constraints(upper,stand);adj={p:set() for p in w}
     for face in faces:
      for p in face:adj[p].update(q for q in face if q!=p)
     for _ in range(2):
      prior=mobility.copy()
      for p,row in w.items():
       if any(t>0 and bone.endswith(('_upper','_forearm')) for bone,t in row.items()):mobility[p]=max(prior[p],max((prior[q]*.6 for q in adj[p]),default=0))

     def offensive(values):
      m=grism.upper(values,arms,tags)
      for side in ('R','L'):
       fore=m[side+'_forearm'];hand=m[side+'_hand'];delta=(fore.to_3x3().transposed()@hand.to_3x3()).to_quaternion();angle=delta.angle;limit=math.radians(25)
       if angle>limit:
        rotation=fore.to_3x3()@I.to_quaternion().slerp(delta,limit/angle).to_matrix();wrist=arms[side][2];m[side+'_hand']=translation(fore@wrist)@rotation.to_4x4()@translation(-wrist)
      m[b'tag_weapon']=m['L_hand'];return m
     pose=skin_pose(upper,stand,w,lambda key:body(key,arms,tags),mobility,preserve_volume=True,joint_iterations=32);dance=author_clip(upper,'dance',stand,frames,pose);legacy=skin_pose(upper,stand,w,offensive,mobility,preserve_volume=True,joint_iterations=32);original_legacy=grism.binding(upper,stand)
     exported[f'upper_dance_{bank}.md3']=dance
     for name in CLIPS:
      if name=='dance':continue
      source='defensive' if name=='offensive' else name
      exported[f'upper_{name}_{bank}.md3']=author_clip(upper,name,stand,grism.KEYS[source],legacy if name=='offensive' else original_legacy)
     reports[str(bank)]={'dance':audit(upper,dance,0,upper.header[4]),'offensive':audit(upper,exported[f'upper_offensive_{bank}.md3'],0,upper.header[4]),'source_upper_binding':'Existing connected-shell arm binder, original topology/UV/materials; DQ with existing joint correction limited to adjacent soft tissue; armour and hands remain fixed' }
    def raw(m):return HEADER.pack(*m.header)+m.frames+m.tags+b''.join(s[1] for s in m.surfaces)
    for name,m in exported.items():(O/name).write_bytes(raw(m))
    sole=[]
    for n in range(160):
     points=[tuple(x/64 for x in row[:3]) for s in low.surfaces for row in VERTEX.iter_unpack(surface_sections(s)[3][n*s[0][5]*VERTEX.size:(n+1)*s[0][5]*VERTEX.size])];sole.append({side:min(p[2] for p in points if (p[1]>0 if side=='R' else p[1]<0)) for side in ('R','L')})
    errors={side:max(abs(s[side]-sole[0][side]) for n,s in enumerate(sole) if contacts[n][side][2]==0) for side in ('R','L')}
    report={'status':'OFFLINE EXPORT; runtime and visual qualification separate','provider':'OpenArena','model':'sarge','lod':suffix or 'primary','source_meshes_sha256':{part:hashlib.sha256(a.read(prefix+part+suffix+'.md3')).hexdigest() for part in ('upper','lower')},'rig_sha256':rigsha,'limb_length_max_error':limberror,'lower_audit':audit(lower,low,0,lower.header[4]),'upper_audits':reports,'contacts':contacts,'sole_error_units':errors,'joint_foot_contact_solve':foot_adjustments,'source_rig_unchanged':hashlib.sha256(rig.read_bytes()).hexdigest()==rigsha,'files':{name:hashlib.sha256(raw(m)).hexdigest() for name,m in exported.items()},'source_reference':'Private Howcast Cabbage Patch evaluated previously, independently authored horizontal arm crank, lateral weight transfer and small steps','offensive':'Existing own anatomical fist/palm strike reused as the visible Offensive; original standard and hidden legacy clips remain preserved'};report.update(generator_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),generator_inputs_sha256={name:hashlib.sha256((Path(__file__).parent/name).read_bytes()).hexdigest() for name in ('author_sarge_taunts.py','author_oa_taunt_model.py','rigged_md3.py','rigid_motion.py','md3_blender_rig.py','prepare_hq_models.py','prepare_taunt_model.py','audit_md3_motion.py')});(O/'AUTHORING.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps({'lod':suffix or 'primary','sole_error_units':errors,'upper_violations':{bank:{clip:v[clip]['violating_edge_frames'] for clip in ('offensive','dance')} for bank,v in reports.items()}}),flush=True);assert report['source_rig_unchanged'] and limberror<.0001

    assert report['lower_audit']['mechanical_deformation']=='PASS' and max(errors.values())<=1/64 and all(v[n]['mechanical_deformation']=='PASS' for v in reports.values() for n in ('dance','offensive')),'Private trial not accepted: inspect retained original bounds and contacts'

def main():
 parser=ArgumentParser(description=__doc__)
 parser.add_argument('rig',type=Path);parser.add_argument('assets',type=Path);parser.add_argument('output',type=Path)
 args=parser.parse_args(sys.argv[sys.argv.index('--')+1:])
 require(not args.output.exists(),'Use a fresh output directory')
 require(hashlib.sha256(args.rig.read_bytes()).hexdigest()==grism.RIG_SHA256,'Original Grism rig mismatch')
 assets=Assets('oa',args.assets.resolve())
 try:
  for name,expected in STOCK_MESH_SHA256.items():require(hashlib.sha256(assets.read(name)).hexdigest()==expected,'Unsupported original Grism mesh: '+name)
  bpy.ops.wm.open_mainfile(filepath=str(args.rig.resolve()),use_scripts=False)
  def include(layer):
   layer.exclude=False;layer.hide_viewport=False
   for child in layer.children:include(child)
  include(bpy.context.view_layer.layer_collection)
  for c in bpy.data.collections:c.hide_viewport=False
  for o in bpy.context.scene.objects:o.hide_viewport=False;o.hide_set(False)
  args.output.mkdir(parents=True)
  for suffix in ('','_1','_2'):author_lod(assets,suffix,args.output/(suffix or 'primary'),args.rig.resolve())
 finally:assets.close()

if __name__=='__main__':main()
