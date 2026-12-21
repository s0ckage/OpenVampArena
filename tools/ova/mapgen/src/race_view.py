"""Offline course reader. Uses actual generated faces and TGA pixels, no external JS."""
import base64,struct,math,zlib,json,html
from pathlib import Path
from materials import RACE_FINISHES

def _png(rgb,w,h):
    def block(tag,data):return struct.pack('>I',len(data))+tag+data+struct.pack('>I',zlib.crc32(tag+data)&0xffffffff)
    rows=b''.join(b'\x00'+rgb[y*w*3:(y+1)*w*3] for y in range(h))
    return b'\x89PNG\r\n\x1a\n'+block(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+block(b'IDAT',zlib.compress(rows,7))+block(b'IEND',b'')

def _atlas(path,names,aliases=None):
    size=128;cols=8;rows=math.ceil(len(names)/cols);buf=bytearray(cols*rows*size*size*3);dims={}
    for i,name in enumerate(names):
        file=path/(('sky_up' if name=='sky' else (aliases or {}).get(name,name))+'.tga');img=file.read_bytes()
        w,h=struct.unpack_from('<HH',img,12);dims[name]=(w,h)
        for y in range(size):
            srcy=y*h//size;srcy=srcy if img[17]&32 else h-1-srcy;start=18+3*w*srcy
            line=img[start:start+3*w];row=bytearray(3*size)
            for x in range(size):
                j=3*(x*w//size);row[x*3:x*3+3]=line[j:j+3][::-1]
            off=((i//cols*size+y)*(cols*size)+i%cols*size)*3;buf[off:off+len(row)]=row
    return base64.b64encode(_png(bytes(buf),cols*size,rows*size)).decode(),dims,rows

def write_course_reader(scene,folder,theme):
    names=['floor','wall','ceiling','cover','accent','edge','ramp','platform','checker','red','blue','sky',*RACE_FINISHES]
    from race_graphics import texcoords,GUIDE
    pads={d['visual']['material']:d for d in scene.metadata.get('race_devices',[]) if 'visual' in d}
    from map_atmosphere import COLOURS
    names.extend(list(COLOURS)+list(GUIDE)+list(pads));aliases={k:'pad_'+d['kind'] for k,d in pads.items()}
    bands={b['material']:b for b in scene.metadata.get('turn_wall_bands',[])}
    names.extend(bands);aliases.update({k:'turn_sweep' for k in bands})
    atlas,dims,rows=_atlas(folder/'work'/'baseq3'/'textures'/scene.prefix,names,aliases)
    mesh=bytearray()
    for b in scene.brushes:
        for f in b.faces:
            if f.material not in names:continue
            nx,ny,nz=f.normal;w,h=dims[f.material];ids=f.ids
            axis=max(range(3),key=lambda j:abs(f.normal[j]))
            shade=1 if f.material=='sky' else min(1,.72+.18*max(0,nz)+.10*max(0,nx*.5-ny*.86))
            for j in range(1,len(ids)-1):
                for k in (ids[0],ids[j],ids[j+1]):
                    x,y,z=b.vertices[k];u,v=((y,-z) if axis==0 else (x,-z) if axis==1 else (x,-y))
                    uv=texcoords(pads[f.material]['visual'],(x,y,z)) if f.material in pads else (2*u/w,2*v/h)
                    if f.material in bands:
                        bnd=bands[f.material];uv=tuple(sum(a*b for a,b in zip(bnd[k],(x,y,z)))+off for k,off in zip(('uv_u','uv_v'),bnd['uv_offset']))
                    mesh.extend(struct.pack('<5f4B',x,y,z,*uv,names.index(f.material),round(shade*255),0,0))
    md=scene.metadata
    pts=[[round(n[k],3) for k in ('s','x','y','z','heading')] for n in md['centerline']]
    marks=[{'s':max(8,min(128,md['start']['s']-240)),'name':'Start · Anfahrt'}]
    for m in md.get('sections',[]):
        idx=m.get('first',0);s=m.get('start_s',pts[idx][0] if 0<=idx<len(pts) else 0)
        label={'precision_tunnel':'Präzisionstunnel','speed_gap':'Anlauf und Speed-Gap','platform_field':'Inselfeld · '+str(m.get('island_family','')),'island_canyon':'Canyon-Inselkette · '+str(m.get('island_family','')),'mega_void':'Mega-Abgrund / Pad + Weapon','lift_deck':'Ebenenwechsel','portal_transfer':'Transferportal','tactical_bypass':'Wahlpad mit Nebenlinie','ground_run':'Oberer Steg / untere Bahn','turn45':'45°-Kurve','turn90':'90°-Kurve','hairpin180':'180°-Rückführung','s_bend':'S-Kurve','climb':'Anstieg','descent':'Gefälle'}.get(m.get('kind'),'Abschnitt')
        marks.append({'s':round(max(8,s-110)),'name':str(len(marks)).zfill(2)+' · '+label})
    marks.append({'s':max(8,md['finish']['s']-240),'name':'Ziel · Auslauf'})
    data=json.dumps({'path':pts,'marks':marks,'rows':rows,'name':scene.name},separators=(',',':'),ensure_ascii=True)
    page=PAGE.replace('@@DATA@@',data).replace('@@MESH@@',base64.b64encode(mesh).decode()).replace('@@ATLAS@@',atlas).replace('@@NAME@@',html.escape(scene.name))
    (folder/'STRECKE_3D.html').write_text(page,encoding='utf-8')
    p=folder/'VORSCHAU.html'
    p.write_text(p.read_text(encoding='utf-8').replace('<h1>','<a style="color:#ade6d5" href="STRECKE_3D.html">Strecke aus Spielerhöhe ansehen →</a><h1>',1),encoding='utf-8')

PAGE=r'''<!doctype html><html lang="de"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Streckenbegehung · @@NAME@@</title><style>
*{box-sizing:border-box}body{background:#182026;color:#e7e9e6;font:16px system-ui,sans-serif;max-width:1160px;margin:auto;padding:24px}
header,nav,.legend{display:flex;align-items:center;gap:14px;flex-wrap:wrap}header{justify-content:space-between}header small{letter-spacing:.14em;color:#a7bfbc}h1{margin:8px 0;font-size:clamp(1.55rem,4vw,2.2rem)}p{color:#bfc9ca}
button,select{background:#26353b;color:#f2efe8;border:1px solid #52656b;padding:7px 12px;font:inherit;border-radius:3px}button{cursor:pointer}
canvas{width:100%;height:min(54vw,64vh);min-height:220px;background:#243038;display:block;touch-action:none;border:1px solid #526168}
nav{margin:12px 0}input[type=range]{flex:1;min-width:160px;accent-color:#a4d2c2}output{font-variant-numeric:tabular-nums}.legend{gap:18px;font-size:.9em;margin-top:18px}a{color:#a7dcce}
</style><header><div><small>OPENVAMPARENA / RACE</small><h1>Streckenbegehung</h1></div><a href="VORSCHAU.html">Grundriss &amp; Höhenprofil</a></header>
<p>Geometrie und Materialmuster dieser Map, Kamera 50 Units über dem Bezugsprofil. Vereinfachtes Licht; die Kamerafahrt simuliert keine Sprünge. Die Shader-Anzeigen sind hier als Grundmuster zu sehen; Puls und Lauflicht siehe Materialvorschau.</p>
<canvas id="cv"></canvas><nav><button id="go">Fahrt starten</button><select id="sel" aria-label="Abschnitt"></select><select id="vel" aria-label="Kamerageschwindigkeit"><option value="640">640 u/s</option><option value="1000" selected>1000 u/s</option><option value="1600">1600 u/s</option></select></nav>
<nav><label for="pos">Position</label><input id="pos" type="range" min="8" step="1"><output id="val"></output></nav>
<div class="legend"><span style="color:#f5cb3a">◎ Lift</span><span style="color:#f5cb3a">➜ Vorwärtsschub</span><span style="color:#f5cb3a">❯❯❯ Hyper: zusätzlich laufende Seitenlichter</span><span style="color:#9ee0de">⬡ Transferportal</span><span style="color:#e5ad65">▰ Rocket-/Plasmafläche</span></div>
<p id="read">Bild ziehen zum Umschauen; Doppelklick richtet die Kamera wieder zur Strecke aus. Die u/s-Angabe steuert nur die Vorschau.</p><small>@@NAME@@</small>
<script>
'use strict';const d=@@DATA@@,cv=document.querySelector('#cv'),g=cv.getContext('webgl');const $=x=>document.querySelector(x);
if(!g){$('#read').textContent='WebGL ist nicht verfügbar. Der Grundriss bleibt ohne 3D nutzbar.';}else{
const b=atob('@@MESH@@'),bytes=Uint8Array.from(b,c=>c.charCodeAt(0));const P=g.createProgram();
function sh(kind,text){const s=g.createShader(kind);g.shaderSource(s,text);g.compileShader(s);if(!g.getShaderParameter(s,g.COMPILE_STATUS))throw Error(g.getShaderInfoLog(s));g.attachShader(P,s);}
sh(g.VERTEX_SHADER,'attribute vec3 p; attribute vec2 uv; attribute vec4 m; uniform vec3 eye,fw,rt,up; uniform float asp; varying vec2 tex; varying float slot,shade; void main(){vec3 v=p-eye;float z=dot(v,fw);gl_Position=vec4(dot(v,rt)*1.34/asp,dot(v,up)*1.34,1.00067*z-4.00134,z);tex=uv;slot=m.x;shade=m.y/255.;}');
sh(g.FRAGMENT_SHADER,'precision mediump float;varying vec2 tex;varying float slot,shade;uniform float rows;uniform sampler2D atlas;void main(){vec2 q=(fract(tex)*127.+.5)/128.; float s=floor(slot+.5);vec2 t=(vec2(mod(s,8.),floor(s/8.))+q)/vec2(8.,rows);gl_FragColor=vec4(texture2D(atlas,t).rgb*shade,1.);}');
g.linkProgram(P);if(!g.getProgramParameter(P,g.LINK_STATUS))throw Error(g.getProgramInfoLog(P));g.useProgram(P);
const u=n=>g.getUniformLocation(P,n),buf=g.createBuffer();g.bindBuffer(g.ARRAY_BUFFER,buf);g.bufferData(g.ARRAY_BUFFER,bytes,g.STATIC_DRAW);
function attr(n,num,type,off){let j=g.getAttribLocation(P,n);g.enableVertexAttribArray(j);g.vertexAttribPointer(j,num,type,false,24,off);}
attr('p',3,g.FLOAT,0);attr('uv',2,g.FLOAT,12);attr('m',4,g.UNSIGNED_BYTE,20);g.uniform1f(u('rows'),d.rows);
let tex=g.createTexture();g.bindTexture(g.TEXTURE_2D,tex);for(const p of [g.TEXTURE_WRAP_S,g.TEXTURE_WRAP_T])g.texParameteri(g.TEXTURE_2D,p,g.CLAMP_TO_EDGE);
for(const p of [g.TEXTURE_MIN_FILTER,g.TEXTURE_MAG_FILTER])g.texParameteri(g.TEXTURE_2D,p,g.LINEAR);
let ready=false,im=new Image();im.onload=()=>{g.texImage2D(g.TEXTURE_2D,0,g.RGB,g.RGB,g.UNSIGNED_BYTE,im);ready=true;draw();};im.src='data:image/png;base64,@@ATLAS@@';
g.enable(g.DEPTH_TEST);g.clearColor(.12,.16,.19,1);const path=d.path,pos=$('#pos'),select=$('#sel');pos.max=path[path.length-1][0]-20;
d.marks.forEach((m,i)=>{let e=document.createElement('option');e.value=i;e.textContent=m.name;select.append(e);});
let at=d.marks[0].s,dx=0,dy=0,play=false,pr=0,last=null;const rad=Math.PI/180;
function draw(){pos.value=at;$('#val').textContent=Math.round(at)+' / '+Math.round(path[path.length-1][0])+' u';if(!ready)return;
const k=Math.min(2,devicePixelRatio||1),w=Math.round(cv.clientWidth*k),h=Math.round(cv.clientHeight*k);if(cv.width!==w||cv.height!==h){cv.width=w;cv.height=h;}g.viewport(0,0,w,h);
let j=0;while(j<path.length-2 && path[j+1][0]<=at)j++;const a=path[j],b=path[j+1],span=Math.max(.0001,b[0]-a[0]),t=Math.max(0,Math.min(1,(at-a[0])/span));
const jump=Math.hypot(b[1]-a[1],b[2]-a[2])>Math.max(span*1.6,512),mix=(i)=>a[i]+(jump?0:t)*(b[i]-a[i]);const eye=[mix(1),mix(2),mix(3)+50];
const yaw=(a[4]+(jump?0:t)*((((b[4]-a[4])+540)%360)-180))*rad+dx,tilt=Math.max(-1.2,Math.min(1.2,(jump?0:Math.atan2(b[3]-a[3],span)*.7)+dy));
let x=Math.sin(yaw),y=Math.cos(yaw),co=Math.cos(tilt),si=Math.sin(tilt);g.uniform3fv(u('eye'),eye);g.uniform3fv(u('fw'),[x*co,y*co,si]);g.uniform3fv(u('rt'),[y,-x,0]);g.uniform3fv(u('up'),[-x*si,-y*si,co]);g.uniform1f(u('asp'),w/h);g.clear(g.COLOR_BUFFER_BIT|g.DEPTH_BUFFER_BIT);g.drawArrays(g.TRIANGLES,0,bytes.length/24);}
function stop(){play=false;$('#go').textContent='Fahrt starten';}function tick(ts){if(!play)return;at=Math.min(+pos.max,at+Math.min(.1,(ts-pr)/1000)*Number($('#vel').value));pr=ts;draw();if(at>=+pos.max)stop();else requestAnimationFrame(tick);}
$('#go').onclick=()=>{if(play){stop();return;}if(at>=+pos.max-1)at=8;play=true;pr=performance.now();$('#go').textContent='Pause';requestAnimationFrame(tick);};
select.onchange=()=>{stop();at=d.marks[select.value].s;dx=dy=0;draw();};pos.oninput=()=>{stop();at=+pos.value;draw();};
cv.onpointerdown=e=>{cv.setPointerCapture(e.pointerId);last=[e.clientX,e.clientY];};cv.onpointermove=e=>{if(last){dx-=(e.clientX-last[0])*.004;dy+=(e.clientY-last[1])*.004;last=[e.clientX,e.clientY];draw();}};cv.onpointerup=cv.onpointercancel=()=>last=null;cv.ondblclick=()=>{dx=dy=0;draw();};addEventListener('resize',draw);draw();}
</script></html>'''
