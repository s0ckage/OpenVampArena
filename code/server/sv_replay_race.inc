/* SPDX-License-Identifier: GPL-2.0-or-later */

static qboolean Replay_RaceMediaPath( char path[MAX_OSPATH], const char *directory,
		const char *revision, qboolean staging ) {
	const int size = snprintf( path, MAX_OSPATH, "%s%crace-%s.ovareplay%s",
		directory, PATH_SEP, revision, staging ? ".partial" : "" );
	return size >= 0 && size < MAX_OSPATH;
}

static void Replay_RaceManifestPath( char *path ) {
	memcpy( path + strlen(path) - 3, "rpl", 3 );
}

static unsigned Replay_RaceWord( const byte *wire ) {
	return wire[0] | (unsigned)wire[1] << 8 | (unsigned)wire[2] << 16 | (unsigned)wire[3] << 24;
}

static qboolean Replay_RaceMediaValid( const char *path, const byte *mapHeader, int finish ) {
	byte header[OVA_REPLAY_METADATA_BYTES], done[REPLAY_DONE_BYTES];
	FILE *file = fopen( path, "rb" );
	qboolean valid;
	if ( !file ) return qfalse;
	/* The archived match ID can differ after a restart. Verify the remaining
	 * header fields and the seal here. The client verifies every replay chunk. */
	valid = fread( header, 1, sizeof(header), file ) == sizeof(header) &&
		!memcmp( header, mapHeader, 20 ) && !memcmp( header + 24, mapHeader + 24, 68 ) &&
		Replay_RaceWord( header + 92 ) == crc32_buffer( header, 92 ) &&
		!fseek( file, -(long)sizeof(done), SEEK_END ) && ftell( file ) > (long)sizeof(header) &&
		fread( done, 1, sizeof(done), file ) == sizeof(done) && !memcmp( done, "DONE", 4 ) &&
		Replay_RaceWord( done + 4 ) >= (unsigned)finish && Replay_RaceWord( done + 8 ) == 4 &&
		Replay_RaceWord( done + 12 ) == crc32_buffer( done + OVA_REPLAY_CHUNK_BYTES, 4 ) &&
		Replay_RaceWord( done + OVA_REPLAY_CHUNK_BYTES ) != 0;
	fclose( file );
	return valid;
}

static qboolean Replay_ReadRaceManifest( const char *path, char revision[33], char player[65],
		int *seat, int *start, int *end ) {
	char data[192], extra;
	long long client, first, last;
	const int size = SV_RaceClipRead( path, data, sizeof(data) );
	if ( size < 1 || (size_t)size >= sizeof(data) ) return qfalse;
	data[size] = '\0';
	if ( sscanf( data, "OVA-RACE1 %32s %64s %10lld %10lld %10lld %c",
			revision, player, &client, &first, &last, &extra ) != 5 ||
		 strspn( revision, "0123456789abcdef" ) != 32 ||
		 strspn( player, "0123456789abcdef" ) != 64 || client < 0 || client >= MAX_CLIENTS ||
		 first < 0 || last > INT_MAX || last <= first || last - first > 86400000 ) return qfalse;
	*seat = (int)client;
	*start = (int)first;
	*end = (int)last;
	return qtrue;
}

static void Replay_CheckRacePending( replayWriter_t *writer, qboolean stopping ) {
	const uint64_t now = Replay_WorkerMilliseconds();
	unsigned i = 0;
	if ( !writer->racePendingCount || (!stopping && now < writer->nextRaceRetry) ) return;
	writer->nextRaceRetry = now + REPLAY_PUBLICATION_RETRY_MS;
	while ( i < writer->racePendingCount ) {
		const replayRacePending_t *pending = &writer->racePending[i];
		const replayRaceCut_t *cut = &pending->cut;
		char rank[MAX_OSPATH], staged[MAX_OSPATH], media[MAX_OSPATH], data[192];
		qboolean published = qfalse;
		const qboolean matched = SV_RaceRank1Path( rank, pending->root, cut->dir, cut->board ) &&
			SV_RaceRank1Read( rank, cut->board, cut->player, cut->end - cut->start, NULL, 0 ) == RACE_RANK1_MATCH;
		if ( !matched && !stopping && now < pending->expire ) {
			++i;
			continue;
		}
		if ( Replay_RaceMediaPath( staged, pending->directory, pending->revision, qtrue ) ) {
			published = matched && Replay_RaceMediaPath( media, pending->directory, pending->revision, qfalse ) &&
				Replay_Publish( staged, media );
			if ( published ) {
				char oldRevision[33], oldPlayer[65];
				int oldSeat, oldStart, oldEnd;
				const int length = snprintf( data, sizeof(data), "OVA-RACE1 %s %s %d %d %d\n",
					pending->revision, cut->player, cut->seat, cut->start, cut->end );
				Replay_RaceManifestPath( rank );
				const qboolean hadOld = Replay_ReadRaceManifest( rank, oldRevision, oldPlayer, &oldSeat, &oldStart, &oldEnd );
				if ( length > 0 && (size_t)length < sizeof(data) && SV_RaceClipCommit( rank, data, length ) ) {
					if ( hadOld && Replay_RaceMediaPath( media, pending->directory, oldRevision, qfalse ) ) remove( media );
				}
			}
			if ( remove( staged ) == 0 && !published && pending->serial == writer->serial )
				writer->clipBytes -= pending->bytes;
		}
		writer->racePending[i] = writer->racePending[--writer->racePendingCount];
	}
}

static void Replay_CheckRaceBoard( replayWriter_t *writer, const replayRaceBoard_t *board,
		const replayMetadata_t *meta ) {
	const uint64_t now = Replay_WorkerMilliseconds();
	replayRaceNotice_t notice = {0};
	byte header[OVA_REPLAY_METADATA_BYTES];
	char rank[MAX_OSPATH], manifest[MAX_OSPATH], media[MAX_OSPATH], player[65];
	unsigned write;
	if ( now < writer->nextRacePoll && writer->raceNotice.generation == board->generation ) return;
	writer->nextRacePoll = now + REPLAY_PUBLICATION_RETRY_MS;
	notice.generation = board->generation;
	if ( board->key[0] && SV_RaceRank1Path( rank, meta->raceRoot, board->dir, board->key ) ) {
		Replay_MetadataHeader( header, meta );
		Q_strncpyz( manifest, rank, sizeof(manifest) );
		Replay_RaceManifestPath( manifest );
		if ( !Replay_ReadRaceManifest( manifest, notice.revision, player, &notice.seat, &notice.start, &notice.end ) ||
			 !Replay_RaceMediaPath( media, meta->path, notice.revision, qfalse ) ||
			 SV_RaceRank1Read( rank, board->key, player, notice.end - notice.start,
				notice.name, sizeof(notice.name) ) != RACE_RANK1_MATCH ||
			 !Replay_RaceMediaValid( media, header, notice.end ) ) notice.revision[0] = '\0';
	}
	if ( notice.generation == writer->raceNotice.generation &&
		 !strcmp( notice.revision, writer->raceNotice.revision ) ) return;
	write = Replay_Load( &replayQueue.raceNoticeWrite );
	if ( write - Replay_Load( &replayQueue.raceNoticeRead ) == REPLAY_RACE_NOTICES ) return;
	writer->raceNotice = notice;
	replayQueue.raceNotices[write % REPLAY_RACE_NOTICES] = notice;
	Replay_Store( &replayQueue.raceNoticeWrite, write + 1 );
}

static void Replay_ReceiveRaceNotice( void ) {
	unsigned read = Replay_Load( &replayQueue.raceNoticeRead );
	const unsigned write = Replay_Load( &replayQueue.raceNoticeWrite );
	for ( ; read != write; ++read ) {
		const replayRaceNotice_t *notice = &replayQueue.raceNotices[read % REPLAY_RACE_NOTICES];
		if ( notice->generation != replay.raceBoard.generation ) continue;
		replay.raceNotice = *notice;
		++raceOfferGeneration;
	}
	Replay_Store( &replayQueue.raceNoticeRead, read );
}

static void Replay_OfferRaceBoard( unsigned seat, client_t *client ) {
	const replayRaceNotice_t *notice = &replay.raceNotice;
	static const char hex[] = "0123456789abcdef";
	char name[129];
	unsigned i;
	if ( client->netchan.remoteAddress.type == NA_BOT ||
		 client->reliableSequence - client->reliableAcknowledge >= MAX_RELIABLE_COMMANDS - 5 ||
		 (raceSeats[seat].generation == raceOfferGeneration && raceSeats[seat].connection == client->lastConnectTime &&
		  raceSeats[seat].challenge == client->challenge) ) return;
	raceSeats[seat].generation = raceOfferGeneration;
	raceSeats[seat].connection = client->lastConnectTime;
	raceSeats[seat].challenge = client->challenge;
	if ( !notice->revision[0] ) {
		SV_SendServerCommand( client, "ova_replay_race 0" );
		return;
	}
	for ( i = 0; notice->name[i]; ++i ) {
		const byte value = (byte)notice->name[i];
		name[i * 2] = hex[value >> 4];
		name[i * 2 + 1] = hex[value & 15];
	}
	if ( !i ) { memcpy( name, "20", 2 ); i = 1; }
	name[i * 2] = '\0';
	SV_SendServerCommand( client, "ova_replay_race %d %s %d %d %d %s", replayTransferPort->integer,
		notice->revision, notice->seat, notice->start, notice->end, name );
}

static void Replay_IndexRaceKey( replayWriter_t *writer, int time, unsigned offset ) {
	replayRaceKey_t *key = &writer->raceKeys[writer->raceKeyCount++ % REPLAY_RACE_KEYFRAMES];
	*key = (replayRaceKey_t){ time, offset, writer->frames };
}

static qboolean Replay_StageRaceCut( replayWriter_t *writer, FILE *source,
		const replayFrame_t *frame, const replayRaceCut_t *cut ) {
	const unsigned oldest = writer->raceKeyCount - MIN( writer->raceKeyCount, REPLAY_RACE_KEYFRAMES );
	const replayRaceKey_t *key = NULL;
	replayRacePending_t *pending;
	char path[MAX_OSPATH];
	byte done[REPLAY_DONE_BYTES];
	unsigned i, bytes, output;
	qboolean ok;
	FILE *file;

	if ( writer->racePendingCount == REPLAY_RACE_PENDING ) return qfalse;
	pending = &writer->racePending[writer->racePendingCount];
	for ( i = writer->raceKeyCount; i > oldest; ) {
		const replayRaceKey_t *candidate = &writer->raceKeys[--i % REPLAY_RACE_KEYFRAMES];
		if ( candidate->time <= cut->start ) {
			key = candidate;
			break;
		}
	}
	if ( !key || key->offset >= writer->bytes ) return qfalse;
	bytes = writer->bytes - key->offset;
	output = sizeof(writer->archiveHeader) + bytes + sizeof(done);
	if ( output + REPLAY_DONE_BYTES > writer->limit - writer->bytes - writer->clipBytes ||
		 fseek( source, (long)key->offset, SEEK_SET ) ) return qfalse;
	if ( !Replay_RandomHex( pending->revision, 16 ) ||
		 !Replay_RaceMediaPath( path, writer->meta.path, pending->revision, qtrue ) ) return qfalse;
	file = Replay_OpenExclusive( path );
	if ( !file ) return qfalse;

	Replay_Put32( done + OVA_REPLAY_CHUNK_BYTES, writer->frames - key->frame + 1 );
	Replay_ChunkHeader( done, "DONE", frame->time, done + OVA_REPLAY_CHUNK_BYTES, 4 );
	ok = fwrite( writer->archiveHeader, 1, sizeof(writer->archiveHeader), file ) == sizeof(writer->archiveHeader) &&
		Replay_CopyFrames( source, file, NULL, bytes ) && fwrite( done, 1, sizeof(done), file ) == sizeof(done) &&
		fflush( file ) == 0;
#ifdef _WIN32
	ok = ok && _commit( _fileno( file ) ) == 0;
#else
	ok = ok && fsync( fileno( file ) ) == 0;
#endif
	if ( fclose( file ) ) ok = qfalse;
	if ( !ok ) {
		remove( path );
		return qfalse;
	}
	writer->clipBytes += output;
	pending->cut = *cut;
	Q_strncpyz( pending->root, writer->meta.raceRoot, sizeof(pending->root) );
	Q_strncpyz( pending->directory, writer->meta.path, sizeof(pending->directory) );
	pending->expire = Replay_WorkerMilliseconds() + 15000;
	pending->serial = writer->serial;
	pending->bytes = output;
	++writer->racePendingCount;
	return qtrue;
}

static void Replay_StageRaceCuts( replayWriter_t *writer, const replayFrame_t *frame ) {
	unsigned i;
	FILE *source;
	if ( fflush( writer->file ) ) return;
	source = fopen( writer->partial, "rb" );
	if ( !source ) return;
	for ( i = 0; i < frame->raceCutCount; ++i )
		Replay_StageRaceCut( writer, source, frame, &frame->raceCuts[i] );
	fclose( source );
}
