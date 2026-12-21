"""Structural finish profiles: same footprint at foot level. All bevels are real BSP planes."""
import math
from geometry import Brush,Face
def _closed_convex_hull(vertices, topmat, sidemat, bottommat, tag):
    """Construct *every* supporting face of a small convex chamfered brush.

    V1.6 omitted triangular/vertical closure at mixed chamfer corners.  The
    compiler may accept the planes, but its source mesh is not a closed solid.
    This deterministic stdlib hull uses all supporting planes, no fake caps.
    """
    from itertools import combinations
    from geometry import sub, cross, dot, unit
    unique = {}
    count = len(vertices)
    center = tuple(sum(v[j] for v in vertices)/count for j in range(3))
    for ia, ib, ic in combinations(range(count), 3):
        v = cross(sub(vertices[ib], vertices[ia]), sub(vertices[ic], vertices[ia]))
        mag = math.sqrt(dot(v,v))
        if mag < 1e-5: continue
        n = tuple(x / mag for x in v)
        d = dot(n, vertices[ia])
        distance = [dot(n, vv)-d for vv in vertices]
        if min(distance) < -0.002 and max(distance) > 0.002: continue
        if min(distance) >= -0.002: n = tuple(-x for x in n); d = -d
        ids = [i for i,vv in enumerate(vertices) if abs(dot(n,vv)-d) < 0.003]
        if len(ids) < 3: continue
        key = frozenset(ids)
        if key in unique: continue
        origin = tuple(sum(vertices[i][j] for i in ids)/len(ids) for j in range(3))
        u = unit(sub(vertices[ids[0]], origin))
        t = cross(n,u)
        ordered = sorted(ids, key=lambda i:math.atan2(dot(sub(vertices[i],origin),t),dot(sub(vertices[i],origin),u)))
        # Do not export zero-degree turns / T-junctions in a brush polygon.
        simplified=[]
        for j,i in enumerate(ordered):
            prev, nxt = vertices[ordered[j-1]], vertices[ordered[(j+1)%len(ordered)]]
            now = vertices[i]
            area = math.sqrt(dot(cross(sub(now,prev),sub(nxt,now)),cross(sub(now,prev),sub(nxt,now))))
            if area > 0.004: simplified.append(i)
        if len(simplified)<3: continue
        unique[key]=(tuple(simplified),n)
    faces=[]
    for ids,n in unique.values():
        if n[2]<-0.95: material=bottommat
        elif n[2]>0.95: material=topmat
        elif n[2]>.08: material='bevel_metal'
        else: material=sidemat
        faces.append(Face(ids,material))
    hull=Brush(vertices,faces,tag)
    # Topological certificate: all visible mesh edges have two incident faces.
    edges={}
    for face in hull.faces:
        for i,j in zip(face.ids,face.ids[1:]+face.ids[:1]):
            key=tuple(sorted((i,j)));edges[key]=edges.get(key,0)+1
    if not edges or any(v!=2 for v in edges.values()):
        raise ValueError('Unclosed machined deck hull: '+tag)
    return hull

def deck(xys,zs,ends,topmat,sidemat,depth=32):
    # Recess top edges only where exposed; keep original takeoff/landing XY.
    norm=[];ds=[];w=8;d=8
    for i,(a,b) in enumerate(zip(xys,xys[1:]+xys[:1])):
        dx,dy=b[0]-a[0],b[1]-a[1];le=math.hypot(dx,dy)
        n=(dy/le,-dx/le);norm.append(n)
        ds.append(n[0]*a[0]+n[1]*a[1]+(w if ends[i] else 0))
    outer=[]
    for i in range(4):
        n,m=norm[i-1],norm[i];u,v=ds[i-1],ds[i]
        det=n[0]*m[1]-n[1]*m[0]
        outer.append(((u*m[1]-v*n[1])/det,(n[0]*v-m[0]*u)/det))
    points=[(*p,z-depth) for p,z in zip(outer,zs)]
    points += [(*p,z-d) for p,z in zip(outer,zs)]
    points += [(*p,z) for p,z in zip(xys,zs)]
    return _closed_convex_hull(points,topmat,sidemat,'caulk',
                              'machined deck with eight-unit exposed bevel')

def section(scene,a,b,profile,edge,tag):
    # Convex vertical cross-section swept between track-normal stations.
    vs=[]
    for p in (a,b):
        h=math.radians(p.heading)
        vs.extend((p.x+math.cos(h)*o,p.y-math.sin(h)*o,p.z+z) for o,z in profile(p))
    k=len(vs)//2;faces=[Face(tuple(range(k)),'caulk'),Face(tuple(range(k,2*k)),'caulk')]
    faces.extend(Face((i,(i+1)%k,(i+1)%k+k,i+k),edge[i]) for i in range(k))
    return scene.add(Brush(vs,faces,tag,True))
def roof_cove(sc,a,b,z):
    # Triangular 14u ceiling fillet. From the track it reads as one sloped
    # reveal, well above the jump corridor rather than as a hanging obstacle.
    for side in (-1,1):
        section(sc,a,b,lambda p:[(side*(p.width/2),z-14),(side*(p.width/2-14),z),(side*(p.width/2),z)],
                ['bevel_dark','caulk','caulk'],'ceiling wall 45 degree cove')
def pipe_vault(scene,a,b,roof):
    """Build a swept faceted crown over the existing full-width running deck."""
    facets=8
    rise=min(108,roof-296)

    def cross_section(node,i,outer):
        angle=math.pi*i/facets
        half=node.width*.5
        lateral=(half+(6 if outer else -2))*math.cos(angle)
        height=roof-rise+(rise+(14 if outer else 0))*math.sin(angle)
        heading=math.radians(node.heading)
        return (node.x+lateral*math.cos(heading),node.y-lateral*math.sin(heading),
                node.z+node.bank*lateral+height)

    for i in range(facets):
        points=[cross_section(node,j,outer) for node in (a,b)
                for j in (i,i+1) for outer in (False,True)]
        brush=_closed_convex_hull(points,'bevel_dark','bevel_dark','wall','race pipe crown')
        # Match the visible inner barrel over chord seams, including tapered spans.
        for face in brush.faces:
            if abs(face.normal[2])<.96:
                face.material='wall'
        brush.detail=True
        scene.add(brush)

def frame(sc,p,sign):
    # Camera faces a recessed dark backplate, framed by eight bevelled segments
    # and a narrow cool-white luminous gasket. The existing bulkhead seals the end.
    rt=(math.cos(math.radians(p.heading)),-math.sin(math.radians(p.heading)))
    fw=(math.sin(math.radians(p.heading))*sign,math.cos(math.radians(p.heading))*sign)
    zc=139;ww=p.width*.45;hh=119;ch=min(28,ww*.25)
    def octagon(w,h,c):
        return [(-w+c,-h),(w-c,-h),(w,-h+c),(w,h-c),(w-c,h),(-w+c,h),(-w,h-c),(-w,-h+c)]
    def pts(poly,offset):
        return [(p.x+rt[0]*u+fw[0]*offset,p.y+rt[1]*u+fw[1]*offset,p.z+zc+v) for u,v in poly]
    def band(outer,inner,outer_t,inner_t,back,mat):
        for i in range(8):
            j=(i+1)%8;quad=[outer[i],outer[j],inner[j],inner[i]]
            vs=pts(quad,back)+pts(quad[:2],outer_t)+pts(quad[2:],inner_t)
            ff=[Face((0,1,2,3),'caulk'),Face((4,5,6,7),mat)]
            ff += [Face((k,(k+1)%4,(k+1)%4+4,k+4),'portal_jamb' if k==2 else 'caulk') for k in range(4)]
            sc.add(Brush(vs,ff,'octagonal transfer aperture',True))
    o=octagon(ww,hh,ch);i=octagon(ww-12,hh-12,ch-5);j=octagon(ww-16,hh-16,ch-7)
    band(o,i,-1,-13,0,'bevel_metal');band(i,j,-13,-11,0,'portal_light')
    # One non-solid energy film; a physically closed dark receiver plate behind it.
    poly=pts(j,-2);back=pts(j,-1);k=len(poly);ff=[Face(tuple(range(k)),'portal'),Face(tuple(range(k,2*k)),'invisible')]
    ff += [Face((a,(a+1)%k,(a+1)%k+k,a+k),'invisible') for a in range(k)]
    sc.add(Brush(poly+back,ff,'recessed transfer field',True,False))


ROUND_DECK_END_FRACTION = .34


def round_deck(node, offset, width, half_length):
    """One convex landing deck with flat contact edges and the stock deck extent."""
    from geometry import prism
    from race import xy_at

    heading = math.radians(node.heading)
    forward = (math.sin(heading), math.cos(heading))
    radius = math.cos(math.pi / 16)
    polygon = []
    for segment in range(16):
        angle = (segment + .5) * math.tau / 16
        lateral = width * .5 * math.cos(angle) / radius
        longitudinal = half_length * math.sin(angle) / radius
        if abs(math.cos(angle)) < .2:
            lateral = math.copysign(width * ROUND_DECK_END_FRACTION * .5, lateral)
        x, y = xy_at(node, offset + lateral)
        polygon.append((x + longitudinal * forward[0], y + longitudinal * forward[1]))
    return prism(polygon, node.z - 32, node.z, 'race_grating', 'shaft', 'shaft',
                 'rounded race landing', detail=True)


def dress_island(scene, node, side, offset, width, depth, style):
    """Detail brushes sit around the unchanged structural deck and side wall."""
    from geometry import prism
    from race import xy_at

    heading=math.radians(node.heading)
    forward=(math.sin(heading),math.cos(heading))

    def panel(lo,hi,front,back,low,high,tag):
        poly=[]
        for lateral,longitudinal in ((lo,front),(hi,front),(hi,back),(lo,back)):
            x,y=xy_at(node,lateral)
            poly.append((x+forward[0]*longitudinal,y+forward[1]*longitudinal))
        scene.add(prism(poly,node.z+low,node.z+high,
                        'race_structure','race_structure','race_structure',tag,detail=True,solid=False))

    if style==0:
        for half,low,high,part in ((44,-depth,-depth+68,'foot'),
                                   (22,-depth+68,-61,'shaft'),(43,-61,-30,'capital')):
            panel(offset-half,offset+half,-half,half,low,high,'island pier '+part)
    if style in (1,2):
        edge=offset+side*(width/2-10)
        wall=side*(node.width/2+6)
        rise=209
        run=wall-edge
        length=math.hypot(run,rise)
        along=(run/length,rise/length)
        across=(along[1],-along[0])
        links=math.ceil(length/24)
        for index in range(links):
            t=(index+.5)/links
            for u0,u1,v0,v1 in ((-8,-5,-14,14),(5,8,-14,14),(-5,5,-14,-11),(-5,5,11,14)):
                vertices=[]
                for u in (u0,u1):
                    for v in (v0,v1):
                        for thickness in (-2,2):
                            transverse,forward_offset=(u,thickness) if index%2 else (thickness,u)
                            lateral=edge+run*t+transverse*across[0]+v*along[0]
                            z=node.z-20+rise*t+transverse*across[1]+v*along[1]
                            x,y=xy_at(node,lateral)
                            vertices.append((x+forward[0]*forward_offset,y+forward[1]*forward_offset,z))
                material='race_structure'
                brush=_closed_convex_hull(vertices,material,material,material,'island chain link')
                for face in brush.faces:
                    face.material=material
                brush.detail=True
                brush.solid=False
                scene.add(brush)
        lo,hi=sorted((wall-10,wall+10))
        panel(lo,hi,-24,24,184,214,'chain wall anchor')

    # Chipped cladding is scenic. The continuous wall behind it is the trace
    # surface, including for rockets and race wall-assisted jumps.
    if style==2:
        wall=side*node.width/2
        for front,back,low,high,proud in ((-78,-26,18,118,9),(-25,27,27,148,15),(28,65,36,97,7)):
            lo,hi=sorted((wall-side*proud,wall+side*4))
            panel(lo,hi,front,back,low,high,'fractured wall cladding')
