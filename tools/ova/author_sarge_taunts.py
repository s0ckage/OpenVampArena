#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake Grism Taunt 2.0 poses on the three released OpenArena LODs."""
import json
import math
import sys
from argparse import ArgumentParser
from collections import defaultdict
from statistics import fmean
from pathlib import Path
from zipfile import ZipFile
from hashlib import sha256

from mathutils import Euler, Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from author_oa_taunt_model import TAG,VERTEX,author_clip,clip_interval,smooth
from prepare_hq_models import load_model, require, write_entry
from prepare_taunt_model import CLIPS,compile_clips,surface_sections
from rigged_md3 import skin_pose,translation

Z=(0,0,0)
ID=Matrix.Identity(3)

def pose(spine=Z, free=Z, elbow=Z, palm=Z, head=Z, weapon=Z):
    return spine+free+elbow+palm+head+weapon

idle=pose()
KEYS={
    # The free hand slices past the throat as Grism steps into the threat.
    "offensive":[
        (0,idle),(6,pose(spine=(4,-8,-15),free=(10,-17,9),elbow=(4,-30,8),head=(-4,-2,13))),
        (11,pose(spine=(7,-3,-18),free=(9,-35,16),
                 elbow=(-8,-48,-5),palm=(11,8,-8),head=(0,-7,15))),
        (16,pose(spine=(1,7,18),free=(18,-33,-20),
                 elbow=(-8,-38,-31),palm=(0,4,-28),head=(-4,-4,-16),weapon=(9,-9,3))),
        (21,pose(spine=(2,8,16),free=(16,-31,-20),
                 elbow=(-9,-34,-27),palm=(0,8,-22),head=(-3,-5,-16),weapon=(7,-7,3))),
        (30,pose(spine=(1,4,10),free=(7,-18,-8),
                 elbow=(-6,-14,-13),head=(-4,-2,-8))),
        (36,pose(spine=(0,1,4),free=(3,-8,0),elbow=(0,-6,-5))),
        (44,idle),
    ],
    # Present the receiving hand, draw back the fist, make one contact,
    # pause on contact and separate before returning to the idle stance.
    "defensive": [
        (0,idle+(0,0,0)),
        (7,pose(spine=(2,-3,-6),head=(0,2,4))+(.65,.30,0)),
        (13,pose(spine=(2,-6,-12),head=(-2,6,7))+(1,.7,0)),
        (18,pose(spine=(1,-5,-12),head=(-2,6,7))+(1,1,0)),
        (24,pose(spine=(-3,5,8),head=(1,9,-4))+(1,1,1)),
        (30,pose(spine=(-2,4,7),head=(1,7,-4))+(1,1,1)),
        (36,pose(spine=(0,1,1),head=(0,3,0))+(.50,.50,.65)),
        (44,idle+(0,0,0)),
    ],
    # Alternate directions with a sharp outward shoulder accent.
    "dance":[
        (0,idle),(4,pose(spine=(12,-4,-18),
                        free=(16,-9,17),elbow=(-12,-15,3),head=(-6,4,11),weapon=(-6,8,-7))),
        (8,pose(spine=(-14,5,13),free=(20,12,-4),
                elbow=(8,-28,-12),head=(9,-5,-11),weapon=(7,-8,7))),
        (11,pose(spine=(-12,2,10),free=(24,3,-5),
                 elbow=(7,-26,-10),head=(9,-3,-8),weapon=(4,-6,4))),
        (15,pose(spine=(11,-5,-17),
                 free=(6,-21,21),elbow=(0,-17,-3),head=(-9,4,10),weapon=(-6,6,-5))),
        (18,idle),
        (22,pose(spine=(-8,8,14),free=(26,9,-12),
                 elbow=(10,-19,-15),head=(7,-5,-10),weapon=(5,-9,5))),
        (26,pose(spine=(13,-7,-18),free=(10,-15,22),
                 elbow=(-5,-21,13),head=(-10,5,15),weapon=(-5,8,-6))),
        (29,pose(spine=(13,-6,-15),free=(7,-17,18),
                 elbow=(-5,-18,13),head=(-8,5,13),weapon=(-4,6,-6))),
        (33,pose(spine=(-12,5,20),free=(26,-16,-12),
                 elbow=(8,-20,-5),head=(5,-4,-15),weapon=(5,-6,5))),
        (36,pose(spine=(1,5,-2),free=(28,-42,12),elbow=(12,-14,-7),head=(0,-6,0))),
        (39,pose(spine=(-3,4,8),free=(22,-26,7),elbow=(6,-11,-7),head=(2,-4,-5))),
        (44,idle),
    ],
    # Look and point at the floor, shake the head, then wave it off.
    "mockery":[
        (0,idle),(7,pose(spine=(-4,16,-3),
                        free=(12,23,6),elbow=(12,-18,-2),palm=(8,13,-9),head=(4,23,8))),
        (12,pose(spine=(-5,28,-11),free=(19,24,4),
                 elbow=(10,-19,-12),palm=(6,10,-16),head=(3,13,22),weapon=(-6,9,4))),
        (17,pose(spine=(-5,27,-10),free=(19,24,4),
                 elbow=(10,-19,-12),palm=(6,10,-16),head=(3,14,-18),weapon=(-6,9,4))),
        (22,pose(spine=(-4,26,-9),free=(18,22,4),
                 elbow=(9,-18,-12),palm=(6,10,-16),head=(4,12,19),weapon=(-6,7,4))),
        (29,pose(spine=(-3,-8,18),free=(31,-30,20),
                 elbow=(7,-26,-12),palm=(14,18,8),head=(6,7,-22),weapon=(5,-4,-3))),
        (36,pose(spine=(0,-4,8),free=(15,-11,6),
                 elbow=(3,-12,-4),palm=(5,6,4),head=(3,4,-9))),
        (44,idle),
    ],
}

def rotate_at(point, values):
    rot=Euler(tuple(math.radians(a) for a in values)).to_matrix().to_4x4()
    return translation(point) @ rot @ translation(-Vector(point))

# Shoulder, elbow and wrist centres in the stock relaxed pose. Reuse
# welded vertex correspondence to transfer those centres to the gun pose.
RELAXED_ARMS = {
    "R": ((-4.8,7.5,9.9),(-1.75,9.9,4.6),(3.75,10.6,-1.5)),
    "L": ((-4.6,-7.2,9.8),(-5.5,-9.4,3.7),(-.55,-9.8,-1.35)),
}


def model_points(model, frame):
    surface, = model.surfaces
    stream = surface_sections(surface)[3]
    stride = surface[0][5] * VERTEX.size
    return [tuple(v/64 for v in row[:3]) for row in
            VERTEX.iter_unpack(stream[frame*stride:(frame+1)*stride])]


def anatomy(model, frame):
    neutral = model_points(model,152)
    posed = model_points(model,frame)
    adjacency = defaultdict(set)
    for triangle in surface_sections(model.surfaces[0])[4]:
        a,b,c = (neutral[i] for i in triangle)
        for x,y in ((a,b),(b,c),(c,a)):
            adjacency[x].add(y)
            adjacency[y].add(x)
    pending = set(neutral)
    groups = []
    while pending:
        first = min(pending)
        pending.remove(first)
        group = {first}
        stack = [first]
        while stack:
            neighbours = adjacency[stack.pop()] & pending
            group.update(neighbours)
            pending.difference_update(neighbours)
            stack.extend(sorted(neighbours))
        groups.append(group)

    require(len(groups) == 5, f"Expected separate torso, sleeves and pauldrons: {len(groups)}")
    parts = {}
    for group in groups:
        ys = [point[1] for point in group]
        if min(ys)<0<max(ys):
            name = "body"
        else:
            side = "R" if min(ys)>0 else "L"
            name = side + ("_plate" if min(p[2] for p in group)>6 else "_arm")
        if name in parts:
            raise ValueError(f"Duplicate Grism torso component {name}")
        parts[name] = group
    lookup = {p:q for p,q in zip(neutral,posed,strict=True)}
    weights = {}
    arms = {}
    pinned = set()
    for side,centres in RELAXED_ARMS.items():
        shoulder,elbow,wrist = (Vector(p) for p in centres)
        neutral_arm = parts[side+"_arm"]

        def transfer(p):
            nearest = sorted(neutral_arm, key=lambda x:((Vector(x)-p).length_squared,x))[:8]
            mass = 0
            shift = Vector((0,0,0))
            for x in nearest:
                w = 1/max(.1,(Vector(x)-p).length_squared)
                shift += (Vector(lookup[x])-Vector(x))*w
                mass += w
            return p + shift / mass

        # Length along the centreline preserves which material belongs
        # to the skin at each flexion crease even if the arm is across
        # the chest in the rifle stance.
        first = elbow-shoulder
        second = wrist-elbow
        for p in sorted(neutral_arm):
            point = Vector(p)
            upper_axis = first.normalized()
            lower_axis = second.normalized()
            aa = (point-shoulder).dot(upper_axis)
            bb = (point-elbow).dot(lower_axis)
            a = shoulder+upper_axis*max(0,min(first.length,aa))
            b = elbow+lower_axis*max(0,bb)
            along = bb if (point-b).length_squared < (point-a).length_squared else aa-first.length
            elbow_w = smooth((along+3.4)/6.8)
            wrist_w = smooth((along-second.length+2.0)/4.0)
            if along > second.length+2.0:
                pinned.add(lookup[p])
            weights[lookup[p]] = {
                side+"_upper": 1-elbow_w,
                side+"_forearm": elbow_w*(1-wrist_w),
                side+"_hand": elbow_w*wrist_w,
            }
        for p in parts[side+"_plate"]:
            weights[lookup[p]] = {side+"_plate":1}
        digits = sorted(neutral_arm, key=lambda p:((Vector(p)-wrist).dot(second.normalized()),p))[-13:]
        contact = Vector(tuple(fmean(axis) for axis in zip(*(lookup[p] for p in digits))))
        centres = tuple(transfer(p) for p in (shoulder,elbow,wrist))
        arms[side] = (*centres, contact)

    for p in parts["body"]:
        weights[lookup[p]] = {"chest":1}
    graph = {lookup[p]:tuple(sorted({lookup[q] for q in links} - {lookup[p]}))
             for p,links in adjacency.items()}
    # Smooth within the welded original shells. Keep the distal parts
    # rigid so each hand still reaches the target set by the joint chain.
    for _ in range(8):
        smoothed = weights.copy()
        for point,added in graph.items():
            row = weights[point]
            if point in pinned or len(row)==1 or not added:
                continue
            smoothed[point] = {bone:.45*amount+.55*fmean(weights[n][bone] for n in added)
                               for bone,amount in row.items()}
        weights=smoothed
    tags = {"stance": frame}
    size = TAG.size * model.header[5]
    for label,x,y,z,*axis in TAG.iter_unpack(model.tags[frame*size:(frame+1)*size]):
        name=label.partition(b"\0")[0]
        tags[name] = Vector((x,y,z))
        if name == b"tag_weapon":
            tags["weapon_direction"] = Vector(axis[:3])
    return weights, arms, tags


def arm_to(arm, wrist_target, contact_target, amount, guide, weapon_direction=None):
    shoulder, elbow, wrist, contact = arm
    u = elbow-shoulder
    v = wrist-elbow
    target = wrist.lerp(wrist_target, amount)
    aim = target-shoulder
    d = max(abs(u.length-v.length)+.01,min(u.length+v.length-.02,aim.length))
    axis = aim.normalized()
    target = shoulder+axis*d
    pole = u.normalized().lerp(guide.normalized(), amount)
    side = (pole-axis*pole.dot(axis)).normalized()
    joint_axis = (u.length_squared + d*d - v.length_squared)/(2*d)
    joint = shoulder + axis*joint_axis + side*math.sqrt(max(0,u.length_squared-joint_axis*joint_axis))

    first = u.rotation_difference(joint-shoulder)
    second = (first@v).rotation_difference(target-joint) @ first
    restored = second @ (contact-wrist)
    aimed = contact_target-target
    wrist_rotation = restored.rotation_difference(aimed).slerp(ID.to_quaternion(), 1-amount) @ second
    if weapon_direction is not None:
        direction = (wrist_rotation @ (contact-wrist)).normalized()
        gun = wrist_rotation @ weapon_direction
        lowered = Vector((1,-.45,-1.5))
        gun -= direction * gun.dot(direction)
        lowered -= direction * lowered.dot(direction)
        # Twist around the hand's existing long axis and leave the contact
        # point in place. The weapon still follows the original hand tag.
        if gun.length_squared > 1e-6 and lowered.length_squared > 1e-6:
            turn = math.atan2(direction.dot(gun.cross(lowered)), gun.dot(lowered))
            shoulder_limit=math.radians(65)*amount
            turn=max(-shoulder_limit,min(shoulder_limit,turn))
            wrist_rotation = Matrix.Rotation(turn,3,direction).to_quaternion() @ wrist_rotation
    return (
        translation(shoulder) @ first.to_matrix().to_4x4() @ translation(-shoulder),
        translation(joint) @ second.to_matrix().to_4x4() @ translation(-elbow),
        translation(target) @ wrist_rotation.to_matrix().to_4x4() @ translation(-wrist),
    )


def upper(values, arms, tags):
    spine, free, elbow, palm, head, weapon = (values[i:i+3] for i in range(0, 18, 3))
    chest = rotate_at((0,0,2),spine)
    r_shoulder,r_elbow,r_wrist,_ = arms["R"]
    l_shoulder,_,_,_ = arms["L"]
    if len(values) > 18:
        present, prepare, strike = values[18:]
        palm_target = Vector((10.0,.65,6.1))
        palm_wrist = Vector((8.9,4.5,5.6))
        fist_wrist = Vector((6.2,-7.7,6.9)).lerp(Vector((8.2,-3.2,7.0)),strike)
        fist_target = Vector((10.0,-6.5,7.3)).lerp(Vector((10.0,.65,6.1)),strike)
        # The same point of contact needs different approaches in the
        # two released idle poses. Ease in the correction with the strike.
        if tags["stance"] == 152:
            clearance = Vector((2,-2.7,1.6))*strike
            fist_wrist += clearance
            fist_target += clearance
        else:
            receive = Vector((-1.7,.4,.2))*strike
            palm_wrist += receive
            palm_target += receive
        r1,r2,rh = arm_to(arms["R"],palm_wrist,palm_target,present,Vector((0,1,-1)))
        l1,l2,lh = arm_to(arms["L"],fist_wrist,fist_target,prepare,Vector((0,-1,-1)),tags["weapon_direction"])
        plate = []
        for bone,pivot in ((r1,r_shoulder),(l1,l_shoulder)):
            reduced = ID.to_quaternion().slerp(bone.to_quaternion(),.55)
            plate.append(translation(pivot) @ reduced.to_matrix().to_4x4() @ translation(-pivot))
        rp,lp = plate
    else:
        r1 = rotate_at(r_shoulder,free)
        r2 = r1 @ rotate_at(r_elbow,elbow)
        rh = r2 @ rotate_at(r_wrist,palm)
        l1 = rotate_at(l_shoulder,weapon)
        l2=lh=l1
        rp = rotate_at(r_shoulder,tuple(a*.48 for a in free))
        lp = rotate_at(l_shoulder,tuple(a*.48 for a in weapon))
    look = chest @ rotate_at(tags[b"tag_head"],head)
    return {
        "chest": chest, "R_upper": chest@r1, "R_forearm":chest@r2,
        "R_hand":chest@rh, "R_plate":chest@rp,
        "L_upper":chest@l1,"L_forearm":chest@l2,
        "L_hand":chest@lh,"L_plate":chest@lp,
        b"tag_head":look, b"tag_weapon":chest@lh,
    }



def binding(model, frame):
    weights, arms, tags = anatomy(model, frame)
    mobility = {point: max((4 * weight * (1 - weight) for weight in row.values()), default=0)
                for point, row in weights.items()}
    return skin_pose(model, frame, weights, lambda key: upper(key, arms, tags), mobility)


RIG_SHA256 = "c377d401990d3d6ce51b0a45426dd3e728a1d99e6c58d002b64ec77eca98c78d"
STOCK_SHA256 = "5bf50ed038fe8098f32e2e9bec7184a763ae2030c8feccef1e8448f6bd7d027f"


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("rig", type=Path, help="Original OpenArena Grism reanimate6.blend")
    parser.add_argument("stock", type=Path, help="Pinned OpenArena pak0.pk3")
    parser.add_argument("output", type=Path, help="New Grism companion PK3")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    require(not args.output.exists(), "Use a fresh output path")
    require(sha256(args.rig.read_bytes()).hexdigest() == RIG_SHA256, "Unexpected Grism source rig")
    require(sha256(args.stock.read_bytes()).hexdigest() == STOCK_SHA256, "Unexpected Grism source package")
    p="models/players/sarge/"
    staged={}
    meta={}
    with ZipFile(args.stock) as package:
        for suffix in ("", "_1", "_2"):
            stock = load_model(package.read(p + "upper" + suffix + ".md3"))
            banks = []
            for frame in (151, 152):
                deform = binding(stock, frame)
                banks.append([author_clip(stock, name, frame, KEYS[name], deform) for name in CLIPS])
            encoded, ranges = compile_clips(stock, banks[0], gauntlet_clips=banks[1])
            staged[p + "upper_taunt" + suffix + ".md3"] = encoded
            meta["upper" + suffix] = ranges
            print("upper", suffix, sha256(encoded).hexdigest(), flush=True)
            require([row["count"] for row in ranges.values()] == [45] * (2 * len(CLIPS)),
                    "Unexpected Grism torso frame count")
    staged[p+"upper_taunt.cfg"]=("OVA_TAUNT_3\n"+"".join(
        f"{name} {row['first']} {row['count']} {clip_interval(row['count'])}\n" for name,row in meta["upper"].items() if name in CLIPS)).encode()
    staged["ova/taunts/sarge-source.json"]=(json.dumps({"stock_sha256":STOCK_SHA256,"rig_sha256":RIG_SHA256,
           "assets":"OpenArena Grism; stock directory sarge","parts":meta},indent=2)+"\n").encode()
    with ZipFile(args.output,"x") as package:
        for name,data in sorted(staged.items()):
            write_entry(package,name,data)

    with ZipFile(args.output) as package:
        require(package.testzip() is None, "Grism package CRC failure")


if __name__ == "__main__":
    main()
