"""V1.7 original open-sky skyline, real solid-bounded window galleries and geometry audit.

All architecture is physical convex brushwork, behind the play corridor and
never protected by invisible playerclip. Only Q3 trigger entities are nonvisual.
"""
from __future__ import annotations
import collections
import math
from geometry import prism
from randomness import RNG

OUTER={'outer west','outer east','outer south','outer north','outer top','outer bottom'}
FORBIDDEN={'caulk','nodraw','invisible','playerclip','race_playerclip','clip'}


def _shell_brick(scene, origin, forward, right, x0,x1,y0,y1,z0,z1,
                 material='facade_plate', top='facade_trim', tag='skyline mass'):
    if x1<=x0 or y1<=y0 or z1<=z0:raise ValueError('Skyline zero-thickness element')
    def pt(x,y):
        return (origin[0]+forward[0]*x+right[0]*y,
                origin[1]+forward[1]*x+right[1]*y)
    poly=[pt(x0,y0),pt(x1,y0),pt(x1,y1),pt(x0,y1)]
    return scene.add(prism(poly,z0,z1,top,material,material,tag,detail=True))


def add_skyline(scene,ns,chapters,skipped,options):
    """Four distinct external landmark families; deterministic, unobstructed corridors.

    Skyline pieces deliberately sit outside the side-route/shortcut envelope.
    Window galleries have genuinely open rectangular holes (no clip sheets,
    nodraw panes or fake sky on a wall), with distant towers framed behind.
    """
    if scene.metadata.get('course_style')=='arena':
        scene.metadata['skyline_landmarks']=[];return []
    from race_open import _node_at
    rng=RNG(options['seed'],'v17-architectural-horizon')
    candidates=[m for m in chapters if m.get('exposed') and m['length']>=650 and
                m['kind'] not in ('portal_transfer','speed_gap')]
    records=[]
    void_bottoms=[check["point"][2]-check["depth"] for check in scene.metadata["challenge_checks"] if check["kind"]=="void"]
    foundation_z=min(min(node.z for node in ns)-768,min(void_bottoms,default=0)-192)
    for m in candidates:
        if len(records)>=7:break
        p=_node_at(ns,skipped,m['start_s']+m['length']*.52)
        heading=math.radians(p.heading)
        forward=(math.sin(heading),math.cos(heading))
        lateral=(math.cos(heading),-math.sin(heading))
        # Avoid route intersections even when the visual silhouette is huge.
        mode=['vaulted-gallery','twin-spires','industrial-bastion','arcology-gate'][(m['id']+rng.next(24))%4]
        for sign in (m['side'],-m['side']):
            offset=800+rng.next(3)*96+p.width*.5
            center=(p.x+sign*lateral[0]*offset,p.y+sign*lateral[1]*offset)
            if max(abs(t) for t in center)>=26800:continue
            # 330-unit clear plan-view radius around every centerline point.
            if any(math.hypot(center[0]-v.x,center[1]-v.y)<460 for v in ns):continue
            break
        else:continue
        # Reorient y=+ toward the external landscape on either side.
        right=(lateral[0]*sign,lateral[1]*sign)
        ox,oy=center
        z=p.z;foot=z-480
        prefix=f'skyline chapter {m["id"]} {mode} '
        def add(x0,x1,y0,y1,z0,z1,mat='facade_plate',top='facade_trim',name='mass'):
            return _shell_brick(scene,(ox,oy),forward,right,x0,x1,y0,y1,z0,z1,mat,top,prefix+name)
        start=len(scene.brushes)
        # A continuous plinth supports the landmark, including the secondary
        # structures behind the facade. Its face stays outside the race line.
        add(-263,263,-86,304,foundation_z,foot,'wall','facade_trim','foundation')
        add(-340,340,-156,372,foundation_z,foundation_z+24,'shaft','race_grid','service terrace')
        add(-340,-326,-156,372,foundation_z+24,foundation_z+64,'wall','facade_trim','terrace west wall')
        add(326,340,-156,372,foundation_z+24,foundation_z+64,'wall','facade_trim','terrace east wall')
        add(-326,326,358,372,foundation_z+24,foundation_z+64,'wall','facade_trim','terrace back wall')
        add(-254,254,-80,296,foot,foot+32,'facade_trim','edge','base course')
        # Distinct facade outlines. Every solid has complete visible top/bottom/sides.
        if mode=='vaulted-gallery':
            # A true open window framed by two pylons, sill and deep two-tier lintel.
            for x in (-240,196):
                add(x,x+44,-40,38,foot,z+890,name='gallery pier')
                add(x-13,x+57,-57,54,z+824,z+870,'facade_trim','edge',name='pier shoulder')
            add(-244,244,-50,46,z+860,z+920,'facade_plate','facade_trim','gallery lintel')
            add(-225,225,-28,28,z+250,z+288,'facade_trim','edge','gallery sill')
            add(-210,210,13,40,z+920,z+952,'facade_trim','edge','upper crest')
            # Framed view actually remains empty between sill and lintel.
            add(-53,53,185,277,foot,z+1180,name='distant needle')
            add(-76,76,173,287,z+1140,z+1208,'facade_trim','edge','needle crown')
        elif mode=='twin-spires':
            for x,h in ((-240,1140),(150,1490)):
                add(x,x+92,-38,84,foot,z+h,name='spire shaft')
                add(x-13,x+105,-54,100,z+h-38,z+h+20,'facade_trim','edge','spire top cornice')
                add(x+26,x+66,-54,-38,z+400,z+h-90,'wall','facade_trim','exposed vertical rib')
                add(x+8,x+85,-32,78,z+h+20,z+h+110,'facade_plate','facade_trim','spire lantern')
            add(-165,150,-4,22,z+390,z+436,'facade_trim','edge','skybridge')
            add(-168,150,35,70,z+950,z+985,'facade_plate','facade_trim','broken suspension span')
        elif mode=='industrial-bastion':
            add(-225,225,-40,134,foot,z+575,name='bastion keep')
            add(-248,248,-59,151,z+534,z+590,'facade_trim','edge','keep overhang')
            for k in range(5):
                x=-201+k*96
                add(x,x+31,-69,-40,z+130,z+660,'facade_trim','edge','vertical buttress')
            for k in range(3):
                lo=z+575+k*104
                add(-160+k*24,160-k*24,-11,105,lo,lo+112,'facade_plate','facade_trim','tiered keep top')
            add(-92,92,18,83,z+891,z+945,'facade_trim','edge','signal parapet')
        else:  # arcology gate: architectural aperture with daylight and skyline beyond
            for x in (-240,164):
                add(x,x+76,-62,78,foot,z+1060,name='gateway pylon')
                add(x-18,x+94,-80,95,z+1014,z+1076,'facade_trim','edge','pylon coping')
            add(-249,249,-72,90,z+1028,z+1096,'facade_plate','facade_trim','gateway roof')
            add(-218,218,18,70,z+188,z+220,'facade_trim','edge','sill below open arch')
            for j in range(4):
                height=z+540+j*96
                add(-160+j*70,-150+j*70,205,241,foot,height,'wall','facade_trim','distant antenna fin')
        records.append(dict(chapter=m['id'],style=mode,side=('right' if sign>0 else 'left'),
                            center_xy=[round(ox,1),round(oy,1)],brushes=len(scene.brushes)-start,
                            solid_world_faces=True,open_view_through_frame=mode in ('vaulted-gallery','arcology-gate')))
    scene.metadata['skyline_landmarks']=records
    if records:
        scene.metadata['exterior_ground_z']=foundation_z
    return records


def finish_world_solids(scene):
    """Visible, complete materials on every world brush face in Open/Hybrid.

    Nonvisual **trigger entities** are still required for timing, teleports and
    fall resets. They are separate from solid world geometry and intentionally
    excluded from this finish pass.
    """
    if scene.metadata.get('course_style')=='arena':return None
    replaced=collections.Counter()
    for b in scene.brushes:
        for f in b.faces:
            if f.material=='caulk':
                f.material='shaft' if f.normal[2]<-.3 else 'ceiling' if f.normal[2]>.3 else 'wall'
                replaced['caulk']+=1
            elif f.material=='invisible':
                f.material=(next((v.material for v in b.faces if v.material!='invisible'),'portal')
                            if not b.solid else 'facade_plate')
                replaced['invisible']+=1
            elif 'playerclip' in f.material.lower() or f.material in ('nodraw','clip'):
                raise ValueError('Invisible world collision is forbidden in Open/Hybrid: '+b.tag)
    for ent,brushes in scene.entities:
        if ent.get('classname')=='func_static':
            for b in brushes:
                visible=next((f.material for f in b.faces if f.material!='invisible'),None)
                if visible:
                    for f in b.faces:
                        if f.material=='invisible':f.material=visible;replaced['func_static invisible']+=1
    audit=verify_closed_world(scene,require_visible=True)
    scene.metadata['world_finish_audit']={**audit,'replaced_hidden_faces':dict(replaced),
             'trigger_entity_exemption':'technical timing/pad/teleport/hurt volumes only'}
    return scene.metadata['world_finish_audit']


def verify_closed_world(scene,require_visible=False):
    """Complete topological manifold: each indexed edge joins exactly 2 faces.
    Checks convex brush topology, material visibility and six sky boundaries.
    """
    checked=0;edge_count=0
    brush_sets=[scene.brushes] + [brushes for ent,brushes in scene.entities]
    for b in (brush for brushes in brush_sets for brush in brushes):
        if require_visible and b in scene.brushes:
            bad={f.material for f in b.faces if f.material in FORBIDDEN or
                 'playerclip' in f.material.lower()}
            if bad:raise ValueError(f'Forbidden world face in {b.tag}: {bad}')
        edges=collections.Counter()
        for f in b.faces:
            if len(f.ids)<3 or len(set(f.ids))<3:
                raise ValueError('Degenerate world face in '+b.tag)
            for i,j in zip(f.ids,f.ids[1:]+f.ids[:1]):
                if i==j:raise ValueError('Zero-length topology edge in '+b.tag)
                edges[tuple(sorted((i,j)))]+=1
        if not edges or any(n!=2 for n in edges.values()):
            raise ValueError('Unclosed world brush (edge incidence != 2): '+b.tag)
        checked+=1;edge_count+=len(edges)
    if require_visible:
        outer=[b for b in scene.brushes if b.tag in OUTER]
        if len(outer)!=6 or any(f.material!='sky' for b in outer for f in b.faces):
            raise ValueError('Open world does not have six complete textured sky brushes')
    return {'all_brushes_including_triggers':checked,'world_brushes':len(scene.brushes),'verified_edges':edge_count,'topologically_closed':True,
            'invisible_world_faces':0 if require_visible else None,
            'sky_brushes':6 if require_visible else None}
