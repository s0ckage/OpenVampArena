/* Cosmetic bounded client clip cache, never trusted for gameplay or stats.
 * Two reliable commands per accepted clip; frozen winner copies are sent only
 * with the existing round/match announcements and explicit reconnect replay. */
#include "ova_beta090_mvp_pose.h"
static struct {
    ovaMvpPoseTransfer_t stage,active;
    int acceptedAt,attemptAt,attemptParts,incomingSlot,acceptedSlot;
    qboolean accepted,attempted,stagedV2,requiresEvents;
} ovaMvpPlayerPose[MAX_CLIENTS];
static struct {char packet[2][768];} ovaMvpFrozenPose[2];
static void OVA_MvpStoreSlot(int id);
#include "ova_rx096_mvp_events_game.inc"
typedef struct {
    ovaMvpPoseTransfer_t pose;ovaMvpPlayerEvent_t events;qboolean valid,requiresEvents;
} ovaMvpSlot_t;
static ovaMvpSlot_t ovaMvpSlots[MAX_CLIENTS][OVA_MVP_POSE_SLOTS];
static unsigned int ovaMvpCosmeticRandom[MAX_CLIENTS];
static void OVA_MvpStoreSlot(int id){
    int slot;ovaMvpSlot_t *saved;
    if(id<0 || id>=level.maxclients || !ovaMvpPlayerPose[id].accepted)return;
    slot=ovaMvpPlayerPose[id].acceptedSlot;if(slot<0 || slot>=OVA_MVP_POSE_SLOTS)return;
    if(ovaMvpPlayerPose[id].requiresEvents && !ovaMvpPlayerEvents[id].valid)return;
    saved=&ovaMvpSlots[id][slot];saved->pose=ovaMvpPlayerPose[id].active;
    saved->requiresEvents=ovaMvpPlayerPose[id].requiresEvents;
    saved->events=ovaMvpPlayerEvents[id];saved->valid=qtrue;
}
static const ovaMvpSlot_t *OVA_MvpSelectSlot(int id,int epoch){
    int valid[OVA_MVP_POSE_SLOTS],count=0,i;unsigned int state;
    for(i=0;i<OVA_MVP_POSE_SLOTS;i++)if(ovaMvpSlots[id][i].valid)valid[count++]=i;
    if(!count)return NULL;
    /* Private cosmetic PRNG. Never consume GAME's shared spawn/weapon RNG. */
    state=ovaMvpCosmeticRandom[id];if(!state)state=(unsigned int)epoch^((unsigned int)id+1u)*0x9e3779b9u;
    if(!state)state=1;
    state^=state<<13;state^=state>>17;state^=state<<5;ovaMvpCosmeticRandom[id]=state;
    return &ovaMvpSlots[id][valid[state%(unsigned int)count]];
}
void OVA_MvpPoseResetClient(int id) {
    if(id>=0 && id<MAX_CLIENTS){memset(ovaMvpSlots[id],0,sizeof(ovaMvpSlots[id]));ovaMvpCosmeticRandom[id]=0;memset(&ovaMvpPlayerPose[id],0,sizeof(ovaMvpPlayerPose[id]));memset(&ovaMvpPlayerEvents[id],0,sizeof(ovaMvpPlayerEvents[id]));}
}
qboolean OVA_MvpPoseClientCommand(gentity_t *ent,const char *cmd) {
    char model[MAX_QPATH],text[OVA_MVP_POSE_PART+2],number[32];ovaMvpPose_t decoded;
    int id,checksum,part,slot;qboolean v2;
    if(OVA_MvpEventsClientCommand(ent,cmd))return qtrue;
    v2=!strcmp(cmd,"ova_mvpclip2");if(!v2 && strcmp(cmd,"ova_mvpclip"))return qfalse;
    if(!ent || !ent->client || ent->client->pers.connected!=CON_CONNECTED ||
       ent->r.svFlags&SVF_BOT || trap_Argc()!=7)return qtrue;
    id=ent-g_entities;if(id<0 || id>=level.maxclients)return qtrue;
    if(ovaMvpPlayerPose[id].accepted && level.time>=ovaMvpPlayerPose[id].acceptedAt &&
       level.time-ovaMvpPlayerPose[id].acceptedAt<5000)return qtrue;
    /* Invalid uploads cannot force unbounded decoding/reset work either. */
    if(!ovaMvpPlayerPose[id].attempted || level.time<ovaMvpPlayerPose[id].attemptAt ||
       level.time-ovaMvpPlayerPose[id].attemptAt>=5000) {
        ovaMvpPlayerPose[id].attempted=qtrue;ovaMvpPlayerPose[id].attemptAt=level.time;
        ovaMvpPlayerPose[id].attemptParts=0;
        if(ovaMvpPlayerPose[id].stage.mask!=3)memset(&ovaMvpPlayerPose[id].stage,0,sizeof(ovaMvpPlayerPose[id].stage));
    }
    if(ovaMvpPlayerPose[id].attemptParts>=4)return qtrue;
    ovaMvpPlayerPose[id].attemptParts++;
    trap_Argv(1,number,sizeof(number));if(!OVA_MvpPoseInteger(number,&checksum))return qtrue;
    trap_Argv(2,number,sizeof(number));if(!OVA_MvpPoseInteger(number,&part) || part>=2*OVA_MVP_POSE_SLOTS)return qtrue;
    slot=part/2;part%=2; /* Existing7-token command; old0/1 remain legacy slot0. */
    /* Native command sanitization caps each argument at255 characters.
     * Keep the two-part protocol, but carry each600-character part in three
     * safe200-character tokens. GAME still owns validation and rate limits. */
    {char token[202];int i;
     trap_Argv(3,model,sizeof(model));if(!OVA_MvpPoseModel(model))return qtrue;
     for(i=0;i<3;i++) {
         trap_Argv(4+i,token,sizeof(token));if(strlen(token)!=200)return qtrue;
         memcpy(text+i*200,token,200);
     }
     text[OVA_MVP_POSE_PART]=0;}
    /* A second complete recording can have identical body frames but a new
     * audio timeline. Start a fresh bounded transaction after the real cooldown. */
    if(ovaMvpPlayerPose[id].accepted && ovaMvpPlayerPose[id].stage.mask==3)memset(&ovaMvpPlayerPose[id].stage,0,sizeof(ovaMvpPlayerPose[id].stage));
    if(ovaMvpPlayerPose[id].stage.mask && ovaMvpPlayerPose[id].stage.checksum==checksum && !strcmp(ovaMvpPlayerPose[id].stage.model,model) && ovaMvpPlayerPose[id].stagedV2!=v2)return qtrue;
    if(ovaMvpPlayerPose[id].stage.mask && ovaMvpPlayerPose[id].incomingSlot!=slot)return qtrue;
    ovaMvpPlayerPose[id].incomingSlot=slot;
    ovaMvpPlayerPose[id].stagedV2=v2;
    if(OVA_MvpPoseStage(&ovaMvpPlayerPose[id].stage,1,id,checksum,model,part,text,&decoded)) {
        ovaMvpPlayerPose[id].acceptedSlot=slot;ovaMvpPlayerPose[id].requiresEvents=v2;
        memset(&ovaMvpPlayerEvents[id],0,sizeof(ovaMvpPlayerEvents[id]));
        ovaMvpPlayerPose[id].active=ovaMvpPlayerPose[id].stage;
        ovaMvpPlayerPose[id].acceptedAt=level.time;ovaMvpPlayerPose[id].accepted=qtrue;
        if(!v2)OVA_MvpStoreSlot(id);
    }
    return qtrue;
}
static void OVA_FreezeMvpPose(int kind,int epoch,int id) {
    const ovaMvpSlot_t *selected;const ovaMvpPoseTransfer_t *pose;char chunk[OVA_MVP_POSE_PART+1];int part;
    if(kind<0 || kind>1)return;memset(&ovaMvpFrozenPose[kind],0,sizeof(ovaMvpFrozenPose[kind]));ovaMvpFrozenEvents[kind][0]=0;
    if(id<0 || id>=level.maxclients || level.clients[id].pers.connected!=CON_CONNECTED)return;
    selected=OVA_MvpSelectSlot(id,epoch);if(!selected)return;
    pose=&selected->pose;
    if(selected->requiresEvents)OVA_FreezeMvpEvents(kind,epoch,id,pose,&selected->events);
    for(part=0;part<2;part++) {
        memcpy(chunk,pose->text+part*OVA_MVP_POSE_PART,OVA_MVP_POSE_PART);chunk[OVA_MVP_POSE_PART]=0;
        Com_sprintf(ovaMvpFrozenPose[kind].packet[part],768,"%s %i %i %i %i %s %i %s",
            selected->requiresEvents?"ova_mvppose2":"ova_mvppose",kind,epoch,id,pose->checksum,pose->model,part,chunk);
    }
}
static void OVA_SendMvpPose(int kind,int target) {
    int part;if(kind<0 || kind>1)return;
    for(part=0;part<2;part++)if(ovaMvpFrozenPose[kind].packet[part][0])
        trap_SendServerCommand(target,ovaMvpFrozenPose[kind].packet[part]);
    if(ovaMvpFrozenEvents[kind][0])trap_SendServerCommand(target,ovaMvpFrozenEvents[kind]);
}
