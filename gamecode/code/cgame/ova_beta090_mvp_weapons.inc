/* Bounded extension of the existing frozen match-MVP packet. Validation is
 * atomic; there is no client statistic calculation, per-frame request or I/O. */
static void OVA_MvpWeaponsCommand(void) {
    int epoch,id,w,damage[WP_NUM_WEAPONS],shots[WP_NUM_WEAPONS],hits[WP_NUM_WEAPONS];
    if(cgs.gametype!=GT_ELIMINATION || trap_Argc()!=3+3*(WP_NUM_WEAPONS-1) ||
       !OVA_MvpInteger(CG_Argv(1),&epoch) || epoch!=cgs.ovaMatchMvpStart ||
       epoch<=cgs.ovaMatchMvpWeaponsEpoch ||
       !OVA_MvpInteger(CG_Argv(2),&id) || id>MAX_CLIENTS)return;
    memset(damage,0,sizeof(damage));memset(shots,0,sizeof(shots));memset(hits,0,sizeof(hits));
    for(w=1;w<WP_NUM_WEAPONS;w++) {
        int base=3+3*(w-1);
        if(!OVA_MvpInteger(CG_Argv(base),&damage[w]) || damage[w]>cgs.ovaMatchMvpValues[1] ||
           !OVA_MvpInteger(CG_Argv(base+1),&shots[w]) || shots[w]>1000000000 ||
           !OVA_MvpInteger(CG_Argv(base+2),&hits[w]) || hits[w]>shots[w])return;
    }
    for(w=0;w<WP_NUM_WEAPONS;w++) {
        cgs.ovaMatchMvpWeapons[w][0]=damage[w];cgs.ovaMatchMvpWeapons[w][1]=shots[w];cgs.ovaMatchMvpWeapons[w][2]=hits[w];
    }
    cgs.ovaMatchMvpClient=id;cgs.ovaMatchMvpWeaponsEpoch=epoch;
    OVA_PrepareMvpDisplay(&cgs.ovaMatchMvpDisplay,id,cgs.ovaMatchMvpName);
}

/* One frozen bounded extension per qualifying Round MVP, after its main packet.
 * Old demos without the extension remain honest: no invented full weapon list. */
static void OVA_RoundWeaponsCommand(void) {
    int round,end,team,id,slot,w,total=0,data[WP_NUM_WEAPONS][3];
    if(cgs.gametype!=GT_ELIMINATION || trap_Argc()!=5+3*(WP_NUM_WEAPONS-1) ||
       !OVA_MvpInteger(CG_Argv(1),&round) || !round || round!=cgs.ovaMvpRound ||
       !OVA_MvpInteger(CG_Argv(2),&end) || end!=cgs.ovaMvpEnd || end<=cg.time ||
       !OVA_MvpInteger(CG_Argv(3),&team) || (team!=TEAM_RED && team!=TEAM_BLUE) ||
       !OVA_MvpInteger(CG_Argv(4),&id) || id>MAX_CLIENTS)return;
    slot=team-TEAM_RED;
    if(!cgs.ovaMvpCount || !cgs.ovaMvpTeamNames[slot][0] || id!=cgs.ovaMvpClients[slot] ||
       (cgs.ovaRoundWeaponsRound[slot]==round && cgs.ovaRoundWeaponsEnd[slot]==end))return;
    memset(data,0,sizeof(data));
    for(w=1;w<WP_NUM_WEAPONS;w++) {
        int base=5+3*(w-1);
        if(!OVA_MvpInteger(CG_Argv(base),&data[w][0]) || data[w][0]>cgs.ovaMvpTeamValues[slot][1] ||
           !OVA_MvpInteger(CG_Argv(base+1),&data[w][1]) || data[w][1]>1000000000 ||
           !OVA_MvpInteger(CG_Argv(base+2),&data[w][2]) || data[w][2]>data[w][1])return;
        total=MIN(1000000000,total+data[w][0]);
    }
    if(total!=cgs.ovaMvpTeamValues[slot][1])return;
    memcpy(cgs.ovaRoundWeapons[slot],data,sizeof(data));
    cgs.ovaRoundWeaponsRound[slot]=round;cgs.ovaRoundWeaponsEnd[slot]=end;
}
