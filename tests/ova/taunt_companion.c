/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "q_shared.h"
#include "bg_public.h"
#include "../renderer/tr_types.h"
#include "qfiles.h"
static const char *manifest;
static int missingLower,lowerFrames=100,upperFrames=106,tagMissing;
int trap_FS_FOpenFile(const char *path,fileHandle_t *file,fsMode_t mode) {
    (void)mode;*file=0;
    if(strstr(path,".cfg")){*file=1;return strlen(manifest);}
    if(strstr(path,"_1.md3") || strstr(path,"_2.md3"))return -1;
    if(strstr(path,"lower") && missingLower)return -1;
    *file=strstr(path,"lower")?3:2;return sizeof(md3Header_t);
}
void trap_FS_Read(void *data,int length,fileHandle_t file) {
    md3Header_t header;
    if(file==1){memcpy(data,manifest,length);return;}
    memset(&header,0,sizeof(header));header.ident=MD3_IDENT;header.version=MD3_VERSION;
    header.ofsEnd=sizeof(header);header.numFrames=file==3?lowerFrames:upperFrames;
    assert(length==sizeof(header));memcpy(data,&header,length);
}
void trap_FS_FCloseFile(fileHandle_t file){(void)file;}
qhandle_t trap_R_RegisterModel(const char *path){return strstr(path,"lower")?202:101;}
int trap_R_LerpTag(orientation_t *out,qhandle_t model,int old,int frame,float fraction,const char *name){
    (void)out;(void)model;(void)old;(void)frame;(void)fraction;
    return !(tagMissing && !strcmp(name,"tag_torso"));
}
#include "ova_taunt_model.h"
#define OVA_TAUNT_POSE_IMPLEMENTATION
#include "ova_taunt_pose.h"
void QDECL Com_Printf(const char *fmt,...){(void)fmt;abort();}
void QDECL Com_Error(int level,const char *fmt,...){(void)level;(void)fmt;abort();}
int main(void) {
    animation_t animations[MAX_TOTALANIMATIONS];qhandle_t lower;int offset,previous=0,old,frame;
    qboolean interrupted=qfalse;float fraction;refEntity_t legs,torso;
    memset(animations,0,sizeof(animations));
    manifest="OVA_TAUNT_6\noffensive 0 2 50\ndefensive 2 2 50\ndance 4 100 40\nmockery 104 2 50\n";
    assert(OVA_RegisterTauntModel("ova/ql/models/players/keel/upper.md3",1,animations,&offset,&lower)==101);
    assert(lower==202 && !offset && animations[TORSO_OVA_DANCE].loopFrames==100);
    BG_SampleTaunt(&animations[TORSO_OVA_DANCE],2500,qtrue,0,&old,&frame,&fraction);
    assert(old==66 && frame==67 && fraction==.5f);
    animations[TORSO_OVA_DANCE].loopFrames=0;
    BG_SampleTaunt(&animations[TORSO_OVA_DANCE],2500,qtrue,0,&old,&frame,&fraction);
    assert(old==29 && frame==30 && fraction==1.f);
    manifest="OVA_TAUNT_7\noffensive 0 2 50\ndefensive 2 2 50\ndance 4 100 40\nmockery 104 2 50\n";
    upperFrames=212;lowerFrames=100;
    assert(OVA_RegisterTauntModel("ova/ql/models/players/keel/upper.md3",1,animations,&offset,&lower)==101 && offset==106 && lower==202);
    BG_SampleTaunt(&animations[TORSO_OVA_DANCE],2500,qtrue,offset,&old,&frame,&fraction);
    assert(old==172 && frame==173 && fraction==.5f);
    lowerFrames=106;assert(!OVA_RegisterTauntModel("ova/ql/models/players/keel/upper.md3",1,animations,&offset,&lower));
    upperFrames=106;lowerFrames=100;
    manifest="OVA_TAUNT_6\noffensive 0 2 50\ndefensive 2 2 50\ndance 4 100 40\nmockery 104 2 50\n";
    missingLower=1;assert(!OVA_RegisterTauntModel("ova/ql/models/players/keel/upper.md3",1,animations,&offset,&lower) && !lower);
    missingLower=0;lowerFrames=99;assert(!OVA_RegisterTauntModel("ova/ql/models/players/keel/upper.md3",1,animations,&offset,&lower));
    lowerFrames=100;tagMissing=1;assert(!OVA_RegisterTauntModel("models/players/smarine/upper.md3",1,animations,&offset,&lower));tagMissing=0;
    manifest="OVA_TAUNT_2\noffensive 0 2 50\ndefensive 2 2 50\ndance 4 100 20\nmockery 104 2 50\n";
    assert(OVA_RegisterTauntModel("models/players/smarine/upper.md3",1,animations,&offset,&lower)==101 && !lower);
    assert(!animations[TORSO_OVA_DANCE].loopFrames);
    manifest="OVA_TAUNT_6\noffensive 0 2 50\ndefensive 2 2 50\ndance 4 100 41\nmockery 104 2 50\n";
    assert(!OVA_RegisterTauntModel("models/players/smarine/upper.md3",1,animations,&offset,&lower));
    assert(OVA_TauntLowerAllowed(qtrue,100,qtrue,&previous,&interrupted));
    assert(!OVA_TauntLowerAllowed(qtrue,100,qfalse,&previous,&interrupted));
    assert(!OVA_TauntLowerAllowed(qtrue,100,qtrue,&previous,&interrupted));
    assert(OVA_TauntLowerAllowed(qtrue,200,qtrue,&previous,&interrupted));
    assert(!OVA_TauntLowerAllowed(qfalse,200,qtrue,&previous,&interrupted));
    memset(&legs,0,sizeof(legs));memset(&torso,0,sizeof(torso));torso.hModel=101;torso.frame=9;torso.oldframe=8;torso.backlerp=.3f;
    animations[LEGS_IDLE].firstFrame=10;animations[LEGS_IDLE].numFrames=4;legs.oldframe=10;legs.frame=11;
    assert(OVA_TauntIdleFrames(&animations[LEGS_IDLE],&legs));legs.frame=14;
    assert(!OVA_TauntIdleFrames(&animations[LEGS_IDLE],&legs));
    assert(!OVA_ApplyLowerTaunt(&legs,&torso,101,0,&animations[TORSO_OVA_DANCE],0) && legs.frame==14);
    assert(OVA_ApplyLowerTaunt(&legs,&torso,101,202,&animations[TORSO_OVA_DANCE],106) && legs.frame==5 && legs.oldframe==4 && legs.hModel==202 && legs.backlerp==.3f);
    torso.oldframe=114;torso.frame=115;
    assert(OVA_ApplyLowerTaunt(&legs,&torso,101,202,&animations[TORSO_OVA_DANCE],106) && legs.oldframe==4 && legs.frame==5);
    torso.oldframe=103;torso.frame=4;
    assert(OVA_ApplyLowerTaunt(&legs,&torso,101,202,&animations[TORSO_OVA_DANCE],106) && legs.oldframe==99 && legs.frame==0);
    torso.oldframe=0;torso.frame=1;
    assert(!OVA_ApplyLowerTaunt(&legs,&torso,101,202,&animations[TORSO_OVA_DANCE],106));
    upperFrames=104;
    manifest="OVA_TAUNT_2\noffensive 0 98 50\ndefensive 98 2 50\ndance 100 2 50\nmockery 102 2 50\n";
    assert(OVA_RegisterTauntModel("ova/ql/models/players/bones/upper.md3",1,animations,&offset,&lower)==101);
    BG_SampleTaunt(&animations[TORSO_OVA_OFFENSIVE],4850,qfalse,0,&old,&frame,&fraction);
    assert(old==97 && frame==97);
    {
        playerState_t ps;
        entityState_t es;
        int tick;
        memset(&ps, 0, sizeof(ps));
        memset(&es, 0, sizeof(es));
        assert(BG_ConfigureTaunts(OVA_TAUNT_GAME_VERSION));
        ps.torsoAnim=TORSO_OVA_OFFENSIVE | ANIM_TOGGLEBIT;
        assert(BG_TauntDuration(ps.torsoAnim)==4900 && BG_TorsoTimerUnit(ps.torsoAnim)==2);
        for (tick=0;tick<4900;tick++) {
            ps.commandTime=10000+tick;
            ps.torsoTimer=2450-tick/2;
            assert(ps.torsoTimer>0 && ps.torsoTimer<4096);
            BG_PlayerStateToEntityState(&ps,&es,qfalse);
            assert(es.time2==10000);
        }
        assert(BG_ConfigureTaunts(OVA_TAUNT_GAME_VERSION_LEGACY));
        assert(BG_TauntDuration(ps.torsoAnim)==2294 && BG_TorsoTimerUnit(ps.torsoAnim)==1);
    }
    puts("PASS legacy/full-body manifests, invalid banks, authored cadence, locomotion priority and cosmetic-only frame copy");
    return 0;
}
