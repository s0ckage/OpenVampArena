/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <string.h>
#ifdef _WIN32
#define Q_stricmp _stricmp
#else
#include <strings.h>
#define Q_stricmp strcasecmp
#endif

typedef int qhandle_t;
enum { SS_OPAQUE, SS_BLEND0, SS_BLEND1 };
typedef struct { const char *name; int sort, defaultShader; } shader_t;
typedef struct { const char *name; shader_t *shader; } skinSurface_t;
typedef struct { int numSurfaces; skinSurface_t *surfaces; unsigned short surfaceHint[16]; } skin_t;
static struct { int numSkins; } tr = { 2 };
static skin_t testSkin;
static skin_t *R_GetSkinByHandle( int handle ) {
	assert( handle == 1 );
	return &testSkin;
}
#include "../../code/renderercommon/skin_lookup.h"
#include "../../code/renderercommon/ova_player_fx.h"

int main(void) {
	const char *ayumi = "models/players/ayumi/lower.md3";
	const char *slash = "ova/ql/models/players/slash/lower.md3";
	shader_t glow = { "light", SS_BLEND1, 0 };
	shader_t body = { "ova/player/fullbrightV2", SS_OPAQUE, 0 };
	shader_t outline = { "ova/player/qOutline2", SS_OPAQUE, 0 };
	skinSurface_t surfaces[] = { {"l_boots",&body}, {"l_jet",&glow},
	                             {"l_skater",&glow}, {"l_skatel",&glow} };
	testSkin.surfaces = surfaces;
	testSkin.numSurfaces = 4;
	assert( R_PlayerSurfaceOverride(&body,ayumi,"l_jet",2,1) == &glow );
	assert( R_PlayerSurfaceOverride(&body,ayumi,"l_boots",3,1) == &body );
	assert( R_PlayerSurfaceOverride(&outline,ayumi,"l_boots",3,0) == &outline );
	assert( R_PlayerSurfaceOverride(&outline,ayumi,"l_jet",2,0) == NULL );
	assert( R_PlayerSurfaceOverride(&body,slash,"l_jet",2,1) == &body );
	body.name = "ova/player/darkToneV2";
	assert( R_PlayerSurfaceOverride(&body,slash,"l_skater",2,1) == &glow );
	body.name = "ova/player/brightToneV2";
	assert( R_PlayerSurfaceOverride(&body,slash,"l_skatel",2,1) == &glow );
	assert( R_PlayerSurfaceOverride(&outline,slash,"l_skater",0,1) == NULL );
	assert( R_PlayerSurfaceOverride(&body,slash,"l_skatel",2,2) == NULL );
	glow.sort = SS_OPAQUE;
	assert( R_PlayerSurfaceOverride(&body,ayumi,"l_jet",2,1) == NULL );
	glow.sort = SS_BLEND0;
	glow.defaultShader = 1;
	assert( R_PlayerSurfaceOverride(&body,ayumi,"l_jet",2,1) == NULL );
	testSkin.numSurfaces = 1;
	assert( R_PlayerSurfaceOverride(&body,ayumi,"l_jet",2,1) == NULL );
	return 0;
}
