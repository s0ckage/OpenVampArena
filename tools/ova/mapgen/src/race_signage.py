"""Baked black/white body-side markings registered by arclength to true wall chords.
_panel remains a shared builder for other non-solid devices such as the radar case."""
import math
from geometry import Brush,Face,Spatial
def diff(b,a):return (b-a+180)%360-180
def _turns(ns,skip):
    groups=[]
    for i,(a,b) in enumerate(zip(ns,ns[1:])):
        angle=diff(b['heading'],a['heading'])
        if i in skip or abs(angle)<.01 or b['s']<=a['s']+.01:continue
        sign=1 if angle>0 else -1
        if groups and groups[-1]['last']+1==i and groups[-1]['sign']==sign and groups[-1]['chapter']==b['module']:
            groups[-1]['last']=i;groups[-1]['angle']+=angle
        else:groups.append(dict(first=i,last=i,sign=sign,angle=angle,chapter=b['module']))
    return groups
def _at(ns,s,skip):
    for i,(a,b) in enumerate(zip(ns,ns[1:])):
        if i in skip or b['s']<=a['s'] or s<a['s']-.00001 or s>b['s']+.00001:continue
        t=max(0,min(1,(s-a['s'])/(b['s']-a['s'])))
        x,y,z,w=[a[k]+(b[k]-a[k])*t for k in ('x','y','z','width')]
        yaw=math.radians(a['heading']+diff(b['heading'],a['heading'])*t)
        return (x,y,z),w,(math.sin(yaw),math.cos(yaw)),(math.cos(yaw),-math.sin(yaw))
    raise ValueError('No physical route at guide station '+str(s))
def _panel(center,right,forward,shape,t0,t1,mat,tag):
    k=len(shape)
    vs=[(center[0]+right[0]*u+forward[0]*t,center[1]+right[1]*u+forward[1]*t,center[2]+v) for t in (t0,t1) for u,v in shape]
    fs=[Face(tuple(range(k)),mat),Face(tuple(range(k,2*k)),'invisible')]
    fs.extend(Face((i,(i+1)%k,(i+1)%k+k,i+k),'invisible') for i in range(k))
    return Brush(vs,fs,tag,detail=True,solid=False)
def _visible(sp,a,b):
    lo=tuple(min(x,y) for x,y in zip(a,b));hi=tuple(max(x,y) for x,y in zip(a,b))
    for br in sp.near((lo,hi)):
        if any(hi[j]<br.bounds[0][j] or lo[j]>br.bounds[1][j] for j in range(3)):continue
        enter,leave=0.,1.
        for n,d in br.planes:
            da=sum(x*y for x,y in zip(a,n))-d;db=sum(x*y for x,y in zip(b,n))-d
            if da>0 and db>0:enter,leave=1,0;break
            if da>0:enter=max(enter,da/(da-db))
            if db>0:leave=min(leave,da/(da-db))
            if enter>leave:break
        if enter<leave-1e-6:return False
    return True


def _wall_guides(chords, initial, ns, skip, bound, start, pitch, low, high, phase_shift):
    phase = phase_shift
    bands, boards = [], []
    for host, face, mat, l, r, a, b, z, zz, side in chords:
        length = math.dist(a,b)
        dx,dy = (b[0]-a[0])/length,(b[1]-a[1])/length
        u = (dx/pitch,dy/pitch,0)
        v = (dx*(zz-z)/length/512,dy*(zz-z)/length/512,-1/512)
        uv = (phase/pitch-u[0]*a[0]-u[1]*a[1],.5+(z+low)/512-v[0]*a[0]-v[1]*a[1])
        inward = (-side*dy,side*dx)
        bands.append(dict(material=mat,p0=[*a,z+low],p1=[*b,zz+low],height=high-low,
                          pitch=pitch,length=length,phase=phase,uv_u=u,uv_v=v,uv_offset=uv))
        first = math.ceil(phase/pitch-.48)
        for rep in range(first,math.ceil((phase+length)/pitch-.48)):
            t = ((rep+.48)*pitch-phase)/length
            station = l+(r-l)*t
            center = (a[0]+t*(b[0]-a[0]),a[1]+t*(b[1]-a[1]),z+t*(zz-z)+(low+high)/2)
            point = (center[0]+inward[0]*.5,center[1]+inward[1]*.5,center[2])
            for distance in (320,224,160,112,72,40,24):
                if station-distance<=bound: continue
                c,_,_,_ = _at(ns,station-distance,skip)
                eye = (c[0],c[1],c[2]+50)
                if _visible(initial,eye,point):
                    boards.append(dict(station_u=round(station,3),role='advance' if station<start else 'curve',
                                       lead_to_turn_u=round(max(0,start-station),2),outer_side='right' if side>0 else 'left',
                                       center=list(center),width_u=pitch,height_u=high-low,hardware='solid_wall_material',
                                       material=mat,forward=[dx,dy],upstream_eye=list(eye),visible_from_u=distance,chevrons=1))
                    break
        phase += length
    return bands, boards


def add_turn_guides(scene):
    """Rebuild the existing outer wall, occupying exactly its previous solid hull.
    Only its 80u belt changes material. UV phase is continuous across chord joints;
    the lightmapped black/white paint has no sign entity, stand-off or duplicate face.
    """
    md=scene.metadata
    if 'turn_guides' in md:raise ValueError('Turn guides already present')
    ns=md['centerline'];skip=set(md.get('discontinuity_after',[]));groups=_turns(ns,skip)
    if md.get('course_style') in ('open','hybrid'):
        md['turn_wall_bands']=[];md['turn_guides']=[]
        md['open_turn_angles']=[dict(start_u=ns[g['first']]['s'],angle_deg=g['angle']) for g in groups]
        return []
    hosts={b.turnhost[:2]:b for b in scene.brushes if hasattr(b,'turnhost')}
    initial=Spatial(scene.brushes);painted=set();bands=[];turns=[];last_end=ns[0]['s']
    for gi,g in enumerate(groups):
        s0=ns[g['first']]['s'];s1=ns[g['last']+1]['s'];side=-g['sign']
        bound=max([ns[0]['s']]+[ns[i+1]['s'] for i in skip if i<g['first']])
        # A reversal may announce its next outside edge on the opposite wall.
        adv=max(bound+24,s0-520)
        if gi and groups[gi-1]['last']+1==g['first']:adv=max(adv,s0-min(240,(s0-ns[groups[gi-1]['first']]['s'])*.6))
        else:adv=max(adv,last_end)
        chords=[];last_end=s1;pitch=168.;low=46.;high=126.
        for i,(a,b) in enumerate(zip(ns,ns[1:])):
            l=max(adv,a['s']);r=min(s1,b['s']);ds=b['s']-a['s']
            if r-l<1 or ds<=0 or i in skip:continue
            host=hosts.get((i,side))
            if not host:continue # intact impact/rebound walls retain the true projectile contact material
            if id(host) in painted:continue
            def ed(n,d):
                h=math.radians(n['heading']);return (n['x']+math.cos(h)*d,n['y']-math.sin(h)*d)
            aa=sorted((side*a['width']/2,side*(a['width']/2+32)));bb=sorted((side*b['width']/2,side*(b['width']/2+32)))
            def chord(s):
                t=(s-a['s'])/ds
                def between(x,y):return tuple((1-t)*p+t*q for p,q in zip(x,y))
                za=a['z']+a.get('bank',0)*side*a['width']/2
                zb=b['z']+b.get('bank',0)*side*b['width']/2
                return between(ed(a,aa[0]),ed(b,bb[0])),between(ed(a,aa[1]),ed(b,bb[1])),(1-t)*za+t*zb
            # Keep the structural brush untouched, including its portal planes.
            # The shader paints directly onto the existing inner face. The first
            # covered wall chord starts at its real joint rather than mid-brush.
            k=len(bands)+len(chords);mat='turn_%03d'%k
            l=a['s'];r=b['s']
            face=host.turnface if hasattr(host,'turnface') else host.faces[5 if side>0 else 3]
            l0,l1,z=chord(l);r0,r1,zz=chord(r);A,B=(l0,r0) if side>0 else (l1,r1)
            chords.append((host,face,mat,l,r,A,B,z,zz,side))
        # A short reversal can place its only upstream wall between arrows.
        # Try the established phase first, then shift the same continuous belt.
        for shift in (0.,pitch/4,pitch/2,3*pitch/4):
            group_bands,out=_wall_guides(chords,initial,ns,skip,bound,s0,pitch,low,high,shift)
            if {entry['role'] for entry in out}=={'curve','advance'}:break
        else:
            raise ValueError('Missing visible advance or curve wall paint: '+str(gi))
        for host,face,mat,*_ in chords:
            face.material=mat
            painted.add(id(host))
        bands.extend(group_bands)
        turns.append(dict(id=gi+1,chapter=g['chapter'],direction='right' if g['sign']>0 else 'left',signed_angle_deg=g['angle'],turn_start_u=s0,turn_end_u=s1,boards=out))
    md['turn_wall_bands']=bands;md['turn_guides']=turns
    return turns
