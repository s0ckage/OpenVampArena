/* Optional private candidate sounds on the existing sound syscalls. No physics,
 * threads, network events, heap, filesystem or scene scans in the event path. */
static sfxHandle_t ovaUserBurst[4],ovaUserContact[3],ovaUserRocket,ovaUserCheckpoint;
static int ovaUserBurstUntil[4],ovaUserContactUntil[3],ovaUserRocketUntil[2];
static int ovaUserAudioTime,ovaUserContactAt,ovaUserRocketAt,ovaUserAudioSequence;
static unsigned int ovaUserBurstVariation[2],ovaUserContactVariation[3];
static vec3_t ovaUserRocketOrigin;
static void OVA_UserAudioStart(const char *kind,vec3_t origin,sfxHandle_t sound) {
    trap_S_StartSound(origin,ENTITYNUM_WORLD,CHAN_AUTO,sound);
    if(cg_debugEvents.integer)CG_Printf("OVA_USER_AUDIO_SUBMIT: kind=%s handle=%i time=%i origin=%.2f,%.2f,%.2f\n",kind,sound,cg.time,origin[0],origin[1],origin[2]);
}
static sfxHandle_t OVA_UserAudioRegister(const char *name) {
    char path[MAX_QPATH];fileHandle_t file;int length;
    Com_sprintf(path,sizeof(path),"sound/openvamparena/user_audio/%s.wav",name);
    length=trap_FS_FOpenFile(path,&file,FS_READ);
    if(!file || length<=44){if(file)trap_FS_FCloseFile(file);return 0;}
    trap_FS_FCloseFile(file);
    return trap_S_RegisterSound(path,qfalse);
}
void CG_OVAUserAudioInit(void) {
    int i;static const char *burst[]={"gib_burst_small_01","gib_burst_medium_01","gib_burst_heavy_01","gib_burst_heavy_02"};
    static const char *contact[]={"gib_contact_small","gib_contact_medium","gib_contact_large"};
    for(i=0;i<4;i++)ovaUserBurst[i]=OVA_UserAudioRegister(burst[i]);
    for(i=0;i<3;i++)ovaUserContact[i]=OVA_UserAudioRegister(contact[i]);
    ovaUserRocket=OVA_UserAudioRegister("rocket_debris_tail");
    ovaUserCheckpoint=OVA_UserAudioRegister("race_checkpoint");
    memset(ovaUserBurstUntil,0,sizeof(ovaUserBurstUntil));
    memset(ovaUserContactUntil,0,sizeof(ovaUserContactUntil));
    memset(ovaUserRocketUntil,0,sizeof(ovaUserRocketUntil));
    ovaUserAudioTime=cg.time;ovaUserContactAt=ovaUserRocketAt=-10000;ovaUserAudioSequence=0;
    memset(ovaUserBurstVariation,0,sizeof(ovaUserBurstVariation));
    memset(ovaUserContactVariation,0,sizeof(ovaUserContactVariation));
    CG_Printf("OVA_USER_AUDIO: optional bursts=%i%i%i%i contacts=%i%i%i rocket=%i checkpoint=%i; budgets4/3/2; missing uses existing sounds\n",
        !!ovaUserBurst[0],!!ovaUserBurst[1],!!ovaUserBurst[2],!!ovaUserBurst[3],
        !!ovaUserContact[0],!!ovaUserContact[1],!!ovaUserContact[2],!!ovaUserRocket,!!ovaUserCheckpoint);
}
static void OVA_UserAudioClock(void) {
    if(cg.time<ovaUserAudioTime) {
        memset(ovaUserBurstUntil,0,sizeof(ovaUserBurstUntil));
        memset(ovaUserContactUntil,0,sizeof(ovaUserContactUntil));
        memset(ovaUserRocketUntil,0,sizeof(ovaUserRocketUntil));
        ovaUserContactAt=ovaUserRocketAt=-10000;
        memset(ovaUserBurstVariation,0,sizeof(ovaUserBurstVariation));
        memset(ovaUserContactVariation,0,sizeof(ovaUserContactVariation));
    }
    ovaUserAudioTime=cg.time;
}
static qboolean OVA_UserAudioNear(const vec3_t point) {
    vec3_t delta;VectorSubtract(point,cg.refdef.vieworg,delta);
    return VectorLengthSquared(delta)<1536.0f*1536.0f;
}
static qboolean OVA_UserAudioClaim(int *until,int count,int duration) {
    int i;OVA_UserAudioClock();
    for(i=0;i<count;i++)if(until[i]<=cg.time){until[i]=cg.time+duration;return qtrue;}
    return qfalse;
}
static qboolean OVA_UserBurstPlay(const vec3_t point,int tier) {
    vec3_t origin;sfxHandle_t sound;int pick=tier;
    if(tier==2)pick=2+(ovaUserAudioSequence++&1);
    sound=ovaUserBurst[pick];if(!sound)return qfalse;
    if(!cg_gore.integer || !cg_goreSounds.integer || !OVA_UserAudioNear(point))return qtrue;
    /* Conservative duration reservations include the long second heavy cue.
     * This bounds simultaneous cosmetic starts without growing backend voices. */
    if(!OVA_UserAudioClaim(ovaUserBurstUntil,4,pick==3?1980:(pick==0?970:1080)))return qtrue;
    if(tier<2) {
        unsigned int variant=ovaUserBurstVariation[tier]++%6;
        int pool=tier?OVA_GORE_EXPLODE:OVA_GORE_SECONDARY;
        /* One sound per event, existing registered wet alternatives only.
         * Independent sequence never consumes the physics random stream. */
        if((variant&1) && cgs.media.ovaGoreSounds[pool][variant/2])
            sound=cgs.media.ovaGoreSounds[pool][variant/2];
    }
    VectorCopy(point,origin);OVA_UserAudioStart("burst",origin,sound);return qtrue;
}
void CG_OVAGibBurst(const vec3_t point,int damage,float impulse) {
    int tier=(damage>=90 || impulse>=450)?2:(damage>=40 || impulse>=200)?1:0;
    if(!OVA_UserBurstPlay(point,tier))OVA_GoreSound(point,OVA_GORE_EXPLODE);
}
qboolean CG_OVAGibContact(const vec3_t point,float radius,float speed) {
    vec3_t origin;sfxHandle_t sound;unsigned int variant;
    int size=radius>=8?2:radius>=4?1:0;
    if(!ovaUserContact[size])return qfalse;
    OVA_UserAudioClock();
    if(!cg_gore.integer || !cg_goreSounds.integer || speed<60 || !OVA_UserAudioNear(point))return qtrue;
    if(cg.time-ovaUserContactAt<80 || !OVA_UserAudioClaim(ovaUserContactUntil,3,630))return qtrue;
    variant=ovaUserContactVariation[size]++%6;sound=ovaUserContact[size];
    if (variant != 0) {
        const int contactPool = speed >= 230 || size==2 ? OVA_GORE_HEAVY : OVA_GORE_LIGHT;
        const sfxHandle_t alternate=cgs.media.ovaGoreSounds[contactPool][(variant-1)%3];
        if (alternate) sound=alternate;
    }
    ovaUserContactAt=cg.time;VectorCopy(point,origin);
    OVA_UserAudioStart("contact",origin,sound);return qtrue;
}
qboolean CG_OVAUserGoreSound(const vec3_t point,int pool) {
    if(pool==OVA_GORE_EXPLODE)return OVA_UserBurstPlay(point,1);
    if(pool==OVA_GORE_SECONDARY)return OVA_UserBurstPlay(point,0);
    return qfalse; /* Stick/release and absent assets retain existing feedback. */
}
sfxHandle_t CG_OVAUserCheckpoint(sfxHandle_t fallback) {
    return ovaUserCheckpoint?ovaUserCheckpoint:fallback;
}
void CG_OVARocketTail(const vec3_t point,const vec3_t normal,int soundType) {
    vec3_t origin,delta;int i,slot=-1;
    if(!ovaUserRocket || soundType==IMPACTSOUND_FLESH || !OVA_UserAudioNear(point))return;
    OVA_UserAudioClock();
    VectorSubtract(point,ovaUserRocketOrigin,delta);
    if(cg.time-ovaUserRocketAt<100 && VectorLengthSquared(delta)<64)return;
    for(i=0;i<2;i++)if(ovaUserRocketUntil[i]<=cg.time){slot=i;break;}
    if(slot<0)return;
    /* Called only by the representative visible fragment's real collision.
     * Its existing trace already rejects sky, bodies and solid corrections. */
    ovaUserRocketUntil[slot]=cg.time+1000;ovaUserRocketAt=cg.time;VectorCopy(point,ovaUserRocketOrigin);
    VectorMA(point,.5f,normal,origin);OVA_UserAudioStart("rocket-tail",origin,ovaUserRocket);
}
