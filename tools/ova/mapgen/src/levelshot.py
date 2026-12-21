"""Map-specific top-down levelshot for the Quake UI (Python stdlib, TGA type 2).
Uses upward faces of actual playable brushes. Distant transfer sections share
one scale and orientation and are packed next to one another, not joined by a road.
"""
import math,struct
from pathlib import Path

W,H=512,384
PLAY={'arch_floor','floor','platform','checker','landing','lip','ramp','impact','upper_deck','lower_lane','arena_seam','coping','edge_seam','hazard','shaft'}
PAL={'shaft':(56,67,70),'hazard':(99,68,47),'lower_lane':(118,145,152),'upper_deck':(219,210,180),'landing':(186,207,194),'ramp':(169,188,181),'lip':(246,197,89),'checker':(232,219,183),'arena_seam':(213,179,108),'coping':(144,151,149),'edge_seam':(217,185,112)}
class Board:
 def __init__(self):
  self.p=bytearray(W*H*3)
  for y in range(H):
   line=b''.join(bytes((29+(x%32==0 or y%32==0)*6,38+(x%32==0 or y%32==0)*6,42+(x%32==0 or y%32==0)*6)) for x in range(W))
   self.p[y*W*3:(y+1)*W*3]=line
 def span(self,y,x1,x2,c):
  l=max(0,int(math.ceil(x1)));r=min(W-1,int(math.floor(x2)))
  if 0<=y<H and r>=l:self.p[3*(y*W+l):3*(y*W+r+1)]=bytes(c)*(r-l+1)
 def poly(self,pts,c):
  for y in range(max(0,math.floor(min(y for x,y in pts))),min(H,math.ceil(max(y for x,y in pts)))):
   yy=y+.5;xs=[]
   for (a,b),(d,e) in zip(pts,pts[1:]+pts[:1]):
    if min(b,e)<=yy<max(b,e):xs.append(a+(d-a)*(yy-b)/(e-b))
   if len(xs)>=2:self.span(y,min(xs),max(xs),c)
 def dot(self,x,y,r,c):
  for j in range(max(0,math.floor(y-r)),min(H,math.ceil(y+r)+1)):
   if abs(y-j)<=r:
    dx=math.sqrt(max(0,r*r-(y-j)**2));self.span(j,x-dx,x+dx,c)
 def tga(self):
  pix=bytearray(len(self.p));pix[0::3]=self.p[2::3];pix[1::3]=self.p[1::3];pix[2::3]=self.p[0::3]
  return struct.pack('<BBBHHBHHHHBB',0,0,2,0,0,0,0,0,W,H,24,0)+b''.join(pix[j*W*3:(j+1)*W*3] for j in range(H-1,-1,-1))

def build_levelshot(sc):
 race=sc.mode=='race';md=sc.metadata;groups=[[]];cuts=set(md.get('discontinuity_after',[]));nodes=md.get('centerline',[])
 if race:
  for i,n in enumerate(nodes):
   groups[-1].append((n['x'],n['y']))
   if i in cuts and i+1<len(nodes) and math.hypot(nodes[i+1]['x']-n['x'],nodes[i+1]['y']-n['y'])>max(n['width'],nodes[i+1]['width']):groups.append([])
 bounds=[(min(x for x,y in g),min(y for x,y in g),max(x for x,y in g),max(y for x,y in g)) for g in groups] if race else []
 faces=[[] for _ in groups]
 for b in sc.brushes:
  if (race and (b.tag.lower().startswith('bay ') or 'scenery' in b.tag.lower())) or 'roof' in b.tag.lower():continue
  for f in b.faces:
   if f.normal[2]<.66 or (f.material not in PLAY and not f.material.startswith('dev_')):continue
   pts=[b.vertices[j] for j in f.ids];cx=sum(v[0] for v in pts)/len(pts);cy=sum(v[1] for v in pts)/len(pts)
   i=min(range(len(bounds)),key=lambda a:max(bounds[a][0]-cx,0,cx-bounds[a][2])**2+max(bounds[a][1]-cy,0,cy-bounds[a][3])**2) if len(bounds)>1 else 0
   faces[i].append((sum(v[2] for v in pts)/len(pts),f.material,[(x,y) for x,y,z in pts]))
 if not all(faces):raise ValueError('Map lacks visible walkable surfaces for a real levelshot')
 def xy(x,y,rot):return (y,x) if rot else (x,-y)
 availx,availy=W-38,H-38;gap=22
 options=[]
 for rot in (False,True):
  bb=[]
  for group in faces:
   p=[xy(x,y,rot) for _,_,poly in group for x,y in poly]
   bb.append((min(x for x,y in p),min(y for x,y in p),max(x for x,y in p),max(y for x,y in p)))
  widths=[max(1,b[2]-b[0]) for b in bb];heights=[max(1,b[3]-b[1]) for b in bb]
  for side in (True,False):
   gx=gap*(len(bb)-1) if side else 0;gy=gap*(len(bb)-1) if not side else 0
   numerator=(sum(widths) if side else max(widths),max(heights) if side else sum(heights))
   scale=min((availx-gx)/numerator[0],(availy-gy)/numerator[1])
   options.append((scale,rot,side,bb,widths,heights,numerator,gx,gy))
 scale,rot,side,bb,ww,hh,dims,gx,gy=max(options,key=lambda k:k[0]);board=Board()
 bx=(W-dims[0]*scale-gx)/2;by=(H-dims[1]*scale-gy)/2
 xs=[bx+(sum(ww[:i])*scale+gap*i if side else (max(ww)-ww[i])*scale/2) for i in range(len(bb))]
 ys=[by+((max(hh)-hh[i])*scale/2 if side else sum(hh[:i])*scale+gap*i) for i in range(len(bb))]
 def point(i,x,y):
  a,b=xy(x,y,rot);return (xs[i]+(a-bb[i][0])*scale,ys[i]+(b-bb[i][1])*scale)
 for i,group in enumerate(faces):
  for z,mat,poly in sorted(group,key=lambda x:x[0]):
   q=min(1,max(0,(z+64)/650));col=(int(132+58*q),int(154+42*q),int(162+30*q))
   if mat.startswith('dev_'):col=(242,199,78)
   else:col=PAL.get(mat,col)
   board.poly([point(i,*v) for v in poly],col)
 if race:
  # Matching cyan rings identify only the spatial transfer between the two diagrams.
  for i in range(len(groups)-1):
   for j,pos in ((i,groups[i][-1]),(i+1,groups[i+1][0])):
    x,y=point(j,*pos);board.dot(x,y,6,(27,38,44));board.dot(x,y,4.5,(111,208,226));board.dot(x,y,2,(30,45,51))
  for i,key,c in [(0,'start',(96,235,167)),(len(groups)-1,'finish',(255,126,85))]:
   p=md[key];x,y=point(i,p['x'],p['y']);board.dot(x,y,8,(23,30,32));board.dot(x,y,6.1,c);board.dot(x,y,2,(243,240,219))
 else:
  for p in sc.spawns:
   x,y=point(0,*p[:2]);board.dot(x,y,2.4,(43,56,59))
 return board.tga()

def write_levelshot(sc,base,folder):
 data=build_levelshot(sc);dest=Path(base)/'levelshots'/(sc.name+'.tga');dest.parent.mkdir(parents=True,exist_ok=True);dest.write_bytes(data)
 (Path(folder)/'LEVELSHOT.tga').write_bytes(data);sc.metadata['menu_levelshot']=dict(path='levelshots/'+sc.name+'.tga',width=W,height=H,method='top_down_playable_geometry')

def validate_levelshot(z,name):
 key='levelshots/'+name+'.tga';d=z.read(key) if key in z.namelist() else b''
 if len(d)!=18+W*H*3 or d[:3]!=b'\0\0\2' or struct.unpack_from('<HHBB',d,12)!=(W,H,24,0):raise RuntimeError('PK3: benannter Topdown-Levelshot fehlt oder ist ungueltig: '+key)
 if max(d[18:])-min(d[18:])<60:raise RuntimeError('PK3: Levelshot ohne sichtbares Layout')
