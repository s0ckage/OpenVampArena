/* Existing privileged server-console path only. Ordinary game clients cannot
 * invoke it. Revalidate the instance at execution, including queued commands. */
#include "ova_client_identity.h"
static void OVA_RemoveBotCommand(void) {
    char number[32],identity[32];const char *cursor;
    unsigned int slot,epoch,serial;gentity_t *ent;
    if(trap_Argc()!=3) {
        G_Printf("Usage: ova_removebot <slot> <server-generation:instance>\n");return;
    }
    trap_Argv(1,number,sizeof(number));trap_Argv(2,identity,sizeof(identity));cursor=number;
    if(!OVA_BotUnsigned(&cursor,&slot) || *cursor || slot>=MAX_CLIENTS ||
       slot>=(unsigned int)level.maxclients || !OVA_ParseBotIdentity(identity,&epoch,&serial)) {
        G_Printf("Bot removal rejected: invalid instance\n");return;
    }
    ent=&g_entities[slot];
    if(!ent->inuse || !(ent->r.svFlags&SVF_BOT) || !ent->client ||
       ent->client->pers.connected==CON_DISCONNECTED || epoch!=(unsigned int)trap_Cvar_VariableIntegerValue("sv_serverid") ||
       serial!=ent->client->pers.ovaClientInstanceSerial) {
        G_Printf("Bot removal rejected: instance changed\n");return;
    }
    trap_DropClient((int)slot,"was removed by server admin");
}
