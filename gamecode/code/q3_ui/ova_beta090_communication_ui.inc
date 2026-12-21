/* Personal reception settings, distinct from server administration. The server
 * owns preferences and mute masks; the UI only displays its acknowledged state. */
static struct {
    menuframework_s menu;
    menutext_s title,mute,sounds,refresh,back;
    menulist_s player;
    int slots[MAX_CLIENTS],count;
    char labels[MAX_CLIENTS][80],infos[MAX_CLIENTS][MAX_INFO_STRING];
    const char *names[MAX_CLIENTS+1];
    const char *notice;
} ovaCommunicationMenu;
static void OVA_CommunicationRoster(void) {
    uiClientState_t cs;char info[MAX_INFO_STRING],name[OVA_NAME_PLAIN_CAPACITY];int i,n;
    trap_GetClientState(&cs);
    ovaCommunicationMenu.count=0;ovaCommunicationMenu.player.curvalue=0;
    for(i=0;i<=MAX_CLIENTS;i++)ovaCommunicationMenu.names[i]=NULL;
    for(i=0;i<MAX_CLIENTS;i++) {
        if(i==cs.clientNum)continue;
        trap_GetConfigString(CS_PLAYERS+i,info,sizeof(info));
        if(!info[0])continue;
        n=ovaCommunicationMenu.count++;
        Q_strncpyz(ovaCommunicationMenu.infos[n],info,sizeof(ovaCommunicationMenu.infos[n]));
        OVA_TextPlain(name,sizeof(name),Info_ValueForKey(info,"n"));
        Com_sprintf(ovaCommunicationMenu.labels[n],sizeof(ovaCommunicationMenu.labels[n]),"%i: %s",i,name);
        ovaCommunicationMenu.slots[n]=i;ovaCommunicationMenu.names[n]=ovaCommunicationMenu.labels[n];
    }
    if(!ovaCommunicationMenu.count)ovaCommunicationMenu.names[0]="No other players";
    ovaCommunicationMenu.player.numitems=ovaCommunicationMenu.count?ovaCommunicationMenu.count:1;
    ovaCommunicationMenu.notice="Mute affects received global/team chat and voice.";
}
static int OVA_CommunicationSelection(void) {
    char info[MAX_INFO_STRING];int n=ovaCommunicationMenu.player.curvalue,slot;
    if(n<0 || n>=ovaCommunicationMenu.count)return -1;
    slot=ovaCommunicationMenu.slots[n];
    trap_GetConfigString(CS_PLAYERS+slot,info,sizeof(info));
    if(!info[0] || strcmp(info,ovaCommunicationMenu.infos[n]))return -1;
    return slot;
}
static qboolean OVA_CommunicationBits(char *bits) {
    int i;trap_Cvar_VariableStringBuffer("cg_ovaMutedPlayers",bits,MAX_CLIENTS+1);
    if(strlen(bits)!=MAX_CLIENTS)return qfalse;
    for(i=0;i<MAX_CLIENTS;i++)if(bits[i]!='0' && bits[i]!='1')return qfalse;
    return qtrue;
}
static void OVA_CommunicationEvent(void *ptr,int event) {
    char bits[MAX_CLIENTS+1],command[40];int id,slot;
    if(event!=QM_ACTIVATED)return;
    id=((menucommon_s*)ptr)->id;
    if(id==4){UI_PopMenu();return;}
    if(id==3){OVA_CommunicationRoster();trap_Cmd_ExecuteText(EXEC_APPEND,"commstate\n");return;}
    if(!OVA_CommunicationBits(bits)) {
        ovaCommunicationMenu.notice="Waiting for server settings. Use Refresh if needed.";return;
    }
    if(id==1) {
        slot=OVA_CommunicationSelection();
        if(slot<0){ovaCommunicationMenu.notice="Player list changed. Select Refresh players.";return;}
        Com_sprintf(command,sizeof(command),bits[slot]=='1'?"unmute %i\n":"mute %i\n",slot);
        trap_Cmd_ExecuteText(EXEC_APPEND,command);
    } else if(id==2)trap_Cmd_ExecuteText(EXEC_APPEND,"commsounds\n");
}
static void OVA_CommunicationDraw(void) {
    char bits[MAX_CLIENTS+1];int slot=OVA_CommunicationSelection();
    qboolean ready=OVA_CommunicationBits(bits);
    ovaCommunicationMenu.mute.string=slot>=0 && ready && bits[slot]=='1'?"Unmute selected player":"Mute selected player";
    if(slot<0 || !ready)ovaCommunicationMenu.mute.generic.flags|=QMF_GRAYED;
    else ovaCommunicationMenu.mute.generic.flags&=~QMF_GRAYED;
    if(!ready)ovaCommunicationMenu.sounds.generic.flags|=QMF_GRAYED;
    else ovaCommunicationMenu.sounds.generic.flags&=~QMF_GRAYED;
    ovaCommunicationMenu.sounds.string=trap_Cvar_VariableValue("cg_ovaFunSounds")>0?"Funsound reception: ON":"Funsound reception: OFF";
    Menu_Draw(&ovaCommunicationMenu.menu);
    UI_DrawString(320,324,ovaCommunicationMenu.notice,UI_CENTER|UI_SMALLFONT,color_white);
    UI_DrawString(320,350,"Saved for this server and player identity.",UI_CENTER|UI_SMALLFONT,color_white);
}
void UI_OVACommunicationMenu(void) {
    uiClientState_t cs;trap_GetClientState(&cs);
    if(cs.connState!=CA_ACTIVE)return;
    memset(&ovaCommunicationMenu,0,sizeof(ovaCommunicationMenu));
    ovaCommunicationMenu.menu.fullscreen=qfalse;ovaCommunicationMenu.menu.wrapAround=qtrue;
    ovaCommunicationMenu.menu.draw=OVA_CommunicationDraw;
    OVA_InGameMenuText(&ovaCommunicationMenu.menu,&ovaCommunicationMenu.title,"COMMUNICATION",0,76,(void (*)(void *,int))0);
    ovaCommunicationMenu.title.generic.flags=QMF_INACTIVE;
    OVA_CommunicationRoster();
    ovaCommunicationMenu.player.generic.type=MTYPE_SPINCONTROL;
    ovaCommunicationMenu.player.generic.name="Player:";
    ovaCommunicationMenu.player.generic.x=230;ovaCommunicationMenu.player.generic.y=138;
    ovaCommunicationMenu.player.itemnames=ovaCommunicationMenu.names;
    Menu_AddItem(&ovaCommunicationMenu.menu,&ovaCommunicationMenu.player);
    OVA_InGameMenuText(&ovaCommunicationMenu.menu,&ovaCommunicationMenu.mute,"Mute selected player",1,190,OVA_CommunicationEvent);
    OVA_InGameMenuText(&ovaCommunicationMenu.menu,&ovaCommunicationMenu.sounds,"Funsound reception",2,230,OVA_CommunicationEvent);
    OVA_InGameMenuText(&ovaCommunicationMenu.menu,&ovaCommunicationMenu.refresh,"Refresh players",3,270,OVA_CommunicationEvent);
    OVA_InGameMenuText(&ovaCommunicationMenu.menu,&ovaCommunicationMenu.back,"Back",4,412,OVA_CommunicationEvent);
    trap_Cmd_ExecuteText(EXEC_APPEND,"commstate\n");
    UI_PushMenu(&ovaCommunicationMenu.menu);
}
#include "ova_phasea_choice_menu.h"
static struct {menuframework_s menu;menutext_s title,red,blue,back;} ovaJoinTeam;
static void OVA_JoinTeamEvent(void *ptr,int event) {
    int id;if(event!=QM_ACTIVATED)return;id=((menucommon_s*)ptr)->id;
    if(id==3){UI_PopMenu();return;}
    if(id!=1 && id!=2)return;
    trap_Cmd_ExecuteText(EXEC_APPEND,id==1?"team red\n":"team blue\n");
    UI_ForceMenuOff();
}
static qboolean OVA_TeamChoiceAvailable(void) {
    char info[MAX_INFO_STRING];int gt;
    trap_GetConfigString(CS_SERVERINFO,info,sizeof(info));
    gt=atoi(Info_ValueForKey(info,"g_gametype"));
    return gt==GT_TEAM || gt==GT_CTF || gt==GT_1FCTF || gt==GT_OBELISK ||
        gt==GT_HARVESTER || gt==GT_ELIMINATION || gt==GT_CTF_ELIMINATION || gt==GT_DOMINATION;
}
static int ovaJoinTeamCurrent;
static void OVA_JoinTeamRowDraw(void *ptr) {
    OVA_ChoiceDraw(ptr,((menucommon_s*)ptr)->id==ovaJoinTeamCurrent);
}
static void OVA_JoinTeamDraw(void) {
    uiClientState_t state;char info[MAX_INFO_STRING];ovaJoinTeamCurrent=0;
    trap_GetClientState(&state);
    if(state.clientNum>=0 && state.clientNum<MAX_CLIENTS){
        trap_GetConfigString(CS_PLAYERS+state.clientNum,info,sizeof(info));
        if(*info)ovaJoinTeamCurrent=atoi(Info_ValueForKey(info,"t"));
    }
    Menu_Draw(&ovaJoinTeam.menu);
}
static void OVA_OpenJoinTeam(void) {
    if(!OVA_TeamChoiceAvailable())return;
    memset(&ovaJoinTeam,0,sizeof(ovaJoinTeam));
    ovaJoinTeam.menu.fullscreen=qfalse;ovaJoinTeam.menu.wrapAround=qtrue;
    OVA_InGameMenuText(&ovaJoinTeam.menu,&ovaJoinTeam.title,"JOIN TEAM",0,76,(void (*)(void *,int))0);
    ovaJoinTeam.title.generic.flags=QMF_INACTIVE;
    OVA_InGameMenuText(&ovaJoinTeam.menu,&ovaJoinTeam.red,"Red",1,172,OVA_JoinTeamEvent);
    OVA_InGameMenuText(&ovaJoinTeam.menu,&ovaJoinTeam.blue,"Blue",2,216,OVA_JoinTeamEvent);
    OVA_InGameMenuText(&ovaJoinTeam.menu,&ovaJoinTeam.back,"Back",3,412,OVA_JoinTeamEvent);
    OVA_ChoiceMenu(&ovaJoinTeam.menu,&ovaJoinTeam.title,-1);
    ovaJoinTeam.red.generic.ownerdraw=ovaJoinTeam.blue.generic.ownerdraw=OVA_JoinTeamRowDraw;
    ovaJoinTeam.menu.draw=OVA_JoinTeamDraw;
    UI_PushMenu(&ovaJoinTeam.menu);
}
