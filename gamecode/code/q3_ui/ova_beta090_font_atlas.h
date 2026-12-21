#ifndef OVA_FONT_ATLAS_H
#define OVA_FONT_ATLAS_H
#include "ova_beta090_display_metrics.h"
#define OVA_FONT_SHADER "gfx/openvamparena/ui/ova_display"
/* One immutable atlas; unsupported byte codes use its own question mark.
 * Cell advances belong to the caller (console columns, fields and hitboxes). */
static const ovaDisplayGlyph_t *OVA_FontFind(int code) {
    int lo=0,hi=sizeof(ovaDisplayGlyphs)/sizeof(ovaDisplayGlyphs[0])-1;
    while(lo<=hi){int mid=(lo+hi)/2,v=ovaDisplayGlyphs[mid].code;
        if(v==code)return &ovaDisplayGlyphs[mid];
        if(v<code)lo=mid+1;else hi=mid-1;}
    return NULL;
}
static const ovaDisplayGlyph_t *OVA_FontGlyph(int code) {
    const ovaDisplayGlyph_t *g;
    if(code==32 || code==160)return NULL;
    g=OVA_FontFind(code);return g?g:OVA_FontFind('?');
}
static int OVA_FontAdvance(int code,int height) {
    const ovaDisplayGlyph_t *g=OVA_FontGlyph(code);
    return (int)((g?g->advance:300)*height/700.0f+.5f);
}
/* Pixel-space quad with an unchanged cell advance and shared baseline.
 * Uniform fitting prevents wide HUD cells from stretching glyph contours. */
static const ovaDisplayGlyph_t *OVA_FontCell(int code,float *x,float *y,float *w,float *h) {
    const ovaDisplayGlyph_t *g=OVA_FontGlyph(code);
    float scale,gw,gh,cellW=*w,cellH=*h;
    if(!g || cellW<=0 || cellH<=0)return NULL;
    scale=cellH*.80f/700.0f;
    /* Preserve the raster aspect and center smaller ink on the cap line. */
    if (g->w && scale*g->w*1000.0f > cellW*1.04f*OVA_DISPLAY_RASTER_SIZE)
        scale=cellW*1.04f*OVA_DISPLAY_RASTER_SIZE/(1000.0f*g->w);
    gw=g->w*(1000.0f/OVA_DISPLAY_RASTER_SIZE)*scale;
    gh=g->h*(1000.0f/OVA_DISPLAY_RASTER_SIZE)*scale;
    *x+=(cellW-gw)*.5f;*y+=cellH*.5f+(g->top+350.0f)*scale;
    *w=gw;*h=gh;return g;
}
#endif
