/* One atlas, canonical OSP traversal, prepared names and bounded text cache. */
#define OVA_NAME_RENDER
#include "../qcommon/ova_name_style.h"
#include "ova_rx097_unicode_atlas.h"
#include "ova_sans.h"
static qhandle_t ovaTextSans;
static unsigned int OVA097_CGDecode(const char **cursor){return OVA_TextScalar(cursor);}
static qhandle_t ova097CgUnicodeShaders[OVA097_UNICODE_PAGE_COUNT];
static const ova097UnicodeGlyph_t *ova975Ascii[128];
void CG_RegisterUnicodeShader(void){
    int i;
    ovaTextSans=trap_R_RegisterShaderNoMip(OVA_SANS_ATLAS);
    OVA097_LoadVMSupplement();
    for (i = 0; i < (ova097SupplementCount ? OVA097_UNICODE_PAGE_COUNT : 1); ++i)
        ova097CgUnicodeShaders[i] = trap_R_RegisterShaderNoMip(ova097UnicodePageNames[i]);
    for(i=0;i<128;i++)ova975Ascii[i]=OVA097_UnicodeGlyph(i);
}
static void OVA975_Glyph(float x,float y,float cw,float ch,const ova097UnicodeGlyph_t *g){
    float w,h,uv[4];
    if(!g || !g->h)return;
    if(ovaTextSans && g->code<256) {
        float ax=x,ay=y;
        w=cw;h=ch;
        CG_AdjustFrom640(&ax,&ay,&w,&h);
        if(OVA_SansQuad(g->code,&ax,&ay,&w,&h,uv)) {
            trap_R_DrawStretchPic(ax,ay,w,h,uv[0],uv[1],uv[2],uv[3],ovaTextSans);
            return;
        }
    }
    if(!ova097CgUnicodeShaders[g->page])return;
    OVA097_GlyphCell(g,cw,ch,&x,&y,&w,&h);CG_AdjustFrom640(&x,&y,&w,&h);
    trap_R_DrawStretchPic(x,y,w,h,g->x/OVA097_UNICODE_ATLAS_WIDTH,g->y/OVA097_UNICODE_ATLAS_HEIGHT,
        (g->x+g->w)/OVA097_UNICODE_ATLAS_WIDTH,(g->y+g->h)/OVA097_UNICODE_ATLAS_HEIGHT,ova097CgUnicodeShaders[g->page]);
}
static void OVA097_CGUnicodeChar(float x,float y,float cw,float ch,unsigned int cp){
    if(cp==' ' || cp==0xa0)return;
    OVA975_Glyph(x,y,cw,ch,cp<128?ova975Ascii[cp]:OVA097_UnicodeGlyph(cp));
}
int CG_UnicodeStrlen(const char *text){return OVA_TextVisible(text);}
int CG_FitName(char *out,int capacity,const char *name,int limit,qboolean plain){
    return OVA_TextClip(out,capacity,name,limit,plain);
}
enum { OVA_GLYPH_SHADOW = 1, OVA_GLYPH_BACKGROUND = 2, OVA_GLYPH_PALETTE_ONLY = 4, OVA_GLYPH_FLOW = 8 };
static int OVA975_PrepareGlyphs(const char *text,ovaPreparedGlyph_t *glyphs,int capacity,unsigned int phase,int *styleFlags){
    ovaTextCursor_t cursor;ovaTextGlyph_t glyph;int n=0;
    OVA_TextBegin(&cursor,text,phase);*styleFlags=0;
    while(n<capacity && OVA_TextNext(&cursor,&glyph)){
        glyphs[n].ink=glyph;
        glyphs[n].atlasGlyph=(glyph.scalar==' ' || glyph.scalar==0xa0)?NULL:
            glyph.scalar<128?ova975Ascii[glyph.scalar]:OVA097_UnicodeGlyph(glyph.scalar);
        if(glyph.shade!=OVA_NO_INK)*styleFlags |= OVA_GLYPH_SHADOW;
        if(glyph.background!=OVA_NO_INK)*styleFlags |= OVA_GLYPH_BACKGROUND;
        n++;
    }
    return n;
}
void CG_PrepareName(ovaPreparedName_t *out,const char *text){
    char plain[OVA_NAME_PLAIN_CAPACITY];
    OVA_PlainPlayerName(plain,sizeof(plain),text);
    out->counts[0]=OVA975_PrepareGlyphs(text,out->glyphs[0],OVA_NAME_PREPARED_CELLS,0,&out->styleFlags[0]);
    out->counts[1]=OVA975_PrepareGlyphs(text,out->glyphs[1],OVA_NAME_PREPARED_CELLS,512,&out->styleFlags[1]);
    out->counts[OVA_NAME_STATIC_SLOT] = OVA975_PrepareGlyphs(plain,
        out->glyphs[OVA_NAME_STATIC_SLOT], OVA_NAME_PREPARED_CELLS,
        OVA_TEXT_STATIC, &out->styleFlags[OVA_NAME_STATIC_SLOT]);
    out->width=MAX(out->counts[0],out->counts[1]);
}
void CG_PreparePlainName(ovaPreparedName_t *out,const char *text){
    char plain[OVA_NAME_PLAIN_CAPACITY];
    OVA_PlainPlayerName(plain,sizeof(plain),text);
    out->width=out->counts[0]=OVA975_PrepareGlyphs(plain,out->glyphs[0],OVA_NAME_PREPARED_CELLS,0,&out->styleFlags[0]);
}
static int OVA975_KeptGlyphs(int count, int limit) {
    return limit > 0 && count > limit ? MAX(0, limit - 3) : count;
}

static void OVA975_DrawBackgrounds(const ovaPreparedGlyph_t *glyphs, int count,
    float x, float y, float cw, float ch, float alpha) {
    int i;
    // Adjacent equal backgrounds share one rectangle, including spaces.
    for (i = 0; i < count; ) {
        unsigned int ink = glyphs[i].ink.background;
        int start = i++;
        vec4_t background;
        if (ink == OVA_NO_INK) continue;
        while (i < count && glyphs[i].ink.background == ink) i++;
        OVA_TextInk(ink, colorBlack, alpha, background);
        CG_FillRect(x + start * cw, y, (i - start) * cw, ch, background);
    }
}

/* Draw only cached glyph/ink data. Phase selection and an optional pulse do not
 * parse strings, look up glyphs, allocate, register or change any game state. */
static void OVA975_DrawRun(const ovaPreparedGlyph_t *glyphs,int count,int styleFlags,
    float x,float y,const float *base,int force,int shadow,int pulseMask,float cw,float ch,int limit){
    const int keep = OVA975_KeptGlyphs(count, limit);
    const int shown = limit > 0 && count > limit ? limit : count;
    int pass,i;
    float offset=MAX(1.0f/cgs.screenYScale,ch/24.f),alpha,lastColor[4],color[4],opacity=1;int lastPulse=-1,inkValid=0;
    const ova097UnicodeGlyph_t *dot=ova975Ascii['.'];
    float step=cw*2,span=0,pen;
    qboolean flow=(styleFlags & (OVA_GLYPH_PALETTE_ONLY|OVA_GLYPH_FLOW))!=0;
    if (flow) {
        float room=(styleFlags&OVA_GLYPH_PALETTE_ONLY) ? MAX(1,CG_HudChatRight()-x-2) : shown*cw;
        if(!(styleFlags&OVA_GLYPH_PALETTE_ONLY))
            for(i=0;i<shown;i++)span+=OVA_SansWidth(i<keep?glyphs[i].ink.scalar:'.');
        if (span>0 && span*step>room) step=room/span;
        if (!(styleFlags&OVA_GLYPH_PALETTE_ONLY)) x+=(room-span*step)*.5f;
    }
    if (!force && (styleFlags & OVA_GLYPH_BACKGROUND))
        OVA975_DrawBackgrounds(glyphs, keep, x, y, cw, ch, base[3]);
    for(pass=0;pass<2;pass++){
        if(!pass && (!shadow && (force || !(styleFlags & OVA_GLYPH_SHADOW))))continue;
        inkValid=0;lastPulse=-1;pen=x;
        for(i=0;i<shown;i++){
            const ovaPreparedGlyph_t *g=i<keep?&glyphs[i]:NULL;
            const ova097UnicodeGlyph_t *atlas=g?g->atlasGlyph:dot;
            unsigned int ink=force || !g?OVA_NO_INK:pass?g->ink.face:g->ink.shade;
            int pulse=g?g->ink.pulse & pulseMask:0;
            float left=pen,advance=flow?OVA_SansWidth(g?g->ink.scalar:'.')*step:cw;
            pen+=advance;
            if(!atlas || !atlas->h)continue;
            if((styleFlags & OVA_GLYPH_PALETTE_ONLY) && ink < OVA_PALETTE_INK) ink=OVA_NO_INK;
            if(!pass && !shadow && ink==OVA_NO_INK)continue;
            if(lastPulse!=pulse){opacity=OVA_NameOpacity(pulse,cg.time);lastPulse=pulse;}
            alpha=base[3]*opacity;if(alpha<=0)continue;
            if(!pass && ink==OVA_NO_INK)alpha=Com_Clamp(0,.5f,alpha*2/3);
            OVA_TextInk(ink,pass?base:colorBlack,alpha,color);
            /* Keep dark palette names legible on charcoal. Explicit RGB,
             * backgrounds and pulse timing remain the author's choice. */
            if(pass && !force && ink!=OVA_NO_INK && (ink&OVA_PALETTE_INK) &&
               !(styleFlags&OVA_GLYPH_PALETTE_ONLY) && g && g->ink.background==OVA_NO_INK &&
               color[0]*.21f+color[1]*.72f+color[2]*.07f<.25f){
                color[0]=.4f+.6f*color[0];color[1]=.4f+.6f*color[1];color[2]=.4f+.6f*color[2];
            }
            if(!inkValid || color[0]!=lastColor[0] || color[1]!=lastColor[1] || color[2]!=lastColor[2] || color[3]!=lastColor[3]){trap_R_SetColor(color);memcpy(lastColor,color,sizeof(color));inkValid=1;}
            OVA975_Glyph(left+(pass?0:CG_HeightToWidth(offset)),y+(pass?0:offset),advance,ch,atlas);
        }
    }
    trap_R_SetColor(NULL);
}
void CG_DrawPreparedName(float x,float y,const ovaPreparedName_t *run,const float *base,
    float cw,float ch,int limit){
    int phase=(cg.time&512)!=0;
    OVA975_DrawRun(run->glyphs[phase],run->counts[phase],run->styleFlags[phase],x,y,base,0,0,-1,cw,ch,limit);
}
void CG_DrawPreparedNameBackgrounds(float x, float y, const ovaPreparedName_t *name,
    float alpha, float cw, float ch, int limit) {
    const int phase = (cg.time & 512) != 0;
    if (name->styleFlags[phase] & OVA_GLYPH_BACKGROUND)
        OVA975_DrawBackgrounds(name->glyphs[phase], OVA975_KeptGlyphs(name->counts[phase], limit),
            x, y, cw, ch, alpha);
}

void CG_DrawPreparedNameGlyphs(float x, float y, const ovaPreparedName_t *name,
    const float *base, float cw, float ch, int limit) {
    const int phase = (cg.time & 512) != 0;
    OVA975_DrawRun(name->glyphs[phase], name->counts[phase],
        name->styleFlags[phase] & ~OVA_GLYPH_BACKGROUND, x, y, base, 0, 0, -1, cw, ch, limit);
}

void CG_DrawStaticName(float x,float y,const ovaPreparedName_t *name,const float *base,
    float cw,float ch,int limit){
    const int phase = OVA_NAME_STATIC_SLOT;
    OVA975_DrawRun(name->glyphs[phase],name->counts[phase],0,x,y,base,1,0,0,cw,ch,limit);
}
/* Keep the selected glyphs and inks even when the client slot changes. */
void CG_FreezePreparedName(ovaPreparedName_t *out,const ovaPreparedName_t *name) {
    const int phase = OVA_NAME_STATIC_SLOT;
    int count=name->counts[phase];
    out->width=out->counts[0]=count;
    out->styleFlags[0]=name->styleFlags[phase];
    memcpy(out->glyphs[0],name->glyphs[phase],count*sizeof(out->glyphs[0][0]));
}
void CG_DrawFrozenName(float x,float y,const ovaPreparedName_t *name,const float *base,
    float cw,float ch,int limit){
    OVA975_DrawRun(name->glyphs[0],name->counts[0],name->styleFlags[0],x,y,base,0,0,0,cw,ch,limit);
}
#define OVA975_TEXT_CACHE 16
#define OVA975_TEXT_CELLS 256
static struct {char raw[MAX_STRING_CHARS];int plain,count,styleFlags;unsigned int touched;
    ovaPreparedGlyph_t glyphs[OVA975_TEXT_CELLS];}ova975TextCache[OVA975_TEXT_CACHE];
static unsigned int ova975TextSerial;
/* Natural advances for notices and votes. Preserve the caller's anchor and
 * use the existing prepared-run cache for colours, Unicode and ellipsis. */
static void OVA_DrawStringRun(float x,float y,const char *text,const float *base,
    qboolean force,qboolean shadow,float cw,float ch,int maxChars,int flow){
    const unsigned char *p=(const unsigned char*)text;int slot=-1,oldest=0,i,n;
    if(!text || !*text)return;
    while(*p>=32 && *p<128 && *p!='^')p++;
    if(!*p && !flow){
        int pass,limit=maxChars>0?maxChars:32767;vec4_t ink;
        float offset=MAX(1.0f/cgs.screenYScale,ch/24.f);
        for(pass=shadow?0:1;pass<2;pass++){
            OVA_TextInk(OVA_NO_INK,pass?base:colorBlack,pass?base[3]:Com_Clamp(0,.5f,base[3]*2/3),ink);trap_R_SetColor(ink);
            for(p=(const unsigned char*)text,n=0;*p && n<limit;p++,n++)if(*p!=' ')OVA975_Glyph(x+n*cw+(pass?0:CG_HeightToWidth(offset)),y+(pass?0:offset),cw,ch,ova975Ascii[*p]);
        }
        trap_R_SetColor(NULL);return;
    }
    for(i=0;i<OVA975_TEXT_CACHE;i++){
        if(ova975TextCache[i].plain==force && !strcmp(ova975TextCache[i].raw,text)){slot=i;break;}
        if(ova975TextCache[i].touched<ova975TextCache[oldest].touched)oldest=i;
    }
    if(slot<0){
        char plain[MAX_STRING_CHARS];const char *prepared=text;
        slot=oldest;Q_strncpyz(ova975TextCache[slot].raw,text,sizeof(ova975TextCache[slot].raw));ova975TextCache[slot].plain=force;
        if(force){OVA_TextPlain(plain,sizeof(plain),text);prepared=plain;}
        ova975TextCache[slot].count=OVA975_PrepareGlyphs(prepared,ova975TextCache[slot].glyphs,OVA975_TEXT_CELLS,OVA_TEXT_STATIC,&ova975TextCache[slot].styleFlags);
    }
    ova975TextCache[slot].touched=++ova975TextSerial;
    OVA975_DrawRun(ova975TextCache[slot].glyphs,ova975TextCache[slot].count,ova975TextCache[slot].styleFlags|flow,x,y,base,force,shadow,0,cw,ch,maxChars);
}

void CG_DrawUnicodeStringExtFloat(float x,float y,const char *text,const float *base,
    qboolean force,qboolean shadow,float cw,float ch,int maxChars) {
    OVA_DrawStringRun(x,y,text,base,force,shadow,cw,ch,maxChars,0);
}

void CG_DrawNotice(float x,float y,const char *text,const float *base,
    qboolean force,qboolean shadow,float cw,float ch,int maxChars) {
    OVA_DrawStringRun(x,y,text,base,force,shadow,cw,ch,maxChars,OVA_GLYPH_FLOW);
}

/* Existing console rings already identify immutable rows between insertions.
 * Keep those prepared glyphs indexed by ring slot, away from the shared LRU. */
typedef struct {
    int count, styleFlags;
    ovaPreparedGlyph_t glyphs[CONSOLE_WIDTH];
} ovaChatRow_t;

static ovaChatRow_t ova975ChatRows[3][CONSOLE_MAXHEIGHT];

static ovaChatRow_t *OVA975_ChatRow(const console_t *console, int row) {
    if (console == &cgs.chat) return &ova975ChatRows[0][row];
    if (console == &cgs.teamChat) return &ova975ChatRows[1][row];
    if (console == &cgs.ovaChatHistory) return &ova975ChatRows[2][row];
    return NULL;
}

/* Measure once at insertion. The message separator follows the plain
 * sender and optional team location. Palette escapes have no advance. */
void OVA_MeasureChat(console_t *console,int first){
    int i;
    float prefix=0,widest=0;
    first=MAX(first,console->insertIdx-CONSOLE_MAXHEIGHT);
    for(i=first;i<console->insertIdx;i++){
        int row=i%CONSOLE_MAXHEIGHT,colon=0;
        const char *line=console->msgs[row];
        ovaTextCursor_t cursor;
        ovaTextGlyph_t glyph;
        float width=prefix;
        console->indent[row]=prefix;
        OVA_TextBegin(&cursor,line,OVA_TEXT_STATIC);
        while(OVA_TextNext(&cursor,&glyph)){
            width+=OVA_SansWidth(glyph.scalar);
            if(i==first && !prefix && colon && glyph.scalar==' ')prefix=width;
            colon=glyph.scalar==':';
        }
        if(width>widest)widest=width;
    }
    for(i=first;i<console->insertIdx;i++)console->span[i%CONSOLE_MAXHEIGHT]=widest;
}
void CG_InvalidateConsoleRow(const console_t *console, int row) {
    ovaChatRow_t *entry = OVA975_ChatRow(console, row);
    if (entry) entry->count = -1;
}

void CG_DrawConsoleRow(const console_t *console, int row, float x, float y,
    const float *ink, float cw, float ch) {
    const char *text = console->msgs[row];
    ovaChatRow_t *entry = OVA975_ChatRow(console, row);
    if (!entry) {
        ovaPreparedGlyph_t glyphs[CONSOLE_WIDTH];
        int styleFlags, count = OVA975_PrepareGlyphs(text, glyphs, CONSOLE_WIDTH, OVA_TEXT_STATIC, &styleFlags);
        OVA975_DrawRun(glyphs, count, OVA_GLYPH_PALETTE_ONLY, x, y, ink, 0, 1, 0, cw, ch, 0);
        return;
    }
    if (entry->count < 0) {
        entry->count = OVA975_PrepareGlyphs(text, entry->glyphs, CONSOLE_WIDTH,
            OVA_TEXT_STATIC, &entry->styleFlags);
    }
    /* Fit every wrapped row inside the transformed safe edge. Chat uses ordinary Quake colors. */
    {
        int shown = entry->count;
        float right = CG_HudChatRight();
        /* Use the same whole-pixel cell advance as the native chat input.
         * Snap the baseline once per row to preserve Unicode glyph metrics. */
        if (cgs.screenXScale > 0 && cgs.screenYScale > 0) {
            cw = MAX(1, (int)(cw*cgs.screenXScale+.5f)) / cgs.screenXScale;
            ch = MAX(1, (int)(ch*cgs.screenYScale+.5f)) / cgs.screenYScale;
            x = (int)(x*cgs.screenXScale+.5f) / cgs.screenXScale;
            y = (int)(y*cgs.screenYScale+.5f) / cgs.screenYScale;
        }
        if (x>=right) return;
        if(console->span[row]>0){
            cw=MIN(cw,(right-x-2)/(.0001f+2*console->span[row]));
            x+=console->indent[row]*2*cw;
        }
        if (shown) OVA975_DrawRun(entry->glyphs, shown, OVA_GLYPH_PALETTE_ONLY,
            x, y, ink, 0, 1, 0, cw, ch, 0);
    }
}
