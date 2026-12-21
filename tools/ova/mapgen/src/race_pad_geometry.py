"""Flush geometric pad inlays. One convex polygon supplies both the visible world
top and the trigger. Surrounding deck strips stop on the polygon's actual edges."""
import math
from geometry import prism

SIZES={'start':(112,112),'tactical':(96,112),'hyper':(112,160),'lift':(128,128)}

def visual(name,kind,p,off,size=None):
    w,l=size if size is not None else SIZES[kind];u=w/2;v=l/2
    if kind=='lift':
        # Flat axial limits with a regular 16-gon, exactly 128u across extrema.
        ring=[(round(u*math.cos(i*math.pi/8),8),round(v*math.sin(i*math.pi/8),8)) for i in range(16)]
    else:
        c=12
        ring=[(-u+c,-v),(u-c,-v),(u,-v+c),(u,v-c),(u-c,v),(-u+c,v),(-u,v-c),(-u,-v+c)]
    a=math.radians(p.heading);f=(math.sin(a),math.cos(a));s=(math.cos(a),-math.sin(a))
    center=(p.x+s[0]*off,p.y+s[1]*off,p.z)
    pts=[(center[0]+s[0]*x+f[0]*y,center[1]+s[1]*x+f[1]*y) for x,y in ring]
    return dict(id=name,kind=kind,material='dev_'+name,shape='circle16' if kind=='lift' else 'chamfered',
        width=w,length=l,center=center,forward=f,polygon=pts,ring_station=[(x+off,y+p.s) for x,y in ring],station=p.s,offset=off)

def sides(v,s):
    hits=[]
    for (x1,y1),(x2,y2) in zip(v['ring_station'],v['ring_station'][1:]+v['ring_station'][:1]):
        if max(y1,y2)+1e-5<s or min(y1,y2)-1e-5>s:continue
        if abs(y2-y1)<1e-7:hits.extend((x1,x2))
        else:hits.append(x1+(x2-x1)*(s-y1)/(y2-y1))
    if not hits:raise ValueError('Deck missing pad contour slice')
    return min(hits),max(hits)

def remaining(v,s1,s2,left1,right1,left2,right2):
    if not v:return [(left1,right1,left2,right2)]
    a,b=sides(v,s1);c,d=sides(v,s2)
    if a<left1-.01 or b>right1+.01 or c<left2-.01 or d>right2+.01:raise ValueError('Pad exceeds its supporting deck: '+v['id'])
    return [(left1,a,left2,c),(b,right1,d,right2)]

def build(scene,v):
    z=v['center'][2];poly=v['polygon'];sm='shaft' if v['id']=='canal_launch' else 'wall'
    scene.add(prism(poly,z-(40 if v['id']=='canal_launch' else 48),z,v['material'],sm,'caulk','flush device '+v['id']))
    return prism(poly,z,z+6,'trigger','trigger','trigger','pad sensor '+v['id'],solid=False)

def bypass(scene,sp,v,at,xy_at):
    """Measure a continuous separate grounded approach past the pad, not a path
    across the following weapon gap. Test full standing hull against the trigger."""
    if v['kind'] not in ('tactical','hyper'):return []
    a=v['station']-v['length']/2-24;b=v['station']+v['length']/2+24
    tr=next(brushes[0] for e,brushes in scene.entities if e.get('target')=='ova_pad_'+v['id']+'_apex')
    for sign in (1,-1):
        out=[]
        for i in range(math.ceil((b-a)/8)+1):
            p=at(a+(b-a)*i/math.ceil((b-a)/8));h=math.radians(p.heading);r=15*(abs(math.cos(h))+abs(math.sin(h)))
            xy=xy_at(p,sign*(p.width/2-r-5))
            # The entrance may follow immediately after a shallow ramp; test
            # the true supported hull altitude rather than an ideal plane.
            zf=sp.stand_height(*xy,p.z)
            if zf is None:break
            pt=(*xy,zf)
            if tr.intersects_box((pt[0],pt[1],pt[2]+28),(15,15,28)) or not sp.can_stand(*pt) or not all(any(zf-18.05<=z<=zf+.55 for z in sp.raw_floors(pt[0]+di,pt[1]+dj)) for di,dj in ((0,0),(-14.9,-14.9),(-14.9,14.9),(14.9,-14.9),(14.9,14.9))):break
            out.append(pt)
        else:return out
    raise ValueError('No supported bypass alongside '+v['id'])


def audit_compiled_pads(bsp,scene,failures):
    """Sample the real exported brush face shader and the matching submodel's
    trigger contents on BOTH sides of each footprint edge. Recheck bypass hulls."""
    import re
    checks=0;corridor=0;records=bsp.entity_records()
    for d in scene.metadata.get('race_devices',[]):
        v=d.get('visual')
        if not v:continue  # teleport, or older nonvisual reference fixture
        x,y,z=v['center'];poly=v['polygon'];expected=v['material'];prefix=scene.prefix.strip('/')
        trigger=[ent for ent in records if ent.get('classname')=='trigger_push' and ent.get('target')==d['target']]
        nums=[re.fullmatch(r'\*(\d+)',tr.get('model','')) for tr in trigger]
        if len(nums)!=1 or not nums[0]:
            failures.append(dict(type='pad_missing_compiled_inlay_trigger',id=d['id']));continue
        mid=int(nums[0][1]);offset=tuple(float(c) for c in trigger[0].get('origin','0 0 0').split())
        checks_at=[((x,y),True)]
        for a,b in zip(poly,poly[1:]+poly[:1]):
            mx,my=(a[0]+b[0])/2,(a[1]+b[1])/2
            dx,dy=x-mx,y-my;hyp=math.hypot(dx,dy)
            for sg in (1,-1):checks_at.append(((mx+sg*4*dx/hyp,my+sg*4*dy/hyp),sg==1))
        for (px,py),inside in checks_at:
            checks+=1;point=(px-offset[0],py-offset[1],z+3-offset[2])
            active=bsp.model_contents_at(mid,point,0x40000000)
            see=bsp.shot((px,py,z+3),(px,py,z-3))
            mat=see[1][0].split('/')[-1] if see else None
            if (inside!=active or inside!=(mat==expected) or
                    (inside and (abs(z-see[0][2])>.75 or bsp.blocked(px,py,z+28.2)))):
                failures.append(dict(type='compiled_pad_inlay_trigger_footprint',id=d['id'],point=[px,py,z],expected_inside=inside,actual_material=mat,active=active));break
        if not 0<=mid<len(bsp.models):continue
        begin,count=bsp.models[mid][8:10]
        for p in d.get('bypass_samples',[]):
            corridor+=1;cx,cy,zz=p
            if bsp.blocked(cx,cy,zz+28.2) or not all(bsp.support(cx+i,cy+j,zz+.55,18.65) for i,j in ((0,0),(-14.9,-14.9),(-14.9,14.9),(14.9,-14.9),(14.9,14.9))):
                failures.append(dict(type='compiled_pad_bypass_floor_or_hull',id=d['id'],point=p));break
            center=(cx-offset[0],cy-offset[1],zz+28-offset[2]);touch=False
            for first,num,shader in bsp.allbrush[begin:begin+count]:
                if not bsp.shaders[shader][2]&0x40000000:continue
                planes=[bsp.planes[j] for j,_ in bsp.sides[first:first+num]]
                if all(sum(n*t for n,t in zip(pl,center))-15*(abs(pl[0])+abs(pl[1]))-28*abs(pl[2])<pl[3]-.01 for pl in planes):
                    touch=True;break
            if touch:
                failures.append(dict(type='compiled_pad_bypass_triggers',id=d['id'],point=p));break
    bsp.report['pad_footprint_bsp_samples']=checks;bsp.report['pad_bypass_bsp_samples']=corridor


def source_launch_check(sp,rec):
    """The complete nominated ground-entry range must be supported and flat
    even at the earliest/lateral AABB contact. Later re-touch heights are airborne."""
    v=rec['visual'];z=v['center'][2]
    points={tuple(p[:2]) for p in rec['launch_variants']};points.add(tuple(v['center'][:2]))
    for x,y in points:
        if not sp.can_stand(x,y,z) or not all(any(abs(h-z)<.55 for h in sp.raw_floors(x+a,y+b)) for a,b in
                ((0,0),(-14.9,-14.9),(-14.9,14.9),(14.9,-14.9),(14.9,14.9))):
            raise ValueError('Pad lacks level full-hull entrance support: '+v['id']+' '+str((x,y,z)))
    rec['source_flat_entry_footprints']=len(points)
