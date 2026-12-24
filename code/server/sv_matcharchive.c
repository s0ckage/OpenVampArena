/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "server.h"
#include "../qcommon/ova_race_ghost.h"
#include "../../gamecode/code/qcommon/ova_admin_store.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <process.h>
#else
#include <dirent.h>
#include <pthread.h>
#include <semaphore.h>
#include <sys/file.h>
#include <time.h>
#include <unistd.h>
#endif

#include "../../gamecode/code/game/ova_runtime119_rule_sha256.inc"
#include "../../gamecode/code/game/ova_runtime119_race_record_codec.h"
#include "../../gamecode/code/game/ova_beta090_race_top8.h"
#define OVA_RANK_BANK_CODEC
#include "../../gamecode/code/qcommon/ova_rank_store.h"
#include "../../gamecode/code/game/ova_beta090_award_catalog.h"
#include "../../gamecode/code/game/ova_award_wire.h"
#define OVA_COMM_STORE_CODEC
#include "../../gamecode/code/qcommon/ova_comm_store.h"

#define ARCHIVE_QUEUE_SIZE 512
/* Preserve one entry for closing an incomplete match without a rating commit. */
#define ARCHIVE_QUEUE_NORMAL_LIMIT (ARCHIVE_QUEUE_SIZE - 1)
#define ARCHIVE_REPLAY_REJECTED (1u << 31)
#define AWARD_QUEUE_SIZE 512
#define COMM_QUEUE_SIZE 128
#define PROFILE_DELTA 2
#define PROFILE_JOURNAL_HEADER 12
#define PROFILE_ENTRY_HEADER 72
#define PROFILE_JOURNAL_BYTES( count, bytes ) (PROFILE_JOURNAL_HEADER + (count) * (PROFILE_ENTRY_HEADER + (bytes)) + 64)
#define ARCHIVE_RECORD_BYTES 6144
#define ARCHIVE_RECORD_LIMIT 16384
#define ARCHIVE_ID_BATCH 32
#define ARCHIVE_COUNTER_BYTES 72
#define ARCHIVE_ID_LIMIT 2147483646
#define ARCHIVE_MAGIC 20261006u
#define RANK_MAGIC 11927u
#define RANK_PATH_BYTES 200
/* v1/<64-char pool>/<64-char identity>.0.dat */
#define RANK_BANK_RELATIVE_LENGTH (3 + 65 + 70)
#define RACE_RECORD_PATH_BYTES 221
#define RACE_READ_SLOTS 128
#define RACE_READ_RETRY_MSEC 1000
/* Internal WAL item, not a GAME match terminal or a public OVAStats record. */
#define ARCHIVE_RACE_RECORD (OVA_ARCHIVE_RANKED_COMPLETE + 1)
#define ARCHIVE_RACE_FINISH (ARCHIVE_RACE_RECORD + 1)
#include "../qcommon/ova_generated_map.h"
#define RACE_RECORD_MAX_BYTES ((ARCHIVE_RECORD_BYTES - RACE_RECORD_PATH_BYTES) / 2)
#ifdef _WIN32
/* Include space for the publication suffix up to the narrow Win32 path limit.
 * The final rank name still has to fit the engine's OS path buffer. */
#define ARCHIVE_PARTIAL_PATH_BYTES MAX_PATH
#else
#define ARCHIVE_PARTIAL_PATH_BYTES MAX_OSPATH
#endif
#define ARCHIVE_BATCH_SIZE 16
#define ARCHIVE_BATCH_HEADER 16
#define ARCHIVE_BATCH_RECORD 24
#define ARCHIVE_BATCH_SEAL 64
#define ARCHIVE_BATCH_BYTES (ARCHIVE_BATCH_HEADER + ARCHIVE_QUEUE_SIZE * \
	(ARCHIVE_BATCH_RECORD + ARCHIVE_RECORD_BYTES) + ARCHIVE_BATCH_SEAL)

typedef struct {
	int match, sequence, bytes, terminal, rankKind, rankMatch;
	char data[ARCHIVE_RECORD_BYTES];
} archiveRecord_t;

/* Byte-only WAL payload. Keep native padding and endianness out of the wire. */
typedef struct {
	char personal[RACE_RECORD_PATH_BYTES], top[RACE_RECORD_PATH_BYTES];
	char key[65], board[65], player[65], name[OVA_NAME_PERSIST_CAPACITY];
	byte route[4], elapsed[4];
} raceFinish_t;

#ifdef _WIN32
typedef volatile LONG archiveAtomic_t;
static HANDLE archiveWake, archiveLock = INVALID_HANDLE_VALUE;
static unsigned Archive_Load( archiveAtomic_t *value ) {
	return (unsigned)InterlockedCompareExchange( value, 0, 0 );
}
static void Archive_Store( archiveAtomic_t *value, unsigned next ) {
	InterlockedExchange( value, (LONG)next );
}
#else
typedef unsigned archiveAtomic_t;
static sem_t archiveWake;
static int archiveLock = -1;
static unsigned Archive_Load( archiveAtomic_t *value ) {
	return __atomic_load_n( value, __ATOMIC_ACQUIRE );
}
static void Archive_Store( archiveAtomic_t *value, unsigned next ) {
	__atomic_store_n( value, next, __ATOMIC_RELEASE );
}
#endif

static struct {
	archiveRecord_t *records;
	char directory[MAX_OSPATH], rankDirectory[MAX_OSPATH], raceRoot[MAX_OSPATH];
	archiveAtomic_t head, tail, applied, stopping, stopped, ready;
	archiveAtomic_t nextId, reservedId;
	archiveAtomic_t nextRankId, reservedRankId, rankRequested, rankReadReady, rankCommitted, rankRejected;
	archiveAtomic_t ioError, completed, aborted;
	archiveAtomic_t replayOutcomes[ARCHIVE_QUEUE_SIZE];
} archiveQueue;

/* The server thread owns these counters and the current QVM's producer state. */
static int archiveMatch, archiveSequence, archiveTerminal;

typedef struct {
	int port, bank;
	char key[65];
	byte *wire;
} profileRecord_t;

typedef struct profileStore_s profileStore_t;
typedef struct {
	const char *folder, *journal;
	unsigned capacity, bytes, magic;
	qboolean (*validate)( int bank, const byte *wire );
	qboolean (*merge)( const profileStore_t *store, const profileRecord_t *delta, profileRecord_t *result );
} profileFormat_t;

struct profileStore_s {
	const profileFormat_t *format;
	profileRecord_t *records;
	byte *payload, *journalWire;
	profileRecord_t prepared;
	char directory[MAX_OSPATH], journal[MAX_OSPATH];
	archiveAtomic_t head, tail, durable, ready, ioError;
	/* Only the worker accesses this state. A nonzero byte count is an unfinished commit. */
	unsigned generation, journalBytes, start, end;
	qboolean journalPrepared, deltaPrepared;
};

static qboolean Award_ValidRecord( int bank, const byte *wire );
static qboolean Award_MergeDelta( const profileStore_t *store, const profileRecord_t *delta, profileRecord_t *result );
static qboolean Comm_ValidRecord( int bank, const byte *wire );
static qboolean Comm_MergeDelta( const profileStore_t *store, const profileRecord_t *delta, profileRecord_t *result );

static const profileFormat_t awardFormat = {
	"ova_players", "awards", AWARD_QUEUE_SIZE, OVA_AWARD_WIRE_BYTES, 0x4f564131u, Award_ValidRecord, Award_MergeDelta
};
static const profileFormat_t commFormat = {
	"ova_communication", "communication", COMM_QUEUE_SIZE, OVA_COMM_BYTES, 0x4f564331u, Comm_ValidRecord, Comm_MergeDelta
};
static profileRecord_t awardRecords[AWARD_QUEUE_SIZE], commRecords[COMM_QUEUE_SIZE];
static byte awardPayload[AWARD_QUEUE_SIZE * OVA_AWARD_WIRE_BYTES], commPayload[COMM_QUEUE_SIZE * OVA_COMM_BYTES];
static byte awardWire[PROFILE_JOURNAL_BYTES( AWARD_QUEUE_SIZE, OVA_AWARD_WIRE_BYTES ) + 1];
static byte commWire[PROFILE_JOURNAL_BYTES( COMM_QUEUE_SIZE, OVA_COMM_BYTES ) + 1];
static byte awardPrepared[OVA_AWARD_WIRE_BYTES], commPrepared[OVA_COMM_BYTES];
static profileStore_t awardQueue = { &awardFormat, awardRecords, awardPayload, awardWire, { 0, 0, "", awardPrepared } };
static profileStore_t commQueue = { &commFormat, commRecords, commPayload, commWire, { 0, 0, "", commPrepared } };
static unsigned commLastError;
static unsigned awardLastError;

#define ADMIN_STORE_QUEUE_SIZE 4
#define ADMIN_STORE_MAGIC 0x3141564fu /* Admin journal v1 */
#define ADMIN_STORE_JOURNAL_BYTES (8 + ADMIN_STORE_QUEUE_SIZE * \
	(4 + OVA_ADMIN_CONFIG_PATH_BYTES + OVA_ADMIN_CONFIG_MAX_BYTES) + 64)
typedef struct {
	char path[MAX_OSPATH];
	char name[OVA_ADMIN_CONFIG_PATH_BYTES];
	char data[OVA_ADMIN_CONFIG_MAX_BYTES];
	int bytes;
} adminStoreRecord_t;

static struct {
	adminStoreRecord_t entries[ADMIN_STORE_QUEUE_SIZE];
	char journal[MAX_OSPATH];
	archiveAtomic_t head, tail, ioError, durable;
	qboolean invalidJournal; /* set before the worker starts */
} adminStore;
static byte adminJournalWire[ADMIN_STORE_JOURNAL_BYTES + 1];
static unsigned adminLastError, adminLastPublished, adminLastDurable;
static qboolean adminSaveNotifications; /* Server thread only. */

static qboolean AdminStorePath( const char *name, char path[MAX_OSPATH] );

/* The server publishes a request, the worker publishes a result, and only
 * the server consumes or recycles a completed slot. Paths are immutable
 * while published. File contents never cross into VM memory on the worker. */
enum { RACE_READ_FREE, RACE_READ_REQUEST, RACE_READ_COMPLETE };
typedef struct {
	archiveAtomic_t state;
	char path[RACE_RECORD_PATH_BYTES];
	qboolean invalidated; /* Server-thread only. */
	int size;
	unsigned retryAfter;
	byte data[OVA_COMM_BYTES + 1];
} raceRead_t;
static raceRead_t raceReads[RACE_READ_SLOTS];
static unsigned raceReadNext;
static archiveAtomic_t raceReadSubmitted;
static unsigned rankSubmitted;
static int rankMatch;
static qboolean rankTerminal;
static unsigned archiveLastCompleted, archiveLastAborted, archiveLastError;

static void Archive_Wake( void ) {
#ifdef _WIN32
	SetEvent( archiveWake );
#else
	sem_post( &archiveWake );
#endif
}

static void Archive_Pause( void ) {
#ifdef _WIN32
	Sleep( 100 );
#else
	const struct timespec delay = { 0, 100000000 };
	nanosleep( &delay, NULL );
#endif
}

static qboolean Archive_Wait( qboolean retry ) {
#ifdef _WIN32
	DWORD result = WaitForSingleObject( archiveWake, retry ? 100 : INFINITE );
	return result == WAIT_OBJECT_0 || result == WAIT_TIMEOUT;
#else
	int result;
	if ( retry ) {
		struct timespec deadline;
		if ( clock_gettime( CLOCK_REALTIME, &deadline ) != 0 ) return qfalse;
		deadline.tv_nsec += 100000000;
		if ( deadline.tv_nsec >= 1000000000 ) {
			deadline.tv_sec++;
			deadline.tv_nsec -= 1000000000;
		}
		do {
			result = sem_timedwait( &archiveWake, &deadline );
		} while ( result && errno == EINTR );
		return result == 0 || errno == ETIMEDOUT;
	}
	do {
		result = sem_wait( &archiveWake );
	} while ( result && errno == EINTR );
	return result == 0;
#endif
}

/* Everything below this point through Archive_Worker operates exclusively
 * on copied paths and bytes. It never touches VM, cvar or VFS state. */
static qboolean Archive_Lock( void ) {
	char path[MAX_OSPATH];
	snprintf( path, sizeof(path), "%s%cwriter.lock", archiveQueue.directory, PATH_SEP );
#ifdef _WIN32
	archiveLock = CreateFileA( path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS,
		FILE_ATTRIBUTE_NORMAL, NULL );
	return archiveLock != INVALID_HANDLE_VALUE;
#else
	archiveLock = open( path, O_CREAT | O_RDWR | O_NOFOLLOW, 0600 );
	if ( archiveLock < 0 ) {
		return qfalse;
	}
	if ( flock( archiveLock, LOCK_EX | LOCK_NB ) != 0 ) {
		close( archiveLock );
		archiveLock = -1;
		return qfalse;
	}
	return qtrue;
#endif
}

static void Archive_Unlock( void ) {
#ifdef _WIN32
	CloseHandle( archiveLock );
#else
	close( archiveLock );
#endif
}

static qboolean Archive_FlushDirectory( const char *filename );

static qboolean Archive_CreateDirectories( void ) {
	char path[MAX_OSPATH], *component;
	size_t length = strlen( archiveQueue.directory );

	memcpy( path, archiveQueue.directory, length + 1 );
	/* Resolve separators on the server before starting the worker. Skip the
	 * drive or filesystem root and any existing profile ancestors. */
	component = path + length;
	while ( component != path && *--component != PATH_SEP ) {}
	if ( component == path ) {
		return qfalse;
	}
	*component = '\0';
	if ( !Sys_Mkdir( path ) || !Sys_Mkdir( archiveQueue.directory ) ) {
		return qfalse;
	}
	snprintf( path, sizeof(path), "%s%cv1", archiveQueue.directory, PATH_SEP );
	return Sys_Mkdir( path ) && Archive_FlushDirectory( archiveQueue.directory ) &&
		Archive_FlushDirectory( path );
}

static qboolean Archive_FlushDirectory( const char *filename ) {
#ifdef _WIN32
	(void)filename;
	return qtrue;
#else
	char directory[MAX_OSPATH];
	int descriptor;
	qboolean ok;
	memcpy( directory, filename, strlen( filename ) + 1 );
	*strrchr( directory, PATH_SEP ) = '\0';
	descriptor = open( directory, O_RDONLY | O_DIRECTORY );
	if ( descriptor < 0 ) {
		return qfalse;
	}
	ok = fsync( descriptor ) == 0;
	close( descriptor );
	return ok;
#endif
}

/* A process can exit after writing all bytes but before syncing them.
 * Recovery must sync the existing partial before publishing its final name. */
static qboolean Archive_FlushPartial( const char *path ) {
	qboolean ok;
#ifdef _WIN32
	int descriptor = _open( path, _O_RDWR | _O_BINARY );
	if ( descriptor < 0 ) return qfalse;
	ok = _commit( descriptor ) == 0;
	_close( descriptor );
#else
	int descriptor = open( path, O_RDONLY | O_NOFOLLOW );
	if ( descriptor < 0 ) return qfalse;
	ok = fsync( descriptor ) == 0;
	close( descriptor );
#endif
	return ok;
}

static int Archive_Compare( const char *path, const void *data, size_t bytes ) {
	byte check[4096];
	const byte *expected = data;
	FILE *file = fopen( path, "rb" );
	int result = 1;
	if ( !file ) return errno == ENOENT ? 0 : -1;
	while ( bytes ) {
		const size_t chunk = MIN( sizeof(check), bytes );
		if ( fread( check, 1, chunk, file ) != chunk || memcmp( check, expected, chunk ) ) {
			result = -1;
			break;
		}
		bytes -= chunk;
		expected += chunk;
	}
	if ( result == 1 && (fgetc( file ) != EOF || ferror( file )) ) result = -1;
	fclose( file );
	return result;
}

/* A retry can acknowledge identical bytes already published before a
 * directory sync or process interruption. Both paths are owned by the writer. */
static qboolean Archive_PublishStaged( const char *path, const char *partial,
		const void *data, size_t bytes, qboolean replace ) {
	FILE *file;
	qboolean ok;
	int present = 0;

	if ( !replace ) {
		present = Archive_Compare( path, data, bytes );
		if ( present < 0 ) {
			return qfalse;
		}
	}
	if ( !replace && present == 1 ) {
		if ( !Archive_FlushDirectory( path ) ) {
			return qfalse;
		}
		remove( partial );
		return qtrue;
	}
	/* Retry an unpublished record under the same directory lock. */
	if ( remove( partial ) != 0 && errno != ENOENT ) {
		return qfalse;
	}
	{
		int descriptor;
#ifdef _WIN32
		descriptor = _open( partial, _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY, _S_IREAD | _S_IWRITE );
#else
		descriptor = open( partial, O_CREAT | O_EXCL | O_WRONLY | O_NOFOLLOW, 0600 );
#endif
		if ( descriptor < 0 ) {
			return qfalse;
		}
#ifdef _WIN32
		file = _fdopen( descriptor, "wb" );
		if ( !file ) _close( descriptor );
#else
		file = fdopen( descriptor, "wb" );
		if ( !file ) close( descriptor );
#endif
	}
	if ( !file ) {
		return qfalse;
	}
	ok = fwrite( data, 1, bytes, file ) == bytes && fflush( file ) == 0;
#ifdef _WIN32
	ok = ok && _commit( _fileno( file ) ) == 0;
#else
	ok = ok && fsync( fileno( file ) ) == 0;
#endif
	if ( fclose( file ) != 0 ) {
		ok = qfalse;
	}
	if ( !ok ) {
		return qfalse;
	}
#ifdef _WIN32
	return MoveFileExA( partial, path, MOVEFILE_WRITE_THROUGH |
		(replace ? MOVEFILE_REPLACE_EXISTING : 0) ) != 0;
#else
	if ( replace ? rename( partial, path ) != 0 : link( partial, path ) != 0 ) {
		return qfalse;
	}
	if ( !Archive_FlushDirectory( path ) ) {
		return qfalse;
	}
	if ( !replace ) {
		unlink( partial );
	}
	return qtrue;
#endif
}

static qboolean Archive_Publish( const char *path, const void *data, size_t bytes, qboolean replace ) {
	char partial[ARCHIVE_PARTIAL_PATH_BYTES];
	if ( snprintf( partial, sizeof(partial), "%s.partial", path ) >= (int)sizeof(partial) ) {
		return qfalse;
	}
	return Archive_PublishStaged( path, partial, data, bytes, replace );
}

static unsigned Archive_GetWord( const byte *wire ) {
	return ((unsigned)wire[0] << 24) | ((unsigned)wire[1] << 16) |
		((unsigned)wire[2] << 8) | wire[3];
}

static void Archive_PutWord( byte *wire, unsigned value ) {
	wire[0] = (byte)(value >> 24);
	wire[1] = (byte)(value >> 16);
	wire[2] = (byte)(value >> 8);
	wire[3] = (byte)value;
}

static void Archive_CounterHash( const byte *wire, char hash[65] ) {
	ovaRuleSha_t sha;
	OVA_ShaInit( &sha );
	OVA_ShaWrite( &sha, wire, 8 );
	OVA_ShaFinish( &sha, hash );
}

static int Archive_ReadCounter( const char *path, unsigned magic ) {
	byte wire[ARCHIVE_COUNTER_BYTES];
	char hash[65];
	unsigned value;
	qboolean ok;
	FILE *file = fopen( path, "rb" );

	if ( !file ) {
		return errno == ENOENT ? 0 : -1;
	}
	ok = fread( wire, 1, sizeof(wire), file ) == sizeof(wire) && fgetc( file ) == EOF && !ferror( file );
	fclose( file );
	if ( !ok || Archive_GetWord( wire ) != magic ) {
		return -1;
	}
	value = Archive_GetWord( wire + 4 );
	Archive_CounterHash( wire, hash );
	if ( !value || value > ARCHIVE_ID_LIMIT || memcmp( hash, wire + 8, 64 ) ) {
		return -1;
	}
	return (int)value;
}

static qboolean Archive_Empty( void ) {
	char path[MAX_OSPATH];
#ifdef _WIN32
	WIN32_FIND_DATAA item;
	HANDLE search;
	snprintf( path, sizeof(path), "%s\\v1\\*.dat*", archiveQueue.directory );
	search = FindFirstFileA( path, &item );
	if ( search == INVALID_HANDLE_VALUE ) {
		return GetLastError() == ERROR_FILE_NOT_FOUND;
	}
	FindClose( search );
	return qfalse;
#else
	DIR *directory;
	struct dirent *item;
	qboolean empty = qtrue;
	snprintf( path, sizeof(path), "%s/v1", archiveQueue.directory );
	directory = opendir( path );
	if ( !directory ) {
		return qfalse;
	}
	errno = 0;
	while ( (item = readdir( directory )) != NULL ) {
		size_t length = strlen( item->d_name );
		if ( (length > 4 && !strcmp( item->d_name + length - 4, ".dat" )) ||
			(length > 12 && !strcmp( item->d_name + length - 12, ".dat.partial" )) ) {
			empty = qfalse;
			break;
		}
	}
	empty = empty && !errno;
	closedir( directory );
	return empty;
#endif
}


static qboolean Archive_RecordName( const char *name, int *match, int *sequence ) {
	const char *p = name;
	unsigned value = 0, number = 0;
	int i;

	if ( *p < '1' || *p > '9' ) return qfalse;
	while ( *p >= '0' && *p <= '9' ) {
		if ( value > ARCHIVE_ID_LIMIT / 10u ) return qfalse;
		value = 10 * value + (*p++ - '0');
	}
	if ( value > ARCHIVE_ID_LIMIT || *p++ != '_' ) return qfalse;
	for ( i = 0; i < 6; ++i ) {
		if ( *p < '0' || *p > '9' ) return qfalse;
		number = 10 * number + (*p++ - '0');
	}
	if ( !number || number > ARCHIVE_RECORD_LIMIT || strcmp( p, ".dat.partial" ) ) return qfalse;
	*match = value;
	*sequence = number;
	return qtrue;
}

static int Archive_ReadRecord( const char *path, char *data ) {
	FILE *file = fopen( path, "rb" );
	size_t bytes;
	qboolean ok;
	if ( !file ) return 0;
	bytes = fread( data, 1, ARCHIVE_RECORD_BYTES, file );
	ok = !ferror( file ) && fgetc( file ) == EOF;
	fclose( file );
	if ( !ok || !bytes ) return 0;
	data[bytes] = '\0';
	return (int)bytes;
}

/* Verify the canonical v1 seal without accepting a truncated JSON record. */
static qboolean Archive_RecordHash( const char *data, int bytes, char hash[65] ) {
	const char trailer[] = ",\"sha256\":\"";
	const int tail = sizeof(trailer) - 1 + 64 + 3;
	const char *suffix;
	ovaRuleSha_t sha;

	if ( bytes <= tail || memchr( data, '\0', bytes ) ) return qfalse;
	suffix = data + bytes - tail;
	if ( strncmp( suffix, trailer, sizeof(trailer) - 1 ) ||
		memcmp( data + bytes - 3, "\"}\n", 3 ) ) return qfalse;
	OVA_ShaInit( &sha );
	OVA_ShaWrite( &sha, data, (int)(suffix - data) );
	OVA_ShaWrite( &sha, "}", 1 );
	OVA_ShaFinish( &sha, hash );
	return !memcmp( hash, suffix + sizeof(trailer) - 1, 64 );
}

static qboolean Archive_RegularFile( const char *path ) {
#ifdef _WIN32
	DWORD attributes = GetFileAttributesA( path );
	return attributes != INVALID_FILE_ATTRIBUTES &&
		!(attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
#else
	struct stat attributes;
	return lstat( path, &attributes ) == 0 && S_ISREG( attributes.st_mode );
#endif
}

typedef enum {
	ARCHIVE_RECOVERY_SKIPPED,
	ARCHIVE_RECOVERY_PUBLISHED,
	ARCHIVE_RECOVERY_RETRY
} archiveRecovery_t;

static qboolean Archive_RecordPath( char *path, size_t size, int match, int sequence ) {
	int count = snprintf( path, size, "%s%cv1%c%d_%06d.dat", archiveQueue.directory,
		PATH_SEP, PATH_SEP, match, sequence );
	return count >= 0 && (size_t)count < size;
}

static archiveRecovery_t Archive_RecoverRecord( int match, int sequence ) {
	char final[MAX_OSPATH], partial[MAX_OSPATH], previous[MAX_OSPATH];
	char data[ARCHIVE_RECORD_BYTES + 1], prior[ARCHIVE_RECORD_BYTES + 1];
	char hash[65], prefix[64], marker[81];
	const char *body;
	int bytes, existing, partialLength;

	if ( !Archive_RecordPath( final, sizeof(final), match, sequence ) ) return ARCHIVE_RECOVERY_SKIPPED;
	partialLength = snprintf( partial, sizeof(partial), "%s.partial", final );
	if ( partialLength < 0 || (size_t)partialLength >= sizeof(partial) ) return ARCHIVE_RECOVERY_SKIPPED;
	if ( !Archive_RegularFile( partial ) ) return ARCHIVE_RECOVERY_SKIPPED;
	bytes = Archive_ReadRecord( partial, data );
	if ( !Archive_RecordHash( data, bytes, hash ) ) return ARCHIVE_RECOVERY_SKIPPED;

	snprintf( prefix, sizeof(prefix), "{\"schema\":1,\"sequence\":%d,\"kind\":\"", sequence );
	if ( strncmp( data, prefix, strlen( prefix ) ) ) return ARCHIVE_RECOVERY_SKIPPED;
	body = strchr( data + strlen( prefix ), '"' );
	if ( !body ) return ARCHIVE_RECOVERY_SKIPPED;
	if ( sequence == 1 ) {
		snprintf( marker, sizeof(marker), "\"data\":{\"matchId\":%d,", match );
		if ( strncmp( data + strlen( prefix ), "match_start\",\"previous\":\"\",", sizeof("match_start\",\"previous\":\"\",") - 1 ) ||
			strncmp( body + strlen( "\",\"previous\":\"\"," ), marker, strlen( marker ) ) ) return ARCHIVE_RECOVERY_SKIPPED;
	} else {
		if ( !Archive_RecordPath( previous, sizeof(previous), match, sequence - 1 ) ) return ARCHIVE_RECOVERY_SKIPPED;
		if ( !Archive_RecordHash( prior, Archive_ReadRecord( previous, prior ), hash ) ) return ARCHIVE_RECOVERY_SKIPPED;
		snprintf( marker, sizeof(marker), "\"previous\":\"%s\",", hash );
		if ( body[1] != ',' || strncmp( body + 2, marker, strlen( marker ) ) ) return ARCHIVE_RECOVERY_SKIPPED;
	}

	/* A complete partial already contains the exact record bytes. Flush and
	 * publish that file directly, leaving interrupted/invalid partials in place. */
	existing = Archive_Compare( final, data, bytes );
	if ( existing < 0 ) return ARCHIVE_RECOVERY_SKIPPED; /* Preserve the conflict for inspection. */
	if ( existing == 1 ) {
		if ( !Archive_FlushDirectory( final ) ) return ARCHIVE_RECOVERY_RETRY;
		remove( partial );
		return ARCHIVE_RECOVERY_PUBLISHED;
	}
	if ( !Archive_FlushPartial( partial ) ) return ARCHIVE_RECOVERY_RETRY;
#ifdef _WIN32
	if ( !MoveFileExA( partial, final, MOVEFILE_WRITE_THROUGH ) ) return ARCHIVE_RECOVERY_RETRY;
#else
	if ( link( partial, final ) != 0 || !Archive_FlushDirectory( final ) ) return ARCHIVE_RECOVERY_RETRY;
	unlink( partial );
#endif
	return ARCHIVE_RECOVERY_PUBLISHED;
}

/* Directory iteration has no sequence guarantee. Publishing a predecessor
 * releases the following complete partials in the same startup pass. */
static qboolean Archive_RecoverRun( const char *name ) {
	int match, sequence;

	if ( !Archive_RecordName( name, &match, &sequence ) ) return qtrue;
	for ( ; sequence <= ARCHIVE_RECORD_LIMIT; ++sequence ) {
		archiveRecovery_t recovered = Archive_RecoverRecord( match, sequence );
		if ( recovered == ARCHIVE_RECOVERY_SKIPPED ) break;
		if ( recovered == ARCHIVE_RECOVERY_RETRY ) return qfalse;
	}
	return qtrue;
}

static qboolean Archive_RecoverFinalization( const char *name );

static qboolean Archive_Recover( qboolean finalizations ) {
	char path[MAX_OSPATH];
	qboolean ok = qtrue;
	qboolean (*recover)( const char * ) = finalizations ? Archive_RecoverFinalization : Archive_RecoverRun;
#ifdef _WIN32
	WIN32_FIND_DATAA item;
	HANDLE search;
	snprintf( path, sizeof(path), "%s\\v1\\%s", archiveQueue.directory,
		finalizations ? "*.pending*" : "*.dat.partial" );
	search = FindFirstFileA( path, &item );
	if ( search == INVALID_HANDLE_VALUE ) return GetLastError() == ERROR_FILE_NOT_FOUND;
	do {
		if ( !recover( item.cFileName ) ) ok = qfalse;
	} while ( FindNextFileA( search, &item ) );
	ok = ok && GetLastError() == ERROR_NO_MORE_FILES;
	FindClose( search );
#else
	DIR *directory;
	struct dirent *item;
	snprintf( path, sizeof(path), "%s/v1", archiveQueue.directory );
	directory = opendir( path );
	if ( !directory ) return qfalse;
	for (;;) {
		errno = 0;
		item = readdir( directory );
		if ( !item ) {
			ok = ok && !errno;
			break;
		}
		if ( !recover( item->d_name ) ) ok = qfalse;
	}
	closedir( directory );
#endif
	return ok;
}

/* A deleted counter may not be re-created over existing rank data. The
 * directory can be absent on first use or empty after a first-run failure. */
static qboolean Rank_EmptyDirectory( const char *path ) {
#ifdef _WIN32
	char pattern[MAX_OSPATH];
	WIN32_FIND_DATAA item;
	HANDLE search;
	DWORD error;
	qboolean empty = qtrue;
	snprintf( pattern, sizeof(pattern), "%s\\*", path );
	search = FindFirstFileA( pattern, &item );
	if ( search == INVALID_HANDLE_VALUE ) {
		error = GetLastError();
		return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
	}
	do {
		if ( strcmp( item.cFileName, "." ) && strcmp( item.cFileName, ".." ) ) {
			empty = qfalse;
			break;
		}
	} while ( FindNextFileA( search, &item ) );
	empty = empty && GetLastError() == ERROR_NO_MORE_FILES;
	FindClose( search );
	return empty;
#else
	DIR *directory = opendir( path );
	struct dirent *item;
	qboolean empty = qtrue;
	if ( !directory ) return errno == ENOENT;
	errno = 0;
	while ( (item = readdir( directory )) != NULL ) {
		if ( strcmp( item->d_name, "." ) && strcmp( item->d_name, ".." ) ) {
			empty = qfalse;
			break;
		}
	}
	empty = empty && !errno;
	closedir( directory );
	return empty;
#endif
}

/* Create only subdirectories of the already selected home game directory.
 * Refuse redirected rank subdirectories, including Windows junctions. */
static qboolean Rank_Directory( const char *path ) {
#ifdef _WIN32
	DWORD attributes;
	if ( !Sys_Mkdir( path ) ) return qfalse;
	attributes = GetFileAttributesA( path );
	if ( attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
		(attributes & FILE_ATTRIBUTE_REPARSE_POINT) ) return qfalse;
#else
	struct stat info;
	if ( !Sys_Mkdir( path ) || lstat( path, &info ) || !S_ISDIR( info.st_mode ) ) return qfalse;
#endif
	return Archive_FlushDirectory( path );
}

static qboolean Archive_ReserveIds( qboolean rank ) {
	const unsigned magic = rank ? RANK_MAGIC : ARCHIVE_MAGIC;
	archiveAtomic_t *next = rank ? &archiveQueue.nextRankId : &archiveQueue.nextId;
	archiveAtomic_t *reserved = rank ? &archiveQueue.reservedRankId : &archiveQueue.reservedId;
	char paths[2][MAX_OSPATH], hash[65];
	int a, b, best, bank;
	byte wire[ARCHIVE_COUNTER_BYTES];
	unsigned last;

	if ( rank ) {
		char version[MAX_OSPATH], history[MAX_OSPATH];
		snprintf( version, sizeof(version), "%s%cv1", archiveQueue.rankDirectory, PATH_SEP );
		snprintf( history, sizeof(history), "%s%chistory", archiveQueue.rankDirectory, PATH_SEP );
		if ( !Rank_Directory( archiveQueue.rankDirectory ) || !Rank_Directory( version ) ) return qfalse;
		for ( bank = 0; bank < 2; ++bank ) {
			snprintf( paths[bank], sizeof(paths[bank]), "%s%cmatch_counter.%d.dat", version, PATH_SEP, bank );
		}
		a = Archive_ReadCounter( paths[0], magic );
		b = Archive_ReadCounter( paths[1], magic );
		if ( !a && !b && (!Rank_EmptyDirectory( version ) || !Rank_EmptyDirectory( history )) ) return qfalse;
	} else {
		for ( bank = 0; bank < 2; ++bank ) {
			snprintf( paths[bank], sizeof(paths[bank]), "%s%ccounter.%d.dat", archiveQueue.directory, PATH_SEP, bank );
		}
		a = Archive_ReadCounter( paths[0], magic );
		b = Archive_ReadCounter( paths[1], magic );
		if ( !a && !b && !Archive_Empty() ) return qfalse;
	}
	best = MAX( a, b );
	if ( best <= 0 && (a || b) ) return qfalse;
	if ( best > ARCHIVE_ID_LIMIT - ARCHIVE_ID_BATCH ) {
		return qfalse;
	}
	last = (unsigned)best + ARCHIVE_ID_BATCH;
	Archive_PutWord( wire, magic );
	Archive_PutWord( wire + 4, last );
	Archive_CounterHash( wire, hash );
	memcpy( wire + 8, hash, 64 );
	for ( bank = 0; bank < 2; ++bank ) {
		if ( !Archive_Publish( paths[bank], wire, sizeof(wire), qtrue ) ) {
			return qfalse;
		}
	}
	if ( !Archive_Load( next ) ) {
		Archive_Store( next, best + 1 );
	}
	Archive_Store( reserved, last );
	return qtrue;
}

static qboolean Rank_Hex( const char *value ) {
	int i;
	for ( i = 0; i < 64; i++ ) {
		char c = value[i];
		if ( !(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f') ) return qfalse;
	}
	return qtrue;
}

static qboolean Rank_ValidPath( int match, int kind, const char *path ) {
	char prefix[32];
	const char *rule, *name;
	size_t length;
	if ( kind == OVA_RANK_STORE_COMMIT ) {
		snprintf( prefix, sizeof(prefix), "v1/commits/%d.0.dat", match );
		return !strcmp( path, prefix );
	}
	if ( kind == OVA_RANK_STORE_AUDIT ) {
		if ( strncmp( path, "history/", 8 ) ) return qfalse;
		rule = path + 8;
	} else if ( kind == OVA_RANK_STORE_BANK ) {
		if ( strncmp( path, "v1/", 3 ) ) return qfalse;
		rule = path + 3;
	} else {
		return qfalse;
	}
	if ( !Rank_Hex( rule ) || rule[64] != '/' ) return qfalse;
	name = rule + 65;
	if ( kind == OVA_RANK_STORE_BANK ) {
		return Rank_Hex( name ) && (!strcmp( name + 64, ".0.dat" ) || !strcmp( name + 64, ".1.dat" ));
	}
	snprintf( prefix, sizeof(prefix), "%d_", match );
	length = strlen( prefix );
	if ( strncmp( name, prefix, length ) ) return qfalse;
	name += length;
	if ( *name < '1' || *name > '9' ) return qfalse;
	length = strspn( name, "0123456789" );
	return length <= 10 && name[length] == '_' && Rank_Hex( name + length + 1 ) &&
		!strcmp( name + length + 65, ".dat" );
}

static qboolean Rank_ValidRecord( const archiveRecord_t *record ) {
	const char *data = record->data + RANK_PATH_BYTES;
	const byte *wire = (const byte *)data;
	int body = record->bytes - 64;
	char hash[65];
	ovaRuleSha_t sha;

	if ( record->rankKind == OVA_RANK_STORE_AUDIT ) {
		const char prefix[] = "OVA_RANK_HISTORY_V1 PROVISIONAL ";
		if ( body <= (int)sizeof(prefix) || data[record->bytes - 1] != '\n' ||
			strncmp( data, prefix, sizeof(prefix) - 1 ) ) return qfalse;
		body--; /* Exclude the newline after the seal. */
	} else {
		int matchOffset = record->rankKind == OVA_RANK_STORE_BANK ? 9 * 4 : 4;
		if ( Archive_GetWord( wire ) != RANK_MAGIC ||
			Archive_GetWord( wire + matchOffset ) != (unsigned)record->match ) return qfalse;
	}
	OVA_ShaInit( &sha );
	/* v1 audit receipts use the GAME string hash, including its
	 * canonical four-byte length prefix. Binary banks hash raw bytes. */
	if ( record->rankKind == OVA_RANK_STORE_AUDIT ) OVA_ShaWord( &sha, body );
	OVA_ShaWrite( &sha, wire, body );
	OVA_ShaFinish( &sha, hash );
	return !memcmp( hash, data + body, 64 );
}

static qboolean Rank_Write( const archiveRecord_t *record ) {
	char path[MAX_OSPATH];
	const char *data = record->data + RANK_PATH_BYTES;
	char *separator;
	int base, relative;

	if ( !archiveQueue.rankDirectory[0] ) return qfalse;
	base = snprintf( path, sizeof(path), "%s%c", archiveQueue.rankDirectory, PATH_SEP );
	if ( base < 0 || base >= (int)sizeof(path) ) return qfalse;
	relative = snprintf( path + base, sizeof(path) - base, "%s", record->data );
	if ( relative < 0 || relative >= (int)sizeof(path) - base ) return qfalse;
	for ( separator = path + base; *separator; separator++ ) {
		if ( *separator != '/' ) continue;
		*separator = '\0';
		if ( !Rank_Directory( path ) ) return qfalse;
		*separator = PATH_SEP;
	}
	if ( record->rankKind == OVA_RANK_STORE_AUDIT ) {
		char staging[MAX_OSPATH];
		/* The worker applies one record at a time under the archive lock.
		 * Recovery has the sealed audit bytes in the journal, so a short
		 * staging name can be reused without lengthening the final path. */
		if ( snprintf( staging, sizeof(staging), "%s%cround-audit.partial",
			archiveQueue.rankDirectory, PATH_SEP ) >= (int)sizeof(staging) ) return qfalse;
		return Archive_PublishStaged( path, staging, data, record->bytes, qfalse );
	}
	if ( !Archive_Publish( path, data, record->bytes, record->rankKind == OVA_RANK_STORE_BANK ) ) return qfalse;
	if ( record->rankKind == OVA_RANK_STORE_COMMIT ) {
		/* Either canonical marker is sufficient. Failure of the redundant
		 * copy cannot retract an already visible, durable transaction. */
		path[strlen(path) - 5] = '1';
		Archive_Publish( path, data, record->bytes, qfalse );
	}
	return qtrue;
}

/* A complete marker partial can only have been written after the FIFO
 * finished the audit and player banks. A torn marker never makes banks visible. */
static qboolean Rank_RecoverMarker( const char *directory, const char *name ) {
	char path[MAX_OSPATH], partial[MAX_OSPATH];
	byte wire[OVA_RANK_STORE_MARKER_BYTES];
	char hash[65], expected[32];
	FILE *file;
	unsigned match;
	qboolean valid;

	if ( strlen( name ) >= sizeof(expected) ||
		strspn( name, "0123456789" ) > 10 ) return qtrue;
	snprintf( partial, sizeof(partial), "%s%c%s", directory, PATH_SEP, name );
	file = fopen( partial, "rb" );
	if ( !file ) return errno == ENOENT;
	valid = fread( wire, 1, sizeof(wire), file ) == sizeof(wire) &&
		fgetc( file ) == EOF && !ferror( file );
	fclose( file );
	if ( !valid || Archive_GetWord( wire ) != RANK_MAGIC ) return qtrue;
	match = Archive_GetWord( wire + 4 );
	if ( !match || match > OVA_RANK_STORE_ID_LIMIT ) return qtrue;
	snprintf( expected, sizeof(expected), "%u.0.dat.partial", match );
	if ( strcmp( expected, name ) ) return qtrue;
	Archive_CounterHash( wire, hash );
	if ( memcmp( hash, wire + 8, 64 ) ) return qtrue;

	snprintf( path, sizeof(path), "%s%c%u.0.dat", directory, PATH_SEP, match );
	if ( Archive_Compare( path, wire, sizeof(wire) ) < 0 ) return qfalse;
	if ( !Archive_FlushPartial( partial ) ) return qfalse;
#ifdef _WIN32
	if ( Archive_Compare( path, wire, sizeof(wire) ) == 1 ) {
		return remove( partial ) == 0;
	}
	return MoveFileExA( partial, path, MOVEFILE_WRITE_THROUGH ) != 0;
#else
	if ( Archive_Compare( path, wire, sizeof(wire) ) == 0 && link( partial, path ) != 0 ) return qfalse;
	return Archive_FlushDirectory( path ) && unlink( partial ) == 0;
#endif
}

static qboolean Rank_Recover( void ) {
	char version[MAX_OSPATH], path[MAX_OSPATH];
	qboolean ok = qtrue;
	snprintf( version, sizeof(version), "%s%cv1", archiveQueue.rankDirectory, PATH_SEP );
	snprintf( path, sizeof(path), "%s%ccommits", version, PATH_SEP );
#ifdef _WIN32
	{
		char pattern[MAX_OSPATH];
		WIN32_FIND_DATAA item;
		HANDLE search;
		DWORD attributes = GetFileAttributesA( path );
		if ( attributes != INVALID_FILE_ATTRIBUTES &&
			(!(attributes & FILE_ATTRIBUTE_DIRECTORY) || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) ) return qfalse;
		snprintf( pattern, sizeof(pattern), "%s\\*.0.dat.partial", path );
		search = FindFirstFileA( pattern, &item );
		if ( search == INVALID_HANDLE_VALUE ) {
			DWORD error = GetLastError();
			return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
		}
		do {
			if ( !(item.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
				!Rank_RecoverMarker( path, item.cFileName ) ) ok = qfalse;
		} while ( FindNextFileA( search, &item ) );
		ok = ok && GetLastError() == ERROR_NO_MORE_FILES;
		FindClose( search );
	}
#else
	{
		DIR *directory;
		struct stat info;
		struct dirent *item;
		if ( lstat( path, &info ) ) return errno == ENOENT;
		if ( !S_ISDIR( info.st_mode ) ) return qfalse;
		directory = opendir( path );
		if ( !directory ) return qfalse;
		for (;;) {
			size_t length;
			errno = 0;
			item = readdir( directory );
			if ( !item ) {
				ok = ok && !errno;
				break;
			}
			length = strlen( item->d_name );
			if ( length > 14 && !strcmp( item->d_name + length - 14, ".0.dat.partial" ) &&
				!Rank_RecoverMarker( path, item->d_name ) ) ok = qfalse;
		}
		closedir( directory );
	}
#endif
	return ok;
}

static void Archive_FinalizationPath( char *path, size_t size, int match, int sequence, int rank ) {
	snprintf( path, size, "%s%cv1%c%d_%06d.rank-%d.pending", archiveQueue.directory,
		PATH_SEP, PATH_SEP, match, sequence, rank );
}

typedef enum {
	ARCHIVE_FINALIZATION_INVALID,
	ARCHIVE_FINALIZATION_RETRY,
	ARCHIVE_FINALIZATION_READY
} archiveFinalization_t;

static int Archive_ReadBoundedFile( const char *path, byte *data, size_t capacity );

/* Check the sealed intent before consulting its predecessor. The predecessor
 * is published storage and can be temporarily unavailable. Keep the WAL item
 * pending if the on-disk predecessor cannot be verified. */
static archiveFinalization_t Archive_CheckFinalization( const archiveRecord_t *record ) {
	char previous[MAX_OSPATH], prior[ARCHIVE_RECORD_BYTES + 1];
	char hash[65], prefix[96], identity[96];
	const char *expected;
	int prefixBytes, identityBytes, priorBytes;
	const char terminalTail[] = ",\"complete\":true},\"sha256\":\"";
	const int tail = sizeof(terminalTail) - 1 + 64 + 3;

	if ( record->sequence < 2 || record->bytes <= tail ||
		memcmp( record->data + record->bytes - tail, terminalTail, sizeof(terminalTail) - 1 ) ||
		!Archive_RecordHash( record->data, record->bytes, hash ) ) return ARCHIVE_FINALIZATION_INVALID;
	prefixBytes = snprintf( prefix, sizeof(prefix),
		"{\"schema\":1,\"sequence\":%d,\"kind\":\"match_end\",\"previous\":\"", record->sequence );
	identityBytes = snprintf( identity, sizeof(identity),
		"\",\"data\":{\"matchId\":%d,\"rankMatchId\":%d,", record->match, record->rankMatch );
	if ( prefixBytes < 0 || prefixBytes >= (int)sizeof(prefix) ||
		identityBytes < 0 || identityBytes >= (int)sizeof(identity) ||
		record->bytes <= prefixBytes + 64 + identityBytes ||
		memcmp( record->data, prefix, prefixBytes ) ) return ARCHIVE_FINALIZATION_INVALID;
	expected = record->data + prefixBytes;
	if ( !Rank_Hex( expected ) || memcmp( expected + 64, identity, identityBytes ) )
		return ARCHIVE_FINALIZATION_INVALID;

	if ( !Archive_RecordPath( previous, sizeof(previous), record->match, record->sequence - 1 ) )
		return ARCHIVE_FINALIZATION_INVALID;
	priorBytes = Archive_ReadBoundedFile( previous, (byte *)prior, sizeof(prior) );
	if ( priorBytes > ARCHIVE_RECORD_BYTES || !Archive_RecordHash( prior, priorBytes, hash ) ||
		memcmp( expected, hash, 64 ) ) return ARCHIVE_FINALIZATION_RETRY;
	return ARCHIVE_FINALIZATION_READY;
}

static qboolean Archive_PublishFinalization( const archiveRecord_t *record, const char *intent ) {
	char final[MAX_OSPATH], hash[65];
	archiveRecord_t marker = { 0 };
	byte *wire = (byte *)marker.data + RANK_PATH_BYTES;

	if ( !Archive_RecordPath( final, sizeof(final), record->match, record->sequence ) ) return qfalse;
	if ( !archiveQueue.rankDirectory[0] || Archive_Compare( final, record->data, record->bytes ) < 0 ) return qfalse;
	marker.match = record->rankMatch;
	marker.rankKind = OVA_RANK_STORE_COMMIT;
	marker.bytes = OVA_RANK_STORE_MARKER_BYTES;
	snprintf( marker.data, RANK_PATH_BYTES, "v1/commits/%d.0.dat", marker.match );
	Archive_PutWord( wire, RANK_MAGIC );
	Archive_PutWord( wire + 4, marker.match );
	Archive_CounterHash( wire, hash );
	memcpy( wire + 8, hash, 64 );
	if ( !Rank_Write( &marker ) || !Archive_Publish( final, record->data, record->bytes, qfalse ) ) return qfalse;

	/* A crash before this cleanup only repeats two immutable publications. */
	remove( intent );
	Archive_Store( &archiveQueue.rankCommitted,
		MAX( Archive_Load( &archiveQueue.rankCommitted ), (unsigned)record->rankMatch ) );
	return qtrue;
}

static qboolean Archive_RecoverFinalization( const char *name ) {
	char source[MAX_OSPATH], intent[MAX_OSPATH], expected[72];
	archiveRecord_t record = { 0 };
	char archiveId[11], sequenceId[7], rankId[11];
	unsigned long match, sequence, rank;
	int offset = 0;
	const char *suffix;

	if ( sscanf( name, "%10[0-9]_%6[0-9].rank-%10[0-9].pending%n", archiveId, sequenceId, rankId, &offset ) != 3 ||
		!offset ) return qtrue;
	match = strtoul( archiveId, NULL, 10 );
	sequence = strtoul( sequenceId, NULL, 10 );
	rank = strtoul( rankId, NULL, 10 );
	if ( !match || match > ARCHIVE_ID_LIMIT || sequence < 2 || sequence > ARCHIVE_RECORD_LIMIT ||
		!rank || rank > OVA_RANK_STORE_ID_LIMIT ) return qtrue;
	suffix = name + offset;
	if ( *suffix && strcmp( suffix, ".partial" ) ) return qtrue;
	snprintf( expected, sizeof(expected), "%lu_%06lu.rank-%lu.pending%s", match, sequence, rank, suffix );
	if ( strcmp( expected, name ) ) return qtrue;

	Archive_FinalizationPath( intent, sizeof(intent), match, sequence, rank );
	snprintf( source, sizeof(source), "%s%s", intent, suffix );
	if ( !Archive_RegularFile( source ) ) return qtrue;
	record.match = match;
	record.sequence = sequence;
	record.rankMatch = rank;
	/* The reader needs one extra byte to terminate a full-sized record. */
	{
		char data[ARCHIVE_RECORD_BYTES + 1];
		record.bytes = Archive_ReadRecord( source, data );
		if ( !record.bytes ) return qtrue;
		memcpy( record.data, data, record.bytes );
	}
	{
		const archiveFinalization_t status = Archive_CheckFinalization( &record );
		if ( status != ARCHIVE_FINALIZATION_READY ) return status == ARCHIVE_FINALIZATION_INVALID;
	}

	if ( *suffix ) {
		/* The original partial remains the only copy until publication.
		 * Publish directly so the generic writer cannot remove it first. */
		int present = Archive_Compare( intent, record.data, record.bytes );
		if ( present < 0 || !Archive_FlushPartial( source ) ) return qfalse;
#ifdef _WIN32
		if ( !present && !MoveFileExA( source, intent, MOVEFILE_WRITE_THROUGH ) ) return qfalse;
#else
		if ( !present && link( source, intent ) != 0 ) return qfalse;
#endif
		if ( !Archive_FlushDirectory( intent ) ) return qfalse;
		remove( source );
	}
	if ( !Archive_FlushDirectory( intent ) ) return qfalse;
	return Archive_PublishFinalization( &record, intent );
}

static qboolean Archive_Write( const archiveRecord_t *record ) {
	char path[MAX_OSPATH];
	if ( !Archive_RecordPath( path, sizeof(path), record->match, record->sequence ) ) return qfalse;
	return Archive_Publish( path, record->data, record->bytes, qfalse );
}

static qboolean Race_RecordPath( const char *path ) {
	const size_t length = strlen( path );
	return length < RACE_RECORD_PATH_BYTES && !strncmp( path, "race-records/", 13 ) &&
		OVA_FS_ValidRecordPath( path ) && !strcmp( path + length - 4, ".rec" ) &&
		strlen( archiveQueue.raceRoot ) + 1 + length + sizeof(".partial") <= ARCHIVE_PARTIAL_PATH_BYTES &&
		strlen( archiveQueue.raceRoot ) + 1 + length < MAX_OSPATH;
}

static void Race_BuildPath( char path[MAX_OSPATH], const char *relative ) {
	char *separator;
	const int root = snprintf( path, MAX_OSPATH, "%s%c", archiveQueue.raceRoot, PATH_SEP );
	Q_strncpyz( path + root, relative, MAX_OSPATH - root );
	for ( separator = path + root; *separator; separator++ )
		if ( *separator == '/' ) *separator = PATH_SEP;
}

/* -1: invalid record, 0: missing, -4: storage error (retry). */
static int Archive_ReadBoundedFile( const char *path, byte *data, size_t capacity ) {
	int bytes;
#ifdef _WIN32
	BY_HANDLE_FILE_INFORMATION info;
	DWORD got;
	HANDLE file = CreateFileA( path, GENERIC_READ,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
		OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, NULL );
	if ( file == INVALID_HANDLE_VALUE ) {
		DWORD error = GetLastError();
		return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? 0 : -4;
	}
	bytes = -4;
	if ( GetFileInformationByHandle( file, &info ) ) {
		if ( info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT) )
			bytes = -1;
		else if ( ReadFile( file, data, (DWORD)capacity, &got, NULL ) )
			bytes = (int)got;
	}
	CloseHandle( file );
#else
	struct stat info;
	FILE *file;
	int fd = open( path, O_RDONLY | O_NONBLOCK | O_NOFOLLOW );
	if ( fd < 0 ) {
		if ( errno == ENOENT ) return 0;
		return errno == ELOOP ? -1 : -4;
	}
	if ( fstat( fd, &info ) != 0 ) {
		close( fd );
		return -4;
	}
	if ( !S_ISREG( info.st_mode ) ) {
		close( fd );
		return -1;
	}
	file = fdopen( fd, "rb" );
	if ( !file ) {
		close( fd );
		return -4;
	}
	bytes = (int)fread( data, 1, capacity, file );
	if ( ferror( file ) ) bytes = -4;
	fclose( file );
#endif
	if ( bytes == 0 || bytes == (int)capacity ) return -1;
	return bytes;
}

static qboolean Race_ReadProcess( void ) {
	static unsigned next, completed;
	unsigned i;
	if ( completed == Archive_Load( &raceReadSubmitted ) ) return qfalse;
	for ( i = 0; i < RACE_READ_SLOTS; ++i ) {
		raceRead_t *request = &raceReads[(next + i) % RACE_READ_SLOTS];
		char path[MAX_OSPATH];
		if ( Archive_Load( &request->state ) != RACE_READ_REQUEST ) continue;
		Race_BuildPath( path, request->path );
		request->size = Archive_ReadBoundedFile( path, request->data, sizeof(request->data) );
		Archive_Store( &request->state, RACE_READ_COMPLETE );
		next = (next + i + 1) % RACE_READ_SLOTS;
		completed++;
		return qtrue;
	}
	return qfalse;
}

static qboolean Race_PublishPair( const char *relative, const byte *backup,
                                 const byte *primary, int bytes ) {
	char path[MAX_OSPATH], *separator, *suffix;
	const int root = snprintf( path, sizeof(path), "%s%c", archiveQueue.raceRoot, PATH_SEP );

	snprintf( path + root, sizeof(path) - root, "%s", relative );
	for ( separator = path + root; *separator; separator++ ) {
		if ( *separator != '/' ) continue;
		*separator = '\0';
		if ( !Rank_Directory( path ) ) return qfalse;
		*separator = PATH_SEP;
	}
	suffix = path + strlen( path ) - 4;
	memcpy( suffix, ".bak", 4 );
	if ( !Archive_Publish( path, backup, bytes, qtrue ) ) return qfalse;
	memcpy( suffix, ".rec", 4 );
	return Archive_Publish( path, primary, bytes, qtrue );
}

static qboolean Race_ValidKey( const char *key ) {
	int i;
	for ( i = 0; i < 64; i++ ) {
		const char ch = key[i];
		if ( !(ch >= '0' && ch <= '9') && !(ch >= 'a' && ch <= 'f') ) return qfalse;
	}
	return key[64] == '\0';
}

/* A ghost is optional playback data, never part of record adjudication.
 * This bounded SPSC queue keeps the much larger poses out of the match WAL.
 * Only the server thread reuses slots, so it can read pending writes over
 * a map change while the worker publishes an immutable slot. */
#define RACE_GHOST_SLOTS 8
typedef struct {
	char key[65];
	int bank;
	byte data[sizeof(raceGhostHeader_t) + OVA_RACE_GHOST_SAMPLES * OVA_RACE_GHOST_POSE_BYTES];
	int bytes;
} ghostWrite_t;
static struct {
	archiveAtomic_t head, tail, ioError;
	ghostWrite_t writes[RACE_GHOST_SLOTS];
} ghostQueue;

int SV_RaceGhostIO( const char *key, int bank, void *header, void *poses, int bytes, qboolean pending ) {
	raceGhostHeader_t h;
	ghostWrite_t *slot;
	unsigned head, tail;
	if ( !archiveQueue.records || Archive_Load( &archiveQueue.stopped ) ||
	     Archive_Load( &archiveQueue.stopping ) || !Race_ValidKey( key ) || ( bank != 0 && bank != 1 ) ) return 0;
	memcpy( &h, header, sizeof(h) );
	head = Archive_Load( &ghostQueue.head );
	tail = Archive_Load( &ghostQueue.tail );
	if ( pending ) {
		while ( head != tail ) {
			raceGhostHeader_t queued;
			slot = &ghostQueue.writes[--head % RACE_GHOST_SLOTS];
			if ( slot->bank != bank || strcmp( slot->key, key ) ) continue;
			memcpy( &queued, slot->data, sizeof(queued) );
			if ( bytes < slot->bytes - (int)sizeof(queued) || ( h.finish && h.finish <= queued.finish ) ) return -1;
			memcpy( header, &queued, sizeof(queued) );
			memcpy( poses, slot->data + sizeof(queued), slot->bytes - sizeof(queued) );
			return 1;
		}
		return 0;
	}
	if ( h.magic != OVA_RACE_GHOST_MAGIC || h.count < 2 || h.count > OVA_RACE_GHOST_SAMPLES ||
	     bytes != h.count * OVA_RACE_GHOST_POSE_BYTES || h.step < 50 || h.step > 1600 ||
	     h.finish <= 0 || h.finish > h.step * h.count + 200 ||
	     head - tail >= RACE_GHOST_SLOTS ) return 0;
	slot = &ghostQueue.writes[head % RACE_GHOST_SLOTS];
	memcpy( slot->key, key, sizeof(slot->key) );
	slot->bank = bank;
	slot->bytes = (int)sizeof(h) + bytes;
	memcpy( slot->data, &h, sizeof(h) );
	memcpy( slot->data + sizeof(h), poses, bytes );
	Archive_Store( &ghostQueue.head, head + 1 );
	Archive_Wake();
	return 1;
}

static qboolean Race_GhostProcess( void ) {
	const unsigned tail = Archive_Load( &ghostQueue.tail );
	const ghostWrite_t *slot = &ghostQueue.writes[tail % RACE_GHOST_SLOTS];
	char dir[MAX_OSPATH], path[MAX_OSPATH];
	if ( tail == Archive_Load( &ghostQueue.head ) ) return qfalse;
	if ( snprintf( dir, sizeof(dir), "%s%crace-ghosts", archiveQueue.raceRoot, PATH_SEP ) >= (int)sizeof(dir) ||
	     snprintf( path, sizeof(path), "%s%c%s-%i.dat", dir, PATH_SEP, slot->key, slot->bank ) >= (int)sizeof(path) ||
	     !Rank_Directory( dir ) || !Archive_Publish( path, slot->data, slot->bytes, qtrue ) ) {
		Archive_Store( &ghostQueue.ioError, 1 );
		return qfalse;
	}
	Archive_Store( &ghostQueue.ioError, 0 );
	Archive_Store( &ghostQueue.tail, tail + 1 );
	return qtrue;
}

static qboolean Race_ValidFinish( const raceFinish_t *finish ) {
	return memchr( finish->personal, '\0', sizeof(finish->personal) ) &&
		memchr( finish->top, '\0', sizeof(finish->top) ) &&
		memchr( finish->name, '\0', sizeof(finish->name) ) &&
		Race_ValidKey( finish->key ) && Race_ValidKey( finish->board ) &&
		Race_ValidKey( finish->player ) &&
		Race_RecordPath( finish->personal ) && Race_RecordPath( finish->top ) &&
		strcmp( finish->personal, finish->top ) &&
		Archive_GetWord( finish->route ) < OVA_RECORD_ROUTES &&
		Archive_GetWord( finish->elapsed ) >= 1 && Archive_GetWord( finish->elapsed ) <= 86400000u;
}

static int Race_ReadGeneration( const char *relative, const char *suffix, byte *data, size_t capacity ) {
	char path[MAX_OSPATH];
	Race_BuildPath( path, relative );
	memcpy( path + strlen(path) - 4, suffix, 4 );
	return Archive_ReadBoundedFile( path, data, capacity );
}

qboolean SV_RaceRank1Path( char path[MAX_OSPATH], const char *root, const char *dir, const char *board ) {
	char relative[RACE_RECORD_PATH_BYTES];
	int length, i;

	path[0] = '\0';
	if ( !root[0] || !dir || !board || !Race_ValidKey( board ) ) return qfalse;
	length = snprintf( relative, sizeof(relative), "%s/%s-top8.rec", dir, board );
	if ( length < 0 || (size_t)length >= sizeof(relative) || strncmp( relative, "race-records/", 13 ) ||
		 !OVA_FS_ValidRecordPath( relative ) ) return qfalse;
	for ( i = 0; i < length; ++i ) if ( relative[i] == '/' ) relative[i] = PATH_SEP;
	length = snprintf( path, MAX_OSPATH, "%s%c%s", root, PATH_SEP, relative );
	return length >= 0 && length < MAX_OSPATH;
}

int SV_RaceClipRead( const char *path, void *data, size_t capacity ) {
	return Archive_ReadBoundedFile( path, data, capacity );
}

qboolean SV_RaceClipCommit( const char *path, const void *data, size_t bytes ) {
	return Archive_Publish( path, data, bytes, qtrue );
}

raceRank1Result_t SV_RaceRank1Read( const char *path, const char *board, const char *player,
                                 int elapsed, char *name, int nameSize ) {
	byte data[OVA_TOP8_BYTES + 1];
	ovaRaceTop_t rows[OVA_TOP8_COUNT];
	size_t length;
	int size;

	if ( name && nameSize > 0 ) name[0] = '\0';
	if ( !path || !board || !Race_ValidKey( board ) || !player || !Race_ValidKey( player ) ||
	     elapsed < 1 || elapsed > 86400000 ) return RACE_RANK1_UNAVAILABLE;
	length = strlen( path );
	if ( length < 4 || length >= MAX_OSPATH || strcmp( path + length - 4, ".rec" ) )
		return RACE_RANK1_UNAVAILABLE;

	size = Archive_ReadBoundedFile( path, data, sizeof(data) );
	/* A backup may represent a superseded winner. Wait for a verified primary. */
	if ( !OVA_Top8Decode( data, size, board, rows ) ) return RACE_RANK1_UNAVAILABLE;

	if ( rows[0].time != elapsed || strcmp( rows[0].player, player ) )
		return RACE_RANK1_MISMATCH;
	if ( name && nameSize > 0 ) Q_strncpyz( name, rows[0].name, nameSize );
	return RACE_RANK1_MATCH;
}

static qboolean Race_StorePersonal( const raceFinish_t *finish, int route, int elapsed ) {
	byte data[OVA_RECORD_BYTES + 1], backup[OVA_RECORD_BYTES], primary[OVA_RECORD_BYTES];
	int times[OVA_RECORD_ROUTES] = { 0 };
	int size = Race_ReadGeneration( finish->personal, ".rec", data, sizeof(data) );
	qboolean valid = OVA_RecordDecode( data, size, finish->key, finish->player, times );
	if ( size == -4 ) return qfalse;
	if ( valid && times[route] && times[route] <= elapsed ) return qtrue;
	if ( !valid ) {
		size = Race_ReadGeneration( finish->personal, ".bak", data, sizeof(data) );
		if ( size == -4 ) return qfalse;
		valid = OVA_RecordDecode( data, size, finish->key, finish->player, times );
	}
	if ( !valid ) times[route] = elapsed;
	OVA_RecordEncode( backup, finish->key, finish->player, times );
	if ( !times[route] || elapsed < times[route] ) times[route] = elapsed;
	OVA_RecordEncode( primary, finish->key, finish->player, times );
	return Race_PublishPair( finish->personal, backup, primary, sizeof(primary) );
}

/* The human-readable export is derived only from the committed top eight.
 * Keep the existing recovery records authoritative. No text is read back. */
static void Race_ExportTop( const raceFinish_t *finish, const char *id, const ovaRaceTop_t *rows ) {
	char path[MAX_OSPATH], text[2048], player[OVA_NAME_PERSIST_CAPACITY];
	int i,j,n;
	Race_BuildPath(path,finish->top);
	memcpy(path+strlen(path)-4,".txt",5);
	n=snprintf(text,sizeof(text),"Race ID\t%s\nRoute\t%u\nPlace\tMilliseconds\tPlayer\n",
		id, (unsigned)Archive_GetWord(finish->route)+1);
	for (i=0; i<OVA_TOP8_COUNT && rows[i].time; ++i) {
		int len;
		if (n<0 || (size_t)n>=sizeof(text)) return;
		for (j=0; j<(int)sizeof(player)-1 && rows[i].name[j]; ++j)
			player[j]=(unsigned char)rows[i].name[j]<32 ? ' ' : rows[i].name[j];
		player[j]=0;
		len=snprintf(text+n,sizeof(text)-n,"%d\t%d\t%s\n",i+1,rows[i].time,player);
		if (len<0 || (size_t)len>=sizeof(text)-n) return;
		n+=len;
	}
	if (n>0 && (size_t)n<sizeof(text)) Archive_Publish(path,text,(size_t)n,qtrue);
}

static qboolean Race_StoreTop( const raceFinish_t *finish, int elapsed, const char *id ) {
	byte data[OVA_TOP8_BYTES + 1], backup[OVA_TOP8_BYTES], primary[OVA_TOP8_BYTES];
	ovaRaceTop_t rows[OVA_TOP8_COUNT] = { 0 };
	int size = Race_ReadGeneration( finish->top, ".rec", data, sizeof(data) );
	qboolean valid = OVA_Top8Decode( data, size, finish->board, rows );
	qboolean changed;
	if ( size == -4 ) return qfalse;
	if ( !valid ) {
		size = Race_ReadGeneration( finish->top, ".bak", data, sizeof(data) );
		if ( size == -4 ) return qfalse;
		OVA_Top8Decode( data, size, finish->board, rows );
	}
	OVA_Top8Encode( backup, finish->board, rows );
	changed = OVA_Top8Update( rows, finish->player, finish->name, elapsed );
	if ( valid && !changed ) return qtrue;
	OVA_Top8Encode( primary, finish->board, rows );
	if (!Race_PublishPair( finish->top, backup, primary, sizeof(primary) )) return qfalse;
	if (id) Race_ExportTop(finish,id,rows);
	return qtrue;
}

/* This code is shared by live application and startup replay. A replay may
 * find any prefix of the writes already published. All must be repeatable. */
static void Archive_RecordReplayOutcome( int match, qboolean complete ) {
	const unsigned outcome = (unsigned)match | (complete ? 0u : ARCHIVE_REPLAY_REJECTED);
	Archive_Store( &archiveQueue.replayOutcomes[(unsigned)match % ARCHIVE_QUEUE_SIZE], outcome );
}

static qboolean Archive_Apply( const archiveRecord_t *record ) {
	if ( record->terminal == ARCHIVE_RACE_RECORD ) {
		const byte *backup = (const byte *)record->data + RACE_RECORD_PATH_BYTES;
		return Race_PublishPair( record->data, backup, backup + record->bytes, record->bytes );
	}
	if ( record->terminal == ARCHIVE_RACE_FINISH ) {
		const raceFinish_t *finish = (const raceFinish_t *)record->data;
		const int elapsed = (int)Archive_GetWord( finish->elapsed );
		return Race_StorePersonal( finish, (int)Archive_GetWord( finish->route ), elapsed ) &&
			Race_StoreTop( finish, elapsed, record->bytes>sizeof(*finish) ? record->data+sizeof(*finish) : NULL );
	}
	if ( record->rankKind ) {
		if ( !Rank_ValidRecord( record ) ) {
			Archive_Store( &archiveQueue.rankRejected, record->match );
		} else if ( Archive_Load( &archiveQueue.rankRejected ) != (unsigned)record->match ) {
			if ( !Rank_Write( record ) ) return qfalse;
			if ( record->rankKind == OVA_RANK_STORE_COMMIT )
				Archive_Store( &archiveQueue.rankCommitted, record->match );
		}
	} else if ( record->terminal == OVA_ARCHIVE_RANKED_COMPLETE ) {
		char intent[MAX_OSPATH];
		Archive_FinalizationPath( intent, sizeof(intent), record->match, record->sequence, record->rankMatch );
		const archiveFinalization_t status = Archive_Load( &archiveQueue.rankRejected ) == (unsigned)record->rankMatch ?
			ARCHIVE_FINALIZATION_INVALID : Archive_CheckFinalization( record );
		if ( status == ARCHIVE_FINALIZATION_RETRY ) return qfalse;
		if ( status == ARCHIVE_FINALIZATION_INVALID ) {
			Archive_Store( &archiveQueue.rankRejected, record->rankMatch );
			Archive_RecordReplayOutcome( record->match, qfalse );
		} else {
			if ( !Archive_Publish( intent, record->data, record->bytes, qfalse ) ||
				!Archive_PublishFinalization( record, intent ) ) return qfalse;
			Archive_Store( &archiveQueue.completed, record->match );
			Archive_RecordReplayOutcome( record->match, qtrue );
		}
	} else {
		if ( !Archive_Write( record ) ) return qfalse;
		if ( record->terminal == OVA_ARCHIVE_COMPLETE ) {
			Archive_Store( &archiveQueue.completed, record->match );
			Archive_RecordReplayOutcome( record->match, qtrue );
		}
		if ( record->terminal == OVA_ARCHIVE_ABORT ) {
			Archive_Store( &archiveQueue.aborted, record->match );
			Archive_RecordReplayOutcome( record->match, qfalse );
		}
	}
	return qtrue;
}

static struct {
	byte wire[ARCHIVE_BATCH_BYTES];
	archiveRecord_t records[ARCHIVE_QUEUE_SIZE];
	unsigned generation, count, bytes, rejected;
} archiveBatch;

static void Archive_BatchHash( const byte *data, int bytes, char hash[65] ) {
	ovaRuleSha_t sha;
	OVA_ShaInit( &sha );
	OVA_ShaWrite( &sha, data, bytes );
	OVA_ShaFinish( &sha, hash );
}

static unsigned Archive_WireSize( const archiveRecord_t *record ) {
	if ( record->terminal == ARCHIVE_RACE_RECORD )
		return RACE_RECORD_PATH_BYTES + 2 * record->bytes;
	return record->bytes + (record->rankKind ? RANK_PATH_BYTES : 0);
}

static void Archive_EncodeBatch( unsigned start, unsigned end, unsigned rejected ) {
	byte *wire = archiveBatch.wire;
	char hash[65];
	unsigned i;
	archiveBatch.count = end - start;
	memcpy( wire, "OVA1", 4 );
	Archive_PutWord( wire + 4, archiveBatch.generation + 1 );
	Archive_PutWord( wire + 8, archiveBatch.count );
	Archive_PutWord( wire + 12, rejected );
	wire += ARCHIVE_BATCH_HEADER;
	for ( i = 0; i < archiveBatch.count; ++i ) {
		const archiveRecord_t *r = &archiveQueue.records[(start + i) % ARCHIVE_QUEUE_SIZE];
		const unsigned size = Archive_WireSize( r );
		Archive_PutWord( wire, r->match );
		Archive_PutWord( wire + 4, r->sequence );
		Archive_PutWord( wire + 8, r->bytes );
		Archive_PutWord( wire + 12, r->terminal );
		Archive_PutWord( wire + 16, r->rankKind );
		Archive_PutWord( wire + 20, r->rankMatch );
		memcpy( wire + ARCHIVE_BATCH_RECORD, r->data, size );
		wire += ARCHIVE_BATCH_RECORD + size;
	}
	Archive_BatchHash( archiveBatch.wire, (int)(wire - archiveBatch.wire), hash );
	memcpy( wire, hash, ARCHIVE_BATCH_SEAL );
	archiveBatch.bytes = (unsigned)(wire - archiveBatch.wire) + ARCHIVE_BATCH_SEAL;
}

static qboolean Archive_DecodeBatch( unsigned bytes ) {
	const byte *wire = archiveBatch.wire;
	const byte *end;
	unsigned count, i;
	char hash[65];

	if ( bytes < ARCHIVE_BATCH_HEADER + ARCHIVE_BATCH_RECORD + ARCHIVE_BATCH_SEAL ||
		memcmp( wire, "OVA1", 4 ) ) return qfalse;
	end = wire + bytes - ARCHIVE_BATCH_SEAL;
	Archive_BatchHash( wire, (int)(end - wire), hash );
	if ( memcmp( end, hash, ARCHIVE_BATCH_SEAL ) ) return qfalse;
	count = Archive_GetWord( wire + 8 );
	if ( !count || count > ARCHIVE_QUEUE_SIZE || !Archive_GetWord( wire + 4 ) ||
		Archive_GetWord( wire + 12 ) > OVA_RANK_STORE_ID_LIMIT ) return qfalse;

	wire += ARCHIVE_BATCH_HEADER;
	for ( i = 0; i < count; ++i ) {
		archiveRecord_t *r = &archiveBatch.records[i];
		unsigned size;
		if ( end - wire < ARCHIVE_BATCH_RECORD ) return qfalse;
		r->match = Archive_GetWord( wire );
		r->sequence = Archive_GetWord( wire + 4 );
		r->bytes = Archive_GetWord( wire + 8 );
		r->terminal = Archive_GetWord( wire + 12 );
		r->rankKind = Archive_GetWord( wire + 16 );
		r->rankMatch = Archive_GetWord( wire + 20 );
		wire += ARCHIVE_BATCH_RECORD;
		if ( r->match < 0 || r->match > ARCHIVE_ID_LIMIT ||
			r->bytes < 1 || r->bytes > ARCHIVE_RECORD_BYTES ||
			r->terminal < 0 || r->terminal > ARCHIVE_RACE_FINISH ||
			r->rankKind < 0 || r->rankKind > OVA_RANK_STORE_COMMIT ||
			r->rankMatch < 0 || r->rankMatch > OVA_RANK_STORE_ID_LIMIT ) return qfalse;
		size = Archive_WireSize( r );
		if ( size > sizeof(r->data) || end - wire < size ) return qfalse;
		memset( r->data, 0, sizeof(r->data) );
		memcpy( r->data, wire, size );
		wire += size;

		if ( r->terminal == ARCHIVE_RACE_RECORD ) {
			if ( r->match || r->sequence || r->rankKind || r->rankMatch ||
				!memchr( r->data, '\0', RACE_RECORD_PATH_BYTES ) || !Race_RecordPath( r->data ) )
				return qfalse;
			continue;
		}
		if ( r->terminal == ARCHIVE_RACE_FINISH ) {
			if ( r->match || r->sequence || r->rankKind || r->rankMatch ||
				(r->bytes != sizeof(raceFinish_t) &&
				 (r->bytes != sizeof(raceFinish_t)+OVA_GENERATED_MAP_ID_LENGTH+1 ||
				  r->data[r->bytes-1] || !OVA_GeneratedMapId(r->data+sizeof(raceFinish_t)))) ||
				!Race_ValidFinish( (const raceFinish_t *)r->data ) )
				return qfalse;
			continue;
		}
		if ( !r->match ) return qfalse;
		if ( r->rankKind ) {
			if ( r->sequence || r->terminal || r->rankMatch ||
				!memchr( r->data, '\0', RANK_PATH_BYTES ) ||
				!Rank_ValidPath( r->match, r->rankKind, r->data ) ||
				(r->rankKind == OVA_RANK_STORE_BANK && r->bytes != OVA_RANK_STORE_BANK_BYTES) ||
				(r->rankKind == OVA_RANK_STORE_COMMIT && r->bytes != OVA_RANK_STORE_MARKER_BYTES) ||
				(r->rankKind == OVA_RANK_STORE_AUDIT && (r->bytes < 100 || r->bytes > OVA_RANK_STORE_AUDIT_BYTES)) )
				return qfalse;
		} else if ( r->sequence < 1 || r->sequence > ARCHIVE_RECORD_LIMIT ||
			r->data[r->bytes - 1] != '\n' ||
			(r->terminal == OVA_ARCHIVE_RANKED_COMPLETE) != (r->rankMatch != 0) ) {
			return qfalse;
		}
	}
	if ( wire != end ) return qfalse;
	archiveBatch.count = count;
	archiveBatch.bytes = bytes;
	archiveBatch.rejected = Archive_GetWord( archiveBatch.wire + 12 );
	return qtrue;
}

typedef enum {
	ARCHIVE_BATCH_MISSING, ARCHIVE_BATCH_INVALID, ARCHIVE_BATCH_READ_ERROR, ARCHIVE_BATCH_VALID
} archiveBatchRead_t;

static archiveBatchRead_t Archive_ReadBatch( const char *path ) {
	FILE *file;
	size_t bytes;
	int extra;
	qboolean ok;

#ifdef _WIN32
	if ( GetFileAttributesA( path ) == INVALID_FILE_ATTRIBUTES )
		return GetLastError() == ERROR_FILE_NOT_FOUND ? ARCHIVE_BATCH_MISSING : ARCHIVE_BATCH_READ_ERROR;
#else
	{
		struct stat attributes;
		if ( lstat( path, &attributes ) != 0 )
			return errno == ENOENT ? ARCHIVE_BATCH_MISSING : ARCHIVE_BATCH_READ_ERROR;
	}
#endif
	if ( !Archive_RegularFile( path ) ) return ARCHIVE_BATCH_READ_ERROR;
	file = fopen( path, "rb" );
	if ( !file ) return ARCHIVE_BATCH_READ_ERROR;
	bytes = fread( archiveBatch.wire, 1, sizeof(archiveBatch.wire), file );
	extra = fgetc( file );
	ok = !ferror( file );
	fclose( file );
	if ( !ok ) return ARCHIVE_BATCH_READ_ERROR;
	return extra == EOF && Archive_DecodeBatch( (unsigned)bytes ) ? ARCHIVE_BATCH_VALID : ARCHIVE_BATCH_INVALID;
}

static qboolean Archive_PromoteBatch( const char *partial, const char *path ) {
	if ( !Archive_FlushPartial( partial ) ) return qfalse;
#ifdef _WIN32
	return MoveFileExA( partial, path, MOVEFILE_WRITE_THROUGH | MOVEFILE_REPLACE_EXISTING ) != 0;
#else
	return rename( partial, path ) == 0 && Archive_FlushDirectory( path );
#endif
}

/* A retry after an I/O error can find the exact sealed batch in either
 * name. Complete that write instead of discarding a recoverable partial. */
static qboolean Archive_PersistSnapshot( const char *path, const void *wire, size_t bytes ) {
	char partial[ARCHIVE_PARTIAL_PATH_BYTES];

	if ( Archive_Compare( path, wire, bytes ) == 1 )
		return Archive_FlushDirectory( path );
	if ( snprintf( partial, sizeof(partial), "%s.partial", path ) >= (int)sizeof(partial) )
		return qfalse;
	if ( Archive_Compare( partial, wire, bytes ) == 1 )
		return Archive_PromoteBatch( partial, path );
	return Archive_Publish( path, wire, bytes, qtrue );
}

static qboolean Archive_PreserveTornBatch( const char *partial, const char *name, unsigned generation ) {
	unsigned i;
	char target[MAX_OSPATH];
	/* Preserve failed writes for diagnosis without blocking new matches.
	 * The writer lock serializes this operation with all spool writers. */
	for ( i = 0; i < 1024; ++i ) {
		snprintf( target, sizeof(target), "%s%c%s-%u-%u.interrupted",
			archiveQueue.directory, PATH_SEP, name, generation, i );
#ifdef _WIN32
		if ( MoveFileExA( partial, target, MOVEFILE_WRITE_THROUGH ) ) return qtrue;
		if ( GetLastError() != ERROR_ALREADY_EXISTS && GetLastError() != ERROR_FILE_EXISTS ) return qfalse;
#else
		if ( link( partial, target ) == 0 )
			return Archive_FlushDirectory( target ) && unlink( partial ) == 0;
		if ( errno != EEXIST ) return qfalse;
#endif
	}
	return qfalse;
}

static qboolean Archive_ReplayBatch( const char *path ) {
	unsigned i;
	if ( !Archive_FlushDirectory( path ) ) return qfalse;
	Archive_Store( &archiveQueue.rankRejected, archiveBatch.rejected );
	for ( i = 0; i < archiveBatch.count; ++i )
		if ( !Archive_Apply( &archiveBatch.records[i] ) ) return qfalse;
	archiveBatch.generation = Archive_GetWord( archiveBatch.wire + 4 );
	return qtrue;
}

static qboolean Archive_RecoverBatch( const char *path ) {
	char partial[MAX_OSPATH];
	archiveBatchRead_t status = Archive_ReadBatch( path );
	/* A successor may extend the previous batch with events accepted during
	 * an output outage. Reapply the old generation before promoting the new
	 * one. The shared prefix is safe to replay through Archive_Apply. */
	if ( status == ARCHIVE_BATCH_VALID ) {
		if ( !Archive_ReplayBatch( path ) ) return qfalse;
	} else if ( status != ARCHIVE_BATCH_MISSING ) {
		return qfalse;
	}
	snprintf( partial, sizeof(partial), "%s.partial", path );
	status = Archive_ReadBatch( partial );
	if ( status == ARCHIVE_BATCH_MISSING ) return qtrue;
	if ( status == ARCHIVE_BATCH_READ_ERROR ) return qfalse;
	if ( status == ARCHIVE_BATCH_INVALID )
		return Archive_PreserveTornBatch( partial, "writer", archiveBatch.generation + 1 );
	if ( archiveBatch.generation == UINT32_MAX ||
		Archive_GetWord( archiveBatch.wire + 4 ) != archiveBatch.generation + 1 ) return qfalse;
	return Archive_PromoteBatch( partial, path ) && Archive_ReplayBatch( path );
}

static qboolean Profile_Write( const profileStore_t *store, const profileRecord_t *record ) {
	char version[MAX_OSPATH], directory[MAX_OSPATH], path[MAX_OSPATH];
	snprintf( version, sizeof(version), "%s%cv1", store->directory, PATH_SEP );
	snprintf( directory, sizeof(directory), "%s%c%d", version, PATH_SEP, record->port );
	snprintf( path, sizeof(path), "%s%c%s.%d.dat", directory, PATH_SEP, record->key, record->bank );
	if ( !Rank_Directory( store->directory ) || !Rank_Directory( version ) ||
		!Rank_Directory( directory ) ) return qfalse;
	if ( Archive_RegularFile( path ) && Archive_Compare( path, record->wire, store->format->bytes ) == 1 ) {
		return Archive_FlushDirectory( path );
	}
	return Archive_Publish( path, record->wire, store->format->bytes, qtrue );
}

static void Profile_Path( const profileStore_t *store, char path[MAX_OSPATH], int port, const char *key, int bank ) {
	snprintf( path, MAX_OSPATH, "%s%cv1%c%d%c%s.%d.dat", store->directory,
		PATH_SEP, PATH_SEP, port, PATH_SEP, key, bank );
}

static qboolean Award_MergeDelta( const profileStore_t *store, const profileRecord_t *delta, profileRecord_t *result ) {
#define AWARD_KIND(id,name,description,kind) kind,
	static const byte kinds[] = { OVA_AWARD_STATS(AWARD_KIND) };
#undef AWARD_KIND
	byte wire[OVA_AWARD_WIRE_BYTES + 1], previous[OVA_AWARD_WIRE_BYTES];
	unsigned serial = 0;
	int best = -1, i, bytes;
	qboolean invalid = qfalse, sameMatch;
	char path[MAX_OSPATH], seal[65];

	for ( i = 0; i < 2; ++i ) {
		Profile_Path( store, path, delta->port, delta->key, i );
		bytes = Archive_ReadBoundedFile( path, wire, sizeof(wire) );
		if ( bytes == -4 ) return qfalse;
		if ( !bytes ) continue;
		if ( !OVA_AwardNormalize( wire, bytes ) ) {
			invalid = qtrue;
			continue;
		}
		if ( OVA_AwardWord( wire + 4 ) > serial ) {
			serial = OVA_AwardWord( wire + 4 );
			memcpy( previous, wire, sizeof(previous) );
			best = i;
		}
	}
	if ( (best < 0 && invalid) || serial >= OVA_RANK_STORE_ID_LIMIT ) return qfalse;
	memcpy( result->wire, delta->wire, OVA_AWARD_WIRE_BYTES );
	result->bank = best == 0 ? 1 : 0;
	OVA_AwardPutWord( result->wire + 4, serial+1 );
	sameMatch = best >= 0 && OVA_AwardWord( result->wire+8 ) &&
		OVA_AwardWord( previous+8 ) == OVA_AwardWord( result->wire+8 );
	if ( best >= 0 ) {
		for ( i = 0; i < 2*OVA_STAT_COUNT; ++i ) {
			byte *word = result->wire + 16 + 4*i;
			if ( i < OVA_STAT_COUNT || sameMatch ) {
				OVA_AwardPutWord( word, OVA_AwardCounterMerge(
					OVA_AwardWord( previous+16+4*i ), OVA_AwardWord( word ), kinds[i%OVA_STAT_COUNT] ) );
			}
		}
	}
	Archive_BatchHash( result->wire, OVA_AWARD_WIRE_BYTES-64, seal );
	memcpy( result->wire+OVA_AWARD_WIRE_BYTES-64, seal, 64 );
	return qtrue;
}

static qboolean Award_ValidRecord( int bank, const byte *wire ) {
	char hash[65];
	int i;

	if ( bank < 0 || bank > PROFILE_DELTA ||
		Archive_GetWord( wire ) != OVA_AWARD_STORE_MAGIC ||
		!Archive_GetWord( wire + 4 ) || Archive_GetWord( wire + 4 ) > OVA_RANK_STORE_ID_LIMIT ||
		Archive_GetWord( wire + 8 ) > OVA_RANK_STORE_ID_LIMIT ||
		Archive_GetWord( wire + 12 ) != OVA_STAT_COUNT ) return qfalse;
	for ( i = 0; i < 2*OVA_STAT_COUNT; ++i )
		if ( OVA_AwardWord( wire+16+4*i ) > OVA_AWARD_COUNTER_MAX ) return qfalse;
	Archive_BatchHash( wire, OVA_AWARD_WIRE_BYTES - 64, hash );
	return !memcmp( wire + OVA_AWARD_WIRE_BYTES - 64, hash, 64 );
}

static int Comm_DecodeBank( const byte *wire, int bytes, ovaCommSettings_t *settings ) {
	char seal[65];
	if ( bytes != OVA_COMM_BYTES ) return -1;
	Archive_BatchHash( wire, OVA_COMM_BYTES - 64, seal );
	if ( memcmp( seal, wire + OVA_COMM_BYTES - 64, 64 ) ) return -1;
	return OVA_CommDecode( wire, settings );
}

static qboolean Comm_ValidRecord( int bank, const byte *wire ) {
	ovaCommSettings_t settings;
	unsigned i;
	if ( bank == 0 || bank == 1 ) return Comm_DecodeBank( wire, OVA_COMM_BYTES, &settings ) > 0;
	if ( bank != PROFILE_DELTA || wire[1] > 1 ) return qfalse;
	if ( wire[0] == OVA_COMM_OP_MUTE_PLAYER ) {
		if ( !OVA_CommKeyValid( (const char *)wire + 2 ) ) return qfalse;
		i = 2 + 65;
	} else {
		if ( wire[0] != OVA_COMM_OP_RECEIVE && wire[0] != OVA_COMM_OP_MUTE_ALL ) return qfalse;
		i = 2;
	}
	for ( ; i < OVA_COMM_BYTES; ++i )
		if ( wire[i] ) return qfalse;
	return qtrue;
}

static qboolean Comm_MergeDelta( const profileStore_t *store, const profileRecord_t *delta, profileRecord_t *result ) {
	ovaCommSettings_t settings = { 1 }, candidate;
	byte wire[OVA_COMM_BYTES + 1];
	char path[MAX_OSPATH], hash[65];
	qboolean invalid = qfalse;
	int i, bank = -1, sequence = 0;

	for ( i = 0; i < 2; ++i ) {
		int bytes, serial;
		Profile_Path( store, path, delta->port, delta->key, i );
		bytes = Archive_ReadBoundedFile( path, wire, sizeof(wire) );
		if ( bytes == -4 ) return qfalse;
		if ( !bytes ) continue;
		serial = Comm_DecodeBank( wire, bytes, &candidate );
		if ( serial < 0 ) {
			invalid = qtrue;
		} else if ( serial > sequence ) {
			sequence = serial;
			bank = i;
			settings = candidate;
		}
	}
	if ( (bank < 0 && invalid) || sequence >= 0x7ffffffe ) return qfalse;
	/* At the list limit the extra mute remains session-only. */
	OVA_CommApply( &settings, delta->wire[0], delta->wire[1], (const char *)delta->wire + 2 );
	result->bank = bank == 0 ? 1 : 0;
	memset( result->wire, 0, OVA_COMM_BYTES );
	memcpy( result->wire, "OVAC", 4 );
	Archive_PutWord( result->wire + 4, sequence + 1 );
	result->wire[8] = settings.receive;
	result->wire[9] = settings.muteAll;
	result->wire[10] = settings.count;
	memcpy( result->wire + 12, settings.muted, settings.count * 65 );
	Archive_BatchHash( result->wire, OVA_COMM_BYTES - 64, hash );
	memcpy( result->wire + OVA_COMM_BYTES - 64, hash, 64 );
	return qtrue;
}

static qboolean Profile_AddressValid( int port, const char *key ) {
	return port > 0 && port <= 65535 && strlen( key ) == 64 && Rank_Hex( key );
}

static profileRecord_t *Profile_Slot( profileStore_t *store, unsigned position ) {
	return &store->records[position % store->format->capacity];
}

static byte *Profile_Payload( profileStore_t *store, unsigned position ) {
	return store->payload + (position % store->format->capacity) * store->format->bytes;
}

static archiveBatchRead_t Profile_ReadJournal( profileStore_t *store, const char *path, unsigned *generation, unsigned *count ) {
	const byte *wire = store->journalWire, *entry;
	const unsigned stride = PROFILE_ENTRY_HEADER + store->format->bytes;
	const int bytes = Archive_ReadBoundedFile( path, store->journalWire,
		PROFILE_JOURNAL_BYTES( store->format->capacity, store->format->bytes ) + 1 );
	char hash[65], key[65];
	unsigned i;

	if ( !bytes ) return ARCHIVE_BATCH_MISSING;
	if ( bytes == -4 ) return ARCHIVE_BATCH_READ_ERROR;
	if ( bytes < PROFILE_JOURNAL_HEADER + 64 || Archive_GetWord( wire ) != store->format->magic )
		return ARCHIVE_BATCH_INVALID;
	*generation = Archive_GetWord( wire + 4 );
	*count = Archive_GetWord( wire + 8 );
	if ( !*generation || *count > store->format->capacity ||
		bytes != (int)(PROFILE_JOURNAL_HEADER + *count * stride + 64) )
		return ARCHIVE_BATCH_INVALID;
	Archive_BatchHash( wire, bytes - 64, hash );
	if ( memcmp( hash, wire + bytes - 64, 64 ) ) return ARCHIVE_BATCH_INVALID;
	for ( i = 0, entry = wire + PROFILE_JOURNAL_HEADER; i < *count; ++i, entry += stride ) {
		memcpy( key, entry + 8, 64 );
		key[64] = '\0';
		if ( !Profile_AddressValid( Archive_GetWord( entry ), key ) ||
			!store->format->validate( Archive_GetWord( entry + 4 ), entry + PROFILE_ENTRY_HEADER ) )
			return ARCHIVE_BATCH_INVALID;
	}
	return ARCHIVE_BATCH_VALID;
}

static void Profile_LoadJournal( profileStore_t *store, unsigned count ) {
	const byte *entry = store->journalWire + PROFILE_JOURNAL_HEADER;
	const unsigned stride = PROFILE_ENTRY_HEADER + store->format->bytes;
	unsigned i;

	for ( i = 0; i < count; ++i, entry += stride ) {
		profileRecord_t *record = Profile_Slot( store, i );
		record->wire = Profile_Payload( store, i );
		record->port = Archive_GetWord( entry );
		record->bank = Archive_GetWord( entry + 4 );
		memcpy( record->key, entry + 8, 64 );
		record->key[64] = '\0';
		memcpy( record->wire, entry + PROFILE_ENTRY_HEADER, store->format->bytes );
	}
	store->end = count;
}

static qboolean Profile_RecoverJournal( profileStore_t *store ) {
	char partial[ARCHIVE_PARTIAL_PATH_BYTES];
	const char *path = store->journal;
	unsigned generation = 0, count, next, pending;
	archiveBatchRead_t status = Profile_ReadJournal( store, path, &generation, &count );

	if ( status == ARCHIVE_BATCH_VALID ) {
		if ( !Archive_FlushDirectory( path ) ) return qfalse;
		Profile_LoadJournal( store, count );
	} else if ( status != ARCHIVE_BATCH_MISSING ) {
		return qfalse;
	} else {
		store->end = 0;
	}

	snprintf( partial, sizeof(partial), "%s.partial", path );
	status = Profile_ReadJournal( store, partial, &next, &pending );
	if ( status == ARCHIVE_BATCH_VALID ) {
		/* Each successor is a complete pending snapshot. Replaying its
		 * predecessor first could apply an unprepared delta twice. */
		if ( generation == UINT32_MAX || next != generation + 1 ||
			!Archive_PromoteBatch( partial, path ) ) return qfalse;
		generation = next;
		Profile_LoadJournal( store, pending );
	} else if ( status == ARCHIVE_BATCH_READ_ERROR ||
		(status == ARCHIVE_BATCH_INVALID && !Archive_PreserveTornBatch( partial, store->format->journal, generation + 1 )) ) {
		return qfalse;
	}
	store->generation = generation;
	Archive_Store( &store->durable, store->end );
	Archive_Store( &store->head, store->end );
	Archive_Store( &store->ready, 1 );
	return qtrue;
}

static qboolean Profile_PublishJournal( profileStore_t *store ) {
	if ( !Archive_PersistSnapshot( store->journal, store->journalWire, store->journalBytes ) ) return qfalse;
	store->generation++;
	store->journalBytes = 0;
	Archive_Store( &store->durable, store->end );
	return qtrue;
}

static qboolean Profile_SyncJournal( profileStore_t *store, unsigned tail, unsigned head,
                                  const profileRecord_t *prepared ) {
	byte *wire = store->journalWire, *entry;
	const unsigned stride = PROFILE_ENTRY_HEADER + store->format->bytes;
	char hash[65];
	unsigned i;

	/* Complete an interrupted write with exactly the same bytes. */
	if ( store->journalBytes && !Profile_PublishJournal( store ) ) return qfalse;
	if ( store->end == head && (tail != head || store->start == tail) &&
		(!prepared || (store->start == tail && store->journalPrepared)) ) return qtrue;
	if ( store->generation == UINT32_MAX ) return qfalse;
	Archive_PutWord( wire, store->format->magic );
	Archive_PutWord( wire + 4, store->generation + 1 );
	Archive_PutWord( wire + 8, head - tail );
	for ( i = tail, entry = wire + PROFILE_JOURNAL_HEADER; i != head; ++i, entry += stride ) {
		const profileRecord_t *record = (i == tail && prepared) ? prepared : Profile_Slot( store, i );
		Archive_PutWord( entry, record->port );
		Archive_PutWord( entry + 4, record->bank );
		memcpy( entry + 8, record->key, 64 );
		memcpy( entry + PROFILE_ENTRY_HEADER, record->wire, store->format->bytes );
	}
	Archive_BatchHash( wire, entry - wire, hash );
	memcpy( entry, hash, 64 );
	store->journalBytes = entry - wire + 64;
	store->start = tail;
	store->end = head;
	store->journalPrepared = prepared != NULL;
	return Profile_PublishJournal( store );
}

/* Publish the pending suffix before any bank write. Once a delta has
 * been merged, journal the exact replacement bank before exposing it. */
static qboolean Profile_Process( profileStore_t *store ) {
	const profileRecord_t *record = NULL;
	unsigned head, tail;

	if ( !Archive_Load( &store->ready ) && !Profile_RecoverJournal( store ) ) goto retry;
	tail = Archive_Load( &store->tail );
	head = Archive_Load( &store->head );
	if ( tail != head ) {
		record = Profile_Slot( store, tail );
		if ( record->bank == PROFILE_DELTA ) {
			if ( !store->deltaPrepared ) {
				store->prepared.port = record->port;
				memcpy( store->prepared.key, record->key, sizeof(record->key) );
				store->deltaPrepared = store->format->merge( store, record, &store->prepared );
			}
			record = store->deltaPrepared ? &store->prepared : NULL;
		}
	}
	if ( !Profile_SyncJournal( store, tail, head, store->deltaPrepared ? &store->prepared : NULL ) ) goto retry;
	if ( tail != head ) {
		if ( !record || !Profile_Write( store, record ) ) goto retry;
		store->deltaPrepared = qfalse;
		Archive_Store( &store->tail, tail + 1 );
	}
	Archive_Store( &store->ioError, 0 );
	return tail != head;

retry:
	Archive_Store( &store->ioError, 1 );
	return qfalse;
}

/* The journal is private to the profile. Only an atomically finalized,
 * checksummed journal may replace the already published admin configuration. */
static qboolean AdminStoreLoadJournal( void ) {
	char hash[65];
	const byte *cursor = adminJournalWire + 8, *end;
	unsigned i, count;
	int size = Archive_ReadBoundedFile( adminStore.journal, adminJournalWire, sizeof(adminJournalWire) );

	if ( !size ) return qtrue;
	if ( size < 8 + 64 || Archive_GetWord( adminJournalWire ) != ADMIN_STORE_MAGIC ) return qfalse;
	end = adminJournalWire + size - 64;
	Archive_BatchHash( adminJournalWire, size - 64, hash );
	if ( memcmp( end, hash, 64 ) ) return qfalse;
	count = Archive_GetWord( adminJournalWire + 4 );
	if ( !count || count > ADMIN_STORE_QUEUE_SIZE ) return qfalse;
	for ( i = 0; i < count; ++i ) {
		adminStoreRecord_t *record = &adminStore.entries[i];
		const byte *nul;
		unsigned bytes;
		if ( end - cursor < 4 + OVA_ADMIN_CONFIG_PATH_BYTES ) return qfalse;
		bytes = Archive_GetWord( cursor );
		cursor += 4;
		nul = memchr( cursor, 0, OVA_ADMIN_CONFIG_PATH_BYTES );
		if ( !nul || !bytes || bytes >= OVA_ADMIN_CONFIG_MAX_BYTES ||
			!AdminStorePath( (const char *)cursor, record->path ) ) return qfalse;
		Q_strncpyz( record->name, (const char *)cursor, sizeof(record->name) );
		cursor += OVA_ADMIN_CONFIG_PATH_BYTES;
		if ( bytes > (unsigned)(end - cursor) || memchr( cursor, 0, bytes ) ) return qfalse;
		memcpy( record->data, cursor, bytes );
		record->bytes = (int)bytes;
		cursor += bytes;
	}
	if ( cursor != end ) return qfalse;
	Archive_Store( &adminStore.head, count );
	Archive_Store( &adminStore.durable, count );
	return qtrue;
}

static qboolean AdminStoreSeal( unsigned tail, unsigned head ) {
	byte *cursor = adminJournalWire + 8;
	char hash[65];
	unsigned i;
	Archive_PutWord( adminJournalWire, ADMIN_STORE_MAGIC );
	Archive_PutWord( adminJournalWire + 4, head - tail );
	for ( i = tail; i != head; ++i ) {
		const adminStoreRecord_t *record = &adminStore.entries[i % ADMIN_STORE_QUEUE_SIZE];
		Archive_PutWord( cursor, record->bytes );
		cursor += 4;
		memset( cursor, 0, OVA_ADMIN_CONFIG_PATH_BYTES );
		memcpy( cursor, record->name, strlen(record->name) );
		cursor += OVA_ADMIN_CONFIG_PATH_BYTES;
		memcpy( cursor, record->data, record->bytes );
		cursor += record->bytes;
	}
	Archive_BatchHash( adminJournalWire, (int)(cursor - adminJournalWire), hash );
	memcpy( cursor, hash, 64 );
	return Archive_Publish( adminStore.journal, adminJournalWire, cursor - adminJournalWire + 64, qtrue );
}

/* Admin snapshots have their own bounded queue so a blocked admin file
 * cannot hold up match, rank, or player records. The worker owns disk I/O. */
static qboolean AdminStoreProcess( void ) {
	const unsigned tail = Archive_Load( &adminStore.tail );
	const unsigned head = Archive_Load( &adminStore.head );
	const adminStoreRecord_t *record;
	char directory[MAX_OSPATH], *p;

	if ( tail == head ) return qfalse;
	if ( head != Archive_Load( &adminStore.durable ) ) {
		if ( !AdminStoreSeal( tail, head ) ) {
			Archive_Store( &adminStore.ioError, 1 );
			return qfalse;
		}
		Archive_Store( &adminStore.durable, head );
	}
	record = &adminStore.entries[tail % ADMIN_STORE_QUEUE_SIZE];
	Q_strncpyz( directory, record->path, sizeof(directory) );
	for ( p = directory + strlen( archiveQueue.raceRoot ); (p = strchr(p, PATH_SEP)); ++p ) {
		if ( p == directory || p[-1] == PATH_SEP ) continue;
		*p = '\0';
		if ( !Rank_Directory( directory ) ) {
			Archive_Store( &adminStore.ioError, 1 );
			return qfalse;
		}
		*p = PATH_SEP;
	}
	if ( !Archive_Publish( record->path, record->data, record->bytes, qtrue ) ) {
		Archive_Store( &adminStore.ioError, 1 );
		return qfalse;
	}
	/* Keep the sealed batch until every included write is published. A
	 * crash before cleanup can replay that batch in its original order. */
	if ( tail + 1 == head &&
		((remove( adminStore.journal ) != 0 && errno != ENOENT) ||
		 !Archive_FlushDirectory( adminStore.journal )) ) {
		Archive_Store( &adminStore.ioError, 1 );
		return qfalse;
	}
	Archive_Store( &adminStore.tail, tail + 1 );
	Archive_Store( &adminStore.ioError, 0 );
	return qtrue;
}

#include "ova_rank_index.inc"

#ifdef _WIN32
static unsigned __stdcall Archive_Worker( void *unused )
#else
static void *Archive_Worker( void *unused )
#endif
{
	unsigned readPosition = 0, durableEnd = 0, encodedEnd = 0;
	unsigned batchStart = 0, batchRejected = 0;
	qboolean batchEncoded = qfalse, outputBlocked = qfalse;
	qboolean rankRecovered = qfalse;
	char journal[MAX_OSPATH];
	(void)unused;

	snprintf( journal, sizeof(journal), "%s%cwriter.wal", archiveQueue.directory, PATH_SEP );
	while ( !Archive_CreateDirectories() || !Archive_Lock() ) {
		Archive_Store( &archiveQueue.ioError, 1 );
		if ( Archive_Load( &archiveQueue.stopping ) ) goto stopped;
		Archive_Pause();
	}
	/* Staged records can precede the WAL or depend on records restored by it.
	 * Recover both before publishing any standalone ranked finalizations. */
	while ( !Archive_Recover( qfalse ) || !Archive_RecoverBatch( journal ) ||
		(archiveBatch.generation && !Archive_Recover( qfalse )) || !Archive_Recover( qtrue ) ) {
		Archive_Store( &archiveQueue.ioError, 1 );
		if ( Archive_Load( &archiveQueue.stopping ) ) {
			Archive_Unlock();
			goto stopped;
		}
		Archive_Pause();
	}
	Archive_Store( &archiveQueue.ready, 1 );
	for (;;) {
		const unsigned head = Archive_Load( &archiveQueue.head );
		const qboolean awardProgress = Profile_Process( &awardQueue );
		const qboolean commProgress = Profile_Process( &commQueue );
		const qboolean adminProgress = AdminStoreProcess();
		const qboolean raceProgress = !Archive_Load( &archiveQueue.stopping ) && Race_ReadProcess();
		const qboolean indexProgress = !Archive_Load( &archiveQueue.stopping ) && RankIndex_Process();
		const qboolean ghostProgress = readPosition == head && Race_GhostProcess();
		if ( readPosition != head ) {
			if ( !batchEncoded && (readPosition == durableEnd || (outputBlocked && durableEnd != head)) ) {
				if ( readPosition == durableEnd ) {
					batchStart = readPosition;
					batchRejected = Archive_Load( &archiveQueue.rankRejected );
				}
				/* Keep the complete batch in the queue until publication finishes.
				 * If an output path fails, extend its durable journal with the
				 * accepted suffix while retaining the same recovery checkpoint. */
				encodedEnd = outputBlocked ? head : batchStart + MIN( head - batchStart, ARCHIVE_BATCH_SIZE );
				Archive_EncodeBatch( batchStart, encodedEnd, batchRejected );
				batchEncoded = qtrue;
			}
			if ( batchEncoded ) {
				if ( archiveBatch.generation == UINT32_MAX || !Archive_PersistSnapshot( journal, archiveBatch.wire, archiveBatch.bytes ) ) {
					Archive_Store( &archiveQueue.ioError, 1 );
					if ( Archive_Load( &archiveQueue.stopping ) ) break;
					Archive_Pause();
					continue;
				}
				archiveBatch.generation++;
				durableEnd = encodedEnd;
				batchEncoded = qfalse;
			}

			outputBlocked = !Archive_Apply( &archiveQueue.records[readPosition % ARCHIVE_QUEUE_SIZE] );
			if ( outputBlocked ) {
				Archive_Store( &archiveQueue.ioError, 1 );
				if ( Archive_Load( &archiveQueue.stopping ) ) {
					/* Flush a suffix accepted before shutdown even if final
					 * publication is still unavailable. */
					if ( durableEnd == Archive_Load( &archiveQueue.head ) ) break;
					continue;
				}
				Archive_Pause();
			} else {
				Archive_Store( &archiveQueue.applied, ++readPosition );
				if ( readPosition == durableEnd ) Archive_Store( &archiveQueue.tail, readPosition );
				Archive_Store( &archiveQueue.ioError, 0 );
			}
		} else if ( Archive_Load( &archiveQueue.stopping ) ) {
			break;
		} else if ( !Archive_Load( &archiveQueue.reservedId ) ||
			Archive_Load( &archiveQueue.nextId ) > Archive_Load( &archiveQueue.reservedId ) ) {
			if ( !Archive_ReserveIds( qfalse ) ) {
				Archive_Store( &archiveQueue.ioError, 1 );
				Archive_Pause();
			} else {
				Archive_Store( &archiveQueue.ioError, 0 );
			}
		} else if ( Archive_Load( &archiveQueue.rankRequested ) ) {
			Archive_Store( &archiveQueue.rankRequested, 0 );
			if ( !Archive_Load( &archiveQueue.reservedRankId ) ||
				Archive_Load( &archiveQueue.nextRankId ) > Archive_Load( &archiveQueue.reservedRankId ) ) {
				if ( !rankRecovered ) {
					rankRecovered = Rank_Recover();
					if ( rankRecovered ) Archive_Store( &archiveQueue.rankReadReady, 1 );
				}
				if ( rankRecovered ) Archive_ReserveIds( qtrue );
			}
		} else if ( !awardProgress && !commProgress && !raceProgress && !adminProgress && !indexProgress && !ghostProgress &&
			!Archive_Wait( Archive_Load( &ghostQueue.ioError ) || Archive_Load( &awardQueue.ioError ) || Archive_Load( &commQueue.ioError ) || Archive_Load( &adminStore.ioError ) ||
				Archive_Load( &rankIndex.state ) == RANK_INDEX_REQUEST ) ) {
			break;
		}
	}
	if ( Archive_Load( &archiveQueue.stopping ) ) {
		while ( Profile_Process( &awardQueue ) ) {}
		while ( Profile_Process( &commQueue ) ) {}
		while ( AdminStoreProcess() ) {}
		while ( Race_GhostProcess() ) {}
	}
	Archive_Unlock();
stopped:
	Archive_Store( &archiveQueue.stopped, 1 );
	return 0;
}

static void Profile_Configure( profileStore_t *store, const char *home, const char *game ) {
	Q_strncpyz( store->directory, FS_BuildOSPath( home, game, store->format->folder ), sizeof(store->directory) );
	snprintf( store->journal, sizeof(store->journal), "%s%c%s.wal", archiveQueue.directory, PATH_SEP, store->format->journal );
}

void SV_MatchArchiveConfigure( void ) {
	const char *home = FS_GetHomePath(), *game = FS_GetCurrentGameDir();
	size_t bankLength;
#ifdef _WIN32
	uintptr_t thread;
#else
	pthread_t thread;
#endif

	SV_MatchArchiveReset();
	if ( archiveQueue.records || Q_stricmp( game, DEFAULT_GAME ) ||
		strlen( home ) + strlen( game ) + 96 >= sizeof(archiveQueue.directory) ) {
		return;
	}
	Q_strncpyz( archiveQueue.raceRoot, FS_BuildOSPath( home, game, NULL ), sizeof(archiveQueue.raceRoot) );
	Q_strncpyz( archiveQueue.directory, FS_BuildOSPath( home, game, "ova_matches" ), sizeof(archiveQueue.directory) );
	Q_strncpyz( archiveQueue.rankDirectory, FS_BuildOSPath( home, game, "ova_rank" ), sizeof(archiveQueue.rankDirectory) );
	bankLength = strlen( archiveQueue.rankDirectory ) + 1 + RANK_BANK_RELATIVE_LENGTH;
	if ( bankLength < MAX_OSPATH && bankLength + sizeof(".partial") <= ARCHIVE_PARTIAL_PATH_BYTES ) {
		Archive_Store( &archiveQueue.rankRequested, 1 );
	} else {
		Com_Printf( "OVA_RANK_STORE: fs_homepath is too long for rating banks; use a shorter server home directory\n" );
		archiveQueue.rankDirectory[0] = '\0';
	}
	Profile_Configure( &awardQueue, home, game );
	Profile_Configure( &commQueue, home, game );
	Q_strncpyz( adminStore.journal, FS_BuildOSPath( home, game, "ova_matches/admin.wal" ), sizeof(adminStore.journal) );
	/* GAME_INIT reads moderation state immediately. Recover the bounded
	 * snapshot once, before starting the worker and entering the game. */
	adminStore.invalidJournal = !AdminStoreLoadJournal();
	if ( adminStore.invalidJournal ) {
		Com_Printf( "OVA_ADMIN_STORE: invalid recovery journal, configuration writes disabled\n" );
	}
	archiveQueue.records = calloc( ARCHIVE_QUEUE_SIZE, sizeof(*archiveQueue.records) );
	if ( !archiveQueue.records ) {
		goto failed;
	}
#ifdef _WIN32
	archiveWake = CreateEventA( NULL, FALSE, FALSE, NULL );
	if ( !archiveWake ) {
		goto failed;
	}
	thread = _beginthreadex( NULL, 0, Archive_Worker, NULL, 0, NULL );
	if ( !thread ) {
		CloseHandle( archiveWake );
		goto failed;
	}
	CloseHandle( (HANDLE)thread );
#else
	if ( sem_init( &archiveWake, 0, 0 ) ) {
		goto failed;
	}
	if ( pthread_create( &thread, NULL, Archive_Worker, NULL ) ) {
		sem_destroy( &archiveWake );
		goto failed;
	}
	pthread_detach( thread );
#endif
	return;

failed:
	free( archiveQueue.records );
	archiveQueue.records = NULL;
	Com_Printf( "OVA_MATCH_ARCHIVE: cannot start writer\n" );
}

int SV_MatchArchiveReserve( void ) {
	unsigned id;
	if ( !archiveQueue.records || Archive_Load( &archiveQueue.stopped ) ) {
		return 0;
	}
	id = Archive_Load( &archiveQueue.nextId );
	if ( !id || id > Archive_Load( &archiveQueue.reservedId ) ) {
		Archive_Wake();
		return 0;
	}
	Archive_Store( &archiveQueue.nextId, id + 1 );
	archiveMatch = id;
	archiveSequence = 0;
	archiveTerminal = OVA_ARCHIVE_EVENT;
	if ( id == Archive_Load( &archiveQueue.reservedId ) ) {
		Archive_Wake();
	}
	return archiveMatch;
}

static archiveRecord_t *Archive_Allocate( unsigned *position, qboolean abort ) {
	const unsigned limit = abort ? ARCHIVE_QUEUE_SIZE : ARCHIVE_QUEUE_NORMAL_LIMIT;
	if ( !archiveQueue.records || Archive_Load( &archiveQueue.stopping ) ||
		Archive_Load( &archiveQueue.stopped ) ) return NULL;
	*position = Archive_Load( &archiveQueue.head );
	if ( *position - Archive_Load( &archiveQueue.tail ) >= limit ) return NULL;
	return &archiveQueue.records[*position % ARCHIVE_QUEUE_SIZE];
}

static void Archive_Submit( unsigned position ) {
	Archive_Store( &archiveQueue.head, position + 1 );
	Archive_Wake();
}

static qboolean Race_SameRecord( const char *primary, const char *path, size_t length ) {
	return strlen( primary ) == length && !strncmp( primary, path, length - 4 );
}

int SV_RaceFinishSubmit( const char *dir, const char *key, const char *board, const char *player,
                         const char *name, int route, int elapsed ) {
	unsigned position;
	archiveRecord_t *record;
	raceFinish_t finish = { 0 };
	size_t personalLength, topLength;
	int i;

	if ( route < 0 || route >= OVA_RECORD_ROUTES || elapsed < 1 || elapsed > 86400000 ||
		!Race_ValidKey( key ) || !Race_ValidKey( board ) || !Race_ValidKey( player ) ) return 0;
	snprintf( finish.personal, sizeof(finish.personal), "%s/%.32s-%.32s.rec", dir, key, player );
	snprintf( finish.top, sizeof(finish.top), "%s/%s-top8.rec", dir, board );
	if ( !Race_RecordPath( finish.personal ) || !Race_RecordPath( finish.top ) ) return 0;
	record = Archive_Allocate( &position, qfalse );
	if ( !record ) return 0;
	memcpy( finish.key, key, sizeof(finish.key) );
	memcpy( finish.board, board, sizeof(finish.board) );
	memcpy( finish.player, player, sizeof(finish.player) );
	Q_strncpyz( finish.name, name, sizeof(finish.name) );
	Archive_PutWord( finish.route, (unsigned)route );
	Archive_PutWord( finish.elapsed, (unsigned)elapsed );
	record->match = record->sequence = record->rankKind = record->rankMatch = 0;
	record->terminal = ARCHIVE_RACE_FINISH;
	record->bytes = sizeof(finish);
	memcpy( record->data, &finish, sizeof(finish) );
	{
		const char *map=Cvar_VariableString("mapname");
		if (OVA_GeneratedMapName(map) && sizeof(finish)+OVA_GENERATED_MAP_ID_LENGTH+1<=sizeof(record->data)) {
			memcpy(record->data+sizeof(finish),map+sizeof(OVA_GENERATED_MAP_PREFIX)-1,OVA_GENERATED_MAP_ID_LENGTH+1);
			record->bytes+=OVA_GENERATED_MAP_ID_LENGTH+1;
		}
	}

	personalLength = strlen( finish.personal );
	topLength = strlen( finish.top );
	for ( i = 0; i < RACE_READ_SLOTS; ++i ) {
		raceRead_t *request = &raceReads[i];
		if ( Archive_Load( &request->state ) == RACE_READ_FREE ) continue;
		if ( Race_SameRecord( request->path, finish.personal, personalLength ) ||
			 Race_SameRecord( request->path, finish.top, topLength ) )
			request->invalidated = qtrue;
	}
	Archive_Submit( position );
	return 1;
}

/* Both callers supply a path they validate or construct before submitting. */
static int Archive_ReadCached( const char *path, void *data, int capacity ) {
	raceRead_t *slot = NULL;
	int i, result;
	for ( i = 0; i < RACE_READ_SLOTS; ++i ) {
		raceRead_t *candidate = &raceReads[(raceReadNext + i) % RACE_READ_SLOTS];
		unsigned state = Archive_Load( &candidate->state );
		if ( state != RACE_READ_FREE && !strcmp( candidate->path, path ) ) {
			if ( candidate->invalidated ) {
				if ( state == RACE_READ_REQUEST ) return -2;
				slot = candidate;
				break;
			}
			if ( state == RACE_READ_REQUEST ) return -2;
			result = candidate->size;
			if ( result == -4 ) {
				if ( (int)((unsigned)Sys_Milliseconds() - candidate->retryAfter) < 0 )
					return -4;
				slot = candidate;
				break;
			}
			if ( result > capacity ) return -1;
			if ( result > 0 ) memcpy( data, candidate->data, result );
			return result;
		}
		if ( !slot && state != RACE_READ_REQUEST ) slot = candidate;
	}
	if ( !slot ) return -2;
	Q_strncpyz( slot->path, path, sizeof(slot->path) );
	slot->invalidated = qfalse;
	slot->retryAfter = (unsigned)Sys_Milliseconds() + RACE_READ_RETRY_MSEC;
	raceReadNext = (unsigned)(slot - raceReads + 1) % RACE_READ_SLOTS;
	Archive_Store( &slot->state, RACE_READ_REQUEST );
	Archive_Store( &raceReadSubmitted, Archive_Load( &raceReadSubmitted ) + 1 );
	Archive_Wake();
	return -2;
}

int SV_RaceRecordRead( const char *path, void *data, int capacity ) {
	unsigned head;
	const unsigned tail = Archive_Load( &archiveQueue.applied );
	const size_t length = strlen( path );
	const qboolean backup = !strcmp( path + length - 4, ".bak" );
	if ( !archiveQueue.records || Archive_Load( &archiveQueue.stopped ) ||
		 Archive_Load( &archiveQueue.stopping ) ||
		 strlen( archiveQueue.raceRoot ) + 1 + length >= MAX_OSPATH ) return -3;
	if ( !Archive_Load( &archiveQueue.ready ) ) return -2;
	/* Retire any cached disk read of a path whenever a new write is queued
	 * (see submit), with an in-flight read discarded on completion. */
	head = Archive_Load( &archiveQueue.head );
	/* Published slots stay immutable until the producer reuses them.
	 * Read the newest accepted value even across a map restart/reconnect. */
	while ( head != tail ) {
		const archiveRecord_t *record = &archiveQueue.records[--head % ARCHIVE_QUEUE_SIZE];
		if ( record->terminal == ARCHIVE_RACE_FINISH ) {
			const raceFinish_t *finish = (const raceFinish_t *)record->data;
			if ( Race_SameRecord( finish->personal, path, length ) ||
				 Race_SameRecord( finish->top, path, length ) ) return -2;
		}
		if ( record->terminal != ARCHIVE_RACE_RECORD || !Race_SameRecord( record->data, path, length ) )
			continue;
		if ( record->bytes > capacity ) return -1;
		memcpy( data, record->data + RACE_RECORD_PATH_BYTES +
			(backup ? 0 : record->bytes), record->bytes );
		return record->bytes;
	}
	return Archive_ReadCached( path, data, capacity );
}

int SV_MatchArchiveSubmit( int match, int sequence, const char *data, int bytes, int terminal ) {
	unsigned position;
	archiveRecord_t *record;

	if ( !archiveMatch || archiveTerminal || match != archiveMatch ||
		sequence != archiveSequence + 1 || sequence > ARCHIVE_RECORD_LIMIT ||
		(sequence == ARCHIVE_RECORD_LIMIT && terminal == OVA_ARCHIVE_EVENT) ||
		bytes < 1 || bytes > ARCHIVE_RECORD_BYTES || data[bytes - 1] != '\n' ||
		terminal < OVA_ARCHIVE_EVENT || terminal > OVA_ARCHIVE_RANKED_COMPLETE ||
		(terminal == OVA_ARCHIVE_ABORT && !archiveSequence) ||
		(terminal == OVA_ARCHIVE_RANKED_COMPLETE && (!rankMatch || rankTerminal)) ) return -1;
	record = Archive_Allocate( &position, terminal == OVA_ARCHIVE_ABORT );
	if ( !record ) return -1;
	record->rankKind = 0;
	record->match = match;
	record->sequence = sequence;
	record->bytes = bytes;
	record->terminal = terminal;
	record->rankMatch = 0;
	if ( terminal == OVA_ARCHIVE_RANKED_COMPLETE ) {
		record->rankMatch = rankMatch;
		rankTerminal = qtrue;
		rankSubmitted = rankMatch;
	}
	memcpy( record->data, data, bytes );
	Archive_Submit( position );
	archiveSequence = sequence;
	archiveTerminal = terminal;
	return bytes;
}

int SV_RankStoreReserve( void ) {
	unsigned id;
	if ( !archiveQueue.records || !archiveQueue.rankDirectory[0] ||
		Archive_Load( &archiveQueue.stopped ) || Archive_Load( &archiveQueue.stopping ) ) return 0;
	if ( !Archive_Load( &archiveQueue.ready ) || Archive_Load( &archiveQueue.ioError ) ||
		Archive_Load( &archiveQueue.head ) - Archive_Load( &archiveQueue.tail ) >= ARCHIVE_QUEUE_NORMAL_LIMIT ) return 0;
	if ( rankSubmitted && SV_RankStoreStatus( rankSubmitted ) == 0 ) return 0;
	id = Archive_Load( &archiveQueue.nextRankId );
	if ( id && id <= Archive_Load( &archiveQueue.reservedRankId ) ) {
		rankMatch = id;
		rankTerminal = qfalse;
		Archive_Store( &archiveQueue.nextRankId, id + 1 );
		if ( id == Archive_Load( &archiveQueue.reservedRankId ) ) {
			Archive_Store( &archiveQueue.rankRequested, 1 );
			Archive_Wake();
		}
		return rankMatch;
	}
	Archive_Store( &archiveQueue.rankRequested, 1 );
	Archive_Wake();
	return 0;
}

int SV_RankStoreSubmit( int match, int kind, const char *path, const void *data, int bytes ) {
	unsigned position;
	archiveRecord_t *record;
	size_t pathLength, finalLength;

	if ( !rankMatch || match != rankMatch || rankTerminal ||
		strncmp( path, "ova_rank/", 9 ) ) return -1;
	path += 9;
	pathLength = strlen( path );
	finalLength = strlen( archiveQueue.rankDirectory ) + 1 + pathLength;
	if ( pathLength >= RANK_PATH_BYTES || finalLength >= MAX_OSPATH ||
		(kind != OVA_RANK_STORE_AUDIT && finalLength + sizeof(".partial") > ARCHIVE_PARTIAL_PATH_BYTES) ||
		!Rank_ValidPath( match, kind, path ) ||
		(kind == OVA_RANK_STORE_BANK && bytes != OVA_RANK_STORE_BANK_BYTES) ||
		(kind == OVA_RANK_STORE_COMMIT && bytes != OVA_RANK_STORE_MARKER_BYTES) ||
		(kind == OVA_RANK_STORE_AUDIT && (bytes < 100 || bytes > OVA_RANK_STORE_AUDIT_BYTES)) ) return -1;
	record = Archive_Allocate( &position, qfalse );
	if ( !record ) return -1;
	record->match = match;
	record->bytes = bytes;
	record->terminal = 0;
	record->rankKind = kind;
	record->sequence = record->rankMatch = 0;
	memset( record->data, 0, RANK_PATH_BYTES );
	memcpy( record->data, path, strlen( path ) + 1 );
	memcpy( record->data + RANK_PATH_BYTES, data, bytes );
	if ( kind == OVA_RANK_STORE_COMMIT ) {
		rankTerminal = qtrue;
		rankSubmitted = match;
	}
	Archive_Submit( position );
	return bytes;
}

int SV_RankStoreStatus( int match ) {
	if ( !match ) return Archive_Load( &archiveQueue.rankCommitted );
	if ( Archive_Load( &archiveQueue.rankCommitted ) == (unsigned)match ) return 1;
	if ( rankSubmitted != (unsigned)match || Archive_Load( &archiveQueue.stopped ) ||
		Archive_Load( &archiveQueue.rankRejected ) == (unsigned)match ) return -1;
	return 0;
}

/* The worker reads only canonical rank paths from the server's writable home.
 * A profile cannot be resolved against a prior generation during finalization. */
int SV_RankStoreRead( const char *path, void *data, int bytes ) {
	static unsigned cachedGeneration;
	const char *relative;
	unsigned generation;
	int i;

	if ( strncmp( path, "ova_rank/", 9 ) ) return -1;
	relative = path + 9;
	if ( bytes == OVA_RANK_STORE_BANK_BYTES ) {
		if ( strlen( relative ) != RANK_BANK_RELATIVE_LENGTH ||
			!Rank_ValidPath( 0, OVA_RANK_STORE_BANK, relative ) ) return -1;
	} else if ( bytes == OVA_RANK_STORE_MARKER_BYTES ) {
		unsigned number = 0;
		const char *p;
		if ( strncmp( relative, "v1/commits/", 11 ) ) return -1;
		p = relative + 11;
		if ( *p < '1' || *p > '9' ) return -1;
		do {
			unsigned digit = *p++ - '0';
			if ( number > (OVA_RANK_STORE_ID_LIMIT - digit) / 10 ) return -1;
			number = number * 10 + digit;
		} while ( *p >= '0' && *p <= '9' );
		if ( strcmp( p, ".0.dat" ) && strcmp( p, ".1.dat" ) ) return -1;
	} else {
		return -1;
	}
	if ( !archiveQueue.records || !archiveQueue.rankDirectory[0] ||
		Archive_Load( &archiveQueue.stopping ) || Archive_Load( &archiveQueue.stopped ) ||
		strlen( archiveQueue.raceRoot ) + 1 + strlen( path ) >= MAX_OSPATH ) return -3;
	if ( !Archive_Load( &archiveQueue.rankReadReady ) ||
		(rankSubmitted && SV_RankStoreStatus( rankSubmitted ) == 0) ) return -2;
	generation = Archive_Load( &archiveQueue.rankCommitted );
	if ( generation != cachedGeneration ) {
		cachedGeneration = generation;
		for ( i = 0; i < RACE_READ_SLOTS; ++i ) {
			raceRead_t *slot = &raceReads[i];
			if ( Archive_Load( &slot->state ) != RACE_READ_FREE && !strncmp( slot->path, "ova_rank/v1/", 12 ) )
				slot->invalidated = qtrue;
		}
	}
	return Archive_ReadCached( path, data, bytes );
}

/* Warm-up only. Move the entire live pool in one same-volume rename.
 * No per-player delete loop, no modification of archive receipts, no mixed
 * generations on failure. No user-supplied filesystem names. */
qboolean SV_AdminResetPool( const char *pool ) {
	char root[MAX_OSPATH], source[MAX_OSPATH], backup[MAX_OSPATH];
	unsigned id[2];
	int i, len;
	if ( !pool || strlen( pool ) != 64 || !Rank_Hex( pool ) ||
		!archiveQueue.records || !archiveQueue.rankDirectory[0] ||
		Archive_Load( &archiveQueue.stopping ) || Archive_Load( &archiveQueue.stopped ) ||
		!Archive_Load( &archiveQueue.rankReadReady ) ||
		( rankSubmitted && SV_RankStoreStatus( rankSubmitted ) == 0 ) ||
		Archive_Load( &rankIndex.state ) != RANK_INDEX_COMPLETE ||
		rankIndex.result <= 0 || strcmp( rankIndex.pool, pool ) ||
		rankIndex.generation != Archive_Load( &archiveQueue.rankCommitted ) ) return qfalse;
	for ( i = 0; i < RACE_READ_SLOTS; i++ )
		if ( Archive_Load( &raceReads[i].state ) == RACE_READ_REQUEST &&
			!strncmp( raceReads[i].path, "ova_rank/v1/", 12 ) ) return qfalse;
	len = snprintf( root, sizeof(root), "%s%cv1", archiveQueue.rankDirectory, PATH_SEP );
	if ( len <= 0 || len >= (int)sizeof(root) || !Sys_RandomBytes( (byte *)id, sizeof(id) ) ) return qfalse;
	len = snprintf( source, sizeof(source), "%s%c%s", root, PATH_SEP, pool );
	if ( len <= 0 || len >= (int)sizeof(source) ) return qfalse;
	len = snprintf( backup, sizeof(backup), "%s.reset-%08x%08x", source, id[0], id[1] );
	if ( len <= 0 || len >= (int)sizeof(backup) ) return qfalse;
#ifdef _WIN32
	{
		DWORD attrs = GetFileAttributesA( source );
		if ( attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY) ||
			(attrs & FILE_ATTRIBUTE_REPARSE_POINT) ||
			!MoveFileExA( source, backup, MOVEFILE_WRITE_THROUGH ) ) return qfalse;
	}
#else
	{
		struct stat st;
		if ( lstat( source, &st ) || !S_ISDIR( st.st_mode ) ||
			!lstat( backup, &st ) || errno != ENOENT || rename( source, backup ) ) return qfalse;
		if ( !Archive_FlushDirectory( root ) ) Com_Printf( "Rank reset directory sync failed\n" );
	}
#endif
	for ( i = 0; i < RACE_READ_SLOTS; ++i )
		if ( Archive_Load( &raceReads[i].state ) != RACE_READ_FREE &&
			!strncmp( raceReads[i].path, "ova_rank/v1/", 12 ) ) raceReads[i].invalidated = qtrue;
	Archive_Store( &rankIndex.state, RANK_INDEX_IDLE );
	Com_Printf( "Rank pool archived as %s.reset-%08x%08x\n", pool, id[0], id[1] );
	return qtrue;
}

/* The engine keeps a complete immutable snapshot while GAME copies bounded
 * chunks. -3 invalidates a partial copy after a generation or pool change. */
int SV_RankIndexRead( const char *pool, int offset, void *data, int capacity ) {
	unsigned state, generation;
	int count;

	if ( strlen( pool ) != 64 || !Rank_Hex( pool ) || offset < 0 || offset > OVA_RANK_INDEX_LIMIT ||
		capacity < 1 || capacity > OVA_RANK_INDEX_CHUNK ) return -1;
	if ( !archiveQueue.records || !archiveQueue.rankDirectory[0] || Archive_Load( &archiveQueue.stopping ) ||
		Archive_Load( &archiveQueue.stopped ) ) return -1;
	if ( !Archive_Load( &archiveQueue.rankReadReady ) ||
		(rankSubmitted && SV_RankStoreStatus( rankSubmitted ) == 0) ) return -2;

	generation = Archive_Load( &archiveQueue.rankCommitted );
	state = Archive_Load( &rankIndex.state );
	if ( state != RANK_INDEX_IDLE && rankIndex.generation == generation && !strcmp( pool, rankIndex.pool ) &&
		(state != RANK_INDEX_COMPLETE || rankIndex.result != -3) ) {
		if ( state == RANK_INDEX_REQUEST ) return -2;
		count = rankIndex.result;
		if ( count < 0 ) return count;
		if ( offset > count ) return -3;
		count = MIN( capacity, count - offset );
		if ( count ) memcpy( data, rankIndex.rows[offset], count * OVA_RANK_INDEX_ROW_BYTES );
		return count;
	}
	if ( offset ) return -3;
	if ( state == RANK_INDEX_REQUEST ) {
		Archive_Store( &rankIndex.cancel, 1 );
		Archive_Wake();
		return -2;
	}
	memcpy( rankIndex.pool, pool, 65 );
	rankIndex.generation = generation;
	Archive_Store( &rankIndex.cancel, 0 );
	Archive_Store( &rankIndex.state, RANK_INDEX_REQUEST );
	Archive_Wake();
	return -2;
}

static int Profile_Submit( profileStore_t *store, int port, const char *key, int bank, const void *data, int bytes ) {
	unsigned head;
	profileRecord_t *record;
	char stem[RACE_RECORD_PATH_BYTES];
	size_t len;
	int i;

	if ( !archiveQueue.records || Archive_Load( &archiveQueue.stopping ) ||
		Archive_Load( &archiveQueue.stopped ) || !Archive_Load( &store->ready ) ||
		strlen( store->directory ) + sizeof("/v1/65535/") + 64 + sizeof(".0.dat.partial") > MAX_OSPATH ||
		bytes != (int)store->format->bytes || !Profile_AddressValid( port, key ) || !store->format->validate( bank, data ) ) return -1;
	head = Archive_Load( &store->head );
	if ( head - Archive_Load( &store->tail ) >= store->format->capacity ) return -1;
	record = Profile_Slot( store, head );
	record->wire = Profile_Payload( store, head );
	record->port = port;
	record->bank = bank;
	memcpy( record->key, key, sizeof(record->key) );
	memcpy( record->wire, data, bytes );
	/* In-flight reads predating this submission cannot be reused after it publishes. */
	len = snprintf( stem, sizeof(stem), "%s/v1/%d/%s.", store->format->folder, port, key );
	for ( i = 0; i < RACE_READ_SLOTS; ++i ) {
		raceRead_t *request = &raceReads[i];
		if ( Archive_Load( &request->state ) == RACE_READ_FREE ) continue;
		if ( !strncmp( request->path, stem, len ) &&
		     (bank == PROFILE_DELTA || request->path[len] == '0'+bank) )
			request->invalidated = qtrue;
	}
	Archive_Store( &store->head, head + 1 );
	Archive_Wake();
	return bytes;
}

int SV_AwardStorePending( int port, const char *key, int bank, void *data, int bytes ) {
	unsigned head, tail;

	if ( bytes != OVA_AWARD_WIRE_BYTES || strlen( key ) != 64 ) return -1;
	if ( !Archive_Load( &awardQueue.ready ) ) return 0;
	head = Archive_Load( &awardQueue.head );
	tail = Archive_Load( &awardQueue.tail );
	/* Only the server thread produces or reuses queue slots. The worker
	 * reads them and advances the tail only after durable publication. */
	while ( head != tail ) {
		const profileRecord_t *record = Profile_Slot( &awardQueue, --head );
		if ( record->port == port && record->bank == bank && !strcmp( record->key, key ) ) {
			memcpy( data, record->wire, OVA_AWARD_WIRE_BYTES );
			return bytes;
		}
	}
	return 0;
}

static int Profile_Read( profileStore_t *store, int port, const char *key, int bank, void *data, int bytes ) {
	unsigned head, tail;
	char path[RACE_RECORD_PATH_BYTES];

	if ( bytes != (int)store->format->bytes || !Profile_AddressValid( port, key ) || bank < 0 || bank > 1 ) return -1;
	if ( !archiveQueue.records || Archive_Load( &archiveQueue.stopping ) ||
	     Archive_Load( &archiveQueue.stopped ) ) return -3;
	if ( !Archive_Load( &store->ready ) ) return -2;
	head = Archive_Load( &store->head );
	tail = Archive_Load( &store->tail );
	while ( head != tail ) {
		const profileRecord_t *record = Profile_Slot( store, --head );
		if ( record->port != port || strcmp( record->key, key ) ) continue;
		if ( record->bank == PROFILE_DELTA ) return -2;
		if ( record->bank != bank ) continue;
		memcpy( data, record->wire, bytes );
		return bytes;
	}
	snprintf( path, sizeof(path), "%s/v1/%d/%s.%d.dat", store->format->folder, port, key, bank );
	if ( strlen( archiveQueue.raceRoot ) + 1 + strlen( path ) >= MAX_OSPATH ) return -3;
	return Archive_ReadCached( path, data, bytes );
}

int SV_AwardStoreSubmit( int port, const char *key, int bank, const void *data, int bytes ) {
	return Profile_Submit( &awardQueue, port, key, bank, data, bytes );
}

int SV_AwardStoreRead( int port, const char *key, int bank, void *data, int bytes ) {
	return Profile_Read( &awardQueue, port, key, bank, data, bytes );
}

int SV_CommunicationStoreEdit( int port, const char *key, int operation, int value, const char *target ) {
	byte wire[OVA_COMM_BYTES] = { 0 };
	if ( value < 0 || value > 1 || operation < OVA_COMM_OP_RECEIVE || operation > OVA_COMM_OP_MUTE_PLAYER )
		return 0;
	wire[0] = operation;
	wire[1] = value;
	if ( operation == OVA_COMM_OP_MUTE_PLAYER ) {
		if ( !target || strlen( target ) != 64 || !Rank_Hex( target ) ) return 0;
		memcpy( wire + 2, target, 65 );
	}
	return Profile_Submit( &commQueue, port, key, PROFILE_DELTA, wire, sizeof(wire) ) == sizeof(wire);
}

int SV_CommunicationStoreRead( int port, const char *key, int bank, void *data, int bytes ) {
	return Profile_Read( &commQueue, port, key, bank, data, bytes );
}

static qboolean AdminStorePath( const char *name, char path[MAX_OSPATH] ) {
	const char *c, *component = name;
	size_t size = strlen(name), root = strlen(archiveQueue.raceRoot);

	if ( size < 5 || size >= OVA_ADMIN_CONFIG_PATH_BYTES || Q_stricmp(name + size - 4, ".dat") ||
		strstr(name, "..") || root + size + 10 >= MAX_OSPATH ||
		root + size + 10 >= ARCHIVE_PARTIAL_PATH_BYTES ) return qfalse;
	for ( c = name; *c; ++c ) {
		if ( *c == '/' ) {
			if ( c == component || c[-1] == '.' ) return qfalse;
			component = c + 1;
		} else if ( !strchr( "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.", *c ) ) {
			return qfalse;
		}
		if ( c == component && *c == '.' ) return qfalse;
	}
	Q_strncpyz( path, FS_BuildOSPath( FS_GetHomePath(), DEFAULT_GAME, name ), MAX_OSPATH );
	return qtrue;
}

int SV_AdminStoreSubmit( const char *name, const void *data, int bytes, client_t *actor ) {
	const unsigned head = Archive_Load( &adminStore.head );
	adminStoreRecord_t *record;

	if ( !archiveQueue.records || adminStore.invalidJournal || Archive_Load( &archiveQueue.stopping ) ||
		bytes < 1 || bytes >= OVA_ADMIN_CONFIG_MAX_BYTES || memchr( data, 0, bytes ) ||
		head - Archive_Load( &adminStore.tail ) >= ADMIN_STORE_QUEUE_SIZE ) return 0;
	record = &adminStore.entries[head % ADMIN_STORE_QUEUE_SIZE];
	if ( !AdminStorePath( name, record->path ) ) return 0;
	Q_strncpyz( record->name, name, sizeof(record->name) );
	memcpy( record->data, data, bytes );
	record->bytes = bytes;
	Archive_Store( &adminStore.head, head + 1 );
	if ( actor ) {
		actor->adminSavePending = qtrue;
		actor->adminSaveWarned = qfalse;
		actor->adminSaveTicket = head + 1;
		adminSaveNotifications = qtrue;
	}
	Archive_Wake();
	return 1;
}

int SV_AdminStoreReadPending( const char *name, void *data, int capacity ) {
	unsigned head = Archive_Load( &adminStore.head );
	const unsigned tail = Archive_Load( &adminStore.tail );
	char path[MAX_OSPATH];

	if ( head == tail ) return 0;
	if ( !AdminStorePath( name, path ) ) return -1;
	while ( head != tail ) {
		const adminStoreRecord_t *record = &adminStore.entries[--head % ADMIN_STORE_QUEUE_SIZE];
#ifdef _WIN32
		if ( Q_stricmp( record->path, path ) ) continue;
#else
		if ( strcmp( record->path, path ) ) continue;
#endif
		if ( record->bytes >= capacity ) return -1;
		memcpy( data, record->data, record->bytes );
		return record->bytes;
	}
	return 0;
}

void SV_MatchArchiveReset( void ) {
	archiveMatch = archiveSequence = rankMatch = 0;
	archiveTerminal = OVA_ARCHIVE_EVENT;
	rankTerminal = qfalse;
}

/* A client owns its receipt across map changes; a fresh connection clears
 * client_t. Several submissions from one client can share a confirmation. */
static void AdminStoreNotify( unsigned durable, unsigned error ) {
	int i;
	if ( !adminSaveNotifications || !svs.clients || !com_sv_running->integer ) return;
	adminSaveNotifications = qfalse;
	for ( i = 0; i < sv.maxclients; ++i ) {
		client_t *client = &svs.clients[i];
		if ( !client->adminSavePending || client->state < CS_CONNECTED ) continue;
		if ( client->state == CS_ACTIVE &&
		     client->reliableSequence - client->reliableAcknowledge < MAX_RELIABLE_COMMANDS / 4 ) {
			/* Wrap-safe: the maximum outstanding distance is the queue size. */
			if ( durable - client->adminSaveTicket < 0x80000000u ) {
				SV_AddServerCommand( client, "printChat \"Admin changes safely recorded.\n\"" );
				client->adminSavePending = qfalse;
				continue;
			}
			if ( error && !client->adminSaveWarned ) {
				SV_AddServerCommand( client, "printChat \"Admin storage unavailable. Retrying.\n\"" );
				client->adminSaveWarned = qtrue;
			}
		}
		adminSaveNotifications = qtrue;
	}
}

qboolean SV_MatchArchiveCanOfferReplay( int match ) {
	/* Capture eligibility before another map can reset the producer state. */
	return match > 0 && match == archiveMatch &&
		(archiveTerminal == OVA_ARCHIVE_COMPLETE || archiveTerminal == OVA_ARCHIVE_RANKED_COMPLETE);
}

int SV_MatchArchiveReplayStatus( int match ) {
	unsigned outcome, recorded;
	if ( match <= 0 || !archiveQueue.records ) return -1;
	outcome = Archive_Load( &archiveQueue.replayOutcomes[(unsigned)match % ARCHIVE_QUEUE_SIZE] );
	recorded = outcome & ~ARCHIVE_REPLAY_REJECTED;
	if ( recorded == (unsigned)match ) return outcome & ARCHIVE_REPLAY_REJECTED ? -1 : 1;
	/* Only accepted completions can enter the notice queue. Expire an
	 * outcome if the slot has already been used by a newer match. */
	return recorded > (unsigned)match ? -1 : 0;
}

void SV_MatchArchivePoll( void ) {
	static unsigned lastGhostError;
	unsigned completed, aborted, error, awardError, commError, adminError, adminPublished, adminDurable, ghostError;
	if ( !archiveQueue.records ) {
		return;
	}
	ghostError = Archive_Load( &ghostQueue.ioError );
	if ( ghostError != lastGhostError ) {
		lastGhostError = ghostError;
		Com_Printf( "OVA_RACE_GHOST: %s\n", ghostError ? "storage unavailable, retrying" : "writer recovered" );
	}
	completed = Archive_Load( &archiveQueue.completed );
	aborted = Archive_Load( &archiveQueue.aborted );
	error = Archive_Load( &archiveQueue.ioError );
	awardError = Archive_Load( &awardQueue.ioError );
	commError = Archive_Load( &commQueue.ioError );
	adminError = Archive_Load( &adminStore.ioError );
	adminPublished = Archive_Load( &adminStore.tail );
	adminDurable = Archive_Load( &adminStore.durable );
	AdminStoreNotify( adminDurable, adminError );
	if ( adminDurable != adminLastDurable ) {
		adminLastDurable = adminDurable;
		Com_Printf( "OVA_ADMIN_STORE: durable through configuration %u\n", adminDurable );
	}
	if ( adminError != adminLastError ) {
		adminLastError = adminError;
		Com_Printf( "OVA_ADMIN_STORE: %s\n", adminError ?
			"unable to publish configuration, retrying" : "configuration writer recovered" );
	}
	if ( adminPublished != adminLastPublished ) {
		adminLastPublished = adminPublished;
		Com_Printf( "OVA_ADMIN_STORE: saved configuration %u\n", adminPublished );
	}
	if ( commError != commLastError ) {
		commLastError = commError;
		Com_Printf( "OVA_COMM_STORE: %s\n", commError ?
			"profile directory unavailable, retrying queued preferences" : "profile writer recovered" );
	}
	if ( awardError != awardLastError ) {
		awardLastError = awardError;
		Com_Printf( "OVA_AWARD_STORE: %s\n", awardError ?
			"profile directory unavailable, retrying queued profiles" : "profile writer recovered" );
	}
	if ( completed != archiveLastCompleted ) {
		archiveLastCompleted = completed;
		Com_Printf( "OVA_MATCH_ARCHIVE: COMPLETE %u (published)\n", completed );
	}
	if ( aborted != archiveLastAborted ) {
		archiveLastAborted = aborted;
		Com_Printf( "OVA_MATCH_ARCHIVE: ABORTED %u (published)\n", aborted );
	}
	if ( error != archiveLastError ) {
		archiveLastError = error;
		Com_Printf( "OVA_MATCH_ARCHIVE: %s\n", error ?
			"spool unavailable, retrying pending records" : "spool writer recovered" );
	}
}

void SV_MatchArchiveShutdown( void ) {
	unsigned start;
	if ( !archiveQueue.records ) {
		return;
	}
	Archive_Store( &archiveQueue.stopping, 1 );
	Archive_Wake();
	start = (unsigned)Sys_Milliseconds();
	while ( !Archive_Load( &archiveQueue.stopped ) && (unsigned)Sys_Milliseconds() - start < 2000u ) {
		Archive_Pause();
	}
	SV_MatchArchivePoll();
	if ( Archive_Load( &ghostQueue.head ) != Archive_Load( &ghostQueue.tail ) )
		Com_Printf( "OVA_RACE_GHOST: shutdown left unpublished ghosts\n" );
	if ( Archive_Load( &archiveQueue.head ) != Archive_Load( &archiveQueue.tail ) ) {
		Com_Printf( "OVA_MATCH_ARCHIVE: shutdown left unpublished events\n" );
	}
	if ( Archive_Load( &awardQueue.head ) != Archive_Load( &awardQueue.tail ) ) {
		const unsigned tail = Archive_Load( &awardQueue.tail );
		const unsigned durable = Archive_Load( &awardQueue.durable );
		Com_Printf( "OVA_AWARD_STORE: shutdown left %u journaled and %u unjournaled profiles\n",
			durable - tail, Archive_Load( &awardQueue.head ) - durable );
	}
	if ( Archive_Load( &commQueue.head ) != Archive_Load( &commQueue.tail ) ) {
		const unsigned tail = Archive_Load( &commQueue.tail );
		const unsigned durable = Archive_Load( &commQueue.durable );
		Com_Printf( "OVA_COMM_STORE: shutdown left %u journaled and %u unjournaled preferences\n",
			durable - tail, Archive_Load( &commQueue.head ) - durable );
	}
	if ( Archive_Load( &adminStore.head ) != Archive_Load( &adminStore.tail ) ) {
		Com_Printf( "OVA_ADMIN_STORE: shutdown left %u journaled and %u unjournaled configuration changes\n",
			Archive_Load( &adminStore.durable ) - Archive_Load( &adminStore.tail ),
			Archive_Load( &adminStore.head ) - Archive_Load( &adminStore.durable ) );
	}
	if ( Archive_Load( &archiveQueue.stopped ) ) {
#ifdef _WIN32
		CloseHandle( archiveWake );
#else
		sem_destroy( &archiveWake );
#endif
		free( archiveQueue.records );
		archiveQueue.records = NULL;
	}
}

