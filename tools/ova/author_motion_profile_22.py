#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four authored gestures for the locally installed Tank Jr."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "tankjr"
STOCK_DIGESTS = {
    "": "841880f7e698ee386607b48488621db11253b1dd8ab80c737e49836f56a70532",
    "_1": "ffa144bda5dc8733b6200807e6b698e3dd4c247e44a244a08b11db79d7d06239",
    "_2": "1d8dbcd12975afc5fcedf33b070a5a4af3c19e00a1dd6618d921b5479a7d4661",
}

KEYS = {
    # Unfold the free arm overhead and hammer it down in a single motion.
    "offensive": [
        (0, IDENTITY), (10, (-9, -13, 18, 8, -8, 16, 23, -32, -21)),
        (18, (-12, -19, 24, 13, -13, 21, 29, -63, -27)),
        (23, (16, 24, -13, -13, 15, -11, -17, 41, 17)),
        (29, (10, 19, -12, -9, 13, -7, -12, 35, 16)),
        (37, (3, 8, -5, -5, 5, -4, -7, 10, 7)), (46, IDENTITY),
    ],
    # Fold the arms across the chest and hold a wide locked guard.
    "defensive": [
        (0, IDENTITY), (9, (0, 7, -6, 13, -17, 24, -14, -18, -24)),
        (16, (0, 12, -9, 23, -32, 41, -25, -29, -42)),
        (29, (-2, 12, 8, 24, -33, 43, -26, -33, -42)),
        (36, (-2, 9, 4, 15, -24, 26, -15, -23, -27)),
        (42, (0, 3, 0, 6, -8, 9, -7, -11, -10)), (47, IDENTITY),
    ],
    # Two in-phase piston lifts followed by a low double shoulder shake.
    "dance": [
        (0, IDENTITY), (7, (0, -11, 0, 18, -35, -14, -16, -36, 18)),
        (12, (0, 6, 0, -6, 16, 9, 7, 18, -11)),
        (18, (0, -14, 0, 20, -44, -16, -17, -43, 20)),
        (24, (0, 10, 0, -6, 21, 12, 7, 22, -12)),
        (30, (-14, 9, -10, 10, 11, -12, 11, 17, 12)),
        (35, (14, 9, 10, -13, 19, -14, -8, 13, 13)),
        (40, (-5, 4, -5, 3, 8, -4, 4, 5, 6)), (47, IDENTITY),
    ],
    # Present an empty hand, then shake the chassis in three short laughs.
    "mockery": [
        (0, IDENTITY), (9, (11, -3, -11, -6, 6, -5, -18, -22, 29)),
        (16, (14, -7, -17, -8, 7, -8, -21, -25, 37)),
        (21, (8, 15, -12, -6, 1, -3, -18, -16, 33)),
        (25, (12, -4, -14, -8, 7, -5, -20, -22, 35)),
        (29, (7, 13, -9, -6, 2, -3, -17, -14, 29)),
        (33, (11, -2, -11, -6, 6, -4, -19, -20, 32)),
        (37, (6, 11, -8, -4, 1, -2, -14, -12, 26)),
        (42, (3, 4, -4, -2, 0, -1, -5, -5, 12)), (46, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -0.7
    pivot = (-1.5, -11.0 if weapon_side else 11.5, 16.1)
    reach = max(abs(y + 0.7) - 9.2, abs(x) - 10.2)
    weight = smooth(reach / 7.4) * smooth((25.0 - z) / 8.3)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon_side else angles[6:9], weight)
    body = rotation(angles[:3], max(smooth((z + 0.5) / 19.4), weight * 0.8))
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), pivot))
    return rotate(displaced, body), arm, body

# Reference stage only: activate in the existing local baker after the Owner
# accepts the six gesture references. Old data remains replay/history input.
def offensive_reference(source, *, include_lods=False):
    """Two original-arm shoulder lifts and forceful opposing headbutts.

    Native robot shells are rigid pieces. Recover their real observed motion
    groups and rotate whole arm assemblies; do not force human elbow axes or
    blend arbitrary per-vertex rotations through the armour.
    """
    import math
    from hashlib import sha256
    from prepare_hq_models import load_model,read_entry,require
    from md3_articulation import read_character,fit_observations,components,center,export_clip
    from md3_motion_bind import solve_pivot
    from rigid_motion import (REST,sub,unit,mv,between,matrixq,qmatrix,qslerp,
                              qaxis,around,compose)
    from audit_md3_motion import audit
    original=read_entry(source,source.getinfo('models/players/tankjr/upper.md3'))
    require(sha256(original).hexdigest()==STOCK_DIGESTS[''],'Unsupported original Tank Junior')
    character=read_character(source,'tankjr',stance=11);upper=character.parts[1]
    fit=fit_observations(character,upper);groups=fit['groups']
    require(len(groups)==5,'Changed original Tank Junior articulation')
    # Semantic assignment for the pinned, actually inspected original source.
    # Source group IDs contain no distributed source coordinates or skin data.
    assignment={0:'spine',1:'right_arm',2:'left_arm',3:'left_arm',4:'right_arm'}
    bindings={};shells=[]
    for island in components(fit['indices'],character.faces['upper']):
        votes={assignment[i] for i,g in enumerate(groups) if set(g['vertices'])&island}
        require(len(votes)==1,'Ambiguous Tank Junior armour component')
        bone=votes.pop()
        for i in island:bindings[i]={bone:1.}
        shells.append({'bone':bone,'vertices':len(island)})
    for row in character.parts[0].indices:
        for i in row:bindings[i]={'pelvis':1.}
    for row in character.parts[2].indices:
        for i in row:bindings[i]={'head':1.}
    pivots={};diagnostics={};raised={}
    for side,proximal,distal,sign in (('left',3,2,1),('right',4,1,-1)):
        pivot,residual,rank=solve_pivot(groups[0]['transforms'],groups[proximal]['transforms'],
                                      center([groups[0]['center'],groups[proximal]['center']]))
        require(rank==3 and residual<.5,'Tank Junior shoulder motion not observed')
        # The source's right socket translates slightly during its stock
        # action, so the least-squares pivot is an approximation, not a claim
        # that the original animation has one mathematically fixed hinge.
        diagnostics[side]={'source_pivot':pivot,'residual':residual,'rank':rank,
                           'fixed_pivot':'approximate reference; visible joint contact still requires inspection'}
        pivots[side]=pivot
        start=unit(sub(groups[distal]['center'],pivot))
        direction=unit(mv(upper.world[0],(.2,sign*.55,.81)))
        raised[side]=matrixq(between(start,direction))
    keys=((0,0,0,0,0),(6,.35,-2,-3,2),(12,1,-4,-6,4),
          (16,1,-4,-6,4),(20,0,18,14,-3),(22,0,12,6,-2),
          (29,0,0,0,0),(31,0,0,0,0))
    lateral=unit(mv(upper.world[0],(0,1,0)));vertical=unit(mv(upper.world[0],(0,0,1)))
    poses=[]
    for n in range(64):
        phase=n if n<32 else n-32;active='left' if n<32 else 'right';sign=1 if active=='left' else -1
        for a,b in zip(keys,keys[1:]):
            if a[0]<=phase<=b[0]:
                t=smooth((phase-a[0])/(b[0]-a[0]));lift,pitch,head,yaw=(x+(y-x)*t for x,y in zip(a[1:],b[1:]));break
        body_rotation=compose((qmatrix(qaxis(vertical,math.radians(sign*yaw))),(0,0,0)),
                              (qmatrix(qaxis(lateral,math.radians(pitch))),(0,0,0)))[0]
        body=around(body_rotation,upper.world[1]);arms={}
        for side in ('left','right'):
            turn=qmatrix(qslerp((1,0,0,0),raised[side],lift if side==active else 0.))
            arms[side]=compose(body,around(turn,pivots[side]))
        head_pose=compose(body,around(qmatrix(qaxis(lateral,math.radians(head))),character.parts[2].world[1]))
        poses.append({'pelvis':REST,'spine':body,'left_arm':arms['left'],
                      'right_arm':arms['right'],'rhand':arms['right'],'head':head_pose})
    output=export_clip(character,bindings,poses,'offensive',torso_in_lower=False)
    report={'profile':'TankJuniorAlternatingLiftHeadbutt','frames':64,'frame_msec':35,
            'phases':keys,'source_upper_sha256':sha256(original).hexdigest(),
            'source_stance_frame':upper.frame,'source_pivots':diagnostics,'rigid_shells':shells,
            'mechanical':audit(upper.model,output['upper'],0,upper.model.header[4]),
            'scope':'Actual local original model, whole native robot components, measured approximate shoulders. First raise/hold/slam/recover then opposite side; no limb stretching. Visual approval OPEN. No active cache, release or deployment changed.'}
    require(report['mechanical']['mechanical_deformation']=='PASS','Tank Junior shell deformation')
    if not include_lods:
        return output['upper'], report

    clips = {'': output['upper']}
    for suffix in ('_1', '_2'):
        reduced = read_character(source, MODEL, suffix, stance=11)
        target = reduced.parts[1]
        skin = {}
        for part, role in ((reduced.parts[0], 'pelvis'), (reduced.parts[2], 'head')):
            for surface in part.indices:
                for vertex in surface:
                    skin[vertex] = {role: 1.0}
        from rigid_motion import apply
        observations = fit_observations(reduced, target)
        require(observations['frame_ids'] == fit['frame_ids'], 'Tank Junior LOD frame mismatch')
        mapped_roles = []
        for group in observations['groups']:
            point = group['center']
            def motion_error(primary):
                return sum(math.dist(apply(left, point), apply(right, point)) ** 2
                           for left, right in zip(primary['transforms'], group['transforms'], strict=True))
            best = min(range(len(groups)), key=lambda index: motion_error(groups[index]))
            mapped_roles.append(assignment[best])
            for vertex in group['vertices']:
                skin[vertex] = {assignment[best]: 1.0}
        mapped_roles.append('spine')  # Last observation follows the head attachment.
        for vertex in observations['indices'] - skin.keys():
            weights = {}
            for group_index, weight in observations['weights'][vertex].items():
                role = mapped_roles[group_index]
                weights[role] = weights.get(role, 0.) + weight
            skin[vertex] = weights
        for island in components(observations['indices'], reduced.faces['upper']):
            totals = {}
            for vertex in island:
                for role, weight in skin[vertex].items():
                    totals[role] = totals.get(role, 0.) + weight
            role = max(totals, key=totals.get)
            for vertex in island:
                skin[vertex] = {role: 1.0}
        require({'left_arm', 'right_arm', 'spine'} <=
                {next(iter(skin[i])) for i in observations['indices']},
                'Tank Junior LOD lost an articulated armour assembly')
        clip = export_clip(reduced, skin, poses, 'offensive', torso_in_lower=False)['upper']
        require(audit(target.model, clip, 0, target.model.header[4])['mechanical_deformation'] == 'PASS',
                'Tank Junior armour deformation on ' + suffix)
        clips[suffix] = clip
    return clips, report