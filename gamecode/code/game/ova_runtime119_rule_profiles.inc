/* Match admission, rule identity and rule locks. Classic uses the shipped
 * QL_VANILLA gameplay preset with its canonical movement settings. */
#include "ova_runtime119_rule_sha256.inc"
#define OVA_RULE_REVISION "0.9.9.5-factory-rules.6-cylinder"
#define OVA_RULE_VALUE_SIZE 64
static struct {
    const char *name,*ova;
    qboolean omitDefault;
    char frozen[OVA_RULE_VALUE_SIZE];
} ovaRules[]={
    {"g_delagHitscan","1"},{"g_delagMissiles","1"},{"g_delagMissileMaxLatency","200"},{"g_delagMissileBaseNudge","10"},{"g_delagMissileImmediateRun","2"},{"g_predictMissiles","1"},{"g_delagMissileNudgeOnly","0"},{"g_lagLightning","0"},{"g_synchronousClients","0"},{"g_allowTimenudge","0"},
    {"capturelimit","10"},{"dmflags","108"},
    {"elimination_grenade","10"},{"elimination_lightning","999"},
    {"elimination_machinegun","999"},{"elimination_plasmagun","999"},
    {"elimination_railgun","999"},{"elimination_respawn","0"},
    {"elimination_rocket","999"},{"elimination_roundtime","135"},
    {"elimination_selfdamage","0"},{"elimination_shotgun","999"},
    {"elimination_bfg","0"},{"elimination_grapple","0"},
    {"elimination_chain","0"},{"elimination_mine","0"},{"elimination_nail","0"},
    {"elimination_healthReduction","0"},{"elimination_roundweapons","0"},
    {"elimination_spawnitems","0"},{"g_elimination","0"},
    {"elimination_startArmor","0"},{"elimination_startHealth","300"},
    {"g_movementProfile","-1"},{"g_edgeJump","1"},{"g_edgeDuck","1"},
    {"g_autoHop","1"},{"g_damageModifier","0"},{"g_edgeAssist","1"},
    {"g_additiveJump","1"},{"g_bobup","0"},{"g_crouchSlide","0"},
    {"g_fastSwim","1"},{"g_overbounce","0"},{"g_passThroughInvisWalls","0"},
    {"g_slideMode","0"},{"g_swingGrapple","0"},{"g_regularFootsteps","0"},
    {"g_footsteps","0"},{"g_lgKnockback","1"},{"g_fastSwitch","1"},{"g_fastWeapons","1"},{"g_freeze","0"},
    {"g_friendlyFire","0"},{"g_gameplayProfile",NULL},{"g_gametype","8"},
    {"g_gauntDamage","100"},{"g_gravity","800"},{"g_gravityModifier","1"},
    {"g_instantgib","0"},{"g_killDisable","1"},{"g_knockback","1000"},
    {"g_lgDamage","7"},{"g_movement","3"},{"g_newShotgun","1"},
    {"g_mgDamage","5"},{"g_mgTeamDamage","5"},
    {"g_overtime","0"},{"g_railgunDamage","80"},{"g_rampJump","1"},
    {"g_preroundShooting","0"},{"g_teamBalance","1"},{"g_ovaBalanceEnable","1"},{"g_balancePlaytime","120"},{"g_balanceSkillThres","0.1"},{"g_balanceAutoGameStart","0"},
    {"g_maxTeamSize","8"},{"g_maxGameClients","0"},{"g_teamForceQueue","1"},
    {"g_ranked",NULL},{"g_regen","0"},{"g_rockets","0"},{"g_rocketSpeed","1000"},
    {"g_smoothStairs","1"},{"g_speed","320"},
    {"g_vampire","0.75"},{"g_vampire_max_health","500"},
    {"sv_cheats","0"},{"timelimit","0"},
    {"g_playerCylinders", "1", qtrue},
    {"g_lgKnockbackPercent", "100", qtrue},
    {"g_rocketKnockbackPercent", "100", qtrue},
    {"g_grenadeKnockbackPercent", "100", qtrue}
};
#define OVA_RULE_COUNT ((int)(sizeof(ovaRules)/sizeof(ovaRules[0])))
static qboolean ovaRulesDirty;
static const char *OVA_ClassicGameplayRuleValue(const char *name);
static const char *OVA_ClassicMovementRuleValue(const char *name);

/* Exact decimal spelling, independent of native libc / QVM atof rounding.
 * Exponents are rejected: the pinned QVM atof does not implement them.
 * Strip redundant zeroes but never round distinct settings into an official one. */
static qboolean OVA_RuleNumber(const char *text,char out[OVA_RULE_VALUE_SIZE]) {
    const char *p=text,*integer,*fraction=NULL,*end;
    int negative=0,whole,part=0,n=0;
    if(!p || !*p || strlen(p)>=OVA_RULE_VALUE_SIZE)return qfalse;
    if(*p=='+' || *p=='-'){negative=*p=='-';p++;}
    integer=p;while(*p>='0' && *p<='9')p++;
    whole=(int)(p-integer);
    if(*p=='.'){fraction=++p;while(*p>='0' && *p<='9')p++;part=(int)(p-fraction);}
    if(*p || (!whole && !part))return qfalse;
    end=integer+whole;
    while(integer<end && *integer=='0')integer++;
    whole=(int)(end-integer);
    while(part && fraction[part-1]=='0')part--;
    if(negative && (whole || part))out[n++]='-';
    if(whole){memcpy(out+n,integer,whole);n+=whole;}else out[n++]='0';
    if(part){out[n++]='.';memcpy(out+n,fraction,part);n+=part;}
    out[n]=0;return qtrue;
}
static void OVA_PublishRuleState(void) {
    trap_Cvar_Set("ova_ruleHash",level.ovaRuleHash);
    trap_Cvar_Set("ova_ruleProfile",level.ovaRuleProfile);
    trap_Cvar_Set("ova_rulesLocked",level.ovaRulesLocked?"1":"0");
    trap_Cvar_Set("ova_rankPool",level.ovaRulesRankEligible?level.ovaRuleProfile:"UNRANKED");
}
static qboolean OVA_RefreshRuleHash(qboolean capture) {
    ovaRuleSha_t sha;
    char value[MAX_CVAR_VALUE_STRING],profile[MAX_CVAR_VALUE_STRING];
    char actual[OVA_RULE_VALUE_SIZE],expected[OVA_RULE_VALUE_SIZE];
    int i;
    qboolean official,classic;
    OVA_ShaInit(&sha);OVA_ShaString(&sha,OVA_RULE_REVISION);
    trap_Cvar_VariableStringBuffer("g_gameplayProfile",profile,sizeof(profile));
    classic=!Q_stricmp(profile,"QL_VANILLA");
    official=classic || !Q_stricmp(profile,"OVA_COMPETITIVE");
    for(i=0;i<OVA_RULE_COUNT;i++) {
        const char *required=ovaRules[i].ova;
        if(classic) {
            const char *preset=OVA_ClassicMovementRuleValue(ovaRules[i].name);
            if(!preset)preset=OVA_ClassicGameplayRuleValue(ovaRules[i].name);
            if(preset)required=preset;
        }
        trap_Cvar_VariableStringBuffer(ovaRules[i].name,value,sizeof(value));
        if(capture)Q_strncpyz(ovaRules[i].frozen,value,sizeof(ovaRules[i].frozen));
        OVA_MovementRuleValue(ovaRules[i].name,value,sizeof(value));
        /* Preserve historical pool keys while still locking the new CVARs. */
        if (ovaRules[i].omitDefault && OVA_RuleNumber(value, actual) &&
            !strcmp(actual, required))
            continue;
        OVA_ShaString(&sha,ovaRules[i].name);
        if(!strcmp(ovaRules[i].name,"g_gameplayProfile")) {
            /* Known names are case-insensitive; unknown names still hash exactly. */
            OVA_ShaString(&sha,classic?"QL_VANILLA":Q_stricmp(value,"OVA_COMPETITIVE")?value:"OVA_COMPETITIVE");
        } else if(OVA_RuleNumber(value,actual)) {
            OVA_ShaWord(&sha,1);OVA_ShaString(&sha,actual);
            if(!strcmp(ovaRules[i].name,"g_ranked") && strcmp(actual,"0") && strcmp(actual,"1"))official=qfalse;
            if(required && (!OVA_RuleNumber(required,expected) || strcmp(actual,expected))) {
                if(capture && g_ranked.integer && (classic || !Q_stricmp(profile,"OVA_COMPETITIVE")))
                    G_LogPrintf("OVA_RANK_RULE_MISMATCH: %s expected %s, effective %s\n",ovaRules[i].name,required,actual);
                official=qfalse;
            }
        } else {
            OVA_ShaWord(&sha,0);OVA_ShaString(&sha,value);official=qfalse;
        }
    }
    /* Keep old pool keys for stock balance. Nonstandard map-scoped
     * decisions never inherit or write the competitive pool. */
    if (ovaSwapCooldown!=2 || ovaSwapDelta!=50 || (int)(ovaSwapImprovement*100+.5)!=10) {
        official=qfalse;
        OVA_ShaString(&sha,"balance-v1");
        OVA_ShaWord(&sha,ovaSwapCooldown); OVA_ShaWord(&sha,ovaSwapDelta);
        OVA_ShaWord(&sha,(int)(ovaSwapImprovement*100+.5));
    }
    OVA_ShaFinish(&sha,level.ovaRuleHash);
    Q_strncpyz(level.ovaRuleProfile,official?(classic?"CLASSIC":"OVA_COMPETITIVE"):"CUSTOM",
        sizeof(level.ovaRuleProfile));
    return official;
}
/* Only a dedicated Pure game may rate online matches. Keep private practice
 * times on listen servers local. A changed clock or cheats invalidate the
 * entire map, even if reset before the finish. The engine owns these cvars. */
static vmCvar_t ovaRecordClock,ovaRecordFixed,ovaRecordCheats,ovaRecordPure;
static int ovaInitialClock,ovaInitialFixed,ovaInitialCheats,ovaInitialPure;
static qboolean ovaTrustedMap;
static void OVA_InitRecordPolicy(void) {
    trap_Cvar_Register(&ovaRecordClock,"timescale","1",0);
    trap_Cvar_Register(&ovaRecordFixed,"fixedtime","0",0);
    trap_Cvar_Register(&ovaRecordCheats,"sv_cheats","0",0);
    trap_Cvar_Register(&ovaRecordPure,"sv_pure","1",0);
    ovaInitialClock=ovaRecordClock.modificationCount;
    ovaInitialFixed=ovaRecordFixed.modificationCount;
    ovaInitialCheats=ovaRecordCheats.modificationCount;
    ovaInitialPure=ovaRecordPure.modificationCount;
    ovaTrustedMap=ovaRecordClock.value==1.0f && !ovaRecordFixed.integer &&
        !ovaRecordCheats.integer && (!g_dedicated.integer || ovaRecordPure.integer==1);
}
static qboolean OVA_RecordPolicyValid(void) {
    if(!ovaTrustedMap)return qfalse;
    trap_Cvar_Update(&ovaRecordClock);
    trap_Cvar_Update(&ovaRecordFixed);
    trap_Cvar_Update(&ovaRecordCheats);
    trap_Cvar_Update(&ovaRecordPure);
    if(ovaRecordClock.modificationCount!=ovaInitialClock ||
       ovaRecordFixed.modificationCount!=ovaInitialFixed ||
       ovaRecordCheats.modificationCount!=ovaInitialCheats ||
       ovaRecordPure.modificationCount!=ovaInitialPure) {
        ovaTrustedMap=qfalse;
        G_LogPrintf("OVA_RECORDS_DISABLED: clock, Pure or cheats changed during play.\n");
    }
    return ovaTrustedMap;
}
void OVA_InitRuleProfiles(void) {
    int i;
    OVA_InitRecordPolicy();
    for(i=0;i<OVA_RULE_COUNT;i++)ovaRules[i].frozen[0]=0;
    ovaRulesDirty=qfalse;
    level.ovaRulesMatchStarted=level.ovaRulesLocked=level.ovaRulesRankEligible=qfalse;
    OVA_RefreshRuleHash(qfalse);OVA_PublishRuleState();
}
/* Called only when the existing registered-cvar updater observed a modification.
 * No additional per-frame entity scan or full cvar inventory is introduced. */
static qboolean OVA_RuleCvarChanged(const char *name,vmCvar_t *vm) {
    int i;
    for(i=0;i<OVA_RULE_COUNT;i++)if(!strcmp(name,ovaRules[i].name)) {
        if(level.ovaRulesLocked) {
            trap_Cvar_Set(name,ovaRules[i].frozen);trap_Cvar_Update(vm);
            G_LogPrintf("OVA_RULE_CHANGE_REJECTED: %s locked for current match\n",name);
        } else ovaRulesDirty=qtrue;
        return level.ovaRulesLocked;
    }
    return qfalse;
}
static void OVA_FlushRuleChanges(void) {
    if(!ovaRulesDirty || level.ovaRulesLocked)return;
    ovaRulesDirty=qfalse;
    OVA_RefreshRuleHash(qfalse);OVA_PublishRuleState();
    /* A match started unranked can never become ranked half way through. */
    if(level.ovaRulesMatchStarted)G_LogPrintf("OVA_RULE_CHANGE: %s %s UNRANKED\n",level.ovaRuleProfile,level.ovaRuleHash);
}
void OVA_StartRuleMatch(void) {
    int i;
    qboolean official;
    if(level.ovaRulesMatchStarted || g_gametype.integer!=GT_ELIMINATION)return;
    official=OVA_RefreshRuleHash(qtrue);
    level.ovaRulesMatchStarted=qtrue;
    level.ovaRulesRankEligible=official && OVA_ENABLED(OVA_MOD_RANKING) && g_ranked.integer==1 && g_dedicated.integer && OVA_RecordPolicyValid();
    for(i=0;i<level.maxclients;i++)if(level.clients[i].pers.connected!=CON_DISCONNECTED &&
        (g_entities[i].r.svFlags&SVF_BOT))level.ovaRulesRankEligible=qfalse;
    level.ovaRulesLocked=level.ovaRulesRankEligible;
    ovaRulesDirty=qfalse;OVA_PublishRuleState();
    G_LogPrintf("OVA_MATCH_RULES: %s %s %s\n",level.ovaRuleProfile,level.ovaRuleHash,
        level.ovaRulesRankEligible?"RANK_PROFILE_ELIGIBLE":"UNRANKED");
}
void OVA_InvalidateRankRules(const char *reason) {
    if(!level.ovaRulesMatchStarted || !level.ovaRulesRankEligible)return;
    level.ovaRulesRankEligible=qfalse;OVA_PublishRuleState();
    G_LogPrintf("OVA_RANK_PROFILE_INVALID: %s\n",reason);
    /* Keep the original match's rule lock, hash and snapshots for audit. */
}
