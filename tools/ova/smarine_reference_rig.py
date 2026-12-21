# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline retargeting for integrated OA armatures using the approved SMarine MD3."""
from hashlib import sha256
from zipfile import ZipFile

from mathutils import Matrix, Quaternion, Vector
from author_oa_taunt_model import samples
from author_smarine_taunts import arm_transforms, choreography
from oa_integrated_rig import descendants
from prepare_hq_models import load_model, require
from md3_articulation import tag_transform
from rigged_md3 import translation

SOURCE_SHA = '4a9e978a2192858ae15e84c6d52c1a8ef8b7eceea235e842d3f7dbfc133d422f'

def reference_frames(archive):
    with ZipFile(archive) as package:
        raw = package.read('models/players/smarine/upper_taunt.md3')
    require(sha256(raw).hexdigest()==SOURCE_SHA,'Wrong SMarine approval reference')
    md3=load_model(raw)
    frames=[]
    for n,params in enumerate(samples(choreography['offensive'])):
        transforms=arm_transforms(params)
        for name in ('tag_weapon','tag_head'):
            rest,pos=tag_transform(md3,0,name)
            current,origin=tag_transform(md3,n,name)
            motion=transforms[name.encode()]
            require((motion@Vector(pos)-Vector(origin)).length<.02 and
                    (motion.to_quaternion()@Matrix(rest).to_quaternion()).rotation_difference(Matrix(current).to_quaternion()).angle<.005,
                    'SMarine choreography and approved attachment differ at frame '+str(n))
        frames.append(transforms)
    require(len(frames)==45,'Invalid SMarine frame count')
    return frames


def retarget(binding, reference, source, *, arm_clearance=None):
    joints=binding.joints
    upper=descendants(binding.parents,'abdomen')|descendants(binding.parents,'ikhandl')|descendants(binding.parents,'ikhandr')
    canonical=[Vector(p) for p in ((1.4,11.79,12.9),(1.6,14,2.8),(2.5,10.9,-5.7))]
    names=['Bone.002_L'+suffix for suffix in ('.001','.002','.003')]
    left=[joints[k] for k in names]
    transport=(binding.bone_frames['thorax'].to_quaternion() @ reference.bone_frames['thorax'].to_quaternion().inverted())
    def carry(q):return transport@q@transport.inverted()
    def pivot(q,p,to):return translation(to)@q.to_matrix().to_4x4()@translation(-p)
    out={};landmarks=[]
    for frame,pose in enumerate(source):
        source_bones=[pose[k] for k in ('Arm.1_L','Arm.2_L','Hand.1_L')]
        actual=[m@p for m,p in zip(source_bones,canonical)]
        body_rotation=carry(pose['Spine'].to_quaternion())
        body=pivot(body_rotation,joints['abdomen'],joints['abdomen'])
        controls={k:body if k in upper else Matrix.Identity(4) for k in joints}
        amount=min(1.,(actual[2]-canonical[2]).length/8.)
        amount=amount*amount*(3.-2.*amount)
        poses=[]
        p=body@left[0]
        tips=[p.copy()]
        for i in range(2):
            source_axis=canonical[i+1]-canonical[i]
            new_axis=actual[i+1]-actual[i]
            segment=left[i+1]-left[i]
            old_axis=transport@source_axis
            alignment=segment.rotation_difference(old_axis)
            q=carry(source_axis.rotation_difference(new_axis))@Quaternion().slerp(alignment,amount)
            poses.append(pivot(q,left[i],p))
            p=p+q@segment;tips.append(p.copy())
        wrist=carry(source_bones[2].to_quaternion()@source_bones[1].to_quaternion().inverted())@poses[1].to_quaternion()
        poses.append(pivot(wrist,left[2],p))
        if arm_clearance:
            from taunt_arm_revision import motion
            local_to_gait=pivot(transport,left[0],left[0])
            gait_to_local=local_to_gait.inverted()
            local_joints=[tuple(gait_to_local @ joint) for joint in left]
            poses=[]
            for rotation, offset in motion(local_joints, frame / (len(source)-1), arm_clearance):
                matrix=Matrix(rotation).to_4x4()
                matrix.translation=Vector(offset)
                poses.append(body @ local_to_gait @ matrix @ gait_to_local)
            tips=[matrix@joint for matrix,joint in zip(poses,left)]
        for k,m in zip(names,poses):
            for child in descendants(binding.parents,k):controls[child]=m
        for child in descendants(binding.parents,'ikhandl'):controls[child]=poses[2]
        right=joints['Bone.002_R.001']
        grip=pivot(carry(pose[b'tag_weapon'].to_quaternion()),right,body@right)
        for k in ('Bone.002_R.001','ikhandr'):
            for child in descendants(binding.parents,k):controls[child]=grip
        head=pivot(carry(pose[b'tag_head'].to_quaternion()),joints['head'],body@joints['head'])
        for child in descendants(binding.parents,'head'):controls[child]=head
        controls[b'tag_torso']=grip
        out[frame]=controls
        landmarks.append({'frame':frame,'shoulder':list(tips[0]),'elbow':list(tips[1]),'wrist':list(tips[2])})
    return out,max(abs((Vector(row[a])-Vector(row[b])).length-(left[i+1]-left[i]).length)
                   for row in landmarks for i,(a,b) in enumerate((('shoulder','elbow'),('elbow','wrist')))),landmarks

