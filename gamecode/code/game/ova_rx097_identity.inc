#include "ova_rx097_utf8.h"

static qboolean OVA097_IdentityChat(gentity_t *ent,const char *message) {
    char userinfo[MAX_INFO_STRING],value[MAX_STRING_CHARS],hex[2*MAX_STRING_CHARS+1];
    const char *p;int clan=0,length;
    if(!ent || !ent->client || !message || message[0]!='!')return qfalse;
    if(!Q_stricmpn(message,"!name",5) && (!message[5] || message[5]==' ' || message[5]=='\t'))p=message+5;
    else if(!Q_stricmpn(message,"!clan",5) && (!message[5] || message[5]==' ' || message[5]=='\t')){p=message+5;clan=1;}
    else return qfalse;
    if(G_FloodChatLimited(ent))return qtrue;
    while(*p==' ' || *p=='\t')p++;
    Q_strncpyz(value,p,sizeof(value));length=(int)strlen(value);
    while(length && (value[length-1]==' ' || value[length-1]=='\t'))value[--length]=0;
    if(!OVA097_Utf8Field(value,clan?24:OVA_NAME_RAW_CAPACITY-1,clan?6:OVA_NAME_VISIBLE_LIMIT,clan)) {
        trap_SendServerCommand(ent-g_entities,va("print \"%s: %s\\n\"",clan?"Clan":"Name",
            clan?"max 6 visible UTF-8 characters (24 bytes)":"1..16 visible characters (255 encoded bytes maximum)"));
        return qtrue;
    }
    trap_GetUserinfo(ent-g_entities,userinfo,sizeof(userinfo));
    Info_SetValueForKey(userinfo,clan?"clan":"name",value);
    trap_SetUserinfo(ent-g_entities,userinfo);ClientUserinfoChanged(ent-g_entities);
    length=clan || !strcmp(value,ent->client->pers.netname);
    if(!clan)Q_strncpyz(value,ent->client->pers.netname,sizeof(value));
    OVA097_HexEncode(value,hex,sizeof(hex));
    trap_SendServerCommand(ent-g_entities,va("ova_identity %s %s",clan?"clan":"name",hex[0]?hex:"-"));
    trap_SendServerCommand(ent-g_entities,va("print \"%s %s.\\n\"",clan?"Clan":"Name",length?"updated":"change rejected"));
    return qtrue;
}
