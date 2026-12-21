/* Elimination roster policy. Native bot creation, SetTeam and spawn remain the
 * authorities; this module owns only bounded admission ordering/boundaries. */
static void QueueJoinPlayer(gentity_t *ent,char *team);
static qboolean OVA_AutomaticTeamsLocked(void);
static char ovaLastQueueState[MAX_STRING_CHARS];
qboolean OVA_FreeJoinWarmup(void) {
    return g_gametype.integer==GT_ELIMINATION && level.warmupTime!=0 &&
        !level.intermissiontime && !level.ovaVisualRoundActive;
}
static qboolean OVA_IsQueued(const gclient_t *cl) {
    return cl->pers.connected==CON_CONNECTED && cl->sess.sessionTeam==TEAM_SPECTATOR &&
        (cl->sess.spectatorGroup==SPECTATORGROUP_QUEUED ||
         cl->sess.spectatorGroup==SPECTATORGROUP_QUEUED_RED ||
         cl->sess.spectatorGroup==SPECTATORGROUP_QUEUED_BLUE);
}
int OVA_MaxTeamSize(void) {
    int cap=g_maxTeamSize.integer;
    if(cap<1)cap=1;if(cap>8)cap=8;
    if(g_maxGameClients.integer>0 && cap>g_maxGameClients.integer/2)cap=g_maxGameClients.integer/2;
    if(level.ovaTeamSizeLock && cap>level.ovaTeamSizeLock)cap=level.ovaTeamSizeLock;
    return cap;
}
static int OVA_RosterCount(int team,int skip) {
    int i,count=0;
    for(i=0;i<level.maxclients;i++)if(i!=skip && level.clients[i].pers.connected!=CON_DISCONNECTED &&
        level.clients[i].sess.sessionTeam==team)count++;
    return count;
}
static qboolean OVA_QueueBefore(int a,int b) {
    const gclient_t *left=&level.clients[a],*right=&level.clients[b];
    if(left->pers.ovaQueueOrder!=right->pers.ovaQueueOrder)
        return left->pers.ovaQueueOrder<right->pers.ovaQueueOrder;
    if(left->sess.spectatorNum!=right->sess.spectatorNum)
        return left->sess.spectatorNum>right->sess.spectatorNum;
    return a<b;
}
static int OVA_QueueList(int ids[MAX_CLIENTS]) {
    int i,j,n=0;
    for(i=0;i<level.maxclients;i++)if(OVA_IsQueued(&level.clients[i])) {
        j=n;while(j && OVA_QueueBefore(i,ids[j-1])){ids[j]=ids[j-1];j--;}
        ids[j]=i;n++;
    }
    return n;
}
int OVA_QueuePlayers(int ids[MAX_CLIENTS]) {
    return g_gametype.integer==GT_ELIMINATION ? OVA_QueueList(ids) : 0;
}
void OVA_SendQueueState(int target) {
    char command[MAX_STRING_CHARS],pair[32];
    int ids[MAX_CLIENTS],n,i;
    if(g_gametype.integer!=GT_ELIMINATION)return;
    n=OVA_QueueList(ids);
    Com_sprintf(command,sizeof(command),"ova_queue %i %i",OVA_MaxTeamSize(),n);
    for(i=0;i<n;i++) {Com_sprintf(pair,sizeof(pair)," %i",ids[i]);Q_strcat(command,sizeof(command),pair);}
    if(target==-1 && !strcmp(command,ovaLastQueueState))return;
    if(target==-1)Q_strncpyz(ovaLastQueueState,command,sizeof(ovaLastQueueState));
    trap_SendServerCommand(target,command);
}
void OVA_InitTeamQueue(void) {
    ovaLastQueueState[0]=0;level.ovaQueueAdmission=qfalse;level.ovaQueueDirty=qtrue;
    level.ovaQueueNext=level.ovaTeamSizeLock=0;
    trap_Cvar_Set("ova_matchTeamSize","0");
}
void OVA_RosterMatchClock(qboolean active) {
    int i;if(g_gametype.integer!=GT_ELIMINATION)return;
    for(i=0;i<level.maxclients;i++) {
        gclient_t *cl=&level.clients[i];
        if(cl->pers.ovaActiveClock) {
            cl->pers.ovaActiveMillis+=MAX(0,level.time-cl->pers.ovaActiveSince);
            cl->pers.ovaActiveClock=qfalse;
        }
        if(active && cl->pers.connected==CON_CONNECTED &&
           (cl->sess.sessionTeam==TEAM_RED || cl->sess.sessionTeam==TEAM_BLUE)) {
            cl->pers.ovaActiveSince=level.time;cl->pers.ovaActiveClock=qtrue;
        }
    }
}
void OVA_UpdateQueueMembership(gentity_t *ent,team_t oldTeam) {
    gclient_t *cl=ent->client;
    int ids[MAX_CLIENTS],i,n,next;
    if(g_gametype.integer!=GT_ELIMINATION)return;
    level.ovaQueueDirty=qtrue;
    OVA_RankRosterChanged(ent);
    if(oldTeam!=cl->sess.sessionTeam || cl->pers.connected==CON_DISCONNECTED) {
        if(cl->pers.ovaActiveClock) {
            cl->pers.ovaActiveMillis+=MAX(0,level.time-cl->pers.ovaActiveSince);
            cl->pers.ovaActiveClock=qfalse;
        }
    }
    if(level.ovaVisualRoundActive && !level.ovaRoundResetAt && !level.intermissiontime && !level.warmupTime && cl->pers.connected==CON_CONNECTED && (cl->sess.sessionTeam==TEAM_RED || cl->sess.sessionTeam==TEAM_BLUE) && !cl->pers.ovaActiveClock) {
        cl->pers.ovaActiveSince=level.time;cl->pers.ovaActiveClock=qtrue;
    }
    if(OVA_IsQueued(cl)) {
        if(!cl->pers.ovaQueueOrder) {
            /* Rare counter renormalization preserves relative FIFO order. */
            if(level.ovaQueueNext>=0x7ffffff0) {
                n=OVA_QueueList(ids);
                next=0;
                for(i=0;i<n;i++)if(ids[i]!=ent-g_entities)level.clients[ids[i]].pers.ovaQueueOrder=++next;
                level.ovaQueueNext=next;
            }
            cl->pers.ovaQueueOrder=++level.ovaQueueNext;
            cl->pers.queueJoinTime=level.time;
        }
    } else cl->pers.ovaQueueOrder=0;
    OVA_SendQueueState(-1);
    OVA_ArchiveQueueChanged(ent);
}
void OVA_TeamQueuePolicy(gentity_t *ent,int *team,spectatorState_t *state,spectatorGroup_t *group,qboolean force) {
    int id=ent-g_entities;
    qboolean boundary;
    if(g_gametype.integer!=GT_ELIMINATION || *team==TEAM_SPECTATOR)return;
    if(*team==ent->client->sess.sessionTeam)return;
    boundary=!level.ovaVisualRoundActive && !level.ovaRoundResetAt && !level.intermissiontime &&
        (level.ovaRoundCountdown || !level.roundRespawned);
    /* A requested active-team switch outside the window keeps the player in
     * place; it must not turn a living player into an automatic queued spec. */
    if(ent->client->sess.sessionTeam==TEAM_RED || ent->client->sess.sessionTeam==TEAM_BLUE) {
        if((boundary || OVA_FreeJoinWarmup()) && (*team==TEAM_RED || *team==TEAM_BLUE) && OVA_RosterCount(*team,id)<OVA_MaxTeamSize())return;
        *team=ent->client->sess.sessionTeam;return;
    }
    if((*team==TEAM_RED || *team==TEAM_BLUE) && OVA_RosterCount(*team,id)<OVA_MaxTeamSize() &&
        (OVA_FreeJoinWarmup() || (boundary && (force || (ent->r.svFlags&SVF_BOT)))))return;
    *team=TEAM_SPECTATOR;*state=SPECTATOR_FREE;*group=SPECTATORGROUP_QUEUED;
}
void OVA_CheckConnectedTeam(gentity_t *ent,qboolean isBot,qboolean firstTime) {
    gclient_t *cl=ent->client;
    int team=cl->sess.sessionTeam;
    if(g_gametype.integer!=GT_ELIMINATION || (team!=TEAM_RED && team!=TEAM_BLUE))return;
    if(!isBot && firstTime && OVA_FreeJoinWarmup()) {
        /* Native PickTeam counts only begun clients. Reserve a side also for
         * connecting clients so simultaneous warmup arrivals do not all choose
         * the same empty side. Never move a restored session or a chosen bot. */
        team=OVA_RosterCount(TEAM_RED,ent-g_entities)<=OVA_RosterCount(TEAM_BLUE,ent-g_entities)?TEAM_RED:TEAM_BLUE;
        if(cl->pers.localClient) {
            char selected[16];
            trap_Cvar_VariableStringBuffer("ui_ovaLocalHostTeam",selected,sizeof(selected));
            trap_Cvar_Set("ui_ovaLocalHostTeam","");
            if(!Q_stricmp(selected,"red"))team=TEAM_RED;
            else if(!Q_stricmp(selected,"blue"))team=TEAM_BLUE;
        }
        cl->sess.sessionTeam=team;
    }
    if((!isBot && firstTime && !OVA_FreeJoinWarmup()) || level.ovaVisualRoundActive || level.ovaRoundResetAt ||
        OVA_RosterCount(team,ent-g_entities)>=OVA_MaxTeamSize()) {
        cl->sess.sessionTeam=TEAM_SPECTATOR;cl->sess.spectatorState=SPECTATOR_FREE;
        cl->sess.spectatorGroup=SPECTATORGROUP_QUEUED;
    }
}
void OVA_LockMatchTeamSize(void) {
    int size;
    if(g_gametype.integer!=GT_ELIMINATION || level.ovaTeamSizeLock ||
        (level.teamScores[TEAM_RED]<5 && level.teamScores[TEAM_BLUE]<5))return;
    /* This late-match replacement lock is an 8v8 rule.  A one-sided
     * last-round roster (for example 3v8 or 7v8) must never promote its
     * larger side into a match-wide target. Score and win-by-two rules are
     * evaluated independently by ova_runtime119_match_score.inc. */
    if(level.roundRedPlayers!=8 || level.roundBluePlayers!=8 || OVA_MaxTeamSize()<8)return;
    size=8;
    level.ovaTeamSizeLock=size;
    trap_Cvar_Set("ova_matchTeamSize",va("%i",size));
    G_LogPrintf("OVA_TEAM_SIZE_LOCK: %i at score %i:%i\n",size,level.teamScores[TEAM_RED],level.teamScores[TEAM_BLUE]);
}
static gentity_t *OVA_ShortestPlaying(int team) {
    gentity_t *best=NULL;int i,elapsed,bestTime=0x7fffffff,newest=-1;
    for(i=0;i<level.maxclients;i++)if(level.clients[i].pers.connected==CON_CONNECTED && level.clients[i].sess.sessionTeam==team) {
        gclient_t *cl=&level.clients[i];
        elapsed=cl->pers.ovaActiveMillis;
        if(cl->pers.ovaActiveClock)elapsed+=MAX(0,level.time-cl->pers.ovaActiveSince);
        /* Shortest server presence first; tied arrival uses least accumulated
         * team play, then stable slot order. Spectator time never contributes. */
        if(!best || cl->pers.enterTime>newest || (cl->pers.enterTime==newest && elapsed<bestTime)) {
            best=&g_entities[i];newest=cl->pers.enterTime;bestTime=elapsed;
        }
    }
    return best;
}
static void OVA_MoveBetweenRounds(gentity_t *ent,char *team) {
    int oldTeam=ent->client->sess.sessionTeam,oldType=ent->client->ps.pm_type;
    /* Native SetTeam normally calls player_die for an active-team change.
     * Administrative boundary correction must not award suicide/death stats.
     * Its existing PM_DEAD early return suppresses that callback; ClientBegin
     * then performs the normal full spawn/spectator initialization. */
    if(oldTeam==TEAM_RED || oldTeam==TEAM_BLUE)ent->client->ps.pm_type=PM_DEAD;
    SetTeam_Force(ent,team,NULL,qtrue);
    if(ent->client->sess.sessionTeam==oldTeam)ent->client->ps.pm_type=oldType;
}
void OVA_QueueRoundBoundary(void) {
    int cap,red,blue,ids[MAX_CLIENTS],n,team;
    if(g_gametype.integer!=GT_ELIMINATION || level.ovaVisualRoundActive || level.ovaRoundResetAt || level.intermissiontime || (!OVA_FreeJoinWarmup() && !level.ovaRoundCountdown && level.roundRespawned))return;
    cap=OVA_MaxTeamSize();level.ovaQueueAdmission=qtrue;
    red=OVA_RosterCount(TEAM_RED,-1);blue=OVA_RosterCount(TEAM_BLUE,-1);
    /* In warmup a single queue entry may enter the map. The paired expansion
     * policy remains unchanged for an actual match admission boundary. */
    if(OVA_FreeJoinWarmup()) {
        while((n=OVA_QueueList(ids))>0) {
            team=red<=blue?TEAM_RED:TEAM_BLUE;
            if((team==TEAM_RED?level.RedTeamLocked:level.BlueTeamLocked) || OVA_RosterCount(team,-1)>=cap)break;
            QueueJoinPlayer(&g_entities[ids[0]],team==TEAM_RED?"r":"b");
            if(level.clients[ids[0]].sess.sessionTeam!=team)break;
            red=OVA_RosterCount(TEAM_RED,-1);blue=OVA_RosterCount(TEAM_BLUE,-1);
        }
        level.ovaQueueAdmission=qfalse;level.ovaQueueDirty=qfalse;OVA_SendQueueState(-1);
        return;
    }
    /* Single replacements first, strictly oldest queue member regardless of
     * a preferred side; red/blue commands cannot create a separate priority. */
    while(red!=blue && (n=OVA_QueueList(ids))>0) {
        team=red<blue?TEAM_RED:TEAM_BLUE;
        if(OVA_RosterCount(team,-1)>=cap || (team==TEAM_RED?level.RedTeamLocked:level.BlueTeamLocked))break;
        QueueJoinPlayer(&g_entities[ids[0]],team==TEAM_RED?"r":"b");
        if(level.clients[ids[0]].sess.sessionTeam!=team)break;
        red=OVA_RosterCount(TEAM_RED,-1);blue=OVA_RosterCount(TEAM_BLUE,-1);
    }
    /* Expand equally and only as a pair. Each native setter is checked; a
     * failed second join rolls the first back to its original queue ticket. */
    while(red==blue && red<cap && !level.RedTeamLocked && !level.BlueTeamLocked && (n=OVA_QueueList(ids))>=2) {
        int order=level.clients[ids[0]].pers.ovaQueueOrder;
        QueueJoinPlayer(&g_entities[ids[0]],"r");
        if(level.clients[ids[0]].sess.sessionTeam!=TEAM_RED)break;
        QueueJoinPlayer(&g_entities[ids[1]],"b");
        if(level.clients[ids[1]].sess.sessionTeam!=TEAM_BLUE) {
            OVA_MoveBetweenRounds(&g_entities[ids[0]],"queue");
            level.clients[ids[0]].pers.ovaQueueOrder=order;break;
        }
        red=OVA_RosterCount(TEAM_RED,-1);blue=OVA_RosterCount(TEAM_BLUE,-1);
    }
    level.ovaQueueAdmission=qfalse;level.ovaQueueDirty=qfalse;OVA_SendQueueState(-1);
}
/* Shared roster correction: immediate warmup transfers, then final Preround
 * numerical equality after FIFO admission. Never restart the countdown. */
void OVA_FinalizeRoundRoster(void) {
    int team,cap,red,blue;
    gentity_t *player;
    qboolean warmup=OVA_FreeJoinWarmup();
    if((!level.ovaRoundCountdown && !warmup) || level.ovaRoundResetAt || level.ovaVisualRoundActive || level.intermissiontime)return;
    /* Do not rebalance a partially admitted Create Game roster. */
    if(warmup && OVA_BotAdmissionPending())return;
    OVA_QueueRoundBoundary();
    /* Admissions fill vacancies. Existing players stay on their side after the latch. */
    if (OVA_AutomaticTeamsLocked()) return;
    cap=OVA_MaxTeamSize();
    for(team=TEAM_RED;team<=TEAM_BLUE;team++)while(OVA_RosterCount(team,-1)>cap) {
        player=OVA_ShortestPlaying(team);if(!player)break;
        OVA_MoveBetweenRounds(player,"spectator");
        if(player->client->sess.sessionTeam==team)break;
    }
    red=OVA_RosterCount(TEAM_RED,-1);blue=OVA_RosterCount(TEAM_BLUE,-1);
    while(g_teamBalance.integer && red!=blue) {
        int other=red>blue?TEAM_BLUE:TEAM_RED;
        team=red>blue?TEAM_RED:TEAM_BLUE;player=OVA_ShortestPlaying(team);if(!player)break;
        if(abs(red-blue)>=2 && OVA_RosterCount(other,-1)<cap &&
           !(other==TEAM_RED?level.RedTeamLocked:level.BlueTeamLocked)) {
            qboolean admission=level.ovaQueueAdmission;level.ovaQueueAdmission=qtrue;
            OVA_MoveBetweenRounds(player,other==TEAM_RED?"red":"blue");
            level.ovaQueueAdmission=admission;
        } else {
            /* An odd warmup roster can grow when the next player arrives.
             * The final Preround tick removes any remaining one-player excess. */
            if(warmup)break;
            OVA_MoveBetweenRounds(player,"spectator");
        }
        if(player->client->sess.sessionTeam==team)break;
        red=OVA_RosterCount(TEAM_RED,-1);blue=OVA_RosterCount(TEAM_BLUE,-1);
    }
    level.ovaQueueDirty=qfalse;OVA_SendQueueState(-1);
}

void OVA_PlayerConnected(gentity_t *ent) {
    if(g_gametype.integer!=GT_ELIMINATION)return;
    OVA_UpdateQueueMembership(ent,ent->client->sess.sessionTeam);
    OVA_SendQueueState(ent-g_entities);
}
void OVA_PlayerDisconnected(gentity_t *ent) {
    if(g_gametype.integer!=GT_ELIMINATION)return;
    OVA_UpdateQueueMembership(ent,ent->client->sess.sessionTeam);
}

void OVA_QueueRuleChanged(const char *name) {
    if(!strcmp(name,"g_maxTeamSize") || !strcmp(name,"g_maxGameClients") || !strcmp(name,"g_teamBalance")) {
        level.ovaQueueDirty=qtrue;
    }
}
