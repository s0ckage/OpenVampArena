/* SPDX-License-Identifier: GPL-2.0-or-later
 * Validate the OVAREP02 container in one pass, even with arbitrarily split
 * network reads. The viewer still validates the decoded simulation records. */
typedef struct {
	byte header[OVA_REPLAY_METADATA_BYTES];
	unsigned have, left, crc, expected, time, frames, endBytes;
	byte count[4];
	qboolean metadata, finalChunk, complete;
} replayStream_t;

static unsigned ReplayStream_U32( const byte *p ) {
	return p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
}

static qboolean ReplayStream_Metadata( const byte *h ) {
	const byte *name = h + 28, *p = name;
	const unsigned protocol = ReplayStream_U32( h + 8 );
	if ( memcmp( h, OVA_REPLAY_MAGIC, 8 ) || !protocol || protocol > 255 ||
		 ReplayStream_U32( h + 12 ) > OVA_REPLAY_MAX_GAMETYPE || ReplayStream_U32( h + 20 ) > INT_MAX ||
		 h[24] != OVA_REPLAY_ENTITY_WORDS || h[25] || h[26] != OVA_REPLAY_PLAYER_WORDS || h[27] ||
		 crc32_buffer( h, 92 ) != ReplayStream_U32( h + 92 ) ) return qfalse;

	while ( p < h + 92 && *p ) {
		byte c = *p++;
		if ( c == '/' ) {
			if ( p == name + 1 || p[-2] == '/' ) return qfalse;
		} else if ( !(c >= 'A' && c <= 'Z') && !(c >= 'a' && c <= 'z') &&
			!(c >= '0' && c <= '9') && c != '_' && c != '-' ) return qfalse;
	}
	if ( p == name || p - name >= MAX_QPATH - 9 || p[-1] == '/' ) return qfalse;
	while ( p < h + 92 ) if ( *p++ ) return qfalse;
	return qtrue;
}

static qboolean ReplayStream_Read( replayStream_t *s, const byte *data, size_t length ) {
	while ( length ) {
		size_t n;
		if ( s->complete ) return qfalse;
		if ( !s->left ) {
			unsigned time;
			const unsigned size = s->metadata ? OVA_REPLAY_CHUNK_BYTES : OVA_REPLAY_METADATA_BYTES;
			n = MIN( length, size - s->have );
			memcpy( s->header + s->have, data, n );
			s->have += (unsigned)n;
			data += n;
			length -= n;
			if ( s->have != size ) continue;
			s->have = 0;
			if ( !s->metadata ) {
				if ( !ReplayStream_Metadata( s->header ) ) return qfalse;
				s->metadata = qtrue;
				continue;
			}
			time = ReplayStream_U32( s->header + 4 );
			s->left = ReplayStream_U32( s->header + 8 );
			s->expected = ReplayStream_U32( s->header + 12 );
			s->crc = 0;
			if ( time > 0x78000000u || time < s->time ) return qfalse;
			if ( !memcmp( s->header, "DONE", 4 ) ) {
				if ( !s->frames || s->left != 4 ) return qfalse;
				s->finalChunk = qtrue;
			} else {
				if ( s->left < 12 || s->left > OVA_REPLAY_MAX_PAYLOAD || (s->frames && time == s->time) ||
					(memcmp( s->header, "KEYF", 4 ) && (!s->frames || memcmp( s->header, "DELT", 4 ))) )
					return qfalse;
				s->time = time;
				s->frames++;
			}
		}
		n = MIN( length, s->left );
		if ( s->finalChunk ) {
			memcpy( s->count + s->endBytes, data, n );
			s->endBytes += (unsigned)n;
		}
		s->crc = crc32_extend( s->crc, data, (unsigned)n );
		s->left -= (unsigned)n;
		data += n;
		length -= n;
		if ( !s->left ) {
			if ( s->crc != s->expected ) return qfalse;
			if ( s->finalChunk ) {
				if ( ReplayStream_U32( s->count ) != s->frames ) return qfalse;
				s->complete = qtrue;
			}
		}
	}
	return qtrue;
}
