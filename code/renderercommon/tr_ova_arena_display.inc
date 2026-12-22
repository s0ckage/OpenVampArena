/* Compose the arena scene submissions into a single opaque world texture.
 * Keep the existing CGAME ABI and the Pure game archive. */
#define ARENA_WIDTH 512
#define ARENA_HEIGHT 256
#define ARENA_GLYPHS (3 * 64)
#define ARENA_TEXTURES 24
#define ARENA_PORTRAITS 6
#define ARENA_BACKGROUND "openvamparena/arena_display_background"
#define ARENA_WORLD "openvamparena/arena_display_world"
#define ARENA_GLYPH_SHADER "openvamparena/arena_display_glyphs"

image_t *R_OVAArenaImage( const char *name, image_t *image, byte *pixels, int width, int height );
byte *R_OVAArenaReadImage( const char *name, int *width, int *height );
qhandle_t R_OVAArenaShader( const char *name, image_t *image );

typedef struct {
	int rect[4], uv[4];
	byte color[4];
} arenaGlyph_t;

typedef struct {
	unsigned signature;
	int frame, glyphCount;
	qhandle_t model, skin, shader;
	int portrait[4];
	byte tone[4];
	arenaGlyph_t glyphs[ARENA_GLYPHS];
	image_t *image;
	qboolean portraitDrawn;
} arenaTexture_t;

typedef struct {
	qhandle_t model, skin;
	int rect[4], frame;
	byte tone[4];
	int capacity;
	byte *pixels;
	qboolean valid, painted;
} arenaPortrait_t;

static arenaTexture_t arenaTextures[ARENA_TEXTURES];
static arenaTexture_t arenaWorldTexture;
static arenaPortrait_t arenaPortraits[ARENA_PORTRAITS];
static qhandle_t arenaBackground, arenaWorld, arenaFont;
static byte *arenaAtlas;
static int arenaAtlasWidth, arenaAtlasHeight;
static qboolean arenaAtlasAttempted;
static byte arenaCanvas[ARENA_HEIGHT][ARENA_WIDTH][4];
static struct {
	polyVert_t board[4], glyphs[4 * ARENA_GLYPHS];
	refEntity_t portrait;
	int glyphCount;
	qboolean active, world;
} arenaPage;

static void R_AddScenePoly( qhandle_t hShader, int numVerts, const polyVert_t *verts, int numPolys );
static void R_AddSceneEntity( const refEntity_t *ent, qboolean intShaderTime );

void R_OVAInvalidateArenaPortraits( void ) {
	int i;
	for ( i = 0; i < ARENA_PORTRAITS; ++i ) arenaPortraits[i].valid = qfalse;
	for ( i = 0; i < ARENA_TEXTURES; ++i ) arenaTextures[i].glyphCount = -1;
	arenaWorldTexture.glyphCount = -1;
}

void R_OVAResetArenaImages( void ) {
	int i;
	for ( i = 0; i < ARENA_PORTRAITS; ++i ) {
		if ( arenaPortraits[i].pixels ) ri.Free( arenaPortraits[i].pixels );
	}
	Com_Memset( arenaPortraits, 0, sizeof(arenaPortraits) );
	if ( arenaAtlas ) ri.Free( arenaAtlas );
	arenaAtlas = NULL;
	arenaAtlasAttempted = qfalse;
	arenaBackground = arenaWorld = arenaFont = 0;
	arenaPage.active = qfalse;
	Com_Memset( arenaTextures, 0, sizeof(arenaTextures) );
	Com_Memset( &arenaWorldTexture, 0, sizeof(arenaWorldTexture) );
}

void R_OVAArenaMaterialRegistered( const char *name, qhandle_t shader ) {
	if ( !strcmp(name, ARENA_BACKGROUND) ) arenaBackground = shader;
	if ( !strcmp(name, ARENA_WORLD) ) arenaWorld = shader;
	if ( !strcmp(name, ARENA_GLYPH_SHADER) ) arenaFont = shader;
}

/* Solve the affine map specified by the board UVs, even for a skewed quad.
 * The reciprocal vectors discard the legacy glyph and portrait depth offsets. */
static qboolean R_ArenaAxes( vec3_t u, vec3_t v ) {
	vec3_t edges[2], axis[2];
	float s0, t0, s1, t1, det, uu, uv, vv;
	int i;
	VectorSubtract( arenaPage.board[1].xyz, arenaPage.board[0].xyz, edges[0] );
	VectorSubtract( arenaPage.board[2].xyz, arenaPage.board[0].xyz, edges[1] );
	s0 = arenaPage.board[1].st[0] - arenaPage.board[0].st[0];
	t0 = arenaPage.board[1].st[1] - arenaPage.board[0].st[1];
	s1 = arenaPage.board[2].st[0] - arenaPage.board[0].st[0];
	t1 = arenaPage.board[2].st[1] - arenaPage.board[0].st[1];
	det = s0 * t1 - s1 * t0;
	if ( !(fabs(det) > 0.0001f) ) return qfalse;
	for ( i = 0; i < 3; ++i ) {
		axis[0][i] = (edges[0][i] * t1 - edges[1][i] * t0) / det;
		axis[1][i] = (edges[1][i] * s0 - edges[0][i] * s1) / det;
	}
	uu = DotProduct( axis[0], axis[0] );
	uv = DotProduct( axis[0], axis[1] );
	vv = DotProduct( axis[1], axis[1] );
	det = uu * vv - uv * uv;
	if ( !(det > 0.0001f) ) return qfalse;
	for ( i = 0; i < 3; ++i ) {
		u[i] = (axis[0][i] * vv - axis[1][i] * uv) / det;
		v[i] = (axis[1][i] * uu - axis[0][i] * uv) / det;
	}
	return qtrue;
}

static int R_ArenaCoordinate( const vec3_t xyz, const vec3_t axis, int component, int size ) {
	vec3_t delta;
	VectorSubtract( xyz, arenaPage.board[0].xyz, delta );
	return (int)floorf( Com_Clamp(-2, 3, DotProduct(delta, axis) + arenaPage.board[0].st[component]) * size + 0.5f );
}

static void R_ArenaInk( const arenaGlyph_t *glyph ) {
	int x, y, channel;
	int width = glyph->rect[2] - glyph->rect[0], height = glyph->rect[3] - glyph->rect[1];
	if ( width <= 0 || height <= 0 ) return;
	for ( y = MAX(0, glyph->rect[1]); y < MIN(ARENA_HEIGHT, glyph->rect[3]); ++y ) {
		int row = glyph->uv[1] + (y - glyph->rect[1]) * (glyph->uv[3] - glyph->uv[1]) / height;
		for ( x = MAX(0, glyph->rect[0]); x < MIN(ARENA_WIDTH, glyph->rect[2]); ++x ) {
			int col = glyph->uv[0] + (x - glyph->rect[0]) * (glyph->uv[2] - glyph->uv[0]) / width;
			const byte *src = arenaAtlas + (row * arenaAtlasWidth + col) * 4;
			byte *dest = arenaCanvas[y][x];
			for ( channel = 0; channel < 3; ++channel ) {
				dest[channel] = (dest[channel] * (255 - src[3]) +
					(glyph->color[channel] * 3 / 5) * src[channel] * src[3] / 255 + 127) / 255;
			}
		}
	}
}

static void R_ArenaBackdrop( void ) {
	int x, y;
	for ( y = 0; y < ARENA_HEIGHT; ++y ) {
		const qboolean header = y < ARENA_HEIGHT * 3 / 10;
		const int shade = (ARENA_HEIGHT - 1 - y) * 8 / ARENA_HEIGHT;
		for ( x = 0; x < ARENA_WIDTH; ++x ) {
			byte *p = arenaCanvas[y][x];
			if ( x < 3 || x >= ARENA_WIDTH - 3 || y < 3 || y >= ARENA_HEIGHT - 3 ) {
				p[0] = 46; p[1] = 73; p[2] = 92;
			} else if ( y == ARENA_HEIGHT * 3 / 10 ) {
				p[0] = 37; p[1] = 64; p[2] = 84;
			} else {
				p[0] = 9 + shade + 8 * header;
				p[1] = 15 + shade + 12 * header;
				p[2] = 24 + shade + 17 * header;
			}
			p[3] = 255;
		}
	}
}

#include "tr_ova_arena_portrait.inc"

/* A scoreboard refresh can change the page while using the same head and
 * skin. Share the rasterized portrait between such pages. It is stamped onto
 * the same solid background before text, so the cached pixels are exact. */
static qboolean R_ArenaSharedPortrait( const int rect[4], const byte tone[4] ) {
	const refEntity_t *head = &arenaPage.portrait;
	const int left = MAX(0, rect[0]), top = MAX(0, rect[1]);
	const int width = MIN(ARENA_WIDTH, rect[2]) - left;
	const int height = MIN(ARENA_HEIGHT, rect[3]) - top;
	arenaPortrait_t *slot = &arenaPortraits[0];
	int i, stride, bytes;

	if ( !head->hModel || width <= 0 || height <= 0 ) return qfalse;
	stride = width * 4;
	bytes = stride * height;
	for ( i = 0; i < ARENA_PORTRAITS; ++i ) {
		arenaPortrait_t *item = &arenaPortraits[i];
		if ( item->valid && item->model == head->hModel && item->skin == head->customSkin &&
		     !memcmp(item->tone, tone, sizeof(item->tone)) &&
		     !memcmp(item->rect, rect, sizeof(item->rect)) ) {
			item->frame = tr.frameCount;
			if ( item->painted ) {
				for ( i = 0; i < height; ++i )
					Com_Memcpy( arenaCanvas[top+i][left], item->pixels + i * stride, stride );
			}
			return item->painted;
		}
		if ( !item->valid || (slot->valid && item->frame < slot->frame) ) slot = item;
	}

	slot->painted = R_ArenaPaintPortrait( rect, tone );
	if ( slot->painted ) {
		if ( slot->capacity < bytes ) {
			if ( slot->pixels ) ri.Free( slot->pixels );
			slot->pixels = ri.Malloc( bytes );
			slot->capacity = bytes;
		}
		for ( i = 0; i < height; ++i )
			Com_Memcpy( slot->pixels + i * stride, arenaCanvas[top+i][left], stride );
	}
	slot->model = head->hModel;
	slot->skin = head->customSkin;
	slot->frame = tr.frameCount;
	Com_Memcpy( slot->rect, rect, sizeof(slot->rect) );
	Com_Memcpy( slot->tone, tone, sizeof(slot->tone) );
	slot->valid = qtrue;
	return slot->painted;
}

static qhandle_t R_ArenaPageTexture( qboolean *portraitDrawn ) {
	static arenaTexture_t key;
	arenaTexture_t *textures = arenaPage.world ? &arenaWorldTexture : arenaTextures;
	const int textureCount = arenaPage.world ? 1 : ARENA_TEXTURES;
	arenaTexture_t *entry = NULL;
	vec3_t u, v;
	unsigned hash = 2166136261u;
	const byte *bytes;
	int i, index = -1;
	if ( !R_ArenaAxes(u, v) ) return 0;
	if ( !arenaAtlasAttempted ) {
		arenaAtlasAttempted = qtrue;
		arenaAtlas = R_OVAArenaReadImage( "gfx/openvamparena/ui/ova_board", &arenaAtlasWidth, &arenaAtlasHeight );
	}
	if ( !arenaAtlas || arenaAtlasWidth < 1 || arenaAtlasHeight < 1 ) return 0;
	key.model = arenaPage.portrait.hModel;
	key.skin = key.model ? arenaPage.portrait.customSkin : 0;
	key.glyphCount = arenaPage.glyphCount;
	R_ArenaPortraitBox( key.portrait, u, v );
	Com_Memset( key.tone, 0, sizeof(key.tone) );
	if ( key.model ) {
		Com_Memcpy( key.tone, arenaPage.portrait.shader.rgba, 3 );
		key.tone[3] = arenaPage.portrait.skinNum != 0;
	}
	for ( i = 0; i < key.glyphCount; ++i ) {
		const polyVert_t *p = arenaPage.glyphs + 4 * i;
		arenaGlyph_t *g = &key.glyphs[i];
		g->rect[0] = R_ArenaCoordinate( p[0].xyz, u, 0, ARENA_WIDTH );
		g->rect[1] = R_ArenaCoordinate( p[0].xyz, v, 1, ARENA_HEIGHT );
		g->rect[2] = R_ArenaCoordinate( p[2].xyz, u, 0, ARENA_WIDTH );
		g->rect[3] = R_ArenaCoordinate( p[2].xyz, v, 1, ARENA_HEIGHT );
		g->uv[0] = (int)Com_Clamp( 0, arenaAtlasWidth - 1, p[0].st[0] * arenaAtlasWidth + 0.5f );
		g->uv[1] = (int)Com_Clamp( 0, arenaAtlasHeight - 1, p[0].st[1] * arenaAtlasHeight + 0.5f );
		g->uv[2] = (int)Com_Clamp( 0, arenaAtlasWidth, p[2].st[0] * arenaAtlasWidth + 0.5f );
		g->uv[3] = (int)Com_Clamp( 0, arenaAtlasHeight, p[2].st[1] * arenaAtlasHeight + 0.5f );
		Com_Memcpy( g->color, &p[0].modulate, sizeof(g->color) );
	}
	bytes = (const byte *)&key.glyphCount;
	for ( i = 0; i < (int)((byte *)&key.glyphs[key.glyphCount] - bytes); ++i )
		hash = (hash ^ bytes[i]) * 16777619u;
	for ( i = 0; i < textureCount; ++i ) {
		arenaTexture_t *candidate = &textures[i];
		if ( candidate->shader && candidate->signature == hash &&
		     candidate->glyphCount == key.glyphCount && candidate->model == key.model && candidate->skin == key.skin &&
		     !memcmp(candidate->tone, key.tone, sizeof(key.tone)) &&
		     !memcmp(candidate->portrait, key.portrait, sizeof(key.portrait)) &&
		     !memcmp(candidate->glyphs, key.glyphs, key.glyphCount * sizeof(key.glyphs[0])) ) {
			entry = candidate;
			break;
		}
		if ( (!candidate->shader || candidate->frame != tr.frameCount) &&
		     (index < 0 || candidate->frame < textures[index].frame) )
			index = i;
	}
	if ( !entry ) {
		const char *name;
		if ( index < 0 ) return 0;
		entry = &textures[index];
		R_ArenaBackdrop();
		*portraitDrawn = R_ArenaSharedPortrait( key.portrait, key.tone );
		for ( i = 0; i < key.glyphCount; ++i ) R_ArenaInk( &key.glyphs[i] );
		name = arenaPage.world ? "*ovaArenaWorld" : va( "*ovaArena%d", index );
		entry->image = R_OVAArenaImage( name, entry->image, &arenaCanvas[0][0][0], ARENA_WIDTH, ARENA_HEIGHT );
		if ( !entry->image ) return 0;
		if ( !entry->shader ) {
			if ( arenaPage.world ) {
				shader_t *world = R_GetShaderByHandle( arenaWorld );
				if ( !world->stages[0] ) return 0;
				world->stages[0]->bundle[0].image[0] = entry->image;
				entry->shader = arenaWorld;
			} else {
				entry->shader = R_OVAArenaShader( name, entry->image );
			}
		}
		entry->signature = hash;
		entry->glyphCount = key.glyphCount;
		entry->model = key.model;
		entry->skin = key.skin;
		Com_Memcpy( entry->portrait, key.portrait, sizeof(key.portrait) );
		Com_Memcpy( entry->tone, key.tone, sizeof(key.tone) );
		entry->portraitDrawn = *portraitDrawn;
		Com_Memcpy( entry->glyphs, key.glyphs, key.glyphCount * sizeof(key.glyphs[0]) );
	} else {
		*portraitDrawn = entry->portraitDrawn;
	}
	entry->frame = tr.frameCount;
	return entry->shader;
}

static void R_ReportScenePolyPressure( int dropped ) {
	static unsigned int pending;
	static int nextReport;
	const int now = ri.Milliseconds();
	pending += dropped;
	if ( (int)(now - nextReport) < 0 ) return;
	ri.Printf( PRINT_DEVELOPER,
		"OVA scene poly pressure: polys=%d/%d verts=%d/%d entities=%d dropped=%u\n",
		r_numpolys, max_polys, r_numpolyverts, max_polyverts, r_numentities, pending );
	pending = 0;
	nextReport = now + 1000;
}

static void R_FlushArenaPage( void ) {
	qhandle_t shader;
	qboolean portraitDrawn = qfalse;
	if ( !arenaPage.active ) return;
	arenaPage.active = qfalse;
	/* The curved display uses the original BSP surfaces and texture axes. The
	 * quad only describes the canvas and never enters the scene polygon pool. */
	if ( arenaPage.world ) {
		R_ArenaPageTexture( &portraitDrawn );
		return;
	}
	/* Avoid texture/portrait work if a nonstandard scene has no capacity
	 * even for the single opaque backing quad. */
	if ( r_numpolys >= max_polys || r_numpolyverts + 4 > max_polyverts ) {
		R_ReportScenePolyPressure( 1 );
		return;
	}
	shader = arenaPage.glyphCount ? R_ArenaPageTexture( &portraitDrawn ) : 0;
	R_AddScenePoly( shader ? shader : arenaBackground, 4, arenaPage.board, 1 );
	if ( !shader && arenaPage.glyphCount )
		R_AddScenePoly( arenaFont, 4, arenaPage.glyphs, arenaPage.glyphCount );
	if ( arenaPage.portrait.hModel && !portraitDrawn )
		R_AddSceneEntity( &arenaPage.portrait, qfalse );
}

void RE_AddPolyToScene( qhandle_t shader, int vertices, const polyVert_t *poly, int count ) {
	if ( vertices == 4 && count == 1 && shader > 0 && (shader == arenaBackground || shader == arenaWorld) && arenaFont ) {
		R_FlushArenaPage();
		Com_Memcpy( arenaPage.board, poly, sizeof(arenaPage.board) );
		arenaPage.world = shader == arenaWorld;
		arenaPage.active = qtrue;
		arenaPage.glyphCount = 0;
		arenaPage.portrait.hModel = 0;
		return;
	}
	if ( arenaPage.active && vertices == 4 && shader > 0 && shader == arenaFont && count > 0 && count <= ARENA_GLYPHS ) {
		arenaPage.glyphCount = count;
		Com_Memcpy( arenaPage.glyphs, poly, 4 * count * sizeof(*poly) );
		return;
	}
	/* A board group is followed immediately by its glyphs and optional
	 * portrait. Commit it before later effects consume the scene pool. */
	R_FlushArenaPage();
	R_AddScenePoly( shader, vertices, poly, count );
}

void RE_AddRefEntityToScene( const refEntity_t *entity, qboolean intShaderTime ) {
	if ( arenaPage.active && arenaPage.glyphCount && (entity->renderfx & RF_OVA_ARENA_PORTRAIT) ) {
		arenaPage.portrait = *entity;
		return;
	}
	R_FlushArenaPage();
	R_AddSceneEntity( entity, intShaderTime );
}
