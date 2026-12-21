"""Race V1.6: clean-wall collision envelope and skyborne route variants.

The source test is geometric, not a substitute for a live OVA Pmove/playtest.
No proprietary map data. Extra routes use non-overlapping original convex brushes.
"""
from __future__ import annotations
import math
from randomness import RNG
from geometry import Spatial,polygons_overlap

INDOOR={'precision_tunnel','portal_transfer','lift_deck','drop_shaft','vertical_lift','plasma_field'}

def resolve_style(options):
    mode=options.get('course_style','arena')
    if mode=='auto':
        # Deterministic thematic identity per seed, not per frame/chapter.
        mode=['arena','arena','hybrid','open'][RNG(options['seed'],'v16-sky-theme').next(4)]
    if mode not in ('arena','open','hybrid'):raise ValueError('Invalid course style: '+mode)
    return mode

def exposure(style,chapter,seed):
    if chapter['kind'] in INDOOR or chapter['kind']=='spiral':return False
    if style=='open':return True
    if style=='arena':return False
    return RNG(seed,'v16-exposure-chapter-'+str(chapter['id'])).next(4)!=0

def _node_at(ns,skipped,station):
    from race import interpolate
    for i,(a,b) in enumerate(zip(ns,ns[1:])):
        if i in skipped or b.s-a.s<.001:continue
        if a.s-.0001<=station<=b.s+.0001:
            return interpolate(a,b,max(0,min(1,(station-a.s)/(b.s-a.s))))
    raise ValueError('Off-route station')

def add_open_frames(scene,ns,sections,skipped,joined=False,bridge_supports=False):
    """Massive gate to an actual indoor module; no material crosses the player hull.

    Frames exist only on the OUTSIDE of the smooth inner wall, except their
    upper lintels, which start at or above the existing ceiling surface.
    """
    from race import sweep
    records=[]
    for m in sections:
        if m['kind'] not in INDOOR:continue
        for is_exit in (False,True):
            station=m['end_s']-min(32,m['length']*.04) if is_exit else m['start_s']+min(32,m['length']*.04)
            p=_node_at(ns,skipped,station)
            h=352 if m['kind']=='precision_tunnel' and not is_exit else 512
            # Tunnel mouth is at 512 in V1.5 except within the narrowed throat;
            # lintel at 512 avoids accidentally lowering the 352u throat roof.
            h=512
            from race import moved
            t=[p];moved(t,44,module=p.module);q=t[-1]
            for side in (-1,1):
                a=sorted((side*(p.width/2+32),side*(p.width/2+112)))
                b=sorted((side*(q.width/2+32),side*(q.width/2+112)))
                pier_top=h+128 if joined else h+176
                scene.add(sweep(p,q,*a,*b,-48,pier_top,'bevel_dark','wall','shaft' if joined else 'caulk',tag='sky indoor portal pier',detail=True))
                top_a=sorted((side*(p.width/2+21),side*(p.width/2+120)))
                top_b=sorted((side*(q.width/2+21),side*(q.width/2+120)))
                scene.add(sweep(p,q,*top_a,*top_b,h+160,h+190,'bevel_metal','bevel_dark','caulk',tag='sky indoor portal crest',detail=True))
            scene.add(sweep(p,q,-p.width/2-120,p.width/2+120,-q.width/2-120,q.width/2+120,h+128,h+160,'bevel_metal','bevel_dark','caulk',tag='sky indoor portal arch',detail=True))
            # Four original, seed-dependent arena portal profiles. All extra
            # silhouettes are above the 512u running clearance or fully
            # outside the road edge; no surprise collision on the wall face.
            arch=('monument','crowned-towers','ribbed-jambs','high-bridge')[(m['variant']+m['id'])%4]
            if arch=='crowned-towers':
                for side in (-1,1):
                    aa=sorted((side*(p.width/2+46),side*(p.width/2+94)))
                    bb=sorted((side*(q.width/2+46),side*(q.width/2+94)))
                    scene.add(sweep(p,q,*aa,*bb,h+190,h+(530 if joined else 560),'wall','bevel_dark','caulk',tag='sky portal tower',detail=True))
                    scene.add(sweep(p,q,*aa,*bb,h+530,h+582,'bevel_metal','bevel_dark','caulk',tag='sky portal tower top',detail=True))
            elif arch=='ribbed-jambs':
                for side in (-1,1):
                    for delta in (44,70,96):
                        aa=sorted((side*(p.width/2+delta),side*(p.width/2+delta+9)))
                        bb=sorted((side*(q.width/2+delta),side*(q.width/2+delta+9)))
                        scene.add(sweep(p,q,*aa,*bb,h+(190 if joined else 156),h+360,'bevel_dark','wall','caulk',tag='sky portal rib',detail=True))
            elif arch=='high-bridge':
                if bridge_supports:
                    for side in (-1,1):
                        aa=sorted((side*(p.width/2+56),side*(p.width/2+102)))
                        bb=sorted((side*(q.width/2+56),side*(q.width/2+102)))
                        scene.add(sweep(p,q,*aa,*bb,h+190,h+286,'bevel_dark','wall','caulk',
                                        tag='sky portal bridge bearing',detail=True))
                scene.add(sweep(p,q,-p.width/2-108,p.width/2+108,-q.width/2-108,q.width/2+108,
                                h+286,h+318,'bevel_metal','portal_jamb','caulk',tag='sky portal upper bridge',detail=True))
            records.append(dict(chapter=m['id'],kind=m['kind'],end='out' if is_exit else 'in',variant=arch,
                                station=round(station,1),arch_height_u=h+190,free_walkway_width_u=round(p.width,1)))
    scene.metadata['open_transition_frames']=records
    return records

def _left_right(p,d):
    a=math.radians(p.heading)
    return (p.x+math.cos(a)*d,p.y-math.sin(a)*d)

def add_side_routes(scene,ns,chapters,skipped,options):
    """Optional upper/lower sideways alternate course, never a forced progression.

    Both ends meet the outside edge of the primary straight roadway. The
    elevated/lowered lane departs laterally, runs in parallel and reconnects.
    It does not pretend to be the shortest possible path through every turn.
    """
    from race import sweep,footprint
    from geometry import prism
    style=scene.metadata['course_style'];preference=options.get('side_routes','auto')
    if preference=='off' or style=='arena':scene.metadata['side_routes']=[];return []
    occupied=[(a,b) for i,(a,b) in enumerate(zip(ns,ns[1:])) if i not in skipped]
    records=[]
    for m in chapters:
        if m['kind'] not in ('ground_run','tactical_bypass','descent','climb') or not m['exposed']:continue
        if preference=='auto' and RNG(options['seed'],'side-lane-'+str(m['id'])).next(3)==0:continue
        if len(records)>=3:break
        s=m['start_s'];L=m['length']
        if L<950:continue
        step=(.17,.32,.44,.56,.70,.84)
        nodes=[_node_at(ns,skipped,s+f*L) for f in step]
        # Slopes are shallow; the width stays >=128 u and never shrinks midair.
        height=64 if m['kind'] in ('ground_run','climb') else -64
        sign=m['side'];sidewidth=128.
        clearance=max(n.width for n in nodes)*.5
        offsets=[clearance+64,clearance+144,clearance+216,clearance+216,clearance+144,clearance+64]
        heights=[0,height*.5,height,height,height*.5,0]
        shifted=[]
        for n,o,z in zip(nodes,offsets,heights):
            from dataclasses import replace
            x,y=_left_right(n,sign*o)
            shifted.append(replace(n,x=x,y=y,z=n.z+z,width=sidewidth))
        # Do not let the secondary lane collide with a different nearby chapter.
        # Only the first/last 128u approach overlaps the main road by an edge.
        segments=list(zip(shifted,shifted[1:]));intrudes=False
        for p,q in segments:
            a=footprint(p,q,-64,64,-64,64)
            for other_a,other_b in occupied:
                if other_b.module==m['id']:continue
                b=footprint(other_a,other_b,-other_a.width*.5-60,other_a.width*.5+60,-other_b.width*.5-60,other_b.width*.5+60)
                if polygons_overlap(a,b):intrudes=True;break
            if intrudes:break
        if intrudes:continue
        decks=[]
        for p,q in segments:
            # Convex inclined rail-free deck. It is built from real platforms,
            # not a decorative stripe floating in the void.
            decks.append(sweep(p,q,-sidewidth/2,sidewidth/2,-sidewidth/2,sidewidth/2,-36,0,
                               'platform','shaft','caulk',tag='open alternate side deck'))
        # Collision check against existing world solids: allow the attachment at
        # either end, but never a remote building in the center half.
        solid=Spatial(scene.brushes)
        for p,q in segments[1:-1]:
            t=(p.x+q.x)/2,(p.y+q.y)/2,(p.z+q.z)/2
            if solid.blocked((t[0],t[1],t[2]+36),(16,16,18)):intrudes=True;break
        if intrudes:continue
        scene.brushes.extend(decks)
        for p,q in segments:
            for f in (.25,.5,.75):
                x=p.x+(q.x-p.x)*f;y=p.y+(q.y-p.y)*f;z=p.z+(q.z-p.z)*f
                scene.probe_points.append((x,y,z))
        records.append(dict(chapter=m['id'],kind=m['kind'],side='right' if sign>0 else 'left',
                            elevation_u=height,width_u=sidewidth,offset_u=round(max(offsets),1),
                            path_start_u=round(s+step[0]*L,1),path_end_u=round(s+step[-1]*L,1),
                            deck_segments=len(decks),access='open on both ends; never a required shortcut'))
    scene.metadata['side_routes']=records
    return records

def add_sky_boundary_and_reset(scene):
    if scene.metadata.get('course_style')=='arena':scene.metadata['open_drop_reset']=None;return
    # Use six sky surface boundaries for a complete horizon; keep the lower
    # world floor covered by a full-area death trigger to avoid stranded falls.
    from geometry import box
    for br in scene.brushes:
        if br.tag in ('outer west','outer east','outer south','outer north','outer top','outer bottom'):
            for face in br.faces:face.material='sky'
    lo,hi=scene.metadata['outer_bounds'];z0=lo[2]
    ground=scene.metadata.get('exterior_ground_z',z0)
    if ground>z0:
        scene.add(box(lo[0],hi[0],lo[1],hi[1],z0,ground,'shaft','exterior ground',top='race_grid',bottom='shaft'))
    reset=box(lo[0]+64,hi[0]-64,lo[1]+64,hi[1]-64,ground+35,ground+155,'trigger','open sky fall reset',solid=False,bottom='trigger')
    scene.brush_entity('trigger_hurt',reset,dmg='10000')
    scene.metadata['open_drop_reset']=dict(below_world_min_u=z0,trigger_z_range=[ground+35,ground+155],
                                         enabled=True,warning='Out-of-track fall death; no immediate teleport or fake invisible wall')

def verify_glide_walls(scene,ns,chapters,skipped):
    """Source sample across the boundary verifies no inward decorative step.

    The sample is taken inside by 30 units, with a 1u hull. It deliberately
    ignores turns' material changes and isn't a full dynamic corner PMove test.
    """
    from race import interpolate
    sp=Spatial(scene.brushes);total=0;skipped_open=0
    for i,(a,b) in enumerate(zip(ns,ns[1:])):
        if i in skipped or b.s-a.s<1:continue
        m=chapters[b.module] if b.module>=0 and b.module<len(chapters) else None
        if not m or m['kind'] in ('platform_field','island_canyon','portal_transfer','lift_deck'):continue
        p=interpolate(a,b,.5)
        for sign in (-1,1):
            for h in (60,160,260):
                x,y=_left_right(p,sign*(p.width*.5-30))
                if sp.blocked((x,y,p.z+h),(1,1,1)):
                    raise ValueError('Wall step projects into runner clearance: chapter %d section %d side %d z %d'%(m['id'],i,sign,h))
                total+=1
        if m['exposed']:skipped_open+=1
    scene.metadata['glide_wall_audit']=dict(source_clearance_sample_pass=True,samples=total,
        exposed_chords=skipped_open,inner_wall_projection_allowance_u=0,
        model='Sampled no-steps; do not claim live game movement or full corner continuity')
    return scene.metadata['glide_wall_audit']

def add_corner_shortcuts(scene,ns,chapters,skipped,options):
    """True shorter inner-corner bridges on selected exposed 90/180 degree turns.

    Unlike parallel side paths, the chord is geometrically shorter than the
    normal arc. Both ends physically connect into an existing road deck.
    Source overlap limits reject nearby courses; no fake teleport shortcut.
    """
    from race import sweep,Node
    from geometry import polygons_overlap
    from dataclasses import replace
    records=[]
    if options.get('side_routes','auto')=='off':scene.metadata['corner_shortcuts']=records;return records
    for m in chapters:
        if m['kind'] not in ('turn90','hairpin180') or not m.get('exposed') or m.get('spatial_curve'):continue
        if options.get('side_routes','auto')=='auto' and RNG(options['seed'],'corner-skip-'+str(m['id'])).next(4)==0:continue
        length=m['length'];start=m['start_s']+.19*length;end=m['end_s']-.19*length
        p=_node_at(ns,skipped,start);q=_node_at(ns,skipped,end)
        inner=1 if m['angle'][0]>0 else -1
        off=inner*(min(p.width,q.width)*.5+12)
        x0,y0=_left_right(p,off);x1,y1=_left_right(q,off)
        direct=math.hypot(x1-x0,y1-y0);along=end-start
        if direct<200 or direct>along*.82:continue
        # Check footprint against unrelated chapters and the long middle of
        # the same main turn; genuine shortcut should span a clear inner void.
        ux,uy=(x1-x0)/direct,(y1-y0)/direct;nx,ny=uy,-ux
        def polygon(a,b,width=60):
            return [(x0+ux*a+nx*width,y0+uy*a+ny*width),
                    (x0+ux*b+nx*width,y0+uy*b+ny*width),
                    (x0+ux*b-nx*width,y0+uy*b-ny*width),
                    (x0+ux*a-nx*width,y0+uy*a-ny*width)]
        middle=polygon(direct*.23,direct*.77)
        obstructed=False
        for i,(a,b) in enumerate(zip(ns,ns[1:])):
            if i in skipped or b.module<0:continue
            if b.module==m['id'] and (b.s<start+.15*length or a.s>end-.15*length):continue
            from race import footprint
            existing=footprint(a,b,-a.width*.5-12,a.width*.5+12,-b.width*.5-12,b.width*.5+12)
            if polygons_overlap(middle,existing):obstructed=True;break
        if obstructed:continue
        # A low, broad ramp smoothly rises to a 20u cantilever and returns.
        # All texture changes belong to the deck; none create wall ledges.
        yaw=math.degrees(math.atan2(x1-x0,y1-y0));frac=(0,.20,.80,1);alt=(0,20,20,0)
        points=[Node(x0+(x1-x0)*t,y0+(y1-y0)*t,p.z+z,yaw,112,p.s+direct*t,m['id']) for t,z in zip(frac,alt)]
        decks=[sweep(a,b,-56,56,-56,56,-32,0,'platform','shaft',tag='inner corner shortcut',detail=False) for a,b in zip(points,points[1:])]
        sp=Spatial(scene.brushes)
        if any(sp.blocked(((a.x+b.x)/2,(a.y+b.y)/2,(a.z+b.z)/2+32),(12,12,16)) for a,b in zip(points[1:-1],points[2:-1])):continue
        scene.brushes.extend(decks)
        for a,b in zip(points,points[1:]):
            for t in (.25,.5,.75):scene.probe_points.append((a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t))
        records.append(dict(chapter=m['id'],kind=m['kind'],chord_u=round(direct,1),
                            bypassed_original_u=round(along,1),saved_u=round(along-direct,1),
                            rise_u=20,width_u=112,deck_segments=3,
                            access='inner-corner ramp, optional and visibly open'))
    scene.metadata['corner_shortcuts']=records
    return records
