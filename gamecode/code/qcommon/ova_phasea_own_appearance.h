/* Minimal own-appearance metadata for the existing MVP exception only.
 * Model/head model and base color already travel in normal player configstrings.
 * This value contains only a style plus optional own head/torso/legs RGB. */
#ifndef OVA_OWN_APPEARANCE_H
#define OVA_OWN_APPEARANCE_H
#define OVA_APPEARANCE_TOKEN 23
typedef struct {int style,parts;byte rgba[3][4];} ovaOwnAppearance_t;
#if defined(Q3_VM) && !defined(OVA_APPEARANCE_IMPLEMENTATION)
qboolean OVA_ReadOwnAppearance(const char *token,ovaOwnAppearance_t *result);
void OVA_WriteOwnAppearance(int style,const char *const *parts,char *token,int size);
#else
#ifdef Q3_VM
#define OVA_APPEARANCE_API
#else
#define OVA_APPEARANCE_API static
#endif
OVA_APPEARANCE_API qboolean OVA_ReadOwnAppearance(const char *token,ovaOwnAppearance_t *result) {
    ovaOwnAppearance_t value;int part,channel,a,b;
    const char *p=token;
    if(!p || strlen(p)>=OVA_APPEARANCE_TOKEN || *p<'1' || *p>'5')return qfalse;
    memset(&value,0,sizeof(value));value.style=*p++-'0';
    for(part=0;part<3;part++) {
        if(*p++!=':')return qfalse;
        if(*p=='-')p++;
        else {
            for(channel=0;channel<3;channel++) {
                if(!p[0] || !p[1])return qfalse;
                a=OVA_HexNibble((unsigned char)p[0]);b=OVA_HexNibble((unsigned char)p[1]);
                if(a<0 || b<0)return qfalse;
                value.rgba[part][channel]=(byte)(16*a+b);p+=2;
            }
            value.rgba[part][3]=255;value.parts|=1<<part;
        }
    }
    if(*p)return qfalse;
    *result=value;return qtrue;
}
OVA_APPEARANCE_API void OVA_WriteOwnAppearance(int style,const char *const *parts,char *token,int size) {
    char color[3][8];vec3_t rgb;int part;
    if(size<OVA_APPEARANCE_TOKEN){if(size>0)token[0]=0;return;}
    if(style<1 || style>5)style=1;
    for(part=0;part<3;part++) {
        Q_strncpyz(color[part],"-",sizeof(color[part]));
        if(parts[part] && OVA_ColorFromToken(parts[part],qtrue,rgb)) {
            char hex[8];OVA_ColorToHex(rgb,hex,sizeof(hex));Q_strncpyz(color[part],hex+1,sizeof(color[part]));
        }
    }
    Com_sprintf(token,size,"%i:%s:%s:%s",style,color[0],color[1],color[2]);
}
#undef OVA_APPEARANCE_API
#endif
#endif
