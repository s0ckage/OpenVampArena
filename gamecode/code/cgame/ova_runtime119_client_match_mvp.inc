/* Cached match award. Decode every field before committing visible state. */
static void OVA_MatchMvpCommand(void) {
    int start,i,v[11];char name[OVA_NAME_PLAIN_CAPACITY];
    if(cgs.gametype!=GT_ELIMINATION || trap_Argc()!=14 ||
       !OVA_MvpInteger(CG_Argv(1),&start) || start>cg.time+10000 ||
       !OVA_MvpName(CG_Argv(2),name))return;
    for(i=0;i<11;i++)if(!OVA_MvpInteger(CG_Argv(3+i),&v[i]) || v[i]>1000000000)return;
    if(v[3]>v[2] || v[7]>v[6] || v[4]>=WP_NUM_WEAPONS || v[5]>v[1] ||
       !v[9] || v[8]>v[9] || !v[10] || v[9]<v[10])return;
    if(start<cgs.ovaMatchMvpStart)return;
    cgs.ovaMatchMvpStart=start;Q_strncpyz(cgs.ovaMatchMvpName,name,sizeof(cgs.ovaMatchMvpName));
    memcpy(cgs.ovaMatchMvpValues,v,sizeof(v));
    OVA_PrepareMvpDisplay(&cgs.ovaMatchMvpDisplay,MAX_CLIENTS,name);
}

/* Stage a complete pair before exposing it. No directory/rank calculation in
 * the client, no trust in partial/duplicate/out-of-order rows or stale epochs. */
static void OVA_TopBeginCommand(void) {
    int v[5],i;
    if(cgs.gametype!=GT_ELIMINATION || trap_Argc()!=6)return;
    for(i=0;i<5;i++)if(!OVA_MvpInteger(CG_Argv(i+1),&v[i]))return;
    if(!v[0] || v[0]<=cgs.ovaTop.epoch || v[0]<=cgs.ovaTopStage.epoch || (cg.time>=0 && v[0]>cg.time && v[0]-cg.time>10000) ||
       v[1]>1 || v[3]>1 || v[2]>10 || v[4]>10 || (!v[1] && v[2]) || (!v[3] && v[4]))return;
    memset(&cgs.ovaTopStage,0,sizeof(cgs.ovaTopStage));cgs.ovaTopStage.epoch=v[0];
    cgs.ovaTopStage.complete[0]=v[1];cgs.ovaTopStage.counts[0]=v[2];
    cgs.ovaTopStage.complete[1]=v[3];cgs.ovaTopStage.counts[1]=v[4];
}
static void OVA_TopRowCommand(void) {
    int v[5],i,phase,row,id=MAX_CLIENTS;char name[OVA_NAME_PLAIN_CAPACITY];
    if(cgs.gametype!=GT_ELIMINATION || (trap_Argc()!=7 && trap_Argc()!=8))return;
    if(trap_Argc()==8 && (!OVA_MvpInteger(CG_Argv(7),&id) || id>MAX_CLIENTS))return;
    for(i=0;i<5;i++)if(!OVA_MvpInteger(CG_Argv(i+1),&v[i]))return;
    if(!v[0] || v[0]!=cgs.ovaTopStage.epoch || v[0]<=cgs.ovaTop.epoch || v[1]>1 || v[2]>=10 ||
       v[3]<1 || v[3]>20 || v[4]<100 || v[4]>3000 || !OVA_MvpName(CG_Argv(6),name))return;
    for(i=0;name[i];i++)if((unsigned char)name[i]<32 || (unsigned char)name[i]==127)return;
    phase=v[1];row=v[2];
    if(row>=cgs.ovaTopStage.counts[phase] || (cgs.ovaTopStage.masks[phase]&(1<<row)))return;
    for(i=0;i<10;i++)if((cgs.ovaTopStage.masks[phase]&(1<<i)) && cgs.ovaTopStage.ids[phase][i]==v[3])return;
    cgs.ovaTopStage.ids[phase][row]=v[3];cgs.ovaTopStage.ratings[phase][row]=v[4];
    if (id < MAX_CLIENTS && cgs.clientinfo[id].infoValid) {
        char label[OVA_NAME_PERSIST_CAPACITY];
        OVA_PlainPlayerName(label,sizeof(label),cgs.clientinfo[id].ovaPlainName);
        if (!strcmp(label,name))
            CG_FreezePreparedName(&cgs.ovaTopStage.display[phase][row],&cgs.clientinfo[id].ovaPreparedName);
    }
    Q_strncpyz(cgs.ovaTopStage.names[phase][row],name,OVA_NAME_PLAIN_CAPACITY);cgs.ovaTopStage.masks[phase]|=1<<row;
}
static void OVA_TopEndCommand(void) {
    int epoch,phase,row;
    if(cgs.gametype!=GT_ELIMINATION || trap_Argc()!=2 || !OVA_MvpInteger(CG_Argv(1),&epoch) ||
       !epoch || epoch!=cgs.ovaTopStage.epoch || epoch<=cgs.ovaTop.epoch)return;
    for(phase=0;phase<2;phase++) {
        if(cgs.ovaTopStage.masks[phase]!=(1<<cgs.ovaTopStage.counts[phase])-1)return;
        for(row=1;row<cgs.ovaTopStage.counts[phase];row++)if(cgs.ovaTopStage.ratings[phase][row]>cgs.ovaTopStage.ratings[phase][row-1])return;
    }
    cgs.ovaTop=cgs.ovaTopStage;
}
static void OVA_RankCardCommand(void) {
    int v[15],i;
    if(cgs.gametype!=GT_ELIMINATION || trap_Argc()!=16)return;
    for(i=0;i<15;i++)if(!OVA_MvpInteger(CG_Argv(i+1),&v[i]) || (i && v[i]>1000000000))return;
    if(!v[0] || v[0]!=cgs.ovaTopStage.epoch || v[0]<cgs.ovaTop.epoch ||
       v[1]<100 || v[1]>3000 || v[2]<100 || v[2]>3000 || v[5]>1 || v[9]>=WP_NUM_WEAPONS ||
       v[10]>v[6] || v[12]>v[11] || v[14]>v[13] || v[11]>v[13] || v[12]>v[14])return;
    if(cgs.ovaRankCardReady && v[0]<=cgs.ovaRankCard[0])return;
    memcpy(cgs.ovaRankCard,v,sizeof(v));cgs.ovaRankCardReady=qtrue;
}
