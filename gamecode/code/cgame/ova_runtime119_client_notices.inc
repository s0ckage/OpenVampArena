static void OVA_ViewNoticeCommand(void) {
    static const char *messages[]={"TEAMS LOCKED\nFIRST TEAM REACHED 5 ROUNDS", "TEAM BALANCE FOR NEXT ROUND",
        "TEAMS BALANCED\nNEXT ROUND", "BALANCE UNCHANGED\nNO CLEAR GAIN / LIMITED DATA", "AUTOMATIC BALANCE LOCKED\nFIVE ROUND WINS"};
    int kind;
    if(trap_Argc()!=2 || !OVA_MvpInteger(CG_Argv(1),&kind) || kind<0 || kind>4)return;
    if(!CG_LayoutBalance(messages[kind]))CG_CenterPrint(messages[kind],320,SMALLCHAR_WIDTH);
    if(cgs.media.talkSound)trap_S_StartLocalSound(cgs.media.talkSound,CHAN_LOCAL_SOUND);
}

static void OVA_OvertimeCommand(void) {
    int round,end;
    if(cgs.gametype!=GT_ELIMINATION || trap_Argc()!=3 || !OVA_MvpInteger(CG_Argv(1),&round) ||
       round<1 || round>1000000 || !OVA_MvpInteger(CG_Argv(2),&end) || end<=cg.time || end-cg.time>2000)return;
    cgs.ovaOvertimeRound=round;cgs.ovaOvertimeEnd=end;
}
static void OVA_FlawlessCommand(void) {
    int team,end;
    if(cgs.gametype!=GT_ELIMINATION || trap_Argc()!=3 || !OVA_MvpInteger(CG_Argv(1),&team) ||
       (team!=TEAM_RED && team!=TEAM_BLUE) || !OVA_MvpInteger(CG_Argv(2),&end) || end<=cg.time || end-cg.time>4000)return;
    cgs.ovaFlawlessTeam=team;cgs.ovaFlawlessEnd=end;
}

static void OVA_BalancePairCommand(void) {
    int stage,red,blue;const char *redName,*blueName;char text[2*OVA_NAME_RAW_CAPACITY+96];
    if(cgs.gametype!=GT_ELIMINATION || trap_Argc()!=4 || !OVA_MvpInteger(CG_Argv(1),&stage) ||
       (stage!=1 && stage!=2) || !OVA_MvpInteger(CG_Argv(2),&red) || red>=MAX_CLIENTS ||
       !OVA_MvpInteger(CG_Argv(3),&blue) || blue>=MAX_CLIENTS || red==blue)return;
    redName=cgs.clientinfo[red].ovaPlainName;
    blueName=cgs.clientinfo[blue].ovaPlainName;
    Com_sprintf(text,sizeof(text),"%s\n%c%s%c: RED -> BLUE\n%c%s%c: BLUE -> RED",
        stage==1?"TEAM BALANCE / 8 SECOND AFTERMATH":"TEAMS BALANCED / NEXT ROUND",
        OVA_NAME_BOUNDARY,redName[0]?redName:"PLAYER",OVA_NAME_BOUNDARY,
        OVA_NAME_BOUNDARY,blueName[0]?blueName:"PLAYER",OVA_NAME_BOUNDARY);
    if(!CG_LayoutBalance(text))CG_CenterPrint(text,320,SMALLCHAR_WIDTH);
    if(cgs.media.talkSound)trap_S_StartLocalSound(cgs.media.talkSound,CHAN_LOCAL_SOUND);
}
