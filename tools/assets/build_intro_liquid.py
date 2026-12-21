# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake original liquid sprites for the startup scene. Python standard library only."""
import math
from pathlib import Path
from random import Random
import struct

DEST = Path(__file__).resolve().parents[2] / "gamecode/assets/gfx/openvamparena/impact"


def dot(a, b):
    return sum(x*y for x, y in zip(a, b))


def normal(a):
    length = math.sqrt(dot(a, a))
    return tuple(x/length for x in a)


KEY = normal((-0.54, -0.74, 0.66))
FILL = normal((0.75, -0.24, -0.3))


def intersect(origin, ray, shape):
    # Transform the ray to a unit sphere. Keep its original parameterization.
    x, y, z, rx, ry, rz = shape
    u, v, w = (origin[0]-x)/rx, (origin[1]-y)/ry, (origin[2]-z)/rz
    a, b, c = ray[0]/rx, ray[1]/ry, ray[2]/rz
    k = a*a+b*b+c*c
    h = u*a+v*b+w*c
    delta = h*h-k*(u*u+v*v+w*w-1)
    if delta < 0:
        return math.inf
    t = (-h-math.sqrt(delta))/k
    return t if t > .0001 else math.inf


def trace(origin, ray, shapes, bounce=True):
    nearest, obj = math.inf, None
    for shape in shapes:
        t = intersect(origin, ray, shape)
        if t < nearest:
            obj, nearest = shape, t
    if obj is None:
        return None
    p = tuple(x+nearest*y for x, y in zip(origin, ray))
    n = normal(tuple((p[i]-obj[i])/obj[i+3]**2 for i in range(3)))
    ndv = -dot(n, ray)
    reflected = tuple(ray[i]+2*ndv*n[i] for i in range(3))
    shadows = any(intersect(p, KEY, other) < math.inf for other in shapes if other != obj)
    key = max(0., dot(KEY, n))*(.19 if shadows else 1.)
    rim = max(0., dot(FILL, n))
    # Warm strip light and a cooler, narrow grazing highlight.
    x, y, z = reflected
    # Thin ceiling panels ripple across shallow pools. Keep the broad
    # reflection below the white point so the meniscus remains visible.
    wave = .023*math.sin(19*p[0]+3*p[1])+.013*math.sin(41*p[0]+8*p[1])
    strip = math.exp(-570*(y+.16+wave)**2-1.9*x*x)*max(0.,z)
    gloss = (218*max(0., dot(KEY, reflected))**38 + 121*strip +
             113*math.exp(-95*(x+.62)**2-5*(y+.26)**2)*max(z, 0))
    if shadows:
        gloss *= .09
    edge = max(0., dot(FILL, reflected))**45*164
    other = trace(p, reflected, shapes, False) if bounce else None
    if other is not None:
        gloss = 0
        edge = 0
    light = .25+.56*key+.23*rim+.2*(1-ndv)**3
    return tuple(light*a+gloss*b+edge*c+(.28*other[i] if other else 0)
                 for i,(a,b,c) in enumerate(((143,1,.65),(7,.88,.8),(12,.78,1))))


def bake(name, w, h, shapes):
    data = bytearray(struct.pack("<BBB5x4xHHBB", 0, 0, 2, w, h, 32, 40))
    for y in range(h):
        row = [obj for obj in shapes if abs((2*y+1)/h-1-obj[1]) <= obj[4]+1/h]
        for x in range(w):
            origin = ((2*x+1)/w-1,(2*y+1)/h-1,4)
            if name == "flare":
                r = math.hypot(*origin[:2])
                data.extend((128,209,255,int(245*max(0.,1-r)**4)))
                continue
            if not any(abs(origin[0]-obj[0]) < obj[3] for obj in row):
                data.extend((5,3,45,0))
                continue
            color = trace(origin, (0,0,-1), shapes)
            if color is None:
                data.extend((5,3,45,0))
            else:
                data.extend(min(255, round(x)) for x in reversed(color))
                data.append(255)
    (DEST / (name+".tga")).write_bytes(data)


def main():
    DEST.mkdir(parents=True, exist_ok=True)
    rand = Random(4183)
    bake("bead", 80, 80, [(0,0,0,.92,.91,.85)])
    bake("flare", 96, 96, [])
    for i in range(3):
        blobs = [(-.06, .05, 0, .46, .40, .35)]
        for j in range(10):
            theta = j*2.4+i
            radius = rand.uniform(.29,.69)
            u = rand.uniform(.07,.25)
            blobs.append((radius*math.cos(theta),radius*math.sin(theta),rand.uniform(-.1,.04),
                          u,u*rand.uniform(.52,1.1),u*.9))
        bake("spray%d"%i,128,128,blobs)
    # Irregular shallow lobes at the contact line, lit by reflected panels.
    shapes = [(0,.04,0,.69,.45,.22)]
    for j in range(24):
        x = rand.uniform(-.88,.88)
        w = rand.uniform(.032,.20)
        shapes.append((x,rand.uniform(-.26,.34),rand.uniform(-.08,.12),
                       min(w,.98-abs(x)),rand.uniform(.16,.41),rand.uniform(.035,.13)))
    bake("pool",512,96,shapes)


if __name__ == "__main__":
    main()
