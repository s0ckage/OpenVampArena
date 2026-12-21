/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "q_shared.h"
#include "bg_public.h"
#include "ova_beta090_mvp_pose.h"
#include "../cgame/ova_mvp_taunt_selection.h"
void QDECL Com_Printf(const char *fmt,...){(void)fmt;abort();}
void QDECL Com_Error(int level,const char *fmt,...){(void)level;(void)fmt;abort();}
int main(void) {
    ovaMvpPose_t pose,decoded,before;
    ovaMvpAnimations_t ids,decodedIds;
    ovaMvpPoseFrame_t f;
    animation_t idle;
    char text[OVA_MVP_POSE_TEXT+1],animations[OVA_MVP_ANIMATION_TEXT+1];
    int i;
    memset(&pose,0,sizeof(pose));memset(&ids,0,sizeof(ids));memset(&f,0,sizeof(f));
    memset(&idle,0,sizeof(idle));idle.firstFrame=100;idle.numFrames=10;ids.valid=qtrue;
    for(i=0;i<OVA_MVP_POSE_FRAMES;i++) {
        f.legsFrame=100+i%10;f.torsoFrame=i*10;f.weapon=WP_MACHINEGUN;
        ids.index[2*i]=LEGS_IDLE;ids.index[2*i+1]=TORSO_OVA_DANCE;
        OVA_MvpPosePack(pose.frames[i],&f);
    }
    assert(sizeof(pose)==900);
    OVA_MvpPoseEncode(text,&pose);assert(OVA_MvpPoseDecode(&decoded,text));
    assert(OVA_MvpAnimationsEncode(animations,&ids));assert(OVA_MvpAnimationsDecode(&decodedIds,animations));
    {
        ovaMvpAnimations_t weaponOnly = {0};
        unsigned int i;
        weaponOnly.valid = qtrue;
        for (i = 1; i < sizeof(weaponOnly.index); i += 2)
            weaponOnly.index[i] = TORSO_ATTACK2;
        assert(OVA_MvpCanPresentClip(&weaponOnly));
    }
    assert(!OVA_MvpCanPresentClip(NULL));
    assert(!OVA_MvpCanPresentClip(&decodedIds)); /* legacy Dance only */
    decodedIds.index[1]=TORSO_GESTURE;
    assert(OVA_MvpCanPresentClip(&decodedIds));
    decodedIds.index[1]=TORSO_OVA_OFFENSIVE;
    assert(OVA_MvpCanPresentClip(&decodedIds));
    decodedIds.index[1]=TORSO_OVA_DANCE;
    {
        int standard=0,offensive=0;
        for(i=0;i<64;i++) {
            int taunt=OVA_MvpFallbackTaunt(12345,i);
            assert(taunt==OVA_MvpFallbackTaunt(12345,i));
            standard+=taunt==TORSO_GESTURE;
            offensive+=taunt==TORSO_OVA_OFFENSIVE;
        }
        assert(standard && offensive && standard+offensive==64);
    }
    before=decoded;
    assert(OVA_MvpDanceLowerAllowed(&decoded,&decodedIds,&idle,4999));
    assert(!OVA_MvpDanceLowerAllowed(&decoded,&decodedIds,&idle,-1));
    assert(!OVA_MvpDanceLowerAllowed(&decoded,&decodedIds,&idle,5000));
    assert(!OVA_MvpDanceLowerAllowed(&decoded,NULL,&idle,50));
    /* A run in the middle of a saved Dance stays interrupted after returning
     * to idle, including direct seek/reload; it cannot resume cosmetic legs. */
    decodedIds.index[40]=LEGS_RUN;
    assert(OVA_MvpDanceLowerAllowed(&decoded,&decodedIds,&idle,900));
    assert(!OVA_MvpDanceLowerAllowed(&decoded,&decodedIds,&idle,975));
    assert(!OVA_MvpDanceLowerAllowed(&decoded,&decodedIds,&idle,3000));
    assert(!OVA_MvpDanceLowerAllowed(&decoded,&decodedIds,&idle,4999));
    assert(!memcmp(&decoded,&before,sizeof(decoded)));
    decodedIds.index[40]=LEGS_IDLE;
    OVA_MvpPoseUnpack(&f,decoded.frames[20]);f.jump=1;OVA_MvpPosePack(decoded.frames[20],&f);
    assert(!OVA_MvpDanceLowerAllowed(&decoded,&decodedIds,&idle,3000));
    decoded=before;OVA_MvpPoseUnpack(&f,decoded.frames[20]);f.legsFrame=99;OVA_MvpPosePack(decoded.frames[20],&f);
    assert(!OVA_MvpDanceLowerAllowed(&decoded,&decodedIds,&idle,3000));
    /* A later distinct gesture has its own eligibility, while Offensive
     * never borrows the Dance leg bank. */
    decodedIds.index[80+1]=TORSO_STAND;
    assert(OVA_MvpDanceLowerAllowed(&decoded,&decodedIds,&idle,3000));
    decodedIds.index[120+1]=TORSO_OVA_OFFENSIVE;
    assert(!OVA_MvpDanceLowerAllowed(&decoded,&decodedIds,&idle,3000));
    puts("PASS saved-pose roundtrip, independent seek, movement/jump interruption, new gesture and immutable native gait");
    return 0;
}
