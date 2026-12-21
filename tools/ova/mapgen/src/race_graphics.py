"""Q3 draw stages, local UV registration and original high-contrast pad maps.
Geometry/velocity come from the real trigger. Static pigment never flashes off.
"""
import math,struct
from pathlib import Path

GUIDE={'edge_seam':(205,170,98)}
KINDS=('start','lift','hyper','tactical')
S=128

def pixel(kind,x,y,n=S):
    # v=0 is the nose. Patterns expressed in the plane of each actual device.
    a=(x+.5)/n-.5;b=.5-(y+.5)/n
    rad=math.hypot(a,b)
    rim=(.426<rad<.465) if kind=='lift' else (.432<max(abs(a),abs(b))<.462)
    if kind=='lift':
        ink=rim or .295<rad<.344 or .141<rad<.187 or rad<.045
    else:
        # Filled chevron with the apex pointing along +forward.
        def chev(center,half=.345,thick=.085):
            intercept=center-abs(a)*.76
            return abs(a)<half and abs(b-intercept)<thick*.5
        ink=rim or (chev(.29) or chev(-.008) if kind=='hyper' else chev(.25,.34,.13))
        if kind=='hyper':ink=ink or chev(-.284,.29,.075)
        else:ink=ink or ((abs(a)<.07) and -.32<b<.16)
    matte=(26,27,23) if max(abs(a),abs(b))<.42 else (38,38,31)
    col=(237,192,43) if ink else matte
    mask=(100,80,15) if ink else (0,0,0)
    return col,mask

def tail(x,y,frame,n=S):
    a=(x+.5)/n-.5;b=(y+.5)/n
    # Six individually illuminated pairs, advancing towards the nose.
    on=.355<abs(a)<.418 and abs(b-(.85-.14*frame))<.052
    return (239,222,107) if on else (0,0,0)

def image(path,fn,n=S):
    head=bytearray(18);head[2]=2;struct.pack_into('<HH',head,12,n,n);head[16]=24;head[17]=0
    data=bytearray()
    for y in reversed(range(n)):
        for x in range(n):data.extend(reversed(fn(x,y)))
    path.write_bytes(head+data)

def uv_params(vis):
    d=vis['forward'];l=math.hypot(d[0],d[1]);fx,fy=d[0]/l,d[1]/l
    w,h=vis['width'],vis['length'];x,y,*_=vis['center']
    u=(fy/w,-fx/w,0.);v=(-fx/h,-fy/h,0.)
    return u,v,(.5-x*u[0]-y*u[1],.5-x*v[0]-y*v[1])

def texcoords(vis,p):
    u,v,off=uv_params(vis)
    return (sum(i*j for i,j in zip(u,p))+off[0],sum(i*j for i,j in zip(v,p))+off[1])

def write_graphics(scene,base):
    tex=base/'textures'/scene.prefix;sf=base/'scripts'/(scene.prefix+'.shader');root='textures/'+scene.prefix+'/'
    blocks=[]
    for k,c in GUIDE.items():
        image(tex/(k+'.tga'),lambda x,y:c,16);p=root+k
        if k.startswith('guide_'):
            blocks.append(p+'\n{\n qer_editorimage '+p+'.tga\n surfaceparm nonsolid\n surfaceparm trans\n surfaceparm nolightmap\n surfaceparm nomarks\n cull none\n { map '+p+'.tga\n rgbGen identity\n }\n}\n')
        else:
            blocks.append(p+'\n{\n qer_editorimage '+p+'.tga\n { map $lightmap\n rgbGen identity\n }\n { map '+p+'.tga\n blendFunc filter\n rgbGen identity\n }\n}\n')
    bands=scene.metadata.get('turn_wall_bands',[])
    if bands:
        from race_surface_art import turn_sheet
        turn_sheet(tex/'turn_sweep.tga',tex/'wall.tga')
        for b in bands:
            name=root+b['material'];pic=root+'turn_sweep.tga'
            vec=lambda a:'( '+' '.join(format(j,'.10f') for j in a)+' )'
            U,V,of=b['uv_u'],b['uv_v'],b['uv_offset']
            blocks.append(name+'\n{\n qer_editorimage '+pic+'\n q3map_lightmapSampleSize 16\n { map $lightmap\n rgbGen identity\n }\n { map '+pic+'\n blendFunc filter\n rgbGen identity\n tcGen vector '+vec(U)+' '+vec(V)+'\n tcMod transform 1 0 0 1 %.10f %.10f\n }\n}\n'%tuple(of))
    for kind in KINDS:
        image(tex/('pad_'+kind+'.tga'),lambda x,y:pixel(kind,x,y)[0])
        image(tex/('pulse_'+kind+'.tga'),lambda x,y:pixel(kind,x,y)[1])
    for i in range(6):image(tex/('speed_fx'+str(i)+'.tga'),lambda x,y:tail(x,y,i))
    for rec in scene.metadata.get('race_devices',[]):
        if rec['kind']=='teleport':continue
        v=rec['visual'];kind=rec['kind'];name=v['material'];p=root+name
        if not (name.isascii() and name.replace('_','').isalnum() and len(p)<64):raise ValueError('Invalid pad shader name '+p)
        u,t,of=uv_params(v)
        num=lambda v:format(v,'.10f').rstrip('0').rstrip('.') or '0'
        vec=lambda a:'( '+' '.join(num(j) for j in a)+' )'
        tc='  tcGen vector '+vec(u)+' '+vec(t)+'\n  tcMod transform 1 0 0 1 '+num(of[0])+' '+num(of[1])+'\n'
        base_path=root+'pad_'+kind+'.tga';light=root+'pulse_'+kind+'.tga'
        # Local UV is identical across all coplanar fragments of the single design.
        data=p+'\n{\n qer_editorimage '+base_path+'\n surfaceparm nomarks\n q3map_lightmapSampleSize 16\n'
        data+=' { map $lightmap\n   rgbGen identity\n }\n { map '+base_path+'\n   blendFunc filter\n   rgbGen identity\n'+tc+' }\n'
        data+=' { map '+light+'\n   blendFunc add\n   rgbGen wave sin 0.42 0.20 0 0.80\n'+tc+' }\n'
        if kind=='hyper':
            data+=' { animMap 8 '+' '.join(root+'speed_fx'+str(i)+'.tga' for i in range(6))+'\n   blendFunc add\n   rgbGen const ( 0.72 0.72 0.72 )\n'+tc+' }\n'
        blocks.append(data+'}\n')
        rec['visual'].update(pigment='black_yellow',pulse_hz=.8,animated_side_lights=(kind=='hyper'),uv_u=u,uv_v=t,uv_offset=of)
    with sf.open('a',encoding='ascii',newline='\n') as f:f.write('\n'+'\n'.join(blocks))
