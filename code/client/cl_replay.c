/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "client.h"
#include "../game/bg_public.h"
#include "../qcommon/cm_public.h"
#include "../qcommon/ova_replay.h"
#include "../qcommon/ova_highlight.h"
#include "../../gamecode/code/qcommon/ova_module_decode.h"
#define OVA_NAME_STYLE_IMPLEMENTATION
#include "../../gamecode/code/qcommon/ova_name_style.h"

#include <limits.h>
#include <stdint.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define REPLAY_FRAME_HEADER 12
#define REPLAY_DONE_BYTES (OVA_REPLAY_CHUNK_BYTES + 4)
#define REPLAY_SCORE_WORDS 8
#define REPLAY_LEGACY_ANIM_COUNT 37
#define REPLAY_TORSO_ANIM_COUNT 41
#define REPLAY_MAX_EVENT 89
#define REPLAY_FREEZE_EVENT 86 /* EV_FREEZE in OVA gamecode */
#define REPLAY_BAR_X 78
#define REPLAY_BAR_Y 45
#define REPLAY_BUTTON_HEIGHT 14
#define REPLAY_MAX_FRAGS 131072
#define REPLAY_FRAG_MARKERS 121
#define REPLAY_BAR_W 484
#define REPLAY_BAR_H 8
#define REPLAY_TITLE_SLIDE 320
#define REPLAY_LIVE_VOICE_TAIL_MS 1000

typedef char replay_reader_state_size[
	sizeof(entityState_t) == 4 * OVA_REPLAY_ENTITY_WORDS &&
	sizeof(playerState_t) == 4 * OVA_REPLAY_PLAYER_WORDS ? 1 : -1];

typedef struct {
	int time;
	int offset;
} replayKey_t;

typedef struct {
	int time;
	int round;
	int occupantSince;
	int occupantUntil;
	int previousForOccupant;
	int victim, mod;
	byte attacker;
} replayFrag_t;

typedef struct {
	char kind[4];
	int time;
	int size;
	uint32_t crc;
} replayChunk_t;

typedef struct {
	const byte *pos;
	const byte *end;
	qboolean invalid;
} replayBytes_t;

typedef enum {
	REPLAY_SLOT_EMPTY,
	REPLAY_SLOT_PRESENT,
	REPLAY_SLOT_PLAYING
} replaySlot_t;

typedef struct {
	int time;
	int round;
	int roundStarted;
	int shots;
	int hits;
	int count;
	byte roster[MAX_CLIENTS];
	int rows[MAX_CLIENTS][REPLAY_SCORE_WORDS];
} replayScore_t;

typedef struct {
	int time, round, roundStarted, shots, hits;
	int awards[MAX_CLIENTS][OVA_REPLAY_AWARD_TYPES];
	byte hasPlayer[MAX_CLIENTS], hasEntity[ENTITYNUM_MAX_NORMAL];
	playerState_t players[MAX_CLIENTS];
	entityState_t entities[ENTITYNUM_MAX_NORMAL];
	gameState_t config, nextConfig;
} replayFrameState_t;

typedef struct {
	fileHandle_t file;
	qboolean live;
	qboolean historicalBoard;
	qboolean started;
	qboolean paused;
	qboolean finished;
	qboolean freecam;
	qboolean freeLook;
	qboolean thirdPerson;
	qboolean controlsHidden;
	qboolean captureControls;
	unsigned captureFeedbackAt;
	char captureFeedback[63];
	qboolean cursor;
	qboolean dragging;
	qboolean seekPending;
	qboolean restorePresentation;
	int seekTime;
	int player, nextPlayer;
	int length;
	int endOffset;
	int protocol, match;
	int gametype;
	int checksum;
	int declaredFrames;
	int firstTime, lastTime;
	int scanPosition, scanTime, scanFrames;
	int keyCount, keyCapacity;
	replayKey_t *keys;
	replayFrag_t *frags;
	int fragCount, fragCapacity, lastFrag;
	ovaHighlight_t highlight;
	int highlightFrag;
	ovaHighlight_t alternateHighlights[OVA_HIGHLIGHT_BOARD_COUNT];
	int alternateCount;
	qboolean fragIndexLimited;
	byte fragMarkers[REPLAY_FRAG_MARKERS];
	int previousObituary[ENTITYNUM_MAX_NORMAL];
	int occupantSince[MAX_CLIENTS];
	int occupantFragTail[MAX_CLIENTS];
	qboolean seriesActive, curatedClip;
	unsigned curatedElapsed;
	qboolean finishCapture;
	int seriesPlayer, seriesOccupant, seriesNext, seriesEnd;
	int nextOffset;
	replayFrameState_t frame;
	double position, targetPosition;
	float speed;
	float cursorX, cursorY;
	vec3_t cameraOrigin, cameraAngles;
	char name[MAX_QPATH], path[MAX_QPATH];
	char map[MAX_QPATH];
	byte payload[OVA_REPLAY_MAX_PAYLOAD];
	gameState_t issuedConfig;
	gameState_t commands[MAX_RELIABLE_COMMANDS];
	int commandNumbers[MAX_RELIABLE_COMMANDS];
	replayScore_t scores[PACKET_BACKUP];
} replayPlayback_t;

static replayPlayback_t mainReplay;
static replayPlayback_t *replayContext = &mainReplay;
static replayPlayback_t *boardReplay;
#define replay (*replayContext)

static struct {
	clSnapshot_t snap, snapshots[PACKET_BACKUP];
	entityState_t entities[MAX_PARSE_ENTITIES];
	gameState_t config;
	char commands[MAX_RELIABLE_COMMANDS][MAX_STRING_CHARS];
	int parsed, commandSequence, serverId, startAt;
	int arenaCamera, round, rank;
	qboolean roundPlaying, roundVMPrepared, roundWarmEligible, roundTargetWarmed;
	unsigned deadline, startedAt, boardSeen, nextBoardFrame;
	int64_t nextCaptureUs;
	qhandle_t boardShader;
	qboolean audible, arena, recording, titleCuePlayed;
    qboolean confirm, decline;
    float choiceX, choiceY;
} liveReplay;
static struct {
	int serverId, time;
    qboolean podium;
} liveReplayReview;
static struct {
	struct { char path[MAX_QPATH]; qboolean received; } clips[OVA_HIGHLIGHT_BOARD_COUNT];
	int count, next, match, serverId;
	int64_t eligibleAt;
	unsigned nextAt, expires;
	qboolean active;
} arenaQueue;

/* Paths only. Validation, indexing, audio and the VM belong to the one
 * active clip. Never keep three world snapshots or compete with autosave. */
static struct {
	struct { char path[MAX_QPATH]; qboolean received, played; } clips[OVA_PODIUM_SIZE];
	int match, serverId, remaining, startAt, selected;
	unsigned expires;
	qboolean started;
} podium;
typedef struct {
	int start, end, source, camera;
	char clip[MAX_QPATH];
} arenaPresentation_t;

static struct {
	int serial, serverId, count;
	char archive[MAX_QPATH];
	arenaPresentation_t events[OVA_HIGHLIGHT_BOARD_COUNT];
} arenaRecording;
static struct {
	int count, selected, lastTime, lastDraw;
	arenaPresentation_t events[OVA_HIGHLIGHT_BOARD_COUNT];
} arenaHistory;
static int arenaVisibleAt, arenaSourceAt;
static struct {
	int serverId, start, end, seat;
	char name[65];
} raceBoard;
static int arenaPresentation;
static qboolean finishLiveCapture;

static cvar_t *replayAnnouncer;
static cvar_t *replayHUD;
static cvar_t *replayCaptureHUD;
static cvar_t *replayCapture;
static cvar_t *replayPreFrag;
static cvar_t *replayPostFrag;

static intptr_t Replay_Call( int command, int a, int b, int c ) {
	return replay.live ? CL_CallReplayCGame( command, a, b, c ) : VM_Call( cgvm, 3, command, a, b, c );
}

static uint32_t Replay_U32( const byte *p ) {
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static const byte *Replay_Take( replayBytes_t *r, unsigned size ) {
	const byte *data;
	if ( size > (unsigned)(r->end - r->pos) ) {
		r->invalid = qtrue;
		return NULL;
	}
	data = r->pos;
	r->pos += size;
	return data;
}

static unsigned Replay_Read16( replayBytes_t *r ) {
	const byte *p = Replay_Take( r, 2 );
	return p ? p[0] | (unsigned)p[1] << 8 : 0;
}

static uint32_t Replay_Read32( replayBytes_t *r ) {
	const byte *p = Replay_Take( r, 4 );
	return p ? Replay_U32( p ) : 0;
}

static qboolean Replay_ReadAt( int offset, void *data, int count ) {
	return !FS_Seek( replay.file, offset, FS_SEEK_SET ) && FS_Read( data, count, replay.file ) == count;
}

static qboolean Replay_HeaderAt( int offset, replayChunk_t *chunk ) {
	byte data[OVA_REPLAY_CHUNK_BYTES];
	uint32_t time, size;
	if ( offset < OVA_REPLAY_METADATA_BYTES || offset > replay.length - (int)sizeof(data) ||
		!Replay_ReadAt( offset, data, sizeof(data) ) ) {
		return qfalse;
	}
	time = Replay_U32( data + 4 );
	size = Replay_U32( data + 8 );
	if ( time > 0x78000000u || size > OVA_REPLAY_MAX_PAYLOAD ||
		size > (unsigned)(replay.length - offset - sizeof(data)) ) {
		return qfalse;
	}
	memcpy( chunk->kind, data, 4 );
	chunk->time = (int)time;
	chunk->size = (int)size;
	chunk->crc = Replay_U32( data + 12 );
	return qtrue;
}

static qboolean Replay_IsKey( const replayChunk_t *chunk ) {
	return !memcmp( chunk->kind, "KEYF", 4 );
}

static qboolean Replay_FrameHeader( int offset, replayChunk_t *chunk ) {
	return Replay_HeaderAt( offset, chunk ) && (Replay_IsKey( chunk ) || !memcmp( chunk->kind, "DELT", 4 )) &&
		chunk->size >= REPLAY_FRAME_HEADER && offset + OVA_REPLAY_CHUNK_BYTES + chunk->size <= replay.endOffset;
}

static qboolean Replay_Path( const char *name, qboolean map ) {
	const char *p;
	if ( !*name || *name == '/' || strstr( name, "//" ) || name[strlen(name) - 1] == '/' ) {
		return qfalse;
	}
	for ( p = name; *p; ++p ) {
		if ( !((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
			(*p >= '0' && *p <= '9') || *p == '_' || *p == '-' || (map && *p == '/')) ) {
			return qfalse;
		}
	}
	return qtrue;
}

static qboolean Replay_ReadMetadata( void ) {
	byte header[OVA_REPLAY_METADATA_BYTES], tail[4];
	const byte *zero, *p;
	replayChunk_t first, end;
	uint32_t protocol, game, frames;

	if ( replay.length < OVA_REPLAY_METADATA_BYTES + REPLAY_FRAME_HEADER + OVA_REPLAY_CHUNK_BYTES + REPLAY_DONE_BYTES ||
		replay.length > OVA_REPLAY_MAX_MIB * 1024 * 1024 || !Replay_ReadAt( 0, header, sizeof(header) ) ||
		memcmp( header, OVA_REPLAY_MAGIC, 8 ) || crc32_buffer( header, 92 ) != Replay_U32( header + 92 ) ||
		header[24] != OVA_REPLAY_ENTITY_WORDS || header[25] || header[26] != OVA_REPLAY_PLAYER_WORDS || header[27] ) {
		return qfalse;
	}
	protocol = Replay_U32( header + 8 );
	game = Replay_U32( header + 12 );
	zero = memchr( header + 28, 0, 64 );
	if ( protocol < 1 || protocol > 255 || game > OVA_REPLAY_MAX_GAMETYPE ||
		Replay_U32( header + 20 ) > INT_MAX || !zero || zero - (header + 28) >= MAX_QPATH - 9 ||
		!Replay_Path( (const char *)header + 28, qtrue ) ) {
		return qfalse;
	}
	for ( p = zero + 1; p < header + 92; ++p ) {
		if ( *p ) return qfalse;
	}
	replay.endOffset = replay.length - REPLAY_DONE_BYTES;
	if ( !Replay_HeaderAt( replay.endOffset, &end ) || memcmp( end.kind, "DONE", 4 ) ||
		end.size != 4 || FS_Read( tail, sizeof(tail), replay.file ) != sizeof(tail) ||
		crc32_buffer( tail, sizeof(tail) ) != end.crc ||
		!Replay_FrameHeader( OVA_REPLAY_METADATA_BYTES, &first ) || !Replay_IsKey( &first ) ||
		first.time > end.time ) {
		return qfalse;
	}
	frames = Replay_U32( tail );
	if ( !frames || frames > (unsigned)((replay.endOffset - OVA_REPLAY_METADATA_BYTES) /
		(REPLAY_FRAME_HEADER + OVA_REPLAY_CHUNK_BYTES)) ) {
		return qfalse;
	}
	replay.declaredFrames = (int)frames;
	replay.protocol = (int)protocol;
	replay.match = (int)Replay_U32( header + 20 );
	replay.gametype = (int)game;
	replay.checksum = (int)Replay_U32( header + 16 );
	Q_strncpyz( replay.map, (const char *)header + 28, sizeof(replay.map) );
	replay.firstTime = first.time;
	replay.lastTime = end.time;
	replay.scanPosition = OVA_REPLAY_METADATA_BYTES;
	replay.scanTime = -1;
	for ( int i = 0; i < MAX_CLIENTS; ++i ) {
		replay.occupantSince[i] = -1;
		replay.occupantFragTail[i] = -1;
	}
	replay.lastFrag = -1;
	/* Each key consumes a declared frame. Keep the initial allocation bounded
	 * by the archive record count as well as the key spacing. */
	replay.keyCapacity = MIN( replay.declaredFrames, 1 + (end.time - first.time) / OVA_REPLAY_KEY_MSEC );
	replay.keys = malloc( (size_t)replay.keyCapacity * sizeof(replay.keys[0]) );
	return replay.keys != NULL;
}

#include "cl_replay_audio.inc"

static void Replay_LoadArenaHistory( const char *path );
static void Replay_StopHistoricalBoard( void );
static void Replay_RememberArena( void );

static int Replay_ArenaCameraForHighlight( int kind ) {
	switch ( kind ) {
	case OVA_HIGHLIGHT_MIDAIR_ROCKET:
	case OVA_HIGHLIGHT_DOUBLE_MIDAIR_ROCKET:
	case OVA_HIGHLIGHT_MIDAIR_COMBO:
		return 2;
	case OVA_HIGHLIGHT_ROCKETJUMP_COMBO:
	case OVA_HIGHLIGHT_REBOOST_COMBO:
	case OVA_HIGHLIGHT_HIGH_SPEED:
		return 1;
	default:
		return 0;
	}
}

static qboolean Replay_DecodeArchive( const replayChunk_t *chunk, qboolean indexAudio );
static int Replay_FirstFragAtOrAfter( int time );

static int Replay_ResolveHighlightFrag( const ovaHighlight_t *clip ) {
	const int pairWindow = OVA_HighlightPairWindow( clip->kind );
	int mod = clip->finishMod ? clip->finishMod : MOD_ROCKET;
	int i, first, selected = -1, count = 1;
	byte victims[MAX_CLIENTS] = { 0 };
	if ( clip->kind == OVA_HIGHLIGHT_MIDAIR_RAIL || clip->kind == OVA_HIGHLIGHT_RAIL_FLICKSHOT ||
		clip->kind == OVA_HIGHLIGHT_DOUBLE_RAIL || clip->kind == OVA_HIGHLIGHT_MULTI_FLICKSHOT ) mod = MOD_RAILGUN;
	else if ( clip->kind == OVA_HIGHLIGHT_SHOTGUN_GIB ) mod = MOD_SHOTGUN;
	else if ( clip->kind == OVA_HIGHLIGHT_LIGHTNING_TRACKING ) mod = MOD_LIGHTNING;
	if ( clip->start < replay.firstTime || clip->end > replay.lastTime ) return -1;
	first = Replay_FirstFragAtOrAfter( MAX( clip->start, clip->impact - 50 ) );
	for ( i = first;
		  i < replay.fragCount && replay.frags[i].time - 50 <= clip->impact; ++i ) {
		const replayFrag_t *frag = &replay.frags[i];
		if ( frag->attacker == clip->attacker && frag->victim == clip->victim && frag->mod == mod &&
			 frag->occupantSince <= clip->start && frag->occupantUntil >= clip->end ) {
			selected = i;
			break;
		}
	}
	if ( selected < 0 ) return -1;
	if ( pairWindow ) {
		const int companionMod = mod == MOD_ROCKET_SPLASH ? MOD_ROCKET : mod;
		first = Replay_FirstFragAtOrAfter( MAX( clip->start, replay.frags[selected].time - pairWindow - 50 ) );
		for ( i = first; i < replay.fragCount && replay.frags[i].time <= replay.frags[selected].time; ++i ) {
			const replayFrag_t *frag = &replay.frags[i];
			if ( frag->attacker == clip->attacker && frag->mod == companionMod && frag->victim != clip->victim &&
				 frag->victim != clip->attacker && frag->occupantSince <= clip->start && frag->occupantUntil >= clip->end &&
				 (clip->kind == OVA_HIGHLIGHT_DOUBLE_RAIL || mod == MOD_ROCKET_SPLASH ||
				  frag->time < replay.frags[selected].time) &&
				 (mod != MOD_ROCKET_SPLASH || frag->time == replay.frags[selected].time) ) return selected;
		}
		return -1;
	}
	if ( clip->kind == OVA_HIGHLIGHT_MULTIKILL || clip->kind == OVA_HIGHLIGHT_CLUTCH ) {
		first = Replay_FirstFragAtOrAfter( clip->start );
		victims[clip->victim] = qtrue;
		/* One shot can record several obituaries in a single snapshot. Their
		 * entity order need not match the order in which damage was applied. */
		for ( i = first; i < replay.fragCount && replay.frags[i].time <= replay.frags[selected].time; ++i ) {
			const replayFrag_t *frag = &replay.frags[i];
			if ( frag->attacker != clip->attacker || frag->victim == clip->attacker ||
				 !OVA_HighlightDirectMod( frag->mod ) || victims[frag->victim] ||
				 frag->occupantSince > clip->start || frag->occupantUntil < clip->end ) continue;
			victims[frag->victim] = qtrue;
			++count;
		}
		if ( count < clip->metric ) return -1;
	}
	return selected;
}

static void Replay_IndexFrags( int time ) {
	int i;
	if ( replay.fragIndexLimited ) return;
	for ( i = 0; i < MAX_CLIENTS; ++i ) {
		if ( !replay.frame.hasPlayer[i] ) {
			int frag;
			for ( frag = replay.occupantFragTail[i]; frag >= 0; frag = replay.frags[frag].previousForOccupant )
				replay.frags[frag].occupantUntil = time - 1;
			replay.occupantFragTail[i] = -1;
			replay.occupantSince[i] = -1;
		} else if ( replay.occupantSince[i] < 0 ) replay.occupantSince[i] = time;
	}
	for ( i = 0; i < ENTITYNUM_MAX_NORMAL; ++i ) {
		const entityState_t *entity = &replay.frame.entities[i];
		const int attacker = entity->otherEntityNum2;
		const int victim = entity->otherEntityNum;
		int obituary;
		replayFrag_t *frag;
		if ( !replay.frame.hasEntity[i] || entity->eType != ET_EVENTS + EV_OBITUARY ||
			(unsigned)attacker >= MAX_CLIENTS || (unsigned)victim >= MAX_CLIENTS ||
			attacker == victim || entity->generic1 || entity->time2 || replay.occupantSince[attacker] < 0 ) {
			replay.previousObituary[i] = 0;
			continue;
		}
		obituary = 1 + attacker * MAX_CLIENTS + victim;
		if ( replay.previousObituary[i] == obituary ) continue;
		replay.previousObituary[i] = obituary;
		if ( replay.fragCount == replay.fragCapacity ) {
			const int capacity = MIN( REPLAY_MAX_FRAGS, MAX( 64, replay.fragCapacity * 2 ) );
			replayFrag_t *buffer = capacity > replay.fragCapacity ?
				realloc( replay.frags, sizeof(*buffer) * (size_t)capacity ) : NULL;
			if ( !buffer ) {
				replay.fragIndexLimited = qtrue;
				Com_Printf( S_COLOR_YELLOW "Replay: frag index limit reached. Further frags are unavailable for navigation.\n" );
				return;
			}
			replay.frags = buffer;
			replay.fragCapacity = capacity;
		}
		frag = &replay.frags[replay.fragCount];
		frag->time = time;
		frag->round = replay.frame.roundStarted;
		frag->attacker = attacker;
		frag->victim = victim;
		frag->mod = entity->eventParm;
		frag->occupantSince = replay.occupantSince[attacker];
		frag->occupantUntil = replay.lastTime;
		frag->previousForOccupant = replay.occupantFragTail[attacker];
		replay.occupantFragTail[attacker] = replay.fragCount++;
		replay.fragMarkers[(int64_t)(time - replay.firstTime) * (REPLAY_FRAG_MARKERS - 1) /
			MAX( 1, replay.lastTime - replay.firstTime )] = 1;
	}
}

static qboolean Replay_IndexStep( void ) {
	int i;
	int start = Sys_Milliseconds();
	for ( i = 0; i < 256 && replay.scanPosition < replay.endOffset; ++i ) {
		replayChunk_t chunk;
		int lastKey = replay.keyCount ? replay.keys[replay.keyCount - 1].time : replay.firstTime;
		if ( !Replay_FrameHeader( replay.scanPosition, &chunk ) || chunk.time <= replay.scanTime ||
			chunk.time > replay.lastTime || ++replay.scanFrames > replay.declaredFrames ) {
			return qfalse;
		}
		if ( Replay_IsKey( &chunk ) ) {
			if ( replay.keyCount == replay.keyCapacity || (replay.keyCount && chunk.time - lastKey < OVA_REPLAY_KEY_MSEC) ) {
				return qfalse;
			}
			replay.keys[replay.keyCount].time = chunk.time;
			replay.keys[replay.keyCount++].offset = replay.scanPosition;
		} else if ( !replay.keyCount || chunk.time - lastKey >= OVA_REPLAY_KEY_MSEC ) {
			return qfalse;
		}
		/* Decode sequentially so a temporary entity spanning multiple snapshots
		 * or a keyframe contributes only one marker. Reuse the playback decoder. */
		if ( !replay.fragIndexLimited ) {
			replay.nextOffset = replay.scanPosition;
			if ( !Replay_DecodeArchive( &chunk, !replay.historicalBoard ) ) return qfalse;
			if ( !replay.historicalBoard ) Replay_IndexAudio( chunk.time );
			Replay_IndexFrags( chunk.time );
		}
		replay.scanTime = chunk.time;
		replay.scanPosition += OVA_REPLAY_CHUNK_BYTES + chunk.size;
		if ( Sys_Milliseconds() - start >= 3 ) break;
	}
	if ( replay.scanPosition == replay.endOffset && !replay.fragIndexLimited ) {
		const char *value = replay.frame.config.stringData + replay.frame.config.stringOffsets[CS_OVA_REPLAY_HIGHLIGHT];
		if ( !replay.historicalBoard ) Replay_SortAudio();
		replay.highlightFrag = OVA_HighlightParse( value, strlen(value), &replay.highlight ) ?
			Replay_ResolveHighlightFrag( &replay.highlight ) : -1;
		value = replay.frame.config.stringData + replay.frame.config.stringOffsets[CS_OVA_REPLAY_HIGHLIGHT_QUEUE];
		replay.alternateCount = MAX( 0, OVA_HighlightParseList( value, strlen(value), replay.alternateHighlights ) );
	}
	return replay.scanPosition < replay.endOffset ||
		(replay.scanFrames == replay.declaredFrames && replay.scanTime == replay.lastTime);
}

static qboolean Replay_PublicConfig( int index ) {
	if ( index >= CS_MODELS && index < CS_MAX ) return qtrue;
	switch ( index ) {
	case CS_MUSIC: case CS_MESSAGE: case CS_WARMUP: case CS_SCORES1: case CS_SCORES2:
	case CS_GAME_VERSION: case CS_LEVEL_START_TIME: case CS_INTERMISSION: case CS_FLAGSTATUS:
	case CS_SHADERSTATE: case CS_ITEMS: case CS_OVA_REPLAY_ROUND:
	case CS_OVA_REPLAY_LEGACY_ROUND: case CS_OVA_REPLAY_ARENA_ROUND:
	case CS_OVA_REPLAY_ROUND_MVP: case CS_OVA_REPLAY_ROUND_WEAPONS:
	case CS_OVA_REPLAY_MATCH_MVP: case CS_OVA_REPLAY_MATCH_WEAPONS: case CS_OVA_REPLAY_CUE:
	case CS_OVA_MODULES:
	case CS_OVA_REPLAY_CLASSIC_SWITCH: case CS_OVA_REPLAY_HIGHLIGHT: case CS_OVA_REPLAY_HIGHLIGHT_QUEUE:
		return qtrue;
	default:
		return qfalse;
	}
}

static qboolean Replay_CopyConfig( gameState_t *gs, int index, const char *value, unsigned len ) {
	if ( !len ) return qtrue;
	if ( len + 1 > (unsigned)(MAX_GAMESTATE_CHARS - gs->dataCount) ) return qfalse;
	gs->stringOffsets[index] = gs->dataCount;
	memcpy( gs->stringData + gs->dataCount, value, len );
	gs->stringData[gs->dataCount + len] = '\0';
	gs->dataCount += len + 1;
	return qtrue;
}

static qboolean Replay_ClientInfoValid( const char *value, unsigned len ) {
	char info[MAX_INFO_STRING];
	const char *team;
	if ( len >= sizeof(info) ) return qfalse;
	memcpy( info, value, len );
	info[len] = '\0';
	team = Info_ValueForKey( info, "t" );
	return !*team || (team[0] >= '0' && team[0] <= '0' + TEAM_SPECTATOR && !team[1]);
}

static qboolean Replay_ApplyConfig( replayFrameState_t *frame, replayBytes_t *r, unsigned count, qboolean key, const char *map, int gametype ) {
	gameState_t *dst = &frame->nextConfig;
	const char *value;
	const byte *start = r->pos;
	unsigned index, len, read = 0;
	int i;
	char info[MAX_INFO_STRING];

	if ( !count && !key ) return qtrue;
	if ( count > CS_OVA_CAPTURE_END ) return qfalse;
	memset( dst, 0, sizeof(*dst) );
	dst->dataCount = 1;
	Com_sprintf( info, sizeof(info), "\\mapname\\%s\\g_gametype\\%i\\sv_maxclients\\%i",
		map, gametype, MAX_CLIENTS );
	if ( !Replay_CopyConfig( dst, CS_SERVERINFO, info, strlen(info) ) ) return qfalse;

	index = count ? Replay_Read16( r ) : MAX_CONFIGSTRINGS;
	for ( i = 2; i < CS_OVA_CAPTURE_END; ++i ) {
		if ( index == (unsigned)i ) {
			if ( !Replay_PublicConfig( i ) ) return qfalse;
			len = Replay_Read16( r );
			value = (const char *)Replay_Take( r, len );
			if ( i == CS_OVA_MODULES ) {
				char policyWire[64];
				ovaModulePolicy_t policy;
				if ( !key || !value || len >= sizeof(policyWire) ) return qfalse;
				memcpy( policyWire, value, len );
				policyWire[len] = 0;
				if ( !OVA_ReadPolicy( &policy, policyWire ) ) return qfalse;
			}
			if ( value && i == CS_OVA_REPLAY_HIGHLIGHT_QUEUE ) {
				ovaHighlight_t possible[OVA_HIGHLIGHT_BOARD_COUNT];
				if ( len >= OVA_HIGHLIGHT_BOARD_COUNT * OVA_HIGHLIGHT_TEXT ||
					 OVA_HighlightParseList( value, len, possible ) < 0 ) return qfalse;
			}
			if ( !value || len >= BIG_INFO_STRING || memchr( value, 0, len ) ||
				(r->pos - start) > OVA_REPLAY_MAX_CONFIG ||
				(i >= CS_PLAYERS && i < CS_PLAYERS + MAX_CLIENTS && !Replay_ClientInfoValid( value, len )) ||
				(i >= CS_MODELS && i < CS_SOUNDS + MAX_SOUNDS && len >= MAX_QPATH) ||
				((i == CS_OVA_REPLAY_ROUND || i == CS_OVA_REPLAY_LEGACY_ROUND) && len >= 24) ||
				(i == CS_OVA_REPLAY_CLASSIC_SWITCH && !OVA_ReplayClassicSwitchValid( value, len )) ||
				(OVA_ReplayPresentationCommand( i ) && !OVA_ReplayPresentationValid( i, value, len )) ||
				!Replay_CopyConfig( dst, i, value, len ) ) {
				return qfalse;
			}
			index = ++read < count ? Replay_Read16( r ) : MAX_CONFIGSTRINGS;
			if ( index <= (unsigned)i ) return qfalse;
		} else if ( !key ) {
			value = frame->config.stringData + frame->config.stringOffsets[i];
			if ( !Replay_CopyConfig( dst, i, value, strlen(value) ) ) return qfalse;
		}
	}
	if ( read != count || r->invalid ) return qfalse;
	frame->config = *dst;
	return qtrue;
}

static qboolean Replay_VectorValid( const vec3_t vector ) {
	unsigned i;
	for ( i = 0; i < 3; ++i ) {
		if ( !(vector[i] >= -1000000.0f && vector[i] <= 1000000.0f) ) return qfalse;
	}
	return qtrue;
}

static qboolean Replay_AnimValid( int anim, int count ) {
	return (unsigned)anim < 256 && (anim & ~128) < count;
}

static qboolean Replay_EventValid( int event, int parm ) {
	const int kind = event & 255;
	if ( (unsigned)event >= 1024 || kind > REPLAY_MAX_EVENT ) return qfalse;
	if ( (unsigned)parm < 256 ) return qtrue;
	/* Kill effects carry the attacker slot in the authoritative archive,
	 * including world damage. Ordinary byte-valued parameters stay bounded. */
	return parm == ENTITYNUM_WORLD &&
		(kind == EV_GIB_PLAYER || kind == REPLAY_FREEZE_EVENT || (kind >= EV_DEATH1 && kind <= EV_DEATH3));
}

static qboolean Replay_PlayerValid( const playerState_t *p ) {
	return (unsigned)p->clientNum < MAX_CLIENTS && (unsigned)p->pm_type <= PM_SPINTERMISSION &&
		(unsigned)p->persistant[PERS_TEAM] <= TEAM_SPECTATOR && (unsigned)p->weapon <= OVA_REPLAY_MAX_WEAPON &&
		(unsigned)p->weaponstate <= WEAPON_FIRING && (unsigned)p->movementDir <= 7 &&
		(unsigned)p->groundEntityNum < MAX_GENTITIES && (unsigned)p->jumppad_ent < MAX_GENTITIES &&
		p->viewheight >= -128 && p->viewheight <= 127 && (unsigned)p->loopSound < MAX_SOUNDS &&
		Replay_AnimValid( p->legsAnim, REPLAY_LEGACY_ANIM_COUNT ) && Replay_AnimValid( p->torsoAnim, REPLAY_TORSO_ANIM_COUNT ) &&
		Replay_EventValid( p->externalEvent, p->externalEventParm ) &&
		Replay_EventValid( p->events[0], p->eventParms[0] ) && Replay_EventValid( p->events[1], p->eventParms[1] ) &&
		Replay_VectorValid( p->origin ) && Replay_VectorValid( p->velocity ) &&
		Replay_VectorValid( p->viewangles ) && Replay_VectorValid( p->grapplePoint );
}

static qboolean Replay_TrajectoryValid( const trajectory_t *tr ) {
	return (unsigned)tr->trType <= TR_GRAVITY && (tr->trType != TR_SINE || tr->trDuration > 0) &&
		Replay_VectorValid( tr->trBase ) && Replay_VectorValid( tr->trDelta );
}

static qboolean Replay_EntityValid( const entityState_t *e, int index ) {
	const unsigned clientFieldLimit = e->eType == ET_SPEAKER || e->eType == ET_PORTAL ? 256 : MAX_CLIENTS;
	const int event = e->eType >= ET_EVENTS ? e->eType - ET_EVENTS : e->event;
	return e->number == index && (unsigned)e->eType <= ET_EVENTS + REPLAY_MAX_EVENT &&
		(unsigned)e->clientNum < clientFieldLimit && (unsigned)e->weapon <= OVA_REPLAY_MAX_WEAPON &&
		(unsigned)e->modelindex < MAX_MODELS && (unsigned)e->modelindex2 < MAX_MODELS &&
		(unsigned)e->loopSound < MAX_SOUNDS && (unsigned)e->otherEntityNum < MAX_GENTITIES &&
		(unsigned)e->otherEntityNum2 < MAX_GENTITIES && (unsigned)e->groundEntityNum < MAX_GENTITIES &&
		(unsigned)e->solid <= SOLID_BMODEL && Replay_EventValid( event, e->eventParm ) &&
		/* Temporary events also use these byte fields for effect parameters. */
		(e->eType == ET_PLAYER ? Replay_AnimValid( e->legsAnim, REPLAY_LEGACY_ANIM_COUNT ) && Replay_AnimValid( e->torsoAnim, REPLAY_TORSO_ANIM_COUNT ) :
		 (unsigned)e->legsAnim < 256 && (unsigned)e->torsoAnim < 256) &&
		Replay_TrajectoryValid( &e->pos ) && Replay_TrajectoryValid( &e->apos ) &&
		Replay_VectorValid( e->origin ) && Replay_VectorValid( e->origin2 ) &&
		Replay_VectorValid( e->angles ) && Replay_VectorValid( e->angles2 );
}

static qboolean Replay_ReadStates( replayFrameState_t *frame, replayBytes_t *r, unsigned count, qboolean key, qboolean player ) {
	const int capacity = player ? MAX_CLIENTS : ENTITYNUM_MAX_NORMAL;
	const unsigned words = player ? OVA_REPLAY_PLAYER_WORDS : OVA_REPLAY_ENTITY_WORDS;
	byte *presence = player ? frame->hasPlayer : frame->hasEntity;
	int previous = -1;
	unsigned i;
	if ( count > (unsigned)capacity ) return qfalse;
	if ( key ) memset( presence, 0, capacity );
	for ( i = 0; i < count; ++i ) {
		unsigned id = Replay_Read16( r );
		int index = id & 0x7fff;
		void *state;
		unsigned group;
		if ( index <= previous || index >= capacity || r->invalid ) return qfalse;
		previous = index;
		if ( id & 0x8000 ) {
			if ( key || !presence[index] ) return qfalse;
			presence[index] = 0;
			continue;
		}
		state = player ? (void *)&frame->players[index] : (void *)&frame->entities[index];
		if ( !presence[index] ) memset( state, 0, words * 4 );
		for ( group = 0; group < words; group += 32 ) {
			uint32_t mask = Replay_Read32( r );
			unsigned bit, span = MIN( 32, words - group );
			if ( span < 32 && (mask >> span) ) return qfalse;
			for ( bit = 0; mask && bit < span; ++bit, mask >>= 1 ) {
				if ( mask & 1u ) {
					uint32_t value = Replay_Read32( r );
					memcpy( (byte *)state + (group + bit) * 4, &value, 4 );
				}
			}
		}
		if ( !player ) {
			entityState_t *e = state;
			/* These map entities put speaker jitter or portal roll in the
			 * snapshot's eight-bit clientNum field, not a player slot. */
			if ( e->eType == ET_SPEAKER || e->eType == ET_PORTAL ) e->clientNum &= 255;
			if ( e->eType == ET_SPEAKER ) e->frame &= 65535;
		}
		if ( r->invalid || (player ? !Replay_PlayerValid( state ) : !Replay_EntityValid( state, index )) ) return qfalse;
		presence[index] = 1;
	}
	return qtrue;
}

typedef void (*replayCueSink_t)( int time, int client, int kind, int cue );

static qboolean Replay_ReadEvents( replayFrameState_t *frame, replayBytes_t *r, unsigned count, int time, replayCueSink_t indexCue ) {
	unsigned i;
	frame->shots = frame->hits = 0;
	memset( frame->awards, 0, sizeof(frame->awards) );
	if ( count > OVA_REPLAY_MAX_EVENTS ) return qfalse;
	for ( i = 0; i < count; ++i ) {
		ovaReplayEvent_t event = { 0 };
		unsigned word;
		for ( word = 0; word < sizeof(event) / 4; ++word ) {
			uint32_t value = Replay_Read32( r );
			memcpy( (byte *)&event + 4 * word, &value, 4 );
		}
		if ( r->invalid || event.gameTime < 0 || event.gameTime > time ) return qfalse;
		if ( event.kind == OVA_REPLAY_SHOT ) {
			if ( (unsigned)event.data.shot.client >= MAX_CLIENTS || event.data.shot.weapon < 1 ||
				event.data.shot.weapon > OVA_REPLAY_MAX_WEAPON || event.data.shot.reserved ||
				!Replay_VectorValid( event.data.shot.muzzle ) ) return qfalse;
			++frame->shots;
		} else if ( event.kind == OVA_REPLAY_DAMAGE ) {
			if ( (unsigned)event.data.damage.attacker >= MAX_GENTITIES ||
				(unsigned)event.data.damage.target >= MAX_CLIENTS ||
				(unsigned)event.data.damage.inflictor >= MAX_GENTITIES ||
				(unsigned)event.data.damage.meansOfDeath > 255 || event.data.damage.healthDamage < 0 ||
				event.data.damage.armorDamage < 0 || !(event.data.damage.healthDamage || event.data.damage.armorDamage) ) return qfalse;
			++frame->hits;
		} else if ( event.kind == OVA_REPLAY_AWARD ) {
			int client = event.data.award.client, award = event.data.award.award, earned = event.data.award.count;
			if ( (unsigned)client >= MAX_CLIENTS || (unsigned)award >= OVA_REPLAY_AWARD_TYPES ||
				earned < 1 || earned > 1000000000 || event.data.award.reserved[0] ||
				event.data.award.reserved[1] || event.data.award.reserved[2] ) return qfalse;
			frame->awards[client][award] = earned;
			if ( indexCue ) indexCue( event.gameTime, client, OVA_REPLAY_AUDIO_AWARD, award );
		} else return qfalse;
	}
	return !r->invalid && r->pos == r->end;
}

/* The archive reader supplies the validated chunk and the caller owns the
 * decoded state. Decoding does not touch the active client or renderer. */
static qboolean Replay_DecodePayload( replayFrameState_t *frame, const replayChunk_t *chunk,
		const byte *payload, const char *map, int gametype, replayCueSink_t indexCue ) {
	replayBytes_t r;
	unsigned configCount, playerCount, entityCount, eventCount;
	const qboolean key = Replay_IsKey( chunk );
	r.pos = payload;
	r.end = payload + chunk->size;
	r.invalid = qfalse;
	configCount = Replay_Read16( &r );
	playerCount = Replay_Read16( &r );
	entityCount = Replay_Read16( &r );
	eventCount = Replay_Read16( &r );
	frame->round = Replay_Read16( &r );
	frame->roundStarted = Replay_Read16( &r );
	if ( !Replay_ApplyConfig( frame, &r, configCount, key, map, gametype ) ||
		 !Replay_ReadStates( frame, &r, playerCount, key, qtrue ) ||
		 !Replay_ReadStates( frame, &r, entityCount, key, qfalse ) ||
		 !Replay_ReadEvents( frame, &r, eventCount, chunk->time, indexCue ) ) return qfalse;
	frame->time = chunk->time;
	return qtrue;
}

static qboolean Replay_DecodeArchive( const replayChunk_t *chunk, qboolean indexAudio ) {
	if ( FS_Read( replay.payload, chunk->size, replay.file ) != chunk->size ||
		 crc32_buffer( replay.payload, chunk->size ) != chunk->crc ||
		 !Replay_DecodePayload( &replay.frame, chunk, replay.payload, replay.map, replay.gametype,
				   indexAudio ? Replay_IndexCue : NULL ) ) return qfalse;
	replay.nextOffset += OVA_REPLAY_CHUNK_BYTES + chunk->size;
	return qtrue;
}

static replaySlot_t Replay_SlotState( const replayScore_t *view, int slot ) {
	if ( view ) return (replaySlot_t)view->roster[slot];
	if ( !replay.frame.hasPlayer[slot] ) return REPLAY_SLOT_EMPTY;
	if ( replay.frame.players[slot].clientNum != slot || replay.frame.players[slot].persistant[PERS_TEAM] == TEAM_SPECTATOR ) {
		return REPLAY_SLOT_PRESENT;
	}
	return REPLAY_SLOT_PLAYING;
}

static int Replay_ChoosePlayer( int player, int direction, const replayScore_t *view ) {
	int i, slot;
	for ( i = 1; i <= MAX_CLIENTS; ++i ) {
		slot = (player + 2 * MAX_CLIENTS + direction * i) % MAX_CLIENTS;
		if ( Replay_SlotState( view, slot ) == REPLAY_SLOT_PLAYING ) return slot;
	}
	for ( i = 0; i < MAX_CLIENTS; ++i ) {
		if ( Replay_SlotState( view, i ) != REPLAY_SLOT_EMPTY ) return i;
	}
	return -1;
}

static void Replay_Scores( replayScore_t *score ) {
	int i;
	score->time = replay.frame.time;
	score->round = replay.frame.round;
	score->roundStarted = replay.frame.roundStarted;
	score->shots = replay.frame.shots;
	score->hits = replay.frame.hits;
	score->count = 0;
	for ( i = 0; i < MAX_CLIENTS; ++i ) {
		const playerState_t *p = &replay.frame.players[i];
		int *row;
		score->roster[i] = Replay_SlotState( NULL, i );
		if ( score->roster[i] == REPLAY_SLOT_EMPTY || p->persistant[PERS_TEAM] == TEAM_SPECTATOR ) continue;
		row = score->rows[score->count++];
		row[0] = i;
		row[1] = p->persistant[PERS_SCORE];
		row[2] = p->ping;
		row[3] = p->persistant[PERS_KILLED];
		row[4] = p->persistant[PERS_IMPRESSIVE_COUNT];
		row[5] = p->persistant[PERS_EXCELLENT_COUNT];
		row[6] = p->persistant[PERS_GAUNTLET_FRAG_COUNT];
		row[7] = p->pm_type == PM_DEAD || p->stats[0] <= 0;
	}
}

static void Replay_Visibility( const replayFrameState_t *frame, const vec3_t origin, int skip,
		byte visible[ENTITYNUM_MAX_NORMAL] ) {
	int i, count = 0;
	const byte *pvs;
	for ( i = 0; i < ENTITYNUM_MAX_NORMAL; ++i ) {
		visible[i] = frame->hasEntity[i] && i != skip;
		count += visible[i];
	}
	if ( count <= MAX_SNAPSHOT_ENTITIES ) return;
	count = 0;
	pvs = CM_ClusterPVS( CM_LeafCluster( CM_PointLeafnum( origin ) ) );
	memset( visible, 0, ENTITYNUM_MAX_NORMAL );
	/* Keep player bodies, movers and global event entities before other
	 * objects if the recorded world exceeds the normal CGAME snapshot ABI. */
	for ( i = 0; i < ENTITYNUM_MAX_NORMAL && count < MAX_SNAPSHOT_ENTITIES; ++i ) {
		const entityState_t *e = &frame->entities[i];
		if ( i == skip || !frame->hasEntity[i] ||
			(e->eType != ET_PLAYER && e->eType != ET_MOVER && e->eType < ET_EVENTS) ) continue;
		visible[i] = 1;
		++count;
	}
	for ( i = 0; i < ENTITYNUM_MAX_NORMAL && count < MAX_SNAPSHOT_ENTITIES; ++i ) {
		int target;
		if ( i == skip || !frame->hasEntity[i] || visible[i] ) continue;
		target = CM_LeafCluster( CM_PointLeafnum( frame->entities[i].pos.trBase ) );
		if ( target < 0 || (pvs[target >> 3] & (1 << (target & 7))) ) {
			visible[i] = 1;
			++count;
		}
	}
}

static void Replay_ProjectSnapshot( const replayFrameState_t *frame, int chosen, int localClient,
		const vec3_t cameraOrigin, clSnapshot_t *snap, entityState_t *parsedEntities ) {
	byte visible[ENTITYNUM_MAX_NORMAL];
	int i;
	if ( chosen >= 0 ) {
		snap->ps = frame->players[chosen];
	} else {
		snap->ps.clientNum = localClient;
		snap->ps.pm_type = PM_SPECTATOR;
		snap->ps.persistant[PERS_TEAM] = TEAM_SPECTATOR;
		snap->ps.stats[0] = 100;
	}
	snap->serverTime = frame->time;
	Replay_Visibility( frame, cameraOrigin ? cameraOrigin : snap->ps.origin, snap->ps.clientNum, visible );
	for ( i = 0; i < ENTITYNUM_MAX_NORMAL; ++i ) {
		const entityState_t *entity = &frame->entities[i];
		if ( !visible[i] || (entity->solid == SOLID_BMODEL && entity->modelindex >= CM_NumInlineModels()) ) continue;
		parsedEntities[(snap->parseEntitiesNum + snap->numEntities) & (MAX_PARSE_ENTITIES - 1)] = *entity;
		++snap->numEntities;
	}
}

static int Replay_ResolvePlayer( void ) {
	if ( replay.player >= 0 && replay.frame.hasPlayer[replay.player] ) return replay.player;
	return Replay_ChoosePlayer( -1, 1, NULL );
}

static void Replay_AdvanceView( void ) {
	if ( replay.player == replay.nextPlayer ) return;
	replay.player = replay.nextPlayer;
	if ( !replay.live ) clc.clientNum = MAX( 0, replay.player );
	Replay_Call( CG_OVA_REPLAY_RESET, MAX( 0, replay.player ), qfalse, replayAudio.managed );
}

static void Replay_Push( qboolean emitAwards ) {
	clSnapshot_t *snap = replay.live ? &liveReplay.snap : &cl.snap;
	char (*commands)[MAX_STRING_CHARS] = replay.live ? liveReplay.commands : clc.serverCommands;
	int *commandSequence = replay.live ? &liveReplay.commandSequence : &clc.serverCommandSequence;
	int *parsed = replay.live ? &liveReplay.parsed : &cl.parseEntitiesNum;
	const int message = replay.live ? snap->messageNum + 1 : ++clc.serverMessageSequence;
	const qboolean configChanged = memcmp( &replay.frame.config, &replay.issuedConfig, sizeof(replay.frame.config) ) != 0;
	int i, chosen = Replay_ResolvePlayer(), sequence;
	replay.nextPlayer = chosen;
	memset( snap, 0, sizeof(*snap) );
	if ( configChanged ) {
		sequence = ++*commandSequence & (MAX_RELIABLE_COMMANDS - 1);
		replay.commands[sequence] = replay.frame.config;
		commands[sequence][0] = '\0';
		replay.commandNumbers[sequence] = *commandSequence;
	}
	if ( configChanged || replay.restorePresentation ) {
		for ( i = CS_OVA_REPLAY_ARENA_ROUND; i < CS_OVA_REPLAY_CUE; ++i ) {
			const char *next = replay.frame.config.stringData + replay.frame.config.stringOffsets[i];
			const char *old = replay.issuedConfig.stringData + replay.issuedConfig.stringOffsets[i];
			if ( !*next || (!replay.restorePresentation && !strcmp( old, next )) ) continue;
			sequence = ++*commandSequence & (MAX_RELIABLE_COMMANDS - 1);
			Q_strncpyz( commands[sequence], next, sizeof(commands[sequence]) );
			replay.commandNumbers[sequence] = *commandSequence;
		}
		replay.issuedConfig = replay.frame.config;
		replay.restorePresentation = qfalse;
	}
	if ( emitAwards && !replay.freecam && chosen >= 0 ) {
		char command[MAX_STRING_CHARS] = "ova_replay_awards";
		for ( i = 0; i < OVA_REPLAY_AWARD_TYPES; ++i ) {
			if ( replay.frame.awards[chosen][i] )
				Q_strcat( command, sizeof(command), va( " %i %i", i, replay.frame.awards[chosen][i] ) );
		}
		if ( command[sizeof("ova_replay_awards") - 1] ) {
			sequence = ++*commandSequence & (MAX_RELIABLE_COMMANDS - 1);
			Q_strncpyz( commands[sequence], command, sizeof(commands[sequence]) );
			replay.commandNumbers[sequence] = *commandSequence;
		}
	}
	snap->messageNum = message;
	snap->valid = qtrue;
	snap->serverCommandNum = *commandSequence;
	snap->parseEntitiesNum = *parsed;
	Replay_ProjectSnapshot( &replay.frame, chosen, clc.clientNum, replay.freecam ? replay.cameraOrigin : NULL,
		snap, replay.live ? liveReplay.entities : cl.parseEntities );
	*parsed += snap->numEntities;
	if ( replay.live ) liveReplay.snapshots[message & PACKET_MASK] = *snap;
	else cl.snapshots[message & PACKET_MASK] = *snap;
	Replay_Scores( &replay.scores[snap->messageNum & PACKET_MASK] );
}

static int Replay_SnapshotIndexForTime( int time ) {
	const int latest = replay.live ? liveReplay.snap.messageNum : cl.snap.messageNum;
	int i, index;
	for ( i = 0; i < PACKET_BACKUP && i < latest; ++i ) {
		index = (latest - i) & PACKET_MASK;
		if ( replay.scores[index].time <= time ) return index;
	}
	return -1;
}

static const replayScore_t *Replay_ScoreForTime( int time ) {
	int index = Replay_SnapshotIndexForTime( time );
	return index >= 0 ? &replay.scores[index] : NULL;
}

static qboolean Replay_Seek( int time ) {
	int a = 0, b = replay.keyCount;
	replayChunk_t chunk;
	int client;
	while ( a + 1 < b ) {
		int middle = a + (b - a) / 2;
		if ( replay.keys[middle].time <= time ) a = middle;
		else b = middle;
	}
	replay.nextOffset = replay.keys[a].offset;
	if ( !Replay_FrameHeader( replay.nextOffset, &chunk ) || !Replay_IsKey( &chunk ) || !Replay_DecodeArchive( &chunk, qfalse ) ) return qfalse;
	while ( replay.nextOffset < replay.endOffset ) {
		if ( !Replay_FrameHeader( replay.nextOffset, &chunk ) ) return qfalse;
		if ( chunk.time > time ) break;
		if ( !Replay_DecodeArchive( &chunk, qfalse ) ) return qfalse;
	}
	client = Replay_ResolvePlayer();
	replay.player = client;
	if ( replay.live ) {
		if ( client != (boardReplay && raceBoard.end ? raceBoard.seat : replay.highlight.attacker) ) return qfalse;
		liveReplay.config = replay.issuedConfig = replay.frame.config;
		liveReplay.commandSequence = liveReplay.parsed = 0;
		memset( &liveReplay.snap, 0, sizeof(liveReplay.snap) );
		memset( liveReplay.snapshots, 0, sizeof(liveReplay.snapshots) );
		memset( replay.commandNumbers, 0, sizeof(replay.commandNumbers) );
		replay.restorePresentation = qtrue;
		if ( !replay.started ) {
			if ( !CL_StartReplayCGame( client, liveReplay.roundVMPrepared ) ) return qfalse;
			replay.started = qtrue;
			if ( !replay.historicalBoard && !liveReplay.arena ) CL_ReplayInitAudio();
		} else {
			if ( Replay_Call( CG_OVA_REPLAY_RESET, client, qtrue, !replay.historicalBoard && replayAudio.managed ) < 0 ) return qfalse;
		}
		replay.position = replay.targetPosition = time;
		if ( !replay.historicalBoard ) Replay_SeekAudio( time, qtrue );
		Replay_Push( qfalse );
		return qtrue;
	}
	Replay_StopHistoricalBoard();
	arenaHistory.selected = 0;
	clc.clientNum = MAX( 0, client );
	cl.gameState = replay.issuedConfig = replay.frame.config;
	replay.restorePresentation = qtrue;
	clc.serverMessageSequence = clc.serverCommandSequence = clc.lastExecutedServerCommand = 0;
	memset( cl.snapshots, 0, sizeof(cl.snapshots) );
	memset( replay.commandNumbers, 0, sizeof(replay.commandNumbers) );
	cl.parseEntitiesNum = 0;
	if ( !replay.started ) {
		cls.state = CA_LOADING;
		/* Use the same world-material lookup as a normal map load. */
		FS_SetQLLocalMapActive( FS_QLLocalMapAvailable( replay.map ) );
		FS_SelectQLStockMaterials( replay.map, qfalse );
		CL_PrepareCaptureMixer();
		CL_FlushMemory();
		cls.cgameStarted = qtrue;
		CL_InitCGame();
		replay.started = qtrue;
		replay.cursor = qtrue;
		replay.cursorX = REPLAY_BAR_X + REPLAY_BAR_W * 0.5f;
		replay.cursorY = REPLAY_BAR_Y + REPLAY_BAR_H / 2;
	} else {
		S_StopAllSounds();
		VM_Call( cgvm, 3, CG_OVA_REPLAY_RESET, clc.clientNum, qtrue, replayAudio.managed );
	}
	replay.position = replay.targetPosition = time;
	Replay_SeekAudio( time, replay.seriesActive );
	replay.finished = time == replay.lastTime;
	Replay_Push( qfalse );
	cls.state = CA_ACTIVE;
	cl.serverTime = time;
	Com_DPrintf( "OVA_REPLAY_VIEW: time=%i client=%i freecam=%i\n", time - replay.firstTime, replay.player, replay.freecam );
	return qtrue;
}

static void Replay_MoveCamera( int msec ) {
	vec3_t forward, right;
	const usercmd_t *cmd = &cl.cmds[cl.cmdNumber & CMD_MASK];
	float step = msec * 0.45f / 127.0f;
	if ( !replay.freecam || replay.cursor || Key_GetCatcher() ) return;
	VectorCopy( cl.viewangles, replay.cameraAngles );
	if ( replay.freeLook ) return;
	AngleVectors( replay.cameraAngles, forward, right, NULL );
	VectorMA( replay.cameraOrigin, step * cmd->forwardmove, forward, replay.cameraOrigin );
	VectorMA( replay.cameraOrigin, step * cmd->rightmove, right, replay.cameraOrigin );
	replay.cameraOrigin[2] += step * cmd->upmove;
}

static void Replay_Failed( const char *message ) {
	Com_Printf( S_COLOR_YELLOW "Replay: %s\n", message );
	if ( replay.live ) CL_ReplayClose();
	else {
		CL_Disconnect( qtrue );
		if ( cls.launcherPreview && getenv("OVA_EXPORT_CLIP") ) Cbuf_AddText( "quit\n" );
	}
}

static void Replay_RequestSeek( int64_t time );
static qboolean Replay_NextSeriesClip( void );
static qboolean Replay_PlayHighlight( void );

static qboolean Replay_StartRoundView( void ) {
	const ovaHighlight_t *cut = &replay.highlight;
	if ( cut->kind != OVA_HIGHLIGHT_ROUND_END ||
		 cut->start < replay.firstTime || cut->end > replay.lastTime ||
		 !Replay_Seek( cut->start ) || !replay.frame.hasPlayer[cut->attacker] ) return qfalse;
	replay.seriesEnd = cut->end;
	replay.seriesNext = replay.fragCount;
	replay.seriesActive = replay.curatedClip = qtrue;
	return qtrue;
}

static void Replay_ReleaseTimeline( void ) {
	float fraction = Com_Clamp( 0, 1, (replay.cursorX - REPLAY_BAR_X) / REPLAY_BAR_W );
	replay.dragging = qfalse;
	Replay_RequestSeek( replay.firstTime + (int)((replay.lastTime - replay.firstTime) * (double)fraction) );
}

/* Only the isolated renderer created by the local launcher can enter
 * this path. A server, demo or config cannot request an unattended export. */
static qboolean Replay_ExportWorker( void ) {
	return cls.launcherPreview && !replay.live && getenv( "OVA_EXPORT_CLIP" ) != NULL;
}

static qboolean Replay_ExportStep( void ) {
	static int stage, first, last, reported = -1;
	if ( !Replay_ExportWorker() ) return qfalse;
	replay.controlsHidden = qtrue;
	if ( !stage ) {
		stage = 1;
		if ( !(replay.highlight.kind == OVA_HIGHLIGHT_ROUND_END ?
			   Replay_StartRoundView() : Replay_PlayHighlight()) )
			Cbuf_AddText( "quit\n" );
		return qtrue;
	}
	if ( stage == 1 ) {
		first = (int)replay.position;
		last = replay.seriesEnd;
		stage = 2;
		Cbuf_ExecuteText( EXEC_NOW, "video-mp4 highlight" );
		if ( !CL_MP4Recording() ) Cbuf_AddText( "quit\n" );
		return qtrue;
	}
	if ( !CL_MP4Recording() ) {
		Cbuf_AddText( "quit\n" );
		return qtrue;
	}
	{
		int percent = (int)(replay.position-first)*100 / MAX( 1, last-first );
		if ( percent >= reported+2 ) {
			fileHandle_t out = FS_FOpenFileWrite( "export-progress.txt" );
			if ( out ) {
				FS_Printf( out, "%d", percent );
				FS_FCloseFile( out );
			}
			reported = percent;
		}
	}
	return qfalse;
}

/* Time dilation belongs only to the live podium. Evaluate in recorded
 * milliseconds. Adjacent eliminations each own at most 40% of the gap. */
static float Replay_PodiumRate( int time ) {
    int i, previous = 0, nearest = 0, next = 0;
    float u, width;
    if ( !replay.live || !liveReplay.rank || !liveReplay.audible || liveReplay.recording || CL_VideoRecording() ) return 1.f;
    for (i=Replay_FirstFragAtOrAfter(MAX(replay.highlight.start,time-800));i<replay.fragCount;i++) {
        const replayFrag_t *f=&replay.frags[i];
        if (f->time>time+800 || f->time>replay.seriesEnd) break;
        if (f->attacker!=replay.highlight.attacker || f->victim==f->attacker || f->time==nearest) continue;
        if (!nearest || abs(f->time-time)<abs(nearest-time)) {
            previous=nearest;
            nearest=f->time;
        } else { next=f->time; break; }
    }
    if (!nearest) return 1.f;
    width=time<nearest ? 310.f : 370.f;
    if (time<nearest && previous) width=MIN(width,.4f*(nearest-previous));
    if (time>=nearest && next) width=MIN(width,.4f*(next-nearest));
    u=MIN(1.f,abs(time-nearest)/MAX(1.f,width));
    return .48f + .52f*u*u*(3.f-2.f*u);
}

qboolean CL_ReplayFrame( void ) {
	int msec, steps = 0;
	if ( !replay.file ) return qfalse;
	if ( !replay.started ) {
		if ( !Replay_IndexStep() ) Replay_Failed( "invalid frame index" );
		else if ( replay.live && replay.scanPosition == replay.endOffset ) {
			replay.player = replay.highlight.attacker;
			if ( liveReplay.arena ) liveReplay.arenaCamera = Replay_ArenaCameraForHighlight( replay.highlight.kind );
			if ( !(replay.highlight.kind == OVA_HIGHLIGHT_ROUND_END ?
				   Replay_StartRoundView() :
				   replay.highlightFrag >= 0 && Replay_Seek( replay.highlight.start ) && Replay_PlayHighlight()) )
				Replay_Failed( "no complete live highlight" );
		}
		else if ( replay.scanPosition == replay.endOffset && !Replay_Seek( replay.firstTime ) ) {
			Replay_Failed( "could not decode the first frame" );
		}
		return qtrue;
	}
	if ( replay.dragging && (Key_GetCatcher() || !replay.cursor) ) replay.dragging = qfalse;
	if ( replay.dragging && !Key_IsDown( K_MOUSE1 ) ) Replay_ReleaseTimeline();

	if ( replay.seekPending ) {
		replay.seekPending = qfalse;
		if ( !Replay_Seek( replay.seekTime ) ) Replay_Failed( "invalid frame at seek position" );
		return qtrue;
	}

	if ( Replay_ExportStep() || CL_ReplayCapturePaused() ) return qtrue;

	msec = MAX( 0, MIN( 200, !replay.live && CL_VideoRecording() ? cls.frametime : cls.realFrametime ) );
	if ( replay.seriesActive && replay.curatedClip && !replay.paused ) {
		replay.curatedElapsed += msec;
		if ( replay.curatedElapsed >= OVA_HIGHLIGHT_MAX_MSEC + (replay.live && liveReplay.rank ? 3000u : 0u) &&
			 (replay.position < replay.seriesEnd || Replay_AudioDraining()) ) {
			Com_Printf( "Replay highlight timed out while presenting its audio or frames.\n" );
			S_StopAllSounds();
			if ( !replay.live ) CL_InvalidateMP4Capture();
			replay.seriesActive = replay.curatedClip = qfalse;
			replay.paused = qtrue;
			replay.finishCapture = !replay.live && CL_VideoRecording();
			return qtrue;
		}
	}
	Replay_MoveCamera( msec );
	if ( !replay.paused && !replay.finished ) {
		const int end = replay.seriesActive ? replay.seriesEnd : replay.lastTime;
		replay.targetPosition = MIN( end, replay.targetPosition + msec * (double)replay.speed * Replay_PodiumRate((int)replay.targetPosition) );
	}
	while ( replay.frame.time <= (int)replay.targetPosition && replay.nextOffset < replay.endOffset &&
		steps++ < PACKET_BACKUP / 2 ) {
		replayChunk_t chunk;
		/* The next decoded snapshot can be ahead of the on-screen view. */
		Replay_AdvanceView();
		if ( !Replay_FrameHeader( replay.nextOffset, &chunk ) || chunk.time <= replay.frame.time || !Replay_DecodeArchive( &chunk, qfalse ) ) {
			Replay_Failed( "invalid frame data" );
			return qtrue;
		}
		Replay_Push( qtrue );
	}
	/* Retain elapsed replay time if this frame used its decode budget. */
	replay.position = MIN( replay.targetPosition, replay.frame.time );
	if ( replay.frame.time <= (int)replay.position ) Replay_AdvanceView();
	replay.finished = replay.position >= replay.lastTime;
	if ( !replay.live ) cl.serverTime = (int)replay.position;
	Replay_AdvanceAudio( msec );
	if ( replay.seriesActive && !replay.paused && replay.position >= replay.seriesEnd &&
		 !Replay_AudioDraining() &&
		 !(replay.live && liveReplay.audible && replayAudio.voiceUntil > 0 &&
		   replayAudio.clock < replayAudio.voiceUntil + REPLAY_LIVE_VOICE_TAIL_MS &&
		   replay.curatedElapsed < OVA_HIGHLIGHT_MAX_MSEC) &&
		 !Replay_NextSeriesClip() ) {
		replay.seriesActive = replay.curatedClip = qfalse;
		replay.paused = qtrue;
		replay.finishCapture = !replay.live && CL_VideoRecording();
	}
	if ( !replay.live && replay.finished && CL_VideoRecording() && !replay.seriesActive && !Replay_AudioDraining() )
		replay.finishCapture = qtrue;
	return qtrue;
}

qboolean CL_ReplayActive( void ) {
	return replay.file != FS_INVALID_HANDLE && !replay.live;
}

static qboolean Replay_StartLive( const char *path, int expectedMatch, int startAt, int round ) {
	/* A player killed at match end can still receive a frozen snapshot during intermission. */
	if ( replay.file || cls.state != CA_ACTIVE || clc.demoplaying ||
		 !cl.snap.valid ||
		 (round ? CL_MatchIntermission() : !CL_MatchIntermission() && cl.snap.ps.pm_type != PM_INTERMISSION) )
		return qfalse;
	replay.live = qtrue;
	liveReplay.round = round;
	liveReplay.arena = round != 0;
	replay.length = FS_Home_FOpenFileRead( path, &replay.file );
	if ( !replay.file || replay.length > 8 * 1024 * 1024 || !Replay_ReadMetadata() ||
		 (expectedMatch > 0 && replay.match != expectedMatch) ||
		 !CL_ReplayMatchesWorld( replay.map, replay.checksum ) ) {
		CL_ReplayClose();
		return qfalse;
	}
	replay.speed = 1;
	replay.player = -1;
	Q_strncpyz( replay.path, path, sizeof(replay.path) );
	liveReplay.serverId = cl.serverId;
	liveReplay.startAt = startAt;
	liveReplay.deadline = (unsigned)Sys_Milliseconds() + 3500;
	if ( startAt > cl.serverTime )
		liveReplay.deadline += (unsigned)MIN( (int64_t)startAt - cl.serverTime, OVA_HIGHLIGHT_LIVE_LEAD_MAX );
	return qtrue;
}

qboolean CL_LiveReplayStart( const char *path, int expectedMatch, int startAt ) {
	return Replay_StartLive( path, expectedMatch, startAt, 0 );
}

qboolean CL_LiveRoundStart( const char *path, int match, int round ) {
	if ( !Replay_StartLive( path, match, 0, round ) ) return qfalse;
	/* Loading starts on the result screen. Playback waits for the combat round. */
	liveReplay.deadline = (unsigned)Sys_Milliseconds() + 60000u;
	Com_DPrintf( "OVA_ROUND_REPLAY_PREPARE round=%i server=%i\n", round, cl.serverTime );
	return qtrue;
}

void CL_LiveRoundPlay( int round ) {
	if ( liveReplay.round != round || liveReplay.roundPlaying ) return;
	if ( !mainReplay.started || !mainReplay.seriesActive || !liveReplay.roundTargetWarmed ) {
		CL_LiveRoundStop();
		return;
	}
	liveReplay.roundPlaying = qtrue;
	liveReplay.deadline = (unsigned)Sys_Milliseconds() + OVA_HIGHLIGHT_MAX_MSEC;
	Com_DPrintf( "OVA_ROUND_REPLAY_START round=%i server=%i\n", round, cl.serverTime );
}

void CL_LiveRoundStop( void ) {
	if ( liveReplay.round && mainReplay.live ) CL_LiveReplayStop();
}

void CL_LiveReplayStop( void ) {
	if ( boardReplay && !replay.live ) Replay_StopHistoricalBoard();
	else if ( replay.live ) CL_ReplayClose();
}

void CL_LiveArenaQueue( int match, int count, int highlightStart ) {
	if ( count < 0 || count > OVA_HIGHLIGHT_BOARD_COUNT ) return;
	memset( &arenaQueue, 0, sizeof(arenaQueue) );
	arenaQueue.count = count;
	arenaQueue.match = match;
	arenaQueue.serverId = cl.serverId;
	arenaQueue.eligibleAt = (int64_t)highlightStart + OVA_HIGHLIGHT_MAX_MSEC;
	arenaQueue.expires = (unsigned)Sys_Milliseconds() + 45000;
}

void CL_LiveArenaReady( int match, int index, const char *path ) {
	if ( match != arenaQueue.match || cl.serverId != arenaQueue.serverId || index < 1 || index > arenaQueue.count ) return;
	arenaQueue.clips[index - 1].received = qtrue;
	if ( path ) Q_strncpyz( arenaQueue.clips[index - 1].path, path, sizeof(arenaQueue.clips[index - 1].path) );
}

static void CL_LiveArenaTick( unsigned now ) {
	if ( !arenaQueue.match ) return;
	if ( cls.state != CA_ACTIVE || cl.serverId != arenaQueue.serverId || (arenaQueue.active && !CL_MatchIntermission()) ||
		 !re.ArenaReplaySupported || !re.ArenaReplaySupported() ||
		 !Cvar_VariableIntegerValue( "cg_ovaArenaHighlights" ) || (int)(now - arenaQueue.expires) >= 0 ) {
		memset( &arenaQueue, 0, sizeof(arenaQueue) );
		return;
	}
	if ( replay.live || arenaQueue.next == arenaQueue.count || !CL_MatchIntermission() ) return;
	if ( !arenaQueue.active ) {
		/* The normal transition shortens this wait when the fullscreen clip finishes. */
		if ( cl.serverTime < arenaQueue.eligibleAt ) return;
		arenaQueue.active = qtrue;
		arenaQueue.nextAt = now;
	}
	if ( (int)(now - arenaQueue.nextAt) < 0 ) return;
	while ( arenaQueue.next < arenaQueue.count && arenaQueue.clips[arenaQueue.next].received ) {
		const char *path = arenaQueue.clips[arenaQueue.next++].path;
		if ( !path[0] || !CL_LiveReplayStart( path, arenaQueue.match, 0 ) ) continue;
		liveReplay.arena = qtrue;
		liveReplay.deadline = now + OVA_HIGHLIGHT_MAX_MSEC;
		Com_DPrintf( "OVA_ARENA_QUEUE_START index=%d match=%d server=%d\n",
			arenaQueue.next, arenaQueue.match, cl.serverTime );
		return;
	}
	if ( arenaQueue.next == arenaQueue.count ) arenaQueue.active = qfalse;
}

#include "cl_highlight_export.inc"

void CL_PodiumQueue( int match, int count, int startAt ) {
	if ( match <= 0 || count < 1 || count > OVA_PODIUM_SIZE ) return;
	CL_CloseHighlightDialog();
	memset( &podium, 0, sizeof(podium) );
	memset( &arenaQueue, 0, sizeof(arenaQueue) );
	memset( &liveReplayReview, 0, sizeof(liveReplayReview) );
	podium.match = match;
	podium.serverId = cl.serverId;
	podium.remaining = count;
	podium.startAt = startAt;
	podium.expires = (unsigned)Sys_Milliseconds() + OVA_HIGHLIGHT_LIVE_LEAD_MAX + OVA_PODIUM_LIMIT_MS;
}

void CL_PodiumReady( int match, int slot, const char *path ) {
	if ( match != podium.match || cl.serverId != podium.serverId || slot < 0 ||
		 slot >= podium.remaining || podium.clips[slot].received ) return;
	podium.clips[slot].received = qtrue;
	if ( path ) Q_strncpyz( podium.clips[slot].path, path, sizeof(podium.clips[slot].path) );
}

static void Replay_PodiumTick( unsigned now ) {
	if ( !podium.match ) return;
	if ( cls.state != CA_ACTIVE || cl.serverId != podium.serverId || !CL_MatchIntermission() ||
		 !Cvar_VariableIntegerValue( "cl_ovaLiveHighlights" ) || (int)(now - podium.expires) >= 0 ) {
		memset( &podium, 0, sizeof(podium) );
		if ( replay.live && liveReplay.rank ) CL_LiveReplayStop();
		return;
	}
	if ( replay.file ) return;
	while ( podium.remaining ) {
		const int slot = podium.remaining - 1;
		int start = podium.startAt;
		if ( !podium.clips[slot].received &&
			 (int64_t)cl.serverTime < (int64_t)start + OVA_PODIUM_GRACE_MS ) return;
		--podium.remaining;
		if ( !podium.clips[slot].path[0] ) continue;
		/* The winner transfers first. Play verified paths in reverse order,
		 * skipping failures without renumbering the surviving clips. */
		if ( podium.started ) start = (int)MIN( INT_MAX, (int64_t)cl.serverTime + OVA_PODIUM_GAP_MS );
		else start = (int)MAX( start, MIN( INT_MAX, (int64_t)cl.serverTime + 1000 ) );
		if ( !CL_LiveReplayStart( podium.clips[slot].path, podium.match, start ) ) continue;
		liveReplay.rank = slot + 1;
		liveReplay.confirm = qfalse;
		podium.started = qtrue;
		return;
	}
	Film_Open();
	memset( &podium, 0, sizeof(podium) );
}

void CL_LiveReplayTick( void ) {
    unsigned now;
    if ( !replay.live && !podium.match && !film.open && !arenaQueue.match ) return;
    if ( CL_ReplayActive() ) return;
    now = Sys_Milliseconds();
	Film_Tick( now );
	Replay_PodiumTick( now );
	CL_LiveArenaTick( now );
	if ( !replay.live ) return;
	if ( cls.state != CA_ACTIVE || cl.serverId != liveReplay.serverId ||
		 !cl.snap.valid ||
		 (liveReplay.round ? CL_MatchIntermission() || !Cvar_VariableIntegerValue( "cg_ovaArenaHighlights" ) :
		  !CL_MatchIntermission() && cl.snap.ps.pm_type != PM_INTERMISSION) ||
		 (int)(now - liveReplay.deadline) >= 0 ) {
		CL_LiveReplayStop();
		return;
	}
	if ( (liveReplay.round || liveReplay.rank) && !liveReplay.roundVMPrepared ) {
		/* Compile or reset on a separate frame before indexing and loading the scene. */
		liveReplay.roundVMPrepared = CL_PrepareRoundReplayVM();
		if ( !liveReplay.roundVMPrepared ) CL_LiveReplayStop();
		return;
	}
	if ( !replay.started || replay.seekPending ) {
		CL_ReplayFrame();
		return;
	}
	if ( liveReplay.round && !liveReplay.roundPlaying ) {
		liveReplay.roundWarmEligible = qtrue;
		return;
	}
	if ( !liveReplay.audible ) {
		if ( liveReplay.arena ) {
			CL_ReplayFrame();
			if ( replay.live && !replay.seriesActive ) {
				if ( arenaQueue.active ) {
					arenaQueue.nextAt = now + 650;
					Com_DPrintf( "OVA_ARENA_QUEUE_END index=%d match=%d server=%d\n",
						arenaQueue.next, arenaQueue.match, cl.serverTime );
				}
				CL_LiveReplayStop();
			}
			return;
		}
		if ( liveReplay.startAt && cl.serverTime < liveReplay.startAt ) {
			if ( !liveReplay.titleCuePlayed && (int64_t)liveReplay.startAt - cl.serverTime <= OVA_HIGHLIGHT_TITLE_LEAD_MS &&
				 CL_ReplayLiveVoiceFinished() ) {
				const sfxHandle_t cue = S_RegisterSound( "sound/openvamparena/ui/menu1.wav", qfalse );
				if ( cue ) S_StartLocalSound( cue, CHAN_LOCAL_SOUND );
				liveReplay.titleCuePlayed = qtrue;
				Com_DPrintf( "OVA_LIVE_HIGHLIGHT_TITLE server=%d\n", cl.serverTime );
			}
			return;
		}
		/* Loading and voice completion may miss a single frame. Keep the
		 * verified clip pending within its existing bounded load deadline. */
		if ( !CL_ReplayLiveVoiceFinished() ) return;
		S_StopAllSounds();
		liveReplay.audible = qtrue;
		liveReplay.startedAt = now;
		liveReplay.deadline = now + OVA_HIGHLIGHT_MAX_MSEC + (liveReplay.rank ? 3200u : 500u);
		Com_DPrintf( "OVA_LIVE_HIGHLIGHT_START server=%d recorded=%i end=%i player=%i\n",
			cl.serverTime, (int)replay.position, replay.seriesEnd, replay.player );
		return;
	}
	CL_ReplayFrame();
	if ( replay.live && !replay.seriesActive ) {
		Com_DPrintf( "OVA_LIVE_HIGHLIGHT_END server=%i message=%i\n", cl.serverTime, cl.snap.messageNum );
		if ( liveReplay.startAt && (!liveReplay.rank || !podium.remaining) ) {
			liveReplayReview.serverId = cl.serverId;
			liveReplayReview.time = cl.serverTime;
            liveReplayReview.podium = liveReplay.rank != 0;
		}
		if ( liveReplay.recording && CL_VideoRecording() ) finishLiveCapture = qtrue;
		liveReplay.recording = qfalse;
		if ( liveReplay.rank ) {
			podium.clips[liveReplay.rank-1].played = qtrue;
			if ( !podium.remaining ) {
				Film_Open();
				memset( &podium, 0, sizeof(podium) );

			}
			CL_LiveReplayStop();
		} else if ( arenaQueue.match == replay.match && arenaQueue.serverId == cl.serverId && arenaQueue.count > 0 ) {
			arenaQueue.active = qtrue;
			arenaQueue.nextAt = now + 650;
			CL_LiveReplayStop();
		} else if ( re.ArenaReplaySupported && re.ArenaReplaySupported() &&
			 Cvar_VariableIntegerValue( "cg_ovaArenaHighlights" ) ) {
			/* Use the confirmed match clip when there is no separate board clip. */
			S_StopAllSounds();
			liveReplay.audible = qfalse;
			liveReplay.arena = qtrue;
			liveReplay.arenaCamera = Replay_ArenaCameraForHighlight( replay.highlight.kind );
			liveReplay.deadline = now + OVA_HIGHLIGHT_MAX_MSEC;
			if ( !Replay_PlayHighlight() ) CL_LiveReplayStop();
		} else {
			CL_LiveReplayStop();
		}
	}
}

qboolean CL_LiveReplayPlaying( void ) {
	return replay.live && liveReplay.audible;
}

qboolean CL_LiveReplayPending( void ) {
	return replay.live || podium.match;
}

int CL_LiveReplayReviewTime( void ) {
	if ( !CL_MatchIntermission() ) return 0;
	if ( CL_HighlightDialog() ) return OVA_REVIEW_SELECT;
	if ( podium.match ) return podium.started ? OVA_REVIEW_PLAYING : OVA_REVIEW_SCORE;
	if ( CL_LiveReplayPlaying() && liveReplay.startAt ) return OVA_REVIEW_PLAYING;
	if ( cl.serverId != liveReplayReview.serverId ) return 0;
	return liveReplayReview.podium ? OVA_REVIEW_DONE : liveReplayReview.time;
}

qboolean CL_ArenaReplayFrame( void ) {
	const unsigned now = Sys_Milliseconds();
	const replayPlayback_t *playback = boardReplay ? boardReplay : &mainReplay;
	if ( !liveReplay.arena || !playback->started || (!boardReplay && !playback->seriesActive) ||
		 playback->seekPending || !Cvar_VariableIntegerValue( "cg_ovaArenaHighlights" ) ) return qfalse;
	/* Prepare the first render pass while the clip clock is still paused. This
	 * also covers players who do not look at a board until the next round. */
	if ( liveReplay.round && !liveReplay.roundPlaying ) return liveReplay.roundWarmEligible && !liveReplay.roundTargetWarmed;
	if ( !liveReplay.boardSeen || now - liveReplay.boardSeen > 150 ) return qfalse;
	if ( boardReplay && !raceBoard.end ) {
		const int time = (int)mainReplay.position;
		if ( liveReplay.boardShader && time - arenaHistory.lastDraw < 33 ) return qfalse;
		arenaHistory.lastDraw = time;
		return qtrue;
	}
	if ( (int)(now - liveReplay.nextBoardFrame) < 0 ) return qfalse;
	liveReplay.nextBoardFrame = now + 33;
	return qtrue;
}

void CL_ArenaReplaySetShader( qhandle_t shader ) {
	if ( liveReplay.round && !liveReplay.roundPlaying ) {
		liveReplay.roundTargetWarmed = shader != 0;
		if ( shader ) Com_DPrintf( "OVA_ROUND_REPLAY_WARM round=%i server=%i\n", liveReplay.round, cl.serverTime );
		return;
	}
	if ( shader && !liveReplay.boardShader ) {
		/* The render target is reused for different clips. */
		arenaPresentation = arenaPresentation == INT_MAX ? 1 : arenaPresentation + 1;
		Com_DPrintf( "OVA_ARENA_REPLAY_VISIBLE recorded=%i server=%i\n", CL_LiveReplayTime(), cl.serverTime );
		if ( liveReplay.round )
			Com_DPrintf( "OVA_ROUND_REPLAY_VISIBLE round=%i server=%i\n", liveReplay.round, cl.serverTime );
		if ( !boardReplay ) {
			arenaVisibleAt = cl.serverTime;
			arenaSourceAt = CL_LiveReplayTime();
		}
	}
	liveReplay.boardShader = shader;
}

int CL_ArenaReplayCamera( void ) {
	return liveReplay.arena ? liveReplay.arenaCamera : 0;
}

qhandle_t CL_ArenaReplayBoard( int *presentation ) {
	if ( !liveReplay.arena ) return 0;
	if ( !liveReplay.boardSeen ) Com_DPrintf( "OVA_ARENA_REPLAY_BOARD_IN_VIEW\n" );
	liveReplay.boardSeen = Sys_Milliseconds();
	*presentation = arenaPresentation;
	return liveReplay.boardShader;
}

int CL_LiveReplayTime( void ) {
	return (int)(boardReplay ? boardReplay->position : replay.position);
}

const char *CL_ArenaReplayLabel( void ) {
	const ovaHighlight_t highlight = (boardReplay ? boardReplay : &mainReplay)->highlight;
	if ( raceBoard.end ) {
		const int elapsed = raceBoard.end - raceBoard.start;
		return va( "RECORD %d:%02d.%03d", elapsed / 60000, elapsed / 1000 % 60, elapsed % 1000 );
	}
	const char *kind = "LONG RANGE ROCKET KILL";
	const char *unit = "U";
	if ( highlight.kind == OVA_HIGHLIGHT_ROUND_END ) return "ROUND FINISH";
	if ( highlight.kind == OVA_HIGHLIGHT_FINISH ) return "FINISH";
	if ( highlight.kind == OVA_HIGHLIGHT_MIDAIR_ROCKET ) kind = "MIDAIR ROCKET KILL";
	if ( highlight.kind == OVA_HIGHLIGHT_MIDAIR_RAIL ) kind = "MIDAIR RAIL KILL";
	if ( highlight.kind == OVA_HIGHLIGHT_RAIL_FLICKSHOT ) {
		kind = "RAIL FLICKSHOT";
		unit = "DEG";
	}
	if ( highlight.kind == OVA_HIGHLIGHT_DOUBLE_RAIL ) {
		kind = "DOUBLE RAIL KILL";
		unit = "FRAGS";
	}
	if ( highlight.kind == OVA_HIGHLIGHT_SHOTGUN_GIB ) {
		kind = "SHOTGUN INSTANT GIB";
		unit = "DAMAGE";
	}
	if ( highlight.kind == OVA_HIGHLIGHT_LIGHTNING_TRACKING ) {
		kind = "LG ACCURACY KILL";
		unit = "%";
	}
	if ( highlight.kind == OVA_HIGHLIGHT_DOUBLE_ROCKET ) kind = "DOUBLE ROCKET KILL";
	if ( highlight.kind == OVA_HIGHLIGHT_DOUBLE_MIDAIR_ROCKET ) kind = "DOUBLE MIDAIR ROCKET KILL";
	if ( highlight.kind == OVA_HIGHLIGHT_MULTI_FLICKSHOT ) kind = "MULTI FLICKSHOT";
	if ( OVA_HighlightPairWindow( highlight.kind ) ) unit = "FRAGS";
	if ( highlight.kind == OVA_HIGHLIGHT_HIGH_SPEED ) { kind = "HIGH SPEED KILL"; unit = "U/S"; }
	if ( highlight.kind == OVA_HIGHLIGHT_ROCKETJUMP_COMBO ) { kind = "ROCKETJUMP COMBO"; unit = "U/S"; }
	if ( highlight.kind == OVA_HIGHLIGHT_REBOOST_COMBO ) { kind = "REBOOST COMBO"; unit = "BOOSTS"; }
	if ( highlight.kind == OVA_HIGHLIGHT_WEAPON_COMBO ) { kind = "WEAPON COMBO"; unit = "DAMAGE"; }
	if ( highlight.kind == OVA_HIGHLIGHT_MIDAIR_COMBO ) { kind = "MIDAIR COMBO"; unit = "DAMAGE"; }
	if ( highlight.kind == OVA_HIGHLIGHT_MULTIKILL ) { kind = "MULTIKILL"; unit = "FRAGS"; }
	if ( highlight.kind == OVA_HIGHLIGHT_CLUTCH ) { kind = "CLUTCH PLAY"; unit = "FRAGS"; }
	if ( !highlight.metric ) return kind;
	return va( "%s %d %s", kind, highlight.metric, unit );
}

/* Only read the public player label from the selected recording. The
 * current live roster may already have reused the recorded slot. */
static const char *CL_ClipName(int seat) {
    if(seat<0 || seat>=MAX_CLIENTS)return "";
    return Info_ValueForKey(liveReplay.config.stringData+
        liveReplay.config.stringOffsets[CS_PLAYERS+seat],"n");
}
void CL_ArenaReplayPlayer(char *name,int size) {
    OVA_PlainPlayerName(name,size,raceBoard.end?raceBoard.name:
        CL_ClipName((boardReplay?boardReplay:&mainReplay)->highlight.attacker));
}
qboolean CL_LiveReplayPlayer(char *name,int size){
    if(!replay.live || !replay.started || liveReplay.arena || replay.highlightFrag<0)return qfalse;
    Q_strncpyz(name,CL_ClipName(replay.highlight.attacker),size);
    return name[0]!=0;
}

int CL_LiveReplayLayout(int *start) {
    *start=liveReplay.startAt;
    if (!replay.live || !replay.started || liveReplay.arena || replay.highlightFrag<0 ||
        !*start || *start>cl.serverTime) return 1;
    return OVA_HighlightPairWindow(replay.highlight.kind) ||
        replay.highlight.kind==OVA_HIGHLIGHT_MULTIKILL ? 562 : 561;
}

void CL_LiveReplayTitle( void ) {
	const vec4_t panel = { .07f, .07f, .08f, .94f };
	const vec4_t accent = { .64f, .08f, .15f, 1.f };
	const vec4_t edge = { .30f, .24f, .25f, 1.f };
	const qboolean playing = CL_LiveReplayPlaying();
	int x = 428;
	char player[OVA_NAME_PLAIN_CAPACITY];
	int elapsed = OVA_HIGHLIGHT_TITLE_LEAD_MS;

	if ( !replay.live || !replay.started || liveReplay.arena ||
		 (replay.highlightFrag < 0 && replay.highlight.kind != OVA_HIGHLIGHT_ROUND_END) ) return;
    if (playing && cl_replayLayoutDrawn) {
        if (liveReplay.rank) Film_Prompt();
        return;
    }
	if ( !playing ) {
		const int64_t untilStart = (int64_t)liveReplay.startAt - cl.serverTime;
		float remaining;
		if ( !liveReplay.startAt || untilStart > OVA_HIGHLIGHT_TITLE_LEAD_MS || untilStart <= 0 ) return;
		elapsed -= (int)untilStart;
		remaining = 1.f - Com_Clamp( 0.f, 1.f, elapsed / (float)REPLAY_TITLE_SLIDE );
		x += (int)(212 * remaining * remaining);
	}
	SCR_FillRect( x, 20, 196, 22, panel );
	SCR_FillRect( x, 20, 196, 1, edge );
	SCR_FillRect( x, 41, 196, 1, accent );
	if ( liveReplay.rank ) {
		int round = replay.highlightFrag >= 0 ? replay.frags[replay.highlightFrag].round : replay.frame.roundStarted;
		SCR_DrawLabelBox( x+6, 25, 184, qtrue, round > 0 ?
			va( "TOP %d    /    ROUND %d", liveReplay.rank, round ) :
			va( "MATCH HIGHLIGHT    /    #%d", liveReplay.rank ), colorWhite );
		if ( playing ) {
            OVA_PlainPlayerName(player,sizeof(player),CL_ClipName(replay.highlight.attacker));
			SCR_FillRect( x, 42, 196, 20, panel );
			SCR_DrawLabelBox( x+6, 46, 184, qtrue, player, colorWhite );
		}
	} else if ( playing ) SCR_DrawLabelBox( x + 6, 25, 184, qtrue, "MATCH HIGHLIGHT", colorWhite );
    else SCR_DrawLabelBox( x + 6, 25, 184, qtrue, va("MATCH HIGHLIGHT  /  IN %i", (OVA_HIGHLIGHT_TITLE_LEAD_MS-elapsed+999)/1000), colorWhite );

	if (playing && liveReplay.rank) Film_Prompt();
    if ( !playing && elapsed >= REPLAY_TITLE_SLIDE ) {
		const int round = replay.highlightFrag >= 0 ? replay.frags[replay.highlightFrag].round : replay.frame.roundStarted;
		const float alpha = Com_Clamp( 0.f, 1.f, (OVA_HIGHLIGHT_TITLE_LEAD_MS - elapsed) / 280.f );
		const vec4_t ink = { 1.f, 1.f, 1.f, alpha };
		const vec4_t caption = { .05f, .05f, .06f, .82f * alpha };
		const char *letter;
		int width = 0, captionWidth;

        OVA_PlainPlayerName(player,sizeof(player),CL_ClipName(replay.highlight.attacker));
		for ( letter = player; *letter; ) {
			if ( Q_IsColorString( letter ) ) letter += 2;
			else {
				Q_DecodeUTF8( &letter );
				width += 12;
			}
		}
		if (liveReplay.rank) {
            const char *line=va("HIGHLIGHT  /  0%d",liveReplay.rank);
            SCR_FillRect(0,170,640,124,panel);
            SCR_FillRect(0,291,640,3,accent);
            SCR_DrawStringExt(320-8*(int)strlen(line),187,16,line,ink,qtrue,qtrue);
            SCR_DrawStringExt(320-width/2,221,12,player,ink,qtrue,qtrue);
            SCR_DrawLabelBox(0,257,640,qtrue,va("ROUND %d   /   ENTER TO SAVE",round),ink);
            return;
        }
        captionWidth = MAX( width + 32, 154 );
		SCR_FillRect( (640 - captionWidth) / 2, 209, captionWidth, round > 0 ? 44 : 28, caption );
		SCR_DrawStringExt( (640 - width) / 2, 216, 12, player, ink, qtrue, qfalse );
		if ( round > 0 ) {
			const char *label = liveReplay.rank ? va( "#%d    /    ROUND %d", liveReplay.rank, round ) : va( "ROUND %d", round );
			SCR_DrawLabelBox( 10, 235, 620, qtrue, label, ink );
		}
	}
}

void CL_LiveReplayGameState( gameState_t *config ) {
	*config = liveReplay.config;
}

void CL_LiveReplaySnapshotNumber( int *number, int *time ) {
	*number = liveReplay.snap.messageNum;
	*time = liveReplay.snap.serverTime;
}

qboolean CL_LiveReplaySnapshot( int number, snapshot_t *snapshot ) {
	const clSnapshot_t *snap = &liveReplay.snapshots[number & PACKET_MASK];
	if ( number <= 0 || number > liveReplay.snap.messageNum || snap->messageNum != number ||
		 !snap->valid || liveReplay.parsed - snap->parseEntitiesNum >= MAX_PARSE_ENTITIES ) return qfalse;
	CL_CopyCgameSnapshot( snap, liveReplay.entities, snapshot );
	return qtrue;
}

void CL_ReplayUpdateCapture( qboolean recording ) {
	int mode;
	if ( !replayCapture ) return;
	mode = recording ? (replayCaptureHUD->integer ? 1 : 2) : 0;
	if ( replayCapture->integer != mode ) Cvar_SetIntegerValue( replayCapture->name, mode );
}

void CL_ReplayFinishCapture( void ) {
	if ( !replay.finishCapture && !finishLiveCapture ) return;
	replay.finishCapture = qfalse;
	finishLiveCapture = qfalse;
	CL_CloseAVI( qfalse );
	if ( Replay_ExportWorker() ) Cbuf_AddText( "quit\n" );
}

static qboolean Replay_CaptureOverlaySupported( void ) {
	return CL_MP4Recording() && re.BeginCaptureOverlay;
}

qboolean CL_ReplayCaptureOverlay( void ) {
	return replay.started && !replay.controlsHidden && Replay_CaptureOverlaySupported();
}

qboolean CL_ReplayCapturePaused( void ) {
	return replay.started && replay.captureControls && CL_VideoRecording() && !Replay_CaptureOverlaySupported();
}

double CL_ReplayCaptureSecondsLeft( void ) {
	const int end = replay.seriesActive ? replay.seriesEnd : replay.lastTime;
	if ( !replay.started || replay.live || replay.speed <= 0.0f )
		return 0.0;
	/* Allow for the final video interval and audio drained after the last snapshot. */
	return MAX( 0.0, (end - replay.position) / (1000.0 * replay.speed) ) + 1.0;
}

void CL_ReplayCaptureStarted( void ) {
	if ( CL_LiveReplayPlaying() ) {
		liveReplay.recording = qtrue;
		liveReplay.nextCaptureUs = Sys_Microseconds();
	}
	replay.captureControls = qfalse;
	replay.dragging = qfalse;
	replay.captureFeedback[0] = '\0';
}

qboolean CL_LiveReplayCaptureDue( int64_t frameUs ) {
	const int64_t period = 1000000 / MAX( 1, CL_VideoFrameRate() );
	if ( frameUs < liveReplay.nextCaptureUs ) return qfalse;
	liveReplay.nextCaptureUs += period;
	if ( liveReplay.nextCaptureUs <= frameUs ) liveReplay.nextCaptureUs = frameUs + period;
	return qtrue;
}

void CL_ReplayCaptureFeedback( const char *message ) {
	if ( !replay.started ) return;
	Q_strncpyz( replay.captureFeedback, message, sizeof(replay.captureFeedback) );
	replay.captureFeedbackAt = (unsigned)Sys_Milliseconds();
}

void CL_ReplayClose( void ) {
	const int round = replay.live ? liveReplay.round : 0;
	if ( replay.live ) {
		if ( round ) {
			Com_DPrintf( "OVA_ROUND_REPLAY_END round=%i server=%i\n", round, cl.serverTime );
			arenaVisibleAt = arenaSourceAt = 0;
		} else if ( !replay.historicalBoard ) Replay_RememberArena();
		if ( liveReplay.recording && CL_VideoRecording() ) finishLiveCapture = qtrue;
		CL_StopReplayCGame( round != 0 || (liveReplay.rank && podium.remaining) );
		if ( liveReplay.audible ) S_StopAllSounds();
		memset( &liveReplay, 0, sizeof(liveReplay) );
	}
	if ( !replay.live ) {
		Replay_StopHistoricalBoard();
		memset( &arenaHistory, 0, sizeof(arenaHistory) );
	}
	if ( replay.file ) {
		FS_FCloseFile( replay.file );
		if ( !replay.live ) {
			FS_SelectQLStockMaterials( NULL, qfalse );
			FS_SetQLLocalMapActive( qfalse );
		}
	}
	if ( round && replay.path[0] )
		FS_Remove( FS_BuildOSPath( FS_GetHomePath(), DEFAULT_GAME, replay.path ) );
	if ( replay.thirdPerson ) Cvar_Set( "cl_ovaReplayThirdPerson", "0" );
	if ( !replay.historicalBoard ) CL_ReplayUpdateCapture( qfalse );
	free( replay.keys );
	free( replay.frags );
	if ( !replay.historicalBoard ) {
		free( replayAudio.cues );
		memset( &replayAudio, 0, sizeof(replayAudio) );
	}
	memset( &replay, 0, sizeof(replay) );
}

qboolean CL_ReplayConfigCommand( int sequence ) {
	const char *command;
	int index = sequence & (MAX_RELIABLE_COMMANDS - 1);
	if ( sequence <= 0 || replay.commandNumbers[index] != sequence ) {
		Cmd_Clear();
		return qfalse;
	}
	if ( !replay.live ) clc.lastExecutedServerCommand = sequence;
	command = replay.live ? liveReplay.commands[index] : clc.serverCommands[index];
	if ( command[0] ) {
		Cmd_TokenizeString( command );
	} else {
		if ( replay.live ) liveReplay.config = replay.commands[index];
		else cl.gameState = replay.commands[index];
		Cmd_TokenizeString( "ova_replay_config" );
	}
	return qtrue;
}

qboolean CL_ReplayMapMatches( int checksum ) {
	return !CL_ReplayActive() || replay.checksum == checksum;
}

qboolean CL_ReplayCamera( float *pose ) {
	if ( replay.live || !replay.started || !replay.freecam ) return qfalse;
	VectorCopy( replay.cameraOrigin, pose );
	VectorCopy( replay.cameraAngles, pose + 3 );
	return qtrue;
}

int CL_ReplayScoreboard( int time, int *rows ) {
	const replayScore_t *score;
	if ( !replay.started ) return -1;
	score = Replay_ScoreForTime( time );
	if ( !score ) return 0;
	memcpy( rows, score->rows, score->count * sizeof(score->rows[0]) );
	return score->count;
}

static void Replay_QueueSeek( int64_t time ) {
	replay.seekTime = (int)MAX( replay.firstTime, MIN( replay.lastTime, time ) );
	replay.seekPending = qtrue;
}

static void Replay_RequestSeek( int64_t time ) {
	replay.seriesActive = replay.curatedClip = qfalse;
	replay.lastFrag = -1;
	Replay_QueueSeek( time );
}

static int Replay_FirstFragAtOrAfter( int time ) {
	int lower = 0, upper = replay.fragCount;
	while ( lower < upper ) {
		const int mid = lower + (upper - lower) / 2;
		if ( replay.frags[mid].time < time ) lower = mid + 1;
		else upper = mid;
	}
	return lower;
}

static void Replay_JumpToFrag( int index ) {
	if ( index < 0 || index >= replay.fragCount ) {
		Com_Printf( "%s\n", replay.fragCount ? "No further recorded frag in this direction." : "No recorded frags available." );
		return;
	}
	Replay_RequestSeek( replay.frags[index].time - replayPreFrag->integer * 1000 );
	replay.lastFrag = index;
	Com_DPrintf( "OVA_REPLAY_FRAG: %i/%i at %ims\n", index + 1, replay.fragCount,
		replay.frags[index].time - replay.firstTime );
}

static qboolean Replay_HasHighlight( void ) {
	return replay.highlight.kind && replay.highlightFrag >= 0;
}

#include "cl_replay_arena.inc"

static qboolean Replay_StartHighlight( const ovaHighlight_t *clip, int frag ) {
	int start = clip->start, end = clip->end;
	if ( frag < 0 ) return qfalse;
	if ( (!(replay.live && liveReplay.arena) &&
		 !Replay_FitAudioCut( clip->attacker, replay.speed, &start, &end, OVA_HIGHLIGHT_MAX_MSEC )) ||
		 start < replay.frags[frag].occupantSince || end > replay.frags[frag].occupantUntil ) {
		/* Optional speech must not trim the action or cross a player change. */
		start = clip->start;
		end = clip->end;
		if ( start < replay.frags[frag].occupantSince || end > replay.frags[frag].occupantUntil ) return qfalse;
	}
	replay.player = clip->attacker;
	replay.freecam = replay.thirdPerson = replay.paused = qfalse;
	if ( !replay.live ) Cvar_Set( "cl_ovaReplayThirdPerson", "0" );
	replay.seriesActive = replay.curatedClip = qtrue;
	replay.curatedElapsed = 0;
	replay.seriesEnd = end;
	replay.seriesNext = replay.fragCount;
	replay.lastFrag = -1;
	if ( !replay.live || (int)replay.position != start ) Replay_QueueSeek( start );
	Com_DPrintf( "OVA_REPLAY_HIGHLIGHT: kind=%i score=%i player=%i duration=%i wall=%i\n",
		clip->kind, clip->score, clip->attacker, end - start, (int)ceil((end-start) / (double)replay.speed) );
	return qtrue;
}

static qboolean Replay_PlayHighlight( void ) {
	int i;
	if ( !Replay_HasHighlight() ) {
		Com_Printf( "No verified highlight clip in this replay.\n" );
		return qfalse;
	}
	if ( Replay_StartHighlight( &replay.highlight, replay.highlightFrag ) ) return qtrue;
	if ( !replay.live ) {
		for ( i = 0; i < replay.alternateCount; ++i ) {
			const ovaHighlight_t *alternate = &replay.alternateHighlights[i];
			if ( Replay_StartHighlight( alternate, Replay_ResolveHighlightFrag( alternate ) ) ) return qtrue;
		}
	}
	Com_Printf( "This highlight does not fit ten seconds with its complete recorded announcements.\n" );
	return qfalse;
}

static void Replay_StepFrag( int direction ) {
	const int time = (int)replay.position;
	const int index = Replay_FirstFragAtOrAfter( time + (direction > 0) );
	if ( replay.lastFrag >= 0 &&
	    (replay.seekPending || time <= replay.frags[replay.lastFrag].time + replayPostFrag->integer * 1000) ) {
		Replay_JumpToFrag( replay.lastFrag + direction );
	} else {
		Replay_JumpToFrag( index - (direction < 0) );
	}
}

static qboolean Replay_NextSeriesClip( void ) {
	int i, start = -1, end = 0, first = -1, clips = 0;
	const int pre = replayPreFrag->integer * 1000;
	const int post = replayPostFrag->integer * 1000;
	for ( i = replay.seriesNext; i < replay.fragCount; ++i ) {
		const replayFrag_t *frag = &replay.frags[i];
		const int startOfFrag = MAX( frag->occupantSince, frag->time - pre );
		if ( frag->attacker != replay.seriesPlayer || frag->occupantSince != replay.seriesOccupant ) continue;
		if ( start >= 0 && startOfFrag > end ) break;
		if ( start < 0 ) {
			start = startOfFrag;
			first = i;
		}
		end = MIN( frag->occupantUntil, frag->time + post );
		++clips;
	}
	if ( start < 0 ) return qfalse;
	/* Keep the user's lead/post bounds and all merged frags. The curated cut
	 * can tighten a standalone interval without altering its grouping. */
	if ( clips == 1 && Replay_HasHighlight() && first == replay.highlightFrag &&
		 replay.highlight.start >= start && replay.highlight.end <= end ) {
		start = replay.highlight.start;
		end = replay.highlight.end;
	} else if ( clips == 1 ) {
		int j;
		for ( j = 0; j < replay.alternateCount; ++j ) {
			const ovaHighlight_t *cut = &replay.alternateHighlights[j];
			if ( cut->attacker != replay.seriesPlayer || cut->start < start || cut->end > end ||
				 Replay_ResolveHighlightFrag( cut ) != first ) continue;
			start = cut->start;
			end = cut->end;
			break;
		}
	}
	while ( qtrue ) {
		int audioStart = start, audioEnd = end;
		if ( Replay_FitAudioCut( replay.seriesPlayer, replay.speed, &audioStart, &audioEnd, 0 ) &&
			 audioStart >= replay.seriesOccupant && audioEnd <= replay.frags[first].occupantUntil ) {
			start = audioStart;
			end = audioEnd;
		}
		/* Audio may extend a cut into the next fragment. Include that
		 * fragment here so the shared content only plays once. */
		if ( i >= replay.fragCount || replay.frags[i].time - pre > end ) break;
		end = MAX( end, MIN( replay.frags[i].occupantUntil, replay.frags[i].time + post ) );
		do {
			++i;
		} while ( i < replay.fragCount && (replay.frags[i].attacker != replay.seriesPlayer ||
				 replay.frags[i].occupantSince != replay.seriesOccupant) );
	}
	replay.seriesNext = i;
	replay.seriesEnd = end;
	replay.lastFrag = -1;
	Replay_QueueSeek( start );
	Com_DPrintf( "OVA_REPLAY_FRAG_SERIES: player=%i from=%i to=%i\n",
		replay.seriesPlayer, start - replay.firstTime, end - replay.firstTime );
	return qtrue;
}

static void Replay_ToggleFragSeries( void ) {
	int i;
	const int time = (int)replay.position;
	if ( replay.seriesActive ) {
		replay.seriesActive = replay.curatedClip = qfalse;
		return;
	}
	for ( i = Replay_FirstFragAtOrAfter( time ); i < replay.fragCount; ++i ) {
		const replayFrag_t *frag = &replay.frags[i];
		if ( frag->attacker != replay.player || frag->occupantSince > time ) continue;
		replay.seriesPlayer = replay.player;
		replay.seriesOccupant = frag->occupantSince;
		replay.seriesNext = i;
		replay.seriesActive = Replay_NextSeriesClip();
		replay.paused = qfalse;
		return;
	}
	Com_Printf( "No more recorded frags from the current player.\n" );
}

static void Replay_Jump( int msec ) {
	const int time = replay.seekPending ? replay.seekTime : (int)replay.position;
	Replay_RequestSeek( (int64_t)time + msec );
}

static void Replay_RefreshView( void ) {
	/* View changes share the decoder reset with an already queued seek. */
	if ( !replay.seekPending ) Replay_QueueSeek( (int)replay.position );
}

void CL_ReplayVideoRestart( void ) {
	if ( replay.started ) Replay_RefreshView();
}

static void Replay_ToggleCamera( qboolean lookOnly ) {
	qboolean wasFree = replay.freecam;
	replay.freecam = !wasFree || replay.freeLook != lookOnly;
	replay.freeLook = replay.freecam && lookOnly;
	replay.controlsHidden = replay.freecam;
	replay.cursor = !replay.freecam;
	replay.dragging = qfalse;
	if ( replay.freecam ) CL_ResetMouseDeltas();
	if ( replay.freecam && !wasFree ) {
		int index = Replay_SnapshotIndexForTime( (int)replay.position );
		const playerState_t *ps = index >= 0 ? &cl.snapshots[index].ps : &cl.snap.ps;
		VectorCopy( ps->origin, replay.cameraOrigin );
		replay.cameraOrigin[2] += ps->viewheight;
		VectorCopy( ps->viewangles, cl.viewangles );
		VectorCopy( cl.viewangles, replay.cameraAngles );
	}
	Replay_RefreshView();
	Com_DPrintf( "OVA_REPLAY_CAMERA: %s\n", replay.freecam ? (replay.freeLook ? "look" : "free") : "follow" );
}

static void Replay_CyclePlayer( int direction ) {
	/* The decoder can already hold the next snapshot for interpolation. */
	const replayScore_t *view = Replay_ScoreForTime( (int)replay.position );
	int player;
	if ( !view ) return;
	player = Replay_ChoosePlayer( replay.player, direction, view );
	if ( player < 0 ) return;
	replay.seriesActive = replay.curatedClip = qfalse;
	replay.player = player;
	replay.freecam = qfalse;
	Replay_RefreshView();
}

static qboolean Replay_Seconds( const char *s, int *msec ) {
	int seconds = 0, digits = 0, fraction = 0;
	if ( !*s ) return qfalse;
	while ( *s >= '0' && *s <= '9' ) {
		if ( seconds > 200000 ) return qfalse;
		seconds = seconds * 10 + *s++ - '0';
	}
	if ( *s == '.' ) {
		++s;
		while ( *s >= '0' && *s <= '9' && digits < 3 ) {
			fraction = fraction * 10 + *s++ - '0';
			++digits;
		}
	}
	if ( *s ) return qfalse;
	while ( digits++ < 3 ) fraction *= 10;
	*msec = seconds * 1000 + fraction;
	return qtrue;
}

static void Replay_TogglePause( void ) {
	if ( replay.finished ) {
		/* Playback at the end is restarted through the normal decoder seek.
		 * A recording must finish draining before starting another pass. */
		if ( CL_VideoRecording() ) return;
		replay.paused = qfalse;
		if ( !replay.seekPending ) Replay_RequestSeek( replay.firstTime );
		return;
	}
	replay.paused = !replay.paused;
	/* Resume from the visible position, even if decoding was behind. */
	replay.targetPosition = replay.position;
}

static void Replay_AdjustSpeed( int direction ) {
	static const float speeds[] = { 0.10f, 0.25f, 0.50f, 0.75f, 1.0f };
	int i;

	if ( replay.curatedClip ) return;
	if ( direction > 0 ) {
		for ( i = 0; i < ARRAY_LEN( speeds ) - 1 && speeds[i] <= replay.speed; ++i ) {}
	} else {
		for ( i = ARRAY_LEN( speeds ) - 1; i > 0 && speeds[i] >= replay.speed; --i ) {}
	}
	replay.speed = speeds[i];
	Com_DPrintf( "OVA_REPLAY_SPEED: %.2f\n", replay.speed );
}

static void Replay_ToggleThirdPerson( void ) {
	replay.thirdPerson = !replay.thirdPerson || replay.freecam;
	Cvar_SetIntegerValue( "cl_ovaReplayThirdPerson", replay.thirdPerson );
	if ( replay.freecam ) {
		replay.freecam = qfalse;
		Replay_RefreshView();
	}
}

static void Replay_ToggleControls( void ) {
	if ( CL_VideoRecording() && !Replay_CaptureOverlaySupported() ) {
		replay.captureControls = !replay.captureControls;
		replay.controlsHidden = qfalse;
		replay.cursor = replay.captureControls;
	} else {
		replay.controlsHidden = !replay.controlsHidden;
		replay.cursor = !replay.controlsHidden;
	}
	replay.dragging = qfalse;
	CL_ResetMouseDeltas();
	replay.cursorX = REPLAY_BAR_X + REPLAY_BAR_W * 0.5f;
	replay.cursorY = REPLAY_BAR_Y + REPLAY_BAR_H / 2;
}

// A packet demo has no multi-player frame index. Keep its controls
// separate from .ovareplay seeking, follow cameras and live highlights.
static qboolean Demo_Active( void ) {
	return cls.state == CA_ACTIVE && clc.demoplaying && clc.demofile &&
		!com_timedemo->integer && !replay.file;
}

static void Demo_ToggleMenu( void ) {
	clc.demoMenuHidden = !clc.demoMenuHidden;
	CL_ResetMouseDeltas();
}

static void CL_ReplayCommand_f( void ) {
	const char *action = Cmd_Argv( 1 );
	const char *arg = Cmd_Argv( 2 );
	int value;

	if ( Demo_Active() ) {
		if ( !Q_stricmp( action, "menu" ) ) Demo_ToggleMenu();
		else if ( !Q_stricmp( action, "pause" ) ) clc.demoMenuPaused = !clc.demoMenuPaused;
		else if ( !Q_stricmp( action, "speed" ) && *arg && atof(arg) >= .25 && atof(arg) <= 4 )
			clc.demoRateQuarters = (int)(atof(arg)*4 + .5);
		else if ( !Q_stricmp( action, "status" ) )
			Com_Printf( "Demo controls visible=%i paused=%i speed=%gx\n", !clc.demoMenuHidden,
				clc.demoMenuPaused, clc.demoRateQuarters * .25 );
		else Com_Printf( "Demo controls  replay menu [M / F10]   pause [F6]   speed 0.25-4 [Up/Down]   status\n" );
		return;
	}
	if ( !Q_stricmp( action, "live" ) && Cvar_VariableIntegerValue( "developer" ) ) {
		if ( !Replay_Path( arg, qfalse ) || strlen( arg ) >= MAX_QPATH - 20 ||
			 !CL_LiveReplayStart( va( "replays/%s.ovareplay", arg ), 0, 0 ) )
			Com_Printf( "Live replay requires a compact highlight from the current map during intermission.\n" );
		return;
	}
	if ( replay.live ) return;
	if ( Cmd_Argc() < 2 || !Q_stricmp( action, "help" ) ) {
		Com_Printf( "replay <file> | pause | seek <seconds> | follow <slot> | next | prev | freecam | freelook | thirdperson | speed <0.10-4> | prevfrag | nextfrag | frag <index> | fragseries | highlight [1-3] | menu | status\n" );
		return;
	}
	if ( replay.started ) {
		if ( !Q_stricmp( action, "menu" ) ) {
			Replay_ToggleControls();
			return;
		}
		if ( !Q_stricmp( action, "status" ) ) {
			const replayScore_t *score = Replay_ScoreForTime( (int)replay.position );
			Com_Printf( "Replay status: time=%i client=%i freecam=%i paused=%i end=%i speed=%g camera=%.2f,%.2f,%.2f players=%i round=%i roundStarted=%i shots=%i hits=%i frags=%i series=%i\n",
				(int)replay.position - replay.firstTime, replay.player, replay.freecam, replay.paused, replay.finished,
				replay.speed, replay.cameraOrigin[0], replay.cameraOrigin[1], replay.cameraOrigin[2], score ? score->count : 0,
				score ? score->round : 0, score ? score->roundStarted : 0, score ? score->shots : 0, score ? score->hits : 0,
				replay.fragCount, replay.seriesActive );
			Com_Printf( "Replay controls: visible=%i cursor=%i x=%.1f y=%.1f recording=%i\n",
				!replay.controlsHidden, replay.cursor, replay.cursorX, replay.cursorY, CL_VideoRecording() );
			return;
		}
		if ( !Q_stricmp( action, "nextfrag" ) || !Q_stricmp( action, "prevfrag" ) ) {
			Replay_StepFrag( !Q_stricmp( action, "nextfrag" ) ? 1 : -1 );
			return;
		}
		if ( !Q_stricmp( action, "frag" ) && *arg && strspn( arg, "0123456789" ) == strlen(arg) && strlen(arg) <= 6 ) {
			Replay_JumpToFrag( atoi( arg ) - 1 );
			return;
		}
		if ( !Q_stricmp( action, "highlight" ) ) {
			if ( !*arg ) Replay_PlayHighlight();
			else if ( strlen(arg) == 1 && arg[0] >= '1' && arg[0] - '1' < replay.alternateCount ) {
				const ovaHighlight_t *cut = &replay.alternateHighlights[arg[0] - '1'];
				if ( !Replay_StartHighlight( cut, Replay_ResolveHighlightFrag( cut ) ) )
					Com_Printf( "The recorded candidate cannot be played completely at this speed.\n" );
			} else Com_Printf( "This replay contains %i alternate highlight candidates.\n", replay.alternateCount );
			return;
		}
		if ( !Q_stricmp( action, "fragseries" ) ) {
			Replay_ToggleFragSeries();
			return;
		}
		if ( !Q_stricmp( action, "pause" ) ) {
			Replay_TogglePause();
			Com_DPrintf( "OVA_REPLAY_PAUSE: %i time=%i\n", replay.paused, (int)replay.position - replay.firstTime );
			return;
		}
		if ( !Q_stricmp( action, "seek" ) && Replay_Seconds( arg, &value ) ) {
			Replay_RequestSeek( replay.firstTime + MIN( replay.lastTime - replay.firstTime, value ) );
			return;
		}
		if ( !Q_stricmp( action, "follow" ) && *arg && strlen(arg) <= 2 && strspn( arg, "0123456789" ) == strlen(arg) ) {
			const replayScore_t *view = Replay_ScoreForTime( (int)replay.position );
			value = atoi( arg );
			if ( view && value < MAX_CLIENTS && Replay_SlotState( view, value ) != REPLAY_SLOT_EMPTY ) {
				replay.seriesActive = replay.curatedClip = qfalse;
				replay.player = value;
				replay.freecam = qfalse;
				Replay_RefreshView();
			}
			return;
		}
		if ( !Q_stricmp( action, "freecam" ) || !Q_stricmp( action, "freelook" ) ) {
			Replay_ToggleCamera( !Q_stricmp( action, "freelook" ) );
			return;
		}
		if ( !Q_stricmp( action, "thirdperson" ) ) { Replay_ToggleThirdPerson(); return; }
		if ( !Q_stricmp( action, "next" ) ) { Replay_CyclePlayer( 1 ); return; }
		if ( !Q_stricmp( action, "prev" ) ) { Replay_CyclePlayer( -1 ); return; }
		if ( !Q_stricmp( action, "speed" ) && Replay_Seconds( arg, &value ) && value >= 100 && value <= 4000 ) {
			if ( replay.curatedClip ) return;
			replay.speed = value / 1000.0f;
			Com_DPrintf( "OVA_REPLAY_SPEED: %.2f\n", replay.speed );
			return;
		}
	}

	if ( Cmd_Argc() == 2 ) {
		char name[MAX_QPATH], path[MAX_QPATH];
		size_t n = strlen( action );

		if ( CL_DeferForQLPreparation() ) return;
		if ( n >= sizeof(name) ) {
			Com_Printf( "Replay name is too long\n" );
			return;
		}
		Q_strncpyz( name, action, sizeof(name) );
		if ( COM_CompareExtension( name, ".ovareplay" ) ) name[n - strlen(".ovareplay")] = '\0';
		if ( strlen(name) > sizeof(path) - sizeof("replays/.ovareplay") ) {
			Com_Printf( "Replay name is too long\n" );
			return;
		}
		if ( Replay_Path( name, qfalse ) ) {
			fileHandle_t handle = FS_INVALID_HANDLE;
			Com_sprintf( path, sizeof(path), "replays/%s.ovareplay", name );
			if ( FS_Home_FOpenFileRead( path, &handle ) < 0 ) {
				Com_Printf( "Replay file not found in the current profile: %s\n", path );
				return;
			}
			FS_FCloseFile( handle );
			CL_Disconnect( qtrue );
			Cvar_Set( "sv_killserver", "2" );
			SV_Frame( 0 );
			replay.length = FS_Home_FOpenFileRead( path, &replay.file );
			if ( !replay.file || !Replay_ReadMetadata() ) {
				Replay_Failed( "invalid or unfinished replay" );
				return;
			}
			if ( FS_FOpenFileRead( va( "maps/%s.bsp", replay.map ), NULL, qfalse ) < 0 &&
			     !FS_QLLocalMapAvailable( replay.map ) ) {
				Replay_Failed( va( "map %s is missing. Install the required map and its assets before playing this replay.", replay.map ) );
				return;
			}
			replay.speed = 1.0f;
			replay.player = -1;
			Replay_LoadArenaHistory( path );
			Q_strncpyz( replay.name, name, sizeof(replay.name) );
			clc.demoplaying = qtrue;
			Q_strncpyz( clc.demoName, name, sizeof(clc.demoName) );
			Q_strncpyz( cls.servername, name, sizeof(cls.servername) );
			Con_Close();
			return;
		}
	}
	Com_Printf( "Invalid replay action. Use replay help.\n" );
}

void CL_ReplayInit( void ) {
	Cmd_AddCommand( "replay", CL_ReplayCommand_f );
	Cvar_Get( "cl_ovaReplayThirdPerson", "0", CVAR_ROM | CVAR_PROTECTED );
	Cvar_CheckRange( Cvar_Get( "cl_ovaReplayDistance", "80", CVAR_ARCHIVE_ND ), "40", "240", CV_INTEGER );
	replayAnnouncer = Cvar_Get( "cl_ovaReplayAnnouncer", "1", CVAR_ARCHIVE_ND );
	replayHUD = Cvar_Get( "cl_ovaReplayHUD", "1", CVAR_ARCHIVE_ND );
	replayCaptureHUD = Cvar_Get( "cl_ovaReplayCaptureHUD", "1", CVAR_ARCHIVE_ND );
	Cvar_CheckRange( replayAnnouncer, "0", "1", CV_INTEGER );
	Cvar_CheckRange( replayHUD, "0", "1", CV_INTEGER );
	Cvar_CheckRange( replayCaptureHUD, "0", "1", CV_INTEGER );
	replayCapture = Cvar_Get( "cl_ovaReplayCapture", "0", CVAR_ROM | CVAR_PROTECTED );
	replayPreFrag = Cvar_Get( "cl_ovaReplayPreFrag", "5", CVAR_ARCHIVE_ND );
	replayPostFrag = Cvar_Get( "cl_ovaReplayPostFrag", "3", CVAR_ARCHIVE_ND );
	Cvar_CheckRange( replayPreFrag, "0", "30", CV_INTEGER );
	Cvar_CheckRange( replayPostFrag, "0", "30", CV_INTEGER );
}

typedef struct {
	int x, y, width;
	const char *labels[2];
} replayButton_t;

static const replayButton_t replayButtons[] = {
	{ 78, 58, 111, { "Pause [F6]", "Play [F6]" } },
	{ 199, 58, 111, { "Prev player [F7]", NULL } },
	{ 320, 58, 111, { "Next player [F8]", NULL } },
	{ 441, 58, 111, { "Third person [F5]", "First person [F5]" } },
	{ 78, 75, 111, { "Free look", "Follow player" } },
	{ 199, 75, 111, { "Free flight [F9]", "Follow [F9]" } },
	{ 320, 75, 111, { "Slower [Down]", NULL } },
	{ 441, 75, 111, { "Faster [Up]", NULL } },
	{ 78, 92, 111, { "Announcer: Off", "Announcer: On" } },
	{ 199, 92, 111, { "Capture HUD: Off", "Capture HUD: On" } },
	{ 320, 92, 111, { "Start MP4 [F11]", "Stop MP4 [F11]" } },
	{ 441, 92, 111, { "Hide menu [M]", "Resume [M]" } },
	{ 78, 109, 111, { "Previous frag", NULL } },
	{ 199, 109, 111, { "Next frag", NULL } },
	{ 320, 109, 111, { "Start frag series", "Stop frag series" } },
	{ 78, 126, 111, { "-", NULL } },
	{ 199, 126, 111, { "+", NULL } },
	{ 320, 126, 111, { "-", NULL } },
	{ 441, 126, 111, { "+", NULL } },
	{ 441, 109, 111, { "Replay HUD: Off", "Replay HUD: On" } },
	{ 78, 143, 111, { "Match highlight", NULL } }
};
#define REPLAY_HIGHLIGHT_BUTTON (ARRAY_LEN( replayButtons ) - 1)

static qboolean Replay_ButtonHovered( const replayButton_t *button ) {
	return replay.cursor && replay.cursorX >= button->x && replay.cursorX < button->x + button->width &&
		replay.cursorY >= button->y && replay.cursorY < button->y + REPLAY_BUTTON_HEIGHT;
}

static void Replay_ClickButton( int button ) {
	switch ( button ) {
	case 0: Replay_TogglePause(); break;
	case 1: Replay_CyclePlayer( -1 ); break;
	case 2: Replay_CyclePlayer( 1 ); break;
	case 3: Replay_ToggleThirdPerson(); break;
	case 4: Replay_ToggleCamera( qtrue ); break;
	case 5: Replay_ToggleCamera( qfalse ); break;
	case 6: Replay_AdjustSpeed( -1 ); break;
	case 7: Replay_AdjustSpeed( 1 ); break;
	case 8: Cvar_SetIntegerValue( replayAnnouncer->name, !replayAnnouncer->integer ); break;
	case 9: Cvar_SetIntegerValue( replayCaptureHUD->name, !replayCaptureHUD->integer ); break;
	case 10: Cbuf_AddText( CL_VideoRecording() ? "stopvideo\n" : "video-mp4\n" ); break;
	case 11:
		replay.captureControls = qfalse;
		replay.controlsHidden = !CL_VideoRecording() || Replay_CaptureOverlaySupported();
		replay.cursor = qfalse;
		break;
	case 12: Replay_StepFrag( -1 ); break;
	case 13: Replay_StepFrag( 1 ); break;
	case 14: Replay_ToggleFragSeries(); break;
	case 15: Cvar_SetIntegerValue( replayPreFrag->name, replayPreFrag->integer - 1 ); break;
	case 16: Cvar_SetIntegerValue( replayPreFrag->name, replayPreFrag->integer + 1 ); break;
	case 17: Cvar_SetIntegerValue( replayPostFrag->name, replayPostFrag->integer - 1 ); break;
	case 18: Cvar_SetIntegerValue( replayPostFrag->name, replayPostFrag->integer + 1 ); break;
	case 19: Cvar_SetIntegerValue( replayHUD->name, !replayHUD->integer ); break;
	case REPLAY_HIGHLIGHT_BUTTON: Replay_PlayHighlight(); break;
	}
}

static const replayButton_t demoButtons[] = {
	{ 78, 25, 91, { "Pause [F6]", "Play [F6]" } },
	{ 175, 25, 84, { "Slower", NULL } },
	{ 265, 25, 84, { "Faster", NULL } },
	{ 355, 25, 100, { "Start MP4 [F11]", NULL } },
	{ 461, 25, 101, { "Hide [M]", NULL } }
};

static qboolean Demo_Hover( const replayButton_t *b ) {
	return clc.demoCursorX >= b->x && clc.demoCursorX < b->x + b->width &&
		clc.demoCursorY >= b->y && clc.demoCursorY < b->y + REPLAY_BUTTON_HEIGHT;
}

static qboolean Demo_Key( int key, qboolean repeated ) {
	static const int demoKeys[] = { K_F6, K_DOWNARROW, K_UPARROW, K_F11, 'm' };
	int i;
	if ( Key_GetCatcher() ) return qfalse;
	if ( key == K_MOUSE1 && !clc.demoMenuHidden && !CL_VideoRecording() ) {
		for ( i = 0; i < ARRAY_LEN(demoButtons); i++ )
			if ( Demo_Hover( &demoButtons[i] ) ) { key = demoKeys[i]; break; }
		if ( key == K_MOUSE1 ) return qtrue;
	}
	switch ( key ) {
	case K_ESCAPE: if ( clc.demoMenuHidden || CL_VideoRecording() ) return qfalse;
		// fall through
	case 'm': case K_F10: if ( !repeated ) Demo_ToggleMenu(); break;
	case K_F6: if ( !repeated ) clc.demoMenuPaused = !clc.demoMenuPaused; break;
	case K_UPARROW: if ( !repeated && clc.demoRateQuarters < 16 ) clc.demoRateQuarters++; break;
	case K_DOWNARROW: if ( !repeated && clc.demoRateQuarters > 1 ) clc.demoRateQuarters--; break;
	case K_F11: if ( !repeated ) Cbuf_AddText( CL_VideoRecording() ? "stopvideo\n" : "video-mp4\n" ); break;
	default: return qfalse;
	}
	return qtrue;
}

qboolean CL_ReplayKey( int key, qboolean repeated ) {
	if ( Demo_Active() ) return Demo_Key( key, repeated );
	if ( Film_Key( key, repeated ) ) return qtrue;
	if ( replay.live || !replay.started || Key_GetCatcher() ) return qfalse;
	switch ( key ) {
	case K_F5: if ( !repeated ) Replay_ToggleThirdPerson(); return qtrue;
	case K_UPARROW: if ( !repeated ) Replay_AdjustSpeed( 1 ); return qtrue;
	case K_DOWNARROW: if ( !repeated ) Replay_AdjustSpeed( -1 ); return qtrue;
	case K_MWHEELUP:
	case K_MWHEELDOWN:
		if ( !replay.thirdPerson || replay.freecam ) return qfalse;
		Cvar_SetIntegerValue( "cl_ovaReplayDistance",
			Cvar_VariableIntegerValue( "cl_ovaReplayDistance" ) + (key == K_MWHEELUP ? -10 : 10) );
		return qtrue;
	case K_F6: if ( !repeated ) Replay_TogglePause(); return qtrue;
	case K_F7: if ( !repeated ) Replay_CyclePlayer( -1 ); return qtrue;
	case K_F8: if ( !repeated ) Replay_CyclePlayer( 1 ); return qtrue;
	case K_F9: if ( !repeated ) Replay_ToggleCamera( qfalse ); return qtrue;
	case K_F11:
		/* Replay controls take precedence over ordinary game binds here. */
		if ( !repeated ) Cbuf_AddText( CL_VideoRecording() ? "stopvideo\n" : "video-mp4\n" );
		return qtrue;
	case 'm':
	case K_F10:
		if ( !repeated ) Replay_ToggleControls();
		return qtrue;
	case K_PGUP: Replay_Jump( 10000 ); return qtrue;
	case K_PGDN: Replay_Jump( -10000 ); return qtrue;
	case K_HOME: Replay_RequestSeek( replay.firstTime ); return qtrue;
	case K_END: Replay_RequestSeek( replay.lastTime ); return qtrue;
	case K_ESCAPE:
		if ( !replay.cursor ) return qfalse;
		replay.captureControls = qfalse;
		replay.cursor = replay.dragging = qfalse;
		replay.controlsHidden = qtrue;
		return qtrue;
	case K_MOUSE2:
		if ( !replay.cursor ) return qfalse;
		if ( !repeated && !CL_VideoRecording() && replay.cursorX >= REPLAY_BAR_X &&
			replay.cursorX <= REPLAY_BAR_X + REPLAY_BAR_W && replay.cursorY >= REPLAY_BAR_Y - 4 &&
			replay.cursorY <= REPLAY_BAR_Y + REPLAY_BAR_H + 4 && replay.fragCount ) {
			const int time = replay.firstTime + (int)((replay.lastTime - replay.firstTime) *
				((double)replay.cursorX - REPLAY_BAR_X) / REPLAY_BAR_W);
			int index = Replay_FirstFragAtOrAfter( time );
			if ( index > 0 && (index == replay.fragCount ||
			    time - replay.frags[index - 1].time < replay.frags[index].time - time) ) --index;
			Replay_JumpToFrag( index );
		}
		return qtrue;
	case K_MOUSE1:
		if ( !replay.cursor ) return qfalse;
		if ( !repeated && (!CL_VideoRecording() || replay.captureControls || Replay_CaptureOverlaySupported()) ) {
			int i;
			if ( !CL_VideoRecording() && replay.cursorX >= REPLAY_BAR_X && replay.cursorX <= REPLAY_BAR_X + REPLAY_BAR_W &&
				replay.cursorY >= REPLAY_BAR_Y - 4 && replay.cursorY <= REPLAY_BAR_Y + REPLAY_BAR_H + 4 ) {
				replay.dragging = qtrue;
				return qtrue;
			}
			for ( i = 0; i < ARRAY_LEN( replayButtons ); ++i ) {
				const replayButton_t *button = &replayButtons[i];
				if ( CL_VideoRecording() && i != 10 && i != 11 ) continue;
				if ( i == REPLAY_HIGHLIGHT_BUTTON && !Replay_HasHighlight() ) continue;
				if ( Replay_ButtonHovered( button ) ) {
					Replay_ClickButton( i );
					break;
				}
			}
		}
		return qtrue;
	default:
		return qfalse;
	}
}

qboolean CL_ReplayMouse( int dx, int dy ) {
	if (!clc.demoplaying && !liveReplay.confirm && !film.open && !replay.cursor) return qfalse;
	if ( Demo_Active() && !clc.demoMenuHidden && !CL_VideoRecording() ) {
		clc.demoCursorX = Com_Clamp( 0, 639, clc.demoCursorX + dx * 640.f / MAX(1,cls.glconfig.vidWidth) );
		clc.demoCursorY = Com_Clamp( 0, 479, clc.demoCursorY + dy * 480.f / MAX(1,cls.glconfig.vidHeight) );
		return qtrue;
	}
	if (liveReplay.confirm && liveReplay.rank) {
        liveReplay.choiceX=Com_Clamp(0,639,liveReplay.choiceX+dx*640.f/MAX(1,cls.glconfig.vidWidth));
        liveReplay.choiceY=Com_Clamp(0,479,liveReplay.choiceY+dy*480.f/MAX(1,cls.glconfig.vidHeight));
        { int hit=Film_ChoiceHit(); if (hit>=0) liveReplay.decline=hit!=0; }
        return qtrue;
    }
    if ( CL_HighlightDialog() ) {
        film.x = Com_Clamp( 0, 639, film.x + dx * 640.0f / MAX(1,cls.glconfig.vidWidth) );
		film.y = Com_Clamp( 0, 479, film.y + dy * 480.0f / MAX(1,cls.glconfig.vidHeight) );
		return qtrue;
	}
	if ( replay.live || !replay.started || !replay.cursor ) return qfalse;
	replay.cursorX = Com_Clamp( 0.0f, 639.0f, replay.cursorX + dx * 640.0f / MAX(1, cls.glconfig.vidWidth) );
	replay.cursorY = Com_Clamp( 0.0f, 479.0f, replay.cursorY + dy * 480.0f / MAX(1, cls.glconfig.vidHeight) );
	return qtrue;
}

void CL_ReplayDraw( void ) {
	static const vec4_t panel = { .035f, .035f, .045f, .94f };
	static const vec4_t track = { .21f, .21f, .23f, 1.0f };
	static const vec4_t buttonFace = { .21f, .21f, .23f, 1.0f };
	static const vec4_t buttonHover = { .54f, .094f, .192f, 1.0f };
	static const vec4_t buttonShine = { 1.0f, 1.0f, 1.0f, .17f };
	static const vec4_t buttonShade = { 0.0f, 0.0f, 0.0f, .45f };
	static const vec4_t buttonDisabled = { .56f, .56f, .60f, 1.0f };
	static const vec4_t progress = { .77f, .10f, .20f, 1.0f };
	static const vec4_t marker = { .94f, .64f, .26f, 1.0f };
	const replayScore_t *score;
	int current, total, i;
	float fraction;
	char line[96];
	char view[32];
	qhandle_t buttonShader;
	if ( Demo_Active() ) {
		qhandle_t cursor;
		if ( clc.demoMenuHidden || CL_VideoRecording() || Key_GetCatcher() ) return;
		SCR_FillRect( 68, 5, 504, 42, panel );
		SCR_FillRect( 68, 5, 504, 1, progress );
		Com_sprintf( line, sizeof(line), "DEMO    %s    %gx     Up / Down  Speed     M / F10  Menu     F11  Start / stop MP4",
			clc.demoMenuPaused ? "Paused" : "Playing", clc.demoRateQuarters * .25 );
		SCR_DrawLabelBox( 78, 10, 484, qtrue, line, colorWhite );
		buttonShader = re.RegisterShaderNoMip( "gfx/openvamparena/ui/final/selection" );
		for ( i = 0; i < ARRAY_LEN(demoButtons); i++ ) {
			const replayButton_t *b = &demoButtons[i];
			float x = b->x, y = b->y, w = b->width, h = REPLAY_BUTTON_HEIGHT;
			SCR_AdjustFrom640( &x, &y, &w, &h );
			re.SetColor( Demo_Hover(b) ? buttonHover : buttonFace );
			re.DrawStretchPic( x, y, w, h, .5f, 0, 1, 1, buttonShader ? buttonShader : cls.whiteShader );
			re.SetColor( NULL );
			SCR_FillRect( b->x + 1, b->y, b->width - 12, 1, buttonShine );
			SCR_FillRect( b->x + 1, b->y + REPLAY_BUTTON_HEIGHT - 1, b->width - 12, 1, buttonShade );
			SCR_DrawLabelBox( b->x + 5, b->y + 1, b->width - 10, qtrue, b->labels[i == 0 && clc.demoMenuPaused], colorWhite );
		}
		cursor = re.RegisterShaderNoMip( "gfx/openvamparena/ui/cursor" );
		if ( cursor ) SCR_DrawPic( clc.demoCursorX - 13, clc.demoCursorY - 12.5f, 32, 32, cursor );
		return;
	}
	if ( replay.live || !replay.file || replay.controlsHidden ) return;
	SCR_FillRect( 68, 5, 504, replay.started ? (Replay_HasHighlight() ? 157 : 140) : 55, panel );
	if ( !replay.started ) {
		SCR_DrawLabel( REPLAY_BAR_X, 16, "Preparing replay timeline", colorWhite );
		return;
	}
	current = (int)replay.position - replay.firstTime;
	total = replay.lastTime - replay.firstTime;
	fraction = total ? (float)current / total : 1.0f;
	score = Replay_ScoreForTime( (int)replay.position );
	if ( replay.freecam ) Q_strncpyz( view, "Free camera", sizeof(view) );
	else if ( replay.player < 0 ) Q_strncpyz( view, "No player", sizeof(view) );
	else Com_sprintf( view, sizeof(view), "Player %i%s", replay.player, replay.thirdPerson ? " (chase)" : "" );
	Com_sprintf( line, sizeof(line), "%s  %02i:%02i / %02i:%02i  %gx  %s  Round %i",
		replay.finished ? "End" : replay.paused ? "Paused" : "Replay",
		current / 60000, current / 1000 % 60, total / 60000, total / 1000 % 60, replay.speed,
		view, score ? score->round : 0 );
	SCR_DrawLabel( REPLAY_BAR_X, 10, line, colorWhite );
	SCR_DrawLabel( REPLAY_BAR_X, 21, "Drag to seek  Right-click for nearest frag  Chase: wheel distance", colorWhite );
	if ( CL_MP4Recording() && Replay_CaptureOverlaySupported() )
		Com_sprintf( line, sizeof(line), "Recording  %s   M hides menu  F11 stops",
			Cvar_VariableString( "cl_mp4EncoderActive" ) );
	else if ( CL_VideoRecording() && Replay_CaptureOverlaySupported() )
		Q_strncpyz( line, "Recording video  M hides menu  F11 stops", sizeof(line) );
	else
		Q_strncpyz( line, CL_VideoRecording() ? "Capture paused  M resumes  F11 stops" :
			"F11 starts MP4 recording  PgUp/PgDn jump", sizeof(line) );
	SCR_DrawLabel( REPLAY_BAR_X, 32,
		replay.captureFeedback[0] && (unsigned)Sys_Milliseconds() - replay.captureFeedbackAt < 7000 ? replay.captureFeedback :
		line, colorWhite );
	SCR_FillRect( REPLAY_BAR_X, REPLAY_BAR_Y, REPLAY_BAR_W, REPLAY_BAR_H, track );
	SCR_FillRect( REPLAY_BAR_X, REPLAY_BAR_Y, fraction * REPLAY_BAR_W, REPLAY_BAR_H, progress );
	for ( i = 0; i < REPLAY_FRAG_MARKERS; ++i ) {
		if ( replay.fragMarkers[i] )
			SCR_FillRect( REPLAY_BAR_X + i * (REPLAY_BAR_W - 2) / (REPLAY_FRAG_MARKERS - 1),
				REPLAY_BAR_Y, 2, REPLAY_BAR_H, marker );
	}
	if ( replay.dragging ) {
		float x = Com_Clamp( REPLAY_BAR_X, REPLAY_BAR_X + REPLAY_BAR_W, replay.cursorX );
		SCR_FillRect( x - 1, REPLAY_BAR_Y, 2, REPLAY_BAR_H, colorWhite );
	}
	buttonShader = re.RegisterShaderNoMip( "gfx/openvamparena/ui/final/selection" );
	{
		const qboolean alternate[] = { replay.paused || replay.finished, qfalse, qfalse,
			replay.thirdPerson && !replay.freecam, replay.freecam && replay.freeLook,
			replay.freecam && !replay.freeLook, qfalse, qfalse,
			replayAnnouncer->integer != 0, replayCaptureHUD->integer != 0, CL_VideoRecording(), CL_ReplayCapturePaused(),
			qfalse, qfalse, replay.seriesActive, qfalse, qfalse, qfalse, qfalse, replayHUD->integer != 0 };
		for ( i = 0; i < ARRAY_LEN( replayButtons ); ++i ) {
			const replayButton_t *button = &replayButtons[i];
			const char *label;
			const qboolean enabled = !CL_VideoRecording() || i == 10 || i == 11;
			const qboolean hover = enabled && Replay_ButtonHovered( button );
			float x = button->x, y = button->y, w = button->width, h = REPLAY_BUTTON_HEIGHT;
			if ( i == REPLAY_HIGHLIGHT_BUTTON && !Replay_HasHighlight() ) continue;
			label = button->labels[i == REPLAY_HIGHLIGHT_BUTTON ? qfalse : alternate[i]];
			if ( i == 15 || i == 16 ) label = va( "Pre-frag %is %s", replayPreFrag->integer, label );
			if ( i == 17 || i == 18 ) label = va( "Post-frag %is %s", replayPostFrag->integer, label );
			SCR_AdjustFrom640( &x, &y, &w, &h );
			re.SetColor( hover ? buttonHover : i == 10 && CL_VideoRecording() ? progress : buttonFace );
			re.DrawStretchPic( x, y, w, h, .5f, 0, 1, 1, buttonShader ? buttonShader : cls.whiteShader );
			re.SetColor( NULL );
			SCR_FillRect( button->x + 1, button->y, button->width - 12, 1, buttonShine );
			SCR_FillRect( button->x + 1, button->y + REPLAY_BUTTON_HEIGHT - 1, button->width - 12, 1, buttonShade );
			SCR_DrawLabelBox( button->x + 5, button->y + 1, button->width - 10, qtrue, label, enabled ? colorWhite : buttonDisabled );
		}
	}
	if ( replay.cursor ) {
		const qhandle_t cursor = re.RegisterShaderNoMip( "gfx/openvamparena/ui/cursor" );
		if ( cursor )
			SCR_DrawPic( replay.cursorX - 13, replay.cursorY - 12.5f, 32, 32, cursor );
	}
}
