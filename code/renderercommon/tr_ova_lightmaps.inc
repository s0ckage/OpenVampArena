/* The BSP packs unrelated faces into the same 128 x 128 page. Restrict both
 * passes to the chart assigned by the compiler. No per-frame work or disk edits. */
#include "tr_lightmap_chart.h"
#define OVA_LM_SIZE 128
static struct {
    float mix;
    int pages, *head, *next;
    const dsurface_t *faces;
    const drawVert_t *verts;
    int numVerts;
} ovaLM;

static void OVA_BeginLightmaps(const dheader_t *header) {
    const lump_t *faces = &header->lumps[LUMP_SURFACES];
    const lump_t *maps = &header->lumps[LUMP_LIGHTMAPS];
    int n = faces->filelen / sizeof(dsurface_t), i;
    cvar_t *setting = ri.Cvar_Get("r_ovaSoftLightmaps", "-1", CVAR_ARCHIVE | CVAR_LATCH);
    float mix;
    ri.Cvar_CheckRange(setting, "-1", "1", CV_FLOAT);
    mix=setting->value;
    if (mix < 0) mix = r_picmip->integer >= 6 ? .92f : (r_picmip->integer - 2) * .23f;
    if (mix <= 0 || r_lightmap->integer == 2 || faces->filelen <= 0 ||
        maps->filelen <= 0 || faces->filelen % sizeof(dsurface_t)) return;
    ovaLM.mix = mix;
    ovaLM.pages = maps->filelen / (OVA_LM_SIZE * OVA_LM_SIZE * 3);
    if (!ovaLM.pages) return;
    ovaLM.verts = (const drawVert_t *)(fileBase + header->lumps[LUMP_DRAWVERTS].fileofs);
    ovaLM.numVerts = header->lumps[LUMP_DRAWVERTS].filelen / sizeof(drawVert_t);
    ovaLM.faces = (const dsurface_t *)(fileBase + faces->fileofs);
    ovaLM.head = ri.Malloc((ovaLM.pages+n)*sizeof(int));
    ovaLM.next = ovaLM.head+ovaLM.pages;
    memset(ovaLM.head, -1, ovaLM.pages*sizeof(int));
    for (i=0; i<n; ++i) {
        int page = LittleLong(ovaLM.faces[i].lightmapNum);
        if ((unsigned)page >= (unsigned)ovaLM.pages) continue;
        ovaLM.next[i] = ovaLM.head[page];
        ovaLM.head[page] = i;
    }
}

static void OVA_EndLightmaps(void) {
    if (ovaLM.head) ri.Free(ovaLM.head);
    memset(&ovaLM, 0, sizeof(ovaLM));
}

/* Match OverQuake's gentle highlight roll-off and shadow floor on flat
 * map textures. Scale the correction with smoothing so normal-detail maps
 * and explicit off are unchanged. Operate only on baked RGB, never alpha,
 * directional maps or the unrelated charts packed beside a wall. */
static void OVA_LightmapTone(byte *texel, int wide, float mix) {
    const float scale = wide ? 257.0f : 1.0f;
    const float natural = mix >= .92f ? 1.0f : mix / .92f;
    float rgb[3], lum;
    int c;
    for (c = 0; c < 3; ++c)
        rgb[c] = wide ? ((unsigned short *)texel)[c] / scale : texel[c];
    lum = .2126f * rgb[0] + .7152f * rgb[1] + .0722f * rgb[2];
    for (c = 0; c < 3; ++c) {
        float v = rgb[c] + (lum - rgb[c]) * (.16f * natural + .1f * mix);
        if (v > 105.0f) {
            float excess = v - 105.0f;
            v -= natural * .38f * excess * excess / (excess + 48.0f);
        }
        v = v * (1.0f - .12f * mix) + 9.0f * mix;
        if (wide) ((unsigned short *)texel)[c] = (unsigned short)(v * scale + .5f);
        else texel[c] = (byte)(v + .5f);
    }
}

static void OVA_FilterLightmap(byte *image, int stride, int page, int wide) {
    static const int weights[] = {1,6,15,20,15,6,1};
    static int chart[OVA_LM_SIZE*OVA_LM_SIZE];
    int budget = 4*OVA_LM_SIZE*OVA_LM_SIZE;
    int i, x, y, pass;
    if (!ovaLM.head || (unsigned)page >= (unsigned)ovaLM.pages) return;
    memset(chart,0,sizeof(chart));
    for(i=ovaLM.head[page]; i>=0; i=ovaLM.next[i]) {
        const dsurface_t *f = ovaLM.faces+i;
        int l=LittleLong(f->lightmapX), t=LittleLong(f->lightmapY);
        int w=LittleLong(f->lightmapWidth), h=LittleLong(f->lightmapHeight);
        if (!LM_ChartBounds(f, ovaLM.verts, ovaLM.numVerts, OVA_LM_SIZE, &l, &t, &w, &h)) continue;
        if ((budget-=w*h)<0) return;
        LM_ClaimChart(chart, OVA_LM_SIZE, l, t, w, h);
    }
    for(pass=0;pass<2;++pass) {
        int step=pass?stride:1, line=pass?1:stride;
        int dx=pass?OVA_LM_SIZE:1, dy=pass?1:OVA_LM_SIZE;
        for(y=0;y<OVA_LM_SIZE;++y) {
            float row[OVA_LM_SIZE][3];
            int c;
            for(x=0;x<OVA_LM_SIZE;++x) {
                int id=chart[y*dy+x*dx], sum[3]={0}, count=0, j;
                if (id <= 0) continue;
                for(j=-3;j<=3;++j) {
                    int k=x+j, w=weights[j+3], p=4*(y*line+k*step);
                    if((unsigned)k>=OVA_LM_SIZE || chart[y*dy+k*dx]!=id)continue;
                    for(c=0;c<3;++c) sum[c]+=w*(wide?((unsigned short*)image)[p+c]:image[p+c]);
                    count+=w;
                }
                for(c=0;c<3;++c) row[x][c]=sum[c]/(float)count;
            }
            for(x=0;x<OVA_LM_SIZE;++x) {
                int p=4*(y*line+x*step);
                if(chart[y*dy+x*dx] <= 0)continue;
                for(c=0;c<3;++c) {
                    int src=wide?((unsigned short*)image)[p+c]:image[p+c];
                    int value=(int)(src+ovaLM.mix*(row[x][c]-src)+.5f);
                    if(wide)((unsigned short*)image)[p+c]=(unsigned short)value;
                    else image[p+c]=(byte)value;
                }
            }
        }
    }
    /* Apply one continuous tonal curve, also at shared chart boundaries. */
    for (y = 0; y < OVA_LM_SIZE; ++y)
        for (x = 0; x < OVA_LM_SIZE; ++x)
            OVA_LightmapTone(image + (wide ? 8 : 4) * (y * stride + x), wide, ovaLM.mix);
}
