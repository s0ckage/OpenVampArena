/* Multipart commit is atomic. Legacy recordings retain nine original fields;
 * new packets append the existing authoritative round-MVP count. */
static int ovaStatsSerial,ovaStatsParts,ovaStatsNext,ovaStatsFields;
static int ovaStatsPending[MAX_CLIENTS][OVA_SCORE_FIELDS];
static qboolean ovaStatsPendingValid[MAX_CLIENTS];
static void OVA_ScoreStatsCommand(void) {
    int serial,part,parts,count,i,j,id,fields,rows[4][OVA_SCORE_FIELDS+1];
    const char *command=CG_Argv(0);
    if(!strcmp(command,"ova_stats2"))fields=OVA_SCORE_FIELDS;
    else if(!strcmp(command,"ova_stats"))fields=OVA_SCORE_LEGACY_FIELDS;
    else return;
    if(cgs.gametype!=GT_ELIMINATION || trap_Argc()<5 ||
       !OVA_MvpInteger(CG_Argv(1),&serial) || serial<1 || serial>1000000000 ||
       !OVA_MvpInteger(CG_Argv(2),&part) ||
       !OVA_MvpInteger(CG_Argv(3),&parts) || parts<1 || parts>(MAX_CLIENTS+3)/4 || part>=parts ||
       !OVA_MvpInteger(CG_Argv(4),&count) || count>4 || trap_Argc()!=5+count*(fields+1))return;
    memset(rows,0,sizeof(rows));
    for(i=0;i<count;i++) {
        for(j=0;j<fields+1;j++)if(!OVA_MvpInteger(CG_Argv(5+i*(fields+1)+j),&rows[i][j]) || rows[i][j]>1000000000)return;
        id=rows[i][0];if(id>=MAX_CLIENTS || rows[i][6]>rows[i][5] ||
            rows[i][7]>=WP_NUM_WEAPONS || rows[i][9]>rows[i][8])return;
        for(j=0;j<i;j++)if(rows[j][0]==id)return;
        /* Legacy has no MVP value. Sentinel is internal only: negative wire
         * values remain invalid, including explicitly transmitted -1. */
        if(fields==OVA_SCORE_LEGACY_FIELDS)rows[i][OVA_SCORE_FIELDS]=-1;
    }
    if(part==0) {
        /* Reliable order and one schema own the complete snapshot. */
        ovaStatsSerial=serial;ovaStatsParts=parts;ovaStatsNext=0;ovaStatsFields=fields;
        memset(ovaStatsPending,0,sizeof(ovaStatsPending));memset(ovaStatsPendingValid,0,sizeof(ovaStatsPendingValid));
    }
    if(serial!=ovaStatsSerial || parts!=ovaStatsParts || part!=ovaStatsNext || fields!=ovaStatsFields)return;
    for(i=0;i<count;i++)if(ovaStatsPendingValid[rows[i][0]])return;
    for(i=0;i<count;i++) {id=rows[i][0];memcpy(ovaStatsPending[id],rows[i]+1,OVA_SCORE_FIELDS*sizeof(int));ovaStatsPendingValid[id]=qtrue;}
    ovaStatsNext++;
    if(ovaStatsNext==ovaStatsParts) {
        memcpy(cgs.ovaScoreStats,ovaStatsPending,sizeof(ovaStatsPending));
        memcpy(cgs.ovaScoreStatsValid,ovaStatsPendingValid,sizeof(ovaStatsPendingValid));
    }
}
