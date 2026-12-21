/* OpenVampArena, GPL-2.0-or-later. Audio-only fallback for confirmed impacts.
 * The same impact may later enter PVS: retain its ordinary visuals, never replay
 * the sound. Identity includes original missile, birth and impact timestamps. */
#define OVA_ROCKET_AUDIO_TAG 0x52 /* generic1 is an existing 8-bit wire field. */
typedef struct {int valid,entity,birth,time;} ovaRocketAudioKey;
static ovaRocketAudioKey ovaRocketAudioKeys[64];
static unsigned int ovaRocketAudioCursor;
static qboolean ovaRocketAudioSuppressed;
static qboolean OVA_RocketAudioSeen(int entity,int birth,int time) {
    int i;
    for(i=0;i<64;i++)if(ovaRocketAudioKeys[i].valid &&
        ovaRocketAudioKeys[i].entity==entity && ovaRocketAudioKeys[i].birth==birth &&
        ovaRocketAudioKeys[i].time==time)return qtrue;
    return qfalse;
}
static void OVA_RocketAudioRemember(int entity,int birth,int time) {
    ovaRocketAudioKey *key=&ovaRocketAudioKeys[ovaRocketAudioCursor++%64];
    key->valid=1;key->entity=entity;key->birth=birth;key->time=time;
}
qboolean CG_OVARocketSoundSuppressed(void) {return ovaRocketAudioSuppressed;}
static void OVA_RocketAudioBegin(centity_t *cent) {
    entityState_t *es=&cent->currentState;
    int event=es->event&~EV_EVENT_BITS;
    ovaRocketAudioSuppressed=qfalse;
    if(es->weapon!=WP_ROCKET_LAUNCHER || es->time2<=0 ||
        (event!=EV_MISSILE_HIT && event!=EV_MISSILE_MISS && event!=EV_MISSILE_MISS_METAL))return;
    ovaRocketAudioSuppressed=OVA_RocketAudioSeen(es->number,es->time,es->time2);
    if(!ovaRocketAudioSuppressed)OVA_RocketAudioRemember(es->number,es->time,es->time2);
}
static void OVA_RocketAudible(const entityState_t *es,vec3_t position) {
    centity_t *missile;
    int entity=es->otherEntityNum;
    if(entity<0 || entity>=MAX_GENTITIES || es->time2<=0 ||
        OVA_RocketAudioSeen(entity,es->time,es->time2))return;
    OVA_RocketAudioRemember(entity,es->time,es->time2);
    missile=&cg_entities[entity];
    /* Existing prediction may already have played this genuine impact. Do not
     * alter its flags or replace ordinary prediction/confirmation processing. */
    if(missile->currentState.pos.trTime==es->time &&
        (missile->missileStatus.missileFlags&MF_EXPLODED) &&
        abs(missile->missileStatus.explosionTime-es->time2)<300 &&
        DistanceSquared(position,missile->missileStatus.explosionPos)<128*128)return;
    trap_S_StartSound(position,ENTITYNUM_WORLD,CHAN_AUTO,cgs.media.sfx_rockexp);
    /* No visible fragment/contact exists on this audio-only PVS fallback. */
    if(cg_debugEvents.integer)CG_Printf("OVA_ROCKET_AUDIBLE entity=%i birth=%i time=%i\n",entity,es->time,es->time2);
}
