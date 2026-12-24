/* Round-only snapshots of native effective enemy damage and weapon accuracy.
 * No rating changes, frame scans, database writes or client-provided statistics. */
#include "../qcommon/ova_arena_highlights.h"
#include "../qcommon/ova_arena_name_key.inc"

typedef struct {
    qboolean playing,frozen,left;
    char name[OVA_NAME_PLAIN_CAPACITY];
    int team,baseKills,baseDamage[WP_NUM_WEAPONS],baseAccuracy[WP_NUM_WEAPONS][2];
    int baseShots,baseHits,kills,damage,shots,hits,bestWeapon,weaponDamage,wShots,wHits;
    int baseDeaths,deaths,damageByWeapon[WP_NUM_WEAPONS],shotsByWeapon[WP_NUM_WEAPONS],hitsByWeapon[WP_NUM_WEAPONS];
    int vampHealing;
} ovaRoundPlayer_t;
static ovaRoundPlayer_t ovaRoundPlayers[MAX_CLIENTS];
static char ovaMvpPacket[MAX_STRING_CHARS],ovaRoundWeaponPacket[MAX_STRING_CHARS];
static int ovaMvpExpires,ovaMvpShowAt,ovaMvpScores[TEAM_NUM_TEAMS];
static qboolean ovaMvpBroadcast;
static ovaArenaBest_t ovaArenaBest[OVA_ARENA_BEST_COUNT];
static int OVA_StatDelta(int value,int base){return value>=0 && base>=0 && value>base?MIN(value-base,100000000):0;}
static team_t OVA_RoundWinnerFromScores(void) {
    int red=level.teamScores[TEAM_RED]-ovaMvpScores[TEAM_RED];
    int blue=level.teamScores[TEAM_BLUE]-ovaMvpScores[TEAM_BLUE];
    if(red>0 && blue==0)return TEAM_RED;
    if(blue>0 && red==0)return TEAM_BLUE;
    return TEAM_NONE;
}
void OVA_InitRoundMvp(void) {
    memset(ovaRoundPlayers,0,sizeof(ovaRoundPlayers));ovaMvpPacket[0]=ovaRoundWeaponPacket[0]=0;ovaMvpExpires=0;
    ovaMvpShowAt=0;ovaMvpBroadcast=qfalse;
    memset(&ovaMvpFrozenPose[0],0,sizeof(ovaMvpFrozenPose[0]));
}
void OVA_MvpRoundStarted(void) {
    int i;OVA_InitRoundMvp();
    if(g_gametype.integer!=GT_ELIMINATION)return;
    memcpy(ovaMvpScores,level.teamScores,sizeof(ovaMvpScores));
    for(i=0;i<level.maxclients;i++) {
        gclient_t *cl=&level.clients[i];ovaRoundPlayer_t *p=&ovaRoundPlayers[i];
        if(cl->pers.connected!=CON_CONNECTED || (cl->sess.sessionTeam!=TEAM_RED && cl->sess.sessionTeam!=TEAM_BLUE))continue;
        p->playing=qtrue;p->team=cl->sess.sessionTeam;p->baseKills=cl->pers.kills;
        p->baseDeaths=cl->pers.deaths;
        p->baseShots=cl->accuracy_shots;p->baseHits=cl->accuracy_hits;
        memcpy(p->baseDamage,cl->pers.damage,sizeof(p->baseDamage));memcpy(p->baseAccuracy,cl->accuracy,sizeof(p->baseAccuracy));
        Q_strncpyz(p->name,cl->pers.ovaPlainName,sizeof(p->name));
    }
    OVA_MatchMvpRoundStarted();
    OVA_AwardRoundStarted();
}
void OVA_CaptureRoundPlayer(gentity_t *ent) {
    int w,id=ent-g_entities;gclient_t *cl=ent->client;ovaRoundPlayer_t *p;
    if(id<0 || id>=MAX_CLIENTS)return;p=&ovaRoundPlayers[id];
    if(!p->playing || p->frozen)return;
    p->kills=OVA_StatDelta(cl->pers.kills,p->baseKills);
    p->deaths=OVA_StatDelta(cl->pers.deaths,p->baseDeaths);
    p->shots=OVA_StatDelta(cl->accuracy_shots,p->baseShots);p->hits=MIN(p->shots,OVA_StatDelta(cl->accuracy_hits,p->baseHits));
    p->damage=0;p->bestWeapon=0;p->weaponDamage=0;
    for(w=1;w<WP_NUM_WEAPONS;w++) {
        int damage=OVA_StatDelta(cl->pers.damage[w],p->baseDamage[w]);p->damage=MIN(1000000000,p->damage+damage);
        p->damageByWeapon[w]=damage;p->shotsByWeapon[w]=OVA_StatDelta(cl->accuracy[w][0],p->baseAccuracy[w][0]);
        p->hitsByWeapon[w]=MIN(p->shotsByWeapon[w],OVA_StatDelta(cl->accuracy[w][1],p->baseAccuracy[w][1]));
        if(damage>p->weaponDamage){p->weaponDamage=damage;p->bestWeapon=w;}
    }
    if(p->bestWeapon) {
        w=p->bestWeapon;p->wShots=OVA_StatDelta(cl->accuracy[w][0],p->baseAccuracy[w][0]);
        p->wHits=MIN(p->wShots,OVA_StatDelta(cl->accuracy[w][1],p->baseAccuracy[w][1]));
    }
}
void OVA_RecordArenaHealing(gentity_t *ent, int healed) {
    int id = ent - g_entities;
    ovaRoundPlayer_t *player;
    if (healed <= 0 || id < 0 || id >= MAX_CLIENTS || g_gametype.integer != GT_ELIMINATION)
        return;
    player = &ovaRoundPlayers[id];
    if (player->playing && !player->frozen)
        player->vampHealing += MIN(1000000000 - player->vampHealing, healed);
}

void OVA_MvpPlayerLeaving(gentity_t *ent) {
    int id=ent-g_entities;if(id<0 || id>=MAX_CLIENTS)return;
    OVA_CaptureRoundPlayer(ent);ovaRoundPlayers[id].frozen=ovaRoundPlayers[id].left=qtrue;
    OVA_MatchMvpPlayerLeaving(id);
}
static void OVA_NameHex(char *out,const char *name) {
    const char digits[]="0123456789abcdef";int i;
    for(i=0;i<OVA_NAME_PLAIN_CAPACITY-1 && name[i];i++){unsigned char c=(unsigned char)name[i];out[i*2]=digits[c>>4];out[i*2+1]=digits[c&15];}
    if(!i){out[0]='2';out[1]='d';i=1;}out[i*2]=0;
}
void OVA_SendRoundMvp(int target) {
    if(OVA_ROUND_MVP_MS && ovaMvpPacket[0] && level.time>=ovaMvpShowAt && level.time<ovaMvpExpires)
        {trap_SendServerCommand(target,ovaMvpPacket);if(ovaRoundWeaponPacket[0])trap_SendServerCommand(target,ovaRoundWeaponPacket);OVA_SendMvpPose(0,target);}
}
void OVA_UpdateRoundMvp(void) {
    if(ovaMvpPacket[0] && !ovaMvpBroadcast && level.time>=ovaMvpShowAt) {
        if (ovaReplayConfigured && level.time<ovaMvpExpires) {
            trap_SetConfigstring(CS_OVA_REPLAY_ROUND_MVP, ovaMvpPacket);
            trap_SetConfigstring(CS_OVA_REPLAY_ROUND_WEAPONS, ovaRoundWeaponPacket);
        }
        ovaMvpBroadcast=qtrue;OVA_SendRoundMvp(-1);
    }
}
static qboolean OVA_BetterRoundMvp(int id,int other) {
    return other<0 || ovaRoundPlayers[id].damage>ovaRoundPlayers[other].damage ||
        (ovaRoundPlayers[id].damage==ovaRoundPlayers[other].damage &&
         ovaRoundPlayers[id].kills>ovaRoundPlayers[other].kills);
}

static void OVA_SendArenaBestKind(int target, int kind) {
    const ovaArenaBest_t *record = &ovaArenaBest[kind];
    char name[OVA_ARENA_NAME_BYTES * 2];
    if (!record->round || !level.clients[target].pers.ovaArenaHistory)
        return;
    OVA_NameHex(name, record->name);
    trap_SendServerCommand(target, va("ova_arenabest %i %i %i %i %i %i %s",
        kind, record->round, record->client, record->amount, record->attempts, record->nameKey, name));
}

void OVA_SendArenaBest(int target) {
    int kind;
    for (kind = 0; kind < OVA_ARENA_BEST_COUNT; ++kind)
        OVA_SendArenaBestKind(target, kind);
}

static void OVA_RecordArenaBest(int kind, int client, int amount, int attempts) {
    ovaArenaBest_t *record = &ovaArenaBest[kind];
    const ovaRoundPlayer_t *player = &ovaRoundPlayers[client];
    int target;
    if (record->round && (attempts ?
        (double)amount * record->attempts <= (double)record->amount * attempts :
        amount <= record->amount))
        return;
    record->round = level.ovaVisualRoundId;
    record->client = client;
    record->amount = amount;
    record->attempts = attempts;
    record->nameKey = OVA_ArenaNameKey(player->name);
    OVA_TextClip(record->name, sizeof(record->name), player->name, OVA_ARENA_NAME_GLYPHS, qtrue);
    for (target = 0; target < level.maxclients; ++target)
        if (level.clients[target].pers.connected == CON_CONNECTED)
            OVA_SendArenaBestKind(target, kind);
}

/* One bounded public summary per completed round, after statistics freeze. */
static void OVA_SendArenaRoundHighlights(void) {
    const int weapons[OVA_ARENA_HIGHLIGHTS] = {WP_LIGHTNING, WP_RAILGUN, WP_NONE, WP_MACHINEGUN, WP_PLASMAGUN, WP_SHOTGUN};
    const int minimum[OVA_ARENA_HIGHLIGHTS] = OVA_ARENA_MINIMUM_SHOTS;
    const int featured[OVA_ARENA_HIGHLIGHTS] = OVA_ARENA_FEATURED_ACCURACY;
    int best[OVA_ARENA_HIGHLIGHTS];
    int damageLeader = -1, fragLeader = -1;
    int i, kind, legacyLength = 0;
    char packet[MAX_STRING_CHARS], legacy[MAX_STRING_CHARS], part[OVA_ARENA_NAME_BYTES * 2 + 40];
    for (kind = 0; kind < OVA_ARENA_HIGHLIGHTS; ++kind)
        best[kind] = -1;
    for (i = 0; i < level.maxclients; ++i) {
        const ovaRoundPlayer_t *player = &ovaRoundPlayers[i];
        if (!player->playing || player->left || level.clients[i].pers.connected != CON_CONNECTED)
            continue;
        if (player->damage >= OVA_ARENA_FEATURED_DAMAGE && OVA_BetterRoundMvp(i, damageLeader))
            damageLeader = i;
        if (player->kills >= OVA_ARENA_FEATURED_FRAGS &&
            (fragLeader < 0 || player->kills > ovaRoundPlayers[fragLeader].kills))
            fragLeader = i;
        for (kind = 0; kind < OVA_ARENA_HIGHLIGHTS; ++kind) {
            int weapon = weapons[kind];
            int shots = player->shotsByWeapon[weapon];
            int hits = player->hitsByWeapon[weapon];
            int previous = best[kind];
            if (kind == OVA_ARENA_HEAL) {
                if (player->vampHealing > 0 && (previous < 0 || player->vampHealing > ovaRoundPlayers[previous].vampHealing))
                    best[kind] = i;
                continue;
            }
            if (shots < minimum[kind] || !hits) continue;
            if (previous < 0 ||
                (double)hits * ovaRoundPlayers[previous].shotsByWeapon[weapon] >
                (double)ovaRoundPlayers[previous].hitsByWeapon[weapon] * shots)
                best[kind] = i;
        }
    }
    Com_sprintf(packet, sizeof(packet), "ova_arenaround %i", level.ovaVisualRoundId);
    for (kind = 0; kind < OVA_ARENA_HIGHLIGHTS; ++kind) {
        int id = best[kind];
        if (kind == OVA_ARENA_SHOTGUN) legacyLength = strlen(packet);
        if (id < 0) {
            Q_strcat(packet, sizeof(packet), " -1 0 0 - 0");
        } else {
            const ovaRoundPlayer_t *player = &ovaRoundPlayers[id];
            char clipped[49], name[sizeof(clipped) * 2];
            int amount = kind == OVA_ARENA_HEAL ? player->vampHealing : player->hitsByWeapon[weapons[kind]];
            int attempts = kind == OVA_ARENA_HEAL ? 0 : player->shotsByWeapon[weapons[kind]];
            if (kind != OVA_ARENA_HEAL && (double)amount * 100 >= (double)attempts * featured[kind])
                OVA_RecordArenaBest(kind, id, amount, attempts);
            OVA_TextClip(clipped, sizeof(clipped), player->name, OVA_ARENA_NAME_GLYPHS, qtrue);
            OVA_NameHex(name, clipped);
            Com_sprintf(part, sizeof(part), " %i %i %i %s %i", id, amount, attempts, name, OVA_ArenaNameKey(player->name));
            Q_strcat(packet, sizeof(packet), part);
        }
    }
    Q_strncpyz(legacy, packet, legacyLength + 1);
    if (ovaReplayConfigured)
        trap_SetConfigstring(CS_OVA_REPLAY_ARENA_ROUND, packet);
    for (i = 0; i < level.maxclients; ++i) {
        if (level.clients[i].pers.connected == CON_CONNECTED)
            trap_SendServerCommand(i, level.clients[i].pers.ovaArenaExtended ? packet : legacy);
    }
    if (damageLeader >= 0)
        OVA_RecordArenaBest(OVA_ARENA_DAMAGE, damageLeader, ovaRoundPlayers[damageLeader].damage, 0);
    if (fragLeader >= 0)
        OVA_RecordArenaBest(OVA_ARENA_MULTIFRAG, fragLeader, ovaRoundPlayers[fragLeader].kills, 0);
}

void OVA_FinishRoundMvp(void) {
    int i,mvp=-1,best[2]={-1,-1},count=0;
    char name[OVA_NAME_PLAIN_CAPACITY*2],part[OVA_NAME_PLAIN_CAPACITY*2+112];
    if(g_gametype.integer!=GT_ELIMINATION)return;
    for(i=0;i<level.maxclients;i++) {
        ovaRoundPlayer_t *p=&ovaRoundPlayers[i];
        if(!p->playing)continue;OVA_CaptureRoundPlayer(&g_entities[i]);p->frozen=qtrue;
        if(p->damage>0 && OVA_BetterRoundMvp(i,mvp))mvp=i;
        if((p->team==TEAM_RED || p->team==TEAM_BLUE) && OVA_BetterRoundMvp(i,best[p->team-TEAM_RED]))
            best[p->team-TEAM_RED]=i;
        if(!p->left && level.clients[i].pers.connected==CON_CONNECTED &&
           p->damage>level.clients[i].pers.ovaBestRoundDamage)level.clients[i].pers.ovaBestRoundDamage=p->damage;
    }
    /* Match/rank accounting keeps its existing global damage-priority award. */
    OVA_CollectMatchMvpRound(mvp, qtrue);
    OVA_SendArenaRoundHighlights();
    if (level.ovaFinalRound || !OVA_ROUND_MVP_MS) {
        ovaMvpPacket[0] = ovaRoundWeaponPacket[0] = 0;
        ovaMvpBroadcast = qtrue;
        return;
    }
    /* A quiet/drawn round still has a summary; global MVP accounting remains -1. */
    OVA_FreezeMvpPose(0,level.ovaVisualRoundId,-1);
    count=mvp>=0?1:0; /* A quiet round has no qualifying player. */
    Com_sprintf(ovaMvpPacket,sizeof(ovaMvpPacket),"ova_roundmvp %i %i %i %i",
        level.ovaVisualRoundId,level.ovaRoundResetAt,count,OVA_RoundWinnerFromScores()==TEAM_NONE?0:OVA_RoundWinnerFromScores());
    if(mvp>=0) {
        int id=mvp,visibleId=id;ovaRoundPlayer_t *p=&ovaRoundPlayers[id];
        /* Never highlight a replacement who occupies a departed winner's slot. */
        if(p->left || level.clients[id].pers.connected!=CON_CONNECTED ||
           level.clients[id].sess.sessionTeam!=p->team)visibleId=MAX_CLIENTS;
        OVA_FreezeMvpPose(0,level.ovaVisualRoundId,visibleId);
        OVA_NameHex(name,p->name);
        Com_sprintf(part,sizeof(part)," %i %i %s %i %i %i %i %i %i %i %i",
            p->team,visibleId,name,p->kills,p->damage,p->shots,p->hits,
            p->bestWeapon,p->weaponDamage,p->wShots,p->wHits);
        Q_strcat(ovaMvpPacket,sizeof(ovaMvpPacket),part);
        /* Existing round deltas are already frozen: never use match totals. */
        Com_sprintf(ovaRoundWeaponPacket,sizeof(ovaRoundWeaponPacket),"ova_roundweapons %i %i %i %i",
            level.ovaVisualRoundId,level.ovaRoundResetAt,p->team,visibleId);
        for(i=1;i<WP_NUM_WEAPONS;i++) {
            Com_sprintf(part,sizeof(part)," %i %i %i",p->damageByWeapon[i],p->shotsByWeapon[i],p->hitsByWeapon[i]);
            Q_strcat(ovaRoundWeaponPacket,sizeof(ovaRoundWeaponPacket),part);
        }
    }
    /* Freeze statistics at the kill, but let its world effects remain visible
     * for two authoritative seconds before broadcasting the fixed endscreen. */
    ovaMvpExpires=level.ovaRoundResetAt;ovaMvpShowAt=ovaMvpExpires-OVA_ROUND_MVP_MS;
    ovaMvpBroadcast=qfalse;
    G_LogPrintf("OVA_ROUND_MVP: round=%i winner=%i show=%i end=%i\n",level.ovaVisualRoundId,OVA_RoundWinnerFromScores(),ovaMvpShowAt,ovaMvpExpires);
}

#include "ova_runtime119_match_mvp.inc"
