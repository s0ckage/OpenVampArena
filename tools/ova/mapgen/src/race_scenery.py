"""A few enclosed external scenery bays. Never joining course segments.
The full original sky-side collision prism is replaced by playerclip of identical extent.
"""
import math
from copy import deepcopy
from geometry import prism,polygons_overlap,Spatial
OUTER={'outer bottom','outer top','outer west','outer east','outer south','outer north'}
CLIP='race_playerclip'
def _xyh(pts):
    a=sorted(set(tuple(p[:2]) for p in pts))
    def half(xs):
        ret=[]
        for p in xs:
            while len(ret)>1:
                x,y=ret[-2:];cross=(y[0]-x[0])*(p[1]-x[1])-(y[1]-x[1])*(p[0]-x[0])
                if cross>1.e-5:break
                ret.pop()
            ret.append(p)
        return ret
    return half(a)[:-1]+half(reversed(a))[:-1]
def trace(brushes,a,b,mask='shot'):
    """First exact convex entry by a world-space point segment. Clip is invisible to sight."""
    best=None;enter=2.;lo=[min(v,w) for v,w in zip(a,b)];hi=[max(v,w) for v,w in zip(a,b)]
    for brush in brushes:
        if not brush.solid or (mask=='shot' and all(f.material==CLIP for f in brush.faces)):continue
        if any(brush.bounds[1][j]<lo[j] or brush.bounds[0][j]>hi[j] for j in range(3)):continue
        left,right=0.,1.
        for n,k in brush.planes:
            d0=sum(v*w for v,w in zip(a,n))-k;d1=sum(v*w for v,w in zip(b,n))-k
            if d0>0 and d1>0:left,right=2,0;break
            if d0>0:left=max(left,d0/(d0-d1))
            if d1>0:right=min(right,d0/(d0-d1))
            if left>right:break
        if left<right-1.e-7 and left<enter:enter=left;best=brush
    return (best,tuple(v+enter*(w-v) for v,w in zip(a,b))) if best is not None else (None,None)
def _bounds(poly):
    return [min(p[0] for p in poly),min(p[1] for p in poly),max(p[0] for p in poly),max(p[1] for p in poly)]
def _collision(poly,occupied):
    bb=_bounds(poly)
    return any(min(bb[2],other[2])-max(bb[0],other[0])>.01 and min(bb[3],other[3])-max(bb[1],other[1])>.01 and polygons_overlap(poly,pts) for other,pts in occupied)
def _samples(scene):
    md=scene.metadata;ns=md['centerline'];windows={}
    for b in scene.brushes:
        if b.tag=='high sky window':
            c=tuple(sum(v[j] for v in b.vertices)/len(b.vertices) for j in (0,1));windows[(round(c[0],2),round(c[1],2))]=b
    by={}
    for i,(a,b) in enumerate(zip(ns,ns[1:])):
        if b['s']-a['s']<1 or i in md.get('discontinuity_after',[]):continue
        for side in (-1,1):
            def edge(n,f):
                h=math.radians(n['heading']);w=side*(n['width']/2+f)
                return (n['x']+math.cos(h)*w,n['y']-math.sin(h)*w)
            p,q=edge(a,16),edge(b,16);br=windows.get((round((p[0]+q[0])/2,2),round((p[1]+q[1])/2,2)))
            if not br:continue
            pa,pb=edge(a,32),edge(b,32);L=math.dist(pa,pb)
            if L<12:continue
            u=[(pb[j]-pa[j])/L for j in (0,1)];n=[side*u[1],-side*u[0]]
            by.setdefault((b['module'],side),[]).append(dict(i=i,pa=pa,pb=pb,u=u,n=n,L=L,br=br,a=a,b=b))
    cand=[]
    for (chapter,side),spans in by.items():
        for k,v in enumerate(spans):
            run=[v]
            for w in spans[k+1:]:
                if w['i']!=run[-1]['i']+1 or math.dist(w['u'],v['u'])>.001 or sum(t['L'] for t in run)>1152:break
                run.append(w)
            for cut in sorted({1,len(run),max(1,len(run)//2)},reverse=True):
                rr=run[:cut];L=sum(t['L'] for t in rr)
                if L>=85:cand.append((chapter,side,rr,L))
    return sorted(cand,key=lambda r:(r[3]<300,r[1]<0,-min(r[3],1000),r[0],r[2][0]['i']))
def add_scenery(scene):
    md=scene.metadata
    if 'scenery_bays' in md:raise ValueError('Scenery added twice')
    if sum(b.tag in OUTER for b in scene.brushes)!=6:raise ValueError('Expected six generator seal brushes')
    registered=[b for b in scene.brushes if b.tag not in OUTER];occupied=[]
    stand_space=Spatial([b for b in registered if b.solid])
    for b in registered:
        poly=_xyh(b.vertices)
        if len(poly)>=3:occupied.append((_bounds(poly),poly))
    for _,bs in scene.entities:
        for b in bs:
            poly=_xyh(b.vertices)
            if len(poly)>=3:occupied.append((_bounds(poly),poly))
    bays=[];used=set()
    for chapter,side,spans,L in _samples(scene):
        if chapter in used:continue
        first,last=spans[0],spans[-1];p=first['pa'];u,n=first['u'],first['n'];z0=first['a']['z'];z1=last['b']['z']
        def xy(s,r):return (p[0]+s*u[0]+r*n[0],p[1]+s*u[1]+r*n[1])
        def poly(a,b,r,t):return [xy(a,r),xy(b,r),xy(b,t),xy(a,t)]
        # Check every actual brush and brush-entity footprint, not only the spline.
        for depth in (576.,448.,320.,224.):
            reserv=poly(-16,L+16,4,depth+20)
            if max(abs(v) for x in reserv for v in x)>=29450 or _collision(reserv,occupied):continue
            break
        else:continue
        deck=min(z0,z1);low=min(v['br'].bounds[0][2] for v in spans);high=min(v['br'].bounds[1][2] for v in spans)
        sky=deck+1184;bottom=deck-112;prefix='bay '+str(len(bays)+1)+' ';pieces=[]
        def brick(s,t,r,f,lo,hi,top='caulk',side_mat='wall',bottom_mat='caulk',tag='masonry',detail=False):
            b=prism(poly(s,t,r,f),lo,hi,top,side_mat,bottom_mat,prefix+tag,detail=detail);pieces.append(b);return b
        # Physical shell of the individual pocket; its only opening faces the course.
        # Mouth overlaps the existing track's outside face by 4u at all opaque sills.
        brick(-16,L+16,-2,depth+16,bottom-16,bottom,'shaft','caulk',tag='base')
        brick(-16,L+16,-2,depth+16,sky,sky+16,'caulk','caulk','sky',tag='skylid')
        brick(-16,0,-2,depth+16,bottom,sky,'caulk','sky',tag='west reveal')
        brick(L,L+16,-2,depth+16,bottom,sky,'caulk','sky',tag='east reveal')
        brick(0,L,depth,depth+16,bottom,sky,'caulk','sky',tag='sky horizon')
        brick(0,L,-4,8,bottom,max(v['br'].bounds[0][2] for v in spans)+3,'edge','shaft',tag='outside sill')
        brick(0,L,-4,8,high-2,sky,'caulk','sky',tag='above corridor roof')
        # Grounded architecture: a stepped cooling tower, fan of buttresses,
        # cantilever crown, and a skybridged secondary shaft. Original geometry.
        rr=max(94,depth*.40);basew=min(103.,L*.17);A=.62*L
        H=deck+max(704.,min(1016.,low-deck+510+depth*.35))
        tower=brick(A-basew,A+basew,rr,rr+88,bottom,H,'edge','platform',tag='tower spine',detail=True)
        brick(A-basew-10,A+basew+10,rr-7,rr+94,H-30,H,'edge','ruler',tag='tower cornice',detail=True)
        for sign in (-1,1):
            x=A+sign*basew*.72
            brick(x-7,x+7,rr-10,rr,deck+148,H-40,'edge','wall',tag='tower rib',detail=True)
        brick(A-basew*.56,A+basew*.56,rr+20,rr+74,H,H+104,'edge','wall',tag='tower lantern',detail=True)
        B=.18*L;wb=min(52.,L*.09);back=min(depth-40,rr+97)
        brick(B-wb,B+wb,back-28,back+22,bottom,H-258,'edge','wall',tag='secondary shaft',detail=True)
        brick(B-wb,A,rr+42,back+12,H-234,H-198,'edge','shaft','edge',tag='suspended truss',detail=True)
        # Lower massing remains within the runner's peripheral field. Cornices
        # are offset solid brushes; there are no floating facade decals.
        ledge=deck+max(320,low-deck+112)
        brick(B-wb*.70,A+basew*.63,rr+34,back+14,ledge,ledge+34,'edge','wall','edge',tag='low service bridge',detail=True)
        for tier in range(3):
            zz=ledge+56+tier*108
            brick(A-basew-4,A+basew+4,rr-5,rr+42,zz,zz+10,'edge','edge','wall',tag='tower belt',detail=True)
        motifs=['cooling towers','suspended portal','terraced facade','beacon pylons','outer arch','layered buttress']
        seed=int(scene.metadata.get('sections',[{'variant':0}])[chapter]['variant']) if chapter>=0 and chapter<len(scene.metadata.get('sections',[])) else 0
        motif=motifs[(chapter*3+len(bays)*2+seed)%len(motifs)]
        if motif=='suspended portal':
            for f in (.16,.34,.86):
                x=f*L
                brick(x-8,x+8,depth-108,depth-70,bottom,H+24,'edge','wall',tag='portal pier',detail=True)
            brick(.16*L-12,.86*L+12,depth-112,depth-66,H+24,H+64,'edge','shaft','edge',tag='portal crown',detail=True)
            # Folded truss in the facade plane, expressed as actual convex geometry.
            for k in range(3):
                s=.18*L+k*.21*L;t=s+.18*L;zz=(H-126,H+18) if k%2==0 else (H+18,H-126)
                pts=poly(s,t,depth-103,depth-84);lowers=[zz[0],zz[1],zz[1],zz[0]]
                # prism reverses a clockwise footprint: keep its per-vertex heights aligned.
                from geometry import area2
                if area2(pts)<0:pts.reverse();lowers.reverse()
                pieces.append(prism(pts,lowers,[v+18 for v in lowers],'edge','wall','edge',prefix+'diagonal truss',True))
        if motif=='terraced facade':
            for k in range(3):
                x=(.18+.23*k)*L
                brick(x,x+max(12,L*.15),depth-112+k*9,depth-42,bottom,H-94+k*94,'edge','wall',tag='terrace block',detail=True)
                brick(x-4,x+max(12,L*.15)+4,depth-118+k*9,depth-38,H-110+k*94,H-94+k*94,'edge','ruler','wall',tag='terrace crown',detail=True)
        if motif=='beacon pylons':
            for k,frac in enumerate((.12,.35,.78)):
                x=frac*L;w=max(12,min(33,L*.045));top=H+92+72*(k%2)
                brick(x-w,x+w,depth-62,depth-26,deck+96,top,'edge','wall',tag='skyline pylon',detail=True)
                brick(x-w-6,x+w+6,depth-67,depth-21,top-14,top+10,'bevel_metal','bevel_dark',tag='skyline pylon crown',detail=True)
        elif motif=='outer arch':
            for frac in (.13,.83):
                x=frac*L;w=max(12,L*.035)
                brick(x-w,x+w,depth-68,depth-22,deck+120,H+155,'edge','wall',tag='outer arch tower',detail=True)
            brick(.13*L-15,.83*L+15,depth-68,depth-22,H+128,H+162,'edge','wall','edge',tag='monumental arch top',detail=True)
        elif motif=='layered buttress':
            for k in range(5):
                x=(.12+.16*k)*L;w=max(8,min(18,L*.018))
                height=deck+320+(k%3)*126
                brick(x-w,x+w,depth-92,depth-36,deck+32,height,'edge','wall',tag='layered outer pier',detail=True)
                brick(x-w-8,x+w+8,depth-100,depth-28,height-14,height+10,'bevel_metal','bevel_dark',tag='pier cornice',detail=True)
        # Screen the limit with a real datum and two jambs above the visible coping.
        for M in (0,L):
            brick(max(0,M-8),min(L,M+8),2,16,low,high,'edge','wall',tag='window jamb',detail=True)
        original={id(v['br']) for v in spans}
        before=[b for b in registered if id(b) not in original]
        before.extend(pieces);hit=None
        # Endpoint inside facade: closest ray hit must belong to visible new architecture.
        # Primary witness is a standing eye, never a fictitious camera above roof.
        for frac in (.06,.18,.33,.50,.64):
            k=next((v for v in spans if v['b']['s']>=first['a']['s']+frac*(last['b']['s']-first['a']['s'])),last)
            station=first['a']['s']+frac*(last['b']['s']-first['a']['s']);f=max(0,min(1,(station-k['a']['s'])/(k['b']['s']-k['a']['s'])))
            mid=[k['a'][q]+f*(k['b'][q]-k['a'][q]) for q in ('x','y','z')]
            candidates=[(mid[0],mid[1])]+[(mid[0]+w*n[0],mid[1]+w*n[1]) for w in (-56,56,-94,94)]
            eye=None
            for x,y in candidates:
                floors=[z for z in stand_space.floors(x,y) if abs(z-mid[2])<=152 and stand_space.can_stand(x,y,z)]
                if not floors:continue
                foot=min(floors,key=lambda z:abs(z-mid[2]))
                if not all(any(abs(v-foot)<18.1 for v in stand_space.raw_floors(x+dx,y+dy)) for dx in (-14.9,14.9) for dy in (-14.9,14.9)):continue
                eye=(x,y,foot+50);break
            if eye is None:continue
            for height in (ledge+64,deck+500,H-320,H-180,H-80):
                target=(*xy(A,rr+8),height)
                obj,hp=trace(before,eye,target)
                if obj in pieces and any(obj.tag.endswith(t) for t in ('tower spine','tower rib','tower cornice','suspended truss','tower belt','low service bridge')):hit=(eye,hp,obj.tag,station,target);break
            if hit:break
        if not hit:continue
        clips=[]
        for v in spans:
            cp=deepcopy(v['br']);cp.tag=prefix+'continuous playerclip';cp.solid=True;cp.detail=True
            for face in cp.faces:face.material=CLIP
            clips.append(cp)
        eye,hp,tag,station,target=hit;cliphit,_=trace(clips,eye,target,mask='player')
        if cliphit is None:continue
        scene.brushes=[b for b in scene.brushes if id(b) not in original]+pieces+clips
        registered=before+clips;used.add(chapter);occupied.append((_bounds(reserv),reserv))
        bays.append(dict(chapter=chapter,side='right' if side>0 else 'left',start_u=round(first['a']['s'],2),end_u=round(last['b']['s'],2),bay_depth_u=depth,window_length_u=round(L,2),motif=motif,clip_volumes=len(clips),clip_centres=[tuple(sum(v[j] for v in cp.vertices)/len(cp.vertices) for j in range(3)) for cp in clips],source_solid_clip_shape_unchanged=True,scenery_brushes=len(pieces),view_station_u=round(station,2),view_eye=eye,view_target=target,view_contact=hp,first_visible_brush=tag,footprint=reserv))
        if len(bays)>=3:break
    if bays:
        scene.brushes=[b for b in scene.brushes if b.tag not in OUTER];scene.seal()
    md['scenery_bays']=bays;return bays


def verify_scenery_bsp(bsp,scene,failures,summary):
    # Independent postcompile witnesses at the exact view ray + interior of
    # every authored clip. Only used when a genuine compiler produced a BSP.
    for index,rec in enumerate(scene.metadata.get('scenery_bays',[])):
        ray=bsp.shot(rec['view_eye'],rec['view_target'])
        if ray is None or math.dist(ray[0],rec['view_contact'])>2 or ray[1][1]&(4|16):
            failures.append(dict(type='scenery_view_occluded_or_missing',bay=index+1))
        for p in rec['clip_centres']:
            if not bsp.model_contents_at(0,p,0x10000) or bsp.model_contents_at(0,p,1):
                failures.append(dict(type='scenery_boundary_not_playerclip_only',bay=index+1,point=p))
        summary['scenery_view_rays']+=1;summary['scenery_playerclip_witnesses']+=len(rec['clip_centres'])
