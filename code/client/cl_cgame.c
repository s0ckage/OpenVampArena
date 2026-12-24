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
// cl_cgame.c  -- client system interaction with client game

#include "client.h"
#include <setjmp.h>
#include "../../gamecode/code/qcommon/ova_admin_password.h"

#include "../botlib/botlib.h"

extern	botlib_export_t	*botlib_export;
static qboolean cl_backgroundSnapshots;
qboolean cl_replayLayoutDrawn;

//extern qboolean loadCamera(const char *name);
//extern void startCamera(int time);
//extern qboolean getCameraInfo(int time, vec3_t *origin, vec3_t *angles);

/*
====================
CL_GetGameState
====================
*/
static void CL_GetGameState( gameState_t *gs ) {
	*gs = cl.gameState;
}


/*
====================
CL_GetGlconfig
====================
*/
static qboolean cl_cgameDrawing;
static float cl_hudScale, cl_hudX, cl_hudY;
static qboolean cl_hudMeasuring, cl_hudMeasured;
static vec4_t cl_hudBounds;

static void CL_MeasureHudRect(float x, float y, float w, float h) {
	const float left = MIN(x, x + w), top = MIN(y, y + h);
	const float right = MAX(x, x + w), bottom = MAX(y, y + h);
	if (right <= left || bottom <= top) return;
	if (!cl_hudMeasured) {
		Vector4Set(cl_hudBounds, left, top, right, bottom);
		cl_hudMeasured = qtrue;
		return;
	}
	cl_hudBounds[0] = MIN(cl_hudBounds[0], left);
	cl_hudBounds[1] = MIN(cl_hudBounds[1], top);
	cl_hudBounds[2] = MAX(cl_hudBounds[2], right);
	cl_hudBounds[3] = MAX(cl_hudBounds[3], bottom);
}

static void CL_RenderHudScene( const refdef_t *view ) {
	refdef_t adjusted = *view;
	int right, bottom;

	if ( !(view->rdflags & RDF_NOWORLDMODEL) ) {
		re.RenderScene( view );
		return;
	}
	if (cl_hudMeasuring) CL_MeasureHudRect(view->x, view->y, view->width, view->height);
	adjusted.x = (int)Com_Clamp( 0, cls.glconfig.vidWidth, view->x * cl_hudScale + cl_hudX );
	adjusted.y = (int)Com_Clamp( 0, cls.glconfig.vidHeight, view->y * cl_hudScale + cl_hudY );
	right = (int)Com_Clamp( 0, cls.glconfig.vidWidth, ((float)view->x + view->width) * cl_hudScale + cl_hudX );
	bottom = (int)Com_Clamp( 0, cls.glconfig.vidHeight, ((float)view->y + view->height) * cl_hudScale + cl_hudY );
	adjusted.width = right - adjusted.x;
	adjusted.height = bottom - adjusted.y;
	if ( adjusted.width > 0 && adjusted.height > 0 ) {
		re.RenderScene( &adjusted );
	}
}

static void CL_GetGlconfig( glconfig_t *glconfig ) {
	*glconfig = cls.glconfig;
}


/*
====================
CL_GetUserCmd
====================
*/
static qboolean CL_GetUserCmd( int cmdNumber, usercmd_t *ucmd ) {
	// cmds[cmdNumber] is the last properly generated command

	// can't return anything that we haven't created yet
	if ( cl.cmdNumber - cmdNumber < 0 ) {
		Com_Error( ERR_DROP, "CL_GetUserCmd: cmdNumber (%i) > cl.cmdNumber (%i)", cmdNumber, cl.cmdNumber );
	}

	// the usercmd has been overwritten in the wrapping
	// buffer because it is too far out of date
	if ( cl.cmdNumber - cmdNumber >= CMD_BACKUP ) {
		return qfalse;
	}

	*ucmd = cl.cmds[ cmdNumber & CMD_MASK ];

	return qtrue;
}


/*
====================
CL_GetCurrentCmdNumber
====================
*/
static int CL_GetCurrentCmdNumber( void ) {
	return cl.cmdNumber;
}


/*
====================
CL_GetCurrentSnapshotNumber
====================
*/
static void CL_GetCurrentSnapshotNumber( int *snapshotNumber, int *serverTime ) {
	*snapshotNumber = cl.snap.messageNum;
	*serverTime = cl.snap.serverTime;
}


/*
====================
CL_GetSnapshot
====================
*/
static qboolean CL_GetSnapshot( int snapshotNumber, snapshot_t *snapshot ) {
	clSnapshot_t	*clSnap;

	if ( cl.snap.messageNum - snapshotNumber < 0 ) {
		Com_Error( ERR_DROP, "CL_GetSnapshot: snapshotNumber (%i) > cl.snapshot.messageNum (%i)", snapshotNumber, cl.snap.messageNum );
	}

	// if the frame has fallen out of the circular buffer, we can't return it
	if ( cl.snap.messageNum - snapshotNumber >= PACKET_BACKUP ) {
		return qfalse;
	}

	// if the frame is not valid, we can't return it
	clSnap = &cl.snapshots[snapshotNumber & PACKET_MASK];
	if ( !clSnap->valid ) {
		return qfalse;
	}

	// if the entities in the frame have fallen out of their
	// circular buffer, we can't return it
	if ( cl.parseEntitiesNum - clSnap->parseEntitiesNum >= MAX_PARSE_ENTITIES ) {
		return qfalse;
	}

	CL_CopyCgameSnapshot( clSnap, cl.parseEntities, snapshot );
	return qtrue;
}

void CL_CopyCgameSnapshot( const clSnapshot_t *clSnap, const entityState_t *entities, snapshot_t *snapshot ) {
	int count;
	snapshot->snapFlags = clSnap->snapFlags;
	snapshot->serverCommandSequence = clSnap->serverCommandNum;
	snapshot->ping = clSnap->ping;
	snapshot->serverTime = clSnap->serverTime;
	Com_Memcpy( snapshot->areamask, clSnap->areamask, sizeof( snapshot->areamask ) );
	snapshot->ps = clSnap->ps;
	count = clSnap->numEntities;
	if ( count > MAX_ENTITIES_IN_SNAPSHOT ) {
		Com_DPrintf( "CL_GetSnapshot: truncated %i entities to %i\n", count, MAX_ENTITIES_IN_SNAPSHOT );
		count = MAX_ENTITIES_IN_SNAPSHOT;
	}
	snapshot->numEntities = count;
	if (count > 0) {
		// A snapshot spans at most two contiguous runs in the parse ring.
		const int start = clSnap->parseEntitiesNum & (MAX_PARSE_ENTITIES - 1);
		const int first = MIN(count, MAX_PARSE_ENTITIES - start);
		Com_Memcpy(snapshot->entities, entities + start, first * sizeof(entityState_t));
		if (first < count)
			Com_Memcpy(snapshot->entities + first, entities, (count - first) * sizeof(entityState_t));
	}
}


/*
=====================
CL_SetUserCmdValue
=====================
*/
static qboolean CL_CanToggleWeapon( void ) {
	const playerState_t *ps = &cl.snap.ps;
	return cl.snap.valid && !clc.demoplaying && !(ps->pm_flags & PMF_FOLLOW) &&
	       (ps->pm_type == PM_NORMAL || ps->pm_type == PM_NOCLIP) &&
	       cl.weaponSpawnCount == ps->persistant[PERS_SPAWN_COUNT];
}

static void CL_SetUserCmdValue( int userCmdValue, float sensitivityScale ) {
	// Track selections accepted by CGAME, including the wheel and autoswitch.
	// Failed requests for unavailable weapons must leave history intact.
	if ( !CL_CanToggleWeapon() || userCmdValue <= WP_NONE || userCmdValue >= MAX_WEAPONS ) {
		cl.previousWeapon = WP_NONE;
	} else if ( userCmdValue != cl.cgameUserCmdValue &&
	            cl.cgameUserCmdValue > WP_NONE && cl.cgameUserCmdValue < MAX_WEAPONS ) {
		cl.previousWeapon = cl.cgameUserCmdValue;
	}
	cl.weaponSpawnCount = cl.snap.ps.persistant[PERS_SPAWN_COUNT];
	cl.cgameUserCmdValue = userCmdValue;
	cl.cgameSensitivity = sensitivityScale;
}


/*
=====================
CL_AddCgameCommand
=====================
*/
static void CL_AddCgameCommand( const char *cmdName ) {
	Cmd_AddCommand( cmdName, NULL );
}


/*
=====================
CL_ConfigstringModified
=====================
*/
static void CL_ConfigstringModified( void ) {
	const char	*old, *s;
	int			i, index;
	const char	*dup;
	gameState_t	oldGs;
	int			len;

	index = atoi( Cmd_Argv(1) );
	if ( (unsigned) index >= MAX_CONFIGSTRINGS ) {
		Com_Error( ERR_DROP, "%s: bad configstring index %i", __func__, index );
	}
	// get everything after "cs <num>"
	s = Cmd_ArgsFrom(2);

	old = cl.gameState.stringData + cl.gameState.stringOffsets[ index ];
	if ( !strcmp( old, s ) ) {
		return;		// unchanged
	}

	// build the new gameState_t
	oldGs = cl.gameState;

	Com_Memset( &cl.gameState, 0, sizeof( cl.gameState ) );

	// leave the first 0 for uninitialized strings
	cl.gameState.dataCount = 1;

	for ( i = 0; i < MAX_CONFIGSTRINGS; i++ ) {
		if ( i == index ) {
			dup = s;
		} else {
			dup = oldGs.stringData + oldGs.stringOffsets[ i ];
		}
		if ( !dup[0] ) {
			continue;		// leave with the default empty string
		}

		len = strlen( dup );

		if ( len + 1 + cl.gameState.dataCount > MAX_GAMESTATE_CHARS ) {
			Com_Error( ERR_DROP, "%s: MAX_GAMESTATE_CHARS exceeded", __func__ );
		}

		// append it to the gameState string buffer
		cl.gameState.stringOffsets[ i ] = cl.gameState.dataCount;
		Com_Memcpy( cl.gameState.stringData + cl.gameState.dataCount, dup, len + 1 );
		cl.gameState.dataCount += len + 1;
	}

	if ( index == CS_SYSTEMINFO ) {
		// parse serverId and other cvars
		CL_SystemInfoChanged( qfalse );
	}
}


/*
===================
CL_GetServerCommand

Set up argc/argv for the given command
===================
*/
static qboolean CL_GetServerCommand( int serverCommandNumber ) {
	const char *s;
	const char *cmd;
	static char bigConfigString[BIG_INFO_STRING];
	int argc, index;

	if ( CL_ReplayActive() ) return CL_ReplayConfigCommand( serverCommandNumber );

	// if we have irretrievably lost a reliable command, drop the connection
	if ( clc.serverCommandSequence - serverCommandNumber >= MAX_RELIABLE_COMMANDS ) {
		// when a demo record was started after the client got a whole bunch of
		// reliable commands then the client never got those first reliable commands
		if ( clc.demoplaying ) {
			Cmd_Clear();
			return qfalse;
		}
		Com_Error( ERR_DROP, "CL_GetServerCommand: a reliable command was cycled out" );
		return qfalse;
	}

	if ( clc.serverCommandSequence - serverCommandNumber < 0 ) {
		Com_Error( ERR_DROP, "CL_GetServerCommand: requested a command not received" );
		return qfalse;
	}

	index = serverCommandNumber & ( MAX_RELIABLE_COMMANDS - 1 );
	s = clc.serverCommands[ index ];
	clc.lastExecutedServerCommand = serverCommandNumber;

	if (strncmp(s,"ova_replay_ticket ",18) && strncmp(s,"ova_replay_race ",16) &&
		strncmp(s,"ova_admin_password ",19))
		Com_DPrintf( "serverCommand: %i : %s\n", serverCommandNumber, s );

	if ( clc.serverCommandsIgnore[ index ] ) {
		Cmd_Clear();
		return qfalse;
	}

rescan:
	Cmd_TokenizeString( s );
	cmd = Cmd_Argv(0);
	argc = Cmd_Argc();

	if ( !strcmp( cmd, "ova_admin_password" ) ) {
		const char *pinned = Cvar_VariableString( "cl_ovaAdminEndpoint" );

		if ( clc.demoplaying || argc != 3 || !(Key_GetCatcher() & KEYCATCH_ADMIN) ||
			!clc.adminPanelDeadline || cls.realtime > clc.adminPanelDeadline ||
			strcmp(clc.adminPanelRequest, Cmd_Argv(1)) ||
			!OVA_AdminHexToken(Cmd_Argv(2), OVA_ADMIN_NONCE_BYTES) )
			return qfalse;
		if ( *pinned && !NET_IsLocalAddress(&clc.serverAddress) &&
			strcmp(pinned, NET_AdrToStringwPort(&clc.serverAddress)) )
			return qfalse;

		clc.adminPanelDeadline = 0;
		clc.adminPanelRequest[0] = 0;
		return qtrue;
	}

#ifdef USE_CURL
	if ( !strcmp( cmd, "ova_replay_highlight" ) ) {
		CL_LiveReplayOffer();
		return qfalse;
	}
	if ( !strcmp( cmd, "ova_replay_round" ) ) {
		CL_LiveRoundOffer();
		return qfalse;
	}
	if ( !strcmp( cmd, "ova_replay_round_play" ) ) {
		CL_LiveRoundPlayCommand();
		return qfalse;
	}
	if ( !clc.demoplaying && !strcmp( cmd, "ova_arenaround" ) ) CL_LiveRoundBoundary();
	if ( !strcmp( cmd, "ova_replay_race" ) ) {
		CL_ReplayRaceOffer();
		return qfalse;
	}
	if ( !strcmp( cmd, "ova_mapchange" ) ) {
		if (!clc.demoplaying && Cmd_Argc()==2) CL_HighlightMapChange(atoi(Cmd_Argv(1)));
		return qfalse;
	}
	if ( !strcmp( cmd, "ova_replay_arena" ) ) {
		CL_LiveArenaOffer();
		return qfalse;
	}
	if (!strcmp(cmd,"ova_replay_ticket") || !strcmp(cmd,"ova_replay_ready")) {
		CL_ReplayTransferCommand(!strcmp(cmd,"ova_replay_ready"));return qfalse;
	}
	if ( !strcmp( cmd, "ova_replay_offer" ) ) {
		return !clc.demoplaying && CL_ReplayDownloadOffer();
	}
#endif

	if ( !strcmp( cmd, "ova_playerconfig" ) ) {
		if ( !clc.demoplaying ) CL_PlayerConfigReport();
		return qfalse;
	}

	if ( !strcmp( cmd, "disconnect" ) ) {
		// https://zerowing.idsoftware.com/bugzilla/show_bug.cgi?id=552
		// allow server to indicate why they were disconnected
		if ( argc >= 2 )
			Com_Error( ERR_SERVERDISCONNECT, "Server disconnected - %s", Cmd_Argv( 1 ) );
		else
			Com_Error( ERR_SERVERDISCONNECT, "Server disconnected" );
	}

	if ( !strcmp( cmd, "bcs0" ) ) {
		Com_sprintf( bigConfigString, BIG_INFO_STRING, "cs %s \"%s", Cmd_Argv(1), Cmd_Argv(2) );
		return qfalse;
	}

	if ( !strcmp( cmd, "bcs1" ) ) {
		s = Cmd_Argv(2);
		if( strlen(bigConfigString) + strlen(s) >= BIG_INFO_STRING ) {
			Com_Error( ERR_DROP, "bcs exceeded BIG_INFO_STRING" );
		}
		strcat( bigConfigString, s );
		return qfalse;
	}

	if ( !strcmp( cmd, "bcs2" ) ) {
		s = Cmd_Argv(2);
		if( strlen(bigConfigString) + strlen(s) + 1 >= BIG_INFO_STRING ) {
			Com_Error( ERR_DROP, "bcs exceeded BIG_INFO_STRING" );
		}
		strcat( bigConfigString, s );
		strcat( bigConfigString, "\"" );
		s = bigConfigString;
		goto rescan;
	}

	if ( !strcmp( cmd, "cs" ) ) {
		CL_ConfigstringModified();
		// reparse the string, because CL_ConfigstringModified may have done another Cmd_TokenizeString()
		Cmd_TokenizeString( s );
		return qtrue;
	}

	if ( !strcmp( cmd, "map_restart" ) ) {
		// clear notify lines and outgoing commands before passing
		// the restart to the cgame
		Con_ClearNotify();
		// reparse the string, because Con_ClearNotify() may have done another Cmd_TokenizeString()
		Cmd_TokenizeString( s );
		Com_Memset( cl.cmds, 0, sizeof( cl.cmds ) );
		cl.cmdPacketFloor = cl.cmdNumber;
		cls.lastVidRestart = Sys_Milliseconds(); // hack for OSP mod
		return qtrue;
	}

	// the clientLevelShot command is used during development
	// to generate 128*128 screenshots from the intermission
	// point of levels for the menu system to use
	// we pass it along to the cgame to make appropriate adjustments,
	// but we also clear the console and notify lines here
	if ( !strcmp( cmd, "clientLevelShot" ) ) {
		// don't do it if we aren't running the server locally,
		// otherwise malicious remote servers could overwrite
		// the existing thumbnails
		if ( !com_sv_running->integer ) {
			return qfalse;
		}
		// close the console
		Con_Close();
		// take a special screenshot next frame
		Cbuf_AddText( "wait ; wait ; wait ; wait ; screenshot levelshot\n" );
		return qtrue;
	}

	// we may want to put a "connect to other server" command here

	// cgame can now act on the command
	return qtrue;
}


/*
====================
CL_CM_LoadMap

Just adds default parameters that cgame doesn't need to know about
====================
*/
static int cl_cgameMapChecksum;
static vm_t *replayVM;
static qboolean replaySyscall;
static qboolean replayArenaRender;
static qboolean replayArenaScene;
static const char *replayEntityToken;
static unsigned liveVoiceUntil;
static jmp_buf replayError;
static qboolean replayFault;

static void CL_CGameSoundStarted( sfxHandle_t sound, int channel ) {
	if ( replaySyscall || CL_ReplayActive() ) {
		CL_ReplaySoundStarted( sound, channel );
	} else if ( channel == CHAN_ANNOUNCER ) {
		const int duration = S_SoundDuration( sound );
		const unsigned until = Sys_Milliseconds() + duration;
		if ( !liveVoiceUntil || (int)(until - liveVoiceUntil) > 0 ) liveVoiceUntil = until;
		if ( CL_MatchIntermission() && duration > 0 )
			Com_DPrintf( "OVA_LIVE_MATCH_ANNOUNCER server=%i duration=%i\n", cl.serverTime, duration );
	}
}

static void CL_CM_LoadMap( const char *mapname ) {
	int		checksum;
	void	*buf;

	Hunk_AllocPreference( h_low );

	buf = CM_LoadMap( mapname, 1, &checksum );
	cl_cgameMapChecksum = checksum;
	if ( !CL_ReplayMapMatches( checksum ) ) {
		Com_Error( ERR_DROP, "Replay map checksum differs from the installed map" );
	}
	if ( buf ) {
		// we need this memory for a renderer module later
		// Hunk_FreeTempMemory( buf );
	}
}


/*
====================
CL_ShutdonwCGame

====================
*/
void CL_ShutdownCGame( void ) {
    Cvar_ClearWeaponSettings();
	CL_LiveReplayStop();
	CL_StopReplayCGame( qfalse );
	liveVoiceUntil = 0;
	cl_backgroundSnapshots = qfalse;
	cl_cgameDrawing = qfalse;
	cl_hudScale = 0;

	Key_SetCatcher( Key_GetCatcher( ) & ~KEYCATCH_CGAME );
	cls.cgameStarted = qfalse;

	if ( !cgvm ) {
		return;
	}

	re.VertexLighting( qfalse );

	VM_Call( cgvm, 0, CG_SHUTDOWN );
	VM_Free( cgvm );
	cgvm = NULL;
	FS_VM_CloseFiles( H_CGAME );

	if ( !com_sv_running->integer ) {
		CM_ClearMap();
	}
}


static int FloatAsInt( float f ) {
	floatint_t fi;
	fi.f = f;
	return fi.i;
}


static void *VM_ArgPtr( intptr_t intValue ) {
	vm_t *trapVM = replaySyscall ? replayVM : cgvm;

	if ( !intValue || trapVM == NULL )
	  return NULL;

	if ( trapVM->entryPoint )
		return (void *)(intValue);
	else
		return (void *)(trapVM->dataBase + (intValue & trapVM->dataMask));
}


static qboolean CL_GetValue( char* value, int valueSize, const char* key ) {
	if ( !strcmp( key, "ova.replay.cameraPolicy" ) && replaySyscall ) {
		Com_sprintf( value, valueSize, "%i", replayArenaRender ? CL_ArenaReplayCamera() : 0 );
		return qtrue;
	}
	if ( !strcmp( key, "ova.arenaReplay.suppressBoards" ) ) {
		if ( !replaySyscall || !replayArenaRender ) return qfalse;
		Q_strncpyz( value, "1", valueSize );
		return qtrue;
	}
	if ( !strcmp( key, "ova.arenaReplay.shader" ) ) {
		int presentation = 0;
		const qhandle_t shader = replaySyscall ? 0 : CL_ArenaReplayBoard( &presentation );
		if ( !shader ) return qfalse;
		Com_sprintf( value, valueSize, "%i %i", shader, presentation );
		return qtrue;
	}
    if(!replaySyscall && !strcmp(key,"ova.cgame.liveReplayPlayer"))
        return CL_LiveReplayPlayer(value,valueSize);
	if ( !strcmp( key, "ova.arenaReplay.player" ) && !replaySyscall ) {
		CL_ArenaReplayPlayer( value, valueSize );
		return qtrue;
	}
	if ( !strcmp( key, "ova.arenaReplay.label" ) && !replaySyscall ) {
		Q_strncpyz( value, CL_ArenaReplayLabel(), valueSize );
		return qtrue;
	}
	if ( !strcmp( key, "ova.arenaReplay.uvTop" ) ) {
		Q_strncpyz( value, !Q_stricmp( Cvar_VariableString( "cl_rendererActive" ), "vulkan" ) ? "0" : "1", valueSize );
		return qtrue;
	}
	if ( !strcmp( key, "ova.cgame.hudBounds" ) ) {
		Q_strncpyz(value, "1", valueSize);
		return qtrue;
	}
	if ( !strcmp( key, "ova.cgame.processSnapshots" ) ) {
		if ( !replaySyscall ) cl_backgroundSnapshots = qtrue;
		Q_strncpyz( value, "1", valueSize );
		return qtrue;
	}
	if ( !strcmp( key, "ova.cgame.loadingComplete" ) && !replaySyscall ) {
		Q_strncpyz( value, cls.state >= CA_PRIMED ? "1" : "0", valueSize );
		return qtrue;
	}
	if ( !strcmp( key, "ova.cgame.liveMatchVoice" ) ) {
		Q_strncpyz( value, !replaySyscall && !CL_ReplayActive() &&
			!CL_ReplayLiveVoiceFinished() ? "1" : "0", valueSize );
		return qtrue;
	}
	if ( !strcmp( key, "ova.cgame.filmStyle" ) ) {
		Com_sprintf( value, valueSize, "%i", CL_FilmStyle() );
		return qtrue;
	}
	if ( !strcmp( key, "ova.cgame.liveReplayReviewTime" ) && !replaySyscall ) {
		Com_sprintf( value, valueSize, "%i", CL_LiveReplayReviewTime() );
		return qtrue;
	}

	if ( !Q_stricmp( key, "trap_OVA_IntegratedTauntTag" ) && re.IntegratedTauntTag ) {
		Com_sprintf( value, valueSize, "%i", CG_OVA_INTEGRATED_TAUNT_TAG );
		return qtrue;
	}

	if ( !Q_stricmp( key, "trap_R_AddRefEntityToScene2" ) ) {
		Com_sprintf( value, valueSize, "%i", CG_R_ADDREFENTITYTOSCENE2 );
		return qtrue;
	}

	if ( !Q_stricmp( key, "trap_R_ForceFixedDLights" ) ) {
		Com_sprintf( value, valueSize, "%i", CG_R_FORCEFIXEDDLIGHTS );
		return qtrue;
	}

	if ( !Q_stricmp( key, "trap_R_AddLinearLightToScene_Q3E" ) && re.AddLinearLightToScene ) {
		Com_sprintf( value, valueSize, "%i", CG_R_ADDLINEARLIGHTTOSCENE );
		return qtrue;
	}

	if ( !Q_stricmp( key, "trap_IsRecordingDemo" ) ) {
		Com_sprintf( value, valueSize, "%i", CG_IS_RECORDING_DEMO );
		return qtrue;
	}

	if ( !Q_stricmp( key, "trap_Cvar_SetDescription_Q3E" ) ) {
		Com_sprintf( value, valueSize, "%i", CG_CVAR_SETDESCRIPTION );
		return qtrue;
	}

	if ( !Q_stricmp( key, "trap_Key_CapsLockOn_Q3E" ) ) {
		Com_sprintf( value, valueSize, "%i", CG_KEY_CAPSLOCK_ON );
		return qtrue;
	}

	return qfalse;
}


static void CL_ForceFixedDlights( void ) {
	cvar_t *cv;

	cv = Cvar_Get( "r_dlightMode", "1", 0 );
	if ( cv ) {
		Cvar_CheckRange( cv, "1", "2", CV_INTEGER );
	}
}


/*
====================
CL_CgameSystemCalls

The cgame module is making a system call
====================
*/
static qboolean CL_ValidClusterPoint( const vec3_t point ) {
	int axis;

	for ( axis = 0; axis < 3; axis++ ) {
		floatint_t value;
		value.f = point[axis];
		if ( (value.u & 0x7f800000u) == 0x7f800000u ) {
			return qfalse;
		}
	}
	return qtrue;
}

// A box touching multiple clusters or reaching the leaf limit stays visible.
static int CL_BoxSingleCluster( const vec3_t mins, const vec3_t maxs ) {
	int leaves[64], lastLeaf, count, cluster, i;

	if ( !CM_NumClusters() || !CL_ValidClusterPoint( mins ) || !CL_ValidClusterPoint( maxs ) ) {
		return -1;
	}
	for ( i = 0; i < 3; i++ ) {
		if ( mins[i] > maxs[i] ) {
			return -1;
		}
	}
	count = CM_BoxLeafnums( mins, maxs, leaves, ARRAY_LEN( leaves ), &lastLeaf );
	if ( count < 1 || count >= ARRAY_LEN( leaves ) ) {
		return -1;
	}
	cluster = CM_LeafCluster( leaves[0] );
	if ( cluster < 0 || cluster >= CM_NumClusters() ) {
		return -1;
	}
	for ( i = 1; i < count; i++ ) {
		if ( CM_LeafCluster( leaves[i] ) != cluster ) {
			return -1;
		}
	}
	return cluster;
}

static intptr_t CL_CgameSystemCalls( intptr_t *args ) {
	vm_t *trapVM = replaySyscall ? replayVM : cgvm;
	const handleOwner_t owner = replaySyscall ? H_CGAME_REPLAY : H_CGAME;
	switch( args[0] ) {
	case CG_PRINT:
		Com_Printf( "%s", (const char*)VMA(1) );
		return 0;
	case CG_ERROR:
		if ( replaySyscall ) {
			Com_Printf( S_COLOR_YELLOW "Live replay CGAME: %s\n", (const char *)VMA(1) );
			longjmp( replayError, 1 );
		}
		Com_Error( ERR_DROP, "%s", (const char*)VMA(1) );
		return 0;
	case CG_MILLISECONDS:
		return Sys_Milliseconds();
	case CG_CVAR_REGISTER:
		Cvar_Register( VMA(1), VMA(2), VMA(3), args[4], trapVM->privateFlag );
		return 0;
	case CG_CVAR_UPDATE:
		Cvar_Update( VMA(1), trapVM->privateFlag );
		if (CL_HighlightDialog()) {
			vmCvar_t *v=VMA(1);
			const char *value=CL_FilmHudValue(Cvar_VMName(v));
			if(value) {
				Q_strncpyz(v->string,value,sizeof(v->string));
				v->integer=atoi(value);v->value=atof(value);
				v->modificationCount=-1; /* force refresh on exit */
			}
		}
		return 0;
	case CG_CVAR_SET:
		if ( !replaySyscall ) Cvar_SetSafe( VMA(1), VMA(2) );
		return 0;
	case CG_CVAR_VARIABLESTRINGBUFFER:
		VM_CHECKBOUNDS( trapVM, args[2], args[3] );
		if ( replaySyscall && !strcmp( VMA(1), "cl_ovaReplayThirdPerson" ) ) {
			Q_strncpyz( VMA(2), "0", args[3] );
			return 0;
		}
		{
			const char *hud=CL_FilmHudValue(VMA(1));
			if(hud) { Q_strncpyz(VMA(2),hud,args[3]); return 0; }
		}
		Cvar_VariableStringBufferSafe( VMA(1), VMA(2), args[3], CVAR_PRIVATE );
		return 0;
	case CG_ARGC:
		return Cmd_Argc();
	case CG_ARGV:
		VM_CHECKBOUNDS( trapVM, args[2], args[3] );
		Cmd_ArgvBuffer( args[1], VMA(2), args[3] );
		return 0;
	case CG_ARGS:
		VM_CHECKBOUNDS( trapVM, args[1], args[2] );
		Cmd_ArgsBuffer( VMA(1), args[2] );
		return 0;

	case CG_FS_FOPENFILE:
		if ( replaySyscall && args[3] != FS_READ ) return -1;
		return FS_VM_OpenFile( VMA(1), VMA(2), args[3], owner );
	case CG_FS_READ:
		VM_CHECKBOUNDS( trapVM, args[1], args[2] );
		FS_VM_ReadFile( VMA(1), args[2], args[3], owner );
		return 0;
	case CG_FS_WRITE:
		if ( replaySyscall ) return 0;
		VM_CHECKBOUNDS( trapVM, args[1], args[2] );
		FS_VM_WriteFile( VMA(1), args[2], args[3], owner );
		return 0;
	case CG_FS_FCLOSEFILE:
		FS_VM_CloseFile( args[1], owner );
		return 0;
	case CG_FS_SEEK:
		return FS_VM_SeekFile( args[1], args[2], args[3], owner );

	case CG_SENDCONSOLECOMMAND: {
		const char *cmd = VMA(1);
		if ( !replaySyscall ) Cbuf_NestedAdd( cmd );
		return 0;
	}
	case CG_ADDCOMMAND:
		if ( !replaySyscall ) CL_AddCgameCommand( VMA(1) );
		return 0;
	case CG_REMOVECOMMAND:
		if ( !replaySyscall ) Cmd_RemoveCommandSafe( VMA(1) );
		return 0;
	case CG_SENDCLIENTCOMMAND:
		if ( !replaySyscall && !CL_ReplayActive() ) CL_AddReliableCommand( VMA(1), qfalse );
		return 0;
	case CG_UPDATESCREEN:
		// this is used during lengthy level loading, so pump message loop
		// Com_EventLoop();	// FIXME: if a server restarts here, BAD THINGS HAPPEN!
		// We can't call Com_EventLoop here, a restart will crash and this _does_ happen
		// if there is a map change while we are downloading at pk3.
		// ZOID
		if ( !replaySyscall ) SCR_UpdateScreen();
		return 0;
	case CG_CM_LOADMAP:
		if ( !replaySyscall ) CL_CM_LoadMap( VMA(1) );
		return 0;
	case CG_CM_NUMINLINEMODELS:
		return CM_NumInlineModels();
	case CG_CM_INLINEMODEL:
		return CM_InlineModel( args[1] );
	case CG_CM_TEMPBOXMODEL:
		return CM_TempBoxModel( VMA(1), VMA(2), /*int capsule*/ qfalse );
	case CG_CM_TEMPCAPSULEMODEL:
		return CM_TempBoxModel( VMA(1), VMA(2), /*int capsule*/ qtrue );
	case CG_CM_POINTCONTENTS:
		return CM_PointContents( VMA(1), args[2] );
	case CG_CM_TRANSFORMEDPOINTCONTENTS:
		return CM_TransformedPointContents( VMA(1), args[2], VMA(3), VMA(4) );
	case CG_CM_BOXTRACE:
		CM_BoxTrace( VMA(1), VMA(2), VMA(3), VMA(4), VMA(5), args[6], args[7], /*int capsule*/ qfalse );
		return 0;
	case CG_CM_CAPSULETRACE:
		CM_BoxTrace( VMA(1), VMA(2), VMA(3), VMA(4), VMA(5), args[6], args[7], /*int capsule*/ qtrue );
		return 0;
	case CG_CM_TRANSFORMEDBOXTRACE:
		CM_TransformedBoxTrace( VMA(1), VMA(2), VMA(3), VMA(4), VMA(5), args[6], args[7], VMA(8), VMA(9), /*int capsule*/ qfalse );
		return 0;
	case CG_CM_TRANSFORMEDCAPSULETRACE:
		CM_TransformedBoxTrace( VMA(1), VMA(2), VMA(3), VMA(4), VMA(5), args[6], args[7], VMA(8), VMA(9), /*int capsule*/ qtrue );
		return 0;
	case CG_CM_MARKFRAGMENTS:
		VM_CHECKBOUNDS3( trapVM, args[2], args[1], sizeof( vec3_t ) );
		VM_CHECKBOUNDS3( trapVM, args[5], args[4], sizeof( vec3_t ) );
		VM_CHECKBOUNDS3( trapVM, args[7], args[6], sizeof( markFragment_t ) );
		return re.MarkFragments( args[1], VMA(2), VMA(3), args[4], VMA(5), args[6], VMA(7) );
	case CG_S_STARTSOUND:
		if ( replaySyscall != CL_LiveReplayPlaying() ) return 0;
		if ( args[3] != CHAN_ANNOUNCER || (!replaySyscall && !CL_ReplayActive()) || CL_ReplayAllowAnnouncer( args[4] ) ) {
			S_StartSound( VMA(1), args[2], args[3], args[4] );
			CL_CGameSoundStarted( args[4], args[3] );
		}
		return 0;
	case CG_S_STARTLOCALSOUND:
		if ( replaySyscall != CL_LiveReplayPlaying() ) return 0;
		if ( args[2] != CHAN_ANNOUNCER || (!replaySyscall && !CL_ReplayActive()) || CL_ReplayAllowAnnouncer( args[1] ) ) {
			S_StartLocalSound( args[1], args[2] );
			CL_CGameSoundStarted( args[1], args[2] );
		}
		return 0;
	case CG_S_CLEARLOOPINGSOUNDS:
		if ( replaySyscall != CL_LiveReplayPlaying() ) return 0;
		S_ClearLoopingSounds(args[1]);
		return 0;
	case CG_S_ADDLOOPINGSOUND:
		if ( replaySyscall != CL_LiveReplayPlaying() ) return 0;
		S_AddLoopingSound( args[1], VMA(2), VMA(3), args[4] );
		return 0;
	case CG_S_ADDREALLOOPINGSOUND:
		if ( replaySyscall != CL_LiveReplayPlaying() ) return 0;
		S_AddRealLoopingSound( args[1], VMA(2), VMA(3), args[4] );
		return 0;
	case CG_S_STOPLOOPINGSOUND:
		if ( replaySyscall != CL_LiveReplayPlaying() ) return 0;
		S_StopLoopingSound( args[1] );
		return 0;
	case CG_S_UPDATEENTITYPOSITION:
		if ( replaySyscall != CL_LiveReplayPlaying() ) return 0;
		S_UpdateEntityPosition( args[1], VMA(2) );
		return 0;
	case CG_S_RESPATIALIZE:
		if ( replaySyscall != CL_LiveReplayPlaying() ) return 0;
		S_Respatialize( args[1], VMA(2), VMA(3), args[4] );
		return 0;
	case CG_S_REGISTERSOUND:
		return S_RegisterSound( VMA(1), args[2] );
	case CG_S_STARTBACKGROUNDTRACK:
		if ( !replaySyscall ) S_StartBackgroundTrack( VMA(1), VMA(2) );
		return 0;
	case CG_R_LOADWORLDMAP:
		if ( !replaySyscall ) re.LoadWorld( VMA(1) );
		return 0;
	case CG_R_REGISTERMODEL:
		return re.RegisterModel( VMA(1) );
	case CG_R_REGISTERSKIN:
		return re.RegisterSkin( VMA(1) );
	case CG_R_REGISTERSHADER:
		return re.RegisterShader( VMA(1) );
	case CG_R_REGISTERSHADERNOMIP:
		return re.RegisterShaderNoMip( VMA(1) );
	case CG_R_REGISTERFONT:
		re.RegisterFont( VMA(1), args[2], VMA(3));
		return 0;
	case CG_R_CLEARSCENE:
		re.ClearScene();
		return 0;
	case CG_R_ADDREFENTITYTOSCENE:
		re.AddRefEntityToScene( VMA(1), qfalse );
		return 0;
	case CG_R_ADDPOLYTOSCENE:
		re.AddPolyToScene( args[1], args[2], VMA(3), 1 );
		return 0;
	case CG_R_ADDPOLYSTOSCENE:
		re.AddPolyToScene( args[1], args[2], VMA(3), args[4] );
		return 0;
	case CG_R_LIGHTFORPOINT:
		return re.LightForPoint( VMA(1), VMA(2), VMA(3), VMA(4) );
	case CG_R_ADDLIGHTTOSCENE:
		re.AddLightToScene( VMA(1), VMF(2), VMF(3), VMF(4), VMF(5) );
		return 0;
	case CG_R_ADDADDITIVELIGHTTOSCENE:
		re.AddAdditiveLightToScene( VMA(1), VMF(2), VMF(3), VMF(4), VMF(5) );
		return 0;
	case CG_R_RENDERSCENE:
		if ( replaySyscall && replayArenaRender ) {
			const refdef_t *view = VM_BoundedArgPtr( trapVM, args[1], sizeof(*view) );
			if ( view && !(view->rdflags & RDF_NOWORLDMODEL) ) {
				refdef_t historical = *view;
				historical.rdflags |= RDF_OVA_ARENA_REPLAY;
				historical.fov_y = RAD2DEG( 2.f * atan( tan( DEG2RAD( historical.fov_x * .5f ) ) * 9.f / 16.f ) );
				re.RenderScene( &historical );
				replayArenaScene = qtrue;
			}
			return 0;
		}
		if ( cl_hudScale ) {
			const refdef_t *view = VM_BoundedArgPtr( trapVM, args[1], sizeof( refdef_t ) );
			if ( view ) {
				CL_RenderHudScene( view );
			}
		} else {
			re.RenderScene( VMA(1) );
		}
		return 0;
	case CG_R_SETCOLOR:
		if ( replaySyscall && replayArenaRender ) return 0;
		re.SetColor( VMA(1) );
		return 0;
	case CG_R_DRAWSTRETCHPIC:
		if ( replaySyscall && replayArenaRender ) return 0;
		if ( cl_hudScale ) {
			if (cl_hudMeasuring) CL_MeasureHudRect(VMF(1), VMF(2), VMF(3), VMF(4));
			re.DrawStretchPic( VMF(1) * cl_hudScale + cl_hudX, VMF(2) * cl_hudScale + cl_hudY,
				VMF(3) * cl_hudScale, VMF(4) * cl_hudScale, VMF(5), VMF(6), VMF(7), VMF(8), args[9] );
		} else {
			re.DrawStretchPic( VMF(1), VMF(2), VMF(3), VMF(4), VMF(5), VMF(6), VMF(7), VMF(8), args[9] );
		}
		return 0;
	case CG_R_MODELBOUNDS:
		re.ModelBounds( args[1], VMA(2), VMA(3) );
		return 0;
	case CG_R_LERPTAG:
		return re.LerpTag( VMA(1), args[2], args[3], args[4], VMF(5), VMA(6) );
	case CG_GETGLCONFIG:
		VM_CHECKBOUNDS( trapVM, args[1], sizeof( glconfig_t ) );
		CL_GetGlconfig( VMA(1) );
		return 0;
	case CG_GETGAMESTATE:
		VM_CHECKBOUNDS( trapVM, args[1], sizeof( gameState_t ) );
		if ( replaySyscall ) CL_LiveReplayGameState( VMA(1) );
		else CL_GetGameState( VMA(1) );
		return 0;
	case CG_GETCURRENTSNAPSHOTNUMBER:
		if ( replaySyscall ) CL_LiveReplaySnapshotNumber( VMA(1), VMA(2) );
		else CL_GetCurrentSnapshotNumber( VMA(1), VMA(2) );
		return 0;
	case CG_GETSNAPSHOT:
		if ( replaySyscall ) return CL_LiveReplaySnapshot( args[1], VMA(2) );
		return CL_GetSnapshot( args[1], VMA(2) );
	case CG_GETSERVERCOMMAND:
		if ( replaySyscall ) return CL_ReplayConfigCommand( args[1] );
		return CL_GetServerCommand( args[1] );
	case CG_GETCURRENTCMDNUMBER:
		if ( replaySyscall ) return 0;
		return CL_GetCurrentCmdNumber();
	case CG_GETUSERCMD:
		if ( replaySyscall ) return qfalse;
		return CL_GetUserCmd( args[1], VMA(2) );
	case CG_SETUSERCMDVALUE:
		if ( !replaySyscall ) CL_SetUserCmdValue( args[1], VMF(2) );
		return 0;
	case CG_MEMORY_REMAINING:
		return Hunk_MemoryRemaining();
	case CG_KEY_ISDOWN:
		return !replaySyscall && Key_IsDown( args[1] );
	case CG_KEY_GETCATCHER:
		return Key_GetCatcher();
	case CG_KEY_SETCATCHER:
		if ( replaySyscall ) return 0;
		// Don't allow the cgame module to close the console
		Key_SetCatcher( args[1] | ( Key_GetCatcher( ) & KEYCATCH_CONSOLE ) );
		return 0;
	case CG_KEY_GETKEY:
		return Key_GetKey( VMA(1) );

	// shared syscalls
	case TRAP_MEMSET:
		VM_CHECKBOUNDS( trapVM, args[1], args[3] );
		Com_Memset( VMA(1), args[2], args[3] );
		return args[1];
	case TRAP_MEMCPY:
		VM_CHECKBOUNDS2( trapVM, args[1], args[2], args[3] );
		Com_Memcpy( VMA(1), VMA(2), args[3] );
		return args[1];
	case TRAP_STRNCPY:
		VM_CHECKBOUNDS( trapVM, args[1], args[3] );
		Q_strncpy( VMA(1), VMA(2), args[3] );
		return args[1];
	case TRAP_SIN:
		return FloatAsInt( sin( VMF(1) ) );
	case TRAP_COS:
		return FloatAsInt( cos( VMF(1) ) );
	case TRAP_ATAN2:
		return FloatAsInt( atan2( VMF(1), VMF(2) ) );
	case TRAP_SQRT:
		return FloatAsInt( sqrt( VMF(1) ) );

	case CG_FLOOR:
		return FloatAsInt( floor( VMF(1) ) );
	case CG_CEIL:
		return FloatAsInt( ceil( VMF(1) ) );
	case CG_TESTPRINTINT:
		return sprintf( VMA(1), "%i", (int)args[2] );
	case CG_TESTPRINTFLOAT:
		return sprintf( VMA(1), "%f", VMF(2) );
	case CG_ACOS:
		return FloatAsInt( Q_acos( VMF(1) ) );

	case CG_PC_ADD_GLOBAL_DEFINE:
		return botlib_export->PC_AddGlobalDefine( VMA(1) );
	case CG_PC_LOAD_SOURCE:
		return botlib_export->PC_LoadSourceHandle( VMA(1) );
	case CG_PC_FREE_SOURCE:
		return botlib_export->PC_FreeSourceHandle( args[1] );
	case CG_PC_READ_TOKEN:
		return botlib_export->PC_ReadTokenHandle( args[1], VMA(2) );
	case CG_PC_SOURCE_FILE_AND_LINE:
		return botlib_export->PC_SourceFileAndLine( args[1], VMA(2), VMA(3) );

	case CG_S_STOPBACKGROUNDTRACK:
		if ( replaySyscall ) return 0;
		S_StopBackgroundTrack();
		return 0;

	case CG_REAL_TIME:
		return Com_RealTime( VMA(1) );
	case CG_SNAPVECTOR:
		Sys_SnapVector( VMA(1) );
		return 0;

	case CG_CIN_PLAYCINEMATIC:
		return CIN_PlayCinematic(VMA(1), args[2], args[3], args[4], args[5], args[6]);

	case CG_CIN_STOPCINEMATIC:
		return CIN_StopCinematic(args[1]);

	case CG_CIN_RUNCINEMATIC:
		return CIN_RunCinematic(args[1]);

	case CG_CIN_DRAWCINEMATIC:
		CIN_DrawCinematic(args[1]);
		return 0;

	case CG_CIN_SETEXTENTS:
		CIN_SetExtents(args[1], args[2], args[3], args[4], args[5]);
		return 0;

	case CG_R_REMAP_SHADER:
		if ( !replaySyscall ) re.RemapShader( VMA(1), VMA(2), VMA(3) );
		return 0;

/*
	case CG_LOADCAMERA:
		return loadCamera(VMA(1));

	case CG_STARTCAMERA:
		startCamera(args[1]);
		return 0;

	case CG_GETCAMERAINFO:
		return getCameraInfo(args[1], VMA(2), VMA(3));
*/
	case CG_GET_ENTITY_TOKEN:
		VM_CHECKBOUNDS( trapVM, args[1], args[2] );
		if ( replaySyscall ) {
			const char *token = COM_Parse( &replayEntityToken );
			Q_strncpyz( VMA(1), token, args[2] );
			if ( !replayEntityToken ) replayEntityToken = CM_EntityString();
			return *token != '\0';
		}
		return re.GetEntityToken( VMA(1), args[2] );

	case CG_OVA_POINT_CLUSTER:
		if ( !CM_NumClusters() || !VM_BoundedArgPtr( trapVM, args[1], sizeof( vec3_t ) ) ||
		     !CL_ValidClusterPoint( VMA(1) ) ) {
			return -1;
		}
		return CM_LeafCluster( CM_PointLeafnum( VMA(1) ) );
	case CG_OVA_CLUSTER_VISIBLE: {
		const int clusters = CM_NumClusters();
		const intptr_t from = args[1], to = args[2];
		const byte *pvs;
		if ( from < 0 || to < 0 || from >= clusters || to >= clusters ) {
			return qtrue;
		}
		pvs = CM_ClusterPVS( (int)from );
		return !pvs || ( pvs[to >> 3] & ( 1 << (to & 7) ) ) != 0;
	}
	case CG_OVA_REGISTER_INDEX_PATTERN:
		if ( args[1] < 3 || args[1] > OVA_INDEX_MAX_VERTICES ||
		     args[2] < 3 || args[2] > OVA_INDEX_MAX_INDICES ||
		     !VM_BoundedArgPtr( trapVM, args[3], args[2] * sizeof( int ) ) ) {
			return 0;
		}
		return re.OVARegisterIndexPattern( args[1], args[2], VMA(3) );
	case CG_OVA_ADD_INDEXED_POLY: {
		const int count = re.OVAIndexPatternVertices( args[2] );
		if ( count && VM_BoundedArgPtr( trapVM, args[3], count * sizeof( polyVert_t ) ) ) {
			re.OVAAddIndexedPoly( args[1], args[2], VMA(3) );
		}
		return 0;
	}
	case CG_OVA_BOX_SINGLE_CLUSTER:
		if ( !VM_BoundedArgPtr( trapVM, args[1], sizeof( vec3_t ) ) ||
		     !VM_BoundedArgPtr( trapVM, args[2], sizeof( vec3_t ) ) ) {
			return -1;
		}
		return CL_BoxSingleCluster( VMA(1), VMA(2) );
	case CG_OVA_KEYNUM_TO_STRING:
		if ( args[3] >= 1 && args[3] <= MAX_STRING_CHARS && VM_BoundedArgPtr( trapVM, args[2], args[3] ) ) {
			Q_strncpyz( VMA(2), Key_KeynumToString( args[1] ), args[3] );
		}
		return 0;
	case CG_OVA_MICROSECONDS:
		return CL_FrameMicroseconds();
	case CG_OVA_REPLAY_CAMERA: {
		float *pose = VM_BoundedArgPtr( trapVM, args[1], 6 * sizeof(float) );
		return pose && CL_ReplayCamera( pose );
	}
	case CG_OVA_INTEGRATED_TAUNT_TAG: {
		orientation_t *tag = VM_BoundedArgPtr( trapVM, args[1], sizeof(*tag) );
		return (!args[1] || tag) && re.IntegratedTauntTag && args[3] >= 0 && args[4] >= 0 &&
			re.IntegratedTauntTag(tag, args[2], args[3], args[4], VMF(5), args[6], args[7]);
	}
	case CG_OVA_REPLAY_SCORES: {
		int *rows = VM_BoundedArgPtr( trapVM, args[2], MAX_CLIENTS * 8 * sizeof(int) );
		return rows && (replaySyscall || CL_ReplayActive()) ? CL_ReplayScoreboard( args[1], rows ) : -1;
	}
	case CG_OVA_HUD_TRANSFORM: {
		float scale = VMF(1), x = VMF(2), y = VMF(3);
		cl_hudScale = 0;
		if ( cl_cgameDrawing && scale >= 0.25f && scale <= 2.0f &&
		     fabsf( x ) <= 3.0f * cls.glconfig.vidWidth && fabsf( y ) <= 3.0f * cls.glconfig.vidHeight ) {
			cl_hudScale = scale;
			cl_hudX = x;
			cl_hudY = y;
		}
		return 0;
	}
	case CG_OVA_HUD_BOUNDS: {
		float *bounds;
		if (!cl_cgameDrawing) return qfalse;
		if (!args[1]) {
			cl_hudMeasuring = qtrue;
			cl_hudMeasured = qfalse;
			return qfalse;
		}
		cl_hudMeasuring = qfalse;
		bounds = VM_BoundedArgPtr(trapVM, args[1], sizeof(cl_hudBounds));
		if (!bounds || !cl_hudMeasured) return qfalse;
		memcpy(bounds, cl_hudBounds, sizeof(cl_hudBounds));
		return qtrue;
	}
	case CG_R_INPVS:
		return re.inPVS( VMA(1), VMA(2) );

	// engine extensions
	case CG_R_ADDREFENTITYTOSCENE2:
		re.AddRefEntityToScene( VMA(1), qtrue );
		return 0;

	case CG_R_ADDLINEARLIGHTTOSCENE:
		re.AddLinearLightToScene( VMA(1), VMA(2), VMF(3), VMF(4), VMF(5), VMF(6) );
		return 0;

	case CG_R_FORCEFIXEDDLIGHTS:
		if ( !replaySyscall ) CL_ForceFixedDlights();
		return 0;

	case CG_IS_RECORDING_DEMO:
		return clc.demorecording;

	case CG_CVAR_SETDESCRIPTION:
		if ( !replaySyscall ) Cvar_SetDescription2( (const char*)VMA(1), (const char*)VMA(2) );
		return 0;

	case CG_KEY_CAPSLOCK_ON:
		return Key_CapsLockOn();

	case CG_TRAP_GETVALUE:
		VM_CHECKBOUNDS( trapVM, args[1], args[2] );
		return CL_GetValue( VMA(1), args[2], VMA(3) );

	default:
		Com_Error( ERR_DROP, "Bad cgame system trap: %ld", (long int) args[0] );
	}
	return 0;
}

intptr_t CL_CallReplayCGame( int command, int a, int b, int c ) {
	intptr_t result;
	if ( !replayVM || replayFault ) return -1;
	if ( setjmp( replayError ) ) {
		replayVM->callLevel = 0;
		replayFault = qtrue;
		replaySyscall = qfalse;
		return -1;
	}
	replaySyscall = qtrue;
	result = VM_Call( replayVM, 3, command, a, b, c );
	replaySyscall = qfalse;
	return result;
}

qboolean CL_PrepareRoundReplayVM( void ) {
	const int64_t start = Sys_Microseconds();
	qboolean reused = qfalse;

	if ( replayVM ) {
		replayVM = VM_Restart( replayVM );
		reused = replayVM != NULL;
	}
	if ( !replayVM ) replayVM = VM_Create( VM_CGAME_REPLAY, CL_CgameSystemCalls, NULL, VMI_COMPILED );
	Com_DPrintf( "OVA_ROUND_REPLAY_VM reused=%i us=%i\n", reused, (int)(Sys_Microseconds() - start) );
	return replayVM != NULL;
}

qboolean CL_StartReplayCGame( int client, qboolean prepared ) {
	const int64_t start = Sys_Microseconds();
	qboolean ready;

	replayFault = qfalse;
	replayEntityToken = CM_EntityString();
	if ( !prepared ) {
		CL_StopReplayCGame( qfalse );
		replayVM = VM_Create( VM_CGAME_REPLAY, CL_CgameSystemCalls, NULL, VMI_COMPILED );
	}
	ready = replayVM && CL_CallReplayCGame( CG_OVA_REPLAY_RESET, client, qfalse, qfalse ) == 1 &&
		CL_CallReplayCGame( CG_INIT, 0, 0, client ) == 0;
	if ( prepared ) Com_DPrintf( "OVA_ROUND_REPLAY_INIT ready=%i us=%i\n", ready, (int)(Sys_Microseconds() - start) );
	return ready;
}

void CL_StopReplayCGame( qboolean keepVM ) {
	if ( !keepVM || replayFault ) {
		VM_Free( replayVM );
		replayVM = NULL;
	}
	FS_VM_CloseFiles( H_CGAME_REPLAY );
}

qboolean CL_ReplayMatchesWorld( const char *map, int checksum ) {
	return cgvm && checksum == cl_cgameMapChecksum && !Q_stricmp( cl.mapname, va( "maps/%s.bsp", map ) );
}

qboolean CL_ReplayLiveVoiceFinished( void ) {
	return !liveVoiceUntil || (int)((unsigned)Sys_Milliseconds() - liveVoiceUntil) >= 0;
}


/*
====================
CL_DllSyscall
====================
*/
static intptr_t QDECL CL_DllSyscall( intptr_t arg, ... ) {
#if !id386 || defined __clang__
	intptr_t	args[10]; // max.count for cgame
	va_list	ap;
	int i;

	args[0] = arg;
	va_start( ap, arg );
	for (i = 1; i < ARRAY_LEN( args ); i++ )
		args[ i ] = va_arg( ap, intptr_t );
	va_end( ap );

	return CL_CgameSystemCalls( args );
#else
	return CL_CgameSystemCalls( &arg );
#endif
}


/*
====================
CL_InitCGame

Should only be called by CL_StartHunkUsers
====================
*/
void CL_InitCGame( void ) {
	const char			*info;
	const char			*mapname;
	int					t1, t2;
	vmInterpret_t		interpret;

	cl.previousWeapon = WP_NONE;
	cl.weaponSpawnCount = -1;
	Cbuf_NestedReset();

	t1 = Sys_Milliseconds();

	// put away the console
	Con_Close();

	// find the current mapname
	info = cl.gameState.stringData + cl.gameState.stringOffsets[ CS_SERVERINFO ];
	mapname = Info_ValueForKey( info, "mapname" );
	Com_sprintf( cl.mapname, sizeof( cl.mapname ), "maps/%s.bsp", mapname );

	// allow vertex lighting for in-game elements
	re.VertexLighting( qtrue );

	// load the dll or bytecode
	interpret = Cvar_VariableIntegerValue( "vm_cgame" );
	if ( cl_connectedToPureServer )
	{
		// if sv_pure is set we only allow qvms to be loaded
		if ( interpret != VMI_COMPILED && interpret != VMI_BYTECODE )
			interpret = VMI_COMPILED;
	}

	cgvm = VM_Create( VM_CGAME, CL_CgameSystemCalls, CL_DllSyscall, interpret );
	if ( !cgvm ) {
		Com_Error( ERR_DROP, "VM_Create on cgame failed" );
	}
	cls.state = CA_LOADING;
	if ( CL_ReplayActive() ) VM_Call( cgvm, 2, CG_OVA_REPLAY_RESET, clc.clientNum, qfalse );

	// init for this gamestate
	// use the lastExecutedServerCommand instead of the serverCommandSequence
	// otherwise server commands sent just before a gamestate are dropped
	VM_Call( cgvm, 3, CG_INIT, clc.serverMessageSequence, clc.lastExecutedServerCommand, clc.clientNum );
	if ( CL_ReplayActive() ) CL_ReplayInitAudio();

	// reset any CVAR_CHEAT cvars registered by cgame
	if ( !clc.demoplaying && !cl_connectedToCheatServer )
		Cvar_SetCheatState();

	t2 = Sys_Milliseconds();

	Com_Printf( "CL_InitCGame: %5.2f seconds\n", (t2-t1)/1000.0 );

	// have the renderer touch all its images, so they are present
	// on the card even if the driver does deferred loading
	re.EndRegistration();

	// make sure everything is paged in
	if (!Sys_LowPhysicalMemory()) {
		Com_TouchMemory();
	}

	// clear anything that got printed
	Con_ClearNotify ();

	// do not allow vid_restart for first time
	cls.lastVidRestart = Sys_Milliseconds();

	// The VM and renderer are ready. The next usercmd requests the first snapshot.
	cls.state = CA_PRIMED;
	CL_ReplayVideoRestart();
	if ( !clc.demoplaying && Key_GetCatcher() == 0 ) {
		SCR_UpdateScreen();
	}
}


/*
====================
CL_GameCommand

See if the current console command is claimed by the cgame
====================
*/

qboolean CL_GameCommand( void ) {
	qboolean bRes;

	if ( !cgvm ) {
		return qfalse;
	}

	if ( Cmd_Argc() == 2 && !Q_stricmp( Cmd_Argv( 0 ), "weapon" ) &&
	     !Q_stricmp( Cmd_Argv( 1 ), "toggle" ) ) {
		if ( !CL_CanToggleWeapon() || cl.previousWeapon == WP_NONE )
			return qtrue;
		// Reuse the normal weapon command and all its availability checks.
		Cmd_TokenizeString( va( "weapon %d", cl.previousWeapon ) );
	}

	bRes = (qboolean)VM_Call( cgvm, 0, CG_CONSOLE_COMMAND );

	Cbuf_NestedReset();

	return bRes;
}


/*
=====================
CL_CGameRendering
=====================
*/
void CL_CGameRendering( stereoFrame_t stereo ) {
    cl_replayLayoutDrawn=qfalse;
	cl_cgameDrawing = qtrue;
	cl_hudScale = 0;
	cl_hudMeasuring = qfalse;
	if ( cls.state == CA_ACTIVE && cl.snap.valid && (!clc.demoplaying || CL_ReplayActive()) ) {
		Com_FrameTraceSnapshotClock( cl.serverTime, cl.snap.serverTime );
	}
	if ( CL_LiveReplayPlaying() ) {
		const qboolean replayDrawn = CL_CallReplayCGame( CG_DRAW_ACTIVE_FRAME, CL_LiveReplayTime(), stereo, qtrue ) >= 0;
		if ( !replayDrawn ) {
			CL_LiveReplayStop();
			VM_Call( cgvm, 3, CG_DRAW_ACTIVE_FRAME, cl.serverTime, stereo, clc.demoplaying );
		} else if ( cl_backgroundSnapshots ) {
			const qboolean drawOverlay = !CL_VideoRecording() || CL_ReplayCapturePaused();
			int start=0;
            const int kind=drawOverlay?CL_LiveReplayLayout(&start):0;
            cl_replayLayoutDrawn = VM_Call(cgvm,3,CG_OVA_PROCESS_SNAPSHOTS,cl.serverTime,kind,start)==561;
		}
	} else {
		CL_HistoricalArenaTick();
		if ( CL_ArenaReplayFrame() ) {
			const qhandle_t shader = re.ArenaReplayShader();
			if ( shader ) {
				intptr_t result;
				replayArenaRender = qtrue;
				replayArenaScene = qfalse;
				CL_ArenaReplayContext( qtrue );
				result = CL_CallReplayCGame( CG_DRAW_ACTIVE_FRAME, CL_LiveReplayTime(), stereo, qtrue );
				CL_ArenaReplayContext( qfalse );
				if ( result < 0 ) CL_LiveReplayStop();
				else if ( replayArenaScene ) CL_ArenaReplaySetShader( shader );
				replayArenaRender = qfalse;
			} else {
				Com_DPrintf( "Arena replay target is unavailable on this renderer configuration.\n" );
				CL_LiveReplayStop();
			}
			cl_hudScale = 0;
			cl_hudMeasuring = qfalse;
		}
		VM_Call( cgvm, 3, CG_DRAW_ACTIVE_FRAME, cl.serverTime, stereo, clc.demoplaying );
	}
	cl_hudScale = 0;
	cl_cgameDrawing = qfalse;
#ifdef DEBUG
	VM_Debug( 0 );
#endif
}


/* A fullscreen menu can leave the VM behind while the engine continues to
 * acknowledge server commands. Advance the same snapshots as normal rendering
 * without building a hidden world frame. */
void CL_CGameBackgroundSnapshots( void ) {
	if ( cl_backgroundSnapshots && cgvm && cls.state == CA_ACTIVE &&
	     cl.snap.valid && !clc.demoplaying &&
	     cl.snap.serverCommandNum > clc.lastExecutedServerCommand ) {
		VM_Call( cgvm, 2, CG_OVA_PROCESS_SNAPSHOTS, cl.serverTime, qfalse );
	}
}

/*
==================
CL_AdjustTimeDelta

Adjust the clients view of server time.

We track server time from the arriving snapshots. Variable network
latency requires the estimate to drift with connection conditions.

Our ideal time would be to have the adjusted time approach, but not pass,
the very latest snapshot.

Adjustments are only made when a new snapshot arrives with a rational
latency, which keeps the adjustment process framerate independent and
prevents massive overadjustment during times of significant packet loss
or bursted delayed packets.
=================
*/

#define	RESET_TIME	500

static void CL_AdjustTimeDelta( void ) {
	int		newDelta;
	int		deltaDelta;

	cl.newSnapshots = qfalse;

	// the delta never drifts when replaying a demo
	if ( clc.demoplaying ) {
		return;
	}

	newDelta = cl.snap.serverTime - cls.realtime;
	deltaDelta = abs( newDelta - cl.serverTimeDelta );

	if ( deltaDelta > 100 && newDelta < cl.serverTimeDelta ) {
		// A delayed snapshot must not roll the transmitted command clock
		// back. Recover the offset through the existing forward-only drift.
		const int correction = cl.serverTimeDelta - newDelta;
		cl.pendingTimeDrift = deltaDelta > RESET_TIME ? correction : (correction + 1) / 2;
		if ( cl_showTimeDelta->integer ) {
			Com_Printf( "<DRIFT> " );
		}
	} else if ( deltaDelta > RESET_TIME ) {
		cl.pendingTimeDrift = 0;
		cl.serverTimeDelta = newDelta;
		cl.oldServerTime = cl.snap.serverTime;
		cl.serverTime = cl.snap.serverTime;
		if ( cl_showTimeDelta->integer ) {
			Com_Printf( "<RESET> " );
		}
	} else if ( deltaDelta > 100 ) {
		// fast adjust, cut the difference in half
		if ( cl_showTimeDelta->integer ) {
			Com_Printf( "<FAST> " );
		}
		cl.pendingTimeDrift = 0;
		cl.serverTimeDelta = ( cl.serverTimeDelta + newDelta ) >> 1;
	} else {
		// slow drift adjust, only move 1 or 2 msec

		// if any of the frames between this and the previous snapshot
		// had to be extrapolated, nudge our sense of time back a little
		// the granularity of +1 / -2 is too high for timescale modified frametimes
		if ( com_timescale->value == 0 || com_timescale->value == 1 ) {
			if ( cl.extrapolatedSnapshot ) {
				cl.pendingTimeDrift = 2;
			} else {
				// otherwise, move our sense of time forward to minimize total latency
				cl.serverTimeDelta++;
			}
		}
	}
	cl.extrapolatedSnapshot = qfalse;

	if ( cl_showTimeDelta->integer ) {
		Com_Printf( "%i ", cl.serverTimeDelta );
	}
}


/*
==================
CL_FirstSnapshot
==================
*/
#include "../qcommon/ova_generated_map.h"

static void CL_RememberGeneratedMap(void) {
	const char *info=cl.gameState.stringData+cl.gameState.stringOffsets[CS_SERVERINFO];
	const char *map=Info_ValueForKey(info,"mapname");
	const char *id,*path;
	char line[32];
	FILE *history;
	if (clc.demoplaying || !OVA_GeneratedMapName(map) || Q_stricmp(FS_GetCurrentGameDir(),"openvamparena")) return;
	if (!com_sv_running->integer) FS_RecordRaceMap(map);
	id=map+sizeof(OVA_GENERATED_MAP_PREFIX)-1;
	path=FS_BuildOSPath(FS_GetHomePath(),FS_GetCurrentGameDir(),"generated-history.txt");
	history=Sys_FOpen(path,"a+b");
	if (!history) return;
	rewind(history);
	while (fgets(line,sizeof(line),history))
		if (!strncmp(line,id,14) && line[14]=='\n') { fclose(history); return; }
	if (!ferror(history) && !fseek(history,0,SEEK_END)) fprintf(history,"%s\n",id);
	fclose(history);
}

static void CL_FirstSnapshot( void ) {
	// ignore snapshots that don't have entities
	if ( cl.snap.snapFlags & SNAPFLAG_NOT_ACTIVE ) {
		return;
	}
	cls.state = CA_ACTIVE;
	CL_RememberGeneratedMap();

	// clear old game so we will not switch back to old mod on disconnect
	CL_ResetOldGame();

	// set the timedelta so we are exactly on this first frame
	cl.serverTimeDelta = cl.snap.serverTime - cls.realtime;
	cl.oldServerTime = cl.snap.serverTime;

	clc.timeDemoBaseTime = cl.snap.serverTime;

	// if this is the first frame of active play,
	// execute the contents of activeAction now
	// this is to allow scripting a timedemo to start right
	// after loading
	if ( cl_activeAction->string[0] ) {
		Cbuf_AddText( cl_activeAction->string );
		Cbuf_AddText( "\n" );
		Cvar_Set( "activeAction", "" );
	}

	Sys_BeginProfiling();
}


/*
==================
CL_SetCGameTime
==================
*/
void CL_SetCGameTime( void ) {
	qboolean demoFreezed;

	if ( CL_ReplayActive() && CL_ReplayFrame() ) return;

	// getting a valid frame message ends the connection process
	if ( cls.state != CA_ACTIVE ) {
		if ( cls.state != CA_PRIMED ) {
			return;
		}
		if ( clc.demoplaying ) {
			// we shouldn't get the first snapshot on the same frame
			// as the gamestate, because it causes a bad time skip
			if ( !clc.firstDemoFrameSkipped ) {
				clc.firstDemoFrameSkipped = qtrue;
				return;
			}
			CL_ReadDemoMessage();
		}
		if ( cl.newSnapshots ) {
			cl.newSnapshots = qfalse;
			CL_FirstSnapshot();
		}
		if ( cls.state != CA_ACTIVE ) {
			return;
		}
	}

	// if we have gotten to this point, cl.snap is guaranteed to be valid
	if ( !cl.snap.valid ) {
		Com_Error( ERR_DROP, "CL_SetCGameTime: !cl.snap.valid" );
	}

	// allow pause in single player
	if ( sv_paused->integer && CL_CheckPaused() && com_sv_running->integer ) {
		// Wall time advances while the listen server is stopped. Anchor the
		// offset here so the first resumed usercmd stays on the game clock.
		cl.serverTimeDelta = cl.serverTime - cls.realtime;
		return;
	}

	if ( cl.snap.serverTime - cl.oldFrameServerTime < 0 ) {
		Com_Error( ERR_DROP, "cl.snap.serverTime < cl.oldFrameServerTime" );
	}
	cl.oldFrameServerTime = cl.snap.serverTime;

	// get our current view of time
	demoFreezed = clc.demoplaying && com_timescale->value == 0.0f;
	// Change only the local demo clock. Keep fractional milliseconds so
	// quarter speed works even at high frame rates, without changing timescale.
	if ( clc.demoplaying && clc.demofile && !com_timedemo->integer && !demoFreezed ) {
		const int ticks = cls.frametime * clc.demoRateQuarters + clc.demoRateRemainder;
		if ( clc.demoMenuPaused ) demoFreezed = qtrue;
		else {
			cl.serverTimeDelta += ticks / 4 - cls.frametime;
			clc.demoRateRemainder = ticks % 4;
		}
	}
	if ( demoFreezed ) {
		// \timescale 0 is used to lock a demo in place for single frame advances
		cl.serverTimeDelta -= cls.frametime;
	} else {
		// Keep at least one millisecond of progress after normal drift.
		// At 500 FPS a two-millisecond step used to repeat the previous
		// command time, so GAME dropped a fresh command as a duplicate.
		if ( cl.pendingTimeDrift && cls.frametime > 1 ) {
			const int step = MIN( cl.pendingTimeDrift, cls.frametime - 1 );
			cl.pendingTimeDrift -= step;
			cl.serverTimeDelta -= step;
		}

		// Usercmd timestamps follow this clock. Keep render offsets out of it.
		cl.serverTime = cls.realtime + cl.serverTimeDelta;

		// A serverTimeDelta adjustment must never send time backwards.
		if ( cl.serverTime - cl.oldServerTime < 0 ) {
			cl.serverTime = cl.oldServerTime;
		}
		cl.oldServerTime = cl.serverTime;

		// Reserve time before the newest snapshot while adjusting the shared clock.
		if ( cls.realtime + cl.serverTimeDelta - cl.snap.serverTime >= -5 ) {
			cl.extrapolatedSnapshot = qtrue;
		}
	}

	// if we have gotten new snapshots, drift serverTimeDelta
	// don't do this every frame, or a period of packet loss would
	// make a huge adjustment
	if ( cl.newSnapshots ) {
		CL_AdjustTimeDelta();
	}

	if ( !clc.demoplaying ) {
		return;
	}

	// if we are playing a demo back, we can just keep reading
	// messages from the demo file until the cgame definitely
	// has valid snapshots to interpolate between

	// a timedemo will always use a deterministic set of time samples
	// no matter what speed machine it is run on,
	// while a normal demo may have different time samples
	// each time it is played back
	if ( com_timedemo->integer ) {
		if ( !clc.timeDemoStart ) {
			clc.timeDemoStart = Sys_Milliseconds();
		}
		clc.timeDemoFrames++;
		cl.serverTime = clc.timeDemoBaseTime + clc.timeDemoFrames * 50;
	}

	//while ( cl.serverTime >= cl.snap.serverTime ) {
	while ( cl.serverTime - cl.snap.serverTime >= 0 ) {
		// feed another message, which should change
		// the contents of cl.snap
		CL_ReadDemoMessage();
		if ( cls.state != CA_ACTIVE ) {
			return; // end of demo
		}
	}
}
