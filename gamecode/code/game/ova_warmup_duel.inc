/* Elimination practice stays in warmup. Never start a match clock, publish a
 * ranked result, or reuse a slot after its connection has changed. */
static qboolean OVA_DuelPresent(int index) {
    int n=level.ovaDuel.slot[index];
    return n>=0 && n<level.maxclients && level.clients[n].pers.connected==CON_CONNECTED &&
        level.clients[n].pers.ovaClientInstanceSerial==level.ovaDuel.serial[index];
}
static void OVA_DuelName(int index,char *out,int size) {
    const char *p=level.clients[level.ovaDuel.slot[index]].pers.ovaPlainName;
    int i=0,cells=0;
    while(*p && cells<14) {
        const char *start=p;
        unsigned int c=OVA_TextScalar(&p);
        if(c<32 || c=='"' || c=='\\' || c=='^' || c==';')continue;
        if(i+(p-start)>=size)break;
        while(start<p)out[i++]=*start++;
        cells++;
    }
    out[i]=0;
    if(!i)Q_strncpyz(out,"Player",size);
}
static void OVA_DuelMessage(const char *title) {
    char a[48],b[48],waiting[48];
    OVA_DuelName(0,a,sizeof(a));OVA_DuelName(1,b,sizeof(b));OVA_DuelName(2,waiting,sizeof(waiting));
    trap_SendServerCommand(-1,va("cp \"^31v1 WARMUP ^7| %s\n^1%s ^7vs ^4%s\n^7Next up: ^3%s\"",title,a,b,waiting));
}
static void OVA_DuelStop(void) {
    int n=level.ovaDuel.slot[2];
    level.ovaDuel.phase=OVA_DUEL_OFF;
    if(OVA_DuelPresent(2) && level.clients[n].sess.sessionTeam==TEAM_SPECTATOR) {
        OVA_MoveBetweenRounds(&g_entities[n],OVA_RosterCount(TEAM_RED,-1)<=OVA_RosterCount(TEAM_BLUE,-1)?"red":"blue");
    }
    level.ovaQueueDirty=qtrue;
    EnableWeapons();
    G_PublishVoteFlags();
    trap_SendServerCommand(-1,"cp \"^3NORMAL WARMUP\n^7Ready up to start the match\"");
    G_LogPrintf("OVA_DUEL: normal warmup\n");
}
void OVA_NormalWarmupVote(void) {
    if(level.ovaDuel.phase && level.warmupTime<0 && level.ovaDuel.voteEpoch==level.ovaDuel.epoch &&
       OVA_DuelPresent(0) && OVA_DuelPresent(1) && OVA_DuelPresent(2)) {
        level.ovaDuel.disabled=qtrue;
        OVA_DuelStop();
    }
}
static void OVA_DuelPrepare(void) {
    int i;
    level.ovaDuel.phase=OVA_DUEL_PREPARE;
    for(i=0;i<3;i++)level.clients[level.ovaDuel.slot[i]].ready=qfalse;
    SendReadymask(-1);
    level.roundStartTime=level.time;
    AssignElimRoundWeapons();
    RespawnAllElim();
    DisableWeapons();
    level.ovaDuel.until=level.time+OVA_PreRoundMillis();
    level.ovaDuel.lastCue=-1;
    OVA_DuelMessage("Winner stays");
    G_LogPrintf("OVA_DUEL: red=%i blue=%i next=%i\n",level.ovaDuel.slot[0],level.ovaDuel.slot[1],level.ovaDuel.slot[2]);
}
static qboolean OVA_DuelSeatPlayers(void) {
    int i,n;
    /* Vacate the bench first. Normal forced transfers run ClientBegin and
     * maintain player/team configstrings without recording a suicide. */
    for(i=2;i>=0;i--) {
        n=level.ovaDuel.slot[i];
        if(level.clients[n].sess.sessionTeam!=(i==2?TEAM_SPECTATOR:(i?TEAM_BLUE:TEAM_RED)))
            OVA_MoveBetweenRounds(&g_entities[n],i==2?"spectator":(i?"blue":"red"));
    }
    for(i=0;i<3;i++)if(!OVA_DuelPresent(i) ||
        level.clients[level.ovaDuel.slot[i]].sess.sessionTeam!=(i==2?TEAM_SPECTATOR:(i?TEAM_BLUE:TEAM_RED)))return qfalse;
    return qtrue;
}
static void OVA_DuelNext(void) {
    int i=level.ovaDuel.loser;
    if(i>=0) {
        int n=level.ovaDuel.slot[i];
        unsigned int serial=level.ovaDuel.serial[i];
        level.ovaDuel.slot[i]=level.ovaDuel.slot[2];level.ovaDuel.serial[i]=level.ovaDuel.serial[2];
        level.ovaDuel.slot[2]=n;level.ovaDuel.serial[2]=serial;
        if(!OVA_DuelSeatPlayers()){level.ovaDuel.disabled=qtrue;OVA_DuelStop();return;}
    }
    OVA_DuelPrepare();
}
static void OVA_DuelFight(void) {
    int i;
    /* Rockets fired before the duel must not carry damage into the fight. */
    for(i=level.maxclients;i<level.num_entities;i++) {
        gentity_t *ent=&g_entities[i];
        if(ent->inuse && ent->s.eType==ET_MISSILE)ent->damage=ent->splashDamage=0;
    }
    level.ovaDuel.phase=OVA_DUEL_LIVE;
    level.ovaDuel.until=g_elimination_roundtime.integer>0?level.time+1000*g_elimination_roundtime.integer:0;
    EnableWeapons();
    trap_SendServerCommand(-1,"cp \"^31v1 WARMUP ^7| FIGHT!\"");
}
static void OVA_DuelScore(void) {
    int red=TeamLivingCount(-1,TEAM_RED),blue=TeamLivingCount(-1,TEAM_BLUE);
    int loser;
    char winner[48],next[48];
    if(red && blue) {
        if(!level.ovaDuel.until || level.time<level.ovaDuel.until)return;
        red=TeamHealthCount(-1,TEAM_RED);blue=TeamHealthCount(-1,TEAM_BLUE);
    }
    loser=red==blue?-1:(red<blue?0:1);
    level.ovaDuel.loser=loser;
    level.ovaDuel.phase=OVA_DUEL_RESULT;
    level.ovaDuel.until=level.time+2200;
    DisableWeapons();
    G_LogPrintf("OVA_DUEL: loser=%i\n",loser);
    if(loser<0)trap_SendServerCommand(-1,"cp \"^31v1 WARMUP ^7| DRAW\nSame players again\"");
    else {
        OVA_DuelName(1-loser,winner,sizeof(winner));OVA_DuelName(2,next,sizeof(next));
        trap_SendServerCommand(-1,va("cp \"^31v1 WARMUP\n^7%s wins\nNext challenger: ^3%s\"",winner,next));
    }
}
static qboolean OVA_WarmupDuel(void) {
    int i,j,n=0,bots=0,ids[3],left;
    gclient_t *cl;
    if(level.warmupTime!=-1 || level.ovaRulesMatchStarted || level.ovaRoundCountdown ||
       level.ovaVisualRoundActive || level.intermissionQueued)return qfalse;
    if(!level.ovaDuel.phase && !level.ovaDuel.disabled && level.numConnectedClients<3)return qfalse;
    for(i=0;i<level.maxclients;i++) {
        cl=&level.clients[i];
        if(cl->pers.connected!=CON_CONNECTED)continue;
        if(g_entities[i].r.svFlags&SVF_BOT){bots++;continue;}
        if(n<3)ids[n]=i;
        if(++n>3)break;
    }
    if(n<3)level.ovaDuel.disabled=qfalse;
    if(n!=3 || bots || level.ovaDuel.disabled || !g_allowVote.integer ||
       (!level.ovaDuel.phase && !allowedVote("normalwarmup")) ||
       (level.ovaDuel.phase && !(g_voteflags.integer&VF_normalWarmup))) {
        if(level.ovaDuel.phase)OVA_DuelStop();
        return qfalse;
    }
    if(!level.ovaDuel.phase) {
        if(level.RedTeamLocked || level.BlueTeamLocked)return qfalse;
        for(i=0;i<3;i++) {
            cl=&level.clients[ids[i]];
            if(!cl->pers.ovaClientInstanceSerial || (cl->sess.sessionTeam!=TEAM_RED && cl->sess.sessionTeam!=TEAM_BLUE))return qfalse;
            j=i;
            while(j && cl->pers.ovaClientInstanceSerial<level.ovaDuel.serial[j-1]) {
                level.ovaDuel.slot[j]=level.ovaDuel.slot[j-1];level.ovaDuel.serial[j]=level.ovaDuel.serial[j-1];j--;
            }
            level.ovaDuel.slot[j]=ids[i];level.ovaDuel.serial[j]=cl->pers.ovaClientInstanceSerial;
        }
        level.ovaDuel.epoch++;
        level.ovaDuel.phase=OVA_DUEL_PREPARE;
        if(!OVA_DuelSeatPlayers()){level.ovaDuel.disabled=qtrue;OVA_DuelStop();return qfalse;}
        G_PublishVoteFlags();
        OVA_DuelPrepare();
        trap_SendServerCommand(-1,"print \"1v1 Warmup: winner stays. Call Vote > Normal Warmup to stop.\n\"");
        return qtrue;
    }
    for(i=0;i<3;i++) {
        if(!OVA_DuelPresent(i) || level.clients[level.ovaDuel.slot[i]].sess.sessionTeam!=(i==2?TEAM_SPECTATOR:(i?TEAM_BLUE:TEAM_RED))) {
            OVA_DuelStop();return qfalse;
        }
    }
    if(level.ovaDuel.phase==OVA_DUEL_PREPARE) {
        left=(level.ovaDuel.until-level.time+999)/1000;
        if(level.time>=level.ovaDuel.until)OVA_DuelFight();
        else if(left<=3 && left!=level.ovaDuel.lastCue) {
            level.ovaDuel.lastCue=left;
            OVA_DuelMessage(va("Fight in %i",left));
        }
    } else if(level.ovaDuel.phase==OVA_DUEL_LIVE)OVA_DuelScore();
    else if(level.time>=level.ovaDuel.until && !level.voteTime && !level.voteExecuteTime)OVA_DuelNext();
    return qtrue;
}
