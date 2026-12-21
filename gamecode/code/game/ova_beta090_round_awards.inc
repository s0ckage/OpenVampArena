void OVA_AwardMatchReconnected(const char *key) {
    int i;
    for(i=0;i<ovaMatchMvpUsed;i++)if(!strcmp(ovaMatchMvpPlayers[i].awardKey,key))
        ovaMatchMvpPlayers[i].awardDisconnected=0;
}
void OVA_AwardRoundMvpCount(int mvp) {
    int participant,record;
    if(level.warmupTime || mvp<0 || mvp>=level.maxclients)return;
    participant=ovaMatchMvpRoundRecords[mvp];if(participant<0)return;
    record=OVA_AwardProfileFind(ovaMatchMvpPlayers[participant].awardKey,qfalse);
    if(record>=0)OVA_AwardRecord(record,OVA_STAT_ROUND_MVPS,1);
}
void OVA_AwardMatchStatsFinished(void) {
    int i,record,winner;ovaMatchMvpPlayer_t *p;ovaAwardProfile_t *profile;
    if(level.warmupTime || !level.recordGame || !ovaMatchMvpComplete || !ovaMatchMvpMillis)return;
    winner=level.teamScores[TEAM_RED]==level.teamScores[TEAM_BLUE]?TEAM_FREE:
        level.teamScores[TEAM_RED]>level.teamScores[TEAM_BLUE]?TEAM_RED:TEAM_BLUE;
    for(i=0;i<ovaMatchMvpUsed;i++) {
        p=&ovaMatchMvpPlayers[i];
        if(!p->rounds || !p->millis || !p->awardKey[0])continue;
        record=OVA_AwardProfileFind(p->awardKey,qfalse);if(record<0)continue;
        profile=&ovaAwardProfiles[record];
        if(profile->matchId==ovaArchiveMatch && profile->match[OVA_STAT_GAMES])continue;
        OVA_AwardRecord(record,OVA_STAT_GAMES,1);
        if(p->awardDisconnected)OVA_AwardRecord(record,OVA_STAT_RAGEQUITS,1);
        else if(!p->awardChangedTeam && (p->awardTeam==TEAM_RED || p->awardTeam==TEAM_BLUE))
            OVA_AwardRecord(record,winner==TEAM_FREE?OVA_STAT_DRAWS:
                winner==p->awardTeam?OVA_STAT_WINS:OVA_STAT_LOSSES,1);
        if(i==ovaMatchMvpWinner)OVA_AwardRecord(record,OVA_STAT_MATCH_MVPS,1);
    }
}

/* Bind the independent lifetime match statistics to the existing MVP roster. */
void OVA_AwardRoundStarted(void) {
    int i;
    for(i=0;i<level.maxclients;i++) {
        int record=ovaMatchMvpRoundRecords[i],profile=ovaAwardProfileSlots[i];
        ovaRoundPlayer_t *p=&ovaRoundPlayers[i];
        ovaMatchMvpPlayer_t *out;
        if(!p->playing || record<0 || profile<0)continue;
        out=&ovaMatchMvpPlayers[record];
        if(out->awardTeam && out->awardTeam!=p->team)out->awardChangedTeam=1;
        else out->awardTeam=p->team;
        Q_strncpyz(out->awardKey,ovaAwardProfiles[profile].key,sizeof(out->awardKey));
    }
}
