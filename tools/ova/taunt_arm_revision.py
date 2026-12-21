# SPDX-License-Identifier: GPL-2.0-or-later
"""Parented free-arm keys for the owner-reviewed Taunt 2 poses."""
import math

from md3_motion_bind import solve_pivot
from rigid_motion import (add, apply, around, between, compose, cross, dot, inverse, length,
                          matrixq, mm, mv, qaxis, qmatrix, qslerp, scale, sub,
                          transpose, unit)


# Per model: frame of extension, returning shoulder timing, hand roll,
# shoulder breadth correction, and wrist location when the old hand was
# rigidly bound to the forearm and supplies no independent pivot.
PROFILES = {
    "assassin": (.19, .52, 15, 1.0, None),
    "ayumi": (.25, .57, 22, .74, (8.5, -5.75, 1.65)),
    "beret": (.18, .49, 37, 1.0, None),
    "gargoyle": (.21, .53, 14, 1.12, None),
    "angelyss": (.21, .52, 18, .92, None),
    "neko": (.24, .56, 12, .76, None),
    "sarge": (.21, .55, 14, .70, None),
    "skelebot": (.23, .54, 10, .70, None),
}

COLLAR = {
    # Desired upper-arm direction and added local wrist height in arm lengths.
    "sarge": ((.57,.80,.11), .20),
    "klesk": ((.48,.84,.14), .12),
    "major": ((.41,.87,.23), .27),
    "razor": ((.30,.94,.14), .20),
    "janet": ((.54,.75,.34), .17),
    "james": ((.30,.91,.26), .20),
    "hunter": ((.29,.92,.23), .19),
    "biker": ((.27,.94,.18), .17),
    "bitterman": ((.31,.91,.25), .22),
    "merman": ((.43,.87,.25), .14),
}


def basis(axis, normal):
    axis = unit(axis)
    normal = unit(sub(normal, scale(axis, dot(normal, axis))))
    return tuple(zip(axis, normal, cross(axis, normal)))


def motion(joints, phase, model):
    """Return world-space deltas for upper arm, forearm and hand.

    Shoulder translation is applied before the chain. Interpolation keeps
    elbow and wrist rotations relative to their parent, and recomputes both
    child joint positions from the original segment lengths.
    """
    shoulder, elbow, wrist = joints
    upper = sub(elbow, shoulder)
    fore = sub(wrist, elbow)
    side = 1 if shoulder[1] >= 0 else -1
    normal = unit(cross(upper, fore))
    point, collar, roll, shoulder_range, _ = PROFILES[model]
    reach = length(upper)

    def key(time, upper_aim, fore_aim, shift, twist):
        aim = (upper_aim[0], side * upper_aim[1], upper_aim[2])
        lower = (fore_aim[0], side * fore_aim[1], fore_aim[2])
        hinge = unit(cross(aim, lower))
        root = mm(basis(aim, hinge), transpose(basis(upper, normal)))
        distal = mm(basis(lower, hinge), transpose(basis(fore, normal)))
        return (time, matrixq(root), matrixq(mm(transpose(root), distal)),
                scale((shift[0], side * shift[1], shift[2]), reach * shoulder_range),
                math.radians(twist))

    rest = ((1., 0., 0., 0.), (1., 0., 0., 0.), (0., 0., 0.), 0.)
    keys = (
        (0., *rest),
        key(point - .09, (.77, .36, -.47), (.75, -.50, .19), (.055, .008, .005), roll * .45),
        key(point, (1, .12, .015), (1, -.12, .025), (.11, .012, .024), roll),
        key(point + .09, (1, .16, -.015), (1, -.16, .018), (.10, .009, .020), roll),
        key(collar - .09, (.76, .55, .035), (.65, -.72, .06), (.015, .022, .030), roll * .75),
        key(collar, (.23, .96, .085), (.58, -.81, .12), (-.075, .038, .039), roll * .55),
        key(collar + .12, (-.12, .98, .095), (.64, -.75, .07), (-.11, .038, .020), roll * .45),
        key(.81, (.18, .87, -.44), (.83, -.54, -.06), (-.045, .020, .005), roll * .18),
        (1., *rest),
    )
    a, b = next((a, b) for a, b in zip(keys, keys[1:]) if a[0] <= phase <= b[0])
    t = (phase - a[0]) / (b[0] - a[0])
    t = t * t * (3 - 2 * t)
    root = qmatrix(qslerp(a[1], b[1], t))
    distal = mm(root, qmatrix(qslerp(a[2], b[2], t)))
    shift = add(scale(a[3], 1 - t), scale(b[3], t))
    arm = around(root, shoulder, add(shoulder, shift))
    lower = around(distal, elbow, apply(arm, elbow))
    twist = a[4] * (1 - t) + b[4] * t
    palm = mm(distal, qmatrix(qaxis(fore, twist)))
    hand = around(palm, wrist, apply(lower, wrist))
    return arm, lower, hand


def revise_segmented(recipe, model, stock=None, stance=None):
    """Use the existing per-stance skin binding and retain torso and tags."""
    if model == "merman":
        recipe=bind_merman_fingers(recipe,stock,stance)
    rows = [[(qmatrix(v[:4]), v[4:]) for v in row] for row in recipe["tracks"]]
    columns = tuple(zip(*rows))
    if model == "penguin":
        return revise_penguin(recipe, rows, columns, stock, stance)
    if model not in PROFILES:
        return revise_collar(recipe, model)
    joints = [solve_pivot(columns[i], columns[i + 1], (0., 0., 0.))[0] for i in range(3)]
    wrist = PROFILES[model][-1]
    if model == "sarge" and length(joints[-1]) < .01:
        # The OpenArena take has the hand rigidly bound to the lower arm.
        el=joints[1]
        wrist=add(el,(5.7,-7.4,-3.6))
    if wrist is not None:
        joints[-1] = wrist
    revised = []
    for i, row in enumerate(rows):
        if i == 0 or i == len(rows) - 1:
            revised.append(recipe["tracks"][i])
            continue
        free = motion(joints, i / (len(rows) - 1), model)
        arm = [compose(row[0], t) for t in free]
        for first, second, rest in ((arm[0], arm[1], joints[1]), (arm[1], arm[2], joints[2])):
            if length(sub(apply(first, rest), apply(second, rest))) > 1e-5:
                raise ValueError(f"{model}: joint disconnected at frame {i}")
        result=[recipe["tracks"][i][0], *[list(matrixq(t[0])) + list(t[1]) for t in arm],
                *recipe["tracks"][i][4:]]
        if "fingers" in recipe["parts"]:
            k=recipe["parts"].index("fingers")
            fingers=compose(compose(arm[2],inverse(row[3])),row[k])
            result[k]=list(matrixq(fingers[0]))+list(fingers[1])
        revised.append(result)
    return {**recipe, "tracks": revised}


def bind_merman_fingers(recipe, stock, stance):
    """Separate the three webbed fingertips at the existing knuckle line."""
    points=rest_points(stock,stance)
    digit=len(recipe["parts"])
    weights=[]
    for (x,y,z),row in zip(points,recipe["weights"],strict=True):
        influence=max(0.,min(1.,(-y-6.20)/1.45)) if 5.35<x<9.0 and -.7<z<2.15 else 0.
        hand=sum(value for part,value in row if part==3)
        if hand and influence:
            row=[(part,value*(1.-influence) if part==3 else value) for part,value in row]
            row.append((digit,hand*influence))
            row=[pair for pair in row if pair[1]>0.]
        weights.append(row)
    return {**recipe,"parts":[*recipe["parts"],"fingers"],"weights":weights,
            "tracks":[[*pose,pose[3]] for pose in recipe["tracks"]]}


def revise_raised_finger(recipe, model):
    """Lift a closed fist, hold it upright and bring it back to the weapon."""
    from local_finger_taunts import raised_amount

    samples = recipe["tracks"]
    rows = [[(qmatrix(v[:4]), v[4:]) for v in sample] for sample in samples]
    columns = tuple(zip(*rows))
    joints = [solve_pivot(columns[i], columns[i + 1], (0., 0., 0.))[0] for i in range(3)]
    shoulder, elbow, wrist = joints
    if model == "anarki":
        wrist = (10.4, -2.7, 5.4)
    upper, fore = sub(elbow, shoulder), sub(wrist, elbow)
    normal = unit(cross(upper, fore))
    upper_aim = (.54, .84, -.11)
    fore_aim = (.12, -.16, .98)
    hinge = unit(cross(upper_aim, fore_aim))
    raised_upper = mm(basis(upper_aim, hinge), transpose(basis(upper, normal)))
    raised_fore = mm(basis(fore_aim, hinge), transpose(basis(fore, normal)))
    parent_relative = matrixq(mm(transpose(raised_upper), raised_fore))
    raised_upper = matrixq(raised_upper)
    identity = (1., 0., 0., 0.)
    output = [samples[0]]
    for index, row in enumerate(rows[1:-1], 1):
        power = raised_amount(index / (len(rows) - 1))
        upper_rot = qmatrix(qslerp(identity, raised_upper, power))
        fore_rot = mm(upper_rot, qmatrix(qslerp(identity, parent_relative, power)))
        upper_t = around(upper_rot, shoulder, add(shoulder, scale((.4, .15, .2), power)))
        fore_t = around(fore_rot, elbow, apply(upper_t, elbow))
        hand_rot = mm(fore_rot, qmatrix(qaxis(fore, math.radians(17) * power)))
        hand_t = around(hand_rot, wrist, apply(fore_t, wrist))
        arms = [compose(row[0], pose) for pose in (upper_t, fore_t, hand_t)]
        revised=[samples[index][0], *[list(matrixq(t[0])) + list(t[1]) for t in arms],
                 *samples[index][4:]]
        if "fingers" in recipe["parts"]:
            # Some poses have a separate digit group. Keep those vertices
            # curled with the stock fist while the local extension is up.
            digit=recipe["parts"].index("fingers")
            revised[digit]=revised[3]
        output.append(revised)
    return {**recipe, "tracks": [*output, samples[-1]]}


def revise_collar(recipe, model, *, neck=None):
    """Fix only the collar beat or excessive lower-arm twist of an existing take."""
    samples=recipe["tracks"]
    rows=[[(qmatrix(v[:4]), v[4:]) for v in row] for row in samples]
    columns=tuple(zip(*rows))
    shoulder,elbow,wrist=[solve_pivot(columns[i],columns[i+1],(0.,0.,0.))[0] for i in range(3)]
    if model in ("grunt","tony") and length(wrist)<.01:
        # The original motion binds hand and forearm together, so the
        # joint fit cannot infer a wrist. Use the corresponding stock cuff.
        wrist={"grunt":(13.,-8.6,3.5),"tony":(9.55,-6.43,3.51)}[model]
    upper_vector,fore_vector=sub(elbow,shoulder),sub(wrist,elbow)
    side=1 if shoulder[1]>=0 else -1
    fixed=[]
    for i,row in enumerate(rows):
        phase=i/(len(rows)-1)
        amount=max(0.,min(1.,(phase-.35)/.13,(.85-phase)/.13))
        amount=amount*amount*(3.-2.*amount)
        if model in ("grunt","tony","sergei"):
            amount=max(0.,min(1.,phase/.18,(1-phase)/.19))
            amount=amount*amount*(3.-2.*amount)
        if amount==0 and (neck is None or i in (0,len(rows)-1)):
            fixed.append(samples[i])
            continue
        upper,fore,hand=row[1:4]
        anchor=apply(upper,shoulder)
        old_elbow=apply(upper,elbow)
        old_wrist=apply(fore,wrist)
        old_axis=mv(upper[0],upper_vector)
        old_fore=mv(fore[0],fore_vector)
        if model in ("grunt","tony","sergei"):
            # Carry the elbow rotation first. The original free axial twist
            # is removed without shifting the authored elbow or wrist.
            if model in ("grunt","tony"):
                neutral=mm(between(mv(upper[0],fore_vector),old_fore),upper[0])
                rotation=qmatrix(qslerp(matrixq(fore[0]),matrixq(neutral),amount*.72))
            else:
                rotation=fore[0]
            turn=mm(rotation,transpose(fore[0]))
            lower=compose(around(turn,old_wrist,old_wrist),fore)
            target_palm=mm(turn,hand[0])
            if model=="sergei":
                target_palm=qmatrix(qslerp(matrixq(target_palm),matrixq(rotation),amount))
            palm=around(target_palm,wrist,apply(hand,wrist))
            updated=list(samples[i])
            for k,transform in ((2,lower),(3,palm)):
                updated[k]=list(matrixq(transform[0]))+list(transform[1])
            if "fingers" in recipe["parts"]:
                k=recipe["parts"].index("fingers")
                hand_correction=compose(palm,inverse(hand))
                fingers=compose(hand_correction,row[k])
                updated[k]=list(matrixq(fingers[0]))+list(fingers[1])
            fixed.append(updated)
            continue
        else:
            (x,y,z),lift=COLLAR[model]
            direction=unit(add(scale(unit(old_axis),1.-amount),scale(unit((x,y*side,z)),amount)))
            aimed=scale(direction,length(upper_vector))
            arm=around(mm(between(old_axis,aimed),upper[0]),shoulder,anchor)
            raised=add(old_wrist,(.15*length(fore_vector)*amount,0.,lift*length(upper_vector)*amount))
            elbow_at=apply(arm,elbow)
            wanted=unit(sub(raised,elbow_at))
            rotation=mm(between(old_fore,wanted),fore[0])
        lower=around(rotation,elbow,apply(arm,elbow))
        turn=mm(rotation,transpose(fore[0]))
        palm=around(mm(turn,hand[0]),wrist,apply(lower,wrist))
        if model=="merman":
            direction=unit(mv(rotation,fore_vector))
            down=(0.,0.,-1.)
            # Replace the grip twist with a flat, palm-down hand while the
            # gesture is held. Blend back to the original grip at release.
            base_normal=cross(upper_vector,fore_vector)
            flat=mm(basis(direction,down),transpose(basis(fore_vector,base_normal)))
            palm=around(qmatrix(qslerp(matrixq(palm[0]),matrixq(flat),amount)),
                        wrist,apply(lower,wrist))
        updated=list(row)
        updated[1:4]=arm,lower,palm
        if "fingers" in recipe["parts"]:
            k=recipe["parts"].index("fingers")
            if model=="merman":
                knuckles=(7.14,-6.23,.81)
                relax=around(qmatrix(qaxis((1.,0.,-.34),math.radians(20)*amount)),knuckles,knuckles)
                updated[k]=compose(palm,relax)
            else:
                updated[k]=around(mm(turn,row[k][0]),wrist,apply(lower,wrist))
        if neck is not None:
            updated[7]=around(row[7][0],neck,apply(row[0],neck))
        if length(sub(apply(arm,elbow),apply(lower,elbow)))>1e-5 or length(sub(apply(lower,wrist),apply(palm,wrist)))>1e-5:
            raise ValueError(f"{model}: disconnected collar joint")
        fixed.append([list(matrixq(t[0]))+list(t[1]) if k in (1,2,3) or recipe["parts"][k]=="fingers" or (neck is not None and k==7)
                      else samples[i][k] for k,t in enumerate(updated)])
    return {**recipe,"tracks":fixed}


def rest_points(stock,stance):
    from author_oa_taunt_model import VERTEX
    from prepare_taunt_model import surface_sections

    points={}
    for surface in stock.surfaces:
        span=surface[0][5]*VERTEX.size
        data=surface_sections(surface)[3][stance*span:(stance+1)*span]
        for vertex in VERTEX.iter_unpack(data):
            xyz=tuple(v/64 for v in vertex[:3])
            points[xyz]=None
    return points


def revise_penguin(recipe, rows, columns, stock, stance):
    points=rest_points(stock,stance)
    def centroid(role):
        selected=[p for p,row in zip(points,recipe["weights"],strict=True)
                  if max(row,key=lambda v:v[1])[0]==role]
        return tuple(sum(p[axis] for p in selected)/len(selected) for axis in range(3))

    free=[solve_pivot(columns[i],columns[i+1],(0.,0.,0.))[0] for i in range(3)]
    grip=[solve_pivot(columns[0],columns[4],(0.,0.,0.))[0],
          scale(add(centroid(4),centroid(5)),.5),
          scale(add(centroid(5),centroid(6)),.5)]
    arms=((1,free,centroid(3)),(-1,grip,centroid(6)))
    samples=recipe["tracks"]
    revised=[]
    for i in range(len(rows)):
        phase=i/(len(rows)-1)
        if i in (0,len(rows)-1):
            revised.append(samples[i])
            continue
        amount=max(0.,min(1.,phase/.17,(1.-phase)/.22))
        amount=amount*amount*(3.-2.*amount)
        bob=math.sin(2*math.pi*3.0*(phase-.14))*amount
        body=around(qmatrix(qaxis((0,1,0),math.radians(8*bob))),(0,0,2),
                    (0,0,2+.40*bob))
        deltas=[body]
        for side,joints,hand_center in arms:
            shoulder,elbow,wrist=joints
            upper,fore=sub(elbow,shoulder),sub(wrist,elbow)
            normal=unit(cross(upper,fore))
            aimed=(.02,-side*.07,-1.)
            lower=(.05,-side*.13,-1.)
            hinge=unit(cross(aimed,lower))
            q=mm(basis(aimed,hinge),transpose(basis(upper,normal)))
            replacement=mm(basis(lower,hinge),transpose(basis(fore,normal)))
            up=qmatrix(qslerp((1.,0.,0.,0.),matrixq(q),amount))
            low=mm(up,qmatrix(qslerp((1.,0.,0.,0.),matrixq(mm(transpose(q),replacement)),amount)))
            humerus=around(up,shoulder,apply(body,shoulder))
            radius=around(low,elbow,apply(humerus,elbow))
            palm_axis=sub(hand_center,wrist)
            palm_down=(.05,-side*.12,-1.)
            align=between(mv(low,palm_axis),palm_down)
            hand_rot=mm(qmatrix(qslerp((1.,0.,0.,0.),matrixq(align),amount)),low)
            palm=around(hand_rot,wrist,apply(radius,wrist))
            deltas.extend((humerus,radius,palm))
        deltas.append(body)
        revised.append([list(matrixq(m))+list(t) for m,t in deltas])
    return {**recipe,"tracks":revised}
