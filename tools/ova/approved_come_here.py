# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake the approved V4 arm, grip and glove motion from a local QL installation."""
import math
import json
from pathlib import Path
from author_local_come_here import frame, frame as frame_axes, exact_endpoints
from author_oa_taunt_model import smooth, VERTEX, compose_surface, encode_normal
from md3_articulation import read_character, export_clip
from prepare_hq_models import HEADER, load_model
from prepare_taunt_model import surface_sections
from rigid_motion import (REST, add, sub, scale, dot, cross, unit, length, mv, mm, transpose,
                          qmatrix, qaxis, matrixq, qslerp, qmul, qconjugate, around, compose,
                          apply, between)

Q0 = (1.0, 0.0, 0.0, 0.0)

def solve(h, k, w, target_u, target_f):
    u, f = (sub(k, h), sub(w, k))
    old = unit(cross(u, f))
    normal = unit(cross(target_u, target_f))
    return (matrixq(mm(frame(target_u, normal), transpose(frame(u, old)))), matrixq(mm(frame(target_f, normal), transpose(frame(f, old)))))

def hand_normals(model, part, changed):
    streams = [bytearray(surface_sections(s)[3]) for s in model.surfaces]
    for n in range(1, model.header[4] - 1):
        points = {}
        for si, (s, ids) in enumerate(zip(model.surfaces, part.indices)):
            stride = len(ids) * 8
            for i, v in zip(ids, VERTEX.iter_unpack(streams[si][n * stride:(n + 1) * stride])):
                points[i] = tuple((a / 64 for a in v[:3]))
        sums = {i: (0.0, 0.0, 0.0) for i in changed}
        for surface, ids in zip(model.surfaces, part.indices):
            for tri in surface_sections(surface)[4]:
                a, b, c = [ids[i] for i in reversed(tri)]
                normal = cross(sub(points[b], points[a]), sub(points[c], points[a]))
                for i in (a, b, c):
                    if i in sums:
                        sums[i] = add(sums[i], normal)
        for si, ids in enumerate(part.indices):
            stride = len(ids) * 8
            for vi, i in enumerate(ids):
                if i not in sums or length(sums[i]) < 1e-07:
                    continue
                offset = n * stride + vi * 8
                v = VERTEX.unpack_from(streams[si], offset)
                streams[si][offset:offset + 8] = VERTEX.pack(*v[:3], encode_normal(unit(sums[i])))
    data = b''.join((compose_surface(s, [bytes(stream[n * s[0][5] * 8:(n + 1) * s[0][5] * 8]) for n in range(model.header[4])]) for s, stream in zip(model.surfaces, streams)))
    return load_model(HEADER.pack(*model.header) + model.frames + model.tags + data)

def ease(v):
    t = max(0.0, min(1.0, v))
    return t * t * t * (10 + t * (-15 + 6 * t))

def xaero_fields(n):
    reach = ease(n / 18) if n <= 50 else 1 - ease((n - 50) / 18)
    down = ease(n / 24) if n <= 50 else 1 - ease((n - 50) / 18)
    curl = 0.0
    for a, b in zip(((18, 0), (26, 1), (34, 0), (42, 1), (50, 0)), ((26, 1), (34, 0), (42, 1), (50, 0))):
        if a[0] <= n <= b[0]:
            curl = a[1] + (b[1] - a[1]) * ease((n - a[0]) / (b[0] - a[0]))
            break
    return (reach, down, curl)

def xaero_poses(c, p, name):
    h, k, w = [tuple(p['joints'][i]) for i in ('shoulder', 'elbow', 'wrist')]
    rh, rk, rw = [tuple(p['right_joints'][i]) for i in ('shoulder', 'elbow', 'wrist')]
    forward = unit((c.parts[2].world[0][0][0], c.parts[2].world[0][1][0], 0))
    up = (0.0, 0.0, 1.0)
    side = unit(cross(up, forward))
    Ugoal = unit(add(add(scale(forward, 0.9), scale(side, 0.25)), scale(up, -0.55)))
    Fgoal = unit(add(add(scale(forward, 0.92), scale(side, 0.34)), scale(up, 0.174)))
    qu_goal, qf_goal = solve(h, k, w, Ugoal, Fgoal)
    palm = p['hand_morph']['basis'][2]
    current = mv(qmatrix(qf_goal), palm)
    wanted = unit(sub(up, scale(Fgoal, dot(up, Fgoal))))
    current = unit(sub(current, scale(Fgoal, dot(current, Fgoal))))
    roll = math.atan2(dot(Fgoal, cross(current, wanted)), dot(current, wanted)) - (math.radians(45) if name == 'lucy' else 0)
    ru, rf = (sub(rk, rh), sub(rw, rk))
    rdown = unit(add(add(scale(forward, -0.1), scale(side, -0.32)), scale(up, -0.94)))
    rqu_goal = matrixq(between(ru, rdown))
    normal = mv(qmatrix(rqu_goal), unit(cross(ru, rf)))
    bend = unit(cross(normal, rdown))
    output = []
    checks = []
    for frame in range(70):
        reach, weapon, curl = xaero_fields(frame)
        qu = qslerp(Q0, qu_goal, reach)
        qfbase = qmul(qu, qslerp(Q0, qmul(qconjugate(qu_goal), qf_goal), reach))
        axis = unit(mv(qmatrix(qfbase), sub(w, k)))
        qf = qmul(qaxis(axis, roll * reach), qfbase)
        K = add(h, mv(qmatrix(qu), sub(k, h)))
        W = add(K, mv(qmatrix(qfbase), sub(w, k)))
        U = around(qmatrix(qu), h)
        F0 = around(qmatrix(qfbase), k, K)
        F = around(qmatrix(qf), k, K)
        H = around(qmatrix(qf), w, W)
        extension = ease((frame - 24) / 22)
        angle = math.radians(8 * (1 - extension))
        target_rf = add(scale(rdown, math.cos(angle)), scale(bend, math.sin(angle)))
        rqf_goal = matrixq(mm(frame_axes(target_rf, normal), transpose(frame_axes(rf, unit(cross(ru, rf))))))
        rqu = qslerp(Q0, rqu_goal, weapon)
        rqf = qmul(rqu, qslerp(Q0, qmul(qconjugate(rqu_goal), rqf_goal), weapon))
        RK = add(rh, mv(qmatrix(rqu), ru))
        RW = add(RK, mv(qmatrix(rqf), rf))
        RU = around(qmatrix(rqu), rh)
        RF = around(qmatrix(rqf), rk, RK)
        tilt = 12 * ease((frame - 28) / 20) * (1 - ease((frame - 50) / 16))
        RH = compose(around(qmatrix(qaxis(side, math.radians(-tilt))), RW), around(qmatrix(rqf), rw, RW))
        body = around(qmatrix(qaxis(up, math.radians(-2 * reach))), c.parts[1].world[1])
        head = compose(body, around(qmatrix(qaxis(side, math.radians(-3 * reach))), c.parts[2].world[1]))
        pose = {'pelvis': REST, 'spine': body, 'head': head, 'lupperarm': compose(body, U), 'lforearm_base': compose(body, F0), 'lforearm': compose(body, F), 'lhand': compose(body, H), 'lfingers': compose(body, H), 'rupperarm': compose(body, RU), 'rforearm': compose(body, RF), 'rhand': compose(body, RH)}
        output.append(pose)
        checks.append(dict(frame=frame, reach=reach, weapon_down=weapon, finger_curl=curl, forearm_pronation_degrees=math.degrees(roll * reach), weapon_pitch_degrees=tilt, weapon_extension=extension, weapon_elbow_interior_degrees=math.degrees(math.acos(max(-1, min(1, dot(unit(sub(rh, RK)), unit(sub(RW, RK))))))), shoulder_progress=reach, elbow_progress=reach, hand_position=apply(body, W), weapon_hand_position=apply(body, RW), upper_length=length(sub(K, h)), forearm_length=length(sub(W, K)), right_upper_length=length(sub(RK, rh)), right_forearm_length=length(sub(RW, RK))))
    return (output, checks)

def lucy_fields(n):
    reach = ease(n / 18) if n <= 50 else 1 - ease((n - 50) / 18)
    drop = 0.78 * ease(n / 13) + 0.25 * ease((n - 5) / 14) - 0.03 * ease((n - 16) / 8)
    lift = 0.13 * ease((n - 44) / 9) + 0.9 * ease((n - 51) / 9) - 0.03 * ease((n - 60) / 8)
    down = drop * (1 - lift)
    curl = 0.0
    for a, b in zip(((18, 0), (26, 1), (34, 0), (42, 1), (50, 0)), ((26, 1), (34, 0), (42, 1), (50, 0))):
        if a[0] <= n <= b[0]:
            curl = a[1] + (b[1] - a[1]) * ease((n - a[0]) / (b[0] - a[0]))
            break
    return (reach, down, curl)

def lucy_poses(c, p, name):
    h, k, w = [tuple(p['joints'][i]) for i in ('shoulder', 'elbow', 'wrist')]
    rh, rk, rw = [tuple(p['right_joints'][i]) for i in ('shoulder', 'elbow', 'wrist')]
    forward = unit((c.parts[2].world[0][0][0], c.parts[2].world[0][1][0], 0))
    up = (0.0, 0.0, 1.0)
    side = unit(cross(up, forward))
    Ugoal = unit(add(add(scale(forward, 0.9), scale(side, 0.16)), scale(up, -0.55)))
    Fgoal = unit(add(add(scale(forward, 0.92), scale(side, 0.12)), scale(up, 0.174)))
    qu_goal, qf_goal = solve(h, k, w, Ugoal, Fgoal)
    qu_goal = qslerp(qu_goal, matrixq(between(sub(k, h), Ugoal)), 0.25)
    palm = p['hand_morph']['basis'][2]
    current = mv(qmatrix(qf_goal), palm)
    wanted = unit(sub(up, scale(Fgoal, dot(up, Fgoal))))
    current = unit(sub(current, scale(Fgoal, dot(current, Fgoal))))
    roll = math.atan2(dot(Fgoal, cross(current, wanted)), dot(current, wanted)) - (math.radians(45) if name == 'lucy' else 0)
    ru, rf = (sub(rk, rh), sub(rw, rk))
    rdown = unit(add(add(scale(forward, -0.1), scale(side, -0.32)), scale(up, -0.94)))
    rqu_goal = matrixq(between(ru, rdown))
    normal = mv(qmatrix(rqu_goal), unit(cross(ru, rf)))
    bend = unit(cross(normal, rdown))
    output = []
    checks = []
    for frame in range(70):
        reach, weapon, curl = lucy_fields(frame)
        qu = qslerp(Q0, qu_goal, reach)
        qfbase = qmul(qu, qslerp(Q0, qmul(qconjugate(qu_goal), qf_goal), reach))
        axis = unit(mv(qmatrix(qfbase), sub(w, k)))
        qf = qmul(qaxis(axis, roll * reach), qfbase)
        K = add(h, mv(qmatrix(qu), sub(k, h)))
        W = add(K, mv(qmatrix(qfbase), sub(w, k)))
        U = around(qmatrix(qu), h)
        F0 = around(qmatrix(qfbase), k, K)
        F = around(qmatrix(qf), k, K)
        H = around(qmatrix(qf), w, W)
        extension = ease((frame - 4) / 18)
        angle = math.radians(8 * (1 - extension))
        target_rf = add(scale(rdown, math.cos(angle)), scale(bend, math.sin(angle)))
        rqf_goal = matrixq(mm(frame_axes(target_rf, normal), transpose(frame_axes(rf, unit(cross(ru, rf))))))
        elbow = (0.48 * ease((frame - 3) / 10) + 0.52 * ease((frame - 8) / 15)) * (1 - ease((frame - 53) / 9))
        rqu = qslerp(Q0, rqu_goal, max(0.0, min(1.0, weapon)))
        rqf = qmul(rqu, qslerp(Q0, qmul(qconjugate(rqu_goal), rqf_goal), elbow))
        RK = add(rh, mv(qmatrix(rqu), ru))
        RW = add(RK, mv(qmatrix(rqf), rf))
        RU = around(qmatrix(rqu), rh)
        RF = around(qmatrix(rqf), rk, RK)
        tilt = (15 * ease((frame - 13) / 9) - 3 * ease((frame - 22) / 8)) * (1 - ease((frame - 44) / 22))
        RH = compose(around(qmatrix(qaxis(side, math.radians(tilt))), RW), around(qmatrix(rqf), rw, RW))
        body = around(qmatrix(qaxis(up, math.radians(-2 * reach))), c.parts[1].world[1])
        head = compose(body, around(qmatrix(qaxis(side, math.radians(-3 * reach))), c.parts[2].world[1]))
        pose = {'pelvis': REST, 'spine': body, 'head': head, 'lupperarm': compose(body, U), 'lforearm_base': compose(body, F0), 'lforearm': compose(body, F), 'lhand': compose(body, H), 'lfingers': compose(body, H), 'rupperarm': compose(body, RU), 'rforearm': compose(body, RF), 'rhand': compose(body, RH)}
        output.append(pose)
        checks.append(dict(frame=frame, reach=reach, weapon_down=weapon, finger_curl=curl, forearm_pronation_degrees=math.degrees(roll * reach), weapon_pitch_degrees=tilt, weapon_extension=extension, weapon_elbow_interior_degrees=math.degrees(math.acos(max(-1, min(1, dot(unit(sub(rh, RK)), unit(sub(RW, RK))))))), shoulder_progress=reach, elbow_progress=reach, hand_position=apply(body, W), weapon_hand_position=apply(body, RW), upper_length=length(sub(K, h)), forearm_length=length(sub(W, K)), right_upper_length=length(sub(RK, rh)), right_forearm_length=length(sub(RW, RK))))
    return (output, checks)

def cloth_corrective(stock, model, part, name):
    adjustable = (set(range(329, 357)) | set(range(301, 329)) | {250}) if name == "xaero" else set(range(265,300)) | set(range(307,342))
    adjustable -= ({332,335,301,304,305} if name == "xaero" else {266,268,270,269,271,267,307,308,310,314})
    rows = {}
    original = {}
    limits = {}
    edges = set()
    for sa, sb, ids in zip(stock.surfaces, model.surfaces, part.indices):
        aa, bb = (surface_sections(sa), surface_sections(sb))
        stride = len(ids) * 8
        for u, v, w in aa[4]:
            for a, b in ((u, v), (v, w), (w, u)):
                x, y = (ids[a], ids[b])
                if x != y and (x in adjustable or y in adjustable):
                    edges.add(tuple(sorted((x, y))))
        for n0 in range(stock.header[4]):
            for i, vertex in zip(ids, VERTEX.iter_unpack(aa[3][n0 * stride:(n0 + 1) * stride])):
                original.setdefault(n0, {})[i] = tuple((t / 64 for t in vertex[:3]))
        for n0 in range(model.header[4]):
            for i, vertex in zip(ids, VERTEX.iter_unpack(bb[3][n0 * stride:(n0 + 1) * stride])):
                rows.setdefault(n0, {})[i] = tuple((t / 64 for t in vertex[:3]))
    for edge in sorted(edges):
        ds = [length(sub(x[edge[0]], x[edge[1]])) for x in original.values()]
        limits[edge] = (min(ds), max(ds))
    max_correction = 0.0
    for n0 in range(1, model.header[4] - 1):
        xyz = rows[n0]
        before = dict(xyz)
        for iteration in range(80):
            for (a, b), (lo, hi) in limits.items():
                d = sub(xyz[b], xyz[a])
                distance = length(d)
                target = max(lo, min(hi, distance))
                error = distance - target
                if abs(error) < 0.002 or distance < 1e-06:
                    continue
                ma, mb = (int(a in adjustable), int(b in adjustable))
                factor = 0.65 * error / distance / (ma + mb)
                if ma:
                    xyz[a] = add(xyz[a], scale(d, factor))
                if mb:
                    xyz[b] = sub(xyz[b], scale(d, factor))
        max_correction = max(max_correction, max((length(sub(xyz[i], before[i])) for i in adjustable)))
    streams = []
    for surface, ids in zip(model.surfaces, part.indices):
        stride = len(ids) * 8
        stream = surface_sections(surface)[3]
        frames = []
        for n0 in range(model.header[4]):
            output = []
            for i, row in zip(ids, VERTEX.iter_unpack(stream[n0 * stride:(n0 + 1) * stride])):
                output.append(VERTEX.pack(*(round(v * 64) for v in rows[n0][i]), row[3]))
            frames.append(b''.join(output))
        streams.append(compose_surface(surface, frames))
    result = load_model(HEADER.pack(*model.header) + model.frames + model.tags + b''.join(streams))
    return (hand_normals(result, part, adjustable), dict(max_displacement_model_units=max_correction, pinned='Hand, cuff, shoulder anchor rings, torso and weapon tags', method='Bounded original-edge-range corrective on sleeve vertices only'))


def approved_clip(source, name):
    controls = json.loads(Path(__file__).with_name('come_here_controls.json').read_text())[name]
    c = read_character(source, name, stance=11)
    part = c.parts[1]
    bindings = {}
    for segment, joint in zip(c.parts, ('pelvis', 'spine', 'head')):
        for surface in segment.indices:
            bindings.update((i, {joint: 1.0}) for i in surface)
    bindings.update({int(i): weights for i, weights in controls['influences'].items()})
    def locate(anchor):
        ids, weights = anchor
        return tuple(sum(c.points[i][axis] * w for i, w in zip(ids, weights)) for axis in range(3))
    p = {side: {j: locate(a) for j, a in controls[side].items()} for side in ('joints', 'right_joints')}
    wrist = p['joints']['wrist']
    y_axis = unit(sub(wrist, p['joints']['elbow']))
    up = (0.0, 0.0, 1.0)
    z_axis = unit(sub(up, scale(y_axis, y_axis[2])))
    basis = (unit(cross(y_axis, z_axis)), y_axis, z_axis)
    p['hand_morph'] = {'basis': basis}
    original = dict(c.points)
    hand, cuff = set(controls['glove']), set(controls['cuff'])
    h, k, w = (p['joints'][key] for key in ('shoulder', 'elbow', 'wrist'))
    u, f = sub(k,h), sub(w,k)
    if name == 'lucy':
        for i in range(273,300):
            uf = dot(sub(original[i],h),u)/dot(u,u)
            ff = dot(sub(original[i],k),f)/dot(f,f)
            fore = smooth((ff-.10)/.60)*smooth((uf-.60)/.40)
            twist = smooth(ff)
            mass = smooth((uf+.10)/.55) if 291<=i<=299 else 1.
            bindings[i] = {'spine': 1-mass}
            for bone, value in [('lupperarm',mass*(1-fore)),('lforearm_base',mass*fore*(1-twist)),('lforearm',mass*fore*twist)]:
                if value > 1e-8:
                    bindings[i][bone] = value
    for i in hand:
        bindings[i] = {'lhand':1.}
    local = {i:tuple(dot(sub(original[i],wrist),axis) for axis in basis) for i in hand}
    hinge = max(v[1] for v in local.values())*.48
    poses, checks = (lucy_poses if name == 'lucy' else xaero_poses)(c,p,name)
    def animate():
        for pose,check in zip(poses, checks):
            active,curl = check['reach'],check['finger_curl']
            for i in hand:
                x,y,z = local[i]
                angle = math.radians(105*curl)*ease((y-hinge)/max(hinge*.65,.1))
                dy = y-hinge
                dest = (x,hinge+math.cos(angle)*dy-math.sin(angle)*z,math.sin(angle)*dy+math.cos(angle)*z) if y>hinge else (x,y,z)
                point = tuple(wrist[a]+sum(basis[j][a]*dest[j] for j in range(3)) for a in range(3))
                c.points[i] = add(scale(original[i],1-active),scale(point,active))
            yield pose
    clip = export_clip(c, bindings, animate(), 'offensive', torso_in_lower=False)['upper']
    clip = exact_endpoints(part.model, hand_normals(clip, part, hand | cuff), part.frame)
    return cloth_corrective(part.model, clip, part, name)[0]
