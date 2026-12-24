/* One presentation window owns HUD, ordinary viewweapon and engine overlays.
 * Use only the existing frozen server timestamps and cached MVP/stat data.
 * No recording writer, appearance registration or gameplay state changes. */
qboolean CG_OVARoundMvpActive(void) {
    return cgs.gametype==GT_ELIMINATION && cgs.ovaMvpCount>0 &&
        cg.time<cgs.ovaMvpEnd && cgs.ovaMvpEnd-cg.time<=OVA_ROUND_MVP_MS;
}
/* A server can provide the match award without any rank snapshot. */
static int OVA_PresentationEpoch(void) {
    return (cg.replayPlayback || !cgs.ovaTop.epoch) ? cgs.ovaMatchMvpStart : cgs.ovaTop.epoch;
}
qboolean CG_OVAMatchPresentationActive(void) {
    int start;
    char replayTime[16];
    const int epoch=OVA_PresentationEpoch();
    if (!epoch || !OVA_MATCH_PANELS_MS) return qfalse;
    if (cg.replayPlayback) {
        if (cgs.gametype != GT_ELIMINATION || !cg.snap || cg.snap->ps.pm_type != PM_INTERMISSION ||
            !cgs.ovaMatchMvpStart) return qfalse;
        start = cgs.ovaMatchMvpStart + OVA_MATCH_INTRO_MS;
        return cg.time >= start && cg.time - start < OVA_MATCH_MVP_MS;
    }
    if(cgs.gametype!=GT_ELIMINATION || !cg.snap || cg.snap->ps.pm_type!=PM_INTERMISSION ||
       !cgs.ovaFinalScoresReceived || OVA_EndShotPending())return qfalse;
    if (OVA_ENABLED(OVA_MOD_HIGHLIGHT) && trap_OVA_GetEngineValue(replayTime,sizeof(replayTime),"ova.cgame.liveReplayReviewTime")) {
        int reviewTime=atoi(replayTime);
        if (reviewTime<0) return qfalse;
        if (reviewTime>cgs.ovaRankSequenceStart &&
            reviewTime-epoch<OVA_MATCH_INTRO_MS+OVA_MATCH_PANELS_MS) {
            cgs.ovaRankSequenceStart=reviewTime;
            cgs.ovaRecordEndTime=reviewTime+OVA_MATCH_PANELS_MS+OVA_FINAL_SCOREBOARD_MS;
            CG_Printf("OVA_MATCH_REVIEW_RESUME server=%i\n",reviewTime);
        }
    }
    start=cgs.ovaRankSequenceStart?cgs.ovaRankSequenceStart:epoch+OVA_MATCH_INTRO_MS;
    /* Without a published ranking, go directly to the single scoreboard. */
    return cg.time>=start && cg.time-start<
        ((cgs.ovaTop.complete[1] && cgs.ovaTop.counts[1]) || (cgs.ovaRankCardReady && cgs.ovaRankCard[5]) ?
         OVA_MATCH_PANELS_MS : OVA_MATCH_MVP_MS);
}
qboolean CG_OVAPresentationActive(void) {
    if(!cg.snap || (cg.snap->snapFlags&SNAPFLAG_NOT_ACTIVE) || cg.infoScreenText[0] ||
       cg.levelShot || !cg_draw2D.integer || OVA_EndShotPending())return qfalse;
    if(cg.snap->ps.pm_type==PM_INTERMISSION)return CG_OVAMatchPresentationActive();
    return CG_OVARoundMvpActive();
}
void CG_OVASetPresentation(qboolean active) {
    static int previous=-1;
    int value=active?1:0;
    if(value!=previous) {
        previous=value;trap_Cvar_Set("cl_ovaPresentation",value?"1":"0");
    }
}
