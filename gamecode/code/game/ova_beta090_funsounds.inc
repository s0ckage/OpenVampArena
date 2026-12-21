/* Included after communication preferences. Cosmetic chat only, no FS/random
 * work on the message path. G_SayTo owns existing audience/mute restrictions. */
#include "ova_beta090_funsound_bank.h"
#include "../qcommon/ova_name_style.h"
#include "ova_beta092_mino_fun_match.h"


typedef struct {int sent,sendAt,received,receiveAt;} ovaFunLimit_t;
static ovaFunLimit_t ovaFunLimit[MAX_CLIENTS];
static int ovaMinoSent,ovaMinoSentAt;
static void OVA_FunReset(int id) {
    if(id>=0 && id<MAX_CLIENTS)memset(&ovaFunLimit[id],0,sizeof(ovaFunLimit[id]));
}
void OVA_InitFunSounds(void) {
    memset(ovaFunLimit,0,sizeof(ovaFunLimit));
    ovaMinoSent=ovaMinoSentAt=0;
    G_Printf("OVA_FUNSOUNDS: %i local-provider trigger IDs\n",OVA_MINO_COUNT);
}
static int OVA_FunPrepare(gentity_t *ent,const char *text) {
    int id,i,now=level.realtime;ovaFunLimit_t *limit;
    if(!g_funSounds.integer || !ent || !ent->client || ent->client->pers.connected!=CON_CONNECTED ||
       (ent->r.svFlags&SVF_BOT) || !text)return -1;
    id=ent-g_entities;if(id<0 || id>=MAX_CLIENTS)return -1;limit=&ovaFunLimit[id];
    if((ovaMinoSent && now>=ovaMinoSentAt && now-ovaMinoSentAt<3500) ||
       (limit->sent && now>=limit->sendAt && now-limit->sendAt<5000))return -1;
    i=OVA_MinoMatch(text);
    if(i>=0){limit->sent=1;limit->sendAt=now;ovaMinoSent=1;ovaMinoSentAt=now;}
    return i;
}
static void OVA_FunDeliver(gentity_t *sender,gentity_t *recipient,int clip) {
    int id,now=level.realtime;ovaFunLimit_t *limit;
    if(clip<0 || clip>=OVA_MINO_COUNT || !g_funSounds.integer || !recipient || !recipient->client || (recipient->r.svFlags&SVF_BOT))return;
    id=recipient-g_entities;if(id<0 || id>=MAX_CLIENTS)return;
    /* ClientBegin already loaded this checked preference. Never hash a GUID
     * or access a preference file just because a chat message arrived. */
    if(!ovaCommunication[id].loaded || !ovaCommunication[id].settings.receive)return;
    limit=&ovaFunLimit[id];
    if(limit->received && now>=limit->receiveAt && now-limit->receiveAt<3500)return;
    limit->received=1;limit->receiveAt=now;
    trap_SendServerCommand(id,va("ova_funsound %i",clip));
}
static void OVA_FunList(gentity_t *ent) {
    trap_SendServerCommand(ent-g_entities,"ova_funlist");
}
