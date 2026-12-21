# SPDX-License-Identifier: GPL-2.0-or-later
"""Local Come Here reference using the existing articulated MD3 exporter.

Model geometry, anatomical landmarks and weights are private profile inputs.
This offline review does not activate a cache, alter gameplay timing or approve
visual quality. Original files, surfaces, UVs and native endpoints are retained.
"""
import math
from hashlib import sha256
from pathlib import Path
from zipfile import ZipFile
import argparse
import json
from author_oa_taunt_model import smooth, VERTEX, TAG, compose_surface
from prepare_hq_models import HEADER, load_model, require
from prepare_taunt_model import surface_sections
from md3_articulation import read_character, export_clip
from audit_md3_motion import audit
from rigid_motion import (REST, add, sub, scale, dot, cross, unit, length, mv,
                          mm, transpose, qmatrix, qaxis, matrixq, qslerp, qmul,
                          qconjugate, around, compose, apply, between)

Q0 = (1., 0., 0., 0.)
KEYS = ((0,0.,0.,0.), (12,1.,1.,0.), (20,1.,0.,1.),
        (26,1.,1.,0.), (36,1.,0.,1.), (42,1.,1.,0.),
        (50,1.,1.,0.), (64,0.,0.,0.), (69,0.,0.,0.))

def frame(axis, normal):
    a = unit(axis)
    b = unit(sub(normal, scale(a, dot(a, normal))))
    return transpose((a, b, cross(a, b)))

def phase(n):
    for a, b in zip(KEYS, KEYS[1:]):
        if a[0] <= n <= b[0]:
            t = smooth((n-a[0])/(b[0]-a[0]))
            return tuple(x+(y-x)*t for x,y in zip(a[1:],b[1:]))
    raise ValueError("Outside authored key range")

def prepare_character(source, profile):
    c = read_character(source, profile['character'], profile.get('suffix',''), stance=11)
    upper = c.parts[1]
    require(sha256(profile['source_upper']).hexdigest() == profile['source_upper_sha256'],
            "Changed original model source")
    # Separate only explicitly inspected touching-hand source indices.
    # Original MD3 triangles, UVs and material surfaces remain unchanged.
    aliases = {}
    for row in profile.get('split_surface_vertices', []):
        si, indices = row['surface'], row['vertices']
        for i in indices:
            old = upper.indices[si][i]
            if old not in aliases:
                aliases[old] = max(c.points)+1
                c.points[aliases[old]] = c.points[old]
            upper.indices[si][i] = aliases[old]
    c.faces['upper'] = [
        tuple(ids[i] for i in reversed(tri))
        for s, ids in zip(upper.model.surfaces, upper.indices)
        for tri in surface_sections(s)[4]
        if len(set(ids[i] for i in tri)) == 3]
    bindings = {int(i): w for i,w in profile['bindings'].items()}
    for old, new in aliases.items():
        bindings[new] = profile['split_bindings'][str(old)]
    require(set(bindings) == set(c.points), "Incomplete local source binding")
    require(all(abs(sum(w.values())-1) < 1e-6 and all(v >= 0 for v in w.values())
                for w in bindings.values()), "Invalid local source weights")
    return c, bindings

def motion(c, p):
    tracks = p.get('reference_tracks')
    if tracks is not None:
        require(len(tracks) == KEYS[-1][0]+1, 'Incomplete reference motion')
        for row in tracks:
            require(all(math.isfinite(row[k]) and 0 <= row[k] <= 1 for k in ('envelope','opened')), 'Invalid reference phase')
            require(all(len(row[k]) == 3 and all(math.isfinite(v) for v in row[k]) for k in ('upper_axis','lower_axis','hand_axis','palm_normal')), 'Invalid reference axis')
    j = p['joints']
    h, k, w, knuckle, tip = [tuple(j[x]) for x in
                              ('shoulder','elbow','wrist','knuckle','finger')]
    u, f = sub(k,h), sub(w,k)
    old_plane = unit(cross(u,f))
    hand_axis = unit(sub(knuckle,w))
    finger_axis = unit(sub(tip,knuckle))
    old_palm = unit(sub(p['palm_normal'], scale(hand_axis,dot(p['palm_normal'],hand_axis))))
    forward = unit((c.parts[2].world[0][0][0],c.parts[2].world[0][1][0],0.))
    up = (0.,0.,1.)
    lateral = unit(cross(up,forward))
    poses, checks = [], []
    for n in range(KEYS[-1][0]+1):
        lift, opened, beckon = phase(n)
        reference = tracks[n] if tracks is not None else None
        if reference is not None:
            lift, opened = reference['envelope'], reference['opened']
        upper_axis = unit(add(add(scale(forward,.87),scale(lateral,.12)),scale(up,-.48)))
        lower_axis = unit(add(scale(forward,.46-.22*beckon),scale(up,.89+.08*beckon)))
        if reference is not None:
            upper_axis = unit(reference['upper_axis'])
            lower_axis = unit(reference['lower_axis'])
        plane = unit(cross(upper_axis,lower_axis))
        target_u = matrixq(mm(frame(upper_axis,plane),transpose(frame(u,old_plane))))
        target_f = matrixq(mm(frame(lower_axis,plane),transpose(frame(f,old_plane))))
        qu = qslerp(Q0,target_u,lift)
        qlocal = qslerp(Q0,qmul(qconjugate(target_u),target_f),lift)
        qf_base = qmul(qu,qlocal)
        actual_f = unit(mv(qmatrix(qf_base),f))
        carried = mv(qmatrix(target_f),old_palm)
        carried = unit(sub(carried,scale(lower_axis,dot(carried,lower_axis))))
        desired_palm = reference['palm_normal'] if reference is not None else forward
        wanted = unit(sub(desired_palm,scale(lower_axis,dot(desired_palm,lower_axis))))
        roll = math.atan2(dot(lower_axis,cross(carried,wanted)),dot(carried,wanted))
        roll = max(-math.radians(75),min(math.radians(75),roll))
        qf = qmul(qaxis(actual_f,roll*lift),qf_base)
        K = add(h,mv(qmatrix(qu),u))
        W = add(K,mv(qmatrix(qf_base),f))
        U = around(qmatrix(qu),h)
        F0 = around(qmatrix(qf_base),k,K)
        F = around(qmatrix(qf),k,K)
        desired_hand = reference['hand_axis'] if reference is not None else lower_axis
        # Reference hand pitch is carried by the wrist hinge, not an added roll.
        desired_local_hand = mv(transpose(qmatrix(target_f)),desired_hand)
        wrist_align = matrixq(between(hand_axis,unit(desired_local_hand)))
        qhand = qmul(qf,qslerp(Q0,wrist_align,lift))
        H = around(qmatrix(qhand),w,W)
        open_rotation = matrixq(between(finger_axis,hand_axis))
        finger = compose(H,around(qmatrix(qslerp(Q0,open_rotation,opened)),knuckle))
        body = around(qmatrix(qaxis(up,math.radians(-2*lift))),c.parts[1].world[1])
        head = compose(body,around(qmatrix(qaxis(lateral,math.radians(-2*lift))),
                                  c.parts[2].world[1]))
        transforms = dict(pelvis=REST,spine=body,head=head,rhand=body,
                          lupperarm=compose(body,U),
                          lforearm_base=compose(body,F0),
                          lforearm=compose(body,F),
                          lhand=compose(body,H),
                          lfingers=compose(body,finger))
        require(abs(length(sub(K,h))-length(u)) < 1e-6 and
                abs(length(sub(W,K))-length(f)) < 1e-6,"Changed limb length")
        poses.append(transforms)
        checks.append(dict(frame=n,raise_amount=lift,hand_open=opened,beckon=beckon,
                           shoulder=apply(body,h),elbow=apply(body,K),wrist=apply(body,W),
                           knuckle=apply(compose(body,H),knuckle),
                           fingertip=apply(compose(body,finger),tip),
                           elbow_interior_degrees=math.degrees(math.acos(max(-1,min(1,
                             dot(unit(sub(h,K)),unit(sub(W,K))))))),
                           forearm_roll_degrees=math.degrees(roll*lift),
                           weapon_tag_follows_original_weapon_hand=True))
    return poses,checks

def raw(model):
    return HEADER.pack(*model.header)+model.frames+model.tags+b''.join(s[1] for s in model.surfaces)

def exact_endpoints(stock, authored, original_frame):
    count=authored.header[4]
    tags=bytearray(authored.tags)
    original_tags=stock.tags[original_frame*stock.header[5]*TAG.size:
                             (original_frame+1)*stock.header[5]*TAG.size]
    for n in (0,count-1):
        tags[n*stock.header[5]*TAG.size:(n+1)*stock.header[5]*TAG.size]=original_tags
    surfaces=[]
    for a,b in zip(stock.surfaces,authored.surfaces):
        stride=a[0][5]*VERTEX.size;source=surface_sections(a)[3]
        stream=surface_sections(b)[3]
        frames=[stream[n*stride:(n+1)*stride] for n in range(count)]
        frames[0]=frames[-1]=source[original_frame*stride:(original_frame+1)*stride]
        surfaces.append(compose_surface(a,frames))
    return load_model(HEADER.pack(*authored.header)+authored.frames+bytes(tags)+b''.join(surfaces))

def bake(source_path, profile_path, output):
    require(not output.exists(),"Use a new private candidate directory")
    p=json.loads(profile_path.read_bytes())
    with ZipFile(source_path) as source:
        entry='models/players/'+p['character']+'/upper'+p.get('suffix','')+'.md3'
        p['source_upper']=source.read(entry)
        c,bindings=prepare_character(source,p)
        poses,checks=motion(c,p)
        clips=export_clip(c,bindings,poses,'offensive',torso_in_lower=False)
        output.mkdir(parents=True)
        reports={}
        for part in c.parts[:2]:
            model=exact_endpoints(part.model,clips[part.name],part.frame)
            data=raw(model);(output/(part.name+'_offensive.md3')).write_bytes(data)
            reports[part.name]=dict(sha256=sha256(data).hexdigest(),
                mechanical=audit(part.model,model,0,part.model.header[4]))
        metadata=dict(character=p['character'],frames=len(poses),frame_msec=50,
            profile_sha256=sha256(profile_path.read_bytes()).hexdigest(),
            author_sha256=sha256(Path(__file__).read_bytes()).hexdigest(),
            source_upper_sha256=p['source_upper_sha256'],reports=reports,
            mechanical_review_eligible=all(v['mechanical']['mechanical_deformation']=='PASS' for v in reports.values()),
            visual_quality='OPEN - actual model preview requires Owner review',
            scope='Private offline reference. Native integration, timing, cache, LODs and runtime QA remain OPEN.')
        (output/'AUTHORING.json').write_bytes((json.dumps(metadata,indent=2)+'\n').encode())
        (output/'POSES.json').write_bytes((json.dumps(checks,indent=2)+'\n').encode())
        (output/'RIG-POSES.json').write_bytes((json.dumps(poses)+'\n').encode())
        return metadata

if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path);parser.add_argument('profile',type=Path)
    parser.add_argument('output',type=Path)
    args=parser.parse_args()
    result=bake(args.source,args.profile,args.output)
    print(json.dumps(result,indent=2))
    raise SystemExit(0 if result['mechanical_review_eligible'] else 2)