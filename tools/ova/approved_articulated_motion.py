# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline playback of OVA-authored rotations over locally recovered joints.

The approved Keel movement is fixed. Fitting and attachments are reconstructed
from the selected local source; no source rig/geometry is stored in this code.
This feeds the existing MD3 exporter and local cache, not a runtime system.
"""
import math
from rigid_motion import *
from md3_articulation import (read_character, infer_keel_rig, transfer_source_stance,
                             fit_observations, components, center)
from md3_motion_bind import solve_pivot
from prepare_hq_models import require
from articulated_offensive_motion import SAMPLES, TRACKS
from taunt_choreography import BONES


def calibrate_hand(character, joints, bindings):
    """Recover a distal hand and cuff from local topology/axial separation."""
    j = dict(joints)
    weights = {i: dict(row) for i, row in bindings.items()}
    indices = set(i for surface in character.parts[1].indices for i in surface)
    islands = components(indices, character.faces['upper'])
    require(islands, 'No original upper-body topology')
    island = max(islands, key=lambda ids: sum(weights[i].get('lhand', 0) for i in ids))
    mass = sum(weights[i].get('lhand', 0) for i in island)
    require(mass >= 3, 'No observed distal hand for approved local recipe')
    axis = unit(sub(j['lwrist'], j['lelbow']))
    projected = sorted((dot(sub(character.points[i], j['lelbow']), axis), i) for i in island)
    require(len(projected) >= 8, 'Insufficient local wrist topology')
    gap, split = max((b[0]-a[0], n+1) for n, (a, b) in enumerate(zip(projected, projected[1:])))
    hand = [i for _, i in projected[split:]]
    require(gap > .5 and len(hand) >= 4 and split >= 3, 'Ambiguous local wrist separation')
    cuff = sorted(hand[:4])
    j['lwrist'] = center([character.points[i] for i in cuff])
    forearm = sub(j['lwrist'], j['lelbow'])
    distal = sorted(hand, key=lambda i: dot(sub(character.points[i], j['lelbow']), forearm), reverse=True)
    j['lhand_axis_end'] = center([character.points[i] for i in sorted(distal[:4])])
    j['lfinger'] = center([character.points[i] for i in sorted(distal[:2])])
    for i in island:
        if i in hand:
            weights[i] = {'lhand': 1.}
            continue
        mass = weights[i].get('lforearm', 0)
        t = max(0., min(1., dot(sub(character.points[i], j['lelbow']), forearm)/dot(forearm, forearm)))
        if mass > 1e-8 and t > 0:
            weights[i]['lforearm'] = mass*(1-t)
            weights[i]['lradial'] = mass*t
    return j, weights, {'hand_vertices': len(hand), 'cuff_vertices': len(cuff), 'axial_gap': gap,
                        'method': 'local connected component and largest axial separation; no stored vertex IDs'}


def fitted_keel(source, suffix=''):
    canonical = read_character(source, 'keel', suffix)
    j, weights, fit = infer_keel_rig(canonical)
    observations = fit_observations(canonical, canonical.parts[1])
    by_name = {name: int(group) for group, name in fit['source_group_bones']['upper'].items()}
    parent, child = (observations['groups'][by_name[name]] for name in ('spine', 'lupperarm'))
    point, residual, rank = solve_pivot(parent['transforms'], child['transforms'],
                                      center([parent['center'], child['center']]))
    require(rank == 3 and residual < 2., 'Unsupported original shoulder observations')
    j['lshoulder'] = point
    armed = read_character(source, 'keel', suffix, stance=11)
    aj, aw, stance = transfer_source_stance(canonical, armed, j, weights, fit)
    cj, cw, cuff_c = calibrate_hand(canonical, j, weights)
    aj, aw, cuff_a = calibrate_hand(armed, aj, aw)
    sample = observations['frame_ids'].index(armed.parts[1].frame)
    fit['stance_rotations'] = {name: observations['groups'][by_name[name]]['transforms'][sample][0]
                              for name in ('lupperarm', 'lforearm')}
    fit['stance_rotations']['head'] = mm(armed.parts[2].world[0], transpose(canonical.parts[2].world[0]))
    for local, character in ((cj, canonical), (aj, armed)):
        head_axes = qmatrix(matrixq(character.parts[2].world[0]))
        for axis in range(3):local['head_axis_'+str(axis)] = tuple(head_axes[k][axis] for k in range(3))
    fit['approved_motion_fit'] = {'shoulder_residual': residual, 'shoulder_rank': rank,
                                  'armed_cuff': cuff_a, 'canonical_cuff': cuff_c}
    return canonical, armed, cj, cw, aj, aw, fit, stance


def approved_offensive(joints):
    """Reconstruct only the new authored transforms with local pivots."""
    require(len(SAMPLES) == 45 and TRACKS == ('spine','head','lupperarm','lforearm','lradial','lhand'),
            'Invalid approved motion tracks')
    for sample in SAMPLES:
        require(len(sample) == len(TRACKS), 'Incomplete approved motion sample')
        bases = motion_bases(joints)
        rotations = {name: mm(mm(bases[name], qmatrix(q)), transpose(bases[name]))
                     for name, q in zip(TRACKS, sample)}
        body = around(rotations['spine'], joints['spine'])
        pose = {name: REST for name in BONES}
        for name in ('spine','neck','lclavicle','rclavicle','rupperarm','rforearm','rhand'):
            pose[name] = body
        pose['head'] = compose(body, around(rotations['head'], joints['neck']))
        pose['lupperarm'] = compose(body, around(rotations['lupperarm'], joints['lshoulder']))
        pose['lforearm'] = compose(pose['lupperarm'], around(rotations['lforearm'], joints['lelbow']))
        pose['lradial'] = compose(pose['lforearm'], around(rotations['lradial'], joints['lelbow']))
        pose['lhand'] = compose(pose['lradial'], around(rotations['lhand'], joints['lwrist']))
        yield pose


def approved_gauntlet(reference_joints, target_joints, stance_rotations):
    """Retarget the fixed movement to the original second weapon stance.

    Source pose corrections are read locally. They are acquired/released
    through parented joints so original rest poses stay intact at both ends.
    """
    from author_oa_taunt_model import smooth
    ref, dst = reference_joints, target_joints
    for n, pose in enumerate(approved_offensive(ref)):
        t = smooth(max(0., min(n/8., (44-n)/4., 1.)))
        corrections = {name: qmatrix(qslerp((1.,0.,0.,0.), matrixq(r), t))
                       for name, r in stance_rotations.items()}
        body = around(pose['spine'][0], dst['spine'])
        new = dict(pose)
        for name in ('spine','neck','lclavicle','rclavicle','rupperarm','rforearm','rhand'):
            new[name] = body
        def mix(a, b):return add(scale(a, 1-t), scale(b, t))
        shoulder = apply(body, mix(dst['lshoulder'], ref['lshoulder']))
        ru = mm(pose['lupperarm'][0], corrections['lupperarm'])
        rf = mm(pose['lforearm'][0], corrections['lforearm'])
        relative_radius = mm(transpose(pose['lforearm'][0]),pose['lradial'][0])
        q = matrixq(relative_radius)
        source_axis = unit(sub(ref['lwrist'],ref['lelbow']))
        roll = 2*math.atan2(dot(q[1:],source_axis),q[0])
        rr = mm(rf,qmatrix(qaxis(sub(dst['lwrist'],dst['lelbow']),roll)))
        rh = mm(pose['lhand'][0], corrections['lforearm'])
        new['lupperarm'] = around(ru, dst['lshoulder'], shoulder)
        elbow = apply(new['lupperarm'], dst['lelbow'])
        new['lforearm'] = around(rf, dst['lelbow'], elbow)
        new['lradial'] = around(rr, dst['lelbow'], elbow)
        wrist = apply(new['lradial'], dst['lwrist'])
        new['lhand'] = around(rh, dst['lwrist'], wrist)
        neck = apply(body, mix(dst['neck'], ref['neck']))
        new['head'] = around(mm(pose['head'][0], corrections['head']), dst['neck'], neck)
        if n in (0,44):new = {name: REST for name in new}
        yield new


def _closest_triangle_weights(point, a, b, c):
    """Closest point barycentrics, including degenerate edge fallback."""
    ab, ac, ap = sub(b,a), sub(c,a), sub(point,a)
    aa, bb, cc = dot(ab,ab), dot(ab,ac), dot(ac,ac)
    det = aa*cc-bb*bb
    candidates = []
    if det > 1e-12:
        v = (dot(ap,ab)*cc-dot(ap,ac)*bb)/det
        w = (dot(ap,ac)*aa-dot(ap,ab)*bb)/det
        if v >= 0 and w >= 0 and v+w <= 1:
            candidates.append((1-v-w, v, w))
    points = (a,b,c)
    for i,k in ((0,1),(1,2),(2,0)):
        edge = sub(points[k],points[i]);den = dot(edge,edge)
        t = max(0., min(1., dot(sub(point,points[i]),edge)/den)) if den > 1e-12 else 0.
        row = [0.,0.,0.];row[i] = 1-t;row[k] = t;candidates.append(tuple(row))
    def error(row):
        closest = tuple(sum(row[i]*points[i][k] for i in range(3)) for k in range(3))
        return dot(sub(point,closest),sub(point,closest))
    row = min(candidates,key=error)
    return error(row), row


def match_lod_wrist(character, weights, reference, reference_weights):
    """Transfer only connected wrist-skin weights from the approved topology.

    Mesh positions, UVs, triangles and motion are untouched. Original rigid
    armour components retain their local observations. No source indices are
    embedded in the correspondence algorithm or motion definitions.
    """
    def region(c, w):
        ids = set(i for surface in c.parts[1].indices for i in surface)
        islands = components(ids,c.faces['upper'])
        selected = max(islands,key=lambda ids:sum(w[i].get('lhand',0) for i in ids))
        require(sum(w[i].get('lhand',0) for i in selected)>=3,'Missing source wrist skin')
        return selected
    original = region(reference,reference_weights)
    target = region(character,weights)
    faces = [face for face in reference.faces['upper'] if set(face)<=original]
    require(faces,'Missing approved reference wrist triangles')
    result = {i:dict(row) for i,row in weights.items()};maximum = 0.
    for i in target:
        matches = []
        for face in faces:
            distance, bary = _closest_triangle_weights(character.points[i], *(reference.points[k] for k in face))
            matches.append((distance, face, bary))
        distance, face, bary = min(matches)
        maximum = max(maximum,math.sqrt(distance))
        row = {}
        for k,coefficient in zip(face,bary):
            for bone,w in reference_weights[k].items():row[bone] = row.get(bone,0)+w*coefficient
        mass = sum(row.values());require(mass>0,'Invalid wrist skin correspondence')
        result[i] = {bone:w/mass for bone,w in row.items() if w>1e-12}
    require(maximum<4.,'Original LOD wrist differs from supported local source')
    return result, {'vertices':len(target),'maximum_distance':maximum,
                    'method':'closest approved wrist triangles, barycentric skin weights; no geometry edits'}


def motion_bases(joints):
    """Local neutral limb axes; all source-derived axes are recovered locally."""
    u = sub(joints['lelbow'],joints['lshoulder'])
    f = sub(joints['lwrist'],joints['lelbow'])
    h = sub(joints['lhand_axis_end'],joints['lwrist'])
    n = unit(cross(u,f))
    def basis(direction):
        axis = unit(direction)
        normal = unit(sub(n,scale(axis,dot(axis,n))))
        return transpose((axis,cross(normal,axis),normal))
    head = transpose(tuple(joints['head_axis_'+str(k)] for k in range(3)))
    matrixq(head)
    return {'spine':IDENTITY,'head':head,'lupperarm':basis(u),
            'lforearm':basis(f),'lradial':basis(f),'lhand':basis(h)}


def relax_sparse_wrist(character, weights):
    """One bounded skin-weight smoothing pass on a sparse wrist bridge.

    Preserve the original open forearm boundary and rigid hand. This is an
    offline weight-paint relaxation, not per-frame vertex correction.
    """
    from collections import Counter
    ids = set(i for surface in character.parts[1].indices for i in surface)
    region = max(components(ids,character.faces['upper']),
                 key=lambda group:sum(weights[i].get('lhand',0) for i in group))
    faces = [face for face in character.faces['upper'] if set(face)<=region]
    edges = Counter(tuple(sorted((a,b))) for face in faces for a,b in zip(face,(*face[1:],face[0])))
    fixed = set(i for edge,count in edges.items() if count==1 for i in edge)
    fixed.update(i for i in region if weights[i].get('lhand',0)>.99)
    result = {i:dict(w) for i,w in weights.items()}
    changed=0
    for i in region-fixed:
        neighbors = sorted(k for edge in edges if i in edge for k in edge if k!=i)
        row={};mass=0.
        for k in neighbors:
            strength=1/max(.1,length(sub(character.points[i],character.points[k])))
            mass+=strength
            for bone,w in weights[k].items():row[bone]=row.get(bone,0)+strength*w
        if not mass:continue
        row={bone:w/mass for bone,w in row.items()}
        bones=set(row)|set(weights[i])
        result[i]={bone:.75*weights[i].get(bone,0)+.25*row.get(bone,0) for bone in bones}
        changed+=1
    return result,{'method':'single25percent topological weight-paint relaxation; original boundary/rigid hand fixed',
                   'transition_vertices':changed,'geometry':'unchanged','motion':'unchanged'}


def audit_approved_attachments(joints, poses):
    """Technical joint-attachment/endpoint audit; not anatomy acceptance."""
    maximum=0.
    for pose in poses:
        for r,t in pose.values():
            matrixq(r)
            require(len(t)==3 and all(math.isfinite(v) for v in t),'Invalid approved transform')
        for point,a,b in ((joints['lelbow'],'lupperarm','lforearm'),
                          (joints['lwrist'],'lforearm','lradial'),
                          (joints['lwrist'],'lradial','lhand')):
            maximum=max(maximum,length(sub(apply(pose[a],point),apply(pose[b],point))))
        for side in ('l','r'):
            for bone in ('thigh','shin','foot'):require(pose[side+bone]==REST,'Offensive altered native leg movement')
    require(maximum<1e-4,'Approved local arm has disconnected joints')
    for pose in (poses[0],poses[-1]):
        for r,t in pose.values():
            require(length(t)<1e-5 and max(abs(r[a][b]-(a==b)) for a in range(3) for b in range(3))<1e-5,
                    'Approved movement does not restore original weapon stance')
    return {'constraints':'PASS','scope':'technical joint attachment, finite rigid transforms, original endpoints and native legs; not visual/anatomical approval',
            'maximum_joint_separation':maximum}
