#include "ova_rx09212_ui_clip.h"
static qboolean ovaUIClipEnabled;
static float ovaUIClipRect[4];
extern void trap_R_DrawStretchPicRaw(float x,float y,float w,float h,
                                    float s1,float t1,float s2,float t2,qhandle_t shader);

void UI_OVAScissor(qboolean enabled,float x,float y,float w,float h) {
    ovaUIClipEnabled=enabled;
    if(!enabled)return;
    UI_AdjustFrom640(&x,&y,&w,&h);
    ovaUIClipRect[0]=x;ovaUIClipRect[1]=y;
    ovaUIClipRect[2]=x+w;ovaUIClipRect[3]=y+h;
}

void trap_R_DrawStretchPic(float x,float y,float w,float h,
                           float s1,float t1,float s2,float t2,qhandle_t shader) {
    if(ovaUIClipEnabled && !OVA_ClipQuad(&x,&y,&w,&h,&s1,&t1,&s2,&t2,ovaUIClipRect))return;
    trap_R_DrawStretchPicRaw(x,y,w,h,s1,t1,s2,t2,shader);
}
