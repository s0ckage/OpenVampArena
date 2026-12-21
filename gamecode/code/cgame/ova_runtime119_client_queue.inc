/* Reliable authoritative queue packet, independent of userinfo/player names. */
static qboolean OVA_QueueInteger(const char *text,int max,int *out) {
    int n=0;
    if(!text || !*text)return qfalse;
    while(*text){if(*text<'0' || *text>'9')return qfalse;n=n*10+*text++-'0';if(n>max)return qfalse;}
    *out=n;return qtrue;
}
static void OVA_QueueCommand(void) {
    int cap,count,id,i,positions[MAX_CLIENTS];
    if(!OVA_QueueInteger(CG_Argv(1),8,&cap) || !OVA_QueueInteger(CG_Argv(2),MAX_CLIENTS,&count) || trap_Argc()!=3+count)return;
    memset(positions,0,sizeof(positions));
    for(i=0;i<count;i++) {
        if(!OVA_QueueInteger(CG_Argv(3+i),MAX_CLIENTS-1,&id) || positions[id])return;
        positions[id]=i+1;
    }
    for(i=0;i<MAX_CLIENTS;i++)if(cgs.ovaQueuePositions[i]!=positions[i]){cgs.ovaScoreFooterRevision++;break;}
    memcpy(cgs.ovaQueuePositions,positions,sizeof(positions));cgs.ovaMaxTeamSize=cap;
    if(cg.clientNum>=0 && cg.clientNum<MAX_CLIENTS)trap_Cvar_Set("cg_ovaQueuePosition",va("%i",positions[cg.clientNum]));
}
