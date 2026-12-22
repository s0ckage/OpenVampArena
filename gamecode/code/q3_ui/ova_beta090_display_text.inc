/* Menus share Noto Sans with CGAME. Each VM owns its renderer handles.
 * Fallback symbols still use the original OVA display sheet. */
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
/* Colour-coded and editable strings use the fixed-cell path in ui_atoms.
 * align: 0 left, 1 centre, 2 right. */
qboolean OVA_DISPLAY_NAME(float x,float y,const char *text,const float *color,
    float height,float maxWidth,int align) {
    int codes[256],count=0,i,pass;
    const unsigned char *s=(const unsigned char*)text;
    float width=0,scale,pen;
    vec4_t ink;
    if(!text || !*text || height<=0)return qfalse;
    while(*s) {
        if(count==256 || Q_IsColorString((const char*)s))return qfalse;
        codes[count]=OVA_DisplayCode(&s);
        if(codes[count]<0)return qfalse;
        width+=OVA_LabelAdvance(codes[count],700);
        count++;
    }
    scale=height*OVA_DISPLAY_XSCALE/700.0f;
    if (maxWidth>0 && width*scale>maxWidth) {
        if (maxWidth < width*scale*.72f) return qfalse;
        scale=maxWidth/width;
    }
    if(!ovaDisplayShaderAttempted){ovaDisplayShaderAttempted=qtrue;ovaDisplayShader=trap_R_RegisterShaderNoMip(OVA_FONT_SHADER);}
    if(!ovaDisplayShader)return qfalse;
    if(align==1)x-=width*scale*.5f;else if(align==2)x-=width*scale;
    for(pass=0;pass<2;pass++) {
        ink[0]=pass?color[0]:0;ink[1]=pass?color[1]:0;ink[2]=pass?color[2]:0;
        ink[3]=pass?color[3]:Com_Clamp(0.0f,.5f,color[3]*(2.0f/3.0f));
        trap_R_SetColor(ink);pen=x;
        for(i=0;i<count;i++) {
            float cell=OVA_LabelAdvance(codes[i],700)*scale;
            if(codes[i]!=32 && codes[i]!=160) {
                float ax=pen,ay=y-height*.15f,aw=cell,ah=height*1.3f;
                OVA_DISPLAY_ADJUST(&ax,&ay,&aw,&ah);
                if (!pass) {
                    float offset=(int)(OVA_DISPLAY_SHADOW*uis.yscale+.5f);
                    if(offset<1)offset=1;
                    ax+=offset;ay+=offset;
                }
                OVA_DrawFontCell(ax,ay,aw,ah,codes[i],ovaDisplayShader);
            }
            pen+=cell;
        }
    }
    trap_R_SetColor(NULL);return qtrue;
}
