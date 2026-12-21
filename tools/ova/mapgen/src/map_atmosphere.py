"""Local static architecture, baked spot lighting, original short positional audio and radar contract."""
import math,wave,struct,random,shutil
from pathlib import Path
from geometry import Spatial
from race_signage import _at,_panel,_visible

COLOURS={'lamp_ice':(133,212,224),'lamp_warm':(229,181,95),'radar_panel':(21,30,33),'radar_letters':(169,213,194),'fixture_dark':(51,63,64)}
FONT={'U':['101','101','101','101','111'],'P':['110','101','110','100','100'],'S':['111','100','111','001','111']}
def _rect(scene,c,rt,fw,w,h,mat,tag,a=0,b=2):
    return scene.add(_panel(c,rt,fw,[(-w/2,-h/2),(w/2,-h/2),(w/2,h/2),(-w/2,h/2)],a,b,mat,tag))
def _plus(p,v,d):return tuple(x+(v[i] if i<len(v) else 0)*d for i,x in enumerate(p))
def _spot(sc,p,q,lum,radius,col):
    name='ova12_lamp_%03d'%len(sc.metadata.setdefault('spotlights',[]))
    sc.entity('light',p,target=name,radius=radius,light=lum,_color=col)
    sc.entity('info_null',q,targetname=name)
    sc.metadata['spotlights'].append(dict(source=p,target=q,radius=radius,power=lum,key=name))


def room_lighting(sc):
    ns=sc.metadata['centerline'];skip=set(sc.metadata.get('discontinuity_after',[]));fixtures=[]
    for ch in sc.metadata['chapters']:
        kind=ch['kind']
        if kind not in ('precision_tunnel','speed_gap','lift_deck','portal_transfer'):continue
        st=ch['start_s'];L=ch['length']
        sites=([st+90+i*192 for i in range(1+int(max(0,L-180)//192))] if kind=='precision_tunnel' else [st+.18*L,st+.76*L])
        for j,s in enumerate(sites):
            p,w,f,r=_at(ns,s,skip);side=-1 if j%2 else 1;h=352 if kind=='precision_tunnel' else 512
            shade='lamp_ice' if kind in ('precision_tunnel','portal_transfer') else 'lamp_warm'
            for k in [-1,1]:
                center=(p[0]+r[0]*k*(w*.5-2.5),p[1]+r[1]*k*(w*.5-2.5),p[2]+(h-74 if kind=='precision_tunnel' else 193))
                # Backed, non-solid strips, inset against the existing side wall. No hanging crossbeam.
                rt=(-k*f[0],-k*f[1]);normal=(k*r[0],k*r[1])
                _rect(sc,center,rt,normal,66 if kind=='precision_tunnel' else 88,14,'fixture_dark','wall luminaire trim')
                _rect(sc,center,rt,normal,58 if kind=='precision_tunnel' else 78,7,shade,'wall luminaire',-1.2,-.4)
            if j%2==0:
                pos=(p[0]+side*r[0]*(w*.5-18),p[1]+side*r[1]*(w*.5-18),p[2]+h-80)
                aim=(p[0]+32*f[0],p[1]+32*f[1],p[2]+18);_spot(sc,pos,aim,285,106,'0.64 .86 1' if shade=='lamp_ice' else '1 .80 .53')
            fixtures.append({'chapter':kind,'s':round(s,2),'material':shade})
    sc.metadata['light_rhythm']={'fixtures':fixtures,'tunnel_pitch_u':192,'baked':True,'global_brightness_flashing':False}
def mark_radar(sc):
    md=sc.metadata;ns=md['centerline'];skip=set(md.get('discontinuity_after',[]));out=[]
    # Each board is measured on its own straight, not between teleporter spaces.
    for kind in ('precision_tunnel','speed_gap','mega_void'):
        m=next((c for c in md['chapters'] if c['kind']==kind),None)
        if not m:continue
        L=m['length'];s=m['start_s'];gate=s+min(104,L*.08);station=s+(min(m.get('runup',L*.63)-72,760) if kind in ('speed_gap','mega_void') else L*.55)
        p,w,f,r=_at(ns,gate,skip);q,wq,fq,rq=_at(ns,station,skip)
        # A transverse, cantilevered timing display faces the arriving racer.
        # Its shoulder is anchored to the wall; all fixtures remain non-solid.
        rt=rq;outward=fq;inward=(-fq[0],-fq[1])
        hw=min(132,(wq-12)*.5);off=max(0,wq*.5-hw-4)
        center=(q[0]+rq[0]*off,q[1]+rq[1]*off,q[2]+206)
        arm=(q[0]+rq[0]*(wq*.25),q[1]+rq[1]*(wq*.25),q[2]+259)
        _rect(sc,arm,rt,outward,wq*.5+5,12,'fixture_dark','speed radar cantilever',4,12)
        _rect(sc,center,rt,outward,hw*2,122,'fixture_dark','speed radar frame')
        _rect(sc,center,rt,outward,hw*2-6,116,'radar_panel','speed radar glass',-1.1,-.3)
        _rect(sc,(center[0],center[1],center[2]-56),rt,outward,hw*2-12,2,'lamp_ice','speed radar underline',-1.9,-1.3)
        # Actual physical non-numeric symbol; no scripted decorative fake speeds.
        for idx,char in enumerate('UPS'):
            for row,line in enumerate(FONT[char]):
                for col,bit in enumerate(line):
                    if bit!='1':continue
                    dx=(idx*4+col-5)*3.0;cp=(center[0]+rt[0]*dx,center[1]+rt[1]*dx,center[2]+44+(2-row)*3.0)
                    _rect(sc,cp,rt,outward,2.96,2.96,'radar_letters','fixed UPS legend',-1.9,-1.3)
        b=_plus(center,inward,3.2);b=(b[0],b[1],b[2]-6)
        if not _visible(Spatial(sc.brushes), (p[0],p[1],p[2]+50),b):
            raise ValueError('Radar board occluded from its measurement gate: '+kind)
        out.append(dict(id='R'+str(len(out)+1),gate=p,forward=f,halfwidth=w/2,zmin=p[2]-12,zmax=p[2]+340,
                        board=b,right=rt,digit_height=min(64,(2*hw-16)/2.9),gate_station=round(gate,2),board_station=round(station,2)))
    md['radar']=out
def race_audio(sc,enabled):
    sc.metadata['audio_cues']=[];notes=sc.metadata['audio_cues'];pref='sound/ova_mg12/'
    if not enabled:return
    ns=sc.metadata['centerline'];skip=set(sc.metadata.get('discontinuity_after',[]))
    def speaker(kind,origin,**kw):
        sc.entity('target_speaker',origin,noise=pref+kind+'.wav',**kw);notes.append(dict(cue=kind,origin=origin,scope='positional',**kw))
    # No new timer targets on Start/Finish: some OVA legacy scanners reject helper
    # entities with the same timer targetname. Use separate sound-only triggers.
    from race import Node,gate_brush
    def sensor(p,kind,tag,half=64,depth=20):
        dest='ova_fx_'+tag
        sc.brush_entity('trigger_multiple',gate_brush(p,half,depth,0,192,'trigger'),target=dest,wait=1)
        speaker(kind,(p.x,p.y,p.z+60),targetname=dest)
    # OVA supplies its own real finish cue; no duplicate victory/record sound.
    sensor(Node(**sc.metadata['start']),'start','start',65)
    for i,d in enumerate(sc.metadata.get('race_devices',[])):
        if d['kind'] not in ('lift','hyper'):continue
        tr=next(bs[0] for e,bs in sc.entities if e.get('classname')=='trigger_push' and e.get('target')==d['target'])
        ident='ova_fx_dev_'+str(i);sc.brush_entity('trigger_multiple',tr,target=ident,wait=1)
        p=d['visual']['center'];speaker(d['kind'],(p[0],p[1],p[2]+28),targetname=ident)
    # The transponder has its own small click; not used for numeric calculation.
    for g in sc.metadata['radar']:
        p,w,f,r=_at(ns,g['gate_station'],skip);yaw=math.degrees(math.atan2(f[0],f[1]))
        n=Node(*p,yaw,w,g['gate_station'],0);sensor(n,'radar','radar_'+g['id'],w*.44,16)
    ch=next((c for c in sc.metadata['chapters'] if c['kind']=='precision_tunnel'),None)
    if ch:
        p,w,f,r=_at(ns,ch['start_s']+.5*ch['length'],skip);speaker('vent',(p[0]+r[0]*(w/2-10),p[1]+r[1]*(w/2-10),p[2]+170),spawnflags=1)
def wavefile(path,kind):
    sr=22050;dur={'start':.22,'radar':.085,'lift':.31,'hyper':.40,'vent':2.0}[kind];n=int(sr*dur)
    rng=random.Random('OVA original '+kind);smooth=0;phase=0;raw=bytearray()
    for i in range(n):
        t=i/sr;u=i/n
        if kind=='vent':
            y=.024*math.sin(2*math.pi*74*t)*(1+.15*math.sin(2*math.pi*2*t))+.009*math.sin(2*math.pi*148*t)
        else:
            smooth=.86*smooth+.14*rng.uniform(-1,1);env=math.sin(math.pi*u)**1.35
            hz={'start':395+250*u,'radar':1190-260*u,'lift':220+420*u,'hyper':440+280*u}[kind]
            phase+=2*math.pi*hz/sr;y=env*((.077 if kind=='radar' else .133)*math.sin(phase)+(.29 if kind=='hyper' else .034)*smooth)
        raw.extend(struct.pack('<h',round(32760*max(-1,min(1,y)))))
    path.parent.mkdir(parents=True,exist_ok=True)
    with wave.open(str(path),'wb') as f:f.setparams((1,2,sr,n,'NONE','not compressed'));f.writeframes(raw)
def write_environment(sc,base,project,folder):
    from race_graphics import image
    tex=base/'textures'/sc.prefix;root='textures/'+sc.prefix+'/';sf=base/'scripts'/(sc.prefix+'.shader');chunks=[]
    for name,rgb in COLOURS.items():
        image(tex/(name+'.tga'),lambda x,y,c=rgb:c,16);t=root+name
        chunks.append(t+'\n{\n qer_editorimage '+t+'.tga\n surfaceparm nonsolid\n surfaceparm trans\n surfaceparm nolightmap\n surfaceparm nomarks\n { map '+t+'.tga\n rgbGen identity\n }\n}\n')
    if sc.metadata.get('course_style')=='arena':
        chunks.append(root+'race_playerclip\n{\n qer_editorimage '+root+'preview.tga\n surfaceparm nonsolid\n surfaceparm playerclip\n surfaceparm nodraw\n surfaceparm nolightmap\n surfaceparm nomarks\n}\n')
    s=sf.read_text().replace(' q3map_sun 0.88',' q3map_skylight 24 2\n q3map_sun 0.88');sf.write_text(s+'\n'+'\n'.join(chunks),encoding='utf-8',newline='\n')
    if sc.mode!='race':return
    for kind in sorted({s['cue'] for s in sc.metadata.get('audio_cues',[])}):wavefile(base/'sound/ova_mg12'/(kind+'.wav'),kind)
    rows=['OVA_RADAR 1']
    for b in sc.metadata['radar']:
        vals=(*b['gate'],*b['forward'],b['halfwidth'],b['zmin'],b['zmax'],*b['board'],*b['right'],b['digit_height'])
        rows.append('RADAR '+b['id']+' '+' '.join('%.6f'%v for v in vals))
    (base/'maps'/(sc.name+'.radar')).write_text('\n'.join(rows)+'\n',encoding='ascii')
    sh=project/'integration/race_radar/scripts/ova_radar.shader'
    if sh.is_file():shutil.copy2(sh,base/'scripts/ova_radar.shader')
    else:raise RuntimeError('Fehlender Radar-Ziffernshader (unvollständiges Generatorpaket).')
