/* Reuse native warmup configstring, ready mask and map_restart. Only connected
 * human Elimination participants vote; bots/spectators/queue are not voters.
 * Ready commits the native match reset; the shared Preround owns the single
 * start clock after players respawn, never before their match reset. */
static void OVA_RestartElimination(int phase) {
    trap_Cvar_Set("g_restarted", va("%d", phase));
    trap_SendConsoleCommand(EXEC_APPEND, "map_restart 0\n");
    level.restarted = qtrue;
}

qboolean G_AdminEliminationRestart(qboolean warmup) {
    int i;
    qboolean red = qfalse, blue = qfalse;
    if (g_gametype.integer != GT_ELIMINATION || level.restarted ||
        level.intermissiontime || level.intermissionQueued ||
        (level.ovaRulesMatchStarted && (level.ovaRulesRankEligible || g_ranked.integer)))
        return qfalse;
    if (level.ovaDuel.phase && !warmup) return qfalse;
    if (!warmup) {
        if (!level.warmupTime || g_ranked.integer) return qfalse;
        for (i = 0; i < level.maxclients; ++i) {
            const gclient_t *client = &level.clients[i];
            if (client->pers.connected != CON_CONNECTED) continue;
            if (client->sess.sessionTeam == TEAM_RED) red = qtrue;
            if (client->sess.sessionTeam == TEAM_BLUE) blue = qtrue;
        }
        if (!red || !blue) return qfalse;
    }
    OVA_RestartElimination(warmup ? OVA_RESTART_TO_WARMUP : OVA_RESTART_TO_MATCH);
    return qtrue;
}

static qboolean OVA_CheckMatchWarmup(void) {
    int i,players=0,ready=0,red=0,blue=0;
    gclient_t *cl;
    if(g_gametype.integer!=GT_ELIMINATION || !level.warmupTime || level.intermissiontime)return qfalse;
    if(level.restarted)return qtrue; /* Exactly one queued restart. */
    if(OVA_WarmupDuel())return qtrue;
    if(level.ovaQueueDirty)OVA_FinalizeRoundRoster();else OVA_QueueRoundBoundary();
    for(i=0;i<level.maxclients;i++) {
        cl=&level.clients[i];
        if(cl->pers.connected!=CON_CONNECTED ||
           (cl->sess.sessionTeam!=TEAM_RED && cl->sess.sessionTeam!=TEAM_BLUE))continue;
        if(cl->sess.sessionTeam==TEAM_RED)red++;else blue++;
        if(g_entities[i].r.svFlags&SVF_BOT)continue;
        players++;
        if(cl->ready)ready++;
    }
    if(!red || !blue || (g_startWhenReady.integer && (!players || ready*100<players*MAX(1,MIN(100,g_readyPercent.integer))))) {
        if(level.warmupTime!=-1) {
            level.warmupTime=-1;
            EnableWeapons(); /* Cancelled Ready countdown returns to playable warmup. */
            trap_SetConfigstring(CS_WARMUP,"-1");
            G_LogPrintf("OVA_READY_WAIT: participants=%i ready=%i\n",players,ready);
        }
        return qtrue;
    }
    if(level.warmupTime<0) {
        int seconds=g_warmup.integer;
        if(seconds<1)seconds=15;
        if(seconds>60)seconds=60;
        level.warmupTime=level.time+seconds*1000;
        level.ovaRoundCue=0;
        DisableWeapons();
        trap_SetConfigstring(CS_WARMUP,va("%i",level.warmupTime));
        trap_SendServerCommand(-1,"print \"Prepare your team\n\"" );
        G_LogPrintf("OVA_MATCH_PREPARE: participants=%i ready=%i start=%i end=%i\n",players,ready,level.time,level.warmupTime);
        return qtrue;
    }
    DisableWeapons();
    if(level.time>=level.warmupTime) {
        OVA_RestartElimination(OVA_RESTART_TO_MATCH);
        G_LogPrintf("OVA_READY_START: participants=%i ready=%i; reset before Preround\n",players,ready);
    }
    return qtrue;
}

qboolean CheckNextmapVote(void);
qboolean OVA_FinalReviewPending(void) {
    return g_gametype.integer == GT_ELIMINATION &&
        (level.ovaFinalRound || level.intermissionQueued || level.intermissiontime) &&
        (!level.intermissiontime || level.time - level.intermissiontime < OVA_MATCH_REVIEW_MS + level.ovaReplayReviewDelay);
}
static qboolean OVA_CheckMatchIntermission(void) {
    if (g_gametype.integer != GT_ELIMINATION || !level.intermissiontime) return qfalse;
    /* The finished match owns its review window before any next-map vote. */
    if (!OVA_FinalReviewPending() && !level.voteExecuteTime &&
        (!level.nextMapVoteManual || CheckNextmapVote())) ExitLevel();
    return qtrue;
}
