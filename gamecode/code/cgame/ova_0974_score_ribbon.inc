/* Prepared independently styled segments in the existing atlas. The
 * scrolling width stays stable across the two halves of an effect cycle. */
#define OVA_SCORE_RIBBON_CELLS (MAX_CLIENTS*(OVA_NAME_VISIBLE_LIMIT+16))
typedef struct {float x,y,w,h,s0,t0,s1,t1;unsigned int face;int pulse,page;} ovaScoreRibbonGlyph_t;
static struct {
    ovaScoreRibbonGlyph_t glyph[2][OVA_SCORE_RIBBON_CELLS];
    int count,lastDraw,epoch;
} ovaScoreRibbon;

void CG_AppendScoreFooter(const char *text) {
    int phase, lengths[2], end=ovaScoreRibbon.count;
    for (phase=0; phase<2; ++phase) {
        ovaTextCursor_t cursor;
        ovaTextGlyph_t cell;
        int n=ovaScoreRibbon.count;
        OVA_TextBegin(&cursor,text,phase*512u);
        while (n<OVA_SCORE_RIBBON_CELLS && OVA_TextNext(&cursor,&cell)) {
            const ova097UnicodeGlyph_t *g;
            ovaScoreRibbonGlyph_t *out=&ovaScoreRibbon.glyph[phase][n++];
            memset(out,0,sizeof(*out));
            if (cell.scalar==' ' || cell.scalar==0xa0)continue;
            g=OVA097_UnicodeGlyph(cell.scalar);
            if (!g || !g->h)continue;
            OVA097_GlyphCell(g,5.5f,11,&out->x,&out->y,&out->w,&out->h);
            out->page=g->page;
            out->s0=g->x/OVA097_UNICODE_ATLAS_WIDTH;
            out->t0=g->y/OVA097_UNICODE_ATLAS_HEIGHT;
            out->s1=(g->x+g->w)/OVA097_UNICODE_ATLAS_WIDTH;
            out->t1=(g->y+g->h)/OVA097_UNICODE_ATLAS_HEIGHT;
            out->face=cell.face;out->pulse=cell.pulse;
        }
        lengths[phase]=n;
        end=MAX(end,n);
    }
    for (phase=0; phase<2; ++phase)
        if (lengths[phase]<end)
            memset(&ovaScoreRibbon.glyph[phase][lengths[phase]],0,(end-lengths[phase])*sizeof(ovaScoreRibbonGlyph_t));
    ovaScoreRibbon.count=end;
}

void CG_PrepareScoreFooter(const char *text) {
    ovaScoreRibbon.count=0;
    CG_AppendScoreFooter(text);
    ovaScoreRibbon.lastDraw=-1;
}

void CG_DrawScoreFooter(float x,float y,float width,float scale,const float *ink,int now) {
    float offset=0,right=x+width,cell=5.5f;
    int first,last,index,i,cycle=ovaScoreRibbon.count+6;
    unsigned int lastFace=OVA_NO_INK;
    int lastPulse=0,phase=(now&512)!=0;
    float opacity=1;
    unsigned int elapsed;
    if(width<=0 || scale<=0 || !ovaScoreRibbon.count)return;
    if(ovaScoreRibbon.lastDraw<0 || now<ovaScoreRibbon.lastDraw || now-ovaScoreRibbon.lastDraw>250)
        ovaScoreRibbon.epoch=now;
    ovaScoreRibbon.lastDraw=now;
    elapsed=(unsigned int)now-(unsigned int)ovaScoreRibbon.epoch;
    /* Short lists remain still. Overflow: two seconds to read the start, then
     * twelve virtual units/second, six-cell gap and continuous leftward wrap. */
    if(ovaScoreRibbon.count*cell*scale>width && elapsed>2000) {
        int period=(int)(cycle*cell/.012f);
        offset=((elapsed-2000)%(unsigned int)period)*.012f;
    }
    first=(int)(offset/cell);last=first+(int)(width/(cell*scale))+2;index=first;
    if(ovaScoreRibbon.count*cell*scale<=width)last=MIN(last,ovaScoreRibbon.count);
    trap_R_SetColor(ink);
    for(i=first;i<last;i++) {
        const ovaScoreRibbonGlyph_t *g;
        float xx,yy,w,h,s0,s1;
        if(index==cycle)index=0;
        if(index>=ovaScoreRibbon.count){index++;continue;}
        g=&ovaScoreRibbon.glyph[phase][index++];
        if(g->w<=0 || g->h<=0 || !ova097CgUnicodeShaders[g->page])continue;
        if(lastFace!=g->face || lastPulse!=g->pulse) {
            vec4_t color;
            lastFace=g->face;lastPulse=g->pulse;
            opacity=OVA_NameOpacity(lastPulse,now);
            OVA_TextInk(lastFace,ink,ink[3]*opacity,color);
            trap_R_SetColor(color);
        }
        if(opacity<=0)continue;
        xx=x+(i*cell-offset+g->x)*scale;yy=y+g->y;w=g->w*scale;h=g->h;
        if(xx+w<=x || xx>=right)continue;
        s0=g->s0;s1=g->s1;
        if(xx<x){float cut=x-xx;s0+=(s1-s0)*cut/w;w-=cut;xx=x;}
        if(xx+w>right){s1=s0+(s1-s0)*(right-xx)/w;w=right-xx;}
        CG_AdjustFrom640(&xx,&yy,&w,&h);
        trap_R_DrawStretchPic(xx,yy,w,h,s0,g->t0,s1,g->t1,ova097CgUnicodeShaders[g->page]);
    }
    trap_R_SetColor(NULL);
}
