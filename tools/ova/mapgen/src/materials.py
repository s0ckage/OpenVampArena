"""Original procedural materials with real lightmap stages; no external assets."""
from pathlib import Path
import struct
import race_surface_art as art

PALETTES={
 'graphite':{'floor':'66717D','wall':'3C4854','ceiling':'414C58','cover':'7D594C','edge':'B6C4CB','accent':'789DA8','sky':'1C2A39'},
 'frost':{'floor':'788D97','wall':'415967','ceiling':'4D6272','cover':'886D52','edge':'CDDBDF','accent':'8CA8BA','sky':'263C52'},
 'sandstone':{'floor':'857660','wall':'594F43','ceiling':'64594B','cover':'495F70','edge':'D3C4AA','accent':'9E8558','sky':'2B3C50'}
}

def tga(path,color,pattern='flat',size=128):
    rgb=tuple(int(color[i:i+2],16) for i in (0,2,4));pixels=bytearray()
    for y in reversed(range(size)):
        for x in range(size):
            f=1.0
            if pattern=='floor': f=0.86 if x<2 or y<2 else 1.0
            elif pattern=='wall': f=0.88 if y<3 or (x<2 and y<64) else 1.0
            elif pattern=='checker': f=1.0 if ((x//32)+(y//32))%2==0 else 0.12
            elif pattern=='stripe': f=1.0 if ((x+y)//24)%2 else 0.55
            elif pattern=='ceiling': f=0.94 if y%64<2 else 1.0
            elif pattern not in ('flat',): f=race_pixel(pattern,x,y,size)
            pixels.extend(bytes(round(c*f) for c in reversed(rgb)))
    h=bytearray(18);h[2]=2;struct.pack_into('<HH',h,12,size,size);h[16]=24;h[17]=0
    path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(h+pixels)

# Each semantic role has both a colour and a silhouette. Patterns deliberately
# have no world-facing directional arrow: the path geometry supplies orientation.
RACE_FINISHES={
    'pad_lift':('6BD8F6','rings'), 'pad_hyper':('FFAD50','twin'),
    'pad_tactical':('92DEC1','crossdot'), 'pad_start':('F1C873','startband'),
    'portal':('C699E6','iris'), 'impact':('E5AD65','braces'),
    'landing':('A7D7BE','corners'), 'lip':('F9E4B0','lip'),
    'ruler':('A6B5BC','rule'), 'ruler_major':('E8DDC9','major'),
    'datum':('73848D','flat'), 'lift_face':('73BDD0','liftface'),
    'race_structure':('485159','wall'), 'race_grating':('303B46','flat'), 'race_grid':('303B46','racegrid'), 'shaft':('34424C','shaft'), 'hazard':('635247','shaft'),
    'bevel_metal':('B1AEA0','flat'), 'bevel_dark':('617078','flat'),
    'portal_jamb':('323E48','wall'), 'portal_light':('85DADE','flat'),
}

def race_pixel(pattern,x,y,n):
    # Normalised within a repeating tile; renderer keeps fixed Q3 world texscale.
    a=(x+.5)/n; b=(y+.5)/n; u=abs(a-.5); v=abs(b-.5)
    rr=(u*u+v*v)**.5
    if pattern=='racegrid':
        if min(x,y)<2:return .56
        if min(x % (n//4),y % (n//4))<1:return .79
        return 1
    if pattern=='liftface':return .95 if abs(b-(.20+.82*u))<.06 or abs(b-(.50+.82*u))<.05 else .48
    if pattern=='rings':return 1 if (.14<rr<.21 or .32<rr<.39) else .29
    if pattern=='twin':return 1 if .12<v<.24 or .41<v<.46 else .34
    if pattern=='crossdot':return 1 if rr<.09 or (max(u,v)<.37 and min(u,v)<.045) else .29
    if pattern=='startband':return 1 if v<.065 or .33<max(u,v)<.39 else .32
    if pattern=='iris':return 1 if .24<u+v<.31 or .45<u+v<.51 else .34
    if pattern=='braces':return 1 if .30<max(u,v)<.38 and min(u,v)>.18 else .52
    if pattern=='corners':return 1 if .35<max(u,v)<.44 and min(u,v)>.20 else .64
    if pattern=='lip':return 1 if max(u,v)<.44 else .82
    if pattern=='rule':return .84 if u<.05 else .63
    if pattern=='major':return 1 if u<.10 or v<.07 else .80
    if pattern=='shaft':return .60 if x<2 or y<2 else .92
    if pattern=='hazard':return .48 if .32<((a+b)%1)<.53 else .82
    return 1

def write_assets(baseq3,prefix,theme,race_mode=False,architecture=None):
    p=PALETTES[theme];textures=baseq3/'textures'/prefix;scripts=baseq3/'scripts';scripts.mkdir(parents=True,exist_ok=True);textures.mkdir(parents=True,exist_ok=True)
    styles={
      'floor':(p['floor'],'floor'), 'wall':(p['wall'],'wall'), 'ceiling':(p['ceiling'],'ceiling'),
      'cover':(p['cover'],'flat'), 'edge':(p['edge'],'flat'), 'accent':(p['accent'],'stripe'),
      'ramp':(p['floor'],'floor'),'platform':(p['floor'],'floor'),'checker':('E4E4E4','checker'),
      'red':('924E55','flat'),'blue':('4A7190','flat')}
    if race_mode:
        styles.update(RACE_FINISHES)
        styles.update({'facade_plate':(p['wall'],'wall'), 'facade_trim':(p['edge'],'wall')})
    if architecture:
        from race_architecture import THEMES
        styles['architecture_light']=(THEMES[architecture][1],'flat')
        styles['accent']=(THEMES[architecture][1],'stripe')
        styles['architecture_rib']=(p['wall'],'wall')
    blocks=['// Original OVA materials. All solid gameplay surfaces use $lightmap.']
    for name,(colour,pat) in styles.items():
        tex='textures/'+prefix+'/'+name
        if race_mode and name in ('facade_plate','facade_trim'):
            art.tga(textures/(name+'.tga'),256,lambda x,y,n,k=name:art.architecture(x,y,n,theme,k))
        elif race_mode and name in ('wall','floor','ramp','platform','landing','impact','lift_face','shaft','portal_jamb'):
            art.tga(textures/(name+'.tga'),256,lambda x,y,n,k=name:art.metal(k,x,y,n,theme))
        elif name=='architecture_rib':
            art.tga(textures/(name+'.tga'),128,lambda x,y,n:art.launch_material(THEMES[architecture][3],x,y,n,theme))
        elif race_mode and name=='race_grating':art.tga(textures/(name+'.tga'),128,art.grating)
        elif race_mode and name=='portal':art.tga(textures/'portal.tga',128,art.portal)
        else:tga(textures/(name+'.tga'),colour,pat,128)
        if name=='portal':
            blocks.append(tex+'\n{\n qer_editorimage '+tex+'.tga\n surfaceparm nonsolid\n surfaceparm trans\n surfaceparm nomarks\n surfaceparm nolightmap\n cull none\n { map '+tex+'.tga\n blendFunc add\n rgbGen wave sin .55 .12 0 .6\n tcMod scroll -.10 .03\n }\n}\n')
        elif name=='architecture_light':
            blocks.append(tex+'\n{\n surfaceparm nonsolid\n surfaceparm trans\n surfaceparm nolightmap\n surfaceparm nomarks\n { map '+tex+'.tga\n rgbGen identity\n }\n { map '+tex+'.tga\n blendFunc add\n rgbGen identity\n }\n}\n')
        elif name in ('race_structure','architecture_rib'):
            blocks.append(tex+'\n{\n qer_editorimage '+tex+'.tga\n surfaceparm nonsolid\n surfaceparm trans\n surfaceparm nomarks\n { map $lightmap\n rgbGen identity\n }\n { map '+tex+'.tga\n blendFunc filter\n }\n}\n')
        elif name=='race_grid':
            # The ground can span the whole sky envelope. Its painted grid needs no baked atlas.
            blocks.append(tex+'\n{\n qer_editorimage '+tex+'.tga\n surfaceparm nolightmap\n { map '+tex+'.tga\n rgbGen identity\n }\n}\n')
        elif name=='portal_light':
            blocks.append(tex+'\n{\n qer_editorimage '+tex+'.tga\n surfaceparm nolightmap\n { map '+tex+'.tga\n rgbGen identity\n }\n}\n')
        else:blocks.append(tex+'\n{\n qer_editorimage '+tex+'.tga\n q3map_lightmapSampleSize 16\n { map $lightmap\n rgbGen identity\n }\n { map '+tex+'.tga\n blendFunc GL_DST_COLOR GL_ZERO\n rgbGen identity\n }\n}\n')
    tga(textures/'preview.tga','555555','flat',32)
    for face,side in enumerate(('rt','lf','bk','ft','up','dn')):
        path=textures/('sky_'+side+'.tga')
        if architecture=='space_station':
            art.tga(path,256,lambda x,y,n:art.star_face(x,y,n,face))
        else:
            tga(path,p['sky'],'flat',64)
    root='textures/'+prefix+'/'
    blocks.append(root+'sky\n{\n qer_editorimage '+root+'sky_up.tga\n surfaceparm sky\n surfaceparm noimpact\n surfaceparm nolightmap\n q3map_sun 0.88 0.93 1 45 40 65\n skyParms '+root+'sky 512 -\n}\n')
    for name,props in [('caulk','surfaceparm nodraw\n surfaceparm nolightmap'),('invisible','surfaceparm nodraw\n surfaceparm nolightmap\n surfaceparm nonsolid'),('trigger','surfaceparm nodraw\n surfaceparm nolightmap\n surfaceparm nonsolid\n surfaceparm trigger')]:
        blocks.append(root+name+'\n{\n qer_editorimage '+root+'preview.tga\n '+props+'\n}\n')
    blocks.append(root+'wine\n{\n qer_editorimage '+root+'red.tga\n surfaceparm nonsolid\n surfaceparm trans\n surfaceparm nolightmap\n surfaceparm nomarks\n cull none\n sort 6\n { map $whiteimage\n blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA\n rgbGen const ( 0.48 0.12 0.19 )\n alphaGen const 0.10\n }\n}\n')
    blocks.append(root+'lava\n{\n qer_editorimage '+root+'cover.tga\n surfaceparm trans\n surfaceparm nonsolid\n surfaceparm lava\n surfaceparm nolightmap\n q3map_surfacelight 70\n { map '+root+'cover.tga\n rgbGen const ( 1 0.25 0.03 )\n tcMod scroll 0.04 0.02\n }\n}\n')
    if race_mode:
        blocks.pop()
        for liquid,tint,light in (('lava','1 .23 .065',180),('acid','.22 1 .13',210)):
            pic=root+liquid+'_flow.tga'
            art.tga(textures/(liquid+'_flow.tga'),128,lambda x,y,n:art.hazard(x,y,n,liquid=='acid'))
            blocks.append(root+liquid+'\n{\n qer_editorimage '+pic+'\n q3map_lightimage '+pic+'\n surfaceparm lava\n surfaceparm nonsolid\n surfaceparm trans\n surfaceparm nolightmap\n surfaceparm nomarks\n q3map_surfacelight '+str(light)+'\n { map '+pic+'\n rgbGen identity\n tcMod scroll .017 -.012\n }\n { map '+pic+'\n blendFunc add\n rgbGen const ( '+tint+' )\n tcMod scale 1.5 1.5\n tcMod scroll -.009 .006\n }\n}\n')
    (scripts/(prefix+'.shader')).write_text('\n'.join(blocks),encoding='utf-8',newline='\n')
    (scripts/'shaderlist.txt').write_text(prefix+'\n',encoding='ascii')
