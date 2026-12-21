# SPDX-License-Identifier: GPL-2.0-or-later
"""Articulated recipes for the existing private local QL cache preparer.

No model/rig data is shipped. Every source read remains inside the user's
selected local installation and every resulting mesh remains cache-private.
"""
from hashlib import sha256
from author_oa_taunt_model import author_clip,clip_interval
from prepare_hq_models import HEADER,load_model,read_entry,require
from prepare_taunt_model import CLIPS,compile_clips
from prepare_local_hq import generate
from md3_articulation import read_character,infer_keel_rig,transfer_source_stance,export_clip
from taunt_choreography import shuffle
from approved_articulated_motion import (fitted_keel, approved_offensive, approved_gauntlet,
                                  match_lod_wrist, relax_sparse_wrist, audit_approved_attachments)
from rigid_motion import length, sub
from audit_md3_motion import audit

LOCAL_INPUTS=('author_local_articulated.py','md3_articulation.py','md3_motion_bind.py','rigid_motion.py','taunt_choreography.py','audit_md3_motion.py','approved_articulated_motion.py','articulated_offensive_motion.py','ARTICULATED_MOTION_PROVENANCE.md')

def raw_model(model):return HEADER.pack(*model.header)+model.frames+model.tags+b''.join(s[1] for s in model.surfaces)

def throat_front(character,joints):
 neck=joints['neck'];points=[character.points[i] for part in character.parts[1:] for row in part.indices for i in row if abs(character.points[i][2]-neck[2])<2 and abs(character.points[i][1]-neck[1])<4]
 require(points,'Cannot locate original throat/collar region')
 return max(p[0] for p in points)+.7

def taunt_manifest(ranges):
 text='OVA_TAUNT_7\n'+''.join(f"{name} {ranges[name]['first']} {ranges[name]['count']} {25 if name=='dance' else clip_interval(ranges[name]['count'])}\n" for name in CLIPS)
 require(len(text.encode('ascii'))<256,'Local taunt manifest exceeds runtime bounds')
 return text

def bake_keel(source,model,recipe):
 require(model=='keel','Unsupported articulated local recipe')
 prefix='models/players/keel/';cache='ova/ql/taunts/keel/';members=[];report={};primary_joints=None
 for suffix,expected in recipe.STOCK_DIGESTS.items():
  try:
   upper_entry=source.getinfo(prefix+'upper'+suffix+'.md3');original=read_entry(source,upper_entry)
   require(sha256(original).hexdigest()==expected,'Unsupported installed Keel source '+suffix)
   canonical,armed,joints,bindings,armed_joints,armed_bindings,fit,stance=fitted_keel(source,suffix)
   if not suffix:
    primary_joints=(armed_joints,joints)
    primary_stance=fit['stance_rotations']
    references=((armed,armed_bindings),(canonical,bindings))
   require(primary_joints is not None,'Primary local recipe must precede reduced LODs')
   banks=[];lower_clip=None;mechanical=[]
   for bank,(character,local_joints,skin) in enumerate(((armed,armed_joints,armed_bindings),(canonical,joints,bindings))):
    # All original LODs share the primary choreography/joint transforms, so
    # their attachments and visible movement cannot diverge at a LOD switch.
    posed_joints=primary_joints[bank]
    if suffix:
     skin,correspondence=match_lod_wrist(character,skin,*references[bank])
     fit.setdefault('wrist_correspondence',{})[str(bank)]=correspondence
    if suffix=='_2':
     passes=2 if bank==0 else 1
     for _ in range(passes):skin,relaxation=relax_sparse_wrist(character,skin)
     fit.setdefault('sparse_wrist_relaxation',{})[str(bank)]={**relaxation,'passes':passes}
    authored={}
    offensive=list(approved_offensive(primary_joints[0]) if bank==0 else
                   approved_gauntlet(primary_joints[0],primary_joints[1],primary_stance))
    dance=[]
    for n in range(160):
     pose=shuffle(posed_joints,n/160);pose['lradial']=pose['lforearm'];dance.append(pose)
    for name,poses,paired in (('offensive',offensive,False),('dance',dance,True)):
     if name=='offensive':
      joint_check=audit_approved_attachments(posed_joints,poses)
      mechanical.append({'bank':bank,'clip':name,'part':'joint_attachments','maximum_edge_error':0.,'joint_audit':joint_check})
     clips=export_clip(character,skin,poses,name,torso_in_lower=paired);authored[name]=clips['upper']
     for part in character.parts[:2]:
      detail=audit(part.model,clips[part.name],*fit['original_frame_ranges'][part.name]);require(detail['mechanical_deformation']=='PASS','Excessive mesh deformation in Keel '+suffix+' '+name+' '+part.name)
      mechanical.append({'bank':bank,'clip':name,'part':part.name,'maximum_edge_error':detail['max_edge_error_outside_original_range']})
     if name=='dance':
      current=raw_model(clips['lower'])
      if lower_clip is None:lower_clip=current
      else:require(current==lower_clip,'Weapon stances disagree on shared Dance legs')
    clips=[]
    for name in CLIPS:
     # Keep old unexposed replay IDs available; the three visible choices
     # remain Standard/Offensive/Dance with their existing wire IDs.
     clips.append(authored[name] if name in authored else author_clip(character.parts[1].model,name,character.parts[1].frame,recipe.KEYS[name],recipe.pose))
    banks.append(clips)
   compiled,ranges=compile_clips(canonical.parts[1].model,banks[0],gauntlet_clips=banks[1]);lower_entry=source.getinfo(prefix+'lower'+suffix+'.md3')
  except (KeyError,ValueError) as error:
   if not suffix:raise
   report[suffix]={'fallback':str(error)};continue
  def binding(entry):return f'ova-taunt-v1:{entry.CRC:08x}:{entry.file_size}'.encode('ascii')
  members.extend(((cache+'upper_taunt'+suffix+'.md3',compiled,binding(upper_entry)),(cache+'lower_dance'+suffix+'.md3',lower_clip,binding(lower_entry))))
  if not suffix:
   for part,payload,entry in (('upper_taunt',compiled,upper_entry),('lower_dance',lower_clip,lower_entry)):
    _,hq=generate(payload);members.append((cache+part+'_hq.md3',hq,binding(entry)))
   manifest=taunt_manifest(ranges)
   members.append((cache+'upper_taunt.cfg',manifest.encode('ascii'),binding(upper_entry)))
  report[suffix or 'primary']={'stock_sha256':expected,'compiled_sha256':sha256(compiled).hexdigest(),'clips':ranges,'shared_lower_frames':160,'mechanical':mechanical,'source_fit':fit,'stance':stance,'motion_revision':'owner-approved-neutral-20261120','quality':'technical export; all-LOD visual/runtime qualification separate'}
 return report,members
