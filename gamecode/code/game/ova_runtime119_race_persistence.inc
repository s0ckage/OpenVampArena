/* Server-confirmed PBs only. No import from session banks; no per-frame I/O.
 * GUID is existing unauthenticated Q3 identity, not an anti-cheat account.
 * Missing/invalid GUID and bots keep session records only. */
#include "ova_runtime119_race_record_codec.h"
static char ovaRecordDir[49],ovaRecordMap[65];
static struct {char key[65],player[65];int loaded,best[OVA_RECORD_ROUTES];} ovaRecordClients[MAX_CLIENTS];
static void OVA_RacePersistInit(void) {
    char map[MAX_QPATH],checksum[65],dir[MAX_CVAR_VALUE_STRING];int i;
    qboolean stableCourseRequired;
    ovaRuleSha_t sha;
    OVA_RacePersistInvalidate();ovaRecordDir[0]=0;
    trap_Cvar_Register(NULL,"g_raceRecords","race-records",CVAR_ARCHIVE|CVAR_LATCH);
    trap_Cvar_VariableStringBuffer("g_raceRecords",dir,sizeof(dir));
    if(!dir[0])return;
    if(strlen(dir)>48 || (strcmp(dir,"race-records") && Q_strncmp(dir,"race-records/",13)) ||
       strstr(dir,"..") || strstr(dir,"//") || dir[strlen(dir)-1]=='/') {
        G_Printf("Race persistence disabled: invalid g_raceRecords directory.\n");return;
    }
    for(i=0;dir[i];i++)if(!((dir[i]>='a' && dir[i]<='z') ||
        (dir[i]>='0' && dir[i]<='9') || dir[i]=='/' || dir[i]=='-' || dir[i]=='_')) {
        G_Printf("Race persistence disabled: invalid directory character.\n");return;
    }
    Q_strncpyz(ovaRecordDir,dir,sizeof(ovaRecordDir));
    trap_Cvar_VariableStringBuffer("mapname",map,sizeof(map));
    trap_Cvar_VariableStringBuffer("sv_mapChecksum",checksum,sizeof(checksum));
    /* These recipes require the generator's gameplay checksum.
     * Their older IDs still use the original record keys. */
    stableCourseRequired = strlen(map)==22 &&
        (!Q_strncmp(map,"ova_gen_461",11) || !Q_strncmp(map,"ova_gen_601",11) ||
         !Q_strncmp(map,"ova_gen_711",11) || !Q_strncmp(map,"ova_gen_721",11) || !Q_strncmp(map,"ova_gen_731",11) || !Q_strncmp(map,"ova_gen_741",11) || !Q_strncmp(map,"ova_gen_751",11));
    if(stableCourseRequired || (strlen(map)==22 &&
        (!Q_strncmp(map,"ova_gen_171",11) || !Q_strncmp(map,"ova_gen_421",11)))) {
        char course[65];
        qboolean courseValid=qfalse;
        fileHandle_t keyFile=0;
        int length=trap_FS_FOpenFile(va("maps/%s.racekey",map),&keyFile,FS_READ);
        if(keyFile) {
            if(length==64) {
                trap_FS_Read(course,64,keyFile);
                course[64]='\0';
                for(i=0;i<64;i++)
                    if(!((course[i]>='0'&&course[i]<='9')||(course[i]>='a'&&course[i]<='f')))break;
                if(i==64) {
                    Q_strncpyz(checksum,course,sizeof(checksum));
                    courseValid=qtrue;
                }
            }
            trap_FS_FCloseFile(keyFile);
        }
        if(stableCourseRequired && !courseValid) {
            G_Printf("Race persistence disabled: missing or invalid course checksum.\n");
            ovaRecordDir[0]=0;
            return;
        }
    }
    OVA_ShaInit(&sha);OVA_ShaString(&sha,ovaRaceTimerMode?"ova-race-map.2-start-entry":"ova-race-map.4-rx-trigger-axes2");
    OVA_ShaString(&sha,map);OVA_ShaString(&sha,checksum);OVA_ShaWord(&sha,ovaRaceTimerMode);
    /* Keep every original BSP's existing record key. Entity overrides can
     * change the timing route without changing the BSP checksum. */
    if (level.ovaRaceEntityOverrideHash[0]) {
        OVA_ShaString(&sha, "entity-override");
        OVA_ShaString(&sha, level.ovaRaceEntityOverrideHash);
    }
    OVA_ShaFinish(&sha,ovaRecordMap);
}
static void OVA_RacePersistInvalidate(void) {
    memset(ovaRecordClients,0,sizeof(ovaRecordClients));
    OVA_RaceTopInvalidate();
    OVA_RaceGhostInvalidate();
}
static void OVA_RacePersistDisconnect(int c) {
    if(c<0 || c>=MAX_CLIENTS)return;
    memset(&ovaRecordClients[c],0,sizeof(ovaRecordClients[c]));
    OVA_RaceGhostStop(c);
}
static qboolean OVA_RacePersistIdentify(gentity_t *ent) {
    int c=ent->s.number,i;
    char guid[33],rules[65];
    ovaRuleSha_t sha;
    if(!ovaRecordDir[0] || !ovaRaceRulesReady || (ent->r.svFlags&SVF_BOT))return qfalse;
    if(ovaRecordClients[c].key[0])return qtrue;
    if(strlen(ent->client->pers.guid)!=32)return qfalse;
    for(i=0;i<32;i++) {
        char ch=ent->client->pers.guid[i];
        if(ch>='A' && ch<='F')ch+=32;
        if(!((ch>='0' && ch<='9') || (ch>='a' && ch<='f')))return qfalse;
        guid[i]=ch;
    }
    guid[32]=0;
    Q_strncpyz(rules,ovaRaceRecordBanks[ovaRaceRecordBank].hash,sizeof(rules));
    if(strlen(rules)!=64)return qfalse;
    OVA_ShaInit(&sha);OVA_ShaString(&sha,"ova-race-player.1");OVA_ShaString(&sha,guid);
    OVA_ShaFinish(&sha,ovaRecordClients[c].player);
    OVA_ShaInit(&sha);OVA_ShaString(&sha,"ova-race-record.1");
    OVA_ShaString(&sha,ovaRecordMap);OVA_ShaString(&sha,rules);OVA_ShaFinish(&sha,ovaRecordClients[c].key);
    return qtrue;
}

static void OVA_RacePersistLoad(gentity_t *ent) {
    int c,i,size;
    char file[224];byte bytes[OVA_RECORD_BYTES];
    if(g_gametype.integer!=GT_RACE || !ent || !ent->client)return;
    c=ent->s.number;
    if(c<0 || c>=MAX_CLIENTS || ovaRecordClients[c].loaded)return;
    ovaRecordClients[c].loaded=1;
    if(!OVA_RacePersistIdentify(ent))return;
    Com_sprintf(file,sizeof(file),"%s/%.32s-%.32s.rec",ovaRecordDir,ovaRecordClients[c].key,ovaRecordClients[c].player);
    size=trap_OVA_RecordRead(file,bytes,sizeof(bytes));
    if(size>=-1 && !OVA_RecordDecode(bytes,size,ovaRecordClients[c].key,
                                     ovaRecordClients[c].player,ovaRecordClients[c].best)) {
        strcpy(file+strlen(file)-4,".bak");
        size=trap_OVA_RecordRead(file,bytes,sizeof(bytes));
        if(size>0 && OVA_RecordDecode(bytes,size,ovaRecordClients[c].key,
                                     ovaRecordClients[c].player,ovaRecordClients[c].best))
            G_LogPrintf("OVA_RACE_RECORD_RECOVERED: client=%i verified backup\n",c);
    }
    if(size==-3) {
        ovaRecordClients[c].key[0]=0;
        return;
    }
    if(size==-2 || size==-4) {
        ovaRecordClients[c].loaded=0;
        return;
    }

    if(ovaRaceTimerMode) {
        if(ovaRecordClients[c].best[0] && (!ovaRaceTimerRuns[c].best ||
           ovaRecordClients[c].best[0]<ovaRaceTimerRuns[c].best))ovaRaceTimerRuns[c].best=ovaRecordClients[c].best[0];
    }
    else {for(i=0;i<OVA_RECORD_ROUTES;i++)if(ovaRecordClients[c].best[i] &&
        (!ovaRaceRuns[c].bestByRoute[i] || ovaRecordClients[c].best[i]<ovaRaceRuns[c].bestByRoute[i]))
        ovaRaceRuns[c].bestByRoute[i]=ovaRecordClients[c].best[i];
        ovaRaceRuns[c].bestTime=ovaRaceRuns[c].bestByRoute[ovaRaceRuns[c].route];}
}
static void OVA_RacePersistFinish(gentity_t *ent,int route,int start,int elapsed) {
    int c,queued;
    char name[OVA_NAME_PERSIST_CAPACITY],identity[65];
    const char *board;
    if(!ent || !ent->client || route<0 || route>=OVA_RECORD_ROUTES ||
       elapsed<1 || elapsed>86400000 || !OVA_RecordPolicyValid())return;
    c=ent->s.number;
    /* Both supported course formats finish in server-side movement. A swept
     * gate may be crossed between commands. Never accept a future finish. */
    if(c<0 || c>=level.maxclients || ent!=&g_entities[c] || !OVA_RaceTimerPlayer(ent) ||
       start<0 || start>ent->client->ps.commandTime ||
       elapsed>ent->client->ps.commandTime-start ||
       !OVA_CommunicationKey(c,identity))return;
    OVA_ArchiveRaceFinish(ent,route,elapsed,ovaRaceRecordBanks[ovaRaceRecordBank].hash);
    if(!OVA_RacePersistIdentify(ent))return;
    board=OVA_RaceTopKey(route);
    if(!board[0])return;
    OVA_PlainPlayerName(name,sizeof(name),ent->client->pers.ovaPlainName);
    if(trap_Cvar_VariableIntegerValue("sv_ovaRaceFinishTiming"))
        queued=trap_OVA_RaceFinishTimed(ovaRecordDir,ovaRecordClients[c].key,board,
                                      ovaRecordClients[c].player,name,route,elapsed,c,start);
    else
        queued=trap_OVA_RaceFinish(ovaRecordDir,ovaRecordClients[c].key,board,
                                 ovaRecordClients[c].player,name,route,elapsed);
    if(!queued) {
        G_LogPrintf("OVA_RACE_RECORD_NOT_QUEUED: client=%i route=%i elapsed=%i\n",c,route,elapsed);
        return;
    }
    OVA_RaceGhostFinish(ent,route,elapsed);
    OVA_RaceTopRefresh(route);
    G_LogPrintf("OVA_RACE_RECORD_QUEUED: client=%i route=%i elapsed=%i rules=%s\n",
        c,route,elapsed,ovaRaceRecordBanks[ovaRaceRecordBank].hash);
}

static void OVA_RacePersistFrame(gentity_t *ent) {
    int c=ent->s.number;
    if(!ovaRecordDir[0] || !ovaRaceRulesReady || !ent->client || (ent->r.svFlags&SVF_BOT) ||
       ent->client->pers.connected!=CON_CONNECTED ||
       ent->client->sess.sessionTeam==TEAM_SPECTATOR || ovaRecordClients[c].loaded)return;
    OVA_RacePersistLoad(ent);
    if(ovaRecordClients[c].loaded && ovaRecordClients[c].key[0]) {
        if(ovaRaceTimerMode)OVA_RaceTimerNotify(ent);
        else OVA_RaceNotify(ent);
    }
}
