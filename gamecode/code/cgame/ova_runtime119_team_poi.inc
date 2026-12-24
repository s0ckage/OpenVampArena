/* Extend the existing friend HUD marker. Only current, server-supplied player
 * entities are used. No traces, allocation, file I/O or Cvar writes here. */
#define OVA_TEAM_POI_ASPECT (350.0f/590.0f)
#define OVA_TEAM_POI_SCALE 11.0f

typedef struct {
    float left, right, top, bottom;
} ovaPoiRect_t;

typedef struct {
    qboolean head;
    const centity_t *world;
    float x, bottom, depth;
} ovaPoiPlayer_t;

static ovaPoiPlayer_t ovaPoiPlayers[MAX_CLIENTS];
static ovaPoiRect_t ovaPoiObstacles[MAX_CLIENTS];
static int ovaPoiObstacleCount, ovaPoiWorldCount, ovaPoiWorldSlots[MAX_CLIENTS];
static float ovaPoiProjX, ovaPoiProjY, ovaPoiCenterX, ovaPoiCenterY, ovaPoiSize, ovaPoiGap;

void OVA_BeginTeamPOI(void) {
    if(ovaPoiProjX) memset(ovaPoiPlayers,0,sizeof(ovaPoiPlayers));
    ovaPoiObstacleCount=ovaPoiWorldCount=0;
    ovaPoiProjX=ovaPoiProjY=0;
    if(!cg.snap || cg.showScores || (!cg_drawFriend.integer && !cg_friendHudMarker.integer) ||
       !CG_IsTeamGametype() || cg.refdef.width<=0 || cg.refdef.height<=0 ||
       cg.refdef.fov_x<=0 || cg.refdef.fov_x>=180 || cg.refdef.fov_y<=0 || cg.refdef.fov_y>=180 ||
       cgs.screenXScale<=0 || cgs.screenYScale<=0) return;
    ovaPoiProjX=cg.refdef.width/(2*tan(cg.refdef.fov_x*M_PI/360.0f));
    ovaPoiProjY=cg.refdef.height/(2*tan(cg.refdef.fov_y*M_PI/360.0f));
    ovaPoiCenterX=cg.refdef.x+0.5f*cg.refdef.width;
    ovaPoiCenterY=cg.refdef.y+0.5f*cg.refdef.height;
    ovaPoiSize=floor(OVA_TEAM_POI_SCALE*Com_Clamp(1,3,cg_friendHudMarkerSize.value)+.5f);
    ovaPoiGap=2*cgs.screenYScale;
}
static qboolean OVA_TeamPOIEligible(const centity_t *cent) {
    int client=cent->currentState.clientNum,team;
    if(!cg.snap || (!cg_friendHudMarker.integer && !cg_drawFriend.integer) || !CG_IsTeamGametype() ||
       !(cgs.ratFlags & RAT_FRIENDSWALLHACK) || !cent->currentValid ||
       client<0 || client>=MAX_CLIENTS || cent->currentState.number!=client ||
       cent->currentState.eType!=ET_PLAYER || !cgs.clientinfo[client].infoValid ||
       (cent->currentState.eFlags & (EF_DEAD|EF_NODRAW)) ||
       (cent->currentState.powerups & (1<<PW_INVIS))) return qfalse;
    team=cg.snap->ps.persistant[PERS_TEAM];
    return (team==TEAM_RED || team==TEAM_BLUE) &&
        cgs.clientinfo[client].team==team && client!=cg.snap->ps.clientNum;
}

static float OVA_ProjectPOIAnchor(const vec3_t origin,float *x,float *y) {
    vec3_t delta;
    float depth;
    VectorSubtract(origin,cg.refdef.vieworg,delta);
    depth=DotProduct(delta,cg.refdef.viewaxis[0]);
    if(depth>0.01f) {
        *x=ovaPoiCenterX-ovaPoiProjX*DotProduct(delta,cg.refdef.viewaxis[1])/depth;
        *y=ovaPoiCenterY-ovaPoiProjY*DotProduct(delta,cg.refdef.viewaxis[2])/depth;
    }
    return depth;
}

/* Reuse the animated head and the name's existing anchor. A camera-space
 * bound keeps the whole head clear when the view is pitched or tilted. */
static void OVA_CaptureTeamPOIHead(const centity_t *cent,const clientInfo_t *ci,const refEntity_t *head) {
    int client=cent->currentState.clientNum,axis,dim,i;
    ovaPoiPlayer_t *poi;
    ovaPoiRect_t rect;
    vec3_t top,delta,lower,upper;
    float nameY,invNear,invFar;
    qboolean hasName;
    if(!ovaPoiProjX || client<0 || client>=MAX_CLIENTS ||
       cent->currentState.number!=client || client==cg.snap->ps.clientNum ||
       ci->team!=cg.snap->ps.persistant[PERS_TEAM] || ci->team==TEAM_SPECTATOR ||
       (cent->currentState.eFlags&(EF_DEAD|EF_NODRAW)) || (cent->currentState.powerups&(1<<PW_INVIS))) return;
    poi=&ovaPoiPlayers[client];
    if(poi->head || (!cg_drawFriend.integer && !OVA_TeamPOIEligible(cent))) return;
    hasName=cg_drawCrosshairNames.integer && !cg.renderingThirdPerson && ovaNameAnchors[client].ready;
    if(hasName) VectorCopy(ovaNameAnchors[client].top,top);
    else OVA_PlayerHeadTop(ci,head,top);
    poi->depth=OVA_ProjectPOIAnchor(top,&poi->x,&nameY);
    if(poi->depth<=0.01f) return;
    VectorSubtract(head->origin,cg.refdef.vieworg,delta);
    for(dim=0;dim<3;dim++) {
        lower[dim]=upper[dim]=DotProduct(delta,cg.refdef.viewaxis[dim]);
        for(axis=0;axis<3;axis++) {
            float d=DotProduct(head->axis[axis],cg.refdef.viewaxis[dim]);
            lower[dim]+=ci->ovaHeadBounds[d<0][axis]*d;
            upper[dim]+=ci->ovaHeadBounds[d>=0][axis]*d;
        }
    }
    invNear=1.0f/MAX(1,lower[0]);
    invFar=1.0f/MAX(1,upper[0]);
    rect.left=ovaPoiCenterX-ovaPoiProjX*upper[1]*(upper[1]>=0 ? invNear : invFar);
    rect.right=ovaPoiCenterX-ovaPoiProjX*lower[1]*(lower[1]<0 ? invNear : invFar);
    rect.top=ovaPoiCenterY-ovaPoiProjY*upper[2]*(upper[2]>=0 ? invNear : invFar);
    rect.bottom=ovaPoiCenterY-ovaPoiProjY*lower[2]*(lower[2]<0 ? invNear : invFar);
    if(hasName) {
        float halfName=0.30f*OVA_PLAYER_NAME_HEIGHT*cgs.screenYScale*
            MIN(18,ci->ovaPreparedName.counts[OVA_NAME_STATIC_SLOT]);
        rect.left=MIN(rect.left,poi->x-halfName);
        rect.right=MAX(rect.right,poi->x+halfName);
        rect.top=MIN(rect.top,nameY-OVA_PLAYER_NAME_HEIGHT*cgs.screenYScale);
        rect.bottom=MAX(rect.bottom,nameY);
    }
    poi->head=qtrue;
    poi->bottom=rect.top-ovaPoiGap;
    /* Lower obstacles are checked first as overlapping markers move up. */
    for(i=ovaPoiObstacleCount++;i>0 && ovaPoiObstacles[i-1].top<rect.top;i--)
        ovaPoiObstacles[i]=ovaPoiObstacles[i-1];
    ovaPoiObstacles[i]=rect;
}

static float OVA_ClearPOIObstacles(float x,float bottom,float halfWidth) {
    int i;
    for(i=0;i<ovaPoiObstacleCount;i++) {
        const ovaPoiRect_t *rect=&ovaPoiObstacles[i];
        if(x+halfWidth>rect->left && x-halfWidth<rect->right &&
           bottom>rect->top-ovaPoiGap && bottom-ovaPoiSize<rect->bottom+ovaPoiGap)
            bottom=rect->top-ovaPoiGap;
    }
    return bottom;
}

static void OVA_ProjectTeamPOI(const vec3_t origin,float *x,float *y,qboolean *border) {
    vec3_t delta;
    float front,dx,dy,scale;
    VectorSubtract(origin,cg.refdef.vieworg,delta);
    front=DotProduct(delta,cg.refdef.viewaxis[0]);
    dx=-DotProduct(delta,cg.refdef.viewaxis[1])*ovaPoiProjX;
    dy=-DotProduct(delta,cg.refdef.viewaxis[2])*ovaPoiProjY;
    if(front>0.01f) {
        *x=(ovaPoiCenterX+dx/front)/cgs.screenXScale;
        *y=(ovaPoiCenterY+dy/front)/cgs.screenYScale;
        if(*x>=32 && *x<=608 && *y>=60 && *y<=400){*border=qfalse;return;}
    }
    /* Rear targets use the same left/up bearing without mirroring across the
     * camera plane. Exactly behind has a deterministic bottom marker. */
    dx*=2.0f/cg.refdef.width;
    dy*=2.0f/cg.refdef.height;
    if(fabs(dx)+fabs(dy)<0.001f){dx=0;dy=1;}
    scale=MIN(288.0f/MAX(fabs(dx),0.001f),170.0f/MAX(fabs(dy),0.001f));
    *x=320+dx*scale;*y=230+dy*scale;*border=qtrue;
}

/* Ordinary visible friends still use world depth testing, so this does not
 * grant the server's optional through-wall marker permission. Reuse the same
 * original user POI with a pixel-sized camera-facing world quad;
 * no collision trace or per-player render state. */
static void OVA_QueueWorldFriendArrow(const centity_t *cent) {
    int client=cent->currentState.number;
    if(!ovaPoiProjX || !cgs.media.ovaTeamPOIShader || client<0 || client>=MAX_CLIENTS || client==cg.snap->ps.clientNum)return;
    if(!cg.renderingThirdPerson && OVA_TeamPOIEligible(cent))return;
    if(!ovaPoiPlayers[client].world) ovaPoiWorldSlots[ovaPoiWorldCount++]=client;
    ovaPoiPlayers[client].world=cent;
}

static void OVA_DrawWorldFriendArrow(const ovaPoiPlayer_t *poi) {
    polyVert_t verts[4];
    vec3_t center,anchor;
    float x=poi->x,bottom=poi->bottom,depth=poi->depth,halfWidth,halfHeight;
    /* Q3 front-sided world polys use clockwise screen winding. */
    static const int horizontal[4]={1,-1,-1,1},vertical[4]={1,1,-1,-1};
    int i;
    if(!poi->head) {
        VectorCopy(poi->world->lerpOrigin,anchor);anchor[2]+=48;
        depth=OVA_ProjectPOIAnchor(anchor,&x,&bottom);
        if(depth<=0.01f)return;
        bottom-=OVA_PLAYER_NAME_HEIGHT*cgs.screenYScale+ovaPoiGap;
    }
    bottom=OVA_ClearPOIObstacles(x,bottom,0.5f*ovaPoiSize*OVA_TEAM_POI_ASPECT);
    halfWidth=0.5f*ovaPoiSize*OVA_TEAM_POI_ASPECT*depth/ovaPoiProjX;
    halfHeight=0.5f*ovaPoiSize*depth/ovaPoiProjY;
    VectorMA(cg.refdef.vieworg,depth,cg.refdef.viewaxis[0],center);
    VectorMA(center,(ovaPoiCenterX-x)*depth/ovaPoiProjX,cg.refdef.viewaxis[1],center);
    VectorMA(center,(ovaPoiCenterY-bottom)*depth/ovaPoiProjY+halfHeight,cg.refdef.viewaxis[2],center);
    for(i=0;i<4;i++) {
        VectorMA(center,horizontal[i]*halfWidth,cg.refdef.viewaxis[1],verts[i].xyz);
        VectorMA(verts[i].xyz,vertical[i]*halfHeight,cg.refdef.viewaxis[2],verts[i].xyz);
        verts[i].st[0]=horizontal[i]<0?1:0;
        verts[i].st[1]=vertical[i]<0?1:0;
        verts[i].modulate[0]=verts[i].modulate[1]=verts[i].modulate[2]=255;
        verts[i].modulate[3]=128;
    }
    trap_R_AddPolyToScene(cgs.media.ovaTeamPOIShader,4,verts);
}

void OVA_DrawWorldFriendArrows(void) {
    int i;
    for(i=0;i<ovaPoiWorldCount;i++) OVA_DrawWorldFriendArrow(&ovaPoiPlayers[ovaPoiWorldSlots[i]]);
}

void OVA_DrawTeamPOI(void) {
    int i,client;
    float x,y,iconWidth,iconHeight;
    vec3_t origin;
    vec4_t color={1,1,1,0.5f};
    qboolean border;
    centity_t *cent;
    if(!ovaPoiProjX || cg.renderingThirdPerson ||
       cg.snap->ps.pm_type==PM_INTERMISSION) return;
    iconWidth=ovaPoiSize*OVA_TEAM_POI_ASPECT/cgs.screenXScale;
    iconHeight=ovaPoiSize/cgs.screenYScale;
    for(i=0;i<cg.snap->numEntities;i++) {
        client=cg.snap->entities[i].number;
        if(client<0 || client>=MAX_CLIENTS)continue;
        cent=&cg_entities[client];
        if(!OVA_TeamPOIEligible(cent))continue;
        if(cg_friendHudMarkerMaxDist.integer>0 &&
           Distance(cent->lerpOrigin,cg.refdef.vieworg)>cg_friendHudMarkerMaxDist.value)continue;
        VectorCopy(cent->lerpOrigin,origin);origin[2]+=40;
        OVA_ProjectTeamPOI(origin,&x,&y,&border);
        if(border && !cg_friendHudMarker.integer)continue;
        if(border) {
            const char *arrow=x<=33?"<":x>=607?">":y<=61?"^":"v";
            float width=ovaPoiSize/cgs.screenXScale;
            /* Keep the original bearing and move the full glyph above any
             * teammate name or head intersecting this screen-edge cell. */
            float bottom=OVA_ClearPOIObstacles(x*cgs.screenXScale,
                (y+iconHeight/2)*cgs.screenYScale,0.5f*ovaPoiSize);
            CG_DrawStringExtFloat(x-width/2,bottom/cgs.screenYScale-iconHeight,
                arrow,color,qtrue,qfalse,width,iconHeight,1);
        } else if(cgs.media.ovaTeamPOIShader) {
            const ovaPoiPlayer_t *poi=&ovaPoiPlayers[client];
            if(poi->head) {
                x=poi->x/cgs.screenXScale;
                y=poi->bottom/cgs.screenYScale;
            } else y-=OVA_PLAYER_NAME_HEIGHT+2;
            y=OVA_ClearPOIObstacles(x*cgs.screenXScale,y*cgs.screenYScale,
                0.5f*ovaPoiSize*OVA_TEAM_POI_ASPECT)/cgs.screenYScale;
            trap_R_SetColor(NULL);
            CG_DrawPic(x-iconWidth/2,y-iconHeight,iconWidth,iconHeight,cgs.media.ovaTeamPOIShader);
        }
    }
}
