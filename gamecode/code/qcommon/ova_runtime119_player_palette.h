/* Shared OVA color vocabulary. Preserve the original first eight identities;
 * extend existing UI/model/owner-effect readers, never create another model
 * pipeline. Explicit user colors are serialized as bounded #RRGGBB tokens. */
#ifndef OVA_PLAYER_PALETTE_H
#define OVA_PLAYER_PALETTE_H
#define OVA_PALETTE_COUNT 24
#define OVA_PALETTE_ROWS(X) \
 X("White","white","7","7",0,0) \
 X("Green","green","H125","2",125,1) \
 X("Red","red","4","4",0,1) \
 X("Blue","blue","H230","1",230,1) \
 X("Yellow","yellow","6","6",60,1) \
 X("Cyan","cyan","3","3",180,1) \
 X("Pink","pink","5","5",300,1) \
 X("Orange","orange","H20","H20",20,1) \
 X("Lime","lime","H90","H90",90,1) \
 X("Turquoise","turquoise","H165","H165",165,1) \
 X("Sky","sky","H200","H200",200,1) \
 X("Azure","azure","H210","H210",210,1) \
 X("Indigo","indigo","H255","H255",255,1) \
 X("Violet","violet","H275","H275",275,1) \
 X("Purple","purple","H285","H285",285,1) \
 X("Rose","rose","H330","H330",330,1) \
 X("Scarlet","scarlet","H350","H350",350,1) \
 X("Amber","amber","H40","H40",40,1) \
 X("Gold","gold","H50","H50",50,1) \
 X("Chartreuse","chartreuse","H75","H75",75,1) \
 X("Mint","mint","H150","H150",150,1) \
 X("Silver","silver","#BFBFBF","#BFBFBF",0,0) \
 X("Grey","grey","#808080","#808080",0,0) \
 X("Black","black","#000000","#000000",0,0)
typedef struct {const char *name,*effect,*legacy;float hue,saturation;} ovaPaletteColor_t;
#if defined(Q3_VM) && !defined(OVA_COLOR_IMPLEMENTATION)
extern const ovaPaletteColor_t ovaPlayerPalette[OVA_PALETTE_COUNT];
void OVA_LimitBrightSkinTint(byte rgba[4]);
int OVA_HexNibble(int c);
qboolean OVA_ExplicitRGB(const char *value,float *rgb);
int OVA_PaletteIndex(const char *value,qboolean own);
void OVA_PaletteRGB(int index,float *rgb);
int OVA_ColorNumbers(const char *text,float *out);
qboolean OVA_ColorFromToken(const char *value,qboolean own,float *rgb);
void OVA_ColorToHex(const float *rgb,char *token,int size);
#else
#ifdef Q3_VM
#define OVA_COLOR_API
#else
#define OVA_COLOR_API static
#endif
#define OVA_PALETTE_ENTRY(label,name,effect,legacy,h,s) {name,effect,legacy,h,s},
OVA_COLOR_API const ovaPaletteColor_t ovaPlayerPalette[]={OVA_PALETTE_ROWS(OVA_PALETTE_ENTRY)};
#undef OVA_PALETTE_ENTRY
/* Keep highlights inside the display range while preserving the chosen hue. */
OVA_COLOR_API void OVA_LimitBrightSkinTint(byte rgba[4]) {
    int i, peak = rgba[0];
    for (i = 1; i < 3; ++i) if (rgba[i] > peak) peak = rgba[i];
    if (peak <= 208) return;
    for (i = 0; i < 3; ++i) rgba[i] = (rgba[i] * 208 + peak / 2) / peak;
}
OVA_COLOR_API int OVA_HexNibble(int c) {
    if(c>='0' && c<='9')return c-'0';
    if(c>='A' && c<='F')return c-'A'+10;
    if(c>='a' && c<='f')return c-'a'+10;
    return -1;
}
OVA_COLOR_API qboolean OVA_ExplicitRGB(const char *value,float *rgb) {
    int i,a,b;vec3_t parsed;
    if(!value || value[0]!='#' || strlen(value)!=7)return qfalse;
    for(i=0;i<3;i++) {
        a=OVA_HexNibble((unsigned char)value[1+i*2]);b=OVA_HexNibble((unsigned char)value[2+i*2]);
        if(a<0 || b<0)return qfalse;
        parsed[i]=(16*a+b)/255.0f;
    }
    VectorCopy(parsed,rgb);return qtrue;
}
OVA_COLOR_API int OVA_PaletteIndex(const char *value,qboolean own) {
    int i;if(!value)return -1;
    for(i=0;i<OVA_PALETTE_COUNT;i++)if(!Q_stricmp(value,ovaPlayerPalette[i].name) ||
        (own && (!Q_stricmp(value,ovaPlayerPalette[i].effect) || !Q_stricmp(value,ovaPlayerPalette[i].legacy))))return i;
    return -1;
}
OVA_COLOR_API void OVA_PaletteRGB(int index,float *rgb) {
    if(index<0 || index>=OVA_PALETTE_COUNT)index=0;
    if(OVA_ExplicitRGB(ovaPlayerPalette[index].effect,rgb))return;
    Q_HSV2RGB(ovaPlayerPalette[index].hue,ovaPlayerPalette[index].saturation,1,rgb);
}
/* Strict finite numeric input, bounded without locale-dependent scanf,
 * exponent/NaN/Inf acceptance or heap allocation. One to three components. */
OVA_COLOR_API int OVA_ColorNumbers(const char *text,float *out) {
    int count=0,n,digits,dots;char part[32];
    while(*text && count<3) {
        while(*text==' ' || *text=='\t' || *text==',')text++;
        if(!*text)break;
        n=digits=dots=0;
        if(*text=='+' || *text=='-')part[n++]=*text++;
        while((*text>='0' && *text<='9') || *text=='.') {
            if(n>=sizeof(part)-1)return -1;
            if(*text=='.'){if(++dots>1)return -1;}else digits++;
            part[n++]=*text++;
        }
        if(!digits || (*text && *text!=' ' && *text!='\t' && *text!=','))return -1;
        part[n]=0;out[count++]=(float)atof(part);
    }
    while(*text==' ' || *text=='\t' || *text==',')text++;
    return *text?-1:count;
}
OVA_COLOR_API qboolean OVA_ColorFromToken(const char *value,qboolean own,float *rgb) {
    int index,count;vec3_t parsed,numbers;
    if(!value || !*value)return qfalse;
    if(OVA_ExplicitRGB(value,rgb))return qtrue;
    index=OVA_PaletteIndex(value,own);if(index>=0){OVA_PaletteRGB(index,rgb);return qtrue;}
    if(value[0]=='H' || value[0]=='h') {
        numbers[0]=0;numbers[1]=numbers[2]=1;
        count=OVA_ColorNumbers(value+1,numbers);
        if(count<1 || !(numbers[0]>=0 && numbers[0]<=360) ||
           !(numbers[1]>=0 && numbers[1]<=1) || !(numbers[2]>=0 && numbers[2]<=1))return qfalse;
        Q_HSV2RGB(numbers[0],numbers[1],numbers[2],parsed);
    }else if(!Q_stricmpn(value,"RGB:",4)) {
        count=OVA_ColorNumbers(value+4,numbers);if(count!=3)return qfalse;
        for(index=0;index<3;index++) {
            if(!(numbers[index]>=0 && numbers[index]<=255))return qfalse;
            parsed[index]=numbers[index]/255.0f;
        }
    }else return qfalse;
    VectorCopy(parsed,rgb);return qtrue;
}
OVA_COLOR_API void OVA_ColorToHex(const float *rgb,char *token,int size) {
    int i,values[3];float value;
    if(size<8){if(size>0)token[0]=0;return;}
    for(i=0;i<3;i++) {
        value=rgb[i];if(!(value>=0))value=0;if(value>1)value=1;
        values[i]=(int)(value*255.0f+.5f);
    }
    Com_sprintf(token,size,"#%02X%02X%02X",values[0],values[1],values[2]);
}
#undef OVA_COLOR_API
#endif
#endif
