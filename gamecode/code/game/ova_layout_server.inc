/* Fixed filenames only. No FS work in simulation or callbacks. */
#include "../qcommon/ova_layout.h"
typedef char olConfigLimit[(CS_OVA_LAYOUTS+OL_COUNT<=MAX_CONFIGSTRINGS)?1:-1];
static int OVA_ViewAllowed(int event) {
    switch(event){
    case OL_ROUND:return OVA_ROUND_MVP_MS>0;
    case OL_MATCH:return OVA_MATCH_MVP_MS>0;
    case OL_RANK:return OVA_RANKED_MS>0;
    case OL_ACC:return ovaPolicy.accuracy!=0;
    case OL_SUMMARY:return OVA_ENABLED(OVA_MOD_STATS_UI);
    case OL_BALANCE:return OVA_ENABLED(OVA_MOD_BALANCE_UI);
    case OL_POTM:return OVA_ENABLED(OVA_MOD_POTM);
    case OL_SERIES:return OVA_ENABLED(OVA_MOD_SERIES);
    default:return 1;
    }
}
static void OVA_LoadLayouts(void) {
    static char wire[OL_COUNT][OL_BYTES];
    static char raw[2049];
    int mode=g_gametype.integer==GT_RACE?3:(!Q_stricmp(g_gameplayProfile.string,"QL_VANILLA")?2:1);
    int enabled=OVA_Option("g_ovaLayouts","1",1),i,j,n,len,space,comment,used=0,count=0;
    fileHandle_t file;
    olView_t t;
    memset(wire,0,sizeof(wire));
    if(g_gametype.integer!=GT_ELIMINATION && mode!=3)enabled=0;
    for(i=0;enabled && i<OL_COUNT;i++){
        file=0;
        len=trap_FS_FOpenFile(va("layouts/%s.layout",olNames[i]),&file,FS_READ);
        if(!file)continue;
        if(len>0 && len<(int)sizeof(raw))trap_FS_Read(raw,len,file);
        trap_FS_FCloseFile(file);
        n=space=comment=0;
        if(len>0 && len<(int)sizeof(raw))for(j=0;j<len;j++){
            int c=raw[j];
            if(c=='\n' || c=='\r')comment=0;
            if(c=='#')comment=1;
            if(comment)continue;
            if(c==' ' || c=='\n' || c=='\r' || c=='\t'){space=n!=0;continue;}
            if(c<33 || c>126 || n+space>=OL_BYTES-1){n=0;break;}
            if(space)wire[i][n++]=' ';
            space=0;wire[i][n++]=c;
        }
        wire[i][n]=0;
        if(!OL_Parse(&t,wire[i]) || ((i>=OL_ARENA || t.event>=OL_ARENA) && t.event!=i)){
            G_Printf("OVA layout %s rejected\n",olNames[i]);wire[i][0]=0;continue;
        }
        if((t.mode && t.mode!=mode) || !OVA_ViewAllowed(t.event) ||
            (mode==3 && t.event<OL_ARENA && t.event!=OL_RACE && t.event!=OL_RECORD && t.event!=OL_MESSAGE) ||
            (mode!=3 && (t.event==OL_RACE || t.event==OL_RECORD))){
            wire[i][0]=0;continue;
        }
        used+=n+1;count++;
    }
    /* Leave headroom for late players, scores and map-dependent assets. */
    if(used){
        int room=MAX_GAMESTATE_CHARS-4096;
        for(i=0;i<CS_OVA_LAYOUTS;i++){
            trap_GetConfigstring(i,raw,sizeof(raw));
            if(raw[0])room-=strlen(raw)+1;
        }
        if(used>OL_TOTAL || used>room){
            G_Printf("OVA layout budget exceeded, using built-in views\n");
            memset(wire,0,sizeof(wire));count=used=0;
        }
    }
    for(i=0;i<OL_COUNT;i++)trap_SetConfigstring(CS_OVA_LAYOUTS+i,wire[i]);
    if(enabled)G_Printf("OVA layouts: %i active, %i bytes\n",count,used);
}
