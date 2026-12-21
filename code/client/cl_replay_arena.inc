/* SPDX-License-Identifier: GPL-2.0-or-later */

static qboolean Replay_ArenaTimelinePath( const char *archive, char *path ) {
	const size_t length = strlen( archive );
	if ( length >= MAX_QPATH || !COM_CompareExtension( archive, ".ovareplay" ) ) return qfalse;
	Q_strncpyz( path, archive, MAX_QPATH );
	strcpy( path + length - strlen(".ovareplay"), ".ovaboards" );
	return qtrue;
}

static void Replay_SaveArenaHistory( void ) {
	char path[MAX_QPATH], text[512] = "OVA-BOARDS-2\n";
	int i;
	if ( !arenaRecording.count || !Replay_ArenaTimelinePath( arenaRecording.archive, path ) ) return;
	for ( i = 0; i < arenaRecording.count; ++i ) {
		const arenaPresentation_t *event = &arenaRecording.events[i];
		Q_strcat( text, sizeof(text), va( "%d %d %d %d %s\n", event->start, event->end, event->source, event->camera, event->clip ) );
	}
	FS_WriteFile( path, text, strlen(text) );
}

void CL_ReplayArenaArchive( int serial, const char *path ) {
	if ( serial != arenaRecording.serial || !serial ) return;
	Q_strncpyz( arenaRecording.archive, path, sizeof(arenaRecording.archive) );
	Replay_SaveArenaHistory();
}

void CL_ReplayArenaRecord( int serial ) {
	memset( &arenaRecording, 0, sizeof(arenaRecording) );
	arenaRecording.serial = serial;
	arenaRecording.serverId = cl.serverId;
}

static void Replay_RememberArena( void ) {
	if ( liveReplay.arena && arenaVisibleAt > 0 && cl.serverTime > arenaVisibleAt &&
		 arenaRecording.serial && arenaRecording.serverId == cl.serverId &&
		 arenaRecording.count < ARRAY_LEN(arenaRecording.events) &&
		 cl.serverTime - arenaVisibleAt <= OVA_HIGHLIGHT_MAX_MSEC &&
		 (!arenaRecording.count || arenaVisibleAt >= arenaRecording.events[arenaRecording.count - 1].end) ) {
		arenaPresentation_t *event = &arenaRecording.events[arenaRecording.count++];
		event->start = arenaVisibleAt;
		event->end = cl.serverTime;
		event->source = arenaSourceAt;
		event->camera = liveReplay.arenaCamera;
		Q_strncpyz( event->clip, replay.path, sizeof(event->clip) );
		Replay_SaveArenaHistory();
	}
	arenaVisibleAt = arenaSourceAt = 0;
}

static void Replay_LoadArenaHistory( const char *archive ) {
	static const char prefix[] = "OVA-BOARDS-";
	const size_t headerSize = sizeof(prefix) + 1;
	char path[MAX_QPATH], text[512];
	char *line;
	fileHandle_t file;
	int size, version, end = replay.firstTime;
	if ( !Replay_ArenaTimelinePath( archive, path ) ) return;
	size = FS_Home_FOpenFileRead( path, &file );
	if ( !file ) return;
	if ( size >= (int)headerSize && size < (int)sizeof(text) && FS_Read( text, size, file ) == size ) {
		text[size] = '\0';
		version = text[sizeof(prefix) - 1] - '0';
		line = text + headerSize;
		if ( !memcmp( text, prefix, sizeof(prefix) - 1 ) && (version == 1 || version == 2) && line[-1] == '\n' ) while ( *line ) {
			arenaPresentation_t event = {0};
			char *next = strchr( line, '\n' );
			char extra;
			int fields;
			long long start, stop, source;
			if ( !next || arenaHistory.count == ARRAY_LEN(arenaHistory.events) ) break;
			*next = '\0';
			fields = version == 1 ?
				sscanf( line, "%10lld %10lld %10lld %63s %c", &start, &stop, &source, event.clip, &extra ) :
				sscanf( line, "%10lld %10lld %10lld %2d %63s %c", &start, &stop, &source, &event.camera, event.clip, &extra );
			if ( fields != version + 3 || event.camera < 0 || event.camera > 2 ||
				 start < end || stop <= start || stop > replay.lastTime ||
				 stop - start > OVA_HIGHLIGHT_MAX_MSEC || source < replay.firstTime ||
				 source >= start || !COM_CompareExtension( event.clip, ".ovareplay" ) ||
				 (strncmp( event.clip, "replays/arena-", 14 ) && strncmp( event.clip, "replays/highlight-", 18 )) ||
				 strspn( event.clip + 8, "abcdefghijklmnopqrstuvwxyz0123456789-." ) != strlen( event.clip + 8 ) ) break;
			event.start = (int)start;
			event.end = (int)stop;
			event.source = (int)source;
			arenaHistory.events[arenaHistory.count++] = event;
			end = event.end;
			line = next + 1;
		}
	}
	FS_FCloseFile( file );
}

void CL_ArenaReplayContext( qboolean board ) {
	replayContext = board && boardReplay ? boardReplay : &mainReplay;
}

static void Replay_StopHistoricalBoard( void ) {
	if ( !boardReplay ) return;
	CL_ArenaReplayContext( qtrue );
	CL_ReplayClose();
	CL_ArenaReplayContext( qfalse );
	free( boardReplay );
	boardReplay = NULL;
	raceBoard.end = 0;
}

void CL_ReplayRaceBoardStop( void ) {
	if ( raceBoard.end ) Replay_StopHistoricalBoard();
}

void CL_ReplayRaceBoardStart( const char *path, int seat, int start, int end, const char *name ) {
	qboolean ok;
	if ( mainReplay.file || cls.state != CA_ACTIVE || clc.demoplaying ) return;
	Replay_StopHistoricalBoard();
	boardReplay = calloc( 1, sizeof(*boardReplay) );
	if ( !boardReplay ) return;
	raceBoard.serverId = cl.serverId;
	raceBoard.seat = seat;
	raceBoard.start = start;
	raceBoard.end = end;
	Q_strncpyz( raceBoard.name, name, sizeof(raceBoard.name) );
	CL_ArenaReplayContext( qtrue );
	replay.live = replay.historicalBoard = liveReplay.arena = qtrue;
	replay.player = seat;
	replay.speed = 1;
	replay.length = FS_Home_FOpenFileRead( path, &replay.file );
	ok = replay.file && Replay_ReadMetadata() && replay.gametype == 2 &&
		CL_ReplayMatchesWorld( replay.map, replay.checksum );
	CL_ArenaReplayContext( qfalse );
	if ( !ok ) CL_ReplayRaceBoardStop();
}

static void Replay_RaceBoardTick( void ) {
	int steps = 0;
	qboolean ok = qtrue;
	if ( cls.state != CA_ACTIVE || cl.serverId != raceBoard.serverId || clc.demoplaying ||
	     !Cvar_VariableIntegerValue( "cg_ovaArenaHighlights" ) ) {
		CL_ReplayRaceBoardStop();
		return;
	}
	/* Retain the clip while out of view without decoding unused frames. */
	if ( !liveReplay.boardSeen || (unsigned)Sys_Milliseconds() - liveReplay.boardSeen > 150 ) return;
	CL_ArenaReplayContext( qtrue );
	if ( !replay.started ) {
		ok = Replay_IndexStep();
		if ( ok && replay.scanPosition == replay.endOffset )
			ok = raceBoard.start >= replay.firstTime && raceBoard.end <= replay.lastTime &&
				Replay_Seek( raceBoard.start );
	} else {
		const int target = MIN( raceBoard.end, (int64_t)replay.targetPosition +
			MAX( 0, MIN( 200, cls.realFrametime ) ) );
		if ( replay.position >= raceBoard.end ) {
			ok = Replay_Seek( raceBoard.start );
			if ( ok && liveReplay.boardShader )
				Com_DPrintf( "OVA_RACE_BOARD_LOOP client=%i start=%i end=%i\n",
					raceBoard.seat, raceBoard.start, raceBoard.end );
		} else {
			replay.targetPosition = target;
			while ( ok && replay.frame.time <= target && replay.nextOffset < replay.endOffset &&
			        steps++ < PACKET_BACKUP / 2 ) {
				replayChunk_t chunk;
				ok = Replay_FrameHeader( replay.nextOffset, &chunk ) && chunk.time > replay.frame.time &&
					Replay_DecodeArchive( &chunk, qfalse ) && replay.frame.hasPlayer[raceBoard.seat];
				if ( ok ) Replay_Push( qfalse );
			}
			if ( ok ) replay.position = MIN( target, replay.frame.time );
		}
	}
	CL_ArenaReplayContext( qfalse );
	if ( !ok ) CL_ReplayRaceBoardStop();
}

void CL_HistoricalArenaTick( void ) {
	const int time = (int)mainReplay.position;
	const arenaPresentation_t *event;
	int i, source, steps = 0;
	qboolean ok = qtrue;
	if ( raceBoard.end ) {
		Replay_RaceBoardTick();
		return;
	}
	if ( !mainReplay.started || mainReplay.live || !arenaHistory.count ) return;
	for ( i = 0; i < arenaHistory.count; ++i ) {
		event = &arenaHistory.events[i];
		if ( time >= event->start && time < event->end ) break;
	}
	if ( i == arenaHistory.count || !Cvar_VariableIntegerValue( "cg_ovaArenaHighlights" ) ||
		 !re.ArenaReplaySupported || !re.ArenaReplaySupported() ) {
		Replay_StopHistoricalBoard();
		arenaHistory.selected = 0;
		return;
	}
	event = &arenaHistory.events[i];
	if ( arenaHistory.selected != i + 1 ) {
		Replay_StopHistoricalBoard();
		arenaHistory.selected = i + 1;
		boardReplay = calloc( 1, sizeof(*boardReplay) );
		if ( !boardReplay ) return;
		CL_ArenaReplayContext( qtrue );
		replay.live = replay.historicalBoard = liveReplay.arena = qtrue;
		liveReplay.arenaCamera = event->camera;
		replay.length = FS_Home_FOpenFileRead( event->clip, &replay.file );
		ok = replay.file && replay.length <= 8 * 1024 * 1024 && Replay_ReadMetadata() &&
			replay.match == mainReplay.match && replay.checksum == mainReplay.checksum &&
			!Q_stricmp( replay.map, mainReplay.map );
		CL_ArenaReplayContext( qfalse );
	}
	if ( ok && !boardReplay ) return;
	CL_ArenaReplayContext( qtrue );
	if ( ok && !replay.started && !Replay_IndexStep() ) ok = qfalse;
	if ( ok && replay.scanPosition == replay.endOffset ) {
		source = (int)MIN( replay.highlight.end, (int64_t)event->source + time - event->start );
		if ( !Replay_HasHighlight() || event->source < replay.highlight.start ||
			 event->source >= replay.highlight.end ) ok = qfalse;
		else if ( !replay.started || time < arenaHistory.lastTime || time - arenaHistory.lastTime > 250 ) {
			replay.player = replay.highlight.attacker;
			ok = Replay_Seek( source );
			liveReplay.boardShader = 0;
			liveReplay.nextBoardFrame = 0;
			if ( ok ) Com_DPrintf( "OVA_HISTORICAL_ARENA index=%d recorded=%d timeline=%d\n", i + 1, source, time );
		}
		while ( ok && replay.frame.time <= source && replay.nextOffset < replay.endOffset && steps++ < PACKET_BACKUP / 2 ) {
			replayChunk_t chunk;
			ok = Replay_FrameHeader( replay.nextOffset, &chunk ) && chunk.time > replay.frame.time &&
				Replay_DecodeArchive( &chunk, qfalse );
			if ( ok && Replay_ResolvePlayer() == replay.highlight.attacker ) Replay_Push( qfalse );
			else ok = qfalse;
		}
		if ( ok ) replay.position = MIN( source, replay.frame.time );
	}
	CL_ArenaReplayContext( qfalse );
	if ( !ok ) Replay_StopHistoricalBoard();
	arenaHistory.lastTime = time;
}
