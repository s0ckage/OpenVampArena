/* The map presets and Classic ranked validation share the weapon and
 * gameplay values. Nonpreset CVARs retain normal server configuration. */
static const struct { const char *name, *ova, *vanilla; } ovaGameplayPresetRules[] = {
        {"g_movement","3","0"},
        {"g_speed","320","320"},{"g_gravity","800","800"},
        {"g_gravityModifier","1","1"},
        {"g_rampJump",NULL,NULL},{"g_additiveJump",NULL,NULL},
        {"g_edgeAssist",NULL,NULL},{"g_autoHop",NULL,NULL},
        {"g_crouchSlide",NULL,NULL},{"g_slideMode",NULL,NULL},
        {"g_overbounce",NULL,NULL},{"g_smoothStairs",NULL,NULL},
        {"g_fastSwim",NULL,NULL},{"g_passThroughInvisWalls",NULL,NULL},
        {"g_fastSwitch","1","0"},{"g_fastWeapons","1","0"},
        {"dmflags","108","8"}, /* OVA flag namespace: no falling damage. */
        {"g_vampire","0.75","0"},{"g_vampire_max_health","500","200"},
        {"elimination_startHealth","300","200"},
        {"elimination_startArmor","0","100"},
        {"elimination_machinegun","999","100"},
        {"elimination_shotgun","999","50"},
        {"elimination_grenade","10","25"},
        {"elimination_rocket","999","50"},
        {"elimination_lightning","999","150"},
        {"elimination_railgun","999","25"},
        {"elimination_plasmagun","999","100"},
        {"elimination_bfg","0","0"},{"elimination_grapple","0","0"},
        {"elimination_chain","0","0"},{"elimination_mine","0","0"},
        {"elimination_nail","0","0"},
        {"elimination_respawn","0","0"},{"elimination_selfdamage","0","0"},
        {"elimination_roundtime","135","135"},
        {"elimination_activewarmup","8.1","8.1"},
        {"elimination_healthReduction","0","0"},
        {"elimination_roundweapons","0","0"},
        {"elimination_spawnitems","0","0"},
        {"g_elimination","0","0"},{"g_freeze","0","0"},
        {"g_friendlyFire","0","0"},{"g_killDisable","1","1"},
        {"g_gauntDamage","100","50"},{"g_lgDamage","7","6"},
        {"g_mgDamage","5","5"},{"g_mgTeamDamage","5","5"},
        {"g_railgunDamage","80","80"},{"g_rocketSpeed","1000","1000"},
        {"g_lgKnockback","1","1"},{"g_knockback","1000","1000"},
        {"g_lgKnockbackPercent","100","100"},{"g_rocketKnockbackPercent","100","100"},
        {"g_grenadeKnockbackPercent","100","100"},{"g_newShotgun","1","1"},
        {"g_footsteps","0","1"},{"g_regularFootsteps","0","1"},
        {"g_instantgib","0","0"},{"g_rockets","0","0"},
        {"g_regen","0","0"},{"g_damageModifier","0","0"},
        {"g_overtime","0","0"},{"timelimit","0","0"},
        {"capturelimit","10","10"}
};

static const char *OVA_ClassicGameplayRuleValue(const char *name) {
    int i;
    for(i=0;i<(int)(sizeof(ovaGameplayPresetRules)/sizeof(ovaGameplayPresetRules[0]));i++)
        if(!strcmp(name,ovaGameplayPresetRules[i].name))return ovaGameplayPresetRules[i].vanilla;
    return NULL;
}

static void OVA_ApplyGameplayPreset(void) {
    int i;
    qboolean vanilla,race;
    /* Registration consumes a pending profile change at this map boundary,
     * before the remaining game Cvars and cached movement flags are read. */
    trap_Cvar_Register(&g_gameplayProfile,"g_gameplayProfile","OVA_COMPETITIVE",
        CVAR_ARCHIVE|CVAR_SYSTEMINFO|CVAR_LATCH);
    vanilla=!Q_stricmp(g_gameplayProfile.string,"QL_VANILLA");
    race=!Q_stricmp(g_gameplayProfile.string,"RACE");
    if(!vanilla && !race && Q_stricmp(g_gameplayProfile.string,"OVA_COMPETITIVE"))return;
    for(i=0;i<(int)(sizeof(ovaGameplayPresetRules)/sizeof(ovaGameplayPresetRules[0]));i++) {
        const char *value=vanilla?ovaGameplayPresetRules[i].vanilla:ovaGameplayPresetRules[i].ova;
        if(value)trap_Cvar_Set(ovaGameplayPresetRules[i].name,value);
    }
    if(race) {
        trap_Cvar_Set("g_vampire","0");
    }
    G_Printf("OVA_GAMEPLAY_PRESET: %s\n",
        race?"RACE":(vanilla?"QL_VANILLA":"OVA_COMPETITIVE"));
}
