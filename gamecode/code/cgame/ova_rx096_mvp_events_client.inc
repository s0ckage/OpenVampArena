#include "ova_rx096_mvp_events.h"
#include "ova_rx096_mvp_record_file.h"
static void OVA_ValidatePendingMvpPoses(void);
static struct {int epoch,owner,poseChecksum,checksum,layout;char model[MAX_QPATH];ovaMvpEvents_t clip;ovaMvpAnimations_t animations;qboolean valid;} ovaMvpReadyEvents[2];
static void OVA_MvpEventsCommand(void) {
    int kind,epoch,id,poseChecksum,checksum,layout,expected,owner;char model[MAX_QPATH],text[602];ovaMvpEvents_t decoded;ovaMvpAnimations_t animations;char animationText[OVA_MVP_ANIMATION_TEXT+2];
    if(cgs.gametype!=GT_ELIMINATION || (trap_Argc()!=9 && trap_Argc()!=10) ||
       !OVA_MvpPoseInteger(CG_Argv(1),&kind) || kind>1 || !OVA_MvpPoseInteger(CG_Argv(2),&epoch) || !epoch ||
       !OVA_MvpPoseInteger(CG_Argv(3),&id) || id>=MAX_CLIENTS || !OVA_MvpPoseInteger(CG_Argv(4),&poseChecksum) || !OVA_MvpPoseInteger(CG_Argv(5),&checksum) || !OVA_MvpPoseInteger(CG_Argv(7),&layout))return;
    expected=kind?cgs.ovaMatchMvpStart:cgs.ovaMvpRound;owner=kind?cgs.ovaMatchMvpClient:cgs.ovaMvpClients[0]<MAX_CLIENTS?cgs.ovaMvpClients[0]:cgs.ovaMvpClients[1];
    if(epoch!=expected || id!=owner || (ovaMvpReadyEvents[kind].valid && ovaMvpReadyEvents[kind].epoch==epoch))return;
    Q_strncpyz(model,CG_Argv(6),sizeof(model));Q_strncpyz(text,CG_Argv(8),sizeof(text));
    if(!OVA_MvpPoseModel(model) || strlen(text)!=600 || OVA_MvpEventsChecksum(text)!=checksum || !OVA_MvpEventsDecode(&decoded,text))return;
    memset(&animations,0,sizeof(animations));if(trap_Argc()==10){Q_strncpyz(animationText,CG_Argv(9),sizeof(animationText));if(!OVA_MvpAnimationsDecode(&animations,animationText))return;}
    ovaMvpReadyEvents[kind].animations=animations;
    ovaMvpReadyEvents[kind].epoch=epoch;ovaMvpReadyEvents[kind].owner=id;ovaMvpReadyEvents[kind].poseChecksum=poseChecksum;ovaMvpReadyEvents[kind].layout=layout;ovaMvpReadyEvents[kind].checksum=checksum;
    Q_strncpyz(ovaMvpReadyEvents[kind].model,model,MAX_QPATH);ovaMvpReadyEvents[kind].clip=decoded;ovaMvpReadyEvents[kind].valid=qtrue;OVA_ValidatePendingMvpPoses();
}
const struct ovaMvpEvents_s *CG_OVAMvpEventsForPlayer(int id,int start,const char *model) {
    int kind;for(kind=0;kind<2;kind++){
        ovaMvpPoseTransfer_t *pose=&ovaMvpPoseReady[kind];int clock=kind?cgs.ovaRankSequenceStart:cgs.ovaMvpEnd-OVA_ROUND_MVP_MS;
        int epoch=kind?cgs.ovaMatchMvpStart:cgs.ovaMvpRound;
        if(ovaMvpPoseV2Ready[kind] && pose->mask==3 && pose->owner==id && pose->epoch==epoch && clock==start && !Q_stricmp(model,ovaMvpPresentationModel[kind]) && ovaMvpPresentationLayout[kind]==CG_OVAMvpLayoutSignature(id) &&
           ovaMvpReadyEvents[kind].valid && ovaMvpReadyEvents[kind].epoch==epoch && ovaMvpReadyEvents[kind].owner==id &&
           ovaMvpReadyEvents[kind].poseChecksum==pose->checksum && !strcmp(ovaMvpReadyEvents[kind].model,pose->model))return &ovaMvpReadyEvents[kind].clip;
    }return NULL;
}
