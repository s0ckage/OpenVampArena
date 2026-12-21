/* Process-lifetime state is held by the engine, outside the reloadable UI VM.
 * 0: not issued; 1: cue requested; 2: music issued or startup abandoned.
 * Menu/music stop flags are deliberately not lifetime flags. */
static int ovaIntroStableFocusAt=-1;

static qboolean OVA_StartupIntroFocused(void) {
    if(trap_Cvar_VariableValue("com_minimized") ||
       trap_Cvar_VariableValue("com_unfocused") ||
       (trap_Cvar_VariableValue("s_ovaAudioActive") && trap_Cvar_VariableValue("s_muted"))) {
        ovaIntroStableFocusAt=-1;
        return qfalse;
    }
    if(ovaIntroStableFocusAt<0 || uis.realtime<ovaIntroStableFocusAt)
        ovaIntroStableFocusAt=uis.realtime;
    return uis.realtime-ovaIntroStableFocusAt>=750;
}

static void OVA_StartupIntroRestore(qboolean playing) {
    int state=(int)trap_Cvar_VariableValue("ova_startupIntroState");
    /* A reloaded VM has no local cue state. Never replay an issued startup,
     * including a restart between the shotgun and the music request. */
    if(playing || (state>0 && !ovaIntroShotPlayed)) {
        ovaIntroDone=qtrue;
        ovaIntroShotPlayed=qtrue;
        trap_Cvar_Set("ova_titleIntroDone","1");
        trap_Cvar_Set("ova_startupIntroState","2");
    }
}
