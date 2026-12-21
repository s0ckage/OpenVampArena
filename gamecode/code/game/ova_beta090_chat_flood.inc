/* Existing rate limits remain authoritative. Escalate only rejected actual
 * text commands, never votes, ready, preferences or team/queue navigation.
 * Rule:20 rejections in30s -> temporary chat mute;40 attempts during that mute
 * or a third mute in5min -> kick when g_chatFloodAction=2. No durable ban.
 * Action0 retains the old limiter;1 mutes only;2 also permits these kicks. */
typedef struct {
    int warned,warnAt,window,windowAt,rejected,muted,muteAt,muteDuration,during;
    int history,historyAt,mutes,dropped;
} ovaChatFlood_t;
static ovaChatFlood_t ovaChatFlood[MAX_CLIENTS];

void OVA_ChatFloodReset(int id) {
    if(id>=0 && id<MAX_CLIENTS)memset(&ovaChatFlood[id],0,sizeof(ovaChatFlood[id]));
}
static void OVA_FloodWarning(gentity_t *ent,int ms) {
    int id=ent-g_entities,now=level.realtime;ovaChatFlood_t *p;
    if(id<0 || id>=MAX_CLIENTS)return;p=&ovaChatFlood[id];
    if(p->warned && now>=p->warnAt && now-p->warnAt<2000)return;
    p->warned=1;p->warnAt=now;
    trap_SendServerCommand(id,va("print \"You are flooding: please wait %d seconds before trying again.\n\"",(ms+999)/1000));
}
static void OVA_ChatFloodKick(gentity_t *ent,ovaChatFlood_t *p) {
    if(p->dropped)return;p->dropped=1;
    G_LogPrintf("OVA_CHAT_FLOOD: client=%i action=kick rejected=%i during=%i mutes=%i\n",(int)(ent-g_entities),p->rejected,p->during,p->mutes);
    trap_DropClient(ent-g_entities,"Repeated chat flooding after temporary chat restriction.");
}
/* These bounded server queries have their own sender/global budgets. They
 * do not spend the ordinary text bucket, but an existing mute still applies. */
qboolean OVA_IsAwardChat(const char *text) {
    if(!text)return qfalse;while(*text==' ' || *text=='\t')text++;
    return !Q_stricmpn(text,"!awards",7) && (!text[7] || text[7]==' ' || text[7]=='\t');
}
int OVA_ChatMessageLimited(gentity_t *ent,const char *command) {
    int id,now=level.realtime,action=g_chatFloodAction.integer,ms,seconds;ovaChatFlood_t *p;
    if(!ent || !ent->client)return 0;
    if(Q_stricmp(command,"say") && Q_stricmp(command,"say_team") && Q_stricmp(command,"tell"))return G_FloodLimited(ent);
    if(ent->r.svFlags&SVF_BOT || G_admin_permission(ent,ADMF_NOCENSORFLOOD))return G_FloodLimited(ent);
    id=ent-g_entities;if(id<0 || id>=MAX_CLIENTS)return G_FloodLimited(ent);
    p=&ovaChatFlood[id];
    /* Clock rollback/VM reset must not manufacture abuse or an endless mute. */
    if((p->window && now<p->windowAt) || (p->muted && now<p->muteAt) || (p->history && now<p->historyAt)) {
        OVA_ChatFloodReset(id);
        ent->client->pers.floodDemerits=ent->client->pers.floodChatDemerits=0;
        ent->client->pers.floodTime=ent->client->pers.floodChatTime=now;
    }
    if(!Q_stricmp(command,"say") || !Q_stricmp(command,"say_team")) {
        char text[MAX_SAY_TEXT];trap_Argv(1,text,sizeof(text));
        if(OVA_IsAwardChat(text))return p->dropped ||
            (action>0 && g_floodMinTime.integer>0 && p->muted && now-p->muteAt<p->muteDuration);
    }
    if(action<=0 || g_floodMinTime.integer<=0) {
        p->muted=p->history=p->window=p->rejected=p->during=p->mutes=p->dropped=0;
        return G_FloodLimited(ent);
    }
    if(p->dropped)return 1;
    if(p->muted && now-p->muteAt<p->muteDuration) {
        if(p->during<40)p->during++;
        if(action>=2 && p->during>=40)OVA_ChatFloodKick(ent,p);
        else OVA_FloodWarning(ent,p->muteDuration-(now-p->muteAt));
        return 1;
    }
    if(p->muted) {
        p->muted=p->window=p->rejected=p->during=0;
        /* Repeated rejected requests must not extend the base debt past the
         * completed sanction. Resume with a clean ordinary limiter. */
        ent->client->pers.floodDemerits=ent->client->pers.floodChatDemerits=0;
        ent->client->pers.floodTime=ent->client->pers.floodChatTime=now;
    }
    ms=G_FloodLimited(ent);if(!ms)return 0;
    if(!p->window || now-p->windowAt>=30000) {p->window=1;p->windowAt=now;p->rejected=0;}
    if(p->rejected<20)p->rejected++;
    if(p->rejected<20)return ms;
    if(!p->history || now-p->historyAt>=300000) {p->history=1;p->historyAt=now;p->mutes=0;}
    p->mutes++;p->muted=1;p->muteAt=now;p->during=0;
    seconds=MAX(5,MIN(120,g_chatFloodMuteSeconds.integer));p->muteDuration=seconds*1000;
    if(action>=2 && p->mutes>=3) {OVA_ChatFloodKick(ent,p);return 1;}
    G_LogPrintf("OVA_CHAT_FLOOD: client=%i action=mute seconds=%i mutes=%i\n",id,seconds,p->mutes);
    trap_SendServerCommand(id,va("printChat \"Chat restricted for %i seconds after repeated flooding. Stop sending until it expires.\n\"",seconds));
    return 1;
}
