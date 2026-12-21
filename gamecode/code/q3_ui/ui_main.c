/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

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

USER INTERFACE MAIN

=======================================================================
*/


#include "ui_local.h"



/*
================
vmMain

This is the only way control passes into the module.
This must be the very first function compiled into the .qvm file
================
*/
intptr_t vmMain( int command, int arg0, int arg1, int arg2, int arg3, int arg4, int arg5, int arg6, int arg7, int arg8, int arg9, int arg10, int arg11  ) {
	switch ( command ) {
	case UI_GETAPIVERSION:
		return UI_API_VERSION;

	case UI_INIT:
		UI_Init();
		return 0;

	case UI_SHUTDOWN:
		UI_Shutdown();
		return 0;

	case UI_KEY_EVENT:
		UI_KeyEvent( arg0, arg1 );
		return 0;

	case UI_MOUSE_EVENT:
		UI_MouseEvent( arg0, arg1 );
		return 0;

	case UI_REFRESH:
		UI_Refresh( arg0 );
		return 0;

	case UI_IS_FULLSCREEN:
		return UI_IsFullscreen();

	case UI_SET_ACTIVE_MENU:
		UI_SetActiveMenu( arg0 );
		return 0;

	case UI_CONSOLE_COMMAND:
		return UI_ConsoleCommand(arg0);

	case UI_DRAW_CONNECT_SCREEN:
		UI_DrawConnectScreen( arg0 );
		return 0;
	case UI_HASUNIQUECDKEY:				// mod authors need to observe this
		return qtrue;  // bk010117 - change this to qfalse for mods!
	}

	return -1;
}


/*
================
cvars
================
*/

typedef struct {
	vmCvar_t	*vmCvar;
	char		*cvarName;
	char		*defaultString;
	int			cvarFlags;
} cvarTable_t;








vmCvar_t	ui_elimination_capturelimit;
vmCvar_t	ui_elimination_timelimit;





vmCvar_t	ui_arenasFile;
vmCvar_t	ui_botsFile;


vmCvar_t	ui_browserMaster;
vmCvar_t	ui_browserGameType;
vmCvar_t	ui_browserSortKey;
vmCvar_t	ui_browserShowFull;
vmCvar_t	ui_browserShowEmpty;

vmCvar_t	ui_brassTime;
vmCvar_t	ui_damagePlums;
vmCvar_t	ui_drawCrosshair;
vmCvar_t	ui_drawCrosshairNames;
vmCvar_t	ui_marks;

vmCvar_t	ui_server1;
vmCvar_t	ui_server2;
vmCvar_t	ui_server3;
vmCvar_t	ui_server4;
vmCvar_t	ui_server5;
vmCvar_t	ui_server6;
vmCvar_t	ui_server7;
vmCvar_t	ui_server8;
vmCvar_t	ui_server9;
vmCvar_t	ui_server10;
vmCvar_t	ui_server11;
vmCvar_t	ui_server12;
vmCvar_t	ui_server13;
vmCvar_t	ui_server14;
vmCvar_t	ui_server15;
vmCvar_t	ui_server16;
vmCvar_t	ui_server17;
vmCvar_t	ui_server18;
vmCvar_t	ui_server19;
vmCvar_t	ui_server20;
vmCvar_t	ui_server21;
vmCvar_t	ui_server22;
vmCvar_t	ui_server23;
vmCvar_t	ui_server24;
vmCvar_t	ui_server25;
vmCvar_t	ui_server26;
vmCvar_t	ui_server27;
vmCvar_t	ui_server28;
vmCvar_t	ui_server29;
vmCvar_t	ui_server30;
vmCvar_t	ui_server31;
vmCvar_t	ui_server32;



//new in beta 23:
vmCvar_t        ui_browserOnlyHumans;

//new in beta 37:
vmCvar_t        ui_setupchecked;


vmCvar_t        ui_mapvote_filter;
vmCvar_t        ui_mapvote_sort;

vmCvar_t        ui_mappage_pagenum;
vmCvar_t        ui_mappage_page0;
vmCvar_t        ui_mappage_page1;
vmCvar_t        ui_mappage_page2;
vmCvar_t        ui_mappage_page3;
vmCvar_t        ui_mappage_page4;
vmCvar_t        ui_mappage_page5;
vmCvar_t        ui_mappage_page6;
vmCvar_t        ui_mappage_page7;
vmCvar_t        ui_mappage_page8;

vmCvar_t        ui_nextmapvote_remaining;
vmCvar_t	ui_nextmapvote_maps;
vmCvar_t	ui_nextmapvote_votes;


// bk001129 - made static to avoid aliasing.
static cvarTable_t		cvarTable[] = {



        

        
        
	{ &ui_elimination_capturelimit, "ui_elimination_capturelimit", "10", CVAR_ARCHIVE },
	{ &ui_elimination_timelimit, "ui_elimination_timelimit", "0", CVAR_ARCHIVE },


        

        
	{ &ui_arenasFile, "g_arenasFile", "", CVAR_INIT|CVAR_ROM },
	{ &ui_botsFile, "g_botsFile", "", CVAR_INIT|CVAR_ROM },


	{ &ui_browserMaster, "ui_browserMaster", "2", CVAR_ARCHIVE },
	{ &ui_browserGameType, "ui_browserGameType", "0", CVAR_ARCHIVE },
	{ &ui_browserSortKey, "ui_browserSortKey", "4", CVAR_ARCHIVE },
	{ &ui_browserShowFull, "ui_browserShowFull", "1", CVAR_ARCHIVE },
	{ &ui_browserShowEmpty, "ui_browserShowEmpty", "1", CVAR_ARCHIVE },

	{ &ui_brassTime, "cg_brassTime", "2500", CVAR_ARCHIVE },
	{ &ui_damagePlums, "cg_damagePlums", "GG MG SG GL RL LG RG PG BFG GH NG PM CG", CVAR_USERINFO | CVAR_ARCHIVE },
	{ &ui_drawCrosshair, "cg_drawCrosshair", "2", CVAR_ARCHIVE },
	{ &ui_drawCrosshairNames, "cg_drawCrosshairNames", "1", CVAR_ARCHIVE },
	{ &ui_marks, "cg_marks", "1", CVAR_ARCHIVE },

	{ &ui_server1, "server1", "", CVAR_ARCHIVE },
	{ &ui_server2, "server2", "", CVAR_ARCHIVE },
	{ &ui_server3, "server3", "", CVAR_ARCHIVE },
	{ &ui_server4, "server4", "", CVAR_ARCHIVE },
	{ &ui_server5, "server5", "", CVAR_ARCHIVE },
	{ &ui_server6, "server6", "", CVAR_ARCHIVE },
	{ &ui_server7, "server7", "", CVAR_ARCHIVE },
	{ &ui_server8, "server8", "", CVAR_ARCHIVE },
	{ &ui_server9, "server9", "", CVAR_ARCHIVE },
	{ &ui_server10, "server10", "", CVAR_ARCHIVE },
	{ &ui_server11, "server11", "", CVAR_ARCHIVE },
	{ &ui_server12, "server12", "", CVAR_ARCHIVE },
	{ &ui_server13, "server13", "", CVAR_ARCHIVE },
	{ &ui_server14, "server14", "", CVAR_ARCHIVE },
	{ &ui_server15, "server15", "", CVAR_ARCHIVE },
	{ &ui_server16, "server16", "", CVAR_ARCHIVE },
	{ &ui_server17, "server17", "", CVAR_ARCHIVE },
	{ &ui_server18, "server18", "", CVAR_ARCHIVE },
	{ &ui_server19, "server19", "", CVAR_ARCHIVE },
	{ &ui_server20, "server20", "", CVAR_ARCHIVE },
	{ &ui_server21, "server21", "", CVAR_ARCHIVE },
	{ &ui_server22, "server22", "", CVAR_ARCHIVE },
	{ &ui_server23, "server23", "", CVAR_ARCHIVE },
	{ &ui_server24, "server24", "", CVAR_ARCHIVE },
	{ &ui_server25, "server25", "", CVAR_ARCHIVE },
	{ &ui_server26, "server26", "", CVAR_ARCHIVE },
	{ &ui_server27, "server27", "", CVAR_ARCHIVE },
	{ &ui_server28, "server28", "", CVAR_ARCHIVE },
	{ &ui_server29, "server29", "", CVAR_ARCHIVE },
	{ &ui_server30, "server30", "", CVAR_ARCHIVE },
	{ &ui_server31, "server31", "", CVAR_ARCHIVE },
	{ &ui_server32, "server32", "", CVAR_ARCHIVE },

        
	
        //new in beta 23:
        { &ui_browserOnlyHumans, "ui_browserOnlyHumans", "0", CVAR_ARCHIVE },

        //new in beta 37:
        { &ui_setupchecked, "ui_setupchecked", "0", CVAR_ARCHIVE },


        { &ui_mapvote_filter, "ui_mapvote_filter", "", 0 },
        { &ui_mapvote_sort, "ui_mapvote_sort", "0", CVAR_ARCHIVE },

        { &ui_mappage_pagenum, "ui_mappage_pagenum", "0", CVAR_ROM },
        { &ui_mappage_page0, "ui_mappage_page0", "", CVAR_ROM },
        { &ui_mappage_page1, "ui_mappage_page1", "", CVAR_ROM },
        { &ui_mappage_page2, "ui_mappage_page2", "", CVAR_ROM },
        { &ui_mappage_page3, "ui_mappage_page3", "", CVAR_ROM },
        { &ui_mappage_page4, "ui_mappage_page4", "", CVAR_ROM },
        { &ui_mappage_page5, "ui_mappage_page5", "", CVAR_ROM },
        { &ui_mappage_page6, "ui_mappage_page6", "", CVAR_ROM },
        { &ui_mappage_page7, "ui_mappage_page7", "", CVAR_ROM },
        { &ui_mappage_page8, "ui_mappage_page8", "", CVAR_ROM },

        { &ui_nextmapvote_remaining, "ui_nextmapvote_remaining", "0", CVAR_ROM },
        { &ui_nextmapvote_maps, "ui_nextmapvote_maps", "", CVAR_ROM },
        { &ui_nextmapvote_votes, "ui_nextmapvote_votes", "", CVAR_ROM },
};

// bk001129 - made static to avoid aliasing
static int cvarTableSize = sizeof(cvarTable) / sizeof(cvarTable[0]);

/*
=================
UI_RegisterCvars
=================
*/
#include "ova_beta090_gun_z.inc"
void UI_RegisterCvars( void ) {
	int			i;
	cvarTable_t	*cv;
    OVA_MigrateGunZ();
    /* Register before the first map; Cvar_Register retains existing CFG values. */
    trap_Cvar_Register(NULL,"cg_fov","100",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_zoomfov","30",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_zoomToggle","0",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_autoSwitchEmpty","0",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_crosshairSize","34",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_crosshairAlpha","0.75",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_crosshairHit","0",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_crosshairHitColor","H0 1.0 1.0",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_crosshairHitTime","250",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_crosshairHitStyle","2",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_muzzleFlash","0",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_ovaThinTrailOpacity","65",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_ovaFireTrailOpacity","75",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_ovaArenaDisplays","1",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_ovaArenaHighlights","1",CVAR_ARCHIVE);
    /* The same existing CGAME defaults/flags before the first match. Saved
     * colors and console-created values are retained, never overwritten. */
    trap_Cvar_Register(NULL,"cg_teamColor","white",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_enemyColor","green",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"s_ambient","0",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_chatBeep","0",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_teamChatBeep","0",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_bloodDecals","1",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_bloodMaterials","1",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_weaponBlood","1",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_shadows","1",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_hudHeadAnimation","1",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_scoreboardHeadAnimation","1",CVAR_ARCHIVE);
    /* Match the CGAME defaults before the first map, retaining saved values. */
    trap_Cvar_Register(NULL,"cg_drawRewards","1",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_drawPlayerAwards","1",CVAR_ARCHIVE);


	for ( i = 0, cv = cvarTable ; i < cvarTableSize ; i++, cv++ ) {
		trap_Cvar_Register( cv->vmCvar, cv->cvarName, cv->defaultString, cv->cvarFlags );
	}
    UI_OVAPublishOwnAppearance();
}

/*
=================
UI_UpdateCvars
=================
*/
void UI_UpdateCvars( void ) {
	int			i;
	cvarTable_t	*cv;

	for ( i = 0, cv = cvarTable ; i < cvarTableSize ; i++, cv++ ) {
		trap_Cvar_Update( cv->vmCvar );
	}
}

/*
==================
 * UI_SetDefaultCvar
 * If the cvar is blank it will be set to value
 * This is only good for cvars that cannot naturally be blank
================== 
 */
void UI_SetDefaultCvar(const char* cvar, const char* value) {
    if(strlen(UI_Cvar_VariableString(cvar)) == 0)
        trap_Cvar_Set(cvar,value);
}
