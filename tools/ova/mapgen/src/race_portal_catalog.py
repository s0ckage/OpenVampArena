"""Twenty deterministic post-teleporter arena layouts.

A recipe is a playable (collision-checked) base chapter plus a distinct physical
architecture. No unowned gameplay entities, proprietary Q4/UT art, or vague
random block obstacles. The continuous route is still validated by race.plan.
"""
from __future__ import annotations
import math

# Five true movement topologies x four different 3-D spatial frames.
# Order stable: seed+configuration selects 0..19; accessible to map authors.
_BASE = (
    ('UPPER-DECK', 'lift_deck'),       # transfer to higher level via pad
    ('CANAL-SPLIT', 'ground_run'),      # elevated and dipped lanes rejoin
    ('ISLAND-RELAY', 'platform_field'),# real missing floor / islands
    ('PRECISION-CHUTE', 'precision_tunnel'), # constrained vertical clearances
    ('SIDE-REBOOST', 'tactical_bypass') # optional side pad, free grounded bypass
)
_ARCH = ('TOWER-GATE', 'BRACED-PORTAL', 'OVERHANG-ARRAY', 'RIBBED-CANYON')
RECIPES = tuple(dict(id='%02d-%s-%s'%(i*4+j+1,name,architecture),
                     core=core,architecture=architecture,number=i*4+j+1)
               for i,(name,core) in enumerate(_BASE) for j,architecture in enumerate(_ARCH))
assert len(RECIPES)==20 and len({r['id'] for r in RECIPES})==20

def decorate_postportal(scene, nodes, sections, skipped):
    """Physical silhouettes outside the player hull and carefully raised
    wall piers. Only the selected chapter receives this unique frame.

    Keep all intra-route details above 220u; never put tiny pads, narrow poles,
    or surprise collision in the ground travel lane. Piers are part of wall.
    """
    from race import sweep,interpolate
    from geometry import prism
    records=[]
    for m in sections:
        typ=m.get('postportal_architecture')
        if not typ:continue
        if m.get('exposed'):
            # The open theme has no physical outer wall to anchor these ribs.
            # Route shape remains the authored post-portal recipe.
            records.append(dict(recipe=m['postportal_recipe'],shape=m['kind'],architecture=typ,
                                wall_frames=0,exposed_open_sky=True,
                                begin_station_u=m['start_s'],end_station_u=m['end_s']))
            continue
        first,last=m['first'],m['last']
        candidates=[]
        for i in range(first,last):
            if i in skipped:continue
            a,b=nodes[i],nodes[i+1]
            if b.s-a.s<45 or abs(b.heading-a.heading)>0.1:continue
            candidates.append((a,b))
        if not candidates:
            raise ValueError('Post-portal recipe has no physical straight frame')
        # Place different combinations at evenly spaced post-portal stations,
        # rather than a repetitive object each fixed number of units.
        fracs={
            'TOWER-GATE':(.24,.70),
            'BRACED-PORTAL':(.17,.43,.83),
            'OVERHANG-ARRAY':(.13,.35,.57,.79),
            'RIBBED-CANYON':(.12,.25,.38,.51,.64,.77,.90),
        }[typ]
        added=0
        for idx, frac in enumerate(fracs):
            st=m['start_s']+m['length']*frac
            pair=min(candidates,key=lambda ab:abs((ab[0].s+ab[1].s)/2-st))
            a,b=pair
            dt=min(40,(b.s-a.s)*.22);t=(a.s+b.s)*.5
            x=interpolate(a,b,max(0,(t-dt/2-a.s)/(b.s-a.s)))
            y=interpolate(a,b,min(1,(t+dt/2-a.s)/(b.s-a.s)))
            if y.s-x.s<8:continue
            # Buttresses contact outer walls; no floor-height protrusion inside.
            for side in (-1,1):
                def sh(n,outer):return side*(n.width/2+outer)
                ll=sorted((sh(x,34),sh(x,62)))
                rr=sorted((sh(y,34),sh(y,62)))
                lo=252 if typ=='RIBBED-CANYON' else 208
                h=512
                scene.add(sweep(x,y,*ll,*rr,lo,h+24,'bevel_dark','wall','caulk',
                                tag='postportal %02d %s wall buttress'%(m['postportal_index'],typ),detail=True))
                # Stepped mast rises high outside the original 512u roof cap.
                if typ=='TOWER-GATE':
                    lower=sorted((sh(x,36),sh(x,112)));upper=sorted((sh(y,36),sh(y,112)))
                    scene.add(sweep(x,y,*lower,*upper,512,880+idx*176,'wall','wall','caulk',
                                    tag='postportal tower main body',detail=True))
                    caplo=sorted((sh(x,30),sh(x,120)));caphi=sorted((sh(y,30),sh(y,120)))
                    scene.add(sweep(x,y,*caplo,*caphi,872+idx*176,904+idx*176,
                                    'bevel_metal','bevel_dark','caulk',tag='postportal tower skyline cap',detail=True))
                elif typ=='BRACED-PORTAL':
                    low=sorted((sh(x,34),sh(x,62)));hi=sorted((sh(y,34),sh(y,62)))
                    scene.add(sweep(x,y,*low,*hi,512,736,'bevel_dark','wall','caulk',
                                    tag='postportal portal side mast',detail=True))
                elif typ=='OVERHANG-ARRAY':
                    low=sorted((sh(x,14),sh(x,94)));hi=sorted((sh(y,14),sh(y,94)))
                    scene.add(sweep(x,y,*low,*hi,552,600+32*(idx%2),
                                    'bevel_metal','wall','caulk',tag='postportal overhang canopy',detail=True))
                else:
                    low=sorted((sh(x,27),sh(x,66)));hi=sorted((sh(y,27),sh(y,66)))
                    scene.add(sweep(x,y,*low,*hi,520,688+48*(idx%3),
                                    'bevel_dark','wall','caulk',tag='postportal canyon fin',detail=True))
                added+=1
            if typ=='BRACED-PORTAL':
                # Through-width high lintel is entirely ABOVE sky/roof ceiling.
                scene.add(sweep(x,y,-x.width/2-64,x.width/2+64,
                                -y.width/2-64,y.width/2+64,736,758,
                                'bevel_metal','bevel_dark','caulk',tag='postportal overhead span',detail=True))
        if not added:raise ValueError('No postportal architectural elements generated')
        records.append(dict(recipe=m['postportal_recipe'],shape=m['kind'],architecture=typ,
                            wall_frames=added,begin_station_u=m['start_s'],end_station_u=m['end_s'],
                            has_stock_gameplay_teleport=True))
    scene.metadata['postportal_3d_structures']=records
    return records
