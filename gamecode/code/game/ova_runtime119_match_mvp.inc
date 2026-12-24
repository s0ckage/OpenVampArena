/* Match awards aggregate authoritative round snapshots, never rating bonuses.
 * Work runs at round boundaries only. The fixed history is not FIFO-recycled:
 * exceeding the safety bound suppresses an incomplete award and logs once. */
#define OVA_MATCH_MVP_PLAYERS 256
typedef struct {
    char guid[33],name[OVA_NAME_PLAIN_CAPACITY];
    char awardKey[65];int awardTeam,awardChangedTeam,awardDisconnected;
    int rounds,millis,kills,deaths,damage,shots,hits,roundMvps;
    int weaponDamage[WP_NUM_WEAPONS],weaponShots[WP_NUM_WEAPONS],weaponHits[WP_NUM_WEAPONS];
    int accuracyRoundSlot, lastAccuracyRound;
    int lastWeaponShots[WP_NUM_WEAPONS], lastWeaponHits[WP_NUM_WEAPONS];
} ovaMatchMvpPlayer_t;
static ovaMatchMvpPlayer_t ovaMatchMvpPlayers[OVA_MATCH_MVP_PLAYERS];
static int ovaMatchMvpSlots[MAX_CLIENTS],ovaMatchMvpRoundRecords[MAX_CLIENTS],ovaMatchMvpLeaveAt[MAX_CLIENTS];
static int ovaMatchMvpUsed,ovaMatchMvpRounds,ovaMatchMvpMillis,ovaMatchMvpRoundStart;
static int ovaMatchMvpMinimumRounds,ovaMatchMvpPercent,ovaMatchMvpWinner;
static qboolean ovaMatchMvpOpen,ovaMatchMvpFinal,ovaMatchMvpComplete;
static char ovaMatchMvpPacket[MAX_STRING_CHARS],ovaMatchWeaponPacket[MAX_STRING_CHARS];
static int OVA_MatchAdd(int a,int b){return MIN(1000000000,a+MIN(1000000000-a,MAX(0,b)));}
static unsigned int ovaAccuracyMatchEpoch;
static int ovaAccuracyCompletedRound;
void OVA_InitMatchMvp(void) {
    int i;memset(ovaMatchMvpPlayers,0,sizeof(ovaMatchMvpPlayers));
    memset(ovaArenaBest,0,sizeof(ovaArenaBest));
    ++ovaAccuracyMatchEpoch;
    ovaAccuracyCompletedRound = 0;
    for(i=0;i<MAX_CLIENTS;i++){ovaMatchMvpSlots[i]=ovaMatchMvpRoundRecords[i]=-1;ovaMatchMvpLeaveAt[i]=0;}
    ovaMatchMvpUsed=ovaMatchMvpRounds=ovaMatchMvpMillis=0;ovaMatchMvpWinner=-1;
    memset(&ovaMvpFrozenPose[1],0,sizeof(ovaMvpFrozenPose[1]));
    ovaMatchMvpOpen=ovaMatchMvpFinal=qfalse;ovaMatchMvpComplete=qtrue;ovaMatchMvpPacket[0]=ovaMatchWeaponPacket[0]=0;
}
void OVA_MatchMvpDisconnected(int id) {
    if(id>=0 && id<MAX_CLIENTS) {
        int record=ovaMatchMvpSlots[id];
        if(record>=0 && !level.warmupTime && !level.intermissiontime && !ovaMatchMvpFinal)
            ovaMatchMvpPlayers[record].awardDisconnected=1;
        ovaMatchMvpSlots[id]=-1;
    }
}
static int OVA_MatchMvpAttach(int id, qboolean create) {
    int i,j,record;char guid[33];gclient_t *cl=&level.clients[id];qboolean durable=qtrue;
    if(ovaMatchMvpSlots[id]>=0)return ovaMatchMvpSlots[id];
    Q_strncpyz(guid,cl->pers.guid,sizeof(guid));
    if(strlen(guid)!=32 || (g_entities[id].r.svFlags&SVF_BOT))durable=qfalse;
    for(i=0;guid[i];i++){if(guid[i]>='A' && guid[i]<='F')guid[i]+='a'-'A';
        if(!((guid[i]>='0' && guid[i]<='9') || (guid[i]>='a' && guid[i]<='f')))durable=qfalse;}
    if(!strcmp(guid,"00000000000000000000000000000000"))durable=qfalse;
    if(durable)for(i=0;i<level.maxclients;i++)if(i!=id && level.clients[i].pers.connected!=CON_DISCONNECTED &&
        !Q_stricmp(cl->pers.guid,level.clients[i].pers.guid))durable=qfalse;
    if(durable)for(i=0;i<ovaMatchMvpUsed;i++)if(!strcmp(guid,ovaMatchMvpPlayers[i].guid)) {
        /* Never attach a second live slot to an existing participant. */
        for(j=0;j<level.maxclients;j++)if(j!=id && ovaMatchMvpSlots[j]==i && level.clients[j].pers.connected!=CON_DISCONNECTED)break;
        if(j==level.maxclients){ovaMatchMvpSlots[id]=i;return i;}
    }
    if(!create)return -1;
    if(ovaMatchMvpUsed>=OVA_MATCH_MVP_PLAYERS) {
        if(ovaMatchMvpComplete)G_LogPrintf("OVA_MATCH_MVP: history safety limit reached; award suppressed\n");
        ovaMatchMvpComplete=qfalse;return -1;
    }
    record=ovaMatchMvpUsed++;ovaMatchMvpSlots[id]=record;
    if(durable)Q_strncpyz(ovaMatchMvpPlayers[record].guid,guid,33);return record;
}
void OVA_MatchMvpClientBegin(int id) {
    gclient_t *cl = &level.clients[id];

    if (g_gametype.integer != GT_ELIMINATION || !ovaMatchMvpUsed) return;
    if (OVA_MatchMvpAttach(id, qfalse) >= 0 && cl->sess.sessionTeam == TEAM_SPECTATOR &&
        !cl->pers.ovaScorePhase.reset) {
        /* Reattach match history while opening an empty spectator scoreboard. */
        OVA_ScorePhaseBegin(&g_entities[id], qtrue);
        ClientUserinfoChanged(id);
    }
}

void OVA_MatchMvpRoundStarted(void) {
    int i;if(g_gametype.integer!=GT_ELIMINATION || ovaMatchMvpFinal)return;
    if(!ovaMatchMvpRounds && !ovaMatchMvpOpen) {
        ovaMatchMvpMinimumRounds=MAX(1,MIN(100,g_ovaMatchMvpMinRounds.integer));
        ovaMatchMvpPercent=MAX(1,MIN(100,g_ovaMatchMvpMinParticipation.integer));
    }
    ovaMatchMvpOpen=qtrue;ovaMatchMvpRoundStart=level.time;
    for(i=0;i<MAX_CLIENTS;i++) {
        ovaMatchMvpRoundRecords[i]=-1;ovaMatchMvpLeaveAt[i]=0;
        if(i < level.maxclients && ovaRoundPlayers[i].playing) {
            int record = OVA_MatchMvpAttach(i, qtrue);
            ovaMatchMvpRoundRecords[i] = record;
            if(record >= 0)
                ovaMatchMvpPlayers[record].accuracyRoundSlot = i;
        }
    }
}
void OVA_MatchMvpPlayerLeaving(int id) {
    if(ovaMatchMvpOpen && id>=0 && id<MAX_CLIENTS && !ovaMatchMvpLeaveAt[id])ovaMatchMvpLeaveAt[id]=level.time;
}
void OVA_CollectMatchMvpRound(int mvp, qboolean completed) {
    int i,w,duration;if(!ovaMatchMvpOpen || ovaMatchMvpFinal)return;
    ovaMatchMvpOpen=qfalse;duration=MAX(0,level.time-ovaMatchMvpRoundStart);
    ovaMatchMvpRounds=OVA_MatchAdd(ovaMatchMvpRounds,1);ovaMatchMvpMillis=OVA_MatchAdd(ovaMatchMvpMillis,duration);
    if (completed) ovaAccuracyCompletedRound = ovaMatchMvpRounds;
    for(i=0;i<level.maxclients;i++) {
        int record=ovaMatchMvpRoundRecords[i];ovaRoundPlayer_t *p=&ovaRoundPlayers[i];ovaMatchMvpPlayer_t *out;
        if(record<0 || !p->playing)continue;out=&ovaMatchMvpPlayers[record];
        Q_strncpyz(out->name,p->name,sizeof(out->name));out->rounds=OVA_MatchAdd(out->rounds,1);
        out->millis=OVA_MatchAdd(out->millis,ovaMatchMvpLeaveAt[i]?MAX(0,MIN(duration,ovaMatchMvpLeaveAt[i]-ovaMatchMvpRoundStart)):duration);
        out->kills=OVA_MatchAdd(out->kills,p->kills);out->deaths=OVA_MatchAdd(out->deaths,p->deaths);
        out->damage=OVA_MatchAdd(out->damage,p->damage);out->shots=OVA_MatchAdd(out->shots,p->shots);out->hits=OVA_MatchAdd(out->hits,p->hits);
        if(i==mvp)out->roundMvps=OVA_MatchAdd(out->roundMvps,1);
        if (completed) {
            out->lastAccuracyRound = ovaAccuracyCompletedRound;
            memcpy(out->lastWeaponShots,p->shotsByWeapon,sizeof(out->lastWeaponShots));
            memcpy(out->lastWeaponHits,p->hitsByWeapon,sizeof(out->lastWeaponHits));
        }
        for(w=1;w<WP_NUM_WEAPONS;w++) {
            out->weaponDamage[w]=OVA_MatchAdd(out->weaponDamage[w],p->damageByWeapon[w]);
            out->weaponShots[w]=OVA_MatchAdd(out->weaponShots[w],p->shotsByWeapon[w]);
            out->weaponHits[w]=OVA_MatchAdd(out->weaponHits[w],p->hitsByWeapon[w]);
        }
    }
    OVA_AwardRoundMvpCount(mvp);
    OVA_ArchiveRound(mvp);
}

static void OVA_BuildMatchMvpWeapons(void) {
    int w,id=MAX_CLIENTS,i;char row[64];ovaMatchMvpPlayer_t *p;
    if(ovaMatchMvpWinner<0)return;p=&ovaMatchMvpPlayers[ovaMatchMvpWinner];
    for(i=0;i<level.maxclients;i++)if(ovaMatchMvpSlots[i]==ovaMatchMvpWinner &&
        level.clients[i].pers.connected==CON_CONNECTED){id=i;break;}
    Com_sprintf(ovaMatchWeaponPacket,sizeof(ovaMatchWeaponPacket),"ova_mvpweapons %i %i",level.time,id);
    OVA_FreezeMvpPose(1,level.time,id);
    for(w=1;w<WP_NUM_WEAPONS;w++) {
        Com_sprintf(row,sizeof(row)," %i %i %i",p->weaponDamage[w],p->weaponShots[w],MIN(p->weaponShots[w],p->weaponHits[w]));
        Q_strcat(ovaMatchWeaponPacket,sizeof(ovaMatchWeaponPacket),row);
    }
}
void OVA_SendMatchMvp(int target) {
    if (!OVA_MATCH_MVP_MS) return;
    if(ovaMatchMvpPacket[0])trap_SendServerCommand(target,ovaMatchMvpPacket);
    if(ovaMatchWeaponPacket[0])trap_SendServerCommand(target,ovaMatchWeaponPacket);
    OVA_SendMvpPose(1,target);
}
void OVA_FinishMatchMvp(void) {
    int i,w,required,best=0;char name[OVA_NAME_PLAIN_CAPACITY*2];ovaMatchMvpPlayer_t *p;
    if(g_gametype.integer!=GT_ELIMINATION || ovaMatchMvpFinal)return;
    /* A timelimit/admin intermission may close a still-active round. Freeze its
     * real stats once; do not invent a round MVP or a completed-round result. */
    if(ovaMatchMvpOpen){for(i=0;i<level.maxclients;i++)OVA_CaptureRoundPlayer(&g_entities[i]);OVA_CollectMatchMvpRound(-1, qfalse);}
    ovaMatchMvpFinal=qtrue;
    required=MAX(ovaMatchMvpMinimumRounds,(int)ceil(ovaMatchMvpRounds*(ovaMatchMvpPercent/100.0)));
    if(!ovaMatchMvpComplete || !ovaMatchMvpMillis)return;
    for(i=0;i<ovaMatchMvpUsed;i++) {
        p=&ovaMatchMvpPlayers[i];
        if(p->rounds<required || p->millis<ovaMatchMvpMillis*(ovaMatchMvpPercent/100.0) || !p->damage)continue;
        if(ovaMatchMvpWinner<0 || p->damage>ovaMatchMvpPlayers[ovaMatchMvpWinner].damage ||
           (p->damage==ovaMatchMvpPlayers[ovaMatchMvpWinner].damage && p->kills>ovaMatchMvpPlayers[ovaMatchMvpWinner].kills))ovaMatchMvpWinner=i;
    }
    OVA_AwardMatchStatsFinished();
    /* Only suppress presentation. Awards, archives and private stats use the winner above. */
    if (!OVA_MATCH_MVP_MS || ovaMatchMvpWinner < 0) return;
    p=&ovaMatchMvpPlayers[ovaMatchMvpWinner];
    for(w=1;w<WP_NUM_WEAPONS;w++)if(p->weaponDamage[w]>p->weaponDamage[best])best=w;
    OVA_NameHex(name,p->name);
    Com_sprintf(ovaMatchMvpPacket,sizeof(ovaMatchMvpPacket),"ova_matchmvp %i %s %i %i %i %i %i %i %i %i %i %i %i",
        level.time,name,p->kills,p->damage,p->shots,p->hits,best,p->weaponDamage[best],p->weaponShots[best],p->weaponHits[best],p->roundMvps,p->rounds,required);
    trap_SendServerCommand(-1,ovaMatchMvpPacket);
    OVA_BuildMatchMvpWeapons();trap_SendServerCommand(-1,ovaMatchWeaponPacket);OVA_SendMvpPose(1,-1);
    if (ovaReplayConfigured) {
        trap_SetConfigstring(CS_OVA_REPLAY_MATCH_MVP, ovaMatchMvpPacket);
        trap_SetConfigstring(CS_OVA_REPLAY_MATCH_WEAPONS, ovaMatchWeaponPacket);
    }
    G_LogPrintf("OVA_MATCH_MVP: participant %i damage %i kills %i rounds %i/%i minimum %i percent %i\n",
        ovaMatchMvpWinner,p->damage,p->kills,p->rounds,ovaMatchMvpRounds,required,ovaMatchMvpPercent);
}
/* Final authoritative aggregate only; session slot lookup rejects replacements.
 * No award bonus, extra statistics formula or private global packet. */
qboolean OVA_MatchPrivateStats(int id,int *out) {
    int record,w,best=0;ovaMatchMvpPlayer_t *p;
    if(!ovaMatchMvpFinal || !ovaMatchMvpComplete || id<0 || id>=MAX_CLIENTS)return qfalse;
    record=ovaMatchMvpSlots[id];if(record<0 || record>=ovaMatchMvpUsed)return qfalse;
    p=&ovaMatchMvpPlayers[record];if(!p->rounds)return qfalse;
    for(w=1;w<WP_NUM_WEAPONS;w++)if(p->weaponDamage[w]>p->weaponDamage[best])best=w;
    out[0]=p->damage;out[1]=p->kills;out[2]=p->deaths;out[3]=best;
    out[4]=p->weaponDamage[best];out[5]=p->weaponShots[best];out[6]=p->weaponHits[best];out[7]=p->shots;out[8]=p->hits;return qtrue;
}
