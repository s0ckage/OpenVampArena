#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Locally prepared Keel choreography; retained legacy replay variants."""

from author_local_articulated import bake_keel, LOCAL_INPUTS
LOCAL_BAKER = bake_keel

from collections import defaultdict
from math import fsum

from author_oa_taunt_model import IDENTITY, VERTEX, rotate, rotation, smooth
from prepare_hq_models import require
from prepare_taunt_model import surface_sections


MODEL = "keel"
STOCK_DIGESTS = {
    "": "681cc1bad096a9afcf4c90638de659e16bd15ad9684f5e819dd742b81a43f251",
    "_1": "2eea4131dbfb885e61280bce5b6479ac8a130234d10c691d515baf081563fdab",
    "_2": "a8e9edd43d6d60f8ac39e0833ccf5c0bc76abc7dd092134b3b5fda2f6bf09c82",
}

# Torso, weapon arm, and free arm angles in roll, pitch, yaw order.
KEYS = {
    # Turn towards the opponent, hold the point, then draw the same hand
    # through a short, deliberate arc in front of the throat.
    "offensive": [
        (0, IDENTITY + (0,) * 6),
        (5, (3,-4,-8, 4,6,-8, 4,-32,-5, 0,-10,1, 2,-5,-6)),
        (10, (1,-5,-4, 6,11,-13, 2,-66,-12, 1,-18,-8, 1,-6,-3)),
        (17, (1,-5,-4, 6,11,-13, 2,-66,-12, 1,-18,-8, 1,-6,-3)),
        (24, (4,-4,-10, 7,13,-15, 12,-55,10, 8,-36,-20, -2,-8,7)),
        (28, (5,-7,-14, 7,13,-15, 14,-55,14, 10,-44,-25, -4,-9,10)),
        (34, (-4,-6,3, 6,11,-12, 17,-53,-69, 10,-45,-28, 4,-6,-11)),
        (38, (-4,-6,3, 6,11,-12, 17,-53,-69, 10,-45,-28, 4,-6,-11)),
        (44, IDENTITY + (0,) * 6),
    ],
    # Square the body and put the free arm up as a shield, then scan both sides.
    "defensive": [
        (0, IDENTITY), (9, (2, 11, 12, -9, -8, 10, 18, -28, 19)),
        (16, (5, 18, 15, -14, -10, 15, 34, -43, 31)),
        (24, (5, 16, -11, -14, -9, 12, 35, -41, 29)),
        (31, (3, 12, 8, -8, -7, 9, 25, -30, 23)),
        (39, (1, 5, 3, -4, -3, 4, 11, -13, 10)), (45, IDENTITY),
    ],
    # Hold a mechanical lock pose, then make three short ratcheting turns.
    "dance": [
        (0, IDENTITY), (5, (-10, 4, 24, 12, -8, -16, 18, -12, 22)),
        (11, (-10, 4, 24, 12, -8, -16, 18, -12, 22)),
        (15, (12, -3, -16, -14, 9, 13, -19, 12, -17)),
        (21, (12, -3, -16, -14, 9, 13, -19, 12, -17)),
        (25, (-6, 12, 12, 13, -13, -6, 17, -11, 13)),
        (31, (-6, 12, 12, 13, -13, -6, 17, -11, 13)),
        (36, (4, -9, -10, -12, 6, 8, -12, 7, -9)), (44, IDENTITY),
    ],
    # Tilt the chassis like a puzzled scan, then flick the free elbow twice.
    "mockery": [
        (0, IDENTITY), (9, (-17, -9, 18, 5, 7, 9, -8, -8, -11)),
        (16, (-19, -8, 21, 7, 5, 11, -9, -10, -12)),
        (21, (-13, 3, 16, 3, -2, 8, 16, -15, -28)),
        (26, (-14, -4, 15, 5, 2, 7, -5, -9, -13)),
        (31, (-11, 5, 12, 2, -4, 6, 19, -18, -32)),
        (38, (-5, 2, 6, 1, -2, 3, 8, -8, -14)), (44, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon = y < -1.0
    pivot = (-0.6, -6.7 if weapon else 5.9, 14.1)
    reach = max(abs(y + 1.0) - 4.9, x - 7.2, -x - 8.0)
    weight = smooth(reach / 6.2) * smooth((20.0 - z) / 7.9)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    arm = rotation(angles[3:6] if weapon else angles[6:9], weight)
    body = rotation(angles[:3], 0.82 if attachment == b"tag_weapon" else smooth((z + 0.5) / 16.0))
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, arm), pivot))
    return rotate(displaced, body), arm, body


def offensive_pose(stock, idle_frame, relaxed_frame):
    """Bind connected armour shells to a shoulder and elbow in the local model."""
    adjacency = defaultdict(set)
    rest_to_neutral = {}
    for surface in stock.surfaces:
        _, _, _, stream, triangles = surface_sections(surface)
        stride = surface[0][5] * VERTEX.size

        def vertices(frame):
            return [tuple(value / 64 for value in vertex[:3]) for vertex in
                    VERTEX.iter_unpack(stream[frame*stride:(frame+1)*stride])]

        rest = vertices(idle_frame)
        neutral = vertices(relaxed_frame)
        rest_to_neutral.update(zip(rest, neutral, strict=True))
        for triangle in triangles:
            a,b,c = (rest[i] for i in triangle)
            for first,second in ((a,b),(b,c),(c,a)):
                adjacency[first].add(second)
                adjacency[second].add(first)
    require(rest_to_neutral, "Keel torso has no renderable vertices")
    relaxed = rest_to_neutral.values()
    low = tuple(min(axis) for axis in zip(*relaxed))
    high = tuple(max(axis) for axis in zip(*relaxed))
    height = high[2] - low[2]
    require(height > 0 and high[1] > 0 and low[1] < 0, "Keel torso has no limb extent")

    def distance(a,b):
        return fsum((x-y)**2 for x,y in zip(a,b))

    def joint(seed):
        nearby = sorted(rest_to_neutral, key=lambda p: (distance(rest_to_neutral[p],seed),p))[:8]
        center = tuple(fsum(axis)/len(nearby) for axis in zip(*nearby))
        resting = tuple(fsum(axis)/len(nearby) for axis in zip(*(rest_to_neutral[p] for p in nearby)))
        return tuple(s+n-r for s,n,r in zip(seed,center,resting))

    shoulder = joint((0, high[1]*.49, low[2]+height*.66))
    elbow = joint((high[0]*.21, high[1]*.70, low[2]+height*.48))
    grip = joint((0, low[1]*.46, low[2]+height*.62))
    neck = joint((0, 0, low[2]+height*.81))

    # Classify whole connected shells. The point lookup is welded across UV
    # seams, so an armour plate can't stretch along an authored joint crease.
    skin = {}
    pending = set(rest_to_neutral)
    while pending:
        seed = min(pending)
        pending.remove(seed)
        component = [seed]
        for point in component:
            neighbours = adjacency[point] & pending
            pending.difference_update(neighbours)
            component.extend(sorted(neighbours))
        neutral = [rest_to_neutral[p] for p in component]
        ys = [p[1] for p in neutral]
        y = fsum(ys)/len(ys)
        z = fsum(p[2] for p in neutral)/len(neutral)
        # A shell that spans both sides belongs to the torso.
        arm = smooth((y - .16*high[1])/(.30*high[1])) if min(ys) > -.23*high[1] else 0.0
        flex = arm * smooth((low[2]+.77*height-z)/(.27*height))
        weapon = smooth((-y+.05*low[1])/(-.36*low[1])) if max(ys) < -.04*low[1] else 0.0
        for p in component:
            skin[p] = arm,flex,weapon

    def around(point,pivot,matrix):
        return tuple(a+b for a,b in zip(pivot,rotate(tuple(a-b for a,b in zip(point,pivot)),matrix)))

    last_angles = None
    cached = {}
    def joint_pose(point, angles, attachment=None):
        nonlocal last_angles
        if last_angles != angles:
            last_angles = angles
            cached.clear()
        if attachment == b"tag_head":
            look = rotation(angles[12:15],1)
            body = rotation(angles[:3],1)
            return rotate(around(point,neck,look),body), look, body
        if attachment is not None:
            weights = (0, 0, int(attachment == b"tag_weapon"))
        else:
            weights = skin[point]
        if weights not in cached:
            arm,flex,weapon = weights
            forearm = rotation(angles[9:12],flex)
            upper = rotation(angles[6:9],arm)
            weapon_rotation = rotation(angles[3:6],weapon)
            body = rotation(angles[:3],1)
            limb = tuple(tuple(fsum(upper[i][k]*forearm[k][j] for k in range(3)) for j in range(3))
                         for i in range(3)) if arm else weapon_rotation
            cached[weights] = (body,forearm,upper,weapon_rotation,limb)
        body,forearm,upper,weapon_rotation,limb = cached[weights]
        if weights[0]:
            bent = around(around(point,elbow,forearm),shoulder,upper)
        else:
            bent = around(point,grip,weapon_rotation)
        return rotate(bent,body), limb, body

    return joint_pose


TORSO_POSE_FACTORIES = {"offensive": offensive_pose}
