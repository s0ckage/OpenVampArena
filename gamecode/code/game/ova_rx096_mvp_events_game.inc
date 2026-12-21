#include "ova_rx096_mvp_events.h"
/* One optional bounded companion per accepted pose. Ordered reliable upload:
 * pose part0/1, then event packet keyed to that exact model/checksum. */
typedef struct {int checksum,poseChecksum,layout,attemptAt,attempts;char model[MAX_QPATH],text[601],animations[OVA_MVP_ANIMATION_TEXT+1];qboolean valid,attempted;} ovaMvpPlayerEvent_t;
static ovaMvpPlayerEvent_t ovaMvpPlayerEvents[MAX_CLIENTS];
static char ovaMvpFrozenEvents[2][1024];
static qboolean OVA_MvpEventsClientCommand(gentity_t *ent,const char *cmd) {
    int id,poseChecksum,checksum,layout,i;char number[32],model[MAX_QPATH],text[601],token[202];ovaMvpEvents_t decoded;ovaMvpAnimations_t animations;char animationText[OVA_MVP_ANIMATION_TEXT+2];
    if(strcmp(cmd,"ova_mvpsound"))return qfalse;
    if(!ent || !ent->client || ent->client->pers.connected!=CON_CONNECTED || ent->r.svFlags&SVF_BOT || (trap_Argc()!=8 && trap_Argc()!=9))return qtrue;
    id=ent-g_entities;if(id<0 || id>=level.maxclients)return qtrue;
    if(!ovaMvpPlayerEvents[id].attempted || level.time<ovaMvpPlayerEvents[id].attemptAt || level.time-ovaMvpPlayerEvents[id].attemptAt>=5000){ovaMvpPlayerEvents[id].attempted=qtrue;ovaMvpPlayerEvents[id].attemptAt=level.time;ovaMvpPlayerEvents[id].attempts=0;}
    if(ovaMvpPlayerEvents[id].attempts>=2)return qtrue;ovaMvpPlayerEvents[id].attempts++;
    if(!ovaMvpPlayerPose[id].accepted || !ovaMvpPlayerPose[id].requiresEvents || ovaMvpPlayerEvents[id].valid)return qtrue;
    trap_Argv(1,number,sizeof(number));if(!OVA_MvpPoseInteger(number,&poseChecksum) || poseChecksum!=ovaMvpPlayerPose[id].active.checksum)return qtrue;
    trap_Argv(2,number,sizeof(number));if(!OVA_MvpPoseInteger(number,&checksum))return qtrue;
    trap_Argv(3,model,sizeof(model));if(strcmp(model,ovaMvpPlayerPose[id].active.model))return qtrue;
    trap_Argv(4,number,sizeof(number));if(!OVA_MvpPoseInteger(number,&layout))return qtrue;
    for(i=0;i<3;i++){trap_Argv(i+5,token,sizeof(token));if(strlen(token)!=200)return qtrue;memcpy(text+i*200,token,200);}text[600]=0;
    if(OVA_MvpEventsChecksum(text)!=checksum || !OVA_MvpEventsDecode(&decoded,text))return qtrue;
    animationText[0]=0;if(trap_Argc()==9){trap_Argv(8,animationText,sizeof(animationText));if(!OVA_MvpAnimationsDecode(&animations,animationText))return qtrue;}
    Q_strncpyz(ovaMvpPlayerEvents[id].animations,animationText,sizeof(ovaMvpPlayerEvents[id].animations));
    ovaMvpPlayerEvents[id].layout=layout;ovaMvpPlayerEvents[id].checksum=checksum;ovaMvpPlayerEvents[id].poseChecksum=poseChecksum;ovaMvpPlayerEvents[id].valid=qtrue;
    Q_strncpyz(ovaMvpPlayerEvents[id].model,model,MAX_QPATH);Q_strncpyz(ovaMvpPlayerEvents[id].text,text,601);OVA_MvpStoreSlot(id);return qtrue;
}
static void OVA_FreezeMvpEvents(int kind,int epoch,int id,const ovaMvpPoseTransfer_t *pose,const ovaMvpPlayerEvent_t *events) {
    ovaMvpFrozenEvents[kind][0]=0;
    if(!pose || !events || !events->valid || events->poseChecksum!=pose->checksum || strcmp(events->model,pose->model))return;
    Com_sprintf(ovaMvpFrozenEvents[kind],1024,"ova_mvpsound %i %i %i %i %i %s %i %s%s%s",kind,epoch,id,events->poseChecksum,events->checksum,events->model,events->layout,events->text,events->animations[0]?" ":"",events->animations);
}
