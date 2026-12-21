#define OVA_STAT_KIND(id,name,description,kind) kind,
const int ovaAwardStatKind[]={OVA_AWARD_STATS(OVA_STAT_KIND)};
#undef OVA_STAT_KIND
#define OVA_STAT_NAME(id,name,description,kind) name,
const char *ovaAwardStatName[]={OVA_AWARD_STATS(OVA_STAT_NAME)};
#undef OVA_STAT_NAME
#define OVA_STAT_DESCRIPTION(id,name,description,kind) description,
const char *ovaAwardStatDescription[]={OVA_AWARD_STATS(OVA_STAT_DESCRIPTION)};
#undef OVA_STAT_DESCRIPTION

/* Extension of the existing authoritative score-statistics component.
 * Same validated GUID hash, filesystem backend, checked alternating banks and
 * match reservation as the existing OVA stores. No ELO input or second database.
 * Gameplay updates memory only. Queue dirty profiles for the engine worker.
 * A new GAME instance can read accepted snapshots during a map change. */
#define OVA_AWARD_PROFILES 256
#define OVA_AWARD_PAGE_ROWS 14
#include "ova_award_wire.h"
typedef struct {
    char key[65],name[OVA_NAME_PERSIST_CAPACITY];
    int used,durable,blocked,dirty,loading,serial,bank,matchId,touched;
    int match[OVA_STAT_COUNT],total[OVA_STAT_COUNT];
} ovaAwardProfile_t;
static ovaAwardProfile_t ovaAwardProfiles[OVA_AWARD_PROFILES];
static int ovaAwardProfileSlots[MAX_CLIENTS];
static unsigned int ovaAwardQueryAt[MAX_CLIENTS];
static qboolean ovaAwardQuerySeen[MAX_CLIENTS];
static unsigned int ovaAwardPublicAt[MAX_CLIENTS],ovaAwardBroadcastAt;
static qboolean ovaAwardPublicSeen[MAX_CLIENTS],ovaAwardBroadcastSeen;
static int ovaAwardFlushAt,ovaAwardFlushCursor,ovaAwardLoadCursor,ovaAwardLoads;

void OVA_InitAwardStatistics(void) {
    int i;memset(ovaAwardProfiles,0,sizeof(ovaAwardProfiles));
    memset(ovaAwardPublicAt,0,sizeof(ovaAwardPublicAt));
    memset(ovaAwardPublicSeen,0,sizeof(ovaAwardPublicSeen));
    ovaAwardBroadcastAt=0;ovaAwardBroadcastSeen=qfalse;
    memset(ovaAwardQueryAt,0,sizeof(ovaAwardQueryAt));
    memset(ovaAwardQuerySeen,0,sizeof(ovaAwardQuerySeen));
    for(i=0;i<MAX_CLIENTS;i++)ovaAwardProfileSlots[i]=-1;
    ovaAwardFlushAt=ovaAwardFlushCursor=ovaAwardLoadCursor=ovaAwardLoads=0;
}
static int OVA_AwardPort(void) {
    int port = trap_Cvar_VariableIntegerValue("net_port");
    return port >= 1 && port <= 65535 ? port : 27960;
}
/* Pending profiles keep match and lifetime increments in the existing
 * counters. Apply the newest valid bank once before an absolute save. */
static void OVA_AwardLoad(ovaAwardProfile_t *p) {
    byte wire[2][OVA_AWARD_WIRE_BYTES];
    int bank, result, best=-1, i, port=OVA_AwardPort();
    qboolean invalid=qfalse, waiting=qfalse;
    unsigned int serial=0;
    for(bank=0;bank<2;bank++) {
        result=trap_OVA_AwardStoreRead(port,p->key,bank,wire[bank],sizeof(wire[bank]));
        if(result==-2 || result==-3 || result==-4){waiting=qtrue;continue;}
        if(!result)continue;
        if(!OVA_AwardNormalize(wire[bank],result)){invalid=qtrue;continue;}
        if(OVA_AwardWord(wire[bank]+4)>serial){
            serial=OVA_AwardWord(wire[bank]+4);
            best=bank;
        }
    }
    if(waiting)return;
    p->loading=0;ovaAwardLoads--;
    if(best<0){p->blocked=invalid;return;}
    p->serial=(int)serial;p->bank=best;
    for(i=0;i<OVA_STAT_COUNT;i++) {
        p->total[i]=OVA_AwardCounterMerge(p->total[i],OVA_AwardWord(wire[best]+16+4*i),ovaAwardStatKind[i]);
        if(p->matchId && (unsigned int)p->matchId==OVA_AwardWord(wire[best]+8))
            p->match[i]=OVA_AwardCounterMerge(p->match[i],OVA_AwardWord(wire[best]+16+4*(OVA_STAT_COUNT+i)),ovaAwardStatKind[i]);
    }
    if(!p->name[0]) {
        memcpy(p->name,wire[best]+16+8*OVA_STAT_COUNT,sizeof(p->name));
        p->name[sizeof(p->name)-1]=0;OVA_RankCleanName(p->name);
    }
}

static int OVA_AwardProfileFind(const char *key,qboolean allowRead) {
    int i,j,choice=-1,oldest=0x7fffffff;
    for(i=0;i<OVA_AWARD_PROFILES;i++)if(ovaAwardProfiles[i].used && !strcmp(key,ovaAwardProfiles[i].key))return i;
    if(!allowRead)return -1;
    for(i=0;i<OVA_AWARD_PROFILES;i++) {
        if(!ovaAwardProfiles[i].used){choice=i;break;}
        if(ovaAwardProfiles[i].dirty)continue;
        for(j=0;j<level.maxclients;j++)if(ovaAwardProfileSlots[j]==i)break;
        if(j==level.maxclients && ovaAwardProfiles[i].touched<oldest){oldest=ovaAwardProfiles[i].touched;choice=i;}
    }
    if(choice<0){G_LogPrintf("OVA_AWARD_STORE: profile cache full; new profile unavailable, no gameplay write stall\n");return -1;}
    if(ovaAwardProfiles[choice].loading)ovaAwardLoads--;
    memset(&ovaAwardProfiles[choice],0,sizeof(ovaAwardProfiles[choice]));
    Q_strncpyz(ovaAwardProfiles[choice].key,key,65);ovaAwardProfiles[choice].used=1;
    ovaAwardProfiles[choice].durable=(strlen(key)==64);
    ovaAwardProfiles[choice].touched=level.time;
    ovaAwardProfiles[choice].bank=-1;
    ovaAwardProfiles[choice].loading=ovaAwardProfiles[choice].durable;
    if(ovaAwardProfiles[choice].loading){ovaAwardLoads++;OVA_AwardLoad(&ovaAwardProfiles[choice]);}
    return choice;
}
void OVA_AwardPlayerConnected(gentity_t *ent) {
    int id=ent-g_entities,record;char key[65];
    if(id<0 || id>=level.maxclients)return;
    record=ovaAwardProfileSlots[id];
    if(!strcmp(ent->client->pers.guid,"00000000000000000000000000000000") || !OVA_CommunicationKey(id,key)) {
        /* Existing bots/invalid or simultaneous duplicate identities remain
         * session-only. Never merge them into a human's lifetime record. */
        if(record>=0 && !ovaAwardProfiles[record].durable)return; /* Team-change ClientBegin is not a new connection. */
        Com_sprintf(key,sizeof(key),"session-%i-%i",id,ent->client->pers.enterTime);
    }
    if(record>=0 && !strcmp(ovaAwardProfiles[record].key,key))return;
    record=OVA_AwardProfileFind(key,qtrue);ovaAwardProfileSlots[id]=record;
    if(record>=0) {
        if(!ovaArchiveMatch || ovaAwardProfiles[record].matchId!=ovaArchiveMatch) {
            memset(ovaAwardProfiles[record].match,0,sizeof(ovaAwardProfiles[record].match));
            ovaAwardProfiles[record].matchId=ovaArchiveMatch;
        }
        OVA_PlainPlayerName(ovaAwardProfiles[record].name,sizeof(ovaAwardProfiles[record].name),ent->client->pers.ovaPlainName);
        OVA_AwardMatchReconnected(key);
    }
}
void OVA_AwardPlayerDisconnected(int id) {
    if(id>=0 && id<MAX_CLIENTS){ovaAwardProfileSlots[id]=-1;ovaAwardQuerySeen[id]=qfalse;ovaAwardPublicSeen[id]=qfalse;ovaAwardQueryAt[id]=0;}
}


static void OVA_AwardRecord(int record,int stat,int value) {
    ovaAwardProfile_t *p;
    if(record<0 || record>=OVA_AWARD_PROFILES || stat<0 || stat>=OVA_STAT_COUNT || value<1)return;
    p=&ovaAwardProfiles[record];
    if(ovaArchiveMatch>0 && p->matchId!=ovaArchiveMatch) {
        memset(p->match,0,sizeof(p->match));p->matchId=ovaArchiveMatch;
    }
    value=MIN(value,1000000000);
    if(ovaAwardStatKind[stat]){p->match[stat]=MAX(p->match[stat],value);p->total[stat]=MAX(p->total[stat],value);}
    else {p->match[stat]+=MIN(value,1000000000-p->match[stat]);p->total[stat]+=MIN(value,1000000000-p->total[stat]);}
    p->dirty=1;p->touched=level.time;
}



static qboolean OVA_AwardSave(ovaAwardProfile_t *p) {
    int i, bank = p->loading ? OVA_AWARD_BANK_DELTA : p->bank == 0 ? 1 : 0;
    byte wire[OVA_AWARD_WIRE_BYTES];

    if (!p->durable) {
        p->dirty = 0;
        return qtrue;
    }
    if (p->serial >= 0x7ffffffe) return qfalse;
    memset(wire, 0, sizeof(wire));
    OVA_RankWord(wire, OVA_AWARD_STORE_MAGIC);
    OVA_RankWord(wire + 4, p->serial + 1);
    OVA_RankWord(wire + 8, p->matchId);
    OVA_RankWord(wire + 12, OVA_STAT_COUNT);
    for (i = 0; i < OVA_STAT_COUNT; i++) {
        OVA_RankWord(wire + 16 + i * 4, p->total[i]);
        OVA_RankWord(wire + 16 + (OVA_STAT_COUNT + i) * 4, p->match[i]);
    }
    memcpy(wire + 16 + 8 * OVA_STAT_COUNT, p->name, sizeof(p->name));
    OVA_RankSeal(wire, sizeof(wire));
    if (trap_OVA_AwardStoreSubmit(OVA_AwardPort(), p->key, bank, wire, sizeof(wire)) != sizeof(wire)) {
        return qfalse;
    }
    p->bank = bank;
    p->serial++;
    p->dirty = 0;
    return qtrue;
}
void OVA_FlushAwardStatistics(qboolean shutdown) {
    int i, record, pending = 0;
    if(!shutdown) {
        for(i=0;ovaAwardLoads && i<OVA_AWARD_PROFILES;i++) {
            record=(ovaAwardLoadCursor+i)%OVA_AWARD_PROFILES;
            if(!ovaAwardProfiles[record].loading)continue;
            OVA_AwardLoad(&ovaAwardProfiles[record]);
            ovaAwardLoadCursor=(record+1)%OVA_AWARD_PROFILES;
            break;
        }
        if(level.time<ovaAwardFlushAt)return;
        if(!level.warmupTime && !level.intermissiontime &&
           !(G_IsElimTeamGT() && (level.time<level.roundStartTime || level.ovaRoundResetAt>level.time)))return;
        ovaAwardFlushAt=level.time+250;
    }
    for(i=0;i<OVA_AWARD_PROFILES;i++) {
        record=(ovaAwardFlushCursor+i)%OVA_AWARD_PROFILES;
        if(!ovaAwardProfiles[record].dirty || ovaAwardProfiles[record].blocked)continue;
        if(ovaAwardProfiles[record].loading && !shutdown)continue;
        if (!OVA_AwardSave(&ovaAwardProfiles[record])) pending++;
        if(!shutdown){ovaAwardFlushCursor=(record+1)%OVA_AWARD_PROFILES;return;}
    }
    if (pending) G_LogPrintf("OVA_AWARD_STORE: %i profiles could not be queued before GAME shutdown\n", pending);
}

static int OVA_AwardNumber(const char *text,int max) {
    int i,value=0;if(!*text || strlen(text)>3)return -1;
    for(i=0;text[i];i++){if(text[i]<'0' || text[i]>'9')return -1;value=value*10+text[i]-'0';}
    return value<=max?value:-1;
}
static void OVA_AwardReply(gentity_t *ent,const char *text) {
    if(ent)trap_SendServerCommand(ent-g_entities,va("printChat \"%s\n\"",text));
    else G_Printf("%s\n",text);
}
static void OVA_AwardReplyLine(gentity_t *ent,char *packet,int capacity,const char *line) {
    if(strlen(packet)+strlen(line)>=capacity-1){OVA_AwardReply(ent,packet);Q_strncpyz(packet,"ARCHIVED STATISTICS (continued)",capacity);}
    Q_strcat(packet,capacity,line);
}
static void OVA_AwardStatisticsRequest(gentity_t *ent,const char *target,const char *pageText) {
    int id=ent?ent-g_entities:-1,slot,record,page,first,count,i,state;
    char key[65],packet[MAX_STRING_CHARS],row[160];ovaAwardProfile_t *p;
    if(ent) {
        unsigned int now=(unsigned int)trap_Milliseconds();
        if(id<0 || id>=level.maxclients || ent->client->pers.connected!=CON_CONNECTED || (ent->r.svFlags&SVF_BOT))return;
        /* Text queries keep their existing500ms real-time budget, even when
         * a local simulation is paused or the monotonic32-bit clock wraps. */
        if(ovaAwardQuerySeen[id] && now-ovaAwardQueryAt[id]<500u)return;
        ovaAwardQuerySeen[id]=qtrue;ovaAwardQueryAt[id]=now;
    }
    page=*pageText?OVA_AwardNumber(pageText,(OVA_STAT_COUNT+OVA_AWARD_PAGE_ROWS-1)/OVA_AWARD_PAGE_ROWS):1;
    if(page<1){OVA_AwardReply(ent,va("Usage: awardstats [player slot] [page 1-%i]",
        (OVA_STAT_COUNT+OVA_AWARD_PAGE_ROWS-1)/OVA_AWARD_PAGE_ROWS));return;}
    slot=(!*target || !Q_stricmp(target,"self"))?id:OVA_AwardNumber(target,level.maxclients-1);
    record=slot>=0 && slot<level.maxclients && level.clients[slot].pers.connected==CON_CONNECTED?ovaAwardProfileSlots[slot]:-1;
    if(record<0 && !ent && OVA_RankGuid(target,key)) {
        /* Exact existing GUID lookup is admin-only, never echoed to clients.
         * No directory scan/ranking sort and no offline I/O during active play. */
        record=OVA_AwardProfileFind(key,qfalse);
        if(record<0 && !level.warmupTime && !level.intermissiontime &&
           !(G_IsElimTeamGT() && (level.time<level.roundStartTime || level.ovaRoundResetAt>level.time))) {
            OVA_AwardReply(NULL,"Offline lookup requires warmup, round break or intermission.");return;
        }
        if(record<0)record=OVA_AwardProfileFind(key,qtrue);
        if(record>=0 && !ovaAwardProfiles[record].loading && !ovaAwardProfiles[record].serial && !ovaAwardProfiles[record].dirty && !ovaAwardProfiles[record].blocked) {
            OVA_AwardReply(NULL,"No saved award profile for this identity.");return;
        }
    }
    if(record<0){OVA_AwardReply(ent,"Award statistics unavailable. Select a connected player slot.");return;}
    p=&ovaAwardProfiles[record];
    if(p->loading){OVA_AwardReply(ent,"Award statistics are loading.");return;}
    first=(page-1)*OVA_AWARD_PAGE_ROWS;count=MIN(OVA_AWARD_PAGE_ROWS,OVA_STAT_COUNT-first);
    state=p->blocked?2:p->durable?1:0;
    Com_sprintf(packet,sizeof(packet),"Awards: %s | page %i/%i | %s",*p->name?p->name:"Offline player",page,
        (OVA_STAT_COUNT+OVA_AWARD_PAGE_ROWS-1)/OVA_AWARD_PAGE_ROWS,state==2?"PERSISTENCE UNAVAILABLE":state==1?"server lifetime":"session only");
    Q_strcat(packet,sizeof(packet),"\nMATCH / LIFETIME");
    if(page==1) {
        double decided=(double)p->total[OVA_STAT_WINS]+p->total[OVA_STAT_LOSSES];
        Com_sprintf(row,sizeof(row),"\nGames %i | W %i / L %i / D %i | Win rate %s",
            p->total[OVA_STAT_GAMES],p->total[OVA_STAT_WINS],p->total[OVA_STAT_LOSSES],p->total[OVA_STAT_DRAWS],
            decided>0?va("%.1f%%",100.0*p->total[OVA_STAT_WINS]/decided):"N/A");
        OVA_AwardReplyLine(ent,packet,sizeof(packet),row);
        Com_sprintf(row,sizeof(row),"\nRagequits %i | Round MVPs %i | Match MVPs %i",
            p->total[OVA_STAT_RAGEQUITS],p->total[OVA_STAT_ROUND_MVPS],p->total[OVA_STAT_MATCH_MVPS]);
        OVA_AwardReplyLine(ent,packet,sizeof(packet),row);
    }
    for(i=first;i<first+count;i++) {
        int match=p->matchId==ovaArchiveMatch?p->match[i]:0;
        Com_sprintf(row,sizeof(row),"\n%s: %i / %i",ovaAwardStatName[i],match,p->total[i]);
        OVA_AwardReplyLine(ent,packet,sizeof(packet),row);
    }
    OVA_AwardReply(ent,packet);
}
qboolean OVA_AwardStatisticsCommand(gentity_t *ent,const char *command) {
    char target[65],page[16],option[32];int base=1;
    if(!Q_stricmp(command,"stats")) {
        trap_Argv(1,option,sizeof(option));if(Q_stricmp(option,"awards"))return qfalse;base=2;
    } else if(Q_stricmp(command,"awardstats"))return qfalse;
    trap_Argv(base,target,sizeof(target));trap_Argv(base+1,page,sizeof(page));
    OVA_AwardStatisticsRequest(ent,target,page);return qtrue;
}
void OVA_AwardStatisticsConsole(void) {OVA_AwardStatisticsCommand(NULL,"awardstats");}
/* Query existing server-authoritative RatMod counters only. No new award
 * evaluation, persistence, sound/event or normal-frame work. Historical OVA
 * counters remain in the explicitly archived /awardstats and !stats backend. */
void OVA_AwardStatisticsChat(gentity_t *ent,const char *args) {
    static const char *names[EAWARD_NUM_AWARDS]={
        "Frags","Accuracy","Telefrag","Tele-Missile Frag","Rocket Sniper","Full Shotgun",
        "Immortality","Air Rocket","Air Grenade","Rocket-Rail","LG-Rail","Rail Two",
        "Dead Hand","Twitch Rail","Showstopper","Ambush","Kamikaze","Strongman","Hero",
        "Rat","Butcher","Killing Spree","Rampage","Massacre","Unstoppable","Grim Reaper",
        "Revenge","Berserker","Vaporized","Thaw Buddy"
    };
    static const char *classicNames[]={"Impressive","Excellent","Humiliation","Defend","Assist","Capture"};
    static const int classicStats[]={PERS_IMPRESSIVE_COUNT,PERS_EXCELLENT_COUNT,PERS_GAUNTLET_FRAG_COUNT,PERS_DEFEND_COUNT,PERS_ASSIST_COUNT,PERS_CAPTURES};
    int id,i,count=0,value;unsigned int now;char packet[900],row[96];
    if(!ent || !ent->client)return;id=ent-g_entities;
    if(id<0 || id>=level.maxclients || ent->client->pers.connected!=CON_CONNECTED || ent->r.svFlags&SVF_BOT)return;
    now=(unsigned int)trap_Milliseconds();
    if((ovaAwardPublicSeen[id] && now-ovaAwardPublicAt[id]<15000u) || (ovaAwardBroadcastSeen && now-ovaAwardBroadcastAt<5000u))return;
    ovaAwardPublicSeen[id]=ovaAwardBroadcastSeen=qtrue;ovaAwardPublicAt[id]=ovaAwardBroadcastAt=now;
    Com_sprintf(packet,sizeof(packet),"RatMod awards - current match: %s\n",ent->client->pers.ovaPlainName);
    for(i=0;i<6+EAWARD_NUM_AWARDS;i++){
        value=i<6?ent->client->ps.persistant[classicStats[i]]:ent->client->pers.awardCounts[i-6];
        if(value<=0)continue;
        Com_sprintf(row,sizeof(row),"%s: %i\n",i<6?classicNames[i]:names[i-6],value);
        if(strlen(packet)+strlen(row)>=sizeof(packet)-1){trap_SendServerCommand(-1,va("printChat \"%s\"",packet));Q_strncpyz(packet,"RatMod awards (continued)\n",sizeof(packet));}
        Q_strcat(packet,sizeof(packet),row);count++;
    }
    if(!count)Q_strcat(packet,sizeof(packet),"No RatMod awards earned in this match yet.\n");
    trap_SendServerCommand(-1,va("printChat \"%s\"",packet));
}
/* Alias uses the same identity resolver and checked bank cache. Slot IDs select
 * connected players; existing32-hex GUIDs select offline identities. No scan,
 * database, client mirror or disk lookup in the active fighting path. */
void OVA_PlayerAwardsConsole(void) {
    char target[65];int page;
    trap_Argv(1,target,sizeof(target));
    if(!*target){G_Printf("Usage: playerawards <connected slot or persistent32-hex GUID>\n");return;}
    for(page=1;page<=(OVA_STAT_COUNT+OVA_AWARD_PAGE_ROWS-1)/OVA_AWARD_PAGE_ROWS;page++)
        OVA_AwardStatisticsRequest(NULL,target,va("%i",page));
}

/* Preserve the older private text command independently of the public !awards.
 * Same authoritative profiles and original500ms page budget, no client page. */
void OVA_AwardStatisticsPrivateChat(gentity_t *ent,const char *args) {
    char target[65],page[16];char *p=(char *)args;
    Q_strncpyz(target,COM_Parse(&p),sizeof(target));Q_strncpyz(page,COM_Parse(&p),sizeof(page));
    OVA_AwardStatisticsRequest(ent,target,page);
}
