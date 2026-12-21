/*
===========================================================================
Copyright (C) 2009 Poul Sander

This file is part of the Open Arena source code.

Open Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Open Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Open Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

#include "ui_local.h"
#include "ova_phasea_choice_menu.h"


#define ART_BACK0			"menu/art_blueish/back_0"
#define ART_BACK1			"menu/art_blueish/back_1"
#define ART_FIGHT0			"menu/art_blueish/accept_0"
#define ART_FIGHT1			"menu/art_blueish/accept_1"
#define ART_BACKGROUND                  "menu/art_blueish/addbotframe"
#define ART_ARROWS			"menu/art_blueish/arrows_vert_0"
#define ART_ARROWUP			"menu/art_blueish/arrows_vert_top"
#define ART_ARROWDOWN                   "menu/art_blueish/arrows_vert_bot"

#include "../game/ova_client_identity.h"

#define ID_BACK				10
#define ID_GO				11
#define ID_LIST				12
#define ID_UP				13
#define ID_DOWN				14
#define ID_PLAYERNAME0			20
#define ID_PLAYERNAME1			21
#define ID_PLAYERNAME2			22
#define ID_PLAYERNAME3			23
#define ID_PLAYERNAME4			24
#define ID_PLAYERNAME5			25
#define ID_PLAYERNAME6			26
#define ID_PLAYERNAME7			27
#define ID_PLAYERNAME8			28
#define ID_PLAYERNAME9			29
#define SIZE_OF_LIST                    10
//#define ID_PLAYERNAME10			30

#define VOTEKICK_MENU_VERTICAL_SPACING	20

typedef struct {
    int id;
    char name[OVA_NAME_PLAIN_CAPACITY];
    char info[MAX_INFO_STRING];
} player;

typedef struct {
	menuframework_s	menu;
	menubitmap_s	arrows;
        menutext_s		banner;
	menubitmap_s	up;
	menubitmap_s	down;
	menutext_s	players[SIZE_OF_LIST];
	menubitmap_s	go;
	menubitmap_s	back;

	int		numPlayers;
	int		selected;
    qboolean refreshed;
    qboolean movePlayer;
        int             startIndex;
        player          players_profiles[MAX_CLIENTS];
} votemenu_kick_t;

static votemenu_kick_t	s_votemenu_kick;
static void OVA_VoteKickLayout(void);

void UI_VoteKickMenuInternal( void );
static void setKickMenutext(menutext_s *menu,int y,int id,qboolean active,char *text);

static void populatePlayerList( void ) {
    int i;
    char playerinfo[MAX_INFO_STRING];
    uiClientState_t state;
    trap_GetClientState(&state);
    s_votemenu_kick.numPlayers = 0;

    for(i=0;i<MAX_CLIENTS;i++) {
        trap_GetConfigString( CS_PLAYERS + i, playerinfo, MAX_INFO_STRING );
        if(playerinfo[0] && (!s_votemenu_kick.movePlayer || i != state.clientNum)) {
            player *entry = &s_votemenu_kick.players_profiles[s_votemenu_kick.numPlayers];
            entry->id = i;
            OVA_PlainPlayerName(entry->name, sizeof(entry->name), Info_ValueForKey(playerinfo, "n"));
            Q_strncpyz(s_votemenu_kick.players_profiles[s_votemenu_kick.numPlayers].info,playerinfo,MAX_INFO_STRING);
            s_votemenu_kick.numPlayers++;
        }
    }
}

/*
=================
VoteKickMenu_Event
=================
*/
static struct {
    menuframework_s menu;
    menutext_s title, groups[3], back;
    unsigned int epoch, serial;
    int slot, currentTeam;
} voteMove;

static void VoteMoveTeamEvent(void *ptr, int event) {
    const char *teams[] = { "red", "blue", "spectator" };
    const int row = ((menucommon_s *)ptr)->id;
    if (event != QM_ACTIVATED) return;
    if (row == ID_BACK) {
        UI_PopMenu();
        return;
    }
    if (row < 0 || row >= 3 || voteMove.currentTeam < TEAM_RED ||
        voteMove.currentTeam > TEAM_SPECTATOR || voteMove.currentTeam == TEAM_RED + row) {
        return;
    }
    trap_Cmd_ExecuteText(EXEC_INSERT, va("cmd callvote moveplayer %d %u:%u %s %s\n",
        voteMove.slot, voteMove.epoch, voteMove.serial, teams[row],
        teams[voteMove.currentTeam - TEAM_RED]));
    UI_ForceMenuOff();
}

static void VoteMoveSelectTeam(int slot, const char *info) {
    const char *groups[] = { "RED TEAM", "BLUE TEAM", "SPECTATORS" };
    unsigned int serial, epoch;
    char system[BIG_INFO_STRING];
    int i, team = atoi(Info_ValueForKey(info, "t"));

    if (!OVA_ParseBotSerial(Info_ValueForKey(info, "ci"), &serial) &&
        !OVA_ParseBotSerial(Info_ValueForKey(info, "bi"), &serial)) {
        return;
    }
    trap_GetConfigString(CS_SYSTEMINFO, system, sizeof(system));
    if (!OVA_ParseBotGeneration(Info_ValueForKey(system, "sv_serverid"), &epoch) ||
        team < TEAM_RED || team > TEAM_SPECTATOR) {
        return;
    }

    memset(&voteMove, 0, sizeof(voteMove));
    voteMove.slot = slot;
    voteMove.currentTeam = team;
    voteMove.epoch = epoch;
    voteMove.serial = serial;
    voteMove.menu.wrapAround = qtrue;
    setKickMenutext(&voteMove.title, 40, -1, qfalse, "MOVE PLAYER TO");
    Menu_AddItem(&voteMove.menu, &voteMove.title);
    for (i = 0; i < 3; i++) {
        setKickMenutext(&voteMove.groups[i], 143 + i * 48, i, TEAM_RED + i != team, (char *)groups[i]);
        voteMove.groups[i].generic.callback = VoteMoveTeamEvent;
        Menu_AddItem(&voteMove.menu, &voteMove.groups[i]);
    }
    setKickMenutext(&voteMove.back, 420, ID_BACK, qtrue, "BACK");
    voteMove.back.generic.callback = VoteMoveTeamEvent;
    Menu_AddItem(&voteMove.menu, &voteMove.back);
    OVA_ChoiceMenu(&voteMove.menu, &voteMove.title, -1);
    UI_PushMenu(&voteMove.menu);
}

static void VoteKickMenu_Event( void* ptr, int event )
{
    int index;char info[MAX_INFO_STRING];
	switch (((menucommon_s*)ptr)->id)
	{
            case ID_BACK:
		if (event != QM_ACTIVATED)
                    return;
                UI_PopMenu();
                break;
            case ID_GO:
                if( event != QM_ACTIVATED ) {
                    return;
                }
                index=s_votemenu_kick.selected-ID_PLAYERNAME0+s_votemenu_kick.startIndex;
                if(s_votemenu_kick.selected<ID_PLAYERNAME0 || s_votemenu_kick.selected>ID_PLAYERNAME9 || index<0 || index>=s_votemenu_kick.numPlayers)return;
                trap_GetConfigString(CS_PLAYERS+s_votemenu_kick.players_profiles[index].id,info,sizeof(info));
                if(!*info || strcmp(info,s_votemenu_kick.players_profiles[index].info)){
                    populatePlayerList();
                    if (s_votemenu_kick.startIndex > s_votemenu_kick.numPlayers - SIZE_OF_LIST)
                        s_votemenu_kick.startIndex = s_votemenu_kick.numPlayers > SIZE_OF_LIST ?
                            s_votemenu_kick.numPlayers - SIZE_OF_LIST : 0;
                    s_votemenu_kick.selected = 0;
                    s_votemenu_kick.refreshed = qtrue;
                    UI_VoteKickMenuInternal();
                    Menu_SetCursorToItem(&s_votemenu_kick.menu, &s_votemenu_kick.back);
                    return;
                }
                if (s_votemenu_kick.movePlayer) {
                    VoteMoveSelectTeam(s_votemenu_kick.players_profiles[index].id, info);
                    return;
                }
                trap_Cmd_ExecuteText( EXEC_APPEND, va("callvote clientkick %d",s_votemenu_kick.players_profiles[(s_votemenu_kick.selected-20)+s_votemenu_kick.startIndex].id) );
                UI_ForceMenuOff();
                break;
            default:
                if( event != QM_ACTIVATED ) {
                    return;
                }
                index=((menucommon_s*)ptr)->id-ID_PLAYERNAME0+s_votemenu_kick.startIndex;
                if(((menucommon_s*)ptr)->id<ID_PLAYERNAME0 || ((menucommon_s*)ptr)->id>ID_PLAYERNAME9 || index<0 || index>=s_votemenu_kick.numPlayers)return;
                if(s_votemenu_kick.selected != ((menucommon_s*)ptr)->id) {
                    s_votemenu_kick.selected = ((menucommon_s*)ptr)->id;
                    s_votemenu_kick.refreshed = qfalse;
                    UI_VoteKickMenuInternal();
                }
                break;
         }
}

/*
=================
UI_VoteKickMenu_UpEvent
=================
*/
static void UI_VoteKickMenu_UpEvent( void* ptr, int event ) {
	if (event != QM_ACTIVATED) {
		return;
	}

	if( s_votemenu_kick.startIndex > 0 ) {
            s_votemenu_kick.startIndex--;
	}

        s_votemenu_kick.selected=0;
        UI_VoteKickMenuInternal();
}

/*
=================
UI_VoteKickMenu_DownEvent
=================
*/
static void UI_VoteKickMenu_DownEvent( void* ptr, int event ) {
	if (event != QM_ACTIVATED) {
		return;
	}

	if( s_votemenu_kick.startIndex+SIZE_OF_LIST < s_votemenu_kick.numPlayers ) {
            s_votemenu_kick.startIndex++;
	}

        s_votemenu_kick.selected=0;
        UI_VoteKickMenuInternal();
}

/*
=================
UI_VoteKickMenu_Draw
=================
*/
static void UI_VoteKickMenu_Draw(void) {
    char status[128];Menu_Draw(&s_votemenu_kick.menu);
    if(s_votemenu_kick.refreshed)Q_strncpyz(status,"PLAYER LIST UPDATED",sizeof(status));
    else if(!s_votemenu_kick.numPlayers)Q_strncpyz(status,"NO PLAYERS AVAILABLE",sizeof(status));
    else Com_sprintf(status,sizeof(status),"%i-%i / %i",s_votemenu_kick.startIndex+1,(s_votemenu_kick.startIndex+SIZE_OF_LIST<s_votemenu_kick.numPlayers?s_votemenu_kick.startIndex+SIZE_OF_LIST:s_votemenu_kick.numPlayers),s_votemenu_kick.numPlayers);
    UI_OVADisplayString(320,101,status,color_white,11,330,1);
}

/*
=================
VoteKickMenu_Cache
=================
*/
static void VoteKickMenu_Cache( void )
{
	trap_R_RegisterShaderNoMip( ART_BACK0 );
	trap_R_RegisterShaderNoMip( ART_BACK1 );
	trap_R_RegisterShaderNoMip( ART_FIGHT0 );
	trap_R_RegisterShaderNoMip( ART_FIGHT1 );
	trap_R_RegisterShaderNoMip( ART_BACKGROUND );
	trap_R_RegisterShaderNoMip( ART_ARROWS );
	trap_R_RegisterShaderNoMip( ART_ARROWUP );
	trap_R_RegisterShaderNoMip( ART_ARROWDOWN );
}

static void setKickMenutext(menutext_s *menu,int y,int id,qboolean active,char *text) {
    menu->generic.type            = MTYPE_PTEXT;
    menu->color               = color_red;
    menu->generic.flags       = QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
    if(!active)
        menu->generic.flags   |= QMF_INACTIVE|QMF_GRAYED;
    else
    if(s_votemenu_kick.selected == id)
         menu->color       = color_orange;
    menu->generic.x           = 320;
    menu->generic.y           = y;
    menu->generic.id          = id;
    menu->generic.callback    = VoteKickMenu_Event;
    menu->string              = text;
    menu->style               = UI_CENTER|UI_SMALLFONT;
}

/*
=================
UI_VoteKickMenuInternal
 *Used then forcing a redraw
=================
*/
static void OVA_VoteKickArrowDraw(void *ptr) {
    menucommon_s *item=ptr;vec4_t plate={.095f,.095f,.105f,1},ink={.94f,.94f,.94f,1};
    if(item->flags&QMF_GRAYED)ink[3]=.4f;
    if(Menu_ItemAtCursor(item->parent)==item){plate[0]+=.08f;plate[1]+=.03f;plate[2]+=.04f;}
    UI_FillRect(item->left,item->top,item->right-item->left,item->bottom-item->top,plate);
    UI_OVADisplayString((item->left+item->right)*.5f,item->top+6,item->id==ID_UP?"PREV":"NEXT",ink,11,65,1);
}
static void OVA_VoteKickLayout(void) {
    int i,index=s_votemenu_kick.selected-ID_PLAYERNAME0+s_votemenu_kick.startIndex;
    for(i=0;i<SIZE_OF_LIST;i++)if(s_votemenu_kick.startIndex+i>=s_votemenu_kick.numPlayers)s_votemenu_kick.players[i].generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    OVA_ChoiceMenu(&s_votemenu_kick.menu,&s_votemenu_kick.banner,s_votemenu_kick.selected);
    s_votemenu_kick.arrows.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    for(i=0;i<2;i++){
        menubitmap_s *arrow=i?&s_votemenu_kick.down:&s_votemenu_kick.up;menucommon_s *item=&arrow->generic;
        item->x=item->left=i?507:53;item->y=item->top=96;item->right=item->left+80;item->bottom=120;
        arrow->width=80;arrow->height=24;item->ownerdraw=OVA_VoteKickArrowDraw;item->flags&=~(QMF_GRAYED|QMF_INACTIVE);
        if((!i && !s_votemenu_kick.startIndex) || (i && s_votemenu_kick.startIndex+SIZE_OF_LIST>=s_votemenu_kick.numPlayers))item->flags|=QMF_GRAYED|QMF_INACTIVE;
    }
    s_votemenu_kick.go.generic.flags&=~(QMF_GRAYED|QMF_INACTIVE);
    if(s_votemenu_kick.selected<ID_PLAYERNAME0 || s_votemenu_kick.selected>ID_PLAYERNAME9 || index<0 || index>=s_votemenu_kick.numPlayers)s_votemenu_kick.go.generic.flags|=QMF_GRAYED|QMF_INACTIVE;
}
void UI_VoteKickMenuInternal( void )
{
    int row, y;

    s_votemenu_kick.menu.wrapAround = qtrue;
    s_votemenu_kick.menu.fullscreen = qfalse;
    s_votemenu_kick.menu.draw = UI_VoteKickMenu_Draw;

    s_votemenu_kick.banner.generic.type  = MTYPE_BTEXT;
    s_votemenu_kick.banner.generic.x	  = 320;
    s_votemenu_kick.banner.generic.y	  = 16;
    s_votemenu_kick.banner.string		  = s_votemenu_kick.movePlayer ? "CALL VOTE MOVE PLAYER" : "CALL VOTE KICK";
    s_votemenu_kick.banner.color	      = color_white;
    s_votemenu_kick.banner.style	      = UI_CENTER;

    s_votemenu_kick.arrows.generic.type  = MTYPE_BITMAP;
    s_votemenu_kick.arrows.generic.name  = ART_ARROWS;
    s_votemenu_kick.arrows.generic.flags = QMF_INACTIVE;
    s_votemenu_kick.arrows.generic.x	 = 200;
    s_votemenu_kick.arrows.generic.y	 = 128;
    s_votemenu_kick.arrows.width  	     = 64;
    s_votemenu_kick.arrows.height  	     = 128;

    y = 98;
    for (row = 0; row < SIZE_OF_LIST; ++row) {
        int index = s_votemenu_kick.startIndex + row;
        qboolean active = index < s_votemenu_kick.numPlayers;
        setKickMenutext(&s_votemenu_kick.players[row], y, ID_PLAYERNAME0 + row,
            active, active ? s_votemenu_kick.players_profiles[index].name : "");
        y += VOTEKICK_MENU_VERTICAL_SPACING;
    }

    s_votemenu_kick.up.generic.type	    = MTYPE_BITMAP;
    s_votemenu_kick.up.generic.flags    = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS;
    s_votemenu_kick.up.generic.x		= 200;
    s_votemenu_kick.up.generic.y		= 128;
    s_votemenu_kick.up.generic.id	    = ID_UP;
    s_votemenu_kick.up.generic.callback = UI_VoteKickMenu_UpEvent;
    s_votemenu_kick.up.width  		    = 64;
    s_votemenu_kick.up.height  		    = 64;
    s_votemenu_kick.up.focuspic         = ART_ARROWUP;

    s_votemenu_kick.down.generic.type	  = MTYPE_BITMAP;
    s_votemenu_kick.down.generic.flags    = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS;
    s_votemenu_kick.down.generic.x		  = 200;
    s_votemenu_kick.down.generic.y		  = 128+64;
    s_votemenu_kick.down.generic.id	      = ID_DOWN;
    s_votemenu_kick.down.generic.callback = UI_VoteKickMenu_DownEvent;
    s_votemenu_kick.down.width  		  = 64;
    s_votemenu_kick.down.height  		  = 64;
    s_votemenu_kick.down.focuspic         = ART_ARROWDOWN;

    s_votemenu_kick.go.generic.type			= MTYPE_BITMAP;
    s_votemenu_kick.go.generic.name			= ART_FIGHT0;
    s_votemenu_kick.go.generic.flags		= QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS;
    s_votemenu_kick.go.generic.id			= ID_GO;
    s_votemenu_kick.go.generic.callback		= VoteKickMenu_Event;
    s_votemenu_kick.go.generic.x			= 320+128-128;
    s_votemenu_kick.go.generic.y			= 256+128-64;
    s_votemenu_kick.go.width  				= 128;
    s_votemenu_kick.go.height  				= 64;
    s_votemenu_kick.go.focuspic				= ART_FIGHT1;

    s_votemenu_kick.back.generic.type		= MTYPE_BITMAP;
    s_votemenu_kick.back.generic.name		= ART_BACK0;
    s_votemenu_kick.back.generic.flags		= QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS;
    s_votemenu_kick.back.generic.id			= ID_BACK;
    s_votemenu_kick.back.generic.callback	= VoteKickMenu_Event;
    s_votemenu_kick.back.generic.x			= 320-128;
    s_votemenu_kick.back.generic.y			= 256+128-64;
    s_votemenu_kick.back.width				= 128;
    s_votemenu_kick.back.height				= 64;
    s_votemenu_kick.back.focuspic			= ART_BACK1;
    if(s_votemenu_kick.menu.nitems)OVA_VoteKickLayout();
}

/*
=================
UI_VoteKickMenu
 *Called from outside
=================
*/
static void VotePlayerMenu(qboolean movePlayer) {
    int i;
    VoteKickMenu_Cache();
    memset( &s_votemenu_kick, 0 ,sizeof(votemenu_kick_t) );
    s_votemenu_kick.movePlayer = movePlayer;
    populatePlayerList();

    UI_VoteKickMenuInternal();

    Menu_AddItem( &s_votemenu_kick.menu, (void*) &s_votemenu_kick.banner );
    Menu_AddItem( &s_votemenu_kick.menu, (void*) &s_votemenu_kick.back );
    Menu_AddItem( &s_votemenu_kick.menu, (void*) &s_votemenu_kick.go );
    Menu_AddItem( &s_votemenu_kick.menu, (void*) &s_votemenu_kick.arrows );
    Menu_AddItem( &s_votemenu_kick.menu, (void*) &s_votemenu_kick.down );
    Menu_AddItem( &s_votemenu_kick.menu, (void*) &s_votemenu_kick.up );
    for(i=0;i<SIZE_OF_LIST;i++)
        Menu_AddItem( &s_votemenu_kick.menu, (void*) &s_votemenu_kick.players[i] );

    OVA_VoteKickLayout();
    UI_PushMenu( &s_votemenu_kick.menu );
}


void UI_VoteKickMenu(void) {
    VotePlayerMenu(qfalse);
}

void UI_VoteMovePlayerMenu(void) {
    VotePlayerMenu(qtrue);
}
