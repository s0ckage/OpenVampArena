/* GAME encodes the existing chained archive format. The engine worker owns
 * all archive storage and publishes complete records in submission order. */
#define OVA_ARCHIVE_RECORD_LIMIT 16384
#define OVA_ARCHIVE_TEXT_BYTES 6144
static int ovaArchiveMatch,ovaArchiveSequence,ovaArchiveRound;
static qboolean ovaArchiveReady,ovaArchiveFinal,ovaRaceArchiveStartAttempted;
static char ovaArchiveText[OVA_ARCHIVE_TEXT_BYTES];
static char ovaArchivePrevious[65];
static int ovaArchiveSlots[MAX_CLIENTS],ovaArchiveConnections[MAX_CLIENTS];
/* JSON strings preserve bytes without trusting quotes/control codes as syntax.
 * Capacity is explicit; no silent clipping/truncation can become COMPLETE. */
static qboolean OVA_ArchiveString(char *out,int size,const char *in) {
    static const char hex[]="0123456789abcdef";int used=0;unsigned char c;
    if(size<3)return qfalse;
    out[used++]='"';
    while((c=(unsigned char)*in++)!=0) {
        if(c=='"' || c=='\\'){if(used+2>=size-1)return qfalse;out[used++]='\\';out[used++]=(char)c;}
        else if(c<32 || c>=127) {
            if(used+6>=size-1)return qfalse;
            out[used++]='\\';out[used++]='u';out[used++]='0';out[used++]='0';out[used++]=hex[c>>4];out[used++]=hex[c&15];
        } else {if(used+1>=size-1)return qfalse;out[used++]=(char)c;}
    }
    out[used++]='"';out[used]=0;return qtrue;
}
static qboolean OVA_ArchiveAppend(const char *kind,const char *payload,int terminal) {
    char hash[65];ovaRuleSha_t sha;int bytes;
    Com_sprintf(ovaArchiveText,sizeof(ovaArchiveText),"{\"schema\":1,\"sequence\":%i,\"kind\":\"%s\",\"previous\":\"%s\",\"data\":%s}",ovaArchiveSequence+1,kind,ovaArchivePrevious,payload);
    bytes=(int)strlen(ovaArchiveText);OVA_ShaInit(&sha);OVA_ShaWrite(&sha,ovaArchiveText,bytes);OVA_ShaFinish(&sha,hash);
    /* Hash covers the exact canonical object with final brace and no sha field.
     * previous chains immutable event records, including the final receipt. */
    ovaArchiveText[bytes-1]=0;Q_strcat(ovaArchiveText,sizeof(ovaArchiveText),va(",\"sha256\":\"%s\"}\n",hash));bytes=(int)strlen(ovaArchiveText);
    if(trap_OVA_ArchiveSubmit(ovaArchiveMatch,ovaArchiveSequence+1,ovaArchiveText,bytes,terminal)!=bytes)return qfalse;
    ovaArchiveSequence++;Q_strncpyz(ovaArchivePrevious,hash,sizeof(ovaArchivePrevious));return qtrue;
}
/* An accepted prefix stays immutable. Use the slot reserved by the engine
 * to close it with an abort when its event stream can no longer continue. */
static qboolean OVA_ArchiveCloseAborted(const char *reason) {
    char text[256];
    if(!ovaArchiveSequence || ovaArchiveSequence>=OVA_ARCHIVE_RECORD_LIMIT)return qfalse;
    Com_sprintf(text,sizeof(text),"{\"end\":%i,\"reason\":\"%s\",\"redScore\":%i,\"blueScore\":%i,\"complete\":false}",
        level.time,reason,level.teamScores[TEAM_RED],level.teamScores[TEAM_BLUE]);
    if(!OVA_ArchiveAppend("match_abort",text,OVA_ARCHIVE_ABORT))return qfalse;
    ovaArchiveFinal=qtrue;
    return qtrue;
}

static void OVA_ArchiveFail(const char *reason) {
    if(ovaArchiveReady) {
        G_LogPrintf("OVA_MATCH_ARCHIVE: INCOMPLETE %i %s\n",ovaArchiveMatch,reason);
        if(!ovaArchiveFinal)OVA_ArchiveCloseAborted("archive_incomplete");
    }
    ovaArchiveReady=qfalse;
}

static qboolean OVA_ArchiveCanComplete(void) {
    return ovaArchiveReady && !ovaArchiveFinal;
}

static qboolean OVA_ArchiveSubmit(const char *kind,const char *payload,int terminal) {
    if(!OVA_ArchiveCanComplete())return qfalse;
    if(ovaArchiveSequence>=OVA_ARCHIVE_RECORD_LIMIT ||
       (terminal==OVA_ARCHIVE_EVENT && ovaArchiveSequence==OVA_ARCHIVE_RECORD_LIMIT-1)) {
        OVA_ArchiveFail("record safety limit");return qfalse;
    }
    if(strlen(payload)>OVA_ARCHIVE_TEXT_BYTES-256){OVA_ArchiveFail("record size");return qfalse;}
    if(!OVA_ArchiveAppend(kind,payload,terminal)){OVA_ArchiveFail("archive queue rejected event");return qfalse;}
    return qtrue;
}

static qboolean OVA_ArchiveWrite(const char *kind,const char *payload) {
    return OVA_ArchiveSubmit(kind,payload,OVA_ARCHIVE_EVENT);
}
static void OVA_ArchiveTop(const char *kind,const ovaRankTopSnapshot_t *s) {
    char text[OVA_ARCHIVE_TEXT_BYTES-256],part[512],name[OVA_NAME_PLAIN_CAPACITY*6+3];int i;
    Com_sprintf(text,sizeof(text),"{\"complete\":%s,\"rows\":[",s->complete?"true":"false");
    for(i=0;i<s->count;i++) {
        if(!OVA_ArchiveString(name,sizeof(name),s->names[i])){OVA_ArchiveFail("Top name size");return;}
        Com_sprintf(part,sizeof(part),"%s{\"position\":%i,\"identityHash\":\"%s\",\"rating\":%i,\"name\":%s}",i?",":"",i+1,s->keys[i],s->ratings[i],name);
        if(strlen(text)+strlen(part)+3>=sizeof(text)){OVA_ArchiveFail("Top size");return;}Q_strcat(text,sizeof(text),part);
    }
    Q_strcat(text,sizeof(text),"]}");OVA_ArchiveWrite(kind,text);
}
static void OVA_ArchiveStart(void) {
    char map[128],asset[32],host[128],native[32],profile[400],m[800],a[200],h[800],n[200],text[4096];
    const char *mode, *rules;
    if(ovaArchiveReady || ovaArchiveFinal)return;
    if (g_gametype.integer == GT_RACE) {
        /* The frame or a very early finish can start the same archive. */
        if (ovaRaceArchiveStartAttempted || !ovaArchiveMatch) return;
        ovaRaceArchiveStartAttempted = qtrue;
    }
    /* Real revision is defined by the canonical GAME include graph. Native
     * isolated historical components lack that graph, hence no archive claim. */
#ifndef OVA_RULE_REVISION
    return;
#else
    trap_Cvar_VariableStringBuffer("mapname",map,sizeof(map));
    trap_Cvar_VariableStringBuffer("ova_assetMode",asset,sizeof(asset));
    trap_Cvar_VariableStringBuffer("sv_hostname",host,sizeof(host));
    trap_Cvar_VariableStringBuffer("sv_serverid",native,sizeof(native));
    if(!*asset)trap_Cvar_VariableStringBuffer("ova_requiredAssets",asset,sizeof(asset));
    if(!*map || (Q_stricmp(asset,"oa") && Q_stricmp(asset,"ql")) ||
       strlen(map)>=sizeof(map)-1 || strlen(asset)>=sizeof(asset)-1 ||
       strlen(host)>=sizeof(host)-1 || strlen(native)>=sizeof(native)-1) {
        G_LogPrintf("OVA_MATCH_ARCHIVE: NOT STARTED missing/unsupported/truncated metadata\n");return;
    }
    if(!ovaArchiveMatch)ovaArchiveMatch=trap_OVA_ArchiveReserve();
    if(ovaArchiveMatch<=0){G_LogPrintf("OVA_MATCH_ARCHIVE: NOT STARTED no durable reservation\n");return;}
    ovaArchiveReady=qtrue;
    rules = g_gametype.integer == GT_RACE ? level.ovaRuleHash : ovaRankPool;
    if(!OVA_ArchiveString(m,sizeof(m),map) || !OVA_ArchiveString(a,sizeof(a),asset) ||
       !OVA_ArchiveString(h,sizeof(h),host) || !OVA_ArchiveString(n,sizeof(n),native) ||
       !OVA_ArchiveString(profile,sizeof(profile),level.ovaRuleProfile)){OVA_ArchiveFail("metadata size");return;}
    mode = "other";
    if (g_gametype.integer == GT_ELIMINATION)
        mode = g_vampire.value > 0.0f ? "vamp" : "classic";
    else if (g_gametype.integer == GT_RACE)
        mode = "race";
    Com_sprintf(text,sizeof(text),"{\"matchId\":%i,\"mode\":\"%s\",\"serverId\":%s,\"hostname\":%s,\"runtime\":\"%s\",\"map\":%s,\"assetMode\":%s,\"rankProfile\":%s,\"ruleHash\":\"%s\",\"start\":%i,\"clockSince2000UTC\":%i,\"rankMatchId\":%i,\"stringEncoding\":\"bytewise-u00\"}",
        ovaArchiveMatch,mode,n,h,OVA_RULE_REVISION,m,a,profile,rules,level.time,OVA_RankWallTime(),ovaRankMatch);
    if (OVA_ArchiveWrite("match_start", text) && g_gametype.integer == GT_ELIMINATION)
        OVA_ArchiveTop("top10_before", &ovaRankTopBefore);
#endif
}
#define OVA_ARCHIVE_PLAYERS 256
typedef struct {
    char key[65];int slot,connection,team,group,queue,entered;
    qboolean durable;
} ovaArchivePlayer_t;
static ovaArchivePlayer_t ovaArchivePlayers[OVA_ARCHIVE_PLAYERS];
static int ovaArchiveUsed,ovaArchiveSession,ovaArchiveRoundPlayers[MAX_CLIENTS];
static int ovaArchiveMvpPlayers[OVA_MATCH_MVP_PLAYERS];
static void OVA_ArchiveReset(void) {
    int i;memset(ovaArchivePlayers,0,sizeof(ovaArchivePlayers));ovaArchiveUsed=ovaArchiveSession=0;
    for(i=0;i<OVA_MATCH_MVP_PLAYERS;i++)ovaArchiveMvpPlayers[i]=-1;
    for(i=0;i<MAX_CLIENTS;i++)ovaArchiveRoundPlayers[i]=-1;
    ovaArchiveMatch=ovaArchiveSequence=ovaArchiveRound=0;ovaArchiveReady=ovaArchiveFinal=ovaRaceArchiveStartAttempted=qfalse;
    ovaArchivePrevious[0]=0;for(i=0;i<MAX_CLIENTS;i++){ovaArchiveSlots[i]=-1;ovaArchiveConnections[i]=0;}
}

static int OVA_ArchiveParticipant(int id) {
    int i,j,record;char key[65],session[96];qboolean durable;gclient_t *cl;
    if(id<0 || id>=level.maxclients)return -1;
    cl=&level.clients[id];record=ovaArchiveSlots[id];
    if(cl->pers.connected==CON_DISCONNECTED)return record;
    if(record>=0 && ovaArchiveConnections[id]==cl->pers.enterTime)return record;
    durable=!(g_entities[id].r.svFlags&SVF_BOT) && OVA_RankGuid(cl->pers.guid,key);
    if(durable)for(i=0;i<level.maxclients;i++)if(i!=id && level.clients[i].pers.connected!=CON_DISCONNECTED && !Q_stricmp(cl->pers.guid,level.clients[i].pers.guid)){durable=qfalse;break;}
    if(durable)for(i=0;i<ovaArchiveUsed;i++)if(ovaArchivePlayers[i].durable && !strcmp(ovaArchivePlayers[i].key,key)) {
        for(j=0;j<level.maxclients;j++)if(j!=id && ovaArchiveSlots[j]==i && level.clients[j].pers.connected!=CON_DISCONNECTED)break;
        if(j==level.maxclients){ovaArchiveSlots[id]=i;ovaArchiveConnections[id]=cl->pers.enterTime;return i;}
    }
    if(ovaArchiveUsed>=OVA_ARCHIVE_PLAYERS){OVA_ArchiveFail("participant safety limit");return -1;}
    i=ovaArchiveUsed++;memset(&ovaArchivePlayers[i],0,sizeof(ovaArchivePlayers[i]));
    if(!durable) {
        ovaRuleSha_t sha;Com_sprintf(session,sizeof(session),"session:%i:%i:%i:%i",ovaArchiveMatch,++ovaArchiveSession,id,cl->pers.enterTime);
        OVA_ShaInit(&sha);OVA_ShaString(&sha,session);OVA_ShaFinish(&sha,key);
    }
    Q_strncpyz(ovaArchivePlayers[i].key,key,sizeof(ovaArchivePlayers[i].key));ovaArchivePlayers[i].durable=durable;
    ovaArchivePlayers[i].slot=-1;ovaArchivePlayers[i].connection=-1;
    ovaArchiveSlots[id]=i;ovaArchiveConnections[id]=cl->pers.enterTime;return i;
}
static void OVA_ArchiveRoster(int id) {
    int record;char name[OVA_NAME_PLAIN_CAPACITY*6+3],text[OVA_NAME_PLAIN_CAPACITY*6+512];ovaArchivePlayer_t *p;gclient_t *cl;
    if(!ovaArchiveReady || ovaArchiveFinal || id<0 || id>=level.maxclients)return;
    cl=&level.clients[id];record=OVA_ArchiveParticipant(id);if(record<0)return;p=&ovaArchivePlayers[record];
    if(p->slot==id && p->connection==cl->pers.connected && p->team==cl->sess.sessionTeam &&
       p->group==cl->sess.spectatorGroup && p->queue==cl->pers.ovaQueueOrder && p->entered==cl->pers.enterTime)return;
    if(!OVA_ArchiveString(name,sizeof(name),cl->pers.ovaPlainName)){OVA_ArchiveFail("participant name size");return;}
    Com_sprintf(text,sizeof(text),"{\"player\":%i,\"identityHash\":\"%s\",\"durableIdentity\":%s,\"name\":%s,\"slot\":%i,\"connection\":%i,\"previousConnection\":%i,\"team\":%i,\"spectatorGroup\":%i,\"queueOrder\":%i,\"entered\":%i,\"time\":%i}",
        record+1,p->key,p->durable?"true":"false",name,id,cl->pers.connected,p->connection,cl->sess.sessionTeam,cl->sess.spectatorGroup,cl->pers.ovaQueueOrder,cl->pers.enterTime,level.time);
    if(!OVA_ArchiveWrite("membership",text))return;
    p->slot=id;p->connection=cl->pers.connected;p->team=cl->sess.sessionTeam;p->group=cl->sess.spectatorGroup;p->queue=cl->pers.ovaQueueOrder;p->entered=cl->pers.enterTime;
    if(cl->pers.connected==CON_DISCONNECTED)ovaArchiveSlots[id]=-1;
}
void OVA_ArchiveScorePhase(gentity_t *ent, const char *reason, int nextTeam) {
    const gclient_t *cl=ent->client;
    const ovaScorePhase_t *p=&cl->pers.ovaScorePhase;
    int id=ent-g_entities,record,w;
    char payload[3072], part[144];

    if(!ovaArchiveReady || ovaArchiveFinal)return;
    record=OVA_ArchiveParticipant(id);
    if(record<0)return;
    OVA_ArchiveRoster(id);
    Com_sprintf(payload,sizeof(payload),
        "{\"player\":%i,\"team\":%i,\"nextTeam\":%i,\"start\":%i,\"end\":%i,\"reason\":\"%s\",\"score\":%i,\"kills\":%i,\"deaths\":%i,\"assists\":%i,\"damage\":%i,\"damageReceived\":%i,\"shots\":%i,\"hits\":%i,\"weapons\":[",
        record+1,cl->sess.sessionTeam,nextTeam,p->startTime,level.time,reason,
        cl->ps.persistant[PERS_SCORE]-p->persistant[PERS_SCORE],
        OVA_StatDelta(cl->pers.kills,p->kills),OVA_StatDelta(cl->pers.deaths,p->deaths),
        OVA_StatDelta(cl->ps.persistant[PERS_ASSIST_COUNT],p->persistant[PERS_ASSIST_COUNT]),
        OVA_StatDelta(cl->pers.dmgGiven,p->damageGiven),OVA_StatDelta(cl->pers.dmgTaken,p->damageTaken),
        OVA_StatDelta(cl->accuracy_shots,p->shots),OVA_StatDelta(cl->accuracy_hits,p->hits));
    for(w=1;w<WP_NUM_WEAPONS;w++) {
        Com_sprintf(part,sizeof(part),"%s{\"weapon\":%i,\"damage\":%i,\"shots\":%i,\"hits\":%i}",
            w==1 ? "" : ",",w,OVA_StatDelta(cl->pers.damage[w],p->weaponDamage[w]),
            OVA_StatDelta(cl->accuracy[w][0],p->weaponAccuracy[w][0]),
            OVA_StatDelta(cl->accuracy[w][1],p->weaponAccuracy[w][1]));
        Q_strcat(payload,sizeof(payload),part);
    }
    Q_strcat(payload,sizeof(payload),"]}");
    OVA_ArchiveWrite("score_phase",payload);
}

static void OVA_ArchiveRoundStart(void) {
    int i;char text[128];
    if(!ovaArchiveReady || ovaArchiveFinal)return;
    ovaArchiveRound++;
    Com_sprintf(text,sizeof(text),"{\"round\":%i,\"nativeRound\":%i,\"start\":%i}",ovaArchiveRound,level.roundNumberStarted,level.time);OVA_ArchiveWrite("round_start",text);
    for(i=0;i<MAX_CLIENTS;i++) {
        ovaArchiveRoundPlayers[i]=-1;if(i>=level.maxclients)continue;
        if(level.clients[i].pers.connected!=CON_DISCONNECTED)OVA_ArchiveRoster(i);
        if(ovaRoundPlayers[i].playing) {
            int record=ovaMatchMvpRoundRecords[i];ovaArchiveRoundPlayers[i]=OVA_ArchiveParticipant(i);
            if(record>=0 && record<OVA_MATCH_MVP_PLAYERS)ovaArchiveMvpPlayers[record]=ovaArchiveRoundPlayers[i];
        }
    }
}
void OVA_ArchiveRound(int mvp) {
    int i,w;char text[2048],part[128];
    if(!ovaArchiveReady || ovaArchiveFinal)return;
    for(i=0;i<level.maxclients;i++)if(ovaArchiveRoundPlayers[i]>=0 && ovaRoundPlayers[i].playing) {
        ovaRoundPlayer_t *p=&ovaRoundPlayers[i];
        Com_sprintf(text,sizeof(text),"{\"round\":%i,\"player\":%i,\"team\":%i,\"left\":%s,\"damage\":%i,\"kills\":%i,\"deaths\":%i,\"shots\":%i,\"hits\":%i,\"weapons\":[",
            ovaArchiveRound,ovaArchiveRoundPlayers[i]+1,p->team,p->left?"true":"false",p->damage,p->kills,p->deaths,p->shots,p->hits);
        for(w=1;w<WP_NUM_WEAPONS;w++) {
            Com_sprintf(part,sizeof(part),"%s{\"weapon\":%i,\"damage\":%i,\"shots\":%i,\"hits\":%i}",w>1?",":"",w,p->damageByWeapon[w],p->shotsByWeapon[w],p->hitsByWeapon[w]);
            if(strlen(text)+strlen(part)+3>=sizeof(text)){OVA_ArchiveFail("weapon record size");return;}Q_strcat(text,sizeof(text),part);
        }
        Q_strcat(text,sizeof(text),"]}");if(!OVA_ArchiveWrite("round_player",text))return;
    }
    Com_sprintf(text,sizeof(text),"{\"round\":%i,\"end\":%i,\"redScore\":%i,\"blueScore\":%i,\"roundMvp\":%i,\"completed\":%s}",ovaArchiveRound,level.time,level.teamScores[TEAM_RED],level.teamScores[TEAM_BLUE],mvp>=0 && mvp<MAX_CLIENTS?ovaArchiveRoundPlayers[mvp]+1:0,(!ovaRankRoundOpen && ovaRankClosedRound==ovaRankRoundSerial)?"true":"false");
    OVA_ArchiveWrite("round_end",text);
}
static void OVA_ArchiveSwap(int red,int blue) {
    char text[128];int r,b;if(!ovaArchiveReady || ovaArchiveFinal)return;
    r=OVA_ArchiveParticipant(red);b=OVA_ArchiveParticipant(blue);if(r<0 || b<0)return;
    Com_sprintf(text,sizeof(text),"{\"afterRound\":%i,\"time\":%i,\"players\":[%i,%i]}",ovaArchiveRound,level.time,r+1,b+1);OVA_ArchiveWrite("balance_swap",text);
}
static void OVA_ArchiveRaceFinish(gentity_t *ent, int route, int elapsed, const char *movementHash) {
    char text[384];
    int client = ent - g_entities;
    int record;

    if (level.intermissiontime || (ent->r.svFlags & SVF_BOT) ||
        strlen(movementHash) != 64) return;
    if (!ovaArchiveReady) OVA_ArchiveStart();
    if (!ovaArchiveReady || ovaArchiveFinal) return;
    record = OVA_ArchiveParticipant(client);
    if (record < 0) return;
    OVA_ArchiveRoster(client);
    Com_sprintf(text, sizeof(text),
        "{\"player\":%i,\"route\":%i,\"elapsedMsec\":%i,\"time\":%i,\"mapChecksum\":%i,\"entityOverrideHash\":\"%s\",\"movementHash\":\"%s\"}",
        record + 1, route, elapsed, level.time, trap_Cvar_VariableIntegerValue("sv_mapChecksum"),
        level.ovaRaceEntityOverrideHash, movementHash);
    OVA_ArchiveWrite("race_finish", text);
}

static qboolean OVA_ArchiveComplete(qboolean ranked, int mvp) {
    char text[512];

    if (!ovaArchiveReady || ovaArchiveFinal) return qfalse;
    Com_sprintf(text,sizeof(text),"{\"matchId\":%i,\"rankMatchId\":%i,\"end\":%i,\"clockSince2000UTC\":%i,\"rankEligible\":%s,\"matchMvpIdentity\":%i,\"redScore\":%i,\"blueScore\":%i,\"complete\":true}",ovaArchiveMatch,ovaRankMatch,level.time,OVA_RankWallTime(),(g_gametype.integer == GT_ELIMINATION && level.ovaRulesRankEligible)?"true":"false",mvp,level.teamScores[TEAM_RED],level.teamScores[TEAM_BLUE]);
    if(!OVA_ArchiveSubmit("match_end",text,ranked?OVA_ARCHIVE_RANKED_COMPLETE:OVA_ARCHIVE_COMPLETE))return qfalse;
    ovaArchiveFinal=qtrue;
    return qtrue;
}

static qboolean OVA_ArchiveFinish(qboolean ranked) {
    int i,j,mvp=0;char text[512];
    if(!ovaArchiveReady || ovaArchiveFinal || !ovaMatchMvpFinal)return qfalse;
    if(!ovaMatchMvpComplete){OVA_ArchiveFail("incomplete match aggregate");return qfalse;}
    if(ovaMatchMvpWinner>=0) {
        if(ovaMatchMvpWinner>=OVA_MATCH_MVP_PLAYERS || ovaArchiveMvpPlayers[ovaMatchMvpWinner]<0){OVA_ArchiveFail("unmapped Match MVP");return qfalse;}
        mvp=ovaArchiveMvpPlayers[ovaMatchMvpWinner]+1;
    }
    for(i=0;i<ovaArchiveUsed;i++) {
        ovaArchivePlayer_t *p=&ovaArchivePlayers[i];
        for(j=0;j<ovaRankUsed;j++)if(ovaRank[j].durable && p->durable && !strcmp(ovaRank[j].key,p->key))break;
        if(j==ovaRankUsed)Com_sprintf(text,sizeof(text),"{\"player\":%i,\"rankBefore\":null,\"rankAfter\":null,\"rated\":false}",i+1);
        else Com_sprintf(text,sizeof(text),"{\"player\":%i,\"rankBefore\":%i,\"rankAfter\":%i,\"placeBefore\":%i,\"placeAfter\":%i,\"rated\":%s}",i+1,ovaRankBeforeRating[j],(int)((ranked && ovaRank[j].pending)?ovaRank[j].mu:ovaRank[j].savedMu),ovaRankBeforePlace[j],ovaRankTopAfter.complete?ovaRankFinalPlaces[j]:0,(ranked && ovaRank[j].pending)?"true":"false");
        if(!OVA_ArchiveWrite("player_rank",text))return qfalse;
    }
    OVA_ArchiveTop("top10_after",&ovaRankTopAfter);
    return OVA_ArchiveComplete(ranked, mvp);
}

static void OVA_ArchiveAborted(const char *reason) {
    if(!OVA_ArchiveCanComplete())return;
    if(!OVA_ArchiveCloseAborted(reason)) {
        G_LogPrintf("OVA_MATCH_ARCHIVE: INCOMPLETE %i archive queue rejected abort\n",ovaArchiveMatch);
        ovaArchiveReady=qfalse;
    }
}
void OVA_ArchiveQueueChanged(gentity_t *ent){int id=ent-g_entities;if(id>=0 && id<MAX_CLIENTS)OVA_ArchiveRoster(id);}
