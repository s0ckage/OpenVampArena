# SPDX-License-Identifier: GPL-2.0-or-later
"""Source-fitted articulated MD3 preparation inside the existing local cache.

All original geometry, observations, inferred joints and weights are local
inputs/results. This module embeds no proprietary source rig or vertex data.
"""
from dataclasses import dataclass
import math,re
from author_oa_taunt_model import VERTEX,TAG,FRAME,decode_normal,encode_normal,compose_surface
from prepare_hq_models import HEADER,load_model,read_entry,require
from prepare_taunt_model import surface_sections,validate_clip_frames
from md3_motion_bind import rigid_groups,solve_pivot,fit_skin_weights,propagate_skin_weights,rigid_component_bindings,trusted_rigid_anchors
from rigid_motion import *

@dataclass
class Part:
 name:str
 model:object
 frame:int
 world:tuple
 indices:list
 normals:list

@dataclass
class Character:
 points:dict
 parts:list
 faces:dict
 rows:list

def tag_transform(model,frame,name):
 require(0<=frame<model.header[4],"Source tag frame outside model")
 start=frame*model.header[5]*TAG.size
 for tag in TAG.iter_unpack(model.tags[start:start+model.header[5]*TAG.size]):
  if tag[0].split(b'\0',1)[0].decode('ascii')==name:
   axes=tag[4:];return tuple(tuple(axes[c*3+r] for c in range(3)) for r in range(3)),tuple(tag[1:4])
 raise ValueError("Missing source tag "+name)

def read_character(source,name,suffix='',*,stance=12):
 require(re.fullmatch(r'[a-z0-9_-]{1,24}',name) and suffix in ('','_1','_2'),"Invalid character source")
 prefix='models/players/'+name+'/'
 info=source.getinfo(prefix+'animation.cfg');require(0<info.file_size<20000,"Invalid animation table size")
 text=re.sub(r'/\*.*?\*/|//[^\r\n]*','',source.read(info).decode('ascii'),flags=re.S);rows=[]
 for line in text.splitlines():
  fields=line.split()
  if fields and re.fullmatch(r'[0-9]+',fields[0]):
   require(len(fields)==4,"Invalid animation table row")
   row=tuple(float(v) for v in fields);require(all(math.isfinite(v) for v in row),"Invalid animation table value");rows.append(row)
 require(len(rows)>=25,"Incomplete character animation table")
 models={part:load_model(read_entry(source,source.getinfo(prefix+part+suffix+'.md3'))) for part in ('lower','upper','head')}
 require(stance in (11,12),"Unsupported source stance")
 lower_frame=int(rows[22][0]-rows[13][0]+rows[6][0]);upper_frame=int(rows[stance][0])
 torso=tag_transform(models['lower'],lower_frame,'tag_torso');head=compose(torso,tag_transform(models['upper'],upper_frame,'tag_head'))
 points={};lookup={};parts=[];faces={}
 for name,frame,world in (('lower',lower_frame,REST),('upper',upper_frame,torso),('head',0,head)):
  model=models[name];require(0<=frame<model.header[4],"Source rest frame outside model");mapping=[];normals=[];triangles=[]
  for surface in model.surfaces:
   _,_,_,stream,original_faces=surface_sections(surface);stride=surface[0][5]*VERTEX.size;indices=[];surface_normals=[]
   for x,y,z,n in VERTEX.iter_unpack(stream[frame*stride:(frame+1)*stride]):
    point=apply(world,(x/64,y/64,z/64));key=tuple(round(v,6) for v in point)
    if key not in lookup:lookup[key]=len(points);points[lookup[key]]=point
    indices.append(lookup[key]);surface_normals.append(mv(world[0],decode_normal(n)))
   mapping.append(indices);normals.append(surface_normals)
   # Collapsed source triangles remain in the exported MD3; they cannot
   # supply an articulation observation or a topological skin edge.
   triangles.extend(mapped for face in original_faces if len(set(mapped:=tuple(indices[i] for i in reversed(face))))==3)
  parts.append(Part(name,model,frame,world,mapping,normals));faces[name]=triangles
 require(len(points)<=8192,"Character exceeds local rig budget")
 return Character(points,parts,faces,rows)

def center(points):
 require(points,"No anatomical observations")
 return tuple(sum(values)/len(points) for values in zip(*points))

def components(indices,faces):
 adjacency={i:set() for i in indices}
 for face in faces:
  for i in face:adjacency[i].update(j for j in face if j!=i)
 pending=set(indices)
 while pending:
  result={pending.pop()};queue=list(result)
  while queue:
   for other in adjacency[queue.pop()]&pending:pending.remove(other);result.add(other);queue.append(other)
  yield result

def fit_observations(character,part):
 indices={i for row in part.indices for i in row};rest={i:character.points[i] for i in indices};rows=character.rows
 if part.name=='upper':first,last=int(rows[6][0]),int(rows[12][0]+abs(rows[12][1]));parent_name='tag_head'
 else:
  offset=int(rows[13][0]-rows[6][0]);first,last=int(rows[13][0])-offset,int(rows[24][0]+abs(rows[24][1]))-offset;parent_name='tag_torso'
 require(0<=first<last<=part.model.header[4],"Invalid alive-motion observation range")
 frames=range(first,last,max(1,(last-first)//40));samples=[]
 for frame in frames:
  points={}
  for surface,mapping in zip(part.model.surfaces,part.indices):
   stream=surface_sections(surface)[3];stride=len(mapping)*VERTEX.size
   for i,vertex in zip(mapping,VERTEX.iter_unpack(stream[frame*stride:(frame+1)*stride])):points[i]=apply(part.world,tuple(v/64 for v in vertex[:3]))
  samples.append(points)
 groups=rigid_groups(rest,samples,character.faces[part.name])
 require(2<=len(groups)<=16,"Unsupported number of articulated source groups")
 for group in groups:group['center']=center([rest[i] for i in group['vertices']])
 base=compose(part.world,tag_transform(part.model,part.frame,parent_name));parent=[]
 for frame in frames:parent.append(compose(compose(part.world,tag_transform(part.model,frame,parent_name)),inverse(base)))
 # Tag motion is an independent observation of the parent, not a rig asset.
 observed=[*groups,{'vertices':set(),'center':base[1],'transforms':parent}]
 weights,errors=fit_skin_weights(rest,samples,observed)
 return {'part':part.name,'indices':indices,'rest':rest,'groups':groups,'parent':base,'weights':weights,'errors':errors,'frames':[first,last],'frame_ids':list(frames)}

def infer_keel_rig(character):
 """Infer the supported Keel source locally, with explicit fit diagnostics.

 Rigid armour observations override geometric elbow-plane classification.
 No private observed coordinates are stored in distributable definitions.
 """
 lower,upper,head=character.parts;fits={p.name:fit_observations(character,p) for p in (lower,upper)};j={};mapping={};decisions=[]
 up=fits['upper'];groups=up['groups'];neck=up['parent'][1];j['neck']=neck;j['head']=add(neck,(0,0,7))
 candidates=[i for i,g in enumerate(groups) if g['center'][2]<=neck[2]+1]
 torso=min(candidates,key=lambda i:abs(groups[i]['center'][1]-neck[1]));mapping['upper']={torso:'spine',len(groups):'head'}
 def pivot(fit,a,b):
  groups=fit['groups'];point,residual,rank=solve_pivot(groups[a]['transforms'],groups[b]['transforms'],center([groups[a]['center'],groups[b]['center']]))
  require(residual<.15 and rank>=2,"Source limb joint is not reliably observed")
  decisions.append({'part':fit['part'],'joint_groups':[a,b],'residual':residual,'rank':rank})
  return point
 arm_groups={}
 for side,sign in (('l',1),('r',-1)):
  pair=[i for i in candidates if i!=torso and sign*(groups[i]['center'][1]-groups[torso]['center'][1])>2]
  require(len(pair)==2,"Unsupported arm source grouping")
  proximal,distal=sorted(pair,key=lambda i:groups[i]['center'][2],reverse=True);arm_groups[side]=(proximal,distal)
  mapping['upper'].update({proximal:side+'upperarm',distal:side+'forearm'})
  elbow=pivot(up,proximal,distal);j[side+'elbow']=elbow
  points=[character.points[i] for i in groups[proximal]['vertices'] if character.points[i][2]>elbow[2]+6]
  require(len(points)>=3,"No observed proximal shoulder armour")
  j[side+'shoulder']=center(points)
  direction=unit(sub(groups[distal]['center'],elbow));points=sorted((character.points[i] for i in groups[distal]['vertices']),key=lambda p:dot(sub(p,elbow),direction),reverse=True)
  wrist=center(points[:3]);j[side+'wrist']=wrist
  points=[character.points[i] for i in up['indices'] if sum(w for group,w in up['weights'][i].items() if mapping['upper'].get(group,'').startswith(side))>.5 and dot(sub(character.points[i],wrist),direction)>0]
  require(len(points)>=3,"No observed distal hand region")
  points.sort(key=lambda p:dot(sub(p,elbow),direction),reverse=True);j[side+'finger']=center(points[:3])
 for i,g in enumerate(groups):
  if i not in mapping['upper']:
   require(g['center'][2]>neck[2],"Unclassified original upper-body region");mapping['upper'][i]='head'
 j['chest']=center([j['lshoulder'],j['rshoulder']])
 lo=fits['lower'];groups=lo['groups']
 # The pelvis is the source group nearest the observed torso attachment axis.
 root=min(range(len(groups)),key=lambda i:abs(groups[i]['center'][1]-lo['parent'][1][1])+abs(groups[i]['center'][0]-lo['parent'][1][0]))
 mapping['lower']={root:'pelvis',len(groups):'pelvis'};leg_groups={}
 for side,sign in (('l',1),('r',-1)):
  group_ids=[i for i in range(len(groups)) if i!=root and sign*(groups[i]['center'][1]-groups[root]['center'][1])>1]
  group_ids.sort(key=lambda i:groups[i]['center'][2],reverse=True);require(3<=len(group_ids)<=4,"Unsupported leg source grouping")
  thigh,shin=group_ids[:2]
  def ankle_error(i):return solve_pivot(groups[shin]['transforms'],groups[i]['transforms'],center([groups[shin]['center'],groups[i]['center']]))[1]
  foot=min(group_ids[2:],key=ankle_error);toe=next((i for i in group_ids[2:] if i!=foot),None)
  leg_groups[side]=(thigh,shin,foot)
  mapping['lower'].update({i:side+('thigh' if i==thigh else 'shin' if i==shin else 'foot') for i in group_ids})
  j[side+'hip']=pivot(lo,root,thigh);j[side+'knee']=pivot(lo,thigh,shin);j[side+'ankle']=pivot(lo,shin,foot)
  j[side+'toe']=pivot(lo,foot,toe) if toe is not None else groups[foot]['center']
 require(len(mapping['lower'])==len(groups)+1,"Unclassified lower-body source region")
 j['pelvis']=center([j['lhip'],j['rhip']]);j['spine']=lo['parent'][1]
 bindings={}
 for name,fit in fits.items():
  for i,weights in fit['weights'].items():
   row={}
   for group,w in weights.items():
    bone=mapping[name][group];row[bone]=row.get(bone,0)+w
   bindings[i]=row
 for row in head.indices:
  for i in row:bindings[i]={'head':1.}
 # Source gait can correlate two limbs enough to fit a wrong two-bone pair
 # at an unobserved knee seam. Keep original rigid leg regions fixed and
 # diffuse only along actual lower-mesh edges, just as for the upper body.
 leg_anchors={}
 for group,bone in mapping['lower'].items():
  if group==len(lo['groups']):continue
  for i in lo['groups'][group]['vertices']:leg_anchors.setdefault(i,set()).add(bone)
 leg_anchors={i:{bone:1/len(bones) for bone in bones} for i,bones in leg_anchors.items()}
 # Thin original armour triangles need not seed a rigid source group. A
 # trajectory fit that already follows one anatomical bone within source
 # quantization is equally strong evidence and must not be smoothed away.
 leg_anchors.update(trusted_rigid_anchors({i:bindings[i] for i in lo['indices']},lo['errors']))
 leg_weights,leg_propagation=propagate_skin_weights(lo['rest'],character.faces['lower'],leg_anchors,prior={i:bindings[i] for i in lo['indices']})
 bindings.update(leg_weights)
 rigid_legs,leg_shells=rigid_component_bindings(lo['rest'],character.faces['lower'],[g['vertices'] for g in lo['groups']],[mapping['lower'][i] for i in range(len(lo['groups']))]);bindings.update(rigid_legs)
 groups=up['groups'];anchors={}
 for group,bone in mapping['upper'].items():
  if group==len(groups):continue
  for i in groups[group]['vertices']:
   assigned=bone
   if bone.endswith('upperarm'):
    side=bone[0];axis=unit(sub(j[side+'wrist'],j[side+'elbow']));point=character.points[i]
    along=dot(sub(point,j[side+'elbow']),axis);beyond=dot(sub(point,j[side+'wrist']),axis)
    if beyond>.5:assigned=side+'hand'
    elif along>2:assigned=side+'forearm'
    elif along>=-2:continue
   anchors.setdefault(i,set()).add(assigned)
 anchors={i:{bone:1/len(bones) for bone in bones} for i,bones in anchors.items()}
 # Locate the actual distal hand locally. Establish the original torso/arm
 # skin first, then change only the wrist region; otherwise a new hand anchor
 # can diffuse backwards through the entire connected elbow/hand skin strip.
 hand_axis=unit(sub(j['lwrist'],j['lelbow']));hand_anchors=set();wrist_region=set()
 for i in up['indices']:
  point=character.points[i];mass=sum(w for bone,w in bindings[i].items() if bone.startswith('l'))
  distance=dot(sub(point,j['lwrist']),hand_axis)
  if mass>.8 and distance>=-2 and length(sub(point,j['lwrist']))<2*length(sub(j['lfinger'],j['lwrist'])):
   wrist_region.add(i)
   if distance>.5:hand_anchors.add(i)
 require(len(hand_anchors)>=3,"No reliable distal pointing-hand region")
 decisions.append({'part':'upper','left_hand_anchors':len(hand_anchors),'binding':'local distal hand and bounded wrist seam; upstream original arm skin retained'})
 # Keel has two small independent shoulder-padding components (12 original,
 # 9/6 vertices in its original reduced LODs). Their
 # consistently shared rigid blend is an explicit anatomical authoring choice.
 for island in components(up['indices'],character.faces['upper']):
  if island&anchors.keys():continue
  midpoint=center([character.points[i] for i in island]);side='l' if midpoint[1]>0 else 'r'
  # Reduced original LODs have a small neck-cap component without enough
  # nondegenerate triangles to recover its own rigid group. It is located
  # around the observed tag_head joint, not around either arm.
  if len(island)<=16 and math.hypot(midpoint[0]-j['neck'][0],midpoint[1]-j['neck'][1])<3 and -2<midpoint[2]-j['neck'][2]<5:
   for i in island:anchors[i]={'head':1.}
   decisions.append({'part':'upper','neck_cap_vertices':len(island),'binding':'rigid neck cap at observed tag_head; authored anatomical choice'})
   continue
  require(len(island) in (6,9,12) and abs(midpoint[2]-j[side+'shoulder'][2])<8 and abs(midpoint[0]-j['neck'][0])<8 and min(j['neck'][1],j[side+'shoulder'][1])-1<=midpoint[1]<=max(j['neck'][1],j[side+'shoulder'][1])+1,"Unclassified disconnected upper-body component")
  arm=sum(sum(w for bone,w in bindings[i].items() if bone.startswith(side)) for i in island)/len(island)
  for i in island:anchors[i]={side+'upperarm':arm,'spine':1-arm}
  decisions.append({'part':'upper','padding_vertices':len(island),'binding':'rigid shoulder-padding blend; authored choice'})
 solved,propagation=propagate_skin_weights(up['rest'],character.faces['upper'],anchors,prior={i:bindings[i] for i in up['indices']})
 bindings.update(solved)
 # Preserve original fully observed armour shells as whole rigid surfaces.
 rigid,shells=rigid_component_bindings(up['rest'],character.faces['upper'],[g['vertices'] for g in up['groups']],[mapping['upper'][i] for i in range(len(up['groups']))])
 bindings.update(rigid)
 wrist_fixed={i:bindings[i].copy() for i in up['indices']-wrist_region}
 wrist_fixed.update({i:{'lhand':1.} for i in hand_anchors})
 wrist_skin,wrist_propagation=propagate_skin_weights(up['rest'],character.faces['upper'],wrist_fixed,prior={i:bindings[i] for i in up['indices']})
 bindings.update(wrist_skin)
 for shell in shells:
  if set(shell['vertices'])&hand_anchors and all(dot(sub(character.points[i],j['lwrist']),hand_axis)>-.5 for i in shell['vertices']):
   for i in shell['vertices']:rigid[i]={'lhand':1.}
 bindings.update(rigid)
 decisions.append({'part':'upper','wrist_seam':wrist_propagation,'frozen_upstream_vertices':len(up['indices']-wrist_region)})
 return j,bindings,{'fit_decisions':decisions,'rigid_shells':len(shells),'rigid_leg_shells':len(leg_shells),'leg_propagation':leg_propagation,'source_group_bones':mapping,'propagation':propagation,'source_groups':{name:len(fit['groups']) for name,fit in fits.items()},'original_frame_ranges':{name:fit['frames'] for name,fit in fits.items()},'quality':'mechanical source fit; visual approval is separate'}


def export_clip(character,bindings,poses,label,*,torso_in_lower=True,head_gaze=False):
 """Export rigid-skinned local frames with original MD3 topology and tags.

 Upper-only gestures bake chest/head movement into the upper companion, so
 native moving legs retain the same upper-body gesture. A full-body Dance
 instead carries the chest transform in the paired lower attachment.
 Optional head_gaze retimes only the head around its original neck tag using
 the shared45-frame slow-rise profile; supplied input poses are not mutated.
 """
 require(type(head_gaze) is bool,"Invalid head-gaze export option")
 require(re.fullmatch(r'[a-z0-9_-]{1,15}',label),"Invalid clip label")
 require(set(bindings)==set(character.points),"Incomplete local character binding")
 lower,upper,head=character.parts;output={part.name:{'frames':[],'tags':[],'streams':[[] for _ in part.model.surfaces]} for part in (lower,upper)}
 count=0
 for transforms in poses:
  count+=1;require(count<=1024,"Clip exceeds MD3 frame budget")
  if head_gaze:
   from taunt_choreography import head_gaze_pose
   transforms=dict(transforms)
   transforms['head']=head_gaze_pose(transforms['spine'],head.world[0],head.world[1],count-1)
  torso=compose(transforms['spine'],upper.world) if torso_in_lower else upper.world
  head_world=compose(transforms['head'],head.world);skin={};cache={}
  for i,point in character.points.items():
   key=tuple(sorted(bindings[i].items()))
   if key not in cache:cache[key]=blend_transforms(transforms,bindings[i])
   skin[i]=cache[key]
  for part in (lower,upper):
   data=output[part.name];local=inverse(torso) if part.name=='upper' else REST;positions=[]
   for surface,mapping,normals,stream in zip(part.model.surfaces,part.indices,part.normals,data['streams']):
    raw=bytearray()
    for i,normal in zip(mapping,normals):
     point=apply(local,apply(skin[i],character.points[i]));require(all(math.isfinite(v) and -511<=v<=511 for v in point),"Authored point exceeds MD3 bounds")
     encoded=tuple(round(v*64) for v in point);positions.append(tuple(v/64 for v in encoded))
     normal=unit(mv(local[0],mv(skin[i][0],normal)));raw.extend(VERTEX.pack(*encoded,encode_normal(normal)))
    stream.append(bytes(raw))
   require(positions,"No geometry for articulated part")
   lo=tuple(min(p[i] for p in positions) for i in range(3));hi=tuple(max(p[i] for p in positions) for i in range(3))
   data['frames'].append(FRAME.pack(*lo,*hi,0,0,0,max(math.hypot(*p) for p in positions),label.encode('ascii')))
   start=part.frame*part.model.header[5]*TAG.size
   for tag in TAG.iter_unpack(part.model.tags[start:start+part.model.header[5]*TAG.size]):
    name=tag[0].split(b'\0',1)[0]
    if name==b'tag_torso':world=torso
    elif name==b'tag_head':world=head_world
    else:
     axes=tag[4:];original=tuple(tuple(axes[c*3+r] for c in range(3)) for r in range(3)),tag[1:4]
     world=compose(transforms['rhand'] if name==b'tag_weapon' else transforms['spine'],compose(part.world,original))
    rotation,position=compose(local,world);data['tags'].append(TAG.pack(tag[0],*position,*(rotation[r][c] for c in range(3) for r in range(3))))
 require(count>=2,"Too few authored frames")
 require(not head_gaze or count==45,"Head-gaze profile requires45frames")
 models={}
 for part in (lower,upper):
  data=output[part.name];frames=b''.join(data['frames']);tags=b''.join(data['tags']);surfaces=b''.join(compose_surface(surface,rows) for surface,rows in zip(part.model.surfaces,data['streams']))
  h=list(part.model.header);h[4]=count;h[8]=HEADER.size;h[9]=h[8]+len(frames);h[10]=h[9]+len(tags);h[11]=h[10]+len(surfaces)
  model=load_model(HEADER.pack(*h)+frames+tags+surfaces);validate_clip_frames(model,label);models[part.name]=model
 return models


def transfer_source_stance(canonical,target,joints,bindings,report):
 """Carry a locally fitted anatomical rig to another original weapon stance.

 Correspondence uses original surface/vertex indices. Source observations
 supply the pose change; no proprietary rig coordinates are shipped. The
 target's original geometry is the neutral rest, not a vertex crossfade.
 """
 require([p.name for p in canonical.parts]==[p.name for p in target.parts],"Mismatched stance parts")
 fit=fit_observations(canonical,canonical.parts[1]);frame=target.parts[1].frame
 require(frame in fit['frame_ids'],"Target stance not covered by original observations")
 sample=fit['frame_ids'].index(frame);by_bone={bone:fit['groups'][int(group)]['transforms'][sample] for group,bone in report['source_group_bones']['upper'].items() if int(group)<len(fit['groups'])}
 new={name:point for name,point in joints.items()}
 for side in ('l','r'):
  for joint,bone in (('shoulder','upperarm'),('elbow','upperarm'),('wrist','forearm'),('finger','upperarm')):
   new[side+joint]=apply(by_bone[side+bone],joints[side+joint])
  other=apply(by_bone[side+'forearm'],joints[side+'elbow'])
  require(length(sub(other,new[side+'elbow']))<.2,"Original stance has an inconsistent elbow")
  new[side+'elbow']=scale(add(new[side+'elbow'],other),.5)
 head_change=compose(target.parts[2].world,inverse(canonical.parts[2].world))
 for joint in ('neck','head'):new[joint]=apply(head_change,joints[joint])
 new['chest']=center([new['lshoulder'],new['rshoulder']])
 rows={}
 for a,b in zip(canonical.parts,target.parts):
  require(len(a.indices)==len(b.indices),"Stance surface mismatch")
  for left,right in zip(a.indices,b.indices):
   require(len(left)==len(right),"Stance vertex mismatch")
   for i,j in zip(left,right):rows.setdefault(j,[]).append(bindings[i])
 new_bindings={}
 for i,observed in rows.items():
  bones={bone for row in observed for bone in row};new_bindings[i]={bone:sum(row.get(bone,0) for row in observed)/len(observed) for bone in bones}
 require(set(new_bindings)==set(target.points),"Incomplete stance binding")
 return new,new_bindings,{'canonical_upper_frame':canonical.parts[1].frame,'target_upper_frame':frame,'method':'original indexed geometry and observed rigid transforms; no vertex crossfade'}
