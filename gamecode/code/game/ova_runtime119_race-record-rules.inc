/* Map-local/session-personal records, as before. Eight bounded rule banks;
 * replacing a bank loses that old PB, never assigns it to another ruleset.
 * No disk access or filesystem discovery in movement/trigger processing. */
#define OVA_RACE_RULE_BANKS 8
static struct {
    char hash[65];
    int timerBest[MAX_CLIENTS],routeBest[MAX_CLIENTS][OVA_RACE_MAX_POINTS];
} ovaRaceRecordBanks[OVA_RACE_RULE_BANKS];
static int ovaRaceRecordBank,ovaRaceRecordNext;
static qboolean ovaRaceRulesReady;
void OVA_RaceMovementBeginMap(void) { ovaRaceRulesReady=qfalse; }
static void OVA_RaceRecordInit(void) {
    char hash[65];
    memset(ovaRaceRecordBanks,0,sizeof(ovaRaceRecordBanks));
    ovaRaceRecordBank=0;ovaRaceRecordNext=1;ovaRaceRulesReady=qtrue;
    trap_Cvar_VariableStringBuffer("ova_movementHash",hash,sizeof(hash));
    Q_strncpyz(ovaRaceRecordBanks[0].hash,hash,sizeof(ovaRaceRecordBanks[0].hash));
}
void OVA_RaceMovementChanged(const char *hash) {
    int i,j,bank=-1;gentity_t *ent;
    if(g_gametype.integer!=GT_RACE || !ovaRaceRulesReady ||
       !strcmp(hash,ovaRaceRecordBanks[ovaRaceRecordBank].hash))return;
    /* Save bests only. Running/finished attempts and trigger wait occupancy
     * cannot carry over to a changed physics configuration. */
    for(i=0;i<MAX_CLIENTS;i++) {
        ovaRaceRecordBanks[ovaRaceRecordBank].timerBest[i]=ovaRaceTimerRuns[i].best;
        memcpy(ovaRaceRecordBanks[ovaRaceRecordBank].routeBest[i],ovaRaceRuns[i].bestByRoute,
            sizeof(ovaRaceRuns[i].bestByRoute));
    }
    for(i=0;i<OVA_RACE_RULE_BANKS;i++)if(!strcmp(hash,ovaRaceRecordBanks[i].hash))bank=i;
    if(bank<0) {
        bank=ovaRaceRecordNext;ovaRaceRecordNext=(ovaRaceRecordNext+1)%OVA_RACE_RULE_BANKS;
        memset(&ovaRaceRecordBanks[bank],0,sizeof(ovaRaceRecordBanks[bank]));
        Q_strncpyz(ovaRaceRecordBanks[bank].hash,hash,sizeof(ovaRaceRecordBanks[bank].hash));
    }
    ovaRaceRecordBank=bank;OVA_RacePersistInvalidate();OVA_RaceGhostPreload();
    for(i=0;i<MAX_CLIENTS;i++) {
        memset(&ovaRaceRuns[i],0,sizeof(ovaRaceRuns[i]));
        OVA_RaceTimerReset(&ovaRaceTimerRuns[i],0);
        ovaRaceTimerRuns[i].best=ovaRaceRecordBanks[bank].timerBest[i];
        memcpy(ovaRaceRuns[i].bestByRoute,ovaRaceRecordBanks[bank].routeBest[i],sizeof(ovaRaceRuns[i].bestByRoute));
        ovaRaceRuns[i].bestTime=ovaRaceRuns[i].bestByRoute[0];
        for(j=0;j<OVA_RACE_TIMER_LIMIT;j++)ovaRaceTimerWait[j][i]=0;
        ent=&g_entities[i];
        if(ent->inuse && ent->client && ent->client->pers.connected==CON_CONNECTED) {
            ent->client->ps.stats[STAT_EXTFLAGS]&=~EXTFL_EDGEASSIST_USED;
            OVA_RaceReset(ent,qtrue);
            trap_SendServerCommand(i,"print \"Movement rules changed; Race attempt reset.\n\"");
        }
    }
    G_LogPrintf("OVA_RACE_RULE_RESET: map-local bank=%i rules=%s; all attempts invalidated\n",bank,hash);
}
static void OVA_RaceRecordDisconnect(int client) {
    int i;
    if(client<0 || client>=MAX_CLIENTS)return;
    for(i=0;i<OVA_RACE_RULE_BANKS;i++) {
        ovaRaceRecordBanks[i].timerBest[client]=0;
        memset(ovaRaceRecordBanks[i].routeBest[client],0,sizeof(ovaRaceRecordBanks[i].routeBest[client]));
    }
}
