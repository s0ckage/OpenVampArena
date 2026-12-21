# SPDX-License-Identifier: GPL-2.0-or-later
"""Asset-free genuine hierarchy/limb regression guards, not visual approval."""
from pathlib import Path
from types import SimpleNamespace
import sys, unittest, math
from mathutils import Matrix, Vector
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools/ova'))
from author_angelyss_challenge import transformations, NEKO_KEYS


def fixture():
    joints={'master':(0,0,0),'abdomen':(0,0,11),'head':(0,0,27),'left_foot':(0,4,-20),
            'ikhandl':(3,10,9),'ikhandr':(-1,-10,11),
            'Bone.002_L.001':(0,4,24),'Bone.002_L.002':(-4,6,14),'Bone.002_L.003':(3,10,9),
            'Bone.002_R.001':(-2,-4,23),'Bone.002_R.002':(-8,-5,14),'Bone.002_R.003':(-1,-10,11)}
    parents={key:'master' for key in joints};parents['master']=None;parents['head']='abdomen'
    for side in 'LR':
        parents['Bone.002_'+side+'.001']='abdomen';parents['Bone.002_'+side+'.002']='Bone.002_'+side+'.001'
        parents['Bone.002_'+side+'.003']='ikhand'+side.lower()
    return SimpleNamespace(joints={key:Vector(value) for key,value in joints.items()},parents=parents,bone_frames={'thorax':Matrix.Identity(4)})


class ChallengeHierarchyTests(unittest.TestCase):
    def assertMatrix(self,a,b):
        self.assertLess(max(abs(a[r][c]-b[r][c]) for r in range(4) for c in range(4)),1e-5)

    def test_separately_parented_weapon_hand_follows_same_rigid_torso(self):
        reference=fixture();poses,error,_=transformations(reference,reference)
        self.assertLess(error,1e-4)
        for pose in poses.values():
            for bone in ('head','Bone.002_R.001','Bone.002_R.002','Bone.002_R.003','ikhandr'):
                self.assertMatrix(pose[bone],pose[b'tag_torso'])
            self.assertMatrix(pose['left_foot'],Matrix.Identity(4))
            self.assertMatrix(pose['ikhandl'],pose['Bone.002_L.003'])
            self.assertMatrix(pose['ikhandl'],pose['Bone.002_L.002'])
        for frame in (0,23):
            for pose in poses[frame].values():self.assertMatrix(pose,Matrix.Identity(4))

    def test_elbow_hinge_axis_matches_both_segments_and_hand_follows_forearm(self):
        reference=fixture();j=reference.joints
        h,k,a=[j['Bone.002_L'+suffix] for suffix in ('.001','.002','.003')]
        axis=(k-h).cross(a-k).normalized();poses,_,_=transformations(reference,reference)
        for pose in poses.values():
            upper=pose['Bone.002_L.001'].to_3x3()@axis
            lower=pose['Bone.002_L.002'].to_3x3()@axis
            self.assertLess((upper-lower).length,1e-5)
            self.assertMatrix(pose['Bone.002_L.002'],pose['Bone.002_L.003'])

    def test_whole_body_rotation_transports_the_same_local_gesture(self):
        reference=fixture();_,_,baseline=transformations(reference,reference)
        for axis in ('X','Y','Z'):
            turned=fixture();rotation=Matrix.Rotation(math.radians(75),4,axis)
            turned.joints={key:rotation@point for key,point in turned.joints.items()}
            turned.bone_frames={'thorax':rotation}
            _,error,actual=transformations(turned,reference)
            self.assertLess(error,1e-4)
            for old,new in zip(baseline,actual):
                for name in ('shoulder','elbow','wrist'):
                    self.assertLess((Vector(new[name])-rotation@Vector(old[name])).length,1e-4)

    def test_gait_arm_transitions_to_reference_shoulder_space_without_stretch(self):
        reference=fixture()
        for angle in (-45,-20,20,45):
            gait=fixture();h=gait.joints['Bone.002_L.001'];rotation=Matrix.Rotation(math.radians(angle),3,'Y')
            for bone in ('Bone.002_L.002','Bone.002_L.003','ikhandl'):
                gait.joints[bone]=h+rotation@(gait.joints[bone]-h)
            poses,error,landmarks=transformations(gait,reference)
            self.assertLess(error,1e-4)
            self.assertEqual(len(poses),24);self.assertEqual(len(landmarks),24)


    def test_distinct_neko_profile_retains_all_arm_and_attachment_constraints(self):
        reference=fixture();base,_,_=transformations(reference,reference)
        actual,error,_=transformations(reference,reference,NEKO_KEYS,gait_relative=True)
        self.assertLess(error,1e-4)
        self.assertGreater(max(abs(actual[10]['ikhandl'][r][c]-base[10]['ikhandl'][r][c])
                               for r in range(4) for c in range(4)),.1)
        for pose in actual.values():
            self.assertMatrix(pose['ikhandl'],pose['Bone.002_L.002'])
            self.assertMatrix(pose['Bone.002_L.003'],pose['Bone.002_L.002'])
            self.assertMatrix(pose['left_foot'],Matrix.Identity(4))
            self.assertMatrix(pose['ikhandr'],pose[b'tag_torso'])
        for n in (0,23):
            for value in actual[n].values():self.assertMatrix(value,Matrix.Identity(4))

    def test_neko_airborne_gait_does_not_force_the_arm_to_idle(self):
        reference=fixture()
        for angle in (-110,-65,65,110):
            gait=fixture();h=gait.joints['Bone.002_L.001']
            rotation=Matrix.Rotation(math.radians(angle),3,'Y')
            for bone in ('Bone.002_L.002','Bone.002_L.003','ikhandl'):
                gait.joints[bone]=h+rotation@(gait.joints[bone]-h)
            poses,error,landmarks=transformations(gait,reference,NEKO_KEYS,gait_relative=True)
            self.assertLess(error,1e-4)
            self.assertEqual(len(poses),24)
            for sample in landmarks:
                self.assertTrue(all(math.isfinite(v) for key in ('shoulder','elbow','wrist') for v in sample[key]))
            self.assertMatrix(poses[0]['ikhandl'],Matrix.Identity(4))
            self.assertMatrix(poses[23]['ikhandl'],Matrix.Identity(4))


suite=unittest.defaultTestLoader.loadTestsFromTestCase(ChallengeHierarchyTests)
result=unittest.TextTestRunner(verbosity=2).run(suite)
if not result.wasSuccessful():raise RuntimeError('Challenge hierarchy regression failed')
