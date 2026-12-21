# SPDX-License-Identifier: GPL-2.0-or-later
"""Independently authored choreography over caller-supplied local joints.

No original character points, rig, tags or animation samples are embedded.
The point/throat sequence follows the Owner's staged movement description.
This never replaces the approved SMarine V11 source asset.
"""
import math
from rigid_motion import *
from author_oa_taunt_model import rotation,smooth

BONES=('pelvis','spine','neck','head','lclavicle','lupperarm','lforearm','lhand','rclavicle','rupperarm','rforearm','rhand','lthigh','lshin','lfoot','rthigh','rshin','rfoot')

POINT_WRIST_BEND_DEGREES=8.

def lerp(a,b,t):return add(scale(a,1-t),scale(b,t))
def angle(a,b):return math.acos(max(-1.,min(1.,dot(unit(a),unit(b)))))

def head_gaze_pose(body,native_head_rotation,neck,frame,*,rise=(15,26),settle=(32,44),pitch=5.):
 """Retarget a slow head lift around the original local neck attachment.

 The final visible gaze accounts for the source head's native pitch and the
 current torso rotation. No original model coordinates or rig are embedded.
 This is an offline45-frame gesture profile; all other bones are untouched.
 """
 if (not math.isfinite(frame) or not 0<=frame<=44 or
     len(rise)!=2 or len(settle)!=2 or
     not all(math.isfinite(v) for v in (*rise,*settle,pitch)) or
     not 0<=rise[0]<rise[1]<=settle[0]<settle[1]<=44 or
     not -30<=pitch<=30):raise ValueError("Invalid head-gaze timing profile")
 matrixq(body[0]);matrixq(native_head_rotation)
 if (len(neck)!=3 or len(body[1])!=3 or
     not all(math.isfinite(v) for v in (*neck,*body[1]))):raise ValueError("Invalid neck attachment")
 phase=smooth(max(0.,min((frame-rise[0])/(rise[1]-rise[0]),
                        (settle[1]-frame)/(settle[1]-settle[0]),1.)))
 if phase==0:return body
 forward=unit(mv(body[0],mv(native_head_rotation,(1.,0.,0.))))
 if math.hypot(forward[0],forward[1])<1e-8:raise ValueError("Head gaze has no stable yaw")
 yaw=math.atan2(forward[1],forward[0]);angle=math.radians(pitch)
 target=(math.cos(yaw)*math.cos(angle),math.sin(yaw)*math.cos(angle),math.sin(angle))
 swing=qslerp((1.,0.,0.,0.),matrixq(between(forward,target)),phase)
 return compose(around(qmatrix(swing),apply(body,neck)),body)


def _oriented_limb(source_direction,source_palm,direction,palm):
 """Map a local limb axis and its palm-facing plane without arbitrary roll."""
 def basis(axis,normal):
  axis=unit(axis);normal=unit(sub(normal,scale(axis,dot(normal,axis))));side=cross(axis,normal)
  return tuple(zip(axis,normal,side))
 return mm(basis(direction,palm),transpose(basis(source_direction,source_palm)))


def point_throat(joints,frame,throat_front,*,robotic=False):
 """Owner point/collar sequence over fixed-length, parented joint keys.

 Solve only the authored keys. Interpolate shoulder, elbow and wrist local
 rotations; never re-solve a singular hand-target/pole path every frame.
 The wrist follows the forearm with controlled flexion and no independent roll.
 Original rest and gait
 remain untouched, and this never replaces SMarine V11.
 """
 if not 0<=frame<=44 or not math.isfinite(throat_front):raise ValueError("Invalid choreography sample")
 j=joints;neck=j['neck'];sh,el,wr,tip=(j['l'+part] for part in ('shoulder','elbow','wrist','finger'))
 upper=sub(el,sh);fore=sub(wr,el);hand=sub(tip,wr);a,b,c=map(length,(upper,fore,hand));span=abs(sh[1]-neck[1])
 if min(a,b,c,span)<.1:raise ValueError("Degenerate anatomical arm")
  # Carry the hand with the forearm. Shoulder adduction/internal rotation
 # and elbow flexion position it; the wrist does not roll independently.
 rest_flex=angle(upper,fore);hinge=unit(cross(upper,fore))
 wrist_rest=angle(fore,hand);wrist_axis=unit(cross(fore,hand))
 deviation_axis=unit(cross(wrist_axis,unit(fore)))
 point=add(sh,(a+b+c-.3,0,2.7))
 inward=math.radians(25);lowering=math.radians(10)
 fold_upper=(math.cos(inward)*math.cos(lowering),-math.sin(inward)*math.cos(lowering),-math.sin(lowering))
 wanted_fold=(0,-1,.45);fold_fore=unit(sub(wanted_fold,scale(fold_upper,dot(wanted_fold,fold_upper))))
 transition=add(add(sh,scale(fold_upper,a)),scale(fold_fore,b+c))
 pre=(throat_front,neck[1]-.82*span,neck[2]+.5);center=(throat_front,neck[1],neck[2]-1.8);out=(throat_front+2.5,neck[1]+.35*span,neck[2]-.7)
 # time, target, preferred upper-arm direction, torso/head, weapon relax,
 # virtual wrist flexion for the arm path, forearm rotation from source grip (degrees).
 keys=((0,None,None,(0,0,0),(0,0,0),0,0,0),
       (8,point,(0,.2,-1),(-3,-3,-6),(0,-3,3),.4,0,90),
       (10,point,(0,.2,-1),(-3,-3,-6),(0,-3,3),.4,0,90),
       (15,transition,fold_upper,(-1,2,-6),(0,-8,2),.75,0,135),
       (21,pre,(1,.15,-.1),(-1,5,-7),(0,-18,3),1,0,180),
       (23,pre,(1,.15,-.1),(-1,5,-7),(0,-18,3),1,0,180),
       (29,center,(.7,.8,.2),(-1,5,-3),(0,-15,0),1,0,180),
       (35,out,(.6,1,.2),(-1,3,2),(0,-7,-2),.8,0,180),
       (44,None,None,(0,0,0),(0,0,0),0,0,0))
 def wrist_pose(beta):return qmatrix(qaxis(wrist_axis,beta-wrist_rest))
 def fit_key(key,roll):
  goal,pole=key[1:3];beta=math.radians(key[6]);delta=sub(goal,sh)
  # Solve end distance using the actual three rigid segments. Wrist bending
  # is a single local flexion axis, not a separately aimed world-space hand.
  v=mv(qmatrix(qaxis(fore,roll)),add(fore,mv(wrist_pose(beta),hand)))
  aa=dot(upper,v);bb=dot(upper,cross(hinge,v));den=math.hypot(aa,bb)
  if den<1e-8:raise ValueError("Degenerate articulated arm reach")
  cosine=(dot(delta,delta)-dot(upper,upper)-dot(v,v))/(2*den)
  if abs(cosine)>1+1e-6:raise ValueError("Anatomically unreachable authored hand position")
  offset=math.atan2(bb,aa);arc=math.acos(max(-1,min(1,cosine)))
  candidates=[rest_flex+offset+sign*arc for sign in (-1,1)]
  candidates=[x for x in candidates if -1e-6<=x<=math.pi]
  if not candidates:raise ValueError("Authored elbow requires reverse hyperextension")
  flex=max(0,min(candidates));end=add(upper,mv(qmatrix(qaxis(hinge,flex-rest_flex)),v))
  ru=_oriented_limb(end,upper,delta,pole)
  return ru,flex,roll,beta
 # One reference throughout: the original grip has zero forearm roll.
 # Clockwise from Keel along his arm: halfway (90) while pointing, full
 # half-turn (180) at the throat. Interpolate this scalar without wrapping.
 point_upper,point_flex,point_roll,_=fit_key(keys[1],math.radians(keys[1][7]))
 carried_fore=mm(mm(point_upper,qmatrix(qaxis(hinge,point_flex-rest_flex))),qmatrix(qaxis(fore,point_roll)))
 forward=unit(mv(carried_fore,fore))
 inward=(0.,-1. if sh[1]>neck[1] else 1.,0.)
 inward=unit(sub(inward,scale(forward,dot(inward,forward))))
 bend=math.radians(POINT_WRIST_BEND_DEGREES)
 desired=mv(transpose(carried_fore),add(scale(forward,math.cos(bend)),scale(inward,math.sin(bend))))
 # The small inward bend uses the two real wrist channels, not axial roll.
 # Acquire it at the point and carry that same hand posture to the throat.
 hand_flex=math.asin(max(-1.,min(1.,dot(desired,deviation_axis))))
 hand_deviation=math.atan2(-dot(desired,wrist_axis),dot(desired,unit(fore)))
 def arm_key(key):
  if key[1] is None:return (IDENTITY,rest_flex,0.,wrist_rest,0.)
  shoulder,flex,roll,_=fit_key(key,math.radians(key[7]))
  return shoulder,flex,roll,hand_flex,hand_deviation
 for first,last in zip(keys,keys[1:]):
  if first[0]<=frame<=last[0]:break
 phase=(frame-first[0])/(last[0]-first[0]);t=phase if robotic else smooth(phase)
 left,right=arm_key(first),arm_key(last)
 # Elbow flexion and radius/ulna rotation are separate scalar channels.
 # Slerping an unconstrained forearm quaternion would mix those axes and
 # recreate a non-anatomical swivel even with stable shoulder key poses.
 shoulder=qmatrix(qslerp(matrixq(left[0]),matrixq(right[0]),t))
 flex=left[1]+(right[1]-left[1])*t;roll=left[2]+(right[2]-left[2])*t
 forearm=mm(qmatrix(qaxis(hinge,flex-rest_flex)),qmatrix(qaxis(fore,roll)))
 wrist=mm(qmatrix(qaxis(deviation_axis,left[4]+(right[4]-left[4])*t)),wrist_pose(left[3]+(right[3]-left[3])*t))
 rotations=(shoulder,forearm,wrist)
 torso=lerp(first[3],last[3],t);head=lerp(first[4],last[4],t);relax=first[5]+(last[5]-first[5])*t
 body=around(rotation(torso,1),j['spine']);head=compose(body,around(rotation(head,1),neck))
 deforms={name:REST for name in BONES}
 for name in ('spine','neck','lclavicle','rclavicle'):deforms[name]=body
 deforms['head']=head
 deforms['lupperarm']=compose(body,around(rotations[0],sh))
 deforms['lforearm']=compose(deforms['lupperarm'],around(rotations[1],el))
 deforms['lhand']=compose(deforms['lforearm'],around(rotations[2],wr))
 rsh,rel,rwr=(j['r'+part] for part in ('shoulder','elbow','wrist'))
 resting=sub(rel,rsh);abduction=math.atan2(-resting[1],-resting[2])
 upper=compose(body,around(qmatrix(qaxis((1,0,0),(abduction-math.radians(20))*relax)),rsh))
 deforms['rupperarm']=upper
 axis=unit(cross(sub(rel,rsh),sub(rwr,rel)))
 bent=compose(upper,around(qmatrix(qaxis(axis,math.radians(9*relax))),rel))
 for name in ('rforearm','rhand'):deforms[name]=bent
 return deforms


def shuffle(joints,phase):
 """Slow alternating Running-Man/shuffle steps, toe pivots and weight shift.

 Independently authored from observed tutorial mechanics. Fixed-length
 two-bone legs follow foot contacts; the root motion is a consequence of
 support/weight transfer rather than a global vertex oscillation.
 """
 if not math.isfinite(phase) or not 0<=phase<=1:raise ValueError("Invalid Dance phase")
 j=joints;blend=smooth(min(phase/.125,(1-phase)/.125,1));leg=min(length(sub(j[s+'knee'],j[s+'hip']))+length(sub(j[s+'ankle'],j[s+'knee'])) for s in ('l','r'))
 if not 10<leg<80:raise ValueError("Unsupported leg proportions for shuffle")
 size=leg/30.;root=(-.8*size,0.,-1.1*size);cycle=((phase-.125)/.75)%1.;quarter=int(cycle*4);t=smooth(cycle*4-quarter)
 lkeys=((2,0,0),(-3,0,0),(0,0,7),(4,0,0),(2,0,0));rkeys=((0,0,7),(4,0,0),(2,0,0),(-3,0,0),(0,0,7))
 offsets={s:scale(lerp(keys[quarter],keys[quarter+1],t),size*blend) for s,keys in (('l',lkeys),('r',rkeys))}
 root=scale(root,blend);root=(root[0],(offsets['r'][2]-offsets['l'][2])*.08,root[2])
 body=around(qmatrix(qaxis((0,0,1),math.radians((offsets['r'][2]-offsets['l'][2])*.55))),j['spine'],add(j['spine'],root))
 deforms={name:REST for name in BONES}
 for name in ('spine','neck','head','lclavicle','rclavicle'):deforms[name]=body
 deforms['pelvis']=(IDENTITY,root)
 for side,sign in (('l',1),('r',-1)):
  hip,knee,ankle=(j[side+n] for n in ('hip','knee','ankle'));ha=add(hip,root)
  angles=(0,10,0,-10,0) if side=='l' else (0,-10,0,10,0);yaw=(angles[quarter]+(angles[quarter+1]-angles[quarter])*t)*blend
  foot=around(qmatrix(qaxis((0,0,1),math.radians(yaw))),j[side+'toe'],add(j[side+'toe'],offsets[side]));aa=apply(foot,ankle)
  pole=unit(lerp(unit(sub(knee,hip)),unit((1,sign*.08,0)),blend));ka=solve_two_bone(hip,knee,ankle,ha,aa,pole)
  for name,a,b,na,nb in ((side+'thigh',hip,knee,ha,ka),(side+'shin',knee,ankle,ka,aa)):deforms[name]=around(between(sub(b,a),sub(nb,na)),a,na)
  deforms[side+'foot']=foot
  shoulder,elbow,wrist=(j[side+n] for n in ('shoulder','elbow','wrist'));sa=apply(body,shoulder)
  guard=(j['spine'][0]+.32*leg,j['chest'][1]+sign*abs(shoulder[1]-j['chest'][1])*.75,j['chest'][2]-.15*leg)
  guard=add(guard,root);guard=(guard[0]+offsets[side][0]*.6,guard[1],guard[2]-offsets[side][2]*.12)
  wa=lerp(wrist,guard,blend);pole=unit(lerp(unit(sub(elbow,shoulder)),unit((-.15,sign*.7,-1)),blend));ea=solve_two_bone(shoulder,elbow,wrist,sa,wa,pole)
  for name,a,b,na,nb in ((side+'upperarm',shoulder,elbow,sa,ea),(side+'forearm',elbow,wrist,ea,wa)):deforms[name]=around(between(sub(b,a),sub(nb,na)),a,na)
  deforms[side+'hand']=deforms[side+'forearm']
 return deforms
