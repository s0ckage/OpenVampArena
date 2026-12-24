/* Match control is cached from ordered reliable events. Final scores precede
 * phase2; capture waits for a complete scoreboard frame and renderer receipt. */
void OVA_InitClientRecording(void) {
    memset(&cgs.ovaTop,0,sizeof(cgs.ovaTop));memset(&cgs.ovaTopStage,0,sizeof(cgs.ovaTopStage));
    memset(cgs.ovaRankCard,0,sizeof(cgs.ovaRankCard));cgs.ovaRankCardReady=qfalse;
    cgs.ovaRankSequenceStart=0;
    cgs.ovaRecordPhase=0;cgs.ovaEndShotFrame=-1;cgs.ovaRecordEndTime=0;
    cgs.ovaEndShotPending=cgs.ovaFinalScoresReceived=qfalse;
    trap_Cvar_Set("cl_ovaMatchRecordPhase",cgs.gametype==GT_ELIMINATION?"0":"-1");
    trap_Cvar_Set("cl_ovaEndShotRequest","0");trap_Cvar_Set("cl_ovaEndShotDone","0");
}
void OVA_RecordCommand(void) {
    int phase;char value[16];
    if(cg.demoPlayback || cgs.gametype!=GT_ELIMINATION || trap_Argc()!=2 || !OVA_MvpInteger(CG_Argv(1),&phase) || phase<1 || phase>2 || phase<=cgs.ovaRecordPhase)return;
    cgs.ovaRecordPhase=phase;trap_Cvar_Set("cl_ovaMatchRecordPhase",phase==1?"1":"2");
    if(phase==2) {
        const int epoch=cgs.ovaTop.epoch ? cgs.ovaTop.epoch : cgs.ovaMatchMvpStart;
        cgs.ovaRecordEndTime=(epoch ? epoch : cg.time) + OVA_MATCH_REVIEW_MS;cgs.ovaEndShotFrame=-1;
        trap_Cvar_VariableStringBuffer("cl_autoEndScoreboardShot",value,sizeof(value));
        cgs.ovaEndShotPending=atoi(value)!=0;
        trap_Cvar_Set("cl_ovaEndShotDone","0");
    }
}
qboolean OVA_EndShotPending(void) {return cgs.ovaEndShotPending;}
void OVA_ClientRecordingFrame(stereoFrame_t stereo) {
    char value[16];
    if(cgs.ovaRecordPhase!=2 || !cg.snap || cg.snap->ps.pm_type!=PM_INTERMISSION || stereo==STEREO_LEFT)return;
    if(cgs.ovaEndShotPending) {
        trap_Cvar_VariableStringBuffer("cl_ovaEndShotDone",value,sizeof(value));
        if(atoi(value)!=0){cgs.ovaEndShotPending=qfalse;return;}
        if(!cg.scoreBoardShowing || !cgs.ovaFinalScoresReceived)return;
        if(cgs.ovaEndShotFrame==-1){cgs.ovaEndShotFrame=cg.clientFrame;return;}
        if(cg.clientFrame>cgs.ovaEndShotFrame && cgs.ovaEndShotFrame>=0) {
            trap_Cvar_Set("cl_ovaEndShotRequest","1");cgs.ovaEndShotFrame=-2;
        }
        return;
    }
    if(cgs.ovaRankSequenceStart && cg.time>=cgs.ovaRankSequenceStart && cg.time-cgs.ovaRankSequenceStart<OVA_MATCH_PANELS_MS)return;
    if(cg.time>=cgs.ovaRecordEndTime) {
        cgs.ovaRecordPhase=3;trap_Cvar_Set("cl_ovaMatchRecordPhase","3");
    }
}
