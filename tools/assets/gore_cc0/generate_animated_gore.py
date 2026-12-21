"""Original varied flesh meshes with underside-only contact poses.
A legacy18-part volume proxy sizes each original model; current default events use7/8 direct or8/9 radial pieces.
This is a documented visual sizing reference, not measured biological mass.
"""
import argparse,hashlib,json,math,struct
from pathlib import Path
from PIL import Image
from obj_to_md3 import zstr,enc_normal,cross,sub
ROOT=Path(__file__).resolve().parents[3]
NFRAMES=32
COUNT=18
PLAYER_VOLUME=4*math.pi*15*15*28/3

def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def mesh(scale=1,name='head'):
 vertices=[];uv=[];tri=[];segments=6;rings=5
 # Abstract silhouettes in the existing slots, without recognisable anatomy.
 shapes={'head':(1,.92,1.03,.10),'torso':(1.3,.82,.94,.14),
  'arm':(1.65,.65,.83,.10),'hand':(.95,.84,.86,.22),
  'lungs':(1.18,.93,.95,.18),'leg':(1.6,.72,.94,.13),
  'heart':(.79,.83,1.03,.19),'skull':(1.06,1.01,.96,.16),
  'foot':(1.24,.67,.83,.24),'meat_chunk_01':(1.5,.64,.85,.18),
  'meat_chunk_02':(.81,1.07,.92,.24),'meat_chunk_03':(1.18,.74,.94,.13),
  'small_organ':(.79,.83,1.03,.19),'bone':(1.7,.58,.79,.14),
  'skull_fragment':(1.02,.74,.88,.22)}
 sx,sy,sz,rough=shapes[name];seed=sum(map(ord,name))*.071
 # Torn cross sections with abrupt shoulders and asymmetric cut ends, rather
 # than latitude rings of an ellipsoid. Same bounded topology/MD3 binding.
 profile=(0,.78,1,.87,.70,0)
 heights=(.94,.83,.36,-.30,-.86,-1)
 for ring in range(rings+1):
  for segment in range(segments):
   theta=2*math.pi*segment/segments
   corner=lambda x:math.copysign(abs(x)**.62,x)
   tear=1+rough*.5*math.sin(theta*3+seed+ring*.73)
   # A local missing wedge and alternating torn shoulders give every slot a
   # different irregular silhouette without recognisable anatomical detail.
   notch=.86 if segment==(sum(map(ord,name))+ring//2)%segments else 1
   radius=profile[ring]*tear*notch
   x=sx*(radius*corner(math.cos(theta))+.14*math.sin(ring*1.7+seed))
   y=sy*(radius*corner(math.sin(theta))+.11*math.cos(ring*1.3+seed))
   z=sz*(heights[ring]+(.04*math.sin(theta*3+seed) if ring in (1,2,3,4) else 0))
   vertices.append((x,y,z))
   uv.append((segment/segments,ring/rings))
 for ring in range(rings):
  for segment in range(segments):
   a=ring*segments+segment;b=ring*segments+(segment+1)%segments;c=a+segments;d=b+segments
   for face in ((a,c,b),(b,c,d)):
    pts=[vertices[i] for i in face];n=cross(sub(pts[1],pts[0]),sub(pts[2],pts[0]))
    if sum(x*x for x in n)>1e-10:tri.append(face)
 volume=abs(sum(sum(vertices[a][j]*cross(vertices[b],vertices[c])[j] for j in range(3)) for a,b,c in tri)/6)
 factor=(PLAYER_VOLUME/COUNT/volume)**(1/3)*scale
 # Compensate MD3's1/64-unit quantization, rather than relaxing the uniform
 # mass test when simplifying topology. Offline only; no runtime work.
 target=PLAYER_VOLUME/COUNT*scale**3;low=factor*.998;high=factor*1.002;best=(float('inf'),factor)
 for attempt in range(24):
  candidate=(low+high)*.5
  encoded=[tuple(round(x*candidate*64)/64 for x in v) for v in vertices]
  measured=abs(sum(sum(encoded[a][j]*cross(encoded[b],encoded[c])[j] for j in range(3)) for a,b,c in tri)/6)
  error=abs(measured/target-1)
  if error<best[0]:best=(error,candidate)
  if measured<target:low=candidate
  else:high=candidate
 factor=best[1]
 return [tuple(x*factor for x in v) for v in vertices],uv,tri

def write_animated(path,name,vertices,uv,tri,contact_variant=0,envelope=None):
 nv=len(vertices);nt=len(tri);frames=[];streams=[];floor=min(v[2] for v in vertices)
 ceiling=max(v[2] for v in vertices)
 # Model-specific lowest ring becomes a stable footprint; upper65% is intact.
 contactBand=max((v[2]-floor)/(ceiling-floor) for v in vertices[-2*(len(vertices)//6):])+.002
 assert 0<contactBand<.25
 for frame in range(NFRAMES):
  phase=frame%8/7;kind=frame//8
  # Impact settles; adhesion compresses against support; release stretches then relaxes.
  if kind==0:zscale=1-.035*math.sin(math.pi*phase)
  elif kind==1:zscale=1
  elif kind==2:zscale=1
  else:zscale=1
  if kind==0:
   xyscale=1/math.sqrt(zscale)
   actual=[(v[0]*xyscale,v[1]*xyscale,floor+(v[2]-floor)*zscale) for v in vertices]
  else:
   actual=[]
   for x,y,z in vertices:
    level=(z-floor)/(ceiling-floor)
    # Flatten only the lower contact band; upper flesh retains an asymmetric
    # thick contour. Each existing model slot gets a reproducible rest shape.
    # Only the underside meets the plane. Upper 65% stays exactly intact;
    # no whole-body height/width squash on floors, walls or ceilings.
    raised=0 if level<contactBand else (level-contactBand)*.35/(.35-contactBand) if level<.35 else level
    target=(x,y,floor+(ceiling-floor)*raised)
    if kind==2:
     # Frames16..19 peel one torn edge away while the opposite edge remains
     # attached. Frames20..23 relax to the original volume during the fall.
     extent=max(abs(v[0]) for v in vertices)
     side=max(0,min(1,(x/extent+1)*.5))
     peak=min(1,phase*7/3) if frame%8<=3 else (7-frame%8)/3
     contact=1 if frame%8<=3 else peak
     lift=(ceiling-floor)*.16*side*side*peak
     actual.append((x+.07*extent*level*peak,y,z+(target[2]-z)*contact+lift))
    else:actual.append(tuple(v+phase*(target[j]-v) for j,v in enumerate((x,y,z))))
  if contact_variant and kind:
   # Two genuinely different contact silhouettes, not rotated copies. Preserve
   # the complete lowest support ring and original free-flight geometry. All
   # lateral deformation contracts inside the accepted animation envelope.
   weight=phase if kind in (1,3) else (1 if frame%8<=3 else (7-frame%8)/3)
   extent_x=max(abs(v[0]) for v in vertices);extent_y=max(abs(v[1]) for v in vertices)
   varied=[]
   for original,current in zip(vertices,actual):
    x,y,z=current;level=(original[2]-floor)/(ceiling-floor)
    upper=max(0,min(1,(level-.25)/.3))
    if contact_variant==1:
     # Torn diagonal shoulder: a deep asymmetric notch in the upper contour.
     cut=max(0,min(1,(original[1]/extent_y+.4)/1.1))
     x*=1-.48*upper*cut*weight
     y*=1-.18*upper*max(0,original[0]/extent_x)*weight
    else:
     # Narrow waist plus a different upper lobe; same planar footprint.
     waist=max(0,1-abs(level-.55)/.35)
     y*=1-.5*waist*weight
     x*=1-.32*upper*max(0,-original[1]/extent_y)*weight
    varied.append((x,y,z))
   actual=varied
  q=[tuple(round(x*64) for x in v) for v in actual];actual=[tuple(x/64 for x in v) for v in q]
  normals=[[0.,0.,0.] for v in q]
  for face in tri:
   a,b,c=[actual[i] for i in face];n=cross(sub(b,a),sub(c,a))
   for i in face:
    for axis in range(3):normals[i][axis]+=n[axis]
  mins=[min(v[j] for v in actual) for j in range(3)];maxs=[max(v[j] for v in actual) for j in range(3)];origin=[(a+b)/2 for a,b in zip(mins,maxs)];radius=max(math.dist(origin,v) for v in actual)
  frames.append(struct.pack('<10f16s',*mins,*maxs,*origin,radius,zstr(('impact','stick','release','rest')[kind]+str(frame%8),16)))
  streams.append(b''.join(struct.pack('<3hH',*v,enc_normal(n)) for v,n in zip(q,normals)))
 # Engine R_ModelBounds returns only frame0: declare the full animation envelope
 # there (and in all frames), retaining the exact common floor-support plane.
 bounds=[struct.unpack('<10f16s',f) for f in frames]
 low=[min(f[j] for f in bounds) for j in range(3)];high=[max(f[j+3] for f in bounds) for j in range(3)]
 center=[(a+b)/2 for a,b in zip(low,high)];radius=math.dist(low,high)/2
 if envelope is not None:low,high,center,radius=envelope[:3],envelope[3:6],envelope[6:9],envelope[9]
 frames=[struct.pack('<10f16s',*low,*high,*center,radius,f[-1]) for f in bounds]
 ofr=108;ofs=ofr+56*NFRAMES;ot=108;osh=ot+12*nt;ost=osh+68;ox=ost+8*nv;se=ox+8*nv*NFRAMES;end=ofs+se
 header=struct.pack('<4si64s9i',b'IDP3',15,zstr(name,64),0,NFRAMES,0,1,0,ofr,ofs,ofs,end)
 surf=struct.pack('<4s64s10i',b'IDP3',zstr(name,64),0,NFRAMES,1,nv,nt,ot,osh,ost,ox,se)
 shader='models/ova_gore/flesh_fragment'
 # MD3 exterior is clockwise in both OVA renderers. Keep the existing outward
 # vertex normals and geometry; reverse only serialized triangle indices.
 # GL2 lightall flips normals on GL front faces, exposing the old CCW error.
 raw=header+b''.join(frames)+surf+b''.join(struct.pack('<3i',a,c,b) for a,b,c in tri)+struct.pack('<64si',zstr(shader,64),0)+b''.join(struct.pack('<2f',*t) for t in uv)+b''.join(streams)
 assert len(raw)==end;path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(raw)
 return {'path':path.as_posix(),'frames':NFRAMES,'vertices':nv,'triangles':nt,'shader':shader,'fleshDeformation':True,'source':'original torn cross-section flesh geometry','contactVariant':contact_variant}

def generate(output):
 models=[];paths=[]
 for directory,names,scale in [('animated',('head','torso','arm','hand','lungs','leg','heart','skull','foot'),1),('mini',('meat_chunk_01','meat_chunk_02','meat_chunk_03','small_organ','bone','skull_fragment'),.65)]:
  for name in names:
   p=output/'models/ova_gore'/directory/(name+'.md3');info=write_animated(p,name,*mesh(scale,name));info['path']=p.relative_to(output).as_posix();models.append(info);paths.append(p)
   envelope=struct.unpack_from('<10f',p.read_bytes(),108)
   for variant in (1,2):
    variant_name=name+'_contact'+str(variant)
    p=output/'models/ova_gore'/directory/(variant_name+'.md3')
    info=write_animated(p,variant_name,*mesh(scale,name),contact_variant=variant,envelope=envelope)
    info['path']=p.relative_to(output).as_posix();info['baseModel']='models/ova_gore/'+directory+'/'+name+'.md3';models.append(info);paths.append(p)
 inputs=[]
 for src,rel,size in [('flesh_revision/flesh_albedo_v2.png','textures/ova_gore/gibs/flesh_red.tga',512),('flesh_revision/blood_spray.png','gfx/ova_gore/blood/flesh_spray.tga',512),('airborne_revision_20261023/compact_drop.png','gfx/ova_gore/blood/compact_drop.tga',128)]:
  source=ROOT/'tools/assets/gore_cc0'/src;p=output/rel;p.parent.mkdir(parents=True,exist_ok=True)
  with Image.open(source) as im:im.convert('RGBA').resize((size,size),Image.Resampling.LANCZOS).save(p)
  paths.append(p);inputs.append({'path':source.relative_to(ROOT).as_posix(),'sha256':sha(source),'conversion':f'RGBA{size}px Lanczos/TGA, alpha retained, no creative retouch'})
 shader=output/'scripts/ova_gore_animated.shader';shader.parent.mkdir(parents=True,exist_ok=True);shader.write_text('''models/ova_gore/flesh_fragment
{
 nopicmip
 cull disable
 { map textures/ova_gore/gibs/flesh_red.tga
   rgbGen lightingDiffuse }
}
gfx/ova_gore/blood/flesh_spray
{
 cull disable
 surfaceparm trans
 surfaceparm nonsolid
 { clampmap gfx/ova_gore/blood/flesh_spray.tga
   blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
   rgbGen const ( 0.55 0.08 0.04 )
   alphaGen vertex }
}

// Original textured airborne drops. One existing sprite/stage, source-over;
// no additive glow, extra particles, geometry or animated texture sequence.
gfx/ova_gore/blood/compact_drop
{
 cull disable
 surfaceparm trans
 surfaceparm nonsolid
 { clampmap gfx/ova_gore/blood/compact_drop.tga
   blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
   rgbGen const ( 0.55 0.16 0.22 )
   alphaGen vertex }
}
''',encoding='utf-8',newline='\n');paths.append(shader)
 provenance={'version':3,'geometryLicense':'CC0-1.0','source':'tools/assets/gore_cc0/generate_animated_gore.py','sourceSha256':sha(Path(__file__)),'originalGeometryDeclaration':'Original procedural mesh dedicated to public domain under CC0-1.0. Historical anatomical slot names retained solely for existing runtime binding; every slot now contains flesh, no bone/skull material. Original upstream source models remain unchanged.','textureProvenance':'Original built-in image_gen output commissioned for OVA; not attributed to upstream CC0 author. Original prompts and revised flesh prompt in tools/assets/gore_cc0/flesh_revision/GENERATION.json and GENERATION_V2.json; airborne textures in tools/assets/gore_cc0/airborne_revision_20261023/GENERATION.json. Public release license review remains a separate gate.','sizing':{'primaryCount':COUNT,'totalVolumeProxy':PLAYER_VOLUME,'reference':'ellipsoid with radii15,15,28 from standard standing player hull; approximate average visual mass, not exact player-model geometry','miniLinearScale':.65,'twoChildVolumeRatio':2*.65**3},'sequences':{'impact':[0,7],'stick':[8,15],'release':[16,23],'floorRest':[24,31]},'restingGeometry':'Fifteen simplified six-sided meshes plus thirty source contact variants. The owner requested lower rendering cost and calmer silhouettes in0.9.5. Same32 animation frames and volume proxy;36 vertices/48 triangles per model. Variant1 contracts one upper shoulder; variant2 forms a narrow waist. All share original flight vertices, lowest contact ring and full animation envelope. Fifteen irregular torn cross-section silhouettes. Lowest mesh ring becomes planar, blends to unchanged upper65 percent. Immediate floor/sticky pose; no whole-body flattening. Frames16-19 lift one edge,20-23 relax during release. Existing local physics only.','inputs':inputs,'models':models,'limits':'Requires actual runtime visual validation; no claim of human acceptance.'}
 p=output/'licenses/ova_gore/ANIMATED_GORE_SOURCE.json';p.parent.mkdir(parents=True,exist_ok=True);p.write_text(json.dumps(provenance,indent=2)+'\n',encoding='utf-8',newline='\n');paths.append(p)
 return {'version':3,'files':[{'path':p.relative_to(output).as_posix(),'bytes':p.stat().st_size,'sha256':sha(p)} for p in paths]}
if __name__=='__main__':
 ap=argparse.ArgumentParser();ap.add_argument('output',type=Path);ap.add_argument('--manifest',type=Path);a=ap.parse_args();m=generate(a.output)
 if a.manifest:a.manifest.write_text(json.dumps(m,indent=2)+'\n',encoding='utf-8',newline='\n')
