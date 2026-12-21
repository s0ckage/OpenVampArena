/* Validate an entire server MVP packet before replacing visible cached data. */
static qboolean OVA_MvpInteger(const char *text,int *out) {
    unsigned int n=0;
    if(!text || !*text)return qfalse;
    while(*text){unsigned int d;if(*text<'0' || *text>'9')return qfalse;d=*text++-'0';
        if(n>(2147483647u-d)/10u)return qfalse;n=n*10u+d;}
    *out=(int)n;return qtrue;
}
static int OVA_HexDigit(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;}
static qboolean OVA_MvpName(const char *in,char out[OVA_NAME_PLAIN_CAPACITY]) {
    int i=0,a,b;
    if(!in || !*in || strlen(in)>2*(OVA_NAME_PLAIN_CAPACITY-1))return qfalse;
    while(*in){a=OVA_HexDigit(*in++);if(!*in)return qfalse;b=OVA_HexDigit(*in++);if(a<0 || b<0 || !((a<<4)|b))return qfalse;
        out[i++]=(char)((a<<4)|b);}
    out[i]=0;return qtrue;
}
static void OVA_ArenaRoundCommand(void) {
    const int minimum[OVA_ARENA_HIGHLIGHTS] = OVA_ARENA_MINIMUM_SHOTS;
    const int argc = trap_Argc();
    const int fields = argc == 14 ? 4 : 5;
    int round, kind, count;
    int clients[OVA_ARENA_HIGHLIGHTS], amounts[OVA_ARENA_HIGHLIGHTS], attempts[OVA_ARENA_HIGHLIGHTS];
    int keys[OVA_ARENA_HIGHLIGHTS];
    char names[OVA_ARENA_HIGHLIGHTS][OVA_NAME_PLAIN_CAPACITY];
    if (cgs.gametype != GT_ELIMINATION || (argc != 14 && argc != 27 && argc != 2 + 5 * OVA_ARENA_HIGHLIGHTS) ||
        !OVA_MvpInteger(CG_Argv(1), &round) || round <= cgs.ovaArenaRound)
        return;
    count = (argc - 2) / fields;
    memset(amounts, 0, sizeof(amounts));
    memset(attempts, 0, sizeof(attempts));
    memset(keys, 0, sizeof(keys));
    memset(names, 0, sizeof(names));
    for (kind = 0; kind < OVA_ARENA_HIGHLIGHTS; ++kind)
        clients[kind] = -1;
    for (kind = 0; kind < count; ++kind) {
        int base = 2 + kind * fields;
        if (!OVA_MvpInteger(CG_Argv(base+1), &amounts[kind]) || amounts[kind] > 1000000000 ||
            !OVA_MvpInteger(CG_Argv(base+2), &attempts[kind]) || attempts[kind] > 1000000000)
            return;
        if (fields == 5 && (!OVA_MvpInteger(CG_Argv(base+4), &keys[kind]) || keys[kind] > 0x40000000))
            return;
        if (!strcmp(CG_Argv(base), "-1")) {
            if (amounts[kind] || attempts[kind] || keys[kind] || strcmp(CG_Argv(base+3), "-")) return;
            continue;
        }
        if (!OVA_MvpInteger(CG_Argv(base), &clients[kind]) || clients[kind] >= MAX_CLIENTS ||
            !amounts[kind] || (fields == 5 && !keys[kind]) || !OVA_MvpName(CG_Argv(base+3), names[kind]))
            return;
        if (kind == OVA_ARENA_HEAL ? attempts[kind] != 0 : (attempts[kind] < minimum[kind] || amounts[kind] > attempts[kind]))
            return;
    }
    cgs.ovaArenaRound = round;
    memcpy(cgs.ovaArenaRoundClient, clients, sizeof(clients));
    memcpy(cgs.ovaArenaRoundAmount, amounts, sizeof(amounts));
    memcpy(cgs.ovaArenaRoundAttempts, attempts, sizeof(attempts));
    memcpy(cgs.ovaArenaRoundNameKey, keys, sizeof(keys));
    memcpy(cgs.ovaArenaRoundName, names, sizeof(names));
}

static void OVA_ArenaBestCommand(void) {
    const int minimum[OVA_ARENA_HIGHLIGHTS] = OVA_ARENA_MINIMUM_SHOTS;
    const int featured[OVA_ARENA_HIGHLIGHTS] = OVA_ARENA_FEATURED_ACCURACY;
    ovaArenaBest_t record;
    char name[OVA_NAME_PLAIN_CAPACITY];
    int kind;
    memset(&record, 0, sizeof(record));
    if (cgs.gametype != GT_ELIMINATION || trap_Argc() != 8 ||
        !OVA_MvpInteger(CG_Argv(1), &kind) || kind >= OVA_ARENA_BEST_COUNT || kind == OVA_ARENA_HEAL ||
        !OVA_MvpInteger(CG_Argv(2), &record.round) || record.round <= cgs.ovaArenaBest[kind].round ||
        !OVA_MvpInteger(CG_Argv(3), &record.client) || record.client >= MAX_CLIENTS ||
        !OVA_MvpInteger(CG_Argv(4), &record.amount) || record.amount > 1000000000 ||
        !OVA_MvpInteger(CG_Argv(5), &record.attempts) || record.attempts > 1000000000 ||
        !OVA_MvpInteger(CG_Argv(6), &record.nameKey) || !record.nameKey || record.nameKey > 0x40000000 ||
        !OVA_MvpName(CG_Argv(7), name))
        return;
    if (kind < OVA_ARENA_HIGHLIGHTS) {
        if (record.attempts < minimum[kind] || record.amount > record.attempts ||
            (double)record.amount * 100 < (double)record.attempts * featured[kind])
            return;
    } else if (record.attempts || record.amount < (kind == OVA_ARENA_DAMAGE ?
                   OVA_ARENA_FEATURED_DAMAGE : OVA_ARENA_FEATURED_FRAGS)) {
        return;
    }
    OVA_TextClip(record.name, sizeof(record.name), name, OVA_ARENA_NAME_GLYPHS, qtrue);
    cgs.ovaArenaBest[kind] = record;
}

static void OVA_PrepareMvpDisplay(ovaPreparedName_t *display,int id,const char *name) {
    if(id>=0 && id<MAX_CLIENTS && cgs.clientinfo[id].infoValid &&
       !strcmp(cgs.clientinfo[id].ovaPlainName,name)) {
        *display=cgs.clientinfo[id].ovaPreparedName;
    } else {
        CG_PrepareName(display,name);
    }
}

static void OVA_RoundMvpCommand(void) {
    int round,end,count,winner,i,j,team,slot,id,clients[2]={MAX_CLIENTS,MAX_CLIENTS},values[2][8];
    qboolean seen[2]={qfalse,qfalse};char names[2][OVA_NAME_PLAIN_CAPACITY];
    if(cgs.gametype!=GT_ELIMINATION || trap_Argc()<5 ||
       !OVA_MvpInteger(CG_Argv(1),&round) || !round ||
       !OVA_MvpInteger(CG_Argv(2),&end) || end<=cg.time || end-cg.time>10000 ||
       !OVA_MvpInteger(CG_Argv(3),&count) || count>2 || !OVA_MvpInteger(CG_Argv(4),&winner) || winner>TEAM_BLUE || trap_Argc()!=5+11*count)return;
    memset(values,0,sizeof(values));memset(names,0,sizeof(names));
    for(i=0;i<count;i++) {
        int base=5+i*11;
        if(!OVA_MvpInteger(CG_Argv(base),&team) || (team!=TEAM_RED && team!=TEAM_BLUE) ||
           !OVA_MvpInteger(CG_Argv(base+1),&id) || id>MAX_CLIENTS)return;
        slot=team-TEAM_RED;if(seen[slot])return;seen[slot]=qtrue;
        if(id<MAX_CLIENTS && clients[1-slot]==id)return;
        clients[slot]=id;if(!OVA_MvpName(CG_Argv(base+2),names[slot]))return;
        for(j=0;j<8;j++)if(!OVA_MvpInteger(CG_Argv(base+3+j),&values[slot][j]) || values[slot][j]>1000000000)return;
        if(values[slot][3]>values[slot][2] || values[slot][7]>values[slot][6] ||
           values[slot][4]>=WP_NUM_WEAPONS || values[slot][5]>values[slot][1])return;
    }
    if(round<cgs.ovaMvpRound)return;
    /* Commit the entire two-team snapshot only after every field validates. */
    cgs.ovaMvpWinner=winner;cgs.ovaMvpRound=round;cgs.ovaMvpEnd=end;cgs.ovaMvpCount=count;
    memcpy(cgs.ovaMvpClients,clients,sizeof(clients));
    memcpy(cgs.ovaMvpTeamValues,values,sizeof(values));
    memcpy(cgs.ovaMvpTeamNames,names,sizeof(names));
    for(slot=0;slot<2;slot++)
        OVA_PrepareMvpDisplay(&cgs.ovaMvpDisplay[slot],clients[slot],names[slot]);
}
