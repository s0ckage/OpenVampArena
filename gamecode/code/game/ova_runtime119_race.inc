/* Server-owned Race in the existing GAME VM. CA ranks/rounds are not used. */
#include "ova_runtime119_race_course.h"
static ovaRacePoint_t ovaRacePoints[OVA_RACE_MAX_POINTS];
static ovaRaceCourse_t ovaRaceCourse;
static ovaRaceRun_t ovaRaceRuns[MAX_CLIENTS];
static int ovaRacePointCount;

void OVA_RacePoint(gentity_t *ent) {
    ovaRacePoint_t *point;
    if(g_gametype.integer!=GT_RACE){G_FreeEntity(ent);return;}
    if(ovaRacePointCount>=OVA_RACE_MAX_POINTS){ovaRacePointCount++;G_FreeEntity(ent);return;}
    point=&ovaRacePoints[ovaRacePointCount++];
    point->name=ent->targetname;point->target=ent->target;
    VectorCopy(ent->s.origin,point->origin);
    VectorCopy(ent->s.angles,point->angles);
    /* Map-local client markers do not consume snapshot entities. */
    G_FreeEntity(ent);
}

static void OVA_RaceNotify(gentity_t *ent) {
    ovaRaceRun_t *run=&ovaRaceRuns[ent->s.number];
    trap_SendServerCommand(ent->s.number,va("ova_race %i %i %i %i %i %i %i",
        ovaRaceCourse.valid,run->active,run->startTime,run->finishTime,
        run->bestTime,run->next,run->route));
}

static void OVA_RacePersistInit(void);
static void OVA_RacePersistLoad(gentity_t *);
static void OVA_RacePersistInvalidate(void);
static void OVA_RacePersistDisconnect(int);
static void OVA_RacePersistFinish(gentity_t *,int,int,int);
static void OVA_RaceTopInvalidate(void);
static const char *OVA_RaceTopKey(int);
static void OVA_RaceTopRefresh(int);
static void OVA_RaceGhostInvalidate(void);
static void OVA_RaceGhostPreload(void);
static void OVA_RaceGhostStop(int clientNum);
static void OVA_RaceGhostFinish(gentity_t *ent, int route, int elapsed);
#include "ova_runtime119_race_timers.inc"
#include "ova_runtime119_race-record-rules.inc"
#include "ova_runtime119_race_persistence.inc"
#include "ova_beta090_race_top8.inc"
#include "ova_race_ghost.inc"

void OVA_RaceInit(void) {
    if(g_gametype.integer!=GT_RACE)return;
    memset(ovaRaceRuns,0,sizeof(ovaRaceRuns));
    ovaRaceTimerMode=0;
    /* Explicit QL graph takes precedence; malformed graphs cannot become Defrag. */
    if(ovaRacePointCount ? !OVA_RaceValidate(ovaRacePoints,ovaRacePointCount,&ovaRaceCourse) : !OVA_RaceTimerInit()) {
        G_Error("OVA Race: unsupported or cyclic start/checkpoint/finish paths (%i race_point entities)",ovaRacePointCount);
        return;
    }
    OVA_RaceRecordInit();OVA_RacePersistInit();OVA_RaceGhostPreload();
    level.warmupTime=0;trap_SetConfigstring(CS_WARMUP,"0");
    if(!ovaRaceTimerMode)G_LogPrintf("OVA_RACE_COURSE: valid points=%i; point-trigger axes x2 from RX04; flags161.270x161.270x403.175 CP160x160x352; centers/markers unchanged; QL trigger parity unverified\n",ovaRaceCourse.count);
}

/* Race points may denote floor level rather than player-origin height.
 * Preserve valid authored positions; only lift a blocked standing hull within
 * the original 64-unit start volume. No horizontal relocation or map edits. */
static qboolean OVA_RaceSpawnOrigin(const vec3_t point,int clientNum,vec3_t origin) {
    vec3_t mins={-15,-15,MINS_Z},maxs={15,15,32},candidate;
    trace_t trace;int lift;
    for(lift=0;lift<32;lift++) {
        VectorCopy(point,candidate);candidate[2]+=lift+1; /* TeleportPlayer adds1. */
        trap_Trace(&trace,candidate,mins,maxs,candidate,clientNum,MASK_PLAYERSOLID & ~CONTENTS_BODY);
        if(!trace.startsolid && !trace.allsolid) {
            VectorCopy(point,origin);origin[2]+=lift;
            if(lift)G_LogPrintf("OVA_RACE_SPAWN: client=%i floor-clearance lift=%i\n",clientNum,lift);
            return qtrue;
        }
    }
    return qfalse;
}

static void OVA_RaceArrivalEvent(gentity_t *ent) {
    gentity_t *event=G_TempEntity(ent->client->ps.origin,EV_PLAYER_TELEPORT_IN);
    event->s.clientNum=ent->s.clientNum;
}

static void OVA_RaceResetInternal(gentity_t *ent,qboolean respawn,qboolean spawning) {
    ovaRaceRun_t *run;
    int best,route,bests[OVA_RACE_MAX_POINTS];
    OVA_RacePersistLoad(ent);
    if(g_gametype.integer!=GT_RACE || !ent->client || ent->s.number<0 || ent->s.number>=MAX_CLIENTS)return;
    if(ovaRaceTimerMode) {
        OVA_RaceTimerResetClient(ent,qtrue);
        if(respawn && ent->client->sess.sessionTeam!=TEAM_SPECTATOR) {
            vec3_t origin,angles;
            SelectSpawnPoint(ent,ent->client->ps.origin,origin,angles);
            OVA_TeleportSpawnPosition(ent,origin,angles);
            OVA_RaceArrivalEvent(ent);
            VectorClear(ent->client->ps.velocity);
            ent->client->ps.pm_time=0;ent->client->ps.pm_flags&=~PMF_TIME_KNOCKBACK;
            ent->client->ps.stats[STAT_WEAPONS]=(1<<WP_GAUNTLET)|(1<<WP_ROCKET_LAUNCHER)|(1<<WP_PLASMAGUN)|(1<<WP_GRENADE_LAUNCHER);
            ent->client->ps.ammo[WP_ROCKET_LAUNCHER]=999;
            ent->client->ps.ammo[WP_PLASMAGUN]=999;
            ent->client->ps.ammo[WP_GRENADE_LAUNCHER]=-1;
            ent->client->ps.weapon=WP_ROCKET_LAUNCHER;
            ent->health=ent->client->ps.stats[STAT_HEALTH]=300;
        }
        OVA_RaceTimerNotify(ent);return;
    }
    run=&ovaRaceRuns[ent->s.number];best=run->bestTime;route=run->route;
    memcpy(bests,run->bestByRoute,sizeof(bests));
    memset(run,0,sizeof(*run));run->bestTime=best;run->route=route;
    memcpy(run->bestByRoute,bests,sizeof(bests));
    if(respawn && ovaRaceCourse.valid && ent->client->sess.sessionTeam!=TEAM_SPECTATOR) {
        vec3_t origin,angles;
        if(route<0 || route>=ovaRaceCourse.startCount)route=0;
        if(G_Find(NULL,FOFS(classname),"info_player_deathmatch")) {
            SelectSpawnPoint(ent,ent->client->ps.origin,origin,angles);
        } else {
            if(!OVA_RaceSpawnOrigin(ovaRacePoints[ovaRaceCourse.starts[route]].origin,ent->s.number,origin)) {
                trap_SendServerCommand(ent->s.number,"cp \"Race start is blocked by map geometry.\"");
                OVA_RaceNotify(ent);return;
            }
            VectorCopy(ovaRacePoints[ovaRaceCourse.starts[route]].angles,angles);
        }
        /* Normal map spawns start behind the authored timing flag. */
        OVA_TeleportSpawnPosition(ent,origin,angles);
            OVA_RaceArrivalEvent(ent);
        VectorClear(ent->client->ps.velocity);
        ent->client->ps.pm_time=0;
        ent->client->ps.pm_flags &= ~PMF_TIME_KNOCKBACK;
        run->startInside=OVA_RaceInside(origin,ovaRacePoints[ovaRaceCourse.starts[route]].origin);
        ent->client->ps.stats[STAT_WEAPONS]=(1<<WP_GAUNTLET)|(1<<WP_ROCKET_LAUNCHER)|(1<<WP_PLASMAGUN)|(1<<WP_GRENADE_LAUNCHER);
        ent->client->ps.ammo[WP_ROCKET_LAUNCHER]=999;
        ent->client->ps.ammo[WP_PLASMAGUN]=999;
        ent->client->ps.ammo[WP_GRENADE_LAUNCHER]=-1;
        ent->client->ps.weapon=WP_ROCKET_LAUNCHER;
        ent->health=ent->client->ps.stats[STAT_HEALTH]=300;
    }
    OVA_RaceNotify(ent);
}

void OVA_RaceReset(gentity_t *ent,qboolean respawn) {
    OVA_RaceResetInternal(ent,respawn,qfalse);
}
void OVA_RaceSpawnReset(gentity_t *ent) {
    OVA_RaceResetInternal(ent,qtrue,qtrue);
}

void OVA_RaceDisconnect(int clientNum) {
    OVA_RaceRecordDisconnect(clientNum);OVA_RacePersistDisconnect(clientNum);
    if(clientNum>=0 && clientNum<MAX_CLIENTS)memset(&ovaRaceRuns[clientNum],0,sizeof(ovaRaceRuns[clientNum]));
    if(clientNum>=0 && clientNum<MAX_CLIENTS)OVA_RaceTimerResetClient(&g_entities[clientNum],qfalse);
}

void OVA_RaceThink(gentity_t *ent,const vec3_t before,int fromTime,int beforeFlags) {
    int event;
    ovaRaceRun_t *run;
    if(g_gametype.integer!=GT_RACE || !ent->client || !ovaRaceCourse.valid)return;
    if(ovaRaceTimerMode) {
        OVA_SweepRaceTimers(ent,before,fromTime,beforeFlags);
        if(!OVA_RaceTimerPlayer(ent) && ovaRaceTimerRuns[ent->s.number].active) {
            OVA_RaceTimerResetClient(ent,qtrue);OVA_RaceTimerNotify(ent);
        }
        return;
    }
    run=&ovaRaceRuns[ent->s.number];
    if(ent->client->sess.sessionTeam==TEAM_SPECTATOR || ent->client->ps.pm_type!=PM_NORMAL ||
       ent->client->noclip || ent->health<=0 || ((beforeFlags^ent->client->ps.eFlags)&EF_TELEPORT_BIT)) {
        if(run->active)OVA_RaceReset(ent,qfalse);
        return;
    }
    event=OVA_RaceAdvance(ovaRacePoints,&ovaRaceCourse,run,before,ent->client->ps.origin,fromTime,ent->client->ps.commandTime);
    if(event==3)OVA_RacePersistFinish(ent,run->route,run->startTime,run->finishTime);
    if(event) {
        OVA_RaceNotify(ent);
        G_LogPrintf("OVA_RACE_EVENT: client=%i event=%i next=%i time=%i best=%i\n",ent->s.number,event,run->next,run->finishTime,run->bestTime);
    }
}

qboolean OVA_RaceCommand(gentity_t *ent,const char *cmd) {
    if(g_gametype.integer!=GT_RACE || Q_stricmp(cmd,"race_restart"))return qfalse;
    if(ent->client->sess.sessionTeam!=TEAM_SPECTATOR && !level.intermissiontime &&
       level.time-ent->client->respawnTime>=500) {
        ent->client->respawnTime=level.time;OVA_RaceReset(ent,qtrue);
    }
    return qtrue;
}
