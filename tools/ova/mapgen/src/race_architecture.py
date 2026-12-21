"""V1.5 solid high-wall silhouettes, architectural crown sections and portals."""
from geometry import Face,Brush
from race import add_course_span

def add_course_crowns(scene,ns,ms,skipped):
    added=0
    for i,(a,b) in enumerate(zip(ns,ns[1:])):
        if i in skipped: continue
        m=ms[b.module] if 0<=b.module<len(ms) else None
        if any(rec.get('start_u',float('inf'))-1<= (a.s+b.s)/2 <=rec.get('end_u',float('-inf'))+1
               for rec in scene.metadata.get('scenery_bays',[])):
            # Do not bridge a real scenic opening with a roof-edge trim.
            continue
        kind=m['kind'] if m else ''
        if scene.metadata.get('course_style') in ('open','hybrid') and (not m or m.get('exposed')):
            # No floating crown in open-sky sections without structural walls.
            continue
        h=352 if kind=='precision_tunnel' and m and .32<(((a.s+b.s)/2-m['start_s'])/m['length'])<.68 else 512
        # thick cap + inset reveal prevents paper-thin silhouette from above
        for side in (-1,1):
            aa=sorted([side*(a.width/2+32),side*(a.width/2+56)])
            bb=sorted([side*(b.width/2+32),side*(b.width/2+56)])
            add_course_span(scene,a,b,*aa,*bb,h-10,h+18,'bevel_metal','bevel_dark','caulk',tag='arena wall crown',detail=True)
        # tunnel entries get a deep lintel/side jamb frame
        if kind=='precision_tunnel' and m:
            t=((a.s+b.s)/2-m['start_s'])/m['length']
            if .27<t<.34 or .66<t<.73:
                add_course_span(scene,a,b,-a.width/2-44,a.width/2+44,-b.width/2-44,b.width/2+44,h,h+26,'bevel_metal','portal_jamb','caulk',tag='deep tunnel portal crown',detail=True)
                added+=1
        added+=2
    scene.metadata['architecture_finish']={'wall_crowns':added,'style':'outside-only crown profiles, completely smooth inner wall plane, tunnel portal crowns'}

def close_unframed_sky_windows(scene):
    """Replace raw sky-as-wall spans left behind by the scenic bay pass.
    The original solid convex hull is IDENTICAL; this alters only its visible
    wall finish. Scenic bay windows were removed by the bay generator and stay
    open, behind their individually checked playerclip volumes.
    """
    count=0
    for br in scene.brushes:
        if br.tag=='high sky window':
            for face in br.faces:
                if face.material=='sky':face.material='wall'
            br.tag='closed upper perimeter facade'
            count+=1
    scene.metadata['closed_upper_wall_spans']=count
    return count


# Base paint, light colour and structural ribs are selected together.
THEMES={
    'industrial': ('graphite','D8904C','1 .62 .33', 'gantry'),
    'futuristic': ('frost','63DDE6','.40 .86 .94', 'chamfer'),
    'space_station': ('graphite','86A8FF','.53 .66 1', 'bulkhead'),
    'ancient_temple': ('sandstone','DEAE53','.87 .68 .33', 'colonnade'),
    'underground': ('sandstone','7FADC7','.50 .68 .78', 'vault'),
    'neon_arena': ('graphite','F568CA','.96 .41 .79', 'fins'),
    'abstract': ('frost','E6C46C','.90 .77 .42', 'planes'),
    'open_sky': ('frost','B8DFFF','.72 .87 1', 'truss'),
}


def select_theme(parameters):
    from map_id import RACE_CENTERLINE_RECIPES
    from randomness import RNG
    name=parameters['theme']
    if name=='auto' and parameters['layout_revision'] in RACE_CENTERLINE_RECIPES:
        choices=list(THEMES)
        if parameters['course_style']=='arena':
            choices.remove('open_sky')
        name=RNG(parameters['seed'],'architecture').choose(choices)
    return name if name in THEMES else None


def dress_start(scene, parameters, nodes):
    """Build a themed launch hall above and beside the existing swept lane."""
    from geometry import prism
    from map_atmosphere import _spot
    from randomness import RNG

    name=select_theme(parameters)
    if name is None:
        return
    _,_,colour,form=THEMES[name]
    rng=RNG(parameters['seed'],'architecture-start')
    width=min(node.width for node in nodes[:4])
    half=width*.5
    start=min(nodes[3].s-40,176)
    step=rng.choose((100,116,128))
    ceiling=rng.choose((360,392,424))
    count=2 if form in ('vault','bulkhead','planes') else 3
    before_chapter=scene.metadata['chapters'][0]['start_s']
    stations=[start+i*step for i in range(count) if start+i*step+48<before_chapter]
    if not stations:
        return

    def mould(poly, y, depth, material, tag):
        # Coordinates lie in the X/Z section of the straight launch lane.
        from race_signage import _panel
        brush=_panel((0,y-depth/2,0),(1,0),(0,1),poly,0,depth,material,'launch '+tag)
        for face in brush.faces:
            face.material=material
        scene.add(brush)

    for y in stations:
        outer=half+20
        for side in (-1,1):
            lip=half-12
            if form in ('colonnade','vault'):
                section=[(lip,0),(outer,0),(outer,ceiling),(lip,ceiling)]
                mould([(side*x,z) for x,z in section],y,44,'architecture_rib','stone pier')
            if form in ('chamfer','truss','planes','vault'):
                shear=82 if form!='planes' else 126
                section=[(outer,ceiling-100),(outer,ceiling+24),(half-shear,ceiling+24)]
                mould([(side*x,z) for x,z in section],y,38,'architecture_rib','diagonal ceiling haunch')
            if form in ('fins','bulkhead','gantry','colonnade'):
                for delta in ((-18,18) if form=='fins' else (0,)):
                    mould([(side*x,z) for x,z in ((lip,112),(outer,112),(outer,ceiling),(lip,ceiling))],
                          y+delta,16,'architecture_rib','wall pilaster')
        beam=52 if form in ('bulkhead','vault') else 26
        mould([(-outer,ceiling),(outer,ceiling),(outer,ceiling+28),(-outer,ceiling+28)],y,beam,
              'architecture_rib','ceiling frame')
        mould([(-half+42,ceiling-3),(half-42,ceiling-3),(half-42,ceiling),(-half+42,ceiling)],
              y,9,'architecture_light','recessed light channel')
        _spot(scene,(0,y,ceiling-12),(0,y+32,12),235,130,colour)

    scene.metadata['architecture_theme']=name
    scene.metadata['launch_architecture']={'form':form,'stations_u':stations,'frame_height_u':ceiling}
