/* SPDX-License-Identifier: GPL-2.0-or-later */

/* The writer already owns the encoded snapshot and its CRC. The history
 * duplicates neither GAME traces nor snapshot encoding on the server thread. */
static void Replay_ResetHistory( replayHistory_t *history ) {
	free( history->data );
	free( history->selected.data );
	memset( history, 0, sizeof(*history) );
}

static void Replay_HistoryWrite( replayHistory_t *history, const byte *data, unsigned size ) {
	const unsigned offset = (history->byteStart + history->used) % REPLAY_HISTORY_BYTES;
	const unsigned first = MIN( size, REPLAY_HISTORY_BYTES - offset );
	memcpy( history->data + offset, data, first );
	memcpy( history->data, data + first, size - first );
	history->used += size;
}

static qboolean Replay_ReserveClip( replayClipBuffer_t *buffer, unsigned size ) {
	unsigned capacity;
	byte *selected;
	if ( size > REPLAY_HISTORY_BYTES ) return qfalse;
	if ( size <= buffer->capacity ) return qtrue;
	capacity = MIN( REPLAY_HISTORY_BYTES, MAX( size, MAX( 4096, buffer->capacity * 2 ) ) );
	selected = realloc( buffer->data, capacity );
	if ( !selected ) return qfalse;
	buffer->data = selected;
	buffer->capacity = capacity;
	return qtrue;
}

static void Replay_SelectHistory( replayHistory_t *history, const ovaHighlight_t *cut ) {
	unsigned offset = 0, begin = 0, firstFrame = 0, i;
	qboolean checkpoint = qfalse;

	for ( i = 0; i < history->count; ++i ) {
		const replayHistoryFrame_t *frame = &history->frames[(history->first + i) % REPLAY_HISTORY_FRAMES];
		if ( frame->key && frame->time <= cut->start &&
			 (!checkpoint || frame->time <= cut->start - OVA_HIGHLIGHT_AUDIO_PREROLL) ) {
			checkpoint = qtrue;
			begin = offset;
			firstFrame = i;
		}
		if ( frame->time >= cut->end ) {
			const replayHistoryFrame_t *latest = &history->frames[(history->first + history->count - 1) % REPLAY_HISTORY_FRAMES];
			unsigned size, readAt, first;
			if ( !checkpoint ) return;
			size = history->used - begin;
			if ( !Replay_ReserveClip( &history->selected, size ) ) return;
			readAt = (history->byteStart + begin) % REPLAY_HISTORY_BYTES;
			first = MIN( size, REPLAY_HISTORY_BYTES - readAt );
			memcpy( history->selected.data, history->data + readAt, first );
			memcpy( history->selected.data + first, history->data, size - first );
			history->selected.bytes = size;
			history->selected.tail = size - latest->size;
			history->selected.frames = history->count - firstFrame;
			history->selected.lastTime = latest->time;
			history->selected.cut = *cut;
			return;
		}
		offset += frame->size;
	}
}

static void Replay_UpdateBoardRange( replayHistory_t *history, replayBoardRange_t *range,
		const ovaHighlight_t *cut, const replayHistoryFrame_t *latest ) {
	unsigned i, first = 0;
	qboolean checkpoint = qfalse;
	if ( !cut->kind ) {
		range->cut.kind = 0;
		return;
	}
	if ( range->frames && !memcmp( cut, &range->cut, sizeof(*cut) ) ) {
		if ( range->end == latest->fileOffset && range->lastTime - cut->end < OVA_HIGHLIGHT_AUDIO_POSTROLL &&
			 latest->fileOffset + latest->size - range->first <= REPLAY_HISTORY_BYTES ) {
			range->last = latest->fileOffset;
			range->end = latest->fileOffset + latest->size;
			range->lastTime = latest->time;
			++range->frames;
		}
		return;
	}
	memset( range, 0, sizeof(*range) );
	range->cut = *cut;
	if ( latest->time < cut->end ) return;
	for ( i = 0; i < history->count; ++i ) {
		const replayHistoryFrame_t *frame = &history->frames[(history->first + i) % REPLAY_HISTORY_FRAMES];
		if ( frame->time > cut->start ) break;
		if ( frame->key && (!checkpoint || frame->time <= cut->start - OVA_HIGHLIGHT_AUDIO_PREROLL) ) {
			first = i;
			checkpoint = qtrue;
		}
	}
	if ( !checkpoint ) return;
	range->first = history->frames[(history->first + first) % REPLAY_HISTORY_FRAMES].fileOffset;
	if ( latest->fileOffset + latest->size - range->first > REPLAY_HISTORY_BYTES ) return;
	range->last = latest->fileOffset;
	range->end = latest->fileOffset + latest->size;
	range->lastTime = latest->time;
	range->frames = history->count - first;
}

static void Replay_AppendHistory( replayHistory_t *history, const replayFrame_t *frame,
		const byte *header, const byte *payload, unsigned size, unsigned fileOffset ) {
	replayHistoryFrame_t *entry;
	const unsigned total = size + OVA_REPLAY_CHUNK_BYTES;
	unsigned i;
	if ( frame->flags & REPLAY_BEGIN ) history->data = malloc( REPLAY_HISTORY_BYTES );
	if ( !history->data || total > REPLAY_HISTORY_BYTES ) return;

	while ( history->count ) {
		const replayHistoryFrame_t *oldest = &history->frames[history->first];
		if ( history->count < REPLAY_HISTORY_FRAMES && history->used + total <= REPLAY_HISTORY_BYTES &&
			 frame->time - oldest->time <= REPLAY_HISTORY_MSEC ) break;
		history->byteStart = (history->byteStart + oldest->size) % REPLAY_HISTORY_BYTES;
		history->used -= oldest->size;
		history->first = (history->first + 1) % REPLAY_HISTORY_FRAMES;
		--history->count;
	}
	entry = &history->frames[(history->first + history->count++) % REPLAY_HISTORY_FRAMES];
	entry->time = frame->time;
	entry->size = total;
	entry->fileOffset = fileOffset;
	entry->key = (frame->flags & REPLAY_KEY) != 0;
	Replay_HistoryWrite( history, header, OVA_REPLAY_CHUNK_BYTES );
	Replay_HistoryWrite( history, payload, size );
	for ( i = 0; i < REPLAY_BOARD_CANDIDATES; ++i )
		Replay_UpdateBoardRange( history, &history->boards[i], &frame->boardCandidates[i], entry );
	for ( i = 0; i < ARRAY_LEN(history->rounds); ++i )
		Replay_UpdateBoardRange( history, &history->rounds[i], &frame->roundCuts[i], entry );
	/* Selection reaches the writer after the cut's last frame is captured. */
	if ( frame->highlight.kind &&
		 (frame->highlight.score != history->attemptedScore || frame->highlight.impact != history->attemptedImpact) ) {
		history->attemptedScore = frame->highlight.score;
		history->attemptedImpact = frame->highlight.impact;
		Replay_SelectHistory( history, &frame->highlight );
	}
	if ( history->selected.cut.kind && history->count >= 2 &&
		 history->frames[(history->first + history->count - 2) % REPLAY_HISTORY_FRAMES].time == history->selected.lastTime &&
		 history->selected.lastTime - history->selected.cut.end < OVA_HIGHLIGHT_AUDIO_POSTROLL &&
		 Replay_ReserveClip( &history->selected, history->selected.bytes + total ) ) {
		history->selected.tail = history->selected.bytes;
		memcpy( history->selected.data + history->selected.tail, header, OVA_REPLAY_CHUNK_BYTES );
		memcpy( history->selected.data + history->selected.tail + OVA_REPLAY_CHUNK_BYTES, payload, size );
		history->selected.bytes += total;
		++history->selected.frames;
		history->selected.lastTime = frame->time;
	}
}

static unsigned Replay_HistoryRead16( const byte *value ) {
	return value[0] | ((unsigned)value[1] << 8);
}

/* Preserve the time of the decoder checkpoint and the original packet times.
 * Only the final copied frame carries the selected clip bounds. */
static unsigned Replay_HighlightTail( replayWriter_t *writer, const byte *source, unsigned tail,
		const ovaHighlight_t *cut ) {
	unsigned cursor = 12, i, count, length, insertAt = 0, oldSize = 0;
	char text[80];

	if ( tail < cursor || tail > sizeof(writer->payload) ) return 0;
	count = Replay_HistoryRead16( source );
	OVA_HighlightFormat( text, sizeof(text), cut );
	length = (unsigned)strlen( text );
	for ( i = 0; i < count; ++i ) {
		unsigned index, fieldSize;
		if ( tail - cursor < 4 ) return 0;
		index = Replay_HistoryRead16( source + cursor );
		fieldSize = Replay_HistoryRead16( source + cursor + 2 );
		if ( fieldSize > tail - cursor - 4 ) return 0;
		if ( index == CS_OVA_REPLAY_HIGHLIGHT ) {
			insertAt = cursor;
			oldSize = 4 + fieldSize;
		} else if ( index > CS_OVA_REPLAY_HIGHLIGHT && !insertAt ) {
			insertAt = cursor;
		}
		cursor += 4 + fieldSize;
	}
	if ( !insertAt ) insertAt = cursor;
	if ( tail - oldSize + length + 4 > sizeof(writer->payload) ||
		 cursor - 12 - oldSize + length + 4 > OVA_REPLAY_MAX_CONFIG ) return 0;
	memcpy( writer->payload, source, insertAt );
	Replay_Put16( writer->payload, count + (oldSize ? 0 : 1) );
	Replay_Put16( writer->payload + insertAt, CS_OVA_REPLAY_HIGHLIGHT );
	Replay_Put16( writer->payload + insertAt + 2, length );
	memcpy( writer->payload + insertAt + 4, text, length );
	memcpy( writer->payload + insertAt + 4 + length, source + insertAt + oldSize, tail - insertAt - oldSize );
	return tail + 4 + length - oldSize;
}

/* Copy the original encoded packets without loading the range into memory. */
static qboolean Replay_CopyFrames( FILE *source, FILE *output, const byte *memory, unsigned bytes ) {
	byte scratch[32 * 1024];

	if ( !source ) return fwrite( memory, 1, bytes, output ) == bytes;
	while ( bytes ) {
		const unsigned count = MIN( bytes, sizeof(scratch) );
		if ( fread( scratch, 1, count, source ) != count ||
			 fwrite( scratch, 1, count, output ) != count ) return qfalse;
		bytes -= count;
	}
	return qtrue;
}

static qboolean Replay_WriteHighlight( replayWriter_t *writer, const replayClipBuffer_t *buffer,
		FILE *source, unsigned offset,
		const ovaHighlight_t *cut, const char *suffix, char *publishedPath ) {
	const char *extension = strrchr( writer->final, '.' );
	char final[MAX_OSPATH], partial[MAX_OSPATH];
	byte header[OVA_REPLAY_CHUNK_BYTES], done[OVA_REPLAY_CHUNK_BYTES + 4];
	const char *lastType;
	const byte *lastFrame = buffer->data ? buffer->data + (source ? 0 : buffer->tail) : NULL;
	qboolean ok;
	unsigned tail, output;
	int length;
	FILE *file;

	if ( !cut->kind || !lastFrame || buffer->bytes < buffer->tail ||
		 buffer->bytes - buffer->tail < sizeof(header) || cut->impact != buffer->cut.impact ||
		 cut->score != buffer->cut.score || !extension ) return qfalse;
	tail = Replay_HighlightTail( writer, lastFrame + sizeof(header), buffer->bytes - buffer->tail - sizeof(header), cut );
	output = sizeof(writer->archiveHeader) + buffer->tail + sizeof(header) + tail + sizeof(done);
	if ( !tail || output > REPLAY_HISTORY_BYTES ||
		 output + REPLAY_DONE_BYTES > writer->limit - writer->bytes - writer->clipBytes ) return qfalse;
	length = snprintf( final, sizeof(final), "%.*s%s.ovareplay",
		(int)(extension - writer->final), writer->final, suffix );
	if ( length < 0 || (unsigned)length >= sizeof(partial) - sizeof(".partial") ) return qfalse;
	Com_sprintf( partial, sizeof(partial), "%s.partial", final );
	file = Replay_OpenExclusive( partial );
	if ( !file ) return qfalse;

	lastType = memcmp( lastFrame, "KEYF", 4 ) ? "DELT" : "KEYF";
	Replay_ChunkHeader( header, lastType, buffer->lastTime, writer->payload, tail );
	Replay_Put32( done + OVA_REPLAY_CHUNK_BYTES, buffer->frames );
	Replay_ChunkHeader( done, "DONE", buffer->lastTime, done + OVA_REPLAY_CHUNK_BYTES, 4 );
	ok = (!source || !fseek( source, (long)offset, SEEK_SET )) &&
		fwrite( writer->archiveHeader, 1, sizeof(writer->archiveHeader), file ) == sizeof(writer->archiveHeader) &&
		Replay_CopyFrames( source, file, buffer->data, buffer->tail ) &&
		fwrite( header, 1, sizeof(header), file ) == sizeof(header) &&
		fwrite( writer->payload, 1, tail, file ) == tail && fwrite( done, 1, sizeof(done), file ) == sizeof(done) &&
		fflush( file ) == 0;
#ifdef _WIN32
	ok = ok && _commit( _fileno( file ) ) == 0;
#else
	ok = ok && fsync( fileno( file ) ) == 0;
#endif
	if ( fclose( file ) ) ok = qfalse;
	if ( !ok || !Replay_Publish( partial, final ) ) return qfalse;
	writer->clipBytes += output;
	if ( publishedPath ) Q_strncpyz( publishedPath, final, MAX_OSPATH );
	return qtrue;
}

static qboolean Replay_PublishHighlight( replayWriter_t *writer, const replayClipBuffer_t *buffer,
		const ovaHighlight_t *cut, const char *suffix, char *publishedPath ) {
	return Replay_WriteHighlight( writer, buffer, NULL, 0, cut, suffix, publishedPath );
}

static qboolean Replay_PublishBoardRange( replayWriter_t *writer, FILE *source,
		const replayBoardRange_t *range, const char *suffix, char *publishedPath ) {
	byte lastFrame[OVA_REPLAY_CHUNK_BYTES + OVA_REPLAY_MAX_PAYLOAD];
	replayClipBuffer_t clip = { 0 };
	unsigned lastBytes;

	if ( !range->frames || range->first > range->last || range->last >= range->end ||
		 range->end > writer->bytes || range->end - range->first > REPLAY_HISTORY_BYTES ) return qfalse;
	lastBytes = range->end - range->last;
	if ( lastBytes < OVA_REPLAY_CHUNK_BYTES || lastBytes > sizeof(lastFrame) ||
		 fseek( source, (long)range->last, SEEK_SET ) ||
		 fread( lastFrame, 1, lastBytes, source ) != lastBytes ) return qfalse;

	clip.data = lastFrame;
	clip.cut = range->cut;
	clip.bytes = range->end - range->first;
	clip.frames = range->frames;
	clip.tail = range->last - range->first;
	clip.lastTime = range->lastTime;
	return Replay_WriteHighlight( writer, &clip, source, range->first, &range->cut, suffix, publishedPath );
}

static void Replay_PublishBoards( replayWriter_t *writer, const ovaHighlight_t *order ) {
	replayHistory_t *history = &writer->history;
	FILE *source;
	int i, slot;
	if ( !order[0].kind ) return;
	source = Sys_FOpen( writer->partial, "rb" );
	if ( !source ) return;
	for ( i = 0; i < OVA_HIGHLIGHT_BOARD_COUNT && order[i].kind; ++i ) {
		for ( slot = 0; slot < REPLAY_BOARD_CANDIDATES; ++slot ) {
			const replayBoardRange_t *range = &history->boards[slot];
			char suffix[16];
			if ( !range->frames || memcmp( &range->cut, &order[i], sizeof(range->cut) ) ) continue;
			Com_sprintf( suffix, sizeof(suffix), "-arena%i", i + 1 );
			Replay_PublishBoardRange( writer, source, range, suffix, NULL );
			break;
		}
	}
	fclose( source );
}

static void Replay_PublishRound( replayWriter_t *writer, int round, unsigned token ) {
	replayHistory_t *history = &writer->history;
	const replayBoardRange_t *range = &history->rounds[round & 1];
	char suffix[24];
	unsigned before;
	FILE *source;

	if ( writer->roundAttemptToken == token || !range->frames || !range->cut.kind ) return;
	writer->roundAttemptToken = token;
	if ( fflush( writer->file ) ) return;
	source = Sys_FOpen( writer->partial, "rb" );
	if ( !source ) return;

	Com_sprintf( suffix, sizeof(suffix), "-round%d", round );
	Replay_RemoveRoundFile( writer );
	before = writer->clipBytes;
	if ( Replay_PublishBoardRange( writer, source, range, suffix, writer->roundPath ) ) {
		writer->roundBytes = writer->clipBytes - before;
		Replay_Store( &replayQueue.roundPublished, token );
	}
	fclose( source );
}
