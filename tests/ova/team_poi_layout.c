/* Compile with gamecode/code/qcommon/q_math.c and -lm. */
#include "../../gamecode/code/cgame/cg_local.h"

#include <assert.h>

#include "../../gamecode/code/cgame/ova_runtime119_head_names.inc"
#include "../../gamecode/code/cgame/ova_runtime119_team_poi.inc"

cg_t cg;
cgs_t cgs;
centity_t cg_entities[MAX_GENTITIES];
vmCvar_t cg_drawCrosshairNames, cg_drawFriend, cg_friendHudMarker;
vmCvar_t cg_friendHudMarkerSize, cg_friendHudMarkerMaxDist;

static snapshot_t snapshot;
static ovaPoiRect_t drawn[MAX_CLIENTS];
static ovaPoiRect_t names[MAX_CLIENTS];
static int drawCount, nameCount;
static char borderArrow;

qboolean CG_IsTeamGametype(void) { return qtrue; }

float Com_Clamp(float min, float max, float value) {
    return value < min ? min : value > max ? max : value;
}

void trap_R_SetColor(const float *rgba) { (void)rgba; }

float CG_HeightToWidth(float height) { return height * cgs.screenYScale / cgs.screenXScale; }

int CG_FitName(char *out, int capacity, const char *name, int limit, qboolean plain) {
    int length = MIN((int)strlen(name), limit);
    assert(plain && length < capacity);
    memcpy(out, name, length);
    out[length] = '\0';
    return length;
}

int CG_PointContents(const vec3_t point, int skip) { (void)point; (void)skip; return 0; }

void CG_Trace(trace_t *result, const vec3_t start, const vec3_t mins, const vec3_t maxs,
              const vec3_t end, int skip, int mask) {
    (void)start; (void)mins; (void)maxs; (void)end; (void)skip; (void)mask;
    memset(result, 0, sizeof(*result));
    result->fraction = 1;
}

void CG_DrawUnicodeStringExtFloat(float x, float y, const char *text, const float *color,
                                 qboolean force, qboolean shadow, float width, float height, int limit) {
    (void)color; (void)force; (void)shadow; (void)limit;
    names[nameCount++] = (ovaPoiRect_t){
        x * cgs.screenXScale, (x + strlen(text) * width) * cgs.screenXScale,
        y * cgs.screenYScale, (y + height) * cgs.screenYScale
    };
}

void CG_DrawPic(float x, float y, float width, float height, qhandle_t shader) {
    assert(shader == cgs.media.ovaTeamPOIShader);
    drawn[drawCount++] = (ovaPoiRect_t){
        x * cgs.screenXScale, (x + width) * cgs.screenXScale,
        y * cgs.screenYScale, (y + height) * cgs.screenYScale
    };
}

void CG_DrawStringExtFloat(float x, float y, const char *text, const float *color,
                          qboolean force, qboolean shadow, float width, float height, int limit) {
    (void)color; (void)force; (void)shadow; (void)limit;
    borderArrow = *text;
    assert(fabs(width * cgs.screenXScale - ovaPoiSize) < .01);
    CG_DrawPic(x, y, width, height, cgs.media.ovaTeamPOIShader);
}

void trap_R_AddPolyToScene(qhandle_t shader, int count, const polyVert_t *verts) {
    float x, y;
    int i;
    ovaPoiRect_t rect = {1e6f, -1e6f, 1e6f, -1e6f};
    assert(shader == cgs.media.ovaTeamPOIShader && count == 4);
    for (i = 0; i < count; i++) {
        assert(OVA_ProjectPOIAnchor(verts[i].xyz, &x, &y) > 0);
        assert(verts[i].modulate[3] == 128);
        rect.left = MIN(rect.left, x);
        rect.right = MAX(rect.right, x);
        rect.top = MIN(rect.top, y);
        rect.bottom = MAX(rect.bottom, y);
    }
    drawn[drawCount++] = rect;
}

static void add_player(int slot, float depth, float left, float height, float lean) {
    clientInfo_t *info = &cgs.clientinfo[slot];
    centity_t *cent = &cg_entities[slot];
    refEntity_t head;
    vec3_t angles = {lean, 38, lean * .5f};
    memset(&head, 0, sizeof(head));
    info->infoValid = qtrue;
    info->team = TEAM_RED;
    memcpy(info->ovaPlainName, "Teammate", sizeof("Teammate"));
    info->ovaPreparedName.counts[OVA_NAME_STATIC_SLOT] = 8;
    VectorSet(info->ovaHeadBounds[0], -7, -9, -5);
    VectorSet(info->ovaHeadBounds[1], 8, 10, 12);
    cent->currentValid = qtrue;
    cent->currentState.clientNum = cent->currentState.number = slot;
    cent->currentState.eType = ET_PLAYER;
    VectorMA(cg.refdef.vieworg, depth, cg.refdef.viewaxis[0], cent->lerpOrigin);
    VectorMA(cent->lerpOrigin, left, cg.refdef.viewaxis[1], cent->lerpOrigin);
    cent->lerpOrigin[2] -= 25;
    VectorCopy(cent->lerpOrigin, head.origin);
    head.origin[2] += height;
    AnglesToAxis(angles, head.axis);
    snapshot.entities[snapshot.numEntities++].number = slot;
    OVA_QueueWorldFriendArrow(cent);
    OVA_CapturePlayerNameAnchor(cent, info, &head);
    OVA_CaptureTeamPOIHead(cent, info, &head);
}

static void assert_placement(int count) {
    int i, j;
    assert(drawCount == count && nameCount == count);
    for (i = 0; i < drawCount; i++) {
        const ovaPoiRect_t *marker = &drawn[i];
        assert(fabs(marker->bottom - marker->top - 22.0) < .01);
        assert(fabs(marker->right - marker->left - 22.0 * OVA_TEAM_POI_ASPECT) < .01);
        for (j = 0; j < ovaPoiObstacleCount; j++) {
            const ovaPoiRect_t *headAndName = &ovaPoiObstacles[j];
            assert(marker->right <= headAndName->left + .01 || marker->left >= headAndName->right - .01 ||
                   marker->bottom <= headAndName->top - ovaPoiGap + .01 ||
                   marker->top >= headAndName->bottom + ovaPoiGap - .01);
        }
        for (j = 0; j < nameCount; j++) {
            const ovaPoiRect_t *name = &names[j];
            assert(marker->right <= name->left || marker->left >= name->right ||
                   marker->bottom <= name->top || marker->top >= name->bottom);
        }
    }
}

static void assert_border_clearance(void) {
    const float depth = 256;
    centity_t *behind = &cg_entities[2];
    float x, y;
    vec3_t anchor;
    qboolean border;
    const ovaPoiRect_t *marker;

    AxisClear(cg.refdef.viewaxis);
    cgs.ratFlags = RAT_FRIENDSWALLHACK;
    drawCount = nameCount = snapshot.numEntities = 0;
    borderArrow = '\0';
    OVA_ClearPlayerNameAnchors();
    OVA_BeginTeamPOI();

    /* Put a visible name at virtual x=600, y=230. A rear teammate
     * produces a right-arrow glyph at x=608 on the same scanline. */
    add_player(1, depth, -280*cgs.screenXScale*depth/ovaPoiProjX,
        25-12+10*cgs.screenYScale*depth/ovaPoiProjY, 0);
    behind->currentValid = qtrue;
    behind->currentState.number = behind->currentState.clientNum = 2;
    behind->currentState.eType = ET_PLAYER;
    cgs.clientinfo[2].infoValid = qtrue;
    cgs.clientinfo[2].team = TEAM_RED;
    VectorSet(behind->lerpOrigin, -100, -200, -40);
    snapshot.entities[snapshot.numEntities++].number = 2;

    VectorCopy(behind->lerpOrigin, anchor);
    anchor[2] += 40;
    OVA_ProjectTeamPOI(anchor, &x, &y, &border);
    assert(border && fabs(x - 608) < .01 && fabs(y - 230) < .01);
    OVA_DrawPlayerNames(-1);
    assert(nameCount == 1 && y*cgs.screenYScale+0.5f*ovaPoiSize > names[0].top);
    assert(x*cgs.screenXScale-0.5f*ovaPoiSize < names[0].right);
    OVA_DrawTeamPOI();
    assert(drawCount == 2 && borderArrow == '>');
    marker = &drawn[1];
    assert(fabs(marker->right - marker->left - ovaPoiSize) < .01);
    assert(fabs(marker->bottom - marker->top - ovaPoiSize) < .01);
    assert(marker->bottom <= ovaPoiObstacles[0].top - ovaPoiGap + .01);
}

int main(void) {
    static const int viewport[][2] = {{1920, 1080}, {1280, 960}, {2560, 1080}};
    /* Model head heights and tilts representing stand, run, jump and duck. */
    static const float pose[][2] = {{47, 0}, {43, 18}, {59, -24}, {31, 32}};
    static const float distances[] = {128, 256, 768};
    static const float views[][3] = {{0, 0, 0}, {-18, 35, 12}, {20, -44, -15}};
    int mode, res, p, d, v, cases = 0;

    cg.snap = &snapshot;
    snapshot.ps.persistant[PERS_TEAM] = TEAM_RED;
    cgs.media.ovaTeamPOIShader = 1;
    cg_drawCrosshairNames.integer = cg_drawFriend.integer = cg_friendHudMarker.integer = 1;
    cg_friendHudMarkerSize.value = 2;
    for (mode = 0; mode < 2; mode++) {
        cgs.ratFlags = mode ? RAT_FRIENDSWALLHACK : 0;
        for (res = 0; res < 3; res++) {
            cg.refdef.width = viewport[res][0];
            cg.refdef.height = viewport[res][1];
            cg.refdef.fov_x = 100;
            cg.refdef.fov_y = 2 * atan(tan(cg.refdef.fov_x * M_PI / 360.0) *
                cg.refdef.height / cg.refdef.width) * 180.0 / M_PI;
            cgs.screenXScale = cg.refdef.width / 640.0f;
            cgs.screenYScale = cg.refdef.height / 480.0f;
            for (p = 0; p < 4; p++) for (d = 0; d < 3; d++) for (v = 0; v < 3; v++) {
                AnglesToAxis(views[v], cg.refdef.viewaxis);
                drawCount = nameCount = snapshot.numEntities = 0;
                OVA_ClearPlayerNameAnchors();
                OVA_BeginTeamPOI();
                add_player(1, distances[d], -8, pose[p][0], pose[p][1]);
                add_player(2, distances[d] + 45, 5, 48, -13);
                add_player(3, distances[d] + 79, 13, 44, 15);
                assert(ovaPoiObstacleCount == 3);
                OVA_DrawWorldFriendArrows();
                OVA_DrawPlayerNames(-1);
                OVA_DrawTeamPOI();
                if (drawCount != 3 || nameCount != 3)
                    fprintf(stderr, "mode=%d resolution=%d pose=%d distance=%d view=%d markers=%d names=%d\n",
                            mode, res, p, d, v, drawCount, nameCount);
                assert_placement(3);
                ++cases;
            }
        }
    }
    for (res = 0; res < 3; ++res) {
        cg.refdef.width = viewport[res][0];
        cg.refdef.height = viewport[res][1];
        cg.refdef.fov_y = 2 * atan(tan(cg.refdef.fov_x * M_PI / 360.0) *
            cg.refdef.height / cg.refdef.width) * 180.0 / M_PI;
        cgs.screenXScale = cg.refdef.width / 640.0f;
        cgs.screenYScale = cg.refdef.height / 480.0f;
        assert_border_clearance();
        ++cases;
    }
    printf("%d POI placement cases passed\n", cases);
    return 0;
}
