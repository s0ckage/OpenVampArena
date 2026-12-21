"""Race devices. World coordinates, player FOOT points, Quake units. No OVA calibration.
add_pad(scene,name,kind,trigger,launch_foot,landing_foot,rise,gravity=800)
add_teleport(scene,name,trigger,destination_foot,yaw); add_loadout(scene,spawn)
check_pads(scene): source hull/floor QA; raises ValueError on failure.
Each record in scene.metadata['race_devices'] has id, kind and target.
Pads: trigger_center, launch_foot, landing_foot, apex_target, velocity, gravity,
flight_seconds, samples (nominal WORLD foot x,y,z), launch_variants (edge contacts).
"""
from __future__ import annotations
import math
from itertools import product
from geometry import Spatial,fmt


def _xyz(v):
    p=tuple(float(c) for c in v)
    if len(p)!=3 or not all(map(math.isfinite,p)):raise ValueError('Invalid device position')
    return p


def _record(scene,name):
    ds=scene.metadata.setdefault('race_devices',[])
    if not name or any(d['id']==name for d in ds):raise ValueError('Duplicate/empty race device id: '+str(name))
    return ds


def _duration(vz,g,dz):
    delta=vz*vz-2*g*dz
    if delta<=0:raise ValueError('No descending pad landing')
    return (vz+math.sqrt(delta))/g


def _arc(start,v,g,t):return tuple(start[j]+v[j]*t-(0.5*g*t*t if j==2 else 0) for j in range(3))


def _samples(start,v,g,t):
    # Include apex exactly, densely cover horizontals and high vertical speeds.
    n=max(2,math.ceil(t*max(64,math.hypot(*v[:2]),abs(v[2]),abs(v[2]-g*t))/24))
    ts={t*i/n for i in range(n+1)}
    if 0<v[2]/g<t:ts.add(v[2]/g)
    return [_arc(start,v,g,u) for u in sorted(ts)]


def add_pad(scene,name,kind,trigger,launch_foot,landing_foot,rise,gravity=800):
    if kind not in ('lift','hyper','tactical','start'):raise ValueError('Unknown pad kind '+str(kind))
    l=_xyz(launch_foot); d=_xyz(landing_foot);g=float(gravity);h=float(rise)
    if not all(map(math.isfinite,(g,h))) or min(g,h)<=0:raise ValueError('Pad gravity and apex rise must be positive')
    ds=_record(scene,name);lo,hi=trigger.bounds;c=tuple((x+y)/2 for x,y in zip(lo,hi))
    if not trigger.intersects_box((l[0],l[1],l[2]+28),(15,15,28)):raise ValueError('Launch hull does not touch '+name)
    vz=math.sqrt(2*g*h);ta=vz/g;t=_duration(vz,g,d[2]-l[2]);v=((d[0]-l[0])/t,(d[1]-l[1])/t,vz)
    # AimAtTarget uses the *trigger AABB centre*, never the actual launch origin.
    apex=(c[0]+v[0]*ta,c[1]+v[1]*ta,c[2]+h);target='ova_pad_'+name+'_apex'
    scene.brush_entity('trigger_push',trigger,target=target);scene.entity('target_position',apex,targetname=target)
    # Floor approaches are authored. Any touching frame can repeat the push until
    # feet have lifted to trigger top. Include the convex footprint plus player
    # world-axis half extents. These samples bound only this authored entry mode.
    xy={(round(p[0]+dx,5),round(p[1]+dy,5)) for p in trigger.vertices for dx,dy in product((-15,15),repeat=2)}
    variants=[(x,y,z) for x,y in sorted(xy) for z in sorted({l[2],max(l[2],hi[2])})]
    rec=dict(id=name,kind=kind,target=target,trigger_center=c,launch_foot=l,landing_foot=d,apex_target=apex,velocity=v,gravity=g,flight_seconds=t,samples=_samples(l,v,g,t),launch_variants=variants,ova_verified=False)
    ds.append(rec);return rec


def add_teleport(scene,name,trigger,destination_foot,yaw,*,arrival_clearance=0):
    ds=_record(scene,name);p=_xyz(destination_foot);yaw=float(yaw)
    if not math.isfinite(yaw):raise ValueError('Invalid teleport angle')
    target='ova_tp_'+name+'_dest';origin=(p[0],p[1],p[2]+24+arrival_clearance)
    scene.brush_entity('trigger_teleport',trigger,target=target);scene.entity('misc_teleporter_dest',origin,targetname=target,angle=fmt(yaw))
    rec=dict(id=name,kind='teleport',target=target,destination_foot=p,destination_origin=origin,yaw=yaw,ova_verified=False)
    ds.append(rec);return rec


def add_loadout(scene,spawn):
    """Spawn is an ENTITY origin. Compatible with existing V1 target_give. Grant both weapons."""
    x,y,z=_xyz(spawn); ents=[e for e,_ in scene.entities];give='ova_spawn_give'; existing=[e for e in ents if e.get('targetname')==give]
    if any(e['classname']!='target_give' for e in existing) or len(existing)>1:raise ValueError('Spawn give name collision')
    item=existing[0]['target'] if existing else 'ova_race_weapons'
    if not existing:scene.entity('target_give',(x,y,z+64),targetname=give,target=item)
    for i,k in enumerate(('weapon_rocketlauncher','weapon_plasmagun')):
        if not any(e.get('targetname')==item and e['classname']==k for e in ents):scene.entity(k,(x,y,z+8+24*i),targetname=item,count='100')
    for e in ents:
        if e['classname'] in ('info_player_start','info_player_deathmatch'):e['target']=give


def check_pads(scene):
    """Check the nominal and expanded edge/corner ground-entry arc samples. No air steering,
    rockets, networking, fall damage, entity prediction, or proof of human playability."""
    sp=Spatial([b for b in scene.brushes if b.solid]);results=[]
    def supports(p):
        return all(any(abs(z-p[2])<0.55 for z in sp.raw_floors(p[0]+dx,p[1]+dy)) for dx,dy in product((-14.99,14.99),repeat=2))
    for d in scene.metadata.get('race_devices',[]):
        if d['kind']=='teleport':
            p=d['destination_foot'];a=math.radians(d['yaw']);
            # Authored exit: flat supported runout exceeds baseline 400 u/s * 160 ms.
            for s in range(0,81,8):
                q=(p[0]+math.cos(a)*s,p[1]+math.sin(a)*s,p[2]);
                if not supports(q) or not sp.can_stand(*q):raise ValueError('Blocked/unsupported teleport exit '+d['id'])
                for ent,brushes in scene.entities:
                    if ent['classname']=='trigger_push' and any(b.intersects_box((q[0],q[1],q[2]+28),(15,15,28)) for b in brushes):
                        raise ValueError('Teleport exit intersects pad before safe runout '+d['id'])
            continue
        l=d['launch_foot'];v=d['velocity'];g=d['gravity'];z=d['landing_foot'][2]
        for orig in [l]+d['launch_variants']:
            t=_duration(v[2],g,z-orig[2]);q=_arc(orig,v,g,t)
            block=_arc_blocker(sp,orig,v,g,t)
            if block is not None:raise ValueError('Obstructed pad hull %s on %s'%(d['id'],block))
            if not supports(q):raise ValueError('Unsupported pad landing %s at %s'%(d['id'],q))
        results.append(d['id'])
    return results


def weapon_window(launch_edge,landing_edge,landing_depth,landing_width,vertical_speed,
                  gravity=800,margin=12,launch_setback=40,approach=None):
    """Necessary geometric speed interval for a fixed post-impulse vz and level
    parallel edges; coordinates and dimensions are taken from actual geometry.
    Pace is a FORWARD component (not total speed on an offset landing)."""
    a=_xyz(launch_edge);b=_xyz(landing_edge)
    delta=(b[0]-a[0],b[1]-a[1]);f=delta if approach is None else tuple(approach)
    if len(f)!=2:raise ValueError('Approach needs two horizontal components')
    norm=math.hypot(*f)
    if not math.isfinite(norm) or norm<1e-5:raise ValueError('No forward direction')
    f=tuple(x/norm for x in f);s=(-f[1],f[0])
    gap=sum(x*y for x,y in zip(delta,f));dz=b[2]-a[2]
    D,W,vz,g,m,u=map(float,(landing_depth,landing_width,vertical_speed,gravity,margin,launch_setback))
    if not all(map(math.isfinite,(D,W,vz,g,m,u))) or min(vz,g,gap)<=0 or min(m,u)<0:raise ValueError('Invalid weapon gap')
    # Projection of the WORLD-axis 30 x 30 AABB on the two track directions.
    r=15*(abs(f[0])+abs(f[1]));sr=15*(abs(s[0])+abs(s[1]))
    near=r+m;far=D-r-m;side=W/2-sr-m
    if far<=near or side<=0 or u<r:raise ValueError('Landing too narrow/shallow or launch setback too small')
    t=_duration(vz,g,dz)
    return dict(gap_edge_to_edge_u=gap,lateral_edge_offset_u=sum(x*y for x,y in zip(delta,s)),
        height_change_u=dz,forward=f,side=s,projected_hull_half_u=[r,sr],landing_depth_u=D,
        landing_width_u=W,margin_u=m,usable_landing_depth_u=[near,far],usable_landing_side_u=[-side,side],
        launch_setback_u=u,flight_seconds=t,assumed_post_impulse_vz_u_s=vz,gravity=g,
        speed_window_u_s=[(gap+u+near)/t,(gap+u+far)/t])


def _offset(edge,f,s,along,across):
    return (edge[0]+along*f[0]+across*s[0],edge[1]+along*f[1]+across*s[1],edge[2])


def add_weapon_line(scene,name,kind,launch_edge,landing_edge,landing_depth,landing_width,vertical_speed,
                    gravity=800,margin=12,launch_setback=40,approach=None):
    """Record an ordinary (unassisted by a trigger) weapon/speed-gap leg.
    Split a two-hop line into two records; a plasma climb is NOT modelled as a force."""
    records=scene.metadata.setdefault('weapon_lines',[])
    if not name or any(d['id']==name for d in records):raise ValueError('Duplicate weapon leg id: '+str(name))
    a=_xyz(launch_edge);b=_xyz(landing_edge)
    base=weapon_window(a,b,landing_depth,landing_width,vertical_speed,gravity,margin,launch_setback,approach)
    f,s=base['forward'],base['side'];depth=base['usable_landing_depth_u'];width=base['usable_landing_side_u'][1]
    ds=min(8.,(launch_setback-base['projected_hull_half_u'][0])/2);side_shift=min(12.,width/2)
    variants=[]
    for label,du,dv,side,k in [('central',0,1.,0,.5),('early',ds,.95,side_shift,.25),('late',-ds,1.05,-side_shift,.75)]:
        w=weapon_window(a,b,landing_depth,landing_width,vertical_speed*dv,gravity,margin,launch_setback+du,f)
        p=_offset(a,f,s,-w['launch_setback_u'],side);q=_offset(b,f,s,depth[0]+k*(depth[1]-depth[0]),side)
        t=w['flight_seconds'];v=((q[0]-p[0])/t,(q[1]-p[1])/t,w['assumed_post_impulse_vz_u_s'])
        variants.append(dict(label=label,launch_foot=p,landing_foot=q,velocity=v,
            forward_u_s=v[0]*f[0]+v[1]*f[1],horizontal_u_s=math.hypot(*v[:2]),speed_window_u_s=w['speed_window_u_s'],
            flight_seconds=t,samples=_samples(p,v,gravity,t)))
    rec=dict(base,id=name,kind=kind,launch_edge=a,landing_edge=b,variants=variants,ova_verified=False,
             model='no-steering free flight after assumed net impulse; no weapon simulation')
    for key in ('launch_foot','landing_foot','velocity','samples'):rec[key]=variants[0][key]
    records.append(rec);return rec


def _arc_blocker(sp,p,v,g,t):
    """Positive-duration intersection of the continuous arc with expanded brush planes.
    Conservative for arbitrary nonaxial edges. Merely touching a floor is allowed."""
    q=_arc(p,v,g,t);ap=_arc(p,v,g,min(max(v[2]/g,0),t))
    lo=(min(p[0],q[0])-15,min(p[1],q[1])-15,min(p[2],q[2]))
    hi=(max(p[0],q[0])+15,max(p[1],q[1])+15,max(p[2],q[2],ap[2])+56)
    for brush in sp.near((lo,hi)):
        if any(brush.bounds[0][j]>=hi[j]-1e-6 or brush.bounds[1][j]<=lo[j]+1e-6 for j in range(3)):continue
        roots=[0.,t];planes=[]
        for n,d in brush.planes:
            a=-.5*n[2]*g;b=sum(x*y for x,y in zip(n,v))
            c=sum(x*y for x,y in zip(n,p))+28*n[2]-d-15*(abs(n[0])+abs(n[1]))-28*abs(n[2])+1e-6
            planes.append((a,b,c))
            if abs(a)<1e-10:
                crosses=[] if abs(b)<1e-10 else [-c/b]
            else:
                det=b*b-4*a*c
                crosses=[] if det<0 else [(-b-math.sqrt(det))/(2*a),(-b+math.sqrt(det))/(2*a)]
            roots.extend(x for x in crosses if 0<x<t)
        roots.sort()
        for x,y in zip(roots,roots[1:]):
            if y-x<=1e-9:continue
            m=(x+y)/2
            if all((a*m+b)*m+c<0 for a,b,c in planes):return brush.tag
    return None


def check_weapon_lines(scene):
    """Source QA of authored edges, three continuous hull arcs and supported endpoints.
    Proves neither the means to produce their initial states nor the next leg's takeoff."""
    sp=Spatial(scene.brushes)
    def onfloor(p):
        return any(abs(p[2]-z)<.55 for z in sp.raw_floors(*p[:2]))
    def supported(p):
        return all(onfloor((p[0]+i,p[1]+j,p[2])) for i,j in product((-14.99,14.99),repeat=2))
    out=[]
    for d in scene.metadata.get('weapon_lines',[]):
        a,b,f,s=d['launch_edge'],d['landing_edge'],d['forward'],d['side']
        for edge,sign in [(a,-1),(b,1)]:
            if not onfloor(_offset(edge,f,s,sign*2,0)) or onfloor(_offset(edge,f,s,-sign*2,0)):
                raise ValueError('Weapon line %s: declared gap edge differs from world floor'%d['id'])
        # Every corner of the advertised effective landing rectangle needs real support.
        for u,w in product(d['usable_landing_depth_u'],d['usable_landing_side_u']):
            if not supported(_offset(b,f,s,u,w)):raise ValueError('Weapon line %s: declared landing footprint exceeds world floor'%d['id'])
        for a in d['variants']:
            if not supported(a['launch_foot']) or not supported(a['landing_foot']):raise ValueError('Unsupported weapon-line endpoint: '+d['id'])
            block=_arc_blocker(sp,a['launch_foot'],a['velocity'],d['gravity'],a['flight_seconds'])
            if block is not None:raise ValueError('Weapon arc %s/%s obstructed by %s'%(d['id'],a['label'],block))
        out.append(d['id'])
    return out


def check_reboost_chain(scene):
    """Bridge the four actual island arcs using their NOMINAL touchdown/takeoff
    feet. Validates ground geometry; cannot verify weapon impulses or movement."""
    rows={d['id']:d for d in scene.metadata.get('weapon_lines',[])}
    chain=['island_leg_'+str(i) for i in range(1,5)]
    if not all(k in rows for k in chain):raise ValueError('Missing reboost chain island legs')
    sp=Spatial(scene.brushes)
    def dot2(a,b):return a[0]*b[0]+a[1]*b[1]
    def same_deck(a,b):
        # Next launch EDGE must be at the far end of the previous receiving deck.
        p=a['landing_edge'];q=b['launch_edge'];d=(q[0]-p[0],q[1]-p[1])
        return (abs(q[2]-p[2])<.1 and abs(dot2(d,a['forward'])-a['landing_depth_u'])<.1
                and abs(dot2(d,a['side']))<=a['landing_width_u']/2-.01
                and dot2(a['forward'],b['forward'])>.9999)
    pairs=list(zip(chain,chain[1:]));alt=rows.get('wall_fast_line')
    shortcut_same=bool(alt and same_deck(alt,rows[chain[2]]))
    if shortcut_same:pairs.append(('wall_fast_line',chain[2]))
    if 'wall_exit_line' in rows and alt:pairs.append(('wall_fast_line','wall_exit_line'))
    entries=[]
    for prev,nxt in pairs:
        a,b=rows[prev],rows[nxt]
        if not same_deck(a,b):raise ValueError('Reboost line does not continue on same island: '+prev+' -> '+nxt)
        p=a['landing_foot'];q=b['launch_foot'];delta=tuple(y-x for x,y in zip(p,q))
        f,s=b['forward'],b['side'];ahead=dot2(delta,f)
        if ahead<=.01 or abs(delta[2])>.1:raise ValueError('Reboost island lacks forward, level ground run: '+prev+' -> '+nxt)
        length=math.hypot(*delta[:2]);tangent=tuple(x/length for x in delta[:2]);n=math.ceil(length/8)
        samples=[]
        for i in range(n+1):
            pt=tuple(x+y*i/n for x,y in zip(p,delta));x,y,z=pt
            if not sp.can_stand(*pt) or not all(any(abs(fl-z)<.55 for fl in sp.raw_floors(x+dx,y+dy))
                    for dx,dy in [(0,0)]+list(product((-14.99,14.99),repeat=2))):
                raise ValueError('Reboost island ground/hull obstructed or unsupported: '+prev+' -> '+nxt)
            samples.append(pt)
        v=a['velocity'];vnext=b['velocity'];dg=tuple(vnext[i]-v[i] for i in range(2))
        arrival_along=dot2(v,tangent)
        if arrival_along<=.01:raise ValueError('Reboost arrival lacks forward carry along ground path: '+prev+' -> '+nxt)
        ground_time=length/arrival_along;dt=a['flight_seconds']+ground_time
        entries.append(dict(from_leg=prev,to_leg=nxt,landing_foot=p,next_launch_foot=q,ground_samples=samples,
             ground_length_u=length,ground_forward_distance_u=ahead,ground_side_distance_u=dot2(delta,s),
             arrival_forward_u_s=dot2(v,f),arrival_side_u_s=dot2(v,s),arrival_ground_path_component_u_s=arrival_along,
             arrival_vertical_u_s=v[2]-a['gravity']*a['flight_seconds'],next_forward_u_s=dot2(vnext,f),
             next_side_u_s=dot2(vnext,s),required_delta_forward_u_s=dot2(dg,f),required_delta_side_u_s=dot2(dg,s),
             estimated_ground_ms=1000*ground_time,preceding_flight_ms=1000*a['flight_seconds'],
             estimated_shot_interval_ms=1000*dt,reference_margin_ms=1000*dt-800,
             meets_ioq3_refire_estimate=(dt>=.8)))
    report=dict(transitions=entries,reference_refire_ms=800,shortcut_joins_second_island=shortcut_same,
                reference='ioquake/ioq3@87a99d18206e878a20289f05ac3c16005dcae5c3:code/game/bg_pmove.c:PM_Weapon, WP_ROCKET_LAUNCHER',
                geometry='four world-axis feet plus center every <= 8 u; standing hull checked',
                timing_assumption='nominal preceding flight plus straight ground path at arrival velocity projected on path; equal shot-to-impulse delay',
                limits='no steering, air/ground friction, impact timing or OVA weapon/movement simulation; delta-v is a demand, not a verified ability',
                all_nominal_intervals_meet_ioq3_reference=all(t['meets_ioq3_refire_estimate'] for t in entries),
                ova_verified=False)
    scene.metadata['reboost_chain']=report;return report
