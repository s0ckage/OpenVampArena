/* Scoped static-atlas text on the existing UI/CGAME draw traps. No font loader,
 * CVAR or per-frame asset I/O. All fixed/proportional paths share this atlas. Compiled in each required VM. */
#include "ova_beta090_font_atlas.h"
static qhandle_t ovaDisplayShader;
static qboolean ovaDisplayShaderAttempted;
static int OVA_DisplayCode(const unsigned char **cursor) {
    const unsigned char *s=*cursor;int code,need,i,min;
    if(*s<128){*cursor=s+1;return *s;}
    if(*s>=194 && *s<=223){code=*s&31;need=1;min=128;}
    else if(*s>=224 && *s<=239){code=*s&15;need=2;min=2048;}
    else if(*s>=240 && *s<=244){code=*s&7;need=3;min=65536;}
    else return -1;
    for(i=1;i<=need;i++){if(!s[i] || (s[i]&192)!=128)return -1;code=(code<<6)|(s[i]&63);}
    if(code<min || code>1114111 || (code>=55296 && code<=57343))return -1;
    *cursor=s+need+1;return code;
}
/* False means the caller keeps its existing cell-layout path on the SAME atlas, including
 * unsupported Unicode, color-coded text, tiny text and missing display assets.
 * align:0 left,1 centre,2 right; height is actual capital ink height. */
#ifdef OVA_DISPLAY_PASS_NAME
static qboolean OVA_DISPLAY_PASS_NAME(float x,float y,const char *text,const float *color,
    float height,float maxWidth,int align,int onlyPass) {
#else
qboolean OVA_DISPLAY_NAME(float x,float y,const char *text,const float *color,
    float height,float maxWidth,int align) {
#endif
    const ovaDisplayGlyph_t *glyphs[256];int count=0,code,i,pass;
    const unsigned char *s=(const unsigned char*)text;float width=0,scale,scaleX,pen,shadow;
    vec4_t ink;
    if(!text || !*text || height<11)return qfalse;
    while(*s) {
        if(count==256 || Q_IsColorString((const char*)s))return qfalse;
        code=OVA_DisplayCode(&s);if(code<0)return qfalse;
        glyphs[count]=(code==32 || code==160)?NULL:OVA_FontGlyph(code);
        if(!glyphs[count] && code!=32 && code!=160)return qfalse;
        width+=(glyphs[count]?glyphs[count]->advance:300);
        count++;
    }
    scale=height/700.0f;
    scaleX=scale*OVA_DISPLAY_XSCALE;
    if(maxWidth>0 && width*scaleX>maxWidth) {
        /* Keep the row's cap height and typeface when a label narrowly overflows. */
        if(maxWidth>=width*scaleX*.72f)scaleX=maxWidth/width;
        else return qfalse;
    }
    if(!ovaDisplayShaderAttempted){ovaDisplayShaderAttempted=qtrue;ovaDisplayShader=trap_R_RegisterShaderNoMip("gfx/openvamparena/ui/ova_display");}
    if(!ovaDisplayShader)return qfalse;
    if(align==1)x-=width*scaleX*.5f;else if(align==2)x-=width*scaleX;
    shadow=OVA_DISPLAY_SHADOW;
    for(pass=0;pass<2;pass++) {
#ifdef OVA_DISPLAY_PASS_NAME
        if(onlyPass>=0 && pass!=onlyPass)continue;
#endif
        ink[0]=pass?color[0]:0;ink[1]=pass?color[1]:0;ink[2]=pass?color[2]:0;
        ink[3]=pass?color[3]:Com_Clamp(0.0f,.5f,color[3]*(2.0f/3.0f));
        trap_R_SetColor(ink);pen=x;
        for(i=0;i<count;i++) {
            const ovaDisplayGlyph_t *g=glyphs[i];
            if(g) {
                float ax=pen+g->left*scaleX+(pass?0:shadow*OVA_DISPLAY_XSCALE),ay=y+height+g->top*scale+(pass?0:shadow);
                float aw=g->w*(1000.0f/OVA_DISPLAY_RASTER_SIZE)*scaleX,ah=g->h*(1000.0f/OVA_DISPLAY_RASTER_SIZE)*scale;
                OVA_DISPLAY_ADJUST(&ax,&ay,&aw,&ah);
                trap_R_DrawStretchPic(ax,ay,aw,ah,g->x/OVA_DISPLAY_ATLAS_WIDTH,g->y/OVA_DISPLAY_ATLAS_HEIGHT,(g->x+g->w)/OVA_DISPLAY_ATLAS_WIDTH,(g->y+g->h)/OVA_DISPLAY_ATLAS_HEIGHT,ovaDisplayShader);
            }
            pen+=(g?g->advance:300)*scaleX;
        }
    }
    trap_R_SetColor(NULL);return qtrue;
}

#ifdef OVA_DISPLAY_PASS_NAME
qboolean OVA_DISPLAY_NAME(float x,float y,const char *text,const float *color,
    float height,float maxWidth,int align) {
    return OVA_DISPLAY_PASS_NAME(x,y,text,color,height,maxWidth,align,-1);
}
#endif
