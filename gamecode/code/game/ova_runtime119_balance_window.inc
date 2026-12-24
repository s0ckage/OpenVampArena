/* Event-driven effective live skill feeds the retained .26 boundary machine.
 * Requests ask for analysis; automatic events do not print no-change spam. */
#define OVA_BALANCE_CONFIDENCE_SIGMA .75
#define OVA_BALANCE_SEVERE_GAP .30
#define OVA_BALANCE_TIE_SKILL 1.0
static qboolean ovaBalancePending,ovaBalanceScheduled;
static int ovaBalanceRed=-1,ovaBalanceBlue=-1,ovaBalanceThrottle;
static int ovaBalanceEntered[2];
static char ovaBalanceGuid[2][33];
void OVA_InitBalanceWindow(void) {
    ovaBalancePending=ovaBalanceScheduled=qfalse;ovaBalanceRed=ovaBalanceBlue=-1;ovaBalanceThrottle=0;
}
qboolean OVA_EliminationMatchFinished(void) {
    if(level.intermissiontime || level.intermissionQueued)return qtrue;
    if(OVA_EliminationScoreWinner()!=TEAM_NONE)return qtrue;
    if(level.ovaOvertimeActive)return qfalse;
    /* Native non-tied timelimit condition, including accumulated overtime. */
    if(!level.warmupTime && level.teamScores[TEAM_RED]!=level.teamScores[TEAM_BLUE] &&
       g_timelimit.integer>0 && (double)level.time-level.startTime >=
       (double)g_timelimit.integer*60000+level.timeoutOvertime+(double)g_overtime.integer*60000*level.overtimeCount)return qtrue;
    return qfalse;
}
static qboolean OVA_BalancePair(int *redId,int *blueId) {
    int i,j,nr=0,nb=0,reds[8],blues[8],rs[8],bs[8],oldest=-1,round=OVA_RankCurrentRound();
    double sr[8],sb[8],red=0,blue=0,diff,best,scale,threshold,variance=0;
    *redId=*blueId=-1;
    if(g_gametype.integer!=GT_ELIMINATION || !g_ovaBalanceEnable.integer || OVA_AutomaticTeamsLocked() || level.intermissiontime || level.intermissionQueued || level.RedTeamLocked || level.BlueTeamLocked)return qfalse;
    for(i=0;i<level.maxclients;i++) {
        gclient_t *cl=&level.clients[i];int team=cl->sess.sessionTeam,lastSwap;double skill,sigma;
        if(cl->pers.connected==CON_DISCONNECTED || (team!=TEAM_RED && team!=TEAM_BLUE))continue;
        if(cl->pers.connected!=CON_CONNECTED || (g_entities[i].r.svFlags&SVF_BOT) ||
           !OVA_RankLiveSkill(i,&skill,&sigma,&lastSwap))return qfalse;
        /* Never auto-move ambiguous installations, even on a casual server
         * configured to let duplicate connections play. */
        for(j=0;j<i;j++) {
            gclient_t *other=&level.clients[j];
            if(other->pers.connected==CON_CONNECTED &&
               (other->sess.sessionTeam==TEAM_RED || other->sess.sessionTeam==TEAM_BLUE) &&
               !Q_stricmp(cl->pers.guid,other->pers.guid))return qfalse;
        }
        variance+=sigma*sigma;
        if(team==TEAM_RED){if(nr>=8)return qfalse;reds[nr]=i;rs[nr]=lastSwap;sr[nr++]=skill;red+=skill;}
        else {if(nb>=8)return qfalse;blues[nb]=i;bs[nb]=lastSwap;sb[nb++]=skill;blue+=skill;}
    }
    if(nr!=nb || nr<2 || nr>OVA_MaxTeamSize())return qfalse;
    scale=MAX(red,blue);if(scale<=0)return qfalse;
    threshold=g_balanceSkillThres.value;
    if(!(threshold>=0.01 && threshold<=1.0))threshold=0.1;
    diff=red-blue;best=fabs(diff);
    /* Three internal states: balanced (deadzone), observe (uncertainty band),
     * clear imbalance. No uncalibrated public win-percentage claims. */
    if(best/scale<=threshold || best<=OVA_BALANCE_CONFIDENCE_SIGMA*sqrt(variance))return qfalse;
    for(i=0;i<nr;i++)for(j=0;j<nb;j++) {
        double changed=fabs(diff-2*(sr[i]-sb[j]));
        int age=MIN(round-rs[i],round-bs[j]);
        /* Normally avoid repeatedly moving somebody within two rounds. Severe
         * differences (>30% stronger team total) may bypass that preference. */
        if(age<ovaSwapCooldown && fabs(diff)/scale<OVA_BALANCE_SEVERE_GAP)continue;
        if(changed>=fabs(diff) || changed>fabs(diff)*(1-ovaSwapImprovement) || fabs(diff)-changed<ovaSwapDelta)continue;
        if(changed<best-OVA_BALANCE_TIE_SKILL || (fabs(changed-best)<=OVA_BALANCE_TIE_SKILL && age>oldest)) {
            best=changed;oldest=age;*redId=reds[i];*blueId=blues[j];
        }
    }
    return *redId>=0 && best<=fabs(diff)*(1-ovaSwapImprovement); /* avoid cosmetic swaps */
}
void OVA_AutomaticBalanceAnalysis(void) {
    int red,blue;
    if(g_gametype.integer!=GT_ELIMINATION || !OVA_RankTakeAnalysisEvent())return;
    ovaBalancePending=!OVA_EliminationMatchFinished() && OVA_BalancePair(&red,&blue);
    /* Never replace/extend an already announced aftermath pair. At expiry its
     * exact identities and mathematics must still agree or it is cancelled. */
}
void OVA_RequestBalanceAnalysis(gentity_t *ent) {
    int red,blue;
    if(g_gametype.integer!=GT_ELIMINATION)return;
    if(!g_ovaBalanceEnable.integer) {
        ovaBalancePending=qfalse;trap_SendServerCommand(ent?ent-g_entities:-1,"print \"BALANCE DISABLED BY SERVER\n\"");return;
    }
    if(level.time<ovaBalanceThrottle)return;ovaBalanceThrottle=level.time+5000;
    if(OVA_ENABLED(OVA_MOD_BALANCE_UI))trap_SendServerCommand(-1,"print \"BALANCE ANALYSIS REQUESTED\n\"");
    if(!OVA_BalancePair(&red,&blue)) {
        ovaBalancePending=qfalse;
        if(OVA_ENABLED(OVA_MOD_BALANCE_UI))trap_SendServerCommand(-1,"print \"NO BALANCE REQUIRED (within tolerance or insufficient data)\n\"");
        if(OVA_ENABLED(OVA_MOD_BALANCE_UI))trap_SendServerCommand(-1,"ova_notice 3");return;
    }
    ovaBalancePending=qtrue;
    if(OVA_ENABLED(OVA_MOD_BALANCE_UI))trap_SendServerCommand(-1,"print \"BALANCE SCHEDULED FOR NEXT ROUND\n\"");
}
qboolean OVA_EliminationBalance(qboolean dryrun) {
    int red,blue;
    if(dryrun)return OVA_BalancePair(&red,&blue);
    OVA_RequestBalanceAnalysis(NULL);return qfalse; /* never execute legacy live restart */
}
int OVA_BalanceAftermathMillis(void) {
    ovaBalanceScheduled=qfalse;
    if(ovaBalancePending && !OVA_EliminationMatchFinished() && OVA_BalancePair(&ovaBalanceRed,&ovaBalanceBlue)) {
        ovaBalanceScheduled=qtrue;
        ovaBalanceEntered[0]=level.clients[ovaBalanceRed].pers.enterTime;
        ovaBalanceEntered[1]=level.clients[ovaBalanceBlue].pers.enterTime;
        Q_strncpyz(ovaBalanceGuid[0],level.clients[ovaBalanceRed].pers.guid,sizeof(ovaBalanceGuid[0]));
        Q_strncpyz(ovaBalanceGuid[1],level.clients[ovaBalanceBlue].pers.guid,sizeof(ovaBalanceGuid[1]));
        if(OVA_ENABLED(OVA_MOD_BALANCE_UI))trap_SendServerCommand(-1,va("ova_balancepair 1 %i %i",ovaBalanceRed,ovaBalanceBlue));
        if(OVA_ENABLED(OVA_MOD_BALANCE_UI))trap_SendServerCommand(-1,"print \"TEAM BALANCE RESERVED FOR NEXT PREROUND\n\"");
    }
    ovaBalancePending=qfalse;return ovaBalanceScheduled?8000:4000;
}
void OVA_ApplyRoundBalance(void) {
    int red,blue;gclient_t *r,*b;
    if(!ovaBalanceScheduled || level.ovaVisualRoundActive || level.ovaRoundResetAt ||
       level.ovaRoundCountdown || OVA_EliminationMatchFinished())return;
    ovaBalanceScheduled=qfalse;
    if(!OVA_BalancePair(&red,&blue) || red!=ovaBalanceRed || blue!=ovaBalanceBlue ||
       level.clients[red].pers.enterTime!=ovaBalanceEntered[0] || level.clients[blue].pers.enterTime!=ovaBalanceEntered[1] ||
       strcmp(level.clients[red].pers.guid,ovaBalanceGuid[0]) || strcmp(level.clients[blue].pers.guid,ovaBalanceGuid[1])) {
        if(OVA_ENABLED(OVA_MOD_BALANCE_UI))trap_SendServerCommand(-1,"ova_notice 3");return;
    }
    r=&level.clients[red];b=&level.clients[blue];
    OVA_RankPairMoved(red,blue);
    /* Atomic pair assignment respects full8v8 caps without temporary Spectate,
     * suicide stats or ClientBegin. The following shared respawn initializes
     * every player once. No native balance map_restart is used. */
    OVA_ScorePhaseEnd(&g_entities[red],"balance",TEAM_BLUE);
    OVA_ScorePhaseEnd(&g_entities[blue],"balance",TEAM_RED);
    r->sess.sessionTeam=TEAM_BLUE;b->sess.sessionTeam=TEAM_RED;
    OVA_ScorePhaseBegin(&g_entities[red],qtrue);
    OVA_ScorePhaseBegin(&g_entities[blue],qtrue);
    r->sess.teamLeader=b->sess.teamLeader=qfalse;
    r->sess.playerColorIdx=b->sess.playerColorIdx=-1;
    r->pers.teamState.state=b->pers.teamState.state=TEAM_BEGIN;
    OVA_UpdateQueueMembership(&g_entities[red],TEAM_RED);OVA_UpdateQueueMembership(&g_entities[blue],TEAM_BLUE);
    ClientUserinfoChanged(red);ClientUserinfoChanged(blue);CheckTeamLeader(TEAM_RED);CheckTeamLeader(TEAM_BLUE);
    CalculateRanks();G_SendTeamPlayerCounts();if(OVA_ENABLED(OVA_MOD_BALANCE_UI))trap_SendServerCommand(-1,va("ova_balancepair 2 %i %i",red,blue));
    G_LogPrintf("OVA_BALANCE_PAIR: %i <-> %i before shared round respawn\n",red,blue);
}
