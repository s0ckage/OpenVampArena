/* Four existing cached CVAR modification counters, no frame allocations or
 * network events. The regular userinfo mechanism batches actual changes. */
static void OVA_PublishOwnAppearance(void) {
    static int previous[4]={-1,-1,-1,-1};
    int current[4],i,changed=0;const char *parts[3];
    char token[OVA_APPEARANCE_TOKEN],stored[64];
    current[0]=cg_playerVisualMode.modificationCount;current[1]=cg_playerHeadColor.modificationCount;
    current[2]=cg_playerTorsoColor.modificationCount;current[3]=cg_playerLegsColor.modificationCount;
    for(i=0;i<4;i++)if(previous[i]!=current[i])changed=1;
    if(!changed)return;
    for(i=0;i<4;i++)previous[i]=current[i];
    parts[0]=cg_playerHeadColor.string;parts[1]=cg_playerTorsoColor.string;parts[2]=cg_playerLegsColor.string;
    OVA_WriteOwnAppearance((int)Com_Clamp(1,5,cg_playerVisualMode.integer),parts,token,sizeof(token));
    trap_Cvar_VariableStringBuffer("ova_selfAppearance",stored,sizeof(stored));
    if(strcmp(token,stored))trap_Cvar_Set("ova_selfAppearance",token);
}
