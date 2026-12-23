# SPDX-License-Identifier: MIT
"""Standalone local editors. Never execute console text or extract provider files."""
import math
import os
from pathlib import Path
import re
import struct
import sys
import tempfile
import time
import zipfile

def atomic(path, payload):
    path.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent,delete=False) as stream:
        tmp=Path(stream.name)
        stream.write(payload)
    try:
        os.replace(tmp,path)
    finally:
        tmp.unlink(missing_ok=True)

SETTING=re.compile(rb'(?im)^[ \t]*(?:set[au]?|sets)[ \t]+(\w+)[ \t]+(?:"([^"\r\n]*)"|([^\s;]+))[ \t]*(?://[^\r\n]*)?\r?$')
class Config:
    def __init__(self, paths):
        self.files={}
        self.values={}
        for path in paths:
            if path.is_symlink() or path.exists() and path.stat().st_size>8_000_000:
                raise ValueError("Invalid profile")
            data=path.read_bytes() if path.is_file() else b''
            self.files[path]=data
            for m in SETTING.finditer(data):
                self.values[m[1].decode().lower()]=(m[2] or m[3] or b'').decode('utf8','replace')
    def get(self,name,default=''):
        return self.values.get(name.lower(),default)
    def save(self, edits, refresh=False):
        # Prefer the existing file. Imported CFGs execute last. Preserve comments,
        # binds and unrelated values, including non-UTF8 bytes.
        pending={}
        for k,v in edits.items():
            script=re.fullmatch(r'cg_weaponConfig(?:_(?:g|mg|sg|gl|rl|lg|rg|pg|bfg|gh|ng|pl|cg|hmg))?',k)
            if (not re.fullmatch(r'\w+',k) or re.search(r'["\\\x00-\x1f\x7f]',v)
                    or (';' in v and not script) or len(v.encode())>(255 if script else 900)):
                raise ValueError('Invalid '+k)
            key=k.lower().encode()
            target=next(iter(self.files))
            for path,data in self.files.items():
                if path.name=='repconfig.cfg' and key.startswith(b'cg_'):target=path
                if any(m[1].lower()==key for m in SETTING.finditer(data)):target=path
            pending.setdefault(target,{})[key]=f'seta {k} "{v}"'.encode()
        for path,original in self.files.items():
            if (path.read_bytes() if path.exists() else b'')!=original:
                raise ValueError('Profile changed. Reopen the editor.')
        for path,changes in pending.items():
            original=self.files[path]
            def replace(m):
                if m[1].lower() not in changes:return m[0]
                return changes[m[1].lower()]+(b'\r' if m[0].endswith(b'\r') else b'')
            updated=SETTING.sub(replace,original)
            present={m[1].lower() for m in SETTING.finditer(original)}
            for key,line in changes.items():
                if key not in present:
                    if updated and not updated.endswith(b'\n'):updated+=b'\n'
                    updated+=line+b'\n'
            if updated!=original:
                atomic(path,updated)
                if refresh:self.files[path]=updated

class Assets:
    def __init__(self,root,ql,ova):
        self.index={}
        self.archives={}
        self.sources=[]
        self.materials=None
        self.ova=ova
        if ova:
            for folder in ('baseoa','openvamparena'):
                for pk in sorted((root/folder).glob('ova[0-9][0-9].pk3')):
                    self.mount(pk,'')
        else:
            self.mount(root/'baseqz/pak01.pk3','')
        if ql:
            self.mount(ql/'baseq3/pak00.pk3','ql/')
    def weapon_materials(self,game):
        # Only accept local weapon meshes and companion maps. Keep scripts
        # and albedo on the selected provider, even in a partial cache.
        if self.ova:
            if os.name=='nt':
                cache=Path(os.environ['APPDATA'])/'OpenVampArena/Cache/QuakeLive'
            else:
                cache=Path(os.environ.get('XDG_CACHE_HOME') or Path.home()/'.cache')/'openvamparena/quake-live'
            package=cache/'weapons-materials-v1.pk3'
            match=r'ova/ql/materials/wmat/([a-z0-9_]+/[a-z0-9_]+)_(n|p|a|s)\.tga'
        else:
            package=game/'oq_private_weapons.pk3'
            match=r'oqwm/([a-z0-9_]+/[a-z0-9_]+)\.(n|m)\.png'
        mesh=cache/'weapons-lod3.pk3' if self.ova else package
        path='ova/ql/models/weapons2/' if self.ova else 'oqhq/'
        for archive in dict.fromkeys((package,mesh)):
            if archive.is_symlink() or not archive.is_file():continue
            try:
                with zipfile.ZipFile(archive) as z:
                    for item in z.infolist():
                        if item.file_size>8*1024**2:continue
                        name=item.filename.lower()
                        m=re.fullmatch(match,name)
                        if m and archive==package and item.file_size<=2*1024**2:
                            self.index['wmat/'+m[1]+'.'+m[2]]=(archive,item.filename)
                        elif archive==mesh and name.startswith(path):
                            model=name[len(path):]
                            if re.fullmatch(r'[a-z0-9_]+/[a-z0-9_]+_hq\.md3',model):
                                self.index['ql/models/weapons2/'+model]=(archive,item.filename)
            except (OSError,zipfile.BadZipFile):
                continue  # A not-yet-built cache can use the diffuse fallback.

    def mount(self,pk,prefix):
        if not pk.is_file():return
        st=pk.stat()
        self.sources.append((prefix,str(pk),st.st_size,st.st_mtime_ns))
        with zipfile.ZipFile(pk) as z:
            for m in z.infolist():
                key=m.filename.lower()
                if key.startswith(('models/','sound/','ui/qz/','scripts/','textures/','gfx/openvamparena/fx/','gfx/openvamparena/weaphits/','gfx/misc/','ova/source/images/marks/','gfx/overquake/two_tone_alpha.tga','gfx/openvamparena/models/two_tone_alpha.tga')) and m.file_size<=8*1024**2:
                    self.index[prefix+key]=(pk,m.filename)
    def data(self,key):
        pk,item=self.index[key]
        if pk not in self.archives:self.archives[pk]=zipfile.ZipFile(pk)
        with self.archives[pk].open(item) as f:return f.read(8*1024**2)
    def close(self):
        for archive in self.archives.values():archive.close()
        self.archives.clear()
    def colour_stages(self,key):
        prefix='ql/' if key.startswith('ql/') else ''
        if self.materials is None:self.materials={}
        if prefix not in self.materials:
            stages=self.materials[prefix]={}
            budget=24*1024**2
            for path in self.index:
                if not path.startswith(prefix+'scripts/') or not path.endswith('.shader'):continue
                raw=self.data(path)
                budget-=len(raw)
                if budget<0:break
                source=re.sub(r'//[^\n]*|/\*.*?\*/','',raw.decode('latin1').lower(),flags=re.S)
                if 'models/' not in source:continue
                depth=0
                name=stage=''
                tokens=iter(re.findall(r'[{}]|[^\s{}]+',source))
                for word in tokens:
                    if word=='{':depth+=1
                    elif word=='}':depth=max(0,depth-1)
                    elif not depth:name=word.strip('"')
                    elif depth==2 and name.startswith('models/') and word in ('map','clampmap'):
                        stage=next(tokens,'').strip('"')
                        if stage.startswith(('models/','textures/')) and 'envmap' not in stage:
                            stages.setdefault(prefix+name,[]).append(prefix+re.sub(r'\.(tga|jpg|png|dds)$','',stage))
        return self.materials[prefix].get(key,[])
    def players(self):
        result={}
        for key in self.index:
            m=re.fullmatch(r'(ql/)?models/players/([a-z0-9_-]+)/lower_([a-z0-9_-]+)\.skin',key)
            if not m:continue
            pre,name,skin=m.groups()
            folder=key.rsplit('/',1)[0]+'/'
            if not all(folder+part+suffix in self.index for part in ('lower','upper','head') for suffix in ('.md3','_'+skin+'.skin')):continue
            if folder+'animation.cfg' not in self.index:continue
            result.setdefault(('ql-' if pre and self.ova else '')+name,[]).append(skin)
        return result

NAMES='Gauntlet|Machine Gun|Shotgun|Grenade Launcher|Rocket Launcher|Lightning Gun|Railgun|Plasma Gun|BFG|Grapple|Nailgun|Proximity Launcher|Chaingun'.split('|')
IDS='g mg sg gl rl lg rg pg bfg gh ng pl cg'.split()
MODELS='gauntlet machinegun shotgun grenadel rocketl lightning railgun plasma bfg grapple nailgun proxmine vulcan'.split()
CLIPS='melee/fstatck machinegun/machgf1b shotgun/sshotf1b grenade/grenlf1a rocket/rocklf1a lightning/lg_fire railgun/railgf1a plasma/hyprbf1a bfg/bfg_fire grapple/grfire nailgun/wnalfire proxmine/wstbfire vulcan/vulcanf1b'.split()
def sound_key(assets,index,choice):
    # Keep sound and mesh enums separate. QL is 2 for audio but 3 for meshes.
    folders={1:'sound/',2:'ql/sound/',3:'sound/openvamparena/'}
    for code in ((2,1) if not choice else (choice,)):
        clip='grapple/grapfire' if code==1 and IDS[index]=='gh' else CLIPS[index]
        for ext in ('.ogg','.wav'):
            key=folders[code]+'weapons/'+clip+ext
            if key in assets.index:return key

class Audition:
    def __init__(self,root):
        import ctypes as ct
        path=root/'bin'/('ova-audition.x64.dll' if os.name=='nt' else 'ova-audition.x64.so')
        self.lib=ct.CDLL(str(path.resolve()))
        self.lib.ova_play_sound.argtypes=(ct.c_char_p,ct.c_int)
        self.lib.ova_stop_sound.restype=None
        from concurrent.futures import ThreadPoolExecutor
        self.worker=ThreadPoolExecutor(max_workers=1,thread_name_prefix='weapon-audio')
        self.pending=None
        if hasattr(self.lib,'ova_ready_sound'):self.worker.submit(self.lib.ova_ready_sound)
    def play(self,data):
        def start():
            raw=data.result() if hasattr(data,'result') else data
            return self.lib.ova_play_sound(raw,len(raw))
        self.pending=self.worker.submit(start)
    def stop(self):
        if self.pending:self.pending.cancel()
        self.pending=None
        self.worker.submit(self.lib.ova_stop_sound)
    def busy(self):
        if not self.pending:return False
        if not self.pending.done():return True
        return bool(self.pending.result() and self.lib.ova_sound_busy())
    def close(self):
        self.stop()
        self.worker.submit(getattr(self.lib,'ova_close_sound',self.lib.ova_stop_sound))
        self.worker.shutdown(wait=False)


class WeaponPreviews:
    """Per-window jobs. Workers never use Tk, GL or an archive owned by the UI."""
    def __init__(self, assets):
        import copy
        from concurrent.futures import ThreadPoolExecutor
        from collections import OrderedDict
        self.source=copy.copy(assets)
        self.source.archives={}
        self.source.materials=None
        self.pool=ThreadPoolExecutor(max_workers=1,thread_name_prefix='weapon-preview')
        self.jobs=OrderedDict()
        self.sounds={}
        self.queue=[]

    def prepare(self,path):
        gun=weapon_parts(self.source,path)
        images={}
        for key,_,_ in gun:
            if key in images:continue
            tex=diffuse(self.source,key)
            layers=None
            if tex and not key.endswith(('/plasma_glo.tga','/plasma_glass.tga','/railgun2.tga','/railgun4.tga')):
                layers=Turntable.detail_map(None,self.source,tex,with_finish=True)
            images[key]=(tex,layers)
        return gun,images

    def request(self,path):
        if path not in self.jobs:
            while len(self.jobs)>=10:
                self.jobs.popitem(last=False)[1].cancel()
            self.jobs[path]=self.pool.submit(self.prepare,path)
        self.jobs.move_to_end(path)
        return self.jobs[path]

    def warm(self):
        # At most one speculative model ahead of the user's selection.
        if not self.queue:return
        if all(job.done() for job in self.jobs.values()):
            path=self.queue.pop(0)
            if path not in self.jobs:self.request(path)

    def sound(self,key):
        if key and key not in self.sounds:
            self.sounds[key]=self.pool.submit(self.source.data,key)
        return self.sounds.get(key)

    def close(self):
        for job in (*self.jobs.values(),*self.sounds.values()):job.cancel()
        self.pool.submit(self.source.close)
        self.pool.shutdown(wait=False)
        self.jobs.clear()
        self.sounds.clear()


def sources(assets,i):
    name=MODELS[i]
    path=('models/weapons2/' if i<10 else 'models/weapons/')+name+'/'+name+'.md3'
    models={}
    sounds={0:'Auto'}
    if i<8:
        classic='models/ova/oa/'+name+'/'+name+'.md3'
        if classic not in assets.index:classic=path
        if classic in assets.index:models[1]=('OpenArena',classic)
        own='models/ova/weapons/'+name+'.md3'
        if own in assets.index:models[2]=('OpenVampArena',own)
        if 'ql/'+path in assets.index:models[3]=('Quake Live','ql/'+path)
    fallback='ql/'+path if i<10 and 'ql/'+path in assets.index else path
    models={0:('Auto',next((models[k][1] for k in (3,2,1) if k in models),fallback)),**models}
    for k,title in ((1,'OpenArena'),(3,'OpenVampArena'),(2,'Quake Live')):
        if sound_key(assets,i,k):sounds[k]=title
    return models,sounds

# IDP3 first frame with the optional rotating barrel attached via its tag.

# Read MD3 data only from the active provider. Nothing is extracted into the
# installation. The same decoder handles tagged players and rotating weapons.
def part(assets,path,skin='',pose='',parent=None):
    data=assets.data(path)
    if len(data)<108 or data[:8]!=b'IDP3\x0f\0\0\0':raise ValueError('MD3 header')
    frames,nt,ns,_,_,tags,off,end=struct.unpack_from('<8i',data,76)
    if not (0<frames<=4096 and 0<=nt<=64 and 0<=ns<=128 and 108<=off<=end<=len(data)
            and 0<=tags<=end and tags+112*nt*frames<=end):raise ValueError('MD3 limits')
    folder=path.rsplit('/',1)[0]+'/'
    prefix='ql/' if path.startswith('ql/') else ''
    frame=0
    materials={}
    if skin:
        for line in assets.data(path[:-4]+'_'+skin+'.skin').decode('latin1').lower().splitlines():
            name,_,tex=line.partition(',')
            if tex.strip():materials[name.strip()]=tex.strip()
        if pose:
            seq=[]
            for row in assets.data(folder+'animation.cfg').decode('latin1').splitlines():
                fields=row.split()
                if len(fields)>=4 and fields[0].isdigit():seq.append(int(fields[0]))
            if len(seq)>22:
                frame=seq[11] if pose=='upper' else seq[22]-(seq[13]-seq[6])
                if not 0<=frame<frames:frame=0
    def transform(x,y,z,direction=False):
        if not parent:return x,y,z
        return tuple((0 if direction else parent[k])+x*parent[3+k]+y*parent[6+k]+z*parent[9+k] for k in range(3))
    anchors={}
    for i in range(nt):
        p=tags+(frame*nt+i)*112
        name=data[p:p+64].split(b'\0')[0].decode('ascii','ignore')
        values=struct.unpack_from('<12f',data,p+64)
        if not all(abs(x)<4096 for x in values):raise ValueError('MD3 tag')
        # Like the game, normalise tag axes independently. Older exporters
        # bake scale into them, which must not compound on the head or barrel.
        axes=[]
        for j in (3,6,9):
            axis=transform(*values[j:j+3],direction=True)
            norm=math.hypot(*axis)
            if norm<1e-6:break
            axes.extend(x/norm for x in axis)
        if len(axes)==9:anchors[name]=(*transform(*values[:3]),*axes)
    chunks=[]
    for _ in range(ns):
        if off+108>end or data[off:off+4]!=b'IDP3':raise ValueError('MD3 truncated')
        name=data[off+4:off+68].split(b'\0')[0].decode('latin1').lower()
        nframes,shaders,nv,nf,tri,mat,st,xyz,size=struct.unpack_from('<9i',data,off+72)
        if not (0<=nv<=8192 and 0<=nf<=16384 and frame<nframes and min(tri,st,xyz)>=108 and off+size<=end
                and max(xyz+8*nv*(1+frame),st+8*nv,tri+nf*12)<=size and (not shaders or 108<=mat<=size-68)):
            raise ValueError('MD3 surface')
        tex=materials.get(name,data[off+mat:off+mat+64].split(b'\0')[0].decode('latin1') if shaders else '')
        if tex.lower().rsplit('.',1)[0].endswith('/shotgun_laser'):
            off+=size
            continue
        if not nf or tex in ('*off','nodraw','*off*') or name.startswith(('tag_','flash','muzzle')):
            off+=size
            continue
        tex=prefix+tex.lower().replace('\\','/').lstrip('/')
        points=[]
        for i in range(nv):
            x,y,z,lon,lat=struct.unpack_from('<3hBB',data,off+xyz+8*(frame*nv+i))
            u,v=struct.unpack_from('<ff',data,off+st+8*i)
            if not (abs(u)<32768 and abs(v)<32768):raise ValueError('MD3 UV')
            lon*=math.tau/256
            lat*=math.tau/256
            normal=transform(math.cos(lat)*math.sin(lon),math.sin(lat)*math.sin(lon),math.cos(lon),True)
            points.append((u,v,*normal,*transform(x/64,y/64,z/64)))
        faces=struct.unpack_from('<%dI'%(3*nf),data,off+tri)
        if max(faces)>=nv:raise ValueError('MD3 triangle')
        chunks.append((tex,points,faces))
        off+=size
    return chunks,anchors


def weapon_parts(assets,path,parent=None):
    def geometry(name,transform):
        high=name[:-4]+'_hq.md3'
        if high in assets.index:
            try:return part(assets,high,parent=transform)
            except (ValueError,OSError,KeyError,struct.error,zipfile.BadZipFile):pass
        return part(assets,name,parent=transform)
    if parent is None and path == 'ql/models/weapons2/gauntlet/gauntlet.md3':
        # Its exported blade axis is sideways. Apply the same mount as
        # the first-person hand before composing the rotating barrel tag.
        hand=path[:-4]+'_hand.md3'
        if hand in assets.index:
            try:parent=part(assets,hand)[1].get('tag_weapon')
            except (ValueError,OSError,KeyError,struct.error,zipfile.BadZipFile):pass
    chunks,tags=geometry(path,parent)
    barrel=path[:-4]+'_barrel.md3'
    if 'tag_barrel' in tags and barrel in assets.index:
        chunks+=geometry(barrel,tags['tag_barrel'])[0]
    return chunks


def player_parts(assets,model,skin,tag_parts=False):
    local=model.startswith('ql-') or not assets.ova
    if local and assets.ova:model=model[3:]
    folder=('ql/' if local else '')+'models/players/'+model+'/'
    lower,legs=part(assets,folder+'lower.md3',skin,'lower')
    upper,torso=part(assets,folder+'upper.md3',skin,'upper',legs['tag_torso'])
    head,_=part(assets,folder+'head.md3',skin,parent=torso['tag_head'])
    if tag_parts:
        return [(k,v,f,idx) for idx,parts in enumerate((head,upper,lower)) for k,v,f in parts],torso.get('tag_weapon')
    return lower+upper+head,torso.get('tag_weapon')


def shape(chunks):
    points=[v[5:8] for _,vertices,*_ in chunks for v in vertices]
    if not points:raise ValueError("Empty model")
    mid=tuple((max(col)+min(col))*.5 for col in zip(*points))
    return mid,max(math.hypot(x-mid[0],y-mid[1]) for x,y,z in points),max(abs(z-mid[2]) for x,y,z in points)


def preview_limits(assets,players):
    import hashlib,tempfile,json
    identity=hashlib.sha256(repr((2,assets.sources,players)).encode()).hexdigest()
    cache=Path(tempfile.gettempdir())/('arena-bounds-'+identity+'.json')
    try:
        if not cache.is_symlink() and cache.stat().st_size<128:
            val=json.loads(cache.read_text())
            if len(val)==2 and all(1<=v<4096 for v in val):return val
    except (TypeError,ValueError,OSError):pass
    limits=compute_limits(assets,players)
    try:
        with cache.open('x') as f:json.dump(limits,f)
    except OSError:pass
    return limits

def compute_limits(assets,players):
    # One turntable scale per category, independent of the selected skin,
    # viewing angle and attachments. Never scale individual body segments.
    limits=[1,1]
    items=assets.players().items() if players else {
        path:None for i in range(len(NAMES)) for _,path in sources(assets,i)[0].values() if path in assets.index
    }.items()
    for key,skins in items:
        try:
            model=player_parts(assets,key,'default' if 'default' in skins else skins[0])[0] if players else weapon_parts(assets,key)
            _,radius,half=shape(model)
            limits[0]=max(limits[0],radius)
            limits[1]=max(limits[1],half)
        except (KeyError,ValueError,struct.error,zipfile.BadZipFile):continue
    return limits


def diffuse(assets,key):
    # Resolve the colour stage, never mistake packed normals for a diffuse map.
    from io import BytesIO
    from PIL import Image
    stem=re.sub(r'\.(tga|jpg|jpeg|png|dds)$','',key)
    names=[stem]
    if stem.endswith('/material'):names.insert(0,stem[:-8]+'albedo')
    if stem.endswith('/barrel_material'):names.insert(0,stem[:-15]+'barrel_albedo')
    if stem.startswith('models/ova/weapons/') and stem!='models/ova/weapons/rocketl_inner':names.insert(0,stem.split('_')[0]+'_baked')
    def candidates():
        yield from names
        yield from assets.colour_stages(stem)
    for name in candidates():
        for ext in ('.tga','.jpg','.png','.jpeg','.dds'):
            if name+ext not in assets.index:continue
            with Image.open(BytesIO(assets.data(name+ext))) as image:
                if image.width*image.height>16777216:raise ValueError('Model texture dimensions')
                image.thumbnail((1024,1024))
                result=image.convert('RGB')
                if stem=='ql/models/weapons2/plasma/plasma' and 'A' in image.getbands():
                    glow=diffuse(assets,stem+'_glo')
                    if glow:result=Image.composite(result,glow.resize(image.size),image.getchannel('A'))
                result.info['source']=name
                return result
    return None


def is_boot_glow(key):
    # Skin files name the additive jet and skate materials independently
    # of the solid boot mesh. Slash has several colour variants.
    return (key == 'models/players/ayumi/jettest' or
            (key.startswith('ql/models/players/slash/') and 'skate' in key.rsplit('/',1)[-1]))


class Turntable:
    """Private hidden SDL context. Smooth MD3 vertex normals, UVs and depth testing."""
    def __init__(self,root,ova):
        import ctypes as ct
        self.ct=ct
        if os.name=='nt':
            lib=root/('bin/SDL264.dll' if ova else 'SDL3.dll')
        else:
            lib='libSDL2-2.0.so.0' if ova else 'libSDL3.so.0'
        self.s=ct.CDLL(str(lib))
        self.win=self.ctx=None
        self.ids=[]
        self.w,self.h=1024,832
        I,P,S=ct.c_int,ct.c_void_p,ct.c_char_p
        def api(name,restype,*types):
            f=getattr(self.s,'SDL_'+name)
            f.argtypes=types
            f.restype=restype
            return f
        self.release=api('DestroyWindow',None,P)
        self.drop=api('GL_DeleteContext' if ova else 'GL_DestroyContext',None,P)
        self.quit=api('QuitSubSystem',None,ct.c_uint)
        init=api('InitSubSystem',I if ova else ct.c_bool,ct.c_uint)(32)
        if (init<0 if ova else not init):raise OSError('SDL video unavailable')
        try:
            attr=api('GL_SetAttribute',I if ova else ct.c_bool,I,I)
            for k,v in [(6,24),(3,8),(17,2),(18,1)]:attr(k,v)
            if ova:self.win=api('CreateWindow',P,S,I,I,I,I,I)(b'Preview',0,0,self.w,self.h,10)
            else:self.win=api('CreateWindow',P,S,I,I,ct.c_uint64)(b'Preview',self.w,self.h,10)
            if not self.win:raise OSError('Preview surface unavailable')
            self.ctx=api('GL_CreateContext',P,P)(self.win)
            if not self.ctx:raise OSError('OpenGL preview unavailable')
            address=api('GL_GetProcAddress',P,S)
            for spec in ('Viewport iiii','Enable i','Disable i','Clear i','ClearColor ffff','Ortho dddddd',
                         'MatrixMode i','LoadIdentity','DepthMask i','Rotatef ffff','Translatef fff','Lightfv iip',
                         'GenTextures ip','BindTexture ii','TexParameteri iii','TexImage2D iiiiiiiip',
                         'InterleavedArrays iip','DrawElements iiip','ReadPixels iiiiiip','PixelStorei ii',
                         'DeleteTextures ip','Color3f fff','BlendFunc ii','TexGeni iii','Scalef fff','DepthFunc i','AlphaFunc if'):
                name,_,codes=spec.partition(' ')
                pointer=address(('gl'+name).encode())
                if not pointer:raise OSError(name)
                fn=getattr(ct,'WINFUNCTYPE',ct.CFUNCTYPE)(None,*[dict(i=I,p=P,d=ct.c_double,f=ct.c_float)[c] for c in codes])
                setattr(self,name,fn(pointer))
            self.setup_material(address)
            self.background='#414853'
            self.Viewport(0,0,self.w,self.h)
            self.Enable(0xB71)
            self.Enable(0xBA1)
            self.Enable(0x4000)
            self.Enable(0xB50)
            self.PixelStorei(0xCF5,1)
            self.ClearColor(0,0,0,0)
            self.Lightfv(0x4000,0x1203,(ct.c_float*4)(-.4,.7,.65,0))
            self.Lightfv(0x4000,0x1200,(ct.c_float*4)(.68,.68,.68,1))
        except Exception:
            self.close()
            raise

    def close(self):
        if self.ctx:self.drop(self.ctx)
        if self.win:self.release(self.win)
        self.ctx=self.win=None
        self.quit(32)

    def setup_material(self,address):
        """Optional GL 2.1 studio lights. Only local weapon surfaces use this shader."""
        ct=self.ct
        I,P,S=ct.c_int,ct.c_void_p,ct.c_char_p
        def fn(name,result,*args):
            ptr=address(('gl'+name).encode())
            if not ptr:raise OSError(name)
            return getattr(ct,'WINFUNCTYPE',ct.CFUNCTYPE)(result,*args)(ptr)
        self.material=0
        try:
            self.UseProgram=fn('UseProgram',None,I)
            self.ActiveTexture=fn('ActiveTexture',None,I)
            self.Mipmap=fn('GenerateMipmap',None,I)
            program=fn('CreateProgram',I)()
            for kind,code in [(35633,b"""#version 120
varying vec3 normalV, pos;
varying vec2 uv;
void main(){
    uv=gl_MultiTexCoord0.st;
    normalV=gl_NormalMatrix*gl_Normal;
    pos=(gl_ModelViewMatrix*gl_Vertex).xyz;
    gl_Position=ftransform();
}"""),(35632,b"""#version 120
varying vec3 normalV, pos;
varying vec2 uv;
uniform sampler2D albedo, detail, finish;
void main(){
    vec3 n=normalize(normalV);
    vec3 px=dFdx(pos), py=dFdy(pos);
    vec2 tx=dFdx(uv), ty=dFdy(uv);
    vec3 x=cross(py,n),y=cross(n,px);
    vec3 t=x*tx.x+y*ty.x,b=x*tx.y+y*ty.y;
    float inv=inversesqrt(max(1e-15,max(dot(t,t),dot(b,b))));
    vec4 m=texture2D(detail,uv,0.);
    vec2 surface=texture2D(finish,uv,0.).rg;
    vec2 slope=(m.rg-vec2(128./255.))*2.;
    n=normalize(n+(slope.x*t+slope.y*b)*inv);
    vec3 c=texture2D(albedo,uv,-.35).rgb;
    vec3 r=reflect(vec3(0,0,-1),n);
    float variance=dot(dFdx(n),dFdx(n))+dot(dFdy(n),dFdy(n));
    float rough=clamp(sqrt(m.b*m.b+.16*variance),.28,.94);
    float grazing=pow(1.-clamp(abs(n.z),0.,1.),4.);
    // Soft studio panels with a wider, dimmer response on rough surfaces.
    float width=.05+.40*rough*rough;
    vec3 key=normalize(vec3(-.32,.74,.6));
    vec3 side=normalize(vec3(.91,.22,.34));
    float top=exp(-pow(abs(dot(r-key,vec3(.1,.7,-.8))),2.)/(width*width)
                  -dot(r-key,r-key)*1.9);
    float edge=exp((dot(r,side)-1.)*(5.+2.8/width));
    float fill=exp((dot(r,normalize(vec3(-.87,-.14,.47)))-1.)*6.);
    vec3 spec=vec3(.89,.95,1.)*top+vec3(1.,.83,.65)*edge*.91+vec3(.61,.76,1.)*fill*.62;
    vec3 tint=mix(vec3(1.),.32+.9*c,m.a);
    float shine=(.22+.74*m.a+.36*grazing)*(1.-.76*rough);
    vec3 lit=c*(.57+.57*max(dot(n,key),0.)+.15*max(dot(n,side),0.));
    float ao=surface.g;
    float f0=clamp(surface.r*12.5,.32,1.2);
    vec3 result=lit*mix(.43,1.,ao)+(tint*shine*spec*mix(f0,1.,m.a*.53)+.046*grazing)*ao;
    vec3 peak=max(result-.82,vec3(0.));
    gl_FragColor=vec4(result-peak+peak/(1.+peak/.18),1.);
}""")]:
                shader=fn('CreateShader',I,I)(kind)
                fn('ShaderSource',None,I,I,P,P)(shader,1,ct.byref(S(code)),None)
                fn('CompileShader',None,I)(shader)
                ok=I()
                fn('GetShaderiv',None,I,I,P)(shader,0x8B81,ct.byref(ok))
                fn('AttachShader',None,I,I)(program,shader)
                fn('DeleteShader',None,I)(shader)
                if not ok.value:return
            fn('LinkProgram',None,I)(program)
            fn('GetProgramiv',None,I,I,P)(program,0x8B82,ct.byref(ok))
            if not ok.value:return
            self.UseProgram(program)
            for i,name in enumerate((b'albedo',b'detail',b'finish')):
                fn('Uniform1i',None,I,I)(fn('GetUniformLocation',I,I,S)(program,name),i)
            self.UseProgram(0)
            self.material=program
        except OSError:pass

    def detail_map(self,assets,tex,*,with_finish=False):
        # Companion maps take precedence. For diffuse-only models use wrap-safe
        # finite differences, with no asset extraction or per-frame conversion.
        from PIL import Image,ImageFilter,ImageChops
        from io import BytesIO
        stem=re.sub(r'(_albedo|_baked)$','',tex.info.get('source',''))
        if stem.startswith('ql/models/weapons2/'):
            base='wmat/'+stem[len('ql/models/weapons2/'):]
            def channel(suffix):
                with Image.open(BytesIO(assets.data(base+'.'+suffix))) as image:
                    if image.width>1024 or image.height>1024:raise ValueError('Material dimensions')
                    return image.convert('RGBA')
            try:
                normals=channel('n')
                if assets.ova:
                    packed=channel('p')
                    rough=ImageChops.invert(packed.getchannel('R'))
                    metal=packed.getchannel('G')
                    ao=channel('a').getchannel('R')
                else:
                    packed=channel('m')
                    ao,rough,metal,_=packed.split()
                # Keep the original resolution even for a 32px base texture.
                detail=Image.merge('RGBA',(normals.getchannel('R'),normals.getchannel('G'),rough,metal))
                if not with_finish:return detail
                if assets.ova:
                    f0=channel('s').getchannel('R').resize(detail.size,Image.Resampling.BILINEAR)
                else:
                    f0=normals.getchannel('A').point([max(0,round((v-129)*41/126)) for v in range(256)])
                return detail,Image.merge('RGBA',(f0,ao,metal,rough))
            except (KeyError,OSError,ValueError,zipfile.BadZipFile):
                pass
        def companion(*suffixes):
            for suffix in suffixes:
                for ext in ('.tga','.png','.jpg','.dds'):
                    key=stem+suffix+ext
                    if stem.endswith('/albedo') and key not in assets.index:
                        key=stem[:-6]+suffix[1:]+ext
                    # The legacy HQ atlas uses a different unwrap, even on identically named finishes.
                    if key not in assets.index:continue
                    with Image.open(BytesIO(assets.data(key))) as src:
                        if src.width*src.height<=16777216:return src.convert('RGB').resize(tex.size)
        base=tex.convert('L').filter(ImageFilter.SMOOTH)
        normal=companion('_normal','_n','_local')
        spec=companion('_specular','_spec','_s')
        rough=companion('_roughness','_rough','_r')
        packed=companion('_pbr')
        f0=spec.convert('L') if spec else Image.new('L',tex.size,20)
        ao=Image.new('L',tex.size,255)
        if packed:
            rough=ImageChops.invert(packed.getchannel('R'))
            spec=packed.getchannel('G')
            ao=ImageChops.invert(packed.getchannel('B'))
        def slope(x,y):
            return ImageChops.subtract(ImageChops.offset(base,x,y),ImageChops.offset(base,-x,-y),1.25,128)
        detail=Image.merge('RGBA',(
            normal.getchannel('R') if normal else slope(1,0),
            normal.getchannel('G') if normal else slope(0,1),
            rough.convert('L') if rough else base.point(lambda u:186-u*.37),
            spec.convert('L') if spec else base.point(lambda u:36+u*.82)))

        if not with_finish:return detail
        return detail,Image.merge('RGBA',(f0,ao,detail.getchannel('A'),detail.getchannel('B')))

    def load(self,assets,body,gun,limits,style=None,prepared=None):
        ct=self.ct
        if self.ids:self.DeleteTextures(len(self.ids),(ct.c_uint*len(self.ids))(*self.ids))
        self.ids=[]
        self.surfaces=[]
        self.boot_glows=[]
        self.details={}
        self.plasma={}
        self.rail={}
        self.missing=set()
        mid,r,h=shape(body or gun)
        # Keep a consistent scale between players. Give a single rotating
        # weapon its own bounds so the material detail remains visible.
        rx,rz=limits if body else (r,h)
        if body:rx=max(rx,42.0)
        span=max(rx, (rz+rx*.18)*self.w/self.h)*1.16
        self.MatrixMode(0x1701)
        self.LoadIdentity()
        self.Ortho(-span,span,-span*self.h/self.w,span*self.h/self.w,1024-max(span*2,64),1024+max(span*2,64))
        self.MatrixMode(0x1700)
        self.mid=mid
        self.style=style
        self.tone_mask=0
        if style and style[0] in ('oqdual','dark','light'):
            from io import BytesIO
            from PIL import Image
            name='gfx/openvamparena/models/two_tone_alpha.tga' if assets.ova else 'gfx/overquake/two_tone_alpha.tga'
            with Image.open(BytesIO(assets.data(name))) as src:
                pixels=src.convert('RGBA')
            ident=ct.c_uint()
            self.GenTextures(1,ct.byref(ident))
            self.tone_mask=ident.value
            self.ids.append(ident.value)
            self.BindTexture(3553,ident.value)
            for mode in (10241,10240):self.TexParameteri(3553,mode,9729)
            for mode in (10242,10243):self.TexParameteri(3553,mode,33071)
            self.TexImage2D(3553,0,6408,pixels.width,pixels.height,0,6408,5121,pixels.tobytes())
        textures={}
        for kind,parts in enumerate((body,gun)):
            for key,verts,faces,*section in parts:
                glow=kind==0 and is_boot_glow(key)
                if glow and key=='models/players/ayumi/jettest':
                    # Use the long flame stage at the middle of its stretch cycle.
                    key='models/players/ayumi/jet/jet2.tga'
                    verts=[(.5+(u-.5)/2.3,.5+(v-.5)/2.3,*xyz) for u,v,*xyz in verts]
                if kind==0 and not glow and style and style[0] in ('fb','dark','light','oqdual'):
                    textures[key]=0
                if key not in textures:
                    tex,layers=prepared[key] if prepared and key in prepared else (diffuse(assets,key),None)
                    if tex and kind==0 and style and style[0]=='oqtex':
                        tex=tex.convert('L').point([88+i*167//255 for i in range(256)]).convert('RGB')
                    ident=ct.c_uint()
                    if tex:
                        self.GenTextures(1,ct.byref(ident))
                        self.ids.append(ident.value)
                        self.BindTexture(3553,ident.value)
                        for mode in [10240,10241]:self.TexParameteri(3553,mode,9729)
                        self.TexImage2D(3553,0,6407,tex.width,tex.height,0,6407,5121,tex.tobytes())
                        if kind and key in ('ql/models/weapons2/plasma/plasma_glass.tga','ql/models/weapons2/plasma/plasma_glo.tga'):
                            self.plasma[ident.value]='glass' if '_glass.' in key else 'glow'
                        elif kind and key in ('ql/models/weapons2/railgun/railgun2.tga','ql/models/weapons2/railgun/railgun4.tga'):
                            self.rail[ident.value]=key.endswith('2.tga')
                        elif kind and self.material:
                            self.Mipmap(3553)
                            self.TexParameteri(3553,10241,9987)
                            pair=[]
                            for packed in layers or self.detail_map(assets,tex,with_finish=True):
                                extra=ct.c_uint()
                                self.GenTextures(1,ct.byref(extra))
                                self.ids.append(extra.value)
                                pair.append(extra.value)
                                self.BindTexture(3553,extra.value)
                                self.TexImage2D(3553,0,6408,packed.width,packed.height,0,6408,5121,packed.tobytes())
                                self.Mipmap(3553)
                                self.TexParameteri(3553,10241,9987)
                            self.details[ident.value]=pair
                    else:self.missing.add(key)
                    textures[key]=ident.value
                mesh=(textures[key],(ct.c_float*(8*len(verts)))(*sum_flat(verts)),(ct.c_uint*len(faces))(*faces))
                if glow:
                    if textures[key]:self.boot_glows.append(mesh)
                else:
                    self.surfaces.append((kind,section[0] if section else 0,*mesh))

        # Add the glass only after the plasma core and all opaque parts.
        if self.plasma:self.surfaces.sort(key=lambda s:self.plasma.get(s[2])=='glass')

        if self.rail:self.surfaces.sort(key=lambda s:self.rail.get(s[2],False))

    def draw_rail(self,overlay,faces):
        # The core scrolls in the stock UV frame. Its outer shell adds
        # light and must never obscure the animated layer with black pixels.
        self.Disable(0xB50)
        self.Color3f(.32,.94,1.)
        self.MatrixMode(0x1702)
        self.LoadIdentity()
        if overlay:
            self.Enable(3042)
            self.BlendFunc(1,1)
            self.DepthMask(0)
        else:
            t=time.monotonic()%20
            self.Translatef(t*.05,t,0)
        self.DrawElements(4,len(faces),5125,faces)
        if overlay:
            self.DepthMask(1)
            self.Disable(3042)
        self.LoadIdentity()
        self.MatrixMode(0x1700)
        self.Color3f(1,1,1)
        self.Enable(0xB50)

    def draw_plasma(self,stage,faces):
        self.Disable(0xB50)
        self.MatrixMode(0x1702)
        self.LoadIdentity()
        phase=time.monotonic()%1200
        if stage=='glass':
            self.Enable(3042)
            self.BlendFunc(1,1)
            self.Color3f(.52,.60,.66)
            self.Translatef(.5+.01*phase,.5+.02*phase,0)
            self.Scalef(.5,-.5,1)
            for i in (0,1):
                self.TexGeni(0x2000+i,0x2500,0x8512)
                self.Enable(0xC60+i)
        else:
            self.Color3f(1,1,1)
            self.Translatef(.5+.7*phase,.5+phase,0)
            self.Rotatef(-33*phase,0,0,1)
            self.Translatef(-.5,-.5,0)
        self.DrawElements(4,len(faces),5125,faces)
        self.LoadIdentity()
        self.MatrixMode(0x1700)
        if stage=='glass':
            for flag in (0xC60,0xC61,3042):self.Disable(flag)
        self.Color3f(1,1,1)
        self.Enable(0xB50)

    def draw_tone(self,style,rgb,faces):
        # Match the game's reflection-vector lookup of the local two-tone mask.
        high=max(rgb)
        if style=='light':
            tone=[v*.72 if min(rgb)>.85 else v*.55+.45 for v in rgb]
        else:
            tone=[v*(.24/high if high<.12 else .35) if high else .14 for v in rgb]
        self.Enable(3553)
        self.BindTexture(3553,self.tone_mask)
        self.MatrixMode(0x1702)
        self.LoadIdentity()
        self.Translatef(.5,.5,0)
        self.Scalef(.5,-.5,1)
        self.MatrixMode(0x1700)
        for i in (0,1):
            self.TexGeni(0x2000+i,0x2500,0x8512)
            self.Enable(0xC60+i)
        self.DepthFunc(514)
        if style=='oqdual':
            self.Enable(3042)
            self.BlendFunc(770,771)
        else:
            self.Enable(3008)
            self.AlphaFunc(518,.5)
        self.Color3f(*tone)
        self.DrawElements(4,len(faces),5125,faces)
        for flag in (0xC60,0xC61,3042,3008):self.Disable(flag)
        self.DepthFunc(513)
        self.MatrixMode(0x1702)
        self.LoadIdentity()
        self.MatrixMode(0x1700)

    def frame(self,angle,outlines,size,weapon_color=None):
        from PIL import Image, ImageChops
        ct=self.ct
        self.LoadIdentity()
        self.Translatef(0,0,-1024)
        self.Rotatef(-80,1,0,0)
        self.Rotatef(angle,0,0,1)
        self.Translatef(*[-m for m in self.mid])
        self.Clear(0x4100)
        raw=ct.create_string_buffer(self.w*self.h*4)
        def capture():
            self.ReadPixels(0,0,self.w,self.h,6408,5121,raw)
            return Image.frombytes('RGBA',(self.w,self.h),raw.raw,'raw','RGBA',0,-1)
        under=Image.new('RGB',(self.w,self.h),self.background)
        def expand(image,radius):
            # Two separable max filters. Doubling the covered interval keeps
            # the work logarithmic. Offset crops are padded, never wrapped.
            for horizontal in (True,False):
                reach=0
                while reach<radius:
                    step=min(2*reach+1,radius-reach)
                    dx,dy=(step,0) if horizontal else (0,step)
                    a=image.crop((dx,dy,image.width+dx,image.height+dy))
                    b=image.crop((-dx,-dy,image.width-dx,image.height-dy))
                    image=ImageChops.lighter(image,ImageChops.lighter(a,b))
                    reach+=step
            return image
        for kind in range(2):
            if not any(s[0]==kind for s in self.surfaces):continue
            effect=self.style if kind==0 else None
            if effect:self.Disable(0xB50)
            for slot,section,tex,points,faces in self.surfaces:
                if slot!=kind:continue
                (self.Enable if tex else self.Disable)(3553)
                if tex:self.BindTexture(3553,tex)
                self.InterleavedArrays(0x2A2B,0,points)
                if effect:
                    rgb=effect[1][section]
                    self.Color3f(*rgb)
                if kind and tex in self.rail:
                    self.draw_rail(self.rail[tex],faces)
                    continue
                if kind and tex in self.plasma:
                    self.draw_plasma(self.plasma[tex],faces)
                    continue
                material=kind and tex in self.details
                if material:
                    for unit,channel in enumerate(self.details[tex],33985):
                        self.ActiveTexture(unit)
                        self.BindTexture(3553,channel)
                    self.ActiveTexture(33984)
                    self.UseProgram(self.material)
                self.DrawElements(4,len(faces),5125,faces)
                if material:self.UseProgram(0)
                if effect and self.tone_mask:
                    self.draw_tone(effect[0],rgb,faces)
            if effect:
                self.Color3f(1,1,1)
                self.Enable(0xB50)
            current=capture()
            mask=current.getchannel('A')
            if kind==1 and weapon_color:
                from PIL import ImageOps
                current=ImageOps.colorize(current.convert('L'),'#08090c','#f8f9fa',mid=weapon_color,midpoint=132)
            width,color,edge=outlines[kind]
            if width:
                radius=2*width
                bounds=mask.getbbox()
                if bounds:
                    x,y,right,bottom=bounds
                    pad=radius+2
                    region=(max(0,x-pad),max(0,y-pad),min(self.w,right+pad),min(self.h,bottom+pad))
                    outer=expand(mask.crop(region),radius)
                    if edge:under.paste('#141414',region,expand(outer,2))
                    under.paste(color,region,outer)
            under.paste(current,mask=mask)
            # Preserve depth across the torso and weapon passes. Clearing only
            # colour makes the second silhouette belong to the weapon alone.
            self.Clear(0x4000)
        if self.boot_glows:
            # Retain scene depth but exclude the transparent sheets from
            # the outline masks and from the fullbright and two-tone passes.
            self.Disable(0xB50)
            self.Enable(3553)
            self.Enable(3042)
            self.BlendFunc(1,1)
            self.Color3f(1,1,1)
            for tex,points,faces in self.boot_glows:
                self.BindTexture(3553,tex)
                self.InterleavedArrays(0x2A2B,0,points)
                self.DrawElements(4,len(faces),5125,faces)
            self.Disable(3042)
            self.Enable(0xB50)
            under=ImageChops.add(under,capture().convert('RGB'))
        return under.resize(size,Image.Resampling.LANCZOS)


def sum_flat(seq):
    return [x for row in seq for x in row]


# Mirrored from the two hud_live tables. Popup placement has its own controls.
HUD_OPTIONS = {True: [('Warmup', 'cg_showWarmup', 0, 1, 1, 0), ('Pre-round', 'cg_showPreRound', 0, 1, 1, 0), ('Team overlay', 'cg_drawTeamOverlay', 0, 4, 1, 0), ('Bar', 'cg_liveBar', 0, 1, 1, 0), ('Bar style', 'cg_weaponBarStyle', 0, 15, 1, 0), ('Arrows', 'cg_hudDamageIndicator', 0, 1, 1, 0), ('Damage', 'cg_receivedDamage', 0, 2, 1, 0), ('Damage size', 'cg_receivedDamageSize', 8, 40, 2, 0), ('Damage alpha', 'cg_receivedDamageAlpha', 0, 100, 5, 1), ('Damage ms', 'cg_receivedDamageDuration', 150, 2000, 50, 0), ('Damage travel', 'cg_receivedDamageTravel', 0, 120, 5, 0), ('Healing', 'cg_vampHeal', 0, 2, 1, 0), ('Healing size', 'cg_vampHealSize', 8, 40, 2, 0), ('Healing alpha', 'cg_vampHealAlpha', 0, 100, 5, 1), ('Healing ms', 'cg_vampHealDuration', 150, 2000, 50, 0), ('Healing travel', 'cg_vampHealTravel', 0, 120, 5, 0)], False: [('Warmup', 'cg_showWarmup', 0, 1, 1, 0), ('Pre-round', 'cg_showPreRound', 0, 1, 1, 0), ('Team overlay', 'cg_drawTeamOverlay', 0, 2, 1, 0), ('Weapon bar', 'cg_weaponBar', 0, 4, 1, 0), ('All weapons', 'cg_drawFullWeaponBar', 0, 1, 1, 0), ('Bar X', 'cg_barX', -640, 640, 5, 0), ('Bar Y', 'cg_barY', -480, 480, 5, 0), ('Team size', 'cg_drawTeamOverlaySize', 12, 22, 1, 1), ('Damage alpha', 'cg_receivedDamageAlpha', 0, 100, 5, 1), ('Damage ms', 'cg_receivedDamageDuration', 150, 2000, 50, 0), ('Damage travel', 'cg_receivedDamageTravel', 0, 120, 5, 0), ('Healing alpha', 'cg_vampHealAlpha', 0, 100, 5, 1), ('Healing ms', 'cg_vampHealDuration', 150, 2000, 50, 0), ('Healing travel', 'cg_vampHealTravel', 0, 120, 5, 0)]}

PLACEMENT = [
    ('Health', 398, 458, 72, 42),
    ('Ammo', 250, 459, 59, 37),
    ('Portrait', 320, 453, 45, 45),
    ('Vs', 320, 19, 25, 16),
    ('Round timer', 320, 44, 56, 15),
    ('Team scores', 320, 15, 120, 16),
    ('Race times', 320, 30, 146, 42),
    ('Speedometer', 320, 311, 100, 27),
    ('FPS', 601, 13, 72, 24),
    ('Netgraph', 614, 450, 48, 48),
    ('Flag carrier', 320, 46, 88, 75),
    ('Killfeed', 104, 30, 188, 46),
    ('Chat', 156, 390, 302, 74),
    ('Spectator name', 320, 104, 194, 20),
    ('Voting', 136, 109, 248, 50),
    ('Round notices', 320, 87, 178, 34),
    ('Crosshair', 320, 240, 40, 40),
    ('Reload and empty', 320, 305, 104, 62),
    ('Target name', 320, 286, 152, 22),
    ('Awards', 320, 102, 146, 38),
    ('Accuracy window', 553, 240, 154, 180),
    ('Incoming damage', 16, 240, 32, 126),
    ('Armor', 474, 458, 72, 42),
    ('Alive left', 283, 19, 46, 26),
    ('Alive right', 357, 19, 46, 26),
    ('Damage popup', 375, 427, 46, 20),
    ('Heal popup', 425, 427, 46, 20),
]

def ova_layout(cfg, mode):
    key='cg_hud'+mode
    slot=cfg.get('cg_hudProfile','1')
    main,extra=cfg.get(key+'Layout'), cfg.get(key+'Extra')
    if not main:
        main,extra=cfg.get('cg_hudLayout'+slot),cfg.get('cg_hudExtra'+slot)
    rows=[]
    for s,group in ((main,PLACEMENT[:16]),(extra,PLACEMENT[16:])):
        legacy=s[:2] in ('v1','v2')
        size=9 if legacy else 15
        counts=(len(group),9,7,6) if group[0][0]=='Crosshair' else (len(group)+(s[1:2]=='2'),)
        if s and (not re.fullmatch(r'v[1-4][0-9a-fA-F]+',s) or len(s)-2 not in {size*n for n in counts}):
            raise ValueError('Unsupported HUD layout')
        for i,(name,x,y,w,h) in enumerate(group):
            rec=s[2+size*i:2+size*(i+1)] or ('2801e0647ffffff' if name in ('Accuracy window','Incoming damage') else '2801e064fffffff')
            a,b=int(rec[:3],16),int(rec[3:6],16)
            flags=int(rec[8],16)
            rows.append(dict(name=name,x=x+(a&2047)-640,y=y+(b&1023)-480,w=w,h=h,
                align=(a&2048,b&1024),scale=int(rec[6:8],16),
                visible=bool(flags if legacy else flags&8),alpha=7 if legacy else flags&7,
                tint=rec[9:] or 'ffffff'))
    # Old HUDs attached both deltas to Health. Migrate their offsets once.
    if len(extra) < 2 + len(PLACEMENT[16:]) * (9 if extra[:2] in ('v1','v2') else 15):
        hp=rows[0]
        for row in rows[-2:]:
            row.update(x=row['x']+hp['x']-398,y=row['y']+hp['y']-458,scale=hp['scale'],visible=hp['visible'],alpha=hp['alpha'])
    def save():
        values=[]
        for (_,x,y,_,_),r in zip(PLACEMENT,rows):
            dx,dy=round(r['x']-x),round(r['y']-y)
            if abs(dx)>640 or abs(dy)>480:raise ValueError('Position outside the HUD')
            a,b=r['align']
            values.append('%03x%03x%02x%x%s'%(640+dx+a,480+dy+b,r['scale'],r['alpha']+8*r['visible'],r['tint']))
        return {key+'Layout':'v4'+''.join(values[:16]),key+'Extra':'v4'+''.join(values[16:])}
    return rows,save

# HUD presets are data only. OVA copies a validated snapshot to its native
# Match/Race cvars. OQ follows the loadMenu list used by the game editor.
HUD_STEM=r'[A-Za-z0-9_-]{1,46}'
HUD_LOCAL=re.compile(r'hud/'+HUD_STEM+r'\.(?:txt|menu)',re.I)
HUD_DEFAULT='ui/qz/oq_hud.txt'
HUD_OPT={kind:{key:(lo/(100 if pct else 1),hi/(100 if pct else 1))
                for _,key,lo,hi,_,pct in group} for kind,group in HUD_OPTIONS.items()}
for key in ('cg_receivedDamage','cg_vampHeal'):
    HUD_OPT[False].update({key:(0,2),key+'X':(0,640),key+'Y':(0,480),key+'Size':(8,40)})

def hud_options(cfg,changes,ova):
    result={}
    for key,(lo,hi) in HUD_OPT[ova].items():
        value=changes.get(key,cfg.get(key))
        if re.fullmatch(r'[-+]?(?:\d+(?:\.\d*)?|\.\d+)',value) and lo<=float(value)<=hi:
            result[key]=value
    if ova:
        for key in ('cg_hudMatchHealth','cg_hudRaceHealth','cg_hudStatOrder'):
            val=changes.get(key,cfg.get(key))
            if (key.endswith('Health') and re.fullmatch('[01][a-fA-F0-9]{22}',val)) or (
                    key.endswith('Order') and sorted(val)==list('0123')):result[key]=val
    return result

def validate_options(raw,ova):
    if not isinstance(raw,dict) or not all(isinstance(v,str) for v in raw.values()) or hud_options(Config([]),raw,ova)!=raw:
        raise ValueError('Invalid HUD settings')
    return raw

def save_ova_hud(path,cfg,changes,layouts):
    import json
    if path.suffix.lower()!='.ovahud':raise ValueError('Use .ovahud')
    data={'format':'OVA-HUD-1','options':hud_options(cfg,changes,True),
          'layouts':{k:v for _,save in layouts.values() for k,v in save().items()}}
    atomic(path,(json.dumps(data,indent=2)+'\n').encode())

def load_ova_hud(path):
    import json
    obj=json.loads(read_hud(path,32768))
    if not isinstance(obj,dict) or obj.get('format')!='OVA-HUD-1':raise ValueError('Invalid OVA HUD')
    records=obj.get('layouts')
    modes=('Match','Race')
    if not isinstance(records,dict) or set(records)!={'cg_hud'+m+s for m in modes for s in ('Layout','Extra')}:
        raise ValueError('Incomplete HUD')
    for k,v in records.items():
        count=16 if k.endswith('Layout') else len(PLACEMENT)-16
        if not isinstance(v,str) or not re.fullmatch('v4[0-9a-fA-F]{%d}'%(count*15),v):raise ValueError('Invalid HUD layout')
        for i in range(2,len(v),15):
            a,b=int(v[i:i+3],16),int(v[i+3:i+6],16)
            if (a&2047)>1280 or b>1984 or (b&1023)>960 or not 1<=int(v[i+6:i+8],16)<=200:
                raise ValueError('Invalid HUD geometry')
    return {m:ova_layout(records,m) for m in modes},validate_options(obj.get('options'),True)

def read_hud(path,limit=512000):
    if path.resolve()!=path.absolute() or not path.is_file() or not 0<path.stat().st_size<=limit:
        raise ValueError('Missing or invalid HUD: '+path.name)
    value=path.read_text(encoding='utf-8-sig')
    if '\0' in value:raise ValueError('Invalid HUD')
    return value

def oq_references(text):
    # Resolve only game-local data files. Never follow arbitrary paths in a HUD.
    raw=re.sub(r'(?s)/\*.*?\*/|//[^\n]*',' ',text)
    if not re.fullmatch(r'(?is)\s*\{?\s*loadMenu\s*\{[^{}]*\}\s*\}?\s*',raw) or raw.count('{')!=raw.count('}'):
        raise ValueError('Invalid loadMenu list')
    words=re.search(r'(?is)loadMenu\s*\{([^{}]*)\}',raw)[1].split()
    names=[w.strip('"') for w in words]
    if not 1<=len(names)<=16 or any(not re.fullmatch(r'(?i)(?:hud/|ui/(?:qz/)?)?'+HUD_STEM+r'\.menu',s) for s in names):
        raise ValueError('Invalid HUD reference')
    return names

def oq_documents(source,game,assets):
    import json
    source=Path(source)
    text=read_hud(source,32768) if source.suffix.lower()=='.txt' else None
    options={}
    if text is not None:
        match=re.search(r'(?m)^// OQ-HUD-1 ([^\r\n]+)',text)
        if match:options=validate_options(json.loads(match[1]),False)
    files={source:text} if text is not None else {}
    contents=[]
    if text is None and source.suffix.lower()!='.menu':raise ValueError('Select .txt or .menu')
    for ref in oq_references(text) if text is not None else [source.name]:
        if ref.lower().startswith('ui/') and ref.lower() in assets.index:
            doc=assets.data(ref.lower()).decode('utf-8-sig')
        else:
            child=source.parent/Path(ref).name
            if source.parent.resolve()!=(game/'hud').resolve() and ref.lower().startswith('hud/') and (source.parent/ref).is_file():
                child=source.parent/ref
            if text is not None and source.parent.resolve()==(game/'hud').resolve() and '/' in ref:
                child=game/ref
            doc=read_hud(child)
            files[child]=doc
        if not re.search(r'(?i)\bmenuDef\s*\{',doc) or doc.count('{')!=doc.count('}'):
            raise ValueError('Invalid HUD menu: '+ref)
        if re.search(r'(?im)^\s*#\s*include\s+(?!["<]ui/menudef\.h[">])|\b(?:exec|execnow|openurl|playcinematic)\b',doc):
            raise ValueError('Unsupported HUD script')
        contents.append(doc)
    if sum(map(len,contents))>512000:raise ValueError('HUD too large')
    return contents,options,files

def oq_write_hud(target,docs,options):
    import json
    if target.suffix!='.txt' or not re.fullmatch(HUD_STEM,target.stem) or (len(docs)>1 and len(target.stem)>43):
        raise ValueError('HUD name: A-Z, 0-9, _ or -')
    pairs=[]
    for i,doc in enumerate(docs):
        name=target.stem+('_'+str(i+1) if i else '')+'.menu'
        pairs.append((target.with_name(name),doc.encode('utf8')))
    listing='{\n    loadMenu {\n'+''.join('        "hud/'+p.name+'"\n' for p,_ in pairs)+'    }\n}\n'
    listing+='// OQ-HUD-1 '+json.dumps(options,separators=(',',':'))+'\n'
    pairs.append((target,listing.encode('utf8')))
    # The list is the commit point. Never replace an unrelated sibling menu.
    previous={p:read_local(p) for p,_ in pairs}
    owned=set(oq_references(previous[target].decode('utf-8-sig'))) if previous[target] is not None else set()
    for p,_ in pairs[:-1]:
        if previous[p] is not None and 'hud/'+p.name not in owned:raise ValueError('Choose a new HUD name')
    written=[]
    try:
        for p,data in pairs:
            if read_local(p)!=previous[p]:raise ValueError('HUD changed on disk')
            atomic(p,data)
            written.append(p)
    except Exception:
        for p in reversed(written):
            if previous[p] is not None:atomic(p,previous[p])
            else:p.unlink(missing_ok=True)
        raise

def oq_missing_hud(game,cfg):
    src=cfg.get('cg_hudFiles')
    if not HUD_LOCAL.fullmatch(src) or not src.lower().endswith('.txt'):return False
    try:
        refs=oq_references(read_hud(game/src,32768))
        return any(not (game/ref).is_file() for ref in refs if ref.lower().startswith('hud/'))
    except (OSError,ValueError):
        return not (game/src).is_file()


ITEM=re.compile(r'(?is)\bitemDef\s*\{[^{}]*\}')
def oq_layout(cfg,assets,game,source=None):
    src=cfg.get('cg_hudFiles','ui/hud.txt')
    if source is not None or HUD_LOCAL.fullmatch(src):
        docs,options,watched=oq_documents(source or game/src,game,assets)
    elif src.lower() in ('','ui/hud.txt',HUD_DEFAULT):
        docs,options,watched=[assets.data('ui/qz/oq_hud.menu').decode()],{},{}
    else:
        raise ValueError('Custom HUD. Use the in-game editor to preserve its scripts.')
    content='\n'.join(docs)
    rows=[]
    for item in ITEM.findall(content):
        def field(k,default=''):
            m=re.search(r'(?im)^\s*'+k+r'[ \t]+([^\r\n]+)',item)
            return m[1].strip() if m else default
        x,y,w,h=map(float,field('rect').split())
        rows.append(dict(name=field('name').strip('"'),x=x+w/2,y=y+h/2,w=w,h=h,
                         visible=field('visible','1')!='0',scale=100,font=float(field('textscale','1')),
                         anchor=int(field('widescreen','0')),color=field('forecolor','1 1 1 1'),style=int(field('textstyle','0'))))
    if not rows or len(rows)>512:raise ValueError('Invalid HUD elements')
    for r in rows:
        rgba=r['color'].split()
        if (len(rgba)!=4 or any(not math.isfinite(float(c)) for c in rgba)
            or any(not -65536<=r[k]<=65536 for k in ('x','y','w','h','font'))):
            raise ValueError('Invalid HUD geometry')
    # Popup positions live in cvars, outside the scripted HUD menu.
    original=[(r['x'],r['y'],r['visible'],r['scale'],r['w'],r['h'],r['font'],r['anchor'],r['color'],r['style']) for r in rows]
    for key,label,x in [('cg_receivedDamage','Damage popup',273),('cg_vampHeal','Heal popup',336)]:
        def coord(suffix,default,low,high):
            try:return max(low,min(high,round(float(options.get(key+suffix,cfg.get(key+suffix,str(default))) if source else cfg.get(key+suffix,str(default))))))
            except (ValueError,OverflowError):return default
        rows.append(dict(name=label,x=coord('X',x,0,640),y=coord('Y',395,0,480),w=54,h=22,
                         visible=bool(coord('',1,0,1)),scale=coord('Size',20,8,40)*5,popup=key))
    popup_initial=[(r['x'],r['y'],r['scale'],r['visible']) for r in rows[-2:]]
    def save(target=None,settings=None):
        for path,original_text in watched.items():
            if read_hud(path)!=original_text:raise ValueError('HUD changed on disk')
        edits={}
        for r,before in zip(rows[-2:],popup_initial):
            if target or (r['x'],r['y'],r['scale'],r['visible'])!=before:
                key=r['popup']
                edits.update({key:str(int(r['visible'])),key+'X':str(round(r['x'])),key+'Y':str(round(r['y'])),
                              key+'Size':str(max(8,min(40,round(r['scale']/5))))})
        unchanged=original==[(r['x'],r['y'],r['visible'],r['scale'],r['w'],r['h'],r['font'],r['anchor'],r['color'],r['style']) for r in rows[:-2]]
        if unchanged and target is None:
            if source is None:return edits
            if source.parent==game/'hud' and source.suffix.lower()=='.txt' and HUD_LOCAL.fullmatch('hud/'+source.name):
                edits['cg_hudFiles']='hud/'+source.name
                return edits
        it=iter(rows)
        def update(m):
            r=next(it)
            factor=r['scale']/100
            w,h=r['w']*factor,r['h']*factor
            fields={'rect':' '.join('%g'%v for v in (r['x']-w/2,r['y']-h/2,w,h)),
                    'visible':str(int(r['visible'])),'textscale':'%g'%(factor*r['font']),'widescreen':str(r['anchor']),
                    'forecolor':r['color'],'textstyle':str(r['style'])}
            text=m[0]
            for k,v in fields.items():
                if k!='rect' and not re.search(r'(?im)^\s*'+k+r'\s',text):
                    text=text[:-1]+'    '+k+' '+v+'\n    }'
                    continue
                text=re.sub(r'(?im)^([ \t]*'+k+r')[ \t]+[^\r\n]+',lambda match:match[1]+' '+v,text)
            return text
        # Preserve untouched menu documents and unsupported attributes verbatim.
        modified=docs if unchanged else [ITEM.sub(update,doc) for doc in docs]
        output=target or game/'hud'/('desktop_'+str(time.time_ns())+'.txt')
        oq_write_hud(output,modified,hud_options(cfg,{**(settings or {}),**edits},False))
        edits['cg_hudFiles']='hud/'+output.name
        return edits
    save.files=watched
    save.options=options if source is not None else {}
    return rows,save

def number(raw,maximum):
    try:return max(0,min(maximum,int(raw)))
    except (ValueError,TypeError):return 0


def palette_rgb(token):
    import colorsys
    value=token.lower()
    if re.fullmatch(r'#[0-9a-f]{6}',value):return value
    if value in ('white','7'):return '#ffffff'
    if value in ('silver','grey','black'):return {'silver':'#bfbfbf','grey':'#808080','black':'#000000'}[value]
    hues=dict(zip('green red blue yellow cyan pink orange lime turquoise sky azure indigo violet purple rose scarlet amber gold chartreuse mint'.split(),
                  (125,0,230,60,180,300,20,90,165,200,210,255,275,285,330,350,40,50,75,150)))
    hues.update({'2':125,'4':0,'1':230,'6':60,'3':180,'5':300})
    hue=int(value[1:]) if re.fullmatch(r'h[0-9]{1,3}',value) else hues.get(value)
    if hue is None:return '#ffffff'
    return '#%02x%02x%02x'%tuple(round(255*v) for v in colorsys.hsv_to_rgb(hue/360,1,1))

def read_rgb(raw,fallback):
    if re.fullmatch(r'#[0-9a-fA-F]{6}',raw):return raw
    try:
        value=int(raw,0)&0xffffffff
        if len(raw)==10 or value>0xffffff:value>>=8
        return '#%06x'%value
    except ValueError:return fallback


LOCAL_TEXT={
    'Save HUD as...':['HUD speichern als…','Enregistrer le HUD…','Salva HUD come…','Guardar HUD como…'],
    'Load HUD...':['HUD laden…','Charger un HUD…','Carica HUD…','Cargar HUD…'],
    'HUD unavailable. Showing the default.':['HUD fehlt. Standardansicht aktiv.','HUD absent. Affichage par défaut.','HUD assente. Vista predefinita.','Falta el HUD. Vista predeterminada.'],
    'Replace current HUD edits?':['Aktuelle HUD-Änderungen ersetzen?','Remplacer les modifications du HUD ?','Sostituire le modifiche HUD?','¿Reemplazar los cambios del HUD?'],
    'Press Save to apply':['Mit Speichern übernehmen','Enregistrer pour appliquer','Salva per applicare','Guarda para aplicar'],
    'Write a named HUD without changing the game.':['HUD als Datei speichern. Die aktive Ansicht bleibt erhalten.','Enregistrer le HUD sans modifier le jeu.','Salva un HUD senza modificare il gioco.','Guarda el HUD sin cambiar el juego.'],
    'Preview a saved HUD. Save applies it in the game.':['HUD als Vorschau laden. Erst Speichern übernimmt es ins Spiel.','Prévisualiser un HUD. Enregistrer pour l’appliquer.','Mostra l’HUD. Salva per applicarlo.','Vista previa del HUD. Guarda para aplicarlo.'],
    "Global crosshair": ["Globales Fadenkreuz", "Viseur global", "Mirino globale", "Mira global"],
    "Read-only crosshair from the Crosshair editor. No script is needed.": ["Aus dem Fadenkreuz-Editor. Das Spiel wendet diesen Wert direkt an.", "Viseur de l\u2019\u00e9diteur, appliqu\u00e9 directement.", "Mirino applicato automaticamente.", "Mira aplicada directamente."],

    "Mouse": ["Maus", "Souris", "Mouse", "Rat\u00f3n"],
    "Select a row, insert a command and type its value.": ["Zeile anklicken, Befehl ausw\u00e4hlen und markierten Wert eingeben.", "Choisis une ligne, une commande et sa valeur.", "Scegli riga, comando e valore.", "Elige la fila, el comando y el valor."],

    "Only your in-game name changes.": ["Nur der Name im Spiel wird angepasst.", "Seul le nom dans le jeu change.", "Cambia solo il nome nel gioco.", "Solo cambia tu nombre en el juego."],
    "Use Steam name": ["Steam-Namen verwenden", "Nom Steam", "Usa nome Steam", "Usar nombre de Steam"],
    "Chat binds": ["Chat-Tasten", "Raccourcis de chat", "Tasti chat", "Teclas de chat"],
    "Select text to colour it.": ["Text markieren und Farbe w\u00e4hlen.", "S\u00e9lectionne le texte et une couleur.", "Seleziona il testo e un colore.", "Selecciona texto y color."],
    "Choose key": ["Taste w\u00e4hlen", "Choisir la touche", "Scegli tasto", "Elegir tecla"],
    "Team only": ["Nur Team", "\u00c9quipe", "Solo squadra", "Solo equipo"],
    "New": ["Neu", "Nouveau", "Nuovo", "Nuevo"],
    "Insert": ["Einf\u00fcgen", "Ins\u00e9rer", "Inserisci", "Insertar"],
    "Clear style": ["Farben entfernen", "Sans couleur", "Togli colori", "Quitar colores"],
    "Search": ["Suche", "Recherche", "Cerca", "Buscar"],
    "Check message and length.": ["Text und L\u00e4nge pr\u00fcfen.", "V\u00e9rifie le texte et la longueur.", "Controlla il testo e la lunghezza.", "Revisa el texto y la longitud."],
    "Apply each message, then save in Input.": ["Jeden Spruch \u00fcbernehmen und danach in Eingabe speichern.", "Applique puis enregistre dans les commandes.", "Applica e poi salva nei comandi.", "Aplica y guarda en los controles."],

    "Weapon CFG": ["Waffen-CFG", "CFG par arme", "CFG armi", "CFG por arma"],
    "Common": ["Alle Waffen", "Commun", "Comune", "Com\u00fan"],
    "Default": ["Standard", "Par d\u00e9faut", "Predefinito", "Predeterminado"],
    "Run your console settings on each weapon change.": ["Befehle beim Waffenwechsel ausf\u00fchren. Leeren zum Entfernen.", "Commandes au changement d\u2019arme.", "Comandi al cambio arma.", "Comandos al cambiar de arma."],
    "Common runs first, then the weapon command.": ["Zuerst gilt die Zeile f\u00fcr alle Waffen, danach die der gew\u00e4hlten Waffe.", "La commande commune passe avant celle de l\u2019arme.", "Prima il comando comune, poi quello dell\u2019arma.", "Primero el comando com\u00fan, luego el del arma."],
    "Example   sensitivity 3; cg_fov 105     /     exec rail.cfg": ["Beispiel   sensitivity 3; cg_fov 105     /     exec rail.cfg", "Exemple   sensitivity 3; cg_fov 105     /     exec rail.cfg", "Esempio   sensitivity 3; cg_fov 105     /     exec rail.cfg", "Ejemplo   sensitivity 3; cg_fov 105     /     exec rail.cfg"],

    "Mouse acceleration": ["Mausbeschleunigung", "Acc\u00e9l\u00e9ration souris", "Accelerazione mouse", "Aceleraci\u00f3n del rat\u00f3n"],
    "Accel power": ["Accel Power", "Puissance", "Potenza", "Potencia"],
    "Accel offset": ["Accel Offset", "Seuil", "Soglia", "Umbral"],
    "Accel stop": ["Accel Stop (Limit)", "Limite", "Limite", "L\u00edmite"],
    "Mouse CPI": ["Maus-CPI", "CPI souris", "CPI mouse", "CPI del rat\u00f3n"],
    "Legacy axis mode": ["Alter Achsenmodus", "Ancien mode par axe", "Modalit\u00e0 per asse", "Modo por eje"],
    "Legacy mode uses acceleration as the exponent. Power and cap apply to the default mode.": ["Der alte Modus nutzt die Beschleunigung als Exponent. Power und Limit gelten im Standardmodus.", "Ancien mode par axe. Puissance et limite en mode standard.", "Potenza e limite solo in modalit\u00e0 normale.", "Potencia y l\u00edmite solo en modo normal."],
    "Off sets cl_mouseAccel to zero. Power, offset and cap are kept.": ["Aus setzt cl_mouseAccel auf 0. Power, Offset und Limit bleiben gespeichert.", "D\u00e9sactiver conserve puissance, seuil et limite.", "Disattivando restano potenza, soglia e limite.", "Al desactivar se conservan potencia, umbral y l\u00edmite."],
    "2 gives a linear increase in sensitivity.": ["Mit 2 steigt die Empfindlichkeit linear.", "2 donne une hausse lin\u00e9aire.", "2 aumenta la sensibilit\u00e0 in modo lineare.", "2 da un aumento lineal."],
    "Mouse speed where acceleration starts.": ["Ab dieser Mausgeschwindigkeit setzt die Beschleunigung ein.", "Vitesse de d\u00e9but de l\u2019acc\u00e9l\u00e9ration.", "Velocit\u00e0 iniziale di accelerazione.", "Velocidad a la que empieza la aceleraci\u00f3n."],
    "Maximum sensitivity after acceleration. 0 removes the limit.": ["Maximale Empfindlichkeit mit Beschleunigung. 0 hebt das Limit auf.", "Sensibilit\u00e9 maximale. 0 sans limite.", "Sensibilit\u00e0 massima. 0 senza limite.", "Sensibilidad m\u00e1xima. 0 sin l\u00edmite."],

    "Demos": ["Demos", "D\u00e9mos", "Demo", "Demos"],
    "Recording": ["Aufnahme", "Enregistrement", "Registrazione", "Grabaci\u00f3n"],
    "Recordings": ["Aufnahmen", "Enregistrements", "Registrazioni", "Grabaciones"],
    "Date": ["Datum", "Date", "Data", "Fecha"],
    "Refresh": ["Neu laden", "Actualiser", "Aggiorna", "Actualizar"],
    "Refresh recordings": ["Liste der Aufnahmen neu laden", "Actualiser les enregistrements", "Aggiorna registrazioni", "Actualizar grabaciones"],
    "Demo folder": ["Demo-Ordner", "Dossier des d\u00e9mos", "Cartella demo", "Carpeta de demos"],
    "Open the demo folder": ["Aufnahmeordner \u00f6ffnen", "Ouvrir le dossier des d\u00e9mos", "Apri cartella demo", "Abrir carpeta de demos"],
    "Import and play": ["Importieren und abspielen", "Importer et lire", "Importa e riproduci", "Importar y reproducir"],
    "Copy a recording into your profile and play it": ["Aufnahme ins Profil kopieren und abspielen", "Copier et lire dans le profil", "Copia nel profilo e riproduci", "Copiar al perfil y reproducir"],
    "Play demo": ["Aufnahme abspielen", "Lire la d\u00e9mo", "Riproduci demo", "Reproducir demo"],
    "Play the selected recording": ["Gew\u00e4hlte Aufnahme abspielen", "Lire la s\u00e9lection", "Riproduci selezione", "Reproducir selecci\u00f3n"],
    "Return to launcher": ["Zur\u00fcck zum Launcher", "Retour au lanceur", "Torna al launcher", "Volver al lanzador"],
    "No recordings found": ["Keine Aufnahmen gefunden", "Aucun enregistrement", "Nessuna registrazione", "No hay grabaciones"],
    "Cannot open recording": ["Aufnahme kann nicht ge\u00f6ffnet werden", "Lecture impossible", "Impossibile aprire", "No se puede abrir"],

    "Undo": ["Zur\u00fcck", "Annuler", "Annulla", "Deshacer"],
    "Reset all": ["Alles zur\u00fcck", "Tout annuler", "Ripristina", "Restablecer todo"],
    "Height": ["H\u00f6he", "Hauteur", "Altezza", "Alto"],
    "Text style": ["Textstil", "Style", "Stile", "Estilo"],

    "HUD options": ["HUD-Optionen", "Options HUD", "Opzioni HUD", "Opciones HUD"],
    "Health colours": ["LP-Farben", "Couleurs PV", "Colori salute", "Colores de salud"],
    "Drag stats": ["Statusgruppe bewegen", "D\u00e9placer le groupe", "Sposta gruppo", "Mover grupo"],
    "Snap to centre": ["Mitte einrasten", "Aligner au centre", "Centra", "Centrar"],
    "Opacity (%)": ["Deckkraft (%)", "Opacit\u00e9 (%)", "Opacit\u00e0 (%)", "Opacidad (%)"],
    "Low HP": ["Wenig LP", "PV bas", "Salute bassa", "Vida baja"],
    "Medium HP": ["Mittlere LP", "PV moyens", "Salute media", "Vida media"],
    "Apply": ["Anwenden", "Appliquer", "Applica", "Aplicar"],
    "Compact": ["Kompakt", "Compact", "Compatto", "Compacto"],

    "Preview background": ["Hintergrund der Vorschau", "Fond de l'aper\u00e7u", "Sfondo anteprima", "Fondo de vista previa"],
    "Rotate a local weapon. This preview does not change your loadout.": ["Lokale Waffen drehen, ohne die Auswahl zu ver\u00e4ndern.", "Observer les armes sans les changer.", "Ruota le armi senza modificarle.", "Gira las armas sin cambiarlas."],

    "Input": ["Eingabe", "Entrees", "Comandi", "Controles"],
    "Movement": ["Bewegung", "Mouvement", "Movimento", "Movimiento"],
    "Match": ["Spiel", "Partie", "Partita", "Partida"],
    "Bind": ["Binden", "Lier", "Assegna", "Asignar"],
    "Clear": ["Entfernen", "Effacer", "Rimuovi", "Borrar"],
    "Action": ["Aktion", "Action", "Azione", "Accion"],
    "Key 1": ["Taste 1", "Touche 1", "Tasto 1", "Tecla 1"],
    "Key 2": ["Taste 2", "Touche 2", "Tasto 2", "Tecla 2"],
    "Command": ["Befehl", "Commande", "Comando", "Comando"],
    "Sensitivity": ["Empfindlichkeit", "Sensibilite", "Sensibilita", "Sensibilidad"],
    "Acceleration": ["Beschleunigung", "Acceleration", "Accelerazione", "Aceleracion"],
    "Save profile": ["Profil speichern", "Enregistrer le profil", "Salva profilo", "Guardar perfil"],
    "Load profile": ["Profil laden", "Charger le profil", "Carica profilo", "Cargar perfil"],
    "Backup": ["Sicherung", "Sauvegarde", "Backup", "Copia"],
    "Double-click to assign a key": ["Doppelklick zum Belegen einer Taste", "Double-clic pour affecter", "Doppio clic per assegnare", "Doble clic para asignar"],
    "Press a key or mouse button. Esc cancels.": ["Taste oder Maustaste dr\u00fccken. Esc bricht ab.", "Appuie sur une touche. Echap annule.", "Premi un tasto. Esc annulla.", "Pulsa una tecla. Esc cancela."],
    "Replace your settings and autoexec? Only load your own profiles. A backup will be saved.": ["Einstellungen und Autoexec ersetzen? Lade nur eigene Profile. Der bisherige Stand wird gesichert.", "Remplacer tes reglages et autoexec ? Charge uniquement tes propres profils. Une copie sera creee.", "Sostituire le impostazioni e autoexec? Carica solo i tuoi profili. Verranno salvate le impostazioni precedenti.", "Reemplazar ajustes y autoexec? Usa solo tus perfiles. Se creara una copia."],

    "Fullbright": ["Fullbright", "Pleine luminosite", "Luminosita piena", "Brillo total"],
    "Dark 2-tone": ["Zweifarbig dunkel", "Bicolore sombre", "Bicolore scuro", "Dos tonos oscuros"],
    "Bright 2-tone": ["Zweifarbig hell", "Bicolore clair", "Bicolore chiaro", "Dos tonos claros"],
    "Two-tone": ["Zweifarbig", "Bicolore", "Bicolore", "Dos tonos"],
    "Original": ["Original", "Original", "Originale", "Original"],
    "Textured bright": ["Hell mit Textur", "Texture claire", "Chiaro con texture", "Brillante con textura"],
    "Head": ["Kopf", "Tete", "Testa", "Cabeza"],
    "Torso": ["Rumpf", "Torse", "Busto", "Torso"],
    "Legs": ["Beine", "Jambes", "Gambe", "Piernas"],
    "Player color": ["Spielerfarbe", "Couleur du joueur", "Colore giocatore", "Color de jugador"],

    "Crosshair color": ["Fadenkreuzfarbe", "Couleur du viseur", "Colore del mirino", "Color de la mira"],
    "Choose the crosshair color.": ["Farbe der Linien und des Punkts ausw\u00e4hlen.", "Choisis la couleur du viseur.", "Scegli il colore del mirino.", "Elige el color de la mira."],
    "Choose the outline color.": ["Randfarbe w\u00e4hlen und den Rand einschalten.", "Choisis la couleur du contour et active-le.", "Scegli e attiva il bordo.", "Elige y activa el borde."],

    "Save changes before closing?": ["Änderungen vor dem Schliessen speichern?", "Enregistrer avant de fermer ?", "Salvare prima di chiudere?", "¿Guardar antes de cerrar?"],
    "Close the preview and return to the launcher.": ["Schliesst die Vorschau und kehrt zum Launcher zurück.", "Ferme l’aperçu et revient au lanceur.", "Chiude l’anteprima e torna al launcher.", "Cierra la vista previa y vuelve al lanzador."],
    "Close this editor. You can save pending changes before leaving.": ["Schliesst den Editor. Offene Änderungen kannst du vorher speichern.", "Ferme l’éditeur et propose de sauvegarder les changements.", "Chiude l’editor e consente di salvare le modifiche.", "Cierra el editor y permite guardar los cambios pendientes."],
    "PERSONALISE": ["ANPASSEN", "PERSONNALISER", "PERSONALIZZA", "PERSONALIZAR"],
    "WEAPON": ["WAFFE", "ARME", "ARMA", "ARMA"],
    "Enabled": ["Aktiviert", "Activé", "Attivo", "Activado"],
    "Source": ["Quelle", "Source", "Origine", "Origen"],
    "Pixel scale": ["Pixelskalierung", "Échelle en pixels", "Scala pixel", "Escala en píxeles"],
    "Fill color": ["Füllfarbe", "Remplissage", "Colore interno", "Relleno"],
    "Fill opacity": ["Deckkraft", "Opacité", "Opacità", "Opacidad"],
    "Outline color": ["Randfarbe", "Couleur du contour", "Colore bordo", "Color del borde"],
    "Opacity": ["Deckkraft", "Opacité", "Opacità", "Opacidad"],
    "Width": ["Breite", "Largeur", "Larghezza", "Ancho"],
    "Center dot": ["Mittelpunkt", "Point central", "Punto centrale", "Punto central"],
    "Size": ["Grösse", "Taille", "Dimensioni", "Tamaño"],
    "T shape": ["T-Form", "Forme en T", "Forma a T", "Forma de T"],
    "Length": ["Länge", "Longueur", "Lunghezza", "Longitud"],
    "Thickness": ["Dicke", "Épaisseur", "Spessore", "Grosor"],
    "Gap": ["Lücke", "Écart", "Spazio", "Hueco"],
    "On": ["Ein", "Oui", "Sì", "Sí"],
    "Local PNG": ["Eigenes PNG", "PNG local", "PNG locale", "PNG local"],
    "Pixel cross": ["Pixelkreuz", "Croix en pixels", "Croce a pixel", "Cruz de píxeles"],
    "White = fill     Red = frame     Transparent = empty": ["Weiss = Fläche     Rot = Rand     Transparent = leer", "Blanc = fond     Rouge = contour     Transparent = vide", "Bianco = interno     Rosso = bordo     Trasparente = vuoto", "Blanco = relleno     Rojo = borde     Transparente = vacío"],
    "28 x 28 grid  /  PNG  /  Local profile only": ["28 × 28 Pixel  /  PNG  /  Nur im lokalen Profil", "28 × 28 pixels  /  PNG  /  Profil local", "28 × 28 pixel  /  PNG  /  Profilo locale", "28 × 28 píxeles  /  PNG  /  Perfil local"],
    "Weapon override": ["Eigene Einstellung der Waffe", "Réglage de cette arme", "Regola per arma", "Ajuste del arma"],
    "Using global": ["Nutzt globale Einstellung", "Réglage global", "Impostazione globale", "Ajuste global"],
    "Preview unavailable": ["Vorschau nicht verfügbar", "Aperçu indisponible", "Anteprima non disponibile", "Vista previa no disponible"],
    "Example": ["Beispiel", "Exemple", "Esempio", "Ejemplo"],
    "Choose Global for all weapons or edit just one weapon.": ["Global gilt für alle Waffen ohne eigene Einstellung. Wähle eine Waffe für eine Ausnahme.", "Global règle toutes les armes sans réglage particulier. Choisis une arme pour la modifier.", "Globale vale per le armi senza eccezioni. Seleziona un’arma per personalizzarla.", "Global se aplica a las armas sin ajustes propios. Elige un arma para crear una excepción."],
    "Default colour": ["Standardfarbe", "Couleur par défaut", "Colore predefinito", "Color predeterminado"],
    "Keep the original rail colour or follow the team or enemy model colour.": ["Setzt die eigene Rail-Farbe zurück. Bei Team und Gegnern wird die Modellfarbe übernommen.", "Rétablit la couleur du rail ou reprend celle du modèle allié ou adverse.", "Ripristina il colore del rail o eredita quello del modello alleato o nemico.", "Restaura el color del rail o usa el del modelo aliado o enemigo."],
    "PLAYER": ["SPIELER", "JOUEUR", "GIOCATORE", "JUGADOR"],
    "WEAPONS": ["WAFFEN", "ARMES", "ARMI", "ARMAS"],
    "Player": ["Spieler", "Joueur", "Giocatore", "Jugador"],
    "Weapons": ["Waffen", "Armes", "Armi", "Armas"],
    "Name": ["Spielername", "Pseudo", "Nome", "Nombre"],
    "Preview": ["Vorschau", "Aperçu", "Anteprima", "Vista previa"],
    "Crosshair": ["Fadenkreuz", "Viseur", "Mirino", "Mira"],
    "Apply to": ["Bearbeiten", "Modifier", "Modifica", "Editar"],
    "My player": ["Mein Spieler", "Mon joueur", "Il mio giocatore", "Mi jugador"],
    "Teammates": ["Team", "Équipe", "Squadra", "Equipo"],
    "Enemies": ["Gegner", "Adversaires", "Avversari", "Enemigos"],
    "Model": ["Modell", "Modèle", "Modello", "Modelo"],
    "Skin": ["Skin", "Apparence", "Skin", "Aspecto"],
    "Player outline": ["Spielerumriss", "Contour du joueur", "Bordo giocatore", "Contorno del jugador"],
    "Weapon outline": ["Waffenumriss", "Contour de l’arme", "Bordo arma", "Contorno del arma"],
    "Dark edge": ["Dunkler Rand", "Bord sombre", "Bordo scuro", "Borde oscuro"],
    "Weapon colour": ["Waffenfarbe", "Couleur de l’arme", "Colore arma", "Color del arma"],
    "Rail colour": ["Railgun-Farbe", "Couleur du rail", "Colore Railgun", "Color del rail"],
    "Override": ["Erzwingen", "Forcer", "Forza", "Forzar"],
    "Inherit": ["Übernehmen", "Hériter", "Eredita", "Heredar"],
    "Weapon": ["Waffe", "Arme", "Arma", "Arma"],
    "Sound": ["Sound", "Son", "Suono", "Sonido"],
    "Play sound": ["Sound abspielen", "Écouter", "Ascolta", "Escuchar"],
    "Stop": ["Stopp", "Arrêter", "Ferma", "Parar"],
    "Model to all": ["Modell für alle", "Modèle pour tous", "Modello per tutti", "Modelo a todas"],
    "Sound to all": ["Sound für alle", "Son pour tous", "Suono per tutti", "Sonido a todas"],
    "Rotate": ["Drehen", "Rotation", "Ruota", "Girar"],
    "Save": ["Speichern", "Enregistrer", "Salva", "Guardar"],
    "Close": ["Schliessen", "Fermer", "Chiudi", "Cerrar"],
    "Cancel": ["Abbrechen", "Annuler", "Annulla", "Cancelar"],
    "Saved": ["Gespeichert", "Enregistré", "Salvato", "Guardado"],
    "Unsaved changes": ["Nicht gespeichert", "Modifications en attente", "Modifiche non salvate", "Cambios sin guardar"],
    "Sound unavailable": ["Sound nicht verfügbar", "Son indisponible", "Audio non disponibile", "Sonido no disponible"],
    "Model preview": ["Modellvorschau", "Aperçu du modèle", "Anteprima modello", "Vista previa del modelo"],
    "Drag to turn": ["Ziehen zum Drehen", "Glisser pour pivoter", "Trascina per ruotare", "Arrastra para girar"],
    "Some shader layers not shown": ["Einzelne Effekte fehlen", "Certains effets sont absents", "Alcuni effetti non visibili", "Faltan algunos efectos"],
    "Auto    /    Model chosen by the game": ["Auto    /    Das Spiel bestimmt das Modell", "Auto    /    Modèle choisi par le jeu", "Auto    /    Modello scelto dal gioco", "Auto    /    El juego elige el modelo"],
    "Choose a local model to inspect its appearance.": ["Wähle ein Modell für die Vorschau.", "Choisis un modèle à prévisualiser.", "Scegli un modello da vedere.", "Elige un modelo para verlo."],
    "Off": ["Aus", "Aucun", "No", "No"],
    "Thin": ["Dünn", "Fin", "Sottile", "Fino"],
    "Medium": ["Mittel", "Moyen", "Medio", "Medio"],
    "Thick": ["Dick", "Épais", "Spesso", "Grueso"],
    "Each group keeps its own model, skin and two outlines.": ["Hier wählst du, wen du bearbeitest. Modell, Skin und beide Ränder gelten nur für diese Gruppe.", "Choisis le groupe à modifier. Chacun garde son modèle, son apparence et ses deux contours.", "Ogni gruppo conserva modello, skin e i due bordi separatamente.", "Cada grupo guarda su propio modelo, aspecto y ambos contornos."],
    "Select this group to change its model, colours and outlines.": ["Klick auf das Bild, um Modell, Farben und Umrisse dieser Gruppe zu ändern.", "Clique pour régler le modèle, les couleurs et les contours de ce groupe.", "Clicca per cambiare modello, colori e bordi del gruppo.", "Pulsa para cambiar el modelo, los colores y los contornos del grupo."],
    "Only complete models in the active asset set are listed.": ["Wähle ein installiertes Modell. Auto überlässt die Auswahl dem Spiel.", "Choisis un modèle installé ou laisse le jeu décider avec Auto.", "Scegli un modello installato. Auto lascia decidere al gioco.", "Elige un modelo instalado. Auto deja que el juego decida."],
    "Select the installed skin used by this model.": ["Der Skin ändert die Oberfläche des Modells. Die Auswahl hängt vom Modell ab.", "Change l’aspect du modèle. Le choix dépend des fichiers installés.", "La skin cambia l’aspetto del modello. Le opzioni dipendono dal modello.", "El aspecto cambia la textura. Las opciones dependen del modelo."],
    "Select the width separately for the model and weapon.": ["Ein dünner Rand hebt die Silhouette hervor. Spieler und Waffe lassen sich getrennt einstellen.", "Un contour fin détache la silhouette. Règle le joueur et l’arme séparément.", "Un bordo sottile evidenzia la sagoma. Regola arma e giocatore separatamente.", "Un borde fino resalta la silueta. Ajusta por separado el jugador y el arma."],
    "Pick the outline colour. Off retains the colour for later.": ["Farbe für diesen Rand wählen. Bei Aus bleibt die Farbe für später gespeichert.", "Choisis la couleur du contour. Désactiver le contour conserve sa couleur.", "Scegli il colore del bordo. Disattivandolo il colore rimane salvato.", "Elige el color del contorno. Se conserva aunque lo desactives."],
    "Add a dark outer edge to the enabled outline.": ["Ein dunkler Aussenrand trennt die Kontur besser von hellen Wänden.", "Un liseré sombre améliore le contraste sur les murs clairs.", "Un bordo esterno scuro aumenta il contrasto sulle pareti chiare.", "El borde exterior oscuro mejora el contraste en paredes claras."],
    "Choose the rail and effect colour. Only colourable parts change in game.": ["Legt die Farbe der Railgun und zugehöriger Effekte fest. Im Spiel färben sich nur dafür vorgesehene Teile.", "Choisis la couleur du rail et des effets. Seules les parties prévues changent en jeu.", "Scegli il colore del rail e degli effetti. In gioco cambiano solo le parti predisposte.", "Elige el color del rail y sus efectos. En partida solo cambian las partes compatibles."],
    "Tint this group’s weapons. Picking a colour enables the override.": ["Eine Farbe auswählen aktiviert die Waffenfarbe nur für diese Gruppe.", "Choisir une couleur force la teinte des armes de ce groupe uniquement.", "Scegli un colore per forzare la tinta delle armi di questo gruppo.", "El color elegido se aplica a las armas de este grupo solamente."],
    "Follow the team or enemy model colour instead of a separate weapon colour.": ["Die Waffe übernimmt die Modellfarbe des Teams oder der Gegner.", "Utilise la couleur du modèle allié ou adverse pour son arme.", "Usa il colore del modello alleato o nemico per la sua arma.", "El arma adopta el color del modelo aliado o enemigo."],
    "Switch the weapon tint on or off without losing the selected colour.": ["Schalte die Färbung um. Deine Farbauswahl bleibt erhalten.", "Active ou coupe la teinte sans perdre la couleur choisie.", "Attiva o disattiva la tinta senza perdere il colore scelto.", "Activa o desactiva el tinte sin perder el color elegido."],
    "Select a weapon. Settings are saved separately for every weapon.": ["Beim Wechsel bleiben alle Änderungen im Fenster erhalten. Speichern sichert die ganze Liste.", "Changer d’arme conserve tes réglages en cours. Enregistrer valide toute la liste.", "Cambiare arma mantiene le modifiche. Salva conferma tutto l’elenco.", "Cambiar de arma mantiene los ajustes. Guardar confirma toda la lista."],
    "Automatic uses the active provider. Quake Live requires locally prepared assets.": ["Auto nutzt die verfügbaren Spieldaten. Die Tabelle zeigt die aktuelle Quelle hinter dem Schrägstrich.", "Auto utilise les données actives. La source apparaît dans la liste après la barre oblique.", "Auto usa i dati attivi. La fonte appare dopo la barra nell’elenco.", "Auto usa los datos activos. La tabla indica el origen después de la barra."],
    "Set the firing sound independently from the visual model.": ["Du kannst den Schuss einer anderen Version wählen, ohne das Waffenmodell zu ändern.", "Choisis le son du tir sans changer le modèle de l’arme.", "Scegli il suono dello sparo senza cambiare il modello.", "Elige el sonido del disparo sin cambiar el modelo."],
    "Hear this shot at reduced volume. Click again to stop.": ["Höre den gewählten Schuss leiser vor. Nochmals klicken stoppt die Wiedergabe.", "Écoute le tir à volume réduit. Clique à nouveau pour arrêter.", "Ascolta lo sparo a volume ridotto. Clicca di nuovo per fermarlo.", "Escucha el disparo a volumen reducido. Pulsa de nuevo para parar."],
    "Apply this model source to every compatible weapon. Save to keep the changes.": ["Überträgt die Modellquelle auf alle passenden Waffen. Erst Speichern übernimmt die Liste ins Spiel.", "Applique la source du modèle aux armes compatibles. Enregistre pour confirmer.", "Usa questa fonte per tutte le armi compatibili. Salva per confermare.", "Aplica el origen del modelo a todas las armas compatibles. Guarda para confirmar."],
    "Apply this sound source to every compatible weapon. Models stay unchanged.": ["Überträgt nur die Soundquelle auf alle passenden Waffen. Die Modelle bleiben gleich.", "Applique ce son aux armes compatibles sans changer leurs modèles.", "Applica la fonte audio a tutte le armi compatibili senza cambiare i modelli.", "Aplica el origen de sonido a todas las armas compatibles sin cambiar los modelos."],
    "Click a weapon to edit it. Auto shows the source used now. A star marks unsaved edits.": ["Waffe anklicken zum Bearbeiten. Auto zeigt die aktive Quelle. Ein Stern markiert offene Änderungen.", "Clique sur une arme. Auto indique la source active. Une étoile signale une modification à enregistrer.", "Clicca sull’arma. Auto indica la fonte attiva. Un asterisco indica modifiche non salvate.", "Pulsa un arma. Auto muestra el origen activo. El asterisco indica cambios sin guardar."],
    "Slow rotation. Drag in the preview for manual control.": ["Dreht das Modell langsam. Zum Anhalten und Ausrichten mit der Maus ziehen.", "Rotation lente. Fais glisser le modèle pour le positionner à la main.", "Rotazione lenta. Trascina il modello per orientarlo a mano.", "Giro lento. Arrastra el modelo para orientarlo a mano."],
    "Save only the edited settings to your active game profile.": ["Speichert deine Änderungen im aktiven Spielprofil. Andere Einstellungen bleiben erhalten.", "Enregistre les modifications dans le profil actif. Les autres réglages sont conservés.", "Salva le modifiche nel profilo attivo. Le altre impostazioni restano invariate.", "Guarda los cambios en el perfil activo y conserva los demás ajustes."],
    "Close without changing the game profile.": ["Schliesst das Fenster und verwirft Änderungen seit dem letzten Speichern.", "Ferme et abandonne les changements depuis la dernière sauvegarde.", "Chiude e annulla le modifiche non salvate.", "Cierra y descarta los cambios desde el último guardado."],
    "Remove the override for this weapon. All other weapons keep their settings.": ["Diese Waffe übernimmt wieder das globale Fadenkreuz. Andere Waffen bleiben unverändert.", "Cette arme reprend le viseur global. Les autres armes ne changent pas.", "Ripristina il mirino globale solo per questa arma.", "Esta arma vuelve a usar la mira global. Las demás no cambian."],
    "Load a local image for this weapon. No upload or asset package is required.": ["PNG vom PC als Fadenkreuz laden. Weiss ist die Füllung, Rot der Rand. Die Datei bleibt lokal.", "Charge un PNG local. Le blanc désigne le centre et le rouge le contour. Aucun envoi.", "Carica un PNG locale. Bianco per il centro e rosso per il bordo. Il file resta sul PC.", "Carga un PNG local. Blanco para el relleno y rojo para el borde. El archivo queda en tu equipo."],
    "Save a transparent PNG. White marks the fill and red the outline.": ["Speichert eine transparente PNG-Vorlage zum Bearbeiten. Weiss markiert die Füllung, Rot den Rand.", "Enregistre un modèle PNG transparent. Blanc pour le remplissage, rouge pour le contour.", "Salva un modello PNG trasparente. Bianco per il riempimento, rosso per il bordo.", "Guarda una plantilla PNG transparente. El blanco marca el relleno y el rojo el borde."],
    "Preview on another background.": ["Prüfe den Kontrast auf einer anderen Hintergrundfarbe. Die Spielgrafik bleibt gleich.", "Teste le contraste sur un autre fond sans modifier le jeu.", "Verifica il contrasto su uno sfondo diverso senza modificare il gioco.", "Comprueba el contraste sobre otro fondo sin cambiar el juego."],
    "Change preview magnification only.": ["Vergrössert nur die Vorschau. Die Pixelgrösse im Spiel bleibt gleich.", "Agrandit seulement l’aperçu. La taille en jeu reste identique.", "Ingrandisce solo l’anteprima. Le dimensioni in gioco restano uguali.", "Amplía solo la vista previa. El tamaño en partida no cambia."],
    "Pick any RGB color.": ["Wähle eine RGB-Farbe. Die Deckkraft stellst du am Regler ein.", "Choisis une couleur RVB et règle son opacité avec le curseur.", "Scegli un colore RGB e regola l’opacità con il cursore.", "Elige un color RGB y ajusta la opacidad con el control."],
    "Choose the shape or your own PNG for this weapon.": ["Wähle für diese Waffe ein Pixelkreuz oder dein eigenes PNG.", "Choisis une croix en pixels ou ton PNG pour cette arme.", "Scegli un mirino a pixel o il tuo PNG per questa arma.", "Elige una cruz de píxeles o tu PNG para esta arma."],
    "Set length, thickness and centre gap in pixels.": ["Stelle Länge, Dicke und die Lücke in der Mitte in Pixeln ein.", "Règle la longueur, l’épaisseur et l’écart central en pixels.", "Regola lunghezza, spessore e spazio centrale in pixel.", "Ajusta la longitud, el grosor y el hueco central en píxeles."],
    "Add a centre dot and change its size.": ["Blende einen Punkt in der Mitte ein und stelle seine Grösse ein.", "Active un point central et règle sa taille.", "Attiva un punto centrale e regolane le dimensioni.", "Activa el punto central y ajusta su tamaño."],
    "Add a contrasting border to keep the sight visible on bright maps.": ["Ein kontrastreicher Rand macht das Fadenkreuz auch auf hellen Wänden sichtbar.", "Un contour contrasté garde le viseur visible sur les murs clairs.", "Un bordo a contrasto rende il mirino visibile sulle pareti chiare.", "Un borde contrastado mantiene la mira visible en paredes claras."],
    "Show this HUD element during a match. Its position is retained when hidden.": ["Zeigt dieses HUD-Element im Spiel. Beim Ausblenden bleibt seine Position erhalten.", "Affiche cet élément en jeu. Le masquer conserve sa position.", "Mostra questo elemento in gioco. La posizione rimane se lo nascondi.", "Muestra este elemento en partida. Ocultarlo conserva su posición."],
    "Use global": ["Global verwenden", "Réglage global", "Usa globale", "Usar global"],
    "Save PNG template": ["PNG-Vorlage speichern", "Enregistrer le modèle PNG", "Salva modello PNG", "Guardar plantilla PNG"],
    "Import PNG": ["PNG laden", "Importer PNG", "Importa PNG", "Cargar PNG"],
    "Design": ["Form", "Forme", "Forma", "Forma"],
    "Lines": ["Linien", "Traits", "Linee", "Líneas"],
    "Dot": ["Punkt", "Point", "Punto", "Punto"],
    "Outline": ["Rand", "Contour", "Bordo", "Borde"],
    "Visible": ["Sichtbar", "Visible", "Visibile", "Visible"],
    "Rendering local game scene...": ["Karte wird geladen …", "Chargement de la carte…", "Caricamento mappa…", "Cargando mapa…"],
}
LOCAL_TEXT.update({
    "Saved loadout":["Gespeicherte Auswahl","Équipement enregistré","Selezione salvata","Selección guardada"],
    "Preview":["Vorschau","Aperçu","Anteprima","Vista previa"],
    "Effects":["Effekte","Effets","Effetti","Efectos"],
    "Choose model":["Modell auswählen","Choisir un modèle","Scegli modello","Elegir modelo"],
    "Pending":["Ungespeichert","Non enregistré","Non salvato","Sin guardar"],
})

def portrait(assets,name,skins,size):
    from io import BytesIO
    from PIL import Image, ImageOps
    local=name.startswith('ql-') or not assets.ova
    folder=('ql/' if local else '')+'models/players/'+name.removeprefix('ql-')+'/icon_'
    for skin in dict.fromkeys(['default',*sorted(skins),'blue','red']):
        for ext in ('.tga','.png','.jpg','.jpeg','.dds'):
            path=folder+skin+ext
            if path not in assets.index:continue
            try:
                with Image.open(BytesIO(assets.data(path))) as src:
                    if max(src.size)>2048:continue
                    return ImageOps.pad(src.convert('RGBA'),(size,size),method=Image.Resampling.LANCZOS)
            except (ValueError,OSError):continue
    return None

def portrait_picker(win,assets,models,current,allow_auto,choose,tr,accent):
    import tkinter as tk
    from PIL import ImageTk
    from tkinter import font
    pop=editor_window(win,bg='#191b21')
    pop.withdraw()
    pop.transient(win)
    pop.title(tr('Choose model'))
    names=(['Auto'] if allow_auto else [])+sorted(models)
    width,height=pop.winfo_screenwidth()-70,pop.winfo_screenheight()-115
    def fit(cols):return min(132,width//cols-8,height//math.ceil(len(names)/cols)-32)
    cols=max(range(1,len(names)+1),key=lambda n:(fit(n),-abs(n/math.ceil(len(names)/n)-width/height)))
    size=max(12,fit(cols))
    captions=font.Font(pop,family='Segoe UI',size=-min(15,max(9,size//6)))
    while captions.measure(max(names,key=captions.measure))>size and abs(captions['size'])>8:
        captions.configure(size=captions['size']+1)
    def close():
        pop.destroy()
        if win.winfo_exists():win.grab_set()
    def select(n):
        close()
        choose(n)
    for i,name in enumerate(names):
        tile=tk.Frame(pop,bg=accent if current==name else '#303640',cursor='hand2')
        tile.grid(row=i//cols,column=i%cols,padx=3,pady=3)
        icon=tk.Canvas(tile,width=size,height=size,bg='#414853',highlightthickness=0)
        icon.pack(padx=1,pady=1)
        pic=portrait(assets,name,models[name],size) if name in models else None
        if pic:
            icon.pic=ImageTk.PhotoImage(pic,master=pop)
            icon.create_image(size//2,size//2,image=icon.pic)
        else:icon.create_text(size//2,size//2,text='A' if name=='Auto' else name[:2].upper(),fill='white',font=('Segoe UI',-size//3))
        caption=tk.Label(tile,text=name,font=captions,bg=tile['bg'],fg='white',pady=1)
        caption.pack()
        for widget in (tile,icon,caption):
            widget.bind('<ButtonRelease-1>',lambda e,n=name:select(n))
            widget.bind('<Enter>',lambda e,t=tile:t.configure(bg='#8f99ac'))
            widget.bind('<Leave>',lambda e,t=tile,n=name:t.configure(bg=accent if current==n else '#303640'))
    pop.update_idletasks()
    pop.geometry('+%d+%d'%((pop.winfo_screenwidth()-pop.winfo_reqwidth())//2,max(0,(pop.winfo_screenheight()-pop.winfo_reqheight())//2-20)))
    pop.protocol('WM_DELETE_WINDOW',close)
    pop.bind('<Escape>',lambda e:close())
    pop.deiconify()
    pop.grab_set()
    pop.focus_set()

LOCAL_TEXT.update({
    "Cvar Guide": ["Cvar-Hilfe", "Guide Cvar", "Guida Cvar", "Guía Cvar"],
    "All groups": ["Alle Bereiche", "Tous les groupes", "Tutti i gruppi", "Todos los grupos"],
    "Description": ["Funktion", "Description", "Descrizione", "Descripción"],
    "Copied": ["Kopiert", "Copié", "Copiato", "Copiado"],
    "Copy name": ["Cvar kopieren", "Copier le nom", "Copia nome", "Copiar nombre"],
    "Search names or descriptions": ["Suche nach Name oder Funktion", "Rechercher par nom ou description", "Cerca per nome o descrizione", "Buscar por nombre o descripción"],
    "Insert Cvar": ["Cvar einfügen", "Insérer une Cvar", "Inserisci Cvar", "Insertar Cvar"],
    "Find a Cvar   /   Name or prefix": ["Cvar suchen   /   Name oder Anfangsbuchstaben", "Rechercher une Cvar par nom ou préfixe", "Cerca una Cvar per nome o prefisso", "Buscar una Cvar por nombre o prefijo"],
    "Value": ["Wert", "Valeur", "Valore", "Valor"],
    "No matches": ["Kein Treffer", "Aucun résultat", "Nessun risultato", "Sin resultados"],
    "Scripts": ["Skripte", "Scripts", "Script", "Scripts"],
    "Scripts and chat binds": ["Skripte und Chat-Binds", "Scripts et raccourcis de chat", "Script e tasti per la chat", "Scripts y atajos de chat"],
    "Status": ["Status", "État", "Stato", "Estado"],
    "Type": ["Typ", "Type", "Tipo", "Tipo"],
    "Script": ["Skript", "Script", "Script", "Script"],
    "Chat": ["Chat", "Chat", "Chat", "Chat"],
    "Team chat": ["Teamchat", "Chat d’équipe", "Chat di squadra", "Chat de equipo"],
    "Key": ["Taste", "Touche", "Tasto", "Tecla"],
    "Replace binding": ["Belegung ersetzen", "Remplacer le raccourci", "Sostituisci assegnazione", "Sustituir asignación"],
    "Discard changes to this entry?": ["Änderungen an diesem Eintrag verwerfen?", "Abandonner les modifications de cette entrée ?", "Scartare le modifiche a questa voce?", "¿Descartar los cambios de esta entrada?"],
    "Enter a name and key above. Definitions first, then the key action on its own line.": ["Oben Name und Taste wählen. Zuerst Definitionen, dann die Tastenaktion in einer eigenen Zeile.", "Saisissez un nom et choisissez une touche. Après les définitions, ajoutez l’action sur une ligne séparée.", "Inserisci un nome e scegli un tasto. Scrivi prima le definizioni e poi l’azione su una riga separata.", "Escribe un nombre y elige una tecla. Añade las definiciones y luego la acción en una línea aparte."],
    "Message only. No bind or say prefix.": ["Nur den Nachrichtentext eingeben.", "Saisissez seulement le message.", "Inserisci solo il messaggio.", "Escribe solo el mensaje."],
    "Turn off": ["Ausschalten", "Désactiver", "Disattiva", "Desactivar"],
    "Turn on": ["Einschalten", "Activer", "Attiva", "Activar"],
    "Delete": ["Löschen", "Supprimer", "Elimina", "Eliminar"],
    "Deleted": ["Gelöscht", "Supprimé", "Eliminato", "Eliminado"],
    "Replace": ["Ersetzen", "Remplacer", "Sostituisci", "Sustituir"],
    "Unverified commands. Keep?": ["Befehle nicht bestätigt. Trotzdem übernehmen?", "Commandes non vérifiées. Les conserver ?", "Comandi non verificati. Mantenerli?", "Comandos sin verificar. ¿Conservarlos?"],
    "Temporarily replace binding?": ["Belegung vorübergehend ersetzen?", "Remplacer temporairement ce raccourci ?", "Sostituire temporaneamente il tasto assegnato?", "¿Sustituir la asignación temporalmente?"],
    "Save changes in Input.": ["Unter Eingabe speichern.", "Enregistrer dans Touches.", "Salva in Comandi.", "Guardar en Controles."],
    "Profile name": ["Profilname", "Nom du profil", "Nome del profilo", "Nombre del perfil"],
    "Load": ["Laden", "Charger", "Carica", "Cargar"],
    "Save as…": ["Speichern als…", "Enregistrer sous…", "Salva con nome…", "Guardar como…"],
    "HUD profiles": ["HUD-Profile", "Profils du HUD", "Profili HUD", "Perfiles del HUD"],
    "File": ["Datei", "Fichier", "File", "Archivo"],
    "My graphics profiles": ["Meine Grafikprofile", "Mes profils graphiques", "I miei profili grafici", "Mis perfiles gráficos"],
    "Apply to Custom. HUD, crosshair and controls stay unchanged.": ["Übernehmen setzt Custom. HUD, Fadenkreuz und Steuerung bleiben erhalten.", "Appliquer à Custom. Le HUD, le viseur et les commandes restent inchangés.", "Applica a Custom. HUD, mirino e comandi restano invariati.", "Aplicar a Custom. Se conservan el HUD, la mira y los controles."],
    "Template saved. White is the fill. Red is the frame.": ["Vorlage gespeichert. Weiß ist die Füllung, Rot der Rand.", "Modèle enregistré. Le blanc représente le fond et le rouge le contour.", "Modello salvato. Il bianco indica il riempimento e il rosso il bordo.", "Plantilla guardada. El blanco indica el relleno y el rojo el borde."],
    "Rotate the four statistics in the HUD.": ["Reihenfolge der vier HUD-Werte wechseln.", "Faire défiler les quatre statistiques du HUD.", "Cambia l’ordine delle quattro statistiche HUD.", "Rotar las cuatro estadísticas del HUD."],
    "Profile": ["Profil", "Profil", "Profilo", "Perfil"],
    "Forward": ["Vorwärts", "Avancer", "Avanti", "Avanzar"],
    "Back": ["Rückwärts", "Reculer", "Indietro", "Retroceder"],
    "Left": ["Links", "Gauche", "Sinistra", "Izquierda"],
    "Right": ["Rechts", "Droite", "Destra", "Derecha"],
    "Jump": ["Springen", "Sauter", "Salta", "Saltar"],
    "Crouch": ["Ducken", "S’accroupir", "Accovacciati", "Agacharse"],
    "Walk": ["Gehen", "Marcher", "Cammina", "Caminar"],
    "Strafe": ["Seitwärts", "Pas de côté", "Passo laterale", "Paso lateral"],
    "Turn left": ["Nach links drehen", "Tourner à gauche", "Gira a sinistra", "Girar a la izquierda"],
    "Turn right": ["Nach rechts drehen", "Tourner à droite", "Gira a destra", "Girar a la derecha"],
    "Fire": ["Feuern", "Tirer", "Spara", "Disparar"],
    "Next weapon": ["Nächste Waffe", "Arme suivante", "Arma successiva", "Arma siguiente"],
    "Previous weapon": ["Vorige Waffe", "Arme précédente", "Arma precedente", "Arma anterior"],
    "Last weapon": ["Letzte Waffe", "Dernière arme", "Ultima arma", "Última arma"],
    "Scores": ["Spielstand", "Scores", "Punteggio", "Marcador"],
    "Accuracy": ["Genauigkeit", "Précision", "Precisione", "Precisión"],
    "Ready": ["Bereit", "Prêt", "Pronto", "Listo"],
    "Vote yes": ["Mit Ja stimmen", "Voter oui", "Vota sì", "Votar sí"],
    "Vote no": ["Mit Nein stimmen", "Voter non", "Vota no", "Votar no"],
    "Use item": ["Item benutzen", "Utiliser l’objet", "Usa oggetto", "Usar objeto"],
    "Gesture": ["Geste", "Geste", "Gesto", "Gesto"],
    "Respawn": ["Neu einsteigen", "Réapparaître", "Rientra", "Reaparecer"],
    "Screenshot": ["Bildschirmfoto", "Capture d’écran", "Cattura schermo", "Captura de pantalla"],
    "Drop item": ["Item ablegen", "Lâcher l’objet", "Lascia oggetto", "Soltar objeto"],
    "Drop flag": ["Flagge ablegen", "Lâcher le drapeau", "Lascia bandiera", "Soltar bandera"],
    "Drop weapon": ["Waffe ablegen", "Lâcher l’arme", "Lascia arma", "Soltar arma"],
    "Drop powerup": ["Powerup ablegen", "Lâcher le bonus", "Lascia bonus", "Soltar potenciador"],
    "Drop rune": ["Rune ablegen", "Lâcher la rune", "Lascia runa", "Soltar runa"],
    "Chat mode": ["Chatmodus", "Mode de chat", "Modalità chat", "Modo de chat"],
    "Voice": ["Sprachchat", "Chat vocal", "Chat vocale", "Chat de voz"],
    "Replay": ["Wiederholung", "Rediffusion", "Replay", "Repetición"],
    "Split view": ["Geteilte Ansicht", "Vue partagée", "Vista divisa", "Vista dividida"],
    "Next player": ["Nächster Spieler", "Joueur suivant", "Giocatore seguente", "Jugador siguiente"],
    "Health": ["Gesundheit", "Santé", "Salute", "Salud"],
    "Armor": ["Rüstung", "Armure", "Armatura", "Armadura"],
    "Ammo": ["Munition", "Munitions", "Munizioni", "Munición"],
    "Portrait": ["Porträt", "Portrait", "Ritratto", "Retrato"],
    "Round timer": ["Rundenzeit", "Temps du round", "Tempo del round", "Tiempo de ronda"],
    "Team scores": ["Teampunkte", "Scores d’équipe", "Punti di squadra", "Puntos por equipo"],
    "Race times": ["Rennzeiten", "Temps de course", "Tempi di gara", "Tiempos de carrera"],
    "Speedometer": ["Tempoanzeige", "Vitesse", "Velocità", "Velocidad"],
    "Netgraph": ["Netzgraph", "Réseau", "Grafico di rete", "Gráfico de red"],
    "Flag carrier": ["Flaggenträger", "Porte-drapeau", "Portabandiera", "Portador de bandera"],
    "Killfeed": ["Frag-Liste", "Éliminations", "Eliminazioni", "Bajas"],
    "Spectator name": ["Zuschauername", "Spectateur", "Spettatore", "Espectador"],
    "Voting": ["Abstimmung", "Vote", "Voto", "Votación"],
    "Round notices": ["Rundenhinweise", "Infos du round", "Avvisi del round", "Avisos de ronda"],
    "Reload and empty": ["Nachladen und leer", "Recharge et arme vide", "Ricarica e arma vuota", "Recarga y arma vacía"],
    "Target name": ["Zielname", "Nom de la cible", "Nome bersaglio", "Nombre del objetivo"],
    "Awards": ["Auszeichnungen", "Récompenses", "Premi", "Premios"],
    "Accuracy window": ["Trefferstatistik", "Précision", "Precisione", "Precisión"],
    "Incoming damage": ["Erhaltener Schaden", "Dégâts reçus", "Danni subiti", "Daño recibido"],
    "Alive left": ["Lebend links", "En vie à gauche", "Vivi a sinistra", "Vivos a la izquierda"],
    "Alive right": ["Lebend rechts", "En vie à droite", "Vivi a destra", "Vivos a la derecha"],
    "Damage popup": ["Schadensanzeige", "Dégâts infligés", "Danni inflitti", "Daño infligido"],
    "Heal popup": ["Heilungsanzeige", "Soins", "Cure", "Curación"],
    "Race": ["Rennen", "Course", "Gara", "Carrera"],
    "General": ["Allgemein", "Général", "Generale", "General"],
    "Game": ["Spiel", "Jeu", "Gioco", "Juego"],
    "Console": ["Konsole", "Console", "Console", "Consola"],
    "Network": ["Netzwerk", "Réseau", "Rete", "Red"],
    "Game rules": ["Spielregeln", "Règles du jeu", "Regole di gioco", "Reglas de juego"],
    "Collision": ["Kollision", "Collisions", "Collisioni", "Colisiones"],
    "Graphics": ["Grafik", "Graphismes", "Grafica", "Gráficos"],
    "Files": ["Dateien", "Fichiers", "File", "Archivos"],
    "Server": ["Server", "Serveur", "Server", "Servidor"],
    "Modules": ["Module", "Modules", "Moduli", "Módulos"],
    "Engine": ["Engine", "Moteur", "Motore", "Motor"],
    "Menus": ["Menüs", "Menus", "Menu", "Menús"],
    "Elimination": ["Eliminierung", "Élimination", "Eliminazione", "Eliminación"],
    "Entry name": ["Name", "Nom", "Nome", "Nombre"],
    "Key conflict": ["Tastenkonflikt", "Conflit de touches", "Conflitto di tasti", "Conflicto de teclas"],
    "Check text and length": ["Text und Länge prüfen", "Vérifiez le texte et sa longueur", "Verifica il testo e la lunghezza", "Revisa el texto y su longitud"],
    "Invalid chat message": ["Ungültiger Chattext", "Message de chat non valide", "Messaggio non valido", "Mensaje de chat no válido"],
    "Reserved or duplicate name": ["Reservierter oder doppelter Name", "Nom réservé ou en double", "Nome riservato o duplicato", "Nombre reservado o duplicado"],
    "Definition too long": ["Definition zu lang", "Définition trop longue", "Definizione troppo lunga", "Definición demasiado larga"],
    "Use one definition per line and a final action without bind.": ["Pro Zeile eine Definition. Zum Schluss die Aktion ohne bind.", "Une définition par ligne, puis l’action sans bind.", "Una definizione per riga, poi l’azione senza bind.", "Una definición por línea y al final la acción sin bind."],
    "Check key action (1–240 bytes)": ["Tastenaktion prüfen (1–240 Bytes)", "Vérifiez l’action (1 à 240 octets)", "Controlla l’azione (1–240 byte)", "Revisa la acción (1–240 bytes)"],
    "Too many nested commands": ["Zu viele verschachtelte Befehle", "Trop de commandes imbriquées", "Troppi comandi annidati", "Demasiados comandos anidados"],
    "Loop": ["Schleife", "Boucle", "Ciclo", "Bucle"],
    "Check alias / vstr": ["Alias und vstr prüfen", "Vérifiez alias et vstr", "Controlla alias e vstr", "Revisa alias y vstr"],
    "Invalid exec": ["Ungültiger exec-Aufruf", "Appel exec incorrect", "Comando exec non valido", "Comando exec no válido"],
    "Unsupported command": ["Unbekannter Befehl", "Commande non prise en charge", "Comando non supportato", "Comando no compatible"],
    "Name already in use": ["Name bereits vergeben", "Nom déjà utilisé", "Nome già in uso", "Nombre ya utilizado"],
    "Invalid bind library": ["Ungültige Belegungsdatei", "Fichier de raccourcis non valide", "File assegnazioni non valido", "Archivo de teclas no válido"],
    "Check name": ["Namen prüfen", "Vérifiez le nom", "Controlla il nome", "Revisa el nombre"],
    "Conflict": ["Konflikt", "Conflit", "Conflitto", "Conflicto"],
    "Reopen Input": ["Eingabe erneut öffnen", "Rouvrez Touches", "Riapri Comandi", "Abre Controles de nuevo"],
    "Definition changed or already exists": ["Definition geändert oder bereits vorhanden", "Définition modifiée ou existante", "Definizione cambiata o già presente", "Definición modificada o existente"],
    "Wrong renderer or invalid profile": ["Falscher Renderer oder ungültiges Profil", "Moteur incompatible ou profil non valide", "Renderer errato o profilo non valido", "Motor incorrecto o perfil no válido"],
    "Wrong renderer": ["Falscher Renderer", "Moteur incompatible", "Renderer errato", "Motor incorrecto"],
    "Invalid": ["Ungültig", "Non valide", "Non valido", "No válido"],
    "Name   A-Z, 0-9, _ or -   (1-43)": ["Name mit 1–43 Zeichen aus A–Z, 0–9, _ oder -", "Nom de 1 à 43 caractères parmi A–Z, 0–9, _ et -", "Nome di 1–43 caratteri tra A–Z, 0–9, _ e -", "Nombre de 1 a 43 caracteres con A–Z, 0–9, _ o -"],
    "Select and save a different HUD first.": ["Zuerst ein anderes HUD auswählen und speichern.", "Choisissez et enregistrez un autre HUD avant de continuer.", "Prima seleziona e salva un altro HUD.", "Elige y guarda antes otro HUD."],
    "Only launcher profiles can be removed.": ["Nur Launcher-Profile können gelöscht werden.", "Seuls les profils du lanceur peuvent être supprimés.", "Puoi eliminare solo i profili del launcher.", "Solo se pueden eliminar perfiles del lanzador."],
    "Linked file": ["Verknüpfte Datei", "Fichier lié", "File collegato", "Archivo vinculado"],
    "Linked profile folder": ["Verknüpfter Profilordner", "Dossier de profils lié", "Cartella profili collegata", "Carpeta de perfiles vinculada"],
    "Unsupported HUD layout": ["Nicht unterstütztes HUD-Layout", "Disposition du HUD non prise en charge", "Layout HUD non supportato", "Diseño del HUD no compatible"],
    "HUD changed on disk": ["HUD-Datei wurde geändert", "Fichier HUD modifié", "File HUD modificato", "Archivo del HUD modificado"],
    "HP / opacity": ["LP / Deckkraft", "PV / opacité", "PS / opacità", "PV / opacidad"],
    "HUD size / opacity": ["HUD-Größe / Deckkraft", "Taille du HUD / opacité", "Dimensioni HUD / opacità", "Tamaño del HUD / opacidad"],
    "Input": ["Eingabe", "Touches", "Comandi", "Controles"],
    "Hud": ["HUD", "HUD", "HUD", "HUD"],
})

def editor_error(exc,language):
    text=str(exc)
    key,sep,details=text.partition('   ')
    if key in LOCAL_TEXT:return local_text(key,language)+sep+details
    if text.startswith('Invalid '):return local_text('Invalid',language)+text[7:]
    return text

def guide_description(description,language):
    lines=description.splitlines()
    prefix=language.upper()+'  '
    return next((line[len(prefix):] for line in lines[1:] if line.startswith(prefix)),lines[0] if lines else '')

def local_text(text,language):
    options=LOCAL_TEXT.get(text)
    if not options or language not in ('de','fr','it','es'):return text
    return options[('de','fr','it','es').index(language)]

def tip(widget,text):
    import tkinter as tk
    state={}
    def hide(event=None):
        if state.get('delay'):widget.after_cancel(state.pop('delay'))
        if state.get('window'):state.pop('window').destroy()
    def show_hint():
        state.pop('delay',None)
        box=state['window']=editor_window(widget)
        box.overrideredirect(True)
        tk.Label(box,text=local_text(text,getattr(widget.winfo_toplevel(),'help_language','en')),bg='#303640',fg='#f8f9fc',padx=11,pady=7,
                 wraplength=328,justify='left').pack()
        box.update_idletasks()
        x=min(widget.winfo_pointerx()+14,widget.winfo_screenwidth()-box.winfo_reqwidth()-8)
        y=min(widget.winfo_pointery()+18,widget.winfo_screenheight()-box.winfo_reqheight()-8)
        box.geometry('+%d+%d'%(max(0,x),max(0,y)))
    def start(event):
        hide()
        state['delay']=widget.after(450,show_hint)
    widget.bind('<Enter>',start,add='+')
    for event in ('<Leave>','<ButtonPress>','<Destroy>','<Unmap>','<FocusOut>'):widget.bind(event,hide,add='+')




# Reticle schema P. Each three-digit field is validated against both engine
# headers in test_reticle.py. The profile stores data, never a path or script.
AIM_FIELDS = (
    ('Draw', 1, 1, 1, 0),
    ('Pattern', 0, 1, 1, 0),
    ('Scale', 1, 1, 4, 1),
    ('Length', 6, 1, 32, 0),
    ('Thickness', 2, 1, 12, 1),
    ('Gap', 4, 1, 32, 0),
    ('T', 0, 1, 1, 0),
    ('InnerAlpha', 1, 100, 1, 0),
    ('Dot', 0, 1, 1, 0),
    ('DotSize', 2, 1, 12, 1),
    ('DotAlpha', 1, 100, 1, 0),
    ('Outline', 1, 1, 1, 0),
    ('OutlineThickness', 1, 1, 4, 1),
    ('OutlineAlpha', 0.8, 100, 1, 0),
    ('Red', 1, 255, 1, 0),
    ('Green', 1, 255, 1, 0),
    ('Blue', 1, 255, 1, 0),
    ('EdgeRed', 0, 255, 1, 0),
    ('EdgeGreen', 0, 255, 1, 0),
    ('EdgeBlue', 0, 255, 1, 0),
)
AIM_KEYS = {k:(d,f,hi,lo) for k,d,f,hi,lo in AIM_FIELDS}


def aim_name(k,ova):
    if k=='Draw':return 'cg_drawCrosshair'
    if ova and k=='InnerAlpha':return 'cg_crosshairAlpha'
    if ova and k in ('Red','Green','Blue'):return 'cg_crosshairColor'+k
    return 'cg_crosshair'+k


def aim_number(k,v):
    d,_,hi,lo=AIM_KEYS[k]
    try:v=float(v)
    except (ValueError,TypeError):v=d
    v=min(hi,max(lo,v)) if math.isfinite(v) else d
    return int(v+.5) if AIM_KEYS[k][1]==1 else v


def aim_encode(v):
    return 'P'+''.join('%03x'%int(aim_number(k,v.get(k,d))*f+.5) for k,d,f,_,_ in AIM_FIELDS)


def aim_decode(code):
    if not re.fullmatch('P[0-9a-fA-F]{%d}'%(3*len(AIM_FIELDS)),code):return None
    return {k:aim_number(k,int(code[i*3+1:i*3+4],16)/f)
            for i,(k,_,f,_,_) in enumerate(AIM_FIELDS)}


def aim_color(v,prefix):
    return '#'+''.join('%02x'%round(255*v[prefix+c]) for c in ('Red','Green','Blue'))


def aim_set_color(v,prefix,color):
    for i,c in enumerate(('Red','Green','Blue')):v[prefix+c]=int(color[1+2*i:3+2*i],16)/255


def aim_profile(cfg,ova):
    v={k:aim_number(k,cfg.get(aim_name(k,ova),d)) for k,d,*_ in AIM_FIELDS}
    if not ova:
        for prefix,tag,default in [('', 'RGB','#ffffff'),('Edge','OutlineRGB','#000000')]:
            aim_set_color(v,prefix,read_rgb(cfg.get('cg_crosshair'+tag,''),default))
    return v


def aim_mask(image):
    from PIL import Image,ImageFilter,ImageChops
    if image.width!=image.height or not 14<=image.width<=2048 or getattr(image,'n_frames',1)!=1:
        raise ValueError('Use a single square PNG, 14 to 2048 pixels wide.')
    pixels=image.convert('RGBA').resize((28,28),Image.Resampling.BOX)
    if pixels.getchannel('A').getextrema()[0]>63:
        raise ValueError('Use a transparent background. Save the PNG template for an example.')
    fill=Image.new('L',(28,28))
    frame=Image.new('L',(28,28))
    for y in range(28):
        for x in range(28):
            r,g,b,a=pixels.getpixel((x,y))
            if a>=96:
                out=frame if r>128 and g<r*.55 and b<r*.55 else fill
                out.putpixel((x,y),255)
    if not fill.getbbox():raise ValueError('The white fill is empty.')
    if not frame.getbbox():
        frame=ImageChops.subtract(fill.filter(ImageFilter.MaxFilter(3)),fill)
    pairs=list(zip(fill.tobytes(),frame.tobytes()))
    if sum(p!=(0,0) and (i%28==0 or p!=pairs[i-1]) for i,p in enumerate(pairs))>280:
        raise ValueError('Too many separate marks. Simplify the design.')
    return tuple(format(int(''.join('1' if b else '0' for b in layer.tobytes()),2),'0196x')
                 for layer in (fill,frame))


def aim_template():
    from PIL import Image, ImageDraw,ImageFilter,ImageChops
    fill=Image.new('L',(28,28))
    d=ImageDraw.Draw(fill)
    for box in [(13,4,14,9),(13,18,14,23),(4,13,9,14),(18,13,23,14),(13,13,14,14)]:
        d.rectangle(box,fill=255)
    border=ImageChops.subtract(fill.filter(ImageFilter.MaxFilter(3)),fill)
    out=Image.new('RGBA',fill.size)
    out.paste('#ff3030',(0,0,28,28),border)
    out.paste('#ffffff',(0,0,28,28),fill)
    return out.resize((224,224),Image.Resampling.NEAREST)


def aim_png(path):
    from PIL import Image
    if path.stat().st_size>8*1024*1024:raise ValueError('Maximum PNG size is 8 MiB.')
    with Image.open(path,formats=['PNG']) as im:return aim_mask(im)


def aim_picture(v, masks, zoom, bg, size=384):
    """Replicate whole pixel cells, including an imported 28 x 28 stencil."""
    from PIL import Image, ImageDraw, ImageColor
    scene=Image.new('RGB',(size,size),bg)
    if not v['Draw']:return scene
    center=size//2
    k=int(v['Scale'])*zoom
    def layer(mask,color,opacity):
        scene.paste(ImageColor.getrgb(color),(0,0,size,size),mask.point(lambda x:x*opacity))
    for edge in (True,False):
        if edge and not v['Outline']:continue
        color=aim_color(v,'Edge' if edge else '')
        alpha=v['OutlineAlpha' if edge else 'InnerAlpha']
        mask=Image.new('L',(size,size))
        if v['Pattern'] and masks:
            plane=Image.new('L',(28,28))
            plane.putdata([255 if b=='1' else 0 for b in format(int(masks[int(edge)],16),'0784b')])
            mask.paste(plane.resize((28*k,28*k),Image.Resampling.NEAREST),(center-14*k,)*2)
            layer(mask,color,alpha)
            continue
        pen=ImageDraw.Draw(mask)
        pad=v['OutlineThickness']*k if edge else 0
        w=v['Thickness']*k
        start=center-w//2
        mid=start+w/2
        offset=k/2 if v['Thickness']%2 else 0
        gap=v['Gap']*k
        inner=gap+(offset if gap else -offset)-pad
        outer=gap+offset+v['Length']*k+pad
        def bar(x,y,r,b):
            pen.rectangle((x,y,r-1,b-1),fill=255)
        if v['Length']:
            a,b=start-pad,start+w+pad
            bar(mid-outer,a,mid-inner,b)
            bar(mid+inner,a,mid+outer,b)
            if not v['T']:bar(a,mid-outer,b,mid-inner)
            bar(a,mid+inner,b,mid+outer)
        layer(mask,color,alpha)
        if v['Dot']:
            mask=Image.new('L',(size,size));pen=ImageDraw.Draw(mask)
            width=v['DotSize']*k
            a=center-width//2-pad
            bar(a,a,a+width+2*pad,a+width+2*pad)
            layer(mask,color,alpha if edge else v['DotAlpha'])
    return scene


def aim_profiles(cfg,ova,count):
    models={0:aim_profile(cfg,ova)}
    masks={}
    for i in range(count):
        if i:
            value=aim_decode(cfg.get('cg_aimProfile%d'%i))
            if value:models[i]=value
        art=tuple(cfg.get('cg_aim%s%d'%(lane,i)) for lane in ('Fill','Frame'))
        if all(re.fullmatch('[0-9a-fA-F]{196}',s) for s in art) and int(art[0],16):masks[i]=art
    return models,masks


def aim_editor(body,cfg,assets,ova,win,width,height):
    import tkinter as tk
    from tkinter import colorchooser,ttk,filedialog,messagebox
    from PIL import ImageTk
    bg='#191b21'
    fg='#f0f1f3'
    dim='#acb1bd'
    accent='#ed5946'
    face=('Segoe UI' if os.name=='nt' else 'DejaVu Sans',-14)
    weapons=['Global']+NAMES+([] if ova else ['Heavy Machine Gun'])
    target=tk.StringVar(value='Global')
    section=tk.StringVar(value='Design')
    models,masks=aim_profiles(cfg,ova,len(weapons))
    changed=set()
    def slot():return weapons.index(target.get())
    def active():return slot() if slot() in models else 0
    def current():return models[active()]
    def pane(w):return tk.Frame(w,bg=bg)
    def title(w,name,color=fg):
        return tk.Label(w,text=local_text(name,win.help_language),font=face,bg=bg,fg=color,anchor='w')
    def button(w,name,fn,helptext):
        b=tk.Button(w,text=local_text(name,win.help_language),command=fn,relief='flat',font=face,bg='#303640',fg=fg,
                    activebackground='#4b3130',activeforeground='white',bd=0,padx=10,pady=6)
        tip(b,helptext)
        return b
    def reset():
        if not slot():return
        models.pop(slot(),None);masks.pop(slot(),None)
        changed.add(slot())
        build()
    def modify(k,v):
        if slot() not in models:
            models[slot()]=models[0].copy()
            if 0 in masks:masks[slot()]=masks[0]
        changed.add(slot())
        current()[k]=aim_number(k,v)
        schedule()
    def colour(prefix,color=None):
        if color is None:
            name='Outline color' if prefix else 'Crosshair color'
            color=colorchooser.askcolor(aim_color(current(),prefix),parent=win,title=local_text(name,win.help_language))[1]
        if not color:return
        modify('Draw',1)
        if prefix:
            modify('Outline',1)
            if not current()['OutlineAlpha']:modify('OutlineAlpha',.8)
        elif not current()['InnerAlpha']:modify('InnerAlpha',1)
        aim_set_color(current(),prefix,color)
        build()
    def export():
        path=filedialog.asksaveasfilename(parent=win,initialfile='crosshair-template.png',
            defaultextension='.png',filetypes=[('PNG','*.png')])
        if not path:return
        try:
            if Path(path).suffix.lower()!='.png':raise ValueError('Select a PNG file.')
            aim_template().save(path,format='PNG')
            note.configure(text=local_text('Template saved. White is the fill. Red is the frame.',win.help_language))
        except (ValueError,OSError) as err:messagebox.showerror('PNG',str(err),parent=win)
    def load():
        path=filedialog.askopenfilename(parent=win,filetypes=[('PNG','*.png')])
        if not path:return
        try:art=aim_png(Path(path))
        except Exception as err:
            messagebox.showerror('PNG',str(err),parent=win);return
        modify('Draw',1);modify('Pattern',1)
        masks[slot()]=art
        current()['Outline']=1
        if not current()['OutlineThickness']:current()['OutlineThickness']=1
        if not current()['OutlineAlpha']:current()['OutlineAlpha']=.8
        section.set('Design');build()
    top=pane(body);top.pack(fill='x',pady=(0,14))
    title(top,'WEAPON',dim).pack(side='left',padx=(0,10))
    choose=ttk.Combobox(top,textvariable=target,values=weapons,state='readonly',font=face,width=19)
    choose.pack(side='left')
    choose.bind('<<ComboboxSelected>>',lambda e:build())
    inherit=button(top,'Use global',reset,'Remove the override for this weapon. All other weapons keep their settings.')
    inherit.pack(side='left',padx=8)
    button(top,'Import PNG',load,'Load a local image for this weapon. No upload or asset package is required.').pack(side='right')
    button(top,'Save PNG template',export,'Save a transparent PNG. White marks the fill and red the outline.').pack(side='right',padx=6)
    left=pane(body);left.pack(side='left',anchor='n')
    right=pane(body);right.pack(side='right',padx=(18,0),anchor='n')
    colors={}
    for lane in ('','Edge'):
        bar=pane(left);bar.pack(fill='x',pady=(0,6))
        title(bar,'Outline color' if lane else 'Crosshair color').pack(side='left')
        helptext='Choose the outline color.' if lane else 'Choose the crosshair color.'
        b=button(bar,'',lambda p=lane:colour(p),helptext)
        b.configure(width=9,padx=4,pady=4)
        b.pack(side='right',padx=(8,0))
        colors[lane]=b
        for chip in ('#258aff','#00ffff','#18ff54','#ffeb00','#ff3648','#ffffff','#000000'):
            sw=button(bar,' ',lambda p=lane,c=chip:colour(p,c),helptext)
            sw.configure(bg=chip,activebackground=chip,width=1,padx=4,pady=1)
            sw.pack(side='right',padx=2)
    tabs=pane(left);tabs.pack(fill='x',pady=(5,9))
    form=pane(left);form.pack(fill='x')
    tabbuttons={}
    def page(name):
        section.set(name)
        build()
    for name in ('Design','Lines','Dot','Outline'):
        tabbuttons[name]=button(tabs,name,lambda n=name:page(n),{
            'Design':'Choose the shape or your own PNG for this weapon.',
            'Lines':'Set length, thickness and centre gap in pixels.',
            'Dot':'Add a centre dot and change its size.',
            'Outline':'Add a contrasting border to keep the sight visible on bright maps.'}[name])
        tabbuttons[name].pack(side='left',padx=(0,4))
    size=min(384,width-545,max(188,height-300))
    sample=title(right,'')
    sample.pack()
    tools=pane(right);tools.pack(fill='x',pady=7)
    zoom=tk.IntVar(value=1)
    background=tk.StringVar(value='#57616a')
    for color in ('#15171e','#57616a','#c0bdac'):
        sw=button(tools,'  ',lambda col=color:(background.set(col),schedule()),'Preview on another background.')
        sw.configure(bg=color)
        sw.pack(side='left',padx=2)
    for z in (1,2,4):
        button(tools,str(z)+'x',lambda val=z:(zoom.set(val),schedule()),'Change preview magnification only.').pack(side='right',padx=2)
    note=title(right,'',dim);note.configure(wraplength=size,justify='left');note.pack(fill='x')
    title(left,'White = fill     Red = frame     Transparent = empty',dim).pack(anchor='w',pady=(12,0))
    title(left,'28 x 28 grid  /  PNG  /  Local profile only',dim).pack(anchor='w')
    pending=[None]
    def update():
        pending[0]=None
        v=current()
        status='Global' if not slot() else 'Weapon override' if active() else 'Using global'
        if v['Pattern'] and active() not in masks:status+='  /  Import a PNG to replace the cross'
        pic=aim_picture(v,masks.get(active()),zoom.get(),background.get(),size)
        sample.photo=ImageTk.PhotoImage(pic,master=win)
        sample.configure(image=sample.photo)
        note.configure(text=local_text(status,win.help_language)+'  /  '+str(zoom.get())+'x '+local_text('Preview',win.help_language))
        inherit.configure(state='normal' if slot() and active() else 'disabled')
    def schedule():
        if pending[0] is None:pending[0]=win.after(20,update)
    def end(event):
        if event.widget is win and pending[0] is not None:
            win.after_cancel(pending[0]);pending[0]=None
    win.bind('<Destroy>',end,add='+')
    def row(name):
        w=pane(form);w.pack(fill='x',pady=2)
        title(w,name).pack(side='left')
        return w
    def select(k,text,choices):
        choices={local_text(name,win.help_language):v for name,v in choices.items()}
        vals=list(choices)
        el=ttk.Combobox(row(text),values=vals,state='readonly',font=face,width=22)
        el.pack(side='right')
        for j,key in enumerate(vals):
            if choices[key]==current()[k]:el.current(j);break
        else:el.set(str(int(current()[k])))
        def picked(event):
            if k=='Pattern' and choices[el.get()]==1 and active() not in masks:
                build();load();return
            modify(k,choices[el.get()])
            build()
        el.bind('<<ComboboxSelected>>',picked)
    def toggle(k,text):select(k,text,{'Off':0,'On':1})
    def slider(k,text,step=None):
        w=row(text);_,factor,hi,lo=AIM_KEYS[k]
        val=title(w,'%g'%current()[k],dim);val.configure(width=6,anchor='e');val.pack(side='right')
        bar=tk.Scale(w,from_=lo,to=hi,resolution=step or 1/factor,orient='horizontal',showvalue=0,
                     length=198,bg=bg,troughcolor='#323942',fg=fg,activebackground=accent,bd=0,
                     highlightthickness=0,sliderlength=12,width=13)
        bar.set(current()[k])
        def change(x):
            if not bar.winfo_exists() or abs(float(x)-current()[k])<.00001:return
            modify(k,x);val.configure(text='%g'%float(x))
        bar.configure(command=change);bar.pack(side='right',pady=5)
    def build():
        for prefix,swatch in colors.items():
            color=aim_color(current(),prefix)
            r,g,b=bytes.fromhex(color[1:])
            swatch.configure(text=color.upper(),bg=color,activebackground=color,
                             fg='#101216' if 299*r+587*g+114*b>137000 else '#ffffff')
        for w in form.winfo_children():w.destroy()
        v=current()
        for name,b in tabbuttons.items():
            on=name in ('Design','Outline') or not v['Pattern']
            b.configure(state='normal' if on else 'disabled')
            if not on and section.get()==name:section.set('Design')
        for name,b in tabbuttons.items():b.configure(bg='#653632' if name==section.get() else '#303640')
        page=section.get()
        if page=='Design':
            toggle('Draw','Enabled')
            select('Pattern','Source',{'Pixel cross':0,'Local PNG':1})
            slider('Scale','Pixel scale',1)
            slider('InnerAlpha','Fill opacity',.01)
        elif page=='Outline':
            toggle('Outline','Outline')
            if not v['Pattern']:slider('OutlineThickness','Width',1)
            slider('OutlineAlpha','Opacity',.01)
        elif page=='Dot':
            toggle('Dot','Center dot')
            slider('DotSize','Size',1)
            slider('DotAlpha','Opacity',.01)
        else:
            toggle('T','T shape')
            for k in ('Length','Thickness','Gap'):slider(k,k,1)
        schedule()
    tip(choose,'Choose Global for all weapons or edit just one weapon.')
    choose.configure(takefocus=True)
    build()
    def values():
        edits={}
        for i in changed:
            v=models.get(i)
            if i:edits['cg_aimProfile%d'%i]=aim_encode(v) if v else ''
            else:
                for k in v:
                    if k in ('Red','Green','Blue','EdgeRed','EdgeGreen','EdgeBlue') and not ova:continue
                    edits[aim_name(k,ova)]='%g'%v[k]
                if not ova:
                    edits['cg_crosshairRGB']='0x'+aim_color(v,'')[1:]+'FF'
                    edits['cg_crosshairOutlineRGB']='0x'+aim_color(v,'Edge')[1:]+'FF'
            if i in masks or not v:
                for key,data in zip(('Fill','Frame'),masks.get(i,('',''))):
                    edits['cg_aim%s%d'%(key,i)]=data
        return edits
    return values


def run_scene(args,env,ova):
    # The local renderer uses the same one-byte ready channel as a normal
    # OVA launch. Only the preview child may inherit the write end.
    import contextlib
    import subprocess
    win=os.name=='nt'
    flags={}
    if win:
        startup=subprocess.STARTUPINFO()
        startup.dwFlags|=subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow=subprocess.SW_HIDE
        flags.update(startupinfo=startup,creationflags=subprocess.CREATE_NO_WINDOW)
    with contextlib.ExitStack() as closed:
        if ova:
            env['OVA_LAUNCHER_PREVIEW']='1'
            if win:
                import msvcrt
                reader,writer=os.pipe()
                closed.callback(os.close,reader)
                closed.callback(os.close,writer)
                handle=msvcrt.get_osfhandle(writer)
                os.set_handle_inheritable(handle,True)
                startup.lpAttributeList={'handle_list':[handle]}
            else:
                import socket
                reader,writer=socket.socketpair()
                closed.callback(reader.close)
                closed.callback(writer.close)
                handle=writer.fileno()
                flags['pass_fds']=(handle,)
            env['OVA_LAUNCHER_READY_HANDLE']=str(handle)
        try:
            proc=subprocess.run(args,env=env,cwd=Path(args[0]).parent,stdin=subprocess.DEVNULL,
                                stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=60,**flags)
        except subprocess.TimeoutExpired:
            raise ValueError('Map loading timed out. Close the game and retry the preview.') from None
        if ova:
            # No blocking read when startup failed before the first frame.
            if win:
                import ctypes
                count=ctypes.c_ulong()
                ok=ctypes.windll.kernel32.PeekNamedPipe(ctypes.c_void_p(msvcrt.get_osfhandle(reader)),
                    None,0,None,ctypes.byref(count),None)
                signal=os.read(reader,1) if ok and count.value else b''
            else:
                reader.settimeout(.1)
                try:signal=reader.recv(1)
                except TimeoutError:signal=b''
            if signal==b'A':
                raise ValueError('Quake Live assets changed. Recheck them in the launcher.')
            if signal!=b'R':
                raise ValueError('The map did not finish loading. Check the renderer and local assets.')
        if proc.returncode:
            raise ValueError('Graphics preview stopped. Check the renderer and try again.')


def scene_picture(root,game,ql,ova,preset,renderer,profile,receipt=None,pending=False):
    """Run one bounded offline scene in a private home without user scripts."""
    from PIL import Image
    if renderer not in ('vulkan','opengl1','opengl2','opengl','gl1','gl2'):raise ValueError('Renderer')
    if preset not in ('Competitive','Visibility','Balanced','Normal','Cinema','Custom'):raise ValueError('Profile')
    win=os.name=='nt'
    if ova:binary=root/('bin/openvamparena.x64.exe' if win else 'bin/openvamparena.x64')
    else:binary=root/('quakezero.x86_64.exe' if win else 'quakezero.x86_64')
    if not binary.is_file():raise ValueError('Game not installed')
    if not ova and not ql:raise ValueError('Sign in to Steam and install Quake Live first.')
    if not ova:
        import runpy
        base=root.parents[1] if win else root
        desktop=runpy.run_path(str(base/'runtime/desktop/main.py'))
        steam=desktop['Steam']()
        if not steam.sid or not steam.game or steam.game.resolve()!=ql.resolve():
            raise ValueError('Sign in to Steam, then try again.')
    prefix='ova' if ova else 'oq'
    if any(re.search(r'["+\n\r;]',str(x)) for x in (root,ql,tempfile.gettempdir())):raise ValueError('Game path')
    with tempfile.TemporaryDirectory(prefix=prefix+'-preview-') as tmp:
        home=Path(tmp)
        base=home/('openvamparena' if ova else 'baseqz')
        base.mkdir()
        paths=[game/profile] if ova else [game/'qzconfig.cfg',game/'repconfig.cfg']
        paths.append(game/'autoexec.cfg')
        if pending and not ova:paths.append(game/'oq-import.cfg')
        cfg=Config(paths)
        # Read the currently selected profile for each capture. Copy only numeric
        # display state, including the renderer's archived Custom slot. No scripts.
        data={}
        fields=r'(?:ova_graphicsPreset|oq_graphicsProfile)(?:_custom(?:VK|GL1|GL2))?|(?:ova|oq)_(?:graphicsSchema|lastQuality|lastBackend|pendingImportPicmip)|r_[a-z0-9_]+|cg_(?:muzzleflash|marks|wallsparks|fov|drawgun|gun[xyz]|gunskin|weaponmodel_sg|gunoffset|viewsize|gunfov|weaponeffects|trueLightning|shadows|simpleitems|brassTime|railTrailTime)'
        for key,value in cfg.values.items():
            if re.fullmatch(fields,key,re.I) and len(value)<960 and re.fullmatch(r'[0-9+eE.,\-]+',value):
                data[key]=value
        # Let cgame select the SG override or the global crosshair itself.
        # The two PNG masks are encoded cvars, not paths.
        for key,value in cfg.values.items():
            if re.fullmatch(r'cg_(?:hud\w*|aim(?:profile|fill|frame)(?:0|3)|crosshair\w*|draw\w*|show\w*|teamOverlay\w*|weaponBar\w*|bar[xy]|receivedDamage\w*|vampHeal\w*|liveBar|speedometer\w*)',key,re.I):
                if key!='cg_hudfiles' and re.fullmatch(r'[a-zA-Z0-9 .,_+/#=:-]{1,959}',value):data[key]=value
        if not ova:
            # Re-read the list and all of its dependencies on every capture.
            # Copy into a private home, never execute the user's config.
            src=cfg.get('cg_hudFiles')
            if HUD_LOCAL.fullmatch(src) and src.lower().endswith('.txt'):
                assets=Assets(root,None,False)
                try:
                    _,_,files=oq_documents(game/src,game,assets)
                    for path,text in files.items():
                        out=base/path.relative_to(game)
                        out.parent.mkdir(parents=True,exist_ok=True)
                        out.write_text(text,encoding='utf8')
                    data['cg_hudfiles']=src
                except (ValueError,OSError,KeyError,RecursionError):
                    data['cg_hudfiles']='ui/hud.txt'
                finally:assets.close()
        data['cg_draw2d']='1'
        for key in ('r_fullscreen','r_mode','r_customwidth','r_customheight','r_displayrefresh','r_customaspect'):
            data.pop(key,None)
        # The preview must always show a gun. Respect handedness and the SG
        # override, but never request QL resources when running OpenArena.
        if ova and (data.get('cg_weaponmodel_sg') not in ('0','1','2','3') or
                    (not ql and data.get('cg_weaponmodel_sg')=='3')):
            data['cg_weaponmodel_sg']='0'
        for key in ('cg_weaponConfig','cg_weaponConfig_sg'):
            for cmd in cfg.get(key).split(';'):
                match=re.fullmatch(r'\s*(?:seta?\s+)?(cg_(?:gun[xyz]|fov|gunfov|drawgun|viewsize))\s+([-+.\d]{1,14})\s*',cmd,re.I)
                if match:data[match[1].lower()]=match[2]
        if not number(data.get('cg_drawgun','1'),9):data['cg_drawgun']='1'
        (base/('ova-profile.cfg' if ova else 'qzconfig.cfg')).write_text(
            ''.join(f'seta {k} "{v}"\n' for k,v in data.items()),encoding='ascii')
        # Evaluate Cinema's depth and texture filters at full HD before fitting the window.
        cinema=preset=='Cinema'
        width,height=(1920,1080) if cinema else (960,540)
        settings=dict(fs_basepath=root,fs_homepath=home,cl_renderer=renderer,net_enabled=0,
                      s_initsound=0,r_fullscreen=0,r_mode=-1,r_customwidth=width,r_customheight=height,
                      in_mouse=0,com_maxfps=85,com_maxfpsUnfocused=85,com_maxfpsMinimized=85,
                      cg_draw2D=1,name='Preview')
        settings[prefix+'_launcherQuality']='!'+preset.lower()
        if ova:
            settings.update(fs_game='openvamparena',ova_assetSetupDone=1,ova_assetMode='ql' if ql else 'oa',
                            ova_launcherProvider='ql' if ql else 'oa',ova_namePromptDone=1,cl_ovaFirstRunWindow=0)
            settings.update(fs_homeconfigpath=home,fs_homedatapath=home,fs_homestatepath=home)
            if ql:
                if receipt not in ('base','full'):
                    raise ValueError('Finish preparing Quake Live assets in the launcher and reopen the preview.')
                settings.update(fs_qlPath=ql,ova_qlAppearanceInitialized=1,ova_launcherQLReady=receipt)
        else:
            # OQ keeps windowed dimensions independent from fullscreen modes.
            settings.update(fs_steampath=ql,r_windowedMode=-1,r_windowedWidth=width,r_windowedHeight=height)
            # Reuse only local, validated weapon materials. Never import
            # the live user profile or personal scripts into the sandbox.
            import shutil
            desktop['run_service']('weapons/prepare.py',ql,game)
            materials=game/'oq_private_weapons.pk3'
            if materials.is_file() and not materials.is_symlink():
                shutil.copyfile(materials,base/materials.name)
        args=[str(binary)]
        for k,v in settings.items():args.extend(('+set',k,str(v)))
        if not ova and pending and preset=='Custom':
            # Forward only the numeric import header. No binds or user script
            # content may be executed in the preview's temporary home.
            source=game/'oq-import.cfg'
            if source.is_file() and not source.is_symlink():
                with source.open('rb') as stream:parts=stream.read(1536).splitlines()
                if parts and re.fullmatch(rb'// OQCFG2 [0-9a-f]{16} (?:-1|[0-9]{1,2})',parts[0]):
                    numeric=[parts[0]]
                    for line in parts[1:]:
                        if not re.fullmatch(rb'// OQG r_[a-zA-Z0-9_]{1,48} [-.0-9]{1,15}',line):break
                        numeric.append(line)
                    (base/'oq-import.cfg').write_bytes(b'\n'.join(numeric)+b'\n')
                    args+=['+exec','oq-import.cfg']
        args+=['+devmap','campgrounds' if ql else 'slimefac']
        if not ova:args+=['ffa']
        args+=['+wait','95','+team','free','+wait','25']
        # Fixed angle and position for side-by-side comparisons of presets.
        args+=['+setviewpos']+(['-992','192','284','360'] if ql else ['-488','-880','440','75'])
        args+=['+give','weapons','+wait','12','+weapon','3','+wait','85']
        args+=['+screenshot' if cinema else '+screenshotJPEG','preset','+wait','12','+quit']
        env=dict(os.environ)
        if not ova:
            # SDL creates a hidden window for a nonempty value. A zero
            # parent keeps this independent of the replay controller.
            env.update(QUAKEZERO_LAUNCHER='1',QZ_DEMOWINDOW='0')
        if not win:env['LD_LIBRARY_PATH']=str(binary.parent)
        run_scene(args,env,ova)
        images=list(base.glob('screenshots/preset.*'))
        if len(images)!=1:raise ValueError('The renderer did not capture a map image. Try another renderer.')
        with Image.open(images[0]) as image:
            picture=image.convert('RGB')
        if cinema:picture.thumbnail((960,540),Image.Resampling.LANCZOS)
        return picture



# Local launcher profile. Only explicitly supported regular files are read.
# A profile may include private binds and autoexec commands. Never upload it.
def profile_paths(game,ova,profile):
    if ova:return {'settings':game.parent/'launcher.toml','config':game/profile,'autoexec':game/'autoexec.cfg'}
    return {'settings':game.parent/'desktop.json','config':game/'qzconfig.cfg','autoexec':game/'autoexec.cfg',
            'repconfig':game/'repconfig.cfg','import':game/'oq-import.cfg','renderer':game.parent/'renderer'}

def read_local(path):
    if path.resolve()!=path.absolute() or path.is_symlink():raise ValueError('Use the original profile folder.')
    if not path.exists():return None
    if not path.is_file() or path.stat().st_size>8000000:raise ValueError('Invalid profile component')
    return path.read_bytes()

def profile_bytes(game,ova,profile):
    import json,base64
    files=profile_paths(game,ova,profile)
    if not ova:
        for name in ('config','repconfig','import'):
            key=Config([files[name]]).get('cg_hudFiles')
            if not HUD_LOCAL.fullmatch(key) or not key.lower().endswith('.txt'):continue
            try:refs=oq_references(read_hud(game/key,32768))
            except (OSError,ValueError):continue
            files[key]=game/key
            for ref in refs:
                if HUD_LOCAL.fullmatch(ref):files[ref]=game/ref
    parts={}
    for k,f in files.items():
        b=read_local(f)
        if b is not None:parts[k]=base64.b64encode(b).decode('ascii')
    if sum(map(len,parts.values()))>32000000:raise ValueError('Profile too large')
    return json.dumps({'format':1,'game':'OVA' if ova else 'OQ','files':parts},indent=2).encode()

def restore_profile(path,game,ova,profile):
    import json,base64
    if path.stat().st_size>32100000:raise ValueError('Profile too large')
    obj=json.loads(path.read_bytes())
    if obj.get('format')!=1 or obj.get('game')!=('OVA' if ova else 'OQ'):raise ValueError('Wrong game or profile version')
    files=profile_paths(game,ova,profile)
    data={}
    for k,encoded in obj['files'].items():
        if not ova and HUD_LOCAL.fullmatch(k):files[k]=game/k
        if k not in files:raise ValueError('Unknown profile component')
        buf=base64.b64decode(encoded,validate=True)
        if len(buf)>8000000 or b'\x00' in buf:raise ValueError('Invalid profile component')
        data[k]=buf
    if 'settings' not in data:raise ValueError('Missing launcher settings')
    if ova:
        import tomllib
        opts=tomllib.loads(data['settings'].decode('utf8'))
        if opts.get('quality') not in range(6):raise ValueError('Invalid preset')
    elif not isinstance(json.loads(data['settings']),dict):raise ValueError('Invalid launcher settings')
    previous={k:read_local(f) for k,f in files.items()}
    before=game.parent/('before-restore-'+str(time.time_ns())+('.ovaprofile' if ova else '.oqprofile'))
    atomic(before,profile_bytes(game,ova,profile))
    done=[]
    try:
        for k,f in files.items():
            if previous[k]==data.get(k):continue
            if previous[k]!=read_local(f):raise ValueError('Profile changed on disk')
            atomic(f,data.get(k,b''))
            done.append(k)
    except Exception:
        for k in reversed(done):atomic(files[k],previous[k] or b'')
        raise
    return before

def profile_action(parent,page,game,ova,profile,language):
    from tkinter import filedialog,messagebox
    import subprocess
    tr=lambda name:local_text(name,language)
    files=profile_paths(game,ova,profile)
    if page in ('config','autoexec'):
        f=files[page]
        if read_local(f) is None:
            f.parent.mkdir(exist_ok=True,parents=True)
            with f.open('xb') as stream:stream.write(b'// Local settings\n')
        if os.name=='nt':subprocess.Popen(['notepad.exe',str(f)])
        else:subprocess.Popen(['xdg-open',str(f)],start_new_session=True)
        return False
    ext='.ovaprofile' if ova else '.oqprofile'
    args=dict(parent=parent,defaultextension=ext,filetypes=[('OpenVampArena' if ova else 'OverQuake','*'+ext)])
    if page=='export':
        name=filedialog.asksaveasfilename(title=tr('Save profile'),**args)
        if name:
            if not name.lower().endswith(ext):name+=ext
            atomic(Path(name),profile_bytes(game,ova,profile))
        return False
    name=filedialog.askopenfilename(title=tr('Load profile'),**args)
    if not name:return False
    if not messagebox.askyesno(tr('Load profile'),tr('Replace your settings and autoexec? Only load your own profiles. A backup will be saved.'),parent=parent):return False
    backup=restore_profile(Path(name),game,ova,profile)
    messagebox.showinfo(tr('Load profile'),tr('Backup')+'\n'+str(backup),parent=parent)
    return True

BIND_LINE=re.compile(rb'(?im)^[ \t]*(unbindall|unbind|bind)\b[ \t]*(?:"([^"\r\n]+)"|([^\s";]+))?[ \t]*(?:"([^"\r\n]*)"|([^";\r\n]*?))[ \t]*(?://[^\r\n]*)?\r?$')
def keymap(cfg):
    result={}
    for data in cfg.files.values():
        for m in BIND_LINE.finditer(data):
            verb=m[1].lower()
            key=(m[2] or m[3] or b'').decode('ascii','ignore').upper()
            if verb==b'unbindall':result.clear()
            elif verb==b'unbind':result.pop(key,None)
            elif key:result[key]=(m[4] or m[5] or b'').decode('utf8','replace')
    return result

def save_bindings(cfg,before,after,script_actions=None):
    changed={key for key in set(before)|set(after) if before.get(key)!=after.get(key)}
    if not changed:return
    for key in changed:
        if not re.fullmatch(r'[A-Z0-9_.,/=\[\]\-+]+',key):raise ValueError('Unsupported key '+key)
        if ';' in after.get(key,'') and (not script_actions or script_actions.get(key)!=after[key]):raise ValueError('Invalid bind')
        if re.search(r'["\\\r\n]',after.get(key,'')) or len(after.get(key,'').encode())>900:raise ValueError('Invalid bind')
    # Remove only assignments for changed keys. An imported CFG may run last.
    first=next(iter(cfg.files))
    pending={}
    for f,src in cfg.files.items():
        if (read_local(f) or b'')!=src:raise ValueError('Configuration changed. Reopen Input.')
        def drop(m):
            key=(m[2] or m[3] or b'').decode('ascii','ignore').upper()
            return b'' if key in changed else m[0]
        out=BIND_LINE.sub(drop,src)
        if f==first or f.name=='oq-import.cfg' and re.search(rb'(?im)^\s*unbindall\b',src):
            out=out.rstrip(b'\r\n')+b'\n'
            for k in sorted(changed):
                out+=(('bind '+k+' "'+after[k]+'"') if k in after else 'unbind '+k).encode()+b'\n'
        if out!=src:pending[f]=out
    for path,data in pending.items():atomic(path,data)
    cfg.files.update(pending)

def capture_key(win,name,put,tr):
    import tkinter as tk
    bg,fg="#191b21","#ecedf2"
    popup=editor_window(win,bg=bg);popup.title(tr(name));popup.transient(win)
    tk.Label(popup,text=tr('Press a key or mouse button. Esc cancels.'),bg=bg,fg=fg,font=('Segoe UI',12),padx=24,pady=36).pack()
    def capture(e):
        if e.type==tk.EventType.KeyPress:
            name=e.keysym.upper()
            if name=='ESCAPE':popup.destroy();return 'break'
            key={'SPACE':'SPACE','RETURN':'ENTER','CONTROL_L':'CTRL','CONTROL_R':'CTRL','SHIFT_L':'SHIFT','SHIFT_R':'SHIFT','ALT_L':'ALT','ALT_R':'ALT','UP':'UPARROW','DOWN':'DOWNARROW','LEFT':'LEFTARROW','RIGHT':'RIGHTARROW','PRIOR':'PGUP','NEXT':'PGDN','SEMICOLON':'SEMICOLON','PERIOD':'.','COMMA':',','MINUS':'-','EQUAL':'=','SLASH':'/','KP_ENTER':'KP_ENTER'}.get(name,name)
            if not re.fullmatch(r'[A-Z0-9.,=/\-]|F(?:[1-9]|1[0-5])|(?:UP|DOWN|LEFT|RIGHT)ARROW|SPACE|ENTER|ALT|CTRL|SHIFT|TAB|BACKSPACE|HOME|END|PGUP|PGDN|PAUSE|CAPSLOCK|SEMICOLON|KP_ENTER|INS|DEL',key):
                key={'INSERT':'INS','DELETE':'DEL'}.get(name)
        elif e.type==tk.EventType.MouseWheel:key='MWHEELUP' if e.delta>0 else 'MWHEELDOWN'
        else:key={1:'MOUSE1',2:'MOUSE3',3:'MOUSE2',4:'MWHEELUP',5:'MWHEELDOWN',8:'MOUSE4',9:'MOUSE5'}.get(e.num)
        if key:popup.destroy();put(key)
        return 'break'
    for evt in ('<KeyPress>','<ButtonPress>','<MouseWheel>'):popup.bind(evt,capture)
    popup.grab_set();popup.focus_set();popup.wait_window();win.grab_set()


BASE_RANGES=[(32, 126), (160, 591), (880, 887), (890, 895), (900, 906), (908, 908), (910, 929), (931, 993), (1008, 1327), (7680, 7935), (8192, 8292), (8294, 8303), (8352, 8384), (8448, 8527), (8722, 8722), (9749, 9749), (9785, 9785), (9888, 9888), (9989, 9989), (10024, 10024), (10060, 10060), (10084, 10084), (127866, 127867), (127881, 127881), (127918, 127918), (127942, 127942), (128077, 128079), (128123, 128123), (128125, 128125), (128128, 128128), (128148, 128148), (128169, 128170), (128175, 128175), (128293, 128293), (128512, 128519), (128521, 128567), (128577, 128580), (128588, 128588), (128591, 128591), (128640, 128640), (129296, 129303), (129312, 129317), (129319, 129327), (129392, 129393), (129395, 129395), (129397, 129398), (129402, 129402), (129488, 129488)]

def font_codes(data):
    """Read the Unicode coverage of local SFNT fonts (cmap formats 4 and 12)."""
    def u16(i):return struct.unpack_from('>H',data,i)[0]
    def u32(i):return struct.unpack_from('>I',data,i)[0]
    base=next((u32(i+8) for i in range(12,12+16*u16(4),16) if data[i:i+4]==b'cmap'),None)
    if base is None:return
    seen=set()
    for i in range(base+4,base+4+8*u16(base+2),8):
        if u16(i)!=0 and not (u16(i)==3 and u16(i+2) in (1,10)):continue
        table=base+u32(i+4)
        if table in seen:continue
        seen.add(table)
        if u16(table)==12:
            last=-1
            for pos in range(table+16,table+16+12*u32(table+12),12):
                lo,hi,start=struct.unpack_from('>III',data,pos)
                if not last<lo<=hi<=0x10ffff:break
                yield from range(lo+int(not start),hi+1)
                last=hi
        elif u16(table)==4:
            n=u16(table+6)//2
            last=-1
            for j in range(n):
                p=table+14+2*j
                hi=u16(p)
                lo=u16(p+2+2*n)
                if lo<=last or lo>hi:break
                last=hi
                delta=u16(p+2+4*n)
                ref=p+2+6*n
                off=u16(ref)
                for c in range(lo,hi+1):
                    glyph=u16(ref+off+2*(c-lo)) if off else c
                    if glyph and (glyph+delta)&65535:yield c


def symbol_codes(root,ql,ova):
    import unicodedata
    if ova:
        # Base ranges generated from ova_rx097_unicode_atlas.h.
        codes={c for lo,hi in BASE_RANGES for c in range(lo,hi+1)}
        with zipfile.ZipFile(root/'openvamparena/ova10.pk3') as z:
            data=z.read('fonts/ova_unicode_supplement.dat')
            codes.update(x[0] for x in struct.iter_unpack('<I32x',data))
    else:
        codes=set(range(32,127))
        if ql and (ql/'baseq3/pak00.pk3').is_file():
            with zipfile.ZipFile(ql/'baseq3/pak00.pk3') as z:
                for font in ('fonts/notosans-regular.ttf','fonts/droidsansfallbackfull.ttf'):
                    if font in z.namelist() and z.getinfo(font).file_size<32*1024*1024:
                        codes.update(font_codes(z.read(font)))
    return ''.join(chr(c) for c in sorted(codes) if 32<c<=0x10ffff and chr(c).isprintable()
                   and chr(c) not in '"\\;^' and unicodedata.category(chr(c))[0] not in 'CZ')


def symbol_picker(parent,root,ql,ova,language):
    import tkinter as tk
    import unicodedata
    tr=lambda key:local_text(key,language)
    chars=symbol_codes(root,ql,ova)
    bg='#191b21'
    win=editor_window(parent,bg=bg)
    win.title('Unicode')
    win.help_language=language
    search=tk.StringVar()
    value=tk.StringVar()
    status=tk.StringVar()
    pos=0
    items=chars
    result=''
    top=tk.Frame(win,bg=bg)
    top.pack(fill='x',padx=12,pady=10)
    tk.Label(top,text=tr('Search')+'   /   U+2605',bg=bg,fg='white').pack(side='left')
    entry=tk.Entry(top,textvariable=search,width=29)
    entry.pack(side='left',padx=8)
    tk.Label(top,textvariable=status,bg=bg,fg='#9ce2ce').pack(side='left')
    grid=tk.Frame(win,bg=bg)
    grid.pack(padx=12)
    buttons=[]
    face='Segoe UI Symbol' if os.name=='nt' else 'DejaVu Sans'
    def add(i):value.set(value.get()+items[pos+i])
    for i in range(160):
        button=tk.Button(grid,font=(face,-17),bg='#303640',fg='white',relief='flat',width=2,
                         padx=3,pady=3,command=lambda i=i:add(i),takefocus=False)
        button.grid(row=i//20,column=i%20,padx=1,pady=1)
        buttons.append(button)
    def redraw(offset=0):
        nonlocal pos
        pos=max(0,min(pos+offset,max(0,(len(items)-1)//160)*160))
        status.set(f'{pos+1 if items else 0} - {min(len(items),pos+160)} / {len(items)}')
        for i,b in enumerate(buttons):
            ch=items[pos+i:pos+i+1]
            b.configure(text=ch,state='normal' if ch else 'disabled')
    def find(*_):
        nonlocal pos,items
        query=search.get().strip().upper()
        if not query:items=chars
        elif query.startswith('U+'):items=''.join(ch for ch in chars if f'U+{ord(ch):04X}'.startswith(query))
        else:items=''.join(ch for ch in chars if query in unicodedata.name(ch,'') or ch.upper()==query)
        pos=0
        redraw()
    search.trace_add('write',find)
    line=tk.Frame(win,bg=bg)
    line.pack(fill='x',padx=12,pady=12)
    for name,n in [('<',-160),('>',160)]:
        tk.Button(line,text=name,width=4,command=lambda n=n:redraw(n)).pack(side='left')
    tk.Entry(line,textvariable=value,font=(face,-19),state='readonly').pack(side='left',fill='x',expand=True,padx=8)
    def confirm():
        nonlocal result
        result=value.get()
        win.destroy()
    tk.Button(line,text=tr('Clear'),command=lambda:value.set('')).pack(side='left',padx=4)
    tk.Button(line,text=tr('Insert'),command=confirm,bg='#df4734',fg='white').pack(side='right')
    win.bind('<Escape>',lambda e:win.destroy())
    win.bind('<Return>',lambda e:confirm())
    for key,step in [('Prior',-160),('Next',160),('Button-4',-160),('Button-5',160)]:
        win.bind('<'+key+'>',lambda e,n=step:redraw(n))
    win.bind('<MouseWheel>',lambda e:redraw(-160 if e.delta>0 else 160))
    redraw()
    win.grab_set()
    entry.focus_set()
    win.wait_window()
    if parent.winfo_viewable():parent.grab_set()
    return result


def styled_text(box,root,ql,ova,language,initial,limit):
    import tkinter as tk
    tr=lambda key:local_text(key,language)
    bg='#191b21'
    value=tk.StringVar(value=initial)
    entry=tk.Entry(box,textvariable=value,width=56,font=('Segoe UI',-18),relief='flat',
                   bg='#101115',fg='white',insertbackground='white',exportselection=False)
    entry.pack(fill='x',ipady=7,pady=8)
    preview=tk.Text(box,height=2,width=52,font=('Segoe UI',-21),relief='flat',wrap='char',
                    bg='#343944',fg='white',padx=10,pady=8,takefocus=False)
    preview.pack(fill='x')
    colors=['#000000','#ff4444','#43ef51','#ffed28','#466bff','#23ebff','#ff37ff','#ffffff','#ff8818','#a0a0a0']
    line=tk.Frame(box,bg=bg)
    line.pack(fill='x',pady=10)
    def insert(token):
        if not token:return
        if entry.selection_present():
            a,b=entry.index('sel.first'),entry.index('sel.last')
            # Entry indices count UTF-16 units on Tk 8.6.
            part=entry.get()
            a_text=entry.tk.call('string','range',part,0,a-1)
            selected=entry.tk.call('string','range',part,a,b-1)
            previous=re.findall(r'\^[0-9]',a_text)
            if re.fullmatch(r'\^\d',token):
                token+=re.sub(r'\^[0-9]','',selected)+(previous[-1] if previous else '^7')
            entry.delete(a,b)
            entry.icursor(a)
        entry.insert('insert',token)
        entry.focus_set()
    for j,col in enumerate(colors):
        preview.tag_configure(str(j),foreground=col)
        tk.Button(line,text=str(j),width=3,bg=col,fg='white' if j in (0,4) else 'black',relief='flat',
                  command=lambda j=j:insert('^'+str(j))).pack(side='left',padx=2)
    tk.Button(line,text='Unicode',command=lambda:insert(symbol_picker(box.winfo_toplevel(),root,ql,ova,language))).pack(side='left',padx=6)
    tk.Button(line,text=tr('Clear style'),command=lambda:value.set(re.sub(r'\^[0-9]','',value.get()))).pack(side='left',padx=4)
    hint=tk.Label(box,bg=bg,fg='#b7c2cf',anchor='w')
    hint.pack(fill='x')
    def refresh(*_):
        preview.configure(state='normal')
        preview.delete('1.0','end')
        ink='7'
        for s in re.split(r'(\^[0-9])',value.get()):
            if re.fullmatch(r'\^[0-9]',s):ink=s[1]
            else:preview.insert('end',s,ink)
        preview.configure(state='disabled')
        size=len(value.get().encode())
        hint.configure(text=tr('Select text to colour it.')+f'    {size} / {limit} bytes',fg='#ff9183' if size>limit else '#b7c2cf')
    value.trace_add('write',refresh)
    entry.focus_set()
    refresh()
    return value


def say_editor(parent,root,ql,ova,language,binds):
    import tkinter as tk
    from tkinter import messagebox
    tr=lambda key:local_text(key,language)
    bg='#191b21'
    win=editor_window(parent,bg=bg)
    win.title(tr('Chat binds'))
    win.help_language=language
    win.transient(parent)
    win.grab_set()
    box=tk.Frame(win,bg=bg)
    box.pack(fill='both',expand=True,padx=18,pady=14)
    items=tk.Listbox(box,height=5,bg='#101115',fg='white',exportselection=False,font=('Segoe UI',-14))
    items.pack(fill='x',pady=6)
    line=tk.Frame(box,bg=bg)
    line.pack(fill='x')
    key=tk.StringVar(value=tr('Choose key'))
    team=tk.BooleanVar()
    original=None
    mapped=[]
    def refresh():
        items.delete(0,'end')
        mapped.clear()
        for k,cmd in sorted(binds.items()):
            if re.fullmatch(r'(?i)say(?:_team)? [^";\\\r\n]+',cmd):
                mapped.append(k)
                items.insert('end',k+'     '+cmd)
    def load(event):
        nonlocal original
        if not items.curselection():return
        original=mapped[items.curselection()[0]]
        key.set(original)
        cmd,text=binds[original].split(' ',1)
        team.set(cmd.lower()=='say_team')
        value.set(text)
    def pick():capture_key(win,tr('Choose key'),key.set,tr)
    tk.Button(line,textvariable=key,command=pick,width=18).pack(side='left')
    tk.Checkbutton(line,text=tr('Team only'),variable=team,bg=bg,fg='white',selectcolor='#303640').pack(side='left',padx=8)
    value=styled_text(box,root,ql,ova,language,'',140)
    def clear():
        nonlocal original
        original=None
        items.selection_clear(0,'end')
        key.set(tr('Choose key'))
        value.set('')
    def apply(remove=False):
        k=key.get()
        msg=value.get().strip()
        if remove:
            if original:binds.pop(original,None)
        else:
            if k==tr('Choose key'):
                pick()
                k=key.get()
                if k==tr('Choose key'):return
            if not msg or len(msg.encode())>140 or re.search(r'[";\\\x00-\x1f]|//',msg):
                messagebox.showerror(tr('Chat binds'),tr('Check message and length.'),parent=win)
                return
            if k!=original and k in binds and not messagebox.askyesno(tr('Replace binding'),k+'   '+binds[k],parent=win):return
            if original and original!=k:binds.pop(original,None)
            binds[k]=('say_team ' if team.get() else 'say ')+msg
        refresh()
        clear()
    items.bind('<<ListboxSelect>>',load)
    bar=tk.Frame(box,bg=bg)
    bar.pack(fill='x',pady=12)
    for title,cmd in [('New',clear),('Clear',lambda:apply(True)),('Apply',apply),('Close',win.destroy)]:
        tk.Button(bar,text=tr(title),command=cmd,bg='#df4734' if title=='Apply' else '#303640',
                  fg='white',width=12,pady=5,relief='flat').pack(side='left',padx=3)
    tk.Label(box,text=tr('Apply each message, then save in Input.'),bg=bg,fg='#9ce2ce').pack(anchor='w')
    refresh()
    win.wait_window()
    parent.grab_set()



def guide_entries():
    import json
    return json.loads(Path(__file__).with_name('cvars.json').read_text('utf8'))

def guide_hover(widget,getkey,language,entries=None):
    import tkinter as tk
    catalog={k.lower():(k,*v) for k,v in (entries or guide_entries()).items()}
    state={}
    def close(event=None):
        if state.get('job'):widget.after_cancel(state.pop('job'))
        if state.get('tip'):state.pop('tip').destroy()
        state.clear()
    def show(key):
        state.pop('job',None)
        if not widget.winfo_exists() or key not in catalog:return
        name,group,desc,default=catalog[key]
        desc=guide_description(desc,language)
        box=state['tip']=editor_window(widget,bg='#343e4b')
        box.overrideredirect(True)
        tk.Label(box,text=name+'    /    '+group,bg='#242933',fg='#92e2d0',anchor='w',padx=12,pady=6).pack(fill='x',padx=1,pady=(1,0))
        tk.Label(box,text=desc+('\n'+local_text('Default',language)+'   '+default if default else ''),
            justify='left',bg='#1d2129',fg='#eff1f6',wraplength=390,padx=12,pady=9,anchor='w').pack(fill='x',padx=1,pady=(0,1))
        box.update_idletasks()
        x,y=widget.winfo_pointerxy()
        box.geometry('+%d+%d'%(max(0,min(x+16,widget.winfo_screenwidth()-box.winfo_reqwidth()-8)),
            y+19 if y+box.winfo_reqheight()+40<widget.winfo_screenheight() else max(0,y-box.winfo_reqheight()-10)))
        box.deiconify()
    def move(e):
        i=widget.identify_row(e.y) if hasattr(widget,'identify_row') else widget.nearest(e.y)
        if i=='' or (isinstance(i,int) and not widget.size()):close();return
        key=getkey(i).lower()
        if key==state.get('key'):return
        close()
        state.update(key=key,job=widget.after(460,show,key))
    widget.bind('<Motion>',move,add='+')
    for ev in ('<Leave>','<ButtonPress>','<MouseWheel>','<KeyPress>','<Destroy>'):widget.bind(ev,close,add='+')
    return close

SCOPED_KEYS={True: ('sensitivity', 'cl_mouseaccel', 'cl_mouseacceloffset', 'cl_mouseaccelpower', 'cl_mousesenscap', 'cl_mouseaccelstyle', 'm_cpi', 'm_yaw', 'm_pitch', 'm_filter', 'm_forward', 'm_side', 'cg_fov', 'cg_zoomfov', 'cg_zoomanim', 'cg_zoomanimscale', 'cg_zoomscopesize', 'cg_zoomsensitivity', 'cg_zoomtoggle', 'cg_drawgun', 'cg_gunx', 'cg_guny', 'cg_gunz', 'cg_truelightning', 'cg_autoswitch', 'cg_viewsize', 'cg_drawcrosshair', 'cg_drawcrosshairnames', 'cg_bobup', 'cg_bobpitch', 'cg_bobroll', 'cg_runpitch', 'cg_runroll', 'cg_bobgun', 'cg_lightningstyle', 'cg_drawammowarning', 'cg_drawrewards', 'cg_drawattacker', 'cg_drawspeed', 'cg_speedometer', 'cg_hitbeep', 'cg_killbeep', 'cg_railtrailtime', 'cg_brasstime', 'cg_simpleitems', 'cg_damageplumsize', 'cg_drawplayerawards', 'cg_draw3dicons', 'cg_drawfps', 'cg_lagometer', 'cg_drawtimer', 'cg_drawteamoverlay', 'cg_drawfriend', 'cg_weaponbarstyle'), False: ('sensitivity', 'cl_mouseaccel', 'cl_mouseacceloffset', 'cl_mouseaccelpower', 'cl_mousesenscap', 'm_cpi', 'm_yaw', 'm_pitch', 'm_filter', 'm_forward', 'm_side', 'cg_fov', 'cg_zoomfov', 'cg_zoomsensitivity', 'cg_zoomtoggle', 'cg_zoomscaling', 'cg_zoomanimationtime', 'cg_drawgun', 'cg_gunx', 'cg_guny', 'cg_gunz', 'cg_truelightning', 'cg_autoswitch', 'cg_bob', 'cg_viewsize', 'cg_gunskin', 'cg_drawcrosshair', 'cg_lightningstyle', 'cg_drawammowarning', 'cg_drawrewards', 'cg_drawattacker', 'cg_speedometer', 'cg_drawitempickups', 'cg_hitbeep', 'cg_killbeep', 'cg_railtrailtime', 'cg_brasstime', 'cg_simpleitems', 'cg_draw3dicons', 'cg_drawfps', 'cg_lagometer', 'cg_drawteamoverlay', 'cg_kickscale')}

def cvar_picker(parent,language,cfg,insert,scope=None):
    import tkinter as tk
    from tkinter import ttk
    tr=lambda key:local_text(key,language)
    entries=guide_entries()
    names=sorted((k for k in entries if (k.lower() in scope if scope is not None else
        re.fullmatch('(?i)(?:cg_|m_|s_|cl_|in_|con_|r_)\\w+|sensitivity|color[12]|model|name',k)
        and not re.search('(?i)password|guid|auth|private|token|active$|_path|debug|_rcon|serveraddress|weaponconfig',k))),key=str.casefold)
    win=editor_window(parent,bg='#191b21')
    win.title(tr('Insert Cvar'))
    win.transient(parent)
    box=tk.Frame(win,bg='#191b21');box.pack(padx=16,pady=14,expand=True,fill='both')
    tk.Label(box,text=tr('Find a Cvar   /   Name or prefix'),
             bg='#191b21',fg='#b9c1d0').pack(anchor='w')
    query=tk.StringVar()
    field=tk.Entry(box,textvariable=query,bg='#343b46',fg='white',insertbackground='white',bd=0,font=('Segoe UI',12))
    field.pack(fill='x',ipady=6,pady=6)
    tree=ttk.Treeview(box,columns=('key','value'),show='headings',height=12,selectmode='browse')
    tree.heading('key',text='Cvar',anchor='w')
    tree.heading('value',text=tr('Value'),anchor='w')
    tree.column('key',width=320);tree.column('value',width=150)
    tree.pack(fill='both',expand=True)
    cancel=guide_hover(tree,lambda i:i,language,entries)
    info=tk.StringVar()
    tk.Label(box,textvariable=info,wraplength=445,height=5,bg='#191b21',fg='#b8c7d8',justify='left',anchor='w').pack(fill='x')
    def choose(e=None):
        key=tree.focus()
        if key:
            value=cfg.get(key) or entries[key][2]
            win.destroy()
            insert(key,value)
        return 'break'
    def update(*a):
        cancel()
        q=query.get().strip().lower()
        tree.delete(*tree.get_children())
        matches=[k for k in names if q in k.lower()]
        matches.sort(key=lambda k:0 if k.lower().startswith(q) else 1 if k.lower().split('_',1)[-1].startswith(q) else 2)
        for k in matches:tree.insert('','end',iid=k,values=(k,(cfg.get(k) or entries[k][2])[:22]))
        if matches:
            tree.selection_set(matches[0]);tree.focus(matches[0]);tree.see(matches[0])
        else:info.set(tr('No matches'))
    def describe(e):
        if tree.focus() in entries:
            info.set(guide_description(entries[tree.focus()][1],language))
    def keys(e):
        if e.char and e.char.isprintable():
            field.focus_set();field.insert('end',e.char);return 'break'
    tree.bind('<<TreeviewSelect>>',describe)
    tree.bind('<Double-1>',choose)
    tree.bind('<KeyPress>',keys)
    field.bind('<Down>',lambda e:tree.focus_set())
    win.bind('<Return>',choose)
    win.bind('<Escape>',lambda e:win.destroy())
    query.trace_add('write',update)
    update()
    tk.Button(box,text=tr('Insert'),bg='#be2348',fg='white',command=choose,pady=6,bd=0).pack(fill='x')
    win.grab_set();field.focus_set();win.wait_window()
    if parent.winfo_exists():parent.grab_set()

def script_parts(entry):
    """Build inert definitions plus a single key action. No evaluation by Tk."""
    kind,text=entry['kind'],entry['body'].strip()
    if not text or len(text.encode())>3000 or re.search(r'[\x00-\x08\x0b-\x1f\\]|//',text):raise ValueError('Check text and length')
    if kind in ('say','say_team'):
        if len(text.encode())>140 or re.search('[;"\n]',text):raise ValueError('Invalid chat message')
        return {},kind+' '+text
    defs={}
    commands=[]
    for line in text.splitlines():
        if not line.strip():continue
        m=re.fullmatch(r'\s*(alias|seta?)\s+([+\-]?[A-Za-z_][\w.-]{0,28})\s+"([^"]+)"\s*',line,re.ASCII|re.I)
        if m:
            verb,key,body=m.groups()
            if key.lower() in defs or re.match(r'(?i)[+-]?(?:cg|r|cl|s|com|fs|sv|net|ui|in|m|g|vm|oq|ova)_',key) or key.lower() in ('name','model','password','sensitivity','bind','exec','quit','connect','vstr','alias','set','seta','+attack','-attack'):
                raise ValueError('Reserved or duplicate name   '+key)
            if len(body.encode())>240:raise ValueError('Definition too long')
            defs[key.lower()]=('alias' if verb.lower()=='alias' else 'seta',key,body)
        elif '"' in line or re.match(r'(?i)\s*(alias|bind|unbindall|unbind)\b',line):
            raise ValueError('Use one definition per line and a final action without bind.')
        else:commands.append(line.strip().strip(';'))
    action='; '.join(commands)
    if not action and defs:
        verb,key,_=next(iter(defs.values()))
        action=key if verb=='alias' else 'vstr '+key
    if not action or len(action.encode())>240:raise ValueError('Check key action (1–240 bytes)')
    return defs,action

def check_script(entry,cfg,catalog):
    defs,action=script_parts(entry)
    if entry['kind']!='script':return []
    catalog={k.lower() for k in catalog}
    notes=[]
    def walk(line,path):
        if len(path)>16:raise ValueError('Too many nested commands')
        for piece in line.split(';'):
            bits=piece.strip().split()
            if not bits:continue
            verb=bits[0].lower()
            if verb in ('vstr','set','seta','toggle','exec') and len(bits)<2:raise ValueError(piece)
            target=bits[1].lower() if verb=='vstr' else verb
            if target in defs:
                if target in path:raise ValueError('Loop   '+' > '.join(path+[target]))
                if (verb=='vstr')!=(defs[target][0]=='seta'):raise ValueError('Check alias / vstr   '+piece)
                walk(defs[target][2],path+[target])
            elif verb=='vstr':
                if not cfg.get(target):notes.append(piece)
            elif verb=='exec':
                arg=bits[1]
                if not re.fullmatch(r'[\w-]+(?:/[\w-]+)*(?:\.cfg)?',arg):raise ValueError('Invalid exec')
                if not (next(iter(cfg.files)).parent/Path(arg).with_suffix('.cfg')).is_file():notes.append(arg)
            elif verb=='weapon':
                if len(bits)<2 or not re.fullmatch(r'(?i)toggle|[1-9]|1[0-4]',bits[1]):notes.append(piece)
            elif verb=='wait':
                if len(bits)>1 and not bits[1].isdigit():notes.append(piece)
            elif verb in ('quit','connect','unbindall','bind','unbind','setu','sets','writeconfig','disconnect','cvar_restart','vid_restart','alias','unaliasall','execq'):raise ValueError('Unsupported command   '+verb)
            elif verb in ('set','seta','toggle'):
                if bits[1].lower() not in catalog|defs.keys():notes.append(bits[1])
            elif verb not in catalog and not re.fullmatch(r'[+-](attack|forward|back|moveleft|moveright|moveup|movedown|speed|zoom|button\d+|scores|acc)|say|say_team|echo|weapnext|weapprev|ready|kill|team|messagemode2?',verb):notes.append(verb)
    walk(action,[])
    for key,(verb,_,body) in defs.items():
        if key in catalog:raise ValueError('Name already in use   '+key)
        if key.startswith('+') and '-'+key[1:] not in defs:notes.append('-'+key[1:])
        walk(body,[key])
    return list(dict.fromkeys(notes))

class BindBook:
    def __init__(self,cfg,binds):
        import json
        self.cfg,self.binds=cfg,binds
        self.path=next(iter(cfg.files)).parent/'launcher-binds.json'
        self.source=read_local(self.path) or b''
        self.entries=json.loads(self.source) if self.source else {}
        if not isinstance(self.entries,dict):raise ValueError('Invalid bind library')
        self.original=self.entries.copy()
    def update(self,old,name,entry):
        trial=self.entries.copy()
        binds=self.binds.copy()
        prev=trial.pop(old,None)
        if prev and prev['enabled']:
            k=prev['key']
            if binds.get(k)==script_parts(prev)[1]:
                if prev.get('previous'):binds[k]=prev['previous']
                else:binds.pop(k,None)
        if entry:
            if not name or len(name)>40 or name.casefold() in (k.casefold() for k in trial):raise ValueError('Check name')
            k=entry['key']
            if not k or not re.fullmatch(r'[A-Z0-9_.,/=\[\]\-+]+',k):raise ValueError('Choose key')
            defs,action=script_parts(entry)
            if entry['enabled']:
                for label,x in trial.items():
                    if x['enabled'] and (x['key']==k or defs.keys() & script_parts(x)[0].keys()):raise ValueError('Conflict   '+label)
                entry=dict(entry,previous=binds.get(k,''))
                binds[k]=action
            trial[name]=entry
        self.entries=trial
        self.binds.clear();self.binds.update(binds)
    def save(self,before):
        import json
        for name,row in list(self.entries.items()):
            if row['enabled'] and self.binds.get(row['key'])!=script_parts(row)[1]:
                self.entries[name]=dict(row,enabled=False)
        if self.entries==self.original:
            save_bindings(self.cfg,before,self.binds)
            return
        if (read_local(self.path) or b'')!=self.source:raise ValueError('Reopen Input')
        def active(entries):
            return {k:v for row in entries.values() if row['enabled'] for k,v in script_parts(row)[0].items()}
        old,new=active(self.original),active(self.entries)
        first=next(iter(self.cfg.files))
        pattern=re.compile(rb'(?im)^[ \t]*(alias|seta?)\s+"?([+\w.-]+)"?\s+"([^"\r\n]*)"[ \t]*\r?$')
        def strip(src):
            def repl(m):
                key=m[2].decode().lower()
                if key not in new and key not in old:return m[0]
                if key not in old or old[key][2]!=m[3].decode('utf8','replace'):
                    if key in new:raise ValueError('Definition changed or already exists   '+key)
                    return m[0]
                return b''
            return pattern.sub(repl,src)
        for src in self.cfg.files.values():strip(src)
        original=dict(self.cfg.files)
        try:
            allowed={row['key']:script_parts(row)[1] for row in self.entries.values() if row['enabled'] and row['kind']=='script'}
            for row in self.original.values():
                if row.get('enabled') and row.get('previous') and row['key'] not in allowed:
                    allowed[row['key']]=row['previous']
            save_bindings(self.cfg,before,self.binds,allowed)
            for f,src in list(self.cfg.files.items()):
                data=strip(src)
                if f==first and new:
                    data=data.rstrip(b'\r\n')+b'\n'+''.join(f'{verb} {k} "{value}"\n' for verb,k,value in new.values()).encode()
                if data!=src:atomic(f,data);self.cfg.files[f]=data
            atomic(self.path,(json.dumps(self.entries,indent=2)+'\n').encode())
        except Exception:
            for f,data in original.items():
                if self.cfg.files[f]!=data and read_local(f)==self.cfg.files[f]:atomic(f,data)
            self.cfg.files.update(original)
            raise

def script_editor(parent,book,language,ova):
    import tkinter as tk
    from tkinter import ttk,messagebox
    tr=lambda key:local_text(key,language)
    bg='#191b21';accent='#be2348' if ova else '#df4734'
    win=editor_window(parent,bg=bg)
    win.title(tr('Scripts and chat binds'))
    win.transient(parent)
    box=tk.Frame(win,bg=bg);box.pack(padx=16,pady=16)
    tree=ttk.Treeview(box,columns=('name','key','mode'),show='headings',height=14,selectmode='browse')
    for key,label,width in [('name',tr('Entry name'),155),('key',tr('Key'),80),('mode',tr('Status'),78)]:
        tree.heading(key,text=label,anchor='w');tree.column(key,width=width)
    tree.grid(row=0,column=0,sticky='ns')
    scroll=ttk.Scrollbar(box,orient='vertical',command=tree.yview)
    tree.configure(yscrollcommand=scroll.set)
    scroll.grid(row=0,column=1,sticky='ns')
    panel=tk.Frame(box,bg=bg);panel.grid(row=0,column=2,padx=(16,0),sticky='ns')
    for col,caption in enumerate((tr('Type'),tr('Entry name'),tr('Key'))):
        tk.Label(panel,text=caption,bg=bg,fg='#aeb9cb',anchor='w').grid(row=0,column=col,sticky='ew',padx=(6 if col==1 else 0,0),pady=(0,4))
    name=tk.StringVar();key=tk.StringVar()
    kinds=('script','say','say_team')
    mode=ttk.Combobox(panel,values=(tr('Script'),tr('Chat'),tr('Team chat')),state='readonly',width=12)
    mode.grid(row=1,column=0,sticky='ew')
    title=tk.Entry(panel,textvariable=name,bg='#303640',fg='white',insertbackground='white',bd=0,width=23)
    title.grid(row=1,column=1,ipady=6,padx=6,sticky='ew')
    tk.Button(panel,textvariable=key,command=lambda:capture_key(win,tr('Key'),key.set,lambda t:local_text(t,language)),bg='#343b46',fg='white',bd=0,pady=4,width=13).grid(row=1,column=2,sticky='ew')
    note=tk.StringVar()
    tk.Label(panel,textvariable=note,bg=bg,fg='#aeb9cb',justify='left',anchor='w',wraplength=450,height=3).grid(row=2,column=0,columnspan=3,sticky='ew')
    body=tk.Text(panel,width=52,height=9,bg='#101216',fg='white',insertbackground='white',font=('Consolas',11),padx=8,pady=8,bd=0,undo=True)
    body.grid(row=3,column=0,columnspan=3,sticky='nsew')
    row=tk.Frame(panel,bg=bg);row.grid(row=4,column=0,columnspan=3,sticky='ew',pady=(9,0))
    def button(container,text,cmd,color='#343b46'):
        b=tk.Button(container,text=text,command=cmd,bg=color,fg='white',bd=0,padx=9,pady=6)
        b.pack(side='left',padx=(0,5))
        return b
    current=None;labels=[];baseline=None
    def draft():
        return (name.get(),key.get(),mode.current(),body.get('1.0','end-1c'))
    def discard():
        return baseline is None or draft()==baseline or messagebox.askyesno(win.title(),
            tr('Discard changes to this entry?'),parent=win,default='no')
    def close():
        if discard():win.destroy()
    def new():
        if discard():
            tree.selection_remove(*tree.selection())
            load();title.focus_set()
    def select(label):
        if label in labels:
            item=str(labels.index(label))
            tree.selection_set(item);tree.focus(item);tree.see(item)
        else:tree.selection_remove(*tree.selection())
    def reload():
        tree.delete(*tree.get_children())
        labels[:]=sorted(book.entries,key=str.casefold)
        for i,label in enumerate(labels):
            rec=book.entries[label]
            tree.insert('','end',iid=str(i),values=(label,rec['key'],tr('On') if rec['enabled'] else tr('Off')))
    def modechange(e=None):
        is_script=mode.current()==0
        for b in row.winfo_children():b.configure(state='normal' if is_script else 'disabled')
        note.set(tr('Enter a name and key above. Definitions first, then the key action on its own line.') if is_script else tr('Message only. No bind or say prefix.'))
    def load(e=None):
        nonlocal current,baseline
        if e:
            if not tree.selection():return
            selected=labels[int(tree.selection()[0])]
            if selected==current:return
            if not discard():select(current);return
            current=selected
        else:current=None
        item=book.entries.get(current,{})
        name.set(current or '');key.set(item.get('key',tr('Choose key')))
        mode.current(kinds.index(item.get('kind','script')))
        body.delete('1.0','end');body.insert('1.0',item.get('body',''))
        modechange()
        baseline=draft()
        body.edit_reset()
        toggle.configure(text=tr('Turn off') if item.get('enabled') else tr('Turn on'),state='normal' if current else 'disabled')
    def template(alias):
        token='usr_'+re.sub('[^A-Za-z0-9_]','_',name.get() or 'zoom')[:24]
        value=('alias +'+token+' "weapon 7; +attack"\nalias -'+token+' "-attack"\n+'+token if alias else 'set '+token+' "weapon 7; cg_fov 100"\nvstr '+token)
        body.insert('insert',('\n' if body.get('1.0','end-1c') else '')+value)
        body.focus_set()
    def add(k,v):body.insert('insert',k+' '+(v or '0'));body.focus_set()
    def apply(op):
        nonlocal current,baseline
        try:
            label=name.get().strip()
            if op=='del':
                if not current or not messagebox.askyesno(win.title(),tr('Delete')+' '+current+'?',parent=win):return
                book.update(current,'',None);label=''
            else:
                enabled=book.entries.get(current,{}).get('enabled',True)
                entry=dict(kind=kinds[mode.current()],key=key.get(),body=body.get('1.0','end-1c').strip(),enabled=not enabled if op=='toggle' else enabled)
                notes=check_script(entry,book.cfg,guide_entries())
                if notes and not messagebox.askyesno(win.title(),tr('Unverified commands. Keep?')+'\n'+'\n'.join(notes[:6]),parent=win):return
                prior=book.binds.get(entry['key'])
                old=book.entries.get(current,{})
                if entry['enabled'] and prior and not (old.get('enabled') and old.get('key')==entry['key'] and script_parts(old)[1]==prior):
                    if not messagebox.askyesno(win.title(),entry['key']+'   '+prior+'\n'+tr('Temporarily replace binding?'),parent=win):return
                book.update(current,label,entry)
            baseline=None
            current=None
            reload()
            if label:select(label);load(True)
            else:load()
        except (ValueError,KeyError) as exc:messagebox.showerror(win.title(),editor_error(exc,language),parent=win)
    button(row,'Alias +',lambda:template(True))
    button(row,'vstr +',lambda:template(False))
    button(row,'Cvar +',lambda:cvar_picker(win,language,book.cfg,add))
    footer=tk.Frame(box,bg=bg);footer.grid(row=1,column=0,columnspan=3,sticky='ew',pady=(14,0))
    button(footer,tr('New'),new)
    toggle=button(footer,'On / Off',lambda:apply('toggle'))
    button(footer,tr('Delete'),lambda:apply('del'))
    button(footer,tr('Apply'),lambda:apply('edit'),accent)
    button(footer,tr('Close'),close)
    win.protocol('WM_DELETE_WINDOW',close)
    win.bind('<Escape>',lambda e:close())
    win.bind('<Control-Return>',lambda e:apply('edit'))
    tk.Label(footer,text=tr('Save changes in Input.'),bg=bg,fg='#9ce2ce').pack(side='right')
    mode.bind('<<ComboboxSelected>>',modechange)
    tree.bind('<<TreeviewSelect>>',load)
    reload();load()
    win.grab_set();title.focus_set();win.wait_window()
    parent.grab_set()

def weapon_config(parent,cfg,ova,current,language):
    import tkinter as tk
    from tkinter import messagebox
    tr=lambda key:local_text(key,language)
    win=editor_window(parent,bg='#191b21')
    win.help_language=language
    win.title(tr('Weapon CFG'))
    win.transient(parent)
    win.grab_set()
    win.columnconfigure(1,weight=1)
    def caption(key,row,color='#e8ecf2'):
        tk.Label(win,text=tr(key),bg='#191b21',fg=color,anchor='w',justify='left',wraplength=755).grid(
            row=row,column=0,columnspan=2,sticky='ew',padx=14,pady=5)
    caption('Common runs first, then the weapon command.',0)
    caption('Example   sensitivity 3; cg_fov 105     /     exec rail.cfg',1,'#a2e6db')
    fields={}
    names=[tr('Common')]+NAMES+([] if ova else ['Heavy Machine Gun'])
    keys=['cg_weaponConfig']+['cg_weaponConfig_'+k for k in IDS+([] if ova else ['hmg'])]
    for row,(key,name) in enumerate(zip(keys,names),3):
        tk.Label(win,text=name,bg='#191b21',fg='#ff9682' if name==current else '#e8ecf2').grid(row=row,column=0,sticky='w',padx=14)
        field=tk.Entry(win,bg='#101216',fg='white',insertbackground='white',relief='flat',width=70)
        field.insert(0,cfg.get(key))
        field.grid(row=row,column=1,sticky='ew',padx=14,pady=2,ipady=3)
        fields[key]=field
        if name==current:field.focus_set()
        tip(field,key)
    from PIL import ImageTk
    profiles,masks=aim_profiles(cfg,ova,len(keys))
    link=tk.StringVar()
    images={}
    for index in range(1,len(keys)):
        if index not in profiles:continue
        pic=aim_picture(profiles[index],masks.get(index),1,'#394350',32)
        images[index]=ImageTk.PhotoImage(pic,master=win)
        badge=tk.Label(win,image=images[index],bg='#394350',bd=0)
        badge.grid(row=index+3,column=2,padx=(0,8))
        badge.bind('<Button-1>',lambda e,key=keys[index]:fields[key].focus_set())
        tip(badge,'cg_aimProfile%d'%index)
    readout=tk.Entry(win,textvariable=link,state='readonly',readonlybackground='#101216',fg='#9ce2ce',
                     relief='flat',font=('Consolas',-12),width=82)
    readout.grid(row=len(keys)+3,column=0,columnspan=3,sticky='ew',padx=14,pady=3,ipady=4)
    tip(readout,'Read-only crosshair from the Crosshair editor. No script is needed.')
    active=fields[keys[names.index(current) if current in names else 0]]
    def focus(widget):
        nonlocal active
        active=widget
        index=list(fields.values()).index(widget)
        if index and index in profiles:
            link.set('seta cg_aimProfile%d "%s"'%(index,cfg.get('cg_aimProfile%d'%index)))
        else:link.set(tr('Global crosshair'))
        for field in fields.values():field.configure(bg='#49282f' if field is widget else '#101216')
    for field in fields.values():
        field.bind('<FocusIn>',lambda e:focus(e.widget))
    focus(active)
    active.focus_set()
    def insert(command,default):
        text=active.get()
        found=re.search(r'(?:^|;)\s*(?:seta?\s+)?'+re.escape(command)+r'\s+([^;]+)',text,re.I)
        if found:
            start,end=found.span(1)
        else:
            append=('; ' if text.strip() and not text.rstrip().endswith(';') else '')+command+' '
            val=cfg.get(command,str(default)) or str(default)
            active.insert('end',append+val)
            end=len(active.get())
            start=end-len(val)
        active.focus_set()
        active.icursor(end)
        active.selection_range(start,end)
        active.xview(start)
    mouse={'sensitivity':5 if ova else 4,'cl_mouseAccel':0,'cl_mouseAccelPower':2,
           'cl_mouseAccelOffset':0,'cl_mouseSensCap':0,'m_cpi':0,'m_yaw':0.022,'m_pitch':0.022,
           'm_filter':0,'m_forward':0.25,'m_side':0.25}
    view={'cg_fov':100,'cg_zoomfov':30}
    if ova:
        mouse['cl_mouseAccelStyle']=0
        view.update(cg_zoomAnim=1,cg_zoomAnimScale=2,cg_zoomScopeSize=1)
    else:
        view.update(cg_zoomSensitivity=1,cg_zoomToggle=0,cg_zoomScaling=1,cg_zoomAnimationTime=150)
    bar=tk.Frame(win,bg='#191b21')
    bar.grid(row=2,column=0,columnspan=2,sticky='ew',padx=12,pady=6)
    options={'Mouse':mouse,'FOV / Zoom':view,
             'Weapon':{'cg_drawGun':1,'cg_gunX':0,'cg_gunY':0,'cg_gunZ':0,'cg_trueLightning':1,'cg_autoswitch':int(ova)},
             'CFG':{'exec':'weapon.cfg','vstr':'mySettings'}}
    for title,items in options.items():
        b=tk.Menubutton(bar,text=tr(title)+'  +',bg='#303640',fg='white',padx=10,pady=5,relief='flat')
        menu=tk.Menu(b,tearoff=False,bg='#242833',fg='white',activebackground='#df4734')
        b.configure(menu=menu)
        for command,default in items.items():
            menu.add_command(label=command,command=lambda k=command,v=default:insert(k,v))
        b.pack(side='left',padx=2)
        tip(b,'Select a row, insert a command and type its value.')
    tk.Button(bar,text='Cvars  +',command=lambda:cvar_picker(win,language,cfg,insert,SCOPED_KEYS[ova]),
        bg='#be2348' if ova else '#df4734',fg='white',bd=0,padx=12,pady=5).pack(side='left',padx=3)
    actions=tk.Frame(win,bg='#191b21')
    actions.grid(row=len(keys)+4,column=0,columnspan=2,sticky='ew',pady=10,padx=10)
    def save():
        edits={}
        for key,widget in fields.items():
            value=widget.get().strip()
            if value==cfg.get(key):continue
            if re.fullmatch(r'[a-zA-Z0-9_/.-]+[.]cfg',value,re.I) and not value.startswith('/') and '..' not in value:
                value='exec '+value
            edits[key]=value
        try:cfg.save(edits,refresh=True)
        except (OSError,ValueError) as exc:
            messagebox.showerror(tr('Weapon CFG'),editor_error(exc,language),parent=win)
            return
        cfg.values.update({k.lower():v for k,v in edits.items()})
        win.destroy()
    for key,fn,bg in [('Save',save,'#df4734'),('Cancel',win.destroy,'#303640')]:
        tk.Button(actions,text=tr(key),command=fn,bg=bg,fg='white',relief='flat',width=12).pack(side='right',padx=4)
    win.bind('<Escape>',lambda e:win.destroy())
    win.wait_window()
    if parent.winfo_exists():parent.grab_set()


def input_menu(body,cfg,ova,win,language,root=None,ql=None):
    import tkinter as tk
    from tkinter import ttk,messagebox
    tr=lambda s:local_text(s,language)
    before=keymap(cfg);binds=before.copy()
    groups={
      'Movement':[('Forward','+forward'),('Back','+back'),('Left','+moveleft'),('Right','+moveright'),('Jump','+moveup'),('Crouch','+movedown'),('Walk','+speed'),('Strafe','+strafe'),('Turn left','+left'),('Turn right','+right')],
      'Weapons':[('Fire','+attack'),('Zoom','+zoom'),('Next weapon','weapnext'),('Previous weapon','weapprev')]+([] if ova else [('Last weapon','weapon toggle')])+[(label,'weapon '+str(i+1)) for i,label in enumerate(NAMES+([] if ova else ['Heavy Machine Gun']))],
      'Match':[('Scores','+scores'),('Accuracy','+acc'),('Ready','readyup'),('Vote yes','vote yes'),('Vote no','vote no'),('Use item','+button2'),('Gesture','+button3'),('Respawn','kill'),('Screenshot','screenshotJPEG')]+([('Drop item','drop')] if ova else [('Drop flag','dropflag'),('Drop weapon','dropweapon'),('Drop powerup','droppowerup'),('Drop rune','droprune')]),
      'Chat':[('Chat','messagemode'),('Team chat','messagemode2')]+([] if ova else [('Chat mode','+chat'),('Voice','+voice'),('Replay','replay'),('Split view','split'),('Next player','splitnext')])}
    bg='#191b21';fg='#ecedf2';accent='#d64f41'
    frame=tk.Frame(body,bg=bg);frame.pack()
    left=tk.Frame(frame,bg=bg);left.pack(side='left',anchor='n',padx=(0,14))
    right=tk.Frame(frame,bg=bg);right.pack(side='right')
    text=tk.StringVar(value=tr('Double-click to assign a key'))
    tab=tk.StringVar(value='Movement')
    tree=ttk.Treeview(right,columns=('action','primary','secondary','cmd'),show='headings',height=17,selectmode='browse')
    for col,title,width in zip(tree['columns'],('Action','Key 1','Key 2','Command'),(180,106,106,179)):
        tree.heading(col,text=tr(title));tree.column(col,width=width,anchor='w')
    scroll=ttk.Scrollbar(right,orient='vertical',command=tree.yview);tree.configure(yscrollcommand=scroll.set)
    def keys(cmd):return [k for k,v in binds.items() if v.lower()==cmd.lower()]
    tabs={}
    def display(group,sel='0'):
        tab.set(group)
        for k,b in tabs.items():b.configure(bg=accent if k==group else '#303640')
        for i in tree.get_children():tree.delete(i)
        for j,(name,cmd) in enumerate(groups[group]):
            first,second=(keys(cmd)+['',''])[:2]
            tree.insert('','end',iid=str(j),values=(tr(name),first,second,cmd))
        tree.selection_set(sel);tree.focus(sel);tree.see(sel)
    def assign(slot,clear=False):
        if not tree.selection():return
        sel=tree.selection()[0]
        name,cmd=groups[tab.get()][int(sel)]
        old=(keys(cmd)+['',''])[slot]
        def put(key):
            if key and key in binds and binds[key].lower()!=cmd.lower():
                if not messagebox.askyesno(tr('Replace binding'),key+'   '+binds[key]+'  ->  '+cmd,parent=win):return
            if old:binds.pop(old,None)
            if key:binds[key]=cmd
            display(tab.get(),sel)
            text.set(tr('Unsaved changes'))
        if clear:put('');return
        capture_key(win,name,put,tr)
    def button(parent,name,cmd):
        return tk.Button(parent,text=tr(name),command=cmd,bg='#303640',fg=fg,relief='flat',padx=10,pady=7,bd=0)
    for k in groups:
        tabs[k]=button(left,k,lambda k=k:display(k));tabs[k].pack(fill='x',pady=2)
    def chat():
        say_editor(win,root,ql,ova,language,binds)
        display(tab.get())
        if binds!=before:text.set(tr('Unsaved changes'))
    book=BindBook(cfg,binds)
    def scripts():
        script_editor(win,book,language,ova)
        display(tab.get())
        if book.entries!=book.original or binds!=before:text.set(tr('Unsaved changes'))
    helpers=tk.Frame(left,bg=bg);helpers.pack(fill='x',pady=2)
    button(helpers,'Chat binds',chat).pack(side='left',expand=True,fill='x')
    button(helpers,'Scripts',scripts).pack(side='left',padx=(4,0),expand=True,fill='x')
    fields={}
    limits={}
    mouse=tk.Frame(left,bg=bg)
    mouse.pack(fill='x',pady=(10,0))
    def magnitude(raw,default=0):
        try:return float(raw)
        except (ValueError,TypeError):return default
    active=tk.BooleanVar(value=magnitude(cfg.get('cl_mouseAccel'),0)!=0)
    def toggle_accel():
        raw=fields['cl_mouseAccel'][0]
        if active.get() and not magnitude(raw.get().replace(',','.'),0):raw.set('0.1')
        refresh()
    enabled=tk.Checkbutton(mouse,text=tr('Mouse acceleration'),variable=active,command=toggle_accel,
                           bg=bg,fg=fg,selectcolor='#22272e',activebackground=bg,activeforeground=fg)
    enabled.grid(row=0,column=0,columnspan=2,sticky='w',pady=(0,5))
    tip(enabled,'Off sets cl_mouseAccel to zero. Power, offset and cap are kept.')
    curve=[]
    def field(key,title,default,lo,hi,hint,accel=False):
        row=len(fields)+1
        tk.Label(mouse,text=tr(title),bg=bg,fg=fg).grid(row=row,column=0,sticky='w',padx=(0,10),pady=5)
        var=tk.StringVar(value=cfg.get(key,default))
        fields[key]=(var,var.get())
        limits[key]=(lo,hi)
        entry=tk.Entry(mouse,textvariable=var,width=11)
        entry.grid(row=row,column=1,sticky='ew')
        tip(entry,hint)
        if accel:curve.append(entry)
    field('sensitivity','Sensitivity','5' if ova else '4',0,50000,'sensitivity')
    field('cl_mouseAccel','Acceleration','0',-50000,50000,'cl_mouseAccel',True)
    field('cl_mouseAccelPower','Accel power','2',1,10,'2 gives a linear increase in sensitivity.',True)
    field('cl_mouseAccelOffset','Accel offset','0',-50000,50000,'Mouse speed where acceleration starts.',True)
    field('cl_mouseSensCap','Accel stop','0',0,50000,'Maximum sensitivity after acceleration. 0 removes the limit.',True)
    field('m_cpi','Mouse CPI','0',0,100000,'m_cpi')
    field('m_yaw','Yaw','0.022',-50000,50000,'m_yaw')
    field('m_pitch','Pitch','0.022',-50000,50000,'m_pitch')
    if ova:
        legacy=tk.BooleanVar(value=magnitude(cfg.get('cl_mouseAccelStyle'),0)!=0)
        style=tk.Checkbutton(mouse,text=tr('Legacy axis mode'),variable=legacy,bg=bg,fg=fg,selectcolor='#22272e',
                             activebackground=bg,activeforeground=fg)
        style.grid(row=len(fields)+1,column=0,columnspan=2,sticky='w',pady=4)
        tip(style,'Legacy mode uses acceleration as the exponent. Power and cap apply to the default mode.')
    def refresh(*_):
        for widget in curve:widget.configure(state='normal' if active.get() else 'disabled')
        if ova and legacy.get():
            for index in (1,3):curve[index].configure(state='disabled')
    if ova:legacy.trace_add('write',refresh)
    refresh()
    tk.Label(right,textvariable=text,bg=bg,fg='#ff6565',anchor='w',justify='left').pack(side='top',anchor='w',pady=8)
    bar=tk.Frame(right,bg=bg);bar.pack(side='bottom',fill='x',pady=8)
    for j in (0,1):
        for clear in (False,True):button(bar,tr('Clear' if clear else 'Bind')+' '+str(j+1),lambda j=j,c=clear:assign(j,c)).pack(side='left',padx=3)
    scroll.pack(side='right',fill='y');tree.pack()
    tree.bind('<Double-1>',lambda e:assign(1 if tree.identify_column(e.x)=='#3' else 0))
    tree.bind('<Return>',lambda e:assign(0));tree.bind('<Delete>',lambda e:assign(0,True))
    display('Movement')
    def values():
        edits={}
        if ova and legacy.get()!=(magnitude(cfg.get('cl_mouseAccelStyle'),0)!=0):
            edits['cl_mouseAccelStyle']=str(int(legacy.get()))
        for k,(var,old) in fields.items():
            value=var.get().strip().replace(',','.')
            if k=='cl_mouseAccel' and not active.get():value='0'
            if value==old or (k=='cl_mouseAccel' and not active.get() and not magnitude(old,0)):continue
            lo,hi=limits[k]
            if not re.fullmatch(r'[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?',value) or not lo<=float(value)<=hi:
                raise ValueError(f'{k} ({lo} - {hi})')
            if k=='cl_mouseAccel' and active.get() and not float(value):raise ValueError('cl_mouseAccel = 0')
            if ova and legacy.get() and k in ('cl_mouseAccel','cl_mouseAccelOffset') and float(value)<0:raise ValueError(k)
            edits[k]=value
        book.save(before)
        return edits
    return values

def prepare_demo(source,game):
    """Only pass a simple VFS name to the engine, never a console command."""
    import hashlib
    import shutil
    source=source.resolve(strict=True)
    ext=source.suffix.lower()
    if ext not in ('.dm_68','.dm_71') or not source.is_file() or source.stat().st_size<8:
        raise ValueError('Invalid demo')
    folder=game/'demos'
    folder.mkdir(exist_ok=True)
    folder=folder.resolve()
    if source.is_relative_to(folder):
        name=source.relative_to(folder).as_posix()
        if (re.fullmatch(r'[a-zA-Z0-9_][a-zA-Z0-9_./-]{0,93}',name)
                and '..' not in name and '/.' not in name):
            return name
    # Import outside files and names unsuitable for the console without
    # replacing any existing recording. Keep the source unchanged.
    with source.open('rb') as stream:
        name='import-'+hashlib.file_digest(stream,'sha256').hexdigest()[:24]+ext
        target=folder/name
        if target.is_symlink():raise ValueError('Invalid demo')
        if target.is_file():
            with target.open('rb') as existing:
                if hashlib.file_digest(existing,'sha256').hexdigest()[:24]!=name[7:31]:
                    raise FileExistsError(name)
        else:
            stream.seek(0)
            with target.open('xb') as out:
                try:shutil.copyfileobj(stream,out,1024*1024)
                except Exception:
                    out.close()
                    target.unlink(missing_ok=True)
                    raise
    return name


def show_demos(parent,game,language):
    import tkinter as tk
    from tkinter import ttk, filedialog, messagebox
    import subprocess
    def tr(key):return local_text(key,language)
    bg='#191b21'
    win=editor_window(parent,bg=bg)
    win.help_language=language
    win.title('OpenVampArena   /   '+tr('Demos'))
    win.geometry('%dx%d'%(min(1060,win.winfo_screenwidth()-16),min(696,win.winfo_screenheight()-70)))
    win.minsize(560,340)
    face=('Segoe UI' if os.name=='nt' else 'DejaVu Sans',-14)
    folder=game/'demos'
    folder.mkdir(exist_ok=True)
    request=game/('.ova-choice-'+str(os.getppid()))
    result=None
    head=tk.Frame(win,bg=bg)
    head.pack(fill='x',padx=22,pady=18)
    tk.Label(head,text=tr('Recordings'),font=(*face[:1],-20,'bold'),fg='white',bg=bg).pack(side='left')
    footer=tk.Frame(win,bg=bg)
    footer.pack(fill='x',side='bottom',padx=22,pady=18)
    info=tk.StringVar()
    tk.Label(footer,textvariable=info,font=face,bg=bg,fg='#c8cdd5').pack(side='left')
    def button(row,key,cmd,help_text,primary=False):
        b=tk.Button(row,text=tr(key),command=cmd,bg='#df4734' if primary else '#303640',
                    activebackground='#84372f',activeforeground='white',fg='white',
                    relief='flat',font=face,padx=14,pady=6)
        b.pack(side='right',padx=3)
        tip(b,help_text)
        return b
    panel=tk.Frame(win,bg=bg)
    panel.pack(fill='both',expand=True,padx=22)
    style=ttk.Style(win)
    style.theme_use('clam')
    style.configure('Demo.Treeview',font=face,background=bg,fieldbackground=bg,foreground='white',rowheight=32,borderwidth=0)
    style.configure('Demo.Treeview.Heading',font=face,background='#303640',foreground='#f4f5f7',relief='flat')
    style.map('Demo.Treeview',background=[('selected','#8a332c')])
    table=ttk.Treeview(panel,columns=('file','date','size'),style='Demo.Treeview',show='headings',selectmode='browse')
    scroll=ttk.Scrollbar(panel,command=table.yview)
    table.configure(yscrollcommand=scroll.set)
    scroll.pack(side='right',fill='y')
    table.pack(fill='both',expand=True)
    for key,title,width in [('file','Recording',335),('date','Date',180),('size','MiB',86)]:
        table.heading(key,text=tr(title),anchor='w')
        table.column(key,width=width,stretch=key=='file',anchor='w')
    files={}
    def refresh():
        files.clear()
        table.delete(*table.get_children())
        rows=[]
        for f in folder.rglob('*'):
            if f.suffix.lower() not in ('.dm_68','.dm_71') or f.is_symlink() or not f.is_file():continue
            try:stat=f.stat()
            except OSError:continue
            rows.append((stat.st_mtime,f,stat.st_size))
        for stamp,f,size in sorted(rows,reverse=True):
            item=table.insert('','end',values=(str(f.relative_to(folder)),time.strftime('%Y-%m-%d   %H:%M',time.localtime(stamp)),f'{size/1048576:.2f}'))
            files[item]=f
        info.set(str(len(rows))+'   /   .dm_68, .dm_71' if rows else tr('No recordings found'))
        play.configure(state='normal' if rows else 'disabled')
        if rows:
            first=next(iter(files))
            table.selection_set(first)
            table.focus(first)
    def choose(path):
        nonlocal result
        try:
            name=prepare_demo(path,game)
            atomic(request,name.encode('ascii'))
        except (OSError,ValueError) as exc:
            messagebox.showerror(tr('Demos'),tr('Cannot open recording')+'\n'+editor_error(exc,language),parent=win)
            return
        result=4
        win.destroy()
    def selected(event=None):
        if table.selection():choose(files[table.selection()[0]])
    def browse():
        path=filedialog.askopenfilename(parent=win,initialdir=folder,filetypes=[(tr('Demos'),'*.dm_68 *.dm_71')])
        if path:choose(Path(path))
    def open_folder():
        if os.name=='nt':os.startfile(folder)
        else:subprocess.Popen(['xdg-open',str(folder)])
    button(head,'Refresh',refresh,'Refresh recordings')
    button(head,'Demo folder',open_folder,'Open the demo folder')
    button(head,'Import and play',browse,'Copy a recording into your profile and play it')
    play=button(footer,'Play demo',selected,'Play the selected recording',True)
    button(footer,'Close',win.destroy,'Return to launcher')
    table.bind('<Double-Button-1>',lambda e:selected() if table.identify_row(e.y) else None)
    win.bind('<Return>',selected)
    win.bind('<Escape>',lambda e:win.destroy())
    refresh()
    win.grab_set()
    table.focus_set()
    win.wait_window()
    return result



EFFECTS=(('plasma','Plasma ball',7),('explosion','Rocket / grenade',4),('lightning','Lightning beam',5),
         ('rail','Rail beam',6),('decal','Wall decals',1))

LOCAL_TEXT.update({
    "Plasma ball":["Plasmaball","Boule de plasma","Sfera di plasma","Bola de plasma"],
    "Rocket / grenade":["Rakete / Granate","Roquette / grenade","Razzo / granata","Cohete / granada"],
    "Lightning beam":["Blitzstrahl","Éclair","Fulmine","Rayo"],
    "Rail beam":["Rail-Strahl","Rayon rail","Raggio rail","Haz de rail"],
    "Wall decals":["Einschläge","Impacts","Impatti","Impactos"],
    "Blood decals":["Blutspuren","Traces de sang","Macchie di sangue","Manchas de sangre"],
    "Gibs":["Gibs","Fragments","Frammenti","Fragmentos"],
    "Dynamic lights":["Dynamisches Licht","Éclairage dynamique","Luci dinamiche","Luces dinámicas"],
    "Projectile / flash":["Projektil / Mündungsfeuer","Projectile / flash","Proiettile / lampo","Proyectil / fogonazo"],
    "Size":["Größe","Taille","Dimensione","Tamaño"],
    "Opacity":["Deckkraft","Opacité","Opacità","Opacidad"],
    "Hidden":["Ausgeblendet","Masqué","Nascosto","Oculto"],
    "50% is normal size. Zero size or opacity hides the effect.":[
        "50 % ist die normale Größe. Größe oder Deckkraft auf 0 blendet den Effekt aus.",
        "50 % correspond à la taille normale. À zéro, l’effet disparaît.",
        "50% è la dimensione normale. A zero l’effetto scompare.",
        "50 % es el tamaño normal. A cero, el efecto desaparece."],
    "Arena marks and gibs last until the round ends. Warmup and Race use a timer. Energy hits fade quickly.":[
        "Spuren und Gibs bleiben bis zum Rundenende. In Warmup und Race gilt ein Zeitlimit. Energietreffer verblassen schnell.",
        "Impacts et fragments persistent jusqu’à la fin du round, sauf en échauffement et en course. Les impacts d’énergie s’effacent vite.",
        "Tracce e frammenti restano fino a fine round, tranne in riscaldamento e Race. Gli impatti di energia svaniscono presto.",
        "Marcas y fragmentos duran hasta el fin de la ronda, salvo en calentamiento y Race. Los impactos de energía se desvanecen rápido."],
})

def effect_sprite(assets,index,size,opacity,color,style,frame):
    """Return the visible project sprite and its blend mode. No old PG/LG impact paths."""
    from PIL import Image,ImageChops
    import io
    if min(size,opacity)<=0:return None
    scale=size/50
    alpha=opacity/100
    thin='gfx/openvamparena/fx/beamthin.tga'
    tint=None
    mode='add'
    if index==7:
        key='gfx/openvamparena/fx/soft_contact.jpg'
        w=h=round(118*scale)
        tint=color
        alpha*=.75
    elif index in (3,4):
        kind='glboom' if index==3 else 'rlboom'
        key=f'gfx/openvamparena/weaphits/{kind}/{kind}_{1+frame%3}.jpg'
        w=h=round((120 if index==3 else 160)*scale)
    elif index in (5,6):
        styles=['textures/oafx/lbeam3.tga','textures/oafx/lightningscroll.tga','gfx/misc/lightning3.jpg',
                'gfx/misc/ratlg.tga','gfx/misc/ratlgsimple.tga',thin]
        key=thin if index==6 else styles[style]
        w=350
        h=round((28 if key==thin else 46)*scale)
        if key==thin:
            tint=color
            alpha*=(128 if index==6 else 96)/255
    else:
        key='ova/source/images/marks/bullet/gfx/damage/bulletmult.tga'
        w=h=round(76*scale)
        mode='multiply'
    if key not in assets.index:
        base=key.rsplit('.',1)[0]
        key=next((base+ext for ext in ('.jpg','.tga','.png') if base+ext in assets.index),key)
    with Image.open(io.BytesIO(assets.data(key))) as src:
        image=src.convert('RGBA').resize((max(1,w),max(1,h)),Image.Resampling.LANCZOS)
    if mode=='multiply':
        return Image.blend(Image.new('RGB',image.size,'#808080'),image.convert('RGB'),alpha),mode
    rgb=image.convert('RGB')
    if tint:rgb=ImageChops.multiply(rgb,Image.new('RGB',image.size,tint))
    mask=image.getchannel('A').point(lambda i:round(i*alpha))
    return Image.composite(rgb,Image.new('RGB',image.size),mask),mode

def effects_editor(parent,win,cfg,assets,gl,language):
    import tkinter as tk
    from tkinter import ttk
    from PIL import Image,ImageTk,ImageChops
    tr=lambda s:local_text(s,language)
    bg='#191b21'
    accent='#bf2448'
    fg='#f2f3f5'
    muted='#afb8c9'
    face=('Segoe UI',-14)
    left=tk.Frame(parent,bg=bg)
    left.pack(side='left',anchor='n',padx=(0,26))
    right=tk.Frame(parent,bg=bg)
    right.pack(side='left',anchor='n')
    def title(p,text,colour=fg):
        return tk.Label(p,text=tr(text),bg=bg,fg=colour,font=face,anchor='w',justify='left',wraplength=472)
    options=[7,4,3,5,6,1]
    pick=ttk.Combobox(right,values=[NAMES[i] for i in options],state='readonly',font=face)
    pick.current(0)
    pick.pack(fill='x',pady=(0,10))
    picture=tk.Label(right,bg='#414853',bd=0)
    picture.pack()
    status=title(right,'',muted)
    status.pack(fill='x',pady=8)
    note=title(right,'Arena marks and gibs last until the round ends. Warmup and Race use a timer. Energy hits fade quickly.',muted)
    note.configure(wraplength=392)
    note.pack(fill='x')
    state={}
    old={}
    cache={}
    anim=[0,None]
    def var(key,default):
        old[key]=number(cfg.get(key,str(default)),100)
        state[key]=tk.IntVar(win,value=old[key])
        return state[key]
    def value(key):return state[key].get()
    def refresh(i=None):
        if anim[1]:win.after_cancel(anim[1])
        anim[1]=None
        if i is not None and not (i==4 and pick.current()==2):pick.current(options.index(i))
        idx=options[pick.current()]
        key='cg_'+next(k for k,_,n in EFFECTS if n==(4 if idx==3 else idx))
        size=value(key+'Size')
        opacity=value(key+'Opacity')
        if key=='cg_decal' and not value('cg_marks'):opacity=0
        canvas=Image.new('RGB',(396,358),'#414853')
        if idx not in cache:
            models=sources(assets,idx)[0]
            path=models.get(number(cfg.get('cg_weaponModel_'+IDS[idx]),3),models[0])[1]
            name='Quake Live' if path.startswith('ql/') else 'OpenVampArena' if '/ova/weapons/' in path else 'OpenArena'
            gl.load(assets,[],weapon_parts(assets,path),[0,0])
            cache[idx]=(gl.frame(-16,[(0,0,0)]*2,(196,159)),name)
        gun,name=cache[idx]
        canvas.paste(gun,(100,197))
        try:
            sprite=effect_sprite(assets,idx,size,opacity,palette_rgb(cfg.get('color1','white')),
                                 number(cfg.get('cg_lightningStyle','5'),5),anim[0])
            if sprite:
                tile,blend=sprite
                rect=((396-tile.width)//2,(202-tile.height)//2)
                area=canvas.crop((*rect,rect[0]+tile.width,rect[1]+tile.height))
                tile=ImageChops.add(area,tile) if blend=='add' else ImageChops.multiply(area,tile).point(lambda v:min(255,v*2))
                canvas.paste(tile,rect)
            message=f'{size}%  /  {opacity}%' if sprite else tr('Hidden')
        except (KeyError,OSError,ValueError):
            message=tr('Preview unavailable')
        status.configure(text=f'{name}    ·    {tr("Preview")}    ·    {message}')
        picture.photo=ImageTk.PhotoImage(canvas,master=win)
        picture.configure(image=picture.photo)
        if idx in (3,4) and size and opacity:
            anim[0]+=1
            anim[1]=win.after(160,refresh)
    def scale(key,initial,target,row,col):
        widget=tk.Scale(left,variable=var(key,initial),from_=0,to=100,resolution=1,orient='horizontal',
                        length=150,width=10,bg=bg,fg=fg,bd=0,highlightthickness=0,troughcolor='#424953',
                        activebackground=accent,font=('Segoe UI',-13),sliderlength=16)
        widget.grid(row=row,column=col,padx=5,pady=6,sticky='ew')
        state[key].trace_add('write',lambda *_:refresh(target))
        return widget
    for col,heading in enumerate(('Effects','Size','Opacity')):
        title(left,heading,muted).grid(row=0,column=col,sticky='w' if not col else '')
    for row,(kind,name,i) in enumerate(EFFECTS,1):
        field=title(left,name)
        field.configure(cursor='hand2',width=18)
        field.grid(row=row,column=0,sticky='w')
        field.bind('<Button-1>',lambda e,n=i:refresh(n))
        scale('cg_'+kind+'Size',50,i,row,1)
        scale('cg_'+kind+'Opacity',100 if kind=='decal' else 50,i,row,2)
    title(left,'50% is normal size. Zero size or opacity hides the effect.',muted).grid(row=6,columnspan=3,pady=12,sticky='w')
    def toggle(key,text,row,col):
        box=tk.Checkbutton(left,text=tr(text),variable=var(key,1),font=face,fg=fg,bg=bg,selectcolor=accent,
                           activeforeground=fg,activebackground=bg,command=update)
        box.grid(row=row,column=col,pady=5,sticky='w')
    def update():
        lamp.configure(state='normal' if value('r_dynamicLight') else 'disabled')
        refresh()
    for col,(key,text) in enumerate((('cg_marks','Wall decals'),('cg_bloodDecals','Blood decals'),('cg_gibs','Gibs'))):
        toggle(key,text,7,col)
    toggle('r_dynamicLight','Dynamic lights',8,0)
    title(left,'Projectile / flash').grid(row=8,column=1,sticky='w')
    lamp=scale('cg_weaponLight',70,None,8,2)
    pick.bind('<<ComboboxSelected>>',lambda e:refresh())
    def stop(event):
        if event.widget==win and anim[1]:win.after_cancel(anim[1])
    win.bind('<Destroy>',stop,add='+')
    update()
    return lambda:{key:str(v.get()) for key,v in state.items() if old[key]!=v.get()}


def pin_windows_icon(root, path):
    """Set both native title-bar and task-switcher icons on every new wrapper."""
    if os.name != 'nt' or not path.is_file():
        return
    import ctypes
    import tkinter as tk
    from ctypes import wintypes as wt
    user=ctypes.WinDLL('user32')
    user.GetParent.argtypes=[wt.HWND]
    user.GetParent.restype=wt.HWND
    user.SendMessageW.argtypes=[wt.HWND,wt.UINT,wt.WPARAM,wt.LPARAM]
    user.SendMessageW.restype=ctypes.c_ssize_t
    user.DestroyIcon.argtypes=[wt.HICON]
    big,small=wt.HICON(),wt.HICON()
    extract=ctypes.WinDLL('shell32').ExtractIconExW
    extract.argtypes=[wt.LPCWSTR,ctypes.c_int,ctypes.POINTER(wt.HICON),ctypes.POINTER(wt.HICON),wt.UINT]
    if extract(str(path),0,ctypes.byref(big),ctypes.byref(small),1)!=1:
        return
    icons=(small.value or big.value,big.value or small.value)
    if not icons[0]:
        return
    def paint(win):
        if not win.winfo_exists():
            return
        # Tk may rebuild this HWND when a transient changes owner.
        wrapper=user.GetParent(win.winfo_id())
        if wrapper:
            for slot,icon in enumerate(icons):
                user.SendMessageW(wrapper,0x0080,slot,icon)  # WM_SETICON
    def apply(event):
        win=event.widget
        if win is root or isinstance(win,tk.Toplevel):
            paint(win)
            win.after_idle(paint,win)
    root.apply_editor_icon=paint
    def release(event):
        if event.widget is root:
            for icon in set(icons):
                user.DestroyIcon(icon)
    root.bind_all('<Map>',apply,add='+')
    root.bind('<Destroy>',release,add='+')


def install_editor_icon(root, base):
    """Install the application icon before mapping any editor or transient."""
    import tkinter as tk
    for path in (base/'runtime/editor.ico',base/'OpenVampArena.exe'):
        if not path.is_file():
            continue
        try:
            root.iconbitmap(default=str(path))
            root.iconbitmap(str(path))
            root.editor_icon=str(path)
            pin_windows_icon(root,path)
            return
        except tk.TclError:
            continue


def editor_window(parent, **options):
    import tkinter as tk
    window=tk.Toplevel(parent,**options)
    icon=getattr(parent.winfo_toplevel(),'editor_icon',None)
    if icon:
        window.editor_icon=icon
        if isinstance(icon,str):
            window.iconbitmap(icon)
        else:
            window.iconphoto(False,icon)
        native=getattr(window._root(),'apply_editor_icon',None)
        if native:
            window.after_idle(native,window)
    return window


def cvar_guide(parent,ova,language):
    """An offline index. Copying a variable never runs a console command."""
    import json
    import tkinter as tk
    from tkinter import ttk
    entries=json.loads(Path(__file__).with_name('cvars.json').read_text('utf8'))
    tr=lambda key:local_text(key,language)
    searchable={}
    for name,(category,description,default) in entries.items():
        category=tr(category)
        searchable[name]=(name+' '+category+' '+description).lower()
        entries[name]=(category,guide_description(description,language),default)
    win=editor_window(parent,bg='#191b21')
    win.title(('OpenVampArena' if ova else 'OverQuake')+'   /   '+tr('Cvar Guide'))
    win.geometry('%dx%d'%(min(990,win.winfo_screenwidth()-64),min(660,win.winfo_screenheight()-96)))
    win.minsize(630,370)
    win.bind('<Escape>',lambda e:win.destroy())
    text='#f2f3f5'
    muted='#acbacd'
    bg='#191b21'
    accent='#bf2448' if ova else '#df4734'
    bar=tk.Frame(win,bg=bg)
    bar.pack(fill='x',padx=20,pady=17)
    tk.Label(bar,text=tr('Cvar Guide').upper(),bg=bg,fg=text,font=('Segoe UI',-18,'bold')).pack(side='left',padx=(0,18))
    search=tk.StringVar(win)
    field=tk.Entry(bar,textvariable=search,bg='#303640',fg=text,insertbackground=text,relief='flat',font=('Segoe UI',-15))
    field.pack(side='left',fill='x',expand=True,ipady=6)
    everything=tr('All groups')
    group=ttk.Combobox(bar,values=[everything,*sorted({row[0] for row in entries.values()})],width=20,state='readonly')
    group.current(0)
    group.pack(side='left',padx=(10,0),ipady=3)
    foot=tk.Frame(win,bg=bg)
    foot.pack(side='bottom',fill='x',padx=20,pady=14)
    hint=tk.Label(foot,bg=bg,fg=muted,anchor='w')
    hint.pack(side='left')
    details=tk.Text(win,height=6,bg='#252932',fg=text,font=('Segoe UI',-15),relief='flat',
                    wrap='word',padx=12,pady=8,state='disabled')
    details.pack(side='bottom',fill='x',padx=20,pady=(8,0))
    area=tk.Frame(win,bg=bg)
    area.pack(expand=True,fill='both',padx=20)
    style=ttk.Style(win)
    style.configure('Guide.Treeview',font=('Segoe UI',-14),rowheight=28,fieldbackground='#22262d',background='#22262d',foreground=text)
    style.map('Guide.Treeview',background=[('selected',accent)],foreground=[('selected','white')])
    tree=ttk.Treeview(area,columns=('name','help'),show='headings',selectmode='browse',style='Guide.Treeview')
    guide_hover(tree,lambda i:i,language,entries)
    tree.heading('name',text='Cvar')
    tree.heading('help',text=tr('Description'))
    tree.column('name',width=284,minwidth=155,stretch=False)
    tree.column('help',width=480,minwidth=180)
    scroll=ttk.Scrollbar(area,command=tree.yview)
    tree.configure(yscrollcommand=scroll.set)
    scroll.pack(side='right',fill='y')
    tree.pack(side='left',expand=True,fill='both')
    def copy(event=None):
        name=tree.focus()
        if not name or name not in entries:return
        win.clipboard_clear()
        win.clipboard_append(name)
        hint.configure(text=(tr('Copied')+'  ')+name)
    tk.Button(foot,text=tr('Copy name'),command=copy,relief='flat',
              bg=accent,fg='white',padx=16,pady=5).pack(side='right')
    def show_details(event=None):
        name=tree.focus()
        details.configure(state='normal')
        details.delete('1.0','end')
        if name in entries:
            category,desc,default=entries[name]
            line='   ·   '.join([name,category]+([(tr('Default')+' ')+default] if default else []))
            details.insert('end',line+'\n'+desc)
        details.configure(state='disabled')
    def find(*args):
        words=search.get().lower().split()
        tree.delete(*tree.get_children())
        cat=group.get()
        first=None
        for name,(category,desc,_) in entries.items():
            if cat!=everything and cat!=category:continue
            source=searchable[name]
            if not all(word in source for word in words):continue
            tree.insert('','end',iid=name,values=(name,desc.splitlines()[0]))
            if not first or name.lower()==search.get().strip().lower():first=name
        if first:
            tree.focus(first)
            tree.selection_set(first)
            tree.see(first)
        hint.configure(text=f'{len(tree.get_children())} / {len(entries)}     '+(tr('Search names or descriptions')))
        show_details()
    search.trace_add('write',find)
    group.bind('<<ComboboxSelected>>',find)
    tree.bind('<<TreeviewSelect>>',show_details)
    tree.bind('<Double-1>',copy)
    win.bind('<Return>',copy)
    win.bind('<Control-f>',lambda e:field.focus_set())
    find()
    win.grab_set()
    field.focus_set()
    win.wait_window()


# Per-renderer slots mirror gfxOptions/Gfx_Value, in signature order.
# Values in columns Competitive, Balanced, Visibility, Normal, Cinema.
GRAPHICS_TABLES = {'OVA': {'VK': {'r_neatWeapons': ['0', '1', '1', '1', '1'],
    'r_intensity': ['1', '1', '1', '1', '1'],
    'r_nomip': ['0', '0', '0', '0', '0'],
    'r_picmip': ['16', '1', '2', '0', '0'],
    'r_lodbias': ['0', '-3', '-3', '-3', '-3'],
    'r_ignorehwgamma': ['1', '1', '1', '1', '1'],
    'r_gamma': ['1.75', '1.75', '1.5', '1.38', '1.32'],
    'r_mapOverBrightBits': ['2', '2', '3', '2', '2'],
    'r_overBrightBits': ['0', '0', '3', '1', '1'],
    'r_vertexLight': ['0', '0', '0', '0', '0'],
    'r_fastsky': ['1', '0', '0', '0', '0'],
    'r_ext_texture_filter_anisotropic': ['0', '1', '1', '1', '1'],
    'r_ext_max_anisotropy': ['1', '8', '8', '8', '16'],
    'r_ext_multisample': ['0', '0', '0', '0', '4'],
    'r_fbo': ['0', '1', '1', '1', '1'],
    'r_dynamicLight': ['0', '1', '1', '1', '1'],
    'cg_muzzleFlash': ['0', '0', '1', '1', '1'],
    'cg_marks': ['0', '0', '1', '1', '1'],
    'r_hdr': ['0', '0', '1', '1', '1'],
    'r_bloom': ['0', '0', '1', '1', '1'],
    'r_bloom_threshold': ['1', '1', '1', '1', '0.88'],
    'r_bloom_intensity': ['0.14', '0.14', '0.15', '0.15', '0.16'],
    'r_flares': ['0', '0', '0', '1', '1'],
    'r_normalMapping': ['0', '0', '1', '1', '1'],
    'r_specularMapping': ['0', '0', '1', '1', '1'],
    'r_deluxeMapping': ['0', '0', '1', '1', '1'],
    'r_parallaxMapping': ['0', '0', '1', '1', '1'],
    'r_vkDepthOfField': ['0', '0', '0', '0', '1'],
    'r_vkScreenSpaceReflections': ['0', '0', '0', '1', '1'],
    'r_vkSSAO': ['0', '0', '0', '1', '1'],
    'r_vkSunRays': ['0', '0', '0', '1', '1'],
    'r_depthOfFieldStrength': ['16', '16', '20', '20', '35'],
    'r_dofFocusDistance': ['960', '960', '660', '660', '340'],
    'r_dofTransitionDistance': ['1150', '1150', '920', '920', '1220'],
    'r_screenSpaceReflectionStrength': ['28', '28', '38', '38', '66'],
    'r_ssaoStrength': ['22', '22', '28', '28', '100'],
    'r_sunRayStrength': ['25', '25', '32', '32', '65'],
    'r_flareStrength': ['22', '22', '26', '26', '70'],
    'r_cinemaStrength': ['60', '60', '60', '72', '100'],
    'r_colorGrade': ['0', '0', '3', '3', '4'],
    'r_pbr': ['0', '0', '1', '1', '1'],
    'r_vkToneMap': ['0', '0', '1', '1', '1'],
    'r_vkMotionBlur': ['0', '0', '0', '0', '1'],
    'r_vkSSRMaterialData': ['0', '0', '1', '1', '1'],
    'r_vkSSRMaterialRoughness': ['0', '0', '1', '1', '1'],
    'r_materialAO': ['0', '0', '1', '1', '1'],
    'r_vkContactShadows': ['0', '0', '0', '1', '1'],
    'r_vkContactShadowStrength': ['16', '16', '20', '20', '30'],
    'r_motionBlurStrength': ['10', '10', '12', '12', '24'],
    'r_adaptiveSharpening': ['0', '0', '0', '0', '1'],
    'r_vkDepthHaze': ['0', '0', '0', '0', '0'],
    'r_mapGreyScale': ['', '', '', '', ''],
    'r_enablePostProcess': ['0', '0', '1', '1', '1'],
    'r_enableColorCorrect': ['0', '0', '1', '1', '1'],
    'r_contrast': ['1', '1', '0.9', '1', '1'],
    'r_bloomSceneIntensity': ['1', '1', '0.2', '1', '1'],
    'r_vkHalfDof': ['0', '1', '1', '1', '0'],
    'r_baseParallax': ['0', '0', '0.002', '0.002', '0.003'],
    'r_depthHazeStrength': ['14', '14', '18', '18', '24'],
    'r_cubeMapping': ['0', '0', '1', '1', '1'],
    'r_weaponEnhancement': ['0', '1', '1', '1', '1'],
    'r_dlightMode': ['0', '0', '1', '1', '2'],
    'r_ext_supersample': ['0', '0', '0', '0', '0'],
    'r_dofFocalLength': ['50', '50', '50', '50', '50'],
    'r_dofFStop': ['4', '4', '4', '4', '4']}, 'GL2': {'r_neatWeapons': ['0', '1', '1', '1', '1'],
    'r_intensity': ['1', '1', '1', '1', '1'],
    'r_picmip': ['16', '1', '2', '0', '0'],
    'r_lodbias': ['0', '-3', '-3', '-3', '-3'],
    'r_ignorehwgamma': ['1', '1', '1', '1', '1'],
    'r_gamma': ['1.75', '1.75', '1.5', '1.38', '1.32'],
    'r_mapOverBrightBits': ['2', '2', '3', '2', '2'],
    'r_overBrightBits': ['0', '0', '3', '1', '1'],
    'r_vertexLight': ['0', '0', '0', '0', '0'],
    'r_fastsky': ['1', '0', '0', '0', '0'],
    'r_ext_texture_filter_anisotropic': ['0', '1', '1', '1', '1'],
    'r_ext_max_anisotropy': ['1', '8', '8', '8', '16'],
    'r_ext_framebuffer_multisample': ['0', '0', '0', '0', '4'],
    'r_ext_framebuffer_object': ['0', '1', '1', '1', '1'],
    'r_dynamicLight': ['0', '1', '1', '1', '1'],
    'cg_muzzleFlash': ['0', '0', '1', '1', '1'],
    'cg_marks': ['0', '0', '1', '1', '1'],
    'r_hdr': ['0', '0', '1', '1', '1'],
    'r_flares': ['0', '0', '0', '1', '1'],
    'r_postProcess': ['0', '0', '1', '1', '1'],
    'r_depthPrepass': ['0', '0', '1', '1', '1'],
    'r_toneMap': ['0', '0', '1', '1', '1'],
    'r_autoExposure': ['0', '0', '0', '0', '0'],
    'r_cameraExposure': ['0', '0', '0', '0', '0'],
    'r_ssao': ['0', '0', '0', '1', '1'],
    'r_drawSunRays': ['0', '0', '0', '1', '1'],
    'r_normalMapping': ['0', '0', '1', '1', '1'],
    'r_specularMapping': ['0', '0', '1', '1', '1'],
    'r_deluxeMapping': ['0', '0', '1', '1', '1'],
    'r_parallaxMapping': ['0', '0', '1', '1', '1'],
    'r_depthOfFieldStrength': ['16', '16', '20', '20', '35'],
    'r_dofFocusDistance': ['960', '960', '660', '660', '340'],
    'r_dofTransitionDistance': ['1150', '1150', '920', '920', '1220'],
    'r_screenSpaceReflectionStrength': ['28', '28', '38', '38', '66'],
    'r_ssaoStrength': ['22', '22', '28', '28', '100'],
    'r_sunRayStrength': ['25', '25', '32', '32', '65'],
    'r_flareStrength': ['22', '22', '26', '26', '70'],
    'r_cinemaStrength': ['60', '60', '60', '72', '100'],
    'r_colorGrade': ['0', '0', '3', '3', '4'],
    'r_motionBlurStrength': ['10', '10', '12', '12', '24'],
    'r_adaptiveSharpening': ['0', '0', '0', '0', '1'],
    'r_motionBlur': ['0', '0', '0', '0', '1'],
    'r_screenSpaceReflections': ['0', '0', '0', '1', '1'],
    'r_depthOfField': ['0', '0', '0', '0', '1'],
    'r_depthHaze': ['0', '0', '0', '0', '0'],
    'r_mapGreyScale': ['', '', '', '', ''],
    'r_baseParallax': ['0', '0', '0.002', '0.002', '0.003'],
    'r_dofFocalLength': ['50', '50', '50', '50', '50'],
    'r_dofFStop': ['4', '4', '4', '4', '4']}, 'GL1': {'r_neatWeapons': ['0', '1', '1', '1', '1'],
    'r_intensity': ['1', '1', '1', '1', '1'],
    'r_nomip': ['0', '0', '0', '0', '0'],
    'r_picmip': ['16', '1', '2', '0', '0'],
    'r_lodbias': ['0', '-3', '-3', '-3', '-3'],
    'r_ignorehwgamma': ['1', '1', '1', '1', '1'],
    'r_gamma': ['1.75', '1.75', '1.5', '1.38', '1.32'],
    'r_mapOverBrightBits': ['2', '2', '3', '2', '2'],
    'r_overBrightBits': ['0', '0', '3', '1', '1'],
    'r_vertexLight': ['0', '0', '0', '0', '0'],
    'r_fastsky': ['1', '0', '0', '0', '0'],
    'r_ext_texture_filter_anisotropic': ['0', '1', '1', '1', '1'],
    'r_ext_max_anisotropy': ['1', '8', '8', '8', '16'],
    'r_ext_multisample': ['0', '0', '0', '0', '4'],
    'r_fbo': ['0', '1', '1', '1', '1'],
    'r_dynamicLight': ['0', '1', '1', '1', '1'],
    'cg_muzzleFlash': ['0', '0', '1', '1', '1'],
    'cg_marks': ['0', '0', '1', '1', '1'],
    'r_bloom': ['0', '0', '1', '1', '1'],
    'r_bloom_threshold': ['1', '1', '1', '1', '0.88'],
    'r_bloom_intensity': ['0.14', '0.14', '0.15', '0.15', '0.16'],
    'r_flares': ['0', '0', '0', '1', '1'],
    'r_mapGreyScale': ['', '', '', '', '']}}, 'OQ': {'VK': {'cg_wallSparks': ['0', '0', '1', '1', '1'],
    'r_neatWeapons': ['0', '1', '1', '1', '1'],
    'r_intensity': ['1', '1', '1', '1', '1'],
    'r_nomip': ['0', '0', '0', '0', '0'],
    'r_picmip': ['16', '16', '16', '0', '0'],
    'r_lodbias': ['0', '-1', '-2', '-2', '-2'],
    'r_ignorehwgamma': ['1', '1', '1', '1', '1'],
    'r_gamma': ['1.45', '1.25', '1.25', '1.38', '1.32'],
    'r_mapOverBrightBits': ['2', '3', '3', '2', '2'],
    'r_overBrightBits': ['1', '3', '3', '1', '1'],
    'r_vertexLight': ['0', '0', '0', '0', '0'],
    'r_fastsky': ['1', '0', '0', '0', '0'],
    'r_ext_texture_filter_anisotropic': ['0', '1', '1', '1', '1'],
    'r_ext_max_anisotropy': ['1', '8', '8', '8', '16'],
    'r_ext_multisample': ['0', '0', '0', '0', '0'],
    'r_fbo': ['0', '1', '1', '1', '1'],
    'r_dynamicLight': ['0', '1', '1', '1', '1'],
    'cg_muzzleFlash': ['0', '0', '1', '1', '1'],
    'cg_marks': ['0', '0', '1', '1', '1'],
    'r_hdr': ['0', '1', '1', '2', '2'],
    'r_bloom': ['0', '0', '0', '0', '0'],
    'r_bloom_threshold': ['', '', '', '', ''],
    'r_bloom_intensity': ['', '', '', '', ''],
    'r_flares': ['0', '0', '0', '1', '1'],
    'r_vkDepthOfField': ['0', '0', '0', '0', '1'],
    'r_vkScreenSpaceReflections': ['0', '0', '0', '1', '1'],
    'r_vkSSAO': ['0', '0', '0', '1', '1'],
    'r_vkSunRays': ['0', '0', '0', '1', '1'],
    'r_depthOfFieldStrength': ['0', '12', '19', '19', '32'],
    'r_dofFocusDistance': ['960', '960', '660', '660', '704'],
    'r_dofTransitionDistance': ['1150', '1150', '920', '920', '960'],
    'r_screenSpaceReflectionStrength': ['0', '32', '42', '42', '76'],
    'r_ssaoStrength': ['0', '25', '25', '25', '42'],
    'r_sunRayStrength': ['0', '38', '38', '38', '62'],
    'r_flareStrength': ['0', '30', '30', '30', '46'],
    'r_cinemaStrength': ['0', '72', '76', '84', '100'],
    'r_colorGrade': ['0', '0', '3', '3', '3'],
    'r_oqScene': ['0', '0', '1', '1', '1'],
    'r_oqMaterials': ['0', '0', '1', '1', '1'],
    'r_enablePostProcess': ['0', '1', '1', '1', '1'],
    'r_enableBloom': ['0', '1', '1', '1', '1'],
    'r_oqDirectRaw': ['0', '0', '0', '0', '0'],
    'r_enableColorCorrect': ['0', '1', '1', '1', '1'],
    'r_contrast': ['1', '0.9', '0.9', '0.92', '0.92'],
    'r_bloomBrightThreshold': ['1', '1', '1', '1', '0.99'],
    'r_bloomIntensity': ['0', '0.2', '0.18', '0.18', '0.16'],
    'r_bloomSceneIntensity': ['1', '0.4', '0.4', '1', '1'],
    'r_bloomSceneSaturation': ['1', '1', '1', '1', '1'],
    'r_bloomSaturation': ['0.8', '0.8', '0.8', '0.8', '0.8'],
    'r_oqFXAA': ['0', '0', '0', '0', '1'],
    'r_oqContactShadows': ['0', '0', '0', '18', '34'],
    'r_dlightMode': ['0', '2', '2', '2', '2'],
    'r_mapGreyScale': ['', '', '', '', ''],
    'r_ext_supersample': ['0', '0', '0', '0', '0'],
    'r_oqWeaponLight': ['0', '0', '0.46', '0.46', '0.58'],
    'r_oqNatural': ['0', '0', '1', '1', '1'],
    'r_oqSoftLightmaps': ['-1', '-1', '0', '0', '0'],
    'r_adaptiveSharpening': ['0', '0', '0', '0', '1'],
    'r_normalMapping': ['0', '0', '1', '1', '1'],
    'r_specularMapping': ['0', '0', '1', '1', '1']}, 'GL2': {'cg_wallSparks': ['0', '0', '1', '1', '1'],
    'r_neatWeapons': ['0', '1', '1', '1', '1'],
    'r_intensity': ['1', '1', '1', '1', '1'],
    'r_picmip': ['16', '16', '16', '0', '0'],
    'r_lodbias': ['0', '-1', '-2', '-2', '-2'],
    'r_ignorehwgamma': ['1', '1', '1', '1', '1'],
    'r_gamma': ['1.45', '1.25', '1.25', '1.38', '1.32'],
    'r_mapOverBrightBits': ['2', '3', '3', '2', '2'],
    'r_overBrightBits': ['1', '3', '3', '1', '1'],
    'r_vertexLight': ['0', '0', '0', '0', '0'],
    'r_fastsky': ['1', '0', '0', '0', '0'],
    'r_ext_texture_filter_anisotropic': ['0', '1', '1', '1', '1'],
    'r_ext_max_anisotropy': ['1', '8', '8', '8', '16'],
    'r_ext_framebuffer_multisample': ['0', '0', '0', '0', '4'],
    'r_ext_framebuffer_object': ['0', '1', '1', '1', '1'],
    'r_dynamicLight': ['0', '1', '1', '1', '1'],
    'cg_muzzleFlash': ['0', '0', '1', '1', '1'],
    'cg_marks': ['0', '0', '1', '1', '1'],
    'r_hdr': ['0', '0', '1', '1', '1'],
    'r_flares': ['0', '0', '0', '1', '1'],
    'r_postProcess': ['0', '0', '1', '1', '1'],
    'r_depthPrepass': ['0', '0', '1', '1', '1'],
    'r_toneMap': ['0', '0', '1', '1', '1'],
    'r_autoExposure': ['0', '0', '0', '0', '0'],
    'r_cameraExposure': ['0', '0', '0', '0', '0'],
    'r_ssao': ['0', '0', '0', '1', '1'],
    'r_drawSunRays': ['0', '0', '0', '1', '1'],
    'r_normalMapping': ['0', '0', '1', '1', '1'],
    'r_specularMapping': ['0', '0', '1', '1', '1'],
    'r_deluxeMapping': ['0', '0', '1', '1', '1'],
    'r_parallaxMapping': ['0', '0', '0', '0', '1'],
    'r_mapGreyScale': ['', '', '', '', ''],
    'r_enablePostProcess': ['0', '1', '1', '1', '1'],
    'r_enableBloom': ['0', '1', '1', '1', '1'],
    'r_enableColorCorrect': ['0', '1', '1', '1', '1'],
    'r_contrast': ['1', '0.9', '0.9', '1', '1'],
    'r_bloomBrightThreshold': ['1', '1', '1', '0.25', '0.25'],
    'r_bloomSceneIntensity': ['0.2', '0.4', '0.4', '1', '1']}, 'GL1': {'cg_wallSparks': ['0', '0', '1', '1', '1'],
    'r_neatWeapons': ['0', '1', '1', '1', '1'],
    'r_intensity': ['1', '1', '1', '1', '1'],
    'r_nomip': ['0', '0', '0', '0', '0'],
    'r_picmip': ['16', '16', '16', '0', '0'],
    'r_lodbias': ['0', '-1', '-2', '-2', '-2'],
    'r_ignorehwgamma': ['1', '1', '1', '1', '1'],
    'r_gamma': ['1.45', '1.25', '1.25', '1.38', '1.32'],
    'r_mapOverBrightBits': ['2', '3', '3', '2', '2'],
    'r_overBrightBits': ['1', '3', '3', '1', '1'],
    'r_vertexLight': ['0', '0', '0', '0', '0'],
    'r_fastsky': ['1', '0', '0', '0', '0'],
    'r_ext_texture_filter_anisotropic': ['0', '1', '1', '1', '1'],
    'r_ext_max_anisotropy': ['1', '8', '8', '8', '16'],
    'r_ext_multisample': ['0', '0', '0', '0', '4'],
    'r_fbo': ['0', '1', '1', '1', '1'],
    'r_dynamicLight': ['0', '1', '1', '1', '1'],
    'cg_muzzleFlash': ['0', '0', '1', '1', '1'],
    'cg_marks': ['0', '0', '1', '1', '1'],
    'r_bloom': ['0', '0', '0', '0', '0'],
    'r_bloom_threshold': ['', '', '', '', ''],
    'r_bloom_intensity': ['', '', '', '', ''],
    'r_flares': ['0', '0', '0', '1', '1'],
    'r_mapGreyScale': ['', '', '', '', ''],
    'r_ext_supersample': ['0', '0', '0', '0', '0'],
    'r_enablePostProcess': ['0', '1', '1', '1', '1'],
    'r_enableBloom': ['0', '1', '1', '1', '1'],
    'r_enableColorCorrect': ['0', '1', '1', '1', '1'],
    'r_contrast': ['1', '0.9', '0.9', '1', '1'],
    'r_bloomBrightThreshold': ['1', '1', '1', '0.25', '0.25'],
    'r_bloomSceneIntensity': ['0.2', '0.4', '0.4', '1', '1']}}}
PRESET_COLUMNS=('Competitive','Balanced','Visibility','Normal','Cinema')
def profile_dir(game,kind):
    folder=game/kind
    if folder.resolve()!=folder.absolute():raise ValueError('Linked profile folder')
    folder.mkdir(parents=True,exist_ok=True)
    return folder

def named_path(folder,name,suffix):
    if not re.fullmatch('[a-zA-Z0-9_-]{1,43}',name) or re.fullmatch('(?i)con|prn|nul|aux|com[0-9]|lpt[0-9]',name):
        raise ValueError('Name   A-Z, 0-9, _ or -   (1-43)')
    path=folder/(name+suffix)
    if path.resolve()!=path.absolute() or path.is_symlink():raise ValueError('Linked file')
    return path

def graphics_slot(ova,backend):
    table=GRAPHICS_TABLES['OVA' if ova else 'OQ'][backend]
    prefix='ova_graphicsPreset' if ova else 'oq_graphicsProfile'
    h=1
    for k in table:
        for ch in (k+'\0').encode():h=(33*h+ch)&0xffffffff
    return table,prefix+'_custom'+backend,str(h)

def graphics_values(cfg,ova,backend,preset):
    table,key,signature=graphics_slot(ova,backend)
    slot=cfg.get(key).split(',')
    if ova and backend=='GL2' and slot[0]=='2431201740' and len(slot)==49:
        # The 1.0.0 GL2 slot ended in focal length and f-stop, with no depth.
        existing=dict(zip((k for k in table if k!='r_baseParallax'),slot[1:]))
    else:
        existing=dict(zip(table,slot[1:])) if slot[0]==signature and len(slot)==len(table)+1 else {}
    out={}
    for k,options in table.items():
        v=options[PRESET_COLUMNS.index(preset)] if preset in PRESET_COLUMNS else existing.get(k)
        if not v:v=cfg.get(k) or options[3]
        if v:out[k]=v
    return out

def graphics_edits(ova,backend,values):
    import math
    table,slot,sig=graphics_slot(ova,backend)
    if not isinstance(values,dict) or not values or not set(values)<=set(table):raise ValueError('Wrong renderer or invalid profile')
    for k,v in values.items():
        if not isinstance(v,str) or not re.fullmatch(r'[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?',v) or len(v)>20 or not math.isfinite(float(v)) or abs(float(v))>1000000:
            raise ValueError('Invalid '+k)
    return {**values,slot:','.join([sig]+[values.get(k,'') for k in table]),
            slot.split('_custom')[0]:'0',('ova' if ova else 'oq')+'_graphicsSchema':'3' if ova else '5',
            ('ova' if ova else 'oq')+'_lastBackend':{'VK':'1','GL2':'2','GL1':'4'}[backend]}

def profile_bar(parent,folder,ext,save,load,remove,language,title):
    import tkinter as tk
    from tkinter import ttk,simpledialog,messagebox
    tr=lambda key:local_text(key,language)
    box=tk.Frame(parent,bg='#191b21')
    box.pack(fill='x',pady=(0,9))
    tk.Label(box,text=title,bg='#191b21',fg='#c1c9d6',anchor='w').pack(side='left',padx=(0,10))
    pick=ttk.Combobox(box,state='readonly',width=26)
    pick.pack(side='left',fill='x',expand=True,padx=(0,8))
    file_actions=[]
    def selected(event=None):
        for button in file_actions:
            button.configure(state='normal' if pick.get() else 'disabled')
    def refresh(name=''):
        files=[p.stem for p in folder.glob('*'+ext) if p.is_file() and not p.is_symlink() and re.fullmatch('[A-Za-z0-9_-]{1,43}',p.stem) and not p.stem.startswith('desktop_')]
        pick['values']=sorted(files,key=str.casefold)
        pick.set(name if name in files else '')
        selected()
    def action(fn):
        try:
            name=pick.get()
            if fn==save:
                name=simpledialog.askstring(title,tr('Profile name'),initialvalue=name,parent=box)
                if not name:return
            if not name:
                pick.focus_set()
                return
            path=named_path(folder,name,ext)
            if fn==remove and not messagebox.askyesno(title,tr('Delete')+' '+path.name+'?',parent=box):return
            if fn==save and path.exists() and not messagebox.askyesno(title,tr('Replace')+' '+path.name+'?',parent=box):return
            fn(path)
            if box.winfo_exists():refresh('' if fn==remove else name)
        except (OSError,ValueError,KeyError,TypeError,OverflowError,RecursionError) as exc:
            messagebox.showerror(title,editor_error(exc,language)[:240],parent=box)
    for label,fn in ((tr('Load'),load),(tr('Save as…'),save),(tr('Delete'),remove)):
        button=tk.Button(box,text=label,command=lambda f=fn:action(f),bg='#343b46',fg='white',disabledforeground='#98a1ad',bd=0,padx=10,pady=6)
        button.pack(side='left',padx=2)
        if fn!=save:file_actions.append(button)
    refresh()
    pick.bind('<<ComboboxSelected>>',selected)
    pick.bind('<Return>',lambda e:action(load))
    return refresh

def graphics_editor(parent,game,cfg,ova,preset,renderer,language):
    import json, tkinter as tk
    from tkinter import messagebox
    tr=lambda key:local_text(key,language)
    backend={'vulkan':'VK','opengl':'GL1','opengl1':'GL1','opengl2':'GL2'}[renderer]
    folder=profile_dir(game,'graphics/'+backend)
    fmt=('OVA' if ova else 'OQ')+'-GFX-1'
    win=editor_window(parent,bg='#191b21')
    title=tr('My graphics profiles')
    win.title(title)
    win.transient(parent)
    body=tk.Frame(win,bg='#191b21')
    body.pack(padx=20,pady=18)
    status=tk.StringVar(value=preset+'   /   '+renderer)
    tk.Label(body,textvariable=status,bg='#191b21',fg='#9ce2ce',font=('Segoe UI',12,'bold')).pack(anchor='w',pady=(0,12))
    data=graphics_values(cfg,ova,backend,preset)
    current=None
    def save(path):
        graphics_edits(ova,backend,data)
        atomic(path,(json.dumps(dict(format=fmt,renderer=backend,values=data),indent=2)+'\n').encode())
        status.set(tr('Saved')+'   '+path.stem+'   /   '+renderer)
    def load(path):
        nonlocal current,data
        obj=json.loads(read_hud(path,32768))
        if not isinstance(obj,dict) or obj.get('format')!=fmt or obj.get('renderer')!=backend:raise ValueError('Wrong renderer')
        graphics_edits(ova,backend,obj.get('values'))
        current=path.stem
        data=obj['values']
        display()
        status.set(tr('Preview')+'   '+current+'   /   '+renderer)
    def remove(path):
        nonlocal current,data
        path.unlink()
        current=None
        data=graphics_values(cfg,ova,backend,preset)
        display()
        status.set(preset+'   /   '+renderer)
    profile_bar(body,folder,'.gfx',save,load,remove,language,title)
    view=tk.Listbox(body,width=70,height=13,bg='#101216',fg='#f2f3f5',font=('Consolas',11),bd=0,highlightthickness=0)
    view.pack(fill='x',ipadx=9,ipady=6)
    def display():
        view.delete(0,'end')
        for key,val in sorted(data.items()):view.insert('end',f'  {key:37} {val}')
    display()
    guide_hover(view,lambda i:view.get(i).split()[0],language)
    tk.Label(body,text=tr('Apply to Custom. HUD, crosshair and controls stay unchanged.'),bg='#191b21',fg='#aeb9cb').pack(anchor='w',pady=12)
    ok=[]
    def apply():
        try:cfg.save(graphics_edits(ova,backend,data))
        except (ValueError,OSError) as exc:
            messagebox.showerror(title,editor_error(exc,language),parent=win)
            return
        ok.append(True)
        win.destroy()
    for title,fn,bg in [(tr('Apply'),apply,'#be2348' if ova else '#df4734'),(tr('Close'),win.destroy,'#303640')]:
        tk.Button(body,text=title,command=fn,bg=bg,fg='white',bd=0,padx=15,pady=7).pack(side='right',padx=3)
    win.deiconify()
    win.grab_set()
    win.wait_window()
    return 4 if ok else None

def show(parent, page, root, game, ql, ova, use=False, profile='ova-profile.cfg',
         preset='Normal',renderer='vulkan',extent=None,receipt=None,language='en',steam_name=''):
    import tkinter as tk
    from tkinter import ttk, messagebox
    if page=='guide':return cvar_guide(parent,ova,language)
    if ova and page=='symbols':
        symbols=symbol_picker(parent,root,ql,True,language)
        if symbols:
            game.mkdir(parents=True,exist_ok=True)
            atomic(game/('.ova-choice-'+str(os.getppid())),symbols.encode())
            return 4
        return
    if ova and page=='demos':return show_demos(parent,game,language)
    paths=[game/profile] if ova else [game/'qzconfig.cfg',game/'repconfig.cfg']
    if use and not ova: paths.append(game/'oq-import.cfg')
    cfg=Config(paths)
    if page=='graphics':return graphics_editor(parent,game,cfg,ova,preset,renderer,language)
    if page in ('config','autoexec','export','restore'):
        return profile_action(parent,page,game,ova,profile,language)
    assets=None
    bg='#191b21'
    dim='#adb3c1'
    fg='#f2f3f5'
    accent='#bf2448' if ova else '#df4734'
    def tr(text):return local_text(text,language)
    audition=None
    previews=None
    win=editor_window(parent,bg=bg)
    win.help_language=language
    win.title(('OpenVampArena' if ova else 'OverQuake')+'   /   '+tr(page.title()))
    win.resizable(False,False)
    gl=None
    pool=None
    timer={}
    width,height=extent or ((1060,696) if ova else (1100,738))
    width=min(width,win.winfo_screenwidth()-16)
    height=min(height,win.winfo_screenheight()-70)
    view_h=min(530,height-156,int((width-348)*832/1024))
    view_size=(round(view_h*1024/832),view_h)
    if page!='hud':win.geometry('%dx%d'%(width,height))
    if page in ('player','weapons','effects') or (page=='hud' and not ova):
        win.update_idletasks()
        try:
            assets=Assets(root,ql,ova)
            if ql and page in ('weapons','player','effects'):assets.weapon_materials(game)
        except Exception:
            win.destroy()
            raise
    face=('Segoe UI' if os.name=='nt' else 'DejaVu Sans',-14)
    def label(container,text,color=fg):
        return tk.Label(container,text=tr(text),font=face,fg=color,bg=bg,anchor='w')
    def frame(container):return tk.Frame(container,bg=bg)
    def combo(container,choices,value):
        el=ttk.Combobox(container,values=list(choices),font=face,width=19,state='readonly')
        el.set(value)
        return el
    try:
        footer=frame(win)
        saved=label(footer,'','#ff6565')
        saved.configure(anchor='w',justify='left')
        saved.pack(side='left')
        body=frame(win)
        body.pack(padx=22,pady=(21,12),expand=True)
        if page=='input':
            values=input_menu(body,cfg,ova,win,language,root,ql)
        elif page=='effects' and ova:
            gl=Turntable(root,True)
            values=effects_editor(body,win,cfg,assets,gl,language)
        elif page=='crosshair':
            values=aim_editor(body,cfg,assets,ova,win,width,height)
        elif page=='preview':
            from concurrent.futures import ThreadPoolExecutor
            from PIL import ImageTk
            picture=label(body,'Rendering local game scene...',dim)
            picture.pack()
            pool=ThreadPoolExecutor(max_workers=1)
            job=pool.submit(scene_picture,root,game,ql,ova,preset,renderer,profile,receipt=receipt,pending=use)
            def collect():
                if not job.done():
                    timer['job']=win.after(120,collect)
                    return
                try:
                    image=job.result()
                    image.thumbnail((width-70,height-142))
                    picture.photo=ImageTk.PhotoImage(image,master=win)
                    picture.configure(image=picture.photo,text='')
                except Exception as error:picture.configure(text=str(error)[:100])
                finally:pool.shutdown(wait=False)
            label(body,preset+'  /  '+renderer,dim).pack(pady=(10,0))
            timer['job']=win.after(100,collect)
        elif page=='name':
            base=steam_name or cfg.get('name')
            current=cfg.get('oq_nameStyle') if base==cfg.get('oq_nameBase') else ''
            label(body,'Steam   /   '+base).pack(anchor='w',pady=5)
            label(body,'Only your in-game name changes.').pack(anchor='w')
            entry=styled_text(body,root,ql,False,language,current or base,39)
            tk.Button(body,text=tr('Use Steam name'),command=lambda:entry.set(base),
                      bg='#303640',fg=fg,relief='flat',pady=5).pack(anchor='w',pady=8)
            def values():
                value=entry.get().strip()
                if value==base:return {'oq_nameBase':'','oq_nameStyle':''}
                if not re.sub(r'\^[a-zA-Z0-9]','',value).strip() or len(value.encode())>39 or re.search(r'[";\\\x00-\x1f]',value):
                    raise ValueError('1 - 39 bytes')
                return {'oq_nameBase':base,'oq_nameStyle':value}
        elif page in ('player','weapons'):
            from PIL import ImageTk
            from tkinter import colorchooser

            controls=frame(body)
            controls.pack(side='left',padx=(0,18),fill='y')
            viewer=frame(body)
            viewer.configure(width=view_size[0],height=view_size[1]+32)
            viewer.pack_propagate(False)
            viewer.pack(side='right',fill='both',expand=True)
            preview=tk.Label(viewer,bg='#414853',fg=fg,bd=0,font=face)
            preview.pack(fill='both',expand=True,side='bottom')
            bar=frame(viewer)
            bar.pack(fill='x',pady=(4,3))
            def backdrop(color=None):
                if not gl:return
                if not color:
                    from tkinter import colorchooser
                    color=colorchooser.askcolor(gl.background,parent=win)[1]
                if color:
                    gl.background=color
                    preview.configure(bg=color)
                    timer.update(dirty=True,card_dirty=True)
            for shade in (None,'#e1e4e8','#414853','#131519'):
                b=tk.Button(bar,text='' if shade else '+',bg=shade or '#303640',fg=fg,bd=0,width=3,command=lambda v=shade:backdrop(v))
                b.pack(side='right',padx=2)
                tip(b,'Preview background')
            caption=label(bar,'',dim)
            caption.pack(side='left',fill='x',expand=True)
            if page=='player':
                cards=[]
                strip=frame(viewer)
                strip.pack(fill='x',before=preview,pady=(0,5))
                view_size=(view_size[0],view_h-142)
                # Letterbox the large view, keeping the same model and pixel aspect ratio.
                view_size=(round(view_size[1]*1024/832),view_size[1])
            edits={}
            outlines=[(0,'#ffffff',False)]*2
            timer={'angle':-65 if page=='player' else -18,'last':time.monotonic(),'ready':False}
            spinning=tk.BooleanVar(value=page=='weapons')
            def refresh_picture():
                image=gl.frame(timer['angle'],outlines,view_size,timer.get('tint'))
                if page=='player' and timer.pop('card_dirty',False):
                    card=cards[active_role]
                    image_small=image.copy()
                    image_small.thumbnail((172,91))
                    card.photo=ImageTk.PhotoImage(image_small,master=win)
                    card.configure(image=card.photo)
                pic=ImageTk.PhotoImage(image,master=win)
                preview.configure(image=pic,text='')
                preview.photo=pic
                timer['dirty']=False
            def tick():
                now=time.monotonic()
                if spinning.get():timer['angle']=(timer['angle']+min(.18,now-timer['last'])*32)%360
                timer['last']=now
                if timer['ready'] and (spinning.get() or timer.pop('dirty',False)):
                    refresh_picture()
                if previews:previews.warm()
                timer['job']=win.after(55,tick)
            def drag(e):
                timer['angle']+=(e.x-timer['start'])*.5
                timer.update(start=e.x,dirty=True)
                spinning.set(False)
            preview.bind('<ButtonPress-1>',lambda e:timer.update(start=e.x))
            preview.bind('<B1-Motion>',drag)
            def load(parts,prepared=None):
                timer['ready']=False
                try:
                    if not gl:raise ValueError('OpenGL preview unavailable')
                    body_parts,gun=parts()
                    gl.load(assets,body_parts,gun,limits,timer.get('style'),prepared)
                    timer.update(ready=True)
                    refresh_picture()
                    caption.configure(text=tr('Drag to turn')+'    /    '+tr('Model preview')+
                        ('    /    '+tr('Some shader layers not shown') if gl.missing else ''))
                except (ValueError,OSError,KeyError,struct.error,zipfile.BadZipFile) as exc:
                    preview.configure(image='',text=tr('Preview unavailable'))
                    caption.configure(text=str(exc)[:66])
            try:
                gl=Turntable(root,ova)
                limits=preview_limits(assets,True) if page=='player' else (0,0)
            except (OSError,AttributeError):gl=None
            if page=='weapons':
                previews=WeaponPreviews(assets)
                def show_weapon(path):
                    if timer.get('mesh_job'):win.after_cancel(timer.pop('mesh_job'))
                    job=previews.request(path)
                    timer['ready']=False
                    def complete():
                        timer.pop('mesh_job',None)
                        if not job.done():
                            timer['mesh_job']=win.after(15,complete)
                            return
                        try:gun,images=job.result()
                        except Exception:
                            preview.configure(image='',text=tr('Preview unavailable'))
                            return
                        load(lambda:([],gun),images)
                    if not job.done():preview.configure(image='',text=tr('Model preview'))
                    complete()
            def field(title,values,start,hint):
                label(controls,title,dim).pack(anchor='w',pady=(4,1))
                widget=combo(controls,values,start)
                widget.configure(width=24)
                widget.pack(fill='x',ipady=2)
                tip(widget,hint)
                return widget
            label(controls,'PLAYER' if page=='player' else 'Saved loadout' if ova else 'WEAPONS').pack(anchor='w',pady=(0,5))
            if page=='player':
                models=assets.players()
                if not models:raise ValueError('No complete player models installed.')
                roles=[('My player','model','cg_own','cg_ownWeapon'),('Teammates','cg_forceTeamModel','cg_team','cg_teamWeapon'),('Enemies','cg_forceEnemyModel','cg_enemy','cg_brightWeapons')]
                active_role=0
                def change_group(index):
                    nonlocal active_role
                    active_role=index
                    select_model()
                for index,role in enumerate(roles):
                    strip.columnconfigure(index,weight=1,uniform='roles')
                    card=tk.Button(strip,command=lambda n=index:change_group(n),compound='top',
                        background='#272c35',activebackground='#454d59',fg=fg,activeforeground=fg,
                        font=(face[0],-13),bd=0,pady=3,relief='flat',cursor='hand2')
                    card.grid(row=0,column=index,padx=2,sticky='nsew')
                    tip(card,'Select this group to change its model, colours and outlines.')
                    cards.append(card)
                label(controls,'Model',dim).pack(anchor='w',pady=(4,1))
                pick=tk.StringVar(win)
                def picked(name):
                    from types import SimpleNamespace
                    pick.set(name)
                    select_model(SimpleNamespace(widget=pick))
                chooser=tk.Button(controls,textvariable=pick,command=lambda:portrait_picker(
                    win,assets,models,pick.get(),active_role!=0,picked,tr,accent),
                    anchor='w',padx=10,pady=4,font=face,relief='flat',bd=0,bg='#414853',fg=fg,
                    activebackground=accent,activeforeground='white',cursor='hand2')
                chooser.pack(fill='x')
                tip(chooser,'Choose model')
                style=field('Skin',[],'','Select the installed skin used by this model.')
                def current(k,d=''):return edits.get(k,cfg.get(k,d))
                def selected():
                    _,key,body_key,gun_key=roles[active_role]
                    actual='cg_teamModel' if key=='cg_forceTeamModel' else 'cg_enemyModel' if key=='cg_forceEnemyModel' else key
                    return key,actual if ova else key,body_key+'Outline',gun_key+'Outline'
                oq_skins={'Original':'','Bright':'bright','Textured bright':'oqtex','Two-tone':'oqdual','Fullbright':'fb',
                          'Default':'default','Red':'red','Blue':'blue','Sport':'sport','Sport (Red)':'sport_red','Sport (Blue)':'sport_blue'}
                ova_styles={'Fullbright':'fb','Dark 2-tone':'dark','Bright 2-tone':'light'}
                style_codes={'fb':2,'dark':4,'light':5}
                def skin_key():
                    return (('cg_playerVisualMode','cg_teamVisualMode','cg_enemyVisualMode') if ova else
                            ('cg_ownSkin','cg_forceTeamSkin','cg_forceEnemySkin'))[active_role]
                def base_skin(model):
                    skins=models.get(model,[])
                    return 'default' if 'default' in skins else skins[0] if skins else ''
                def selected_skin():
                    return skin_choices[style.current()][1]
                def body_colors():
                    i=active_role
                    if ova:
                        key=('color2','cg_teamColor','cg_enemyColor')[i]
                        return [palette_rgb(current(key) or ('7','white','green')[i])]*3
                    return [read_rgb(current(k),('#ffffff','#808080','#2a8000')[i]) for k in body_keys()]
                def body_keys():
                    if ova:return [('color2','cg_teamColor','cg_enemyColor')[active_role]]
                    return ['cg_'+('own','team','enemy')[active_role]+part+'Color' for part in ('Head','Upper','Lower')]
                def set_body(idx):
                    value=colorchooser.askcolor(color=body_colors()[idx],parent=win)[1]
                    if not value:return
                    edits[body_keys()[idx]]=value if ova else '0x'+value[1:].upper()+'FF'
                    if ova:
                        i=active_role
                        for part in (('Head','Torso','Legs') if i==0 else ('Head','Upper','Lower')):
                            edits['cg_'+('player','team','enemy')[i]+part+'Color']=''
                    update_lines()
                    preview_player()
                skin_choices=[]
                colours=frame(controls);colours.pack(fill='x',pady=(5,0))
                body_buttons=[]
                for idx,part_name in enumerate(('Player color',) if ova else ('Head','Torso','Legs')):
                    chip=tk.Button(colours,font=(face[0],-12),text=tr(part_name),anchor='w',padx=7,bd=0,relief='flat',command=lambda n=idx:set_body(n))
                    chip.pack(side='left',fill='x',expand=True,padx=1)
                    tip(chip,'Pick any RGB color.')
                    body_buttons.append(chip)
                def preview_player():
                    n=pick.get()
                    skin=style.get()
                    code=selected_skin()
                    colors=body_colors()
                    for b,clr in zip(body_buttons,colors):
                        r,g,bv=bytes.fromhex(clr[1:])
                        b.configure(bg=clr,activebackground=clr,fg='black' if r*299+g*587+bv*114>135000 else 'white')
                    rgb=[tuple(v/255 for v in bytes.fromhex(clr[1:])) for clr in colors]
                    timer['style']=(code,rgb) if code in ('fb','oqtex','oqdual','dark','light','bright') else None
                    for idx,card in enumerate(cards):
                        card.configure(bg=accent if idx==active_role else '#272c35')
                    card=cards[active_role]
                    card.configure(text=tr(roles[active_role][0])+'\n'+n+(' / '+skin if skin else ''),image='')
                    timer.update(card_dirty=True,angle=-65)
                    example=n=='Auto'
                    if example:
                        # Auto does not force a remote player's appearance. Use an
                        # explicit example so editing outlines never changes a model.
                        sample=('ql-doom' if ql else 'sarge') if ova else 'sarge'
                        n=sample if sample in models else sorted(models)[0]

                        card.configure(text=tr(roles[active_role][0])+'\nAuto / '+tr('Example'))

                    def parts():
                        actual_skin='bright' if code in ('fb','oqtex','oqdual','dark','light') else code
                        if actual_skin not in models[n]:actual_skin=base_skin(n)
                        body_parts,tag=player_parts(assets,n,actual_skin,True)
                        # OVA's own color1 is the rail effect. Show that weapon, not a painted RL.
                        wi=6 if ova else 4
                        variants=sources(assets,wi)[0]
                        choice=number(current('cg_weaponModel_'+IDS[wi]),3) if ova else 0
                        path=variants.get(choice,variants[0])[1]
                        gun=weapon_parts(assets,path,tag) if tag and path in assets.index else []
                        return body_parts,gun
                    load(parts)
                    if example and timer['ready']:
                        caption.configure(text=tr('Auto    /    Model chosen by the game')+'   /   '+tr('Example')+'  '+n)
                def select_model(e=None):
                    key,actual,*_=selected()
                    role=active_role
                    defaults=(('ql-doom/bright','ql-doom/bright','ql-keel/bright') if ql else
                              ('sarge/bright','sarge/bright','smarine/bright')) if ova else ('sarge/default','','')
                    name,_,raw=current(actual,current(key,defaults[role])).lower().partition('/')
                    if ova and ql and name and 'ql-'+name in models and name not in models:name='ql-'+name
                    if e and e.widget==pick:name=pick.get()
                    if name not in models:name='Auto'
                    pick.set(name)
                    if not e or e.widget!=style:
                        if ova:
                            code={2:'fb',3:'fb',4:'dark',5:'light'}.get(number(current(skin_key()),5),raw)
                            skin_choices[:]=[(s,s) for s in sorted(models.get(name,[]))] or [('Original','')]
                            skin_choices.extend(ova_styles.items())
                        else:
                            code=current(skin_key()).lower() or raw
                            if role==2 and number(current('cg_fullbright'),1):code='fb'
                            skin_choices[:]=oq_skins.items()
                            if code and code not in oq_skins.values() and code in models.get(name,[]):skin_choices.append((code,code))
                        options=[k for _,k in skin_choices]
                        if code not in options:code=base_skin(name) if ova else ''
                        style.configure(values=[tr(label) for label,_ in skin_choices],state='readonly')
                        style.current(options.index(code) if code in options else 0)
                    if e:
                        code=selected_skin()
                        if ova:
                            edits[skin_key()]=str(style_codes.get(code,1))
                            skin=(raw if raw in models.get(name,[]) else base_skin(name)) if code in style_codes else code
                            value='' if name=='Auto' else name+'/'+skin
                        else:
                            edits[skin_key()]=code
                            if role==2:edits['cg_fullbright']='0'
                            value='' if name=='Auto' else name
                        if name!='Auto' or e.widget==pick:
                            edits[key]=edits[actual]=value
                            if key=='model':
                                edits['headmodel']=value
                                if ova:edits.update(team_model=value,team_headmodel=value,cg_forceModel='0')
                        if ova and ql:edits['ova_qlAppearanceInitialized']='1'
                    update_lines()
                    preview_player()
                def tint_keys():
                    i=active_role
                    part=('own','team','enemy')[i]
                    return ('color1' if ova and i==0 else 'cg_'+part+'WeaponColor','cg_force'+part.title()+'WeaponColor')
                def change_tint(pick_colour):
                    key,force=tint_keys()
                    if pick_colour:
                        rgb=colorchooser.askcolor(color=tint['bg'],parent=win)[1]
                        if not rgb:return
                        edits[key]=rgb if ova else '0x'+rgb[1:].upper()+'FF'
                        if not ova:edits[force]='1'
                    elif ova:edits[key]='7' if key=='color1' else ''
                    else:edits[force]=str(tint_enabled.get())
                    update_lines()
                def update_lines():
                    for slot,key in enumerate(selected()[2:]):
                        line,swatch,border,dark=lines[slot]
                        level=number(current(key),3)
                        line.current(level)
                        edge=number(current(key+'Edge'),1)
                        border.set(edge if level else 0)
                        dark.configure(state='normal' if level else 'disabled',disabledforeground='#747988')
                        fallback='#ffffff' if slot else '#000000' if ova else ['#ffffff','#30bfff','#ff3030'][active_role]
                        colour=read_rgb(current(key+'Color'),fallback)
                        swatch.configure(bg=colour,activebackground=colour)
                        outlines[slot]=(level,colour,edge)
                    i=active_role
                    key,force=tint_keys()
                    raw=current(key,('7','white','green')[i] if ova else '')
                    if ova:
                        inherited=current(('color1','cg_teamColor','cg_enemyColor')[i],('7','white','green')[i])
                        colour=palette_rgb(raw or inherited)
                        reset.configure(text=tr('Inherit' if i else 'Default colour'),state='disabled' if i and not raw else 'normal')
                        tint_label.configure(text=tr('Rail colour' if not i else 'Weapon colour'))
                    else:
                        default=('#00ffff','#808080','#2a8000')[i]
                        inherited=current(('cg_ownWeaponColor','cg_teamUpperColor','cg_enemyUpperColor')[i])
                        colour=read_rgb(raw or inherited,default)
                        tint_enabled.set(number(current(force),1))
                    tint.configure(bg=colour,activebackground=colour)
                    saved.configure(text=tr('Unsaved changes') if edits else '',fg='#ff6565')
                    timer.update(dirty=True,card_dirty=True,tint=colour if ova or tint_enabled.get() else None)
                def edit_line(slot,what):
                    key=selected()[slot+2]
                    field,swatch,border,dark=lines[slot]
                    if what=='Color':
                        hexcolor=colorchooser.askcolor(color=swatch['bg'],parent=win)[1]
                        if not hexcolor:return
                        val=hexcolor if ova else '0x'+hexcolor[1:].upper()+'FF'
                    elif what=='Edge':val=str(border.get())
                    else:val=str(field.current())
                    edits[key+what]=val
                    update_lines()
                lines=[]
                for slot,title in enumerate(('Player outline','Weapon outline')):
                    line=field(title,[tr(x) for x in ('Off','Thin','Medium','Thick')],tr('Off'),'Select the width separately for the model and weapon.')
                    line.bind('<<ComboboxSelected>>',lambda e,n=slot:edit_line(n,''))
                    row=frame(controls);row.pack(fill='x',pady=(4,0))
                    swatch=tk.Button(row,width=8,relief='flat',command=lambda n=slot:edit_line(n,'Color'))
                    swatch.pack(side='left')
                    tip(swatch,'Pick the outline colour. Off retains the colour for later.')
                    edge=tk.IntVar()
                    dark=tk.Checkbutton(row,text=tr('Dark edge'),variable=edge,bg=bg,fg=fg,selectcolor='#22272e',font=face,command=lambda n=slot:edit_line(n,'Edge'))
                    dark.pack(side='right')
                    tip(dark,'Add a dark outer edge to the enabled outline.')
                    lines.append((line,swatch,edge,dark))
                tint_label=label(controls,'Weapon colour',dim)
                tint_label.pack(anchor='w',pady=(5,1))
                tone=frame(controls);tone.pack(fill='x')
                tint=tk.Button(tone,width=8,relief='flat',command=lambda:change_tint(True))
                tint.pack(side='left')
                tip(tint,'Choose the rail and effect colour. Only colourable parts change in game.' if ova else
                    'Tint this group’s weapons. Picking a colour enables the override.')
                tint_enabled=tk.IntVar()
                if ova:
                    reset=tk.Button(tone,text=tr('Inherit'),relief='flat',bg='#303640',fg=fg,font=face,command=lambda:change_tint(False))
                    tip(reset,'Keep the original rail colour or follow the team or enemy model colour.')
                else:
                    reset=tk.Checkbutton(tone,text=tr('Override'),variable=tint_enabled,bg=bg,fg=fg,selectcolor='#22272e',font=face,command=lambda:change_tint(False))
                    tip(reset,'Switch the weapon tint on or off without losing the selected colour.')
                reset.pack(side='right')
                style.bind('<<ComboboxSelected>>',select_model)
                for idx in (2,1,0):change_group(idx)
            elif not ova:
                available=[(name,sources(assets,i)[0][0][1]) for i,name in enumerate(NAMES)]
                available=[(n,k) for n,k in available if k.startswith('ql/') and k in assets.index]
                if not available:raise ValueError('Quake Live assets unavailable')
                select=field('Weapon',[n for n,k in available],available[0][0],'Rotate a local weapon. This preview does not change your loadout.')
                def choose_weapon(event=None):
                    path=available[select.current()][1]
                    show_weapon(path)
                select.bind('<<ComboboxSelected>>',choose_weapon)
                choose_weapon()
                previews.queue=[k for n,k in available]
            else:
                names=NAMES[:8]
                select=combo(controls,names,names[0])
                area=frame(controls)
                area.pack(fill='x')
                draft=label(controls,'',dim)
                draft.pack(fill='x',pady=(10,0))
                model=field('Model',[],'','Automatic uses the active provider. Quake Live requires locally prepared assets.')
                sound=field('Sound',[],'','Set the firing sound independently from the visual model.')
                catalog=[sources(assets,i) for i in range(len(names))]
                def key(i,slot):return 'cg_weapon'+('Model','Sound')[slot]+'_'+IDS[i]
                def choice(i,slot):
                    k=key(i,slot)
                    code=number(edits.get(k,cfg.get(k)),3)
                    return code if code in catalog[i][slot] else 0
                def source_name(i,slot,code):
                    entry=catalog[i][slot][code]
                    return entry if slot else entry[0]
                def short(i,slot):
                    code=number(cfg.get(key(i,slot)),3)
                    if code not in catalog[i][slot]:code=0
                    if code:return {'OpenArena':'OA','OpenVampArena':'OVA','Quake Live':'QL'}[source_name(i,slot,code)]
                    if slot:
                        path=sound_key(assets,i,0) or ''
                        actual='QL' if path.startswith('ql/') else 'OA'
                    else:
                        path=catalog[i][0][0][1]
                        actual='QL' if path.startswith('ql/') else 'OVA' if '/ova/weapons/' in path else 'OA'
                    return 'Auto/'+actual if path in assets.index else 'Auto'
                def refresh_rows():
                    for i,title in enumerate(names):
                        dirty=any(key(i,j) in edits for j in range(2))
                        table.item(str(i),values=(('• ' if dirty else '')+title,short(i,0),short(i,1)),tags=('pending',) if dirty else ())
                    changed=any(key(select.current(),j) in edits for j in range(2))
                    draft.configure(text=tr('Pending' if changed else 'Preview')+'   /   '+select.get(),fg='#ffaf82' if changed else '#9ce2ce')
                    saved.configure(text=tr('Unsaved changes') if edits else '',fg='#ff6565')
                def stop_sound():
                    if timer.get('sound_job'):win.after_cancel(timer.pop('sound_job'))
                    if audition:audition.stop()
                    play_sound.configure(text=tr('Play sound'))
                def monitor():
                    timer.pop('sound_job',None)
                    try:
                        if audition.busy():timer['sound_job']=win.after(100,monitor)
                        else:stop_sound()
                    except (OSError,ValueError,KeyError,zipfile.BadZipFile):
                        stop_sound()
                        saved.configure(text=tr('Sound unavailable'))
                def play():
                    nonlocal audition
                    if audition and audition.busy():stop_sound();return
                    stop_sound()
                    i=select.current()
                    try:
                        if not audition:audition=Audition(root)
                        audition.play(previews.sound(sound_key(assets,i,choice(i,1))))
                        play_sound.configure(text=tr('Stop'))
                        monitor()
                    except (ValueError,KeyError,AttributeError,OSError,zipfile.BadZipFile):
                        stop_sound()
                        saved.configure(text=tr('Sound unavailable'))
                def set_choice(i,slot,code):
                    k=key(i,slot)
                    if code==number(cfg.get(k),3):edits.pop(k,None)
                    else:edits[k]=str(code)
                def apply_all(slot):
                    code=choice(select.current(),slot)
                    for i,opts in enumerate(catalog):
                        if code in opts[slot] and len(opts[slot])>1:set_choice(i,slot,code)
                    refresh_rows()
                def tool(parent,title,fn,hint):
                    button=tk.Button(parent,text=tr(title),command=fn,relief='flat',bg='#303640',fg=fg,font=face,pady=3,bd=0)
                    tip(button,hint)
                    return button
                play_sound=tool(controls,'Play sound',play,'Hear this shot at reduced volume. Click again to stop.')
                play_sound.pack(fill='x',pady=(5,3))
                all_row=frame(controls);all_row.pack(fill='x')
                bulk=[]
                for slot,title in enumerate(('Model to all','Sound to all')):
                    item=tool(all_row,title,lambda j=slot:apply_all(j),
                        ('Apply this model source to every compatible weapon. Save to keep the changes.',
                         'Apply this sound source to every compatible weapon. Models stay unchanged.')[slot])
                    item.pack(side='left',fill='x',expand=True,padx=1)
                    bulk.append(item)
                skin=ttk.Style(win)
                skin.configure('Loadout.Treeview',rowheight=max(17,min(26,(height-413)//8)),font=(face[0],-13))
                table=ttk.Treeview(area,columns=('Weapon','Model','Sound'),show='headings',selectmode='browse',height=len(names),style='Loadout.Treeview')
                table.tag_configure('pending',background='#ffddbb',foreground='#381c10')
                for title,col_width in zip(('Weapon','Model','Sound'),(135,78,78)):
                    table.heading(title,text=tr(title))
                    table.column(title,width=col_width,minwidth=42,stretch=True)
                table.pack(fill='x')
                for i in range(len(names)):table.insert('','end',iid=str(i))
                tip(table,'Saved loadout')
                def choose(event=None):
                    i=select.current()
                    if i<0:return
                    origin=event.widget if event else select
                    if origin!=model:stop_sound()
                    for slot,widget in enumerate((model,sound)):
                        opts=catalog[i][slot]
                        labels={code:source_name(i,slot,code) for code in opts}
                        if origin==widget:
                            # Read the selection before changing values. Tk resets the index on some platforms.
                            code=next((k for k,v in labels.items() if v==widget.get()),None)
                            if code is not None:set_choice(i,slot,code)
                        elif origin==select:
                            widget.configure(values=list(labels.values()),state='readonly' if len(opts)>1 else 'disabled')
                            widget.set(labels[choice(i,slot)])
                        bulk[slot].configure(state='normal' if len(opts)>1 else 'disabled')
                    play_sound.configure(state='normal' if sound_key(assets,i,choice(i,1)) else 'disabled')
                    refresh_rows()
                    table.selection_set(str(i))
                    table.see(str(i))
                    if origin==sound:return
                    path=catalog[i][0][choice(i,0)][1]
                    show_weapon(path)
                def from_row(event):
                    picked=table.selection()
                    if picked and int(picked[0])!=select.current():
                        select.current(int(picked[0]))
                        choose()
                table.bind('<<TreeviewSelect>>',from_row)
                for widget in (select,model,sound):widget.bind('<<ComboboxSelected>>',choose)
                choose()
                previews.queue=list(dict.fromkeys(row[0][choice(i,0)][1] for i,row in enumerate(catalog)))
                for i,(_,options) in enumerate(catalog):
                    for code in options:previews.sound(sound_key(assets,i,code))
                try:audition=Audition(root)
                except (AttributeError,OSError):pass
            if page=='weapons':
                scripts=tk.Button(footer,text=tr('Weapon CFG'),font=face,command=lambda:weapon_config(win,cfg,ova,select.get(),language),
                                  bg='#303640',fg='white',relief='flat',pady=4,bd=0,padx=14)
                scripts.pack(side='left',padx=10)
                tip(scripts,'Run your console settings on each weapon change.')
            spin=tk.Checkbutton(controls,text=tr('Rotate'),variable=spinning,bg=bg,fg=fg,font=face,selectcolor='#22272e')
            spin.pack(anchor='w',pady=(12,0))
            tip(spin,'Slow rotation. Drag in the preview for manual control.')
            def values():
                if 'model' in edits and not edits['model']:raise ValueError('Choose your player model.')
                return edits
            tick()
        elif page=='hud':
            from tkinter import filedialog
            folder=game/'hud'
            if folder.resolve()!=folder.absolute():raise ValueError('Linked HUD folder')
            folder.mkdir(exist_ok=True,parents=True)
            replacement={}
            if ova:
                layouts={mode:ova_layout(cfg,mode) for mode in ('Match','Race')}
            else:
                try:layouts={'HUD':oq_layout(cfg,assets,game)}
                except (ValueError,OSError,KeyError,OverflowError):
                    layouts={'HUD':oq_layout(Config([]),assets,game)}
                    replacement={'cg_hudFiles':'ui/hud.txt'}
                    saved.configure(text=tr('HUD unavailable. Showing the default.'))
            top=frame(body)
            top.pack(side='top',fill='x')
            canvas=tk.Canvas(body,width=640,height=480,bg='#11141a',bd=0,highlightthickness=0)
            canvas.pack(side='left')
            controls=frame(body)
            controls.pack(side='right',padx=(18,0),anchor='n')
            mode_keys=tuple(layouts)
            mode=combo(controls,[tr(k) for k in mode_keys],tr(mode_keys[0]))
            def mode_key():return mode_keys[mode.current()]
            if ova:mode.pack(pady=(0,9))
            item=combo(controls,[],'')
            item.pack(pady=(0,10))
            size=tk.IntVar()
            visible=tk.BooleanVar()
            coords=label(controls,'',dim)
            coords.pack(anchor='w')
            dirty=set()
            def draw(*args):
                canvas.delete('all')
                for x in range(0,641,40):canvas.create_line(x,0,x,480,fill='#1d222b')
                for y in range(0,481,40):canvas.create_line(0,y,640,y,fill='#1d222b')
                for i,r in enumerate(layouts[mode_key()][0]):
                    active=i==item.current()
                    if ova and r['name']=='Crosshair':continue
                    if not active and not r['visible']:continue
                    x,y=r['x'],r['y']
                    a=r['w']*r['scale']/200
                    b=r['h']*r['scale']/200
                    color=accent if active else '#'+r['tint'] if ova and r['tint']!='ffffff' else '#525e71'
                    if not ova and 'color' in r and not active:
                        color='#'+bytes(max(0,min(255,round(float(v)*255))) for v in r['color'].split()[:3]).hex()
                    canvas.create_rectangle(x-a,y-b,x+a,y+b,outline=color,width=2,tags=str(i+1)+'a')
                    canvas.create_text(x,y,text=tr(r['name']),fill=fg if active else dim,font=(face[0],-11),tags=str(i+1)+'a')
                    if active:coords.configure(text='X  %d     Y  %d'%(x,y))
                canvas.tag_raise(str(item.current()+1)+'a')
                # The reticle is a separate game setting in both engines.
                for x,y,u,v in ((309,240,316,240),(324,240,331,240),(320,229,320,236),(320,244,320,251)):
                    canvas.create_line(x,y,u,v,width=2,fill='#f4f6fa',tags='reticle')
            def current():
                return layouts[mode_key()][0][item.current()]
            def update(*args):
                r=current()
                r.update(visible=visible.get(),scale=size.get())
                if r.get('loaded')!=(visible.get(),size.get(),r['x'],r['y']):dirty.add(mode_key())
                draw()
            def pick(event=None):
                r=current()
                scale_control.configure(from_=40 if r.get('popup') else 50,resolution=5 if r.get('popup') else 1)
                size.set(r['scale'])
                visible.set(r['visible'])
                r['loaded']=(r['visible'],r['scale'],r['x'],r['y'])
                draw()
            def group(event=None):
                item['values']=[tr(v['name']) for v in layouts[mode_key()][0]]
                item.current(0)
                pick()
            def open_reticle():
                nonlocal cfg
                try:
                    show(win,'crosshair',root,game,ql,ova,use,profile,preset,renderer,extent,receipt,language)
                finally:
                    # Re-open the saved files. A later HUD save must preserve
                    # the reticle and any pending unsaved layout positions.
                    cfg=Config(paths)
                    if win.winfo_exists():win.grab_set()
            def click(e):
                if abs(e.x-320)<=13 and abs(e.y-240)<=13:
                    current().pop('offset',None)
                    open_reticle()
                    return
                tag=canvas.gettags('current')
                if not tag:return
                item.current(int(tag[0][:-1])-1)
                pick()
                r=current()
                remember()
                r['offset']=(r['x']-e.x,r['y']-e.y)
            def drag(e):
                r=current()
                if 'offset' not in r:return
                x,y=r['offset']
                move(x+e.x,y+e.y,True)
            show_part=tk.Checkbutton(controls,text=tr('Visible'),variable=visible,command=update,fg=fg,bg=bg,selectcolor='#262933',font=face)
            show_part.pack(anchor='w',pady=12)
            tip(show_part,'Show this HUD element during a match. Its position is retained when hidden.')
            label(controls,'Scale (%)').pack(anchor='w')
            scale_control=tk.Scale(controls,from_=50,to=200,orient='horizontal',length=190,variable=size,command=update,fg=fg,bg=bg,highlightthickness=0,troughcolor='#333b47')
            scale_control.pack()
            label(controls,'Drag to position',dim).pack(pady=16)
            def hide_part(event):
                remember()
                if not (ova and current()['name']=='Crosshair'):
                    visible.set(False)
                    update()
            canvas.bind('<Button-1>',click)
            win.bind('<Delete>',hide_part)
            canvas.bind('<Motion>',lambda e:canvas.configure(cursor='hand2' if abs(e.x-320)<=13 and abs(e.y-240)<=13 else ''))
            canvas.bind('<B1-Motion>',drag)
            mode.bind('<<ComboboxSelected>>',group)
            def select_part(event):
                pick()
                if ova and current()['name']=='Crosshair':open_reticle()
            item.bind('<<ComboboxSelected>>',select_part)
            from copy import deepcopy
            initial={key:deepcopy(pair[0]) for key,pair in layouts.items()}
            history=[]
            def remember():
                history.append((mode_key(),deepcopy(layouts[mode_key()][0]),adjustments.copy()))
                if len(history)>32:history.pop(0)
            def undo(event=None):
                if not history:return
                key,rows,changes=history.pop()
                mode.current(mode_keys.index(key));layouts[key][0][:]=rows
                adjustments.clear();adjustments.update(changes)
                dirty.add(key)
                group()
            win.bind('<Control-z>',undo)
            statnames=('Health','Armor','Ammo','Portrait')
            lock=tk.BooleanVar(value=False)
            snap=tk.BooleanVar(value=True)
            adjustments=replacement.copy()
            def move(x,y,dragged=False):
                r=current()
                if dragged and snap.get():
                    if abs(x-320)<6:x=320
                    if abs(y-240)<6:y=240
                batch=[r]
                if ova and lock.get() and r['name'] in statnames:
                    batch=[a for a in layouts[mode_key()][0] if a['name'] in statnames]
                for key,target,bound in (('x',x,640),('y',y,480)):
                    delta=max(-min(a[key] for a in batch),min(target-r[key],bound-max(a[key] for a in batch)))
                    for a in batch:a[key]+=delta
                dirty.add(mode_key())
                update()
            for arrow,dx,dy in [('Left',-1,0),('Right',1,0),('Up',0,-1),('Down',0,1)]:
                canvas.bind('<'+arrow+'>',lambda e,x=dx,y=dy:move(current()['x']+x,current()['y']+y))
            canvas.bind('<Button-1>',lambda e:canvas.focus_set(),add='+')
            def options():
                from tkinter import colorchooser
                r=current()
                if ova and r['name']=='Crosshair':open_reticle();return
                popup=editor_window(win,bg=bg)
                popup.transient(win)
                popup.title('HUD  /  '+tr(r['name']))
                popup.help_language=language
                left=frame(popup);left.pack(side='left',anchor='n',padx=16,pady=14)
                right=frame(popup);right.pack(side='right',anchor='n',padx=16,pady=14)
                def field(parent,title,value,minimum,maximum,step=1):
                    line=frame(parent);line.pack(fill='x',pady=2)
                    label(line,title).pack(side='left',padx=4)
                    var=tk.StringVar(value=str(value))
                    box=ttk.Spinbox(line,from_=minimum,to=maximum,increment=step,width=7,textvariable=var)
                    box.pack(side='right')
                    return var
                def button(parent,title,command):
                    w=tk.Button(parent,text=tr(title),command=command,font=face,bg='#303640',fg=fg,bd=0,padx=9,pady=4)
                    w.pack(fill='x',pady=3)
                    return w
                def color(line,initial):
                    b=tk.Button(line,bg='#'+initial,bd=0,width=7,height=1)
                    def choose():
                        value=colorchooser.askcolor(b['bg'],parent=popup)[1]
                        if value:b.configure(bg=value)
                    b.configure(command=choose)
                    b.pack(side='left',padx=3)
                    return b
                label(left,r['name']).pack(anchor='w')
                sx=field(left,'X',r['x'],0,640)
                sy=field(left,'Y',r['y'],0,480)
                if ova:
                    alpha=field(left,'Opacity (%)',30+10*r['alpha'],30,100,10)
                    alignments=('Default','Left','Center','Right')
                    align=combo(left,[tr(v) for v in alignments],'')
                    align.current(r['align'][0]//2048+2*(r['align'][1]//1024))
                    align.pack(pady=4)
                    line=frame(left);line.pack(fill='x',pady=3)
                    label(line,'Colour').pack(side='left')
                    tint=color(line,r['tint'])
                    order=adjustments.get('cg_hudStatOrder',cfg.get('cg_hudStatOrder','0123'))
                    if sorted(order)!=list('0123'):order='0123'
                    ordered=list(order)
                    def swap_slot():
                        ordered.append(ordered.pop(0))
                        orderbutton.configure(text=' / '.join(tr(statnames[int(i)]) for i in ordered))
                    orderbutton=button(left,'',swap_slot)
                    orderbutton.configure(text=' / '.join(tr(statnames[int(i)]) for i in ordered))
                    tip(orderbutton,'Rotate the four statistics in the HUD.')
                    health='cg_hud'+mode_key()+'Health'
                    old=adjustments.get(health,cfg.get(health))
                    if not re.fullmatch('[01][A-Fa-f0-9]{22}',old):old='01432ff3434ffdf4271ed76'
                    enabled=tk.BooleanVar(value=old[0]=='1')
                    tk.Checkbutton(left,text=tr('Health colours'),variable=enabled,bg=bg,fg=fg,selectcolor='#262933').pack(anchor='w')
                    low=field(left,'Low HP',int(old[1:3],16),0,198)
                    medium=field(left,'Medium HP',int(old[3:5],16),1,199)
                    line=frame(left);line.pack(pady=4)
                    colors=[color(line,old[i:i+6]) for i in (5,11,17)]
                elif not r.get('popup'):
                    sw=field(left,'Width',r['w'],0,1280)
                    sh=field(left,'Height',r['h'],0,960)
                    sf=field(left,'Text (%)',round(r['font']*100),1,500)
                    style=field(left,'Text style',r['style'],0,8)
                    anchor=combo(left,[tr(v) for v in ('Stretch','Left','Center','Right')],'')
                    anchor.current(max(0,min(r['anchor'],3)))
                    anchor.pack(pady=5)
                    col=[min(255,max(0,round(255*float(v)))) for v in r['color'].split()]
                    if len(col)!=4:raise ValueError('HUD colour')
                    alpha=field(left,'Opacity (%)',round(col[3]/2.55),0,100)
                    line=frame(left);line.pack(fill='x',pady=3)
                    label(line,'Colour').pack(side='left')
                    tint=color(line,bytes(col[:3]).hex())
                fields=[]
                label(right,'HUD').pack(anchor='w')
                for title,key,lo,hi,step,pct in HUD_OPTIONS[ova]:
                    oldval=adjustments.get(key,cfg.get(key))
                    try:num=round(float(oldval)*(100 if pct else 1))
                    except (ValueError,OverflowError):num=None
                    # Empty means inherit the engine default. Never persist a guessed value.
                    shown='' if num is None else str(num)
                    fields.append((field(right,title+(' (%)' if pct else ''),shown,lo,hi,step),shown,key,lo,hi,pct))
                def finish():
                    popup.destroy()
                    win.grab_set()
                def apply():
                    try:
                        changes={}
                        x,y=float(sx.get()),float(sy.get())
                        if ova:x,y=round(x),round(y)
                        if not 0<=x<=640 or not 0<=y<=480:raise ValueError('Position')
                        for var,initial,key,lo,hi,pct in fields:
                            if var.get()==initial:continue
                            n=int(var.get())
                            if not lo<=n<=hi:raise ValueError(key)
                            changes[key]=str(n/100 if pct else n)
                        remember()
                        if ova:
                            a,b=int(low.get()),int(medium.get())
                            opacity=int(alpha.get())
                            if not 0<=a<b<=199 or opacity not in range(30,101,10):raise ValueError('HP / opacity')
                            value='%d%02x%02x'%(enabled.get(),a,b)+''.join(w['bg'][1:] for w in colors)
                            if value!=old:changes[health]=value
                            if order!=''.join(ordered):changes['cg_hudStatOrder']=''.join(ordered)
                            r.update(tint=tint['bg'][1:],alpha=opacity//10-3,align=((align.current()&1)*2048,(align.current()>>1)*1024))
                        elif not r.get('popup'):
                            w,h,font,sty,opacity=float(sw.get()),float(sh.get()),int(sf.get()),int(style.get()),int(alpha.get())
                            if not (0<=w<=1280 and 0<=h<=960 and 1<=font<=500 and 0<=sty<=8 and 0<=opacity<=100):raise ValueError('HUD size / opacity')
                            rgb=bytes.fromhex(tint['bg'][1:])
                            rgba=r['color'] if list(rgb)==col[:3] and opacity==round(col[3]/2.55) else ' '.join('%g'%a for a in [*(u/255 for u in rgb),opacity/100])
                            r.update(w=w,h=h,font=font/100,style=sty,anchor=anchor.current(),color=rgba)
                            dirty.add(mode_key())
                            draw()
                        adjustments.update(changes)
                        if (x,y)!=(r['x'],r['y']):move(x,y)
                        elif ova:
                            dirty.add(mode_key())
                            draw()
                        finish()
                    except ValueError as exc:messagebox.showerror('HUD',editor_error(exc,language),parent=popup)
                button(left,'Apply',apply)
                button(left,'Cancel',finish)
                popup.protocol('WM_DELETE_WINDOW',finish)
                popup.grab_set()
            def preset(k):
                class Defaults:
                    def get(self,key,default=''):return default
                remember()
                rows=layouts[mode_key()][0]
                for row,default in zip(rows,ova_layout(Defaults(),mode_key())[0]):
                    row.update(default)
                    if k==1:row['scale']=80
                    if k==2 and row['name'] in ('Portrait','FPS','Netgraph','Radar','Killfeed'):row['visible']=False
                dirty.add(mode_key())
                pick()
            def reset_item():
                remember()
                key=mode_key()
                rows=ova_layout(Config([]),key)[0] if ova else initial[key]
                current().update(deepcopy(rows[item.current()]))
                dirty.add(key)
                pick()
            def restore_all():
                remember()
                key=mode_key()
                layouts[key][0][:]=deepcopy(initial[key])
                dirty.add(key)
                pick()
            line=frame(controls)
            line.pack(fill='x',pady=4)
            for title,action in [('X',lambda:move(320,current()['y'])),('Y',lambda:move(current()['x'],240)),('Reset',reset_item),('Undo',undo)]:
                btn=tk.Button(line,text=tr(title),command=action,fg=fg,bg='#303640',bd=0,pady=4)
                btn.pack(side='left',fill='x',expand=True,padx=1)
                tip(btn,'Center '+title if title in ('X','Y') else title)
            for title,var in ([('Drag stats',lock)] if ova else [])+[('Snap to centre',snap)]:
                tk.Checkbutton(controls,text=tr(title),variable=var,bg=bg,fg=fg,selectcolor='#262933').pack(anchor='w')
            for title,action in [('HUD options',options)]+([('Default',lambda:preset(0)),('Compact',lambda:preset(1)),('Minimal',lambda:preset(2))] if ova else [('Reset all',restore_all)]):
                tk.Button(controls,text=tr(title),font=face,command=action,fg=fg,bg='#303640',bd=0,pady=4).pack(fill='x',pady=2)
            def hud_file(load,path=None):
                nonlocal layouts,initial
                ext='.ovahud' if ova else '.txt'
                types=[('OVA HUD','*.ovahud')] if ova else [('Quake Live HUD','*.txt *.menu' if load else '*.txt')]
                prompt=filedialog.askopenfilename if load else filedialog.asksaveasfilename
                if not path:path=prompt(parent=win,initialdir=folder,defaultextension=ext,filetypes=types)
                if not path:return
                path=Path(path)
                try:
                    if load:
                        if ova:
                            new,changes=load_ova_hud(path)
                            for pagekey in new:
                                new[pagekey][0][16].update(layouts[pagekey][0][16])
                        else:
                            pair=oq_layout(cfg,assets,game,path)
                            new,changes={'HUD':pair},pair[1].options
                        if (dirty or adjustments) and not messagebox.askyesno('HUD',tr('Replace current HUD edits?'),parent=win):return
                        layouts=new
                        initial={key:deepcopy(pair[0]) for key,pair in layouts.items()}
                        adjustments.clear()
                        adjustments.update(changes)
                        dirty.update(layouts)
                        history.clear()
                        group()
                        saved.configure(text=path.name[:28]+'   /   '+tr('Press Save to apply'))
                    else:
                        if ova:save_ova_hud(path,cfg,adjustments,layouts)
                        else:
                            save=layouts['HUD'][1]
                            save(path,adjustments)
                            if path in getattr(save,'files',{}):
                                # Rebase the editor after saving over its own list.
                                pair=oq_layout(cfg,assets,game,path)
                                layouts={'HUD':pair}
                                initial={'HUD':deepcopy(pair[0])}
                                history.clear()
                                dirty.add('HUD')
                                group()
                        saved.configure(text=tr('Saved')+'   /   '+path.name[:36])
                        if path.parent==folder:refresh_huds(path.stem)
                except (OSError,ValueError,OverflowError,KeyError,TypeError,RecursionError,IndexError) as exc:
                    messagebox.showerror('HUD',editor_error(exc,language)[:180],parent=win)
            def delete_hud(path):
                if not ova:
                    if cfg.get('cg_hudFiles').lower()=='hud/'+path.name.lower() or path in layouts['HUD'][1].files:
                        raise ValueError('Select and save a different HUD first.')
                    text=read_hud(path)
                    if '// OQ-HUD-1 ' not in text:raise ValueError('Only launcher profiles can be removed.')
                    # Only delete generated, unshared menu documents.
                    refs=set(oq_references(text))
                    for other in folder.glob('*.txt'):
                        if other!=path:refs.difference_update(oq_references(read_hud(other)))
                    for ref in refs:
                        if re.fullmatch('hud/'+re.escape(path.stem)+r'(?:_\d+)?\.menu',ref):
                            child=folder/Path(ref).name
                            if child.resolve()==child.absolute():child.unlink(missing_ok=True)
                path.unlink()
                saved.configure(text=tr('Deleted')+'   /   '+path.stem)
            refresh_huds=profile_bar(top,folder,'.ovahud' if ova else '.txt',lambda p:hud_file(False,p),
                lambda p:hud_file(True,p),delete_hud,language,tr('HUD profiles'))
            files=tk.Menubutton(footer,text=tr('File')+'  ▾',bg='#303640',
                               fg='white',activebackground='#414957',activeforeground='white',font=face,pady=4,padx=9,bd=0)
            menu=tk.Menu(files,tearoff=False)
            menu.add_command(label=tr('Load HUD...'),command=lambda:hud_file(True))
            menu.add_command(label=tr('Save HUD as...'),command=lambda:hud_file(False))
            files.configure(menu=menu)
            files.pack(side='left',padx=3)
            group()
            def values():
                if not ova:return dict(adjustments,**(layouts['HUD'][1](settings=adjustments) if dirty else {}))
                return dict(adjustments,**{k:v for m in dirty for k,v in layouts[m][1]().items()})
        else:raise ValueError('Unknown page')
        footer.pack(fill='x',pady=(0,18),padx=18)
        def submit():
            nonlocal cfg
            try:
                cfg.save(values())
                if page in ('player','weapons'):
                    cfg=Config(paths)
                    edits.clear()
                    if page=='weapons':refresh_rows()
                    saved.configure(text=tr('Saved'),fg='#9ce2ce')
                    return
            except Exception as error:
                messagebox.showerror(tr('Profile'),editor_error(error,language),parent=win)
                return
            win.destroy()
        def request_close():
            if page in ('weapons','player') and edits:
                answer=messagebox.askyesnocancel(tr('Unsaved changes'),tr('Save changes before closing?'),parent=win)
                if answer is None:return
                if answer:
                    submit()
                    if edits:return
            win.destroy()
        win.protocol('WM_DELETE_WINDOW',request_close)
        buttons=[('Close',request_close,'#303640')] if page=='preview' or (page=='weapons' and not ova) else [('Save',submit,accent),('Close' if page in ('player','weapons') else 'Cancel',request_close,'#303640')]
        for title,cmd,color in buttons:
            action=tk.Button(footer,text=tr(title),command=cmd,bg=color,activebackground='#414957',fg='white',
                      relief='flat',font=face,width=11,pady=4,bd=0)
            action.pack(side='right',padx=4)
            tip(action,'Save only the edited settings to your active game profile.' if title=='Save' else
                'Close the preview and return to the launcher.' if page=='preview' else
                'Close this editor. You can save pending changes before leaving.' if title=='Close' else
                'Close without changing the game profile.')
        win.bind('<Escape>',lambda e:request_close())
        win.update_idletasks()
        if page=='hud':width,height=win.winfo_reqwidth(),win.winfo_reqheight()
        win.geometry('+%d+%d'%(max(0,(win.winfo_screenwidth()-width)//2),
                               max(0,(win.winfo_screenheight()-height)//2)))
        win.deiconify()
        win.lift()
        win.grab_set()
        win.wait_window()
    finally:
        if audition:audition.close()
        if previews:previews.close()
        for job in ('job','poll','sound_job','mesh_job'):
            if not timer.get(job):continue
            try:win.after_cancel(timer[job])
            except (tk.TclError,ValueError):pass
        if pool:pool.shutdown(wait=False,cancel_futures=True)
        if gl:gl.close()
        if assets:assets.close()
        if win.winfo_exists():win.destroy()

if __name__=='__main__':
    base,folder,profile,page,preset,renderer,language,*provider=sys.argv[1:]
    if profile not in ('ova-profile.cfg','q3config.cfg'):raise ValueError('Profile')
    if os.name=='nt':
        lib=Path(sys.executable).parent/'tcl'
        os.environ.update(TCL_LIBRARY=str(lib/'tcl8.6'),TK_LIBRARY=str(lib/'tk8.6'))
    import tkinter as tk
    from tkinter import messagebox
    app=tk.Tk()
    app.withdraw()
    if os.name=='nt':
        install_editor_icon(app, Path(base))
    try:result=show(app,page,Path(base),Path(folder),Path(provider[0]) if provider else None,True,profile=profile,preset=preset,renderer=renderer,
             receipt=provider[1] if len(provider)==2 else None,language=language)
    except Exception as error:
        messagebox.showerror('OpenVampArena',editor_error(error,language),parent=app)
        raise SystemExit(2)
    finally:app.destroy()
    if result==4:raise SystemExit(4)
