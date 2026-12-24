/* Default ten-win match, 8:0 mercy, two-round margin after 9:9.
 * Overtime labels count completed extra rounds: 9:10 => ROUND01. */
void SendMatchOutcomeSound(int clientNum,qboolean won);
static int ovaFlawlessSoundAt,ovaOvertimeBannerEnd;
static qboolean ovaMatchEndAnnounced;
static void OVA_AnnounceMatchEnd(void) {
    if(g_gametype.integer!=GT_ELIMINATION || !level.ovaRulesMatchStarted ||
       ovaMatchEndAnnounced)return;
    ovaMatchEndAnnounced=qtrue;
    if (!OVA_ENABLED(OVA_MOD_CUES)) return;
    trap_SendServerCommand(-1,va("ova_roundcue %i %i",OVA_REPLAY_MATCH_END_CUE,level.time));
    OVA_RecordReplayCue(OVA_REPLAY_MATCH_END_CUE);
    /* Reuse native recipient-only outcome events and buffered announcer.
     * No result for abandonment, tie, spectators, bots or connecting slots. */
    {
        team_t winner=TEAM_NONE;
        int i;
        /* Reuse the established completion rule, including a non-tied
         * timelimit. Missing-opponent abandonment never satisfies it. */
        if(OVA_EliminationMatchFinished()) {
            if(level.teamScores[TEAM_RED]>level.teamScores[TEAM_BLUE])winner=TEAM_RED;
            else if(level.teamScores[TEAM_BLUE]>level.teamScores[TEAM_RED])winner=TEAM_BLUE;
        }
        if(winner==TEAM_RED || winner==TEAM_BLUE)for(i=0;i<level.maxclients;i++) {
            gclient_t *cl=&level.clients[i];
            if(cl->pers.connected!=CON_CONNECTED || (g_entities[i].r.svFlags&SVF_BOT) ||
               (cl->sess.sessionTeam!=TEAM_RED && cl->sess.sessionTeam!=TEAM_BLUE))continue;
            SendMatchOutcomeSound(i,cl->sess.sessionTeam==winner);
        }
    }
}
void OVA_InitMatchScore(void) {
    ovaMatchEndAnnounced=qfalse;
    level.ovaOvertimeActive=level.ovaBalanceScoreLocked=qfalse;
    level.ovaOvertimeRound=0;ovaFlawlessSoundAt=ovaOvertimeBannerEnd=0;
    trap_Cvar_Set("ova_balanceLocked","0");
}
team_t OVA_EliminationScoreWinner(void) {
    int red=level.teamScores[TEAM_RED],blue=level.teamScores[TEAM_BLUE],target=g_capturelimit.integer;
    if(g_gametype.integer!=GT_ELIMINATION || level.warmupTime)return TEAM_NONE;
    if((red>=8 && blue==0) || (blue>=8 && red==0))return red>blue?TEAM_RED:TEAM_BLUE;
    if(level.ovaOvertimeActive || (target>=2 && MIN(red,blue)>=target-1)) {
        if(abs(red-blue)>=2)return red>blue?TEAM_RED:TEAM_BLUE;
        return TEAM_NONE;
    }
    if(target>0 && MAX(red,blue)>=target)return red>blue?TEAM_RED:TEAM_BLUE;
    return TEAM_NONE;
}
static qboolean OVA_AutomaticTeamsLocked(void) {
    return level.ovaBalanceScoreLocked || level.ovaOvertimeActive;
}

static qboolean OVA_HasBalanceRoster(void) {
    int i, red = 0, blue = 0;

    for (i = 0; i < level.maxclients; ++i) {
        const gclient_t *client = &level.clients[i];
        const team_t team = client->sess.sessionTeam;

        if (client->pers.connected == CON_DISCONNECTED || (team != TEAM_RED && team != TEAM_BLUE))
            continue;
        if (client->pers.connected != CON_CONNECTED || (g_entities[i].r.svFlags & SVF_BOT))
            return qfalse;
        if (team == TEAM_RED) ++red;
        else ++blue;
    }
    return red == blue && red >= 2 && red <= OVA_MaxTeamSize();
}

static void OVA_LatchAutomaticBalanceLock(void) {
    if (level.ovaBalanceScoreLocked || level.warmupTime || !g_ovaBalanceEnable.integer) return;
    if (!level.ovaOvertimeActive &&
        MAX(level.teamScores[TEAM_RED], level.teamScores[TEAM_BLUE]) < OVA_BALANCE_LOCK_WINS) return;
    if (!OVA_HasBalanceRoster()) return;
    level.ovaBalanceScoreLocked = qtrue;
    trap_Cvar_Set("ova_balanceLocked", "1");
    trap_SendServerCommand(-1, "print \"AUTOMATIC BALANCE LOCKED FOR THIS MATCH\n\"");
    trap_SendServerCommand(-1, "ova_notice 4");
}
void OVA_UpdateMatchScore(void) {
    int red=level.teamScores[TEAM_RED],blue=level.teamScores[TEAM_BLUE],target=g_capturelimit.integer;
    if(g_gametype.integer!=GT_ELIMINATION)return;
    if(level.ovaOvertimeActive) {if(OVA_RoundWinnerFromScores()!=TEAM_NONE && level.ovaOvertimeRound<1000000)level.ovaOvertimeRound++;}
    else if(target>=2 && red==blue && red>=target-1)level.ovaOvertimeActive=qtrue;
    OVA_LatchAutomaticBalanceLock();
    if((red==8 && blue==0) || (blue==8 && red==0)) {
        trap_SendServerCommand(-1,va("ova_flawless %i %i",red>blue?TEAM_RED:TEAM_BLUE,level.time+4000));
        ovaFlawlessSoundAt=level.time+1200; /* let immediate Red/Blue wins finish */
    }
}
void OVA_CheckMatchCues(void) {
    if(ovaFlawlessSoundAt && level.time>=ovaFlawlessSoundAt) {
        ovaFlawlessSoundAt=0;trap_SendServerCommand(-1,"ova_roundcue 6");
    }
}
void OVA_SendOvertimeBanner(int target) {
    if(level.ovaRoundCountdown && level.ovaOvertimeRound>0 && level.time<ovaOvertimeBannerEnd)
        trap_SendServerCommand(target,va("ova_overtime %i %i",level.ovaOvertimeRound,ovaOvertimeBannerEnd));
}
void OVA_StartOvertimeBanner(void) {
    ovaOvertimeBannerEnd=level.time+MIN(1500,MAX(0,level.roundStartTime-level.time-2000));
    OVA_SendOvertimeBanner(-1); /* presentation only; original Fight deadline */
}
