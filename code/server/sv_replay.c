/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "server.h"
#include "../qcommon/ova_replay.h"
#include "../qcommon/ova_highlight.h"
#include "../../gamecode/code/qcommon/ova_0975_round_timing.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/stat.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <process.h>
#else
#include <dirent.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>
#endif

#define REPLAY_QUEUE_SIZE 32
#define REPLAY_PENDING_PUBLICATIONS 16
#define REPLAY_NOTICE_CAPACITY REPLAY_PENDING_PUBLICATIONS
#define REPLAY_PUBLICATION_RETRY_MS 250
#define REPLAY_HIGHLIGHT_CANDIDATES 8
#define REPLAY_BOARD_CANDIDATES 24
#define REPLAY_ELIMINATION_GAMETYPE 8
#define REPLAY_RACE_GAMETYPE 2
#define REPLAY_RACE_KEYFRAMES (86400000 / OVA_REPLAY_KEY_MSEC + 2)
#define REPLAY_RACE_PENDING 16
#define REPLAY_RACE_NOTICES 8
#define REPLAY_ROUND_OFFER_MSEC 6500
#define REPLAY_INTERMISSION_TAIL 15000
#define REPLAY_BOARD_INTERMISSION_TAIL 45000
#include "../../gamecode/code/qcommon/ova_module_decode.h"
/* Basic frag rewards and the match cue can occupy the voice channel even
 * when the server has no recent extended award events to budget. */
#define REPLAY_HIGHLIGHT_LEAD 4000
#define REPLAY_LIVE_AWARD_SLOT 1550
/* Reserve room for basic rewards and match cues outside the extended award log. */
#define REPLAY_LIVE_MATCH_VOICE_MARGIN 2000
#define REPLAY_DONE_BYTES (OVA_REPLAY_CHUNK_BYTES + 4)
#define REPLAY_WORD_BYTES(words) ((words) * 4 + ((words) + 31) / 32 * 4 + 2)
#define REPLAY_FRAME_BYTES (12 + OVA_REPLAY_MAX_CONFIG + \
	MAX_CLIENTS * REPLAY_WORD_BYTES(OVA_REPLAY_PLAYER_WORDS) + \
	ENTITYNUM_MAX_NORMAL * REPLAY_WORD_BYTES(OVA_REPLAY_ENTITY_WORDS) + \
	OVA_REPLAY_MAX_EVENTS * sizeof(ovaReplayEvent_t))

typedef char replay_word_size[sizeof(int) == 4 && sizeof(unsigned) == 4 && sizeof(float) == 4 ? 1 : -1];
typedef char replay_entity_size[sizeof(entityState_t) == OVA_REPLAY_ENTITY_WORDS * 4 ? 1 : -1];
typedef char replay_player_size[sizeof(playerState_t) == OVA_REPLAY_PLAYER_WORDS * 4 ? 1 : -1];
typedef char replay_event_size[sizeof(ovaReplayEvent_t) == 32 ? 1 : -1];
typedef char replay_frame_size[REPLAY_FRAME_BYTES <= OVA_REPLAY_MAX_PAYLOAD ? 1 : -1];
/* Replay_FinalizeBoardQueue reserves a slot for the round end. */
typedef char replay_board_count[OVA_PODIUM_SIZE - 1 <= OVA_HIGHLIGHT_BOARD_COUNT ? 1 : -1];

enum {
	REPLAY_KEY = 1,
	REPLAY_BEGIN = 2,
	REPLAY_FINISH = 4,
	REPLAY_ABORT = 8,
	REPLAY_OFFER = 16,
	REPLAY_CLIPS = 32,
	REPLAY_SEAL = 64,
	REPLAY_TAIL = 128,
	REPLAY_RACE_BOARD_POLL = 256
};

typedef struct {
	char path[MAX_OSPATH];
	char raceRoot[MAX_OSPATH];
	char transferName[80];
	char map[MAX_QPATH];
	int match;
	int protocol;
	int gametype;
	int checksum;
	int limit;
	uint64_t storageBudget;
} replayMetadata_t;

typedef struct {
	int seat, connection, challenge, start, end;
	char dir[49], board[65], player[65];
} replayRaceCut_t;

typedef struct {
	char dir[49], key[65];
	unsigned generation;
} replayRaceBoard_t;

typedef struct {
	unsigned generation;
	char revision[33], name[65];
	int seat, start, end;
} replayRaceNotice_t;

typedef struct {
	replayRaceCut_t cut;
	char root[MAX_OSPATH], directory[MAX_OSPATH];
	char revision[33];
	uint64_t expire;
	unsigned serial, bytes;
} replayRacePending_t;

typedef struct {
	unsigned serial;
	unsigned flags;
	int time;
	int round;
	int roundStarted;
	unsigned roundToken;
	int completedRound;
	ovaHighlight_t roundCuts[2];
	unsigned configCount;
	unsigned configBytes;
	unsigned entityCount;
	unsigned eventCount;
	unsigned raceCutCount;
	replayRaceBoard_t raceBoard;
	replayRaceCut_t raceCuts[MAX_CLIENTS];
	replayMetadata_t meta;
	ovaHighlight_t highlight;
	ovaHighlight_t boardCandidates[REPLAY_BOARD_CANDIDATES];
	ovaHighlight_t boardOrder[OVA_HIGHLIGHT_BOARD_COUNT];
	byte config[OVA_REPLAY_MAX_CONFIG];
	byte hasPlayer[MAX_CLIENTS];
	playerState_t players[MAX_CLIENTS];
	entityState_t entities[ENTITYNUM_MAX_NORMAL];
	ovaReplayEvent_t events[OVA_REPLAY_MAX_EVENTS];
} replayFrame_t;

#ifdef _WIN32
typedef volatile LONG replayAtomic_t;
static unsigned Replay_Load( replayAtomic_t *value ) {
	return (unsigned)InterlockedCompareExchange( value, 0, 0 );
}
static void Replay_Store( replayAtomic_t *value, unsigned next ) {
	InterlockedExchange( value, (LONG)next );
}
static HANDLE replayWake;
#else
typedef unsigned replayAtomic_t;
static unsigned Replay_Load( replayAtomic_t *value ) {
	return __atomic_load_n( value, __ATOMIC_ACQUIRE );
}
static void Replay_Store( replayAtomic_t *value, unsigned next ) {
	__atomic_store_n( value, next, __ATOMIC_RELEASE );
}
static sem_t replayWake;
#endif

static struct {
	replayFrame_t *frames;
	replayAtomic_t writePosition;
	replayAtomic_t readPosition;
	replayAtomic_t stopping;
	replayAtomic_t stopped;
	replayAtomic_t failedSerial;
	replayAtomic_t published;
	replayAtomic_t noticeRead;
	replayAtomic_t noticeWrite;
	int notices[REPLAY_NOTICE_CAPACITY];
	replayAtomic_t roundPublished;
	replayAtomic_t publicationDeferred;
	replayAtomic_t publicationUntracked;
	replayAtomic_t raceNoticeRead, raceNoticeWrite;
	replayRaceNotice_t raceNotices[REPLAY_RACE_NOTICES];
} replayQueue;

/* Only the server thread accesses this state and the game VM. */
static struct {
	qboolean enabled;
	qboolean attempted;
	qboolean active;
	qboolean beginning;
	qboolean finishing;
	qboolean eventOverflow;
	unsigned serial;
	unsigned abortedSerial;
	unsigned lastFailure;
	unsigned lastPublished;
	unsigned lastPublicationDeferred;
	unsigned lastPublicationUntracked;
	const char *abortReason;
	int match;
	int lastKey;
	int intermissionAt;
	int reviewLimit;
	ovaModulePolicy_t policy;
	int64_t highlightStartAt;
	int reviewDelay;
	qboolean reviewRecording;
	int64_t liveAwardUntil[MAX_CLIENTS];
	int liveAwardConnection[MAX_CLIENTS];
	int round;
	int roundStarted;
	int roundStartTime;
	int completedRound;
	int roundOfferUntil;
	unsigned roundToken;
	struct {
		int number;
		ovaHighlight_t cut;
	} roundClips[2];
	char roundPresentation[24];
	char matchMvp[MAX_STRING_CHARS], matchWeapons[MAX_STRING_CHARS];
	char cue[MAX_STRING_CHARS];
	char classicSwitch[4];
	char highlight[80];
	char highlightQueue[OVA_HIGHLIGHT_BOARD_COUNT * OVA_HIGHLIGHT_TEXT];
	qboolean highlightComplete;
	int firstTime;
	int playerSince[MAX_CLIENTS], playerConnection[MAX_CLIENTS];
	replayRaceCut_t raceCuts[MAX_CLIENTS];
	replayRaceBoard_t raceBoard;
	replayRaceNotice_t raceNotice;
	unsigned nextRaceBoardPoll;
	ovaHighlight_t highlights[REPLAY_HIGHLIGHT_CANDIDATES], bestHighlight;
	ovaHighlight_t boardCandidates[REPLAY_BOARD_CANDIDATES];
	ovaHighlight_t boardOrder[OVA_HIGHLIGHT_BOARD_COUNT];
	int boardCount;
	char arenaRound[MAX_STRING_CHARS], roundMvp[MAX_STRING_CHARS], roundWeapons[MAX_STRING_CHARS];
	unsigned dirty[(MAX_CONFIGSTRINGS + 31) / 32];
	unsigned eventCount;
	ovaReplayEvent_t events[OVA_REPLAY_MAX_EVENTS];
	replayMetadata_t meta;
} replay;
static cvar_t *replayEnabled;
static cvar_t *replayMaxMiB;
static cvar_t *replayTotalMiB;
static cvar_t *replayStatsServer, *replayTransferPort;
static int transferChecksumFeed;
static unsigned nextRoundToken;
static struct { unsigned generation; int connection, challenge; } raceSeats[MAX_CLIENTS];
static unsigned raceOfferGeneration;
static char transferEpoch[9], transferSecret[33];
static struct { qboolean issued, offered; int challenge, connected, lastRound, playedRound; } transferSeats[MAX_CLIENTS];

static qboolean Replay_RandomHex(char *output,int bytes) {
    static const char hex[]="0123456789abcdef";
    byte random[16];
    int i;
    if(bytes>sizeof(random) || !Sys_RandomBytes(random,bytes))return qfalse;
    for(i=0;i<bytes;i++){output[2*i]=hex[random[i]>>4];output[2*i+1]=hex[random[i]&15];}
    output[2*bytes]=0;
    return qtrue;
}

/* Keep the active map and its predecessor. Files in the normal player replay
 * library and any pre-existing server archive are outside this directory. */
static qboolean Replay_RotateTransfer(void) {
    char previous[9]="",dir[MAX_OSPATH],path[MAX_OSPATH],**files;
    FILE *f;
    int count,i;
    Q_strncpyz(dir,FS_BuildOSPath(FS_GetHomePath(),DEFAULT_GAME,"replay-transfer"),sizeof(dir));
    if(!Sys_Mkdir(dir))return qfalse;
    Com_sprintf(path,sizeof(path),"%s/current",dir);
    f=Sys_FOpen(path,"rb");
    if(f){if(fread(previous,1,8,f)!=8)previous[0]=0;fclose(f);}
    if(!Replay_RandomHex(transferEpoch,4))return qfalse;
    f=Sys_FOpen(path,"wb");
    if(!f)return qfalse;
    fprintf(f,"%s %s",transferEpoch,previous);
    if(fclose(f))return qfalse;
    files=Sys_ListFiles(dir,NULL,NULL,&count,qfalse);
    for(i=0;files && i<count;i++){
        const char *n=files[i];
        if(strspn(n,"0123456789abcdef")!=8 || n[8]!='-' || !strncmp(n,previous,8))continue;
        if(!strstr(n,".ovareplay"))continue;
        Com_sprintf(path,sizeof(path),"%s/%s",dir,n);FS_Remove(path);
    }
    if(files)Sys_FreeFileList(files);
    return qtrue;
}

typedef struct {
	char partial[MAX_OSPATH];
	char final[MAX_OSPATH];
	int match;
} replayPublication_t;

#define REPLAY_HISTORY_MSEC 20000
#define REPLAY_HISTORY_FRAMES 2100
#define REPLAY_HISTORY_BYTES (8u * 1024u * 1024u)

typedef struct {
	int time;
	unsigned size, fileOffset;
	qboolean key;
} replayHistoryFrame_t;

typedef struct {
	int time;
	unsigned offset, frame;
} replayRaceKey_t;

typedef struct {
	ovaHighlight_t cut;
	unsigned first, last, end, frames;
	int lastTime;
} replayBoardRange_t;

typedef struct {
	byte *data;
	ovaHighlight_t cut;
	unsigned bytes, capacity, tail, frames;
	int lastTime;
} replayClipBuffer_t;

typedef struct {
	byte *data;
	unsigned byteStart, used, first, count;
	replayHistoryFrame_t frames[REPLAY_HISTORY_FRAMES];
	replayClipBuffer_t selected;
	int attemptedImpact, attemptedScore;
	replayBoardRange_t boards[REPLAY_BOARD_CANDIDATES];
	replayBoardRange_t rounds[2];
} replayHistory_t;

/* Only the worker accesses its files, pending publications and buffers. */
typedef struct {
	FILE *file;
	unsigned serial;
	unsigned frames;
	unsigned bytes;
	unsigned clipBytes;
	unsigned limit;
	int match, gametype;
	int lastTime;
	char partial[MAX_OSPATH];
	char final[MAX_OSPATH];
	char roundPath[MAX_OSPATH];
	unsigned roundBytes, roundAttemptToken;
	byte payload[OVA_REPLAY_MAX_PAYLOAD];
	byte ioBuffer[128 * 1024];
	byte archiveHeader[OVA_REPLAY_METADATA_BYTES];
	replayFrame_t previous;
	replayHistory_t history;
	unsigned raceKeyCount;
	replayRaceKey_t raceKeys[REPLAY_RACE_KEYFRAMES];
	replayMetadata_t meta;
	unsigned racePendingCount;
	uint64_t nextRacePoll, nextRaceRetry;
	replayRacePending_t racePending[REPLAY_RACE_PENDING];
	replayRaceNotice_t raceNotice;
	unsigned pendingCount;
	uint64_t nextPublicationRetry;
	replayPublication_t pending[REPLAY_PENDING_PUBLICATIONS];
} replayWriter_t;

static byte *Replay_Put16( byte *dst, unsigned value ) {
	dst[0] = (byte)value;
	dst[1] = (byte)(value >> 8);
	return dst + 2;
}

static byte *Replay_Put32( byte *dst, unsigned value ) {
	dst = Replay_Put16( dst, value );
	return Replay_Put16( dst, value >> 16 );
}

static unsigned Replay_GetWord( const void *base, unsigned offset ) {
	unsigned value;
	memcpy( &value, (const byte *)base + offset * 4, 4 );
	return value;
}

static void Replay_Wake( void ) {
#ifdef _WIN32
	ReleaseSemaphore( replayWake, 1, NULL );
#else
	sem_post( &replayWake );
#endif
}

static qboolean Replay_Wait( qboolean retry ) {
#ifdef _WIN32
	const DWORD result = WaitForSingleObject( replayWake, retry ? REPLAY_PUBLICATION_RETRY_MS : INFINITE );
	return result == WAIT_OBJECT_0 || result == WAIT_TIMEOUT;
#else
	int result;
	if ( retry ) {
		struct timespec deadline;
		if ( clock_gettime( CLOCK_REALTIME, &deadline ) != 0 ) return qfalse;
		deadline.tv_nsec += REPLAY_PUBLICATION_RETRY_MS * 1000000L;
		if ( deadline.tv_nsec >= 1000000000L ) {
			++deadline.tv_sec;
			deadline.tv_nsec -= 1000000000L;
		}
		do {
			result = sem_timedwait( &replayWake, &deadline );
		} while ( result && errno == EINTR );
		return result == 0 || errno == ETIMEDOUT;
	}
	do {
		result = sem_wait( &replayWake );
	} while ( result && errno == EINTR );
	return result == 0;
#endif
}

static uint64_t Replay_WorkerMilliseconds( void ) {
#ifdef _WIN32
	LARGE_INTEGER counter, frequency;
	if ( !QueryPerformanceFrequency( &frequency ) || frequency.QuadPart <= 0 ||
		!QueryPerformanceCounter( &counter ) ) return 0;
	return (uint64_t)(counter.QuadPart / frequency.QuadPart) * 1000 +
		(counter.QuadPart % frequency.QuadPart) * 1000 / frequency.QuadPart;
#else
	struct timespec now;
	if ( clock_gettime( CLOCK_MONOTONIC, &now ) != 0 ) return 0;
	return (uint64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
#endif
}

/* Presence and order are independent of the playerState clientNum. A
 * spectator's current follow target must not replace their server slot. */
static byte *Replay_WriteState( byte *dst, unsigned index, const void *state, const void *old,
		unsigned words, unsigned *count ) {
	unsigned base, i;

	if ( !state ) {
		if ( !old ) {
			return dst;
		}
		++*count;
		return Replay_Put16( dst, index | 0x8000 );
	}
	if ( old && !memcmp( state, old, words * 4 ) ) {
		return dst;
	}

	++*count;
	dst = Replay_Put16( dst, index );
	for ( base = 0; base < words; base += 32 ) {
		byte *maskPos = dst;
		unsigned mask = 0;
		dst += 4;
		for ( i = 0; i < 32 && base + i < words; ++i ) {
			unsigned value = Replay_GetWord( state, base + i );
			if ( value != (old ? Replay_GetWord( old, base + i ) : 0) ) {
				mask |= 1u << i;
				dst = Replay_Put32( dst, value );
			}
		}
		Replay_Put32( maskPos, mask );
	}
	return dst;
}

static unsigned Replay_Encode( replayWriter_t *writer, const replayFrame_t *frame ) {
	const replayFrame_t *previous = &writer->previous;
	const qboolean key = (frame->flags & REPLAY_KEY) != 0;
	byte *dst = writer->payload + 12;
	unsigned i, entity, oldEntity, playerCount = 0, entityCount = 0;
	unsigned oldCount = key ? 0 : previous->entityCount;

	memcpy( dst, frame->config, frame->configBytes );
	dst += frame->configBytes;
	for ( i = 0; i < MAX_CLIENTS; ++i ) {
		const playerState_t *state = frame->hasPlayer[i] ? &frame->players[i] : NULL;
		const playerState_t *old = !key && previous->hasPlayer[i] ? &previous->players[i] : NULL;
		dst = Replay_WriteState( dst, i, state, old, OVA_REPLAY_PLAYER_WORDS, &playerCount );
	}

	for ( entity = 0, oldEntity = 0; entity < frame->entityCount || oldEntity < oldCount; ) {
		const entityState_t *state = entity < frame->entityCount ? &frame->entities[entity] : NULL;
		const entityState_t *old = oldEntity < oldCount ? &previous->entities[oldEntity] : NULL;
		if ( !old || (state && state->number < old->number) ) {
			dst = Replay_WriteState( dst, state->number, state, NULL, OVA_REPLAY_ENTITY_WORDS, &entityCount );
			++entity;
		} else if ( !state || old->number < state->number ) {
			dst = Replay_WriteState( dst, old->number, NULL, old, OVA_REPLAY_ENTITY_WORDS, &entityCount );
			++oldEntity;
		} else {
			dst = Replay_WriteState( dst, state->number, state, old, OVA_REPLAY_ENTITY_WORDS, &entityCount );
			++entity;
			++oldEntity;
		}
	}

	for ( i = 0; i < frame->eventCount; ++i ) {
		unsigned word;
		for ( word = 0; word < sizeof(ovaReplayEvent_t) / 4; ++word ) {
			dst = Replay_Put32( dst, Replay_GetWord( &frame->events[i], word ) );
		}
	}
	Replay_Put16( writer->payload, frame->configCount );
	Replay_Put16( writer->payload + 2, playerCount );
	Replay_Put16( writer->payload + 4, entityCount );
	Replay_Put16( writer->payload + 6, frame->eventCount );
	Replay_Put16( writer->payload + 8, frame->round );
	Replay_Put16( writer->payload + 10, frame->roundStarted );
	return (unsigned)(dst - writer->payload);
}

static qboolean Replay_WriteBytes( replayWriter_t *writer, const void *data, unsigned size ) {
	if ( size > writer->limit - writer->bytes - writer->clipBytes || fwrite( data, 1, size, writer->file ) != size ) {
		return qfalse;
	}
	writer->bytes += size;
	return qtrue;
}

static void Replay_ChunkHeader( byte *header, const char *type, int time, const byte *payload, unsigned size ) {
	memcpy( header, type, 4 );
	Replay_Put32( header + 4, time );
	Replay_Put32( header + 8, size );
	Replay_Put32( header + 12, crc32_buffer( payload, size ) );
}

static qboolean Replay_WriteChunk( replayWriter_t *writer, const char *type, int time, unsigned size, byte *header ) {
	Replay_ChunkHeader( header, type, time, writer->payload, size );
	if ( OVA_REPLAY_CHUNK_BYTES + size > writer->limit - writer->bytes - writer->clipBytes ) {
		return qfalse;
	}
	return Replay_WriteBytes( writer, header, OVA_REPLAY_CHUNK_BYTES ) &&
		Replay_WriteBytes( writer, writer->payload, size );
}

static FILE *Replay_OpenExclusive( const char *path ) {
	FILE *file;
	int descriptor;
#ifdef _WIN32
	descriptor = _open( path, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE );
	if ( descriptor < 0 ) {
		return NULL;
	}
	file = _fdopen( descriptor, "wb" );
	if ( !file ) {
		_close( descriptor );
	}
#else
	descriptor = open( path, O_WRONLY | O_CREAT | O_EXCL, 0600 );
	if ( descriptor < 0 ) {
		return NULL;
	}
	file = fdopen( descriptor, "wb" );
	if ( !file ) {
		close( descriptor );
	}
#endif
	return file;
}

static qboolean Replay_IsStoredFile( const char *name ) {
	const size_t length = strlen( name );
	const char *finalSuffix = ".ovareplay";
	const char *partialSuffix = ".ovareplay.partial";
	const size_t finalLength = strlen( finalSuffix );
	const size_t partialLength = strlen( partialSuffix );

	return (length >= finalLength && !Q_stricmp( name + length - finalLength, finalSuffix )) ||
		(length >= partialLength && !Q_stricmp( name + length - partialLength, partialSuffix ));
}

/* Scan the profile on the writer thread, before opening this recording. */
static qboolean Replay_StorageRemaining( const char *path, uint64_t *remaining ) {
#ifdef _WIN32
	WIN32_FIND_DATAA entry;
	char pattern[MAX_OSPATH];
	HANDLE search;
	DWORD status;
	const int length = snprintf( pattern, sizeof(pattern), "%s%c*", path, PATH_SEP );
	if ( length < 0 || (size_t)length >= sizeof(pattern) ) {
		return qfalse;
	}
	search = FindFirstFileA( pattern, &entry );
	if ( search == INVALID_HANDLE_VALUE ) {
		return GetLastError() == ERROR_FILE_NOT_FOUND;
	}
	do {
		if ( !(entry.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
			 Replay_IsStoredFile( entry.cFileName ) ) {
			const uint64_t size = ((uint64_t)entry.nFileSizeHigh << 32) | entry.nFileSizeLow;
			*remaining -= MIN( *remaining, size );
		}
	} while ( *remaining && FindNextFileA( search, &entry ) );
	status = *remaining ? GetLastError() : ERROR_NO_MORE_FILES;
	FindClose( search );
	return status == ERROR_NO_MORE_FILES;
#else
	DIR *directory = opendir( path );
	qboolean ok = qtrue;
	if ( !directory ) {
		return qfalse;
	}
	while ( *remaining ) {
		const struct dirent *entry;
		struct stat info;

		errno = 0;
		entry = readdir( directory );
		if ( !entry ) {
			ok = errno == 0;
			break;
		}
		if ( !Replay_IsStoredFile( entry->d_name ) ) {
			continue;
		}
		if ( fstatat( dirfd( directory ), entry->d_name, &info, AT_SYMLINK_NOFOLLOW ) ) {
			if ( errno == ENOENT ) {
				continue;
			}
			ok = qfalse;
			break;
		}
		if ( S_ISREG( info.st_mode ) ) {
			const uint64_t size = (uint64_t)info.st_size;
			*remaining -= MIN( *remaining, size );
		}
	}
	closedir( directory );
	return ok;
#endif
}

static void Replay_RemoveRoundFile( replayWriter_t *writer ) {
	if ( writer->roundPath[0] && !remove( writer->roundPath ) ) {
		writer->clipBytes -= writer->roundBytes;
		writer->roundPath[0] = '\0';
		writer->roundBytes = 0;
	}
}

static void Replay_MetadataHeader( byte header[OVA_REPLAY_METADATA_BYTES], const replayMetadata_t *meta ) {
	memset( header, 0, OVA_REPLAY_METADATA_BYTES );
	memcpy( header, OVA_REPLAY_MAGIC, 8 );
	Replay_Put32( header + 8, meta->protocol );
	Replay_Put32( header + 12, meta->gametype );
	Replay_Put32( header + 16, meta->checksum );
	Replay_Put32( header + 20, meta->match );
	Replay_Put16( header + 24, OVA_REPLAY_ENTITY_WORDS );
	Replay_Put16( header + 26, OVA_REPLAY_PLAYER_WORDS );
	memcpy( header + 28, meta->map, strlen( meta->map ) + 1 );
	Replay_Put32( header + 92, crc32_buffer( header, 92 ) );
}

static qboolean Replay_Open( replayWriter_t *writer, const replayFrame_t *frame ) {
	const replayMetadata_t *meta = &frame->meta;
	char dir[MAX_OSPATH], *separator;
	byte header[OVA_REPLAY_METADATA_BYTES] = { 0 };
	int count;

	memcpy( dir, meta->path, strlen( meta->path ) + 1 );
	separator = strrchr( dir, PATH_SEP );
	if ( !separator || separator == dir ) {
		return qfalse;
	}
	*separator = '\0';
	if ( !Sys_Mkdir( dir ) || !Sys_Mkdir( meta->path ) ) {
		return qfalse;
	}

	writer->limit = meta->limit;
	if ( meta->storageBudget ) {
		uint64_t remaining = meta->storageBudget;
		if ( !Replay_StorageRemaining( meta->path, &remaining ) ||
			 remaining < sizeof(header) + 2 * OVA_REPLAY_CHUNK_BYTES + 16 ) {
			return qfalse;
		}
		writer->limit = (unsigned)MIN( writer->limit, remaining );
	}

	if (*meta->transferName) count=snprintf(writer->final,sizeof(writer->final),"%s%c%s.ovareplay",meta->path,PATH_SEP,meta->transferName);
	else count = snprintf( writer->final, sizeof(writer->final), "%s%c%llu-%lu-%u-%d.ovareplay",
		meta->path, PATH_SEP, (unsigned long long)time( NULL ),
#ifdef _WIN32
		(unsigned long)GetCurrentProcessId(),
#else
		(unsigned long)getpid(),
#endif
		frame->serial, meta->match );
	if ( count < 0 || (size_t)count >= sizeof(writer->partial) - sizeof(".partial") ) {
		return qfalse;
	}
	memcpy( writer->partial, writer->final, (size_t)count );
	memcpy( writer->partial + count, ".partial", sizeof(".partial") );
	writer->file = Replay_OpenExclusive( writer->partial );
	if ( !writer->file ) {
		return qfalse;
	}

	setvbuf( writer->file, (char *)writer->ioBuffer, _IOFBF, sizeof(writer->ioBuffer) );
	writer->bytes = 0;
	writer->clipBytes = 0;
	writer->roundPath[0] = '\0';
	writer->roundBytes = 0;
	writer->roundAttemptToken = 0;
	writer->frames = 0;
	writer->raceKeyCount = 0;
	writer->match = meta->match;
	writer->gametype = meta->gametype;
	writer->meta = *meta;
	Replay_MetadataHeader( header, meta );
	memcpy( writer->archiveHeader, header, sizeof(header) );
	return Replay_WriteBytes( writer, header, sizeof(header) );
}

static void Replay_CloseIncomplete( replayWriter_t *writer ) {
	Replay_RemoveRoundFile( writer );
	if ( writer->file ) {
		fclose( writer->file );
		writer->file = NULL;
	}
}

static qboolean Replay_Seal( replayWriter_t *writer, int time ) {
	qboolean ok;
	byte header[OVA_REPLAY_CHUNK_BYTES];
	Replay_Put32( writer->payload, writer->frames );
	ok = Replay_WriteChunk( writer, "DONE", time, 4, header ) && fflush( writer->file ) == 0;
#ifdef _WIN32
	ok = ok && _commit( _fileno( writer->file ) ) == 0;
#else
	ok = ok && fsync( fileno( writer->file ) ) == 0;
#endif
	if ( fclose( writer->file ) ) {
		ok = qfalse;
	}
	writer->file = NULL;
	return ok;
}

static qboolean Replay_Publish( const char *partial, const char *final ) {
#ifdef _WIN32
	return MoveFileExA( partial, final, MOVEFILE_WRITE_THROUGH ) != 0;
#else
	char directory[MAX_OSPATH];
	int descriptor;
	qboolean ok;

	memcpy( directory, final, strlen(final) + 1 );
	*strrchr( directory, PATH_SEP ) = '\0';
	descriptor = open( directory, O_RDONLY | O_DIRECTORY );
	if ( descriptor < 0 ) {
		return qfalse;
	}
	if ( link( partial, final ) ) {
		close( descriptor );
		return qfalse;
	}
	ok = fsync( descriptor ) == 0;
	close( descriptor );
	if ( ok ) {
		unlink( partial );
	} else {
		unlink( final );
	}
	return ok;
#endif
}

static void Replay_CountPublished( int match ) {
	unsigned write = Replay_Load( &replayQueue.noticeWrite );

	Replay_Store( &replayQueue.published, Replay_Load( &replayQueue.published ) + 1 );
	if ( match > 0 && match <= 2147483646 &&
		write - Replay_Load( &replayQueue.noticeRead ) < REPLAY_NOTICE_CAPACITY ) {
		replayQueue.notices[write % REPLAY_NOTICE_CAPACITY] = match;
		Replay_Store( &replayQueue.noticeWrite, write + 1 );
	}
}

static void Replay_DeferPublication( replayWriter_t *writer, int offerMatch ) {
	replayPublication_t *publication;

	/* The sealed file remains on disk even if the bounded retry list fills. */
	if ( writer->pendingCount == ARRAY_LEN( writer->pending ) ) {
		Replay_Store( &replayQueue.publicationUntracked, Replay_Load( &replayQueue.publicationUntracked ) + 1 );
		return;
	}
	if ( !writer->pendingCount )
		writer->nextPublicationRetry = Replay_WorkerMilliseconds() + REPLAY_PUBLICATION_RETRY_MS;
	publication = &writer->pending[writer->pendingCount++];
	publication->match = offerMatch;
	memcpy( publication->partial, writer->partial, strlen( writer->partial ) + 1 );
	memcpy( publication->final, writer->final, strlen( writer->final ) + 1 );
	Replay_Store( &replayQueue.publicationDeferred, Replay_Load( &replayQueue.publicationDeferred ) + 1 );
}

static void Replay_RetryPublications( replayWriter_t *writer, qboolean stopping ) {
	unsigned i = 0;
	uint64_t now;

	if ( !writer->pendingCount ) return;
	now = Replay_WorkerMilliseconds();
	if ( !stopping && now && now < writer->nextPublicationRetry ) return;

	while ( i < writer->pendingCount ) {
		const replayPublication_t *publication = &writer->pending[i];
		if ( Replay_Publish( publication->partial, publication->final ) ) {
			Replay_CountPublished( publication->match );
			writer->pending[i] = writer->pending[--writer->pendingCount];
		} else {
			++i;
		}
	}
	writer->nextPublicationRetry = now + REPLAY_PUBLICATION_RETRY_MS;
}

#include "sv_replay_history.inc"
#include "sv_replay_race.inc"

static void Replay_Finalize( replayWriter_t *writer, int offerMatch ) {
	Replay_RemoveRoundFile( writer );
	if ( !Replay_Seal( writer, writer->lastTime ) ) {
		Replay_Store( &replayQueue.failedSerial, writer->serial );
	} else if ( Replay_Publish( writer->partial, writer->final ) ) {
		Replay_CountPublished( offerMatch );
	} else {
		Replay_DeferPublication( writer, offerMatch );
	}
	Replay_ResetHistory( &writer->history );
}

static void Replay_ProcessFrame( replayWriter_t *writer, const replayFrame_t *frame ) {
	unsigned size;
	byte header[OVA_REPLAY_CHUNK_BYTES];
	if ( frame->flags & REPLAY_RACE_BOARD_POLL ) {
		Replay_CheckRaceBoard( writer, &frame->raceBoard, &frame->meta );
		return;
	}
	if ( frame->flags & REPLAY_BEGIN ) {
		Replay_ResetHistory( &writer->history );
		Replay_CloseIncomplete( writer );
		writer->serial = frame->serial;
		if ( !Replay_Open( writer, frame ) ) {
			Replay_CloseIncomplete( writer );
			Replay_Store( &replayQueue.failedSerial, frame->serial );
			return;
		}
	}
	if ( writer->serial != frame->serial || !writer->file ) {
		return;
	}
	if ( frame->flags & REPLAY_ABORT ) {
		Replay_CloseIncomplete( writer );
		Replay_ResetHistory( &writer->history );
		return;
	}
	if ( frame->flags & REPLAY_SEAL ) {
		Replay_Finalize( writer, 0 );
		return;
	}

	size = Replay_Encode( writer, frame );
	if ( OVA_REPLAY_CHUNK_BYTES + size + REPLAY_DONE_BYTES > writer->limit - writer->bytes - writer->clipBytes &&
		 (frame->flags & REPLAY_TAIL) ) {
		Replay_Finalize( writer, 0 );
		return;
	}
	if ( !Replay_WriteChunk( writer, frame->flags & REPLAY_KEY ? "KEYF" : "DELT", frame->time, size, header ) ||
		 ((frame->flags & REPLAY_KEY) && fflush( writer->file )) ) {
		Replay_CloseIncomplete( writer );
		Replay_ResetHistory( &writer->history );
		Replay_Store( &replayQueue.failedSerial, frame->serial );
		return;
	}
	if ( !(frame->flags & REPLAY_TAIL) )
		Replay_AppendHistory( &writer->history, frame, header, writer->payload, size,
			writer->bytes - OVA_REPLAY_CHUNK_BYTES - size );
	++writer->frames;
	writer->lastTime = frame->time;
	if ( writer->gametype == REPLAY_RACE_GAMETYPE && (frame->flags & REPLAY_KEY) )
		Replay_IndexRaceKey( writer, frame->time, writer->bytes - OVA_REPLAY_CHUNK_BYTES - size );
	if ( frame->raceCutCount ) Replay_StageRaceCuts( writer, frame );
	if ( writer->gametype == REPLAY_RACE_GAMETYPE && frame->raceBoard.generation )
		Replay_CheckRaceBoard( writer, &frame->raceBoard, &writer->meta );
	if ( frame->roundToken )
		Replay_PublishRound( writer, frame->completedRound, frame->roundToken );
	if ( frame->flags & REPLAY_CLIPS ) {
		if ( !fflush( writer->file ) && Replay_PublishHighlight( writer, &writer->history.selected, &frame->highlight, "-highlight", NULL ) )
			Replay_PublishBoards( writer, frame->boardOrder );
		Replay_ResetHistory( &writer->history );
	}
	if ( frame->flags & REPLAY_FINISH ) {
		Replay_Finalize( writer, (frame->flags & REPLAY_OFFER) ? writer->match : 0 );
		return;
	}
	memcpy( writer->previous.hasPlayer, frame->hasPlayer, sizeof(frame->hasPlayer) );
	memcpy( writer->previous.players, frame->players, sizeof(frame->players) );
	writer->previous.entityCount = frame->entityCount;
	memcpy( writer->previous.entities, frame->entities, frame->entityCount * sizeof(frame->entities[0]) );
}

#ifdef _WIN32
static unsigned __stdcall Replay_Worker( void *arg )
#else
static void *Replay_Worker( void *arg )
#endif
{
	replayWriter_t *writer = arg;
	unsigned readPosition = 0;
	while ( Replay_Wait( writer->pendingCount || writer->racePendingCount ) ) {
		if ( readPosition != Replay_Load( &replayQueue.writePosition ) ) {
			const replayFrame_t *frame = &replayQueue.frames[readPosition % REPLAY_QUEUE_SIZE];
			Replay_ProcessFrame( writer, frame );
			Replay_Store( &replayQueue.readPosition, ++readPosition );
		} else if ( Replay_Load( &replayQueue.stopping ) ) {
			Replay_CheckRacePending( writer, qtrue );
			Replay_RetryPublications( writer, qtrue );
			if ( writer->pendingCount )
				Replay_Store( &replayQueue.publicationUntracked,
					Replay_Load( &replayQueue.publicationUntracked ) + writer->pendingCount );
			break;
		}
		Replay_RetryPublications( writer, qfalse );
		Replay_CheckRacePending( writer, qfalse );
	}
	Replay_CloseIncomplete( writer );
	Replay_ResetHistory( &writer->history );
	free( writer );
	Replay_Store( &replayQueue.stopped, 1 );
	return 0;
}

static qboolean Replay_StartWorker( void ) {
	replayWriter_t *writer;
#ifdef _WIN32
	uintptr_t worker;
#else
	pthread_t worker;
#endif
	if ( replayQueue.frames ) {
		return !Replay_Load( &replayQueue.stopped );
	}
	replayQueue.frames = calloc( REPLAY_QUEUE_SIZE, sizeof(replayFrame_t) );
	writer = calloc( 1, sizeof(*writer) );
	if ( !replayQueue.frames || !writer ) {
		goto failed;
	}

	/* Initialize the engine CRC table before the worker can access it. */
	crc32_buffer( (const byte *)"", 0 );
#ifdef _WIN32
	replayWake = CreateSemaphoreA( NULL, 0, REPLAY_QUEUE_SIZE + 1, NULL );
	if ( !replayWake ) {
		goto failed;
	}
	worker = _beginthreadex( NULL, 0, Replay_Worker, writer, 0, NULL );
	if ( !worker ) {
		CloseHandle( replayWake );
		goto failed;
	}
	CloseHandle( (HANDLE)worker );
#else
	if ( sem_init( &replayWake, 0, 0 ) ) {
		goto failed;
	}
	if ( pthread_create( &worker, NULL, Replay_Worker, writer ) ) {
		sem_destroy( &replayWake );
		goto failed;
	}
	pthread_detach( worker );
#endif
	return qtrue;

failed:
	free( writer );
	free( replayQueue.frames );
	replayQueue.frames = NULL;
	return qfalse;
}

static replayFrame_t *Replay_Reserve( qboolean terminal ) {
	unsigned writePosition = Replay_Load( &replayQueue.writePosition );
	unsigned outstanding = writePosition - Replay_Load( &replayQueue.readPosition );
	if ( outstanding >= (terminal ? REPLAY_QUEUE_SIZE : REPLAY_QUEUE_SIZE - 1) ) {
		return NULL;
	}
	return &replayQueue.frames[writePosition % REPLAY_QUEUE_SIZE];
}

static void Replay_Submit( void ) {
	Replay_Store( &replayQueue.writePosition, Replay_Load( &replayQueue.writePosition ) + 1 );
	Replay_Wake();
}

static void Replay_Abort( const char *reason ) {
	if ( replay.active ) {
		if ( !replay.beginning ) {
			replayFrame_t *frame = Replay_Reserve( qtrue );
			if ( frame ) {
				frame->flags = REPLAY_ABORT;
				frame->serial = replay.serial;
				Replay_Submit();
			}
		}
		replay.abortedSerial = replay.serial;
		replay.abortReason = reason;
	}
	replay.active = qfalse;
	replay.beginning = qfalse;
	replay.finishing = qfalse;
	replay.intermissionAt = 0;
}

static void Replay_EndSession( const char *reason ) {
	if ( replay.active && replay.intermissionAt ) {
		replayFrame_t *frame = Replay_Reserve( qtrue );
		if ( frame ) {
			frame->flags = REPLAY_SEAL;
			frame->serial = replay.serial;
			Replay_Submit();
			replay.active = qfalse;
		}
	}
	Replay_Abort( reason );
}

void SV_ReplayInit( void ) {
	Cvar_Get( "sv_ovaRaceFinishTiming", "1", CVAR_ROM );
	Cvar_Get( "sv_ovaRaceBoard", "1", CVAR_ROM );
	replayEnabled = Cvar_Get( "sv_replay", com_dedicated->integer ? "1" : "0", CVAR_LATCH );
	Cvar_CheckRange( replayEnabled, "0", "1", CV_INTEGER );
	Cvar_SetDescription( replayEnabled, "Record authoritative OVA match replays to the server home directory." );
	replayMaxMiB = Cvar_Get( "sv_replayMaxMiB", "512", CVAR_LATCH );
	Cvar_CheckRange( replayMaxMiB, "1", XSTRING( OVA_REPLAY_MAX_MIB ), CV_INTEGER );
	Cvar_SetDescription( replayMaxMiB, "Maximum stored MiB per authoritative replay." );
	replayTotalMiB = Cvar_Get( "sv_replayTotalMiB", "0", CVAR_LATCH );
	Cvar_CheckRange( replayTotalMiB, "0", XSTRING( OVA_REPLAY_TOTAL_MAX_MIB ), CV_INTEGER );
	Cvar_SetDescription( replayTotalMiB, "Maximum stored MiB for this server profile's completed and partial replays. Zero disables the profile limit." );
	replayTransferPort=Cvar_Get("sv_replayTransferPort","0",CVAR_LATCH);
	Cvar_CheckRange(replayTransferPort,"0","65535",CV_INTEGER);
	replayStatsServer = Cvar_Get( "sv_replayStatsServer", "", 0 );
	Cvar_SetDescription( replayStatsServer, "OVAStats collector server ID for replay notifications. Empty disables notifications." );
}

void SV_ReplayReset( void ) {
	Replay_EndSession( "game VM changed" );
	replay.enabled = qfalse;
	replay.raceBoard.key[0] = '\0';
	replay.nextRaceBoardPoll = (unsigned)Sys_Milliseconds();
	memset( &replay.raceNotice, 0, sizeof(replay.raceNotice) );
	memset( raceSeats, 0, sizeof(raceSeats) );
	++replay.raceBoard.generation;
	replay.attempted = qfalse;
	replay.reviewDelay = 0;
	replay.reviewRecording = qfalse;
	replay.eventCount = 0;
	replay.eventOverflow = qfalse;
	replay.cue[0] = replay.matchMvp[0] = replay.matchWeapons[0] = '\0';
	replay.classicSwitch[0] = replay.highlight[0] = '\0';
	replay.roundPresentation[0] = replay.arenaRound[0] = replay.roundMvp[0] = replay.roundWeapons[0] = '\0';
}

void SV_ReplayConfigure( void ) {
	const char *home, *game, *path, *map;
	size_t mapLength;
	SV_ReplayReset();
	SV_ReplayInit(); /* Apply a pending latch at the start of the game VM epoch. */
	game = FS_GetCurrentGameDir();
	if ( !replayEnabled->integer || Q_stricmp( game, DEFAULT_GAME ) ) {
		return;
	}
	home = FS_GetHomePath();
	map = Cvar_VariableString( "mapname" );
	mapLength = strlen( map );
	if ( strlen( home ) + strlen( game ) + 84 >= MAX_OSPATH ||
		!mapLength || mapLength >= MAX_QPATH || map[0] == '/' || map[mapLength - 1] == '/' || strstr( map, "//" ) ||
		strspn( map, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_/-" ) != mapLength ) {
		Com_Printf( "OVA_REPLAY: invalid recording path or map identifier\n" );
		return;
	}
	if ( !Replay_StartWorker() ) {
		Com_Printf( "OVA_REPLAY: cannot start writer\n" );
		return;
	}
	replay.meta.transferName[0]=0;
	/* Dedicated recordings are temporary hand-offs. Operators configure the
	 * map download listener before enabling them. */
	if (com_dedicated->integer && !replayTransferPort->integer) return;
	if (replayTransferPort->integer && (!transferEpoch[0] || transferChecksumFeed != sv.checksumFeed)) {
		if (!Replay_RotateTransfer()) { transferEpoch[0]=0; return; }
		transferChecksumFeed = sv.checksumFeed;
	}
	path = FS_BuildOSPath( home, game, replayTransferPort->integer?"replay-transfer":"replays" );
	Q_strncpyz( replay.meta.path, path, sizeof(replay.meta.path) );
	Q_strncpyz( replay.meta.raceRoot, FS_BuildOSPath( home, game, NULL ), sizeof(replay.meta.raceRoot) );
	Q_strncpyz( replay.meta.map, map, sizeof(replay.meta.map) );
	replay.meta.protocol = com_protocol->integer;
	replay.meta.checksum = sv_mapChecksum->integer;
	replay.meta.limit = replayMaxMiB->integer * 1024 * 1024;
	replay.meta.storageBudget = (uint64_t)replayTotalMiB->integer * 1024 * 1024;
	replay.enabled = qtrue;
}

int SV_ReplayState( int phase, int match, int gametype, int round, int roundStarted ) {
	if ( !replay.enabled || sv.state != SS_GAME || phase < OVA_REPLAY_WAITING || phase > OVA_REPLAY_REVIEW ||
		match < 0 || gametype < 0 || gametype > OVA_REPLAY_MAX_GAMETYPE ||
		round < 0 || round > 65535 || roundStarted < 0 || roundStarted > 65535 ) {
		return 0;
	}
	if ( replay.active && match != replay.match ) {
		Replay_EndSession( "match changed" );
		replay.eventCount = 0;
		replay.eventOverflow = qfalse;
	}
	if ( !replay.active && phase == OVA_REPLAY_LIVE && (!replay.attempted || match != replay.match) ) {
		++replay.serial;
		replay.attempted = qtrue;
		replay.active = qtrue;
		OVA_ReadPolicy( &replay.policy, sv.configstrings[CS_OVA_MODULES] );
		replay.reviewLimit = replay.policy.introMs + replay.policy.matchMvpMs +
			replay.policy.rankMs + replay.policy.scoreMs + OVA_PODIUM_LIMIT_MS;
		replay.beginning = qtrue;
		replay.firstTime = sv.time;
		replay.highlight[0] = '\0';
		replay.highlightQueue[0] = '\0';
		replay.highlightComplete = qfalse;
		memset( replay.playerSince, 0, sizeof(replay.playerSince) );
		memset( replay.raceCuts, 0, sizeof(replay.raceCuts) );
		memset( replay.liveAwardUntil, 0, sizeof(replay.liveAwardUntil) );
		memset( replay.highlights, 0, sizeof(replay.highlights) );
		memset( replay.boardCandidates, 0, sizeof(replay.boardCandidates) );
		memset( replay.boardOrder, 0, sizeof(replay.boardOrder) );
		replay.boardCount = 0;
		memset( replay.roundClips, 0, sizeof(replay.roundClips) );
		replay.completedRound = 0;
		replay.roundToken = 0;
		replay.roundOfferUntil = 0;
		replay.roundStartTime = sv.time;
		replay.reviewDelay = 0;
		replay.reviewRecording = qfalse;
		memset( &replay.bestHighlight, 0, sizeof(replay.bestHighlight) );
		replay.match = match;
		replay.meta.match = match;
		if(replayTransferPort->integer){
			if(!Replay_RandomHex(transferSecret,16)){replay.active=qfalse;return 0;}
			Com_sprintf(replay.meta.transferName,sizeof(replay.meta.transferName),"%s-%u-%s",transferEpoch,replay.serial,transferSecret);
			memset(transferSeats,0,sizeof(transferSeats));
		}
		replay.meta.gametype = gametype;
	}
	if ( roundStarted != replay.roundStarted ) {
		replay.roundStartTime = sv.time;
		replay.roundOfferUntil = 0;
	}
	replay.round = round;
	replay.roundStarted = roundStarted;
	if ( replay.active && (phase == OVA_REPLAY_INTERMISSION || phase == OVA_REPLAY_REVIEW) ) {
		replay.reviewRecording = phase == OVA_REPLAY_REVIEW;
		if ( !replay.intermissionAt ) replay.finishing = qtrue;
	}
	return replay.match == match ? replay.reviewDelay : 0;
}

static ovaReplayEvent_t *Replay_AddEvent( int kind, int time ) {
	ovaReplayEvent_t *event;
	if ( !replay.enabled || sv.state != SS_GAME || (!replay.active && replay.attempted) ) {
		return NULL;
	}
	if ( replay.eventCount == OVA_REPLAY_MAX_EVENTS ) {
		replay.eventOverflow = qtrue;
		return NULL;
	}
	event = &replay.events[replay.eventCount++];
	event->kind = kind;
	event->gameTime = time;
	return event;
}

void SV_ReplayDamage( int time, int attacker, int target, int inflictor, int mod, int health, int armor ) {
	ovaReplayEvent_t *event;
	if ( time < 0 || attacker < 0 || attacker >= MAX_GENTITIES || target < 0 || target >= MAX_CLIENTS ||
		inflictor < 0 || inflictor >= MAX_GENTITIES || mod < 0 || mod > 255 || health < 0 || armor < 0 ||
		(!health && !armor) ) {
		return;
	}
	event = Replay_AddEvent( OVA_REPLAY_DAMAGE, time );
	if ( event ) {
		event->data.damage.attacker = attacker;
		event->data.damage.target = target;
		event->data.damage.inflictor = inflictor;
		event->data.damage.meansOfDeath = mod;
		event->data.damage.healthDamage = health;
		event->data.damage.armorDamage = armor;
	}
}

void SV_ReplayShot( int time, int client, int weapon, const float *muzzle ) {
	ovaReplayEvent_t *event;
	if ( time < 0 || client < 0 || client >= MAX_CLIENTS || weapon < 1 || weapon > OVA_REPLAY_MAX_WEAPON ) {
		return;
	}
	event = Replay_AddEvent( OVA_REPLAY_SHOT, time );
	if ( event ) {
		event->data.shot.client = client;
		event->data.shot.weapon = weapon;
		VectorCopy( muzzle, event->data.shot.muzzle );
		event->data.shot.reserved = 0;
	}
}

void SV_ReplayAward( int time, int client, int award, int count ) {
	ovaReplayEvent_t *event;
	if ( time < 0 || (unsigned)client >= MAX_CLIENTS ||
		(unsigned)award >= OVA_REPLAY_AWARD_TYPES || count < 1 || count > 1000000000 ) return;
	event = Replay_AddEvent( OVA_REPLAY_AWARD, time );
	if ( event ) {
		memset( &event->data.award, 0, sizeof(event->data.award) );
		event->data.award.client = client;
		event->data.award.award = award;
		event->data.award.count = count;
		if ( replayTransferPort->integer && client < sv.maxclients ) {
			const int connection = svs.clients[client].lastConnectTime;
			const int64_t now = sv.time;
			const int64_t budget = OVA_HIGHLIGHT_LIVE_LEAD_MAX - REPLAY_LIVE_MATCH_VOICE_MARGIN;
			if ( replay.liveAwardConnection[client] != connection ) {
				replay.liveAwardConnection[client] = connection;
				replay.liveAwardUntil[client] = 0;
			}
			replay.liveAwardUntil[client] = MIN( now + budget,
				MAX( now, replay.liveAwardUntil[client] ) + REPLAY_LIVE_AWARD_SLOT );
		}
	}
}

static qboolean Replay_PublicConfig( int index ) {
	if ( index >= CS_MODELS && index < CS_MAX ) {
		return qtrue;
	}
	switch ( index ) {
	case CS_MUSIC:
	case CS_MESSAGE:
	case CS_WARMUP:
	case CS_SCORES1:
	case CS_SCORES2:
	case CS_GAME_VERSION:
	case CS_LEVEL_START_TIME:
	case CS_INTERMISSION:
	case CS_FLAGSTATUS:
	case CS_SHADERSTATE:
	case CS_ITEMS:
	case CS_OVA_REPLAY_ROUND:
	case CS_OVA_REPLAY_ARENA_ROUND:
	case CS_OVA_REPLAY_ROUND_MVP:
	case CS_OVA_REPLAY_ROUND_WEAPONS:
	case CS_OVA_REPLAY_MATCH_MVP:
	case CS_OVA_REPLAY_MATCH_WEAPONS:
	case CS_OVA_REPLAY_CUE:
	case CS_OVA_REPLAY_CLASSIC_SWITCH:
	case CS_OVA_REPLAY_HIGHLIGHT:
	case CS_OVA_REPLAY_HIGHLIGHT_QUEUE:
	case CS_OVA_MODULES:
		return qtrue;
	default:
		return qfalse;
	}
}

void SV_ReplayConfigChanged( int index ) {
	if ( replay.active && Replay_PublicConfig( index ) ) {
		replay.dirty[index / 32] |= 1u << (index % 32);
	}
}

static char *Replay_PresentationValue( int index ) {
	switch ( index ) {
	case CS_OVA_REPLAY_ROUND: return replay.roundPresentation;
	case CS_OVA_REPLAY_ARENA_ROUND: return replay.arenaRound;
	case CS_OVA_REPLAY_ROUND_MVP: return replay.roundMvp;
	case CS_OVA_REPLAY_ROUND_WEAPONS: return replay.roundWeapons;
	case CS_OVA_REPLAY_MATCH_MVP: return replay.matchMvp;
	case CS_OVA_REPLAY_MATCH_WEAPONS: return replay.matchWeapons;
	case CS_OVA_REPLAY_CUE: return replay.cue;
	case CS_OVA_REPLAY_CLASSIC_SWITCH: return replay.classicSwitch;
	case CS_OVA_REPLAY_HIGHLIGHT: return replay.highlight;
	case CS_OVA_REPLAY_HIGHLIGHT_QUEUE: return replay.highlightQueue;
	default: return NULL;
	}
}

/* A completed clip indexes the existing archive stream, so it remains
 * available even if its player disconnects before intermission. */
static void Replay_ConsiderHighlight( const char *value ) {
	ovaHighlight_t clip;
	int i, weakest = 0;

	if ( !replay.active ) return;
	if ( !strcmp( value, "complete" ) ) {
		replay.highlightComplete = qtrue;
		return;
	}
	if ( !OVA_HighlightParse( value, strlen(value), &clip ) ||
		 clip.kind == OVA_HIGHLIGHT_ROUND_END || clip.impact != sv.time ||
		 !replay.playerSince[clip.attacker] || sv.time > INT_MAX - 6000 ||
		 replay.playerConnection[clip.attacker] != svs.clients[clip.attacker].lastConnectTime ) return;

	/* Categorise verified events only. Race and end-of-round cuts have
	 * independent entry points and do not participate in the podium. */
	if ( !(replay.policy.flags & OVA_MOD_HIGHLIGHT) ||
		 !(replay.policy.flags & ((OVA_HighlightPairWindow(clip.kind) ||
		     clip.kind == OVA_HIGHLIGHT_MULTIKILL) ? OVA_MOD_SERIES : OVA_MOD_POTM)) ) return;

	/* Expand from the verified shot, bounded by this life, round and the
	 * decoder window. Never pull warmup or a previous occupant into a cut. */
	OVA_HighlightWindow( &clip, MAX( replay.roundStartTime,
		MAX( replay.firstTime, replay.playerSince[clip.attacker] ) ) );
	if ( clip.impact - clip.start < 420 ) return;
	for ( i = 0; i < REPLAY_HIGHLIGHT_CANDIDATES; ++i ) {
		ovaHighlight_t *pending = &replay.highlights[i];
		if ( pending->kind && pending->attacker == clip.attacker && pending->impact == clip.impact ) {
			if ( pending->score >= clip.score ) return;
			weakest = i;
			break;
		}
		if ( replay.highlights[i].score < replay.highlights[weakest].score ) weakest = i;
	}
	if ( clip.score > replay.highlights[weakest].score ) replay.highlights[weakest] = clip;
	if ( replayTransferPort->integer && replay.meta.gametype == REPLAY_ELIMINATION_GAMETYPE &&
		 replay.roundStarted > replay.completedRound && clip.start >= replay.roundStartTime ) {
		const unsigned slot = replay.roundStarted & 1;
		ovaHighlight_t *best = &replay.roundClips[slot].cut;
		if ( replay.roundClips[slot].number != replay.roundStarted || clip.score > best->score ) {
			replay.roundClips[slot].number = replay.roundStarted;
			*best = clip;
		}
	}
}

static qboolean Replay_BoardOverlap( const ovaHighlight_t *a, const ovaHighlight_t *b ) {
	if ( !a->kind || !b->kind ) return qfalse;
	/* Collapse a burst, including different viewpoints of the same fight. */
	if ( abs( a->impact - b->impact ) < 1300 &&
		 (a->attacker == b->attacker || a->attacker == b->victim ||
		  a->victim == b->attacker || a->victim == b->victim) ) return qtrue;
	return a->attacker == b->attacker && a->start <= b->impact && b->start <= a->impact;
}

static int Replay_BoardBaseWeight( const ovaHighlight_t *clip ) {
	/* The writer stores immutable file ranges for runners-up, not whole
	 * buffers, so an early exceptional frag never needs to expire. */
	return clip->kind ? MAX( 1, clip->score ) : 0;
}

static void Replay_RememberBoardCut( const ovaHighlight_t *clip ) {
	int weakest = 0, i;
	for ( i = 0; i < REPLAY_BOARD_CANDIDATES; ++i ) {
		ovaHighlight_t *current = &replay.boardCandidates[i];
		if ( current->kind && current->attacker == clip->attacker && current->impact == clip->impact ) {
			if ( clip->score > current->score ) *current = *clip;
			return;
		}
		if ( Replay_BoardBaseWeight( current ) < Replay_BoardBaseWeight( &replay.boardCandidates[weakest] ) ) weakest = i;
	}
	if ( Replay_BoardBaseWeight( clip ) > Replay_BoardBaseWeight( &replay.boardCandidates[weakest] ) )
		replay.boardCandidates[weakest] = *clip;
}

static int Replay_BoardWeight( const ovaHighlight_t *clip, const ovaHighlight_t *first ) {
	const ovaHighlight_t *winner = &replay.bestHighlight;
	if ( !clip->kind || Replay_BoardOverlap( clip, winner ) ||
		 (first && Replay_BoardOverlap( clip, first )) ) return 0;
	return Replay_BoardBaseWeight( clip ) * 8 +
		(clip->attacker != winner->attacker && (!first || clip->attacker != first->attacker) ? 2 : 0) +
		(clip->kind != winner->kind && (!first || clip->kind != first->kind) ? 1 : 0);
}

static void Replay_FinalizeBoardQueue( void ) {
	ovaHighlight_t chosen[OVA_HIGHLIGHT_BOARD_COUNT];
	int count = 0, bestWeight = 0;
	/* Evaluate the two remaining places together. A single high-scoring
	 * exchange can overlap two independent cuts. Prefer a complete podium
	 * of valid scenes, then total score, with variety breaking ties. */
	for ( int i = 0; i < REPLAY_BOARD_CANDIDATES; ++i ) {
		const ovaHighlight_t *a = &replay.boardCandidates[i];
		int weight = Replay_BoardWeight( a, NULL );
		if ( !weight ) continue;
		if ( count < 2 && (weight > bestWeight ||
			 (weight == bestWeight && a->impact < chosen[0].impact)) ) {
			chosen[0] = *a;
			count = 1;
			bestWeight = weight;
		}
		for ( int j = i + 1; j < REPLAY_BOARD_CANDIDATES; ++j ) {
			const ovaHighlight_t *b = &replay.boardCandidates[j];
			int other = Replay_BoardWeight( b, a );
			if ( !other || (count == 2 && weight + other <= bestWeight) ) continue;
			int swap = b->score > a->score || (b->score == a->score && b->impact < a->impact);
			chosen[0] = swap ? *b : *a;
			chosen[1] = swap ? *a : *b;
			count = 2;
			bestWeight = weight + other;
		}
	}
	replay.highlightQueue[0] = '\0';
	for ( int i = 0; i < count; ++i ) {
		char text[OVA_HIGHLIGHT_TEXT];
		replay.boardOrder[i] = chosen[i];
		OVA_HighlightFormat( text, sizeof(text), &chosen[i] );
		if ( i ) Q_strcat( replay.highlightQueue, sizeof(replay.highlightQueue), "|" );
		Q_strcat( replay.highlightQueue, sizeof(replay.highlightQueue), text );
	}
	replay.boardCount = count;
	if ( count ) SV_ReplayConfigChanged( CS_OVA_REPLAY_HIGHLIGHT_QUEUE );
}

static void Replay_CheckHighlights( qboolean finishing ) {
	unsigned i;
	for ( i = 0; i < (unsigned)sv.maxclients; ++i ) {
		const client_t *client = &svs.clients[i];
		const playerState_t *ps = SV_GameClientNum( i );
		if ( client->state != CS_ACTIVE || ps->clientNum != (int)i || ps->pm_type != PM_NORMAL ) {
			replay.playerSince[i] = 0;
		} else if ( !replay.playerSince[i] || replay.playerConnection[i] != client->lastConnectTime ) {
			replay.playerSince[i] = sv.time;
			replay.playerConnection[i] = client->lastConnectTime;
		}
	}
	for ( i = 0; i < REPLAY_HIGHLIGHT_CANDIDATES; ++i ) {
		ovaHighlight_t *clip = &replay.highlights[i];
		if ( !clip->kind ) continue;
		/* A death or intermission can shorten the tail, but must not throw
		 * away the last scored kill. Never follow a re-used client slot. */
		if ( finishing || !replay.playerSince[clip->attacker] )
			clip->end = MIN( clip->end, sv.time );
		if ( replay.playerConnection[clip->attacker] != svs.clients[clip->attacker].lastConnectTime ||
			 replay.playerSince[clip->attacker] > clip->start || clip->end <= clip->impact ) {
			memset( clip, 0, sizeof(*clip) );
		} else if ( sv.time >= clip->end ) {
			Replay_RememberBoardCut( clip );
			if ( !replay.bestHighlight.kind || clip->score > replay.bestHighlight.score ||
				 (clip->score == replay.bestHighlight.score && clip->impact < replay.bestHighlight.impact) )
				replay.bestHighlight = *clip;
			memset( clip, 0, sizeof(*clip) );
		}
	}
	if ( finishing && replay.highlightComplete && replay.bestHighlight.kind ) {
		const ovaHighlight_t *clip = &replay.bestHighlight;
		OVA_HighlightFormat( replay.highlight, sizeof(replay.highlight), clip );
		SV_ReplayConfigChanged( CS_OVA_REPLAY_HIGHLIGHT );
		Com_DPrintf( "OVA archival highlight: %s\n", replay.highlight );
		Replay_FinalizeBoardQueue();
	}
}

void SV_ReplayRaceFinish( int seat, int start, int end,
		const char *dir, const char *board, const char *player ) {
	const client_t *client = &svs.clients[seat];
	replayRaceCut_t *cut = &replay.raceCuts[seat];
	if ( !replayTransferPort->integer || !replay.active || replay.meta.gametype != REPLAY_RACE_GAMETYPE ||
		 !replay.playerSince[seat] || replay.playerSince[seat] > start ||
		 replay.playerConnection[seat] != client->lastConnectTime || start >= end ) return;
	cut->seat = seat;
	cut->connection = client->lastConnectTime;
	cut->challenge = client->challenge;
	cut->start = start;
	cut->end = end;
	Q_strncpyz( cut->dir, dir, sizeof(cut->dir) );
	Q_strncpyz( cut->board, board, sizeof(cut->board) );
	Q_strncpyz( cut->player, player, sizeof(cut->player) );
}

void SV_ReplayRaceBoard( const char *dir, const char *board ) {
	if ( !replay.enabled || !replayTransferPort->integer ||
		 (!strcmp( replay.raceBoard.dir, dir ) && !strcmp( replay.raceBoard.key, board )) ) return;
	Q_strncpyz( replay.raceBoard.dir, dir, sizeof(replay.raceBoard.dir) );
	Q_strncpyz( replay.raceBoard.key, board, sizeof(replay.raceBoard.key) );
	++replay.raceBoard.generation;
	memset( &replay.raceNotice, 0, sizeof(replay.raceNotice) );
	++raceOfferGeneration;
}

static void Replay_CompleteRound( void ) {
	const int round = replay.roundStarted;
	const unsigned slot = round & 1;
	ovaHighlight_t *cut = &replay.roundClips[slot].cut;
	int i;

	if ( !replay.active || !replayTransferPort->integer || replay.meta.gametype != REPLAY_ELIMINATION_GAMETYPE ||
		 round <= replay.completedRound || sv.time > INT_MAX - REPLAY_ROUND_OFFER_MSEC ) return;
	/* Seal and transfer during the result screen so the client can initialize
	 * the replay VM before players regain control. */
	if ( !++nextRoundToken ) ++nextRoundToken;
	replay.roundToken = nextRoundToken;
	replay.roundOfferUntil = sv.time + REPLAY_ROUND_OFFER_MSEC;
	replay.completedRound = round;
	if ( replay.roundClips[slot].number == round && cut->kind ) return;

	/* A quiet round still has a recorded closing view. Use the longest
	 * continuously active player when no scored combat clip qualified. */
	replay.roundClips[slot].number = round;
	memset( cut, 0, sizeof(*cut) );
	for ( i = 0; i < sv.maxclients; ++i ) {
		const int since = replay.playerSince[i];
		const int start = MAX( replay.roundStartTime, MAX( since, sv.time - 4600 ) );
		if ( !since || svs.clients[i].state != CS_ACTIVE ||
			 replay.playerConnection[i] != svs.clients[i].lastConnectTime ||
			 sv.time - start < 100 || (cut->kind && start >= cut->start) ) continue;
		*cut = (ovaHighlight_t){ OVA_HIGHLIGHT_ROUND_END, i, i, start, sv.time, sv.time + 1250, 0, 0, 0 };
	}
	/* Unscored views belong to the arena boards only, never the podium. */
}

void SV_ReplayPresentationConfig( int index, const char *value ) {
	char *current;
	size_t length, capacity;
	if ( !replay.enabled || !value ) return;
	if ( index == CS_OVA_REPLAY_HIGHLIGHT ) {
		Replay_ConsiderHighlight( value );
		return;
	}
	if ( index == CS_OVA_REPLAY_HIGHLIGHT_QUEUE ) return;
	if ( !(current = Replay_PresentationValue( index )) ) return;
	length = strlen( value );
	capacity = index == CS_OVA_REPLAY_ROUND ? sizeof(replay.roundPresentation) :
		index == CS_OVA_REPLAY_CLASSIC_SWITCH ? sizeof(replay.classicSwitch) : MAX_STRING_CHARS;
	if ( length >= capacity || !strcmp( current, value ) ) return;
	if ( index == CS_OVA_REPLAY_CLASSIC_SWITCH ) {
		if ( !OVA_ReplayClassicSwitchValid( value, length ) ) return;
	} else if ( index != CS_OVA_REPLAY_ROUND && !OVA_ReplayPresentationValid( index, value, length ) ) {
		return;
	}
	memcpy( current, value, length + 1 );
	if ( index == CS_OVA_REPLAY_ARENA_ROUND && length ) Replay_CompleteRound();
	SV_ReplayConfigChanged( index );
}

static qboolean Replay_CaptureConfig( replayFrame_t *frame ) {
	int index;
	const qboolean key = (frame->flags & REPLAY_KEY) != 0;
	frame->configCount = 0;
	frame->configBytes = 0;

	for ( index = 0; index < CS_OVA_CAPTURE_END; ++index ) {
		const char *value;
		size_t len;
		byte *dst;
		char appearance[MAX_INFO_STRING];
		if ( key ? !Replay_PublicConfig( index ) : !(replay.dirty[index / 32] & (1u << (index % 32))) ) {
			continue;
		}
		/* Policy is immutable for the map. Emit only a validated, non-stock
		 * override on keyframes. Legacy recordings keep their existing layout. */
		if ( index == CS_OVA_MODULES ) {
			static const ovaModulePolicy_t defaults = OVA_POLICY_DEFAULT;
			if ( !key || !memcmp( &replay.policy, &defaults, sizeof(defaults) ) ) continue;
			Com_sprintf( appearance, sizeof(appearance), "1 %i %i %i %i %i %i %i %i",
				replay.policy.flags, replay.policy.roundMvpMs, replay.policy.matchMvpMs,
				replay.policy.rankMs, replay.policy.introMs, replay.policy.scoreMs,
				replay.policy.board, replay.policy.accuracy );
			value = appearance;
		} else {
			value = Replay_PresentationValue( index );
		}
		if ( !value ) value = sv.configstrings[index];
		if ( !value || (key && !*value) ) {
			continue;
		}
		if ( index >= CS_PLAYERS && index < CS_PLAYERS + MAX_CLIENTS ) {
			static const char *const keys[] = {
				"n", "t", "model", "hmodel", "g_redteam", "g_blueteam",
				"c1", "c2", "hc", "w", "l", "tt", "tl", "pc", "g", "skill", "bi", "ov", "cl", "os", "op"
			};
			unsigned i;
			if ( strlen( value ) >= MAX_INFO_STRING ) {
				return qfalse;
			}
			appearance[0] = '\0';
			for ( i = 0; i < ARRAY_LEN( keys ); ++i ) {
				Info_SetValueForKey( appearance, keys[i], Info_ValueForKey( value, keys[i] ) );
			}
			value = appearance;
		}
		len = strlen( value );
		if ( len + 4 > sizeof(frame->config) - frame->configBytes ) {
			return qfalse;
		}
		dst = Replay_Put16( frame->config + frame->configBytes, index );
		dst = Replay_Put16( dst, (unsigned)len );
		memcpy( dst, value, len );
		frame->configBytes += (unsigned)len + 4;
		++frame->configCount;
	}
	memset( replay.dirty, 0, sizeof(replay.dirty) );
	return qtrue;
}

static void Replay_ScheduleHighlight( void ) {
	int i;
	replay.intermissionAt = sv.time;
	replay.highlightStartAt = (int64_t)sv.time + (replay.reviewRecording ?
		replay.policy.introMs + replay.policy.matchMvpMs + replay.policy.rankMs + OVA_HIGHLIGHT_TITLE_LEAD_MS : REPLAY_HIGHLIGHT_LEAD);
	/* Allow queued live rewards and match speech to clear before a shared start.
	 * Clients still check their actual locally loaded voices before playing. */
	for ( i = 0; i < sv.maxclients; ++i ) {
		const client_t *client = &svs.clients[i];
		if ( client->state == CS_ACTIVE && replay.liveAwardConnection[i] == client->lastConnectTime ) {
			replay.highlightStartAt = MAX( replay.highlightStartAt,
				replay.liveAwardUntil[i] + REPLAY_LIVE_MATCH_VOICE_MARGIN );
		}
	}
	Com_DPrintf( "OVA_LIVE_HIGHLIGHT_SCHEDULE intermission=%i lead=%i\n",
		replay.intermissionAt, (int)(replay.highlightStartAt - sv.time) );
}

static void Replay_OfferParticipant( unsigned i, client_t *client ) {
	const int pending = client->reliableSequence - client->reliableAcknowledge;
	const int64_t startAt = replay.highlightStartAt;
	if ( pending > MAX_RELIABLE_COMMANDS - 5 ) return;
	if ( !transferSeats[i].issued || transferSeats[i].challenge != client->challenge ||
		 transferSeats[i].connected != client->lastConnectTime ) {
		transferSeats[i].issued = qtrue;
		transferSeats[i].offered = qfalse;
		transferSeats[i].lastRound = 0;
		transferSeats[i].playedRound = 0;
		transferSeats[i].challenge = client->challenge;
		transferSeats[i].connected = client->lastConnectTime;
		SV_SendServerCommand( client, "ova_replay_ticket %d %u %s", replayTransferPort->integer, replay.serial, transferSecret );
	}
	if ( !replay.finishing && !replay.intermissionAt && replay.roundOfferUntil > sv.time &&
		 replay.roundToken && Replay_Load( &replayQueue.roundPublished ) == replay.roundToken &&
		 transferSeats[i].lastRound != replay.completedRound &&
		 !strcmp( Info_ValueForKey( client->userinfo, "cl_ovaRoundReplay" ), "1" ) ) {
		transferSeats[i].lastRound = replay.completedRound;
		Com_DPrintf( "OVA_ROUND_REPLAY_OFFER round=%d client=%u at=%d\n", replay.completedRound, i, sv.time );
		SV_SendServerCommand( client, "ova_replay_round %u %d %d %d",
			replay.serial, replay.meta.match, replay.completedRound, replay.roundOfferUntil );
	}
	if ( !replay.finishing && !replay.intermissionAt && replay.completedRound > 0 &&
		 replay.roundStarted == replay.completedRound + 1 && transferSeats[i].lastRound == replay.completedRound &&
		 transferSeats[i].playedRound != replay.completedRound ) {
		transferSeats[i].playedRound = replay.completedRound;
		SV_SendServerCommand( client, "ova_replay_round_play %d", replay.completedRound );
	}
	if ( transferSeats[i].offered || (!replay.finishing && !replay.intermissionAt) ) return;
	/* Offer ranked clips only when the existing countdown can represent their start. */
	if ( startAt - sv.time > OVA_HIGHLIGHT_LIVE_LEAD_MAX ) return;
	if ( replay.intermissionAt && replay.highlight[0] && startAt <= INT_MAX && startAt - sv.time >= 250 &&
		 !strcmp( Info_ValueForKey( client->userinfo, "cl_ovaLiveHighlights" ), "1" ) ) {
		SV_SendServerCommand( client, "ova_replay_highlight %u %d %d", replay.serial, replay.meta.match, (int)startAt );
		/* New clients use the same two validated ranges for full screen.
		 * Earlier clients ignore the extra argument and keep the winner. */
		SV_SendServerCommand( client, "ova_replay_arena %u %d %d top3", replay.serial, replay.meta.match, replay.boardCount );
	}
	SV_SendServerCommand( client, "ova_replay_ready %u", replay.serial );
	transferSeats[i].offered = qtrue;
}

void SV_ReplayCapture( void ) {
	replayFrame_t *frame;
	unsigned i, failed;
	qboolean finish = qfalse;

	if ( !replay.enabled ) {
		return;
	}
	if ( !replay.active || !sv.gentities || !sv.gameClients ) {
		replay.eventCount = 0;
		replay.eventOverflow = qfalse;
		return;
	}
	failed = Replay_Load( &replayQueue.failedSerial );
	if ( failed == replay.serial || replay.eventOverflow ) {
		Replay_Abort( failed == replay.serial ? "writer unavailable" : "event limit" );
		return;
	}
	if ( replay.intermissionAt ) {
		const int tail = replay.boardCount ? REPLAY_BOARD_INTERMISSION_TAIL : REPLAY_INTERMISSION_TAIL;
		finish = replay.reviewRecording ? sv.time - replay.intermissionAt >= replay.reviewLimit :
			sv.time >= MAX( (int64_t)replay.intermissionAt + tail, replay.highlightStartAt + OVA_HIGHLIGHT_MAX_MSEC );
	}
	frame = Replay_Reserve( replay.finishing || finish );
	if ( !frame ) {
		Replay_EndSession( "writer queue saturated" );
		return;
	}
	frame->flags = 0;
	if ( replay.beginning ) {
		frame->flags = REPLAY_BEGIN | REPLAY_KEY;
		frame->meta = replay.meta;
	} else if ( sv.time - replay.lastKey >= OVA_REPLAY_KEY_MSEC ) {
		frame->flags = REPLAY_KEY;
	}
	frame->serial = replay.serial;
	frame->time = sv.time;
	frame->raceCutCount = 0;
	if ( replay.meta.gametype == REPLAY_RACE_GAMETYPE ) frame->raceBoard = replay.raceBoard;
	frame->round = replay.round;
	frame->roundStarted = replay.roundStarted;
	frame->roundCuts[0] = replay.roundClips[0].cut;
	frame->roundCuts[1] = replay.roundClips[1].cut;
	frame->completedRound = replay.completedRound;
	frame->roundToken = 0;
	if ( !replay.intermissionAt && !replay.finishing && replay.roundOfferUntil > sv.time &&
		 replay.roundToken && frame->roundCuts[frame->completedRound & 1].kind &&
		 frame->roundCuts[frame->completedRound & 1].end <= sv.time &&
		 Replay_Load( &replayQueue.roundPublished ) != replay.roundToken ) {
		frame->roundToken = replay.roundToken;
	}
	if ( frame->flags & REPLAY_KEY ) {
		replay.lastKey = sv.time;
	}
	if ( !replay.intermissionAt ) {
		if ( replay.policy.flags & OVA_MOD_HIGHLIGHT ) Replay_CheckHighlights( replay.finishing );
	}
	else frame->flags |= REPLAY_TAIL;
	if ( replay.finishing ) {
		frame->flags |= REPLAY_CLIPS;
		if ( replayTransferPort->integer && replay.highlight[0] ) {
			Replay_ScheduleHighlight();
			if ( replay.reviewRecording )
				replay.reviewDelay = OVA_HIGHLIGHT_TITLE_LEAD_MS + OVA_PODIUM_GRACE_MS +
					OVA_HIGHLIGHT_MAX_MSEC + replay.boardCount * (OVA_PODIUM_GAP_MS + OVA_HIGHLIGHT_MAX_MSEC);
		} else if ( replay.reviewRecording ) {
			replay.intermissionAt = sv.time;
			replay.highlightStartAt = 0;
		} else {
			finish = qtrue;
		}
	}
	if ( finish ) {
		frame->flags |= REPLAY_FINISH;
		if ( !replayTransferPort->integer && SV_MatchArchiveCanOfferReplay( replay.match ) ) frame->flags |= REPLAY_OFFER;
	}
	frame->highlight = replay.bestHighlight;
	if ( replayTransferPort->integer ) {
		memcpy( frame->boardCandidates, replay.boardCandidates, sizeof(frame->boardCandidates) );
		if ( replay.finishing ) memcpy( frame->boardOrder, replay.boardOrder, sizeof(frame->boardOrder) );
	} else {
		memset( frame->boardCandidates, 0, sizeof(frame->boardCandidates) );
		if ( replay.finishing ) memset( frame->boardOrder, 0, sizeof(frame->boardOrder) );
	}
	if ( replay.finishing && !replay.highlight[0] ) frame->highlight.kind = 0;
	if ( !Replay_CaptureConfig( frame ) ) {
		Replay_Abort( "public configuration size limit" );
		return;
	}

	memset( frame->hasPlayer, 0, sizeof(frame->hasPlayer) );
	for ( i = 0; i < (unsigned)sv.maxclients; ++i ) {
		if ( svs.clients[i].state == CS_ACTIVE ) {
			client_t *client=&svs.clients[i];
			if ( replayTransferPort->integer && client->netchan.remoteAddress.type != NA_BOT )
				Replay_OfferParticipant( i, client );
			if ( replayTransferPort->integer && replay.meta.gametype == REPLAY_RACE_GAMETYPE )
				Replay_OfferRaceBoard( i, client );
			frame->hasPlayer[i] = 1;
			frame->players[i] = *SV_GameClientNum( i );
		}
		if ( replay.raceCuts[i].end && replay.raceCuts[i].end <= frame->time ) {
			const replayRaceCut_t *cut = &replay.raceCuts[i];
			if ( frame->hasPlayer[i] && cut->connection == svs.clients[i].lastConnectTime &&
				 cut->challenge == svs.clients[i].challenge &&
				 frame->players[i].clientNum == (int)i )
				frame->raceCuts[frame->raceCutCount++] = *cut;
			replay.raceCuts[i].end = 0;
		}
	}
	frame->entityCount = 0;
	for ( i = 0; i < (unsigned)sv.num_entities && i < ENTITYNUM_MAX_NORMAL; ++i ) {
		const sharedEntity_t *ent = SV_GentityNum( i );
		if ( ent->r.linked && !(ent->r.svFlags & (SVF_NOCLIENT | SVF_SINGLECLIENT | SVF_NOTSINGLECLIENT | SVF_CLIENTMASK)) ) {
			entityState_t *state = &frame->entities[frame->entityCount++];
			*state = ent->s;
			state->number = i;
		}
	}
	frame->eventCount = replay.eventCount;
	memcpy( frame->events, replay.events, frame->eventCount * sizeof(frame->events[0]) );
	replay.eventCount = 0;
	replay.beginning = qfalse;
	if ( finish ) {
		replay.active = qfalse;
		replay.intermissionAt = 0;
	}
	replay.finishing = qfalse;
	Replay_Submit();
}

static void Replay_NotifyPublished( void ) {
	unsigned read = Replay_Load( &replayQueue.noticeRead );
	unsigned write = Replay_Load( &replayQueue.noticeWrite );
	unsigned firstPending = write;
	const char *server;
	size_t length;

	if ( read == write ) return;
	server = replayStatsServer->string;
	length = strlen( server );

	/* Only use the identifier syntax accepted by the collector and client. */
	if ( !length || length > 48 || server[0] == '-' ||
		strspn( server, "abcdefghijklmnopqrstuvwxyz0123456789-" ) != length ||
		sv.state != SS_GAME || Replay_Load( &replayQueue.stopping ) ) {
		Replay_Store( &replayQueue.noticeRead, write );
		return;
	}

	for ( ; read != write; ++read ) {
		int i;
		int *slot = &replayQueue.notices[read % REPLAY_NOTICE_CAPACITY];
		int match = *slot;
		int status;
		if ( !match ) continue;
		status = SV_MatchArchiveReplayStatus( match );
		if ( !status ) {
			if ( firstPending == write ) firstPending = read;
			continue;
		}
		*slot = 0;
		if ( status < 0 ) continue;

		for ( i = 0; i < sv.maxclients; ++i ) {
			client_t *client = &svs.clients[i];
			if ( client->state != CS_ACTIVE || client->netchan.remoteAddress.type == NA_BOT ||
				client->reliableSequence - client->reliableAcknowledge >= MAX_RELIABLE_COMMANDS - 1 ) {
				continue;
			}
			if ( !strcmp( Info_ValueForKey( client->userinfo, "cl_replayDownloadSupported" ), "1" ) ||
				!strcmp( Info_ValueForKey( client->userinfo, "cl_replayAutoDownload" ), "1" ) ) {
				SV_SendServerCommand( client, "ova_replay_offer %s %d", server, match );
			} else {
				SV_SendServerCommand( client, "printChat \"Replay saved for match %d (%s). Once listed in OVAStats, use Download Match in Replays.\n\"",
					match, server );
			}
		}
	}
	Replay_Store( &replayQueue.noticeRead, firstPending );
}

static void Replay_PollRaceSpectators( void ) {
	replayFrame_t *frame;
	unsigned i, now;
	qboolean connected = qfalse;
	if ( replay.active || !replay.enabled || !replay.raceBoard.key[0] || sv.state != SS_GAME ) return;
	now = (unsigned)Sys_Milliseconds();
	if ( (int)(now - replay.nextRaceBoardPoll) < 0 ) return;
	replay.nextRaceBoardPoll = now + REPLAY_PUBLICATION_RETRY_MS;
	for ( i = 0; i < (unsigned)sv.maxclients; ++i ) {
		client_t *client = &svs.clients[i];
		if ( client->state != CS_ACTIVE || client->netchan.remoteAddress.type == NA_BOT ) continue;
		Replay_OfferRaceBoard( i, client );
		connected = qtrue;
	}
	if ( !connected || !(frame = Replay_Reserve( qfalse )) ) return;
	frame->flags = REPLAY_RACE_BOARD_POLL;
	frame->meta = replay.meta;
	frame->meta.gametype = REPLAY_RACE_GAMETYPE;
	frame->raceBoard = replay.raceBoard;
	Replay_Submit();
}

void SV_ReplayPoll( void ) {
	unsigned failed, published, deferred, untracked;
	if ( !replayQueue.frames ) {
		return;
	}
	Replay_ReceiveRaceNotice();
	Replay_PollRaceSpectators();
	failed = Replay_Load( &replayQueue.failedSerial );
	if ( failed && failed != replay.lastFailure ) {
		replay.lastFailure = failed;
		Com_Printf( "OVA_REPLAY: writer failed for session %u (storage or size limit)\n", failed );
	}
	published = Replay_Load( &replayQueue.published );
	if ( published != replay.lastPublished ) {
		replay.lastPublished = published;
		Com_Printf( "OVA_REPLAY: %u completed recording(s) in this process\n", published );
	}
	Replay_NotifyPublished();
	deferred = Replay_Load( &replayQueue.publicationDeferred );
	if ( deferred != replay.lastPublicationDeferred ) {
		replay.lastPublicationDeferred = deferred;
		Com_Printf( "OVA_REPLAY: %u sealed recording(s) queued for publication retry\n", deferred );
	}
	untracked = Replay_Load( &replayQueue.publicationUntracked );
	if ( untracked != replay.lastPublicationUntracked ) {
		replay.lastPublicationUntracked = untracked;
		Com_Printf( "OVA_REPLAY: %u sealed recording(s) require offline publication recovery\n", untracked );
	}
	if ( replay.abortReason ) {
		Com_Printf( "OVA_REPLAY: incomplete session %u (%s)\n", replay.abortedSerial, replay.abortReason );
		replay.abortReason = NULL;
	}
}

void SV_ReplayShutdown( void ) {
	unsigned start;
	if ( !replayQueue.frames ) {
		return;
	}
	SV_ReplayReset();
	Replay_Store( &replayQueue.stopping, 1 );
	Replay_Wake();
	/* Process exit can wait briefly. Map changes and ticks never wait. */
	start = (unsigned)Sys_Milliseconds();
	while ( !Replay_Load( &replayQueue.stopped ) && (unsigned)Sys_Milliseconds() - start < 2000u ) {
#ifdef _WIN32
		Sleep( 1 );
#else
		const struct timespec delay = { 0, 1000000 };
		nanosleep( &delay, NULL );
#endif
	}
	if ( Replay_Load( &replayQueue.stopped ) ) {
		SV_ReplayPoll();
#ifdef _WIN32
		CloseHandle( replayWake );
#else
		sem_destroy( &replayWake );
#endif
		free( replayQueue.frames );
		replayQueue.frames = NULL;
	}
}
