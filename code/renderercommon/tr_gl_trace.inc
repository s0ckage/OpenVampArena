/* Shared OpenGL timestamp capture. Included by the GL1 and GL2 backends. */
#ifndef GL_TIMESTAMP
#define GL_TIMESTAMP 0x8E28
#endif
#ifndef GL_QUERY_RESULT
#define GL_QUERY_RESULT 0x8866
#define GL_QUERY_RESULT_AVAILABLE 0x8867
#endif

#define GL_TRACE_SLOTS 16

#ifdef GL_TRACE_WORLD_SPLIT
typedef enum {
	GL_TRACE_WORLD_BEGIN,
	GL_TRACE_WORLD_SURFACES_END,
	GL_TRACE_WORLD_END,
	GL_TRACE_WORLD_BOUNDARIES
} glTraceWorldBoundary_t;
#endif

static qboolean RB_IsScoreboardPortrait( const drawSurfsCommand_t *cmd ) {
	const int mask = RDF_OVA_SCOREBOARD_PORTRAIT | RDF_OVA_PORTRAIT | RDF_NOWORLDMODEL;
	return cmd->commandId == RC_DRAW_SURFS && (cmd->refdef.rdflags & mask) == mask;
}

static struct {
	void (APIENTRY *gen)( GLsizei, GLuint * );
	void (APIENTRY *remove)( GLsizei, const GLuint * );
	void (APIENTRY *counter)( GLuint, GLenum );
	void (APIENTRY *available)( GLuint, GLenum, GLint * );
	void (APIENTRY *result)( GLuint, GLenum, uint64_t * );
	GLuint queries[GL_TRACE_SLOTS * 2];
	uint64_t tokens[GL_TRACE_SLOTS];
	GLuint portraitQueries[GL_TRACE_SLOTS * 2];
	unsigned char portraitSpans[GL_TRACE_SLOTS];
	GLuint leading2DQueries[GL_TRACE_SLOTS];
	qboolean leading2D[GL_TRACE_SLOTS];
	GLuint passQueries[FRAME_TRACE_GL_PASS_COUNT][GL_TRACE_SLOTS * 2];
	unsigned char passSpans[GL_TRACE_SLOTS][FRAME_TRACE_GL_PASS_COUNT];
#ifdef GL_TRACE_WORLD_SPLIT
	GLuint worldQueries[GL_TRACE_SLOTS * GL_TRACE_WORLD_BOUNDARIES];
	unsigned char worldBoundaries[GL_TRACE_SLOTS];
#endif
	uint64_t active, last;
	unsigned int head, count;
	qboolean attempted;
} glTrace;

static void RB_GLTraceCollect( void ) {
	while ( glTrace.count ) {
		unsigned int slot = glTrace.head;
		GLint ready = 0;
		uint64_t begin, end;
		glTrace.available( glTrace.queries[2 * slot + 1], GL_QUERY_RESULT_AVAILABLE, &ready );
		if ( !ready ) break;

		glTrace.result( glTrace.queries[2 * slot], GL_QUERY_RESULT, &begin );
		glTrace.result( glTrace.queries[2 * slot + 1], GL_QUERY_RESULT, &end );
		if ( end >= begin ) ri.FrameTraceGPU( glTrace.tokens[slot], end - begin );
		if ( glTrace.portraitSpans[slot] == 2 ) {
			glTrace.result( glTrace.portraitQueries[2 * slot], GL_QUERY_RESULT, &begin );
			glTrace.result( glTrace.portraitQueries[2 * slot + 1], GL_QUERY_RESULT, &end );
			if ( end >= begin ) {
				int64_t leading2D = -1;
				if ( glTrace.leading2D[slot] ) {
					uint64_t start2D;
					glTrace.result( glTrace.leading2DQueries[slot], GL_QUERY_RESULT, &start2D );
					if ( begin >= start2D ) leading2D = begin - start2D;
				}
				ri.FrameTraceGPUPortraits( glTrace.tokens[slot], end - begin, leading2D );
			}
		}
		for ( int pass = 0; pass < FRAME_TRACE_GL_PASS_COUNT; ++pass ) {
			if ( glTrace.passSpans[slot][pass] != 2 ) continue;
			glTrace.result( glTrace.passQueries[pass][2 * slot], GL_QUERY_RESULT, &begin );
			glTrace.result( glTrace.passQueries[pass][2 * slot + 1], GL_QUERY_RESULT, &end );
			if ( end >= begin ) ri.FrameTraceGPUPass( glTrace.tokens[slot], pass, end - begin );
		}
#ifdef GL_TRACE_WORLD_SPLIT
		if ( glTrace.worldBoundaries[slot] == GL_TRACE_WORLD_BOUNDARIES ) {
			const GLuint *queries = glTrace.worldQueries + slot * GL_TRACE_WORLD_BOUNDARIES;
			const uint64_t token = glTrace.tokens[slot];
			uint64_t surfacesEnd;
			glTrace.result( queries[GL_TRACE_WORLD_BEGIN], GL_QUERY_RESULT, &begin );
			glTrace.result( queries[GL_TRACE_WORLD_SURFACES_END], GL_QUERY_RESULT, &surfacesEnd );
			glTrace.result( queries[GL_TRACE_WORLD_END], GL_QUERY_RESULT, &end );
			if ( begin <= surfacesEnd && surfacesEnd <= end ) {
				ri.FrameTraceGPUPass( token, FRAME_TRACE_GL2_WORLD, end - begin );
				ri.FrameTraceGPUPass( token, FRAME_TRACE_GL2_WORLD_SURFACES, surfacesEnd - begin );
				ri.FrameTraceGPUPass( token, FRAME_TRACE_GL2_WORLD_EXTRAS, end - surfacesEnd );
			}
		}
#endif
		glTrace.head = (slot + 1) % GL_TRACE_SLOTS;
		--glTrace.count;
	}
}

static void RB_GLTraceBegin( void ) {
	const uint64_t token = ri.FrameTraceToken( qtrue );
	unsigned int slot;

	RB_GLTraceCollect();
	if ( !token || token == glTrace.last ) return;

	glTrace.last = token;
	glTrace.active = 0;
	if ( !glTrace.attempted ) {
		int major = 0, minor = 0;
		glTrace.attempted = qtrue;
		sscanf( glConfig.version_string, "%d.%d", &major, &minor );
		if ( major < 3 || (major == 3 && minor < 3) ) return;

		glTrace.gen = (void (APIENTRY *)(GLsizei, GLuint *))ri.GL_GetProcAddress( "glGenQueries" );
		glTrace.remove = (void (APIENTRY *)(GLsizei, const GLuint *))ri.GL_GetProcAddress( "glDeleteQueries" );
		glTrace.counter = (void (APIENTRY *)(GLuint, GLenum))ri.GL_GetProcAddress( "glQueryCounter" );
		glTrace.available = (void (APIENTRY *)(GLuint, GLenum, GLint *))ri.GL_GetProcAddress( "glGetQueryObjectiv" );
		glTrace.result = (void (APIENTRY *)(GLuint, GLenum, uint64_t *))ri.GL_GetProcAddress( "glGetQueryObjectui64v" );
		if ( glTrace.gen && glTrace.remove && glTrace.counter && glTrace.available && glTrace.result ) {
			glTrace.gen( GL_TRACE_SLOTS * 2, glTrace.queries );
		}
	}
	if ( !glTrace.queries[0] || glTrace.count == GL_TRACE_SLOTS ) return;

	slot = (glTrace.head + glTrace.count) % GL_TRACE_SLOTS;
#ifdef GL_TRACE_WORLD_SPLIT
	glTrace.worldBoundaries[slot] = 0;
#endif
	glTrace.portraitSpans[slot] = 0;
	glTrace.leading2D[slot] = qfalse;
	Com_Memset( glTrace.passSpans[slot], 0, sizeof(glTrace.passSpans[slot]) );
	glTrace.counter( glTrace.queries[2 * slot], GL_TIMESTAMP );
	glTrace.active = token;
}

static void RB_GLTraceLeading2D( qboolean begin ) {
	unsigned int slot;

	if ( !glTrace.active ) return;
	slot = (glTrace.head + glTrace.count) % GL_TRACE_SLOTS;
	if ( glTrace.portraitSpans[slot] || glTrace.leading2D[slot] == begin ) return;
	if ( begin ) {
		if ( !glTrace.leading2DQueries[0] ) {
			glTrace.gen( GL_TRACE_SLOTS, glTrace.leading2DQueries );
			if ( !glTrace.leading2DQueries[0] ) return;
		}
		glTrace.counter( glTrace.leading2DQueries[slot], GL_TIMESTAMP );
	}
	glTrace.leading2D[slot] = begin;
}

static void RB_GLTracePortraits( qboolean end ) {
	unsigned int slot;
	unsigned char span;
	if ( !glTrace.active ) return;
	slot = (glTrace.head + glTrace.count) % GL_TRACE_SLOTS;
	span = glTrace.portraitSpans[slot];
	if ( end ? span != 1 : span != 0 ) {
		glTrace.portraitSpans[slot] = 3;
		return;
	}
	if ( !glTrace.portraitQueries[0] ) {
		glTrace.gen( GL_TRACE_SLOTS * 2, glTrace.portraitQueries );
		if ( !glTrace.portraitQueries[0] ) return;
	}
	glTrace.counter( glTrace.portraitQueries[2 * slot + end], GL_TIMESTAMP );
	glTrace.portraitSpans[slot] = span + 1;
}

/* A second invocation of the same pass makes the frame ambiguous (e.g. stereo). */
static void RB_GLTracePass( frameTraceGPUPass_t pass, qboolean end ) {
	unsigned int slot;
	unsigned char *span;
	GLuint *queries;
	if ( !glTrace.active ) return;
	slot = (glTrace.head + glTrace.count) % GL_TRACE_SLOTS;
	span = &glTrace.passSpans[slot][pass];
	if ( *span != (end ? 1 : 0) ) {
		*span = 3;
		return;
	}
	queries = glTrace.passQueries[pass];
	if ( !queries[0] ) {
		glTrace.gen( GL_TRACE_SLOTS * 2, queries );
		if ( !queries[0] ) return;
	}
	glTrace.counter( queries[2 * slot + end], GL_TIMESTAMP );
	++*span;
}

#ifdef GL_TRACE_WORLD_SPLIT
/* Share the boundary between the two child spans and use their endpoints
 * for the parent span. Multiple views in one frame invalidate the split. */
static void RB_GLTraceWorldBoundary( glTraceWorldBoundary_t boundary ) {
	unsigned int slot;
	unsigned char *next;
	if ( !glTrace.active ) return;
	slot = (glTrace.head + glTrace.count) % GL_TRACE_SLOTS;
	next = &glTrace.worldBoundaries[slot];
	if ( *next != boundary ) {
		*next = GL_TRACE_WORLD_BOUNDARIES + 1;
		return;
	}
	if ( !glTrace.worldQueries[0] ) {
		glTrace.gen( GL_TRACE_SLOTS * GL_TRACE_WORLD_BOUNDARIES, glTrace.worldQueries );
		if ( !glTrace.worldQueries[0] ) return;
	}
	glTrace.counter( glTrace.worldQueries[slot * GL_TRACE_WORLD_BOUNDARIES + boundary], GL_TIMESTAMP );
	++*next;
}
#endif

#ifdef GL_TRACE_TRAILING_2D
static void RB_GLTraceResetPass( frameTraceGPUPass_t pass ) {
	if ( glTrace.active ) glTrace.passSpans[(glTrace.head + glTrace.count) % GL_TRACE_SLOTS][pass] = 0;
}
#endif

static void RB_GLTraceEnd( void ) {
	unsigned int slot;
	if ( !glTrace.active || glTrace.active != ri.FrameTraceToken( qtrue ) ) return;

	slot = (glTrace.head + glTrace.count) % GL_TRACE_SLOTS;
	glTrace.counter( glTrace.queries[2 * slot + 1], GL_TIMESTAMP );
	glTrace.tokens[slot] = glTrace.active;
	++glTrace.count;
	glTrace.active = 0;
}

void RB_GLTraceShutdown( void ) {
	RB_GLTraceCollect();
	if ( glTrace.queries[0] ) glTrace.remove( GL_TRACE_SLOTS * 2, glTrace.queries );
	if ( glTrace.portraitQueries[0] ) glTrace.remove( GL_TRACE_SLOTS * 2, glTrace.portraitQueries );
	if ( glTrace.leading2DQueries[0] ) glTrace.remove( GL_TRACE_SLOTS, glTrace.leading2DQueries );
	for ( int pass = 0; pass < FRAME_TRACE_GL_PASS_COUNT; ++pass ) {
		if ( glTrace.passQueries[pass][0] ) glTrace.remove( GL_TRACE_SLOTS * 2, glTrace.passQueries[pass] );
	}
#ifdef GL_TRACE_WORLD_SPLIT
	if ( glTrace.worldQueries[0] ) glTrace.remove( GL_TRACE_SLOTS * GL_TRACE_WORLD_BOUNDARIES, glTrace.worldQueries );
#endif
	Com_Memset( &glTrace, 0, sizeof(glTrace) );
}
