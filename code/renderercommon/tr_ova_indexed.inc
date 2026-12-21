/*
 * Ported from OpenVampArena 0.9.7.6, licensed under the GPL as the renderer.
 * A shell is a single scene surface. Its triangle indices are shared by
 * instances of the shell, while the renderer owns each instance's vertices.
 */
#define OVA_INDEX_PATTERNS 32

typedef struct {
	int vertexCount;
	int indexCount;
	int indices[OVA_INDEX_MAX_INDICES];
} ovaIndexPattern_t;

static ovaIndexPattern_t ovaIndexPatterns[OVA_INDEX_PATTERNS];
static int ovaIndexPatternCount;

int RE_OVARegisterIndexPattern( int vertices, int count, const int *indices ) {
	ovaIndexPattern_t *pattern;
	size_t bytes;
	int i;

	if ( vertices < 3 || vertices > OVA_INDEX_MAX_VERTICES ||
	     count < 3 || count > OVA_INDEX_MAX_INDICES || count % 3 ) {
		return 0;
	}
	for ( i = 0; i < count; i++ ) {
		if ( indices[i] < 0 || indices[i] >= vertices ) {
			return 0;
		}
	}
	bytes = count * sizeof( *indices );
	for ( i = 0; i < ovaIndexPatternCount; i++ ) {
		pattern = &ovaIndexPatterns[i];
		if ( pattern->vertexCount == vertices && pattern->indexCount == count &&
		     !memcmp( pattern->indices, indices, bytes ) ) {
			return i + 1;
		}
	}
	if ( ovaIndexPatternCount == ARRAY_LEN( ovaIndexPatterns ) ) {
		return 0;
	}

	pattern = &ovaIndexPatterns[ovaIndexPatternCount++];
	pattern->vertexCount = vertices;
	pattern->indexCount = count;
	Com_Memcpy( pattern->indices, indices, bytes );
	return ovaIndexPatternCount;
}

int RE_OVAIndexPatternVertices( int handle ) {
	if ( handle < 1 || handle > ovaIndexPatternCount ) {
		return 0;
	}
	return ovaIndexPatterns[handle - 1].vertexCount;
}

void RE_OVAAddIndexedPoly( qhandle_t shader, int handle, const polyVert_t *vertices ) {
	const ovaIndexPattern_t *pattern;
	const int slot = r_numpolys;
	srfPoly_t *poly;

	if ( handle < 1 || handle > ovaIndexPatternCount ) {
		return;
	}
	pattern = &ovaIndexPatterns[handle - 1];
	RE_AddPolyToScene( shader, pattern->vertexCount, vertices, 1 );
	if ( r_numpolys == slot + 1 ) {
		poly = &backEndData->polys[slot];
		poly->ovaIndexCount = pattern->indexCount;
		poly->ovaIndices = pattern->indices;
	}
}
