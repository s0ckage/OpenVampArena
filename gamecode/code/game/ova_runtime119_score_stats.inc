/* Score requests reuse authoritative round/match counters. No HUD I/O or
 * per-frame rating calculation; only a human scoreboard recipient gets rows. */
#define OVA_SCORE_ROWS_PER_PACKET 4
static int ovaScoreSerial, ovaScorePhaseSerial;

void OVA_ScorePhaseBegin(gentity_t *ent, qboolean reset) {
    gclient_t *cl=ent->client;
    ovaScorePhase_t *p=&cl->pers.ovaScorePhase;

    if(g_gametype.integer!=GT_ELIMINATION)return;
    p->open=cl->sess.sessionTeam==TEAM_RED || cl->sess.sessionTeam==TEAM_BLUE;
    p->startTime=level.time;
    p->reset=reset;
    if(reset) {
        if(ovaScorePhaseSerial==1000000000)ovaScorePhaseSerial=0;
        p->serial=++ovaScorePhaseSerial;
    }

    memcpy(p->persistant,cl->ps.persistant,sizeof(p->persistant));
    p->kills=cl->pers.kills;
    p->deaths=cl->pers.deaths;
    p->damageGiven=cl->pers.dmgGiven;
    p->damageTaken=cl->pers.dmgTaken;
    p->shots=cl->accuracy_shots;
    p->hits=cl->accuracy_hits;
    p->flagRecovery=cl->pers.teamState.flagrecovery;
    memcpy(p->awards,cl->pers.awardCounts,sizeof(p->awards));
    memcpy(p->weaponDamage,cl->pers.damage,sizeof(p->weaponDamage));
    memcpy(p->weaponAccuracy,cl->accuracy,sizeof(p->weaponAccuracy));
    {
        int rec=ovaMatchMvpSlots[ent-g_entities];
        p->mvps=rec>=0 && rec<ovaMatchMvpUsed ? ovaMatchMvpPlayers[rec].roundMvps : 0;
    }
}

void OVA_ScorePhaseEnd(gentity_t *ent, const char *reason, int nextTeam) {
    ovaScorePhase_t *p=&ent->client->pers.ovaScorePhase;

    if(g_gametype.integer!=GT_ELIMINATION || !p->open)return;
    if(!level.warmupTime)OVA_ArchiveScorePhase(ent,reason,nextTeam);
    p->open=qfalse;
}

int OVA_VisibleScoreCounter(const gclient_t *cl, int current, int base) {
    if(!cl->pers.ovaScorePhase.reset)return current;
    if(cl->sess.sessionTeam==TEAM_SPECTATOR)return 0;
    return OVA_StatDelta(current,base);
}

int OVA_VisiblePersistant(const gclient_t *cl, int field) {
    const ovaScorePhase_t *p=&cl->pers.ovaScorePhase;
    if(!p->reset)return cl->ps.persistant[field];
    if(cl->sess.sessionTeam==TEAM_SPECTATOR)return 0;
    if(field==PERS_SCORE)return cl->ps.persistant[field]-p->persistant[field];
    return OVA_StatDelta(cl->ps.persistant[field],p->persistant[field]);
}

int OVA_VisibleAccuracy(const gclient_t *cl, int weapon, int kind) {
    const ovaScorePhase_t *p=&cl->pers.ovaScorePhase;
    int value=cl->accuracy[weapon][kind];
    return OVA_VisibleScoreCounter(cl,value,p->weaponAccuracy[weapon][kind]);
}

int OVA_ScoreboardAccuracy(const gclient_t *cl) {
    const ovaScorePhase_t *phase=&cl->pers.ovaScorePhase;
    int shots=OVA_VisibleScoreCounter(cl,cl->accuracy_shots,phase->shots);
    int hits=OVA_VisibleScoreCounter(cl,cl->accuracy_hits,phase->hits);
    if(g_gametype.integer==GT_ELIMINATION && !(ovaPolicy.board&OVA_BOARD_WEAPON))return 0;
    return shots>0 ? (int)(100.0*MIN(shots,MAX(0,hits))/shots) : 0;
}

static void OVA_MatchScoreStats(int id,int *v) {
    int rec,w,best=0,damage[WP_NUM_WEAPONS],shots[WP_NUM_WEAPONS],hits[WP_NUM_WEAPONS];
    ovaMatchMvpPlayer_t *p=NULL;ovaRoundPlayer_t *round=NULL;
    memset(v,0,OVA_SCORE_FIELDS*sizeof(int));memset(damage,0,sizeof(damage));
    memset(shots,0,sizeof(shots));memset(hits,0,sizeof(hits));
    if(id<0 || id>=level.maxclients)return;
    v[0]=OVA_ScoreRank(id);
    if(level.warmupTime || level.clients[id].pers.ovaScorePhase.reset) {
        const gclient_t *cl=&level.clients[id];
        const ovaScorePhase_t *phase=&cl->pers.ovaScorePhase;
        int base=phase->reset;
        int record=ovaMatchMvpSlots[id];

        if(base && cl->sess.sessionTeam==TEAM_SPECTATOR)return;
        v[1]=OVA_StatDelta(cl->pers.kills,base ? phase->kills : 0);
        v[2]=OVA_StatDelta(cl->pers.deaths,base ? phase->deaths : 0);
        v[4]=OVA_StatDelta(cl->accuracy_shots,base ? phase->shots : 0);
        v[5]=MIN(v[4],OVA_StatDelta(cl->accuracy_hits,base ? phase->hits : 0));
        if(!level.warmupTime && record>=0 && record<ovaMatchMvpUsed)
            v[9]=OVA_StatDelta(ovaMatchMvpPlayers[record].roundMvps,phase->mvps);
        for(w=1;w<WP_NUM_WEAPONS;w++) {
            damage[w]=OVA_StatDelta(cl->pers.damage[w],base ? phase->weaponDamage[w] : 0);
            v[3]=OVA_MatchAdd(v[3],damage[w]);
            if(damage[w]>damage[best])best=w;
        }
        v[6]=best;
        v[7]=MAX(0,OVA_VisibleAccuracy(cl,best,0));
        v[8]=MIN(v[7],MAX(0,OVA_VisibleAccuracy(cl,best,1)));
        return;
    }
    rec=ovaMatchMvpSlots[id];
    if(rec>=0 && rec<ovaMatchMvpUsed)p=&ovaMatchMvpPlayers[rec];
    if(p){v[1]=p->kills;v[2]=p->deaths;v[3]=p->damage;v[4]=p->shots;v[5]=p->hits;v[9]=p->roundMvps;
        memcpy(damage,p->weaponDamage,sizeof(damage));memcpy(shots,p->weaponShots,sizeof(shots));memcpy(hits,p->weaponHits,sizeof(hits));}
    /* Frozen round counters belong to their original connection, never to a
     * replacement occupying the same slot. Completed rounds already in p. */
    if(ovaMatchMvpOpen && ovaMatchMvpRoundRecords[id]>=0 &&
       ovaMatchMvpRoundRecords[id]==rec && ovaRoundPlayers[id].playing) {
        OVA_CaptureRoundPlayer(&g_entities[id]);round=&ovaRoundPlayers[id];
        v[1]=OVA_MatchAdd(v[1],round->kills);v[2]=OVA_MatchAdd(v[2],round->deaths);
        v[3]=OVA_MatchAdd(v[3],round->damage);v[4]=OVA_MatchAdd(v[4],round->shots);v[5]=OVA_MatchAdd(v[5],round->hits);
        for(w=1;w<WP_NUM_WEAPONS;w++) {damage[w]=OVA_MatchAdd(damage[w],round->damageByWeapon[w]);
            shots[w]=OVA_MatchAdd(shots[w],round->shotsByWeapon[w]);hits[w]=OVA_MatchAdd(hits[w],round->hitsByWeapon[w]);}
    }
    v[5]=MIN(v[4],v[5]);
    for(w=1;w<WP_NUM_WEAPONS;w++)if(damage[w]>damage[best])best=w;
    v[6]=best;v[7]=shots[best];v[8]=MIN(shots[best],hits[best]);
}
void OVA_SendScoreStats(gentity_t *ent) {
    int ids[MAX_CLIENTS],count=0,i,j,part,parts,v[OVA_SCORE_FIELDS];
    char packet[MAX_STRING_CHARS],row[160];
    if(g_gametype.integer!=GT_ELIMINATION || (ent->r.svFlags&SVF_BOT))return;
    if(!(ovaPolicy.board & (OVA_BOARD_KD|OVA_BOARD_DAMAGE|OVA_BOARD_WEAPON|OVA_BOARD_MVP)) &&
       !OVA_ENABLED(OVA_MOD_RANK_UI))return;
    for(i=0;i<level.maxclients;i++)if(level.clients[i].pers.connected==CON_CONNECTED)ids[count++]=i;
    parts=MAX(1,(count+OVA_SCORE_ROWS_PER_PACKET-1)/OVA_SCORE_ROWS_PER_PACKET);
    if(ovaScoreSerial>=1000000000)ovaScoreSerial=0;ovaScoreSerial++;
    for(part=0;part<parts;part++) {
        int rows=MIN(OVA_SCORE_ROWS_PER_PACKET,count-part*OVA_SCORE_ROWS_PER_PACKET);
        Com_sprintf(packet,sizeof(packet),"ova_stats2 %i %i %i %i",ovaScoreSerial,part,parts,rows);
        for(j=0;j<rows;j++) {i=ids[part*OVA_SCORE_ROWS_PER_PACKET+j];OVA_MatchScoreStats(i,v);
            if(!(ovaPolicy.board & OVA_BOARD_KD))v[1]=v[2]=0;
            if(!(ovaPolicy.board & OVA_BOARD_DAMAGE))v[3]=0;
            if(!(ovaPolicy.board & OVA_BOARD_WEAPON))v[4]=v[5]=v[6]=v[7]=v[8]=0;
            if(!(ovaPolicy.board & OVA_BOARD_MVP))v[9]=0;
            Com_sprintf(row,sizeof(row)," %i %i %i %i %i %i %i %i %i %i %i",i,v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9]);
            Q_strcat(packet,sizeof(packet),row);}
        trap_SendServerCommand(ent-g_entities,packet);
    }
}
