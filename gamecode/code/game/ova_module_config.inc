/* Map-scoped server config. Sample once at GAME_INIT, before opening any
 * rating pool. Never resample a timeline, rule or gate in a running match. */
ovaModulePolicy_t ovaPolicy = OVA_POLICY_DEFAULT;
static int ovaSwapCooldown, ovaSwapDelta, ovaMvpDelay;
static double ovaSwapImprovement;
static int OVA_Option(const char *key,const char *initial,int high) {
    char raw[16];
    int i,value=0;
    trap_Cvar_Register(NULL,key,initial,0);
    trap_Cvar_VariableStringBuffer(key,raw,sizeof(raw));
    /* Every supported option fits in five decimal digits. Never let a
     * malformed flag or a truncated prefix silently disable a module. */
    for(i=0;i<5 && raw[i]>='0' && raw[i]<='9';i++)
        value=value*10+(raw[i]-'0');
    if(i && !raw[i] && value<=high)return value;
    G_Printf("OVA: %s outside 0..%i, using %s\n",key,high,initial);
    return atoi(initial);
}
static void OVA_LoadModules(void) {
    static const struct {const char *key; int flag;} switches[]={
        {"g_ovaRoundMvp",OVA_MOD_ROUND_MVP}, {"g_ovaMatchMvp",OVA_MOD_MATCH_MVP},
        {"g_ovaHighlights",OVA_MOD_HIGHLIGHT}, {"g_ovaPotm",OVA_MOD_POTM},
        {"g_ovaFragSeries",OVA_MOD_SERIES}, {"g_ovaShowRank",OVA_MOD_RANK_UI},
        {"g_ovaShowElo",OVA_MOD_ELO_UI}, {"g_ovaShowStats",OVA_MOD_STATS_UI},
        {"g_ovaShowBalance",OVA_MOD_BALANCE_UI}, {"g_ovaRanking",OVA_MOD_RANKING},
        {"g_ovaAnnouncements",OVA_MOD_CUES}
    };
    int i;
    ovaPolicy.flags=0;
    for(i=0;i<(int)(sizeof(switches)/sizeof(switches[0]));++i)
        if(OVA_Option(switches[i].key,"1",1))ovaPolicy.flags|=switches[i].flag;
    if(!OVA_ENABLED(OVA_MOD_RANKING))ovaPolicy.flags&=~(OVA_MOD_RANK_UI|OVA_MOD_ELO_UI);
    if(!OVA_ENABLED(OVA_MOD_SERIES|OVA_MOD_POTM))ovaPolicy.flags&=~OVA_MOD_HIGHLIGHT;
    if(!OVA_ENABLED(OVA_MOD_HIGHLIGHT))ovaPolicy.flags&=~(OVA_MOD_POTM|OVA_MOD_SERIES);
    ovaMvpDelay=OVA_Option("g_ovaMvpDelayMs","2000",5000);
    ovaPolicy.roundMvpMs=OVA_Option("g_ovaRoundMvpMs","2500",10000);
    ovaPolicy.matchMvpMs=OVA_Option("g_ovaMatchMvpMs","3200",10000);
    ovaPolicy.rankMs=OVA_Option("g_ovaRankMs","4000",10000);
    ovaPolicy.introMs=OVA_Option("g_ovaIntroMs","1000",5000);
    ovaPolicy.scoreMs=OVA_Option("g_ovaFinalScoreMs","5500",10000);
    if(!ovaPolicy.roundMvpMs)ovaPolicy.flags&=~OVA_MOD_ROUND_MVP;
    if(!ovaPolicy.matchMvpMs)ovaPolicy.flags&=~OVA_MOD_MATCH_MVP;
    if(!OVA_ENABLED(OVA_MOD_ROUND_MVP))ovaPolicy.roundMvpMs=0;
    if(!OVA_ENABLED(OVA_MOD_MATCH_MVP))ovaPolicy.matchMvpMs=0;
    if(!OVA_ENABLED(OVA_MOD_RANK_UI))ovaPolicy.rankMs=0;
    ovaPolicy.board=OVA_Option("g_ovaScoreColumns","63",OVA_BOARD_ALL);
    ovaPolicy.accuracy=OVA_Option("g_ovaAccuracyColumns","7",OVA_ACC_ALL);
    if(!OVA_ENABLED(OVA_MOD_STATS_UI)) {
        ovaPolicy.board&=OVA_BOARD_SCORE|OVA_BOARD_PING;
        ovaPolicy.accuracy=0;
    }
    if(!OVA_ENABLED(OVA_MOD_ROUND_MVP))ovaPolicy.board&=~OVA_BOARD_MVP;
    ovaSwapCooldown=OVA_Option("g_ovaBalanceCooldown","2",100);
    ovaSwapDelta=OVA_Option("g_ovaBalanceMinDelta","50",3000);
    ovaSwapImprovement=OVA_Option("g_ovaBalanceGainPct","10",100)*0.01;
    trap_SetConfigstring(CS_OVA_MODULES,va("1 %i %i %i %i %i %i %i %i",
        ovaPolicy.flags,ovaPolicy.roundMvpMs,ovaPolicy.matchMvpMs,ovaPolicy.rankMs,
        ovaPolicy.introMs,ovaPolicy.scoreMs,ovaPolicy.board,ovaPolicy.accuracy));
}
typedef enum {
    OVA_MAP_INIT, OVA_MAP_READY, OVA_ROUND_OPEN, OVA_ROUND_SETTLE,
    OVA_MATCH_SETTLE, OVA_CLOCK_ADVANCED, OVA_VOTE_DEADLINES, OVA_RACE_ACTIVE
} ovaModuleEvent_t;
static void OVA_Dispatch(ovaModuleEvent_t event);
