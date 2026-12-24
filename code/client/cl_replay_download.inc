/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../qcommon/ova_replay.h"
#include "../qcommon/ova_highlight.h"
#define JSON_IMPLEMENTATION
#include "../qcommon/json.h"
#undef JSON_IMPLEMENTATION
#include "../../gamecode/code/game/ova_runtime119_rule_sha256.inc"

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#define REPLAY_DESCRIPTOR_LIMIT 4096
#define REPLAY_OFFER_RETRIES 3
#define REPLAY_BYTES_LIMIT (OVA_REPLAY_MAX_MIB * 1024 * 1024)
#define REPLAY_HIGHLIGHT_BYTES_LIMIT (8 * 1024 * 1024)
#include "cl_replay_stream.inc"

typedef enum { RDL_IDLE, RDL_DESCRIPTOR, RDL_MEDIA, RDL_EXISTING } replayDownloadPhase_t;

static struct {
	download_t transfer;
	replayDownloadPhase_t phase;
	cvar_t *automatic, *installed;
	replayStream_t stream;
	FILE *file;
	ovaRuleSha_t hash;
	int match, size, received;
	qboolean repairRaceCache;
	char server[49], digest[65];
	struct curl_slist *headers;
	char descriptor[REPLAY_DESCRIPTOR_LIMIT + 1];
	char url[MAX_OSPATH + 128];
	char target[MAX_OSPATH * 2 + 1], temporary[MAX_OSPATH * 2 + 1];
	char relative[MAX_QPATH];
} replayDownload;

/* A single opt-in offer, associated with the server that supplied it. */
static struct {
	char server[49];
	int match, liveMatch, startAt;
	int arena, round, roundServerId;
	int raceEnd, raceServerId;
	int retries;
	unsigned nextAttempt;
	qboolean eligible, highlight, podium;
} replayOffer;

static void ReplayDownload_Request( const char *server, int match );
static char ticketHost[64], ticketSecret[33];
static qboolean manualTicket;
static cvar_t *savedTicket;
static cvar_t *liveHighlights;
static char deferredReplayTicket[128];
static struct {
	char ticket[128];
	int match, serverId, count, next, expires;
	qboolean podium;
} arenaOffers;
static void ReplayDownload_FromTicket(const char *record,qboolean manual,qboolean highlight);
static struct {
	char ticket[128], name[65], path[MAX_QPATH];
	int serverId, seat, start, end;
	qboolean enabled, pending;
} raceOffer;


static void ReplayDownload_CloseTransfer( void ) {
	download_t *dl = &replayDownload.transfer;
	if ( replayDownload.headers ) {
		dl->func.easy_setopt( dl->cURL, CURLOPT_HTTPHEADER, NULL );
		dl->func.slist_free_all( replayDownload.headers );
		replayDownload.headers = NULL;
	}
	Com_DL_Cleanup( dl );
}

static void ReplayDownload_Reset( const char *message, int state ) {
	ReplayDownload_CloseTransfer();
	if ( replayDownload.file ) {
		fclose( replayDownload.file );
		replayDownload.file = NULL;
	}
	if ( replayDownload.temporary[0] ) {
		FS_Remove( replayDownload.temporary );
		replayDownload.temporary[0] = '\0';
	}
	replayDownload.phase = RDL_IDLE;
	Cvar_Set( "cl_replayDownloadStatus", message );
	Cvar_SetIntegerValue( "cl_replayDownloadState", state );
	if ( message[0] ) Com_Printf( "%s\n", message );
}

static void ReplayDownload_End( const char *message, int state ) {
	if ( replayOffer.raceEnd && state == 2 ) {
		Q_strncpyz( raceOffer.path, replayDownload.relative, sizeof(raceOffer.path) );
		CL_ReplayRaceBoardStart( raceOffer.path, raceOffer.seat, raceOffer.start, raceOffer.end, raceOffer.name );
	} else if ( replayOffer.round && state == 2 ) {
		if ( !CL_LiveRoundStart( replayDownload.relative, replayOffer.liveMatch, replayOffer.round ) )
			FS_Remove( replayDownload.target );
	} else if ( replayOffer.podium )
		CL_PodiumReady( replayOffer.liveMatch, replayOffer.arena, state == 2 ? replayDownload.relative : NULL );
	else if ( replayOffer.arena )
		CL_LiveArenaReady( replayOffer.liveMatch, replayOffer.arena, state == 2 ? replayDownload.relative : NULL );
	else if ( ticketHost[0] && !replayOffer.highlight && state == 2 )
		CL_ReplayArenaArchive( replayOffer.match, replayDownload.relative );
	ticketHost[0]=ticketSecret[0]=0;
	manualTicket=qfalse;
	memset( &replayOffer, 0, sizeof(replayOffer) );
	ReplayDownload_Reset( message, state );
}

static int ReplayDownload_Integer( const char *value, int maximum ) {
	int number = 0;
	if ( !value || *value < '0' || *value > '9' ) return -1;
	do {
		const int digit = *value++ - '0';
		if ( number > (maximum - digit) / 10 || digit > maximum ) return -1;
		number = number * 10 + digit;
	} while ( *value >= '0' && *value <= '9' );
	return *value && !strchr( ",} \t\r\n", *value ) ? -1 : number;
}

static qboolean ReplayDownload_ServerId( const char *server ) {
	const size_t length = strlen( server );
	return length && length < sizeof(replayOffer.server) && server[0] != '-' &&
		strspn( server, "abcdefghijklmnopqrstuvwxyz0123456789-" ) == length;
}

static int ReplayDownload_MatchId( const char *id ) {
	if ( !*id || strspn( id, "0123456789" ) != strlen(id) ) return -1;
	return ReplayDownload_Integer( id, 2147483646 );
}

qboolean CL_ReplayDownloadOffer( void ) {
	const char *server = Cmd_Argv(1);
	int match = ReplayDownload_MatchId( Cmd_Argv(2) );

	if ( Cmd_Argc() != 3 || !ReplayDownload_ServerId( server ) || match < 1 ) return qfalse;
	Cvar_Set( "cl_replayLatestMatch", va( "%s %d", server, match ) );
	/* Legacy notices are informational. Only a ticket permits a transfer. */
	if (replayDownload.automatic->integer) return qfalse;
	Cmd_TokenizeString( va( "printChat \"Replay saved for match %d (%s). Use Download Match in Replays.\n\"",
		match, server ) );
	return qtrue;
}

void CL_ReplayDownloadJoin( void ) {
	CL_LiveRoundBoundary();
	deferredReplayTicket[0] = '\0';
}

void CL_ReplayDownloadLeave( void ) {
	CL_LiveRoundBoundary();
}
/* Bound the depth passed to the engine's JSON reader, which skips containers
 * recursively. The descriptor schema only needs two object levels. */
static qboolean ReplayDownload_JsonBounds( const char *json, int length ) {
	int depth = 0, i;
	qboolean quoted = qfalse;
	for ( i = 0; i < length; i++ ) {
		const char c = json[i];
		if ( !c ) return qfalse;
		if ( quoted && c == '\\' ) {
			if ( ++i >= length || !json[i] ) return qfalse;
		} else if ( c == '"' ) {
			quoted = !quoted;
		} else if ( !quoted ) {
			if ( (c == '{' || c == '[') && ++depth > 4 ) return qfalse;
			if ( (c == '}' || c == ']') && --depth < 0 ) return qfalse;
		}
	}
	return !quoted && !depth;
}

static size_t ReplayDownload_Write( char *bytes, size_t size, size_t count, void *unused ) {
	size_t total;
	(void)unused;
	if ( !size || count > REPLAY_BYTES_LIMIT / size ) return 0;
	total = size * count;
	if ( replayDownload.phase == RDL_DESCRIPTOR ) {
		if ( total > (size_t)(REPLAY_DESCRIPTOR_LIMIT - replayDownload.received) ) return 0;
		memcpy( replayDownload.descriptor + replayDownload.received, bytes, total );
	} else {
		if ( total > (size_t)(replayDownload.size - replayDownload.received) ) return 0;
		if ( !ReplayStream_Read( &replayDownload.stream, (const byte *)bytes, total ) ||
			fwrite( bytes, 1, total, replayDownload.file ) != total ) return 0;
		OVA_ShaWrite( &replayDownload.hash, bytes, (int)total );
	}
	replayDownload.received += (int)total;
	return total;
}

static qboolean ReplayDownload_Start( void ) {
	download_t *dl = &replayDownload.transfer;
	const char *kind = replayDownload.phase == RDL_DESCRIPTOR ? "descriptor" : "media";
	const char *token = ticketSecret;
	char segment[32] = "";
	if ( !ticketHost[0] || !*token ) return qfalse;
	if ( replayOffer.raceEnd ) Q_strncpyz( segment, "race/", sizeof(segment) );
	else if ( replayOffer.round ) Com_sprintf( segment, sizeof(segment), "round/%d/", replayOffer.round );
	else if ( replayOffer.arena ) Com_sprintf( segment, sizeof(segment), "arena/%d/", replayOffer.arena );
	else if ( replayOffer.highlight ) Q_strncpyz( segment, "highlight/", sizeof(segment) );
	Com_sprintf( replayDownload.url, sizeof(replayDownload.url), "%s/ova-transfer/%s%s", ticketHost, segment, kind );
	if ( !Com_DL_Init( dl ) || !(dl->cURL = dl->func.easy_init()) ||
		!(dl->cURLM = dl->func.multi_init()) ) return qfalse;

#define REPLAY_CURL(option, value) do { \
	const CURLcode error = dl->func.easy_setopt( dl->cURL, option, value ); \
	if ( error != CURLE_OK ) { \
		Com_DPrintf( "Replay download: %s: %s\n", #option, dl->func.easy_strerror( error ) ); \
		return qfalse; \
	} \
} while (0)
	REPLAY_CURL( CURLOPT_URL, replayDownload.url );
	REPLAY_CURL( CURLOPT_WRITEFUNCTION, ReplayDownload_Write );
#if CURL_AT_LEAST_VERSION(7, 85, 0)
	REPLAY_CURL( CURLOPT_PROTOCOLS_STR, "http" );
#else
	REPLAY_CURL( CURLOPT_PROTOCOLS, (long)CURLPROTO_HTTP );
#endif
	REPLAY_CURL( CURLOPT_FOLLOWLOCATION, 0L );
	REPLAY_CURL( CURLOPT_NOSIGNAL, 1L );
	REPLAY_CURL( CURLOPT_FAILONERROR, 1L );
	REPLAY_CURL( CURLOPT_CONNECTTIMEOUT, 8L );
	REPLAY_CURL( CURLOPT_TIMEOUT, replayDownload.phase == RDL_DESCRIPTOR ? 15L : 900L );
	REPLAY_CURL( CURLOPT_LOW_SPEED_LIMIT, 1024L );
	REPLAY_CURL( CURLOPT_LOW_SPEED_TIME, 30L );
	REPLAY_CURL( CURLOPT_MAX_RECV_SPEED_LARGE, (curl_off_t)(8 * 1024 * 1024) );
	if ( replayDownload.phase == RDL_MEDIA )
		REPLAY_CURL( CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)replayDownload.size );
	{
		const CURLcode proxy = dl->func.easy_setopt( dl->cURL, CURLOPT_PROXY, "" );
		// The bundled Windows build omits proxy support entirely.
		if ( proxy != CURLE_OK && proxy != CURLE_UNKNOWN_OPTION &&
			proxy != CURLE_NOT_BUILT_IN ) return qfalse;
	}
	{
		char authorization[160];
		Com_sprintf( authorization, sizeof(authorization), "Authorization: Bearer %s", token );
		replayDownload.headers = dl->func.slist_append( NULL, authorization );
		if ( !replayDownload.headers ) return qfalse;
		REPLAY_CURL( CURLOPT_HTTPHEADER, replayDownload.headers );
	}
#undef REPLAY_CURL

	replayDownload.received = 0;
	return dl->func.multi_add_handle( dl->cURLM, dl->cURL ) == CURLM_OK;
}

static qboolean ReplayDownload_HashMatches( void ) {
	char actual[65];
	OVA_ShaFinish( &replayDownload.hash, actual );
	return replayDownload.stream.complete && !strcmp( actual, replayDownload.digest );
}

static qboolean ReplayDownload_Install( void ) {
	int error = fclose( replayDownload.file );
	replayDownload.file = NULL;
	if ( error ) return qfalse;
#ifdef _WIN32
	return MoveFileExA( replayDownload.temporary, replayDownload.target, MOVEFILE_WRITE_THROUGH |
		(replayDownload.repairRaceCache ? MOVEFILE_REPLACE_EXISTING : 0) ) != 0;
#else
	if ( replayDownload.repairRaceCache ) return rename( replayDownload.temporary, replayDownload.target ) == 0;
	return link( replayDownload.temporary, replayDownload.target ) == 0;
#endif
}

static void ReplayDownload_StartMediaFile( void ) {
	char temporary[MAX_QPATH];
	unsigned random;
	if ( !Sys_RandomBytes( (byte *)&random, sizeof(random) ) ) goto storage;
	Com_sprintf( temporary, sizeof(temporary), "replays/.download-%08x.tmp", random );
	Q_strncpyz( replayDownload.temporary, FS_BuildOSPath( FS_GetHomePath(), DEFAULT_GAME, temporary ), sizeof(replayDownload.temporary) );
	FS_CreatePath( replayDownload.temporary );
	replayDownload.file = Sys_FOpen( replayDownload.temporary, "wbx" );
	if ( !replayDownload.file ) {
		replayDownload.temporary[0] = '\0';
		goto storage;
	}
	replayDownload.phase = RDL_MEDIA;
	if ( !ReplayDownload_Start() ) {
		ReplayDownload_End( "Could not start the replay media download", -1 );
		return;
	}
	Cvar_Set( "cl_replayDownloadStatus", "Downloading replay" );
	return;
storage:
	ReplayDownload_End( "Could not create the replay download in this profile", -1 );
}

static void ReplayDownload_Media( void ) {
	char value[65], relative[MAX_QPATH];
	unsigned int serverLength;
	const char *json = replayDownload.descriptor;
	const char *end = json + replayDownload.received;
	const char *replay, *field;
	int size;

	replayDownload.descriptor[replayDownload.received] = '\0';
	while ( json < end && strchr( " \t\r\n", *json ) && *json ) json++;
	if ( !ReplayDownload_JsonBounds( json, (int)(end - json) ) ||
		JSON_ValueGetType( json, end ) != JSONTYPE_OBJECT ||
		ReplayDownload_Integer( JSON_ObjectGetNamedValue( json, end, "schema" ), 1 ) != 1 ||
		ReplayDownload_Integer( JSON_ObjectGetNamedValue( json, end, "id" ), 2147483646 ) != replayDownload.match )
		goto invalid;
	field = JSON_ObjectGetNamedValue( json, end, "server" );
	if ( JSON_ValueGetType( field, end ) != JSONTYPE_STRING ) goto invalid;
	serverLength = JSON_ValueGetString( field, end, value, sizeof(value) );
	if ( serverLength != strlen( replayDownload.server ) || strcmp( value, replayDownload.server ) ) goto invalid;
	replay = JSON_ObjectGetNamedValue( json, end, "replay" );
	if ( JSON_ValueGetType( replay, end ) != JSONTYPE_OBJECT ) goto invalid;
	field = JSON_ObjectGetNamedValue( replay, end, "format" );
	if ( JSON_ValueGetType( field, end ) != JSONTYPE_STRING ||
		JSON_ValueGetString( field, end, value, sizeof(value) ) != 8 || strcmp( value, OVA_REPLAY_MAGIC ) )
		goto invalid;
	field = JSON_ObjectGetNamedValue( replay, end, "sha256" );
	if ( JSON_ValueGetType( field, end ) != JSONTYPE_STRING ||
		JSON_ValueGetString( field, end, replayDownload.digest, sizeof(replayDownload.digest) ) != 64 ||
		strspn( replayDownload.digest, "0123456789abcdef" ) != 64 ) goto invalid;
	size = ReplayDownload_Integer( JSON_ObjectGetNamedValue( replay, end, "bytes" ),
		replayOffer.highlight ? REPLAY_HIGHLIGHT_BYTES_LIMIT : REPLAY_BYTES_LIMIT );
	if ( size < 144 ) goto invalid;

	ReplayDownload_CloseTransfer();
	replayDownload.size = size;
	replayDownload.received = 0;
	replayDownload.repairRaceCache = qfalse;
	memset( &replayDownload.stream, 0, sizeof(replayDownload.stream) );
	OVA_ShaInit( &replayDownload.hash );
	if ( replayOffer.raceEnd )
		Com_sprintf( relative, sizeof(relative), "replays/.race-%.32s.ovareplay", replayDownload.digest );
	else if ( replayOffer.round )
		Com_sprintf( relative, sizeof(relative), "replays/.round-%d-%d-%.16s.ovareplay",
			replayDownload.match, replayOffer.round, replayDownload.digest );
	else
		Com_sprintf( relative, sizeof(relative), "replays/%.16s-%d-%.12s.ovareplay",
			replayOffer.arena ? "arena" : replayOffer.highlight ? "highlight" : replayDownload.server,
			replayDownload.match, replayDownload.digest );
	Q_strncpyz( replayDownload.relative, relative, sizeof(replayDownload.relative) );
	Q_strncpyz( replayDownload.target, FS_BuildOSPath( FS_GetHomePath(), DEFAULT_GAME, relative ), sizeof(replayDownload.target) );
	replayDownload.file = Sys_FOpen( replayDownload.target, "rb" );
	if ( replayDownload.file ) {
		replayDownload.phase = RDL_EXISTING;
		Cvar_Set( "cl_replayDownloadStatus", "Checking the local replay" );
		return;
	}

	ReplayDownload_StartMediaFile();
	return;
invalid:
	ReplayDownload_End( "The replay descriptor did not match this request", -1 );
}

static void ReplayDownload_ReplaceBadCache( void ) {
	if ( !replayOffer.raceEnd ) {
		ReplayDownload_End( "The existing replay does not match the published file", -1 );
		return;
	}
	fclose( replayDownload.file );
	replayDownload.file = NULL;
	replayDownload.repairRaceCache = qtrue;
	memset( &replayDownload.stream, 0, sizeof(replayDownload.stream) );
	replayDownload.received = 0;
	OVA_ShaInit( &replayDownload.hash );
	ReplayDownload_StartMediaFile();
}

static void ReplayDownload_Existing( void ) {
	byte bytes[64 * 1024];
	const size_t count = fread( bytes, 1, sizeof(bytes), replayDownload.file );
	if ( ferror( replayDownload.file ) ) {
		ReplayDownload_End( "The existing replay does not match the published file", -1 );
		return;
	}
	if ( count > (size_t)(replayDownload.size - replayDownload.received) ||
		 !ReplayStream_Read( &replayDownload.stream, bytes, count ) ) {
		ReplayDownload_ReplaceBadCache();
		return;
	}
	OVA_ShaWrite( &replayDownload.hash, bytes, (int)count );
	replayDownload.received += (int)count;
	if ( feof( replayDownload.file ) ) {
		const qboolean match = replayDownload.received == replayDownload.size && ReplayDownload_HashMatches();
		if ( !match ) {
			ReplayDownload_ReplaceBadCache();
			return;
		}
		if ( replayOffer.liveMatch && !replayOffer.arena && !replayOffer.round && !replayOffer.podium )
			CL_LiveReplayStart( replayDownload.relative, replayOffer.liveMatch, replayOffer.startAt );
		ReplayDownload_End( "Replay is already available", 2 );
	}
}

static qboolean ReplayDownload_Retry( long code, CURLcode result ) {
	const char *status;

	if ( !replayOffer.eligible || replayOffer.retries >= REPLAY_OFFER_RETRIES ) return qfalse;
	if ( replayOffer.liveMatch || replayOffer.round ) {
		if ( code != 404 && code != 503 ) return qfalse;
		ReplayDownload_Reset( "", 1 );
		++replayOffer.retries;
		replayOffer.nextAttempt = (unsigned)Sys_Milliseconds() + 150u;
		return qtrue;
	}

	if ( code == 404 ) {
		status = replayDownload.phase == RDL_DESCRIPTOR ?
			"Waiting for the server replay" : "Waiting for the replay media";
	} else if ( code == 408 || code == 429 || code == 500 || code == 502 || code == 503 || code == 504 ) {
		status = "Replay service temporarily unavailable";
	} else if ( (code == 0 || code == 200) &&
		(result == CURLE_COULDNT_RESOLVE_HOST || result == CURLE_COULDNT_CONNECT ||
		 result == CURLE_OPERATION_TIMEDOUT || result == CURLE_SEND_ERROR ||
		 result == CURLE_RECV_ERROR || result == CURLE_GOT_NOTHING || result == CURLE_PARTIAL_FILE) ) {
		status = "Replay transfer interrupted";
	} else {
		return qfalse;
	}

	/* Revalidate the descriptor on every attempt and discard any partial media. */
	ReplayDownload_Reset( status, 1 );
	replayOffer.nextAttempt = (unsigned)Sys_Milliseconds() + (5000u << replayOffer.retries++);
	return qtrue;
}

static qboolean ReplayDownload_SessionReady( void ) {
	if ( replayOffer.raceEnd ) return cls.state == CA_ACTIVE && cl.serverId == replayOffer.raceServerId &&
		!clc.demoplaying && Cvar_VariableIntegerValue( "cg_ovaArenaHighlights" );
	if ( replayOffer.round ) return cls.state == CA_ACTIVE && cl.serverId == replayOffer.roundServerId &&
		!CL_MatchIntermission() && Cvar_VariableIntegerValue( "cg_ovaArenaHighlights" ) &&
		Cvar_VariableIntegerValue( "cl_ovaRoundReplay" );
	if ( cls.state == CA_DISCONNECTED ) return qtrue;
	if ( replayOffer.highlight ) return cls.state == CA_ACTIVE && CL_MatchIntermission();
	return ticketHost[0] != 0;
}

static void ReplayDownload_RaceFrame( void ) {
	const qboolean active = cls.state == CA_ACTIVE && !clc.demoplaying && cl.serverId == raceOffer.serverId;
	const qboolean enabled = active && Cvar_VariableIntegerValue( "cg_ovaArenaHighlights" ) &&
		Cvar_VariableIntegerValue( "cl_ovaArenaReplaySupported" );

	if ( !raceOffer.end ) return;
	if ( !active || !enabled ) {
		if ( replayOffer.raceEnd ) ReplayDownload_End( "", 0 );
		CL_ReplayRaceBoardStop();
		raceOffer.enabled = qfalse;
		if ( !active ) memset( &raceOffer, 0, sizeof(raceOffer) );
		return;
	}
	if ( !raceOffer.enabled ) {
		raceOffer.pending = qtrue;
		raceOffer.enabled = qtrue;
	}
	if ( !raceOffer.pending || replayOffer.match || replayDownload.phase != RDL_IDLE ) return;
	raceOffer.pending = qfalse;
	if ( raceOffer.path[0] ) {
		CL_ReplayRaceBoardStart( raceOffer.path, raceOffer.seat, raceOffer.start, raceOffer.end, raceOffer.name );
		return;
	}
	ReplayDownload_FromTicket( raceOffer.ticket, qfalse, qfalse );
	if ( replayOffer.match ) {
		replayOffer.raceEnd = raceOffer.end;
		replayOffer.raceServerId = raceOffer.serverId;
	}
}

void CL_ReplayDownloadFrame( void ) {
	download_t *dl = &replayDownload.transfer;
	CURLMsg *message;
	long code = 0;
	int running, queued;
	CURLMcode result;

	ReplayDownload_RaceFrame();
	if ( arenaOffers.ticket[0] && (cls.state != CA_ACTIVE || cl.serverId != arenaOffers.serverId ||
		 cl.serverTime >= arenaOffers.expires || (arenaOffers.next && !CL_MatchIntermission())) )
		arenaOffers.ticket[0] = '\0';
	if ( arenaOffers.ticket[0] && !replayOffer.match && replayDownload.phase == RDL_IDLE && CL_MatchIntermission() ) {
		if ( arenaOffers.podium ? !liveHighlights->integer :
			(!Cvar_VariableIntegerValue( "cg_ovaArenaHighlights" ) ||
			 !Cvar_VariableIntegerValue( "cl_ovaArenaReplaySupported" )) ) {
			arenaOffers.ticket[0] = '\0';
		} else {
			ReplayDownload_FromTicket( arenaOffers.ticket, qfalse, qtrue );
			if ( replayOffer.match ) {
				replayOffer.arena = ++arenaOffers.next;
				replayOffer.podium = arenaOffers.podium;
				replayOffer.liveMatch = arenaOffers.match;
				replayOffer.startAt = arenaOffers.podium || arenaOffers.expires - cl.serverTime <= 3250 ?
					arenaOffers.expires : cl.serverTime + 3250;
				if ( arenaOffers.next >= arenaOffers.count ) arenaOffers.ticket[0] = '\0';
			}
		}
	}
	if ( deferredReplayTicket[0] && !replayOffer.match && !CL_LiveReplayPending() &&
		 (cls.state == CA_DISCONNECTED || CL_MatchIntermission()) ) {
		if ( replayDownload.automatic->integer ) ReplayDownload_FromTicket( deferredReplayTicket, qfalse, qfalse );
		deferredReplayTicket[0] = '\0';
	}
	if ( replayOffer.round && (cl.serverTime >= replayOffer.startAt || !ReplayDownload_SessionReady()) ) {
		ReplayDownload_End( "", 0 );
		return;
	}
	if ( replayOffer.liveMatch && (cl.serverTime >= replayOffer.startAt || cls.state != CA_ACTIVE ||
		 (replayOffer.arena && !CL_MatchIntermission())) ) {
		ReplayDownload_End( "Missed the live highlight transfer deadline", 0 );
		return;
	}
	if ( replayOffer.raceEnd && !ReplayDownload_SessionReady() ) {
		ReplayDownload_End( "", 0 );
		return;
	}
	if ( replayOffer.match && !replayOffer.liveMatch && !replayOffer.round && !replayOffer.raceEnd && !manualTicket && !replayDownload.automatic->integer ) {
		ReplayDownload_End( replayOffer.eligible ? "Automatic replay download cancelled" : "", 0 );
		return;
	}
	if ( replayOffer.match ) {
		if ( CL_ReplayActive() ) {
			ReplayDownload_End( "", 0 );
			return;
		}
		if ( replayOffer.eligible ) {
			if ( !ReplayDownload_SessionReady() ) {
				if ( replayDownload.phase != RDL_IDLE )
					ReplayDownload_Reset( "Replay download paused until intermission or disconnect", 0 );
				return;
			}
			if ( replayDownload.phase == RDL_IDLE &&
				(int)((unsigned)Sys_Milliseconds() - replayOffer.nextAttempt) >= 0 ) {
				ReplayDownload_Request( replayOffer.server, replayOffer.match );
			}
		}
	}
	if ( replayDownload.phase == RDL_IDLE ) return;
	if ( !ReplayDownload_SessionReady() || CL_ReplayActive() || Q_stricmp( FS_GetCurrentGameDir(), DEFAULT_GAME ) ) {
		ReplayDownload_End( "Replay download cancelled on session change", -1 );
		return;
	}
	if ( replayDownload.phase == RDL_EXISTING ) {
		ReplayDownload_Existing();
		return;
	}
	result = dl->func.multi_perform( dl->cURLM, &running );
	if ( result == CURLM_CALL_MULTI_PERFORM ) return;
	if ( result != CURLM_OK ) {
		ReplayDownload_End( "Replay download failed", -1 );
		return;
	}
	message = dl->func.multi_info_read( dl->cURLM, &queued );
	if ( !message ) return;
	dl->func.easy_getinfo( dl->cURL, CURLINFO_RESPONSE_CODE, &code );
	if ( message->msg != CURLMSG_DONE || message->data.result != CURLE_OK || code != 200 ) {
		if ( message->msg == CURLMSG_DONE && ReplayDownload_Retry( code, message->data.result ) )
			return;
		ReplayDownload_End( code == 404 ? "No replay is published for this match" :
			code == 401 ? "The server rejected this replay ticket" : "Replay download failed", -1 );
		return;
	}

	if ( replayDownload.phase == RDL_DESCRIPTOR ) {
		ReplayDownload_Media();
		return;
	}
	if ( replayDownload.received != replayDownload.size || !ReplayDownload_HashMatches() ) {
		ReplayDownload_End( "Replay failed its format, size or SHA-256 check", -1 );
		return;
	}
	if ( !ReplayDownload_Install() ) {
		ReplayDownload_End( "Could not install replay without overwriting a local file", -1 );
		return;
	}
	Cvar_SetIntegerValue( "cl_replayInstallSerial", (replayDownload.installed->integer + 1) & 0xffff );
	if ( replayOffer.liveMatch && !replayOffer.arena && !replayOffer.round && !replayOffer.podium )
		CL_LiveReplayStart( replayDownload.relative, replayOffer.liveMatch, replayOffer.startAt );
	ReplayDownload_End( "Replay downloaded and verified", 2 );
}

static void ReplayDownload_Request( const char *server, int match ) {
	if ( !ticketHost[0] || !ReplayDownload_SessionReady() || CL_ReplayActive() ||
		Q_stricmp( FS_GetCurrentGameDir(), DEFAULT_GAME ) ) {
		ReplayDownload_End( "No active server replay ticket", -1 );
		return;
	}
	Q_strncpyz( replayDownload.server, server, sizeof(replayDownload.server) );
	replayDownload.match = match;
	replayDownload.phase = RDL_DESCRIPTOR;
	if ( !ReplayDownload_Start() ) {
		ReplayDownload_End( "Could not request the replay from the server", -1 );
		return;
	}
	Cvar_SetIntegerValue( "cl_replayDownloadState", 1 );
	Cvar_Set( "cl_replayDownloadStatus", "Requesting replay information" );
}

/* The game server supplies only a port. Derive the host from the actual
 * connection. Keep the ticket private to the profile for crash recovery. */
void CL_ReplayTransferCommand(qboolean ready) {
    char record[128];
    int port,match;
    const char *secret,*host;
    if(clc.serverAddress.type!=NA_IP || clc.demoplaying)return;
    host=NET_AdrToString(&clc.serverAddress);
    if(ready){
        char ip[32],key[33];int savedPort,savedMatch;
        match=ReplayDownload_MatchId(Cmd_Argv(1));
        if(Cmd_Argc()!=2 || sscanf(savedTicket->string,"%31s %d %d %32s",ip,&savedPort,&savedMatch,key)!=4 ||
           strcmp(ip,host) || savedMatch!=match)return;
        FS_WriteFile("replay-last-complete.dat",savedTicket->string,strlen(savedTicket->string));
        if(replayDownload.automatic->integer) {
            if (replayOffer.liveMatch) Q_strncpyz( deferredReplayTicket, savedTicket->string, sizeof(deferredReplayTicket) );
            else ReplayDownload_FromTicket(savedTicket->string,qfalse,qfalse);
        }
        return;
    }
    port=ReplayDownload_MatchId(Cmd_Argv(1));match=ReplayDownload_MatchId(Cmd_Argv(2));secret=Cmd_Argv(3);
    if(Cmd_Argc()!=4 || port<1 || port>65535 || match<1 || strlen(secret)!=32 || strspn(secret,"0123456789abcdef")!=32)return;
    Com_sprintf(record,sizeof(record),"%s %d %d %s",host,port,match,secret);
    Cvar_Set("cl_replayTransferTicket",record);
    /* Write before match end: the client may crash before its next config flush. */
    FS_WriteFile("replay-recovery.dat",record,strlen(record));
}

void CL_LiveReplayOffer( void ) {
	char host[32], key[33];
	int savedPort, savedMatch;
	const int serial = ReplayDownload_MatchId( Cmd_Argv(1) );
	const int match = ReplayDownload_MatchId( Cmd_Argv(2) );
	const int startAt = ReplayDownload_MatchId( Cmd_Argv(3) );
	if ( replayOffer.round && CL_MatchIntermission() ) CL_LiveRoundBoundary();
	if ( !liveHighlights->integer || cls.state != CA_ACTIVE || clc.demoplaying ||
		 Cmd_Argc() != 4 || serial < 1 || match < 1 || startAt <= cl.serverTime ||
		 (int64_t)startAt - cl.serverTime > OVA_HIGHLIGHT_LIVE_LEAD_MAX || replayOffer.match ||
		 sscanf( savedTicket->string, "%31s %d %d %32s", host, &savedPort, &savedMatch, key ) != 4 ||
		 savedMatch != serial || strcmp( host, NET_AdrToString( &clc.serverAddress ) ) ) return;
	ReplayDownload_FromTicket( savedTicket->string, qfalse, qtrue );
	if ( replayOffer.match != serial || !replayOffer.highlight ) return;
	replayOffer.liveMatch = match;
	replayOffer.startAt = startAt;
	CL_ReplayArenaRecord( serial );
}

void CL_ReplayRaceOffer( void ) {
	const int port = ReplayDownload_Integer( Cmd_Argv( 1 ), 65535 );
	const char *revision = Cmd_Argv( 2 );
	const int seat = ReplayDownload_Integer( Cmd_Argv( 3 ), MAX_CLIENTS - 1 );
	const int start = ReplayDownload_Integer( Cmd_Argv( 4 ), INT_MAX );
	const int end = ReplayDownload_Integer( Cmd_Argv( 5 ), INT_MAX );
	const char *encoded = Cmd_Argv( 6 );
	const char *digits = "0123456789abcdef";
	const size_t length = strlen( encoded );
	char name[65], ticket[128];
	size_t i;
	if ( cls.state != CA_ACTIVE || clc.demoplaying || clc.serverAddress.type != NA_IP ) return;
	if ( Cmd_Argc() == 2 && port == 0 ) {
		if ( replayOffer.raceEnd ) ReplayDownload_End( "", 0 );
		CL_ReplayRaceBoardStop();
		memset( &raceOffer, 0, sizeof(raceOffer) );
		return;
	}
	if ( Cmd_Argc() != 7 || port < 1 || seat < 0 || start < 0 || end <= start ||
	     end - start > 86400000 || strlen( revision ) != 32 || strspn( revision, digits ) != 32 ||
	     !length || length > 128 || length % 2 || strspn( encoded, digits ) != length ) return;
	for ( i = 0; i < length / 2; ++i ) {
		const int value = (int)(strchr( digits, encoded[2 * i] ) - digits) * 16 +
			(int)(strchr( digits, encoded[2 * i + 1] ) - digits);
		if ( value < 32 || value == 127 ) return;
		name[i] = (char)value;
	}
	name[i] = '\0';
	Com_sprintf( ticket, sizeof(ticket), "%s %d 1 %s", NET_AdrToString( &clc.serverAddress ), port, revision );
	if ( raceOffer.serverId == cl.serverId && !strcmp( raceOffer.ticket, ticket ) ) return;
	if ( replayOffer.raceEnd ) ReplayDownload_End( "", 0 );
	CL_ReplayRaceBoardStop();
	memset( &raceOffer, 0, sizeof(raceOffer) );
	raceOffer.seat = seat;
	raceOffer.start = start;
	raceOffer.end = end;
	raceOffer.serverId = cl.serverId;
	Q_strncpyz( raceOffer.ticket, ticket, sizeof(raceOffer.ticket) );
	Q_strncpyz( raceOffer.name, name, sizeof(raceOffer.name) );
}

void CL_LiveRoundBoundary( void ) {
	if ( replayOffer.round ) ReplayDownload_End( "", 0 );
	CL_LiveRoundStop();
}

void CL_LiveRoundPlayCommand( void ) {
	const int round = ReplayDownload_MatchId( Cmd_Argv(1) );
	if ( Cmd_Argc() != 2 || clc.demoplaying || round < 1 || round > 65535 ) return;
	if ( replayOffer.round == round ) ReplayDownload_End( "", 0 );
	CL_LiveRoundPlay( round );
}

void CL_LiveRoundOffer( void ) {
	char host[32], key[33];
	int port, savedSerial;
	const int serial = ReplayDownload_MatchId( Cmd_Argv(1) );
	const int match = ReplayDownload_MatchId( Cmd_Argv(2) );
	const int round = ReplayDownload_MatchId( Cmd_Argv(3) );
	const int expires = ReplayDownload_MatchId( Cmd_Argv(4) );
	if ( Cmd_Argc() != 5 || cls.state != CA_ACTIVE || clc.demoplaying || CL_MatchIntermission() ||
		 serial < 1 || match < 0 || round < 1 || round > 65535 || expires <= cl.serverTime ||
		 (int64_t)expires - cl.serverTime > OVA_HIGHLIGHT_LIVE_LEAD_MAX ||
		 !Cvar_VariableIntegerValue( "cg_ovaArenaHighlights" ) || !Cvar_VariableIntegerValue( "cl_ovaRoundReplay" ) ||
		 (replayOffer.match && !replayOffer.round) ||
		 sscanf( savedTicket->string, "%31s %d %d %32s", host, &port, &savedSerial, key ) != 4 ||
		 savedSerial != serial || strcmp( host, NET_AdrToString( &clc.serverAddress ) ) ) return;
	if ( replayOffer.round == round && replayOffer.match == serial && replayOffer.roundServerId == cl.serverId )
		return;
	CL_LiveRoundBoundary();
	ReplayDownload_FromTicket( savedTicket->string, qfalse, qtrue );
	if ( replayOffer.match != serial ) return;
	replayOffer.round = round;
	replayOffer.roundServerId = cl.serverId;
	replayOffer.liveMatch = match;
	replayOffer.startAt = expires;
}

void CL_LiveArenaOffer( void ) {
	const int serial = ReplayDownload_MatchId( Cmd_Argv(1) );
	const int match = ReplayDownload_MatchId( Cmd_Argv(2) );
	const int count = ReplayDownload_MatchId( Cmd_Argv(3) );
	const qboolean podium = Cmd_Argc() == 5 && !strcmp( Cmd_Argv(4), "top3" );
	if ( (!podium && Cmd_Argc() != 4) || !replayOffer.highlight || replayOffer.arena || serial != replayOffer.match ||
		 match != replayOffer.liveMatch || match < 1 || count < 0 || count > OVA_HIGHLIGHT_BOARD_COUNT ||
		 (podium ? count >= OVA_PODIUM_SIZE || !liveHighlights->integer :
		 (!Cvar_VariableIntegerValue( "cg_ovaArenaHighlights" ) ||
		  !Cvar_VariableIntegerValue( "cl_ovaArenaReplaySupported" ))) ) return;
	memset( &arenaOffers, 0, sizeof(arenaOffers) );
	arenaOffers.podium = replayOffer.podium = podium;
	if ( podium ) CL_PodiumQueue( match, count + 1, replayOffer.startAt );
	else CL_LiveArenaQueue( match, count, replayOffer.startAt );
	if ( !count ) return;
	Q_strncpyz( arenaOffers.ticket, savedTicket->string, sizeof(arenaOffers.ticket) );
	arenaOffers.match = match;
	arenaOffers.count = count;
	arenaOffers.next = 0;
	arenaOffers.serverId = cl.serverId;
	arenaOffers.expires = podium ? (int)MIN( INT_MAX, (int64_t)replayOffer.startAt + OVA_PODIUM_GRACE_MS ) :
		(replayOffer.startAt > 2147483647 - 11500 ? 2147483647 : replayOffer.startAt + 11500);
}

static void ReplayDownload_FromTicket(const char *record,qboolean manual,qboolean highlight) {
    char host[32],key[33],extra;
    int port,match;
    netadr_t address;
    if(!record || sscanf(record,"%31s %d %d %32s %c",host,&port,&match,key,&extra)!=4 ||
       port<1 || port>65535 || match<1 || strlen(key)!=32 || strspn(key,"0123456789abcdef")!=32 ||
       strlen(host)!=strspn(host,"0123456789.") || !NET_StringToAdr(host,&address,NA_IP) ||
       address.type!=NA_IP || strcmp(host,NET_AdrToString(&address)))return;
    if(!manual && (clc.demoplaying || !NET_CompareBaseAdr(&address,&clc.serverAddress)))return;
    if(replayDownload.phase!=RDL_IDLE || replayOffer.match)return;
    Com_sprintf(ticketHost,sizeof(ticketHost),"http://%s:%d",host,port);
    Q_strncpyz(ticketSecret,key,sizeof(ticketSecret));
    replayOffer.match=match; replayOffer.eligible=qtrue; replayOffer.retries=0; manualTicket=manual;
    replayOffer.highlight=highlight;
    Q_strncpyz(replayOffer.server,"match",sizeof(replayOffer.server));
    replayOffer.nextAttempt=(unsigned)Sys_Milliseconds();
}

static qboolean ReplayDownload_ReadTicket(const char *file, char *record, size_t size) {
	FILE *stream = Sys_FOpen(FS_BuildOSPath(FS_GetHomePath(), DEFAULT_GAME, file), "rb");
	size_t length;
	if (!stream) return qfalse;
	length = fread(record, 1, size - 1, stream);
	fclose(stream);
	record[length] = 0;
	return length > 0;
}

static void CL_ReplayDownload_f( void ) {
	const char *server = Cmd_Argv(1);

	if(Cmd_Argc()==2 && !Q_stricmp(server,"last")) {
		const char *record=savedTicket->string;
		char recovered[128];
		if (cls.state == CA_ACTIVE && !CL_MatchIntermission()) {
			if (ReplayDownload_ReadTicket("replay-last-complete.dat", recovered, sizeof(recovered)))
				record = recovered;
		} else if (ReplayDownload_ReadTicket("replay-recovery.dat", recovered, sizeof(recovered))) {
			record = recovered;
		}
		if (!record[0]) {
			Cvar_Set("cl_replayDownloadStatus", "No recent match is available for this player.");
			return;
		}
		ReplayDownload_FromTicket(record,qtrue,qfalse);
		return;
	}
	if ( Cmd_Argc() == 2 && !Q_stricmp( server, "highlight" ) ) {
		char recovered[128];
		if ( cls.state != CA_DISCONNECTED && !(cls.state == CA_ACTIVE && CL_MatchIntermission()) ) {
			Com_Printf( "Download the highlight at intermission or from the main menu.\n" );
			return;
		}
		if ( ReplayDownload_ReadTicket( "replay-last-complete.dat", recovered, sizeof(recovered) ) )
			ReplayDownload_FromTicket( recovered, qtrue, qtrue );
		else
			Com_Printf( "No completed match ticket is available.\n" );
		return;
	}
	if ( Cmd_Argc() == 2 && !Q_stricmp( server, "cancel" ) ) {
		if ( replayDownload.phase != RDL_IDLE || replayOffer.match )
			ReplayDownload_End( "Replay download cancelled", -1 );
		return;
	}
	if ( replayDownload.phase != RDL_IDLE ) return;
	Com_Printf( "Usage: replayDownload last | highlight | cancel\n" );
}

void CL_ReplayDownloadInit( void ) {
	savedTicket=Cvar_Get("cl_replayTransferTicket","",CVAR_PROTECTED|CVAR_ROM);
	Cvar_Get( "cl_ovaAdvancedExport", "0", CVAR_ARCHIVE | CVAR_PROTECTED );
    liveHighlights = Cvar_Get( "cl_ovaLiveHighlights", "1", CVAR_ARCHIVE | CVAR_USERINFO | CVAR_PROTECTED );
	Cvar_CheckRange( liveHighlights, "0", "1", CV_INTEGER );
	replayDownload.automatic = Cvar_Get( "cl_replayAutoDownload", "1", CVAR_ARCHIVE | CVAR_USERINFO | CVAR_PROTECTED );
	Cvar_CheckRange( replayDownload.automatic, "0", "1", CV_INTEGER );
	Cvar_SetDescription( replayDownload.automatic, "Download the completed match replay automatically." );
	Cvar_Get( "cl_replayDownloadSupported", "1", CVAR_ROM | CVAR_USERINFO | CVAR_PROTECTED );
	Cvar_Get( "cl_replayLatestMatch", "", CVAR_ROM | CVAR_PROTECTED );
	replayDownload.installed = Cvar_Get( "cl_replayInstallSerial", "0", CVAR_ROM | CVAR_PROTECTED );
	Cvar_Get( "cl_replayDownloadStatus", "", CVAR_ROM | CVAR_PROTECTED );
	Cvar_Get( "cl_replayDownloadState", "0", CVAR_ROM | CVAR_PROTECTED );
	Cmd_AddCommand( "replayDownload", CL_ReplayDownload_f );
}

void CL_ReplayDownloadShutdown( void ) {
	ReplayDownload_End( "", 0 );
	Cvar_Set( "cl_replayLatestMatch", "" );
	Cmd_RemoveCommand( "replayDownload" );
}
