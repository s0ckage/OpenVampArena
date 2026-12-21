"""Convex Q3 brush construction and conservative source-collision tests.
Original OVA generator code. Python standard library only; no copied map assets.
Coordinates are Quake units. Source probes do not claim OVA movement simulation.
"""
from __future__ import annotations
from dataclasses import dataclass, field
from collections import defaultdict, deque
from itertools import product
import math

EPS = 1e-5
DETAIL = 0x08000000

def add(a,b): return tuple(x+y for x,y in zip(a,b))
def sub(a,b): return tuple(x-y for x,y in zip(a,b))
def mul(a,k): return tuple(x*k for x in a)
def dot(a,b): return sum(x*y for x,y in zip(a,b))
def cross(a,b): return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def length(a): return math.sqrt(dot(a,a))
def unit(a):
    n=length(a)
    if n<1e-9: raise ValueError('Degenerate plane/vector')
    return mul(a,1/n)
def fmt(n):
    if abs(n)<0.0000005: n=0.0
    return ('%.6f'%n).rstrip('0').rstrip('.') or '0'
def point(p): return '( '+' '.join(fmt(v) for v in p)+' )'
def quoted(s):
    s=str(s)
    if any(c in s for c in ('"','\\','\n','\r')): raise ValueError('Unsafe entity string')
    return '"'+s+'"'
def area2(poly):
    return sum(poly[i][0]*poly[(i+1)%len(poly)][1]-poly[(i+1)%len(poly)][0]*poly[i][1] for i in range(len(poly)))
def inside2(p,poly,margin=0.0):
    for a,b in zip(poly,poly[1:]+poly[:1]):
        if (b[0]-a[0])*(p[1]-a[1])-(b[1]-a[1])*(p[0]-a[0]) < margin*math.hypot(b[0]-a[0],b[1]-a[1])-1e-6: return False
    return True

def polygons_overlap(a,b,epsilon=0.02):
    """Strict convex SAT overlap; touching common edges is allowed."""
    for poly in (a,b):
        for p,q in zip(poly,poly[1:]+poly[:1]):
            n=(-(q[1]-p[1]),q[0]-p[0]); nn=math.hypot(*n)
            if nn<1e-8: continue
            aa=[v[0]*n[0]+v[1]*n[1] for v in a]
            bb=[v[0]*n[0]+v[1]*n[1] for v in b]
            if min(max(aa),max(bb))-max(min(aa),min(bb)) <= epsilon*nn: return False
    return True

@dataclass
class Face:
    ids: tuple
    material: str
    normal: tuple=field(default_factory=tuple)
    distance: float=0.0
    texture_scale: float=0.5

@dataclass
class Brush:
    vertices: list
    faces: list
    tag: str='geometry'
    detail: bool=False
    solid: bool=True
    bounds: tuple=field(init=False)
    planes: list=field(init=False)

    def __post_init__(self):
        if len(self.vertices)<4: raise ValueError('Not a volume: '+self.tag)
        center=tuple(sum(p[j] for p in self.vertices)/len(self.vertices) for j in range(3))
        self.planes=[]
        for f in self.faces:
            a,b,c=(self.vertices[i] for i in f.ids[:3])
            n=unit(cross(sub(b,a),sub(c,a)))
            d=dot(n,a)
            if dot(n,center)>d:
                f.ids=tuple(reversed(f.ids)); n=mul(n,-1);d=-d
            for i in f.ids:
                if abs(dot(n,self.vertices[i])-d)>0.005:
                    raise ValueError('Nonplanar brush face: '+self.tag)
            if max(dot(n,p)-d for p in self.vertices)>0.005:
                raise ValueError('Nonconvex brush: '+self.tag)
            f.normal=n;f.distance=d;self.planes.append((n,d))
        self.bounds=(tuple(min(p[j] for p in self.vertices) for j in range(3)),tuple(max(p[j] for p in self.vertices) for j in range(3)))
        if any(self.bounds[1][j]-self.bounds[0][j]<0.001 for j in range(3)): raise ValueError('Zero thickness: '+self.tag)
        if max(abs(c) for p in self.vertices for c in p)>=30000: raise ValueError('World coordinate budget exceeded')

    def intersects_box(self,center,half):
        lo,hi=self.bounds
        if any(center[j]+half[j]<=lo[j]+EPS or center[j]-half[j]>=hi[j]-EPS for j in range(3)): return False
        return all(dot(n,center)-sum(abs(n[j])*half[j] for j in range(3))<d-EPS for n,d in self.planes)

    def top_at(self,x,y):
        out=[]
        for f in self.faces:
            n=f.normal
            if n[2]<0.7: continue
            z=(f.distance-n[0]*x-n[1]*y)/n[2]
            if all(dot(p,(x,y,z))<=d+0.01 for p,d in self.planes):out.append(z)
        return out

    def text(self,prefix):
        lines=['// '+self.tag,'{']
        for f in self.faces:
            # Q3 .map plane winding is the reverse of our outward-normal convention.
            p=[self.vertices[i] for i in f.ids[:3]][::-1]
            material=f.material if '/' in f.material else prefix+'/'+f.material
            scale=fmt(f.texture_scale)
            lines.append(' '.join(point(v) for v in p)+f' {material} 0 0 0 {scale} {scale} {DETAIL if self.detail else 0} 0 0')
        lines.append('}')
        return '\n'.join(lines)+'\n'

def prism(poly,bottom,top,topmat='floor',sidemat='wall',bottommat='caulk',tag='prism',detail=False,solid=True):
    poly=list(poly)
    if area2(poly)<0:poly.reverse()
    count=len(poly)
    b=[bottom]*count if isinstance(bottom,(int,float)) else list(bottom)
    t=[top]*count if isinstance(top,(int,float)) else list(top)
    if len(b)!=count or len(t)!=count or any(hi<=lo for lo,hi in zip(b,t)):raise ValueError('Invalid prism heights: '+tag)
    vertices=[(p[0],p[1],z) for p,z in zip(poly,b)]+[(p[0],p[1],z) for p,z in zip(poly,t)]
    faces=[Face(tuple(range(count)),bottommat),Face(tuple(range(count,2*count)),topmat)]
    faces.extend(Face((i,(i+1)%count,(i+1)%count+count,i+count),sidemat) for i in range(count))
    return Brush(vertices,faces,tag,detail,solid)

def box(x0,x1,y0,y1,z0,z1,material='wall',tag='box',detail=False,solid=True,top=None,bottom='caulk'):
    if x1<=x0 or y1<=y0:raise ValueError('Invalid box: '+tag)
    return prism([(x0,y0),(x1,y0),(x1,y1),(x0,y1)],z0,z1,top or material,material,bottom,tag,detail,solid)

class Spatial:
    def __init__(self,brushes,cell=256):
        self.cell=cell;self.brushes=brushes;self.grid=defaultdict(list);self.large=[]
        for i,b in enumerate(brushes):
            if not b.solid:continue
            keys=list(self.keys(b.bounds))
            if len(keys)>1024:self.large.append(i)
            else:
                for k in keys:self.grid[k].append(i)
    def keys(self,bounds):
        lo,hi=bounds
        return product(*(range(math.floor(lo[j]/self.cell),math.floor(hi[j]/self.cell)+1) for j in range(2)))
    def near(self,bounds):
        ids=set(self.large)
        for key in self.keys(bounds):ids.update(self.grid.get(key,()))
        return [self.brushes[i] for i in sorted(ids)]
    def blocked(self,center,half=(15,15,28)):
        bounds=(tuple(center[j]-half[j] for j in range(3)),tuple(center[j]+half[j] for j in range(3)))
        return any(b.intersects_box(center,half) for b in self.near(bounds))
    def can_stand(self,x,y,foot):
        return not self.blocked((x,y,foot+28.25))
    def raw_floors(self,x,y):
        out=set()
        for b in self.near(((x,y,-30000),(x,y,30000))):
            out.update(round(z,4) for z in b.top_at(x,y))
        return sorted(out)
    def _corner_floors(self, x, y):
        offsets = ((-15, -15), (15, -15), (15, 15), (-15, 15))
        return [self.raw_floors(x + dx, y + dy) for dx, dy in offsets]

    def stand_height(self, x, y, z, *, corner_floors=None):
        # Flat upright hull on a slope rests at its highest supporting corner.
        # A 16u stair rise is within this deliberately conservative 18u allowance.
        if corner_floors is None:
            corner_floors = self._corner_floors(x, y)
        low, high = z - 18.01, z + 18.01
        support = (floor for corner in corner_floors for floor in corner if low <= floor <= high)
        foot = max(z, max(support, default=z))
        return foot if self.can_stand(x, y, foot) else None

    def floors(self, x, y):
        center_floors = self.raw_floors(x, y)
        if not center_floors:
            return []
        corners = self._corner_floors(x, y)
        walkable = (self.stand_height(x, y, z, corner_floors=corners) for z in center_floors)
        return sorted({height for height in walkable if height is not None})
    def walk_segment(self,a,b,max_step=18):
        """Sampled upright walking test, 8u horizontal spacing. Not Pmove/rocket physics."""
        n=max(1,math.ceil(math.hypot(b[0]-a[0],b[1]-a[1])/8))
        previous=a[2]
        for k in range(n+1):
            t=k/n;x=a[0]+t*(b[0]-a[0]);y=a[1]+t*(b[1]-a[1])
            expected=a[2]+t*(b[2]-a[2])
            possible=[z for z in self.floors(x,y) if abs(z-expected)<=max(24,abs(b[2]-a[2])+4) and abs(z-previous)<=max_step+0.1]
            if not possible:return False
            previous=min(possible,key=lambda z:abs(z-expected))
        return abs(previous-b[2])<=1

@dataclass
class Scene:
    mode: str
    name: str
    prefix: str
    brushes: list=field(default_factory=list)
    entities: list=field(default_factory=list)
    lights: list=field(default_factory=list)
    metadata: dict=field(default_factory=dict)
    probe_points: list=field(default_factory=list)
    spawns: list=field(default_factory=list)

    def add(self,b):self.brushes.append(b);return b
    def entity(self,classname,origin=None,**keys):
        e={'classname':classname}
        if origin is not None:e['origin']=' '.join(fmt(x) for x in origin)
        e.update({k:str(v) for k,v in keys.items()});self.entities.append((e,[]));return e
    def brush_entity(self,classname,brush,**keys):
        e={'classname':classname};e.update({k:str(v) for k,v in keys.items()});self.entities.append((e,[brush]))
    def light(self,p,power=280,color='0.92 0.95 1'):
        self.entity('light',p,light=str(power),_color=color);self.lights.append(p)
    def spawn(self,p,angle=0):
        self.spawns.append(tuple(p));self.entity('info_player_deathmatch',p,angle=angle)
    def text(self):
        head={'classname':'worldspawn','message':self.name,'_ambient':'8','_minlight':'6','gridsize':'128 128 128'}
        out=['{\n'+''.join(quoted(k)+' '+quoted(v)+'\n' for k,v in head.items())]
        out.extend(b.text(self.prefix) for b in self.brushes);out.append('}\n')
        for keys,brushes in self.entities:
            out.append('{\n'+''.join(quoted(k)+' '+quoted(v)+'\n' for k,v in keys.items()))
            out.extend(b.text(self.prefix) for b in brushes);out.append('}\n')
        return ''.join(out)
    def bounds(self):
        return (tuple(min(b.bounds[0][j] for b in self.brushes) for j in range(3)),tuple(max(b.bounds[1][j] for b in self.brushes) for j in range(3)))
    def seal(self,padding=128):
        lo,hi=self.bounds();x0=math.floor((lo[0]-padding)/64)*64;x1=math.ceil((hi[0]+padding)/64)*64
        y0=math.floor((lo[1]-padding)/64)*64;y1=math.ceil((hi[1]+padding)/64)*64
        z0=math.floor((lo[2]-padding)/64)*64;z1=math.ceil((hi[2]+padding)/64)*64
        for b in [box(x0-32,x1+32,y0-32,y1+32,z0-32,z0,'caulk','outer bottom'),box(x0-32,x1+32,y0-32,y1+32,z1,z1+32,'caulk','outer top'),box(x0-32,x0,y0-32,y1+32,z0,z1,'caulk','outer west'),box(x1,x1+32,y0-32,y1+32,z0,z1,'caulk','outer east'),box(x0,x1,y0-32,y0,z0,z1,'caulk','outer south'),box(x0,x1,y1,y1+32,z0,z1,'caulk','outer north')]:self.add(b)
        self.metadata['outer_bounds']=[[x0,y0,z0],[x1,y1,z1]]

def rectangles(cells):
    """Disjoint greedy rectangle cover of integer cells; deterministic."""
    remaining=set(cells);out=[]
    while remaining:
        x,y=min(remaining,key=lambda p:(p[1],p[0]));x1=x+1
        while (x1,y) in remaining:x1+=1
        y1=y+1
        while all((xx,y1) in remaining for xx in range(x,x1)):y1+=1
        for yy in range(y,y1):
            for xx in range(x,x1):remaining.remove((xx,yy))
        out.append((x,x1,y,y1))
    return out


def connected_components(adjacency):
    pending=set(adjacency);comps=[]
    while pending:
        start=min(pending);seen={start};q=deque([start]);pending.remove(start)
        while q:
            for b in adjacency[q.popleft()]:
                if b not in seen:seen.add(b);pending.discard(b);q.append(b)
        comps.append(seen)
    return sorted(comps,key=lambda c:-len(c))
