/* Parse before any vote command is formatted. Bound every digit, no atoi
 * truncation, signs, whitespace, suffixes or overflow. */
#include "ova_runtime119_preround_values.h"
static qboolean OVA_ParsePreRoundVote(const char *value,int *seconds) {
    return OVA_ParseCountdownSeconds(value,seconds);
}
/* Reject unsupported/invalid requests before an earlier pending vote can be
 * executed or any level vote metadata is modified by Cmd_CallVote_f. */
static qboolean OVA_ValidateRoundVote(gentity_t *ent,const char *name,const char *value) {
    int seconds,i,count,values[OVA_PREROUND_MAX_VALUES];
    char configured[MAX_CVAR_VALUE_STRING];
    if (!Q_stricmp(name,"hitbox")) {
        if (trap_Argc()!=3 || !value || (strcmp(value,"0") && strcmp(value,"1"))) return qfalse;
        trap_Cvar_VariableStringBuffer("g_nextHitbox",configured,sizeof(configured));
        if (!level.ovaRulesLocked || !configured[0])
            trap_Cvar_VariableStringBuffer("g_playerCylinders",configured,sizeof(configured));
        if (strcmp(value,configured)) return qtrue;
        trap_SendServerCommand(ent-g_entities,"print \"Hitboxes already selected.\n\"");
        return qfalse;
    }
    if(level.ovaRulesLocked && (!Q_stricmp(name,"capturelimit") || !Q_stricmp(name,"timelimit"))) {
        trap_SendServerCommand(ent-g_entities,"print \"Match rules are locked.\n\"");return qfalse;
    }
    if(g_gametype.integer==GT_ELIMINATION && !Q_stricmp(name,"balance")) {
        if(trap_Argc()!=2 || (value && *value))return qfalse;
        return qtrue; /* regular majority ballot, retained immediate operation */
    }
    if(g_gametype.integer==GT_ELIMINATION &&
       (!Q_stricmp(name,"g_gametype") || !Q_stricmp(name,"shuffle") ||
        !Q_stricmp(name,"custom") ||
        !Q_stricmp(name,"fraglimit") || !Q_stricmp(name,"g_doWarmup"))) {
        trap_SendServerCommand(ent-g_entities,"print \"This vote is not supported for Elimination.\n\"");return qfalse;
    }
    if(g_gametype.integer==GT_ELIMINATION && (!Q_stricmp(name,"nextmap") ||
       !Q_stricmp(name,"capturelimit") || !Q_stricmp(name,"timelimit"))) {
        trap_SendServerCommand(ent-g_entities,"print \"This vote is not supported for Elimination.\n\"");return qfalse;
    }
    if(!Q_stricmp(name,"g_maxTeamSize") || !Q_stricmp(name,"g_preroundShooting") ||
       !Q_stricmp(name,"g_ovaBalanceEnable") || !Q_stricmp(name,"g_teamBalance")) {
        qboolean size=!Q_stricmp(name,"g_maxTeamSize");
        if(g_gametype.integer!=GT_ELIMINATION || trap_Argc()!=3 || !value || !*value ||
           value[1] || (size?(*value<'1'||*value>'8'):(*value!='0'&&*value!='1'))) {
            trap_SendServerCommand(ent-g_entities,"print \"Expected team size 1..8 or switch 0/1 in Elimination.\n\"");return qfalse;
        }
        if(level.ovaRulesLocked || (size && level.ovaTeamSizeLock)) {
            trap_SendServerCommand(ent-g_entities,"print \"This setting is locked for the current match.\n\"");return qfalse;
        }
        trap_Cvar_VariableStringBuffer(name,configured,sizeof(configured));
        if(!strcmp(value,configured)){trap_SendServerCommand(ent-g_entities,"print \"This setting is already configured.\n\"");return qfalse;}
        return qtrue;
    }
    if(!Q_stricmp(name,"g_teleMissiles") || !Q_stricmp(name,"g_pushGrenades")) {
        if((g_gametype.integer!=GT_ELIMINATION && g_gametype.integer!=GT_RACE) ||
           trap_Argc()!=3 || !value || (*value!='0' && *value!='1') || value[1]) {
            trap_SendServerCommand(ent-g_entities,"print \"Expected switch 0/1 in Vamp, Classic or Race.\n\"");return qfalse;
        }
        trap_Cvar_VariableStringBuffer(name,configured,sizeof(configured));
        if(!strcmp(value,configured))return qfalse;
        return qtrue;
    }
    if(Q_stricmp(name,"elimination_activewarmup"))return qtrue;
    if(g_gametype.integer!=GT_ELIMINATION || trap_Argc()!=3 || !OVA_ParsePreRoundVote(value,&seconds)) {
        trap_SendServerCommand(ent-g_entities,"print \"Pre-round countdown must be 4 to 10 seconds in Elimination.\n\"");return qfalse;
    }
    trap_Cvar_VariableStringBuffer("g_votePreRoundValues",configured,sizeof(configured));
    count=OVA_ParsePreRoundValues(configured,values);
    for(i=0;i<count;i++)if(values[i]==seconds)break;
    if(i==count) {
        trap_SendServerCommand(ent-g_entities,"print \"This countdown is not in the server's allowed values.\n\"");return qfalse;
    }
    if((float)seconds==g_elimination_activewarmup.value) {
        trap_SendServerCommand(ent-g_entities,"print \"This countdown is already configured.\n\"");return qfalse;
    }
    return qtrue;
}
