/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Runs under the existing archive writer lock. The server thread supplies the
 * pool and consumes only complete, generation-stamped snapshots. */

enum { RANK_INDEX_IDLE, RANK_INDEX_REQUEST, RANK_INDEX_COMPLETE };
#define RANK_INDEX_BANK_LIMIT (OVA_RANK_INDEX_LIMIT / 2)

typedef struct {
	char key[65];
	int order;
} rankIndexKey_t;

static struct {
	archiveAtomic_t state, cancel;
	char pool[65];
	unsigned generation;
	int result;
	byte rows[OVA_RANK_INDEX_LIMIT][OVA_RANK_INDEX_ROW_BYTES];
} rankIndex;

static struct {
	rankIndexKey_t keys[OVA_RANK_INDEX_LIMIT];
	int banks[2], next, count, rows;
	unsigned retryAfter, verifiedMatch;
	qboolean listed;
} rankScan;

static qboolean RankIndex_AddKey( const char *name ) {
	const char *suffix;
	int bank;
	rankIndexKey_t *entry;

	if ( strlen( name ) != 70 || !Rank_Hex( name ) ) return qtrue;
	suffix = name + 64;
	if ( !strcmp( suffix, ".0.dat" ) ) bank = 0;
	else if ( !strcmp( suffix, ".1.dat" ) ) bank = 1;
	else return qtrue;
	if ( rankScan.banks[bank] == RANK_INDEX_BANK_LIMIT ) return qfalse;
	entry = &rankScan.keys[rankScan.count++];
	memcpy( entry->key, name, 64 );
	entry->key[64] = '\0';
	entry->order = RANK_INDEX_BANK_LIMIT * bank + rankScan.banks[bank]++;
	return qtrue;
}

static int RankIndex_KeyOrder( const void *left, const void *right ) {
	const rankIndexKey_t *a = left, *b = right;
	int cmp = strcmp( a->key, b->key );
	return cmp ? cmp : a->order - b->order;
}

static int RankIndex_OriginalOrder( const void *left, const void *right ) {
	const rankIndexKey_t *a = left, *b = right;
	return a->order - b->order;
}

static int RankIndex_List( void ) {
	char path[MAX_OSPATH];
	int i, count = 0;

	rankScan.banks[0] = rankScan.banks[1] = rankScan.count = 0;
	snprintf( path, sizeof(path), "%s%cv1%c%s", archiveQueue.rankDirectory, PATH_SEP, PATH_SEP, rankIndex.pool );
#ifdef _WIN32
	{
		char pattern[MAX_OSPATH];
		WIN32_FIND_DATAA item;
		HANDLE search;
		DWORD error, attributes = GetFileAttributesA( path );
		if ( attributes == INVALID_FILE_ATTRIBUTES ) {
			error = GetLastError();
			return error == ERROR_PATH_NOT_FOUND || error == ERROR_FILE_NOT_FOUND ? 1 : -4;
		}
		if ( !(attributes & FILE_ATTRIBUTE_DIRECTORY) || (attributes & FILE_ATTRIBUTE_REPARSE_POINT) ) return -1;
		snprintf( pattern, sizeof(pattern), "%s\\*.dat", path );
		search = FindFirstFileA( pattern, &item );
		if ( search == INVALID_HANDLE_VALUE )
			return GetLastError() == ERROR_FILE_NOT_FOUND ? 1 : -4;
		do {
			if ( !(item.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
				!RankIndex_AddKey( item.cFileName ) ) {
				FindClose( search );
				return -1;
			}
		} while ( FindNextFileA( search, &item ) );
		error = GetLastError();
		FindClose( search );
		if ( error != ERROR_NO_MORE_FILES ) return -4;
	}
#else
	{
		struct stat info;
		DIR *directory;
		int error;
		if ( lstat( path, &info ) ) return errno == ENOENT ? 1 : -4;
		if ( !S_ISDIR( info.st_mode ) ) return -1;
		directory = opendir( path );
		if ( !directory ) return -4;
		for (;;) {
			struct dirent *item;
			errno = 0;
			item = readdir( directory );
			if ( !item ) break;
			if ( !RankIndex_AddKey( item->d_name ) ) {
				closedir( directory );
				return -1;
			}
		}
		error = errno;
		closedir( directory );
		if ( error ) return -4;
	}
#endif
	/* Deduplicate both banks and retain the original bank0-then-bank1 order. */
	qsort( rankScan.keys, rankScan.count, sizeof(rankScan.keys[0]), RankIndex_KeyOrder );
	for ( i = 0; i < rankScan.count; ++i ) {
		if ( count && !strcmp( rankScan.keys[count - 1].key, rankScan.keys[i].key ) ) continue;
		rankScan.keys[count++] = rankScan.keys[i];
	}
	rankScan.count = count;
	qsort( rankScan.keys, rankScan.count, sizeof(rankScan.keys[0]), RankIndex_OriginalOrder );
	return 1;
}

static qboolean RankIndex_Sealed( const byte *wire, int size ) {
	char seal[65];
	Archive_BatchHash( wire, size - 64, seal );
	return !memcmp( seal, wire + size - 64, 64 );
}

static int RankIndex_CheckReceipt( unsigned match ) {
	int bank, size;
	qboolean retry = qfalse;
	char path[MAX_OSPATH];
	byte wire[OVA_RANK_STORE_MARKER_BYTES + 1];

	if ( !match || match > OVA_RANK_STORE_ID_LIMIT ) return 0;
	if ( match == rankScan.verifiedMatch ) return 1;
	for ( bank = 0; bank < 2; ++bank ) {
		snprintf( path, sizeof(path), "%s%cv1%ccommits%c%u.%d.dat",
			archiveQueue.rankDirectory, PATH_SEP, PATH_SEP, PATH_SEP, match, bank );
		size = Archive_ReadBoundedFile( path, wire, sizeof(wire) );
		if ( size == -4 ) retry = qtrue;
		if ( size != OVA_RANK_STORE_MARKER_BYTES || Archive_GetWord( wire ) != 11927u ||
			Archive_GetWord( wire + 4 ) != match || !RankIndex_Sealed( wire, size ) ) continue;
		rankScan.verifiedMatch = match;
		return 1;
	}
	return retry ? -4 : 0;
}

static int RankIndex_ReadPlayer( const char *key, byte row[OVA_RANK_INDEX_ROW_BYTES] ) {
	int bank, bytes, status, bestSequence = 0, bestRounds = 0;
	int values[OVA_RANK_BANK_FIELDS];
	char path[MAX_OSPATH];
	byte wire[OVA_RANK_STORE_BANK_BYTES + 1];

	memset( row, 0, OVA_RANK_INDEX_ROW_BYTES );
	for ( bank = 0; bank < 2; ++bank ) {
		snprintf( path, sizeof(path), "%s%cv1%c%s%c%s.%d.dat", archiveQueue.rankDirectory,
			PATH_SEP, PATH_SEP, rankIndex.pool, PATH_SEP, key, bank );
		bytes = Archive_ReadBoundedFile( path, wire, sizeof(wire) );
		if ( bytes == -4 ) return -4;
		if ( (bytes != OVA_RANK_STORE_BANK_BYTES && bytes != OVA_RANK_STORE_LEGACY_BYTES) ||
			!RankIndex_Sealed( wire, bytes ) || !OVA_RankBankFields( wire, values ) ||
			values[1] <= bestSequence ) continue;
		status = RankIndex_CheckReceipt( values[9] );
		if ( status == -4 ) return -4;
		if ( !status ) continue;
		bestSequence = values[1];
		bestRounds = values[5];
		Archive_PutWord( row, values[2] );
		memcpy( row + 4, key, 64 );
		memset( row + 68, 0, 65 );
		memcpy( row + 68, wire + 18 * 4, bytes == OVA_RANK_STORE_LEGACY_BYTES ? 32 : 64 );
	}
	return bestRounds ? 1 : 0;
}

static qboolean RankIndex_Finish( int result ) {
	rankIndex.result = result;
	rankScan.listed = qfalse;
	rankScan.next = rankScan.rows = 0;
	rankScan.retryAfter = rankScan.verifiedMatch = 0;
	Archive_Store( &rankIndex.state, RANK_INDEX_COMPLETE );
	return qtrue;
}

static qboolean RankIndex_Process( void ) {
	unsigned now;
	int status;
	if ( Archive_Load( &rankIndex.state ) != RANK_INDEX_REQUEST ) return qfalse;
	if ( Archive_Load( &rankIndex.cancel ) || rankIndex.generation != Archive_Load( &archiveQueue.rankCommitted ) )
		return RankIndex_Finish( -3 );
	now = (unsigned)Sys_Milliseconds();
	if ( rankScan.retryAfter && (int)(now - rankScan.retryAfter) < 0 ) return qfalse;
	if ( !rankScan.listed ) {
		status = RankIndex_List();
		if ( status == -4 ) goto retry;
		if ( status < 0 ) return RankIndex_Finish( status );
		rankScan.listed = qtrue;
	}
	/* Each worker turn can process other archive work between players. */
	if ( rankScan.next == rankScan.count ) return RankIndex_Finish( rankScan.rows );
	status = RankIndex_ReadPlayer( rankScan.keys[rankScan.next].key, rankIndex.rows[rankScan.rows] );
	if ( status == -4 ) goto retry;
	rankScan.next++;
	rankScan.rows += status;
	return qtrue;

retry:
	rankScan.retryAfter = now + 250;
	return qfalse;
}
