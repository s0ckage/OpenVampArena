#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bounded offline BVH reader and forward kinematics for taunt authoring.

No network, Blender, evaluation of source text, or runtime dependency.
Channel order is preserved; units remain those of the source capture.
"""
from array import array
from dataclasses import dataclass
import math
from pathlib import Path
import re

MAX_BYTES = 64 * 1024 * 1024
MAX_JOINTS = 256
MAX_CHANNELS = 768
MAX_VALUES = 8 * 1024 * 1024
CHANNELS = frozenset(a + b for a in "XYZ" for b in ("position", "rotation"))
IDENTITY = ((1.,0.,0.),(0.,1.,0.),(0.,0.,1.))

def multiply(a,b):
    return tuple(tuple(sum(a[i][k]*b[k][j] for k in range(3)) for j in range(3)) for i in range(3))

def rotate(matrix,vector):
    return tuple(sum(row[i]*vector[i] for i in range(3)) for row in matrix)

def rotation(axis,angle):
    s,c=math.sin(math.radians(angle)),math.cos(math.radians(angle))
    return {"X":((1,0,0),(0,c,-s),(0,s,c)),
            "Y":((c,0,s),(0,1,0),(-s,0,c)),
            "Z":((c,-s,0),(s,c,0),(0,0,1))}[axis]

@dataclass(frozen=True)
class Joint:
    name: str
    parent: int
    offset: tuple
    channels: tuple
    first_channel: int

@dataclass(frozen=True)
class Motion:
    joints: tuple
    frames: int
    frame_time: float
    channel_count: int
    values: array

    def world(self,frame):
        if not 0 <= frame < self.frames:raise IndexError("BVH frame outside capture")
        positions=[];matrices=[];start=frame*self.channel_count
        for joint in self.joints:
            pos=list(joint.offset);matrix=IDENTITY
            for i,channel in enumerate(joint.channels):
                value=self.values[start+joint.first_channel+i]
                if channel.endswith("position"):pos["XYZ".index(channel[0])]+=value
                else:matrix=multiply(matrix,rotation(channel[0],value))
            if joint.parent>=0:
                pos=tuple(a+b for a,b in zip(positions[joint.parent],rotate(matrices[joint.parent],pos)))
                matrix=multiply(matrices[joint.parent],matrix)
            positions.append(tuple(pos));matrices.append(matrix)
        return tuple(positions),tuple(matrices)


def parse(data):
    if not data or len(data)>MAX_BYTES or b"\0" in data:raise ValueError("Invalid BVH byte length or NUL")
    text=data.decode("utf-8-sig",errors="strict")
    match=re.search(r"(?m)^\s*MOTION\s*$",text)
    if not match or match.start()>256*1024:raise ValueError("Missing or oversized BVH hierarchy")
    tokens=re.findall(r"[^\s{}]+|[{}]",text[:match.start()]);cursor=0;joints=[];channels=0;seen=set()
    def take(expected=None):
        nonlocal cursor
        if cursor>=len(tokens):raise ValueError("Truncated BVH hierarchy")
        value=tokens[cursor];cursor+=1
        if expected is not None and value!=expected:raise ValueError("Expected BVH token "+expected)
        return value
    def number():
        value=float(take())
        if not math.isfinite(value) or abs(value)>1e6:raise ValueError("Invalid BVH coordinate")
        return value
    def node(parent,kind):
        nonlocal channels
        if len(joints)>=MAX_JOINTS:raise ValueError("Too many BVH joints")
        if kind=="End":take("Site");name=joints[parent].name+".end"
        else:name=take()
        if name in seen or len(name)>128:raise ValueError("Duplicate or oversized BVH joint name")
        seen.add(name);take("{");take("OFFSET");offset=tuple(number() for _ in range(3));first=channels;order=()
        if kind!="End":
            take("CHANNELS");count=int(take())
            if not 1<=count<=6:raise ValueError("Invalid BVH channel count")
            order=tuple(take() for _ in range(count))
            if len(set(order))!=count or not set(order)<=CHANNELS:raise ValueError("Invalid BVH channel name")
            channels+=count
            if channels>MAX_CHANNELS:raise ValueError("Too many BVH channels")
        index=len(joints);joints.append(Joint(name,parent,offset,order,first))
        while cursor<len(tokens) and tokens[cursor]!="}":
            child=take()
            if child not in ("JOINT","End"):raise ValueError("Invalid BVH child")
            node(index,child)
        take("}")
    take("HIERARCHY");take("ROOT");node(-1,"ROOT")
    if cursor!=len(tokens):raise ValueError("Trailing BVH hierarchy data")
    lines=iter(text[match.end():].splitlines())
    def line():
        for value in lines:
            if value.strip():return value.strip()
        raise ValueError("Truncated BVH motion")
    frame_match=re.fullmatch(r"Frames:\s*([0-9]+)",line());time_match=re.fullmatch(r"Frame\s+Time:\s*([0-9.eE+\-]+)",line())
    if not frame_match or not time_match:raise ValueError("Invalid BVH motion header")
    frames=int(frame_match[1]);dt=float(time_match[1])
    if not 1<=frames<=200000 or frames*channels>MAX_VALUES or not math.isfinite(dt) or not .001<=dt<=1:raise ValueError("BVH motion exceeds frame/time budget")
    values=array("f")
    for _ in range(frames):
        row=line().split()
        if len(row)!=channels:raise ValueError("BVH frame channel count mismatch")
        numbers=tuple(float(value) for value in row)
        if any(not math.isfinite(value) or abs(value)>1e7 for value in numbers):raise ValueError("Invalid BVH motion value")
        values.extend(numbers)
    if any(value.strip() for value in lines):raise ValueError("Trailing BVH motion frames")
    return Motion(tuple(joints),frames,dt,channels,values)


def load(path):
    path=Path(path)
    if path.stat().st_size>MAX_BYTES:raise ValueError("BVH source exceeds byte budget")
    return parse(path.read_bytes())
