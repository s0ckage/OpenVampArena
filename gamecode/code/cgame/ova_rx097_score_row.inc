/* Virtual 640x480 scoreboard units, transformed once for ultrawide displays. */
static void OVA097_RowText(float x,float y,const char *text,const float *ink,
                           float height,float width,qboolean right) {
    int count=CG_DrawStrlen(text);
    float cell=height*.46f;
    if(!count)return;
    if(cell*count>width)cell=width/count;
    if(right)x-=cell*count;
    CG_DrawUnicodeStringExtFloat(OVA_HudX(x),y,text,ink,qfalse,qfalse,
                                 cell*OVA_HudWidthScale(),height,0);
}

/* Names occupy one fixed-size line. The Unicode renderer counts decoded
 * characters and skips color codes, so clipping never splits UTF-8 bytes. */
static void OVA097_RowName(float x,float y,const char *text,const float *ink,
                           float width,float height) {
    float cell=height*.46f;
    int limit=(int)(width/cell);
    char name[OVA_NAME_RAW_CAPACITY+32];
    if(!CG_FitName(name,sizeof(name),text,limit,qfalse))return;
    CG_DrawUnicodeStringExtFloat(OVA_HudX(x),y,name,ink,qfalse,qfalse,
                                 cell*OVA_HudWidthScale(),height,limit);
}
