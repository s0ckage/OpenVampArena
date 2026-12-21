/* Cosmetic clip transport on join/save and existing MVP announcements only.
 * Local file is validated data, never exec'd. No gameplay/statistic authority. */
#include "ova_beta090_mvp_pose.h"
#include "ova_0976_mvp_retarget.h"
static ovaMvpPoseTransfer_t ovaMvpPoseStage[2],ovaMvpPoseReady[2];
static ovaMvpPose_t ovaMvpPoseClip[2];
static qboolean ovaMvpPoseReload;
static char ovaMvpPresentationModel[2][MAX_QPATH];static int ovaMvpPresentationLayout[2];
typedef struct {int count;char command[3][1024];} ovaMvpUpload_t;
static ovaMvpUpload_t ovaMvpUpload[OVA_MVP_POSE_SLOTS],ovaMvpUploadSent[OVA_MVP_POSE_SLOTS];
static int ovaMvpUploadMask,ovaMvpUploadAt,ovaMvpUploadSnap;
static qboolean ovaMvpPosePending[2];
static qboolean ovaMvpPoseV2Stage[2],ovaMvpPoseV2Ready[2];
#include "ova_rx096_mvp_events_client.inc"
typedef struct {char model[MAX_QPATH],mode[16];int layout;qboolean used,valid;animation_t animations[MAX_ANIMATIONS];} ovaCGMvpSource_t;
static ovaCGMvpSource_t ovaCGMvpSources[32];static int ovaCGMvpSourceNext;
static const animation_t *OVA_CGMvpSourceAnimations(const char *model,int layout){
    char mode[16],filename[MAX_QPATH*2];int i;ovaCGMvpSource_t *entry;qboolean ok;
    if(!OVA_MvpPoseModel(model))return NULL;
    trap_Cvar_VariableStringBuffer("ova_assetMode",mode,sizeof(mode));
    for(i=0;i<32;i++)if(ovaCGMvpSources[i].used && ovaCGMvpSources[i].layout==layout &&
       !strcmp(ovaCGMvpSources[i].model,model) && !strcmp(ovaCGMvpSources[i].mode,mode))return ovaCGMvpSources[i].valid?ovaCGMvpSources[i].animations:NULL;
    entry=&ovaCGMvpSources[ovaCGMvpSourceNext++%32];memset(entry,0,sizeof(*entry));entry->used=qtrue;entry->layout=layout;
    Q_strncpyz(entry->model,model,sizeof(entry->model));Q_strncpyz(entry->mode,mode,sizeof(entry->mode));
    Com_sprintf(filename,sizeof(filename),"models/players/%s/animation.cfg",model);
    {clientInfo_t parsed;memset(&parsed,0,sizeof(parsed));
        ok=CG_ParseAnimationFile(filename,&parsed);if(!ok){Com_sprintf(filename,sizeof(filename),"models/players/characters/%s/animation.cfg",model);ok=CG_ParseAnimationFile(filename,&parsed);}
        if(ok)memcpy(entry->animations,parsed.animations,sizeof(entry->animations));}
    entry->valid=ok && (!layout || OVA_MvpLayoutSignature(entry->animations)==layout);
    return entry->valid?entry->animations:NULL;
}

static qboolean OVA_MvpPoseNativeFrame(const clientInfo_t *ci,int frame,qboolean legs) {
    int i;
    for(i=0;i<MAX_TOTALANIMATIONS;i++) {
        const animation_t *anim=&ci->animations[i];
        qboolean lower=i<=BOTH_DEAD3 || (i>=LEGS_WALKCR && i<=LEGS_TURN) || i==LEGS_BACKCR || i==LEGS_BACKWALK;
        qboolean upper=i<=TORSO_STAND2 || (i>=TORSO_GETFLAG && i<=TORSO_NEGATIVE);
        if(!(legs?lower:upper) || anim->numFrames<1 || anim->firstFrame<0)continue;
        if(frame>=anim->firstFrame && frame-anim->firstFrame<anim->numFrames)return qtrue;
    }
    return qfalse;
}
static qboolean OVA_MvpPoseNativeClip(const ovaMvpPose_t *pose,int id,const char *model,const ovaMvpAnimations_t *ids) {
    clientInfo_t *ci=CG_OVAMvpAppearance(id);int i;
    if(!ci || !ci->infoValid || ci->deferred || Q_stricmp(ci->modelName,model))return qfalse;
    for(i=0;i<OVA_MVP_POSE_FRAMES;i++) {
        ovaMvpPoseFrame_t frame;OVA_MvpPoseUnpack(&frame,pose->frames[i]);
        if(!OVA_MvpPoseNativeFrame(ci,frame.legsFrame,qtrue) ||
           (!OVA_MvpTauntId(ids,i) && !OVA_MvpPoseNativeFrame(ci,frame.torsoFrame,qfalse)))return qfalse;
    }
    return qtrue;
}
/* Server commands can precede client model registration. Keep a fully
 * validated data packet pending until its selected native model is available;
 * never accept unchecked MD3 frames, re-read the file or retransmit per frame. */
static void OVA_ValidatePendingMvpPoses(void) {
    int kind;
    for(kind=0;kind<2;kind++)if(ovaMvpPosePending[kind]){
        ovaMvpPoseTransfer_t *stage=&ovaMvpPoseStage[kind];clientInfo_t *ci;const animation_t *source;ovaMvpPose_t original,converted;
        int expected=kind?cgs.ovaMatchMvpStart:cgs.ovaMvpRound;
        if(stage->epoch!=expected){ovaMvpPosePending[kind]=qfalse;continue;}
        ci=CG_OVAMvpAppearance(stage->owner);if(!ci || !ci->infoValid || ci->deferred)continue;
        if(ovaMvpPoseV2Stage[kind] && (!ovaMvpReadyEvents[kind].valid || ovaMvpReadyEvents[kind].epoch!=stage->epoch || ovaMvpReadyEvents[kind].owner!=stage->owner || ovaMvpReadyEvents[kind].poseChecksum!=stage->checksum || strcmp(ovaMvpReadyEvents[kind].model,stage->model)))continue;
        ovaMvpPosePending[kind]=qfalse;
        source=(!Q_stricmp(ci->modelName,stage->model) && (!ovaMvpPoseV2Stage[kind] || ovaMvpReadyEvents[kind].layout==CG_OVAMvpLayoutSignature(stage->owner)))?
            ci->animations:OVA_CGMvpSourceAnimations(stage->model,ovaMvpPoseV2Stage[kind]?ovaMvpReadyEvents[kind].layout:0);
        if(source && OVA_MvpPoseDecode(&original,stage->text) && OVA_MvpRetargetPose(&converted,&original,source,ci->animations,ovaMvpPoseV2Stage[kind]?&ovaMvpReadyEvents[kind].animations:NULL) && OVA_MvpPoseNativeClip(&converted,stage->owner,ci->modelName,ovaMvpPoseV2Stage[kind]?&ovaMvpReadyEvents[kind].animations:NULL)){
            ovaMvpPoseClip[kind]=converted;ovaMvpPoseReady[kind]=*stage;ovaMvpPoseV2Ready[kind]=ovaMvpPoseV2Stage[kind];
            Q_strncpyz(ovaMvpPresentationModel[kind],ci->modelName,MAX_QPATH);ovaMvpPresentationLayout[kind]=CG_OVAMvpLayoutSignature(stage->owner);
        }
    }
}
void CG_OVAMvpPoseAppearanceChanged(int id){
    int kind;for(kind=0;kind<2;kind++)if(ovaMvpPoseStage[kind].mask==3 && ovaMvpPoseStage[kind].owner==id){
        ovaMvpPoseReady[kind].mask=0;ovaMvpPosePending[kind]=qtrue;
    }
    OVA_ValidatePendingMvpPoses();
}
void CG_OVAMvpPoseReload(void) {ovaMvpPoseReload=qtrue;}
void CG_OVAMvpPoseReset(void) {
    memset(ovaMvpPresentationModel,0,sizeof(ovaMvpPresentationModel));memset(ovaMvpPresentationLayout,0,sizeof(ovaMvpPresentationLayout));
    memset(ovaCGMvpSources,0,sizeof(ovaCGMvpSources));ovaCGMvpSourceNext=0;
    memset(ovaMvpUpload,0,sizeof(ovaMvpUpload));memset(ovaMvpUploadSent,0,sizeof(ovaMvpUploadSent));
    ovaMvpUploadMask=ovaMvpUploadAt=ovaMvpUploadSnap=0;
    memset(ovaMvpPoseV2Stage,0,sizeof(ovaMvpPoseV2Stage));memset(ovaMvpPoseV2Ready,0,sizeof(ovaMvpPoseV2Ready));
    memset(ovaMvpReadyEvents,0,sizeof(ovaMvpReadyEvents));
    memset(ovaMvpPoseStage,0,sizeof(ovaMvpPoseStage));memset(ovaMvpPoseReady,0,sizeof(ovaMvpPoseReady));
    memset(ovaMvpPoseClip,0,sizeof(ovaMvpPoseClip));memset(ovaMvpPosePending,0,sizeof(ovaMvpPosePending));ovaMvpPoseReload=qtrue;
}
static void OVA_MvpPrepareUploads(void){
    char file[4096],model[MAX_QPATH],*text,*events,chunk[OVA_MVP_POSE_PART+1],tokens[3][201];
    ovaMvpAnimations_t animations;char animationText[OVA_MVP_ANIMATION_TEXT+1];
    int slot,length,checksum,eventChecksum,layout,part,i,limit;fileHandle_t handle;ovaMvpUpload_t *upload;
    ovaMvpUploadMask=0;limit=cgs.gametype==GT_ELIMINATION?OVA_MVP_POSE_SLOTS:1;
    for(slot=0;slot<limit;slot++){
        upload=&ovaMvpUpload[slot];memset(upload,0,sizeof(*upload));handle=0;
        length=trap_FS_FOpenFile(OVA_MvpPoseFile(slot),&handle,FS_READ);if(!handle)continue;
        if(length<=OVA_MVP_POSE_TEXT || length>=sizeof(file)){trap_FS_FCloseFile(handle);continue;}
        trap_FS_Read(file,length,handle);trap_FS_FCloseFile(handle);file[length]=0;if(strlen(file)!=length)continue;
        if(!OVA_MvpRecordingParseAnimations(file,model,&text,&events,&checksum,&eventChecksum,&layout,&animations,NULL))continue;
        for(part=0;part<2;part++){
            memcpy(chunk,text+part*OVA_MVP_POSE_PART,OVA_MVP_POSE_PART);chunk[OVA_MVP_POSE_PART]=0;
            for(i=0;i<3;i++){memcpy(tokens[i],chunk+i*200,200);tokens[i][200]=0;}
            Com_sprintf(upload->command[part],1024,"%s %i %i %s %s %s %s",events?"ova_mvpclip2":"ova_mvpclip",checksum,2*slot+part,model,tokens[0],tokens[1],tokens[2]);
        }
        upload->count=2;
        if(events){
            for(i=0;i<3;i++){memcpy(tokens[i],events+i*200,200);tokens[i][200]=0;}
            animationText[0]=0;if(animations.valid && !OVA_MvpAnimationsEncode(animationText,&animations))continue;
            Com_sprintf(upload->command[2],1024,"ova_mvpsound %i %i %s %i %s %s %s%s%s",checksum,eventChecksum,model,layout,tokens[0],tokens[1],tokens[2],animationText[0]?" ":"",animationText);upload->count=3;
        }
        /* Exact prepared bytes, not only a collision-prone content hash. */
        if(upload->count!=ovaMvpUploadSent[slot].count)ovaMvpUploadMask|=1<<slot;
        for(i=0;i<upload->count;i++)if(strcmp(upload->command[i],ovaMvpUploadSent[slot].command[i]))ovaMvpUploadMask|=1<<slot;
    }
}
void CG_OVAMvpPoseTick(void) {
    int slot,i,snap;
    OVA_ValidatePendingMvpPoses();
    if(!cg.snap || cg.snap->snapFlags&SNAPFLAG_NOT_ACTIVE)return;
    if(ovaMvpPoseReload){ovaMvpPoseReload=qfalse;OVA_MvpPrepareUploads();}
    if(!ovaMvpUploadMask)return;
    snap=cg.snap->serverTime;
    /* Rebase cosmetic pending work after a snapshot gap: never catch up several
     * uploads into the preserved server5s budget after a network interruption. */
    if(ovaMvpUploadSnap && (snap<ovaMvpUploadSnap || snap-ovaMvpUploadSnap>1000))ovaMvpUploadAt=cg.time+5500;
    ovaMvpUploadSnap=snap;
    if(cg.time<ovaMvpUploadAt)return;
    for(slot=0;slot<OVA_MVP_POSE_SLOTS;slot++)if(ovaMvpUploadMask&(1<<slot))break;
    if(slot>=OVA_MVP_POSE_SLOTS)return;
    /* Additional slots wait for lobby, preround, intermission, MVP or spectator
     * state. Keep the original slot0 behavior; no new active-combat batch. */
    if(slot>0 && cgs.gametype==GT_ELIMINATION && cg.warmup==0 && cgs.roundStartTime>0 &&
       cg.time>=cgs.roundStartTime && cg.time>=cgs.ovaMvpEnd && cg.snap->ps.pm_type!=PM_INTERMISSION &&
       cg.snap->ps.persistant[PERS_TEAM]!=TEAM_SPECTATOR)return;
    for(i=0;i<ovaMvpUpload[slot].count;i++)trap_SendClientCommand(ovaMvpUpload[slot].command[i]);
    ovaMvpUploadSent[slot]=ovaMvpUpload[slot];ovaMvpUploadMask&=~(1<<slot);ovaMvpUploadAt=cg.time+5500;
}
static void OVA_MvpPoseCommand(void) {
    int kind,epoch,id,checksum,part,expected,owner;char model[MAX_QPATH],chunk[OVA_MVP_POSE_PART+2];ovaMvpPose_t decoded;
    if(!strcmp(CG_Argv(0),"ova_mvpsound")){OVA_MvpEventsCommand();return;}
    if(cgs.gametype!=GT_ELIMINATION || trap_Argc()!=8 ||
       !OVA_MvpPoseInteger(CG_Argv(1),&kind) || kind>1 ||
       !OVA_MvpPoseInteger(CG_Argv(2),&epoch) || !epoch ||
       !OVA_MvpPoseInteger(CG_Argv(3),&id) || id>=MAX_CLIENTS ||
       !OVA_MvpPoseInteger(CG_Argv(4),&checksum) ||
       !OVA_MvpPoseInteger(CG_Argv(6),&part) || part>1)return;
    expected=kind?cgs.ovaMatchMvpStart:cgs.ovaMvpRound;
    owner=kind?cgs.ovaMatchMvpClient:
        cgs.ovaMvpClients[0]<MAX_CLIENTS?cgs.ovaMvpClients[0]:cgs.ovaMvpClients[1];
    if(epoch!=expected || id!=owner || (ovaMvpPoseReady[kind].epoch==epoch && ovaMvpPoseReady[kind].mask==3))return;
    Q_strncpyz(model,CG_Argv(5),sizeof(model));Q_strncpyz(chunk,CG_Argv(7),sizeof(chunk));
    {qboolean v2=!strcmp(CG_Argv(0),"ova_mvppose2");
     if(ovaMvpPoseStage[kind].mask && ovaMvpPoseStage[kind].epoch==epoch && ovaMvpPoseStage[kind].checksum==checksum && ovaMvpPoseV2Stage[kind]!=v2)return;
     ovaMvpPoseV2Stage[kind]=v2;}
    if(OVA_MvpPoseStage(&ovaMvpPoseStage[kind],epoch,id,checksum,model,part,chunk,&decoded)) {
        ovaMvpPoseClip[kind]=decoded;ovaMvpPosePending[kind]=qtrue;
        OVA_ValidatePendingMvpPoses();
    }
}
const struct ovaMvpPose_s *CG_OVAMvpPoseForPlayer(int id,int start,const char *model,const ovaMvpAnimations_t **ids) {
    int kind;
    *ids=NULL;
    for(kind=0;kind<2;kind++) {
        int epoch=kind?cgs.ovaMatchMvpStart:cgs.ovaMvpRound;
        int clock=kind?cgs.ovaRankSequenceStart:cgs.ovaMvpEnd-OVA_ROUND_MVP_MS;
        ovaMvpPoseTransfer_t *pose=&ovaMvpPoseReady[kind];
        if(pose->mask==3 && pose->owner==id && pose->epoch==epoch && start==clock &&
           !Q_stricmp(model,ovaMvpPresentationModel[kind]) && ovaMvpPresentationLayout[kind]==CG_OVAMvpLayoutSignature(id)) {
            if(ovaMvpPoseV2Ready[kind])*ids=&ovaMvpReadyEvents[kind].animations;
            return &ovaMvpPoseClip[kind];
        }
    }
    return NULL;
}
