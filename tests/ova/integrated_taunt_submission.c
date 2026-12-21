/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "q_shared.h"
#include "bg_public.h"
#include "../renderer/tr_types.h"
#define OVA_TAUNT_POSE_IMPLEMENTATION
#include "ova_taunt_pose.h"
static int calls,found=1,expectedGesture,expectedTime;
static qboolean Query(orientation_t *tag,qhandle_t model,int old,int frame,float f,unsigned gesture,unsigned elapsed) {
    calls++;assert(model==11 && old==14 && frame==15 && f==.75f);
    assert(gesture==(unsigned)expectedGesture && elapsed==(unsigned)expectedTime);
    memset(tag,0,sizeof(*tag));AxisClear(tag->axis);VectorSet(tag->origin,2,3,5);return found;
}
void QDECL Com_Printf(const char *f,...){(void)f;abort();}
void QDECL Com_Error(int l,const char *f,...){(void)l;(void)f;abort();}
int main(void) {
    refEntity_t legs,torso,oldLegs,oldTorso;vec3_t yaw={0,90,0};int i,phase;
    for(i=0;i<5;i++) {
        memset(&legs,0,sizeof(legs));memset(&torso,0,sizeof(torso));
        legs.hModel=11;legs.oldframe=14;legs.frame=15;legs.backlerp=.25f;
        AxisClear(legs.axis);AxisClear(torso.axis);oldLegs=legs;oldTorso=torso;calls=0;
        assert(!OVA_ApplyIntegratedTaunt(&legs,&torso,
            i==0?TORSO_GESTURE:TORSO_OVA_OFFENSIVE,i==1?-1:20,i==2?0:2294,
            i==3?12:11,0,i==4?NULL:Query));
        assert(!calls && !memcmp(&oldLegs,&legs,sizeof(legs)) && !memcmp(&oldTorso,&torso,sizeof(torso)));
    }
    for(phase=0;phase<2294;phase++) {
        memset(&legs,0,sizeof(legs));memset(&torso,0,sizeof(torso));
        legs.hModel=11;legs.oldframe=14;legs.frame=15;legs.backlerp=.25f;
        VectorSet(legs.origin,10,20,30);AnglesToAxis(yaw,legs.axis);AxisClear(torso.axis);
        expectedTime=phase;expectedGesture=0;
        assert(OVA_ApplyIntegratedTaunt(&legs,&torso,TORSO_OVA_OFFENSIVE|ANIM_TOGGLEBIT,phase,2294,11,77,Query));
        assert(legs.renderfx&RF_OVA_INTEGRATED_TAUNT);assert(legs.radius==0 && legs.rotation==phase);
        assert(fabs(torso.origin[0]-7)<.00001 && fabs(torso.origin[1]-22)<.00001 && fabs(torso.origin[2]-35)<.00001);
        assert(legs.hModel==11 && legs.frame==15 && legs.oldframe==14 && legs.backlerp==.25f);
    }
    calls=0;oldLegs=legs;oldTorso=torso;
    assert(!OVA_ApplyIntegratedTaunt(&legs,&torso,TORSO_OVA_DANCE,100,4000,11,77,Query));
    assert(!calls && !memcmp(&oldLegs,&legs,sizeof(legs)) && !memcmp(&oldTorso,&torso,sizeof(torso)));
    expectedGesture=OVA_TAUNT_ATLAS_LOOP_DANCE;expectedTime=3999;
    assert(OVA_ApplyIntegratedTaunt(&legs,&torso,TORSO_OVA_DANCE,3999,4000,11,0,Query));
    oldLegs=legs;oldTorso=torso;found=0;expectedGesture=0;expectedTime=20;
    assert(!OVA_ApplyIntegratedTaunt(&legs,&torso,TORSO_OVA_OFFENSIVE,20,2294,11,77,Query));
    assert(!memcmp(&oldLegs,&legs,sizeof(legs)) && !memcmp(&oldTorso,&torso,sizeof(torso)));
    assert(!OVA_ApplyIntegratedTaunt(&legs,&torso,TORSO_OVA_OFFENSIVE,2294,2294,11,0,Query));
    {
        animation_t stance;memset(&stance,0,sizeof(stance));stance.firstFrame=166;stance.numFrames=1;
        legs.hModel=77;torso.hModel=23;torso.oldframe=70;torso.frame=71;torso.backlerp=.4f;
        oldLegs=legs;oldTorso=torso;
        assert(!OVA_RestoreIntegratedDanceAttachments(&torso,&legs,qtrue,TORSO_OVA_DANCE,11,22,23,77,&stance));
        assert(!memcmp(&oldLegs,&legs,sizeof(legs)) && !memcmp(&oldTorso,&torso,sizeof(torso)));
        legs.hModel=11;oldLegs=legs;
        assert(!OVA_RestoreIntegratedDanceAttachments(&torso,&legs,qfalse,TORSO_OVA_DANCE,11,22,23,77,&stance));
        assert(!OVA_RestoreIntegratedDanceAttachments(&torso,&legs,qtrue,TORSO_OVA_OFFENSIVE,11,22,23,77,&stance));
        assert(!OVA_RestoreIntegratedDanceAttachments(&torso,&legs,qtrue,TORSO_OVA_DANCE,11,22,23,0,&stance));
        assert(OVA_RestoreIntegratedDanceAttachments(&torso,&legs,qtrue,TORSO_OVA_DANCE|ANIM_TOGGLEBIT,11,22,23,77,&stance));
        assert(torso.hModel==22 && torso.frame==166 && torso.oldframe==166 && !torso.backlerp);
        assert(!memcmp(&oldLegs,&legs,sizeof(legs)));
        stance.firstFrame=188;torso.hModel=23;
        assert(OVA_RestoreIntegratedDanceAttachments(&torso,&legs,qtrue,TORSO_OVA_DANCE,11,22,23,77,&stance));
        assert(torso.frame==188);
        torso.hModel=23;stance.numFrames=0;
        assert(!OVA_RestoreIntegratedDanceAttachments(&torso,&legs,qtrue,TORSO_OVA_DANCE,11,22,23,77,&stance));
    }
    puts("PASS exact2294 phases, toggled IDs, composed attachment, independent Offensive gait, Dance companion priority, missing API/atlas and inactive paths");return 0;
}
