# SPDX-License-Identifier: GPL-2.0-or-later
"""Author Liz's off-hand for the gauntlet without changing the rifle frames."""
import math
import re
import zipfile
from pathlib import Path
from prepare_local_hq import VERTEX, normal, encode_normal, expanded_frame_bounds
from prepare_hq_models import HEADER, load_model, require


def blend(t):
    t = min(1, max(0, t))
    return t*t*(3-2*t)


def rotate(v, angle, axis):
    x, y, z = v
    a, b, c = axis
    dot = x*a + y*b + z*c
    cross = (b*z-c*y, c*x-a*z, a*y-b*x)
    sn, cs = math.sin(angle), math.cos(angle)
    return [p*cs + q*sn + k*dot*(1-cs) for p, q, k in zip(v, cross, axis)]


def pose(raw):
    mesh = load_model(raw)
    require(mesh.header[4:6] == (200, 2), "expected Liz upper")
    data = []
    for h, source, _ in mesh.surfaces:
        block = bytearray(source)
        for i in range(h[5]):
            # Stock reference pose extends the free arm along positive Y.
            reach = VERTEX.unpack_from(source, h[10]+8*i)[1]/64
            if reach <= 6:
                continue
            elbow = .54 * blend((reach-12)/5)
            shoulder = 1.15 * blend((reach-6)/4)
            for frame in range(133, 140):
                at = h[10]+8*(i+frame*h[5])
                x,y,z,n = VERTEX.unpack_from(source, at)
                vector = [x/64, y/64, z/64]
                direction = normal(n)
                for pivot, angle, axis in (((4.6,3.4,1.1), elbow, (.8,.6,0)),
                                           ((.3,5.8,7.8), shoulder, (0,0,1))):
                    vector = rotate([v-p for p,v in zip(pivot,vector)], angle, axis)
                    vector = [v+p for p,v in zip(pivot,vector)]
                    direction = rotate(direction, angle, axis)
                VERTEX.pack_into(block, at, *(round(v*64) for v in vector), encode_normal(direction))
        data.append(bytes(block))
    return HEADER.pack(*mesh.header)+expanded_frame_bounds(mesh.frames,data)+mesh.tags+b''.join(data)


def generate(base, detail, output):
    root = 'models/players/liz/'
    with zipfile.ZipFile(base) as stock, zipfile.ZipFile(detail) as enhanced:
        cfg = stock.read(root+'animation.cfg')
        # 142 is shared with the rifle attack. 139 is free after ATTACK2.
        cfg, count = re.subn(rb'(?m)^142(?=\s+1\s+0\s+15\s*// TORSO_STAND2)', b'139', cfg)
        require(count==1, 'unrecognized Liz animation bank')
        files = {root+'animation.cfg':cfg}
        for suffix in ('','_hq','_1','_2'):
            key = ('ova/player-lods/' if suffix in ('_1','_2') else '') + root+'upper'+suffix+'.md3'
            files[key] = pose((enhanced if suffix else stock).read(key))
        for key, data in files.items():
            path=output/key
            path.parent.mkdir(parents=True,exist_ok=True)
            path.write_bytes(data)


if __name__ == '__main__':
    import sys
    generate(*map(Path,sys.argv[1:]))
