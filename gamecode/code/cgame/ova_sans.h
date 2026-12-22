/* SPDX-License-Identifier: GPL-2.0-or-later
 * OVA text geometry, shared by the client, CGAME and the menu VM.
 * Units are fractions of a row. No font discovery or I/O in draw calls. */
#ifndef OVA_SANS_H
#define OVA_SANS_H
#include "ova_sans_metrics.h"
#define OVA_SANS_ATLAS "gfx/openvamparena/ui/ova_sans"

static int OVA_SansIndex(unsigned int code) {
    int i;
    if (code>=32 && code<=126) return code-32;
    if (code==160) return 0;
    if (code<128 || code>255) return -1;
    for(i=0;ovaSansExtra[i];i++) if ((unsigned int)ovaSansExtra[i]==code) return 95+i;
    return -1;
}

static float OVA_SansWidth(unsigned int code) {
    int i=OVA_SansIndex(code);
    return i<0 ? .55f : ovaSansAdvance[i]/1024.0f;
}

/* Use the nearest native strike and snap the whole quad once. The advance is
 * independent of the ink width, so capitals and periods share a baseline. */
static qboolean OVA_SansQuad(unsigned int code,float *x,float *y,float *w,float *h,float *uv) {
    int size,top=0,i=0,index=OVA_SansIndex(code);
    float width,cell;
    if(index<=0 || *h<=0 || *w<=0)return qfalse;
    while(ovaSansSizes[i+1] && *h>(ovaSansSizes[i]+ovaSansSizes[i+1])*.5f)
        top+=4*ovaSansSizes[i++];
    size=ovaSansSizes[i];
    uv[0]=((index&31)*size)/1024.0f;
    uv[1]=(top+(index>>5)*size)/1024.0f;
    uv[2]=uv[0]+size/1024.0f;
    uv[3]=uv[1]+size/1024.0f;
    cell=*h*ovaSansAdvance[index]/1024.0f;
    width=(*w<cell*.94f) ? (*h)*(*w)/cell : *h;
    *x=floor(*x+(*w-width)*.5f+.5f);
    *y=floor(*y+.5f);
    *w=floor(width+.5f);
    *h=floor(*h+.5f);
    return qtrue;
}
#endif
