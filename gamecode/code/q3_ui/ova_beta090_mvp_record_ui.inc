/* Existing native MD3 preview, normal bindings and fixed shared MVP camera.
 * Complete recordings are bounded data, never executable configuration. */
#include "ova_beta090_mvp_pose.h"
#include "../qcommon/ova_0975_round_timing.h"
#define OVA_MVP_RECORD_SAMPLES (OVA_MVP_RECORD_MS / OVA_MVP_POSE_STEP)
#include "ova_rx096_mvp_events.h"
#include "ova_0976_mvp_retarget.h"
#include "ova_rx096_mvp_record_file.h"
#define ovaWeaponSoundNames ovaMvpWeaponSoundNames
#define ovaWeaponSoundFolders ovaMvpWeaponSoundFolders
#define ovaWeaponSoundClips ovaMvpWeaponSoundClips
#include "../cgame/ova_sound_routing.inc"
#undef ovaWeaponSoundNames
#undef ovaWeaponSoundFolders
#undef ovaWeaponSoundClips
#define OVA_MVP_UI_MIN(a,b) ((a)<(b)?(a):(b))
#define OVA_MVP_UI_MAX(a,b) ((a)>(b)?(a):(b))
#define OVA_MVP_INPUT_FORWARD 1
#define OVA_MVP_INPUT_BACK 2
#define OVA_MVP_INPUT_LEFT 4
#define OVA_MVP_INPUT_RIGHT 8
#define OVA_MVP_INPUT_JUMP 16
#define OVA_MVP_INPUT_DUCK 32
#define OVA_MVP_INPUT_ATTACK 64
#define OVA_MVP_INPUT_TAUNT 128
#define OVA_MVP_INPUT_USE 256
#define OVA_MVP_INPUT_OFFENSIVE 512
static struct {
    menuframework_s menu;menuaction_s buttons[3],slotButtons[OVA_MVP_POSE_SLOTS];playerInfo_t preview;
    int slot;float slotLabelWidth[OVA_MVP_POSE_SLOTS];
    qhandle_t nameFont;vmCvar_t nameCvar;char formattedName[OVA_NAME_RAW_CAPACITY];int nameRevision;
    ovaMvpPose_t pose,existingPose;ovaMvpEvents_t events,existingEvents;
    ovaMvpPoseFrame_t previousFrame;ovaMvpAnimations_t animations,existingAnimations;
    int previousLegAnimation,previousTorsoAnimation;
    int start,playStart,countdownUntil,samples,weapon,keyAction[256],keyWeapon[256],nextFire,lastCapture;
    int observedLegs,observedTorso,observedWeapon,stepPhase,item,audioLast,loopWeapon,layout,existingLayout;
    qboolean jumpPressed;
    qboolean recording,playing,down[256],saved,existing,existingAudio,haveFrame,firing,previousFiring;
    byte liveAudioPlayed[100];
    vec3_t angles;char model[MAX_QPATH],chosenModel[MAX_QPATH],existingModel[MAX_QPATH],skin[MAX_QPATH],existingSkin[MAX_QPATH],status[128];
    sfxHandle_t fire[WP_PLASMAGUN+1],loop[WP_PLASMAGUN+1],jump,taunt,step[4],change,use[3];
} ovaMvpRecord;
static int OVA_MvpRecordElapsed(void){return OVA_MVP_UI_MAX(0,uis.realtime-ovaMvpRecord.start);}
int UI_OVAMvpRecordToken(void){return ovaMvpRecord.start;}
qboolean UI_OVAMvpRecordPreview(const playerInfo_t *pi){return pi==&ovaMvpRecord.preview && uis.activemenu==&ovaMvpRecord.menu;}
qboolean UI_OVAMvpRecording(const playerInfo_t *pi){return ovaMvpRecord.recording && UI_OVAMvpRecordPreview(pi);}
static int OVA_MvpRecordAngle(float angle){return ((int)(AngleNormalize360(angle)*256.f/360+.5f))&255;}
static void OVA_MvpRecordAxis(vec3_t axis[3],int *yaw,int *pitch){
    *yaw=OVA_MvpRecordAngle(atan2(axis[0][1],axis[0][0])*180/M_PI);
    if(pitch)*pitch=OVA_MvpRecordAngle(atan2(-axis[0][2],sqrt(axis[0][0]*axis[0][0]+axis[0][1]*axis[0][1]))*180/M_PI);
}
static void OVA_MvpStopLoop(void){if(ovaMvpRecord.loopWeapon && trap_Cvar_VariableValue("ova_mvpPreviewApi")>=1)trap_OVA_PreviewLoop(0);ovaMvpRecord.loopWeapon=0;}
static void OVA_MvpMedia(void){
    int i,index;char path[MAX_QPATH];const char *steps=ovaMvpRecord.preview.ovaPreviewFootstep;
    OVA_ResetAssetSounds();
    for(i=0;i<OVA_WEAPON_SOUND_COUNT;i++)trap_Cvar_Register(&ovaWeaponSoundSources[i],ovaMvpWeaponSoundNames[i],"0",CVAR_ARCHIVE);
    memset(ovaMvpRecord.fire,0,sizeof(ovaMvpRecord.fire));memset(ovaMvpRecord.loop,0,sizeof(ovaMvpRecord.loop));
    for(i=1;i<=WP_PLASMAGUN;i++){Com_sprintf(path,sizeof(path),"sound/weapons/%s.wav",ovaMvpWeaponSoundClips[i-1]);ovaMvpRecord.fire[i]=OVA_RegisterSelectedSound(path,qfalse);}
    ovaMvpRecord.loop[WP_LIGHTNING]=OVA_RegisterSelectedSound("sound/weapons/lightning/lg_hum.wav",qfalse);
    ovaMvpRecord.loop[WP_GAUNTLET]=OVA_RegisterSelectedSound("sound/weapons/melee/fstrun.wav",qfalse);
    ovaMvpRecord.jump=OVA_RegisterPlayerSound(ovaMvpRecord.model,"jump1.wav");ovaMvpRecord.taunt=OVA_RegisterPlayerSound(ovaMvpRecord.model,"taunt.wav");
    if(strcmp(steps,"boot") && strcmp(steps,"flesh") && strcmp(steps,"mech") && strcmp(steps,"energy"))steps="step";
    for(i=0;i<4;i++){Com_sprintf(path,sizeof(path),"sound/player/footsteps/%s%i.wav",steps,i+1);ovaMvpRecord.step[i]=OVA_RegisterSelectedSound(path,qfalse);}
    ovaMvpRecord.change=OVA_RegisterSelectedSound("sound/weapons/change.wav",qfalse);
    ovaMvpRecord.use[0]=OVA_RegisterSelectedSound("sound/items/use_nothing.wav",qfalse);
    ovaMvpRecord.use[1]=OVA_RegisterSelectedSound("sound/world/teleout.wav",qfalse);
    ovaMvpRecord.use[2]=OVA_RegisterSelectedSound("sound/items/use_medkit.wav",qfalse);
    ovaMvpRecord.item=0;index=trap_Cvar_VariableValue("ova_mvpPreviewApi")>=1?trap_OVA_PlayerStat(STAT_HOLDABLE_ITEM):0;
    if(index>0 && index<bg_numItems && bg_itemlist[index].giType==IT_HOLDABLE && bg_itemlist[index].giTag>=HI_TELEPORTER && bg_itemlist[index].giTag<=HI_MEDKIT)ovaMvpRecord.item=bg_itemlist[index].giTag;
}
typedef struct {char model[MAX_QPATH],mode[16];int layout;qboolean used,valid;animation_t animations[MAX_ANIMATIONS];} ovaUIMvpSource_t;
static ovaUIMvpSource_t ovaUIMvpSources[3];static int ovaUIMvpSourceNext;
static const animation_t *OVA_UIMvpSourceAnimations(const char *model,int layout){
    char mode[16],filename[MAX_QPATH*2];int i;ovaUIMvpSource_t *entry;qboolean ok;
    if(!OVA_MvpPoseModel(model))return NULL;
    UI_OVAActiveProvider(mode,sizeof(mode));
    for(i=0;i<3;i++)if(ovaUIMvpSources[i].used && ovaUIMvpSources[i].layout==layout &&
       !strcmp(ovaUIMvpSources[i].model,model) && !strcmp(ovaUIMvpSources[i].mode,mode))return ovaUIMvpSources[i].valid?ovaUIMvpSources[i].animations:NULL;
    entry=&ovaUIMvpSources[ovaUIMvpSourceNext++%3];memset(entry,0,sizeof(*entry));entry->used=qtrue;entry->layout=layout;
    Q_strncpyz(entry->model,model,sizeof(entry->model));Q_strncpyz(entry->mode,mode,sizeof(entry->mode));
    Com_sprintf(filename,sizeof(filename),"%s%s/animation.cfg",OVA_CharacterRoot(model),OVA_CharacterStem(model));
    {char footsteps[32];ok=UI_ParseAnimationFile(filename,entry->animations,footsteps,sizeof(footsteps));
        if(!ok){Com_sprintf(filename,sizeof(filename),"models/players/characters/%s/animation.cfg",model);ok=UI_ParseAnimationFile(filename,entry->animations,footsteps,sizeof(footsteps));}}
    entry->valid=ok && (!layout || OVA_MvpLayoutSignature(entry->animations)==layout);
    return entry->valid?entry->animations:NULL;
}
static qboolean OVA_MvpSetup(const char *model,const char *skin){
        vec3_t angle={0,180,0};char mode[16];
    UI_OVAActiveProvider(mode,sizeof(mode));
    if (OVA_ExplicitQLCharacter(model) && !OVA097_QLProfile(mode)) {
        OVA_MvpStopLoop();
        Q_strncpyz(ovaMvpRecord.status, "The selected model requires the local Quake Live assets.", sizeof(ovaMvpRecord.status));
        return qfalse;
    }
    OVA_MvpStopLoop();Q_strncpyz(ovaMvpRecord.model,model,MAX_QPATH);Q_strncpyz(ovaMvpRecord.skin,skin,MAX_QPATH);
    UI_PlayerInfo_SetModelForStyle(&ovaMvpRecord.preview,va("%s/%s",model,skin),OVA_PlayerVisualStyle(0),qtrue);
    if(!ovaMvpRecord.preview.legsModel || !ovaMvpRecord.preview.torsoModel || !ovaMvpRecord.preview.headModel)return qfalse;
    ovaMvpRecord.weapon=WP_MACHINEGUN;VectorCopy(angle,ovaMvpRecord.angles);
    UI_PlayerInfo_SetInfo(&ovaMvpRecord.preview,LEGS_IDLE,TORSO_STAND,angle,angle,WP_MACHINEGUN,qfalse);
    memcpy(ovaMvpRecord.preview.ovaPreviewRGBA,ovaLoaded.preview[0].ovaPreviewRGBA,4);OVA_BodyPreviewColors(0,&ovaMvpRecord.preview);
    ovaMvpRecord.observedLegs=ovaMvpRecord.preview.legsAnim;ovaMvpRecord.observedTorso=ovaMvpRecord.preview.torsoAnim;
    ovaMvpRecord.observedWeapon=ovaMvpRecord.preview.currentWeapon;ovaMvpRecord.stepPhase=-1;ovaMvpRecord.audioLast=-1;
    ovaMvpRecord.layout=OVA_MvpLayoutSignature(ovaMvpRecord.preview.animations);UI_OVAMvpPrimeWeapons();OVA_MvpMedia();return qtrue;
}
static void OVA_MvpLiveEvent(int event,int weapon){
    int elapsed=OVA_MvpRecordElapsed();
    if(elapsed<OVA_MVP_RECORD_MS)
        OVA_MvpEventPut(&ovaMvpRecord.events,elapsed,event,weapon,ovaMvpRecord.item);
}
void UI_OVAMvpCapture(const playerInfo_t *pi,int legs,int torso,vec3_t legsAxis[3],vec3_t torsoAxis[3],vec3_t headAxis[3],float jump){
    ovaMvpPoseFrame_t frame;int elapsed,anim,phase,taunt;
    if(!UI_OVAMvpRecording(pi))return;
    if(uis.realtime-ovaMvpRecord.lastCapture>250){ovaMvpRecord.recording=qfalse;OVA_MvpStopLoop();Q_strncpyz(ovaMvpRecord.status,"Recording interrupted. Previous saved clip retained.",sizeof(ovaMvpRecord.status));return;}
    ovaMvpRecord.lastCapture=uis.realtime;
    if(legs<0 || legs>1023 || torso<0 || torso>1023){ovaMvpRecord.recording=qfalse;OVA_MvpStopLoop();Q_strncpyz(ovaMvpRecord.status,"Unsupported model frames. Previous recording retained.",sizeof(ovaMvpRecord.status));return;}
    memset(&frame,0,sizeof(frame));frame.legsFrame=legs;frame.torsoFrame=torso;
    taunt=UI_TauntPreviewAnim(pi);
    if(OVA_TAUNT_IS_ANIM(taunt)) frame.torsoFrame=(uis.realtime-pi->ovaTauntStart)/OVA_MVP_TAUNT_PHASE_STEP;
    OVA_MvpRecordAxis(legsAxis,&frame.legsYaw,NULL);OVA_MvpRecordAxis(torsoAxis,&frame.torsoYaw,&frame.torsoPitch);OVA_MvpRecordAxis(headAxis,&frame.headYaw,&frame.headPitch);
    frame.jump=(int)Com_Clamp(0,64,jump);frame.weapon=pi->currentWeapon;elapsed=OVA_MvpRecordElapsed();
    while(ovaMvpRecord.samples<OVA_MVP_RECORD_SAMPLES && ovaMvpRecord.samples*OVA_MVP_POSE_STEP<=elapsed){
        const ovaMvpPoseFrame_t *sample=ovaMvpRecord.haveFrame && ovaMvpRecord.samples*50<elapsed?&ovaMvpRecord.previousFrame:&frame;
        OVA_MvpEventHeld(&ovaMvpRecord.events,ovaMvpRecord.samples*50,ovaMvpRecord.haveFrame && ovaMvpRecord.samples*50<elapsed?ovaMvpRecord.previousFiring:ovaMvpRecord.firing);
        {int at=ovaMvpRecord.samples;int leg=sample==&ovaMvpRecord.previousFrame?ovaMvpRecord.previousLegAnimation:pi->legs.frameAnimationNumber;
        int upper=sample==&ovaMvpRecord.previousFrame?ovaMvpRecord.previousTorsoAnimation:(taunt?taunt:pi->torso.frameAnimationNumber);
        if(!OVA_MvpAnimationAllowed(leg,qtrue) || !OVA_MvpAnimationAllowed(upper,qfalse)){ovaMvpRecord.recording=qfalse;OVA_MvpStopLoop();Q_strncpyz(ovaMvpRecord.status,"Unsupported native animation; previous clip retained.",sizeof(ovaMvpRecord.status));return;}
        ovaMvpRecord.animations.index[2*at]=(unsigned char)leg;ovaMvpRecord.animations.index[2*at+1]=(unsigned char)upper;
        OVA_MvpPosePack(ovaMvpRecord.pose.frames[ovaMvpRecord.samples++],sample);
        }
    }
    ovaMvpRecord.previousLegAnimation=pi->legs.frameAnimationNumber;ovaMvpRecord.previousTorsoAnimation=taunt?taunt:pi->torso.frameAnimationNumber;
    ovaMvpRecord.previousFrame=frame;ovaMvpRecord.haveFrame=qtrue;ovaMvpRecord.previousFiring=ovaMvpRecord.firing;
    if(elapsed<OVA_MVP_RECORD_MS)OVA_MvpEventHeld(&ovaMvpRecord.events,elapsed,ovaMvpRecord.firing);
    if(pi->legsAnim!=ovaMvpRecord.observedLegs && (pi->legsAnim&~ANIM_TOGGLEBIT)==LEGS_JUMP)OVA_MvpLiveEvent(OVA_MVP_EVENT_JUMP,pi->currentWeapon);

    if(pi->currentWeapon!=ovaMvpRecord.observedWeapon)OVA_MvpLiveEvent(OVA_MVP_EVENT_SWITCH,pi->currentWeapon);
    ovaMvpRecord.observedLegs=pi->legsAnim;ovaMvpRecord.observedTorso=pi->torsoAnim;ovaMvpRecord.observedWeapon=pi->currentWeapon;
    anim=pi->legsAnim&~ANIM_TOGGLEBIT;
    if(!jump && (anim==LEGS_RUN || anim==LEGS_BACK || anim==LEGS_WALK || anim==LEGS_WALKCR) && pi->animations[anim].numFrames>0){
        phase=OVA_MVP_UI_MAX(0,legs-pi->animations[anim].firstFrame)*2/pi->animations[anim].numFrames;
        if(phase!=ovaMvpRecord.stepPhase){OVA_MvpLiveEvent(OVA_MVP_EVENT_STEP,pi->currentWeapon);ovaMvpRecord.stepPhase=phase;}
    }else ovaMvpRecord.stepPhase=-1;
}
static void OVA_MvpAxis(vec3_t axis[3],int ay,int by,int ap,int bp,float f){vec3_t a={0,0,0};a[YAW]=LerpAngle(ay*360.f/256,by*360.f/256,f);a[PITCH]=LerpAngle(ap*360.f/256,bp*360.f/256,f);AnglesToAxis(a,axis);}
qboolean UI_OVAMvpPlayback(playerInfo_t *pi,refEntity_t *legs,refEntity_t *torso,refEntity_t *head,float *jump,qboolean *lowerAllowed,int *renderTaunt,int *tauntPhase){
    int elapsed,index,taunt;float f;ovaMvpPoseFrame_t a,b;
    if(!UI_OVAMvpRecordPreview(pi) || !ovaMvpRecord.playing)return qfalse;
    elapsed=uis.realtime-ovaMvpRecord.playStart;if(elapsed<0)return qfalse;elapsed=OVA_MVP_UI_MIN(elapsed,OVA_MVP_RECORD_MS-1);index=elapsed/OVA_MVP_POSE_STEP;f=(elapsed%OVA_MVP_POSE_STEP)/(float)OVA_MVP_POSE_STEP;
    OVA_MvpPoseUnpack(&a,ovaMvpRecord.pose.frames[index]);OVA_MvpPoseUnpack(&b,ovaMvpRecord.pose.frames[OVA_MVP_UI_MIN(index+1,OVA_MVP_RECORD_SAMPLES-1)]);
    legs->oldframe=a.legsFrame;legs->frame=b.legsFrame;legs->backlerp=1-f;taunt=OVA_MvpTauntId(&ovaMvpRecord.existingAnimations,index);
    if(taunt) {
        int phase=a.torsoFrame*OVA_MVP_TAUNT_PHASE_STEP+elapsed%OVA_MVP_POSE_STEP;
        int weapon=ovaMvpRecord.existingAudio?ovaMvpRecord.preview.currentWeapon:a.weapon;
        if(phase>=OVA_MvpTauntDuration(taunt)) phase=OVA_MvpTauntDuration(taunt)-1;
        UI_ApplyTauntPreview(pi,torso,taunt,phase,weapon);
        *renderTaunt=taunt;*tauntPhase=phase;
    } else {
        torso->oldframe=a.torsoFrame;
        torso->frame=OVA_MvpTauntId(&ovaMvpRecord.existingAnimations,OVA_MVP_UI_MIN(index+1,OVA_MVP_RECORD_SAMPLES-1))?a.torsoFrame:b.torsoFrame;
        torso->backlerp=1-f;
    }
    OVA_MvpAxis(legs->axis,a.legsYaw,b.legsYaw,0,0,f);OVA_MvpAxis(torso->axis,a.torsoYaw,b.torsoYaw,a.torsoPitch,b.torsoPitch,f);OVA_MvpAxis(head->axis,a.headYaw,b.headYaw,a.headPitch,b.headPitch,f);
    *jump=a.jump+(b.jump-a.jump)*f;
    *lowerAllowed=OVA_MvpDanceLowerAllowed(&ovaMvpRecord.pose,&ovaMvpRecord.existingAnimations,&pi->animations[LEGS_IDLE],elapsed);
    return qtrue;
}
float UI_OVAMvpBarrelAngle(const playerInfo_t *pi){
    ovaMvpPoseFrame_t first;int elapsed;
    if(!UI_OVAMvpRecordPreview(pi) || (!ovaMvpRecord.recording && !ovaMvpRecord.playing))return 0;
    OVA_MvpPoseUnpack(&first,ovaMvpRecord.pose.frames[0]);elapsed=ovaMvpRecord.recording?OVA_MvpRecordElapsed():uis.realtime-ovaMvpRecord.playStart;
    return OVA_MvpBarrelAt(&ovaMvpRecord.events,elapsed,first.weapon,pi->currentWeapon);
}
static void OVA_MvpAudio(int elapsed,qboolean live){
    int old=ovaMvpRecord.audioLast,frame,event,when,weapon,first,loopWas=ovaMvpRecord.loopWeapon;qboolean playedStart=qfalse;unsigned int word;ovaMvpPoseFrame_t initial;
    if(elapsed<0){OVA_MvpStopLoop();return;}
    if(elapsed>=OVA_MVP_RECORD_MS){OVA_MvpStopLoop();ovaMvpRecord.audioLast=elapsed;return;}
    /* Key events arrive between UI refreshes and quantize to the same5ms phase.
     * Revisit the live100ms window with a fixed exact-once mask, not a timestamp
     * exclusion that can silently drop a newly entered mouse3 click. */
    if(live)old=OVA_MVP_UI_MAX(-1,elapsed-100);else{if(elapsed<old)old=elapsed-1;if(elapsed-old>100)old=elapsed-1;}
    OVA_MvpPoseUnpack(&initial,ovaMvpRecord.pose.frames[0]);weapon=live?ovaMvpRecord.preview.currentWeapon:OVA_MvpEventWeaponAt(&ovaMvpRecord.events,elapsed,initial.weapon);
    word=OVA_MvpEventWord(&ovaMvpRecord.events,elapsed/50);
    if(weapon>0 && weapon<=WP_PLASMAGUN && OVA_MvpEventFiringAt(&ovaMvpRecord.events,elapsed,weapon) && ovaMvpRecord.loop[weapon] && trap_Cvar_VariableValue("ova_mvpPreviewApi")>=1){
        trap_OVA_PreviewLoop(OVA_ActorSound(ovaMvpRecord.loop[weapon], OVA_ExplicitQLCharacter(ovaMvpRecord.model)));ovaMvpRecord.loopWeapon=weapon;
    }else OVA_MvpStopLoop();
    if(elapsed==ovaMvpRecord.audioLast && !live)return;
    first=OVA_MVP_UI_MAX(0,(old+1)/50);
    for(frame=first;frame<=elapsed/50;frame++)for(event=0;event<6;event++){
        sfxHandle_t sound=0;int channel=CHAN_BODY;when=OVA_MvpEventTime(&ovaMvpRecord.events,frame,event);
        if(when<0 || when<=old || when>elapsed || (live && (ovaMvpRecord.liveAudioPlayed[frame]&(1<<event))))continue;
        if(live)ovaMvpRecord.liveAudioPlayed[frame]|=1<<event;word=OVA_MvpEventWord(&ovaMvpRecord.events,frame);
        switch(event){
        case OVA_MVP_EVENT_FIRE:weapon=word>>28;channel=CHAN_WEAPON;
            if(weapon!=WP_LIGHTNING && weapon!=WP_GAUNTLET)sound=ovaMvpRecord.fire[weapon];
            else if(loopWas!=weapon && !playedStart){sound=ovaMvpRecord.fire[weapon];playedStart=qtrue;}break;
        case OVA_MVP_EVENT_JUMP:sound=ovaMvpRecord.jump;channel=CHAN_VOICE;break;
        case OVA_MVP_EVENT_TAUNT:sound=ovaMvpRecord.taunt;channel=CHAN_VOICE;break;
        case OVA_MVP_EVENT_STEP:sound=ovaMvpRecord.step[frame&3];break;
        case OVA_MVP_EVENT_SWITCH:if(!live)sound=ovaMvpRecord.change;break;
        case OVA_MVP_EVENT_USE:sound=ovaMvpRecord.use[(word>>24)&3];break;
        }
        sound=OVA_ActorSound(sound, OVA_ExplicitQLCharacter(ovaMvpRecord.model));
        if(sound)trap_S_StartLocalSound(sound,channel);
    }
    ovaMvpRecord.audioLast=elapsed;
}
static qboolean OVA_MvpNativeFrame(int frame,qboolean legs){int i;for(i=0;i<MAX_ANIMATIONS;i++){
    const animation_t *a=&ovaMvpRecord.preview.animations[i];qboolean lower=i<=BOTH_DEAD3 || (i>=LEGS_WALKCR && i<=LEGS_TURN);
    qboolean upper=i<=TORSO_STAND2;if((legs?lower:upper) && a->numFrames>0 && frame>=a->firstFrame && frame-a->firstFrame<a->numFrames)return qtrue;}return qfalse;}
static void OVA_MvpReadExisting(void){
    char file[4096],model[MAX_QPATH],*poses,*events;int length,pc,ec,layout;fileHandle_t handle;ovaMvpPose_t pose;ovaMvpEvents_t audio;ovaMvpAnimations_t animations;
    memset(&ovaMvpRecord.existingAnimations,0,sizeof(ovaMvpRecord.existingAnimations));
    ovaMvpRecord.existing=qfalse;ovaMvpRecord.existingAudio=qfalse;length=trap_FS_FOpenFile(OVA_MvpPoseFile(ovaMvpRecord.slot),&handle,FS_READ);if(!handle)return;
    if(length<1 || length>=sizeof(file)){trap_FS_FCloseFile(handle);Q_strncpyz(ovaMvpRecord.status,"Saved recording invalid; original file retained.",sizeof(ovaMvpRecord.status));return;}
    trap_FS_Read(file,length,handle);trap_FS_FCloseFile(handle);file[length]=0;if(strlen(file)!=length)return;
    if(!OVA_MvpRecordingParseAnimations(file,model,&poses,&events,&pc,&ec,&layout,&animations,ovaMvpRecord.existingSkin) || !OVA_MvpPoseDecode(&pose,poses) || (events && !OVA_MvpEventsDecode(&audio,events))){Q_strncpyz(ovaMvpRecord.status,"Saved recording invalid; original file retained.",sizeof(ovaMvpRecord.status));return;}
    ovaMvpRecord.existingAnimations=animations;ovaMvpRecord.existing=qtrue;ovaMvpRecord.existingLayout=layout;ovaMvpRecord.existingPose=pose;Q_strncpyz(ovaMvpRecord.existingModel,model,MAX_QPATH);
    if(events){ovaMvpRecord.existingEvents=audio;ovaMvpRecord.existingAudio=qtrue;}else memset(&ovaMvpRecord.existingEvents,0,sizeof(audio));
}
static void OVA_MvpSelectRecordingSlot(int slot){
    if(slot<0 || slot>=OVA_MVP_POSE_SLOTS || ovaMvpRecord.recording || ovaMvpRecord.countdownUntil)return;
    OVA_MvpStopLoop();UI_OVAMvpEndPreview();ovaMvpRecord.playing=qfalse;ovaMvpRecord.saved=qfalse;ovaMvpRecord.firing=qfalse;
    ovaMvpRecord.preview.muzzleFlashTime=0;ovaMvpRecord.slot=slot;OVA_MvpReadExisting();
    UI_PlayerInfo_SetInfo(&ovaMvpRecord.preview,LEGS_IDLE,TORSO_STAND,ovaMvpRecord.angles,ovaMvpRecord.angles,WP_NONE,qfalse);
    Com_sprintf(ovaMvpRecord.status,sizeof(ovaMvpRecord.status),"SLOT %i: %s",slot+1,ovaMvpRecord.existing?"Saved clip available.":"Ready to record.");
}
static void OVA_MvpRecordSave(void){
    char encoded[1201],events[601],file[4096],animationText[OVA_MVP_ANIMATION_TEXT+1];fileHandle_t handle;ovaMvpPose_t check;ovaMvpEvents_t checkEvents;int i;
    if(ovaMvpRecord.samples!=OVA_MVP_RECORD_SAMPLES){
        Q_strncpyz(ovaMvpRecord.status,"Incomplete native preview. Previous recording retained.",sizeof(ovaMvpRecord.status));
        return;
    }
    /* Keep the existing fixed-size file and wire format. Hold the last pose
     * in the unused tail, with no events after the new recording endpoint. */
    for(i=OVA_MVP_RECORD_SAMPLES;i<OVA_MVP_POSE_FRAMES;i++){
        memcpy(ovaMvpRecord.pose.frames[i],ovaMvpRecord.pose.frames[OVA_MVP_RECORD_SAMPLES-1],OVA_MVP_POSE_BYTES);
        ovaMvpRecord.animations.index[2*i]=ovaMvpRecord.animations.index[2*(OVA_MVP_RECORD_SAMPLES-1)];
        ovaMvpRecord.animations.index[2*i+1]=ovaMvpRecord.animations.index[2*(OVA_MVP_RECORD_SAMPLES-1)+1];
    }
    ovaMvpRecord.animations.valid=qtrue;if(!OVA_MvpAnimationsEncode(animationText,&ovaMvpRecord.animations))return;
    OVA_MvpPoseEncode(encoded,&ovaMvpRecord.pose);OVA_MvpEventsEncode(events,&ovaMvpRecord.events);
    if(!OVA_MvpPoseDecode(&check,encoded) || !OVA_MvpEventsDecode(&checkEvents,events))return;
    Com_sprintf(file,sizeof(file),"OVA_MVP_POSE_4 %s %s %i %i %i\n%s\n%s\n%s\n",ovaMvpRecord.model,ovaMvpRecord.skin,OVA_MvpPoseChecksum(encoded),OVA_MvpEventsChecksum(events),ovaMvpRecord.layout,encoded,events,animationText);
    trap_FS_FOpenFile(OVA_MvpPoseFile(ovaMvpRecord.slot),&handle,FS_WRITE);if(!handle){Q_strncpyz(ovaMvpRecord.status,"Could not save. Previous completed clip was not replaced.",sizeof(ovaMvpRecord.status));return;}
    trap_FS_Write(file,strlen(file),handle);trap_FS_FCloseFile(handle);ovaMvpRecord.saved=qtrue;
    ovaMvpRecord.existingAnimations=ovaMvpRecord.animations;ovaMvpRecord.existing=qtrue;ovaMvpRecord.existingAudio=qtrue;ovaMvpRecord.existingLayout=ovaMvpRecord.layout;ovaMvpRecord.existingPose=ovaMvpRecord.pose;ovaMvpRecord.existingEvents=ovaMvpRecord.events;Q_strncpyz(ovaMvpRecord.existingModel,ovaMvpRecord.model,MAX_QPATH);Q_strncpyz(ovaMvpRecord.existingSkin,ovaMvpRecord.skin,MAX_QPATH);
    {uiClientState_t state;trap_GetClientState(&state);if(state.connState==CA_ACTIVE)trap_Cmd_ExecuteText(EXEC_APPEND,"ova_mvp_reload\n");}
    Q_strncpyz(ovaMvpRecord.status,"Recording finished. Clip saved. SHOW EXISTING to review it.",sizeof(ovaMvpRecord.status));
}
/* Reset only the local preview animation phase at the recording boundary.
 * All media/weapon handles were primed before countdown; no new registrations. */
static void OVA_MvpRecordFirstPose(void){
    playerInfo_t *pi=&ovaMvpRecord.preview;lerpFrame_t *lerp;animation_t *anim;int part,index;
    UI_OVAMvpEndPreview();UI_OVAMvpExactWeapon(pi,ovaMvpRecord.weapon);
    pi->legsAnim=LEGS_IDLE;pi->torsoAnim=pi->currentWeapon==WP_NONE || pi->currentWeapon==WP_GAUNTLET?TORSO_STAND2:TORSO_STAND;
    pi->pendingLegsAnim=pi->pendingTorsoAnim=pi->legsAnimationTimer=pi->torsoAnimationTimer=0;
    pi->muzzleFlashTime=0;
    for(part=0;part<2;part++){
        lerp=part?&pi->torso:&pi->legs;index=part?pi->torsoAnim:pi->legsAnim;anim=&pi->animations[index];
        lerp->animationNumber=lerp->frameAnimationNumber=index;lerp->animation=anim;lerp->oldFrame=lerp->frame=anim->firstFrame;
        lerp->oldFrameTime=uis.realtime;lerp->frameTime=uis.realtime+(anim->frameLerp>0?anim->frameLerp:1);
        lerp->animationTime=lerp->frameTime;lerp->backlerp=0;
    }
    ovaMvpRecord.observedLegs=pi->legsAnim;ovaMvpRecord.observedTorso=pi->torsoAnim;ovaMvpRecord.observedWeapon=pi->currentWeapon;
    ovaMvpRecord.previousFiring=qfalse;ovaMvpRecord.stepPhase=-1;
}
static void OVA_MvpRecordWeaponKey(int key){
    int weapon=ovaMvpRecord.keyWeapon[key];if(!weapon)return;
    if(weapon==-1)weapon=ovaMvpRecord.weapon+1;else if(weapon==-2)weapon=ovaMvpRecord.weapon-1;
    if(weapon<1)weapon=WP_PLASMAGUN;if(weapon>WP_PLASMAGUN)weapon=1;
    ovaMvpRecord.weapon=weapon;
    if(ovaMvpRecord.countdownUntil)UI_OVAMvpExactWeapon(&ovaMvpRecord.preview,weapon);
}
static void OVA_MvpRecordBegin(void){
    OVA_MvpRecordFirstPose();
    ovaMvpRecord.countdownUntil=0;
    memset(ovaMvpRecord.liveAudioPlayed,0,sizeof(ovaMvpRecord.liveAudioPlayed));
    memset(&ovaMvpRecord.animations,0,sizeof(ovaMvpRecord.animations));
    memset(&ovaMvpRecord.pose,0,sizeof(ovaMvpRecord.pose));memset(&ovaMvpRecord.events,0,sizeof(ovaMvpRecord.events));memset(ovaMvpRecord.down,0,sizeof(ovaMvpRecord.down));
    ovaMvpRecord.samples=0;ovaMvpRecord.haveFrame=qfalse;ovaMvpRecord.saved=qfalse;ovaMvpRecord.playing=qfalse;ovaMvpRecord.recording=qtrue;ovaMvpRecord.firing=qfalse;ovaMvpRecord.start=uis.realtime;ovaMvpRecord.lastCapture=uis.realtime;ovaMvpRecord.nextFire=uis.realtime;
    ovaMvpRecord.preview.ovaTauntAnim=0;
}
static void OVA_MvpRecordNew(void){
    if(!OVA_MvpSetup(ovaMvpRecord.chosenModel,ovaPlayers.skin[0]))return;
    ovaMvpRecord.recording=ovaMvpRecord.playing=qfalse;ovaMvpRecord.countdownUntil=uis.realtime+2000;
    memset(ovaMvpRecord.down,0,sizeof(ovaMvpRecord.down));
    Q_strncpyz(ovaMvpRecord.status,"Get ready to record.",sizeof(ovaMvpRecord.status));
}
static void OVA_MvpShowExisting(void){
    int i;ovaMvpPoseFrame_t f;const animation_t *source;ovaMvpPose_t converted;
    const qboolean savedAppearance=ovaMvpRecord.existingSkin[0]!=0;
    ovaMvpRecord.playing=qfalse;if(!ovaMvpRecord.existing)return;
    if(!OVA_MvpSetup(savedAppearance?ovaMvpRecord.existingModel:ovaMvpRecord.chosenModel,
        savedAppearance?ovaMvpRecord.existingSkin:ovaPlayers.skin[0]))return;
    source=(!Q_stricmp(ovaMvpRecord.existingModel,ovaMvpRecord.model) && (!ovaMvpRecord.existingAudio || ovaMvpRecord.existingLayout==ovaMvpRecord.layout))?
        ovaMvpRecord.preview.animations:OVA_UIMvpSourceAnimations(ovaMvpRecord.existingModel,ovaMvpRecord.existingAudio?ovaMvpRecord.existingLayout:0);
    if(!source){Q_strncpyz(ovaMvpRecord.status,"Saved animation source unavailable; original file retained.",sizeof(ovaMvpRecord.status));return;}
    if(!OVA_MvpRetargetPose(&converted,&ovaMvpRecord.existingPose,source,ovaMvpRecord.preview.animations,&ovaMvpRecord.existingAnimations)){
        Q_strncpyz(ovaMvpRecord.status,"Saved animation cannot map to this model; original file retained.",sizeof(ovaMvpRecord.status));return;
    }
    for(i=0;i<100;i++){OVA_MvpPoseUnpack(&f,converted.frames[i]);if(!OVA_MvpNativeFrame(f.legsFrame,qtrue) || (!OVA_MvpTauntId(&ovaMvpRecord.existingAnimations,i) && !OVA_MvpNativeFrame(f.torsoFrame,qfalse)))return;}
    ovaMvpRecord.pose=converted;ovaMvpRecord.events=ovaMvpRecord.existingEvents;ovaMvpRecord.recording=qfalse;ovaMvpRecord.playing=qtrue;
    ovaMvpRecord.start=uis.realtime;ovaMvpRecord.playStart=uis.realtime+OVA_MVP_PLAYBACK_LEAD_MS;ovaMvpRecord.audioLast=-1;
    Q_strncpyz(ovaMvpRecord.status,ovaMvpRecord.existingAudio?"Playing saved clip.":"Legacy clip: no verified layout or audio. RECORD NEW to upgrade.",sizeof(ovaMvpRecord.status));
}
qboolean UI_OVAMvpRecordKey(int key,int down){
    if(uis.activemenu!=&ovaMvpRecord.menu)return qfalse;
    if(down && key==K_ESCAPE){ovaMvpRecord.recording=qfalse;ovaMvpRecord.playing=qfalse;ovaMvpRecord.countdownUntil=0;memset(ovaMvpRecord.down,0,sizeof(ovaMvpRecord.down));OVA_MvpStopLoop();UI_OVAMvpEndPreview();UI_PopMenu();return qtrue;}
    if(ovaMvpRecord.countdownUntil){
        if(key>=0 && key<256){
            if(down && !ovaMvpRecord.down[key])OVA_MvpRecordWeaponKey(key);
            ovaMvpRecord.down[key]=down?qtrue:qfalse;
        }
        return qtrue;
    }
    if(!ovaMvpRecord.recording)return qfalse;
    if(key>=0 && key<256){
        if(down && !ovaMvpRecord.down[key]){
            OVA_MvpRecordWeaponKey(key);
            if ((ovaMvpRecord.keyAction[key] & OVA_MVP_INPUT_JUMP) &&
                (ovaMvpRecord.preview.legsAnim & ~ANIM_TOGGLEBIT) != LEGS_JUMP &&
                (ovaMvpRecord.preview.legsAnim & ~ANIM_TOGGLEBIT) != LEGS_LAND) ovaMvpRecord.jumpPressed = qtrue;
            if((ovaMvpRecord.keyAction[key] & (OVA_MVP_INPUT_TAUNT | OVA_MVP_INPUT_OFFENSIVE)) &&
                !UI_TauntPreviewAnim(&ovaMvpRecord.preview) &&
                OVA_MvpRecordElapsed() + OVA_TAUNT_COOLDOWN <= OVA_MVP_RECORD_MS) {
                UI_StartTauntPreview(&ovaMvpRecord.preview,
                    (ovaMvpRecord.keyAction[key] & OVA_MVP_INPUT_OFFENSIVE) != 0);
                OVA_MvpLiveEvent(OVA_MVP_EVENT_TAUNT,ovaMvpRecord.preview.currentWeapon);
            }
            if(ovaMvpRecord.keyAction[key]&OVA_MVP_INPUT_USE)OVA_MvpLiveEvent(OVA_MVP_EVENT_USE,ovaMvpRecord.preview.currentWeapon);
        }
        ovaMvpRecord.down[key]=down?qtrue:qfalse;
    }return qtrue;
}
qboolean UI_OVAMvpRecordMouse(int dx,int dy){float s;if(uis.activemenu!=&ovaMvpRecord.menu || !ovaMvpRecord.recording)return qfalse;
    s=Com_Clamp(.01f,100,trap_Cvar_VariableValue("sensitivity"));ovaMvpRecord.angles[YAW]-=dx*s*trap_Cvar_VariableValue("m_yaw");ovaMvpRecord.angles[PITCH]=Com_Clamp(-70,70,ovaMvpRecord.angles[PITCH]+dy*s*trap_Cvar_VariableValue("m_pitch"));return qtrue;}
static sfxHandle_t OVA_MvpRecordMenuKey(int key){if(UI_OVAMvpRecordKey(key,qtrue))return menu_null_sound;return Menu_DefaultKey(&ovaMvpRecord.menu,key);}
static void OVA_MvpRecordTextAt(float x,int y,const char *text,float height,float maximum){float width=UI_OVASizedLabelWidth(text,height);if(width>maximum)width=maximum;if(width>0)UI_OVADrawSizedLabel(x-width*.5f,y,text,width,height,color_white);}
static void OVA_MvpRecordText(int y,const char *text,float height,float maximum){OVA_MvpRecordTextAt(320,y,text,height,maximum);}
static void OVA_MvpButtonDraw(void *ptr){menucommon_s *item=ptr;vec4_t plate={.149f,.149f,.161f,1},ink={.9f,.92f,.94f,1};float width;
    if(Menu_ItemAtCursor(&ovaMvpRecord.menu)==item){plate[0]=.298f;plate[1]=.0275f;plate[2]=.0824f;}
    if(item->flags&QMF_GRAYED){plate[0]=plate[1]=.1f;plate[2]=.12f;ink[3]=.4f;}
    UI_FillRect(item->left,item->top,item->right-item->left,item->bottom-item->top,plate);width=UI_OVASizedLabelWidth(item->name,13);if(width>300)width=300;UI_OVADrawSizedLabel(413-width*.5f,item->y,item->name,width,13,ink);
}
static void OVA_MvpButtonEvent(void *ptr,int event){int id=((menucommon_s*)ptr)->id;if(event!=QM_ACTIVATED || ovaMvpRecord.recording || ovaMvpRecord.countdownUntil)return;
    if(id>=4 && id<4+OVA_MVP_POSE_SLOTS){OVA_MvpSelectRecordingSlot(id-4);return;}
    if(id==1 && trap_Cvar_VariableValue("ova_mvpPreviewApi")<1) {
        Q_strncpyz(ovaMvpRecord.status,"Recording requires the updated OVA client.",sizeof(ovaMvpRecord.status));return;
    }
    if(id==1)OVA_MvpRecordNew();else if(id==2)OVA_MvpShowExisting();else{OVA_MvpStopLoop();UI_OVAMvpEndPreview();ovaMvpRecord.playing=qfalse;UI_PopMenu();}}
static void OVA_MvpSlotDraw(void *ptr){
    menucommon_s *item=ptr;int slot=item->id-4;float width;vec4_t plate={.149f,.149f,.161f,1},ink={.9f,.92f,.94f,1};
    if(slot<0 || slot>=OVA_MVP_POSE_SLOTS)return;
    if(slot==ovaMvpRecord.slot){plate[0]=.298f;plate[1]=.0275f;plate[2]=.0824f;}
    if(item->flags&QMF_GRAYED)ink[3]=.4f;
    UI_FillRect(item->left,item->top,item->right-item->left,item->bottom-item->top,plate);
    width=ovaMvpRecord.slotLabelWidth[slot];
    UI_OVADrawSizedLabel(item->x-width*.5f,item->y,item->name,width,11,ink);
}
static int OVA_MvpFireDelay(int weapon){switch(weapon){case WP_LIGHTNING:return 50;case WP_MACHINEGUN:case WP_PLASMAGUN:return 100;case WP_SHOTGUN:return 1000;case WP_GRENADE_LAUNCHER:case WP_ROCKET_LAUNCHER:return 800;case WP_RAILGUN:return RAIL_RELOAD_REGULAR;default:return 400;}}
static void OVA_MvpRecordDraw(void){
    vec3_t move;int i,buttons=0,legs,elapsed;vec4_t plate={.012f,.012f,.016f,.82f},wine={.298f,.0275f,.0824f,1};
    if(ovaMvpRecord.countdownUntil && uis.realtime>=ovaMvpRecord.countdownUntil)OVA_MvpRecordBegin();
    for(i=0;i<3;i++){ovaMvpRecord.buttons[i].generic.flags&=~QMF_GRAYED;if(ovaMvpRecord.recording || ovaMvpRecord.countdownUntil || (i==1&&!ovaMvpRecord.existing))ovaMvpRecord.buttons[i].generic.flags|=QMF_GRAYED;}
    for(i=0;i<OVA_MVP_POSE_SLOTS;i++){ovaMvpRecord.slotButtons[i].generic.flags&=~QMF_GRAYED;if(ovaMvpRecord.recording || ovaMvpRecord.countdownUntil)ovaMvpRecord.slotButtons[i].generic.flags|=QMF_GRAYED;}
    Menu_Draw(&ovaMvpRecord.menu);UI_OVAHeaderTitle("MVP SHOWCASE");UI_FillRect(53,106,196,286,plate);trap_Cvar_Update(&ovaMvpRecord.nameCvar);
    if(ovaMvpRecord.nameRevision!=ovaMvpRecord.nameCvar.modificationCount){
        OVA_TextClip(ovaMvpRecord.formattedName,sizeof(ovaMvpRecord.formattedName),ovaMvpRecord.nameCvar.string,OVA_NAME_VISIBLE_LIMIT,qfalse);
        ovaMvpRecord.nameRevision=ovaMvpRecord.nameCvar.modificationCount;
    }
    if(ovaMvpRecord.recording){
        for(i=0;i<256;i++)if(ovaMvpRecord.down[i])buttons|=ovaMvpRecord.keyAction[i];VectorCopy(ovaMvpRecord.angles,move);
        if(buttons&(OVA_MVP_INPUT_LEFT|OVA_MVP_INPUT_RIGHT))move[YAW]+=buttons&OVA_MVP_INPUT_LEFT?-45:45;
        legs=buttons&OVA_MVP_INPUT_DUCK?LEGS_IDLECR:buttons&15?LEGS_RUN:LEGS_IDLE;
        if((buttons&OVA_MVP_INPUT_DUCK)&&(buttons&15))legs=LEGS_WALKCR;else if(buttons&OVA_MVP_INPUT_BACK)legs=LEGS_BACK;if (ovaMvpRecord.jumpPressed) {
            legs = LEGS_JUMP;
            ovaMvpRecord.jumpPressed = qfalse;
        }
        UI_PlayerInfo_SetInfo(&ovaMvpRecord.preview,legs,TORSO_STAND,ovaMvpRecord.angles,move,ovaMvpRecord.weapon!=ovaMvpRecord.preview.lastWeapon && ovaMvpRecord.weapon!=ovaMvpRecord.preview.pendingWeapon?ovaMvpRecord.weapon:WP_NONE,qfalse);
        ovaMvpRecord.firing=(buttons&OVA_MVP_INPUT_ATTACK) && !UI_TauntPreviewAnim(&ovaMvpRecord.preview) && ovaMvpRecord.preview.pendingWeapon==-1 && ovaMvpRecord.preview.currentWeapon==ovaMvpRecord.weapon;
        if(ovaMvpRecord.firing && uis.realtime>=ovaMvpRecord.nextFire && OVA_MvpRecordElapsed()<OVA_MVP_RECORD_MS){UI_OVAMvpFire(&ovaMvpRecord.preview);OVA_MvpLiveEvent(OVA_MVP_EVENT_FIRE,ovaMvpRecord.preview.currentWeapon);ovaMvpRecord.nextFire=uis.realtime+OVA_MvpFireDelay(ovaMvpRecord.preview.currentWeapon);}
    }else if(ovaMvpRecord.playing){
        int time=uis.realtime-ovaMvpRecord.playStart;ovaMvpPoseFrame_t first,f;int weapon=WP_MACHINEGUN,flash=-1;
        if(time>=0 && time<OVA_MVP_RECORD_MS){int at=time/OVA_MVP_POSE_STEP;OVA_MvpPoseUnpack(&first,ovaMvpRecord.pose.frames[0]);OVA_MvpPoseUnpack(&f,ovaMvpRecord.pose.frames[at]);weapon=ovaMvpRecord.existingAudio?OVA_MvpEventWeaponAt(&ovaMvpRecord.events,time,first.weapon):f.weapon;
            if(ovaMvpRecord.existingAudio){int j;for(j=OVA_MVP_UI_MAX(0,at-1);j<=at;j++){int t=OVA_MvpEventTime(&ovaMvpRecord.events,j,OVA_MVP_EVENT_FIRE);if(t>=0 && t<=time && time-t<50 && (OVA_MvpEventWord(&ovaMvpRecord.events,j)>>28)==weapon)flash=time-t;}}
        }
        UI_OVAMvpExactWeapon(&ovaMvpRecord.preview,weapon);ovaMvpRecord.preview.muzzleFlashTime=flash>=0?uis.realtime+(50-flash):0;
    }
    UI_DrawPlayer(55,108,192,260,&ovaMvpRecord.preview,uis.realtime);
    if(ovaMvpRecord.recording || ovaMvpRecord.playing)OVA_MvpAudio(ovaMvpRecord.recording?OVA_MvpRecordElapsed():uis.realtime-ovaMvpRecord.playStart,ovaMvpRecord.recording);
    if(ovaMvpRecord.countdownUntil) {
        char count[4];Com_sprintf(count,sizeof(count),"%i",(ovaMvpRecord.countdownUntil-uis.realtime+999)/1000);
        OVA_MvpRecordTextAt(140,205,count,36,100);
    }
    elapsed=OVA_MvpRecordElapsed();if(ovaMvpRecord.recording && elapsed>=OVA_MVP_RECORD_MS){ovaMvpRecord.recording=qfalse;OVA_MvpStopLoop();OVA_MvpRecordSave();ovaMvpRecord.preview.muzzleFlashTime=0;UI_OVAMvpEndPreview();UI_PlayerInfo_SetInfo(&ovaMvpRecord.preview,LEGS_IDLE,TORSO_STAND,ovaMvpRecord.angles,ovaMvpRecord.angles,WP_NONE,qfalse);}
    if(ovaMvpRecord.playing && uis.realtime-ovaMvpRecord.playStart>=OVA_MVP_RECORD_MS) {
        ovaMvpRecord.playing=qfalse;OVA_MvpStopLoop();ovaMvpRecord.preview.muzzleFlashTime=0;UI_OVAMvpEndPreview();
        UI_PlayerInfo_SetInfo(&ovaMvpRecord.preview,LEGS_IDLE,TORSO_STAND,ovaMvpRecord.angles,ovaMvpRecord.angles,WP_NONE,qfalse);
        Q_strncpyz(ovaMvpRecord.status,"Playback finished.",sizeof(ovaMvpRecord.status));
    }
    UI_FillRect(61,366,180,22,wine);
    UI_OVADrawNameLine(ovaMvpRecord.nameFont,ovaMvpRecord.formattedName,65,367,172,9,20,qtrue,qtrue);
    for(i=0;i<3;i++){ovaMvpRecord.buttons[i].generic.flags&=~QMF_GRAYED;if(ovaMvpRecord.recording || ovaMvpRecord.countdownUntil || (i==1&&!ovaMvpRecord.existing))ovaMvpRecord.buttons[i].generic.flags|=QMF_GRAYED;}
    for(i=0;i<OVA_MVP_POSE_SLOTS;i++){ovaMvpRecord.slotButtons[i].generic.flags&=~QMF_GRAYED;if(ovaMvpRecord.recording || ovaMvpRecord.countdownUntil)ovaMvpRecord.slotButtons[i].generic.flags|=QMF_GRAYED;}
    UI_FillRect(53,391,534,24,wine);
    OVA_MvpRecordText(397,ovaMvpRecord.recording?va("RECORDING %.1f / %.1f",elapsed*.001f,OVA_MVP_RECORD_MS*.001f):ovaMvpRecord.status,13,518);
}
static void OVA_MvpRecordStart(void){
    static const char *commands[]={"+forward","+back","+moveleft","+moveright","+moveup","+movedown","+attack","+gesture","+button2"};
    static const char *buttons[]={"RECORD NEW","SHOW EXISTING","BACK"};int i,j,selected;char binding[160],*end;
    if(!ovaPlayers.count)return;
    OVA_RefreshOwnPlayerSelection();
    selected=ovaPlayers.choice[0].curvalue;if(selected<0 || selected>=ovaPlayers.count)return;
    memset(&ovaMvpRecord,0,sizeof(ovaMvpRecord));Q_strncpyz(ovaMvpRecord.chosenModel,ovaPlayers.model[selected],MAX_QPATH);if(!OVA_MvpSetup(ovaMvpRecord.chosenModel,ovaPlayers.skin[0]))return;
    ovaMvpRecord.nameFont=UI_OVANameFont();
    trap_Cvar_Register(&ovaMvpRecord.nameCvar,"name","UnnamedPlayer",CVAR_USERINFO|CVAR_ARCHIVE);
    ovaMvpRecord.nameRevision=-1;
    Q_strncpyz(ovaMvpRecord.status,"Ready to record.",sizeof(ovaMvpRecord.status));OVA_MvpReadExisting();
    for(i=0;i<256;i++){
        trap_Key_GetBindingBuf(i,binding,sizeof(binding));for(end=binding;*end;end++)if(*end==';'||*end=='\r'||*end=='\n'){*end=0;break;}
        for(j=0;j<9;j++)if(!Q_stricmp(binding,commands[j]))ovaMvpRecord.keyAction[i]=1<<j;
        if(!Q_stricmp(binding,"+button3")||!Q_stricmp(binding,"taunt"))ovaMvpRecord.keyAction[i]=OVA_MVP_INPUT_TAUNT;
        if(!Q_stricmp(binding,"taunt2"))ovaMvpRecord.keyAction[i]=OVA_MVP_INPUT_OFFENSIVE;
        if(!Q_stricmp(binding,"+useitem")||!Q_stricmp(binding,"useitem"))ovaMvpRecord.keyAction[i]=OVA_MVP_INPUT_USE;
        if(!Q_stricmp(binding,"weapnext"))ovaMvpRecord.keyWeapon[i]=-1;if(!Q_stricmp(binding,"weapprev"))ovaMvpRecord.keyWeapon[i]=-2;
        if(!Q_stricmpn(binding,"weapon ",7)){j=atoi(binding+7);if(j>0&&j<=WP_PLASMAGUN)ovaMvpRecord.keyWeapon[i]=j;}
    }
    ovaMvpRecord.menu.fullscreen=qtrue;ovaMvpRecord.menu.wrapAround=qtrue;ovaMvpRecord.menu.draw=OVA_MvpRecordDraw;ovaMvpRecord.menu.key=OVA_MvpRecordMenuKey;ovaMvpRecord.start=uis.realtime;
    for(i=0;i<3;i++){menucommon_s *item=&ovaMvpRecord.buttons[i].generic;item->type=MTYPE_ACTION;item->name=buttons[i];item->id=i+1;item->x=413;item->y=150+i*48;item->flags=QMF_PULSEIFFOCUS;item->callback=OVA_MvpButtonEvent;item->ownerdraw=OVA_MvpButtonDraw;Menu_AddItem(&ovaMvpRecord.menu,item);item->left=255;item->right=571;item->top=item->y-5;item->bottom=item->y+25;}
    {
        static const char *slots[OVA_MVP_POSE_SLOTS]={"SLOT 1","SLOT 2","SLOT 3"};
        for(i=0;i<OVA_MVP_POSE_SLOTS;i++){
            menucommon_s *item=&ovaMvpRecord.slotButtons[i].generic;
            item->type=MTYPE_ACTION;item->name=slots[i];item->id=4+i;item->x=303+i*110;item->y=110;
            item->flags=QMF_PULSEIFFOCUS;item->callback=OVA_MvpButtonEvent;item->ownerdraw=OVA_MvpSlotDraw;
            ovaMvpRecord.slotLabelWidth[i]=UI_OVASizedLabelWidth(slots[i],11);
            Menu_AddItem(&ovaMvpRecord.menu,item);item->left=255+i*110;item->right=item->left+96;item->top=105;item->bottom=133;
        }
    }
    if(!ovaMvpRecord.existing)ovaMvpRecord.buttons[1].generic.flags|=QMF_GRAYED;
    UI_PushMenu(&ovaMvpRecord.menu);
}

#undef OVA_MVP_UI_MIN
#undef OVA_MVP_UI_MAX
