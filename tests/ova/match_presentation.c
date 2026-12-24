/* SPDX-License-Identifier: GPL-2.0-or-later
 * Compiled by test_ballots.py with production drawing and cue routines. */
#include "../cgame/cg_local.h"
#include "../qcommon/ova_module_decode.h"
#include "../../../code/qcommon/ova_replay.h"
#include <stdio.h>

cg_t cg;
cgs_t cgs;
vmCvar_t cg_debugEvents, cg_draw2D, cg_fragAnnouncer;
ovaModulePolicy_t ovaPolicy=OVA_POLICY_DEFAULT;
static snapshot_t frame;
static int audio, names, ratings, cards, enginePhase;
static const char *args[4];
static const vec4_t ovaWhite={1,1,1,1};
typedef enum { OVA_PANEL_RANK } ovaPanelPhase_t;

void QDECL Com_Error(int code, const char *fmt, ...) { exit(2); }
void QDECL Com_Printf(const char *fmt, ...) {}
void QDECL CG_Printf(const char *fmt, ...) {}
void CG_CenterPrint(const char *text,int y,int width) {}
void CG_AddBufferedSound(sfxHandle_t sound) { audio++; }
void trap_S_StartLocalSound(sfxHandle_t sound,int channel) { audio++; }
void trap_Cvar_Set(const char *name,const char *value) {}
const char *CG_Argv(int n) { return args[n]; }
int trap_Argc(void) { return 4; }
qboolean OVA_EndShotPending(void) { return qfalse; }
qboolean trap_OVA_GetEngineValue(char *out, int capacity,const char *key) {
    if (!enginePhase) return qfalse;
    Com_sprintf(out,capacity,"%d",enginePhase);
    return qtrue;
}
void CG_FillRect(float x,float y,float w,float h,const float *c) {}
void CG_DrawFrozenName(float x,float y,const ovaPreparedName_t *n,const float *c,float cw,float ch,int limit) { names++; }
static float OVA_HudX(float x) { return x; }
static float OVA_HudWidthScale(void) { return 1; }
static void OVA_HudRect(float x,float y,float w,float h,const float *c) {}
static void OVA_PanelHeader(const char *title,int start,ovaPanelPhase_t phase) {}
static void OVA_DrawMvpCard(int id,const char *n,const ovaPreparedName_t *d,const int *m,int t,const char *title) { cards++; }
static void OVA_DrawMvpWeaponRow(void) {}
static void OVA_ScoreText(float x,float y,const char *text,const float *ink,float h,float w,int align) {
    if (!strcmp(text,"100") || strstr(text,"RATING:")) ratings++;
    if (!strcmp(text,"Sample")) names++;
}
static void OVA_ScoreWrapName(float x,float y,const char *n,float first,float w,const float *c,int maxLines) { names++; }

#include "../cgame/ova_phasea_mvp_presentation.inc"
#include "../cgame/ova_runtime119_round_cues.inc"
#define OL_Draw(event,start) 0
#define OL_NameEffects() 0
#define CG_DrawPreparedName CG_DrawFrozenName
#define CG_DrawStaticName CG_DrawFrozenName
#include "draw_review.inc"

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "%d: %s\n", __LINE__,#test); return 1; } } while(0)

int main(void) {
    cg.snap=&frame;
    cgs.gametype=GT_ELIMINATION;
    cg_draw2D.integer=1;
    cgs.media.countFightSound=1;
    cgs.media.ovaMatchEndSound=2;
    cgs.media.ovaPresentationRankSound=3;
    cgs.ovaMvpEnd=5000;
    cgs.ovaMvpCount=1;
    cg.time=2499;
    CHECK(!CG_OVARoundMvpActive());
    cg.time=2500;
    CHECK(CG_OVARoundMvpActive());
    cg.time=5000;
    CHECK(!CG_OVARoundMvpActive());
    CHECK(OVA_ReadPolicy(&ovaPolicy,"1 38 1250 1500 1200 400 2000 63 7"));
    cg.time=4999;
    CHECK(!CG_OVARoundMvpActive() && OVA_MVP_RECORD_MS==2500);

    /* With announcements muted the HUD still shows the countdown and fight. */
    args[1]="7";args[2]="10000";args[3]="3";
    OVA_RoundCueCommand();
    CHECK(cgs.ovaRoundCountdownEnd==10000 && cg.soundTime==0);
    cg.time=7000;
    args[1]="3";args[3]="7000";
    OVA_RoundCueCommand();
    CHECK(cgs.ovaRoundNumberCue==3 && !audio);
    frame.ps.stats[STAT_EXTFLAGS]=EXTFL_OVA_ROUND_ACTIVE;
    cg.time=frame.serverTime=10000;
    OVA_RoundSnapshotCue(&frame);
    CHECK(!audio && !cgs.ovaRoundCountdownEnd && cgs.ovaRoundFightEnd==11000);
    OVA_PlayMatchEndSound(10000);
    OVA_PanelEnterCue(10000,OVA_PANEL_RANK);
    CHECK(!audio && !CG_ReplayCueSound(0,OVA_REPLAY_AUDIO_ROUND));

    /* The match card can run independently of rank delivery. */
    frame.ps.pm_type=PM_INTERMISSION;
    cgs.ovaFinalScoresReceived=qtrue;
    cgs.ovaMatchMvpStart=10000;
    cg.time=10399;
    CHECK(!CG_OVAMatchPresentationActive());
    cg.time=10400;
    CHECK(OVA_DrawRankEnd() && cards==1);
    cg.time=11900;
    CHECK(!CG_OVAMatchPresentationActive());
    cgs.ovaTop.epoch=10000;
    cgs.ovaTop.complete[1]=cgs.ovaTop.counts[1]=1;
    strcpy(cgs.ovaTop.names[1][0],"Sample");
    cgs.ovaTop.ratings[1][0]=100;
    cgs.ovaRankCardReady=qtrue;
    cgs.ovaRankCard[0]=10000;
    cgs.ovaRankCard[5]=1;
    CHECK(OVA_DrawRankEnd() && names==1 && !ratings);
    ovaPolicy.flags|=OVA_MOD_HIGHLIGHT;
    enginePhase=OVA_REVIEW_SELECT;
    CHECK(OVA_DrawRankEnd() && names==2 && !ratings);
    ovaPolicy.flags|=OVA_MOD_ELO_UI;
    CHECK(OVA_DrawRankEnd() && names==3 && ratings==1);
    enginePhase=0;
    CHECK(OVA_DrawRankEnd() && names==4 && ratings==3);
    cg.time=13100;
    CHECK(!CG_OVAMatchPresentationActive());
    cg.time=11900;
    ovaPolicy.flags&=~OVA_MOD_RANK_UI;
    CHECK(!CG_OVAMatchPresentationActive());

    /* A rank-only review observes the same intro as the server. */
    cgs.ovaRankSequenceStart=cgs.ovaMatchMvpStart=0;
    CHECK(OVA_ReadPolicy(&ovaPolicy,"1 32 0 0 2000 600 0 63 7"));
    cg.time=10599;
    CHECK(!CG_OVAMatchPresentationActive());
    cg.time=10600;
    CHECK(CG_OVAMatchPresentationActive());
    cg.time=12599;
    CHECK(CG_OVAMatchPresentationActive());
    cg.time=12600;
    CHECK(!CG_OVAMatchPresentationActive());

    /* Seek from a configured match to an older demo restores stock timings. */
    CHECK(!OVA_ReadPolicy(&ovaPolicy,""));
    CHECK(OVA_MATCH_REVIEW_MS==13700 && OVA_ROUND_MVP_MS==2500);
    CHECK(CG_ReplayCueSound(0,OVA_REPLAY_AUDIO_ROUND)==1);
    OVA_PanelEnterCue(cg.time,OVA_PANEL_RANK);
    OVA_PanelEnterCue(cg.time,OVA_PANEL_RANK);
    CHECK(audio==1);
    return 0;
}
