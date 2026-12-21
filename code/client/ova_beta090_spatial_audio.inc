/* OpenVampArena Spatial Audio 2.0, GPL-2.0-or-later.
 * Included after the existing OpenAL source/entity pools. All AL operations stay
 * on their existing context owner. OpenAL Soft's mixer/output thread is reused.
 * No traces, allocation, file writes or game-state access in an audio callback.
 */
#include "AL/efx.h"
#include "ova_beta090_spatial_policy.h"
#define OVA_ACOUSTIC_TRACES 96
#define OVA_ACOUSTIC_US 500.0
#define OVA_ACOUSTIC_PERIOD 50
typedef struct {
    ALuint filter;
    vec3_t position, sampledPosition,sampledListener;
    float gain,hf,targetGain,targetHF;
    qboolean sampled;
    qboolean roomRelative; /* Own world sound; distinct from dry UI feedback. */
    int sampledAt;
    int roomFilter;
    unsigned int sceneKey;
} ovaAcousticSource;
static ovaAcousticSource ovaAcousticSources[MAX_SRC];
static LPALGENFILTERS ovaGenFilters;
static LPALDELETEFILTERS ovaDeleteFilters;
static LPALFILTERI ovaFilteri;
static LPALFILTERF ovaFilterf;
static LPALGENEFFECTS ovaGenEffects;
static LPALDELETEEFFECTS ovaDeleteEffects;
static LPALEFFECTI ovaEffecti;
static LPALEFFECTF ovaEffectf;
static LPALGENAUXILIARYEFFECTSLOTS ovaGenSlots;
static LPALDELETEAUXILIARYEFFECTSLOTS ovaDeleteSlots;
static LPALAUXILIARYEFFECTSLOTI ovaSloti;
static LPALSOURCE3I ovaSource3i;
static ALuint ovaRoomEffect,ovaRoomSlot,ovaRoomFilters[2];
static qboolean ovaEFX,ovaListenerWater,ovaAcousticDirty;
static int ovaAcousticLastTick,ovaAcousticLastFilter,ovaAcousticCursor,ovaAcousticTeleport;
static float ovaRoomDecay=.25f,ovaRoomGain=0,ovaRoomTargetDecay=.25f,ovaRoomTargetGain=0;
static float ovaRoomEarly=0,ovaRoomLate=0,ovaRoomTargetEarly=0,ovaRoomTargetLate=0;
static vec3_t ovaAcousticLastListener;
static cvar_t *ovaAudioDiagnostic;
static uint64_t ovaAcousticFrequency,ovaAcousticStart;
static unsigned int ovaAcousticTicks,ovaAcousticTraces,ovaAcousticBudgets,ovaAcousticErrors;
static unsigned int ovaAcousticMedia[4],ovaAcousticBlocked,ovaAcousticCacheHits;
static ovaDopplerListener ovaDopplerState;
static int ovaTickTraces;
static double ovaAcousticMaxUs,ovaAcousticTotalUs;
static qboolean OVA_AudioReference(void) {
    /* Not a regular online setting. Cheat-gated, developer-only local/demo A/B. */
    return ovaAudioDiagnostic && ovaAudioDiagnostic->integer && com_developer->integer &&
        (cls.state<CA_CONNECTED || com_sv_running->integer || clc.demoplaying ||
         clc.serverAddress.type==NA_LOOPBACK ||
         (clc.serverAddress.type==NA_IP && clc.serverAddress.ipv._4[0]==127));
}
static double OVA_AcousticElapsed(void) {
    return ovaAcousticFrequency ?
        (Sys_Microseconds()-ovaAcousticStart)*1000000.0/ovaAcousticFrequency : 0;
}
static qboolean OVA_AcousticBudget(void) {
    return ovaTickTraces<OVA_ACOUSTIC_TRACES && OVA_AcousticElapsed()<OVA_ACOUSTIC_US;
}
static void OVA_AcousticDetach(int i) {
    if(!ovaEFX)return;
    qalSourcei(srcList[i].alSource,AL_DIRECT_FILTER,AL_FILTER_NULL);
    ovaSource3i(srcList[i].alSource,AL_AUXILIARY_SEND_FILTER,AL_EFFECTSLOT_NULL,0,AL_FILTER_NULL);
}
static void OVA_AcousticReset(int i) {
    ALuint filter=ovaAcousticSources[i].filter;
    memset(&ovaAcousticSources[i],0,sizeof(ovaAcousticSources[i]));
    ovaAcousticSources[i].filter=filter;
    ovaAcousticSources[i].gain=ovaAcousticSources[i].hf=1;
    ovaAcousticSources[i].targetGain=ovaAcousticSources[i].targetHF=1;
    OVA_AcousticDetach(i);
}
static void OVA_AcousticShutdown(void) {
    int i;
    if(ovaDeleteFilters)for(i=0;i<MAX_SRC;i++)if(ovaAcousticSources[i].filter) {
        if(i<srcCount)OVA_AcousticDetach(i);
        ovaDeleteFilters(1,&ovaAcousticSources[i].filter);
    }
    if(ovaDeleteFilters)for(i=0;i<ARRAY_LEN(ovaRoomFilters);i++)if(ovaRoomFilters[i])
        ovaDeleteFilters(1,&ovaRoomFilters[i]);
    memset(ovaRoomFilters,0,sizeof(ovaRoomFilters));
    if(ovaRoomSlot && ovaDeleteSlots)ovaDeleteSlots(1,&ovaRoomSlot);
    if(ovaRoomEffect && ovaDeleteEffects)ovaDeleteEffects(1,&ovaRoomEffect);
    ovaRoomSlot=ovaRoomEffect=0;ovaEFX=qfalse;
    memset(ovaAcousticSources,0,sizeof(ovaAcousticSources));
    ovaGenFilters=NULL;ovaDeleteFilters=NULL;ovaFilteri=NULL;ovaFilterf=NULL;
    ovaGenEffects=NULL;ovaDeleteEffects=NULL;ovaEffecti=NULL;ovaEffectf=NULL;
    ovaGenSlots=NULL;ovaDeleteSlots=NULL;ovaSloti=NULL;ovaSource3i=NULL;
    Cvar_Set("s_ovaEFXActive","0");
}
static void OVA_AcousticInfo(void) {
    Com_Printf("OVA_SPATIAL_AUDIO efx=%d reference=%d ticks=%u traces=%u budgetStops=%u errors=%u maxUs=%.3f meanUs=%.3f activeSources=%d roomDecay=%.3f roomGain=%.3f media=%u,%u,%u,%u blocked=%u cacheHits=%u\n",
        ovaEFX,OVA_AudioReference(),ovaAcousticTicks,ovaAcousticTraces,ovaAcousticBudgets,
        ovaAcousticErrors,ovaAcousticMaxUs,ovaAcousticTicks?ovaAcousticTotalUs/ovaAcousticTicks:0,
        srcActiveCnt,ovaRoomDecay,ovaRoomGain,ovaAcousticMedia[0],ovaAcousticMedia[1],ovaAcousticMedia[2],ovaAcousticMedia[3],ovaAcousticBlocked,ovaAcousticCacheHits);
    Com_Printf("OVA_AUDIO_CACHE activeDecodes=%u playbackDecodes=%u\n", activeSoundLoads, activePlaybackLoads);
    Com_Printf("OVA_DOPPLER enabled=%d factor=%.3f speed=%.3f listenerVelocity=%.2f,%.2f,%.2f pitchWrites=%u range=%.3f..%.3f\n",
        s_doppler->integer!=0,s_alDopplerFactor->value,s_alDopplerSpeed->value,
        ovaDopplerState.velocity[0],ovaDopplerState.velocity[1],ovaDopplerState.velocity[2],
        ovaRocketPitchWrites,ovaRocketPitchMin,ovaRocketPitchMax);
}
static void OVA_AcousticInit(ALCdevice *device) {
    int i;
    cvar_t *efxChoice;
    qboolean efxSupported;
    ovaAcousticFrequency=1000000;
    ovaAudioDiagnostic=Cvar_Get("s_ovaAudioDiagnostic","0",CVAR_CHEAT);
    Cvar_Get("s_ovaEFXActive","0",CVAR_ROM);
    efxChoice=Cvar_Get("s_alEFX","1",CVAR_ARCHIVE);
    Cvar_CheckRange( efxChoice, "0", "1", CV_INTEGER );
    Cvar_Get("s_ovaEFXSupported","0",CVAR_ROM);
    ovaAcousticTicks=ovaAcousticTraces=ovaAcousticBudgets=ovaAcousticErrors=0;
    memset(ovaAcousticMedia,0,sizeof(ovaAcousticMedia));ovaAcousticBlocked=ovaAcousticCacheHits=0;
    ovaAcousticMaxUs=ovaAcousticTotalUs=0;
    ovaAcousticLastTick=ovaAcousticLastFilter=0;ovaAcousticCursor=0;ovaAcousticTeleport=-1;
    memset(&ovaDopplerState,0,sizeof(ovaDopplerState));
    /* A device restart must not inherit the previous map's room/filter state. */
    ovaListenerWater=qfalse;
    ovaRoomDecay=ovaRoomTargetDecay=.25f;ovaRoomGain=ovaRoomTargetGain=0;
    ovaRoomEarly=ovaRoomLate=ovaRoomTargetEarly=ovaRoomTargetLate=0;
    ovaAcousticDirty=qtrue;VectorClear(ovaAcousticLastListener);
    efxSupported=qalcIsExtensionPresent(device,"ALC_EXT_EFX")!=0;
    Cvar_Set("s_ovaEFXSupported",efxSupported?"1":"0");
    if(!efxChoice->integer) {
        Cvar_Set("s_ovaEFXActive","0");
        Com_Printf("OVA Spatial Audio 2.0: EFX off; positional audio active.\n");
        return;
    }
    if(!efxSupported)goto fallback;
#define OVA_EFX_LOAD(field,type,name) field=(type)qalGetProcAddress(name);if(!field)goto fallback
    OVA_EFX_LOAD(ovaGenFilters,LPALGENFILTERS,"alGenFilters");
    OVA_EFX_LOAD(ovaDeleteFilters,LPALDELETEFILTERS,"alDeleteFilters");
    OVA_EFX_LOAD(ovaFilteri,LPALFILTERI,"alFilteri");
    OVA_EFX_LOAD(ovaFilterf,LPALFILTERF,"alFilterf");
    OVA_EFX_LOAD(ovaGenEffects,LPALGENEFFECTS,"alGenEffects");
    OVA_EFX_LOAD(ovaDeleteEffects,LPALDELETEEFFECTS,"alDeleteEffects");
    OVA_EFX_LOAD(ovaEffecti,LPALEFFECTI,"alEffecti");
    OVA_EFX_LOAD(ovaEffectf,LPALEFFECTF,"alEffectf");
    OVA_EFX_LOAD(ovaGenSlots,LPALGENAUXILIARYEFFECTSLOTS,"alGenAuxiliaryEffectSlots");
    OVA_EFX_LOAD(ovaDeleteSlots,LPALDELETEAUXILIARYEFFECTSLOTS,"alDeleteAuxiliaryEffectSlots");
    OVA_EFX_LOAD(ovaSloti,LPALAUXILIARYEFFECTSLOTI,"alAuxiliaryEffectSloti");
    OVA_EFX_LOAD(ovaSource3i,LPALSOURCE3I,"alSource3i");
#undef OVA_EFX_LOAD
    qalGetError();
    ovaGenEffects(1,&ovaRoomEffect);ovaEffecti(ovaRoomEffect,AL_EFFECT_TYPE,AL_EFFECT_REVERB);
    ovaEffectf(ovaRoomEffect,AL_REVERB_GAIN,ovaRoomGain);
    ovaEffectf(ovaRoomEffect,AL_REVERB_DECAY_TIME,ovaRoomDecay);
    ovaEffectf(ovaRoomEffect,AL_REVERB_REFLECTIONS_GAIN,ovaRoomEarly);
    ovaEffectf(ovaRoomEffect,AL_REVERB_LATE_REVERB_GAIN,ovaRoomLate);
    ovaGenSlots(1,&ovaRoomSlot);ovaSloti(ovaRoomSlot,AL_EFFECTSLOT_EFFECT,ovaRoomEffect);
    for(i=0;i<srcCount;i++) {
        ovaGenFilters(1,&ovaAcousticSources[i].filter);
        ovaFilteri(ovaAcousticSources[i].filter,AL_FILTER_TYPE,AL_FILTER_LOWPASS);
        ovaFilterf(ovaAcousticSources[i].filter,AL_LOWPASS_GAIN,1);
        ovaFilterf(ovaAcousticSources[i].filter,AL_LOWPASS_GAINHF,1);
    }
    for(i=0;i<ARRAY_LEN(ovaRoomFilters);i++) {
        ovaGenFilters(1,&ovaRoomFilters[i]);
        ovaFilteri(ovaRoomFilters[i],AL_FILTER_TYPE,AL_FILTER_LOWPASS);
        ovaFilterf(ovaRoomFilters[i],AL_LOWPASS_GAIN,i?.55f:.78f);
        ovaFilterf(ovaRoomFilters[i],AL_LOWPASS_GAINHF,i?.30f:.70f);
    }
    qalListenerf(AL_METERS_PER_UNIT,.0254f);
    if(qalGetError()!=AL_NO_ERROR)goto fallback;
    ovaEFX=qtrue;
    for(i=0;i<srcCount;i++)OVA_AcousticReset(i);
    Cvar_Set("s_ovaEFXActive","1");
    Com_Printf("OVA Spatial Audio 2.0: EFX ready; geometry20Hz traces<=96 budget500us; backend mixer unchanged.\n");
    return;
fallback:
    OVA_AcousticShutdown();qalGetError();
    Com_Printf("OVA Spatial Audio 2.0: EFX unavailable; positional HRTF/device fallback remains audible.\n");
}
static void OVA_AcousticTrajectory(const trajectory_t *tr,vec3_t out) {
    float delta=0;int time=cl.serverTime;
    VectorCopy(tr->trBase,out);
    if(tr->trType==TR_LINEAR)delta=(time-tr->trTime)*.001f;
    else if(tr->trType==TR_LINEAR_STOP)delta=OVA_AcousticClamp((float)(time-tr->trTime),0,(float)tr->trDuration)*.001f;
    else if(tr->trType==TR_SINE && tr->trDuration>0)delta=sinf((time-tr->trTime)*(2*M_PI)/tr->trDuration);
    VectorMA(out,delta,tr->trDelta,out);
}
static qboolean OVA_AcousticTrace(trace_t *result,const vec3_t start,const vec3_t end) {
    int i;trace_t hit;
    if(!OVA_AcousticBudget())return qfalse;
    CM_BoxTrace(result,start,end,NULL,NULL,0,CONTENTS_SOLID,qfalse);ovaTickTraces++;
    /* Only brush models already present in this client's valid snapshot. Never
     * discover remote entities or bypass server visibility. Candidate culling
     * bounds the cost of moving doors/platforms; cosmetic poses use known time. */
    for(i=0;i<cl.snap.numEntities;i++) {
        entityState_t *ent=&cl.parseEntities[(cl.snap.parseEntitiesNum+i)&(MAX_PARSE_ENTITIES-1)];
        vec3_t origin,angles,mins,maxs,center,segment,offset,nearest;float radius,t,len;
        if(ent->solid!=SOLID_BMODEL || ent->modelindex<=0 || ent->modelindex>=CM_NumInlineModels())continue;
        OVA_AcousticTrajectory(&ent->pos,origin);OVA_AcousticTrajectory(&ent->apos,angles);
        CM_ModelBounds(CM_InlineModel(ent->modelindex),mins,maxs);
        /* Conservative sphere includes rotation around the brush's local origin. */
        radius=fmaxf(VectorLength(mins),VectorLength(maxs));VectorCopy(origin,center);
        VectorSubtract(end,start,segment);VectorSubtract(center,start,offset);len=DotProduct(segment,segment);
        t=len>0?OVA_AcousticClamp(DotProduct(offset,segment)/len,0,1):0;
        VectorMA(start,t,segment,nearest);if(DistanceSquared(center,nearest)>radius*radius)continue;
        if(!OVA_AcousticBudget())return qfalse;
        CM_TransformedBoxTrace(&hit,start,end,NULL,NULL,CM_InlineModel(ent->modelindex),CONTENTS_SOLID,origin,angles,qfalse);
        ovaTickTraces++;
        if(hit.fraction<result->fraction || hit.startsolid)*result=hit;
    }
    return qtrue;
}
static qboolean OVA_AcousticWater(const vec3_t point) {
    return (CM_PointContents(point,0)&CONTENTS_WATER)!=0;
}
static qboolean OVA_AcousticEligible(int i) {
    src_t *s=&srcList[i];
    return s->isActive && s->isPlaying && (!s->local || ovaAcousticSources[i].roomRelative) &&
        !s->isStream && s->scaleGain>0;
}
static void OVA_AcousticRoomSend(int i) {
    const int filter=ovaAcousticSources[i].roomFilter;
    ovaSource3i(srcList[i].alSource,AL_AUXILIARY_SEND_FILTER,ovaRoomSlot,0,
        filter ? ovaRoomFilters[filter-1] : AL_FILTER_NULL);
}

static void OVA_AcousticOwnWorldSound(int i) {
    ovaAcousticSource *a=&ovaAcousticSources[i];
    ovaAcousticTarget target;
    a->roomRelative=qtrue;VectorCopy(lastListenerOrigin,a->position);
    if(!ovaEFX || OVA_AudioReference())return;
    /* No geometry work in sound submission. Room probes already run at20Hz.
     * Attach before Play so short shots receive reverb from their first sample. */
    target=OVA_AcousticTarget(ovaListenerWater,ovaListenerWater,0);
    a->roomFilter=ovaListenerWater?2:0;
    a->gain=a->targetGain=target.gain;a->hf=a->targetHF=target.hf;
    ovaFilterf(a->filter,AL_LOWPASS_GAIN,a->gain);
    ovaFilterf(a->filter,AL_LOWPASS_GAINHF,a->hf);
    qalSourcei(srcList[i].alSource,AL_DIRECT_FILTER,a->filter);
    OVA_AcousticRoomSend(i);
}
static void OVA_AcousticStartWorldSound(int i,const vec3_t position) {
    ovaAcousticSource *a=&ovaAcousticSources[i];
    ovaAcousticTarget target;
    VectorCopy(position,a->position);
    if(!ovaEFX || OVA_AudioReference() || !cls.cgameStarted || cls.state!=CA_ACTIVE || !cl.snap.valid)return;
    /* Short shots and flesh contacts must not start dry and spend their attack
     * waiting for the periodic geometry pass. No collision trace here: attach
     * the current medium filter and existing room send before alSourcePlay.
     * The bounded geometry pass still owns obstruction and moving-door work. */
    {
        const qboolean sourceWater=OVA_AcousticWater(position);
        target=OVA_AcousticTarget(sourceWater,ovaListenerWater,0);
        a->roomFilter=(sourceWater||ovaListenerWater)?2:0;
    }
    a->gain=a->targetGain=target.gain;a->hf=a->targetHF=target.hf;
    ovaFilterf(a->filter,AL_LOWPASS_GAIN,a->gain);
    ovaFilterf(a->filter,AL_LOWPASS_GAINHF,a->hf);
    qalSourcei(srcList[i].alSource,AL_DIRECT_FILTER,a->filter);
    OVA_AcousticRoomSend(i);
}
static unsigned int OVA_AcousticSceneKey(void) {
    int j,k;unsigned int hash=2166136261u;
    for(j=0;j<cl.snap.numEntities;j++) {
        entityState_t *ent=&cl.parseEntities[(cl.snap.parseEntitiesNum+j)&(MAX_PARSE_ENTITIES-1)];
        vec3_t pos,angles;if(ent->solid!=SOLID_BMODEL)continue;
        OVA_AcousticTrajectory(&ent->pos,pos);OVA_AcousticTrajectory(&ent->apos,angles);
        hash=(hash^(unsigned)ent->modelindex)*16777619u;
        for(k=0;k<3;k++) {
            hash=(hash^(unsigned)(int)(pos[k]*8))*16777619u;
            hash=(hash^(unsigned)(int)(angles[k]*8))*16777619u;
        }
    }
    return hash;
}
static void OVA_AcousticGeometry(int now) {
    int j,i,teleport=cl.snap.ps.eFlags&EF_TELEPORT_BIT;
    unsigned int sceneKey;
    qboolean moved=DistanceSquared(lastListenerOrigin,ovaAcousticLastListener)>128*128;
    if(teleport!=ovaAcousticTeleport || moved)ovaAcousticDirty=qtrue;
    if(!ovaAcousticDirty && (unsigned)(now-ovaAcousticLastTick)<OVA_ACOUSTIC_PERIOD)return;
    ovaAcousticStart=Sys_Microseconds();ovaTickTraces=0;
    sceneKey=OVA_AcousticSceneKey();
    if(ovaAcousticDirty)for(i=0;i<srcCount;i++)ovaAcousticSources[i].sampled=qfalse;
    /* Six bounded room probes. Retain previous room target if budget interrupts. */
    {
        float distances[6];qboolean complete=qtrue;
        for(j=0;j<6;j++) {
            vec3_t end;trace_t tr;VectorCopy(lastListenerOrigin,end);end[j/2]+=(j&1)?-1024:1024;
            if(!OVA_AcousticTrace(&tr,lastListenerOrigin,end)){complete=qfalse;break;}
            /* Sky can have a solid collision roof much closer than 1024 units.
             * Its visual opening must not be classified as a closed hall. */
            distances[j]=tr.startsolid?0:(tr.surfaceFlags&SURF_SKY)?1024:1024*tr.fraction;
        }
        if(complete) {
            /* A rotated corridor has the same enclosure as an axial corridor.
             * Prefer the tighter opposing pair, preserving both horizontal axes. */
            vec3_t end;
            float diagonal[4];
            for(j=0;j<4;j++) {
                trace_t tr;
                VectorCopy(lastListenerOrigin,end);
                end[0]+=(j&1)?-724:724;
                end[1]+=(j&2)?-724:724;
                if(!OVA_AcousticTrace(&tr,lastListenerOrigin,end))break;
                diagonal[j]=tr.startsolid?0:(tr.surfaceFlags&SURF_SKY)?1024:1024*tr.fraction;
            }
            if(j==4 && MIN(diagonal[0]+diagonal[3],diagonal[1]+diagonal[2]) <
                MIN(distances[0]+distances[1],distances[2]+distances[3])) {
                distances[0]=diagonal[0];distances[1]=diagonal[3];
                distances[2]=diagonal[1];distances[3]=diagonal[2];
            }
            OVA_AcousticRoomDetail(distances,&ovaRoomTargetDecay,&ovaRoomTargetGain,&ovaRoomTargetEarly,&ovaRoomTargetLate);
        }
    }
    for(j=0;j<srcCount && OVA_AcousticBudget();j++) {
        vec3_t position;trace_t tr;float blocked;ovaAcousticTarget target;int sourceWater;
        i=(ovaAcousticCursor+j)%srcCount;
        if(!OVA_AcousticEligible(i))continue;
        if(ovaAcousticSources[i].roomRelative)VectorCopy(lastListenerOrigin,position);
        else if(srcList[i].isLooping)VectorCopy(srcList[i].loopSpeakerPos,position);
        else if(srcList[i].isTracking && srcList[i].entity>=0 && srcList[i].entity<MAX_GENTITIES)
            VectorCopy(entityList[srcList[i].entity].origin,position);
        else VectorCopy(ovaAcousticSources[i].position,position);
        if(ovaAcousticSources[i].sampled && ovaAcousticSources[i].sceneKey==sceneKey &&
            (unsigned)(now-ovaAcousticSources[i].sampledAt)<250 &&
            DistanceSquared(position,ovaAcousticSources[i].sampledPosition)<16 &&
            DistanceSquared(lastListenerOrigin,ovaAcousticSources[i].sampledListener)<16) {
            ovaAcousticCacheHits++;continue;
        }
        if(ovaAcousticSources[i].roomRelative)blocked=0;
        else {
            if(!OVA_AcousticTrace(&tr,lastListenerOrigin,position))break;
            blocked=(tr.startsolid || tr.fraction<.995f)?1:0;
        }
        if(blocked && OVA_AcousticBudget()) {
            vec3_t offset;trace_t edge;
            VectorCopy(lastListenerOrigin,offset);offset[2]+=24;
            if(!OVA_AcousticTrace(&edge,offset,position))break;
            if(!edge.startsolid && edge.fraction>=.995f)blocked=.35f;
        }
        sourceWater=OVA_AcousticWater(position);
        target=OVA_AcousticTarget(sourceWater,ovaListenerWater,blocked);
        ovaAcousticMedia[sourceWater+2*(ovaListenerWater!=0)]++;
        if(blocked>0)ovaAcousticBlocked++;
        ovaAcousticSources[i].targetGain=target.gain;ovaAcousticSources[i].targetHF=target.hf;
        /* Edge obstruction dampens the direct path. A full wall or a water
         * boundary also changes the reflected path without muting it. */
        ovaAcousticSources[i].roomFilter=(sourceWater||ovaListenerWater)?2:blocked>=.95f?1:0;
        VectorCopy(position,ovaAcousticSources[i].sampledPosition);ovaAcousticSources[i].sampled=qtrue;
        VectorCopy(lastListenerOrigin,ovaAcousticSources[i].sampledListener);
        ovaAcousticSources[i].sceneKey=sceneKey;ovaAcousticSources[i].sampledAt=now;
    }
    /* Carry forward the source cursor so pressure does not starve later voices. */
    ovaAcousticCursor=srcCount?(ovaAcousticCursor+j)%srcCount:0;
    if(!OVA_AcousticBudget())ovaAcousticBudgets++;
    ovaAcousticTraces+=ovaTickTraces;ovaAcousticTicks++;
    {double us=OVA_AcousticElapsed();ovaAcousticTotalUs+=us;if(us>ovaAcousticMaxUs)ovaAcousticMaxUs=us;}
    VectorCopy(lastListenerOrigin,ovaAcousticLastListener);ovaAcousticTeleport=teleport;
    ovaAcousticLastTick=now;ovaAcousticDirty=qfalse;
}
static void OVA_AcousticUpdate(void) {
    int i,now=Sys_Milliseconds();float dt;ALenum error;
    if(!ovaEFX)return;
    /* vid_restart/snd_restart can rebuild UI while CA_ACTIVE and the old
     * snapshot still survive. Hunk_Clear has already freed collision data;
     * only a started CGAME may use it again. CM_NumInlineModels alone still
     * reports the old count during that window and is not a lifetime guard. */
    if(OVA_AudioReference() || !cls.cgameStarted || cls.state!=CA_ACTIVE || !cl.snap.valid || CM_NumInlineModels()<1) {
        for(i=0;i<srcCount;i++)if(srcList[i].isActive)OVA_AcousticDetach(i);
        ovaAcousticDirty=qtrue;ovaAcousticLastFilter=now;return;
    }
    OVA_AcousticGeometry(now);
    if((unsigned)(now-ovaAcousticLastFilter)<10)return;
    dt=OVA_AcousticClamp((float)(unsigned)(now-ovaAcousticLastFilter),0,250);ovaAcousticLastFilter=now;
    for(i=0;i<srcCount;i++) {
        ovaAcousticSource *a=&ovaAcousticSources[i];
        if(!OVA_AcousticEligible(i)){if(srcList[i].isActive)OVA_AcousticDetach(i);continue;}
        a->gain=OVA_AcousticApproach(a->gain,a->targetGain,dt);
        a->hf=OVA_AcousticApproach(a->hf,a->targetHF,dt);
        ovaFilterf(a->filter,AL_LOWPASS_GAIN,a->gain);ovaFilterf(a->filter,AL_LOWPASS_GAINHF,a->hf);
        qalSourcei(srcList[i].alSource,AL_DIRECT_FILTER,a->filter);
        OVA_AcousticRoomSend(i);
    }
    /* Share one 90 ms room envelope. Direct path filters retain their own timing. */
    {
        float alpha=1.0f-expf(-dt/90.0f);
        ovaRoomDecay+=(ovaRoomTargetDecay-ovaRoomDecay)*alpha;
        ovaRoomGain+=(ovaRoomTargetGain-ovaRoomGain)*alpha;
        ovaRoomEarly+=(ovaRoomTargetEarly-ovaRoomEarly)*alpha;
        ovaRoomLate+=(ovaRoomTargetLate-ovaRoomLate)*alpha;
    }
    ovaEffectf(ovaRoomEffect,AL_REVERB_DECAY_TIME,ovaRoomDecay);
    ovaEffectf(ovaRoomEffect,AL_REVERB_GAIN,ovaRoomGain);
    ovaEffectf(ovaRoomEffect,AL_REVERB_REFLECTIONS_GAIN,ovaRoomEarly);
    ovaEffectf(ovaRoomEffect,AL_REVERB_LATE_REVERB_GAIN,ovaRoomLate);
    ovaEffectf(ovaRoomEffect,AL_REVERB_DECAY_HFRATIO,OVA_AcousticClamp(.72f-ovaRoomDecay*.16f,.45f,.75f));
    ovaEffectf(ovaRoomEffect,AL_REVERB_REFLECTIONS_DELAY,OVA_AcousticClamp(.008f+ovaRoomDecay*.017f,.010f,.035f));
    ovaEffectf(ovaRoomEffect,AL_REVERB_LATE_REVERB_DELAY,OVA_AcousticClamp(.012f+ovaRoomDecay*.025f,.017f,.050f));
    ovaSloti(ovaRoomSlot,AL_EFFECTSLOT_EFFECT,ovaRoomEffect);
    error=qalGetError();if(error!=AL_NO_ERROR) {
        ovaAcousticErrors++;OVA_AcousticShutdown();
        Com_Printf("OVA Spatial Audio: EFX error0x%x; retained audible positional fallback.\n",error);
    }
}
