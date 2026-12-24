/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.SERVER

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
//
/*
=======================================================================

INGAME MENU

=======================================================================
*/


#include "ui_local.h"


#define INGAME_MENU_VERTICAL_SPACING	28
#define INGAME_ROW_STEP 29

#define ID_TEAM					10
#define ID_ADDBOTS				11
#define ID_REMOVEBOTS			12
#define ID_SETUP				13
#define ID_SERVERINFO			14
#define ID_LEAVEARENA			15
#define ID_RESTART				16
#define ID_QUIT					17
#define ID_RESUME				18
#define ID_TEAMORDERS			19
#define ID_VOTE                         20
#define ID_SPECTATE 23
#define ID_JOINTEAM 24
#define ID_COMMUNICATION 25
#define ID_HUD_EDITOR 26
/* Server awards are available through chat and RCON, not an ESC page. */
static void OVA_InGameMenuText(menuframework_s *menu,menutext_s *item,
                          const char *text,int id,int y,void (*event)(void *,int)) {
    item->generic.type=MTYPE_PTEXT;item->generic.x=320;item->generic.y=y;
    item->generic.id=id;item->generic.callback=event;
    item->generic.flags=QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
    item->string=(char *)text;item->style=UI_CENTER|UI_SMALLFONT;item->color=color_white;
    Menu_AddItem(menu,item);
}
#include "ova_beta090_communication_ui.inc"
#include "ova_admin_panel.inc"

typedef struct {
	menuframework_s	menu;
	menutext_s		team;
	menutext_s		setup;
	menutext_s		server;
	menutext_s		leave;
	menutext_s		restart;
	menutext_s		addbots;
	menutext_s		removebots;
	menutext_s		teamorders;
	menutext_s		quit;
	menutext_s		resume;
        menutext_s              vote,spectate,joinTeam,communication,playerName,hudEditor; /* Server-only awards have no menu item. */
} ingamemenu_t;

static ingamemenu_t s_ingame;

qboolean UI_OVAIsPauseMenu(const menuframework_s *menu) {
    return menu == &s_ingame.menu;
}
static void OVA_InGameItemDraw(void *ptr) {
    menutext_s *item=ptr;
    const menucommon_s *button = &item->generic;
    const vec4_t leave = {.298f, .0275f, .0824f, 1};
    const vec4_t idle = {.075f, .078f, .09f, .87f};
    const vec4_t focus = {.36f, .043f, .10f, 1};
    UI_OVADrawButtonPlate(button->left, button->top, button->right - button->left,
        button->bottom - button->top,
        !(button->flags & QMF_GRAYED) && Menu_ItemAtCursor(button->parent) == item ? focus :
        (button->id == ID_LEAVEARENA ? leave : idle));
    UI_DrawString(item->generic.x,item->generic.y,item->string,UI_CENTER|UI_SMALLFONT,
        item->generic.flags&QMF_GRAYED?text_color_disabled:color_white);
}
static void OVA_InGameDraw(void) {
    if (!trap_Cvar_VariableValue("cl_ovaMP4Recording")) UI_OVADrawTitleLogo();
    if (UI_OVABotsAllowed()) {
        s_ingame.addbots.generic.flags &= ~QMF_GRAYED;
        s_ingame.removebots.generic.flags &= ~QMF_GRAYED;
    } else {
        s_ingame.addbots.generic.flags |= QMF_GRAYED;
        s_ingame.removebots.generic.flags |= QMF_GRAYED;
    }
    Menu_Draw(&s_ingame.menu);
}


/*
=================
InGame_RestartAction
=================
*/
static void OVA_InGameDisconnectAction(qboolean result) {
    if(result)trap_Cmd_ExecuteText(EXEC_APPEND,"disconnect\n");
}
static void InGame_RestartAction( qboolean result ) {
	if( !result ) {
		return;
	}

	UI_PopMenu();
	trap_Cmd_ExecuteText( EXEC_APPEND, "map_restart 0\n" );
}


/*
=================
InGame_QuitAction
=================
*/
static void InGame_QuitAction( qboolean result ) {
	if( !result ) {
		return;
	}
	UI_PopMenu();
        trap_Cmd_ExecuteText( EXEC_APPEND, "quit\n" );
}


/*
=================
InGame_Event
=================
*/
static qboolean OVA_QueueMenuAvailable(void) {
    char info[MAX_INFO_STRING];uiClientState_t cs;
    trap_GetConfigString(CS_SERVERINFO,info,sizeof(info));
    if(atoi(Info_ValueForKey(info,"g_gametype"))!=GT_ELIMINATION)return qfalse;
    trap_GetClientState(&cs);
    trap_GetConfigString(CS_PLAYERS+cs.clientNum,info,sizeof(info));
    return atoi(Info_ValueForKey(info,"t"))==TEAM_SPECTATOR;
}
void InGame_Event( void *ptr, int notification ) {
	if( notification != QM_ACTIVATED ) {
		return;
	}

	switch( ((menucommon_s*)ptr)->id ) {
    case 109: UI_OVANameMenu(); break;
    case ID_COMMUNICATION: UI_OVACommunicationMenu(); break;
    case ID_HUD_EDITOR:
        UI_ForceMenuOff();
        trap_Cmd_ExecuteText(EXEC_APPEND, "hudedit\n");
        break;
    /* No awards-page menu event. */
    case ID_JOINTEAM: OVA_OpenJoinTeam(); break;
    case ID_SPECTATE: trap_Cmd_ExecuteText(EXEC_APPEND,"team spectator\n");UI_ForceMenuOff();break;
    case ID_TEAM:
        trap_Cmd_ExecuteText(EXEC_APPEND,"team auto\n");UI_ForceMenuOff();
		break;

	case ID_SETUP:
        trap_Cvar_Set("ova_titleMenuActive","0");
        /* Settings belongs directly to the match. A title page here can
         * reset the stack during a renderer restart. */
        UI_SetupMenu();
		break;

	case ID_LEAVEARENA:
        UI_ConfirmMenu("DISCONNECT FROM SERVER?",0,OVA_InGameDisconnectAction);
		break;

	case ID_RESTART:
		UI_ConfirmMenu( "RESTART ARENA?", 0, InGame_RestartAction );
		break;

	case ID_QUIT:
		UI_ConfirmMenu( "EXIT GAME?",  0, InGame_QuitAction );
		break;

	case ID_SERVERINFO:
		UI_ServerInfoMenu();
		break;

	case ID_ADDBOTS:
		UI_AddBotsMenu();
		break;

	case ID_REMOVEBOTS:
		UI_RemoveBotsMenu();
		break;

	case ID_TEAMORDERS:
		UI_TeamOrdersMenu();
		break;

	case ID_RESUME:
		UI_ForceMenuOff();
		break;
                
        case ID_VOTE:
                UI_VoteMenuMenu();
                break;
	}
}


/*
=================
InGame_MenuInit
=================
*/
void InGame_MenuInit( void ) {
	int		y;
	uiClientState_t	cs;
	char	info[MAX_INFO_STRING];
	int		team;

	memset( &s_ingame, 0 ,sizeof(ingamemenu_t) );


	s_ingame.menu.wrapAround = qtrue;
	s_ingame.menu.fullscreen = qfalse;


	//y = 96;
	y = 88;
	s_ingame.team.generic.type			= MTYPE_PTEXT;
	s_ingame.team.generic.flags			= QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
	s_ingame.team.generic.x				= 320;
	s_ingame.team.generic.y				= y;
	s_ingame.team.generic.id			= ID_TEAM;
	s_ingame.team.generic.callback		= InGame_Event; 
	s_ingame.team.string				= "START";
	s_ingame.team.color					= color_red;
	s_ingame.team.style					= UI_CENTER|UI_SMALLFONT;

	y += INGAME_MENU_VERTICAL_SPACING;
	s_ingame.addbots.generic.type		= MTYPE_PTEXT;
	s_ingame.addbots.generic.flags		= QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
	s_ingame.addbots.generic.x			= 320;
	s_ingame.addbots.generic.y			= y;
	s_ingame.addbots.generic.id			= ID_ADDBOTS;
	s_ingame.addbots.generic.callback	= InGame_Event; 
	s_ingame.addbots.string				= "ADD BOT";
	s_ingame.addbots.color				= color_red;
	s_ingame.addbots.style				= UI_CENTER|UI_SMALLFONT;
	y += INGAME_MENU_VERTICAL_SPACING;
	s_ingame.removebots.generic.type		= MTYPE_PTEXT;
	s_ingame.removebots.generic.flags		= QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
	s_ingame.removebots.generic.x			= 320;
	s_ingame.removebots.generic.y			= y;
	s_ingame.removebots.generic.id			= ID_REMOVEBOTS;
	s_ingame.removebots.generic.callback	= InGame_Event; 
	s_ingame.removebots.string				= "REMOVE BOT";
	s_ingame.removebots.color				= color_red;
	s_ingame.removebots.style				= UI_CENTER|UI_SMALLFONT;
	if( !trap_Cvar_VariableValue( "sv_running" ) || !trap_Cvar_VariableValue( "bot_enable" ) || (trap_Cvar_VariableValue( "g_gametype" ) == GT_SINGLE_PLAYER)) {
		s_ingame.removebots.generic.flags |= QMF_GRAYED;
	}

	y += INGAME_MENU_VERTICAL_SPACING;
	s_ingame.teamorders.generic.type		= MTYPE_PTEXT;
	s_ingame.teamorders.generic.flags		= QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
	s_ingame.teamorders.generic.x			= 320;
	s_ingame.teamorders.generic.y			= y;
	s_ingame.teamorders.generic.id			= ID_TEAMORDERS;
	s_ingame.teamorders.generic.callback	= InGame_Event; 
	s_ingame.teamorders.string				= "TEAM ORDERS";
	s_ingame.teamorders.color				= color_red;
	s_ingame.teamorders.style				= UI_CENTER|UI_SMALLFONT;
	if( !(trap_Cvar_VariableValue( "g_gametype" ) >= GT_TEAM) || (trap_Cvar_VariableValue( "g_gametype" ) == GT_LMS ) ) {
		s_ingame.teamorders.generic.flags |= QMF_GRAYED;
	}
	else {
		trap_GetClientState( &cs );
		trap_GetConfigString( CS_PLAYERS + cs.clientNum, info, MAX_INFO_STRING );
		team = atoi( Info_ValueForKey( info, "t" ) );
		if( team == TEAM_SPECTATOR ) {
			s_ingame.teamorders.generic.flags |= QMF_GRAYED;
		}
	}

        y += INGAME_MENU_VERTICAL_SPACING;
	s_ingame.vote.generic.type		= MTYPE_PTEXT;
	s_ingame.vote.generic.flags		= QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
	s_ingame.vote.generic.x			= 320;
	s_ingame.vote.generic.y			= y;
	s_ingame.vote.generic.id			= ID_VOTE;
	s_ingame.vote.generic.callback	= InGame_Event;
	s_ingame.vote.string				= "CALL VOTE";
	s_ingame.vote.color				= color_red;
	s_ingame.vote.style				= UI_CENTER|UI_SMALLFONT;
        trap_GetConfigString( CS_SERVERINFO, info, MAX_INFO_STRING );
        if( atoi( Info_ValueForKey(info,"g_allowVote") )==0 || trap_Cvar_VariableValue("g_gametype")==GT_SINGLE_PLAYER ) {
		s_ingame.vote.generic.flags |= QMF_GRAYED;
	}

	y += INGAME_MENU_VERTICAL_SPACING;
	s_ingame.setup.generic.type			= MTYPE_PTEXT;
	s_ingame.setup.generic.flags		= QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
	s_ingame.setup.generic.x			= 320;
	s_ingame.setup.generic.y			= y;
	s_ingame.setup.generic.id			= ID_SETUP;
	s_ingame.setup.generic.callback		= InGame_Event; 
	s_ingame.setup.string = "SETTINGS";
	s_ingame.setup.color				= color_red;
	s_ingame.setup.style				= UI_CENTER|UI_SMALLFONT;

	y += INGAME_MENU_VERTICAL_SPACING;
	s_ingame.server.generic.type		= MTYPE_PTEXT;
	s_ingame.server.generic.flags		= QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
	s_ingame.server.generic.x			= 320;
	s_ingame.server.generic.y			= y;
	s_ingame.server.generic.id			= ID_SERVERINFO;
	s_ingame.server.generic.callback	= InGame_Event; 
	s_ingame.server.string				= "SERVER INFO";
	s_ingame.server.color				= color_red;
	s_ingame.server.style				= UI_CENTER|UI_SMALLFONT;

	y += INGAME_MENU_VERTICAL_SPACING;
	s_ingame.restart.generic.type		= MTYPE_PTEXT;
	s_ingame.restart.generic.flags		= QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
	s_ingame.restart.generic.x			= 320;
	s_ingame.restart.generic.y			= y;
	s_ingame.restart.generic.id			= ID_RESTART;
	s_ingame.restart.generic.callback	= InGame_Event; 
	s_ingame.restart.string				= "RESTART ARENA";
	s_ingame.restart.color				= color_red;
	s_ingame.restart.style				= UI_CENTER|UI_SMALLFONT;
	if( !trap_Cvar_VariableValue( "sv_running" ) ) {
		s_ingame.restart.generic.flags |= QMF_GRAYED;
	}

	y += INGAME_MENU_VERTICAL_SPACING;
	s_ingame.resume.generic.type			= MTYPE_PTEXT;
	s_ingame.resume.generic.flags			= QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
	s_ingame.resume.generic.x				= 320;
	s_ingame.resume.generic.y				= y;
	s_ingame.resume.generic.id				= ID_RESUME;
	s_ingame.resume.generic.callback		= InGame_Event; 
	s_ingame.resume.string					= "RESUME GAME";
	s_ingame.resume.color					= color_red;
	s_ingame.resume.style					= UI_CENTER|UI_SMALLFONT;

	y += INGAME_MENU_VERTICAL_SPACING;
	s_ingame.leave.generic.type			= MTYPE_PTEXT;
	s_ingame.leave.generic.flags		= QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
	s_ingame.leave.generic.x			= 320;
	s_ingame.leave.generic.y			= y;
	s_ingame.leave.generic.id			= ID_LEAVEARENA;
	s_ingame.leave.generic.callback		= InGame_Event; 
	s_ingame.leave.string				= "DISCONNECT...";
	s_ingame.leave.color				= color_red;
	s_ingame.leave.style				= UI_CENTER|UI_SMALLFONT;

	y += INGAME_MENU_VERTICAL_SPACING;
	s_ingame.quit.generic.type			= MTYPE_PTEXT;
	s_ingame.quit.generic.flags			= QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
	s_ingame.quit.generic.x				= 320;
	s_ingame.quit.generic.y				= y;
	s_ingame.quit.generic.id			= ID_QUIT;
	s_ingame.quit.generic.callback		= InGame_Event; 
	s_ingame.quit.string				= "EXIT GAME";
	s_ingame.quit.color					= color_red;
	s_ingame.quit.style					= UI_CENTER|UI_SMALLFONT;

	/* Both columns share the same row positions below the logo. */
    s_ingame.team.string="JOIN GAME";
    s_ingame.menu.draw=OVA_InGameDraw;
    s_ingame.resume.generic.y=OVA_TITLE_FIRST_ROW_Y;
    s_ingame.setup.generic.y=OVA_TITLE_FIRST_ROW_Y+INGAME_ROW_STEP;
    s_ingame.vote.generic.y=OVA_TITLE_FIRST_ROW_Y+2*INGAME_ROW_STEP;
    s_ingame.server.generic.y=OVA_TITLE_FIRST_ROW_Y+3*INGAME_ROW_STEP;
    s_ingame.team.generic.y=OVA_TITLE_FIRST_ROW_Y;
    Menu_AddItem(&s_ingame.menu,&s_ingame.resume);
    Menu_AddItem(&s_ingame.menu,&s_ingame.setup);
    Menu_AddItem(&s_ingame.menu,&s_ingame.vote);
    Menu_AddItem(&s_ingame.menu,&s_ingame.server);
    OVA_InGameMenuText(&s_ingame.menu,&s_ingame.communication,"COMMUNICATION",ID_COMMUNICATION,OVA_TITLE_FIRST_ROW_Y+4*INGAME_ROW_STEP,InGame_Event);
    Menu_AddItem(&s_ingame.menu,&s_ingame.team);
    OVA_InGameMenuText(&s_ingame.menu,&s_ingame.spectate,"SPECTATE",ID_SPECTATE,OVA_TITLE_FIRST_ROW_Y+INGAME_ROW_STEP,InGame_Event);
    OVA_InGameMenuText(&s_ingame.menu,&s_ingame.joinTeam,"JOIN TEAM",ID_JOINTEAM,OVA_TITLE_FIRST_ROW_Y+2*INGAME_ROW_STEP,InGame_Event);
    if(!OVA_TeamChoiceAvailable())s_ingame.joinTeam.generic.flags|=QMF_GRAYED;
    /* No graphical awards/statistics navigation. */
    OVA_InGameMenuText(&s_ingame.menu,&s_ingame.hudEditor,"HUD EDITOR",ID_HUD_EDITOR,OVA_TITLE_FIRST_ROW_Y+3*INGAME_ROW_STEP,InGame_Event);
    OVA_InGameMenuText(&s_ingame.menu,&s_ingame.playerName,"PLAYER NAME",109,OVA_TITLE_FIRST_ROW_Y+4*INGAME_ROW_STEP,InGame_Event);
    Menu_AddItem(&s_ingame.menu,&s_ingame.leave);
    Menu_AddItem(&s_ingame.menu,&s_ingame.addbots);
    Menu_AddItem(&s_ingame.menu,&s_ingame.removebots);
    {
        const int halfWidth = UI_OVATitleLogoHalfWidth();
        const int left = 320-halfWidth, right = 320+halfWidth;
        const int columnWidth = halfWidth-20, footerWidth = 104;
        int i;
        for(i=0;i<s_ingame.menu.nitems;i++) {
            menucommon_s *item=s_ingame.menu.items[i];
            int width=columnWidth;
            item->left=i<5 ? left : right-width;
            switch(item->id) {
                case ID_LEAVEARENA:
                case ID_ADDBOTS:
                case ID_REMOVEBOTS:
                    width=footerWidth;
                    item->y=430;
                    if(item->id==ID_LEAVEARENA)item->left=left;
                    else if(item->id==ID_REMOVEBOTS)item->left=right-footerWidth;
                    else item->left=right-2*footerWidth-8;
                    break;
            }
            item->right=item->left+width;
            item->x=(item->left+item->right)/2;
            item->top=item->y-5;item->bottom=item->top+28;
            item->flags|=QMF_NODEFAULTINIT;item->ownerdraw=OVA_InGameItemDraw;
        }
    }
}




/*
=================
UI_InGameMenu
=================
*/
qboolean UI_OVAInGameRoot(void) {
    return uis.menusp>0 && uis.stack[0]==&s_ingame.menu;
}
void UI_InGameMenu( void ) {
    /* Intro input gating belongs to the title, never to match menus. */
    trap_Cvar_Set("ova_titleMenuActive","0"); /* OVA119_INGAME_INPUT_CONTEXT */
	// force as top level menu
	uis.menusp = 0;  

	// set menu cursor to a nice location
	uis.cursorx = 319;
	uis.cursory = 80;

	InGame_MenuInit();
	UI_PushMenu( &s_ingame.menu );
}
