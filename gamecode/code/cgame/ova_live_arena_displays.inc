/* OPENVAMPARENA_QL_ADS: Steam BSP47 advertisement lump -> local branding. */
#include "../qcommon/ova_arena_name_key.inc"
#include "../qcommon/qfiles.h"
#define OVA_MAX_ADVERTISEMENTS 128
#define OVA_ARENA_DISPLAY_COLS 64
#define OVA_ARENA_DISPLAY_LINE (4 * OVA_ARENA_DISPLAY_COLS + 1)
#define OVA_ARENA_DISPLAY_ROWS 3
#define OVA_ARENA_DISPLAY_GLYPHS (OVA_ARENA_DISPLAY_COLS * OVA_ARENA_DISPLAY_ROWS)

typedef struct { int fileofs; int filelen; } ovaBspLump_t;
typedef struct { int ident; int version; ovaBspLump_t lumps[18]; } ovaQlBspHeader_t;
typedef struct { int cellId; vec3_t normal; vec3_t rect[4]; char model[MAX_QPATH]; } ovaQlAdvertisementRaw_t;
typedef struct {
    vec3_t normal, rect[4], center, topLeft, horizontal, vertical;
    qhandle_t shader;
    float st[4][2], width, height, radius;
    qboolean baked;
    int bakedMaterial;
} ovaAdvertisement_t;

typedef struct {
    int revision, glyphCount, replayPresentation;
    int page, pending, nextUpdate, nextPage;
    qboolean initialized;
    refEntity_t portrait;
    polyVert_t glyphs[OVA_ARENA_DISPLAY_GLYPHS * 4];
} ovaArenaDisplayCache_t;

static ovaAdvertisement_t ovaAdvertisements[OVA_MAX_ADVERTISEMENTS];
static ovaArenaDisplayCache_t ovaDisplayCache[OVA_MAX_ADVERTISEMENTS];
static int ovaNumAdvertisements;
static qhandle_t ovaArenaDisplayBackground, ovaArenaDisplayGlyphs;
static qhandle_t ovaArenaDisplayWorld;
static char ovaWorldDisplayMaterials[OVA_MAX_ADVERTISEMENTS][MAX_QPATH];
static int ovaNumWorldDisplayMaterials;
static qboolean ovaWorldDisplayEnabled;
static ovaAdvertisement_t ovaWorldCanvas;
static ovaArenaDisplayCache_t ovaWorldCache;
#include "ova_runtime119_brand_uv.inc"

/* The boards use public match state already received for the HUD and scoreboard. */
static char ovaDisplayRows[OVA_ARENA_DISPLAY_ROWS][OVA_ARENA_DISPLAY_LINE];
static int ovaDisplayRevision, ovaDisplayScoresTime, ovaDisplayTeam;
#define OVA_DISPLAY_ROUND_STATS 6
#define OVA_DISPLAY_ROUND_RESULT (OVA_DISPLAY_ROUND_STATS + OVA_ARENA_BEST_COUNT)
#define OVA_DISPLAY_TEAM_SCORES (OVA_DISPLAY_ROUND_RESULT + 1)
#define OVA_DISPLAY_FLAWLESS (OVA_DISPLAY_TEAM_SCORES + 1)
#define OVA_DISPLAY_MATCH_MVP (OVA_DISPLAY_FLAWLESS + 1)
#define OVA_DISPLAY_MATCH_STATS (OVA_DISPLAY_MATCH_MVP + 1)
#define OVA_DISPLAY_PERSONAL 100
#define OVA_DISPLAY_REPLAY 101
static int wallEnabled=1,wallRefresh=500,wallCycle,wallManual=1,wallPortrait=1,wallPages=15,wallClips=1;
static float wallHeight[3]={.235f,.265f,.255f};
static unsigned int wallInk[5]={0xff99aa,0x99bbdd,0xcccccc,0xffffff,0xdddddd};
#define OVA_DISPLAY_RED_INK wallInk[0]
#define OVA_DISPLAY_BLUE_INK wallInk[1]
static qhandle_t ovaDisplayHead, ovaDisplaySkin;
static byte ovaDisplayPortraitTone[4];

void CG_OVA_ResetArenaDisplayCycle( void ) {
    memset( ovaDisplayRows, 0, sizeof(ovaDisplayRows) );
    ++ovaDisplayRevision;
    ovaDisplayHead = ovaDisplaySkin = 0;
    memset( ovaDisplayPortraitTone, 0, sizeof(ovaDisplayPortraitTone) );
    ovaDisplayScoresTime = ovaDisplayTeam = 0;
}

static void OVA_ResetArenaDisplay( void ) {
    memset( ovaDisplayCache, 0, sizeof(ovaDisplayCache) );
    CG_OVA_ResetArenaDisplayCycle();
}

void CG_ArenaPolicy(int enabled,int refresh,int cycle,int manual,int portrait,int pages,int highlights,
                    const int *heights,const vec4_t *palette) {
    int i;
    wallEnabled=enabled;wallRefresh=refresh;wallCycle=cycle;wallManual=manual;
    wallPortrait=portrait;wallPages=pages;wallClips=highlights;
    for(i=0;i<3;i++)wallHeight[i]=heights[i]*.001f;
    for(i=0;i<5;i++)wallInk[i]=((unsigned int)(palette[i][0]*255+.5f)<<16) |
        ((unsigned int)(palette[i][1]*255+.5f)<<8) | (unsigned int)(palette[i][2]*255+.5f);
    OVA_ResetArenaDisplay();
    memset(&ovaWorldCache,0,sizeof(ovaWorldCache));
}
static void OVA_SetArenaDisplayGeometry( ovaAdvertisement_t *ad ) {
    vec3_t up, right, delta;
    float minX = 0, maxX = 0, minY = 0, maxY = 0;
    int i;
    VectorSet( up, 0, 0, 1 );
    if ( fabs(ad->normal[2]) > 0.999f ) VectorSet( up, 0, 1, 0 );
    VectorMA( up, -DotProduct(up, ad->normal), ad->normal, up );
    VectorNormalize( up );
    CrossProduct( up, ad->normal, right );
    for ( i = 1; i < 4; ++i ) {
        float x, y;
        VectorSubtract( ad->rect[i], ad->rect[0], delta );
        x = DotProduct(delta, right);
        y = DotProduct(delta, up);
        if ( x < minX ) minX = x;
        if ( x > maxX ) maxX = x;
        if ( y < minY ) minY = y;
        if ( y > maxY ) maxY = y;
    }
    VectorClear( ad->center );
    for ( i = 0; i < 4; ++i ) VectorAdd( ad->center, ad->rect[i], ad->center );
    VectorScale( ad->center, 0.25f, ad->center );
    ad->radius = 0.0f;
    for ( i = 0; i < 4; ++i ) {
        VectorSubtract( ad->rect[i], ad->center, delta );
        ad->radius = MAX(ad->radius, VectorLengthSquared(delta));
    }
    ad->radius = sqrt(ad->radius) + 4.0f;
    ad->width = maxX - minX;
    ad->height = maxY - minY;
    {
        /* Fit a centered rectangle inside the physical quad. The background
         * uses the actual four BSP corners, including on angled boards. */
        float cx = 0.0f, cy = 0.0f, scale = 1.0f;
        for ( i = 0; i < 4; ++i ) {
            cx += 0.25f * ad->st[i][0];
            cy += 0.25f * ad->st[i][1];
        }
        for ( i = 0; i < 4; ++i ) {
            int next = (i + 1) % 4;
            float dx = ad->st[next][0] - ad->st[i][0];
            float dy = ad->st[next][1] - ad->st[i][1];
            float edge = fabs(dx) + fabs(dy);
            if ( edge > 0.0001f ) {
                float distance = fabs(dx * (cy - ad->st[i][1]) - dy * (cx - ad->st[i][0]));
                scale = MIN(scale, 2.0f * distance / edge);
            }
        }
        ad->width *= scale;
        ad->height *= scale;
    }
    VectorScale( right, ad->width, ad->horizontal );
    VectorScale( up, -ad->height, ad->vertical );
    VectorMA( ad->center, -0.5f, ad->horizontal, ad->topLeft );
    VectorMA( ad->topLeft, -0.5f, ad->vertical, ad->topLeft );
}

/* Existing Race maps can reuse a start-room wall without changing the BSP. */
static void OVA_RaceStartDisplay( const vec3_t spawn, float yaw ) {
    static const float headings[] = { 180, 170, 190, 160, 200 };
    static const int halfWidths[] = { 224, 160, 112, 80, 56 };
    static const int corners[4][2] = { {-1, 1}, {-1, -1}, {1, -1}, {1, 1} };
    vec3_t eye, end, right, point, probe, center, view, laneView, surface;
    trace_t wall, edge;
    int h, w, i, offset, row, col;
    float ratio;
    qboolean checkLane;
    ovaAdvertisement_t *ad = &ovaAdvertisements[ovaNumAdvertisements];
    VectorCopy( spawn, view );
    view[2] += DEFAULT_VIEWHEIGHT;
    VectorSet( laneView, view[0] + 96 * cos(DEG2RAD(yaw)), view[1] + 96 * sin(DEG2RAD(yaw)), view[2] );
    trap_CM_BoxTrace( &edge, view, laneView, vec3_origin, vec3_origin, 0, MASK_SOLID );
    checkLane = !edge.startsolid && edge.fraction >= 1;
    VectorCopy( spawn, eye );
    eye[2] += 64;
    for ( h = 0; h < sizeof(headings) / sizeof(headings[0]); ++h ) {
        const float angle = DEG2RAD( yaw + headings[h] );
        VectorSet( end, eye[0] + 768 * cos(angle), eye[1] + 768 * sin(angle), eye[2] );
        trap_CM_BoxTrace( &wall, eye, end, vec3_origin, vec3_origin, 0, MASK_SOLID );
        if ( wall.startsolid || wall.fraction >= 1 || fabs(wall.plane.normal[2]) > .05f ) continue;
        VectorSet( right, -wall.plane.normal[1], wall.plane.normal[0], 0 );
        VectorNormalize( right );
        VectorCopy( wall.plane.normal, ad->normal );
        for ( w = 0; w < sizeof(halfWidths) / sizeof(halfWidths[0]); ++w ) {
          for ( offset = 0; offset < 15; ++offset ) {
            const int shift = (offset%5 + 1) / 2 * (offset%5 & 1 ? 48 : -48);
            VectorMA( wall.endpos, shift, right, center );
            center[2] += offset < 5 ? 0 : (offset < 10 ? 48 : 96);
            /* A post can sit between valid outer corners. Check the entire
             * rectangle from the spawn and the approach along the lane. */
            for ( col = 0; col <= 8; ++col ) {
                for ( row = 0; row <= 4; ++row ) {
                    VectorMA( center, (col - 4) * halfWidths[w] * .25f, right, point );
                    point[2] += (row - 2) * halfWidths[w] * .28f;
                    VectorMA( point, 4, ad->normal, surface );
                    VectorMA( point, -4, ad->normal, probe );
                    trap_CM_BoxTrace( &edge, surface, probe, vec3_origin, vec3_origin, 0, MASK_SOLID );
                    if ( edge.startsolid || edge.fraction >= 1 ||
                         DotProduct( edge.plane.normal, ad->normal ) < .99f ||
                         fabs(edge.plane.dist - wall.plane.dist) > .5f ) break;
                    trap_CM_BoxTrace( &edge, view, surface, vec3_origin, vec3_origin, 0, MASK_SOLID );
                    if ( edge.startsolid || edge.fraction < 1 ) break;
                    if ( checkLane ) {
                        trap_CM_BoxTrace( &edge, laneView, surface, vec3_origin, vec3_origin, 0, MASK_SOLID );
                        if ( edge.startsolid || edge.fraction < 1 ) break;
                    }
                }
                if ( row <= 4 ) break;
            }
            if ( col <= 8 ) continue;
            for ( i = 0; i < 4; ++i ) {
                VectorMA( center, corners[i][0] * halfWidths[w], right, point );
                point[2] += corners[i][1] * halfWidths[w] * .56f;
                VectorMA( point, 4, ad->normal, ad->rect[i] );
            }
            if ( !OVA_AdvertisementUV( ad, &ratio ) ) continue;
            OVA_SetArenaDisplayGeometry( ad );
            ++ovaNumAdvertisements;
            return;
          }
        }
    }
}

static void OVA_LoadArenaDisplayEntities( void ) {
    char token[MAX_TOKEN_CHARS], key[MAX_TOKEN_CHARS], classname[MAX_QPATH];
    char geometry[256], *values;
    int index;
    vec3_t spawn;
    float yaw = 0;
    qboolean foundStart = qfalse, explicitStart = qfalse;
    float coordinates[15], ratio;
    const int coordinateCount = sizeof(coordinates) / sizeof(coordinates[0]);
    while ( ovaNumAdvertisements < OVA_MAX_ADVERTISEMENTS && trap_GetEntityToken(token, sizeof(token)) ) {
        ovaAdvertisement_t *ad = &ovaAdvertisements[ovaNumAdvertisements];
        vec3_t origin;
        float angle = 0;
        qboolean hasOrigin = qfalse;
        if ( strcmp(token, "{") ) break;
        classname[0] = geometry[0] = '\0';
        while ( trap_GetEntityToken(key, sizeof(key)) && strcmp(key, "}") ) {
            if ( !trap_GetEntityToken(token, sizeof(token)) || !strcmp(token, "}") ) return;
            if ( cgs.gametype == GT_RACE && !explicitStart ) {
                if ( !strcmp(key, "origin") ) {
                    char *part = token;
                    int axis;
                    for ( axis = 0; axis < 3; ++axis ) {
                        const char *component = COM_Parse( &part );
                        if ( !*component ) break;
                        origin[axis] = atof( component );
                    }
                    hasOrigin = axis == 3;
                } else if ( !strcmp(key, "angle") ) angle = atof(token);
            }
            if ( !strcmp(key, "classname") ) Q_strncpyz( classname, token, sizeof(classname) );
            if ( !strcmp(key, "ova_display_geometry") && strlen(token) < sizeof(geometry) )
                Q_strncpyz( geometry, token, sizeof(geometry) );
        }
        if ( hasOrigin && !explicitStart && ( !strcmp(classname, "info_player_start") ||
            ( !foundStart && !strcmp(classname, "info_player_deathmatch") ) ) ) {
            VectorCopy( origin, spawn );
            yaw = angle;
            foundStart = qtrue;
            explicitStart = !strcmp(classname, "info_player_start");
        }
        if ( cgs.gametype==GT_RACE || strcmp(classname, "info_notnull") || !geometry[0] ) continue;
        values = geometry;
        for ( index = 0; index < coordinateCount; ++index ) {
            char *value = COM_Parse( &values );
            if ( !*value ) break;
            coordinates[index] = atof(value);
        }
        if ( index != coordinateCount || *COM_Parse(&values) ) continue;
        VectorCopy( coordinates, ad->normal );
        memcpy( ad->rect, coordinates + 3, sizeof(ad->rect) );
        if ( !OVA_AdvertisementUV(ad, &ratio) ) continue;
        OVA_SetArenaDisplayGeometry( ad );
        ad->shader = trap_R_RegisterShader(ratio < 1.45f ? "openvamparena/advert_1x1" :
                                           ratio < 3.0f ? "openvamparena/advert_2x1" :
                                                          "openvamparena/advert_4x1");
        ++ovaNumAdvertisements;
    }
    if ( cgs.gametype == GT_RACE && !ovaNumAdvertisements && foundStart ) OVA_RaceStartDisplay( spawn, yaw );
}

static qboolean OVA_ArenaBrightHead( int player, const clientInfo_t *client ) {
    char selection[MAX_QPATH];
    const char *skin;
    if ( client->ovaPlayerStyle != 1 ) return qfalse;
    if ( !Q_stricmp(client->headSkinName, "bright") ) return qtrue;
    if ( player != cg.clientNum ) return qfalse;
    /* The server can publish only the QL model name. The local head choice
     * still carries the Brightskin suffix and provides its colour setting. */
    trap_Cvar_VariableStringBuffer( CG_IsTeamGametype() ? "team_headmodel" : "headmodel",
                                   selection, sizeof(selection) );
    skin = strrchr( selection, '/' );
    return skin && !Q_stricmp(skin + 1, "bright");
}


/* One physical impact, one local panel. Snap-to-integer event positions and
 * recessed BSP backing brushes need a little depth tolerance. */
static qboolean BoardInputAllowed(int owner) {
    return wallEnabled && wallManual && cg_ovaArenaDisplays.integer && ovaNumAdvertisements && cg.snap && !cg.demoPlayback && !cg.replayPlayback &&
        owner == cg.clientNum && cg.snap->ps.clientNum == owner &&
        cg.snap->ps.pm_type != PM_SPECTATOR;
}

void CG_ArenaBoardHit(int owner, const vec3_t point, qboolean hitscan) {
    vec3_t start, ray;
    int i, found = -1;
    float closest = 6.0f;
    if (!BoardInputAllowed(owner)) return;
    VectorCopy(cg.predictedPlayerState.origin, start);
    start[2] += cg.predictedPlayerState.viewheight;
    VectorSubtract(point, start, ray);
    for (i = 0; i < ovaNumAdvertisements; ++i) {
        const ovaAdvertisement_t *ad = &ovaAdvertisements[i];
        vec3_t delta, eye;
        float gap;
        VectorSubtract(start, ad->center, eye);
        if (DotProduct(eye, ad->normal) <= 0 || ad->width < 1 || ad->height < 1) continue;
        if (hitscan) {
            /* Signs may be non-solid. Clip to the first panel along the
             * actual shot segment, never beyond an intervening wall. */
            float facing = -DotProduct(ray, ad->normal);
            if (facing < .001f) continue;
            gap = DotProduct(eye, ad->normal) / facing;
            /* Brush epsilon and two event snaps can stop a hit two units short. */
            if (gap >= closest || gap > 1.0f + 2.125f/facing) continue;
            VectorMA(eye, gap, ray, delta);
        } else {
            VectorSubtract(point, ad->center, delta);
            gap = fabs(DotProduct(delta, ad->normal));
            if (gap >= closest) continue;
        }
        if (fabs(DotProduct(delta, ad->horizontal)) > .5f * ad->width * ad->width ||
            fabs(DotProduct(delta, ad->vertical)) > .5f * ad->height * ad->height) continue;
        closest = gap;
        found = i;
    }
    if (cg_debugEvents.integer > 1)
        CG_Printf("Panel impact %d at %.0f %.0f %.0f\n", found, point[0], point[1], point[2]);
    if (found >= 0) ++ovaDisplayCache[found].pending;
}

/* A shotgun blast counts once. LG wall events have no reliable shooter on
 * every protocol. Trace the local shot centre with normal collision rules. */
void CG_ArenaBoardFire(const entityState_t *es) {
    const playerState_t *ps = &cg.predictedPlayerState;
    vec3_t start, forward, end;
    trace_t trace;
    if ((es->weapon != WP_SHOTGUN && es->weapon != WP_LIGHTNING) ||
        !BoardInputAllowed(es->number)) return;
    VectorCopy(ps->origin, start);
    start[2] += ps->viewheight;
    AngleVectors(ps->viewangles, forward, NULL, NULL);
    VectorMA(start, es->weapon == WP_LIGHTNING ? LIGHTNING_RANGE : 8192, forward, end);
    CG_Trace(&trace, start, NULL, NULL, end, cg.clientNum, MASK_SHOT);
    CG_ArenaBoardHit(es->number, trace.endpos, qtrue);
}

static void OVA_UpdateArenaDisplay( ovaArenaDisplayCache_t *cache ) {
    static const char *const roundLabels[OVA_ARENA_HIGHLIGHTS] = {
        "ROUND BEST LG", "ROUND BEST RAIL", "ROUND MOST VAMP HEAL",
        "ROUND BEST MG", "ROUND BEST PLASMA", "ROUND BEST SHOTGUN"
    };
    static const char *const matchLabels[] = {"LG", "RAIL", "MG", "PLASMA", "SHOTGUN"};
    static const char *const bestLabels[OVA_ARENA_BEST_COUNT] = {
        "MATCH BEST LG", "MATCH BEST RAIL", "", "MATCH BEST MG", "MATCH BEST PLASMA",
        "MATCH BEST SHOTGUN", "BEST ROUND DAMAGE", "ROUND MULTI-FRAG"
    };
    static const int matchWeapons[] = {WP_LIGHTNING, WP_RAILGUN, WP_MACHINEGUN, WP_PLASMAGUN, WP_SHOTGUN};
    static const int matchHighlight[] = {OVA_ARENA_LG, OVA_ARENA_RAIL, OVA_ARENA_MG, OVA_ARENA_PLASMA, OVA_ARENA_SHOTGUN};
    const int matchWeaponCount = sizeof(matchWeapons) / sizeof(matchWeapons[0]);
    const int minimum[OVA_ARENA_HIGHLIGHTS] = OVA_ARENA_MINIMUM_SHOTS;
    const int featured[OVA_ARENA_HIGHLIGHTS] = OVA_ARENA_FEATURED_ACCURACY;
    char rows[OVA_ARENA_DISPLAY_ROWS][OVA_ARENA_DISPLAY_LINE];
    int seconds, phase, red, blue, roundSeconds, weapon, shots, hits, index;
    const score_t *playerScores[MAX_CLIENTS];
    int playerCount = 0, playerPage = 0, scorePages = 0;
    int player = -1, mvpSide, portraitKey = 0, portraitTeam = TEAM_FREE;
    qboolean flawless;
    int pages[MAX_CLIENTS + OVA_ARENA_BEST_COUNT + 12];
    int pageCount = 0;
    unsigned int matchAccuracyPages = 0;
    const qboolean teamGame = CG_IsTeamGametype();
    const char *portraitName = NULL;
    qhandle_t head = 0, skin = 0;
    byte portraitTone[4] = {255, 255, 255, 0};
    qboolean damage, toneChanged;
    const score_t *leader, *fragLeader = NULL, *damageLeader = NULL;
    char support[8];
    qboolean available;
    if ( cg.replayPlayback ) CG_ReplayScoreboard();
    memset( rows, 0, sizeof(rows) );
    seconds = (cg.time - cgs.levelStartTime - cgs.timeoutOvertime) / 1000;
    if ( seconds < 0 ) seconds = 0;
    mvpSide = cgs.ovaMvpTeamNames[0][0] ? 0 : 1;
    flawless = cgs.ovaFlawlessEnd > cg.time &&
        (cgs.ovaFlawlessTeam == TEAM_RED || cgs.ovaFlawlessTeam == TEAM_BLUE);
    pages[pageCount++] = 0;
    if ( teamGame && !cg.intermissionStarted ) {
        for ( index = 0; index < cg.numScores && index < MAX_CLIENTS; ++index ) {
            const score_t *score = &cg.scores[index];
            if ( score->client < 0 || score->client >= cgs.maxclients ||
                 score->client >= MAX_CLIENTS || score->team == TEAM_SPECTATOR ||
                 !cgs.clientinfo[score->client].infoValid ) continue;
            playerScores[playerCount++] = score;
            // Rank only displayable players. Strict comparison keeps the first tie.
            if ( score->kills > 0 && (!fragLeader || score->kills > fragLeader->kills) )
                fragLeader = score;
            if ( score->dmgGiven > 0 && (!damageLeader || score->dmgGiven > damageLeader->dmgGiven) )
                damageLeader = score;
        }
        scorePages = (playerCount + OVA_ARENA_DISPLAY_ROWS - 2) / (OVA_ARENA_DISPLAY_ROWS - 1);
        if ( playerCount ) pages[pageCount++] = OVA_DISPLAY_TEAM_SCORES;
        for ( index = 0; index < scorePages; ++index )
            pages[pageCount++] = -1 - index;
        if ( fragLeader ) pages[pageCount++] = 2;
        if ( damageLeader ) pages[pageCount++] = 3;
        if ( cgs.gametype == GT_ELIMINATION && cgs.roundStartTime > 0 && cgs.roundtime > 0 )
            pages[pageCount++] = 4;
        if ( cgs.ovaMvpRound > 0 ) {
            pages[pageCount++] = OVA_DISPLAY_ROUND_RESULT;
            if ( cgs.ovaMvpCount && cgs.ovaMvpTeamNames[mvpSide][0] ) pages[pageCount++] = 1;
        }
        for ( index = 0; index < OVA_ARENA_BEST_COUNT; ++index ) {
            if ( cgs.ovaArenaBest[index].round ||
                 (index < OVA_ARENA_HIGHLIGHTS && cgs.ovaArenaRound > 0 && cgs.ovaArenaRoundAmount[index] > 0 &&
                  (index == OVA_ARENA_HEAL ||
                   (double)cgs.ovaArenaRoundAmount[index] * 100 >=
                   (double)cgs.ovaArenaRoundAttempts[index] * featured[index])) )
                pages[pageCount++] = OVA_DISPLAY_ROUND_STATS + index;
        }
    } else if ( cgs.gametype == GT_RACE && cg.ovaRaceTopCount > 0 && cg.ovaRaceTopTime[0] > 0 ) {
        pages[pageCount++] = 2;
        if ( cg.ovaRaceTopCount > 1 && cg.ovaRaceTopTime[1] > 0 ) pages[pageCount++] = 1;
    } else if ( teamGame && cg.intermissionStarted && cgs.ovaMatchMvpStart > 0 &&
                cgs.ovaMatchMvpName[0] ) {
        pages[pageCount++] = OVA_DISPLAY_MATCH_MVP;
        for ( index = 0; cgs.ovaMatchMvpStart == cgs.ovaMatchMvpWeaponsEpoch && index < matchWeaponCount; ++index ) {
            weapon = matchWeapons[index];
            shots = cgs.ovaMatchMvpWeapons[weapon][1];
            hits = cgs.ovaMatchMvpWeapons[weapon][2];
            if ( shots >= minimum[matchHighlight[index]] &&
                 (double)hits * 100 >= (double)shots * featured[matchHighlight[index]] ) {
                matchAccuracyPages |= 1U << index;
                pages[pageCount++] = OVA_DISPLAY_MATCH_STATS + index;
            }
        }
    }
    if ( flawless ) pages[pageCount++] = OVA_DISPLAY_FLAWLESS;
    /* Stable category bits, independent of player count or missing awards. */
    if(wallPages!=15){
        int k=1;
        for(index=1;index<pageCount;index++){
            int page=pages[index];
            int flag=page<0 || page==OVA_DISPLAY_TEAM_SCORES?1:page>=OVA_DISPLAY_ROUND_STATS || page==1?4:2;
            if(wallPages&flag)pages[k++]=page;
        }
        pageCount=k;
    }
    if(wallPages&8)pages[pageCount++] = OVA_DISPLAY_PERSONAL;
    support[0]=0;
    if(wallClips && cg_ovaArenaHighlights.integer && !cg.replayPlayback)
        trap_Cvar_VariableStringBuffer( "cl_ovaArenaReplaySupported", support, sizeof(support) );
    if ( support[0] && atoi(support) ) {
        pages[pageCount++] = OVA_DISPLAY_REPLAY;
        if ( !cache->initialized ) cache->page = OVA_DISPLAY_REPLAY;
    }
    if(wallCycle){
        if(cache->initialized && cg.time>=cache->nextPage && !cache->pending)cache->pending=1;
        if(!cache->initialized || cache->pending || cg.time<cache->nextPage-wallCycle)
            cache->nextPage=cg.time+wallCycle;
    }
    cache->initialized = qtrue;
    /* Keep a stable channel id even if results expire or new ones arrive. */
    for ( index = 0; index < pageCount && pages[index] != cache->page; ++index ) {}
    available = index < pageCount;
    if ( cache->pending ) {
        cache->page = pages[((available ? index : -1) + cache->pending) % pageCount];
        cache->pending = 0;
        available = qtrue;
    }
    phase = available && cache->page < OVA_DISPLAY_PERSONAL ? cache->page : 0;
    if ( phase < 0 ) {
        playerPage = -1 - phase;
        phase = 5;
    }
    damage = phase == 3;
    red = cgs.scores1;
    blue = cgs.scores2;
    if ( teamGame ) {
        Q_strncpyz( rows[0], cg.intermissionStarted ? "MATCH RESULT" : "LIVE ARENA", sizeof(rows[0]) );
        Com_sprintf( rows[1], sizeof(rows[1]), "^#%06xRED %d  ^#ecf4fb-  ^#%06x%d BLUE",
                     OVA_DISPLAY_RED_INK, red, OVA_DISPLAY_BLUE_INK, blue );
        if ( cg.intermissionStarted ) {
            int page = phase - OVA_DISPLAY_MATCH_STATS;
            if ( phase == OVA_DISPLAY_MATCH_MVP && cgs.ovaMatchMvpStart > 0 && cgs.ovaMatchMvpName[0] ) {
                player = cgs.ovaMatchMvpClient;
                portraitName = cgs.ovaMatchMvpName;
                Q_strncpyz( rows[0], "MATCH MVP", sizeof(rows[0]) );
                Q_strncpyz( rows[1], portraitName, sizeof(rows[1]) );
                Com_sprintf( rows[2], sizeof(rows[2]), "DAMAGE %d", cgs.ovaMatchMvpValues[1] );
            } else if ( page >= 0 && page < matchWeaponCount && (matchAccuracyPages & (1U << page)) ) {
                weapon = matchWeapons[page];
                shots = cgs.ovaMatchMvpWeapons[weapon][1];
                hits = cgs.ovaMatchMvpWeapons[weapon][2];
                player = cgs.ovaMatchMvpClient;
                portraitName = cgs.ovaMatchMvpName;
                Q_strncpyz( rows[0], "MATCH MVP ACCURACY", sizeof(rows[0]) );
                Com_sprintf( rows[1], sizeof(rows[1]), "%s", cgs.ovaMatchMvpName );
                Com_sprintf( rows[2], sizeof(rows[2]), "%s %d%%  (%d/%d)",
                             matchLabels[page], (int)(100.0f * hits / shots), hits, shots );
            } else {
                Q_strncpyz( rows[2], red == blue ? "DRAW" : red > blue ? "RED WINS" : "BLUE WINS", sizeof(rows[2]) );
            }
        } else if ( phase == OVA_DISPLAY_FLAWLESS ) {
            Q_strncpyz( rows[0], "FLAWLESS ROUND", sizeof(rows[0]) );
            Q_strncpyz( rows[2], cgs.ovaFlawlessTeam == TEAM_RED ? "RED WINS" : "BLUE WINS", sizeof(rows[2]) );
        } else if ( phase == 1 && cgs.ovaMvpRound > 0 && cgs.ovaMvpCount && cgs.ovaMvpTeamNames[mvpSide][0] ) {
            player = cgs.ovaMvpClients[mvpSide];
            portraitName = cgs.ovaMvpTeamNames[mvpSide];
            Q_strncpyz( rows[0], "LAST ROUND MVP", sizeof(rows[0]) );
            Com_sprintf( rows[1], sizeof(rows[1]), "%s", portraitName );
            Com_sprintf( rows[2], sizeof(rows[2]), "DAMAGE %d", cgs.ovaMvpTeamValues[mvpSide][1] );
        } else if ( phase >= OVA_DISPLAY_ROUND_STATS && phase < OVA_DISPLAY_ROUND_RESULT &&
                    cgs.ovaArenaBest[phase - OVA_DISPLAY_ROUND_STATS].round ) {
            int kind = phase - OVA_DISPLAY_ROUND_STATS;
            const ovaArenaBest_t *record = &cgs.ovaArenaBest[kind];
            player = record->client;
            portraitKey = record->nameKey;
            portraitName = record->name;
            Q_strncpyz( rows[0], bestLabels[kind], sizeof(rows[0]) );
            Q_strncpyz( rows[1], portraitName, sizeof(rows[1]) );
            if ( record->attempts )
                Com_sprintf( rows[2], sizeof(rows[2]), "%d%% (%d/%d)  R%d",
                             (int)(100.0f * record->amount / record->attempts), record->amount, record->attempts, record->round );
            else
                Com_sprintf( rows[2], sizeof(rows[2]), "%d %s  ROUND %d", record->amount,
                             kind == OVA_ARENA_DAMAGE ? "DAMAGE" : "FRAGS", record->round );
        } else if ( phase >= OVA_DISPLAY_ROUND_STATS && phase < OVA_DISPLAY_ROUND_STATS + OVA_ARENA_HIGHLIGHTS &&
                    cgs.ovaArenaRound > 0 && cgs.ovaArenaRoundAmount[phase - OVA_DISPLAY_ROUND_STATS] > 0 ) {
            int highlight = phase - OVA_DISPLAY_ROUND_STATS;
            int amount = cgs.ovaArenaRoundAmount[highlight];
            int attempts = cgs.ovaArenaRoundAttempts[highlight];
            player = cgs.ovaArenaRoundClient[highlight];
            portraitName = cgs.ovaArenaRoundName[highlight];
            portraitKey = cgs.ovaArenaRoundNameKey[highlight];
            Q_strncpyz( rows[0], roundLabels[highlight], sizeof(rows[0]) );
            Com_sprintf( rows[1], sizeof(rows[1]), "%s", portraitName );
            if ( attempts )
                Com_sprintf( rows[2], sizeof(rows[2]), "%d%% (%d/%d)", (int)(100.0f * amount / attempts), amount, attempts );
            else
                Com_sprintf( rows[2], sizeof(rows[2]), "%d HP", amount );
        } else if ( (phase == 2 || phase == 3) && (leader = (damage ? damageLeader : fragLeader)) != NULL ) {
            player = leader->client;
            Q_strncpyz( rows[0], damage ? "DAMAGE LEADER" : "KILL LEADER", sizeof(rows[0]) );
            Com_sprintf( rows[2], sizeof(rows[2]), "%d  %s", damage ? leader->dmgGiven : leader->kills,
                         cgs.clientinfo[leader->client].ovaPlainName );
        } else if ( phase == 5 && playerCount > 0 ) {
            int row;
            Com_sprintf( rows[0], sizeof(rows[0]), "PLAYER SCORES %d/%d", playerPage + 1, scorePages );
            index = playerPage * (OVA_ARENA_DISPLAY_ROWS - 1);
            for ( row = 1; row < OVA_ARENA_DISPLAY_ROWS && index < playerCount; ++row, ++index ) {
                const score_t *score = playerScores[index];
                const char *side = score->team == TEAM_RED ? "R" : score->team == TEAM_BLUE ? "B" : "";
                char name[4 * 16 + 1];
                OVA_TextClip( name, sizeof(name), cgs.clientinfo[score->client].ovaPlainName, 16, qtrue );
                Com_sprintf( rows[row], sizeof(rows[row]), "%s %d  %s", side, score->score, name );
            }
        } else if ( phase == 4 && cgs.gametype == GT_ELIMINATION && cgs.roundStartTime > 0 && cgs.roundtime > 0 ) {
            roundSeconds = cg.time < cgs.roundStartTime ? (cgs.roundStartTime - cg.time + 999) / 1000 :
                (cgs.roundtime * 1000 - (cg.time - cgs.roundStartTime) + 999) / 1000;
            if ( roundSeconds < 0 ) roundSeconds = 0;
            Com_sprintf( rows[2], sizeof(rows[2]), "%s %d:%02d",
                         cg.time < cgs.roundStartTime ? "NEXT ROUND" : "ROUND TIME", roundSeconds / 60, roundSeconds % 60 );
        } else if ( phase == OVA_DISPLAY_ROUND_RESULT && cgs.ovaMvpRound > 0 ) {
            Q_strncpyz( rows[0], "LAST ROUND RESULT", sizeof(rows[0]) );
            Q_strncpyz( rows[2], cgs.ovaMvpWinner == TEAM_RED ? "RED WINS" :
                        cgs.ovaMvpWinner == TEAM_BLUE ? "BLUE WINS" : "DRAW", sizeof(rows[2]) );
        } else if ( phase == OVA_DISPLAY_TEAM_SCORES && cg.numScores > 0 ) {
            int players[2] = {0, 0}, kills[2] = {0, 0};
            for ( index = 0; index < playerCount; ++index ) {
                const score_t *score = playerScores[index];
                if ( score->team == TEAM_RED || score->team == TEAM_BLUE ) {
                    int side = score->team - TEAM_RED;
                    ++players[side];
                    kills[side] += (int)Com_Clamp(0, 1000000, score->kills);
                }
            }
            Q_strncpyz( rows[0], "TEAM SCOREBOARD", sizeof(rows[0]) );
            if ( cg.replayPlayback ) {
                Com_sprintf( rows[1], sizeof(rows[1]), "RED %d  %d PLAYER%s", red, players[0], players[0] == 1 ? "" : "S" );
                Com_sprintf( rows[2], sizeof(rows[2]), "BLUE %d  %d PLAYER%s", blue, players[1], players[1] == 1 ? "" : "S" );
            } else {
                Com_sprintf( rows[1], sizeof(rows[1]), "RED %d  %d PLAYER%s  %d K", red, players[0], players[0] == 1 ? "" : "S", kills[0] );
                Com_sprintf( rows[2], sizeof(rows[2]), "BLUE %d  %d PLAYER%s  %d K", blue, players[1], players[1] == 1 ? "" : "S", kills[1] );
            }
        } else {
            Com_sprintf( rows[2], sizeof(rows[2]), "MATCH TIME %d:%02d", seconds / 60, seconds % 60 );
        }
    } else if ( phase && cgs.gametype == GT_RACE && cg.ovaRaceTopCount > 0 && cg.ovaRaceTopTime[0] > 0 ) {
        int best = cg.ovaRaceTopTime[0];
        if ( (phase & 1) && cg.ovaRaceTopCount > 1 && cg.ovaRaceTopTime[1] > 0 ) {
            Q_strncpyz( rows[0], "COURSE BEST TIMES", sizeof(rows[0]) );
            for ( index = 0; index < 2; ++index ) {
                char name[4 * 15 + 1];
                int time = cg.ovaRaceTopTime[index];
                OVA_TextClip(name, sizeof(name), cg.ovaRaceTopNames[index], 15, qtrue);
                Com_sprintf( rows[index+1], sizeof(rows[index+1]), "%d %s %d:%02d.%03d",
                             index + 1, name, time / 60000, (time / 1000) % 60, time % 1000 );
            }
        } else {
            Q_strncpyz( rows[0], "COURSE RECORD", sizeof(rows[0]) );
            Q_strncpyz( rows[1], cg.ovaRaceTopNames[0], sizeof(rows[1]) );
            Com_sprintf( rows[2], sizeof(rows[2]), "%d:%02d.%03d", best / 60000, (best / 1000) % 60, best % 1000 );
        }
    } else {
        Q_strncpyz( rows[0], cgs.gametype == GT_RACE ? "OVA RACE" : "LIVE ARENA", sizeof(rows[0]) );
        Com_sprintf( rows[1], sizeof(rows[1]), "MATCH TIME %d:%02d", seconds / 60, seconds % 60 );
    }
    if ( !available ) {
        Q_strncpyz( rows[0], "AWAITING RESULTS", sizeof(rows[0]) );
        Q_strncpyz( rows[1], wallManual?"SHOOT TO CHANGE PAGE":"", sizeof(rows[1]) );
        rows[2][0] = 0;
    } else if ( cache->page == OVA_DISPLAY_PERSONAL ) {
        Q_strncpyz( rows[0], "YOUR SCORE", sizeof(rows[0]) );
        Com_sprintf( rows[1], sizeof(rows[1]), "%d POINTS", cg.snap->ps.persistant[PERS_SCORE] );
        Com_sprintf( rows[2], sizeof(rows[2]), "TIME %d:%02d", seconds / 60, seconds % 60 );
    } else if ( cache->page == OVA_DISPLAY_REPLAY ) {
        Q_strncpyz( rows[0], "LIVE  /  HIGHLIGHTS", sizeof(rows[0]) );
    }
    if ( wallPortrait && player >= 0 && player < MAX_CLIENTS ) {
        clientInfo_t *client = &cgs.clientinfo[player];
        if ( client->infoValid && client->ovaArenaPortraitSkin ) {
            qboolean match = portraitKey ? portraitKey == OVA_ArenaNameKey(client->ovaPlainName) :
                !portraitName || !strcmp(portraitName, client->ovaPlainName);
            if ( match ) {
                head = client->ovaPortraitModel;
                skin = client->ovaArenaPortraitSkin;
                portraitTeam = client->team;
                if ( OVA_ArenaBrightHead(player, client) ) {
                    CG_PlayerGetColors( client, qfalse, MCIDX_HEAD, portraitTone );
                    portraitTone[3] = 1;
                }
                if ( cg_debugEvents.integer && (head != ovaDisplayHead || skin != ovaDisplaySkin) )
                    CG_Printf("OVA arena portrait: client=%d model=%d defaultSkin=%d combatSkin=%d visualMode=%d\n",
                              player, head, skin, client->headSkin, client->ovaPlayerStyle);
            }
        }
    }
    for ( index = 0; index < OVA_ARENA_DISPLAY_ROWS; ++index )
        if ( strcmp(rows[index], ovaDisplayRows[index]) ) break;
    toneChanged = portraitTone[0] != ovaDisplayPortraitTone[0] || portraitTone[1] != ovaDisplayPortraitTone[1] ||
                  portraitTone[2] != ovaDisplayPortraitTone[2] || portraitTone[3] != ovaDisplayPortraitTone[3];
    if ( index < OVA_ARENA_DISPLAY_ROWS || head != ovaDisplayHead || skin != ovaDisplaySkin ||
         portraitTeam != ovaDisplayTeam || toneChanged ) {
        memcpy( ovaDisplayRows, rows, sizeof(rows) );
        ovaDisplayHead = head;
        ovaDisplaySkin = skin;
        ovaDisplayTeam = portraitTeam;
        memcpy( ovaDisplayPortraitTone, portraitTone, sizeof(ovaDisplayPortraitTone) );
        ++ovaDisplayRevision;
    }
}

static void OVA_ArenaDisplayVertex( const ovaAdvertisement_t *ad, polyVert_t *vertex,
                                   float x, float y, float depth, float s, float t, unsigned int rgb ) {
    VectorMA( ad->topLeft, x, ad->horizontal, vertex->xyz );
    VectorMA( vertex->xyz, y, ad->vertical, vertex->xyz );
    VectorMA( vertex->xyz, depth, ad->normal, vertex->xyz );
    vertex->st[0] = s;
    vertex->st[1] = t;
    vertex->modulate[0] = (rgb >> 16) & 255;
    vertex->modulate[1] = (rgb >> 8) & 255;
    vertex->modulate[2] = rgb & 255;
    vertex->modulate[3] = 255;
}

static void OVA_BuildArenaPortrait( const ovaAdvertisement_t *ad, refEntity_t *portrait ) {
    vec3_t mins, maxs, size, center;
    float scale;
    int i;
    memset( portrait, 0, sizeof(*portrait) );
    if ( !ovaDisplayHead || ad->width < ad->height * 1.45f ) return;
    trap_R_ModelBounds( ovaDisplayHead, mins, maxs );
    VectorSubtract( maxs, mins, size );
    for ( i = 0; i < 3; ++i )
        if ( !(size[i] > 0.01f && size[i] < 1024.0f) ) return;
    scale = MIN(ad->width * 0.25f / size[1], ad->height * 0.76f / size[2]);
    VectorScale( ad->normal, 3.0f / size[0], portrait->axis[0] );
    VectorScale( ad->horizontal, scale / ad->width, portrait->axis[1] );
    VectorScale( ad->vertical, -scale / ad->height, portrait->axis[2] );
    VectorMA( ad->topLeft, 0.16f, ad->horizontal, portrait->origin );
    VectorMA( portrait->origin, 0.52f, ad->vertical, portrait->origin );
    VectorMA( portrait->origin, 2.5f, ad->normal, portrait->origin );
    VectorCopy( portrait->origin, portrait->lightingOrigin );
    VectorAdd( mins, maxs, center );
    for ( i = 0; i < 3; ++i )
        VectorMA( portrait->origin, -0.5f * center[i], portrait->axis[i], portrait->origin );
    VectorCopy( portrait->origin, portrait->oldorigin );
    portrait->reType = RT_MODEL;
    portrait->renderfx = RF_NOSHADOW | RF_MINLIGHT | RF_LIGHTING_ORIGIN | RF_OVA_ARENA_PORTRAIT;
    portrait->nonNormalizedAxes = qtrue;
    portrait->hModel = ovaDisplayHead;
    portrait->customSkin = ovaDisplaySkin;
    portrait->skinNum = ovaDisplayPortraitTone[3];
    memcpy( portrait->shaderRGBA, ovaDisplayPortraitTone, 3 );
    portrait->shaderRGBA[3] = 255;
}

static void OVA_BuildArenaDisplay( const ovaAdvertisement_t *ad, ovaArenaDisplayCache_t *cache ) {
    const unsigned int *rowInk=wallInk+2;
    int row, column;
    float margin;
    OVA_BuildArenaPortrait( ad, &cache->portrait );
    margin = cache->portrait.hModel ? 0.32f : 0.0f;
    cache->glyphCount = 0;
    cache->revision = ovaDisplayRevision;
    for ( row = 0; row < OVA_ARENA_DISPLAY_ROWS; ++row ) {
        const char *line = ovaDisplayRows[row];
        ovaTextCursor_t cursor;
        ovaTextGlyph_t glyph;
        const float maxWidth = 0.9f - margin;
        float cellHeight = wallHeight[row];
        float advanceScale = ad->height / ad->width * cellHeight;
        float lineAdvance = 0.0f, pen, rowWidth;
        int count;
        OVA_TextBegin( &cursor, line, OVA_TEXT_STATIC );
        for ( count = 0; count < OVA_ARENA_DISPLAY_COLS && OVA_TextNext(&cursor, &glyph); ++count )
            lineAdvance += CG_ArenaDisplayAdvance( glyph.scalar );
        if ( lineAdvance <= 0.0f ) continue;
        rowWidth = lineAdvance * advanceScale;
        if ( rowWidth > maxWidth ) {
            cellHeight *= maxWidth / rowWidth;
            advanceScale *= maxWidth / rowWidth;
            rowWidth = maxWidth;
        }
        pen = (1.0f + margin - rowWidth) * 0.5f;
        OVA_TextBegin( &cursor, line, OVA_TEXT_STATIC );
        for ( column = 0; column < count && OVA_TextNext(&cursor, &glyph); ++column ) {
            float x = pen, y = (row + 0.5f) / OVA_ARENA_DISPLAY_ROWS - cellHeight * 0.5f;
            unsigned int ink = rowInk[row];
            float w = CG_ArenaDisplayAdvance( glyph.scalar ) * advanceScale, h = cellHeight;
            vec4_t uv;
            polyVert_t *vertices;
            pen += w;
            x *= ad->width/ad->height; w *= ad->width/ad->height;
            if ( !CG_ArenaDisplayGlyph(glyph.scalar, &x, &y, &w, &h, uv) ) continue;
            x *= ad->height/ad->width; w *= ad->height/ad->width;
            if ( row == 0 && ovaDisplayTeam == TEAM_RED ) ink = OVA_DISPLAY_RED_INK;
            if ( row == 0 && ovaDisplayTeam == TEAM_BLUE ) ink = OVA_DISPLAY_BLUE_INK;
            if ( row == 1 && (glyph.face == OVA_DISPLAY_RED_INK || glyph.face == OVA_DISPLAY_BLUE_INK) ) ink = glyph.face;
            vertices = &cache->glyphs[4 * cache->glyphCount++];
            OVA_ArenaDisplayVertex( ad, vertices, x, y, 0.75f, uv[0], uv[1], ink );
            OVA_ArenaDisplayVertex( ad, vertices+1, x, y+h, 0.75f, uv[0], uv[3], ink );
            OVA_ArenaDisplayVertex( ad, vertices+2, x+w, y+h, 0.75f, uv[2], uv[3], ink );
            OVA_ArenaDisplayVertex( ad, vertices+3, x+w, y, 0.75f, uv[2], uv[1], ink );
        }
    }
}

static void OVA_RegisterArenaDisplayShaders( void ) {
    if ( !ovaNumAdvertisements && !ovaArenaDisplayWorld ) return;
    ovaArenaDisplayBackground = trap_R_RegisterShader("openvamparena/arena_display_background");
    ovaArenaDisplayGlyphs = trap_R_RegisterShader("openvamparena/arena_display_glyphs");
}

/* Stock and repacked QL maps can bake their adverts into either BSP version.
 * Match only known advert materials, not frames, team markings or logos. */
static qboolean OVA_IsBakedAdvert( const char *name ) {
    static const char *const variants[] = {
        "1x1", "2x1", "4x1", "ad1x1", "ad2x1", "ad4x1", "ad3_wide_2x1_full",
        "1x1_sfx", "2x1_sfx", "1x1_trans_sfx", "2x1_trans_sfx",
        "1x1_flat", "2x1_flat", "1x1_flat_nonsolid", "2x1_flat_nonsolid",
        "2x1_nolightmap", "2x1_sfx_secret", "xp1", "xp2"
    };
    int i;
    if ( !Q_stricmpn(name, "textures/ad_content/", sizeof("textures/ad_content/")-1) )
        name += sizeof("textures/ad_content/")-1;
    else if ( !Q_stricmpn(name, "textures/oxothuk_ad/", sizeof("textures/oxothuk_ad/")-1) )
        name += sizeof("textures/oxothuk_ad/")-1;
    else return qfalse;
    for ( i = 0; i < (int)(sizeof(variants) / sizeof(variants[0])); ++i )
        if ( !Q_stricmp(name, variants[i]) ) return qtrue;
    return qfalse;
}

typedef struct {
    int firstVert, numVerts, shader;
} ovaBakedAdvert_t;

static int QDECL OVA_CompareBakedAdverts( const void *a, const void *b ) {
    return ((const ovaBakedAdvert_t *)a)->firstVert - ((const ovaBakedAdvert_t *)b)->firstVert;
}

static int OVA_BspLump( const ovaQlBspHeader_t *header, int index, int size, int fileLen, int *offset ) {
    int length = LittleLong(header->lumps[index].filelen);
    *offset = LittleLong(header->lumps[index].fileofs);
    if ( *offset < 8 + HEADER_LUMPS * 8 || *offset > fileLen ||
         length < 0 || length > fileLen - *offset || length % size ) return 0;
    return length / size;
}

static qboolean OVA_BakedQuad( ovaAdvertisement_t *ad, drawVert_t *verts, int count ) {
    vec3_t up, right, offset;
    float x[64], y[64], minX, maxX, minY, maxY, tolerance, cx, cy;
    int i, corners = 0;
    for ( i = 0; i < count; ++i ) {
        int axis;
        for ( axis = 0; axis < 3; ++axis ) {
            verts[i].xyz[axis] = LittleFloat(verts[i].xyz[axis]);
            if ( !(fabs(verts[i].xyz[axis]) < 10000000.0f) ) return qfalse;
        }
    }
    for ( i = 0; i < 3; ++i ) ad->normal[i] = LittleFloat(verts[0].normal[i]);
    if ( !(VectorNormalize(ad->normal) > 0.001f) ) return qfalse;
    VectorSet( up, 0, 0, 1 );
    if ( fabs(ad->normal[2]) > 0.999f ) VectorSet( up, 0, 1, 0 );
    VectorMA( up, -DotProduct(up, ad->normal), ad->normal, up );
    VectorNormalize( up );
    CrossProduct( up, ad->normal, right );
    minX = maxX = minY = maxY = 0.0f;
    for ( i = 0; i < count; ++i ) {
        VectorSubtract( verts[i].xyz, verts[0].xyz, offset );
        if ( fabs(DotProduct(offset, ad->normal)) > 0.25f ) return qfalse;
        x[i] = DotProduct(offset, right);
        y[i] = DotProduct(offset, up);
        minX = MIN(minX, x[i]); maxX = MAX(maxX, x[i]);
        minY = MIN(minY, y[i]); maxY = MAX(maxY, y[i]);
    }
    if ( maxX - minX < 1.0f || maxY - minY < 1.0f ) return qfalse;
    cx = (minX + maxX) * 0.5f;
    cy = (minY + maxY) * 0.5f;
    tolerance = 0.25f;
    for ( i = 0; i < count; ++i ) {
        qboolean left = x[i] < cx;
        qboolean upper = y[i] > cy;
        int corner;
        if ( fabs(x[i] - (left ? minX : maxX)) > tolerance ||
             fabs(y[i] - (upper ? maxY : minY)) > tolerance ) continue;
        corner = upper ? (left ? 0 : 3) : (left ? 1 : 2);
        corners |= 1 << corner;
        VectorCopy( verts[i].xyz, ad->rect[corner] );
    }
    return corners == 15;
}

static qboolean OVA_ArenaBakedUV( const drawVert_t *vertices, int count ) {
    int i, axis;
    for ( i = 0; i < count; ++i ) {
        for ( axis = 0; axis < 2; ++axis ) {
            float coordinate = LittleFloat(vertices[i].st[axis]);
            if ( !(coordinate >= -0.025f && coordinate <= 1.025f) ) return qfalse;
        }
    }
    return qtrue;
}

static void OVA_LoadBakedAdvertisements( fileHandle_t f, const ovaQlBspHeader_t *header, int fileLen,
                                         const qhandle_t *shaders ) {
    static char names[MAX_MAP_SHADERS][MAX_QPATH];
    static int found[MAX_MAP_SHADERS], accepted[MAX_MAP_SHADERS];
    static int canvasFaces[MAX_MAP_SHADERS];
    ovaBakedAdvert_t candidates[OVA_MAX_ADVERTISEMENTS];
    dshader_t shader;
    dsurface_t surface;
    dmodel_t world;
    int i, count = 0, shaderOffset, firstModel, surfaceOffset, vertexOffset, vertexPosition;
    int shaderCount = OVA_BspLump(header, LUMP_SHADERS, sizeof(shader), fileLen, &shaderOffset);
    int surfaceCount = OVA_BspLump(header, LUMP_SURFACES, sizeof(surface), fileLen, &surfaceOffset);
    int vertexCount = OVA_BspLump(header, LUMP_DRAWVERTS, sizeof(drawVert_t), fileLen, &vertexOffset);
    if ( shaderCount <= 0 || shaderCount > MAX_MAP_SHADERS || !surfaceCount || !vertexCount ) return;
    if ( !OVA_BspLump(header, LUMP_MODELS, sizeof(world), fileLen, &firstModel) ) return;
    memset( found, 0, shaderCount * sizeof(found[0]) );
    memset( accepted, 0, shaderCount * sizeof(accepted[0]) );
    memset( canvasFaces, 0, shaderCount * sizeof(canvasFaces[0]) );
    trap_FS_Seek( f, shaderOffset, FS_SEEK_SET );
    for ( i = 0; i < shaderCount; ++i ) {
        trap_FS_Read( &shader, sizeof(shader), f );
        shader.shader[MAX_QPATH-1] = '\0';
        names[i][0] = '\0';
        if ( OVA_IsBakedAdvert(shader.shader) ) Q_strncpyz(names[i], shader.shader, MAX_QPATH);
    }
    for ( i = 0; i < shaderCount && !names[i][0]; ++i ) {}
    if ( i == shaderCount ) return;
    trap_FS_Seek( f, firstModel, FS_SEEK_SET );
    trap_FS_Read( &world, sizeof(world), f );
    world.firstSurface = LittleLong(world.firstSurface);
    world.numSurfaces = LittleLong(world.numSurfaces);
    if ( world.firstSurface < 0 || world.firstSurface >= surfaceCount ||
         world.numSurfaces < 0 || world.numSurfaces > surfaceCount - world.firstSurface ) return;
    trap_FS_Seek( f, surfaceOffset + world.firstSurface * sizeof(surface), FS_SEEK_SET );
    for ( i = 0; i < world.numSurfaces; ++i ) {
        int material, first, vertices, type;
        trap_FS_Read( &surface, sizeof(surface), f );
        material = LittleLong(surface.shaderNum);
        if ( material < 0 || material >= shaderCount || !names[material][0] ) continue;
        ++found[material];
        type = LittleLong(surface.surfaceType);
        first = LittleLong(surface.firstVert);
        vertices = LittleLong(surface.numVerts);
        if ( (type != MST_PLANAR && type != MST_PATCH) || first < 0 || first >= vertexCount ||
             vertices < 4 || vertices > 64 || vertices > vertexCount - first ||
             count == OVA_MAX_ADVERTISEMENTS ) continue;
        candidates[count].firstVert = first;
        candidates[count].numVerts = vertices;
        candidates[count++].shader = material;
    }
    qsort( candidates, count, sizeof(candidates[0]), OVA_CompareBakedAdverts );
    trap_FS_Seek( f, vertexOffset, FS_SEEK_SET );
    vertexPosition = 0;
    for ( i = 0; i < count && ovaNumAdvertisements < OVA_MAX_ADVERTISEMENTS; ++i ) {
        const ovaBakedAdvert_t *face = &candidates[i];
        ovaAdvertisement_t *ad = &ovaAdvertisements[ovaNumAdvertisements];
        drawVert_t vertices[64];
        float ratio;
        int existing;
        if ( face->firstVert < vertexPosition )
            trap_FS_Seek( f, vertexOffset + face->firstVert * sizeof(vertices[0]), FS_SEEK_SET );
        else if ( face->firstVert > vertexPosition )
            trap_FS_Seek( f, (face->firstVert - vertexPosition) * sizeof(vertices[0]), FS_SEEK_CUR );
        trap_FS_Read( vertices, face->numVerts * sizeof(vertices[0]), f );
        vertexPosition = face->firstVert + face->numVerts;
        if ( OVA_ArenaBakedUV(vertices, face->numVerts) ) ++canvasFaces[face->shader];
        if ( !OVA_BakedQuad(ad, vertices, face->numVerts) || !OVA_AdvertisementUV(ad, &ratio) ) continue;
        OVA_SetArenaDisplayGeometry( ad );
        ++accepted[face->shader];
        for ( existing = 0; existing < ovaNumAdvertisements; ++existing ) {
            const ovaAdvertisement_t *previous = &ovaAdvertisements[existing];
            vec3_t delta;
            VectorSubtract( ad->center, previous->center, delta );
            if ( VectorLengthSquared(delta) <= 16.0f && DotProduct(ad->normal, previous->normal) > 0.99f &&
                 fabs(ad->width - previous->width) <= 4.0f && fabs(ad->height - previous->height) <= 4.0f ) break;
        }
        ad->shader = shaders[ratio < 1.45f ? 0 : ratio < 3.0f ? 1 : 2];
        ad->baked = qtrue;
        ad->bakedMaterial = face->shader;
        if ( existing == ovaNumAdvertisements ) ++ovaNumAdvertisements;
        else ovaAdvertisements[existing] = *ad;
    }
    for ( i = 0; i < shaderCount; ++i ) {
        if ( !found[i] ) continue;
        if ( found[i] == accepted[i] ) {
            trap_R_RemapShader( names[i], "openvamparena/arena_display_background", "0" );
        } else if ( found[i] == canvasFaces[i] ) {
            if ( ovaNumWorldDisplayMaterials == OVA_MAX_ADVERTISEMENTS ) continue;
            if ( !ovaArenaDisplayWorld )
                ovaArenaDisplayWorld = trap_R_RegisterShader("openvamparena/arena_display_world");
            if ( ovaArenaDisplayWorld ) {
                int board, write = 0;
                for ( board = 0; board < ovaNumAdvertisements; ++board ) {
                    const ovaAdvertisement_t *ad = &ovaAdvertisements[board];
                    if ( ad->baked && ad->bakedMaterial == i ) continue;
                    if ( write != board ) ovaAdvertisements[write] = *ad;
                    ++write;
                }
                ovaNumAdvertisements = write;
                Q_strncpyz( ovaWorldDisplayMaterials[ovaNumWorldDisplayMaterials++], names[i], MAX_QPATH );
                trap_R_RemapShader( names[i], ovaWorldDisplayEnabled ? "openvamparena/arena_display_world" :
                                     "openvamparena/arena_display_background", "0" );
                CG_Printf("OpenVampArena: %i arena display faces use BSP geometry (%s).\n", found[i], names[i]);
            }
        }
    }
}

void CG_OVA_LoadAdvertisements( void ) {
    fileHandle_t f; ovaQlBspHeader_t header; ovaQlAdvertisementRaw_t raw;
    int fileLen, adOfs, count, i, j; float ratio;
    qhandle_t shaders[3];
    int version;
    ovaNumAdvertisements = 0;
    memset( ovaAdvertisements, 0, sizeof(ovaAdvertisements) );
    ovaArenaDisplayBackground = ovaArenaDisplayGlyphs = ovaArenaDisplayWorld = 0;
    ovaNumWorldDisplayMaterials = 0;
    ovaWorldDisplayEnabled = wallEnabled && cg_ovaArenaDisplays.integer != 0;
    memset( &ovaWorldCache, 0, sizeof(ovaWorldCache) );
    OVA_ResetArenaDisplay();
    fileLen = trap_FS_FOpenFile( cgs.mapname, &f, FS_READ );
    if ( !f ) return;
    if ( fileLen < 8 + HEADER_LUMPS * 8 ) { trap_FS_FCloseFile(f); return; }
    memset( &header, 0, sizeof(header) );
    trap_FS_Read( &header, 8 + HEADER_LUMPS * 8, f );
    version = LittleLong(header.version);
    if ( LittleLong(header.ident) != (('P'<<24) | ('S'<<16) | ('B'<<8) | 'I') ||
         (version != 46 && version != 47) || (version == 47 && fileLen < (int)sizeof(header)) ) {
        trap_FS_FCloseFile(f);
        return;
    }
    shaders[0] = trap_R_RegisterShader("openvamparena/advert_1x1");
    shaders[1] = trap_R_RegisterShader("openvamparena/advert_2x1");
    shaders[2] = trap_R_RegisterShader("openvamparena/advert_4x1");
    if ( cgs.gametype == GT_RACE ) OVA_LoadArenaDisplayEntities();
    else if ( version == 47 ) {
        trap_FS_Read( &header.lumps[17], sizeof(header.lumps[17]), f );
        /* Named decorative cloth only: leave team flags and Race triggers intact. */
        trap_R_RemapShader( "models/mapobjects/flag/banner_strgg", "openvamparena/banner_white", "0" );
        trap_R_RemapShader( "models/mapobjects/flag/banner02", "openvamparena/banner_red", "0" );
        count = OVA_BspLump(&header, 17, sizeof(raw), fileLen, &adOfs);
        if ( count && adOfs >= (int)sizeof(header) && trap_FS_Seek(f, adOfs, FS_SEEK_SET) >= 0 ) {
            for ( i = 0; i < count && ovaNumAdvertisements < OVA_MAX_ADVERTISEMENTS; ++i ) {
                ovaAdvertisement_t *ad = &ovaAdvertisements[ovaNumAdvertisements];
                trap_FS_Read( &raw, sizeof(raw), f );
                for ( j = 0; j < 3; ++j ) ad->normal[j] = LittleFloat(raw.normal[j]);
                for ( j = 0; j < 4; ++j ) {
                    int axis;
                    for ( axis = 0; axis < 3; ++axis ) ad->rect[j][axis] = LittleFloat(raw.rect[j][axis]);
                }
                if ( !OVA_AdvertisementUV(ad, &ratio) ) continue;
                OVA_SetArenaDisplayGeometry(ad);
                ad->shader = shaders[ratio < 1.45f ? 0 : ratio < 3.0f ? 1 : 2];
                ++ovaNumAdvertisements;
            }
        }
    } else {
        OVA_LoadArenaDisplayEntities();
    }
    if(cgs.gametype!=GT_RACE) OVA_LoadBakedAdvertisements(f, &header, fileLen, shaders);
    trap_FS_FCloseFile(f);
    OVA_RegisterArenaDisplayShaders();
    if ( ovaArenaDisplayWorld ) {
        float ratio;
        VectorSet( ovaWorldCanvas.normal, 1, 0, 0 );
        VectorSet( ovaWorldCanvas.rect[0], 0, -256, 128 );
        VectorSet( ovaWorldCanvas.rect[1], 0, -256, -128 );
        VectorSet( ovaWorldCanvas.rect[2], 0, 256, -128 );
        VectorSet( ovaWorldCanvas.rect[3], 0, 256, 128 );
        if ( OVA_AdvertisementUV(&ovaWorldCanvas, &ratio) ) OVA_SetArenaDisplayGeometry( &ovaWorldCanvas );
    }
    if ( ovaNumAdvertisements )
        CG_Printf("OpenVampArena: %i arena display surfaces loaded.\n", ovaNumAdvertisements);
}

static void OVA_RefreshArenaDisplay( ovaArenaDisplayCache_t *cache ) {
    if ( (wallPages&3) && !cg.demoPlayback && cg.time - ovaDisplayScoresTime >= 8000 &&
         cg.time - cg.scoresRequestTime >= 8000 ) {
        cg.scoresRequestTime = ovaDisplayScoresTime = cg.time;
        trap_SendClientCommand("score");
    }
    OVA_UpdateArenaDisplay(cache);
}

static qboolean OVA_AddArenaReplay( const ovaAdvertisement_t *ad, ovaArenaDisplayCache_t *cache ) {
    char value[32], player[MAX_NAME_LENGTH] = "", title[48] = "", caption[96];
    const char *presentationText;
    int presentation;
    polyVert_t picture[4];
    qhandle_t shader;
    float u, v, texTop = 1;
    if ( !wallClips || !cg_ovaArenaHighlights.integer || !ovaArenaDisplayBackground || !ovaArenaDisplayGlyphs ||
         ad->width < 1.0f || ad->height < 1.0f ||
         !trap_OVA_GetEngineValue( value, sizeof(value), "ova.arenaReplay.shader" ) ) return qfalse;
    shader = atoi(value);
    if ( !shader ) return qfalse;
    presentationText = strchr(value, ' ');
    presentation = presentationText ? atoi(presentationText + 1) : 0;
    if ( trap_OVA_GetEngineValue( value, sizeof(value), "ova.arenaReplay.uvTop" ) ) texTop = atoi(value);
    // Fill the entire board with a centered crop of the 16:9 render target.
    u = .5f * (1.f - MIN(1.f, ad->width*9.f/(ad->height*16.f)));
    v = .5f * (1.f - MIN(1.f, ad->height*16.f/(ad->width*9.f)));
    texTop = texTop ? 1.f-v : v;
    OVA_ArenaDisplayVertex( ad, picture, 0, 0, .70f, u, texTop, 0xffffff );
    OVA_ArenaDisplayVertex( ad, picture+1, 0, 1, .70f, u, 1-texTop, 0xffffff );
    OVA_ArenaDisplayVertex( ad, picture+2, 1, 1, .70f, 1-u, 1-texTop, 0xffffff );
    OVA_ArenaDisplayVertex( ad, picture+3, 1, 0, .70f, 1-u, texTop, 0xffffff );
    trap_R_AddPolyToScene( shader, 4, picture );
    if ( cache->revision != -2 || cache->replayPresentation != presentation ) {
        ovaTextCursor_t cursor;
        ovaTextGlyph_t glyph;
        float advance = 0, pen, scale, cellHeight = .16f;
        int count, i;
        trap_OVA_GetEngineValue( title, sizeof(title), "ova.arenaReplay.label" );
        trap_OVA_GetEngineValue( player, sizeof(player), "ova.arenaReplay.player" );
        {
            char plain[OVA_NAME_PLAIN_CAPACITY];
            OVA_PlainPlayerName(plain,sizeof(plain),player);
            Com_sprintf( caption, sizeof(caption), "%s  %s", plain, title );
        }
        OVA_TextBegin( &cursor, caption, OVA_TEXT_STATIC );
        for ( count=0; count<OVA_ARENA_DISPLAY_COLS && OVA_TextNext(&cursor,&glyph); ++count )
            advance += CG_ArenaDisplayAdvance( glyph.scalar );
        scale = cellHeight * ad->height / ad->width;
        if ( advance * scale > .94f ) {
            cellHeight *= .94f / (advance * scale);
            scale = .94f / advance;
        }
        pen = (1.0f - advance * scale) * .5f;
        cache->glyphCount = 0;
        cache->revision = -2;
        cache->replayPresentation = presentation;
        OVA_TextBegin( &cursor, caption, OVA_TEXT_STATIC );
        for ( i=0; i<count && OVA_TextNext(&cursor,&glyph); ++i ) {
            const float depth = cgs.gametype == GT_RACE ? 3.0f : .75f;
            float x=pen,y=.88f-cellHeight*.5f,w=CG_ArenaDisplayAdvance(glyph.scalar)*scale,h=cellHeight;
            vec4_t uv;
            polyVert_t *quad;
            pen += w;
            x *= ad->width/ad->height; w *= ad->width/ad->height;
            if ( !CG_ArenaDisplayGlyph(glyph.scalar,&x,&y,&w,&h,uv) ) continue;
            x *= ad->height/ad->width; w *= ad->height/ad->width;
            quad = &cache->glyphs[4 * cache->glyphCount++];
            OVA_ArenaDisplayVertex( ad, quad, x, y, depth, uv[0], uv[1], 0xf5f8fc );
            OVA_ArenaDisplayVertex( ad, quad+1, x, y+h, depth, uv[0], uv[3], 0xf5f8fc );
            OVA_ArenaDisplayVertex( ad, quad+2, x+w, y+h, depth, uv[2], uv[3], 0xf5f8fc );
            OVA_ArenaDisplayVertex( ad, quad+3, x+w, y, depth, uv[2], uv[1], 0xf5f8fc );
        }
    }
    if ( cache->glyphCount ) trap_R_AddPolysToScene( ovaArenaDisplayGlyphs, 4, cache->glyphs, cache->glyphCount );
    return qtrue;
}

/* Refresh data independently from the channel selection. No round, timer
 * or incoming clip may replace a player's manually selected channel. */
static qboolean OVA_PresentDisplay( const ovaAdvertisement_t *ad, ovaArenaDisplayCache_t *cache ) {
    if ( cache->page == OVA_DISPLAY_REPLAY && !cache->pending && (!wallCycle || (cg.time<cache->nextPage && cg.time>=cache->nextPage-wallCycle)) && OVA_AddArenaReplay(ad, cache) )
        return qtrue;
    if ( cache->pending || cache->revision <= 0 || cg.time >= cache->nextUpdate ||
         cg.time < cache->nextUpdate - wallRefresh || (wallCycle && cg.time>=cache->nextPage) ) {
        OVA_RefreshArenaDisplay(cache);
        cache->nextUpdate = cg.time + wallRefresh;
        if ( cache->page == OVA_DISPLAY_REPLAY && OVA_AddArenaReplay(ad, cache) ) return qtrue;
        if ( cache->revision != ovaDisplayRevision ) OVA_BuildArenaDisplay(ad, cache);
    }
    return qfalse;
}

static void OVA_UpdateWorldCanvas( void ) {
    polyVert_t verts[4];
    const qboolean enabled = wallEnabled && cg_ovaArenaDisplays.integer != 0;
    int j;
    if ( !ovaArenaDisplayWorld || !ovaArenaDisplayGlyphs ) return;
    if ( enabled != ovaWorldDisplayEnabled ) {
        for ( j = 0; j < ovaNumWorldDisplayMaterials; ++j )
            trap_R_RemapShader( ovaWorldDisplayMaterials[j], enabled ? "openvamparena/arena_display_world" :
                                 "openvamparena/arena_display_background", "0" );
        ovaWorldDisplayEnabled = enabled;
        ovaWorldCache.revision = -1;
    }
    if ( !enabled ) return;
    {
        int previous = ovaWorldCache.revision;
        if ( OVA_PresentDisplay(&ovaWorldCanvas, &ovaWorldCache) || previous == ovaWorldCache.revision ) return;
    }
    for ( j = 0; j < 4; ++j ) {
        VectorCopy( ovaWorldCanvas.rect[j], verts[j].xyz );
        verts[j].st[0] = ovaWorldCanvas.st[j][0];
        verts[j].st[1] = ovaWorldCanvas.st[j][1];
        memset( verts[j].modulate, 255, sizeof(verts[j].modulate) );
    }
    trap_R_AddPolyToScene( ovaArenaDisplayWorld, 4, verts );
    if ( ovaWorldCache.glyphCount )
        trap_R_AddPolysToScene( ovaArenaDisplayGlyphs, 4, ovaWorldCache.glyphs, ovaWorldCache.glyphCount );
    if ( ovaWorldCache.portrait.hModel ) trap_R_AddRefEntityToScene( &ovaWorldCache.portrait );
}

void CG_OVA_AddAdvertisements( void ) {
    float sinX, cosX, sinY, cosY, depth;
    int i, j;
    char suppressed[8];
    if ( cg.replayPlayback && trap_OVA_GetEngineValue( suppressed, sizeof(suppressed), "ova.arenaReplay.suppressBoards" ) ) return;
    OVA_UpdateWorldCanvas();
    if ( !ovaNumAdvertisements ) return;
    sinX = sin(DEG2RAD(cg.refdef.fov_x * 0.5f));
    cosX = cos(DEG2RAD(cg.refdef.fov_x * 0.5f));
    sinY = sin(DEG2RAD(cg.refdef.fov_y * 0.5f));
    cosY = cos(DEG2RAD(cg.refdef.fov_y * 0.5f));
    for ( i = 0; i < ovaNumAdvertisements; ++i ) {
        const ovaAdvertisement_t *ad = &ovaAdvertisements[i];
        ovaArenaDisplayCache_t *cache = &ovaDisplayCache[i];
        polyVert_t verts[4];
        vec3_t delta;
        qboolean live;
        VectorSubtract( ad->center, cg.refdef.vieworg, delta );
        if ( DotProduct(delta, ad->normal) >= 0.0f ) continue;
        depth = DotProduct(delta, cg.refdef.viewaxis[0]);
        if ( depth < -ad->radius ||
             fabs(DotProduct(delta, cg.refdef.viewaxis[1])) * cosX - depth * sinX > ad->radius ||
             fabs(DotProduct(delta, cg.refdef.viewaxis[2])) * cosY - depth * sinY > ad->radius ) continue;
        live = wallEnabled && cg_ovaArenaDisplays.integer && ovaArenaDisplayBackground && ovaArenaDisplayGlyphs &&
            ad->width >= 1.0f && ad->height >= 1.0f;
        if ( live && OVA_PresentDisplay(ad, cache) ) continue;
        live = live && cache->glyphCount;
        if ( !live && !ad->shader ) continue;
        for ( j = 0; j < 4; ++j ) {
            VectorMA( ad->rect[j], live || ad->baked ? 0.5f : 0.0f, ad->normal, verts[j].xyz );
            verts[j].st[0] = ad->st[j][0];
            verts[j].st[1] = ad->st[j][1];
            memset( verts[j].modulate, 255, sizeof(verts[j].modulate) );
        }
        trap_R_AddPolyToScene( live ? ovaArenaDisplayBackground : ad->shader, 4, verts );
        if ( live ) {
            trap_R_AddPolysToScene( ovaArenaDisplayGlyphs, 4, cache->glyphs, cache->glyphCount );
            if ( cache->portrait.hModel ) trap_R_AddRefEntityToScene( &cache->portrait );
        }
    }
}
