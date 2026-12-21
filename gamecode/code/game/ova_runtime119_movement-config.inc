/* Registered Cvar modification events trigger resolution. G_UpdateRatFlags
 * may run every frame; the cached mask path does no inventory, hash or I/O. */
#define OVA_MOVE_MASK (RAT_AUTOHOP|RAT_EDGEASSIST|RAT_RAMPJUMP|RAT_ADDITIVEJUMP|RAT_SMOOTHSTAIRS|RAT_FASTSWIM|RAT_NOOVERBOUNCE|RAT_CROUCHSLIDE|RAT_SLIDEMODE|RAT_NOINVISWALLS|RAT_NOBOBUP|RAT_SWINGGRAPPLE)
static ovaMovementConfig_t ovaMovement;
static int ovaMovementFlags;
static qboolean ovaMovementDirty=qtrue;
static char ovaMovementHash[65],ovaMovementWire[40];
static const struct { const char *name; vmCvar_t *vm; int vamp,classic,bit,inverse; } ovaMoveSwitches[]={
    {"g_autoHop",&g_autoHop,1,1,RAT_AUTOHOP,0},
    {"g_edgeAssist",&g_edgeAssist,1,1,RAT_EDGEASSIST,0},
    {"g_rampJump",&g_rampJump,1,0,RAT_RAMPJUMP,0},
    {"g_additiveJump",&g_additiveJump,1,0,RAT_ADDITIVEJUMP,0},
    {"g_smoothStairs",&g_smoothStairs,1,1,RAT_SMOOTHSTAIRS,0},
    {"g_fastSwim",&g_fastSwim,1,0,RAT_FASTSWIM,0},
    {"g_overbounce",&g_overbounce,0,0,RAT_NOOVERBOUNCE,1},
    {"g_crouchSlide",&g_crouchSlide,0,0,RAT_CROUCHSLIDE,0},
    {"g_slideMode",&g_slideMode,0,0,RAT_SLIDEMODE,0},
    {"g_passThroughInvisWalls",&g_passThroughInvisWalls,0,0,RAT_NOINVISWALLS,0},
    {"g_bobup",&g_bobup,0,0,RAT_NOBOBUP,1},
    {"g_swingGrapple",&g_swingGrapple,0,0,RAT_SWINGGRAPPLE,0}
};
static int OVA_MoveSwitchCount(void) { return sizeof(ovaMoveSwitches)/sizeof(ovaMoveSwitches[0]); }
static qboolean OVA_MovementCvarChanged(const char *name) {
    int i;
    static const char *extra[]={"g_gametype","g_movementProfile","g_edgeJump","g_edgeDuck","g_gameplayProfile",
        "g_movement","g_speed","g_gravity","g_gravityModifier","dmflags","g_knockback",
        "g_lgKnockbackPercent","g_rocketKnockbackPercent","g_grenadeKnockbackPercent",
        "g_rocketSpeed","g_lgKnockback","pmove_float","pmove_fixed","pmove_msec","sv_fps","g_delagMissiles"};
    for(i=0;i<OVA_MoveSwitchCount();i++)if(!strcmp(name,ovaMoveSwitches[i].name))return ovaMovementDirty=qtrue;
    for(i=0;i<(int)(sizeof(extra)/sizeof(extra[0]));i++)if(!strcmp(name,extra[i]))return ovaMovementDirty=qtrue;
    return qfalse;
}
static const char *OVA_ClassicMovementRuleValue(const char *name) {
    int i;
    for(i=0;i<OVA_MoveSwitchCount();i++)
        if(!strcmp(name,ovaMoveSwitches[i].name))return ovaMoveSwitches[i].classic?"1":"0";
    if(!strcmp(name,"g_movementProfile"))return "0";
    return NULL;
}
static qboolean OVA_MovementRuleValue(const char *name,char *value,int size) {
    int i;
    for(i=0;i<OVA_MoveSwitchCount();i++)if(!strcmp(name,ovaMoveSwitches[i].name)) {
        int enabled=(ovaMovementFlags&ovaMoveSwitches[i].bit)!=0;
        Com_sprintf(value,size,"%i",enabled^ovaMoveSwitches[i].inverse);return qtrue;
    }
    if(!strcmp(name,"g_movement")){Com_sprintf(value,size,"%i",ovaMovement.style);return qtrue;}
    if(!strcmp(name,"g_movementProfile")){Com_sprintf(value,size,"%i",ovaMovement.official?(ovaMovement.classic?0:-1):-2);return qtrue;}
    if(!strcmp(name,"g_edgeJump")){Com_sprintf(value,size,"%i",(ovaMovement.edgeMask&1)!=0);return qtrue;}
    if(!strcmp(name,"g_edgeDuck")){Com_sprintf(value,size,"%i",(ovaMovement.edgeMask&2)!=0);return qtrue;}
    return qfalse;
}
static int OVA_ResolveMovementFlags(int flags) {
    int i,enabled,base,standard=1,expectedFlags=0;
    char canonical[64],value[MAX_CVAR_VALUE_STRING],profile[24];
    ovaRuleSha_t hash;
    if(!ovaMovementDirty)return (flags&~OVA_MOVE_MASK)|ovaMovementFlags;
    ovaMovementDirty=qfalse;
    memset(&ovaMovement,0,sizeof(ovaMovement));ovaMovement.valid=1;
    base=!Q_stricmp(g_gameplayProfile.string,"QL_VANILLA")?0:
        (!Q_stricmp(g_gameplayProfile.string,"OVA_COMPETITIVE") || !Q_stricmp(g_gameplayProfile.string,"RACE"))?1:2;
    /* Race inherits its gameplay preset only while movement is inherited.
     * An explicit Classic/Vamp choice remains authoritative in every mode;
     * custom style and feature overrides use this same shared resolver. */
    if(!Q_stricmp(g_movementProfile.string,"VAMP"))base=1;
    else if(!Q_stricmp(g_movementProfile.string,"CLASSIC"))base=0;
    else if(strcmp(g_movementProfile.string,"-1")) {
        G_Printf("OVA_MOVEMENT: invalid profile '%s'; inheriting gameplay preset\n",g_movementProfile.string);
    }
    ovaMovement.style=base==2?g_movement.integer:(base?3:0);
    ovaMovement.classic=base==0;ovaMovement.official=base!=2;
    ovaMovementFlags=0;
    for(i=0;i<OVA_MoveSwitchCount();i++) {
        /* Legacy custom g_movement keeps its style and explicit switches.
         * Inheritance uses the original OVA defaults, never raw flags built
         * from negative Cvar values (-1 is truthy in the legacy flag code). */
        enabled=base?ovaMoveSwitches[i].vamp:ovaMoveSwitches[i].classic;
        if(enabled^ovaMoveSwitches[i].inverse)expectedFlags|=ovaMoveSwitches[i].bit;
        enabled=OVA_MoveToggle(ovaMoveSwitches[i].vm->integer,enabled);
        if(enabled^ovaMoveSwitches[i].inverse)ovaMovementFlags|=ovaMoveSwitches[i].bit;
    }
    enabled=(ovaMovementFlags&RAT_EDGEASSIST)!=0;
    ovaMovement.edgeMask=enabled?((OVA_MoveToggle(g_edgeJump.integer,1)?1:0)|(OVA_MoveToggle(g_edgeDuck.integer,1)?2:0)):0;
    if(!ovaMovement.edgeMask)ovaMovementFlags&=~RAT_EDGEASSIST;
    if(base==2 || ovaMovementFlags!=expectedFlags || ovaMovement.edgeMask!=3)standard=0;
    Com_sprintf(ovaMovementWire,sizeof(ovaMovementWire),"1 %i %i %i %i",ovaMovement.style,ovaMovement.classic,ovaMovement.official,ovaMovement.edgeMask);
    OVA_ShaInit(&hash);OVA_ShaString(&hash,OVA_MOVE_REVISION);OVA_ShaString(&hash,ovaMovementWire);
    /* Proven QL command-step air/ground rules change official movement, including
     * Race. Keep all old PB files under their original rule identity. */
    if(ovaMovement.official)OVA_ShaString(&hash,"ql-native-command-parity.2");
    /* Preserve unchanged Classic/legacy banks. Official Vamp and its custom
     * overrides must not inherit records from the old diagonal physics. */
    if(ovaMovement.official && ovaMovement.style==3)OVA_ShaString(&hash,"pql-diagonal-projection.1");
    if(ovaMovement.official && ovaMovement.style==3)OVA_ShaString(&hash,"pql-bunnyhop-time-scaled.1");
    /* Changed Vamp jump rearm owns a new Race PB bank; Classic keys stay exact. */
    if(ovaMovement.official && ovaMovement.style==3)OVA_ShaString(&hash,"pql-ramp-rearm50.4-chain110-bound700");
    /* Preserve every unchanged Classic key. Changed Vamp/custom Duck must
     * not inherit PBs from the previous, twice-as-high platform response. */
    if(ovaMovement.edgeMask&2)OVA_ShaString(&hash,ovaMovement.classic?
        "edge-duck-classic-height-925pct.2":"phasea-vamp-duck-halfheight.1");
    /* Only the enabled stronger Jump has changed height. Keep Classic and
     * Duck-only record banks intact; Vamp and Race share this same signature. */
    if(!ovaMovement.classic && (ovaMovement.edgeMask&1))OVA_ShaString(&hash,"beta095-vamp-jump-height-135252permille100.1");
    if(ovaMovement.classic && (ovaMovement.edgeMask&1) && !(ovaMovement.edgeMask&2))
        OVA_ShaString(&hash,"edge-classic-jump-height-925pct.2");
    /* Same shared contact gate for every enabled input/profile. Old records
     * remain stored under their original rule key, never silently reassigned. */
    if(ovaMovement.edgeMask)OVA_ShaString(&hash,"edge-minimum-contact-rise9.1");
    /* Official contact/step correction owns a new record bank. Legacy custom
     * physics and disabled-Edge banks retain their previous identity. */
    if(ovaMovement.official && ovaMovement.edgeMask)
        OVA_ShaString(&hash,"ql-edge-support-footprint-step.4");
    if(ovaMovement.edgeMask)
        OVA_ShaString(&hash,"edge-contact-ascent.2");
    /* Previously the separate input gates were ignored in the edge sensor.
     * Full/no-Edge Classic keeps its existing identity; partial masks change. */
    if(ovaMovement.edgeMask==1 || ovaMovement.edgeMask==2)OVA_ShaString(&hash,"edge-individual-input-gates.1");
    if((!Q_stricmp(g_gameplayProfile.string,"OVA_COMPETITIVE") || !Q_stricmp(g_gameplayProfile.string,"QL_VANILLA") || !Q_stricmp(g_gameplayProfile.string,"RACE")))OVA_ShaString(&hash,"ql-rocket-launch-10ms.1" );
    if(g_gametype.integer==GT_RACE)OVA_ShaString(&hash,"rocket-airborne-self-exposure.1");
    OVA_ShaWord(&hash,ovaMovementFlags);
    /* Effective movement settings only, no ammo, Vamp heal or weapon damage.
     * Knockback/tick policy contributes to the record key, never changed here. */
    {
        static const struct {const char *name,*standard;} values[]={
            {"g_speed","320"},{"g_gravity","800"},{"g_gravityModifier","1"},
            {"g_knockback","1000"},{"g_rocketSpeed","1000"},{"g_lgKnockback","1"},
            {"pmove_float","1"},{"pmove_fixed","0"},{"pmove_msec","8"},{"sv_fps","100"}
        };
        for(i=0;i<(int)(sizeof(values)/sizeof(values[0]));i++) {
            trap_Cvar_VariableStringBuffer(values[i].name,value,sizeof(value));
            OVA_ShaString(&hash,values[i].name);
            if(OVA_RuleNumber(value,canonical)) {
                OVA_ShaString(&hash,canonical);if(strcmp(canonical,values[i].standard))standard=0;
            }else {OVA_ShaString(&hash,value);standard=0;}
        }
    }
    /* Custom weapon impulses can change routes. Keep neutral record keys. */
    {
        static const struct { const char *name; vmCvar_t *vm; } impulses[] = {
            {"g_lgKnockbackPercent", &g_lgKnockbackPercent},
            {"g_rocketKnockbackPercent", &g_rocketKnockbackPercent},
            {"g_grenadeKnockbackPercent", &g_grenadeKnockbackPercent}
        };
        for (i = 0; i < (int)(sizeof(impulses) / sizeof(impulses[0])); i++) {
            int percent = (int)Com_Clamp(0, 200, impulses[i].vm->integer);
            if (percent == 100)
                continue;
            OVA_ShaString(&hash, impulses[i].name);
            OVA_ShaWord(&hash, percent);
            standard = 0;
        }
    }
    OVA_ShaWord(&hash,g_dmflags.integer&DF_NO_BUNNY);
    if(g_dmflags.integer&DF_NO_BUNNY)standard=0;
    /* The optional server missile-timing switch changes launch timing, not
     * movement coefficients. Keep existing default-on record keys byte-exact;
     * off belongs to a separate Custom bank and must never inherit those PBs. */
    if(!g_delagMissiles.integer) {
        OVA_ShaString(&hash,"projectile-delag-disabled");standard=0;
    }
    /* Race previously missed the accepted Vamp curve gain despite sharing its
     * hash. Preserve all old PB files in their old bank, never reassign them to
     * the corrected common physics. Classic keys remain byte-identical. */
    if(!ovaMovement.classic)OVA_ShaString(&hash,"vamp-race-curve-additional-gain110pct.1");
    if(g_gametype.integer==GT_RACE)OVA_ShaString(&hash,"race-downhill-takeoff-18.1");
    OVA_ShaFinish(&hash,ovaMovementHash);
    Q_strncpyz(profile,standard?(base?"VAMP":"CLASSIC"):"CUSTOM",sizeof(profile));
    trap_Cvar_Set("ova_move",ovaMovementWire);
    trap_Cvar_Set("ova_movementHash",ovaMovementHash);
    trap_Cvar_Set("ova_movementProfile",profile);
    OVA_RaceMovementChanged(ovaMovementHash);
    G_LogPrintf("OVA_MOVEMENT_RULES: %s %s descriptor=%s flags=%i\n",profile,ovaMovementHash,ovaMovementWire,ovaMovementFlags);
    return (flags&~OVA_MOVE_MASK)|ovaMovementFlags;
}
void OVA_ApplyServerMovement(pmove_t *movement) {
    OVA_MoveApply(movement,&ovaMovement);
    movement->ovaCurveBoost=OVA_UseVampMovementBoost(g_gametype.integer,&ovaMovement);
    movement->ovaRaceDownhill = (g_gametype.integer == GT_RACE);
}
