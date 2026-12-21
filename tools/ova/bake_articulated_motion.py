# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake authored joint transforms onto a matching local MD3."""
from rigid_motion import IDENTITY, REST, qmatrix, apply, blend_transforms
from author_oa_taunt_model import VERTEX, author_clip
from prepare_taunt_model import surface_sections
from prepare_hq_models import require
from repair_taunt_edges import constrain_edges

def bake(stock,stance,first,stop,recipe,**seam_constraints):
    points={}
    for surface in stock.surfaces:
        stride=surface[0][5]*8
        stream=surface_sections(surface)[3][stance*stride:(stance+1)*stride]
        for vertex in VERTEX.iter_unpack(stream):
            xyz=tuple(v/64 for v in vertex[:3]);points.setdefault(xyz,len(points))
    rows=recipe['weights']
    require(len(rows)==len(points),'Incompatible native arm binding')
    weights=[{str(i):w for i,w in row} for row in rows]
    cached_frame=-1
    def pose(point,angles,attachment=None):
        nonlocal cached_frame,transforms,skin
        n=round(angles[0])
        if cached_frame!=n:
            transforms={str(i):(qmatrix(entry[:4]),entry[4:]) for i,entry in enumerate(recipe['tracks'][n])}
            skin=[blend_transforms(transforms,row) for row in weights];cached_frame=n
        if attachment is None:transform=skin[points[tuple(point)]]
        elif attachment==b'tag_head':transform=transforms['7']
        elif attachment==b'tag_weapon':transform=transforms['6']
        else:transform=REST
        return apply(transform,point),transform[0],IDENTITY
    transforms={};skin=[]
    keys=[(i,(i if 0<i<len(recipe['tracks'])-1 else 0,)) for i in range(len(recipe['tracks']))]
    clip=author_clip(stock,'offensive',stance,keys,pose)
    return constrain_edges(stock,clip,first,stop,**seam_constraints)
