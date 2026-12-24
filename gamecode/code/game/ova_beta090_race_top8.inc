/* No per-frame file access: lazy route load, confirmed-finish writes, and
 * scoreboard requests only. The same map and effective physics key as PBs. */
#include "ova_beta090_race_top8.h"
static struct {int loaded,pending;char key[65];ovaRaceTop_t rows[8];} ovaRaceTop[OVA_RECORD_ROUTES];
static char ovaRaceBoardAnnounced[65];
/* Prime the worker cache on activation and after a confirmed finish.
 * One entry per route, no reads or polling work when idle. */
static int ovaTopQueue[OVA_RECORD_ROUTES],ovaTopHead,ovaTopCount,ovaTopNext;
static void OVA_RaceTopInvalidate(void) {
    memset(ovaRaceTop,0,sizeof(ovaRaceTop));
    ovaRaceBoardAnnounced[0]=0;
    ovaTopHead=ovaTopCount=ovaTopNext=0;
}
static void OVA_RaceTopRefresh(int route) {
    if(route<0 || route>=OVA_RECORD_ROUTES)return;
    ovaRaceTop[route].loaded=0;
    if(!ovaRaceTop[route].pending)
        ovaTopQueue[(ovaTopHead+ovaTopCount++)%OVA_RECORD_ROUTES]=route;
    ovaRaceTop[route].pending=40;
}
static const char *OVA_RaceTopKey(int route) {
    if(!ovaRaceTop[route].key[0] && ovaRecordDir[0] && ovaRaceRulesReady) {
        const char *rules=ovaRaceRecordBanks[ovaRaceRecordBank].hash;
        ovaRuleSha_t sha;
        if(strlen(rules)!=64)return "";
        OVA_ShaInit(&sha);OVA_ShaString(&sha,"ova-race-top8.1");OVA_ShaString(&sha,ovaRecordMap);
        OVA_ShaString(&sha,rules);OVA_ShaWord(&sha,route);OVA_ShaFinish(&sha,ovaRaceTop[route].key);
    }
    return ovaRaceTop[route].key;
}
static void OVA_RaceTopLoad(int route) {
    char file[224];byte bytes[OVA_TOP8_BYTES];int size;
    if(route<0 || route>=OVA_RECORD_ROUTES || ovaRaceTop[route].loaded)return;
    if(!OVA_RaceTopKey(route)[0])return;
    ovaRaceTop[route].loaded=1;
    Com_sprintf(file,sizeof(file),"%s/%.64s-top8.rec",ovaRecordDir,ovaRaceTop[route].key);
    size=trap_OVA_RecordRead(file,bytes,sizeof(bytes));
    if(size>=-1 && !OVA_Top8Decode(bytes,size,ovaRaceTop[route].key,ovaRaceTop[route].rows)) {
        strcpy(file+strlen(file)-4,".bak");
        size=trap_OVA_RecordRead(file,bytes,sizeof(bytes));
        if(size>0 && OVA_Top8Decode(bytes,size,ovaRaceTop[route].key,ovaRaceTop[route].rows))
            G_LogPrintf("OVA_RACE_TOP8_RECOVERED: route=%i\n",route);
    }
    if(size==-2 || size==-4) {
        ovaRaceTop[route].loaded=0;
        return;
    }
    if(size==-3)ovaRaceTop[route].key[0]=0;
}
static void OVA_RaceBoardFrame(void) {
    const char *key=OVA_RaceTopKey(0);
    int route;
    if(!key[0])return;
    if(strcmp(ovaRaceBoardAnnounced,key)){
        if(trap_Cvar_VariableIntegerValue("sv_ovaRaceBoard"))trap_OVA_RaceBoard(ovaRecordDir,key);
        Q_strncpyz(ovaRaceBoardAnnounced,key,sizeof(ovaRaceBoardAnnounced));
        OVA_RaceTopRefresh(0);
    }
    if(!ovaTopCount || level.time<ovaTopNext)return;
    route=ovaTopQueue[ovaTopHead];
    ovaTopHead=(ovaTopHead+1)%OVA_RECORD_ROUTES;
    ovaTopCount--;
    OVA_RaceTopLoad(route);
    if(!ovaRaceTop[route].loaded && --ovaRaceTop[route].pending>0)
        ovaTopQueue[(ovaTopHead+ovaTopCount++)%OVA_RECORD_ROUTES]=route;
    else ovaRaceTop[route].pending=0;
    ovaTopNext=level.time+50;
}
void OVA_RaceScores(gentity_t *ent) {
    int i,c,count=0,route,best;char command[256],name[OVA_NAME_PLAIN_CAPACITY*2];
    static const char hex[]="0123456789abcdef";
    if(g_gametype.integer!=GT_RACE || !ent || !ent->client)return;
    route=ovaRaceTimerMode?0:ovaRaceRuns[ent->s.number].route;
    if(route<0 || route>=OVA_RECORD_ROUTES)return;
    Com_sprintf(command,sizeof(command),"ova_raceplayers");
    for(i=0;i<level.maxclients && count<8;i++) {
        gentity_t *player=&g_entities[i];
        if(!player->client || player->client->pers.connected!=CON_CONNECTED ||
           player->client->sess.sessionTeam==TEAM_SPECTATOR)continue;
        OVA_RacePersistLoad(player);
        best=ovaRaceTimerMode?ovaRaceTimerRuns[i].best:ovaRaceRuns[i].bestByRoute[route];
        Q_strcat(command,sizeof(command),va(" %i %i",i,best));count++;
    }
    trap_SendServerCommand(ent->s.number,command);
    OVA_RaceTopLoad(route);count=0;
    if(route>=0 && route<OVA_RECORD_ROUTES)while(count<8 && ovaRaceTop[route].rows[count].time)count++;
    trap_SendServerCommand(ent->s.number,va("ova_racetop %i %i",route,count));
    for(i=0;i<count;i++) {
        const ovaRaceTop_t *row=&ovaRaceTop[route].rows[i];
        for(c=0;row->name[c] && c<OVA_NAME_PLAIN_CAPACITY-1;c++) {
            unsigned int ch=(unsigned char)row->name[c];name[c*2]=hex[ch>>4];name[c*2+1]=hex[ch&15];
        }
        name[c*2]=0;if(!c)strcpy(name,"20");
        trap_SendServerCommand(ent->s.number,va("ova_racetoprow %i %i %s",i,row->time,name));
    }
}
