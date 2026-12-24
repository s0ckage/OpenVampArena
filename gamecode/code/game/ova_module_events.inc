/* Synchronous, ordered fan-out at existing simulation boundaries. No queue,
 * heap, dynamic registration or callbacks into the simulation from workers.
 * Stats freeze before rank calculation, balance consumes the resulting
 * snapshot, presentation follows settlement. Disk completions are polled
 * on the game thread and never advance the match clock themselves. */
static void OVA_Dispatch(ovaModuleEvent_t event) {
    switch(event) {
    case OVA_MAP_INIT:
        OVA_LoadModules();
        OVA_InitTeamQueue();
        OVA_InitRoundMvp();
        OVA_InitBalanceWindow();
        OVA_InitMatchScore();
        OVA_InitRankLive();
        OVA_InitAwardStatistics();
        OVA_InitMatchMvp();
        OVA_InitMatchRecording();
        OVA_InitRuleProfiles();
        break;
    case OVA_MAP_READY:
        OVA_LoadLayouts();
        OVA_RankPrepareIndex();
        /* An already prepared ID is available immediately on map restart. */
        ovaArchiveMatch=trap_OVA_ArchiveReserve();
        break;
    case OVA_ROUND_OPEN:
        OVA_RosterMatchClock(qtrue);
        OVA_StartRuleMatch();
        OVA_MvpRoundStarted();
        OVA_RankRoundStarted();
        break;
    case OVA_ROUND_SETTLE:
        OVA_RosterMatchClock(qfalse);
        OVA_LockMatchTeamSize();
        OVA_UpdateMatchScore();
        OVA_RankRoundFinished();
        OVA_AutomaticBalanceAnalysis();
        OVA_BalanceAftermathMillis(); /* Keep the existing pending-pair reservation. */
        break;
    case OVA_MATCH_SETTLE:
        OVA_EndVisualRound();
        OVA_FinishMatchMvp();
        OVA_RankMatchFinished();
        if (g_gametype.integer == GT_RACE) OVA_ArchiveComplete(qfalse, 0);
        OVA_SendRankSummary(-1);
        break;
    case OVA_CLOCK_ADVANCED:
        if(g_gametype.integer==GT_ELIMINATION && OVA_ENABLED(OVA_MOD_RANKING))OVA_RankPollCommit();
        G_AdminExpireMutes();
        break;
    case OVA_VOTE_DEADLINES:
        CheckVote();
        CheckTeamVote(TEAM_RED);
        CheckTeamVote(TEAM_BLUE);
        break;
    case OVA_RACE_ACTIVE:
        if (!ovaRaceArchiveStartAttempted && ovaArchiveMatch &&
            !level.intermissiontime && level.numPlayingClients > 0)
            OVA_ArchiveStart();
        OVA_RaceBoardFrame();
        break;
    }
}
