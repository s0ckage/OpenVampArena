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
    def save(self, edits):
        # Prefer the existing file. Imported CFGs execute last. Preserve comments,
        # binds and unrelated values, including non-UTF8 bytes.
        pending={}
        for k,v in edits.items():
            if not re.fullmatch(r'\w+',k) or re.search(r'["\\;\x00-\x1f\x7f]',v) or len(v.encode())>900:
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
            if updated!=original:atomic(path,updated)

class Assets:
    def __init__(self,root,ql,ova):
        self.index={}
        self.ova=ova
        if ova:
            for folder in ('baseoa','openvamparena'):
                for pk in sorted((root/folder).glob('ova[0-9][0-9].pk3')):
                    self.mount(pk,'')
        else:
            self.mount(root/'baseqz/pak01.pk3','')
        if ql:
            self.mount(ql/'baseq3/pak00.pk3','ql/')
    def mount(self,pk,prefix):
        if not pk.is_file():return
        with zipfile.ZipFile(pk) as z:
            for m in z.infolist():
                key=m.filename.lower()
                if key.startswith(('models/','sound/','ui/qz/')) and m.file_size<=8*1024**2:
                    self.index[prefix+key]=(pk,m.filename)
    def data(self,key):
        pk,item=self.index[key]
        with zipfile.ZipFile(pk) as z:
            with z.open(item) as f:return f.read(8*1024**2)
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
    for k,title,pre in [(1,'OpenArena','sound/'),(3,'OpenVampArena','sound/openvamparena/'),(2,'Quake Live','ql/sound/')]:
        if any(pre+'weapons/'+CLIPS[i]+ext in assets.index for ext in ('.wav','.ogg')):
            sounds[k]=title
    return models,sounds

# IDP3 first frame with the optional rotating barrel attached via its tag.
def mesh(assets,path):
    verts=[];faces=[]
    def load(data,tag=None):
        if data[:4]!=b'IDP3' or len(data)<108:raise ValueError('MD3 header')
        frames,nt,ns,_,_,tags,off,end=struct.unpack_from('<8i',data,76)
        if not (0<frames<=1024 and 0<=nt<=64 and 0<ns<=64 and 108<=off<end<=len(data)):raise ValueError('MD3 limits')
        for _ in range(ns):
            _,_,nv,nf,tri,_,_,xyz,size=struct.unpack_from('<9i',data,off+72)
            if not (0<=nv<=8192 and 0<=nf<=16384 and min(tri,xyz)>=108 and off+size<=end and max(xyz+8*nv,tri+nf*12)<=size and len(faces)+nf<=40000):raise ValueError('MD3 surface')
            base=len(verts)
            for i in range(nv):
                pt=[x/64 for x in struct.unpack_from('<3h',data,off+xyz+8*i)]
                if tag:pt=[tag[k]+sum(pt[j]*tag[3+3*j+k] for j in range(3)) for k in range(3)]
                verts.append(pt)
            for i in range(nf):
                ids=struct.unpack_from('<3I',data,off+tri+i*12)
                if max(ids)>=nv:raise ValueError('MD3 index')
                faces.append(tuple(base+k for k in ids))
            off+=size
        barrel=path[:-4]+'_barrel.md3'
        if not tag and barrel in assets.index:
            for i in range(nt):
                pos=tags+112*i
                if data[pos:pos+11]==b'tag_barrel\0':
                    load(assets.data(barrel),struct.unpack_from('<12f',data,pos+64))
                    break
    load(assets.data(path))
    mid=[(max(a)+min(a))*.5 for a in zip(*verts)]
    scale=142/max(0.1,max(math.dist(v,mid) for v in verts))
    return [tuple((v[k]-mid[k])*scale for k in range(3)) for v in verts],faces

def render(model,angle):
    from PIL import Image, ImageDraw
    verts,faces=model
    c,s=math.cos(angle),math.sin(angle)
    pts=[(x*c-y*s,z*.937-(x*s+y*c)*.35,z*.35+(x*s+y*c)*.937) for x,y,z in verts]
    img=Image.new('RGB',(640,400),'#242a33')
    draw=ImageDraw.Draw(img)
    for i,j,k in sorted(faces,key=lambda t:sum(pts[v][2] for v in t)):
        a,b,d=pts[i],pts[j],pts[k]
        u,v,w=b[0]-a[0],b[1]-a[1],b[2]-a[2]
        x,y,z=d[0]-a[0],d[1]-a[1],d[2]-a[2]
        nx,ny,nz=v*z-w*y,w*x-u*z,u*y-v*x
        if abs(nz)<.001:continue
        lum=(-nx*.3+ny*.75+nz*.6)*math.copysign(1,nz)/math.sqrt(nx*nx+ny*ny+nz*nz)
        light=int(56+137*max(0,lum)+40*max(0,lum)**14)
        draw.polygon([(320+2*t[0],200-2*t[1]) for t in (a,b,d)],(light,light+5,light+11))
    return img.resize((320,200),Image.Resampling.LANCZOS)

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
        if s and (not re.fullmatch(r'v[1-4][0-9a-fA-F]+',s) or len(s)!=2+size*(len(group)+(s[1]=='2'))):
            raise ValueError('Unsupported HUD layout')
        for i,(name,x,y,w,h) in enumerate(group):
            rec=s[2+size*i:2+size*(i+1)] or '2801e064fffffff'
            a,b=int(rec[:3],16),int(rec[3:6],16)
            flags=int(rec[8],16)
            rows.append(dict(name=name,x=x+(a&2047)-640,y=y+(b&1023)-480,w=w,h=h,
                align=(a&2048,b&1024),scale=int(rec[6:8],16),
                visible=bool(flags if legacy else flags&8),alpha=7 if legacy else flags&7,
                tint=rec[9:] or 'ffffff'))
    def save():
        values=[]
        for (_,x,y,_,_),r in zip(PLACEMENT,rows):
            dx,dy=round(r['x']-x),round(r['y']-y)
            if abs(dx)>640 or abs(dy)>480:raise ValueError('Position outside the HUD')
            a,b=r['align']
            values.append('%03x%03x%02x%x%s'%(640+dx+a,480+dy+b,r['scale'],r['alpha']+8*r['visible'],r['tint']))
        return {key+'Layout':'v4'+''.join(values[:16]),key+'Extra':'v4'+''.join(values[16:])}
    return rows,save

ITEM=re.compile(r'(?is)\bitemDef\s*\{[^{}]*\}')
def oq_layout(cfg,assets,game):
    src=cfg.get('cg_hudFiles','ui/hud.txt')
    if re.fullmatch('hud/desktop_[0-9]+[.]txt',src):
        path=(game/src).with_suffix('.menu')
        if path.is_symlink() or path.stat().st_size>512000:raise ValueError('Invalid HUD')
        content=path.read_text(encoding='utf8')
    elif src.lower() in ('','ui/hud.txt','ui/qz/oq_hud.txt'):
        content=assets.data('ui/qz/oq_hud.menu').decode()
    else:
        raise ValueError('Custom HUD. Use the in-game editor to preserve its scripts.')
    rows=[]
    for item in ITEM.findall(content):
        def field(k,default=''):
            m=re.search(r'(?im)^\s*'+k+r'[ \t]+([^\r\n]+)',item)
            return m[1].strip() if m else default
        x,y,w,h=map(float,field('rect').split())
        rows.append(dict(name=field('name').strip('"'),x=x+w/2,y=y+h/2,w=w,h=h,
                         visible=field('visible','1')!='0',scale=100,font=float(field('textscale','1'))))
    if not rows:raise ValueError('No HUD elements')
    def save():
        it=iter(rows)
        def update(m):
            r=next(it)
            factor=r['scale']/100
            w,h=r['w']*factor,r['h']*factor
            fields={'rect':' '.join('%g'%v for v in (r['x']-w/2,r['y']-h/2,w,h)),
                    'visible':str(int(r['visible'])),'textscale':'%g'%(factor*r['font'])}
            text=m[0]
            for k,v in fields.items():
                text=re.sub(r'(?im)^([ \t]*'+k+r')[ \t]+[^\r\n]+',lambda match:match[1]+' '+v,text)
            return text
        data=ITEM.sub(update,content)
        stem='hud/desktop_'+str(time.time_ns())
        if (game/'hud').is_symlink():raise ValueError('Linked HUD folder')
        atomic(game/(stem+'.menu'),data.encode())
        atomic(game/(stem+'.txt'),('{ loadMenu { "'+stem+'.menu" } }\n').encode())
        return {'cg_hudFiles':stem+'.txt'}
    return rows,save

def show(parent, page, root, game, ql, ova, use=False, profile='ova-profile.cfg'):
    import tkinter as tk
    from tkinter import ttk, messagebox
    paths=[game/profile] if ova else [game/'qzconfig.cfg',game/'repconfig.cfg']
    if use and not ova: paths.append(game/'oq-import.cfg')
    cfg=Config(paths)
    assets=Assets(root,ql,ova) if page!='name' else None
    bg='#191b21'
    dim='#adb3c1'
    fg='#f2f3f5'
    accent='#bf2448' if ova else '#df4734'
    win=tk.Toplevel(parent,bg=bg)
    win.title(('OpenVampArena' if ova else 'OverQuake')+'   /   '+page.title())
    win.resizable(False,False)
    face=('Segoe UI' if os.name=='nt' else 'DejaVu Sans',-14)
    def label(container,text,color=fg):
        return tk.Label(container,text=text,font=face,fg=color,bg=bg,anchor='w')
    def frame(container):return tk.Frame(container,bg=bg)
    def combo(container,choices,value):
        el=ttk.Combobox(container,values=list(choices),font=face,width=19,state='readonly')
        el.set(value)
        return el
    try:
        body=frame(win)
        body.pack(padx=22,pady=(21,12))
        if page=='name':
            label(body,'Player name').pack(anchor='w',pady=6)
            entry=tk.Entry(body,width=31,bg='#101115',fg=fg,font=face,insertbackground=fg,relief='flat')
            entry.insert(0,cfg.get('name'))
            entry.pack(ipady=7)
            entry.focus_set()
            def values():
                value=entry.get().strip()
                if not value or len(value.encode())>31:raise ValueError('Enter 1 to 31 bytes.')
                return {'name':value}
        elif page=='player':
            models=assets.players()
            if not models:raise ValueError('No complete player models installed.')
            fields=[]
            for i,(role,key) in enumerate([('My player','model'),('Teammates','cg_forceTeamModel'),('Enemies','cg_forceEnemyModel')]):
                name,_,skin=cfg.get(key).lower().partition('/')
                label(body,role).grid(row=i,column=0,padx=8,sticky='w')
                pick=combo(body,['Auto']+sorted(models),name if name in models else 'Auto')
                pick.grid(row=i,column=1,padx=6,pady=10)
                style=combo(body,[],'')
                style.grid(row=i,column=2,padx=6)
                def skins(event=None,pick=pick,style=style,old=skin):
                    choices=sorted(models.get(pick.get(),['']))
                    style['values']=choices
                    style.set(old if not event and old in choices else 'default' if 'default' in choices else choices[0])
                skins()
                pick.bind('<<ComboboxSelected>>',skins)
                fields.append((key,pick,style,(pick.get(),style.get())))
            def values():
                changes={}
                for k,pick,style,old in fields:
                    if old==(pick.get(),style.get()):continue
                    if pick.get()=='Auto':
                        if k=='model':raise ValueError('Choose your player model.')
                        value=''
                    else:value=pick.get()+'/'+style.get()
                    changes[k]=value
                    if k=='model':
                        changes.update(headmodel=value)
                        if ova:changes.update(team_model=value,team_headmodel=value,cg_forceModel='0')
                    elif ova:changes['teamModel' if k=='cg_forceTeamModel' else 'enemyModel']=value
                return changes
        elif page=='weapons' and ova:
            from PIL import ImageTk
            preview=label(body,'')
            preview.grid(row=0,column=1,rowspan=6,padx=(18,0))
            select=combo(body,NAMES,NAMES[0])
            label(body,'Weapon').grid(row=0,column=0,sticky='w')
            select.grid(row=1,column=0)
            model=combo(body,[],'')
            sound=combo(body,[],'')
            for j,(name,widget) in enumerate([('Model',model),('Sound',sound)]):
                label(body,name).grid(row=2+j*2,column=0,sticky='w',pady=(8,0))
                widget.grid(row=3+j*2,column=0)
            edits={}
            animation={}
            def tick():
                if 'mesh' in animation:
                    k=int(time.monotonic()*14)%48
                    frames=animation['frames']
                    if k not in frames:frames[k]=ImageTk.PhotoImage(render(animation['mesh'],k*math.tau/48))
                    preview.configure(image=frames[k],text='')
                win.after(52,tick)
            def choose(event=None):
                i=select.current()
                mo,so=sources(assets,i)
                for widget,items,stem in [(model,{k:v[0] for k,v in mo.items()},'Model'),(sound,so,'Sound')]:
                    key='cg_weapon'+stem+'_'+IDS[i]
                    widget.configure(values=list(items.values()),state='readonly' if len(items)>1 else 'disabled')
                    if event and event.widget==widget:edits[key]=str(list(items)[widget.current()])
                    widget.set(items.get(int(edits.get(key,cfg.get(key,'0'))),items[0]))
                if event and event.widget==sound:return
                path=mo[list(mo)[model.current()]][1]
                animation.clear()
                preview.configure(image='',text='Preview unavailable')
                if path in assets.index:animation.update(mesh=mesh(assets,path),frames={})
            for el in (select,model,sound):el.bind('<<ComboboxSelected>>',choose)
            choose()
            tick()
            def values():return edits
        elif page=='hud':
            layouts={mode:ova_layout(cfg,mode) for mode in ('Match','Race')} if ova else {'HUD':oq_layout(cfg,assets,game)}
            canvas=tk.Canvas(body,width=640,height=480,bg='#11141a',bd=0,highlightthickness=0)
            canvas.pack(side='left')
            controls=frame(body)
            controls.pack(side='right',padx=(18,0),anchor='n')
            mode=combo(controls,layouts,next(iter(layouts)))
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
                for i,r in enumerate(layouts[mode.get()][0]):
                    active=i==item.current()
                    if not active and not r['visible']:continue
                    x,y=r['x'],r['y']
                    a=r['w']*r['scale']/200
                    b=r['h']*r['scale']/200
                    color=accent if active else '#525e71'
                    canvas.create_rectangle(x-a,y-b,x+a,y+b,outline=color,width=2,tags=str(i+1)+'a')
                    canvas.create_text(x,y,text=r['name'],fill=fg if active else dim,font=(face[0],-11),tags=str(i+1)+'a')
                    if active:coords.configure(text='X  %d     Y  %d'%(x,y))
                canvas.tag_raise(str(item.current()+1)+'a')
            def current():
                return layouts[mode.get()][0][item.current()]
            def update(*args):
                r=current()
                r.update(visible=visible.get(),scale=size.get())
                if r.get('loaded')!=(visible.get(),size.get(),r['x'],r['y']):dirty.add(mode.get())
                draw()
            def pick(event=None):
                r=current()
                size.set(r['scale'])
                visible.set(r['visible'])
                r['loaded']=(r['visible'],r['scale'],r['x'],r['y'])
                draw()
            def group(event=None):
                item['values']=[v['name'] for v in layouts[mode.get()][0]]
                item.current(0)
                pick()
            def click(e):
                tag=canvas.gettags('current')
                if tag:
                    item.current(int(tag[0][:-1])-1)
                    pick()
                r=current()
                r['offset']=(r['x']-e.x,r['y']-e.y)
            def drag(e):
                r=current()
                if 'offset' not in r:return
                x,y=r['offset']
                r.update(x=max(0,min(640,x+e.x)),y=max(0,min(480,y+e.y)))
                update()
            tk.Checkbutton(controls,text='Visible',variable=visible,command=update,fg=fg,bg=bg,selectcolor='#262933',font=face).pack(anchor='w',pady=12)
            label(controls,'Scale (%)').pack(anchor='w')
            tk.Scale(controls,from_=50,to=200,orient='horizontal',length=190,variable=size,command=update,fg=fg,bg=bg,highlightthickness=0,troughcolor='#333b47').pack()
            label(controls,'Drag to position',dim).pack(pady=16)
            canvas.bind('<Button-1>',click)
            canvas.bind('<B1-Motion>',drag)
            mode.bind('<<ComboboxSelected>>',group)
            item.bind('<<ComboboxSelected>>',pick)
            group()
            def values():
                return {k:v for m in dirty for k,v in layouts[m][1]().items()}
        else:raise ValueError('Unknown page')
        footer=frame(win)
        footer.pack(fill='x',pady=(0,18),padx=18)
        def submit():
            try:cfg.save(values())
            except Exception as error:
                messagebox.showerror('Profile',str(error),parent=win)
                return
            win.destroy()
        for title,cmd,color in [('Save',submit,accent),('Cancel',win.destroy,'#303640')]:
            tk.Button(footer,text=title,command=cmd,bg=color,activebackground='#414957',fg='white',
                      relief='flat',font=face,width=11,pady=4,bd=0).pack(side='right',padx=4)
        win.bind('<Escape>',lambda e:win.destroy())
        win.update_idletasks()
        win.geometry('+%d+%d'%(max(0,(win.winfo_screenwidth()-win.winfo_reqwidth())//2),
                               max(0,(win.winfo_screenheight()-win.winfo_reqheight())//2)))
        win.deiconify()
        win.lift()
        win.grab_set()
        win.wait_window()
    finally:
        if win.winfo_exists():win.destroy()

if __name__=='__main__':
    base,folder,profile,page,*provider=sys.argv[1:]
    if profile not in ('ova-profile.cfg','q3config.cfg'):raise ValueError('Profile')
    if os.name=='nt':
        lib=Path(sys.executable).parent/'tcl'
        os.environ.update(TCL_LIBRARY=str(lib/'tcl8.6'),TK_LIBRARY=str(lib/'tk8.6'))
    import tkinter as tk
    from tkinter import messagebox
    app=tk.Tk()
    app.withdraw()
    try:show(app,page,Path(base),Path(folder),Path(provider[0]) if provider else None,True,profile=profile)
    except Exception as error:
        messagebox.showerror('OpenVampArena',str(error),parent=app)
        raise SystemExit(2)
    finally:app.destroy()
