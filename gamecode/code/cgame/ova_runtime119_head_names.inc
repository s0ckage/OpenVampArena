/* Visible model names: bounded per-scene cache, no per-frame asset lookup. */
#define OVA_PLAYER_NAME_HEIGHT 8.0f
typedef struct {
    qboolean ready;
    vec3_t head, top;
} ovaNameAnchor_t;
static ovaNameAnchor_t ovaNameAnchors[MAX_CLIENTS];

void OVA_ClearPlayerNameAnchors(void) {
    if (cg_drawCrosshairNames.integer)
        memset(ovaNameAnchors, 0, sizeof(ovaNameAnchors));
}
static void OVA_PlayerHeadTop(const clientInfo_t *ci, const refEntity_t *head, vec3_t top) {
    int axis;
    VectorCopy(head->origin, top);
    for (axis = 0; axis < 3; axis++) {
        float vertical = head->axis[axis][2];
        top[2] += ci->ovaHeadBounds[vertical >= 0.0f][axis] * vertical;
    }
}

static void OVA_CapturePlayerNameAnchor(centity_t *cent, clientInfo_t *ci,
                                       const refEntity_t *head) {
    int client = cent->currentState.clientNum;
    ovaNameAnchor_t *anchor;
    /* The active-player HUD omits name labels while TAB is held. */
    if (cg.showScores && cg.snap->ps.persistant[PERS_TEAM] != TEAM_SPECTATOR) return;
    /* Corpses and mirror-only self models must never supply live player labels. */
    if(!cg_drawCrosshairNames.integer || client < 0 || client >= MAX_CLIENTS || cent->currentState.number != client ||
       client == cg.snap->ps.clientNum || !ci->infoValid || ci->team == TEAM_SPECTATOR ||
       (cent->currentState.eFlags & (EF_DEAD | EF_NODRAW)) ||
       (cent->currentState.powerups & (1 << PW_INVIS))) return;
    anchor = &ovaNameAnchors[client];
    VectorCopy(head->origin, anchor->head);
    OVA_PlayerHeadTop(ci, head, anchor->top);
    anchor->ready = qtrue;
}
void OVA_DrawPlayerNames(int target) {
    int client, end;
    float depth, x, y, width, height = OVA_PLAYER_NAME_HEIGHT, charWidth = CG_HeightToWidth(OVA_PLAYER_NAME_HEIGHT*.60f);
    float fx, fy;
    char label[OVA_NAME_PLAIN_CAPACITY+4];
    int cells;
    vec3_t delta;
    trace_t trace;
    vec4_t color = {1, 1, 1, 1};
    if(!cg.snap || !cg_drawCrosshairNames.integer || cg.renderingThirdPerson ||
       cg.refdef.fov_x <= 0 || cg.refdef.fov_x >= 180 ||
       cg.refdef.fov_y <= 0 || cg.refdef.fov_y >= 180) return;
    fx = tan(cg.refdef.fov_x * M_PI / 360.0f);
    fy = tan(cg.refdef.fov_y * M_PI / 360.0f);
    client=target<0?0:target;
    end=target<0?MAX_CLIENTS:target+1;
    for(; client < end; client++) {
        ovaNameAnchor_t *anchor = &ovaNameAnchors[client];
        if(!anchor->ready || !cgs.clientinfo[client].infoValid) continue;
        VectorSubtract(anchor->top, cg.refdef.vieworg, delta);
        depth = DotProduct(delta, cg.refdef.viewaxis[0]);
        if(depth <= 0) continue;
        /* Real renderer viewport, converted back to the existing virtual HUD. */
        x = (cg.refdef.x + cg.refdef.width * (0.5f -
             DotProduct(delta, cg.refdef.viewaxis[1]) / (2 * depth * fx))) / cgs.screenXScale;
        y = (cg.refdef.y + cg.refdef.height * (0.5f -
             DotProduct(delta, cg.refdef.viewaxis[2]) / (2 * depth * fy))) / cgs.screenYScale;
        if(x<=0 || x>=SCREEN_WIDTH)continue;
        cells=MIN(18,(int)(2*MIN(x,SCREEN_WIDTH-x)/charWidth));
        if(cells<3)continue;
        width=CG_FitName(label,sizeof(label),cgs.clientinfo[client].ovaPlainName,cells,qtrue)*charWidth;
        if(x - width/2 < 0 || x + width/2 > SCREEN_WIDTH || y - height < 0 || y > SCREEN_HEIGHT) continue;
        if(CG_PointContents(anchor->head, cg.snap->ps.clientNum) & CONTENTS_FOG) continue;
        CG_Trace(&trace, cg.refdef.vieworg, NULL, NULL, anchor->head,
                 cg.snap->ps.clientNum, CONTENTS_SOLID | CONTENTS_BODY);
        if(trace.startsolid || trace.allsolid || (trace.fraction < 1 && trace.entityNum != client)) continue;
        /* A wall may obscure the label anchor even when part of the head is visible. */
        CG_Trace(&trace, cg.refdef.vieworg, NULL, NULL, anchor->top,
                 cg.snap->ps.clientNum, CONTENTS_SOLID | CONTENTS_BODY);
        if(trace.startsolid || trace.allsolid || (trace.fraction < 1 && trace.entityNum != client)) continue;
        CG_DrawUnicodeStringExtFloat(x - width/2, y - height, label,
                              color, qtrue, qfalse, charWidth, height, 0);
    }
}
