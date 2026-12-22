/* Legacy timer targets use authored brush triggers, never invented race flags.
 * Only the Race adapter owns this state; ordinary arena triggers are unchanged.
 */
#include "ova_runtime119_race_timer_state.h"
#define OVA_RACE_TIMER_LIMIT 128
static ovaRaceTimerRun_t ovaRaceTimerRuns[MAX_CLIENTS];
static int ovaRaceTimerKind[MAX_GENTITIES],ovaRaceTimerCheckpoint[MAX_GENTITIES];
static int ovaRaceTimerTriggerSlot[MAX_GENTITIES];
static int ovaRaceTimerWait[OVA_RACE_TIMER_LIMIT][MAX_CLIENTS];
static int ovaRaceTimerMode,ovaRaceTimerTargets,ovaRaceTimerCheckpoints;
static int ovaRaceTimerRequiredCheckpoints;
static qboolean ovaGeneratedTimers;
static qboolean ovaRaceTimerHasHaste;

static void OVA_RaceTimerMapReset(void) {
    ovaGeneratedTimers=qfalse;
    memset(ovaRaceTimerRuns,0,sizeof(ovaRaceTimerRuns));
    memset(ovaRaceTimerKind,0,sizeof(ovaRaceTimerKind));
    memset(ovaRaceTimerCheckpoint,0,sizeof(ovaRaceTimerCheckpoint));
    memset(ovaRaceTimerTriggerSlot,0,sizeof(ovaRaceTimerTriggerSlot));
    memset(ovaRaceTimerWait,0,sizeof(ovaRaceTimerWait));
    ovaRaceTimerMode=ovaRaceTimerTargets=ovaRaceTimerCheckpoints=0;
    ovaRaceTimerRequiredCheckpoints=0;
    ovaRaceTimerHasHaste=qfalse;
}
static void OVA_RaceTimerNotify(gentity_t *ent) {
    ovaRaceTimerRun_t *run=&ovaRaceTimerRuns[ent->s.number];
    trap_SendServerCommand(ent->s.number,va("ova_race %i %i %i %i %i %i",
        ovaRaceTimerMode,run->active,run->start,run->elapsed,run->best,
        run->active?run->checkpoints+1:0));
}
static qboolean OVA_RaceTimerPlayer(gentity_t *ent) {
    return ent && ent->inuse && ent->client && ent->s.number>=0 &&
        ent->s.number<MAX_CLIENTS && ent->client->sess.sessionTeam!=TEAM_SPECTATOR &&
        ent->client->ps.pm_type==PM_NORMAL && !ent->client->noclip && ent->health>0;
}
static void OVA_RaceTimerUse(gentity_t *self,gentity_t *other,gentity_t *activator) {
    ovaRaceTimerRun_t *run;int event,best,time,slot;
    if(!ovaRaceTimerMode || !OVA_RaceTimerPlayer(activator))return;
    run=&ovaRaceTimerRuns[activator->s.number];best=run->best;
    time=activator->client->ps.commandTime;
    event=OVA_RaceTimerAdvance(run,ovaRaceTimerKind[self->s.number],
        ovaRaceTimerCheckpoint[self->s.number],time,ovaRaceTimerRequiredCheckpoints);
    if(!event) {
        if(run->active && ovaRaceTimerKind[self->s.number]==OVA_RACE_TIMER_FINISH &&
           time>run->start && ovaRaceTimerRequiredCheckpoints>run->checkpoints) {
            char map[MAX_QPATH];
            trap_Cvar_VariableStringBuffer("mapname",map,sizeof(map));
            if(!Q_strncmp(map,"ova_gen_",8)) {
                trap_SendServerCommand(activator->s.number,va("cp \"Run invalid: missed checkpoint %i\"",run->checkpoints+1));
                OVA_RaceTimerReset(run,qtrue);
                OVA_RaceTimerNotify(activator);
            }
        }
        return;
    }
    if(ovaRaceTimerHasHaste && (event==OVA_RACE_TIMER_START || event==OVA_RACE_TIMER_FINISH))
        activator->client->ps.powerups[PW_HASTE]=0;
    if(event==OVA_RACE_TIMER_CHECKPOINT && self->count>0) {
        activator->client->ps.powerups[PW_HASTE]=level.time+self->count*1000;
        trap_SendServerCommand(activator->s.number,"cp \"HASTE!\"");
    }
    /* A premature finish touch must leave the gate ready for a valid return. */
    slot=other?ovaRaceTimerTriggerSlot[other->s.number]:0;
    if(slot)
        ovaRaceTimerWait[slot-1][activator->s.number]=other->wait<0?-1:time+MAX(1,(int)(other->wait*1000));
    if(event==OVA_RACE_TIMER_FINISH)OVA_RacePersistFinish(activator,0,run->start,run->elapsed);
    OVA_RaceTimerNotify(activator);
    G_LogPrintf("OVA_RACE_TIMER_EVENT: client=%i event=%i splits=%i elapsed=%i best=%i\n",
        activator->s.number,event,run->checkpoints,
        event==OVA_RACE_TIMER_CHECKPOINT?time-run->start:run->elapsed,run->best);
    if(event==OVA_RACE_TIMER_FINISH && (!best || run->best<best))G_UseTargets(self,activator);
}
void OVA_RaceTimerTarget(gentity_t *ent) {
    int kind,required;
    if(g_gametype.integer!=GT_RACE){G_FreeEntity(ent);return;}
    kind=!Q_stricmp(ent->classname,"target_startTimer")?OVA_RACE_TIMER_START:
         !Q_stricmp(ent->classname,"target_stopTimer")?OVA_RACE_TIMER_FINISH:OVA_RACE_TIMER_CHECKPOINT;
    ovaRaceTimerTargets++; /* Validate after knowing whether authored QL points exist. */
    ovaRaceTimerKind[ent->s.number]=kind;
    if(kind==OVA_RACE_TIMER_CHECKPOINT) {
        ovaRaceTimerCheckpoint[ent->s.number]=ovaRaceTimerCheckpoints++;
        if(G_SpawnInt("ova_hasteSeconds","0",&ent->count) && ent->count>0) {
            if(ent->count>30)G_Error("OVA Race: invalid checkpoint Haste duration");
            ovaRaceTimerHasHaste=qtrue;
        }
    }
    if(kind==OVA_RACE_TIMER_FINISH && G_SpawnInt("ova_orderedCheckpoints","0",&required)) {
        if(required<1 || required>OVA_RACE_TIMER_LIMIT-2)G_Error("OVA Race: invalid ordered checkpoint count");
        ovaRaceTimerRequiredCheckpoints=required;
    }
    ent->use=OVA_RaceTimerUse;ent->r.svFlags|=SVF_NOCLIENT;
}
static qboolean OVA_RaceTimerInit(void) {
    int i,j,slot=0,starts=0,finishes=0,reached[MAX_GENTITIES];gentity_t *trigger,*target;
    if(!ovaRaceTimerTargets)return qfalse;
    /* Converted QL maps retain old DeFRaG targets. Authored race_point data
     * remains authoritative; never run two clocks or reject these known maps. */
    if(ovaRacePointCount) {
        for(i=MAX_CLIENTS;i<level.num_entities;i++)if(ovaRaceTimerKind[i])G_FreeEntity(&g_entities[i]);
        OVA_RaceTimerMapReset();return qfalse;
    }
    if(ovaRaceTimerTargets>OVA_RACE_TIMER_LIMIT)G_Error("OVA Race: too many legacy timer targets");
    for(i=MAX_CLIENTS;i<level.num_entities;i++)if(ovaRaceTimerKind[i] &&
       (!g_entities[i].targetname || !*g_entities[i].targetname || g_entities[i].spawnflags))
        G_Error("OVA Race: invalid or unsupported legacy timer target");
    memset(reached,0,sizeof(reached));
    for(i=MAX_CLIENTS;i<level.num_entities;i++) {
        trigger=&g_entities[i];
        if(!trigger->inuse || !trigger->target || !trigger->classname ||
           Q_stricmp(trigger->classname,"trigger_multiple"))continue;
        target=NULL;
        while((target=G_Find(target,FOFS(targetname),trigger->target))!=NULL) {
            if(!ovaRaceTimerKind[target->s.number])continue;
            reached[target->s.number]=1;
            if(!ovaRaceTimerTriggerSlot[i]) {
                if(++slot>OVA_RACE_TIMER_LIMIT || trigger->spawnflags || trigger->random!=0 ||
                   (trigger->wait!=-1 && !(trigger->wait>=0.001f && trigger->wait<=3600.0f)))
                    G_Error("OVA Race: unsupported legacy timer trigger flags/random/wait or capacity");
                ovaRaceTimerTriggerSlot[i]=slot;
            }
        }
    }
    for(i=MAX_CLIENTS;i<level.num_entities;i++)if(ovaRaceTimerKind[i]) {
        if(!reached[i])G_Error("OVA Race: timer requires a directly linked trigger_multiple");
        for(j=MAX_CLIENTS;j<i;j++)if(ovaRaceTimerKind[j] &&
           !Q_stricmp(g_entities[j].targetname,g_entities[i].targetname))
            G_Error("OVA Race: ambiguous legacy timer targetname");
        starts+=ovaRaceTimerKind[i]==OVA_RACE_TIMER_START;
        finishes+=ovaRaceTimerKind[i]==OVA_RACE_TIMER_FINISH;
    }
    if(starts!=1 || finishes!=1)G_Error("OVA Race: legacy adapter requires one unambiguous start and finish");
    if(ovaRaceTimerRequiredCheckpoints && ovaRaceTimerRequiredCheckpoints!=ovaRaceTimerCheckpoints)
        G_Error("OVA Race: wrong number of ordered checkpoint targets");
    {
        char map[MAX_QPATH];
        trap_Cvar_VariableStringBuffer("mapname",map,sizeof(map));
        ovaGeneratedTimers=!Q_strncmp(map,"ova_gen_",8);
    }
    ovaRaceTimerMode=1;ovaRaceCourse.valid=1;
    G_LogPrintf("OVA_RACE_TIMERS: valid targets=%i triggers=%i required checkpoints=%i; per-player waits\n",
        ovaRaceTimerTargets,slot,ovaRaceTimerRequiredCheckpoints);
    return qtrue;
}
/* Return true only for an adapter-owned trigger. Called before the ordinary
 * shared nextthink path. A negative wait is one activation per life/restart. */
qboolean OVA_RaceTimerTrigger(gentity_t *ent,gentity_t *activator) {
    int slot,client,time,*next;
    if(g_gametype.integer!=GT_RACE || !ovaRaceTimerMode)return qfalse;
    slot=ovaRaceTimerTriggerSlot[ent->s.number];if(!slot)return qfalse;
    if(!OVA_RaceTimerPlayer(activator))return qtrue;
    client=activator->s.number;time=activator->client->ps.commandTime;
    next=&ovaRaceTimerWait[slot-1][client];
    if(*next<0 || (*next && time<*next))return qtrue;
    G_UseTargets(ent,activator);return qtrue;
}
static void OVA_RaceTimerResetClient(gentity_t *ent,qboolean keepBest) {
    int i,client=ent->s.number;
    OVA_RaceTimerReset(&ovaRaceTimerRuns[client],keepBest);
    if(ovaRaceTimerHasHaste && ent->client)ent->client->ps.powerups[PW_HASTE]=0;
    for(i=0;i<OVA_RACE_TIMER_LIMIT;i++)ovaRaceTimerWait[i][client]=0;
}

/* A long user command may cross an entire thin timer brush before the normal
 * end-position touch. Test only generated course timing volumes, in travel
 * order, with the same collision hull. Never bridge a teleport or respawn. */
static void OVA_SweepRaceTimers(gentity_t *ent,const vec3_t before,int from,int flags) {
    vec3_t d,lo,hi,pos;
    int i,j,n,count,ids[OVA_RACE_TIMER_LIMIT];
    float length;
    if(!ovaGeneratedTimers || !OVA_RaceTimerPlayer(ent) ||
       ((flags^ent->client->ps.eFlags)&EF_TELEPORT_BIT) ||
       ent->client->ps.commandTime<=from)return;
    VectorSubtract(ent->client->ps.origin,before,d);
    length=VectorLength(d);
    if(length<32 || length>1024)return;
    for(j=0;j<3;j++) {
        lo[j]=MIN(before[j],ent->client->ps.origin[j])+ent->r.mins[j];
        hi[j]=MAX(before[j],ent->client->ps.origin[j])+ent->r.maxs[j];
    }
    count=trap_EntitiesInBox(lo,hi,ids,OVA_RACE_TIMER_LIMIT);
    for(i=0;i<count;) {
        if(!ovaRaceTimerTriggerSlot[ids[i]])ids[i]=ids[--count];
        else i++;
    }
    n=(int)(length/16)+1;
    for(i=1;i<n && count;i++) {
        VectorMA(before,(float)i/n,d,pos);
        VectorAdd(pos,ent->r.mins,lo);
        VectorAdd(pos,ent->r.maxs,hi);
        for(j=0;j<count;) {
            gentity_t *gate=g_entities+ids[j];
            if(!trap_EntityContact(lo,hi,gate)){j++;continue;}
            ids[j]=ids[--count];
            OVA_RaceTimerTrigger(gate,ent);
        }
    }
}
