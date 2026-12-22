"""Race: constrained turns and measured movement chapters with actual deck cutouts.
Rejected turns never silently become straights. Timing is recipe-specific.
"""
from __future__ import annotations
from dataclasses import dataclass
from copy import deepcopy
import math
from geometry import Scene,area2,prism,polygons_overlap,Spatial
from map_id import RACE_COMPACT_REVISION, RACE_BANKED_RECIPES, RACE_CENTERLINE_RECIPES, RACE_ANIMATED_GATE_REVISION, RACE_ROUND_DECK_RECIPES, RACE_TRAPDOOR_RECIPES, RACE_ORDERED_RECIPES, RACE_CURVE_RECIPES, RACE_CURVATURE_RECIPES, RACE_DECK_REVISION, RACE_DOUBLE_SPIRAL_REVISION, RACE_ROUTE_REVISION, RACE_SKY_REVISION, RACE_SPATIAL_RECIPES, RACE_SPIRAL_RECIPES, RACE_VARIATION_REVISION
from randomness import RNG
import race_pad_geometry as padgeo
import race_finish_geometry as finishgeo


class RaceChapterPlanError(ValueError):
    """The recipe exhausted its bounded collision-free chapter search."""


class RaceSourceProbeError(ValueError):
    """The generated course has no clearance at a required player probe."""


@dataclass
class Node:
    x:float; y:float; z:float; heading:float; width:float; s:float; module:int
    bank:float=0
    def xyz(self):return (self.x,self.y,self.z)

def xy_at(p,offset):
    a=math.radians(p.heading)
    return (p.x+math.cos(a)*offset,p.y-math.sin(a)*offset)

def footprint(a,b,al,ar,bl,br):return [xy_at(a,al),xy_at(a,ar),xy_at(b,br),xy_at(b,bl)]
def sweep(a,b,al,ar,bl,br,low,high,top='floor',side='wall',bottom='caulk',tag='sweep',detail=False,solid=True):
    # Level turns and straight grades have a planar four-point deck.
    return prism(footprint(a,b,al,ar,bl,br),[a.z+low,a.z+low,b.z+low,b.z+low],[a.z+high,a.z+high,b.z+high,b.z+high],top,side,bottom,tag,detail,solid)

def warped_span(a,b):
    return bool(a.bank or b.bank or (abs(a.heading-b.heading)>1e-7 and abs(a.z-b.z)>1e-7))

def add_course_span(scene,a,b,al,ar,bl,br,low,high,top='floor',side='wall',bottom='caulk',tag='sweep',detail=False,turnhost=None):
    if not warped_span(a,b):
        brush=scene.add(sweep(a,b,al,ar,bl,br,low,high,top,side,bottom,tag,detail))
        if turnhost is not None:
            brush.turnhost=turnhost
        return
    points=footprint(a,b,al,ar,bl,br)
    heights=(a.z+a.bank*al,a.z+a.bank*ar,b.z+b.bank*br,b.z+b.bank*bl)
    # The quad may be warped. Both convex halves share the exact diagonal
    # and cross-section endpoints; no rounding to a different running edge.
    for indices in ((0,1,2),(0,2,3)):
        polygon=[points[j] for j in indices]
        levels=[heights[j] for j in indices]
        if area2(polygon)<0:
            polygon.reverse()
            levels.reverse()
        brush=prism(polygon,[z+low for z in levels],[z+high for z in levels],
                    top,side,bottom,tag,detail)
        for face,p,q in zip(brush.faces[2:],polygon,polygon[1:]+polygon[:1]):
            edge={p,q}
            if edge=={points[0],points[2]}:
                face.material='caulk'
            if turnhost is not None and edge==({points[0],points[3]} if turnhost[1]>0 else {points[1],points[2]}):
                brush.turnhost=turnhost
                brush.turnface=face
        scene.add(brush)

def moved(nodes,distance,turn=0,rise=0,width=None,module=0):
    p=nodes[-1];h=math.radians(p.heading+turn/2)
    n=Node(p.x+math.sin(h)*distance,p.y+math.cos(h)*distance,p.z+rise,p.heading+turn,p.width if width is None else width,p.s+distance,module)
    nodes.append(n)

def interpolate(a,b,t):
    return Node(a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,a.heading+(b.heading-a.heading)*t,a.width+(b.width-a.width)*t,a.s+(b.s-a.s)*t,a.module,a.bank+(b.bank-a.bank)*t)

def clear_path(nodes):
    polygons=[];bounds=[]
    for a,b in zip(nodes,nodes[1:]):
        poly=footprint(a,b,-a.width/2-48,a.width/2+48,-b.width/2-48,b.width/2+48)
        bound=(min(p[0] for p in poly),max(p[0] for p in poly),min(p[1] for p in poly),max(p[1] for p in poly))
        # Plan-view rejection is deliberately conservative; no untested stacked crossings.
        for i,q in enumerate(polygons[:-1]):
            qb=bounds[i]
            if min(bound[1],qb[1])-max(bound[0],qb[0])<=0.01 or min(bound[3],qb[3])-max(bound[2],qb[2])<=0.01:continue
            if polygons_overlap(poly,q):return False
        polygons.append(poly);bounds.append(bound)
    return max(abs(v) for n in nodes for v in (n.x,n.y))<27500

def gate_brush(p,halfwidth,depth,zlow,zhigh,material,visual=False,prefix=''):
    nodes=[p];moved(nodes,depth,module=p.module);a=interpolate(p,nodes[1],-0.5);b=interpolate(p,nodes[1],0.5)
    brush=sweep(a,b,-halfwidth,halfwidth,-halfwidth,halfwidth,zlow,zhigh,'trigger','trigger','trigger',tag='race gate',solid=False)
    if visual:
        # Only one face visible, cull none: no six overlaid translucent faces.
        for f in brush.faces:f.material='invisible'
        brush.faces[2].material=material
        brush.detail=True
    return brush

def add_sliding_gate(scene, node, role, approach, animated=False):
    half=node.width*.5
    name='ova_'+role+'_sliding'
    speed=str(round((half+16)/.18)) if animated else '6400'
    yaw=math.radians(node.heading)
    forward=(math.sin(yaw),math.cos(yaw))
    for side in (-1,1):
        # The closed leaves meet at a narrow seam. Both broad faces taper into
        # it, while the outer leaf edges disappear behind the structural wall.
        section=[(half+6,-8),(5,-8),(1,-4),(1,4),(5,8),(half+6,8)]
        polygon=[]
        for lateral,longitudinal in section:
            x,y=xy_at(node,side*lateral)
            polygon.append((x+forward[0]*longitudinal,y+forward[1]*longitudinal))
        leaf=prism(polygon,node.z+.5,node.z+232,'bevel_metal','facade_plate',
                   'portal_jamb','sliding gate leaf',solid=False)
        scene.brush_entity('func_door',leaf,targetname=name,angle=str(-node.heading if side>0 else 180-node.heading),
                           speed=speed,wait='1.6',lip='-8',dmg='0')
    scene.brush_entity('trigger_multiple',gate_brush(approach,approach.width*.5,544 if animated else 384,0,300,'trigger'),
                       target=name,wait='.1')
    scene.metadata.setdefault('sliding_gates',[]).append(
        {'role':role,'station_u':node.s,'approach_u':approach.s,'leaf_count':2})


def drop_hatch_lanes(width, warning_side):
    halfwidth = width / 2
    split = halfwidth - 120
    route = sorted((-warning_side * halfwidth, warning_side * split))
    warning = sorted((warning_side * split, warning_side * halfwidth))
    return (('route', *route, 'landing'), ('warning', *warning, 'impact'))


def add_drop_hatches(scene, lip, warning_side, animated=False):
    """Retract the route hatch on approach and the warning hatch on contact."""
    depth = 96
    def station(distance):
        nodes = [lip]
        moved(nodes, distance, module=lip.module)
        return nodes[-1]

    approach, back, front, warning_end = map(station, (-216 if animated else -160, -2, depth, 176))

    # Retract into the approach slab. The machined surface sits below the
    # static deck so there is no coplanar face while the hatch is open.
    angle = (270 - lip.heading) % 360
    radians = math.radians(angle)
    direction = (abs(math.cos(radians)), abs(math.sin(radians)))
    for role, lane_left, lane_right, material in drop_hatch_lanes(lip.width, warning_side):
        if animated:
            # Meet at the lane boundary when closed. Only the outer edges need wall clearance.
            left = lane_left + 1 if lane_left == -lip.width/2 else lane_left
            right = lane_right - 1 if lane_right == lip.width/2 else lane_right
        else:
            left, right = lane_left + 2, lane_right - 2
        target = f'ova_drop_hatch_{role}'
        panel = sweep(back, front, left, right, left, right, -14, -.5,
                      material, 'bevel_metal', 'shaft', tag=target, solid=False)
        mins, maxs = panel.bounds
        projected = sum(d * (b - a) for d, a, b in zip(direction, mins, maxs))
        scene.brush_entity('func_door', panel, targetname=target, angle=angle,
                           speed=760 if animated else 2400, wait=1.6, lip=projected - depth - 12, dmg=0)
        if role == 'route':
            trigger = sweep(approach, front, left + 16, right - 16,
                            left + 16, right - 16, 0, 512, 'trigger', 'trigger',
                            'trigger', tag='route hatch approach', solid=False)
        else:
            trigger = sweep(back, front, left + 10, right - 10,
                            left + 10, right - 10, 0, 48, 'trigger', 'trigger',
                            'trigger', tag='warning hatch contact', solid=False)
            danger = sweep(back, warning_end, left + 12, right - 12,
                           left + 12, right - 12, -320, -72, 'trigger', 'trigger',
                           'trigger', tag='warning hatch reset', solid=False)
            scene.brush_entity('trigger_hurt', danger, dmg=10000)
        scene.brush_entity('trigger_multiple', trigger, target=target, wait=.1)
        scene.metadata.setdefault('drop_hatches', []).append({
            'role': role, 'target': target, 'station_u': lip.s,
            'lateral_bounds_u': [left, right], 'surface': material,
            'trigger_start_u': approach.s if role == 'route' else back.s,
        })


def add_timers(scene,start,finish,spawn,entity_profile,architecture=False):
    profile=entity_profile
    for role,p in (('start',start),('finish',finish)):
        if architecture:
            span=p.width/2
            front=[p];back=[p]
            moved(front,20);moved(back,-20)
            a,b=back[-1],front[-1]
            for left,right in ((-span-24,-span),(span,span+24)):
                scene.add(sweep(a,b,left,right,left,right,0,240,'portal_jamb','portal_jamb',tag=role+' gate jamb'))
            scene.add(sweep(a,b,-span-24,span+24,-span-24,span+24,240,288,
                            'portal_jamb','portal_light','portal_jamb',tag=role+' gate header'))
        else:
            scene.brush_entity('func_static',gate_brush(p,p.width/2-4,2,2,508,'wine',True))
        keys={'target':'ova_'+role,'wait':'4' if role=='finish' else '0.5'}
        scene.brush_entity(profile.get('trigger_class','trigger_multiple'),gate_brush(p,p.width/2,64 if role=='start' else 128,0,512,'trigger'),**keys)
        scene.entity(profile[role]['class'],(p.x,p.y,p.z+96),targetname='ova_'+role,**profile[role].get('extra_keys',{}))
    # A delay stores a client entity reference across deaths and, on many Q3
    # servers, across two clients' finishes. There must be no queued return.
    # Finishing and returning are independent: only touching the outbound
    # area with one's current body can activate its stock trigger_teleport.
    if profile.get('legacy_return_after3') is True:
        raise ValueError('Unsicheres V1.2-Zielprofil (target_delay). config/race_entities.json aus dieser Version verwenden.')
    route_return=profile.get('finish_return','exit_gate')
    if route_return not in ('exit_gate','off'):
        raise ValueError('finish_return must be exit_gate or off.')
    if route_return=='exit_gate':
        line=[finish];moved(line,416,module=finish.module);exit_node=line[-1]
        # Final wall is 608 u past finish station. This full-height brush
        # extends from +240 to +592, safely ahead of the cap at +592.
        trigger=gate_brush(exit_node,exit_node.width*.5,352,0,512,'trigger')
        scene.brush_entity('trigger_teleport',trigger,target='ova_finish_exit_spawn')
        # angle=-1 is not "no thrust": stock transport can apply 400 u/s.
        # A side-facing arrival would push into a wall; face the actual start.
        scene.entity('misc_teleporter_dest',spawn,targetname='ova_finish_exit_spawn',angle=90)
        # Three flush, non-solid inlays mark the exit at the FLOOR, without
        # masking the finish sign or closing the view with another flat gate.
        for ds in (192,212,232):
            points=[finish];moved(points,ds,module=finish.module);moved(points,6,module=finish.module)
            a,b=points[-2:];w=a.width*.40
            scene.add(sweep(a,b,-w,w,-w,w,0.25,1.25,'radar_letters','radar_letters','radar_letters','finish exit threshold',True,False))
    scene.entity('target_give',(spawn[0],spawn[1],spawn[2]+64),targetname='ova_spawn_give',target='ova_rocket')
    scene.entity('weapon_rocketlauncher',(spawn[0],spawn[1]+96,spawn[2]),targetname='ova_rocket',count='100')
    for ent,_ in scene.entities:
        if ent['classname'] in ('info_player_deathmatch','info_player_start'):ent['target']='ova_spawn_give'
    scene.metadata['timing']={'profile':profile.get('name','defrag'),'only_start_finish':True,'checkpoint_count':0,
       'return_mode':route_return,'return_after_seconds':None,'exit_gate_station_offset_u':240 if route_return=='exit_gate' else None,
       'ova_timer_verified':False,'warning':'Only a currently touching player is returned; no delayed client reference or shared finish countdown.'}


def add_course_checkpoints(scene, chapters, at, *, curvature_route=False, seed=None):
    stations=[]
    exits = ('speed_gap', 'platform_field')
    if curvature_route:
        exits += ('island_canyon', 'mega_void')
    if scene.metadata.get('centerline_revision') in RACE_CENTERLINE_RECIPES:
        exits += ('plasma_field', 'drop_shaft', 'vertical_lift', 'step_field')
    for chapter in chapters:
        kind=chapter['kind']
        if kind=='spiral':
            zones=(.2,.4,.6,.8) if abs(sum(chapter['angle']))>360 else (.3,.7)
            stations.extend(chapter['start_s']+chapter['length']*t for t in zones)
        elif kind in exits:
            stations.append(chapter['end_s']-40)
    ordered=sorted(stations)
    haste_rng=RNG(seed,'race-checkpoint-haste') if seed is not None else None
    haste_station=(haste_rng.choose(ordered[:-1]) if haste_rng and len(ordered)>1
                   and haste_rng.next(4)==0 else None)
    for i,station in enumerate(ordered,1):
        node=at(station)
        target=f'ova_cp_{i:02}'
        scene.brush_entity('trigger_multiple',
                           gate_brush(node,node.width/2,112 if scene.metadata.get('centerline_revision') == RACE_COMPACT_REVISION else 36,-32,512,'trigger'),
                           target=target,wait='0.1')
        keys={'ova_hasteSeconds':8} if station==haste_station else {}
        scene.entity('target_checkpoint',(node.x,node.y,node.z+96),targetname=target,**keys)
        if keys and scene.metadata.get('centerline_revision', 0) >= RACE_ANIMATED_GATE_REVISION:
            scene.entity('item_haste', (node.x, node.y, node.z + 30), ovaRaceHasteMarker=1)
        elif keys:
            # Identifiable flush stripe on the grounded checkpoint exit.
            a,b=at(station-5),at(station+5)
            for side in (-1,1):
                first=sorted((side*a.width*.29,side*a.width*.47))
                last=sorted((side*b.width*.29,side*b.width*.47))
                scene.add(sweep(a,b,*first,*last,.20,.70,'radar_letters','radar_letters',
                                'radar_letters','haste checkpoint stripe',True,False))
    if haste_station is not None:
        scene.metadata['race_haste']={'station_u':haste_station,'duration_seconds':8,'per_run':True}
    finish=next(e for e,_ in scene.entities if e.get('targetname')=='ova_finish')
    finish['ova_orderedCheckpoints']=str(len(stations))
    scene.metadata['timing'].update(only_start_finish=False,
                                    checkpoint_count=len(stations),checkpoint_stations_u=sorted(stations))


# Chapter-local distances are horizontal course stations; the transfer seam has
# zero course length and is deliberately not swept, lit or probed as a corridor.
ARCS={'turn45':[45],'turn90':[90],'hairpin180':[180],'s_bend':[45,-45],'spiral':[360]}
ROUTE_ARCS = {
    'turn45': ((30,), (45,), (60,), (25,-15,35)),
    'turn90': ((70,), (90,), (110,), (40,-20,60)),
    's_bend': ((45,-45), (60,-35), (35,-65,30), (45,-75,45)),
}

CURVATURE_ARCS = {
    'turn45': ((20, 25), (30, 15), (35, -15, 30)),
    'turn90': ((30, 60), (55, 40), (35, -25, 75)),
    's_bend': ((55, -80, 35), (35, -100, 65), (75, -45, -35), (135, -40)),
}

BANKED_ARCS = {
    'turn45': ((20, -35, 55), (65, -20), (50,)),
    'turn90': ((55, -30, 65), (115,), (40, 55)),
    's_bend': ((70, -110, 45), (105, -85, 30), (170, -30), (60, -55, -35, 55)),
}

# Spacing sets the turn radius. Bank is the lateral rise per unit width.
BANKED_PROFILES = ((1.06, .11, .20), (1.16, .15, .19), (1.28, .17, .24))


def transition_turn(angle, steps, ramp):
    """Integrate a linear curvature ramp followed by a constant-radius arc."""
    def heading_fraction(t):
        if t < ramp:
            return t*t / (2*ramp*(1-ramp))
        if t > 1-ramp:
            return 1 - (1-t)*(1-t) / (2*ramp*(1-ramp))
        return (t-ramp/2) / (1-ramp)

    headings = [heading_fraction(j/steps) for j in range(steps+1)]
    return [angle*(b-a) for a,b in zip(headings,headings[1:])]


def cubic_transition_turn(angle, steps, ramp):
    """Integrate cubic Bezier curvature ramps into a constant-radius turn."""
    def heading(t):
        if t < ramp:
            u = t / ramp
            return ramp * u**3 * (1 - u/2) / (1 - ramp)
        if t > 1 - ramp:
            return 1 - heading(1 - t)
        return (t - ramp/2) / (1 - ramp)

    samples = [heading(step / steps) for step in range(steps + 1)]
    return [angle * (b - a) for a, b in zip(samples, samples[1:])]


def spline_grade(t):
    """Normalised quintic rise with zero slope and acceleration at both ends."""
    return t**3 * (10 + t * (-15 + 6*t))


def eased_grade(t, ramp):
    """Use a constant grade between smooth entry and exit ramps."""
    if t < ramp:
        return (t-ramp*math.sin(math.pi*t/ramp)/math.pi)/(2*(1-ramp))
    if t > 1-ramp:
        return 1-eased_grade(1-t,ramp)
    return (t-ramp/2)/(1-ramp)


def plan(options):
    if options.get('layout_revision') in RACE_CENTERLINE_RECIPES:
        from race_centerline import plan as plan_centerline
        return plan_centerline(options)
    total=options['length']; difficulty=options['difficulty'];var=options['variation'];base={'easy':352,'flow':288,'sport':224}[difficulty];rad={'easy':512,'flow':448,'sport':400}[difficulty]
    architecture=options.get('layout_revision',17)>=18
    revision=options.get('layout_revision',17)
    eased=revision in RACE_CURVE_RECIPES
    curvature=revision in RACE_CURVATURE_RECIPES
    banked=revision in RACE_BANKED_RECIPES
    varied=revision==RACE_VARIATION_REVISION or eased
    spatial=revision in RACE_SPATIAL_RECIPES
    spiral=revision in RACE_SPIRAL_RECIPES
    double_spiral=revision==RACE_DOUBLE_SPIRAL_REVISION
    if spiral and total<21000:
        raise ValueError('The full-turn spiral requires at least 21000 units of course length')
    route_library=revision in (RACE_ROUTE_REVISION,RACE_DECK_REVISION,RACE_SKY_REVISION) or spatial
    body=total-1280;devices=options.get('devices','mixed'); rise={'easy':64,'flow':96,'sport':128}[difficulty]
    retry=options.get('_layout_retry',0)
    for attempt in range(120):
        rng=RNG(options['seed'] if var else 1,'chapters-11-'+str(attempt+120*retry));sign0=rng.choose([-1,1]);
        bend='hairpin180' if not architecture and total>=11500 and var>=30 else 's_bend'
        seq=['platform_field','turn45','precision_tunnel','speed_gap','turn90','descent']
        if rng.next(2):seq=['turn45','platform_field','turn90','precision_tunnel','speed_gap','descent']
        family=RNG(options['seed'] if var else 1,'course family').next(4 if var>=40 else 2)
        if family==2:seq=['turn90','descent','platform_field','turn45','precision_tunnel','speed_gap']
        if family==3:seq=['precision_tunnel','speed_gap','turn45','platform_field','turn90','descent']
        if options.get('layout_revision',17)>=19:
            # Vary the approach rhythm, keeping the precision exit and speed runway paired.
            openings=[['climb','turn45'],['descent','turn45'],['platform_field','turn90']]
            opening=rng.choose(openings)
            seq=opening+[part for part in seq if part not in opening]
        if total>=10240:seq.insert(2,'climb')
        if total>=11500:seq.insert(-1,'spiral' if spiral else bend)
        if total>=13500 and devices!='weapons': seq.insert(-1,'lift_deck')
        if total>=16384 and devices!='weapons':
            seq.insert(seq.index('lift_deck'),'portal_transfer')
            # Exactly one post-transfer continuation, selected from twenty
            # individually authored shape/movement recipes, never always a lift.
            from race_portal_catalog import RECIPES
            post_index=RNG(options['seed'],'postportal-recipe').next(len(RECIPES))
            post_index=(post_index+retry)%len(RECIPES)
            post_recipe=RECIPES[post_index]
            seq[seq.index('lift_deck')]=post_recipe['core']
        if total>=18500:seq.insert(2,'turn45' if architecture else 's_bend' if bend!='s_bend' else 'hairpin180')
        if architecture and total>=13500:
            # Wide landing hall and a second elevation rhythm. Keep the required
            # precision runway and the transfer's selected continuation intact.
            if total>=15500:seq.insert(1,'vault_gallery')
            if total>=18500:seq.insert(-1,'climb')
        if total>=20000 and devices!='weapons':seq.insert(1,'tactical_bypass')
        if total>=14000:seq.insert(2,'ground_run')
        if total>=17000 and var>=55:seq.insert(-2,'mega_void')
        if total>=21000 and var>=70:seq.insert(3,'island_canyon')
        # Open-route variation: selected long pad/weapon gaps lead into an
        # indoor precision-portal section rather than another identical bay.
        if options.get('course_style') in ('open','hybrid','auto') and 'mega_void' in seq and \
                RNG(options['seed'],'v16-abyss-to-indoor').next(2):
            seq.remove('mega_void');seq.insert(seq.index('precision_tunnel'),'mega_void')
        if seq[0]=='turn45' and total>=10240:
            seq.remove('precision_tunnel');seq.remove('speed_gap');seq+=['precision_tunnel','speed_gap']
        # Do not insert a portal, turn or slope between the precision exit and speed runway.
        seq.remove('speed_gap');seq.insert(seq.index('precision_tunnel')+1,'speed_gap')
        limits={'vault_gallery':768,'ground_run':1280,'platform_field':1392,'island_canyon':1850,'precision_tunnel':960,'speed_gap':1616,'mega_void':2200,'descent':448,'climb':512,'lift_deck':1184,'portal_transfer':800,'tactical_bypass':1104}
        arc_step=2*rad*math.sin(math.pi/72)
        profiles=[]
        for index,kind in enumerate(seq):
            alternatives=ROUTE_ARCS.get(kind) if route_library else None
            if spatial and kind=='s_bend':
                alternatives=(*alternatives,(150,),(-165,),(110,-55,35))
            if banked:
                alternatives=BANKED_ARCS.get(kind)
            elif curvature and alternatives:
                alternatives=(*alternatives,*CURVATURE_ARCS.get(kind,()))
            profile_rng=RNG(options['seed'],f'race-route-{index}-{attempt+120*retry}') if alternatives else None
            angles=profile_rng.choose(alternatives) if profile_rng else ARCS.get(kind,())
            stride=arc_step*(1.0+.12*profile_rng.next(3)) if profile_rng else arc_step
            bank,ramp=.12,None
            if banked and angles:
                profile_index=RNG(options['seed'],f'race-bank-{index}').next(len(BANKED_PROFILES))
                radius,bank,ramp=BANKED_PROFILES[profile_index]
                stride=arc_step*radius
            elif curvature and angles:
                stride*=1.08
            if kind=='spiral':
                stride=arc_step*(1.22+.08*RNG(options['seed'],'spiral radius').next(4))
                if double_spiral:
                    angles=(720,)
                    stride=arc_step*(1.08+.05*RNG(options['seed'],'double spiral radius').next(5))
            profiles.append((angles,stride,bank,ramp))
        def arc_length(angles, stride):
            segments=sum(abs(d)//5 for d in angles)
            return segments*stride if route_library else segments*2*rad*math.sin(math.pi/72)
        tangent_room=416 if double_spiral else 224
        mins=[limits[k] if k in limits else math.ceil(arc_length(angles,stride))+tangent_room
              for k,(angles,stride,_,_) in zip(seq,profiles)]
        weights=[3+rng.next(1+var//14) for k in seq];left=body-sum(mins)
        if left<0:continue
        lens=[mn+left*w//sum(weights) for mn,w in zip(mins,weights)];lens[-1]+=body-sum(lens)
        nodes=[Node(0,0,0,0,base,0,-1)];mods=[];failed=False;skip=set();open_len=0
        for d in (128,64,32,416):moved(nodes,d,module=-1)
        for i,(k,L,(angles,stride,bank,ramp)) in enumerate(zip(seq,lens,profiles)):
            first=len(nodes)-1;start=nodes[-1].s;arc=arc_length(angles,stride)
            sign=rng.choose([-1,1]);w=base+(128 if k=='vault_gallery' else 32 if angles or k in ('platform_field','island_canyon','mega_void','lift_deck','tactical_bypass') else 0);m={'id':i,'kind':k,'start_s':start,'end_s':start+L,'first':first,'width':w,'length':L,'angle':[d*sign for d in angles],'rise':0,'open_sky':False,'side':rng.choose([-1,1]),'variant':rng.next(1+var//20)}
            if varied and k in ('climb','descent'):
                w=base+96
                m['width']=w
            if 'post_recipe' in locals() and i==seq.index(post_recipe['core'],seq.index('portal_transfer')+1):
                m['postportal_recipe']=post_recipe['id']
                m['postportal_core']=post_recipe['core']
                m['postportal_architecture']=post_recipe['architecture']
                m['postportal_index']=post_index
            if k not in ('precision_tunnel','portal_transfer','lift_deck','spiral') and open_len+L<=total*options['open_percent']/100:
                m['open_sky']=True;open_len+=L
            if angles:
                lead=(L-arc)*.5
                # Grade the straight tangents, leaving level mitered turn brushes.
                entry=min(rise*.25,lead*.12)*sign if architecture and i>0 and not m['open_sky'] else 0
                exit=-entry*.55
                if spatial:
                    entry=exit=0
                    if k=='spiral':
                        # A shallower two-turn profile keeps the running hull
                        # clear at the inside edge while separating the decks.
                        elevation=(1 if options['seed']%2 else -1)*(1984 if double_spiral else 1104)
                    else:
                        elevation=(1 if (m['variant']+i)%2 else -1)*min(rise*2,arc*.10)
                    m.update(spatial_curve=True,curve_elevation_u=round(elevation,3))
                    if curvature:
                        m.update(curvature_profile='cubic_bezier_ramps', grade_profile='quintic_spline')
                    if banked:
                        m.update(bank_slope=bank, curvature_ramp=ramp)
                        if k == 's_bend':
                            m['grade_profile']='compound_spline'
                m['rise']=entry+exit
                moved(nodes,lead,width=w,rise=entry,module=i)
                curve_start=nodes[-1].z
                curve_distance=0
                for d in angles:
                    steps=abs(d)//5
                    turn_profile = cubic_transition_turn if curvature else transition_turn
                    turns=(turn_profile(d*sign,steps,ramp if ramp is not None else (.12,.18,.24)[m['variant']%3])
                           if eased else [5*sign*(1 if d>0 else -1)]*steps)
                    for step,turn in enumerate(turns,1):
                        moved(nodes,stride,turn=turn,width=w,module=i)
                        if spatial:
                            curve_distance+=stride
                            t=min(1,curve_distance/arc)
                            node=nodes[-1]
                            if banked and k=='s_bend':
                                # The line crests before descending to its final level.
                                grade = 1.35*spline_grade(2*t) if t < .5 else 1+.35*spline_grade(2-2*t)
                            elif curvature:
                                grade = spline_grade(t)
                            elif double_spiral and k=='spiral':
                                grade = eased_grade(t,.16)
                            else:
                                grade = (1-math.cos(math.pi*t))*.5
                            node.z=curve_start+elevation*grade
                            node.bank=-math.copysign(bank,turn)*math.sin(math.pi*step/steps)**2 if step<steps else 0
                if spatial:
                    m['rise']=elevation
                moved(nodes,L-lead-arc,width=base,rise=exit,module=i)
            else:
                fractions={'vault_gallery':[.18,.34,.66,.82],'precision_tunnel':[.12,.32,.68,.88],'platform_field':[.16,.26,.39,.52,.64,.76,.86,.92],'island_canyon':[.10,.18,.30,.38,.49,.56,.68,.75,.84,.90],'speed_gap':[],'mega_void':[], 'lift_deck':[.16,.30,.54,.68,.85],'portal_transfer':[.36,.66], 'tactical_bypass':[.22,.35,.65,.85],'ground_run':[.16,.40,.60,.84]}.get(k,[.12,.88])
                terraced=varied and k in ('climb','descent')
                smooth_grade=route_library and terraced and m['variant']%2==1
                if smooth_grade:
                    fractions=[j/16 for j in range(1,16)]
                    m['grade_profile']='cosine'
                elif terraced:
                    fractions=([.14,.40,.60,.86] if m['variant']%2 else [.14,.36,.58,.86])
                    m['ramp_landings']=fractions
                if k in ('platform_field','island_canyon'):
                    fam=m['variant']%3
                    fractions=([[.15,.24,.38,.49,.62,.73,.85,.92],[.14,.27,.38,.52,.65,.74,.84,.92],[.16,.24,.37,.46,.60,.74,.85,.92]][fam][:] if k=='platform_field' else [[.08,.15,.27,.34,.46,.52,.63,.70,.80,.86],[.07,.16,.28,.36,.48,.55,.67,.73,.83,.89],[.09,.17,.30,.37,.50,.57,.69,.76,.85,.91]][fam][:])
                    # Alter the actual island footprint edges, not only the label.
                    adj={'easy':-.012,'flow':0,'sport':.012}[difficulty];fractions[1]+=adj;fractions[3]+=adj;fractions[5]+=adj
                    # Coldrun CR02: 240/264/272/288 clear Quake units, with
                    # 96-unit receiver decks. Use the measured distances as relative
                    # gap weights, permuted to change the musical phrase. The authored
                    # receivers remain longer for lateral inputs and weapon acceleration.
                    raw=(240,264,272,288) if k=='platform_field' else (320,384,448,512,576);order=([[0,1,2,3],[2,0,3,1],[1,3,0,2]][fam] if k=='platform_field' else [[0,2,1,4,3],[3,1,4,0,2],[2,4,0,3,1]][fam]); measured=[raw[j] for j in order]
                    gap_indices=(0,2,4,6) if k=='platform_field' else (0,2,4,6,8);free=[fractions[j+1]-fractions[j] for j in gap_indices];weights=[g*w for g,w in zip(free,measured)];factors=[sum(free)*w/sum(weights) for w in weights];rebuilt=[fractions[0]]
                    for j,g in enumerate(factors):
                        rebuilt.append(rebuilt[-1]+g)
                        if j<len(factors)-1:rebuilt.append(rebuilt[-1]+fractions[2*j+2]-fractions[2*j+1])
                    fractions=rebuilt
                    if devices=='pads':
                        # Full-side activation can move the landing across almost 200u.
                        center=(fractions[3]+fractions[4])/2;half=max((fractions[4]-fractions[3])/2,120/L)
                        fractions[3:5]=[center-half,center+half]
                        factors=[fractions[i+1]-fractions[i] for i in (0,2,4,6)]
                    m['reference_geometry']={'source':'coldrun / CR02, clear gap between facing platform edges in source BSP','original_gap_u':list(raw),'original_landing_depth_u':96,'ordered_gap_u':measured,'realized_gap_u':[round(g*L,2) for g in factors],'scale_per_gap':[round(g*L/d,5) for g,d in zip(factors,measured)],'realized_island_depth_u':[round((fractions[i+1]-fractions[i])*L,2) for i in range(1,len(fractions)-1,2)],'model':'Normalized measured gap weights multiplied by chapter family and available length; receiver platforms explicitly enlarged for rocket-jump chaining.'}
                    widths=([[.58,.62,.54],[.50,.60,.52],[.56,.64,.52]][fam] if k=='platform_field' else [[.58,.42,.52,.36],[.46,.54,.38,.50],[.55,.40,.48,.34]][fam]);offsets=([[.04,-.17,.06],[.19,-.18,.20],[-.10,-.15,-.04]][fam] if k=='platform_field' else [[.18,-.21,.20,-.14],[-.20,.16,-.18,.22],[.12,-.24,.15,-.20]][fam])
                    if devices=='pads':widths[1]=max(.80,widths[1]);offsets[1]=-.09
                    m.update(island_family=(['rhythm','switchback','wall_steps'][fam] if k=='platform_field' else ['canyon_steps','needle_landings','crosswind_islands'][fam]),field_cuts=fractions,island_width_fractions=widths,island_offset_fractions=[m['side']*v for v in offsets])
                    if varied:
                        # Keep launch and landing edges identical to the traces.
                        # Only the horizontal interior silhouette of each deck varies.
                        m['deck_profiles']=[(m['variant']+j+i)%4 for j in range(len(widths))]
                cuts=[0,L]+[L*t for t in fractions];gap={'easy':288,'flow':544,'sport':704}[difficulty]+48*m['variant'];mid=.50*L
                if k=='speed_gap':
                    gap=min(gap*(1.42 if options.get('course_style') in ('open','hybrid','auto') else 1), (0.54 if options.get('course_style') in ('open','hybrid','auto') else 0.46)*L);cuts.extend([mid-gap/2-48,mid-gap/2,mid+gap/2,mid+gap/2+128]);m['gap_start']=mid-gap/2;m['gap_end']=mid+gap/2;m['void_depth']=448+64*min(5,m['variant'])
                if k=='mega_void':
                    gap=min(({'easy':1020,'flow':1540,'sport':1940} if options.get('course_style') in ('open','hybrid','auto') else {'easy':720,'flow':1040,'sport':1320})[difficulty]+96*m['variant'],(0.74 if options.get('course_style') in ('open','hybrid','auto') else 0.58)*L);cuts.extend([mid-gap/2-96,mid-gap/2,mid+gap/2,mid+gap/2+144]);m['gap_start']=mid-gap/2;m['gap_end']=mid+gap/2;m['void_depth']=(1664 if options.get('course_style') in ('open','hybrid','auto') else 768)+128*min(6,m['variant']);m['requires_combo']=True
                cuts=sorted(set(cuts));dz=(rise if k=='climb' else -rise if k=='descent' else 0)
                if architecture:dz=max(-.16*L,min(.16*L,dz))
                m['rise']=dz
                if varied and k=='precision_tunnel':
                    m['min_width']={'easy':184,'flow':152,'sport':136}[difficulty]+8*(m['variant']%3)
                for a,b in zip(cuts,cuts[1:]):
                    t=b/L;narrow=m.get('min_width',{'easy':192,'flow':160,'sport':144}[difficulty]);width=narrow if k=='precision_tunnel' and .319<t<.681 else w if t<.999 else base
                    if smooth_grade:
                        change=dz*(math.cos(math.pi*a/L)-math.cos(math.pi*t))/2
                    elif terraced:
                        ramp=any(abs(t-fractions[j])<1e-6 for j in (1,3))
                        change=dz/2 if ramp else 0
                    else:
                        change=dz*(b-a)/L
                    moved(nodes,b-a,width=width,rise=change,module=i)
                    if k=='portal_transfer' and abs(t-.36)<1e-6:
                        m['entrance_index']=len(nodes)-1;p=nodes[-1];q=deepcopy(p);q.x+=12544*sign0;q.z+=160
                        if architecture:
                            q.heading+=rng.choose([-90,-45,45,90])
                            q.y+=rng.choose([-1024,0,1024])
                        nodes.append(q);skip.add(len(nodes)-2);m['exit_index']=len(nodes)-1
                    if k=='lift_deck' and abs(t-.54)<1e-6:
                        m['step_index']=len(nodes)-1;p=nodes[-1];q=deepcopy(p);q.z+=192;nodes.append(q);skip.add(len(nodes)-2);m['rise']=192
            m['last']=len(nodes)-1;mods.append(m)
        for d in (64,192,384):moved(nodes,d,width=base,module=len(mods))
        real=[(a,b) for j,(a,b) in enumerate(zip(nodes,nodes[1:])) if j not in skip];polys=[]
        for a,b in real:
            poly=footprint(a,b,-a.width/2-40,a.width/2+40,-b.width/2-40,b.width/2+40);bb=(min(x for x,y in poly),max(x for x,y in poly),min(y for x,y in poly),max(y for x,y in poly))
            section=b.module
            spiral_span=0<=section<len(mods) and mods[section]['kind']=='spiral'
            height=(min(a.z,b.z)-56,max(a.z,b.z)+576)
            for ob,op,other_height,other_section in polys[:-1]:
                if not (bb[0]<ob[1]-.02 and ob[0]<bb[1]-.02 and bb[2]<ob[3]-.02 and ob[2]<bb[3]-.02):
                    continue
                # The spiral's own crossing carries the roof and deck through
                # disjoint height intervals. Other chapters keep the 2D rule.
                if spiral_span and section==other_section and (height[1]<other_height[0] or other_height[1]<height[0]):
                    continue
                if polygons_overlap(poly,op):
                    failed=True
                    break
            if failed:break
            polys.append((bb,poly,height,section))
        if failed or max(abs(v) for p in nodes for v in (p.x,p.y))>28000:continue
        longest=run=0
        for a,b in real:
            run=run+b.s-a.s if abs(a.heading-b.heading)<.01 else 0;longest=max(run,longest)
        return nodes,mods,dict(planning_attempts=attempt+1,nominal_width=base,max_width=max(p.width for p in nodes),requested_plan_length=total,plan_length=round(nodes[-1].s,3),length_3d=round(sum(math.dist(a.xyz(),b.xyz()) for a,b in real),3),turn45=seq.count('turn45'),turn90=seq.count('turn90'),hairpin180=seq.count('hairpin180'),s_bends=seq.count('s_bend'),climbs=sum(m['rise']>0 for m in mods),descents=sum(m['rise']<0 for m in mods),actual_open_length_percent=round(100*open_len/total,2),self_intersection_test='PASS_SPIRAL_LEVEL_ENVELOPES' if spiral else 'PASS_CONSERVATIVE_2D_SAT',straight_fallbacks=0,longest_straight=round(longest,2),straight_limit=None,discontinuity_after=sorted(skip))
    raise RaceChapterPlanError('No collision-free chapter plan after 120 attempts; no fallback.')

def _generate(options,name,prefix,entity_profile):
    from race_devices import add_pad,add_teleport,add_loadout,check_pads
    from race_open import resolve_style,exposure
    revision=options.get('layout_revision',17)
    centerline=revision in RACE_CENTERLINE_RECIPES
    if centerline:
        entity_profile={**entity_profile,'finish_return':'off'}
        options={**options,'side_routes':'off','start_pad':'off'}
    spatial=revision in RACE_SPATIAL_RECIPES
    varied=revision in (RACE_VARIATION_REVISION,*RACE_CURVE_RECIPES)
    course_style=resolve_style(options)
    if varied:
        # Explicitly closed races have no sky windows. Outdoor sections in
        # mixed courses are selected by the same style used for gap geometry.
        options={**options,'course_style':course_style,'open_percent':0}
    ns,ms,stats=plan(options);sc=Scene('race',name,prefix);md=sc.metadata;md.update(stats);md.update(postportal_catalogue_size=20,postportal_active=next((dict(recipe=m['postportal_recipe'],index=m['postportal_index'],core=m['postportal_core'],architecture=m['postportal_architecture']) for m in ms if 'postportal_recipe' in m),None),sections=ms,chapters=ms,centerline=[vars(n) for n in ns],challenge_checks=[],race_devices=[])
    md['course_style']=course_style
    for mm in ms:mm['exposed']=exposure(course_style,mm,options['seed'])
    skipped=set(stats['discontinuity_after']); spans=[(i,a,b) for i,(a,b) in enumerate(zip(ns,ns[1:])) if i not in skipped];pads=[];paint=[];pit_depth=384
    def at(s,prefer_after=False):
        for i,a,b in (reversed(spans) if prefer_after else spans):
            if a.s-.001<=s<=b.s+.001:return interpolate(a,b,max(0,min(1,(s-a.s)/(b.s-a.s))))
        raise ValueError('Station outside course '+str(s))
    def pos(p,off=0,z=0):return (*xy_at(p,off),p.z+z+p.bank*off)
    def check(m,typ,point,**kw):
        c=dict(chapter=m['id'],kind=typ,point=list(point),**kw);md['challenge_checks'].append(c)
    def device(id,kind,s,e,off,rise,size=None):
        if any(d[0]==id for d in pads):id+='_%d'%m['id']
        p=at(s);v=padgeo.visual(id,kind,p,off,size);pads.append((id,kind,s,e,off,rise));paint.append(v)
    devices=options.get('devices','mixed');start_pad=options.get('start_pad','auto');mode=options['difficulty'];v=options['variation']; chosen=RNG(options['seed'],'start-pad').next(2)
    if start_pad=='on' or (start_pad=='auto' and devices!='weapons' and chosen and ms[0]['kind'] in ('ground_run','tactical_bypass')):
        # 288u / sqrt(8*14/800) = 769.7u/s, vs old 212u / 0.632s
        # (~335u/s). Contact footprint worst-case landing <=640u before chapter.
        device('start_launch','start',296,584,0,14)
    for m in ms:
        s=m['start_s'];L=m['length'];k=m['kind'];side=m['side'];base=stats['nominal_width'];var=m['variant']
        if k=='vertical_lift':
            device('shaft_lift','lift',s+.25*L,s+.84*L,0,m['rise']+220,(224,208))
        elif k=='plasma_field':
            lip,first,second,end=m['field_cuts']
            if mode=='easy' or devices=='pads':
                device('canyon_entry','hyper',s+lip*L-160,s+(first+second)*.5*L,0,300,(176,192))
            device('island_launch','hyper',s+(first+second)*.5*L,s+end*L+200,0,320,(208,184))
        elif k in ('speed_gap','mega_void'):
            a=s+m['gap_start'];b=s+m['gap_end'];m.update(runup=m['gap_start'],gap_width=b-a,landing_runout=m['end_s']-b,lip_s=a,landing_s=b)
            if devices!='weapons' and not (centerline and k=='speed_gap'):
                launch=max(s+128,a-(220 if k=='mega_void' and m['exposed'] else (320 if k=='mega_void' else 244)))
                land=b+min(320 if k=='mega_void' else 220,(m['end_s']-b)*.42)
                target_speed=(2180 if k=='mega_void' and m['exposed'] else 1840 if k=='mega_void' else 1560)+50*var
                device('sky_longshot_'+str(m['id']) if k=='mega_void' and m['exposed'] else 'mega_speed_drive' if k=='mega_void' else 'speed_drive',
                       'hyper',launch,land,side*max(0,min(base*.2,base/2-56-44-4)),100*((land-launch)/target_speed)**2)
        elif k=='lift_deck':device('upper_deck','lift',s+.31*L,s+.72*L,0,312)
        elif k=='tactical_bypass':device('tactical_shortcut','tactical',s+.28*L,s+.69*L,side*max(0,min(base*.2,base/2-48-44-4)),152)
        elif k=='precision_tunnel':m.update(min_width=m.get('min_width',{'easy':192,'flow':160,'sport':144}[mode]),min_ceiling=352,calm_exit_length=.12*L,reference_jump_vz=600,reference_jump_head_at_apex_u=281,remaining_clearance_at_reference_apex_u=71)
        elif k in ('platform_field','island_canyon'):
            m.update(island_count=len(m['island_width_fractions']),void_depth=((1280 if m['exposed'] else 640)+128*min(5,var) if k=='island_canyon' else (896+96*min(5,var) if m['exposed'] else pit_depth)),shortcut='wall-assisted rocket / plasma; uncalibrated',reset='deep trigger_hurt, 10000 damage; respawn behavior depends on mod')
            if devices=='pads' and k=='platform_field':
                cuts=m['field_cuts'];idx=min(2,len(m['island_width_fractions'])-1);device('island_assist','tactical',s+cuts[0]*L-128,s+(cuts[2*idx+1]+cuts[2*idx+2])*L/2,m['width']*m['island_offset_fractions'][idx],156)
        elif k=='ground_run':
            m.update(lower_depth=144,upper_lane_fraction=.35,lower_lane_fraction=.65,lower_route_length=round(L*.52+2*math.hypot(L*.24,144),1),upper_route_length=L,lower_side=-side)
            if devices!='weapons':
                device('canal_launch','tactical',s+.08*L,s+.92*L,-side*base*.08,min(260,max(104,100*(.84*L/990)**2)))
        elif k=='portal_transfer':
            p=ns[m['entrance_index']];q=ns[m['exit_index']];dest=at(q.s+88); src=at(p.s-52);m.update(entrance=src.xyz(),destination=dest.xyz(),displacement=math.dist(p.xyz(),q.xyz()))
            # Leave room for the arrival hull where the new recipe enters a graded deck.
            clearance=8 if revision==RACE_DOUBLE_SPIRAL_REVISION else 0
            add_teleport(sc,'route_transfer',gate_brush(src,src.width/2,64,0,512,'trigger'),dest.xyz(),90-dest.heading,arrival_clearance=clearance)
    md['omitted_chapters']=[kind for kind in ('climb','hairpin180','s_bend','lift_deck','portal_transfer','tactical_bypass','mega_void','island_canyon') if all(m['kind']!=kind for m in ms)]
    md['device_preference']=devices
    md['start_pad_enabled']=any(d[1]=='start' for d in pads)
    md['start_pad_policy']='auto only if first chapter has a safe, grounded acceleration lane; otherwise omit; forced ON uses an audited 288u approach on the 640u starter runway'
    md['start_pad_geometry_window_u']=[296,584] if md['start_pad_enabled'] else None
    def ground_z(m,p):
        t=(p.s-m['start_s'])/m['length'];return -144*max(0,min(1,(t-.16)/.24,(.84-t)/.24))
    def slab(p,half,d,lo,hi,mat,tag):
        brush=gate_brush(p,half,d,lo,hi,mat);brush.solid=True;brush.tag=tag
        for f in brush.faces:f.material=mat
        return sc.add(brush)
    # Chapter bays share one roof elevation; visible inside and sky ceiling variants.
    # Local pits are real dropped floors. Their ends and sidewalls are closed.
    next_light=192;prev=None
    obstacles=[]
    for i,a,b in spans:
        m=ms[b.module] if 0<=b.module<len(ms) else None;k=m['kind'] if m else '';s0=m['start_s'] if m else a.s;L=m['length'] if m else 1;fraction=((a.s+b.s)/2-s0)/L;h=m.get('shaft_height',512) if m else 512
        if k=='precision_tunnel' and .319<fraction<.681:h=352
        if k=='vault_gallery' and .18<fraction<.82:h=640
        sky=bool(m and (m['open_sky'] or m['exposed']));open_edge=bool(m and m['exposed']);deep=k in ('platform_field','island_canyon','plasma_field','step_field') and m['field_cuts'][0]<fraction<m['field_cuts'][-1] or k in ('speed_gap','mega_void','drop_shaft') and m['gap_start']<(a.s+b.s)/2-s0<m['gap_end'];local_depth=(m.get('void_depth') if m else None) or (576 if k=='island_canyon' else pit_depth);bottom=-local_depth if deep else -208 if k=='ground_run' else -48
        if prev:
            pi,old,oh,ob=prev
            if i==pi+1:
                if ob!=bottom:slab(a,a.width/2+32,8,min(ob,bottom)-32,max(ob,bottom), 'shaft','pit end')
                if oh!=h:slab(a,a.width/2+32,8,min(oh,h),max(oh,h)+32,'ceiling','tunnel height transition')
            elif k=='lift_deck' and i-1==m['step_index']:
                slab(a,a.width/2+32,8,oh-192,h+32,'ceiling','upper deck header')
                for low,up,mat in ((-192,-154,'shaft'),(-154,-148,'bevel_dark'),(-148,-93,'lift_face'),(-93,-90,'bevel_metal'),(-90,-34,'lift_face'),(-34,-22,'shaft'),(-22,-16,'portal_light')):
                    slab(a,a.width/2+32,8,low,up,mat,'deck elevator facade')
                fp=[a];moved(fp,4);lp=[a];moved(lp,-4);hw=a.width/2+32
                sc.add(finishgeo.deck(footprint(lp[-1],fp[-1],-hw,hw,-hw,hw),[a.z]*4,(True,False,False,False),'landing','shaft',16))
            else:
                for p,sgn in [(old,1),(a,-1)]:
                    tmp=[p];moved(tmp,sgn*44);lip=tmp[-1];hw=p.width/2
                    pp,qq=(p,lip) if sgn>0 else (lip,p)
                    for off1,off2,z0,z1 in ((-hw-32,-hw,-48,544),(hw,hw+32,-48,544),(-hw,hw,-48,0),(-hw,hw,512,544)):
                        sc.add(sweep(pp,qq,off1,off2,off1,off2,z0,z1,'wall','wall','ceiling',tag='sealed transfer recess perimeter'))
                    moved(tmp,sgn*5);slab(tmp[-1],hw+32,10,-48,544,'portal_jamb','portal chamber bulkhead');finishgeo.frame(sc,lip,sgn)
        prev=(i,b,h,bottom)
        if deep:
            sc.add(sweep(a,b,-a.width/2,a.width/2,-b.width/2,b.width/2,-local_depth-32,-local_depth,'hazard','shaft',tag='sealed shaft bottom'))
            liquid=('acid' if (options['seed']+m['id'])%2 else 'lava') if m.get('lava',m['variant']%2==1) else 'deep_floor'
            m['pit_surface']=liquid
            lava=liquid!='deep_floor'
            if lava:sc.add(sweep(a,b,-a.width/2,a.width/2,-b.width/2,b.width/2,-local_depth+1,-local_depth+44,liquid,liquid,liquid,tag='pit '+liquid+' volume',solid=False))
            br=sweep(a,b,-a.width/2,a.width/2,-b.width/2,b.width/2,-local_depth+2,-local_depth+(20 if lava else 100),'trigger','trigger','trigger',tag='pit reset',solid=False);sc.brush_entity('trigger_hurt',br,dmg='10000')
        # An open cap has no surrounding wall to hide its narrow vertical
        # faces. Give those faces the same sky material as the underside.
        open_cap=(revision==RACE_SKY_REVISION or spatial) and open_edge
        cap_top,cap_side=('sky','sky') if open_cap else ('caulk','wall')
        add_course_span(sc,a,b,-a.width/2-32,a.width/2+32,-b.width/2-32,b.width/2+32,h,h+32,cap_top,cap_side,'sky' if sky else 'ceiling',tag='local sky cap' if sky else 'tunnel ceiling')
        # V1.6 GLIDE-RAIL CONTRACT:
        # The old "flush station base" was actually a 24-unit SOLID outside
        # the road. At 5-degree joints it formed nearly invisible collision
        # steps, throwing players sideways. Keep the lower wall continuous and
        # keep OPEN/SKY road edges fully clear. Station ticks are cosmetic only.
        phase=None
        if deep and (k in ('platform_field','plasma_field','step_field') or varied and k=='island_canyon'):
            phase=next((j for j,(l,r) in enumerate(zip(m['field_cuts'][1:-1:2],m['field_cuts'][2::2])) if l<fraction<r),None)
        if not open_edge:
            for side in (-1,1):
                aa=sorted([side*a.width/2,side*(a.width/2+32)])
                bb=sorted([side*b.width/2,side*(b.width/2+32)])
                add_course_span(sc,a,b,*aa,*bb,0,24,'wall','wall',tag='continuous flush lower wall')
        # Only the walls use station rulers. Floor strips use independent exact
        # boundaries so no long, thin wedges are introduced by a nearby ruler mark.
        marks={a.s,b.s}
        if varied and phase is not None and m.get('deck_profiles') and m['deck_profiles'][phase]:
            marks.update(a.s+(b.s-a.s)*t for t in (.24,.43,.57,.76))
        relevant=[v for v in paint if a.s<v['station']+v['length']/2-.0001 and b.s>v['station']-v['length']/2+.0001]
        for v in relevant:
            marks.update(y for x,y in v['ring_station'] if a.s+.0001<y<b.s-.0001)
        seams=[]
        if k=='platform_field':
            for n,frac in enumerate(m['field_cuts']):
                ed=s0+frac*L;seams.append((ed-7,ed) if n%2==0 else (ed,ed+7))
        elif k=='speed_gap':
            seams=[(s0+m['gap_start']-7,s0+m['gap_start']),(s0+m['gap_end'],s0+m['gap_end']+7)]
        hatch_lip = s0 + m['gap_start'] if k == 'drop_shaft' and revision in RACE_TRAPDOOR_RECIPES else None
        if hatch_lip is not None and a.s < hatch_lip - 128 < b.s:
            marks.add(hatch_lip - 128)
        for entry,exit in seams:marks.update(v for v in (entry,exit) if a.s+.0001<v<b.s-.0001)
        marks=sorted(marks)
        for l,r in zip(marks,marks[1:]):
            p=interpolate(a,b,(l-a.s)/(b.s-a.s));q=interpolate(a,b,(r-a.s)/(b.s-a.s));mid=(l+r)/2
            mark=next((v for v in relevant if abs(mid-v['station'])<v['length']/2-.000001),None)
            if k=='ground_run':
                # Upper lane remains level. On the opposite side of the same
                # deck seam a full-width strip slopes down, runs below, then
                # naturally rejoins. Sections share edges, never top faces.
                side=m['side'];cut=.15*side;wp=p.width;wq=q.width;gl,gr=(-.5,cut) if side>0 else (cut,.5);ul,ur=(cut,.5) if side>0 else (-.5,cut)
                add_course_span(sc,p,q,ul*wp,ur*wp,ul*wq,ur*wq,-208,0,'platform','shaft',tag='ground run elevated causeway')
                v1=deepcopy(p);v2=deepcopy(q);v1.z+=ground_z(m,p);v2.z+=ground_z(m,q)
                for al,ar,bl,br in padgeo.remaining(mark,l,r,gl*wp,gr*wp,gl*wq,gr*wq):add_course_span(sc,v1,v2,al,ar,bl,br,-40,0,'ramp','shaft',tag='ground run lower route')
            elif hatch_lip is not None and hatch_lip - 128 < mid < hatch_lip:
                p_lanes = drop_hatch_lanes(p.width, m['side'])
                q_lanes = drop_hatch_lanes(q.width, m['side'])
                for (_, pl, pr, material), (_, ql, qr, _) in zip(p_lanes, q_lanes):
                    add_course_span(sc,p,q,pl,pr,ql,qr,-48,0,material,'wall',tag='drop hatch approach')
            elif not deep or phase is not None and not (revision in RACE_ROUND_DECK_RECIPES and k == 'step_field'):
                # Floor/landing/pad segmented horizontally rather than overlaying faces.
                floor='checker' if i==2 or i==len(ns)-4 else 'floor';factor=1;offp=offq=0
                if deep:
                    factor=m['island_width_fractions'][phase];offp=m['island_offset_fractions'][phase]*p.width;offq=m['island_offset_fractions'][phase]*q.width;floor='race_grating'
                if k in ('speed_gap','mega_void'):
                    if m['gap_start']-(64 if k=='mega_void' else 32)<mid-s0<m['gap_start']:floor='lip'
                    if m['gap_end']<mid-s0<m['gap_end']+96:floor='landing'
                if any(v<mid<e for v,e in seams):floor='edge_seam'
                pl,pr=offp-factor*p.width/2,offp+factor*p.width/2;ql,qr=offq-factor*q.width/2,offq+factor*q.width/2
                if varied and phase is not None and m.get('deck_profiles'):
                    profile=m['deck_profiles'][phase]
                    # Flush edge transitions between convex, level deck brushes.
                    left,right=((0,0),(.65,.65),(1,0),(0,1))[profile]
                    for station,width,ends in ((l,p.width,[pl,pr]),(r,q.width,[ql,qr])):
                        t=(station-a.s)/(b.s-a.s)
                        shoulder=min(1,max(0,min(t-.24,.76-t))/.19)*width*.07
                        ends[0]+=left*shoulder
                        ends[1]-=right*shoulder
                        if station==l:pl,pr=ends
                        else:ql,qr=ends
                for al,ar,bl,br in padgeo.remaining(mark,l,r,pl,pr,ql,qr):
                    if (not varied and deep and phase is not None) or k=='speed_gap' and floor=='edge_seam' or (not varied and k=='platform_field' and not deep and floor=='edge_seam'):
                        island=deep and phase is not None
                        if k=='platform_field':
                            front=s0+m['field_cuts'][2*phase+1]*L if island else s0+m['field_cuts'][-1]*L
                            back=s0+m['field_cuts'][2*phase+2]*L if island else s0+m['field_cuts'][0]*L
                        else:front=s0+m['gap_end'];back=s0+m['gap_start']
                        left=island and abs(al-pl)<.02 and pl>-p.width/2+8
                        right=island and abs(ar-pr)<.02 and pr<p.width/2-8
                        enabled=(abs(l-front)<.02,right,abs(r-back)<.02,left)
                        if any(enabled):
                            sc.add(finishgeo.deck(footprint(p,q,al,ar,bl,br),[p.z,p.z,q.z,q.z],enabled,floor,'shaft' if deep else 'wall',32 if deep else 48))
                        else:add_course_span(sc,p,q,al,ar,bl,br,-32 if deep else -48,0,floor,'shaft' if deep else 'wall',tag='island deck' if deep else 'running deck')
                    else:add_course_span(sc,p,q,al,ar,bl,br,-32 if deep else -48,0,'ramp' if varied and k in ('climb','descent') and p.z!=q.z else floor,'shaft' if deep else 'wall',tag='island deck' if deep else 'running deck')
        pipe=bool(centerline and not sky and m and
                  (k=='precision_tunnel' or (k in ARCS and m['variant']%2==0)))
        if pipe:
            finishgeo.pipe_vault(sc,a,b,h)
            m['pipe_crown']=True
        elif not sky and not warped_span(a,b):
            finishgeo.roof_cove(sc,a,b,h)
        for side in (-1,1):
            aa=sorted([side*a.width/2,side*(a.width/2+32)]);bb=sorted([side*b.width/2,side*(b.width/2+32)]);impact=k in ('platform_field','plasma_field') and side==-m['side'] and deep
            add_course_span(sc,a,b,*aa,*bb,bottom,0,'shaft','shaft',tag='recessed structural side')
            if impact:
                if spatial and open_edge:
                    # The normal flush toe is absent in Open Sky. Only this
                    # impact wall needs it to join the recessed shaft skin.
                    add_course_span(sc,a,b,*aa,*bb,0,24,'wall','wall',tag='rebound gallery footing')
                for za,zb,material in ((24,72,'wall'),(72,192,'impact'),(192,200,'ruler'),(200,h,'wall')):
                    add_course_span(sc,a,b,*aa,*bb,za,zb,material,material,tag='rocket impact wall' if material=='impact' else 'rebound gallery')
            elif open_edge:
                # Open-Sky mode: no solid rail. Falling is a genuine hazard,
                # and the deck's exposed faces remain readable from below.
                continue
            elif sky:
                # One side stays a high horizon reference even after a first RJ.
                parapet=144 if side==1 else 272
                add_course_span(sc,a,b,*aa,*bb,24,parapet-8,'wall','wall',tag='outdoor parapet',turnhost=(i,side,24,parapet-8))
                add_course_span(sc,a,b,*aa,*bb,parapet-8,parapet,'ruler','ruler',tag='parapet datum')
                add_course_span(sc,a,b,*aa,*bb,parapet,h,'sky','sky',tag='high sky window')
            else:
                for za,zb,material in ((24,144,'wall'),(144,150,'datum'),(150,h,'wall')):
                    add_course_span(sc,a,b,*aa,*bb,za,zb,material,material,tag='built-in wall datum' if material=='datum' else 'structural course wall',
                                    turnhost=(i,side,za,zb) if za==24 else None)
        c=interpolate(a,b,.5);off=0
        if ((revision in (RACE_DECK_REVISION,RACE_SKY_REVISION) or spatial) and k!='spiral' and open_edge and not deep and bottom==-48
                and b.s-a.s>=48 and .12<fraction<.88 and 'deck_support' not in m):
            # Support the exposed slab below its soffit. Keep the profile clear
            # of the side facings, the running hull and the gap trajectory.
            p=interpolate(a,b,.36);q=interpolate(a,b,.64)
            width=min(p.width,q.width)
            profile=m['variant']%3
            m['deck_support']=('central_box','paired_piers','inset_crossbeam')[profile]
            offsets=((-0.18,0.18),) if profile!=1 else ((-.35,-.22),(.22,.35))
            for lo,hi in offsets:
                add_course_span(sc,p,q,lo*width,hi*width,lo*width,hi*width,
                             -192,-80 if profile==2 else -48,'shaft','wall','shaft',
                             tag='exposed deck bearing',detail=True)
            if profile==2:
                lo,hi=-.40*width,.40*width
                add_course_span(sc,p,q,lo,hi,lo,hi,-80,-48,'shaft','bevel_dark','shaft',
                             tag='exposed deck crossbeam',detail=True)
        if deep and phase is not None:off=m['island_offset_fractions'][phase]*c.width
        if m and deep:
            if phase is None:check(m,'void',pos(c),depth=local_depth-48)
            else:
                check(m,'floor',pos(c,off))
                if k!='plasma_field':check(m,'void',pos(c,-math.copysign(c.width*.43,off)),depth=local_depth-48)
        if k=='ground_run' and .38<fraction<.62:check(m,'floor',pos(c,-m['side']*c.width*.22,ground_z(m,c)));check(m,'floor',pos(c,m['side']*c.width*.30))
        if k=='precision_tunnel':check(m,'hull',pos(c,0,h-72));check(m,'floor',pos(c))
        if varied and k in ('climb','descent') and .43<fraction<.57 and b.s-a.s>=104 and a.z==b.z:
            # A raised side landing with risers below Quake's 18u step limit.
            # Keep the full-width ramp and uninterrupted middle path available.
            stair_side=m['side']
            m['step_rise_u']=14
            first=sorted((stair_side*a.width*.19,stair_side*a.width*.47))
            stations=[interpolate(a,b,t) for t in (.05,.25,.75,.95)]
            for j,height in enumerate((14,28,14)):
                p,q=stations[j:j+2]
                sc.add(sweep(p,q,*first,*first,0,height,'platform','shaft',tag='race stepped terrace',detail=True))
                if height==28:
                    center=interpolate(p,q,.5)
                    check(m,'floor',pos(center,stair_side*center.width*.33,height))
        if (varied and not centerline and k=='precision_tunnel' or centerline and k=='vault_gallery') and .319<fraction<.681:
            # A physical left/right chicane. The existing centre and a
            # second offset line remain wide enough for the full player hull.
            for index,t in enumerate((.40,.60)):
                station=s0+t*L
                if not a.s+22<station<b.s-22:continue
                p,q=at(station-20),at(station+20)
                side=m['side']*(-1 if index else 1)
                height=(48,72,96)[(m['variant']+index)%3]
                first=sorted((side*p.width*.25,side*p.width*.5))
                last=sorted((side*q.width*.25,side*q.width*.5))
                sc.add(sweep(p,q,*first,*last,0,height,'edge_seam','shaft',tag='race chicane obstacle',detail=True))
                center=at(station)
                check(m,'floor',pos(center,-side*center.width*.27))
                edge=side*center.width*.375
                check(m,'shot',pos(center,edge,height),origin=pos(center,edge,height+24),
                      end=pos(center,edge,height-4),material='edge_seam')
                obstacles.append({'chapter':m['id'],'side':side,'height':height,'station':station})
        for st in range(max(48,math.ceil(a.s/32)*32),int(min(b.s,ns[-1].s-48))+1,32):
            if deep and (phase is None or min(st-a.s,b.s-st)<24):continue
            if k=='vertical_lift' and s0+.50*L-32<st<s0+.65*L+32:continue
            if k=='drop_shaft' and s0+m['gap_start']-32<st<s0+m['gap_end']+32:continue
            if (k in ('portal_transfer','lift_deck') and any(abs(st-ns[j].s)<32 for j in skipped)):continue
            p=interpolate(a,b,(st-a.s)/(b.s-a.s));
            if k=='ground_run':sc.probe_points.extend([pos(p,-m['side']*p.width*.22,ground_z(m,p)),pos(p,m['side']*p.width*.30)])
            else:sc.probe_points.append(pos(p,off))
        while next_light<=b.s:
            p=interpolate(a,b,(next_light-a.s)/(b.s-a.s));sc.light(pos(p,0,min(h-72,336)),320);next_light+=396
    for p in (ns[0],ns[-1]):slab(p,p.width/2+32,32,-48,544,'wall','course terminal')
    if centerline:
        tunnel=next(chapter for chapter in ms if chapter['kind']=='precision_tunnel')
        node=at(tunnel['start_s']+tunnel['length']*.77)
        door=gate_brush(node,node.width/2-1,12,0,372,'portal_jamb')
        for face in door.faces:face.material='portal_jamb'
        speed=2100 if revision >= RACE_ANIMATED_GATE_REVISION else 9000
        sc.brush_entity('func_door',door,targetname='ova_speed_gate',angle='-1',speed=str(speed),ova_raceHoldOpen='1')
        approach=at(node.s-480)
        sc.brush_entity('trigger_multiple',gate_brush(approach,approach.width/2,320,0,512,'trigger'),target='ova_speed_gate',wait='-1')
        md['speed_gate']={'station_u':node.s,'approach_u':approach.s,'speed_u_s':speed,'stays_open':True}
    spawn=pos(ns[1],0,32);sc.spawn(spawn,90);sc.entity('info_player_start',spawn,angle=90);sc.entity('info_player_intermission',(spawn[0],spawn[1],spawn[2]+160),angle=90);start=interpolate(ns[2],ns[3],.5);finish=interpolate(ns[-4],ns[-3],.5);add_timers(sc,start,finish,spawn,entity_profile,options.get('layout_revision',17)>=18);add_loadout(sc,spawn);md.update(start=vars(start),finish=vars(finish))
    if centerline:
        add_sliding_gate(sc,at(start.s-44),'start',at(start.s-48),revision >= RACE_ANIMATED_GATE_REVISION)
        add_sliding_gate(sc,at(finish.s+160),'finish',at(finish.s+80),revision >= RACE_ANIMATED_GATE_REVISION)
    if revision in (*RACE_SPIRAL_RECIPES, *RACE_ORDERED_RECIPES):
        add_course_checkpoints(sc, ms, at, curvature_route=revision in RACE_CURVATURE_RECIPES,
                               seed=options['seed'] if centerline else None)
    for (id,kind,s,e,off,rise),v in zip(pads,paint):
        p=at(s);q=at(e);tr=padgeo.build(sc,v)
        rec=add_pad(sc,id,kind,tr,pos(p,off),pos(q,off),rise);rec['visual']=v

    # Link real departure and receiving deck edges. Both lines use the SAME
    # generated field, rather than a separate map or an invisible support.
    from race_devices import add_weapon_line,check_weapon_lines
    for m in ms:
        k=m['kind'];s=m['start_s'];L=m['length'];side=m['side'];w=m['width']
        if k=='step_field':
            cuts=m['field_cuts']
            if revision in RACE_ROUND_DECK_RECIPES:
                for phase,(a,b) in enumerate(zip(cuts[1:-1:2],cuts[2::2])):
                    station = s + (a + b) * L * .5
                    center = at(station)
                    depth = (b - a) * L
                    width = center.width * m['island_width_fractions'][phase]
                    offset = center.width * m['island_offset_fractions'][phase]
                    sc.add(finishgeo.round_deck(center, offset, width, depth * .5))
                    finishgeo.dress_island(sc, center, m['side'], offset, width, m['void_depth'], 0)
                    m.setdefault('round_decks', []).append({
                        'station_u': station, 'length_u': depth, 'width_u': width,
                        'end_contact_width_u': width * finishgeo.ROUND_DECK_END_FRACTION})
            offsets=[0,*(v*w for v in m['island_offset_fractions']),0]
            widths=[*(v*w for v in m['island_width_fractions']),w]
            if revision in RACE_ROUND_DECK_RECIPES:
                widths[:len(m['round_decks'])] = [deck['end_contact_width_u'] for deck in m['round_decks']]
            heading=math.radians(at(s+L*.5).heading)
            forward=(math.sin(heading),math.cos(heading))
            for i,(leave,arrive,runout) in enumerate(zip(cuts[::2],cuts[1::2],(*cuts[2::2],1))):
                add_weapon_line(sc,f'strafe_step_{i+1}','bunnyhop',pos(at(s+L*leave),offsets[i]),
                                pos(at(s+L*arrive),offsets[i+1]),(runout-arrive)*L-24,
                                widths[i] if revision in RACE_ROUND_DECK_RECIPES else widths[i]-24,270,
                                approach=forward)
            continue
        if k=='plasma_field':
            lip, first, second, end = (s+L*f for f in m['field_cuts'])
            for i,(departure,arrival,runout) in enumerate(((lip,first,second-first),(second,end,s+L-end)),1):
                add_weapon_line(sc,f'plasma_wall_leg_{i}', 'wall_assisted',pos(at(departure)),
                                pos(at(arrival)),runout-32,stats['nominal_width']-48,540)
            wall=at((lip+first)*.5);contact=pos(wall,-side*wall.width/2,96)
            check(m,'impact',contact,origin=pos(wall,0,96),end=pos(wall,-side*(wall.width/2+8),96),material='impact')
            continue
        if k=='drop_shaft':
            lip, land = at(s+m['gap_start']), at(s+m['gap_end'])
            if revision in RACE_TRAPDOOR_RECIPES:
                add_drop_hatches(sc, lip, m['side'], revision >= RACE_ANIMATED_GATE_REVISION)
            fall_seconds=math.sqrt(2*(lip.z-land.z)/800)
            for t in (.18,.35,.55,.76,.90):
                frame=interpolate(lip,land,t)
                check(m,'hull',(frame.x,frame.y,lip.z-400*(t*fall_seconds)**2))
            m.update(free_fall_seconds=round(fall_seconds,3),nominal_forward_u_s=round((land.s-lip.s)/fall_seconds,1))
            continue
        if k in ('platform_field','island_canyon','step_field'):
            cuts=m['field_cuts']
            for phase,(a,b) in enumerate(zip(cuts[1:-1:2],cuts[2::2])):
                station=s+(a+b)*L*.5
                p=at(station)
                style=(options['seed']+m['id']+phase)%4
                if style in (1,2) and m['exposed']:
                    style=3
                finishgeo.dress_island(sc,p,m['side'],p.width*m['island_offset_fractions'][phase],
                    p.width*m['island_width_fractions'][phase],m['void_depth'],style)
        if k not in ('platform_field','speed_gap','mega_void') and not (k=='island_canyon' and revision in RACE_CURVATURE_RECIPES):continue
        fwd=(math.sin(math.radians(at(s+.50*L).heading)),math.cos(math.radians(at(s+.50*L).heading)))
        if k in ('speed_gap','mega_void'):
            a=s+m['gap_start'];b=s+m['gap_end']; line=add_weapon_line(sc,('speed_gap' if k=='speed_gap' else k+'_'+str(m['id'])),k,pos(at(a)),pos(at(b)),min(520 if k=='mega_void' else 380,s+L-b-48),w-40,355 if k=='mega_void' else 270,approach=fwd)
            if centerline:m['minimum_bunny_speed_u_s']=round(line['speed_window_u_s'][0])
            continue
        cuts=m['field_cuts'];o=[e*w for e in m['island_offset_fractions']];ww=m['island_width_fractions'];o2=o[min(1,len(o)-1)]
        legs=len(ww)+1
        for n in range(legs):
            aa=cuts[n*2] if n*2<len(cuts) else cuts[-1];bb=cuts[n*2+1] if n*2+1<len(cuts) else 1;ee=cuts[n*2+2] if n<legs-1 else 1;so=o[max(0,n-1)] if o else 0;eo=o[n] if n<len(o) else 0;ew=ww[n] if n<len(ww) else .86
            add_weapon_line(sc,('island_leg_'+str(n+1)+('_c'+str(m['id']) if any(v['kind']=='platform_field' and v['id']!=m['id'] and v['id']<m['id'] for v in ms) else '') if k=='platform_field' else k+'_island_leg_'+str(m['id'])+'_'+str(n+1)),'island_rj',pos(at(s+aa*L),so),pos(at(s+bb*L),eo),max(96,(ee-bb)*L),ew*w,425 if k=='island_canyon' else 355,approach=fwd)
        fast=add_weapon_line(sc,(('wall_fast_line_c'+str(m['id']) if any(v['kind']=='platform_field' and v['id']<m['id'] for v in ms) else 'wall_fast_line') if k=='platform_field' else k+'_wall_fast_'+str(m['id'])),'wall_assisted',pos(at(s+cuts[0]*L),o2),pos(at(s+cuts[min(3,len(cuts)-1)]*L),o2),max(128,(cuts[min(4,len(cuts)-1)]-cuts[min(3,len(cuts)-1)])*L),ww[min(1,len(ww)-1)]*w,460 if k=='island_canyon' else 425,approach=fwd)
        # Carry the fast line through the second island to the full-width exit.
        # Pick from discrete *assumed* impulses, not a secretly changed gravity.
        # Both edges lie in the wall lane; the third island remains bypassable.
        from race_devices import weapon_window
        if k=='island_canyon':
            continue
        exit_a=pos(at(s+cuts[4]*L),o2);exit_b=pos(at(s+cuts[-1]*L),o2)
        exit_depth=(1-cuts[-1])*L;exit_width=min(w*.47,w-2*abs(o2)-12)
        previews=[weapon_window(exit_a,exit_b,exit_depth,exit_width,vz,approach=fwd) for vz in (225,270,355,425)]
        keep=fast['variants'][0]['forward_u_s']
        candidate=min(previews,key=lambda v:abs(sum(v['speed_window_u_s'])/2-keep))
        add_weapon_line(sc,(('wall_exit_line_c'+str(m['id']) if any(v['kind']=='platform_field' and v['id']<m['id'] for v in ms) else 'wall_exit_line') if k=='platform_field' else k+'_wall_exit_'+str(m['id'])),'wall_assisted_exit',exit_a,exit_b,exit_depth,exit_width,candidate['assumed_post_impulse_vz_u_s'],approach=fwd)
        wall=at(s+((cuts[2]+cuts[3])/2)*L); eye=pos(wall,o2,96);contact=pos(wall,-side*wall.width/2,96);check(m,'impact',contact,origin=eye,end=pos(wall,-side*(wall.width/2+8),96),normal=[side*math.cos(math.radians(wall.heading)),-side*math.sin(math.radians(wall.heading)),0],material='impact');m['impact_contact']=contact;m['impact_wall_side']=-side;m['impact_wall_start_s']=s+cuts[0]*L;m['impact_wall_end_s']=s+cuts[-1]*L
    # Exterior crown finishing happens after scenery-bay allocation in main.py.
    from race_open import add_side_routes,add_open_frames,add_corner_shortcuts
    add_side_routes(sc,ns,ms,skipped,options)
    add_corner_shortcuts(sc,ns,ms,skipped,options)
    add_open_frames(sc,ns,ms,skipped,
                    joined=revision in (RACE_ROUTE_REVISION,RACE_DECK_REVISION,RACE_SKY_REVISION) or spatial,
                    bridge_supports=spatial)
    from race_portal_catalog import decorate_postportal
    decorate_postportal(sc,ns,ms,skipped)
    from race_exterior import add_skyline,finish_world_solids
    add_skyline(sc,ns,ms,skipped,options)
    sc.seal()
    from race_open import add_sky_boundary_and_reset,verify_glide_walls
    add_sky_boundary_and_reset(sc)
    finish_world_solids(sc)
    verify_glide_walls(sc,ns,ms,skipped)
    md['weapon_source_checks']=check_weapon_lines(sc);sp=Spatial(sc.brushes);probes=[]
    for x,y,z in sc.probe_points:
        zf=sp.stand_height(x,y,z)
        if zf is None and spatial and any(abs(floor-z)<18 for floor in sp.raw_floors(x,y)):
            # The highest part of a triangulated slope can cut the hull
            # between its corners. Find clearance within one player step.
            zf=next((z+step*.25 for step in range(1,73) if sp.can_stand(x,y,z+step*.25)),None)
        if zf is None:raise RaceSourceProbeError('Blocked supported race probe '+str((x,y,z)))
        probes.append((x,y,zf))
    for rec in md['race_devices']:
        if 'visual' in rec:
            padgeo.source_launch_check(sp,rec);rec['bypass_samples']=padgeo.bypass(sc,sp,rec['visual'],at,xy_at)
    from race_devices import check_reboost_chain
    if centerline:
        md['reboost_chain']={'transitions':[]}
    else:
        check_reboost_chain(sc)
    sc.probe_points=probes;md['device_source_checks']=check_pads(sc);md['devices']=md.get('race_devices',[]);md.update(obstacles=obstacles,obstacle_count=sum(m['kind'] not in ARCS and m['kind'] not in ('climb','descent') for m in ms),upright_source_samples=len(probes),upright_source_clearance='PASS_SUPPORTED_SURFACES_SAMPLED_NOT_PMOVE');return sc

def generate(options,name,prefix,entity_profile,*,finish=None):
    revision=options.get('layout_revision',17)
    if revision<18:
        scene=_generate(options,name,prefix,entity_profile)
        if finish is not None:finish(scene,options)
        return scene
    # Retry the layout with the same published seed and inputs. The source
    # collision and movement witnesses must pass before exporting any BSP.
    for retry in range(5):
        try:
            scene=_generate({**options,'_layout_retry':retry},name,prefix,entity_profile)
        except ValueError as error:
            retryable = str(error).startswith((
                'Blocked supported race probe','Unsupported pad landing',
                'No collision-free chapter plan','Failed source challenge witness',
            ))
            if revision in RACE_CENTERLINE_RECIPES:
                retryable = retryable or str(error).startswith(('Obstructed pad hull', 'Weapon arc', 'No supported bypass'))
            if retry==4 or not retryable:
                raise
        else:
            scene.metadata['layout_retry']=retry
            if finish is not None:
                try:
                    finish(scene,options)
                except ValueError as error:
                    if revision not in RACE_SPIRAL_RECIPES or retry==4 or not str(error).startswith((
                        'Ground probe over unsupported air','Missing visible advance or curve wall paint',
                    )):
                        raise
                    continue
            return scene
