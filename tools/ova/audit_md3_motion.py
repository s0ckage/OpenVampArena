#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Mechanical deformation checks for offline MD3 animation companions.

This does not approve choreography, anatomy, intersections or game playback.
It checks original topology/material preservation and excessive edge changes
against an explicitly selected original animation range.
"""
from argparse import ArgumentParser
import json,math
from pathlib import Path
from zipfile import ZipFile
from author_oa_taunt_model import VERTEX
from prepare_hq_models import load_model,require
from prepare_taunt_model import surface_sections,tag_names,validate_clip_frames


def points(stream,stride,frame):
 return [tuple(v/64 for v in value[:3]) for value in VERTEX.iter_unpack(stream[frame*stride:(frame+1)*stride])]


def audit(source,candidate,first,last,*,absolute=.5,relative=.2):
 require(0<=first<last<=source.header[4],"Invalid original animation range")
 require(0<=absolute<=10 and 0<=relative<=1,"Invalid deformation threshold")
 require(len(source.surfaces)==len(candidate.surfaces),"Companion changed surface count")
 require(tag_names(source)==tag_names(candidate),"Companion changed tag names/order")
 validate_clip_frames(candidate,"authored")
 violations=[];worst=0.;count=0;badframes=set()
 for number,(original,posed) in enumerate(zip(source.surfaces,candidate.surfaces)):
  a,b=surface_sections(original),surface_sections(posed)
  require(a[:3]==b[:3] and a[4]==b[4],"Companion changed topology, UVs or materials")
  stride=original[0][5]*VERTEX.size
  edges=sorted({tuple(sorted((x,y))) for face in a[4] for x,y in zip(face,(*face[1:],face[0]))})
  bounds={edge:[math.inf,0.] for edge in edges}
  for frame in range(first,last):
   xyz=points(a[3],stride,frame)
   for edge in edges:
    distance=math.dist(xyz[edge[0]],xyz[edge[1]]);limits=bounds[edge];limits[0]=min(limits[0],distance);limits[1]=max(limits[1],distance)
  for frame in range(candidate.header[4]):
   xyz=points(b[3],stride,frame)
   for edge in edges:
    distance=math.dist(xyz[edge[0]],xyz[edge[1]]);lo,hi=bounds[edge];error=max(lo-distance,distance-hi,0.);worst=max(worst,error)
    if error>max(absolute,hi*relative):
     count+=1;badframes.add(frame)
     row={"surface":number,"frame":frame,"edge":edge,"length":distance,"original_range":[lo,hi],"outside_by":error}
     if len(violations)<12 or error>violations[-1]["outside_by"]:
      violations=sorted([*violations,row],key=lambda row:row["outside_by"],reverse=True)[:12]
 return {"original_frames":[first,last],"authored_frames":candidate.header[4],"max_edge_error_outside_original_range":worst,
         "violating_edge_frames":count,"frames_with_violations":len(badframes),"worst":violations,
         "topology_uv_materials":"PASS","mechanical_deformation":"FAIL" if count else "PASS",
         "visual_quality":"UNTESTED - requires visual and runtime review"}


def audit_humanoid_joints(joints,poses,*,point_frames=(),stationary_feet=False,robotic=False,point_wrist_degrees=0.,max_wrist_deviation_degrees=0.):
 """Shared offline humanoid/robot joint checks; never visual approval.

 A ball shoulder may turn freely, elbow bending stays in its carried hinge
 plane, forearm pronation is a separate axis, and the wrist has no artificial
 axial swivel. These are authoring constraints, not clinical ROM limits.
 """
 from rigid_motion import unit,sub,cross,dot,length,apply,mv,mm,transpose,matrixq,qaxis,qmatrix
 poses=list(poses);require(1<=len(poses)<=1024,"Invalid joint audit frame count")
 require(math.isfinite(point_wrist_degrees) and 0<=point_wrist_degrees<=30,"Invalid authored pointing wrist bend")
 require(math.isfinite(max_wrist_deviation_degrees) and 0<=max_wrist_deviation_degrees<=30,"Invalid wrist deviation limit")
 require(all(len(v)==3 and all(math.isfinite(x) for x in v) for v in joints.values()),"Invalid local joint points")
 axes={};lengths={};missing=[]
 for side in ('l','r'):
  require(all(side+n in joints for n in ('shoulder','elbow','wrist','finger')),"Missing humanoid arm landmarks")
  sh,el,wr,tip=(joints[side+n] for n in ('shoulder','elbow','wrist','finger'))
  u,f,h=sub(el,sh),sub(wr,el),sub(tip,wr);lengths[side]=(length(u),length(f),length(h))
  require(min(lengths[side])>.01,"Degenerate humanoid limb")
  elbow=cross(u,f);wrist=cross(f,h)
  axes[side]=(unit(elbow) if length(elbow)>1e-6 else None,unit(wrist) if length(wrist)>1e-6 else None,unit(f))
  if axes[side][0] is None or axes[side][1] is None:missing.append(side)
 failures=[];worst={'segment_length_error':0.,'joint_separation':0.,'elbow_plane_error':0.,'wrist_axis_error':0.,'wrist_deviation_degrees':0.,'foot_displacement':0.};elbow_max=0.;wrist_max=0.
 for frame,pose in enumerate(poses):
  for side in ('l','r'):
   names=[side+n for n in ('upperarm','forearm','hand')];require(all(n in pose for n in names),"Missing humanoid pose parts")
   for name in names:
    matrixq(pose[name][0]);require(len(pose[name][1])==3 and all(math.isfinite(v) for v in pose[name][1]),"Invalid posed joint transform")
   sh,el,wr,tip=(joints[side+n] for n in ('shoulder','elbow','wrist','finger'))
   a,b,c=(pose[n] for n in names);actual=(apply(a,sh),apply(a,el),apply(b,wr),apply(c,tip))
   segment=max(abs(length(sub(y,x))-expected) for x,y,expected in zip(actual,actual[1:],lengths[side]))
   separation=max(length(sub(apply(a,el),apply(b,el))),length(sub(apply(b,wr),apply(c,wr))))
   re=mm(transpose(a[0]),b[0]);rw=mm(transpose(b[0]),c[0]);ea,wa,f=axes[side]
   hinge=abs(dot(mv(re,f),ea)) if ea is not None else 0.
   if ea is not None:
    signed=math.atan2(dot(ea,cross(unit(sub(el,sh)),mv(re,f))),dot(unit(sub(el,sh)),mv(re,f)))
    if signed < -1e-5:failures.append({'frame':frame,'side':side,'reason':'reverse elbow hyperextension'})
   wrist=length(sub(mv(rw,wa),wa)) if wa is not None else 0.
   if wa is not None and max_wrist_deviation_degrees:
    # Two bounded anatomical channels, not an arbitrary 3D wrist rotation.
    da=unit(cross(wa,f));carried=mv(rw,wa)
    deviation=math.atan2(dot(da,cross(wa,carried)),dot(wa,carried))
    without_deviation=mm(qmatrix(qaxis(da,-deviation)),rw)
    wrist=max(abs(dot(carried,da)),length(sub(mv(without_deviation,wa),wa)))
    worst['wrist_deviation_degrees']=max(worst['wrist_deviation_degrees'],abs(math.degrees(deviation)))
    if abs(math.degrees(deviation))>max_wrist_deviation_degrees+1e-4:failures.append({'frame':frame,'side':side,'reason':'wrist deviation exceeds authored limit'})
   for key,value in (('segment_length_error',segment),('joint_separation',separation),('elbow_plane_error',hinge),('wrist_axis_error',wrist)):worst[key]=max(worst[key],value)
   uf=unit(sub(actual[1],actual[0]));ff=unit(sub(actual[2],actual[1]));hf=unit(sub(actual[3],actual[2]));bend=math.degrees(math.acos(max(-1,min(1,dot(ff,hf)))));elbow_max=max(elbow_max,math.degrees(math.acos(max(-1,min(1,dot(uf,ff))))));wrist_max=max(wrist_max,bend)
   if segment>1e-4 or separation>1e-4 or hinge>1e-4 or wrist>1e-4:failures.append({'frame':frame,'side':side,'reason':'length, attachment or joint-axis constraint'})
   if side=='l' and frame in point_frames and abs(bend-point_wrist_degrees)>1:failures.append({'frame':frame,'side':side,'reason':'pointing wrist differs from authored bend'})
  if stationary_feet:
   for side in ('l','r'):
    require(side+'toe' in joints and side+'foot' in pose,"Missing support landmarks")
    error=length(sub(apply(pose[side+'foot'],joints[side+'toe']),joints[side+'toe']));worst['foot_displacement']=max(worst['foot_displacement'],error)
    if error>1e-4:failures.append({'frame':frame,'side':side,'reason':'planted support moved'})
 return {'frames':len(poses),'constraints':'FAIL' if failures else 'UNTESTED' if missing else 'PASS','worst':worst,'failures':failures[:32],'failure_count':len(failures),'unobservable_joint_axes':missing,'maximum_elbow_bend_degrees':elbow_max,'maximum_wrist_bend_degrees':wrist_max,'timing':'mechanical uniform segments/stops allowed' if robotic else 'organic easing expected','visual_quality':'UNTESTED - anatomy, intersections and personality require actual frame review','dynamic_balance':'UNTESTED - no body mass or measured centre of mass is inferred'}


def main():
 parser=ArgumentParser(description=__doc__);parser.add_argument('archive',type=Path);parser.add_argument('entry');parser.add_argument('candidate',type=Path);parser.add_argument('--first',type=int,required=True);parser.add_argument('--last',type=int,required=True)
 args=parser.parse_args()
 with ZipFile(args.archive) as archive:source=load_model(archive.read(args.entry))
 result=audit(source,load_model(args.candidate.read_bytes()),args.first,args.last);print(json.dumps(result,indent=2));return result['mechanical_deformation']!='PASS'
if __name__=='__main__':raise SystemExit(main())
