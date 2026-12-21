# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake the approved special taunts from the user's installed QL assets."""

import math

from audit_md3_motion import audit
from author_local_come_here import exact_endpoints, frame
from author_oa_taunt_model import smooth
from md3_articulation import center, components, export_clip, fit_observations, read_character, tag_transform
from md3_motion_bind import solve_pivot
from prepare_hq_models import require
from rigid_motion import (REST, add, apply, between, compose, cross, dot, inverse, length,
                          matrixq, mm, mv, around, qaxis, qmatrix, qslerp, scale,
                          solve_two_bone, sub, transpose, unit)


def rot(axis, degrees, pivot):
    return around(qmatrix(qaxis(axis, math.radians(degrees))), pivot)


def bones_clips(z):
    name="bones"
    c=read_character(z,name,stance=11);part=c.parts[1]
    obs=fit_observations(c,part);groups=obs['groups']
    bindings={}
    for member,role in zip(c.parts,('pelvis','spine','head')):
        for row in member.indices:
            for i in row:bindings[i]={role:1.}
    if name=='bones':
        roles={1:'freeHand',2:'gripHand',3:'freeUpper',4:'gripUpper'}
        for index,role in roles.items():
            for i in groups[index]['vertices']:bindings[i]={role:1.}
        forearm_surface=set(part.indices[1])
        forearm_faces=[f for f in c.faces['upper'] if set(f)<=forearm_surface]
        hands=[island for island in components(forearm_surface,forearm_faces) if len(island)==9]
        assert len(hands)==2
        hands.sort(key=lambda island:center([c.points[i] for i in island])[0])
        for island,role in zip(hands,('gripHand','freeHand')):
            for i in island:bindings[i]={role:1.}
        def pivot(a,b):
            return solve_pivot(groups[a]['transforms'],groups[b]['transforms'],center([groups[a]['center'],groups[b]['center']]))[0]
        GripShoulder,GripElbow,FreeShoulder,FreeElbow=[pivot(a,b) for a,b in ((0,4),(4,2),(0,3),(3,1))]
    grip_wrist,free_wrist=[center([c.points[v] for v in island]) for island in hands]
    side=math.copysign(1.,GripShoulder[1]-FreeShoulder[1])
    abdomen=part.world[1]
    head_pivot=c.parts[2].world[1]
    def arm(h,k,w,aim,fore,reach):
        upper=sub(k,h); lower=sub(w,k)
        hinge=unit(cross(aim,fore)); native=unit(cross(upper,lower))
        target_upper=mm(frame(aim,hinge),transpose(frame(upper,native)))
        target_lower=mm(frame(fore,hinge),transpose(frame(lower,native)))
        q=matrixq(target_upper)
        first=qmatrix(qslerp((1,0,0,0),q,reach))
        relative=matrixq(mm(transpose(target_upper),target_lower))
        second=mm(first,qmatrix(qslerp((1,0,0,0),relative,reach)))
        elbow=add(h,mv(first,upper))
        return around(first,h),around(second,k,elbow)
  # Both hands act on a shared, invisible instrument in front of the ribs.
    guitar_body=add(abdomen,(13.,-side*5.5,4.8))
    guitar_neck=add(abdomen,(9.,side*15.5,15.0))
    neck_axis=unit(sub(guitar_neck,guitar_body))
    strum_axis=unit((0.,-side*.44,.90))
    beats=((19,24,31,1.0),(31,35,41,.67),(41,46,53,.84),(53,59,75,1.15))
    def target_arm(h,k,w,goal,pole,reach):
        elbow=solve_two_bone(h,k,w,h,goal,pole)
        return arm(h,k,w,unit(sub(elbow,h)),unit(sub(goal,elbow)),reach)
    for index in hands[0]:bindings[index]={'gripFist':1.}
    weapon_rest=compose(part.world,tag_transform(part.model,part.frame,'tag_weapon'))
    track=[]
    for i in range(98):
        reach=smooth(i/15)*(1-smooth((i-78)/19))
        stroke=0.; accent=0.
        for start,hit,end,power in beats:
            if start<=i<end:
                x=(i-start)/(hit-start)
                stroke=x*x if i<hit else 1-smooth((i-hit)/(end-hit))
                accent=power*stroke

                break
        body_roll=reach*(9*accent-3)
        torso=compose(rot((1,0,0),body_roll,abdomen),rot((0,1,0),reach*(8*accent-2),abdomen))
        neck=rot((1,0,0),reach*(21*accent-7),head_pivot)
        local= inverse(torso)
        grip_target=add(guitar_neck,scale(neck_axis,1.2*math.sin(i*.24)*reach))
        free_target=apply(torso,add(guitar_body,scale(strum_axis,4.1-8.7*stroke)))
        grip_goal=apply(local,grip_target)
        grip_elbow=solve_two_bone(GripShoulder,GripElbow,grip_wrist,GripShoulder,grip_goal,(.16,side*.85,-.78))
        upper_axis=unit(sub(grip_elbow,GripShoulder))
        fore_axis=unit(sub(grip_goal,grip_elbow))
        fore_axis=mv(qmatrix(qaxis(upper_axis,math.radians(30))),fore_axis)
   # Hinge axis perpendicular to the upper arm. Choose the direction that
   # carries the forearm toward the back of the character.
        hinge=unit(cross(upper_axis,fore_axis))
        backward=math.copysign(1.,-cross(hinge,fore_axis)[0])
        fore_axis=mv(qmatrix(qaxis(hinge,math.radians(30*backward))),fore_axis)
        flexion_axis=unit(cross(upper_axis,fore_axis))
        fore_axis=mv(qmatrix(qaxis(flexion_axis,math.radians(-15))),fore_axis)
        grip_upper,grip_hand=arm(GripShoulder,GripElbow,grip_wrist,upper_axis,fore_axis,reach)
        free_upper,free_hand=target_arm(FreeShoulder,FreeElbow,free_wrist,apply(local,free_target),(.27,-side*.90,-.48),reach)
        g_upper=compose(torso,grip_upper); g_hand=compose(torso,grip_hand)
   # Move the clavicle about the medial shoulder girdle. Both arm
   # segments inherit the same motion, keeping their joint connected.
        collar=add(FreeShoulder,scale(sub(GripShoulder,FreeShoulder),.42))
        shoulder=compose(rot((0,0,1),side*reach*(11*stroke-3),collar),
        rot((1,0,0),side*reach*(7*stroke-2),collar))
        carry=compose(torso,shoulder)
        f_upper=compose(carry,free_upper); f_hand=compose(carry,free_hand)
        tag=compose(g_hand,weapon_rest)
        barrel=mv(tag[0],(1,0,0))
        forearm=unit(sub(apply(g_hand,grip_wrist),apply(g_upper,GripElbow)))
        correction=qmatrix(qslerp((1,0,0,0),matrixq(between(barrel,forearm)),reach))
        wrist=apply(g_hand,grip_wrist)
        grip_fist=compose(around(correction,wrist),g_hand)
        weapon_hand=grip_fist
        track.append(dict(pelvis=REST,spine=torso,head=compose(torso,neck),
        gripUpper=g_upper,gripHand=g_hand,gripFist=grip_fist,rhand=weapon_hand,freeUpper=f_upper,freeHand=f_hand))
    result=export_clip(c,bindings,track,'offensive',torso_in_lower=False)
    upper=exact_endpoints(part.model,result['upper'],part.frame)
    require(audit(part.model,upper,0,part.model.header[4])['mechanical_deformation']=='PASS','Bones primary geometry audit failed')
    primary=upper
    reduced=read_character(z,name,'_1',stance=11)
    skin={}
    for main,target in zip(c.parts,reduced.parts):
        if target.name!='upper':
            role={'lower':'pelvis','head':'head'}[target.name]
            for surface in target.indices:
                for index in surface:skin[index]={role:1.}
            continue
        assert len(main.indices)==len(target.indices)
        for original_surface,reduced_surface in zip(main.indices,target.indices):
            original=sorted(set(original_surface))
            for index in set(reduced_surface):
                near=min(original,key=lambda source:dot(sub(c.points[source],reduced.points[index]),sub(c.points[source],reduced.points[index])))
                skin[index]=bindings[near]
  # Reduced forearm topology bridges the separate primary hand island.
  # Spread the wrist correction across the distal forearm instead of
  # assigning the new bridge vertices to a single rigid transform.
    grip_axis=unit(sub(grip_wrist,GripElbow))
    for index in set(reduced.parts[1].indices[1]):
        if not set(skin[index]) <= {'gripHand','gripFist'}:continue
        along=dot(sub(reduced.points[index],grip_wrist),grip_axis)
        weight=smooth((along+7)/7)
        skin[index]={'gripHand':1-weight,'gripFist':weight}
    result=export_clip(reduced,skin,track,'offensive',torso_in_lower=False)
    part=reduced.parts[1]
    upper=exact_endpoints(part.model,result['upper'],part.frame)
    report=audit(part.model,upper,0,part.model.header[4])
    require(report['mechanical_deformation']=='PASS','Bones LOD1 geometry audit failed')
    return {'':primary,'_1':upper}


def orbb_clips(z):
    clips = {}
    for suffix in ('', '_1', '_2'):
        character = read_character(z, 'orbb', suffix, stance=11)
        lower, upper, head = character.parts
        bindings = {}
        for part, role in ((lower, 'pelvis'), (upper, 'spine'), (head, 'head')):
            for surface in part.indices:
                for index in surface:
                    bindings[index] = {role: 1.}
        track = []
        for frame_index in range(76):
            if frame_index < 8:
                back = 11 * smooth((frame_index - 2) / 6)
            else:
                progress = max(0., min(1., (frame_index - 8) / 25))
                shaped = progress * progress * (6 - 8 * progress + 3 * progress * progress)
                back = 11 - 371 * shaped
            progress = max(0., min(1., (frame_index - 42) / 28))
            front = 720 * math.expm1(1.15 * progress) / math.expm1(1.15)
            body = rot((0, 1, 0), back + front, upper.world[1])
            track.append(dict(pelvis=REST, spine=body, rhand=body, head=body))
        result = export_clip(character, bindings, track, 'offensive', torso_in_lower=False)
        clip = exact_endpoints(upper.model, result['upper'], upper.frame)
        report = audit(upper.model, clip, 0, upper.model.header[4])
        require(report['mechanical_deformation'] == 'PASS', 'Orbb geometry audit failed for ' + suffix)
        clips[suffix] = clip
    return clips
