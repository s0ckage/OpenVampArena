/* Admission requests reuse G_AddBot/SetTeam and the existing bot AI. No second
 * bot implementation. Pending requests own no client/entity/AI allocation. */
#define OVA_BOT_TEAM_LIMIT 8
#define OVA_BOT_REQUEST_LIMIT 16
/* Existing bot AI consumes reliable messages on its normal 100ms think cycle.
 * Drain one admission per cycle between rounds, rather than bursting 16 joins
 * and their config/team/UI broadcasts into a single server frame. */
#define OVA_BOT_ADMISSION_INTERVAL_MS 100
typedef struct {
    char name[MAX_TOKEN_CHARS],altname[MAX_TOKEN_CHARS];
    float skill;
    int team,delay;
} ovaBotRequest_t;
static ovaBotRequest_t ovaBotRequests[OVA_BOT_REQUEST_LIMIT];
static int ovaBotRequestHead,ovaBotRequestCount;
static int ovaBotNextAdmissionTime;
qboolean OVA_BotAdmissionPending(void) { return ovaBotRequestCount>0; }

static void OVA_BotNotice(const char *text) {
    G_Printf("OVA BOT: %s\n",text);
    G_SendAdmissionNotice(va("print \"%s\n\"",text));
    G_SendAdmissionNotice(va("cp \"%s\"",text));
}
static void OVA_ResetBotRequests(void) {
    memset(ovaBotRequests,0,sizeof(ovaBotRequests));
    ovaBotRequestHead=ovaBotRequestCount=0;
    ovaBotNextAdmissionTime=0;
}
static int OVA_BotTeamCount(int team,qboolean reservations) {
    int i,count=0;
    for(i=0;i<level.maxclients;i++) {
        if(level.clients[i].pers.connected!=CON_DISCONNECTED &&
            level.clients[i].sess.sessionTeam==team)count++;
    }
    if(reservations)for(i=0;i<ovaBotRequestCount;i++)
        if(ovaBotRequests[(ovaBotRequestHead+i)%OVA_BOT_REQUEST_LIMIT].team==team)count++;
    return count;
}
static int OVA_BotChooseTeam(const char *requested,qboolean reservations) {
    int red=OVA_BotTeamCount(TEAM_RED,reservations),blue=OVA_BotTeamCount(TEAM_BLUE,reservations),team;
    if(!Q_stricmp(requested,"red"))team=TEAM_RED;
    else if(!Q_stricmp(requested,"blue"))team=TEAM_BLUE;
    else if(!requested[0] || !Q_stricmp(requested,"auto")) {
        if(red!=blue)team=red<blue?TEAM_RED:TEAM_BLUE;
        else team=level.teamScores[TEAM_RED]<=level.teamScores[TEAM_BLUE]?TEAM_RED:TEAM_BLUE;
    } else {OVA_BotNotice("INVALID TEAM: USE RED, BLUE OR AUTO");return 0;}
    if((team==TEAM_RED?red:blue)>=(g_gametype.integer==GT_ELIMINATION?OVA_MaxTeamSize():OVA_BOT_TEAM_LIMIT)){OVA_BotNotice("TEAM IS FULL");return 0;}
    /* Match the existing free-warmup roster policy: a configured host roster
     * arrives one bot at a time. Its temporarily larger side must not lose
     * selected bots before the complementary side is admitted. Caps and the
     * normal pre-match balance remain authoritative; live boundaries retain
     * the original numerical admission guard. */
    if(!OVA_FreeJoinWarmup() && (team==TEAM_RED?red-blue:blue-red)>0){OVA_BotNotice("TEAM BALANCE: SELECT THE SMALLER TEAM OR AUTO");return 0;}
    return team;
}
static qboolean OVA_BotPreflight(const char *name) {
    char *info;
    if(!trap_Cvar_VariableIntegerValue("bot_enable")){OVA_BotNotice("BOTS DISABLED: RESTART THE LOCAL SERVER WITH BOTS ENABLED");return qfalse;}
    if(!trap_AAS_Initialized()){OVA_BotNotice("BOT CANNOT SPAWN ON THIS MAP: AAS DATA NOT AVAILABLE");return qfalse;}
    info=G_GetBotInfoByName(name);
    if(!info || !Info_ValueForKey(info,"aifile")[0]){OVA_BotNotice("BOT DATA NOT AVAILABLE");return qfalse;}
    return qtrue;
}
static void OVA_CreateRequestedBot(ovaBotRequest_t *request) {
    const char *team;
    int clientNum;
    if(!OVA_BotPreflight(request->name))return;
    team=request->team==TEAM_RED?"red":"blue";
    if(!OVA_BotChooseTeam(team,qfalse))return;
    clientNum=G_AddBot(request->name,request->skill,team,request->delay,request->altname);
    if(clientNum<0)return;
    /* Use the normal team admission path. AI's later identical team command
     * becomes a no-op; it cannot allocate another bot or exceed the cap. */
    if(!request->delay)SetTeam(&g_entities[clientNum],(char*)team);
    trap_SendServerCommand(-1,"loaddefered\n");
    if(level.clients[clientNum].sess.sessionTeam==TEAM_SPECTATOR)
        OVA_BotNotice("BOT WILL JOIN NEXT ROUND");
    else OVA_BotNotice("BOT ADDED - UNRANKED");
}
static void OVA_RequestBot(const char *name,float skill,const char *requested,int delay,const char *altname) {
    ovaBotRequest_t request;
    int team;
    if(!OVA_BotPreflight(name))return;
    team=OVA_BotChooseTeam(requested,qtrue);if(!team)return;
    memset(&request,0,sizeof(request));
    Q_strncpyz(request.name,name,sizeof(request.name));
    Q_strncpyz(request.altname,altname,sizeof(request.altname));
    request.skill=MAX(1,MIN(skill,5));request.team=team;
    request.delay=0; /* Elimination admission is tied to a boundary, not a timer. */
    if(level.ovaVisualRoundActive || level.intermissiontime || ovaBotRequestCount || level.time<ovaBotNextAdmissionTime) {
        if(ovaBotRequestCount==OVA_BOT_REQUEST_LIMIT){OVA_BotNotice("BOT QUEUE IS FULL");return;}
        ovaBotRequests[(ovaBotRequestHead+ovaBotRequestCount)%OVA_BOT_REQUEST_LIMIT]=request;
        ovaBotRequestCount++;
        /* A Create Game roster is one queue transition, not fourteen identical
         * print/cp pairs while the host is still loading. Keep each admission's
         * result and the server log; notify clients once when the queue opens. */
        if(ovaBotRequestCount==1)
            OVA_BotNotice(level.ovaVisualRoundActive || level.intermissiontime?"BOT WILL JOIN NEXT ROUND":"BOT ADMISSION QUEUED");
        else G_Printf("OVA BOT: BOT ADMISSION QUEUED (%i pending)\n",ovaBotRequestCount);
        return;
    }
    OVA_CreateRequestedBot(&request);ovaBotNextAdmissionTime=level.time+OVA_BOT_ADMISSION_INTERVAL_MS;
}
void OVA_ProcessPendingBots(void) {
    ovaBotRequest_t request;
    if(!ovaBotRequestCount || level.ovaVisualRoundActive || level.intermissiontime ||
        level.time<ovaBotNextAdmissionTime)return;
    {
        request=ovaBotRequests[ovaBotRequestHead];
        ovaBotRequestHead=(ovaBotRequestHead+1)%OVA_BOT_REQUEST_LIMIT;ovaBotRequestCount--;
        OVA_CreateRequestedBot(&request);
        ovaBotNextAdmissionTime=level.time+OVA_BOT_ADMISSION_INTERVAL_MS;
    }
}
