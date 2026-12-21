/* Run only at the normal frame boundary, never from SetTeam/ClientDisconnect.
 * RosterCount includes connecting reservations, bots and eliminated players.
 * This is abandonment, NOT a scored round-end or a completed match. */
static qboolean OVA_AbortEmptyMatch(void) {
    int i,red,blue,ids[MAX_CLIENTS],queued;
    if(g_gametype.integer!=GT_ELIMINATION || level.warmupTime || level.restarted ||
       level.intermissiontime || level.intermissionQueued || OVA_EliminationMatchFinished())return qfalse;
    /* A started match cannot continue without opponents. Connecting roster
     * reservations still count; eliminated players are not missing players. */
    red=OVA_RosterCount(TEAM_RED,-1);blue=OVA_RosterCount(TEAM_BLUE,-1);
    if(red && blue)return qfalse;
    if(!level.ovaRulesMatchStarted && !level.ovaVisualRoundActive &&
       !level.ovaRoundCountdown && !level.ovaRoundResetAt &&
       !level.teamScores[TEAM_RED] && !level.teamScores[TEAM_BLUE])return qfalse;
    if(level.ovaQueueDirty && !level.ovaVisualRoundActive && !level.ovaRoundResetAt) {
        OVA_QueueRoundBoundary();
        red=OVA_RosterCount(TEAM_RED,-1);blue=OVA_RosterCount(TEAM_BLUE,-1);
        if(red && blue)return qfalse;
    }
    queued=OVA_QueueList(ids);
    /* Retain native boundary admission, FIFO and team locks. Never move a
     * spectator who has not queued or reshuffle the established team. */
    if(queued && OVA_MaxTeamSize()>0 &&
       ((!red && blue && !level.RedTeamLocked) ||
        (!blue && red && !level.BlueTeamLocked) ||
        (!red && !blue && queued>=2 && !level.RedTeamLocked && !level.BlueTeamLocked)))return qfalse;
    OVA_RoundSnapshotState(qfalse);
    G_LogPrintf("OVA_MATCH_ABORT: reason=missing_opponents round=%i score=%i:%i time=%i\n",
        level.roundNumber,level.teamScores[TEAM_RED],level.teamScores[TEAM_BLUE],level.time);
    OVA_ArchiveAborted("empty_rosters"); /* Append an incomplete receipt before resetting memory. */
    OVA_RosterMatchClock(qfalse);
    OVA_EndVisualRound();
    OVA_InitRankLive(); /* No result update, bank commit, award or Match MVP. */
    OVA_InitRoundMvp();OVA_InitMatchMvp();OVA_InitMatchRecording();
    OVA_InitBalanceWindow();OVA_InitMatchScore();OVA_InitRuleProfiles();
    level.ovaRoundResetAt=level.ovaRoundCue=0;
    level.ovaRoundCountdown=level.ovaReadyStart=level.ovaRoundThirtyWarned=qfalse;
    level.ovaLastManMask=0;level.ovaSuppressLastStanding=qfalse;
    level.ovaTeamSizeLock=0;trap_Cvar_Set("ova_matchTeamSize","0");
    /* Do not call InitTeamQueue: keep the sequence and every FIFO ticket. */
    level.ovaQueueAdmission=qfalse;level.ovaQueueDirty=qtrue;
    level.teamScores[TEAM_RED]=level.teamScores[TEAM_BLUE]=0;
    level.roundRedPlayers=level.roundBluePlayers=0;
    level.roundNumber=1;level.roundNumberStarted=0;level.roundRespawned=qfalse;
    level.roundStartTime=level.time;
    level.overtimeCount=0;
    level.warmupTime=-1;
    for(i=0;i<level.maxclients;i++) {
        gclient_t *cl=&level.clients[i];
        cl->ready=qfalse;cl->ps.stats[STAT_CLIENTS_READY]=0;
        cl->pers.ovaActiveMillis=cl->pers.ovaActiveSince=0;
        cl->pers.ovaActiveClock=qfalse;
    }
    trap_SetConfigstring(CS_WARMUP,"-1");
    trap_SetConfigstring(CS_SCORES1,"0");trap_SetConfigstring(CS_SCORES2,"0");
    trap_SendServerCommand(-1,"ova_matchabort");
    trap_SendServerCommand(-1,"print \"Match abandoned: no active opponents or eligible replacements. Unrated warmup at 0:0.\n\"");
    EnableWeapons();
    OVA_QueueRoundBoundary();
    SendEliminationMessageToAllClients();G_SendTeamPlayerCounts();
    return qtrue;
}
