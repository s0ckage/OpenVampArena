/* Server-local Bayesian rating and independent match estimate. Parameters below
 * are operational defaults, not calibrated win probabilities. No HUD I/O.
 * .dat files stay readable through pinned pure-mode loose-file rules.
 * Persistent records use canonical big-endian integers + SHA256 in alternating
 * banks. A failed/torn replacement never overwrites the last valid bank. */
#define OVA_RANK_BANK_CODEC
#include "../qcommon/ova_rank_store.h"
#define OVA_RANK_RECORDS 256
#define OVA_RANK_INITIAL 1000.0
#define OVA_RANK_MIN 100.0
#define OVA_RANK_MAX 3000.0
#define OVA_RANK_SIGMA_INITIAL 350.0
#define OVA_RANK_SIGMA_MIN 80.0
#define OVA_RANK_SIGMA_MAX 500.0
#define OVA_RANK_RESULT_NOISE 400.0
#define OVA_RANK_LIVE_NOISE 160.0
#define OVA_RANK_RESULT_STEP 48.0 /* maximum round-result change for new prior */
#define OVA_RANK_PERF_BOUND .10 /* secondary update <=10% of result magnitude */
#define OVA_RANK_CONTRADICTION 2.0 /* standardized innovation, both directions */
#define OVA_RANK_REOPEN 300.0 /* after two consecutive contradictory rounds */
#define OVA_RANK_DAMAGE_KILL 30.0 /* damage dominates a last-hit kill */
#define OVA_RANK_DAMAGE_DEATH 15.0
#define OVA_RANK_DAMAGE_SURVIVAL 15.0
#define OVA_RANK_RELATIVE_SCALE 600.0
#define OVA_RANK_RATE_MIN_SECONDS 10.0
#define OVA_RANK_PROCESS_NOISE 20.0
#define OVA_RANK_PRIOR_INFORMATION .05
#define OVA_RANK_VOLATILITY_INITIAL 10.0
#define OVA_RANK_VOLATILITY_MAX 50.0
#define OVA_RANK_VOLATILITY_STEP 5.0
#define OVA_RANK_WEEKLY_AGING_NOISE 50.0
#define OVA_RANK_AGING_MAX_WEEKS 260.0
#define OVA_RANK_ACTIVITY_GRACE 2000
#define OVA_RANK_ACTIVITY_MIN 1000
#define OVA_NAME_WIRE_BYTES 68 /*65-byte plain label rounded to whole wire words*/
#define OVA_RANK_WIRE_WORDS (18+OVA_NAME_WIRE_BYTES/4)
#define OVA_RANK_WIRE_BYTES (OVA_RANK_WIRE_WORDS*4+64)
typedef struct {
    char key[65],name[OVA_NAME_PERSIST_CAPACITY];
    qboolean durable,blocked,pending,loading;
    int sequence,bank,matches,rounds,wins,losses,lastSeen,lastMatch,lastRound;
    double mu,sigma,live,liveSigma,volatility;
    double savedMu,savedSigma;
    int savedMatches,savedRounds,savedWins,savedLosses;
    int evidence,contradictions,contradictionSign,lastSwap;
} ovaRank_t;
typedef struct {
    qboolean used,frozen,survived;
    int record,slot,team,active,lastTick,lastIntent,kills,deaths;
    int baseDamage[WP_NUM_WEAPONS],damage[WP_NUM_WEAPONS],lastAngles[3];
    int baseShots[WP_NUM_WEAPONS][2],shots[WP_NUM_WEAPONS][2];
    double prior,priorSigma;
} ovaRankRound_t;
static ovaRank_t ovaRank[OVA_RANK_RECORDS];
static ovaRankRound_t ovaRankRound[MAX_CLIENTS];
static int ovaRankSlots[MAX_CLIENTS],ovaRankUsed,ovaRankMatch,ovaRankClosedRound,ovaRankRoundSerial;
static int ovaRankNow,ovaRankCommandAt[MAX_CLIENTS];
static int ovaRankStartedRound,ovaRankStoreGeneration;
static int ovaRankLoading,ovaRankReadAt;
static qboolean ovaRankStoreReady,ovaRankRoundOpen,ovaRankDirty;
static qboolean ovaRankFinalized,ovaRankCommitPending,ovaRankWriteFailed;
static char ovaRankPool[65];
static void OVA_ArchiveReset(void);
static void OVA_ArchiveFail(const char *reason);
static qboolean OVA_ArchiveCanComplete(void);
static void OVA_ArchiveStart(void);
static void OVA_ArchiveRoundStart(void);
static void OVA_ArchiveRoster(int id);
static void OVA_ArchiveSwap(int red,int blue);
static qboolean OVA_ArchiveFinish(qboolean ranked);
typedef struct {
    qboolean complete;
    int count,ratings[10];
    char names[10][OVA_NAME_PERSIST_CAPACITY],keys[10][65];
} ovaRankTopSnapshot_t;
static ovaRankTopSnapshot_t ovaRankTop,ovaRankTopBefore,ovaRankTopAfter;
static int ovaRankFinalPlaces[OVA_RANK_RECORDS];
static qboolean ovaRankSnapshotsStarted,ovaRankSnapshotsReady;
static int ovaRankSummaryStart;
static qboolean ovaRankCardRated[OVA_RANK_RECORDS];
static int ovaRankBeforeRating[OVA_RANK_RECORDS],ovaRankBeforePlace[OVA_RANK_RECORDS];
static int ovaRankTopAt,ovaRankTopReadAt,ovaRankPlaceCursor;
static qboolean ovaRankTopWait[MAX_CLIENTS],ovaRankTopBroadcast;
static int ovaRankPlaces[OVA_RANK_RECORDS];
/* Keep the verified map-start leaderboard in memory. This lets the match
 * ending include the exact post-commit Top10 without reading the banks. */
typedef struct {
    char key[65],name[OVA_NAME_PERSIST_CAPACITY];
    int milliRating;
} ovaRankIndexEntry_t;
static ovaRankIndexEntry_t ovaRankIndex[OVA_RANK_INDEX_LIMIT]; /* two bounded 1800-file banks */
static int ovaRankIndexCount;
static void OVA_RankTopRefresh(void);
static void OVA_RankProjectIndex(void);
static void OVA_RankAcceptIndex(void);
static void OVA_RankTopReply(int target);

static double OVA_RankClamp(double x,double lo,double hi){return x<lo?lo:x>hi?hi:x;}
/* Pinned bg_lib has no memcmp in QVM. Keep byte comparisons VM-local. */
static qboolean OVA_RankEqual(const void *a,const void *b,int count) {
    const byte *x=(const byte *)a,*y=(const byte *)b;int i;
    for(i=0;i<count;i++)if(x[i]!=y[i])return qfalse;return qtrue;
}
static int OVA_RankCount(int value){return MIN(1000000000,value+1);}
static void OVA_RankCleanName(char *name) {
    OVA_PlainPlayerName(name,OVA_NAME_PERSIST_CAPACITY,name);
}
static int OVA_RankWallTime(void) {
    qtime_t t;int y,m,days=0;static const int months[]={31,28,31,30,31,30,31,31,30,31,30,31};
    trap_RealTime(&t);y=t.tm_year+1900;
    /* Seconds since 2000, signed32 safe through2067. Invalid clocks disable aging. */
    if(y<2000 || y>2067 || t.tm_mon<0 || t.tm_mon>11 || t.tm_mday<1 || t.tm_mday>31)return 0;
    for(m=2000;m<y;m++)days+=365+(m%4==0 && (m%100!=0 || m%400==0));
    for(m=0;m<t.tm_mon;m++)days+=months[m]+(m==1 && y%4==0 && (y%100!=0 || y%400==0));
    days+=t.tm_mday-1;return days*86400+t.tm_hour*3600+t.tm_min*60+t.tm_sec;
}
static void OVA_RankWord(byte *out,int value) {
    unsigned int v=(unsigned int)value;out[0]=(byte)(v>>24);out[1]=(byte)(v>>16);out[2]=(byte)(v>>8);out[3]=(byte)v;
}
static void OVA_RankSeal(byte *wire,int bytes) {
    ovaRuleSha_t sha;char hash[65];OVA_ShaInit(&sha);OVA_ShaWrite(&sha,wire,bytes-64);OVA_ShaFinish(&sha,hash);memcpy(wire+bytes-64,hash,64);
}
/* Accept the historical exact168-byte rank record after its original seal is
 * verified. Extend only its display label; counters/rating/commit identity are
 * unchanged. Other stores retain exact-size validation. Old banks are untouched
 * until the existing alternating-bank writer makes a normal committed update. */
static qboolean OVA_RankReadPending(int status) {
    return status == -2 || status == -4;
}
static int OVA_RankReadFile(const char *path, byte *wire, int bytes) {
    int length = trap_OVA_RankStoreRead(path, wire, bytes);
    qboolean legacy = bytes == OVA_RANK_WIRE_BYTES && length == OVA_RANK_STORE_LEGACY_BYTES;
    char hash[65];
    ovaRuleSha_t sha;

    if (length <= 0) return length;
    if (length != bytes && !legacy) return -1;
    OVA_ShaInit(&sha);
    OVA_ShaWrite(&sha, wire, length - 64);
    OVA_ShaFinish(&sha, hash);
    if (!OVA_RankEqual(hash, wire + length - 64, 64)) return -1;
    if (legacy) {
        if (OVA_RankWireWord(wire) != 11927) return -1;
        memset(wire + 18*4 + MAX_NAME_LENGTH, 0, bytes - 18*4 - MAX_NAME_LENGTH);
        OVA_RankSeal(wire, bytes);
    }
    return 1;
}
static qboolean OVA_RankQueueWrite(int kind,const char *path,byte *wire,int bytes) {
    OVA_RankSeal(wire,bytes);
    return trap_OVA_RankStoreSubmit(ovaRankMatch,kind,path,wire,bytes)==bytes;
}
static void OVA_RankPath(char *out,int size,const char *key,int bank) {
    Com_sprintf(out,size,"ova_rank/v1/%s/%s.%i.dat",ovaRankPool,key,bank);
}
static qboolean OVA_RankDecode(ovaRank_t *p,const byte *wire) {
    int v[OVA_RANK_BANK_FIELDS];
    if (!OVA_RankBankFields(wire,v)) return qfalse;
    p->sequence=v[1];p->mu=v[2]/1000.0;p->sigma=v[3]/1000.0;p->matches=v[4];p->rounds=v[5];
    p->wins=v[6];p->losses=v[7];p->lastSeen=v[8];p->lastMatch=v[9];p->lastRound=v[10];p->volatility=v[11]/1000.0;
    memcpy(p->name,wire+18*4,OVA_NAME_PERSIST_CAPACITY);p->name[OVA_NAME_PERSIST_CAPACITY-1]=0;OVA_RankCleanName(p->name);
    return qtrue;
}
/* A single valid receipt is enough. A failed read is distinct from an
 * unpublished commit, which must never be mistaken for a new career. */
static int OVA_RankCommitted(int match) {
    char path[96];
    byte wire[OVA_RANK_STORE_MARKER_BYTES];
    int bank, status;
    qboolean pending = qfalse, invalid = qfalse;
    if (match < 1) return 0;
    for (bank = 0; bank < 2; ++bank) {
        Com_sprintf(path, sizeof(path), "ova_rank/v1/commits/%i.%i.dat", match, bank);
        status = OVA_RankReadFile(path, wire, sizeof(wire));
        if (status == 1 && OVA_RankWireWord(wire) == 11927 && OVA_RankWireWord(wire+4) == match) return 1;
        if (OVA_RankReadPending(status)) pending = qtrue;
        else if (status != 0) invalid = qtrue;
    }
    return pending ? -2 : invalid ? -1 : 0;
}
static void OVA_RankEncode(const ovaRank_t *p,byte *wire) {
    int i,v[OVA_RANK_WIRE_WORDS];memset(v,0,sizeof(v));v[0]=11927;v[1]=p->sequence;
    v[2]=(int)(p->mu*1000+.5);v[3]=(int)(p->sigma*1000+.5);v[4]=p->matches;v[5]=p->rounds;
    v[6]=p->wins;v[7]=p->losses;v[8]=p->lastSeen;v[9]=p->lastMatch;v[10]=p->lastRound;v[11]=(int)(p->volatility*1000+.5);
    for(i=0;i<OVA_RANK_WIRE_WORDS;i++)OVA_RankWord(wire+i*4,v[i]);
    memcpy(wire+18*4,p->name,OVA_NAME_PERSIST_CAPACITY);
}
static qboolean OVA_RankLoadWithReceipt(ovaRank_t *p) {
    int bank, state[2], receipt;
    const int generation = trap_OVA_RankStoreStatus(0);
    char path[160];
    byte wire[OVA_RANK_WIRE_BYTES];
    ovaRank_t loaded = *p, candidate;
    loaded.bank = -1;

    for (bank = 0; bank < 2; ++bank) {
        OVA_RankPath(path, sizeof(path), p->key, bank);
        state[bank] = OVA_RankReadFile(path, wire, sizeof(wire));
        if (OVA_RankReadPending(state[bank])) return qfalse;
        if (state[bank] != 1) continue;
        candidate = *p;
        if (!OVA_RankDecode(&candidate, wire)) {
            state[bank] = -1;
            continue;
        }
        if (candidate.sequence <= loaded.sequence) continue;
        receipt = OVA_RankCommitted(candidate.lastMatch);
        if (OVA_RankReadPending(receipt)) return qfalse;
        if (receipt < 0) state[bank] = -1;
        if (receipt == 1) {
            loaded = candidate;
            loaded.bank = bank;
        }
    }
    if (generation != trap_OVA_RankStoreStatus(0)) return qfalse;
    *p = loaded;
    /* Never silently replace an existing but unrecoverable rating. */
    if (p->bank < 0 && (state[0] < 0 || state[1] < 0)) {
        p->blocked = qtrue;
        G_LogPrintf("OVA_RANK_STORE: corrupt or unavailable identity record; persistence disabled for that identity\n");
    }
    if(p->lastSeen && ovaRankNow>p->lastSeen) {
        double weeks=(ovaRankNow-p->lastSeen)/604800.0;
        p->sigma=MIN(OVA_RANK_SIGMA_MAX,sqrt(p->sigma*p->sigma+MIN(weeks,OVA_RANK_AGING_MAX_WEEKS)*OVA_RANK_WEEKLY_AGING_NOISE*OVA_RANK_WEEKLY_AGING_NOISE));
    }
    p->live=p->mu;p->liveSigma=p->sigma;
    p->savedMu=p->mu;p->savedSigma=p->sigma;p->savedMatches=p->matches;p->savedRounds=p->rounds;p->savedWins=p->wins;p->savedLosses=p->losses;
    return qtrue;
}
static qboolean OVA_RankSave(ovaRank_t *p) {
    char path[160];byte wire[OVA_RANK_WIRE_BYTES];int bank=p->bank==0?1:0;
    if(!p->durable || p->blocked || !ovaRankStoreReady || p->sequence>=0x7ffffffe)return qfalse;
    p->sequence++;OVA_RankEncode(p,wire);OVA_RankPath(path,sizeof(path),p->key,bank);
    if(!OVA_RankQueueWrite(OVA_RANK_STORE_BANK,path,wire,OVA_RANK_STORE_BANK_BYTES)) {
        p->sequence--;p->blocked=qtrue;G_LogPrintf("OVA_RANK_STORE: writer rejected bank; previous bank retained\n");return qfalse;
    }
    p->bank=bank;return qtrue;
}
static qboolean OVA_RankGuid(const char *guid,char key[65]) {
    int i;char lower[33];ovaRuleSha_t sha;
    if(strlen(guid)!=32)return qfalse;
    for(i=0;i<32;i++){char c=guid[i];if(c>='A' && c<='F')c+=32;if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return qfalse;lower[i]=c;}
    lower[32]=0;
    /* Empty or uninitialized installation IDs are session-only. */
    if(!strcmp(lower,"00000000000000000000000000000000") ||
       !strcmp(lower,"ffffffffffffffffffffffffffffffff"))return qfalse;
    OVA_ShaInit(&sha);OVA_ShaString(&sha,"OVA_SERVER_LOCAL_GUID_V1");OVA_ShaString(&sha,lower);OVA_ShaFinish(&sha,key);return qtrue;
}
qboolean OVA_CommunicationKey(int id,char key[65]) {
    int i;key[0]=0;
    if(id<0 || id>=level.maxclients || level.clients[id].pers.connected!=CON_CONNECTED ||
       (g_entities[id].r.svFlags&SVF_BOT))return qfalse;
    for(i=0;i<level.maxclients;i++)if(i!=id && level.clients[i].pers.connected!=CON_DISCONNECTED &&
       !Q_stricmp(level.clients[id].pers.guid,level.clients[i].pers.guid))return qfalse;
    return OVA_RankGuid(level.clients[id].pers.guid,key);
}
qboolean OVA_CommunicationEqual(const void *a,const void *b,int bytes) {return OVA_RankEqual(a,b,bytes);}
void OVA_CommunicationHash(const void *data,int bytes,char hash[65]) {
    ovaRuleSha_t sha;OVA_ShaInit(&sha);OVA_ShaWrite(&sha,data,bytes);OVA_ShaFinish(&sha,hash);
}
static void OVA_RankResetIndex(void) {
    ovaRankTopAt=ovaRankTopReadAt=ovaRankIndexCount=0;
    ovaRankPlaceCursor=-1;
    memset(&ovaRankTop,0,sizeof(ovaRankTop));
    memset(ovaRankPlaces,0,sizeof(ovaRankPlaces));
}
void OVA_InitRankLive(void) {
    int i;memset(ovaRank,0,sizeof(ovaRank));memset(ovaRankRound,0,sizeof(ovaRankRound));memset(ovaRankCommandAt,0,sizeof(ovaRankCommandAt));
    for(i=0;i<MAX_CLIENTS;i++)ovaRankSlots[i]=-1;
    ovaRankUsed=ovaRankMatch=ovaRankClosedRound=ovaRankRoundSerial=0;
    ovaRankLoading=ovaRankReadAt=0;
    ovaRankStoreReady=ovaRankRoundOpen=qfalse;ovaRankDirty=qtrue;ovaRankPool[0]=0;ovaRankNow=OVA_RankWallTime();
    OVA_RankResetIndex();
    memset(ovaRankTopWait,0,sizeof(ovaRankTopWait));ovaRankTopBroadcast=qfalse;
    ovaRankStartedRound=-1;
    ovaRankStoreGeneration=trap_OVA_RankStoreStatus(0);
    ovaRankFinalized=ovaRankCommitPending=ovaRankWriteFailed=qfalse;
    memset(&ovaRankTopBefore,0,sizeof(ovaRankTopBefore));
    memset(&ovaRankTopAfter,0,sizeof(ovaRankTopAfter));
    ovaRankSnapshotsStarted=ovaRankSnapshotsReady=qfalse;OVA_ArchiveReset();
    memset(ovaRankCardRated,0,sizeof(ovaRankCardRated));
    ovaRankSummaryStart=0;memset(ovaRankBeforeRating,0,sizeof(ovaRankBeforeRating));memset(ovaRankBeforePlace,0,sizeof(ovaRankBeforePlace));
}
static void OVA_RankPoolReady(void) {
    int i;
    if(!strcmp(ovaRankPool,level.ovaRuleHash))return;
    /* Pre-match profile changes invalidate the cache; locked match hash remains
     * stable even if eligibility later drops. Never combine incompatible pools. */
    Q_strncpyz(ovaRankPool,level.ovaRuleHash,sizeof(ovaRankPool));
    OVA_RankResetIndex();
    memset(ovaRank,0,sizeof(ovaRank));ovaRankUsed=0;for(i=0;i<MAX_CLIENTS;i++)ovaRankSlots[i]=-1;
    ovaRankLoading=ovaRankReadAt=0;
}
static int OVA_RankCachedPlace(const ovaRank_t *p) {
    int i,place=1,value=(int)(p->savedMu*1000+.5);
    if(!ovaRankTopAt || !ovaRankTop.complete || !p->durable || p->blocked || !p->savedRounds)return 0;
    for(i=0;i<ovaRankIndexCount;i++)if(ovaRankIndex[i].milliRating>value)place++;
    return place;
}
static void OVA_RankPollProfiles(void) {
    int rec, slot;
    if (!ovaRankLoading || level.time < ovaRankReadAt) return;
    ovaRankReadAt = level.time + 100;
    for (rec = 0; rec < ovaRankUsed; ++rec) {
        ovaRank_t *profile = &ovaRank[rec];
        char name[OVA_NAME_PERSIST_CAPACITY];
        if (!profile->loading) continue;
        Q_strncpyz(name, profile->name, sizeof(name));
        if (!OVA_RankLoadWithReceipt(profile)) continue;
        Q_strncpyz(profile->name, name, sizeof(profile->name));
        profile->loading = qfalse;
        --ovaRankLoading;
        ovaRankPlaces[rec] = OVA_RankCachedPlace(profile);
        ovaRankBeforeRating[rec] = (int)profile->savedMu;
        ovaRankBeforePlace[rec] = ovaRankPlaces[rec];
        /* A late read can still supply the real prior for this open round. */
        if (ovaRankRoundOpen) for (slot = 0; slot < level.maxclients; ++slot) {
            ovaRankRound_t *round = &ovaRankRound[slot];
            if (!round->used || round->record != rec) continue;
            round->prior = profile->savedMu;
            round->priorSigma = profile->savedSigma;
        }
        ovaRankDirty = qtrue;
    }
}
static int OVA_RankAttach(int id) {
    char key[65];int i,j,choice=-1,oldest=0x7fffffff;gclient_t *cl=&level.clients[id];qboolean durable;
    if(!OVA_ENABLED(OVA_MOD_RANKING) && !g_ovaBalanceEnable.integer)return -1;
    if(ovaRankSlots[id]>=0)return ovaRankSlots[id];
    if(cl->pers.connected!=CON_CONNECTED || (g_entities[id].r.svFlags&SVF_BOT))return -1;
    durable=OVA_ENABLED(OVA_MOD_RANKING) && OVA_RankGuid(cl->pers.guid,key);
    if(durable) {
        for(i=0;i<level.maxclients;i++)if(i!=id && level.clients[i].pers.connected!=CON_DISCONNECTED &&
            !Q_stricmp(cl->pers.guid,level.clients[i].pers.guid))durable=qfalse;
        if(durable)for(i=0;i<ovaRankUsed;i++)if(ovaRank[i].durable && !strcmp(ovaRank[i].key,key)){ovaRankSlots[id]=i;return i;}
    }
    if(ovaRankUsed<OVA_RANK_RECORDS)i=ovaRankUsed++;
    else {
        /* Bounded cache reuse only after departure AND completion of any frozen
         * round segment. Disk records remain intact; high join churn cannot
         * exhaust live estimates permanently until the next map. */
        for(i=0;i<ovaRankUsed;i++) {
            if(ovaRank[i].pending)continue;
            for(j=0;j<level.maxclients;j++)if((ovaRankSlots[j]==i && level.clients[j].pers.connected!=CON_DISCONNECTED) ||
                (ovaRankRoundOpen && ovaRankRound[j].used && ovaRankRound[j].record==i))break;
            if(j==level.maxclients && ovaRank[i].lastSeen<=oldest){oldest=ovaRank[i].lastSeen;choice=i;}
        }
        if(choice<0)return -1;i=choice;
        for(j=0;j<level.maxclients;j++)if(ovaRankSlots[j]==i)ovaRankSlots[j]=-1;
        if(ovaRank[i].loading)--ovaRankLoading;
        memset(&ovaRank[i],0,sizeof(ovaRank[i]));
    }
    ovaRankSlots[id]=i;ovaRank[i].durable=durable;ovaRankPlaces[i]=0;
    ovaRank[i].mu=ovaRank[i].live=OVA_RANK_INITIAL;ovaRank[i].sigma=ovaRank[i].liveSigma=OVA_RANK_SIGMA_INITIAL;
    ovaRank[i].savedMu=OVA_RANK_INITIAL;ovaRank[i].savedSigma=OVA_RANK_SIGMA_INITIAL;
    ovaRank[i].volatility=OVA_RANK_VOLATILITY_INITIAL;ovaRank[i].bank=-1;ovaRank[i].lastSwap=-1000;
    if(durable){Q_strncpyz(ovaRank[i].key,key,sizeof(ovaRank[i].key));ovaRank[i].loading=qtrue;ovaRankLoading++;}
    ovaRankPlaces[i]=OVA_RankCachedPlace(&ovaRank[i]);
    OVA_PlainPlayerName(ovaRank[i].name,sizeof(ovaRank[i].name),cl->pers.ovaPlainName);
    ovaRankBeforeRating[i]=(int)ovaRank[i].savedMu;ovaRankBeforePlace[i]=0;
    return i;
}
void OVA_RankRosterChanged(gentity_t *ent) {
    int id=ent-g_entities;if(g_gametype.integer!=GT_ELIMINATION || id<0 || id>=MAX_CLIENTS)return;
    if(ent->client->pers.connected==CON_DISCONNECTED) {
        ovaRankSlots[id]=-1;
        ovaRankTopWait[id]=qfalse;
    }
    else if(ent->client->pers.connected==CON_CONNECTED) {
        OVA_RankPoolReady();OVA_RankAttach(id);
    }
    G_LogPrintf("OVA_RANK_ROSTER: match %i round %i client %i team %i connection %i\n",ovaRankMatch,ovaRankRoundSerial,id,ent->client->sess.sessionTeam,ent->client->pers.connected);
    OVA_ArchiveRoster(id);
    ovaRankDirty=qtrue; /* coalesced once at the next server transition */
}
void OVA_RankPlayerLeaving(gentity_t *ent) {
    int id=ent-g_entities;ovaRankRound_t *p;
    if(id<0 || id>=MAX_CLIENTS || !ovaRankRoundOpen)return;p=&ovaRankRound[id];
    if(!p->used || p->frozen)return;
    /* Stats frozen before native disconnect suicide or slot/session reuse. */
    {int w;for(w=1;w<WP_NUM_WEAPONS;w++) {
        p->damage[w]=OVA_StatDelta(ent->client->pers.damage[w],p->baseDamage[w]);
        p->shots[w][0]=OVA_StatDelta(ent->client->accuracy[w][0],p->baseShots[w][0]);
        p->shots[w][1]=MIN(p->shots[w][0],OVA_StatDelta(ent->client->accuracy[w][1],p->baseShots[w][1]));
    }}
    p->survived=qfalse;p->frozen=qtrue;
}
void OVA_RankRoundStarted(void) {
    int i;
    if(g_gametype.integer!=GT_ELIMINATION)return;
    if(ovaRankStartedRound==level.ovaVisualRoundId)return;
    ovaRankStartedRound=level.ovaVisualRoundId;
    OVA_RankPoolReady();
    if(!ovaRankMatch && level.ovaRulesRankEligible) {
        ovaRankMatch=trap_OVA_RankStoreReserve();
        ovaRankStoreReady=ovaRankMatch>0;
        if(ovaRankStoreReady) {
            int generation=trap_OVA_RankStoreStatus(0);
            if(generation!=ovaRankStoreGeneration) {
                /* A previous map may have loaded the index before its predecessor
                 * committed. Re-read the committed banks before using that prior. */
                ovaRankStoreGeneration=generation;
                ovaRankPool[0]=0;
                OVA_RankPoolReady();
            }
        } else {
            ovaRankMatch=-1;
            G_LogPrintf("OVA_RANK_STORE: match id unavailable; persistent updates disabled, live analysis continues\n");
        }
    }
    ovaRankRoundSerial++;ovaRankClosedRound=0;ovaRankRoundOpen=qtrue;memset(ovaRankRound,0,sizeof(ovaRankRound));
    for(i=0;i<level.maxclients;i++) {
        int rec;gclient_t *cl=&level.clients[i];ovaRankRound_t *p=&ovaRankRound[i];
        if(cl->pers.connected!=CON_CONNECTED || (cl->sess.sessionTeam!=TEAM_RED && cl->sess.sessionTeam!=TEAM_BLUE))continue;
        rec=OVA_RankAttach(i);if(rec<0)continue;p->used=qtrue;p->record=rec;p->slot=i;p->team=cl->sess.sessionTeam;
        OVA_PlainPlayerName(ovaRank[rec].name,sizeof(ovaRank[rec].name),cl->pers.ovaPlainName);
        p->prior=ovaRank[rec].savedMu;p->priorSigma=ovaRank[rec].savedSigma;p->lastTick=level.time;p->lastIntent=level.time-OVA_RANK_ACTIVITY_GRACE-1;
        memcpy(p->lastAngles,cl->pers.cmd.angles,sizeof(p->lastAngles));
        memcpy(p->baseDamage,cl->pers.damage,sizeof(p->baseDamage));memcpy(p->baseShots,cl->accuracy,sizeof(p->baseShots));
    }
    OVA_RankTopRefresh(); /* Once at round event, never from score/HUD draw. */
    if(!ovaRankSnapshotsStarted) {
        ovaRankTopBefore=ovaRankTop;
        ovaRankSnapshotsStarted=qtrue;OVA_ArchiveStart();
    }
    OVA_ArchiveRoundStart();
    for(i=0;i<ovaRankUsed;i++)if(!ovaRankBeforePlace[i] && ovaRank[i].savedRounds)ovaRankBeforePlace[i]=ovaRankTop.complete?ovaRankPlaces[i]:0;
    ovaRankDirty=qtrue;
}
void OVA_RankActivity(gentity_t *ent,const usercmd_t *cmd) {
    int id=ent-g_entities,dt;ovaRankRound_t *p;
    if(id<0 || id>=MAX_CLIENTS || !ovaRankRoundOpen || !level.ovaVisualRoundActive || level.ovaRoundResetAt ||
       level.warmupTime || level.timeout || level.intermissiontime)return;
    p=&ovaRankRound[id];if(!p->used || p->frozen || ent->client->isEliminated || ent->health<=0)return;
    dt=MAX(0,MIN(200,level.time-p->lastTick));p->lastTick=level.time;
    if(cmd->forwardmove || cmd->rightmove || cmd->upmove || (cmd->buttons&BUTTON_ATTACK) || !OVA_RankEqual(p->lastAngles,cmd->angles,sizeof(p->lastAngles)))p->lastIntent=level.time;
    memcpy(p->lastAngles,cmd->angles,sizeof(p->lastAngles));
    if(level.time-p->lastIntent<=OVA_RANK_ACTIVITY_GRACE)p->active=MIN(3600000,p->active+dt);
}
void OVA_RankDeath(gentity_t *dead,gentity_t *attacker) {
    int id=dead-g_entities,a;ovaRankRound_t *p;
    if(!ovaRankRoundOpen || !level.ovaVisualRoundActive || level.ovaRoundResetAt || id<0 || id>=MAX_CLIENTS)return;
    p=&ovaRankRound[id];if(!p->used || p->frozen)return;p->deaths=MIN(1000,p->deaths+1);
    if(!attacker || !attacker->client || attacker==dead)return;
    a=attacker-g_entities;if(a<0 || a>=MAX_CLIENTS || !ovaRankRound[a].used || ovaRankRound[a].frozen || ovaRankRound[a].team==p->team)return;
    ovaRankRound[a].kills=MIN(1000,ovaRankRound[a].kills+1);
}
qboolean OVA_RankLiveSkill(int id,double *skill,double *uncertainty,int *lastSwap) {
    int rec;
    if(id<0 || id>=level.maxclients || !skill || !uncertainty || !lastSwap)return qfalse;
    OVA_RankPoolReady();rec=OVA_RankAttach(id);
    if(rec<0 || rec>=ovaRankUsed || ovaRank[rec].loading || ovaRank[rec].blocked)return qfalse;
    /* A partial load or invalid estimate must not trigger a team move. */
    if(!(ovaRank[rec].live>=OVA_RANK_MIN && ovaRank[rec].live<=OVA_RANK_MAX &&
         ovaRank[rec].liveSigma>=OVA_RANK_SIGMA_MIN && ovaRank[rec].liveSigma<=OVA_RANK_SIGMA_MAX))return qfalse;
    *skill=ovaRank[rec].live;*uncertainty=ovaRank[rec].liveSigma;*lastSwap=ovaRank[rec].lastSwap;return qtrue;
}
void OVA_RankPairMoved(int red,int blue) {
    int r=ovaRankSlots[red],b=ovaRankSlots[blue];OVA_ArchiveSwap(red,blue);
    if(r>=0)ovaRank[r].lastSwap=ovaRankRoundSerial;if(b>=0)ovaRank[b].lastSwap=ovaRankRoundSerial;
    G_LogPrintf("OVA_RANK_ROSTER: match %i after round %i swap %i %i\n",ovaRankMatch,ovaRankRoundSerial,red,blue);ovaRankDirty=qtrue;
}
static void OVA_RankAdapt(ovaRank_t *p,double observed) {
    double innovation=observed-p->live,variance=p->liveSigma*p->liveSigma+OVA_RANK_LIVE_NOISE*OVA_RANK_LIVE_NOISE,gain;
    int sign=innovation>0?1:-1;
    if(fabs(innovation)>OVA_RANK_CONTRADICTION*sqrt(variance)) {
        p->contradictions=p->contradictionSign==sign?p->contradictions+1:1;p->contradictionSign=sign;
        if(p->contradictions>=2){p->liveSigma=MAX(p->liveSigma,OVA_RANK_REOPEN);p->volatility=MIN(OVA_RANK_VOLATILITY_MAX,p->volatility+OVA_RANK_VOLATILITY_STEP);}
    } else p->contradictions=0;
    /* Process noise allows temporary form to adapt even after many observations. */
    variance=p->liveSigma*p->liveSigma+OVA_RANK_PROCESS_NOISE*OVA_RANK_PROCESS_NOISE+p->volatility*p->volatility;
    gain=variance/(variance+OVA_RANK_LIVE_NOISE*OVA_RANK_LIVE_NOISE);
    p->live=OVA_RankClamp(p->live+gain*innovation,OVA_RANK_MIN,OVA_RANK_MAX);
    p->liveSigma=OVA_RankClamp(sqrt((1-gain)*variance),OVA_RANK_SIGMA_MIN,OVA_RANK_SIGMA_MAX);p->evidence++;
}
static qboolean OVA_RankAudit(const ovaRankRound_t *round,const ovaRank_t *p,int result,double before) {
    char text[OVA_RANK_STORE_AUDIT_BYTES],part[96],path[200],hash[65];ovaRuleSha_t sha;int w,length;
    /* Immutable, per-player/round receipt. Separate from awards; no MVP bonus.
     * Result record includes historical team, active time and weapon evidence. */
    Com_sprintf(text,sizeof(text),"OVA_RANK_HISTORY_V1 PROVISIONAL %i %i %s %s %s %i %i %i %i %i %i %i %i\n",
        ovaRankMatch,ovaRankRoundSerial,level.ovaRuleProfile,ovaRankPool,p->key,round->team,round->active,result,
        (int)(before*1000),(int)(p->mu*1000),(int)(p->sigma*1000),round->kills,round->deaths);
    for(w=1;w<WP_NUM_WEAPONS;w++){Com_sprintf(part,sizeof(part),"W %i %i %i %i\n",w,round->damage[w],round->shots[w][0],round->shots[w][1]);Q_strcat(text,sizeof(text),part);}
    OVA_ShaInit(&sha);OVA_ShaString(&sha,text);OVA_ShaFinish(&sha,hash);Q_strcat(text,sizeof(text),hash);Q_strcat(text,sizeof(text),"\n");
    Com_sprintf(path,sizeof(path),"ova_rank/history/%s/%i_%i_%s.dat",ovaRankPool,ovaRankMatch,ovaRankRoundSerial,p->key);
    length=(int)strlen(text);
    return trap_OVA_RankStoreSubmit(ovaRankMatch,OVA_RANK_STORE_AUDIT,path,text,length)==length;
}
void OVA_RankRoundFinished(void) {
    int i,w,result,counts[TEAM_NUM_TEAMS]={0};double contribution[MAX_CLIENTS],total=0,enemyEvidence=0,prior[TEAM_NUM_TEAMS]={0};
    qboolean rated=level.ovaRulesRankEligible && ovaRankStoreReady && !ovaRankWriteFailed && OVA_ArchiveCanComplete();
    if(!ovaRankRoundOpen || ovaRankClosedRound==ovaRankRoundSerial)return;
    ovaRankClosedRound=ovaRankRoundSerial;ovaRankRoundOpen=qfalse;ovaRankNow=OVA_RankWallTime();
    for(i=0;i<level.maxclients;i++) {
        ovaRankRound_t *p=&ovaRankRound[i];double damage=0,seconds;
        contribution[i]=0;if(!p->used)continue;
        if(!p->frozen){p->survived=!level.clients[i].isEliminated && g_entities[i].health>0;
            for(w=1;w<WP_NUM_WEAPONS;w++) {
                p->damage[w]=OVA_StatDelta(level.clients[i].pers.damage[w],p->baseDamage[w]);
                p->shots[w][0]=OVA_StatDelta(level.clients[i].accuracy[w][0],p->baseShots[w][0]);
                p->shots[w][1]=MIN(p->shots[w][0],OVA_StatDelta(level.clients[i].accuracy[w][1],p->baseShots[w][1]));
            }}
        if(p->active<OVA_RANK_ACTIVITY_MIN)continue;
        for(w=1;w<WP_NUM_WEAPONS;w++)damage+=p->damage[w];
        enemyEvidence+=damage+OVA_RANK_DAMAGE_KILL*p->kills;
        seconds=MAX(OVA_RANK_RATE_MIN_SECONDS,p->active/1000.0); /* tiny active bursts cannot inflate DPM */
        contribution[i]=MAX(0.0,damage+OVA_RANK_DAMAGE_KILL*p->kills-OVA_RANK_DAMAGE_DEATH*p->deaths+
            (p->survived?OVA_RANK_DAMAGE_SURVIVAL:0))/sqrt(seconds);
        total+=contribution[i];counts[p->team]++;prior[p->team]+=p->prior;
    }
    if (rated) for (i = 0; i < level.maxclients; ++i) {
        const ovaRankRound_t *round = &ovaRankRound[i];
        if (round->used && round->active >= OVA_RANK_ACTIVITY_MIN &&
            (ovaRank[round->record].loading || ovaRank[round->record].blocked)) {
            rated = qfalse;
            ovaRankWriteFailed = qtrue;
            G_LogPrintf("OVA_RANK_STORE: prior unavailable at round close; rating transaction withheld\n");
            break;
        }
    }
    if(rated && (!counts[TEAM_RED] || !counts[TEAM_BLUE]))
        G_LogPrintf("OVA_RANK_ROUND: match %i round %i insufficient active roster red=%i blue=%i\n",
            ovaRankMatch,ovaRankRoundSerial,counts[TEAM_RED],counts[TEAM_BLUE]);
    for(i=0;i<level.maxclients;i++) {
        ovaRankRound_t *round=&ovaRankRound[i];ovaRank_t *p;int team,other;double observed,expected,outcome,gain,step,before,perf;
        if(!round->used || round->active<OVA_RANK_ACTIVITY_MIN || !counts[TEAM_RED] || !counts[TEAM_BLUE])continue;
        p=&ovaRank[round->record];team=round->team;other=team==TEAM_RED?TEAM_BLUE:TEAM_RED;
        if(total>0 && enemyEvidence>0) {
            /* Match-relative rate/contribution, centered on the historical roster
             * mean. Team totals alone cannot make every player a strong outlier. */
            observed=(prior[TEAM_RED]+prior[TEAM_BLUE])/(counts[TEAM_RED]+counts[TEAM_BLUE])+
                OVA_RANK_RELATIVE_SCALE*(contribution[i]*(counts[TEAM_RED]+counts[TEAM_BLUE])/total-1.0);
            observed=OVA_RankClamp(observed,OVA_RANK_MIN,OVA_RANK_MAX);OVA_RankAdapt(p,observed);
        }
        result=level.teamScores[team]>ovaMvpScores[team]?1:level.teamScores[other]>ovaMvpScores[other]?0:2;
        if(!rated || !p->durable || p->blocked || (p->lastMatch==ovaRankMatch && p->lastRound>=ovaRankRoundSerial))continue;
        before=p->mu;outcome=result==2?.5:(double)result;
        /* Uncertainty-aware team result likelihood. Internal probability only;
         * not advertised as a calibrated public win chance. */
        {double difference=prior[team]/counts[team]-prior[other]/counts[other];
        expected=.5+.5*difference/sqrt(difference*difference+OVA_RANK_RESULT_NOISE*OVA_RANK_RESULT_NOISE);}
        gain=p->sigma*p->sigma/(p->sigma*p->sigma+OVA_RANK_RESULT_NOISE*OVA_RANK_RESULT_NOISE);
        step=OVA_RANK_RESULT_STEP*gain*(outcome-expected);
        perf=total>0 && enemyEvidence>0?OVA_RankClamp(contribution[i]*(counts[TEAM_RED]+counts[TEAM_BLUE])/total-1,-1,1):0;
        /* Bounded secondary evidence cannot reverse a result update or farm a
         * bonus when the primary change is zero. Award status never enters. */
        p->mu=OVA_RankClamp(p->mu+step+fabs(step)*OVA_RANK_PERF_BOUND*perf,OVA_RANK_MIN,OVA_RANK_MAX);
        p->sigma=OVA_RankClamp(sqrt((1-OVA_RANK_PRIOR_INFORMATION*gain)*p->sigma*p->sigma+p->volatility*p->volatility),OVA_RANK_SIGMA_MIN,OVA_RANK_SIGMA_MAX);
        p->rounds=OVA_RankCount(p->rounds);if(result==1)p->wins=OVA_RankCount(p->wins);if(result==0)p->losses=OVA_RankCount(p->losses);
        if(p->lastMatch!=ovaRankMatch)p->matches=OVA_RankCount(p->matches);
        p->lastMatch=ovaRankMatch;p->lastRound=ovaRankRoundSerial;p->lastSeen=ovaRankNow;
        if(OVA_RankAudit(round,p,result,before))p->pending=qtrue;
        else {ovaRankWriteFailed=qtrue;G_LogPrintf("OVA_RANK_HISTORY: writer rejected round evidence; previous rating banks retained\n");}
    }
    ovaRankDirty=qtrue;
}
static void OVA_RankCompleteMatch(qboolean ready) {
    int i;
    ovaRankCommitPending=qfalse;
    for(i=0;i<ovaRankUsed;i++) {
        ovaRank_t *p=&ovaRank[i];
        if(ready){p->savedMu=p->mu;p->savedSigma=p->sigma;p->savedMatches=p->matches;p->savedRounds=p->rounds;p->savedWins=p->wins;p->savedLosses=p->losses;}
        else {p->mu=p->savedMu;p->sigma=p->savedSigma;p->matches=p->savedMatches;p->rounds=p->savedRounds;p->wins=p->savedWins;p->losses=p->savedLosses;}
        ovaRankCardRated[i]=ready && p->pending;
        p->pending=qfalse;
    }
    G_LogPrintf("OVA_RANK_MATCH: %i %s\n",ovaRankMatch,ready?"COMMITTED":"UNRANKED_OR_NOT_COMMITTED");
    if(!ready) {
        ovaRankTopAfter=ovaRankTop;
        memcpy(ovaRankFinalPlaces,ovaRankPlaces,sizeof(ovaRankFinalPlaces));
    }
    ovaRankSnapshotsReady=ovaRankSnapshotsStarted;ovaRankSummaryStart=level.time;
}

void OVA_RankMatchFinished(void) {
    int i;qboolean ready,hasUpdates=qfalse;
    if(g_gametype.integer!=GT_ELIMINATION || ovaRankFinalized)return;
    if(level.ovaRulesRankEligible && !OVA_RecordPolicyValid())
        OVA_InvalidateRankRules("Server record policy changed");
    ovaRankFinalized=qtrue;
    ready=level.ovaRulesRankEligible && ovaRankStoreReady && ovaRankMatch>0 && !ovaRankWriteFailed && OVA_ArchiveCanComplete();
    if(ready)for(i=0;i<ovaRankUsed;i++)if(ovaRank[i].blocked && ovaRank[i].rounds>ovaRank[i].savedRounds){ready=qfalse;break;}
    if(ready) {
        /* Commit is FIFO behind all audits and inactive player banks. */
        for(i=0;i<ovaRankUsed;i++)if(ovaRank[i].pending) {
            if(!OVA_RankSave(&ovaRank[i]))break;
            hasUpdates=qtrue;
        }
        if(i==ovaRankUsed && hasUpdates) {
            OVA_RankProjectIndex();
            if(OVA_ArchiveFinish(qtrue)) {
                ovaRankCommitPending=qtrue;
                return;
            }
        }
    }
    OVA_RankCompleteMatch(qfalse);
    OVA_ArchiveFinish(qfalse);
}

void OVA_RankPollCommit(void) {
    int status;
    OVA_RankPollProfiles();
    if(!ovaRankCommitPending) {
        /* Idle index: no pool hash comparison or sorting on every server tick. */
        if(ovaRankPlaceCursor>=0 || (!ovaRankTopAt && level.time>=ovaRankTopReadAt))
            OVA_RankTopRefresh();
        return;
    }
    status=trap_OVA_RankStoreStatus(ovaRankMatch);
    if(!status)return;
    if(status>0)OVA_RankAcceptIndex();
    else OVA_ArchiveFail("rank finalization rejected");
    OVA_RankCompleteMatch(status>0);
    OVA_SendRankSummary(-1);
}

qboolean OVA_RankTakeAnalysisEvent(void) {
    if(!ovaRankDirty)return qfalse;ovaRankDirty=qfalse;return qtrue;
}
int OVA_RankCurrentRound(void){return ovaRankRoundSerial;}
static void OVA_RankIndexSet(ovaRankIndexEntry_t *entry,const ovaRank_t *p) {
    Q_strncpyz(entry->key,p->key,sizeof(entry->key));
    Q_strncpyz(entry->name,p->name[0]?p->name:"PLAYER",sizeof(entry->name));
    entry->milliRating=(int)(p->mu*1000+.5);
}

static void OVA_RankTopAdd(ovaRankTopSnapshot_t *top,const ovaRankIndexEntry_t *entry) {
    int i,j,rating=entry->milliRating/1000;
    for(i=0;i<top->count && top->ratings[i]>=rating;i++);
    if(i>=10)return;
    for(j=MIN(9,top->count);j>i;j--) {
        top->ratings[j]=top->ratings[j-1];
        Q_strncpyz(top->names[j],top->names[j-1],sizeof(top->names[j]));
        Q_strncpyz(top->keys[j],top->keys[j-1],sizeof(top->keys[j]));
    }
    top->ratings[i]=rating;
    Q_strncpyz(top->names[i],entry->name,sizeof(top->names[i]));
    Q_strncpyz(top->keys[i],entry->key,sizeof(top->keys[i]));
    if(top->count<10)top->count++;
}

static void OVA_RankFlushTopReplies(void) {
    int slot;
    if (ovaRankTopBroadcast) {
        OVA_RankTopReply(-1);
        ovaRankTopBroadcast=qfalse;
        memset(ovaRankTopWait,0,sizeof(ovaRankTopWait));
        return;
    }
    for (slot=0;slot<level.maxclients;++slot) {
        if (!ovaRankTopWait[slot]) continue;
        ovaRankTopWait[slot]=qfalse;
        if (level.clients[slot].pers.connected==CON_CONNECTED) OVA_RankTopReply(slot);
    }
}

static void OVA_RankFinishPlaces(void) {
    int left=4;
    if (ovaRankPlaceCursor<0) return;
    while (left-- && ovaRankPlaceCursor<ovaRankUsed) {
        int record=ovaRankPlaceCursor++;
        ovaRankPlaces[record]=OVA_RankCachedPlace(&ovaRank[record]);
        if (ovaRankSnapshotsStarted && !ovaRankFinalized && !ovaRankBeforePlace[record])
            ovaRankBeforePlace[record]=ovaRankPlaces[record];
    }
    if (ovaRankPlaceCursor<ovaRankUsed) return;
    ovaRankPlaceCursor=-1;
    if (ovaRankSnapshotsReady && !ovaRankTopAfter.complete) {
        ovaRankTopAfter=ovaRankTop;
        memcpy(ovaRankFinalPlaces,ovaRankPlaces,sizeof(ovaRankFinalPlaces));
        OVA_SendRankSummary(-1);
    }
    ovaRankDirty=qtrue;
}

static void OVA_RankTopRefresh(void) {
    int n,i;
    byte rows[OVA_RANK_INDEX_CHUNK * OVA_RANK_INDEX_ROW_BYTES];
    if (!OVA_ENABLED(OVA_MOD_RANKING) || !ovaRankPool[0] || strcmp(ovaRankPool,level.ovaRuleHash)) return;
    if (ovaRankTopAt) {
        OVA_RankFinishPlaces();
        return;
    }
    if (level.time<ovaRankTopReadAt) return;
    ovaRankTopReadAt=level.time+20;
    n=trap_OVA_RankIndexRead(ovaRankPool,ovaRankIndexCount,rows,OVA_RANK_INDEX_CHUNK);
    if (n==-2) return;
    if (n==-3) {
        OVA_RankResetIndex();
        return;
    }
    if (n<0 || n>OVA_RANK_INDEX_CHUNK || n>OVA_RANK_INDEX_LIMIT-ovaRankIndexCount) {
        OVA_RankResetIndex();
        ovaRankTopAt=1;
        OVA_RankFlushTopReplies();
        return;
    }
    for (i=0;i<n;++i) {
        const byte *wire=rows+i*OVA_RANK_INDEX_ROW_BYTES;
        ovaRankIndexEntry_t *entry=&ovaRankIndex[ovaRankIndexCount++];
        entry->milliRating=OVA_RankWireWord(wire);
        memcpy(entry->key,wire+4,64);
        entry->key[64]=0;
        memcpy(entry->name,wire+68,sizeof(entry->name));
        entry->name[sizeof(entry->name)-1]=0;
        OVA_RankCleanName(entry->name);
        if (!entry->name[0]) Q_strncpyz(entry->name,"PLAYER",sizeof(entry->name));
        OVA_RankTopAdd(&ovaRankTop,entry);
    }
    if (n) return;
    ovaRankTopAt=1;
    ovaRankTop.complete=qtrue;
    if (ovaRankSnapshotsStarted && !ovaRankFinalized && !ovaRankTopBefore.complete)
        ovaRankTopBefore=ovaRankTop;
    ovaRankPlaceCursor=0;
    OVA_RankFlushTopReplies();
}

static void OVA_RankProjectEntry(const ovaRankIndexEntry_t *entry,const int *ratings) {
    int i;
    OVA_RankTopAdd(&ovaRankTopAfter,entry);
    for(i=0;i<ovaRankUsed;i++)if(ratings[i] && entry->milliRating>ratings[i])ovaRankFinalPlaces[i]++;
}

static void OVA_RankProjectIndex(void) {
    int i,j,ratings[OVA_RANK_RECORDS],newRows=0;
    qboolean seen[OVA_RANK_RECORDS];
    ovaRankIndexEntry_t entry;

    memset(&ovaRankTopAfter,0,sizeof(ovaRankTopAfter));
    memset(ovaRankFinalPlaces,0,sizeof(ovaRankFinalPlaces));
    if(!ovaRankTop.complete)return;
    memset(seen,0,sizeof(seen));
    for(i=0;i<ovaRankUsed;i++) {
        const ovaRank_t *p=&ovaRank[i];
        ratings[i]=p->durable && !p->blocked && (p->pending?p->rounds:p->savedRounds)
            ? (int)((p->pending?p->mu:p->savedMu)*1000+.5) : 0;
        if(ratings[i])ovaRankFinalPlaces[i]=1;
    }
    for(i=0;i<ovaRankIndexCount;i++) {
        const ovaRankIndexEntry_t *row=&ovaRankIndex[i];
        for(j=0;j<ovaRankUsed;j++)if(ovaRank[j].pending && !strcmp(row->key,ovaRank[j].key))break;
        if(j<ovaRankUsed) {
            seen[j]=qtrue;
            OVA_RankIndexSet(&entry,&ovaRank[j]);
            row=&entry;
        }
        OVA_RankProjectEntry(row,ratings);
    }
    for(i=0;i<ovaRankUsed;i++)if(ovaRank[i].pending && !seen[i]) {
        if(ovaRankIndexCount+(++newRows)>OVA_RANK_INDEX_LIMIT) {
            ovaRankTopAfter.count=0;
            return;
        }
        OVA_RankIndexSet(&entry,&ovaRank[i]);
        OVA_RankProjectEntry(&entry,ratings);
    }
    ovaRankTopAfter.complete=qtrue;
}

static void OVA_RankAcceptIndex(void) {
    int i,j;
    ovaRankTop=ovaRankTopAfter;
    if(!ovaRankTop.complete){OVA_RankResetIndex();return;}
    ovaRankPlaceCursor=-1;
    memcpy(ovaRankPlaces,ovaRankFinalPlaces,sizeof(ovaRankPlaces));
    for(i=0;i<ovaRankUsed;i++)if(ovaRank[i].pending) {
        for(j=0;j<ovaRankIndexCount;j++)if(!strcmp(ovaRankIndex[j].key,ovaRank[i].key))break;
        OVA_RankIndexSet(&ovaRankIndex[j],&ovaRank[i]);
        if(j==ovaRankIndexCount)ovaRankIndexCount++;
    }
}
/* Request the map's initial pool before clients need a leaderboard. */
/* A full operator must inspect the current pool, then confirm on the
 * same connection in warm-up. Nothing touches signed match history. */
void OVA_AdminRankControl(gentity_t *ent, qboolean reset) {
    static unsigned int ownerSerial[MAX_CLIENTS];
    static int expires[MAX_CLIENTS];
    static char pool[MAX_CLIENTS][65];
    int id=ent-g_entities, i;
    qboolean permitted;
    if (g_gametype.integer!=GT_ELIMINATION || !level.ovaRuleHash[0]) {
        trap_SendServerCommand(id,"print \"No arena ranking pool here.\n\"");
        return;
    }
    OVA_RankPoolReady();
    permitted=level.warmupTime && !level.intermissiontime && !level.ovaRulesMatchStarted &&
        !level.ovaRulesLocked && !ovaRankRoundOpen && !ovaRankCommitPending && !ovaRankFinalized &&
        !OVA_FinalReviewPending() && ovaRankTop.complete && ovaRankIndexCount>0;
    if (!reset) {
        ownerSerial[id]=ent->client->pers.ovaClientInstanceSerial;
        expires[id]=permitted?level.time+30000:0;
        Q_strncpyz(pool[id],ovaRankPool,sizeof(pool[id]));
        trap_SendServerCommand(id,va("print \"Arena rating pool %.12s, %d records. %s\n\"",
            ovaRankPool,ovaRankIndexCount,permitted?"Reset armed for 30 seconds.":"Read only. Requires warm-up and a ready, nonempty index."));
        return;
    }
    if (!permitted || expires[id]<=level.time || !expires[id] ||
        ownerSerial[id]!=ent->client->pers.ovaClientInstanceSerial || strcmp(pool[id],ovaRankPool)) {
        trap_SendServerCommand(id,"print \"Inspect a nonempty ranking in warm-up before resetting it.\n\"");
        return;
    }
    expires[id]=0;
    if (!trap_OVA_AdminResetPool(id,ovaRankPool)) {
        trap_SendServerCommand(id,"print \"Rank store busy or unavailable. No reset performed.\n\"");
        return;
    }
    for(i=0;i<MAX_CLIENTS;i++)expires[i]=0;
    G_LogPrintf("OVA_RANK_RESET: actor %d serial %u pool %s records %i\n",
        id,ent->client->pers.ovaClientInstanceSerial,ovaRankPool,ovaRankIndexCount);
    ovaRankPool[0]=0;
    OVA_RankPoolReady();
    ovaRankDirty=qtrue;
    trap_SendServerCommand(id,"print \"Current arena ranking archived and reset. Match history preserved.\n\"");
}

void OVA_RankPrepareIndex(void) {
    if(g_gametype.integer!=GT_ELIMINATION)return;
    OVA_RankPoolReady();OVA_RankTopRefresh();
}
/* Reliable bounded event chunks. Match-local numeric tokens support row motion
 * without publishing rank-store identity hashes or GUIDs. Personal cards are
 * always addressed to their owner, including the broadcast entry point. */
void OVA_SendRankSummary(int target) {
    int phase,row,i,j,count=0;char keys[20][65],name[OVA_NAME_PLAIN_CAPACITY*2];
    if(g_gametype.integer!=GT_ELIMINATION || !ovaRankSnapshotsReady)return;
    if(target<-1 || target>=level.maxclients)return;
    if(!OVA_ENABLED(OVA_MOD_RANK_UI) || !ovaPolicy.rankMs) {
        trap_SendServerCommand(target,va("ova_topbegin %i 0 0 0 0",ovaRankSummaryStart));
        trap_SendServerCommand(target,va("ova_topend %i",ovaRankSummaryStart));
        return;
    }
    trap_SendServerCommand(target,va("ova_topbegin %i %i %i %i %i",ovaRankSummaryStart,
        ovaRankTopBefore.complete,ovaRankTopBefore.count,ovaRankTopAfter.complete,ovaRankTopAfter.count));
    for(phase=0;phase<2;phase++) {
        const ovaRankTopSnapshot_t *s=phase?&ovaRankTopAfter:&ovaRankTopBefore;
        for(row=0;row<s->count;row++) {
            for(j=0;j<count;j++)if(!strcmp(keys[j],s->keys[row]))break;
            if(j==count){Q_strncpyz(keys[count++],s->keys[row],65);}
            OVA_NameHex(name,s->names[row]);
            {
                int client = MAX_CLIENTS;
                for (i = 0; i < level.maxclients; ++i) {
                    int record = ovaRankSlots[i];
                    if (record >= 0 && level.clients[i].pers.connected == CON_CONNECTED &&
                        !strcmp(ovaRank[record].key,s->keys[row])) {
                        client = i;
                        break;
                    }
                }
                trap_SendServerCommand(target,va("ova_toprow %i %i %i %i %i %s %i",
                    ovaRankSummaryStart,phase,row,j+1,OVA_ENABLED(OVA_MOD_ELO_UI)?s->ratings[row]:100,name,client));
            }
        }
    }
    trap_SendServerCommand(target,va("ova_topend %i",ovaRankSummaryStart));
    for(i=0;i<level.maxclients;i++) {
        int rec=ovaRankSlots[i],stats[9]={0};qboolean rated;
        if(!OVA_ENABLED(OVA_MOD_ELO_UI) || !OVA_ENABLED(OVA_MOD_STATS_UI))break;
        if((target>=0 && i!=target) || level.clients[i].pers.connected!=CON_CONNECTED || rec<0)continue;
        if(!OVA_MatchPrivateStats(i,stats))continue;
        rated=ovaRankCardRated[rec];
        trap_SendServerCommand(i,va("ova_rankcard %i %i %i %i %i %i %i %i %i %i %i %i %i %i %i",
            ovaRankSummaryStart,ovaRankBeforeRating[rec],(int)ovaRank[rec].savedMu,ovaRankBeforePlace[rec],ovaRankTopAfter.complete?ovaRankFinalPlaces[rec]:0,rated,
            stats[0],stats[1],stats[2],stats[3],stats[4],stats[5],stats[6],stats[7],stats[8]));
    }
}

/* The same cached Top10, one bounded reply instead of one reliable command
 * per row. Invoked only on explicit queries; no extra ranking/index/I/O work. */
static void OVA_RankTopReply(int target) {
    char packet[960],row[128];int i;
    if (!OVA_ENABLED(OVA_MOD_RANK_UI))return;
    if (!ovaRankTopAt) {
        if (target<0) ovaRankTopBroadcast=qtrue;
        else ovaRankTopWait[target]=qtrue;
        trap_SendServerCommand(target,"printChat \"Rank index loading.\n\"");
        return;
    }
    if(!ovaRankTop.complete){trap_SendServerCommand(target,"printChat \"Rank index unavailable (capacity).\n\"");return;}
    Q_strncpyz(packet,"SERVER TOP10 - current ruleset pool\n",sizeof(packet));
    if(!ovaRankTop.count)Q_strcat(packet,sizeof(packet),"No completed rated rounds in this pool yet.\n");
    for(i=0;i<ovaRankTop.count;i++){
        if(!OVA_ENABLED(OVA_MOD_ELO_UI))Com_sprintf(row,sizeof(row),"%i. %s\n",i+1,ovaRankTop.names[i]);
        else Com_sprintf(row,sizeof(row),"%i. %s - ELO %i\n",i+1,ovaRankTop.names[i],ovaRankTop.ratings[i]);
        if(strlen(packet)+strlen(row)>=sizeof(packet)-1){trap_SendServerCommand(target,va("printChat \"%s\"",packet));Q_strncpyz(packet,"SERVER TOP10 (continued)\n",sizeof(packet));}
        Q_strcat(packet,sizeof(packet),row);
    }trap_SendServerCommand(target,va("printChat \"%s\"",packet));
}
qboolean OVA_RankCommand(gentity_t *ent,const char *command) {
    int id=ent-g_entities,target=id,rec;char arg[OVA_NAME_PLAIN_CAPACITY],text[256];ovaRank_t *p;
    if(Q_stricmp(command,"rank") && Q_stricmp(command,"stats") && Q_stricmp(command,"top"))return qfalse;
    if(g_gametype.integer!=GT_ELIMINATION)return qfalse;
    if(!OVA_ENABLED(OVA_MOD_RANKING))return qtrue;
    if(Q_stricmp(command,"top") && (!OVA_ENABLED(OVA_MOD_STATS_UI) || !OVA_ENABLED(OVA_MOD_ELO_UI)))return qtrue;
    if(level.time<ovaRankCommandAt[id])return qtrue;ovaRankCommandAt[id]=level.time+2000;
    OVA_RankPoolReady();
    if(!Q_stricmp(command,"top")) {
        OVA_RankTopRefresh();OVA_RankTopReply(id);
        return qtrue;
    }
    if(trap_Argc()==2) {
        int k,j,number=0;trap_Argv(1,arg,sizeof(arg));
        /* Native name lookup uses atoi for numeric strings; bound a client
         * number before invoking it so long user arguments cannot overflow. */
        for(k=0;arg[k]>='0' && arg[k]<='9';k++);
        if(!arg[k] && k) {
            for(j=0;j<k;j++){if(number>=MAX_CLIENTS)return qtrue;number=number*10+arg[j]-'0';}
            target=number;
        } else target=G_ClientNumberFromString(arg);
        if(target<0)return qtrue;
    }
    if(target<0 || target>=level.maxclients || (rec=OVA_RankAttach(target))<0){trap_SendServerCommand(id,"print \"RANK UNAVAILABLE\n\"");return qtrue;}
    p=&ovaRank[rec];
    if(p->loading){trap_SendServerCommand(id,"print \"SERVER RANK LOADING\n\"");return qtrue;}
    Com_sprintf(text,sizeof(text),"print \"SERVER RANK client %i: %i +/- %i | LIVE %i +/- %i | %i matches, %i rounds, %i wins, %i losses | %s\n\"",
        target,(int)p->savedMu,(int)p->savedSigma,(int)p->live,(int)p->liveSigma,p->savedMatches,p->savedRounds,p->savedWins,p->savedLosses,
        p->blocked?"STORE UNAVAILABLE":p->durable?"LOCAL GUID":"SESSION ONLY");trap_SendServerCommand(id,text);return qtrue;
}

/* Public chat queries read the same saved pool/cache used by the scoreboard.
 * Never reveal GUIDs/store keys or count a query as rating participation. */
static void OVA_RankChatName(int id,char *out,int size) {
    Q_strncpyz(out,level.clients[id].pers.ovaPlainName,size);
}
static void OVA_RankChatRow(int id,char *out,int size) {
    char name[OVA_NAME_PLAIN_CAPACITY];int rec;
    OVA_RankChatName(id,name,sizeof(name));
    if(!OVA_ENABLED(OVA_MOD_ELO_UI)) {Q_strncpyz(out,name,size);return;}
    rec=OVA_RankAttach(id);
    if(rec>=0 && !ovaRank[rec].blocked && ovaRank[rec].savedRounds)OVA_RankTopRefresh();
    if(rec<0 || ovaRank[rec].blocked)Com_sprintf(out,size,"%s [ELO unavailable]",name);
    else if(ovaRank[rec].loading)Com_sprintf(out,size,"%s [ELO loading]",name);
    else if(!ovaRank[rec].savedRounds)Com_sprintf(out,size,"%s [ELO %i, provisional]",name,(int)ovaRank[rec].savedMu);
    else if(!OVA_ENABLED(OVA_MOD_RANK_UI))Com_sprintf(out,size,"%s [ELO %i]",name,(int)ovaRank[rec].savedMu);
    else if(ovaRankTop.complete && ovaRankPlaces[rec]>0)Com_sprintf(out,size,"%s [ELO %i, #%i]",name,(int)ovaRank[rec].savedMu,ovaRankPlaces[rec]);
    else Com_sprintf(out,size,"%s [ELO %i, rank unavailable]",name,(int)ovaRank[rec].savedMu);
}
static void OVA_RankChatList(const char *title,const char *color,const int *ids,int count,qboolean rating) {
    char line[960],row[OVA_NAME_PLAIN_CAPACITY+64],name[OVA_NAME_PLAIN_CAPACITY];
    int i,lineRows=0,capacity=sizeof(line);
    /* Four complete40-character UTF-8 names plus rating suffixes fit below
     * the native1022-byte reliable-command limit. Queue retains four rows per
     * command even for full UTF-8 names, avoiding extra reliable commands. */
    Com_sprintf(line,capacity,"%s%s: ",color,title);
    if(!count)Q_strcat(line,capacity,"empty");
    for(i=0;i<count;i++) {
        if(rating)OVA_RankChatRow(ids[i],row,sizeof(row));
        else {OVA_RankChatName(ids[i],name,sizeof(name));Com_sprintf(row,sizeof(row),"(%i) %s",i+1,name);}
        if(strlen(line)+strlen(row)+3>=capacity || lineRows==4) {
            trap_SendServerCommand(-1,va("printChat \"%s^7\n\"",line));
            Com_sprintf(line,capacity,"%s%s: ",color,title);lineRows=0;
        }
        if(lineRows++)Q_strcat(line,capacity," | ");Q_strcat(line,capacity,row);
    }
    trap_SendServerCommand(-1,va("printChat \"%s^7\n\"",line));
}void OVA_RankChat(gentity_t *ent,const char *command) {
    int ids[MAX_CLIENTS],n,i,team;char row[OVA_NAME_PLAIN_CAPACITY+64];
    if(!Q_stricmp(command,"!q")) {
        n=OVA_QueuePlayers(ids);OVA_RankChatList("QUEUE","^7",ids,n,qfalse);return;
    }
    if(g_gametype.integer!=GT_ELIMINATION) {
        trap_SendServerCommand(ent-g_entities,"printChat \"ELO is available in Elimination.\n\"");return;
    }
    if(!OVA_ENABLED(OVA_MOD_RANKING))return;
    OVA_RankPoolReady();
    if(!Q_stricmp(command,"!elo")) {
        OVA_RankChatRow(ent-g_entities,row,sizeof(row));trap_SendServerCommand(-1,va("printChat \"%s\n\"",row));return;
    }
    if(!Q_stricmp(command,"!rank")) {
        OVA_RankTopRefresh();OVA_RankTopReply(-1);
        return;
    }
    for(team=TEAM_RED;team<=TEAM_BLUE;team++) {
        for(n=0,i=0;i<level.maxclients;i++)if(level.clients[i].pers.connected==CON_CONNECTED && level.clients[i].sess.sessionTeam==team)ids[n++]=i;
        OVA_RankChatList(team==TEAM_RED?"RED TEAM":"BLUE TEAM",team==TEAM_RED?"^1":"^4",ids,n,qtrue);
    }
    for(n=0,i=0;i<level.maxclients;i++) {
        if(level.clients[i].pers.connected!=CON_CONNECTED || level.clients[i].sess.sessionTeam!=TEAM_SPECTATOR)continue;
        /* Queued players are spectators too; !q retains native FIFO order. */
        ids[n++]=i;
    }
    OVA_RankChatList("SPECTATORS","^7",ids,n,qtrue);
}

/* Competition position includes offline records; ties share a place. No I/O. */
int OVA_ScoreRank(int id) {
    int rec;if(!OVA_ENABLED(OVA_MOD_RANK_UI) || id<0 || id>=level.maxclients || !ovaRankTop.complete)return 0;
    rec=ovaRankSlots[id];return rec>=0 && rec<ovaRankUsed?ovaRankPlaces[rec]:0;
}

#include "ova_runtime119_match_archive.inc"
