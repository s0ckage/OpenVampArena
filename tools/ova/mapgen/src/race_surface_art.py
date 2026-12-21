"""Original, seamless industrial surface artwork; deterministic, stdlib-only."""
import math,struct
from pathlib import Path
PAL={
 'graphite':((77,89,98),(112,125,135),(141,156,153),(152,122,81)),
 'frost':((81,100,111),(121,146,153),(131,163,159),(154,135,97)),
 'sandstone':((97,91,84),(134,121,100),(141,154,142),(153,118,82))}
def shift(c,v):return tuple(max(0,min(255,int(b+v))) for b in c)
def metal(role,x,y,n,theme):
    wall,floor,land,bronze=PAL[theme]
    # Signed fine grain never changes silhouettes or looks like noise from afar.
    base={'wall':wall,'floor':floor,'ramp':floor,'platform':floor,'landing':land,'impact':bronze,
          'lift_face':tuple((a+b)//2 for a,b in zip(wall,land)),
          'shaft':tuple(v-12 for v in wall),'portal_jamb':tuple(v-18 for v in wall)}[role]
    u=x%n;v=y%n
    fine=((x*19+y*39+(x*y)%13)%7-3)*.53
    # Two-scale material detail: softly varying brushed metal, short
    # directional machining marks. Deterministic across all supported themes.
    broad=1.8*math.sin((u+3*v)*math.tau/n)+1.4*math.cos((2*u-v)*math.tau/n)
    scratch=((x*7+y*3)%31==0)*2.6
    if role in ('floor','ramp','platform','landing'):
        # Broad machined plate with a recessed perimeter, fastener sockets and fine milling.
        margin=min(u,v,n-1-u,n-1-v)
        q=(.8 if (y%7)==1 else 0)+fine+broad+scratch+(3 if margin==3 else -15 if margin<2 else 0)
        # Recessed seams and staggered mounting grooves imply panel thickness
        # without bright checkerboard coloration or high-frequency moire.
        if 9<y%128<12:q-=6
        if 2<x%64<4 and y%128<96:q-=4
        if role=='landing' and (y in (14,15,18) and 30<x<n-30):q-=14
    elif role=='impact':
        # Single warm oxidised face, an edge return and two ruled witness marks.
        q=fine+((.5-v/n)*7)+(2 if v%4==0 else 0)
        if u<2 or v<2:q-=21
        if 4<=v<6:q+=11
        if 24<u<n*.37 and 14<v<17:q+=13
    else:
        # Staggered vertically embossed metal panels; no all-over symbols.
        seam=(u+(n//2 if v>=n//2 else 0))%n
        q=fine+broad+scratch+2*(v%5==0)+(.5-(v%(n//2))/(n//2))*7
        if seam<2 or v%(n//2)<2:q-=19
        if seam==3 or v%(n//2)==3:q+=7
        if role=='lift_face' and 0.19*n<v<.25*n:q-=11
    if (min(abs(u-9),abs(u-(n-10)))**2+min(abs(v-9),abs(v-(n-10)))**2)<5:q-=18
    return shift(base,q)
def hazard(x,y,n,acid=False):
    # Emissive fissures between cooled slabs, not a single flat red swatch.
    a=x/n*math.tau;b=y/n*math.tau
    u=a+.34*math.sin(b)+.12*math.sin(2*b+a);v=b+.24*math.sin(a)+.09*math.sin(3*a-b)
    c=abs(math.sin(u)*math.cos(v)+.44*math.sin(2*v-u)+.29*math.sin(u+v))
    seam=max(0.,1-c*7.5)**1.45
    pool=(.5+.5*math.sin(3*u+2*v))**4
    cell=(.5+.5*math.cos(9*u-4*v))*(.5+.5*math.sin(8*v+u))
    if acid:
        return (round(20+92*seam+26*pool),round(56+171*seam+24*cell),round(17+32*seam+10*pool))
    return (round(38+174*seam+40*pool),round(20+105*seam+27*cell),round(14+20*seam+18*pool))

def grating(x,y,n):
    x,y=x%32,y%32
    bar=min(x,32-x,y,32-y)
    if bar<=1:return (70,80,88)
    if bar<=4:return (45,52,60)
    return (21,25,30)
def portal(x,y,n):
    a=x/n*math.tau;b=y/n*math.tau
    line=(.5+.5*math.cos(3*a+.65*math.sin(b)))**24
    return (round(4+8*line),round(10+33*line),round(15+40*line))
def turns(x,y,n):
    # One wide white, swept arrow per 168u of arclength. Dark charcoal strips
    # at the top and base give the painted band an architectural termination.
    u=(x+.5)/n;v=(y+.5)/n;d=abs(v-.5);grain=((x*9+y*7+x*y)%5-2)*.65
    edge=.84-1.17*d
    if .06<v<.94 and edge-.28<u<edge:return shift((227,231,228),grain)
    if .024<v<.036 or .964<v<.976:return (113,125,129)
    if .040<v<.056 or .944<v<.96:return (43,51,53)
    return shift((24,29,32),grain)
def tga(p,n,fn):
    header=bytearray(18);header[2]=2;struct.pack_into('<HH',header,12,n,n);header[16]=24
    # Bottom-origin, canonical stream: through ioquake3 AND ordinary TGA decoders.
    pixels=bytearray()
    for y in reversed(range(n)):
        for x in range(n):pixels.extend(reversed(fn(x,y,n)))
    p.write_bytes(header+pixels)

def turn_sheet(path,wall):
    # Vertical period is 512u: 80u of paint and the original wall plate above
    # and below. This avoids splitting the wall's solid hull just to add paint.
    # Texture horizontal axis remains arclength, so arrows turn with the wall.
    src=wall.read_bytes();w,h=struct.unpack_from('<HH',src,12);N=256;H=512
    head=bytearray(18);head[2]=2;struct.pack_into('<HH',head,12,N,H);head[16]=24
    buf=bytearray()
    for y in reversed(range(H)):
        for x in range(N):
            if 176<=y<256:buf.extend(reversed(turns(x,(y-176+.5)*N/80-.5,N)))
            else:
                cy=y%h;row=cy if src[17]&32 else h-1-cy;i=18+3*(row*w+(x%w));buf.extend(src[i:i+3])
    path.write_bytes(head+buf)

def architecture(x,y,n,theme,role):
    """Subtle 2-scale stone/metal facade, matte relief and recessed seams."""
    wall,floor,land,bronze=PAL[theme]
    base=tuple(max(10,min(245,int(v*f))) for v in (wall if role=='facade_plate' else land)
               for f in [0.94 if role=='facade_plate' else 0.88])
    # Per-section metal relief with 128u offset panels and finely bevelled seams.
    cellx=(x+(n//2 if (y//64)%2 else 0))%128
    celly=y%64
    seam=min(cellx,128-cellx,celly,64-celly)
    shade=(-20 if seam<2 else -9 if seam<4 else 8 if seam<7 else 0)
    raised=(8 if 10<cellx<118 and 8<celly<55 else -3)
    machined=2.7*math.sin((x*.23+y*.05))+1.5*math.sin(y*.5)
    rivet=(cellx in range(12,17) or cellx in range(111,116)) and (celly in range(12,17) or celly in range(48,53))
    notch=(-25 if rivet else 0)
    if role=='facade_trim':
        shade= -19 if celly<3 else 11 if celly<6 else -8 if (y//16)%3==0 else 0
        raised=4
    return shift(base,shade+raised+machined+notch)

def launch_material(form,x,y,n,theme):
    wall,_,_,_=PAL[theme]
    u,v=x%64,y%64
    grain=((x*13+y*23+x*y)%11-5)*.7
    if form in ('vault','colonnade'):
        seam=min((u+(y//32%2)*32)%64,v%32)
        return shift(wall,grain*2-18*(seam<2)+6*(seam==3))
    if form in ('chamfer','planes'):
        line=(x+y)%64
        return shift(wall,grain-15*(line<3)+12*(line in range(4,8)))
    rim=min(u,63-u,v,63-v)
    rivet=(min(abs(u-7),abs(u-56))**2+min(abs(v-7),abs(v-56))**2)<7
    return shift(wall,grain-16*(rim<2)+8*(rim==3)+15*rivet)


def star_face(x,y,n,face):
    # Keep the cube edge dark so neighbouring faces join without bright seams.
    if min(x,y,n-1-x,n-1-y)<2:
        return (10,14,27)
    value=((x+1)*73856093)^((y+1)*19349663)^((face+1)*83492791)
    value=((value^(value>>13))*1274126177)&0xffffffff
    if value%391==0:
        glow=105+(value>>17)%136
        return (glow*4//5,glow*9//10,glow)
    return (10,14,27)
