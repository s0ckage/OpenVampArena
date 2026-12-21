/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "q_shared.h"
#include "../renderer/tr_types.h"
static int boundsCalls,tagCalls;
void QDECL Com_Printf(const char *fmt,...){(void)fmt;abort();}
void QDECL Com_Error(int code,const char *fmt,...){(void)code;(void)fmt;abort();}
static void trap_R_ModelBounds(qhandle_t model,vec3_t lo,vec3_t hi){
    float scale=model>=20?2:1;boundsCalls++;
    VectorSet(lo,-8*scale,-8*scale,model==3?-3:-24*scale);
    VectorSet(hi,8*scale,8*scale,12*scale);
    /* Native frame0 death bounds differ drastically from the new companions. */
    if(model==1 || model==2){lo[0]=-80;hi[0]=80;lo[1]=-50;hi[1]=50;}
}
static int trap_R_LerpTag(orientation_t *tag,qhandle_t model,int a,int b,float f,const char *name){
    tagCalls++;assert(a==0 && b==0 && f==1);
    memset(tag,0,sizeof(*tag));AxisClear(tag->axis);
    tag->origin[2]=(strcmp(name,"tag_torso")?24:28)*(model>=20?2:1);
    return 1;
}
#ifndef OVA_FRAMING_TEST_HEADER
#define OVA_FRAMING_TEST_HEADER "../q3_ui/ova_rx096_mvp_framing.h"
#endif
#include OVA_FRAMING_TEST_HEADER
static void Draw(ovaMvpFraming_t *cache,int phase,int token,int character,float jump,float *x,float *screenZ){
    refEntity_t legs,torso,head;refdef_t view;
    memset(&legs,0,sizeof(legs));memset(&torso,0,sizeof(torso));memset(&head,0,sizeof(head));memset(&view,0,sizeof(view));
    legs.hModel=phase==2?character+11:1;torso.hModel=phase?character+12:2;head.hModel=3;
    AxisClear(legs.axis);AxisClear(torso.axis);AxisClear(head.axis);
    /* Actual pose shifts, rotations and native/companion handles must not
     * resize a selected character's fixed reference envelope. */
    torso.origin[2]=28+phase*5;head.origin[2]=52+phase*5;
    view.fov_x=40;view.fov_y=55;
#ifdef OVA_FRAMING_BASELINE
    OVA_MvpFrameParts(cache,&legs,&torso,&head,&view,token,1,jump);
#else
    OVA_MvpFrameParts(cache,&legs,&torso,&head,&view,token,1,jump,character+11,character+12);
#endif
    *x=legs.origin[0]-view.vieworg[0];*screenZ=legs.origin[2]-view.vieworg[2];
}
int main(void){ovaMvpFraming_t cache;float x,z,referenceX,referenceZ;int i;
    memset(&cache,0,sizeof(cache));Draw(&cache,0,1,0,0,&referenceX,&referenceZ);
    for(i=0;i<120;i++){
        Draw(&cache,i%3,1,0,(float)(i%20),&x,&z);
        if(fabsf(x-referenceX)>.00001f || fabsf(z-referenceZ)>.00001f){
            fprintf(stderr,"MVP camera changed at phase=%d: distance %.9g -> %.9g z %.9g -> %.9g\n",i%3,referenceX,x,referenceZ,z);return 3;
        }
    }
    assert(boundsCalls==3 && tagCalls==2);
    Draw(&cache,2,2,0,0,&x,&z);assert(fabsf(x-referenceX)<.00001f && fabsf(z-referenceZ)<.00001f);
    assert(boundsCalls==6 && tagCalls==4);
    Draw(&cache,2,2,10,0,&x,&z);assert(x>referenceX && boundsCalls==9 && tagCalls==6);
    puts("MVP framing:120pose/active-model/jump changes keep camera fixed; recording token stable; new character invalidates; cached bounds/tags only; PASS");return 0;
}
