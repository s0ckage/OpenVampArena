/* Intro acknowledgement from the actual OpenAL source, not the UI request.
 * Only the single pending intro source is queried; normal game sounds are untouched. */
static int ovaIntroCueSource=-1;
static void OVA_ALConfirmIntroCue(void) {
    ALint state=AL_INITIAL,offset=0;ALfloat gain=0;
    if(ovaIntroCueSource<0)return;
    if(ovaIntroCueSource>=MAX_SRC || !srcList[ovaIntroCueSource].isActive ||
       Q_stricmp(knownSfx[srcList[ovaIntroCueSource].sfx].filename,OVA_INTRO_CUE)) {
        Cvar_Set("s_ovaIntroCueState","0");ovaIntroCueSource=-1;return;
    }
    qalGetSourcei(srcList[ovaIntroCueSource].alSource,AL_SOURCE_STATE,&state);
    qalGetSourcei(srcList[ovaIntroCueSource].alSource,AL_SAMPLE_OFFSET,&offset);
    qalGetSourcef(srcList[ovaIntroCueSource].alSource,AL_GAIN,&gain);
    if(state==AL_PLAYING && offset>0 && gw_active &&
       !gw_minimized &&
       (!s_muted->integer) && (gain>0 || s_volume->value<=0)) {
        Cvar_Set("s_ovaIntroCueState","2");ovaIntroCueSource=-1;
    } else if(state==AL_STOPPED) {
        Cvar_Set("s_ovaIntroCueState","0");ovaIntroCueSource=-1;
    }
}
