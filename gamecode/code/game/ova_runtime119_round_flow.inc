#define OVA_PREROUND_LIMITS_ONLY
#include "ova_runtime119_preround_values.h"
#undef OVA_PREROUND_LIMITS_ONLY
/* Elimination aftermath and countdown use authoritative server time. A vote
 * changes the next countdown only; a countdown already started keeps its time. */
qboolean OVA_PreRoundShooting(void) {
    return g_gametype.integer==GT_ELIMINATION && g_preroundShooting.integer==1 &&
        !level.ovaVisualRoundActive && !level.ovaRoundResetAt && !level.intermissiontime &&
        level.ovaRoundCountdown && !level.warmupTime &&
        level.roundStartTime>level.time;
}
static void OVA_RoundSnapshotState(qboolean active) {
    int i;
    for(i=0;i<level.maxclients;i++) {
        if(active) {
            level.clients[i].accurateCount=0;
            level.clients[i].ps.stats[STAT_EXTFLAGS]|=EXTFL_OVA_ROUND_ACTIVE;
        } else level.clients[i].ps.stats[STAT_EXTFLAGS]&=~EXTFL_OVA_ROUND_ACTIVE;
    }
}
static int OVA_PreRoundMillis(void) {
    return OVA_ClampCountdownMillis(g_elimination_activewarmup.value);
}
static void OVA_PrepareRoundPlayers(void) {
    int duration=OVA_PreRoundMillis();
    level.ovaReadyStart=qfalse;
    /* Permit all actual ClientSpawn calls, then start the clock after respawn. */
    level.roundStartTime=level.time;
    AssignElimRoundWeapons();
    RespawnAllElim();
    level.roundStartTime=level.time+duration;
    level.roundRespawned=qtrue;
    level.ovaRoundCountdown=qtrue;
    OVA_StartOvertimeBanner();
    OVA_QueueRoundBoundary();
    level.ovaRoundCue = 0;
    level.ovaPreroundFirstNumber = MIN(3, (duration - OVA_PREPARE_GAP_MS -
        OVA_PREPARE_CLIP_MS - OVA_ROUND_CUE_GAP_MS) / 1000);
    level.ovaPreroundPrepareAt = level.time + OVA_PREPARE_GAP_MS;
    DisableWeapons();
    SendEliminationMessageToAllClients();
    trap_SendServerCommand(-1, va("ova_roundcue 7 %i %i",
        level.roundStartTime, level.ovaPreroundFirstNumber));
    G_SendTeamPlayerCounts();
    G_LogPrintf("OVA_PREROUND: round=%i start=%i fight=%i duration=%i\n",level.roundNumber,level.time,level.roundStartTime,duration);
}
void OVA_RoundStarted(void) {
    int i;
    /* Keep visible preparation flights, but never carry their damage into Fight.
     * Use the authoritative boundary, not delag/bounce-adjusted trajectory time.
     * Missiles created after this boundary retain their normal damage. */
    if(g_gametype.integer==GT_ELIMINATION)for(i=level.maxclients;i<level.num_entities;i++) {
        gentity_t *ent=&g_entities[i];
        if(ent->inuse && ent->s.eType==ET_MISSILE) {
            ent->damage=0;ent->splashDamage=0;
        }
    }
    OVA_RosterMatchClock(qtrue);
    OVA_StartRuleMatch();
    OVA_MvpRoundStarted();
    OVA_RankRoundStarted();
    if(g_gametype.integer!=GT_ELIMINATION)return;
    level.ovaRoundCountdown=qfalse;
    OVA_RoundSnapshotState(qtrue);
    level.ovaLastManMask=0;level.ovaRoundThirtyWarned=qfalse;
    trap_SendServerCommand(-1, va("ova_roundcue 0 %i %i", level.roundStartTime, level.time));
    OVA_RecordReplayCue(0);
}
static void OVA_QueueRoundEnd(void) {
    if(level.ovaRoundResetAt)return;
    OVA_RoundSnapshotState(qfalse);
    OVA_RosterMatchClock(qfalse);
    OVA_LockMatchTeamSize();
    OVA_UpdateMatchScore();
    OVA_RankRoundFinished();
    OVA_AutomaticBalanceAnalysis();
    OVA_BalanceAftermathMillis(); /* Keep the existing pending-pair reservation. */
    level.ovaFinalRound = OVA_EliminationMatchFinished();
    if(level.ovaFinalRound)OVA_AnnounceMatchEnd();
    level.ovaRoundResetAt = level.time + 2000 + (level.ovaFinalRound ? 0 : OVA_ROUND_MVP_MS);
    OVA_FinishRoundMvp();
    if(OVA_RoundWinnerFromScores()==TEAM_NONE)
        trap_SendServerCommand(-1,va("ova_roundcue 8 %i %i",level.ovaVisualRoundId,level.ovaRoundResetAt));
    level.ovaRoundCountdown=qfalse;
}
#include "ova_beta092_empty_match.inc"
static void OVA_CheckThirtySecondWarning(void) {
    int remaining;
    if(g_gametype.integer!=GT_ELIMINATION || level.warmupTime || level.timeout ||
       level.intermissiontime || level.ovaRoundCountdown || level.ovaRoundResetAt ||
       !level.ovaVisualRoundActive || level.roundNumber!=level.roundNumberStarted ||
       level.ovaRoundThirtyWarned || g_elimination_roundtime.integer<30)return;
    remaining=level.roundStartTime+g_elimination_roundtime.integer*1000-level.time;
    if(remaining<=0 || remaining>30000)return;
    level.ovaRoundThirtyWarned=qtrue;
    /* Do not play a stale warning after an unusually long server stall. */
    if(remaining<25000)return;
    trap_SendServerCommand(-1,va("ova_roundcue 9 %i %i",level.ovaVisualRoundId,
        level.roundStartTime+g_elimination_roundtime.integer*1000));
}
static qboolean OVA_CheckRoundTransition(void) {
    int seconds;
    if(g_gametype.integer!=GT_ELIMINATION)return qfalse;
    if(OVA_AbortEmptyMatch())return qtrue;
    OVA_CheckMatchCues();
    OVA_CheckThirtySecondWarning();
    OVA_AutomaticBalanceAnalysis();
    if(level.ovaQueueDirty && !level.ovaRoundCountdown && !level.ovaRoundResetAt && !level.ovaVisualRoundActive && !level.roundRespawned) {
        if(OVA_FreeJoinWarmup())OVA_FinalizeRoundRoster();else OVA_QueueRoundBoundary();
    }
    if(level.intermissiontime) {
        level.ovaRoundResetAt=0; level.ovaRoundCountdown=qfalse;
        return qfalse;
    }
    if(level.ovaRoundResetAt) {
        OVA_UpdateRoundMvp();
        if(level.time<level.ovaRoundResetAt)return qtrue;
        level.ovaRoundResetAt=0;
        OVA_EndVisualRound();
        if(OVA_EliminationMatchFinished())return qtrue;
        OVA_ApplyRoundBalance();
        OVA_PrepareRoundPlayers();
        return qtrue;
    }
    if(OVA_EliminationMatchFinished())return qtrue;
    if(level.ovaRoundCountdown) {
        if(level.ovaQueueDirty) {OVA_QueueRoundBoundary();DisableWeapons();}
        if(level.warmupTime) {
            level.ovaRoundCountdown=qfalse;
            return qfalse;
        }
        if(level.time>=level.roundStartTime) {
            OVA_FinalizeRoundRoster();
            if(!TeamCount(-1,TEAM_RED,qtrue) || !TeamCount(-1,TEAM_BLUE,qtrue)) {
                level.ovaRoundCountdown=qfalse;return qfalse;
            }
            level.ovaRoundCountdown=qfalse;
            /* Players already spawned and positioned during preparation. */
            StartEliminationRound();
            return qtrue;
        }
        if (level.ovaPreroundPrepareAt && level.time >= level.ovaPreroundPrepareAt) {
            level.ovaPreroundPrepareAt = 0;
            if (level.roundStartTime - level.time >= level.ovaPreroundFirstNumber * 1000 +
                OVA_PREPARE_CLIP_MS + OVA_ROUND_CUE_GAP_MS) {
                trap_SendServerCommand(-1, va("ova_roundcue 10 %i %i", level.roundStartTime, level.time));
                OVA_RecordReplayCue(10);
            }
        }
        seconds = (level.roundStartTime - level.time + 999) / 1000;
        if (seconds > 0 && seconds <= level.ovaPreroundFirstNumber && seconds != level.ovaRoundCue) {
            level.ovaRoundCue = seconds;
            if(seconds==1)DisableWeapons();
            trap_SendServerCommand(-1, va("ova_roundcue %i %i %i", seconds, level.roundStartTime, level.time));
            OVA_RecordReplayCue(seconds);
        }
        return qtrue;
    }
    /* First match round gets the same countdown from a complete respawn. */
    if(!level.warmupTime && level.roundNumber>level.roundNumberStarted &&
       TeamCount(-1,TEAM_RED,qtrue)>0 && TeamCount(-1,TEAM_BLUE,qtrue)>0) {
        OVA_PrepareRoundPlayers();
        return qtrue;
    }
    return qfalse;
}
void OVA_CheckLastMan(team_t team) {
    int initial,count,i;
    unsigned int bit;
    if(g_gametype.integer!=GT_ELIMINATION || !level.ovaVisualRoundActive ||
       level.warmupTime || level.intermissiontime || level.ovaRoundCountdown ||
       level.ovaSuppressLastStanding || level.time<level.roundStartTime ||
       level.ovaRoundResetAt || level.roundNumber!=level.roundNumberStarted ||
       (team!=TEAM_RED && team!=TEAM_BLUE))return;
    initial=team==TEAM_RED?level.roundRedPlayers:level.roundBluePlayers;
    if(initial<2)return;
    bit=1u<<team;
    if(level.ovaLastManMask&bit)return;
    count=TeamLivingCount(-1,team);
    if(count!=1)return;
    for(i=0;i<level.maxclients;i++) {
        gclient_t *client=&level.clients[i];
        if(client->pers.connected==CON_CONNECTED && client->sess.sessionTeam==team &&
           client->ps.stats[STAT_HEALTH]>0 && !client->isEliminated) {
            level.ovaLastManMask|=bit;
            /* Team receives one authoritative cue, including dead teammates. */
            {int listener;
            for(listener=0;listener<level.maxclients;listener++)
                if(level.clients[listener].pers.connected==CON_CONNECTED && level.clients[listener].sess.sessionTeam==team)
                    trap_SendServerCommand(listener,va("ova_roundcue 5 %i %i %i",level.roundNumber,team,level.time));
            }
            return;
        }
    }
}
