#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
import sys,unittest,math
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools/ova"))
from taunt_choreography import *
class ChoreographyTests(unittest.TestCase):
 def setUp(self):
  self.j={'spine':(0,0,15),'neck':(0,0,32),'lshoulder':(0,10,28),'lelbow':(0,11,18),'lwrist':(7,8,10),'lfinger':(8,4,4),'rshoulder':(0,-11,29),'relbow':(-1,-17,20),'rwrist':(8,-16,20),'rfinger':(13,-16,20)}
 def test_fixed_limb_lengths_wrist_and_stationary_lower_body(self):
  j=self.j
  for frame in range(45):
   t=point_throat(j,frame,8)
   for bone in ('pelvis','lthigh','lshin','lfoot','rthigh','rshin','rfoot'):self.assertEqual(t[bone],REST)
   for side in ('l','r'):
    sh,el,wr,tip=(j[side+n] for n in ('shoulder','elbow','wrist','finger'))
    actual=(apply(t[side+'upperarm'],sh),apply(t[side+'upperarm'],el),apply(t[side+'forearm'],wr),apply(t[side+'hand'],tip))
    for a,b,c,d in zip((sh,el,wr),(el,wr,tip),actual,actual[1:]):self.assertAlmostEqual(length(sub(b,a)),length(sub(d,c)),places=5)
    before=angle(sub(wr,el),sub(tip,wr));after=angle(sub(actual[2],actual[1]),sub(actual[3],actual[2]))
    if side=='r':self.assertAlmostEqual(before,after,places=5)
    else:self.assertLessEqual(math.degrees(after),60)
    self.assertLess(length(sub(apply(t[side+'hand'],wr),apply(t[side+'forearm'],wr))),1e-5)
 def test_inward_hand_turn_keeps_pointing_end_forward_and_level(self):
  j=self.j;sh=j['lshoulder'];reach=sum(length(sub(j[b],j[a])) for a,b in (('lshoulder','lelbow'),('lelbow','lwrist'),('lwrist','lfinger')))-.3
  for frame in (8,10):
   t=point_throat(j,frame,8);undo=inverse(t['spine']);f=compose(undo,t['lforearm'])
   wrist=apply(f,j['lwrist']);direction=unit(sub(wrist,apply(f,j['lelbow'])))
   p=add(wrist,scale(direction,length(sub(j['lfinger'],j['lwrist']))))
   for actual,expected in zip(p,add(sh,(reach,0,2.7))):self.assertAlmostEqual(actual,expected,places=5)
 def test_pointing_hand_bends_eight_degrees_inward_toward_torso(self):
  j=self.j;fore=sub(j['lwrist'],j['lelbow']);hand=unit(sub(j['lfinger'],j['lwrist']))
  palm=scale(unit(sub(fore,scale(hand,dot(fore,hand)))),-1)
  for frame in (8,10):
   t=point_throat(j,frame,8);undo=inverse(t['spine']);f=compose(undo,t['lforearm']);h=compose(undo,t['lhand'])
   actual_fore=unit(sub(apply(f,j['lwrist']),apply(f,j['lelbow'])))
   actual_hand=unit(sub(apply(h,j['lfinger']),apply(h,j['lwrist'])))
   self.assertAlmostEqual(math.degrees(angle(actual_fore,actual_hand)),8,places=5)
   self.assertLess(actual_hand[1],actual_fore[1]-.1)
   # This correction is sideways toward the body, not a global Z droop.
   self.assertLess(abs(actual_hand[2]-actual_fore[2]),.02)
 def test_hand_turn_is_held_through_gesture_and_released_only_on_return(self):
  j=self.j;u=sub(j['lelbow'],j['lshoulder']);f=sub(j['lwrist'],j['lelbow']);axis=unit(cross(u,f));rest=angle(u,f)
  def forearm_twist(frame):
   pose=point_throat(j,frame,8,robotic=True)
   relative=mm(transpose(pose['lupperarm'][0]),pose['lforearm'][0])
   flex=angle(u,mv(relative,f))
   return mm(qmatrix(qaxis(axis,rest-flex)),relative)
  held=forearm_twist(21)
  point=point_throat(j,8,8,robotic=True);held_hand=mm(transpose(point['lforearm'][0]),point['lhand'][0])
  for frame in range(21,36):
   actual=forearm_twist(frame)
   p=point_throat(j,frame,8,robotic=True);hand=mm(transpose(p['lforearm'][0]),p['lhand'][0])
   self.assertLess(max(abs(hand[i][k]-held_hand[i][k]) for i in range(3) for k in range(3)),1e-5)
   self.assertLess(max(abs(actual[i][k]-held[i][k]) for i in range(3) for k in range(3)),1e-5)
  self.assertLess(max(abs(forearm_twist(44)[i][k]-IDENTITY[i][k]) for i in range(3) for k in range(3)),1e-5)
  self.assertGreater(sum(abs(forearm_twist(39)[i][k]-held[i][k]) for i in range(3) for k in range(3)),.05)
 def test_half_turn_at_throat_and_half_that_turn_at_point_from_original_grip(self):
  j=self.j;u=sub(j['lelbow'],j['lshoulder']);f=sub(j['lwrist'],j['lelbow']);hinge=unit(cross(u,f));rest=angle(u,f)
  for robotic in (False,True):
   for frame,degrees in ((0,0),(8,90),(10,90),(15,135),(21,180),(23,180),(29,180),(35,180),(44,0)):
    pose=point_throat(j,frame,8,robotic=robotic);relative=mm(transpose(pose['lupperarm'][0]),pose['lforearm'][0]);flex=angle(u,mv(relative,f))
    twist=mm(qmatrix(qaxis(hinge,rest-flex)),relative);expected=qmatrix(qaxis(f,math.radians(degrees)))
    self.assertLess(max(abs(twist[i][k]-expected[i][k]) for i in range(3) for k in range(3)),1e-5)
  samples=[];seed=unit(cross(unit(f),hinge))
  for frame in range(22):
   pose=point_throat(j,frame,8,robotic=True);rel=mm(transpose(pose['lupperarm'][0]),pose['lforearm'][0]);flex=angle(u,mv(rel,f));twist=mm(qmatrix(qaxis(hinge,rest-flex)),rel)
   radians=math.atan2(dot(unit(f),cross(seed,mv(twist,seed))),dot(seed,mv(twist,seed)))
   if radians < -.99*math.pi:radians+=2*math.pi
   samples.append(radians)
  self.assertTrue(all(b>=a-1e-5 for a,b in zip(samples,samples[1:])))
 def test_inward_elbow_fold_and_simultaneous_shoulder_motion(self):
  j=self.j;t=point_throat(j,15,8);undo=inverse(t['spine'])
  sh=apply(undo,apply(t['lupperarm'],j['lshoulder']));el=apply(undo,apply(t['lupperarm'],j['lelbow']));wr=apply(undo,apply(t['lforearm'],j['lwrist']))
  self.assertLess(unit(sub(el,sh))[1],-.2)
  self.assertGreater(unit(sub(el,sh))[0],.5)
  self.assertAlmostEqual(math.degrees(angle(sub(el,sh),sub(wr,el))),90,places=5)
  for endpoint in (0,44):
   t=point_throat(j,endpoint,8)
   for part,point in (('lupperarm',j['lelbow']),('lhand',j['lfinger']),('rhand',j['rfinger'])):
    self.assertLess(length(sub(apply(t[part],point),point)),1e-5)
 def test_hinge_and_wrist_axes_are_not_free_swivels(self):
  j=self.j;u=sub(j['lelbow'],j['lshoulder']);f=sub(j['lwrist'],j['lelbow']);h=sub(j['lfinger'],j['lwrist'])
  elbow_axis=unit(cross(u,f));wrist_axis=unit(cross(f,h))
  for robotic in (False,True):
   for frame in range(45):
    p=point_throat(j,frame,8,robotic=robotic)
    relative=compose(inverse(p['lupperarm']),p['lforearm'])[0]
    self.assertAlmostEqual(dot(mv(relative,unit(f)),elbow_axis),0,places=5)
    wrist=compose(inverse(p['lforearm']),p['lhand'])[0]
    deviation_axis=unit(cross(wrist_axis,unit(f)))
    self.assertAlmostEqual(dot(mv(wrist,wrist_axis),deviation_axis),0,places=5)
 def test_robotic_motion_is_uniform_and_folds_while_shoulder_moves_inward(self):
  j=self.j;measurements=[]
  for frame in range(10,16):
   p=point_throat(j,frame,8,robotic=True);undo=inverse(p['spine'])
   sh=apply(undo,apply(p['lupperarm'],j['lshoulder']));el=apply(undo,apply(p['lupperarm'],j['lelbow']));wr=apply(undo,apply(p['lforearm'],j['lwrist']))
   measurements.append((angle(sub(el,sh),sub(wr,el)),unit(sub(el,sh))[1]))
  changes=[b[0]-a[0] for a,b in zip(measurements,measurements[1:])]
  self.assertGreater(min(changes),0)
  for value in changes:self.assertAlmostEqual(value,changes[0],places=5)
  self.assertTrue(all(b[1]<a[1] for a,b in zip(measurements,measurements[1:])))
 def test_upper_arm_recovery_does_not_circle_or_flip(self):
  rotations=[]
  for frame in range(35,45):
   t=point_throat(self.j,frame,8);rotations.append(compose(inverse(t['spine']),t['lupperarm'])[0])
  def distance(a,b):
   r=mm(transpose(a),b)
   return math.acos(max(-1,min(1,(sum(r[i][i] for i in range(3))-1)/2)))
  direct=distance(rotations[0],rotations[-1])
  travelled=sum(distance(a,b) for a,b in zip(rotations,rotations[1:]))
  self.assertAlmostEqual(travelled,direct,places=5)
  self.assertLessEqual(max(distance(a,b) for a,b in zip(rotations,rotations[1:])),direct*.18+1e-6)
 def test_weapon_arm_relaxes_twenty_degrees_and_returns(self):
  j=self.j
  for frame,relax in ((0,0),(22,1),(25,1),(44,0)):
   t=point_throat(j,frame,8)
   upper=compose(inverse(t['spine']),t['rupperarm'])
   resting=sub(j['relbow'],j['rshoulder']);before=math.atan2(-resting[1],-resting[2])
   direction=sub(apply(upper,j['relbow']),apply(upper,j['rshoulder']))
   self.assertAlmostEqual(math.degrees(math.atan2(-direction[1],-direction[2])),math.degrees(before)*(1-relax)+20*relax,places=5)
   self.assertLess(length(sub(apply(upper,j['rshoulder']),j['rshoulder'])),1e-5)
   # Elbow flexion is relative to the relaxed upper arm, not a second
   # shoulder motion. The weapon tag follows the same rigid hand transform.
   forearm=compose(inverse(t['rupperarm']),t['rforearm'])
   q=matrixq(forearm[0])
   self.assertAlmostEqual(math.degrees(2*math.acos(min(1,abs(q[0])))),9*relax,places=5)
   self.assertLess(length(sub(apply(t['rupperarm'],j['relbow']),apply(t['rforearm'],j['relbow']))),1e-5)
   self.assertEqual(t['rhand'],t['rforearm'])
 def test_throat_cut_moves_across_opposite_sides(self):
  j=self.j;positions=[]
  for frame in (21,29,35):
   t=point_throat(j,frame,8);undo=inverse(t['spine']);f=compose(undo,t['lforearm'])
   wrist=apply(f,j['lwrist']);direction=unit(sub(wrist,apply(f,j['lelbow'])))
   flat_tip=add(wrist,scale(direction,length(sub(j['lfinger'],j['lwrist']))))
   actual_tip=apply(undo,apply(t['lhand'],j['lfinger']))
   self.assertLess(length(sub(actual_tip,flat_tip)),2)
   positions.append(flat_tip)
  self.assertLess(positions[0][1],j['neck'][1]);self.assertGreater(positions[2][1],j['neck'][1])
  self.assertAlmostEqual(positions[1][2]-j['neck'][2],-1.8,places=5)
  for p in positions[:2]:self.assertAlmostEqual(p[0],8,places=5)
  for p in positions[1:]:
   self.assertLessEqual(p[0],11)
   self.assertLess(abs(p[2]-j['neck'][2]),2)
class JointAuditTests(unittest.TestCase):
 def setUp(self):
  self.j={'spine':(0,0,15),'neck':(0,0,32),'lshoulder':(0,10,28),'lelbow':(0,11,18),'lwrist':(7,8,10),'lfinger':(8,4,4),'rshoulder':(0,-11,29),'relbow':(-1,-17,20),'rwrist':(8,-16,20),'rfinger':(13,-16,20),'ltoe':(4,6,-24),'rtoe':(4,-6,-24)}
  self.pose=point_throat(self.j,15,8,robotic=True)
 def audit(self,pose):
  from audit_md3_motion import audit_humanoid_joints
  return audit_humanoid_joints(self.j,[pose],stationary_feet=True,max_wrist_deviation_degrees=8)
 def test_valid_rigid_joints_pass_without_claiming_visual_approval(self):
  result=self.audit(self.pose)
  self.assertEqual(result['constraints'],'PASS')
  self.assertTrue(result['visual_quality'].startswith('UNTESTED'))
  self.assertTrue(result['dynamic_balance'].startswith('UNTESTED'))
 def test_point_bend_requires_the_explicit_authored_angle(self):
  from audit_md3_motion import audit_humanoid_joints
  pose=point_throat(self.j,8,8,robotic=True)
  self.assertEqual(audit_humanoid_joints(self.j,[pose],point_frames=(0,),point_wrist_degrees=8,max_wrist_deviation_degrees=8)['constraints'],'PASS')
  self.assertEqual(audit_humanoid_joints(self.j,[pose],point_frames=(0,),max_wrist_deviation_degrees=8)['constraints'],'FAIL')
 def test_deviation_is_bounded_and_opt_in(self):
  from audit_md3_motion import audit_humanoid_joints
  self.assertEqual(audit_humanoid_joints(self.j,[self.pose])['constraints'],'FAIL')
  self.assertEqual(self.audit(self.pose)['constraints'],'PASS')
  bad=dict(self.pose);fore=sub(self.j['lwrist'],self.j['lelbow']);hand=sub(self.j['lfinger'],self.j['lwrist']);da=unit(cross(unit(cross(fore,hand)),unit(fore)))
  bad['lhand']=compose(bad['lforearm'],around(qmatrix(qaxis(da,.5)),self.j['lwrist']))
  self.assertEqual(self.audit(bad)['constraints'],'FAIL')
 def test_detached_joint_is_rejected(self):
  bad=dict(self.pose);r,t=bad['lforearm'];bad['lforearm']=(r,add(t,(1,0,0)))
  self.assertEqual(self.audit(bad)['constraints'],'FAIL')
 def test_axial_wrist_swivel_is_rejected(self):
  bad=dict(self.pose);bad['lhand']=compose(bad['lforearm'],around(qmatrix(qaxis(sub(self.j['lfinger'],self.j['lwrist']),.5)),self.j['lwrist']))
  result=self.audit(bad);self.assertEqual(result['constraints'],'FAIL');self.assertGreater(result['worst']['wrist_axis_error'],.1)
 def test_moving_planted_support_is_rejected(self):
  bad=dict(self.pose);bad['lfoot']=(IDENTITY,(0,0,1))
  self.assertEqual(self.audit(bad)['constraints'],'FAIL')
 def test_reverse_elbow_is_rejected(self):
  bad=dict(self.pose);sh,el,wr,tip=(self.j['l'+n] for n in ('shoulder','elbow','wrist','finger'))
  axis=unit(cross(sub(el,sh),sub(wr,el)));bend=angle(sub(el,sh),sub(wr,el))
  bad['lforearm']=compose(bad['lupperarm'],around(qmatrix(qaxis(axis,-bend-.2)),el));bad['lhand']=bad['lforearm']
  result=self.audit(bad);self.assertEqual(result['constraints'],'FAIL')
  self.assertTrue(any(x['reason']=='reverse elbow hyperextension' for x in result['failures']))
 def test_nonrigid_transform_is_rejected(self):
  bad=dict(self.pose);bad['lhand']=(((2,0,0),(0,1,0),(0,0,1)),(0,0,0))
  with self.assertRaises(ValueError):self.audit(bad)
class ShuffleTests(unittest.TestCase):
 def test_contacts_limb_lengths_and_loop_endpoints(self):
  j={'spine':(0,0,15),'chest':(0,0,28),'neck':(0,0,32),'lshoulder':(0,10,28),'lelbow':(0,11,18),'lwrist':(7,8,10),'lfinger':(8,4,4),'rshoulder':(0,-11,29),'relbow':(-1,-17,20),'rwrist':(8,-16,20),'rfinger':(13,-16,20)}
  for side,sign in (('l',1),('r',-1)):
   j.update({side+'hip':(0,4*sign,10),side+'knee':(1,5*sign,-5),side+'ankle':(0,6*sign,-20),side+'toe':(4,6*sign,-24)})
  for frame in range(161):
   t=shuffle(j,frame/160);floor=[]
   for side in ('l','r'):
    hip,knee,ankle=(j[side+n] for n in ('hip','knee','ankle'))
    actual=(apply(t[side+'thigh'],hip),apply(t[side+'thigh'],knee),apply(t[side+'shin'],ankle))
    self.assertAlmostEqual(length(sub(actual[1],actual[0])),length(sub(knee,hip)),places=5)
    self.assertAlmostEqual(length(sub(actual[2],actual[1])),length(sub(ankle,knee)),places=5)
    self.assertLess(length(sub(actual[2],apply(t[side+'foot'],ankle))),1e-5)
    floor.append(apply(t[side+'foot'],j[side+'toe'])[2]-j[side+'toe'][2])
   self.assertGreaterEqual(min(floor),-1e-6);self.assertAlmostEqual(min(floor),0,places=5)
  a,b=shuffle(j,0),shuffle(j,1)
  for bone in BONES:
   self.assertLess(length(sub(apply(a[bone],(1,2,3)),apply(b[bone],(1,2,3)))),1e-5)
  with self.assertRaises(ValueError):shuffle(j,float('nan'))
if __name__=='__main__':unittest.main()
