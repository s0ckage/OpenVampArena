/* Existing vote menu, extended through the same authoritative majority path. */
#include "ova_phasea_choice_menu.h"
#define OVA_VOTE_COUNT(a) ((int)(sizeof(a)/sizeof((a)[0])))
#include "ova_runtime119_preround_values.h"
static struct {menuframework_s menu;menutext_s title,options[14],back,empty;int allowed,reason;qboolean randomMap;} ovaVoteMenu;
#include "ova_beta092_vote_status.h"
static struct {
    menuframework_s menu;menutext_s title,values[8],back;
    int kind,count,numbers[8];char labels[8][24];
} ovaVoteValues;
static const char *ovaVoteCommands[]={"elimination_activewarmup","g_maxTeamSize","g_preroundShooting","g_ovaBalanceEnable","g_teamBalance","g_teleMissiles","g_pushGrenades","hitbox"};
static const char *ovaVoteTitles[]={"PREROUND SECONDS","TEAM SIZE","PREROUND SHOOTING","AUTO BALANCE","AUTO EVEN TEAMS","SHOOT THROUGH TELEPORTERS","JUMPPAD GRENADES","HITBOXES"};
static void OVA_VoteText(menutext_s *item,const char *label,int y,int id,void (*callback)(void *,int)) {
    item->generic.type=MTYPE_PTEXT;item->generic.flags=QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
    item->generic.x=320;item->generic.y=y;item->generic.id=id;item->generic.callback=callback;
    item->string=(char *)label;item->color=color_white;item->style=UI_CENTER|UI_SMALLFONT;
}
static void OVA_VoteBack(void *ptr,int event){if(event==QM_ACTIVATED)UI_PopMenu();}
static void OVA_VoteValueEvent(void *ptr,int event) {
    int reason,allowed,index=((menucommon_s *)ptr)->id;
    const int flags[]={VF_preround,VF_teamSize,VF_preroundShooting,VF_autoBalance,VF_autoEven,VF_teleMissiles,VF_pushGrenades,VF_hitbox};
    if(event!=QM_ACTIVATED || index<0 || index>=ovaVoteValues.count)return;
    allowed=OVA_VoteAvailability(&reason);
    if(!(allowed&flags[ovaVoteValues.kind]))return;
    trap_Cmd_ExecuteText(EXEC_APPEND,va("callvote %s %i\n",ovaVoteCommands[ovaVoteValues.kind],ovaVoteValues.numbers[index]));
    UI_ForceMenuOff();
}
static void OVA_VoteValueMenu(int kind) {
    char info[BIG_INFO_STRING];int i;
    if(kind<0 || kind>=OVA_VOTE_COUNT(ovaVoteCommands))return;
    memset(&ovaVoteValues,0,sizeof(ovaVoteValues));ovaVoteValues.kind=kind;
    if(!kind){
        trap_GetConfigString(CS_SYSTEMINFO,info,sizeof(info));
        ovaVoteValues.count=OVA_ParsePreRoundValues(Info_ValueForKey(info,"g_votePreRoundValues"),ovaVoteValues.numbers);
    }else if(kind==1){ovaVoteValues.count=8;for(i=0;i<8;i++)ovaVoteValues.numbers[i]=i+1;}
    else {ovaVoteValues.count=2;ovaVoteValues.numbers[0]=0;ovaVoteValues.numbers[1]=1;}
    ovaVoteValues.menu.wrapAround=qtrue;
    OVA_VoteText(&ovaVoteValues.title,ovaVoteTitles[kind],40,-1,0);ovaVoteValues.title.generic.flags=QMF_INACTIVE;
    Menu_AddItem(&ovaVoteValues.menu,&ovaVoteValues.title);
    for(i=0;i<ovaVoteValues.count;i++){
        if(kind==0)Com_sprintf(ovaVoteValues.labels[i],sizeof(ovaVoteValues.labels[i]),"%i seconds",ovaVoteValues.numbers[i]);
        else if(kind==1)Com_sprintf(ovaVoteValues.labels[i],sizeof(ovaVoteValues.labels[i]),"%i per team",ovaVoteValues.numbers[i]);
        else if(kind==7)Q_strncpyz(ovaVoteValues.labels[i],i?"NEW - QUAKE ZERO":"OLD - Q3E",sizeof(ovaVoteValues.labels[i]));
        else Q_strncpyz(ovaVoteValues.labels[i],i?"ON":"OFF",sizeof(ovaVoteValues.labels[i]));
        OVA_VoteText(&ovaVoteValues.values[i],ovaVoteValues.labels[i],100+i*36,i,OVA_VoteValueEvent);
        Menu_AddItem(&ovaVoteValues.menu,&ovaVoteValues.values[i]);
    }
    OVA_VoteText(&ovaVoteValues.back,"BACK",435,100,OVA_VoteBack);Menu_AddItem(&ovaVoteValues.menu,&ovaVoteValues.back);OVA_ChoiceMenu(&ovaVoteValues.menu,&ovaVoteValues.title,-1);UI_PushMenu(&ovaVoteValues.menu);
}
static void OVA_VoteEvent(void *ptr,int event) {
    const int flags[]={VF_map,VF_map_restart,VF_clientkick,VF_preround,VF_teamSize,VF_preroundShooting,VF_balance,VF_autoBalance,VF_autoEven,VF_teleMissiles,VF_pushGrenades,VF_moveplayer,VF_normalWarmup,VF_hitbox};
    int reason,id=((menucommon_s *)ptr)->id;
    if(event!=QM_ACTIVATED || id<0 || id>=OVA_VOTE_COUNT(flags))return;
    if(!(OVA_VoteAvailability(&reason)&flags[id]) &&
       (id!=0 || !UI_CanVoteRandomMap(reason)))return;
    switch(id){
    case 0:UI_VoteMapMenu();break;
    case 1:trap_Cmd_ExecuteText(EXEC_APPEND,"callvote map_restart\n");UI_ForceMenuOff();break;
    case 2:UI_VoteKickMenu();break;
    case 3:OVA_VoteValueMenu(0);break;
    case 4:OVA_VoteValueMenu(1);break;
    case 5:OVA_VoteValueMenu(2);break;
    case 6:trap_Cmd_ExecuteText(EXEC_APPEND,"callvote balance\n");UI_ForceMenuOff();break;
    case 7:OVA_VoteValueMenu(3);break;
    case 8:OVA_VoteValueMenu(4);break;
    case 9:OVA_VoteValueMenu(5);break;
    case 10:OVA_VoteValueMenu(6);break;
    case 11:UI_VoteMovePlayerMenu();break;
    case 13:OVA_VoteValueMenu(7);break;
    case 12:trap_Cmd_ExecuteText(EXEC_APPEND,"callvote normalwarmup\n");UI_ForceMenuOff();break;
    }
}
static void OVA_RebuildVoteMenu(int allowed,int reason) {
    static const char *labels[]={"VOTE MAP","RESTART MAP","KICK PLAYER","PREROUND SECONDS","TEAM SIZE","PREROUND SHOOTING","BALANCE TEAMS NOW","AUTO BALANCE","AUTO EVEN TEAMS","SHOOT THROUGH TELEPORTERS","JUMPPAD GRENADES","MOVE PLAYER","NORMAL WARMUP","HITBOXES"};
    const int flags[]={VF_map,VF_map_restart,VF_clientkick,VF_preround,VF_teamSize,VF_preroundShooting,VF_balance,VF_autoBalance,VF_autoEven,VF_teleMissiles,VF_pushGrenades,VF_moveplayer,VF_normalWarmup,VF_hitbox};
    int i,row=0;
    memset(&ovaVoteMenu,0,sizeof(ovaVoteMenu));ovaVoteMenu.menu.wrapAround=qtrue;
    ovaVoteMenu.allowed=allowed;ovaVoteMenu.reason=reason;
    ovaVoteMenu.randomMap=UI_CanVoteRandomMap(reason);
    OVA_VoteText(&ovaVoteMenu.title,"CALL VOTE",40,-1,0);ovaVoteMenu.title.generic.flags=QMF_INACTIVE;Menu_AddItem(&ovaVoteMenu.menu,&ovaVoteMenu.title);
    for(i=0;i<OVA_VOTE_COUNT(labels);i++)if((allowed&flags[i]) || (i==0 && ovaVoteMenu.randomMap)){
        OVA_VoteText(&ovaVoteMenu.options[i],labels[i],72+row++*24,i,OVA_VoteEvent);
        Menu_AddItem(&ovaVoteMenu.menu,&ovaVoteMenu.options[i]);
    }
    if(!row){OVA_VoteText(&ovaVoteMenu.empty,OVA_VoteReason(reason),190,-1,0);ovaVoteMenu.empty.generic.flags=QMF_INACTIVE;Menu_AddItem(&ovaVoteMenu.menu,&ovaVoteMenu.empty);}
    OVA_VoteText(&ovaVoteMenu.back,"BACK",435,100,OVA_VoteBack);Menu_AddItem(&ovaVoteMenu.menu,&ovaVoteMenu.back);OVA_ChoiceMenu(&ovaVoteMenu.menu,&ovaVoteMenu.title,-1);
}
static void OVA_DrawVoteMenu(void) {
    int reason,allowed=OVA_VoteAvailability(&reason),id=100,i;
    menucommon_s *cursor=Menu_ItemAtCursor(&ovaVoteMenu.menu);
    if(cursor)id=cursor->id;
    if(allowed!=ovaVoteMenu.allowed || reason!=ovaVoteMenu.reason || UI_CanVoteRandomMap(reason)!=ovaVoteMenu.randomMap) {
        OVA_RebuildVoteMenu(allowed,reason);ovaVoteMenu.menu.draw=OVA_DrawVoteMenu;
        Menu_SetCursorToItem(&ovaVoteMenu.menu,&ovaVoteMenu.back);
        for(i=0;i<ovaVoteMenu.menu.nitems;i++) {
            menucommon_s *item=ovaVoteMenu.menu.items[i];
            if(item->id==id && !(item->flags&QMF_INACTIVE))Menu_SetCursorToItem(&ovaVoteMenu.menu,item);
        }
    }
    Menu_Draw(&ovaVoteMenu.menu);
}
static qboolean OVA_EliminationVoteMenu(void) {
    char info[MAX_INFO_STRING];int reason,allowed;
    trap_GetConfigString(CS_SERVERINFO,info,sizeof(info));
    if(atoi(Info_ValueForKey(info,"g_gametype"))!=GT_ELIMINATION &&
       atoi(Info_ValueForKey(info,"g_gametype"))!=GT_RACE)return qfalse;
    allowed=OVA_VoteAvailability(&reason);OVA_RebuildVoteMenu(allowed,reason);
    ovaVoteMenu.menu.draw=OVA_DrawVoteMenu;UI_PushMenu(&ovaVoteMenu.menu);return qtrue;
}
