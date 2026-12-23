#define	MAX_MARK_FRAGMENTS	128
/* Returns +1 for a successful start, -1 for a genuine matching end,
 * zero for repeats, stale messages and pregame rescheduling. */
int OVA_VisualTransition(ovaVisualLifecycle_t *state, int id, int active) {
    if (id <= 0) return 0;
    if (active) {
        if (id <= state->completedRoundId) return 0;
        if (state->active && id <= state->roundId) return 0;
        state->roundId = id;
        state->active = 1;
        return 1;
    }
    if (!state->active || id != state->roundId) return 0;
    state->completedRoundId = id;
    state->active = 0;
    state->pendingEnd = id;
    return -1;
}
int OVA_VisualSpawnScope(const ovaVisualLifecycle_t *state, int transient) {
    if (transient) return OVA_SCOPE_TRANSIENT;
    return state->active || state->pendingEnd ? OVA_SCOPE_ROUND : OVA_SCOPE_WARMUP;
}
int OVA_VisualCleanupComplete(ovaVisualLifecycle_t *state) {
    int id=state->pendingEnd;
    if(!id)return 0;
    state->pendingEnd=0;
    state->cleanups++;
    return id;
}
/* Round history uses separate O(1) pools. Visibility is cached per BSP cluster;
 * hidden history is not traversed and round history has no timer/fade work. */
#define OVA_BLOOD_DECAL_SCALE 4.5f
#define OVA_POOL_SCALE 2.65f
static qhandle_t ovaUserBloodMarks[8];
static qhandle_t ovaWetBloodMarks[3];
static int ovaBloodMarkCount,ovaPoolProjection;
static unsigned int ovaMarkGeneration;
static struct {
    const markPoly_t *mark;
    unsigned int generation;
} ovaPoolFragments[MAX_MARK_FRAGMENTS];
static int ovaPoolFragmentCount;
static int ovaGrowingPools[32];
/* Only the immediately preceding matching projection may supply a ceiling
 * parent. Rejected projections clear this handoff before doing any work. */
static const markPoly_t *ovaCeilingParent;
static vec3_t ovaCeilingParentPoint,ovaCeilingParentNormal;
static int ovaCeilingParentTime;
const markPoly_t *OVA_ConsumeCeilingBloodParent(const vec3_t point,const vec3_t normal) {
    const markPoly_t *parent=ovaCeilingParent;
    ovaCeilingParent=NULL;
    if(ovaCeilingParentTime!=cg.time || !VectorCompare(point,ovaCeilingParentPoint) ||
       !VectorCompare(normal,ovaCeilingParentNormal))return NULL;
    return parent;
}
markPoly_t cg_markPolys[MAX_MARK_POLYS];
/* IDs are slot+1 and zero is empty. A negative previous link is a parent ID. */
static struct {int head,next,previous;} ovaBloodRunLinks[MAX_MARK_POLYS];
ovaVisualLifecycle_t ovaVisualLifecycle;
#include "ova_rx09210_blood_source.inc"
#include "ova_beta092_blood_flow.inc"
static markPoly_t ovaMarkLists[3];
static markPoly_t *ovaMarkFree[3];
typedef struct {
    markPoly_t *head;
    int next, prev, viewCluster, visible;
} ovaMarkCluster_t;
static ovaMarkCluster_t ovaMarkClusters[OVA_CLUSTER_LIMIT+1];
static int ovaFirstMarkCluster=-1;
static int ovaMarkCount[3], ovaMarkPeak[3];
static int ovaMarkPriorityThreshold;
static unsigned int ovaRoundMarkRecycles, ovaWarmMarkRecycles;
static int ovaPregameDecalPhase;
static unsigned int ovaWarmupEffectCandidates[OVA_WARMUP_EFFECT_COUNT];

void OVA_ResetWarmupEffects(void) {
    memset(ovaWarmupEffectCandidates,0,sizeof(ovaWarmupEffectCandidates));
}

qboolean OVA_AdmitWarmupEffect(ovaWarmupEffect_t effect) {
    if(!cg.warmup || !cgs.ovaClanArenaProfile)
        return qtrue;
    /* Start each category with three rejections. One admitted candidate per
     * four, without rounding up small groups or coupling their budgets. */
    if (effect == OVA_WARMUP_BLOOD_MARK)
        return (ovaWarmupEffectCandidates[effect]++ & 1u) == 0;
    return (++ovaWarmupEffectCandidates[effect] & 3u) == 0;
}

static qboolean OVA_UsePregameDecalLimit(void) {
    return cgs.gametype != GT_RACE && cg.warmup != 0 && !ovaVisualLifecycle.roundId;
}

static qboolean OVA_AdmitPregameDecal(void) {
    /* Admit two of each three whole impact projections without using RNG. */
    if (!OVA_UsePregameDecalLimit()) return qtrue;
    if (++ovaPregameDecalPhase < 3) return qtrue;
    ovaPregameDecalPhase = 0;
    return qfalse;
}

static void OVA_LinkMarkCluster(markPoly_t *mark, const vec3_t point) {
    int cluster=trap_OVA_PointCluster(point)+1;
    ovaMarkCluster_t *bucket;
    if(cluster<0 || cluster>OVA_CLUSTER_LIMIT)cluster=0;
    bucket=&ovaMarkClusters[cluster];
    if(!bucket->head) {
        bucket->prev=-1;bucket->next=ovaFirstMarkCluster;
        if(ovaFirstMarkCluster>=0)ovaMarkClusters[ovaFirstMarkCluster].prev=cluster;
        ovaFirstMarkCluster=cluster;
        bucket->viewCluster=-999999;
    }
    mark->ovaCluster=cluster;mark->ovaClusterPrev=NULL;
    mark->ovaClusterNext=bucket->head;
    if(bucket->head)bucket->head->ovaClusterPrev=mark;
    bucket->head=mark;
}
void CG_FreeMarkPoly(markPoly_t *mark) {
    ovaMarkCluster_t *bucket;
    int scope=mark->ovaScope;
    if(!mark->prevMark)CG_Error("CG_FreeMarkPoly: not active");
    /* Children are linked at admission, so removal costs only actual children.
     * No frame-time parent checks or pool-wide orphan scans. Runs are one level
     * deep: their paint path cannot start a new source. */
    {
        int slot=(int)(mark-cg_markPolys),previous=ovaBloodRunLinks[slot].previous;
        int next=ovaBloodRunLinks[slot].next;
        if(previous) {
            /* Negative previous points to the parent's head; positive to a sibling. */
            if(previous<0)ovaBloodRunLinks[-previous-1].head=next;
            else ovaBloodRunLinks[previous-1].next=next;
            if(next)ovaBloodRunLinks[next-1].previous=previous;
            ovaBloodRunLinks[slot].previous=ovaBloodRunLinks[slot].next=0;
        }
        while(ovaBloodRunLinks[slot].head)
            CG_FreeMarkPoly(&cg_markPolys[ovaBloodRunLinks[slot].head-1]);
    }
    if(ovaBloodRunParent==mark)ovaBloodRunParent=NULL;
    if(mark->ovaFlags & OVA_MARK_BLOOD) {
        OVA_StopBloodRunsForMark(mark);
        OVA_StopCeilingBleedsForMark(mark);
        if(ovaCeilingParent==mark)ovaCeilingParent=NULL;
        ovaBloodMarkCount--;
    }
    mark->prevMark->nextMark=mark->nextMark;
    mark->nextMark->prevMark=mark->prevMark;
    if(mark->ovaCluster>=0) {
        bucket=&ovaMarkClusters[mark->ovaCluster];
        if(mark->ovaClusterPrev)mark->ovaClusterPrev->ovaClusterNext=mark->ovaClusterNext;
        else bucket->head=mark->ovaClusterNext;
        if(mark->ovaClusterNext)mark->ovaClusterNext->ovaClusterPrev=mark->ovaClusterPrev;
        if(!bucket->head) {
            if(bucket->prev>=0)ovaMarkClusters[bucket->prev].next=bucket->next;
            else ovaFirstMarkCluster=bucket->next;
            if(bucket->next>=0)ovaMarkClusters[bucket->next].prev=bucket->prev;
        }
    }
    mark->prevMark=NULL;mark->ovaCluster=-1;
    mark->nextMark=ovaMarkFree[scope];ovaMarkFree[scope]=mark;
    ovaMarkCount[scope]--;
}
static void OVA_ClearMarkScope(int scope) {
    markPoly_t *head=&ovaMarkLists[scope];
    while(head->prevMark!=head)CG_FreeMarkPoly(head->prevMark);
}
void CG_InitMarkPolys(void) {
    char rendererLimit[32];
    int scope,i,start=0;
    int capacity[3]={OVA_MARK_TRANSIENT_CAPACITY,OVA_MARK_WARMUP_CAPACITY,OVA_MARK_ROUND_CAPACITY};
    static const char *bloodNames[8]={"ova/blood/user_01","ova/blood/user_02","ova/blood/user_03","ova/blood/user_04","ova/blood/user_05","ova/blood/user_06","ova/blood/user_07","ova/blood/user_08"};
    ovaCeilingParent=NULL;OVA_StopCeilingBleedsForMark(NULL);
    for(i=0;i<8;i++) {
        ovaUserBloodMarks[i]=trap_R_RegisterShader(bloodNames[i]);
        if(i<3)ovaWetBloodMarks[i]=trap_R_RegisterShader(va("ova/blood/wet_pool_%02i",i+1));
    }
    memset(cg_markPolys,0,sizeof(cg_markPolys));ovaMarkGeneration=0;ovaPoolFragmentCount=0;
    ovaBloodMarkCount=ovaPoolProjection=0;memset(ovaGrowingPools,0,sizeof(ovaGrowingPools));
    memset(ovaBloodRuns,0,sizeof(ovaBloodRuns));ovaBloodRunCursor=0;ovaBloodRunLatestEnd=ovaBloodRunProjection=0;ovaBloodRunParent=NULL;
    memset(ovaBloodRunLinks,0,sizeof(ovaBloodRunLinks));
    ovaBloodRunStarts=ovaBloodRunFull=ovaBloodRunEdges=ovaBloodRunPaints=ovaBloodRunFloors=0;
    memset(ovaMarkClusters,0,sizeof(ovaMarkClusters));ovaFirstMarkCluster=-1;
    memset(ovaMarkCount,0,sizeof(ovaMarkCount));memset(ovaMarkPeak,0,sizeof(ovaMarkPeak));
    ovaRoundMarkRecycles=ovaWarmMarkRecycles=0;
    trap_Cvar_VariableStringBuffer("r_maxpolys",rendererLimit,sizeof(rendererLimit));
    ovaMarkPriorityThreshold=MAX(1,atoi(rendererLimit)/2);
    trap_Cvar_VariableStringBuffer("r_maxpolyverts",rendererLimit,sizeof(rendererLimit));
    ovaMarkPriorityThreshold=MIN(ovaMarkPriorityThreshold,MAX(1,atoi(rendererLimit)/8));
    ovaPregameDecalPhase=0;
    OVA_ResetWarmupEffects();
    for(scope=0;scope<3;scope++) {
        ovaMarkLists[scope].nextMark=ovaMarkLists[scope].prevMark=&ovaMarkLists[scope];
        ovaMarkFree[scope]=&cg_markPolys[start];
        for(i=start;i<start+capacity[scope];i++) {
            cg_markPolys[i].ovaScope=scope;cg_markPolys[i].ovaCluster=-1;
            cg_markPolys[i].nextMark=i+1<start+capacity[scope]?&cg_markPolys[i+1]:NULL;
        }
        start+=capacity[scope];
    }
}
static markPoly_t *CG_AllocMark(int transient) {
    int scope=OVA_VisualSpawnScope(&ovaVisualLifecycle,transient);
    markPoly_t *mark,*head=&ovaMarkLists[scope];
    if(!ovaMarkFree[scope] ||
       (scope==OVA_SCOPE_WARMUP && ovaMarkCount[scope]>=(2*OVA_MARK_WARMUP_CAPACITY+2)/3 &&
        OVA_UsePregameDecalLimit())) {
        if(scope==OVA_SCOPE_ROUND)ovaRoundMarkRecycles++;
        if(scope==OVA_SCOPE_WARMUP)ovaWarmMarkRecycles++;
        CG_FreeMarkPoly(head->prevMark);
    }
    mark=ovaMarkFree[scope];ovaMarkFree[scope]=mark->nextMark;
    memset(mark,0,sizeof(*mark));mark->ovaScope=scope;mark->ovaCluster=-1;
    mark->ovaGeneration=++ovaMarkGeneration;if(!mark->ovaGeneration)mark->ovaGeneration=++ovaMarkGeneration;
    mark->nextMark=head->nextMark;mark->prevMark=head;
    head->nextMark->prevMark=mark;head->nextMark=mark;
    ovaMarkCount[scope]++;ovaMarkPeak[scope]=MAX(ovaMarkPeak[scope],ovaMarkCount[scope]);
    return mark;
}
/* New warmup impacts must not disappear behind old history at the configured
 * blood cap. Evict only warmup blood, preserving round and transient policy. */
static qboolean OVA_AdmitBloodMark(void) {
    markPoly_t *head=&ovaMarkLists[OVA_SCOPE_WARMUP],*mark;
    int limit=(int)OVA_GS(MAX_DECALS);
    /* The user cap belongs to warmup only. Round history is bounded by its
     * existing dedicated pool and is cleared at the round boundary. */
    if(OVA_VisualSpawnScope(&ovaVisualLifecycle,0)==OVA_SCOPE_ROUND)return qtrue;
    if(limit<=0)return qfalse;
    /* Use the configured warmup budget. One projected stain can occupy
     * several BSP fragments, particularly at stairs and wall corners. */
    if(ovaBloodMarkCount<limit)return qtrue;
    if(OVA_VisualSpawnScope(&ovaVisualLifecycle,0)!=OVA_SCOPE_WARMUP)return qfalse;
    while(ovaBloodMarkCount>=limit) {
        for(mark=head->prevMark;mark!=head && !(mark->ovaFlags & OVA_MARK_BLOOD);mark=mark->prevMark){}
        if(mark==head)return qfalse;
        CG_FreeMarkPoly(mark);ovaWarmMarkRecycles++;
    }
    return qtrue;
}
static void OVA_CompleteVisualRound(void) {
    int roundId=OVA_VisualCleanupComplete(&ovaVisualLifecycle);
    if(roundId) {
        memset(cg.muzzleBlood,0,sizeof(cg.muzzleBlood));
        memset(cg.ovaGauntletStain,0,sizeof(cg.ovaGauntletStain));
        OVA_ClearMarkScope(OVA_SCOPE_ROUND);
        OVA_ClearPhysicalScope(OVA_SCOPE_ROUND);
        if(cg_debugEvents.integer)CG_Printf("OVA VISUAL ROUND END %i: cleanup %u\n",roundId,ovaVisualLifecycle.cleanups);
    }
}
void OVA_SetVisualRound(int roundId,int active) {
    int transition;
    /* Reliable commands precede the final snapshot's weapon events. Finish
     * that event batch before clearing, so its last impact cannot reappear
     * as a warmup mark immediately after the end command. */
    if(active && roundId>ovaVisualLifecycle.completedRoundId && ovaVisualLifecycle.pendingEnd)
        OVA_CompleteVisualRound();
    transition=OVA_VisualTransition(&ovaVisualLifecycle,roundId,active);
    if(transition>0) {
        memset(cg.ovaGauntletStain,0,sizeof(cg.ovaGauntletStain));
        memset(cg.muzzleBlood,0,sizeof(cg.muzzleBlood));
        cg.ovaGauntletRound=roundId;
        OVA_ClearMarkScope(OVA_SCOPE_WARMUP);
        OVA_ClearPhysicalScope(OVA_SCOPE_WARMUP);
    }
}
void OVA_PrintVisualStats(void) {
    CG_Printf("OVA VISUAL STATS time=%i round=%i active=%i cleanup=%u marks(warm/round/transient)=%i/%i/%i peak=%i/%i/%i roundRecycled=%u warmRecycled=%u\n",
        cg.time,ovaVisualLifecycle.roundId,ovaVisualLifecycle.active,ovaVisualLifecycle.cleanups,
        ovaMarkCount[1],ovaMarkCount[2],ovaMarkCount[0],ovaMarkPeak[1],ovaMarkPeak[2],ovaMarkPeak[0],
        ovaRoundMarkRecycles,ovaWarmMarkRecycles);
    OVA_PrintPhysicalStats();
    OVA_PrintBloodParticleStats();
    CG_Printf("OVA WARMUP FX candidates bloodParticles=%u bloodMarks=%u weaponMarks=%u explosionMarks=%u\n",
        ovaWarmupEffectCandidates[OVA_WARMUP_BLOOD_PARTICLE],
        ovaWarmupEffectCandidates[OVA_WARMUP_BLOOD_MARK],ovaWarmupEffectCandidates[OVA_WARMUP_WEAPON_MARK],
        ovaWarmupEffectCandidates[OVA_WARMUP_EXPLOSION_MARK]);
    CG_Printf("OVA BLOOD FLOW starts=%u full=%u edges=%u paints=%u floors=%u\n",
        ovaBloodRunStarts,ovaBloodRunFull,ovaBloodRunEdges,ovaBloodRunPaints,ovaBloodRunFloors);
}

qboolean OVA_IsBloodMark(qhandle_t shader) {
    int i;
    if(!shader)return qfalse;
    if(shader==cgs.media.bloodMarkShader || shader==cgs.media.lbldShader1 || shader==cgs.media.lbldShader2)return qtrue;
    for(i=0;i<8;i++)if(shader==ovaUserBloodMarks[i] || (i<3 && shader==ovaWetBloodMarks[i]))return qtrue;
    return qfalse;
}
void OVA_ClearMarksByKind(int blood) {
    int scope;
    markPoly_t *head,*mark,*next;
    for(scope=0;scope<=2;scope++) {
        head=&ovaMarkLists[scope];
        for(mark=head->nextMark;mark!=head;mark=next) {
            next=mark->nextMark;
            if((OVA_IsBloodMark(mark->markShader)?1:0)==blood)CG_FreeMarkPoly(mark);
        }
    }
}
#define	MAX_MARK_POINTS		384

#include "cg_mark_support.h"

/* Only a flat, non-rendered world collision floor may bridge a larger gap.
 * A playerclip alone is already excluded by CONTENTS_SOLID. */
float OVA_VisibleFloorReach(const vec3_t origin,const vec3_t normal) {
    trace_t support;
    vec3_t start,end;
    if(normal[2]<.99f)return 4.0f;
    VectorCopy(origin,start);start[2]+=1;
    VectorCopy(origin,end);end[2]-=1;
    CG_Trace(&support,start,NULL,NULL,end,-1,CONTENTS_SOLID);
    if(!support.startsolid && !support.allsolid && support.fraction<1 &&
       support.entityNum==ENTITYNUM_WORLD && support.plane.normal[2]>.99f &&
       (support.surfaceFlags&SURF_NODRAW) && !(support.surfaceFlags&SURF_SKY))return 16.25f;
    return 4.0f;
}

static int OVA_ImpactMark( qhandle_t markShader, const vec3_t origin, const vec3_t dir,
				   float orientation, float red, float green, float blue, float alpha,
				   float radius, qboolean temporary, int opacity, qboolean physicalContact ) {
	vec3_t			axis[3];
	float			texCoordScale, originalRadius;
	vec3_t			originalPoints[4];
	byte			colors[4];
	int				i, j;
	int				numFragments;
	markFragment_t	markFragments[MAX_MARK_FRAGMENTS], *mf;
	vec3_t			markPoints[MAX_MARK_POINTS];
	vec3_t			projection;
    int admitted=0;
    float bloodRunRadius=0, bestWallArea=0;
    markPoly_t *bloodRunMark=NULL, *ceilingMark=NULL;
    unsigned int bloodRunSeed=0, wallGeneration=0;
    qboolean blood=OVA_IsBloodMark(markShader);
    qboolean floorBlood=blood && dir[2]>.65f;
    float floorReach=2.0f;
    vec3_t maskCenter;
    const markPoly_t *flowParent=ovaBloodRunParent;
    unsigned int flowGeneration=flowParent?flowParent->ovaGeneration:0;
    if(ovaBloodRunProjection && !OVA_BloodSourceAlive(flowParent,flowGeneration,1))return admitted;
    ovaCeilingParent=NULL;
    if (ovaPoolProjection) ovaPoolFragmentCount=0;

	if ( blood ? (!cg_gore.integer || !cg_bloodDecals.integer) : (!cg_addMarks.integer && !(temporary && markShader && markShader==cgs.media.shadowMarkShader)) ) {
		return admitted;
	}

    if(!blood && !temporary) {
        if(cg_effectOpacity[OVA_OPACITY_MARKS]<=0)return admitted;
        radius*=cg_effectScale[OVA_OPACITY_MARKS];
    }

    /* Preserve the previous pregame projection policy. Apply the new
     * fraction to candidates it would have admitted, before BSP clipping.
     * Blood flow projections use their own previous parent validation. */
    /* Each bullet impact has a visible mark even during warmup. The fixed
     * mark pool and cg_marks still bound its lifetime and cost. */
    if(!temporary && !physicalContact && opacity != OVA_OPACITY_LIGHTNING + 1 &&
       !(markShader && (markShader==cgs.media.bulletMarkShader || markShader==cgs.media.qlBulletMarkShader))) {
        if(!blood && !ovaBloodRunProjection && !OVA_AdmitPregameDecal())
            return admitted;
        if(cg.warmup && cgs.ovaClanArenaProfile) {
            ovaWarmupEffect_t effect=OVA_WARMUP_WEAPON_MARK;
            if(blood)
                effect=OVA_WARMUP_BLOOD_MARK;
            else if(markShader==cgs.media.ovaRocketMarkShader || markShader==cgs.media.burnMarkShader)
                effect=OVA_WARMUP_EXPLOSION_MARK;
            if(!OVA_AdmitWarmupEffect(effect))
                return admitted;
        }
    }

    /* Reuse existing blood projection, quotas and round lifetime. Selection
     * happens once per impact, never during mark drawing. */
    if(blood) {
        unsigned int sample=(unsigned int)rand();
        /* Large deposits form below resting pieces. Impacts break up at
         * the rim instead of stamping a dense round pool onto a wall. */
        const unsigned int shape=physicalContact && !ovaPoolProjection ? 1+sample%6 : sample%8;
        qhandle_t selected=ovaUserBloodMarks[shape];
        /* Keep the shape and coverage while constraining the colour range.
         * Highlights baked into wet textures use a darker base than splashes. */
        static const float wine[8][3]={
            {0.49f,0.082f,0.088f},{0.57f,0.099f,0.105f},
            {0.43f,0.068f,0.074f},{0.62f,0.116f,0.121f},
            {0.39f,0.059f,0.066f},{0.54f,0.088f,0.095f},
            {0.46f,0.072f,0.081f},{0.59f,0.104f,0.112f}
        };
        const int wet=ovaPoolProjection || ovaBloodRunProjection;
        unsigned int tone=(sample/8)%8;
        /* Only these three round textures have matching coverage tables.
         * Do not pick a new splatter shape for every bead of one rivulet. */
        if(wet)selected=ovaWetBloodMarks[ovaBloodRunProjection?flowGeneration%3:sample%3];
        if(!temporary && !ovaPoolProjection && !ovaBloodRunProjection && radius>=4 && fabs(dir[2])<.65f)
            {bloodRunRadius=radius;bloodRunSeed=sample;}
        /* User-selected set is exclusive: a missing handle emits no mark,
         * never an OA/QL/old-image fallback. Package QA requires all eight. */
        if(!selected)return admitted;
        markShader=selected;
        /* Neutral derivatives retain original red detail and alpha.
         * Cache this one impact color on all its fragments; no draw-time RNG. */
        if(wet) {
            /* Wet masks have neutral RGB near 210, dry marks near 50.
             * Match reflected light, including when many pools overlap. */
            red=ovaBloodRunProjection?.154f:.142f+.004f*tone;
            green=.020f;blue=.026f;
            alpha=ovaBloodRunProjection?.75f:.88f;
        } else {
            red=wine[tone][0];green=wine[tone][1];blue=wine[tone][2];
            alpha=.80f;
        }
        radius*=ovaPoolProjection ? OVA_POOL_SCALE : OVA_BLOOD_DECAL_SCALE;
    }

	if ( radius <= 0 ) {
		CG_Error( "CG_ImpactMark called with <= 0 radius" );
	}

	//if ( markTotal >= MAX_MARK_POLYS ) {
	//	return admitted;
	//}

	// create the texture axis
	VectorNormalize2( dir, axis[0] );
	PerpendicularVector( axis[1], axis[0] );
	if (cg_leiEnhancement.integer && !blood) // LEILEI HACK HACK HACK - don't spin atlas variated particles (for consistent lighting on the texture)
	orientation = 90; 
	
	RotatePointAroundVector( axis[2], axis[0], axis[1], orientation );
	CrossProduct( axis[0], axis[2], axis[1] );

	texCoordScale = 0.5 * 1.0 / radius;

	// create the full polygon
	for ( i = 0 ; i < 3 ; i++ ) {
		originalPoints[0][i] = origin[i] - radius * axis[1][i] - radius * axis[2][i];
		originalPoints[1][i] = origin[i] + radius * axis[1][i] - radius * axis[2][i];
		originalPoints[2][i] = origin[i] + radius * axis[1][i] + radius * axis[2][i];
		originalPoints[3][i] = origin[i] - radius * axis[1][i] + radius * axis[2][i];
	}

	// get the fragments
	if(floorBlood)floorReach=OVA_VisibleFloorReach(origin,axis[0]);
	VectorScale( dir, floorBlood?-floorReach:(ovaBloodRunProjection?-1:-20), projection );
	numFragments = trap_CM_MarkFragments( 4, (void *)originalPoints,
					projection, MAX_MARK_POINTS, markPoints[0],
					MAX_MARK_FRAGMENTS, markFragments );

    if (numFragments<=0 || numFragments>MAX_MARK_FRAGMENTS) return admitted;
    originalRadius = radius;
    VectorCopy(origin, maskCenter);
    if (!temporary) {
        /* Preserve the verified invisible support floor exception and the
         * narrow reach of existing rivulets. Never re-fit growing pool UVs. */
        numFragments=CG_MarkSupport(numFragments,markFragments,markPoints,origin,axis[0],
            ovaBloodRunProjection?.32f:floorReach, floorBlood || ovaBloodRunProjection,
            (blood && !ovaPoolProjection && !ovaBloodRunProjection) ||
            (markShader && (markShader==cgs.media.burnMarkShader ||
                            markShader==cgs.media.ovaRocketMarkShader)),
            blood && !ovaPoolProjection && !ovaBloodRunProjection && fabs(axis[0][2])<.65f,
            maskCenter,&radius);
        if(!numFragments)return admitted;
        texCoordScale=.5f/radius;
    }

	colors[0] = red * 255;
	colors[1] = green * 255;
	colors[2] = blue * 255;
	colors[3] = alpha * 255;

	for ( i = 0, mf = markFragments ; i < numFragments ; i++, mf++ ) {
		polyVert_t	*v;
		polyVert_t	verts[MAX_VERTS_ON_POLY];
		markPoly_t	*mark;

        if (mf->numPoints<3 || mf->numPoints>MAX_VERTS_ON_POLY ||
            mf->firstPoint<0 || mf->firstPoint>MAX_MARK_POINTS-mf->numPoints)continue;
		for ( j = 0, v = verts ; j < mf->numPoints ; j++, v++ ) {
			vec3_t		delta;

			VectorCopy( markPoints[mf->firstPoint + j], v->xyz );

			VectorSubtract( v->xyz, maskCenter, delta );
			v->st[0] = 0.5 + DotProduct( delta, axis[1] ) * texCoordScale;
			v->st[1] = 0.5 + DotProduct( delta, axis[2] ) * texCoordScale;
			memcpy(v->modulate,colors,sizeof(colors));
		}

        if (radius < originalRadius) {
            mf->numPoints = CG_ClipStain(verts,mf->numPoints);
            if (mf->numPoints < 3) continue;
        }
		// if it is a temporary (shadow) mark, add it immediately and forget about it
		if ( temporary ) {
			trap_R_AddPolyToScene( markShader, mf->numPoints, verts );
			continue;
		}

		// otherwise save it persistantly
        if(blood && !OVA_AdmitBloodMark())continue;
		mark = CG_AllocMark(markShader == cgs.media.energyMarkShader || markShader == cgs.media.ovaSoftEnergyContactShader || markShader == cgs.media.ovaPlasmaContactShader);
        if(!mark)continue;
        if(ovaBloodRunProjection) {
            /* Admission may evict the old source and reuse the same slot. */
            if(ovaBloodRunParent!=flowParent || flowParent->ovaGeneration!=flowGeneration ||
               !flowParent->prevMark || mark->ovaScope!=flowParent->ovaScope) {
                CG_FreeMarkPoly(mark);return admitted;
            }
            {
                int child=(int)(mark-cg_markPolys),parent=(int)(flowParent-cg_markPolys);
                int first=ovaBloodRunLinks[parent].head;
                ovaBloodRunLinks[child].next=first;ovaBloodRunLinks[child].previous=-parent-1;
                if(first)ovaBloodRunLinks[first-1].previous=child+1;
                ovaBloodRunLinks[parent].head=child+1;
            }
        }
        mark->ovaEffectOpacity=opacity;
        mark->ovaFlags=(blood ? OVA_MARK_BLOOD : 0) | (ovaPoolProjection ? OVA_MARK_POOL : 0);
        if(blood)ovaBloodMarkCount++;
		mark->time = ovaBloodRunProjection?flowParent->time:cg.time;
		mark->markShader = markShader;
		mark->numVerts = mf->numPoints;
		mark->alpha = alpha;
		memcpy( mark->verts, verts, mf->numPoints * sizeof( verts[0] ) );
		if (physicalContact || blood) {
			/* A clipped fragment across a BSP seam belongs to its own visible leaf. */
			VectorClear(projection);
			for (j = 0; j < mark->numVerts; ++j)
				VectorAdd(projection, mark->verts[j].xyz, projection);
			VectorScale(projection, 1.0f / mark->numVerts, projection);
			VectorMA(projection, 1.5f, axis[0], projection);
		} else {
			VectorMA(origin,1.5f,dir,projection);
		}
        OVA_LinkMarkCluster(mark,projection);
        admitted++;
        if (blood && ovaPoolProjection) {
            ovaPoolFragments[ovaPoolFragmentCount].mark=mark;
            ovaPoolFragments[ovaPoolFragmentCount++].generation=mark->ovaGeneration;
        }
        if (blood && dir[2]<=-.65f) ceilingMark=mark;
        if (blood && bloodRunRadius>0) {
            float area=0;
            qboolean onWall=qtrue;
            for (j=0; j<mf->numPoints; ++j) {
                vec3_t offset;
                VectorSubtract(verts[j].xyz,origin,offset);
                if (fabs(DotProduct(offset,dir))>.75f) { onWall=qfalse;break; }
                if (j>1) {
                    vec3_t a,b,cross;
                    VectorSubtract(verts[j-1].xyz,verts[0].xyz,a);
                    VectorSubtract(verts[j].xyz,verts[0].xyz,b);
                    CrossProduct(a,b,cross);
                    area+=fabs(DotProduct(cross,dir));
                }
            }
            if (onWall && area>bestWallArea) {
                bestWallArea=area;
                bloodRunMark=mark;
                wallGeneration=mark->ovaGeneration;
            }
        }
	}
    /* A rejected parent must not leave an orphan flow. Size-dependent runs
     * start inside an actually admitted clipped polygon, sharing old quotas. */
    if (bloodRunMark && OVA_BloodSourceAlive(bloodRunMark,wallGeneration,1))
        OVA_StartWallBloodRuns(bloodRunMark,dir,
            MIN(bloodRunRadius,.125f*sqrt(.5f*bestWallArea)),bloodRunSeed);
    if(ceilingMark && !temporary && !ovaPoolProjection && !ovaBloodRunProjection) {
        ovaCeilingParent=ceilingMark;ovaCeilingParentTime=cg.time;
        VectorCopy(origin,ovaCeilingParentPoint);VectorCopy(dir,ovaCeilingParentNormal);
    }
    return admitted;
}



/* Grow the already clipped polygons in place; no stacked replacement marks,
 * no repeated BSP projection and no source material imported from Doom. */
void OVA_BloodPool(const vec3_t point,const vec3_t normal,float radius) {
    int i;vec3_t top,end;trace_t tr;
    if(!cg_gore.integer || !cg_bloodDecals.integer || !OVA_GS(POOLS) || normal[2]<0.85f)return;
    VectorMA(point,2,normal,top);VectorMA(point,-2,normal,end);
    CG_Trace(&tr,top,NULL,NULL,end,-1,CONTENTS_SOLID);
    if(tr.fraction>=1 || tr.startsolid || tr.allsolid || tr.entityNum!=ENTITYNUM_WORLD || tr.plane.normal[2]<0.85f ||
       (tr.surfaceFlags&SURF_SKY) ||
       ((tr.surfaceFlags&(SURF_NOMARKS|SURF_NODRAW)) &&
        !((tr.surfaceFlags&SURF_NODRAW) && (tr.contents&CONTENTS_SOLID))) ||
       (CG_PointContents(top,-1)&(CONTENTS_WATER|CONTENTS_LAVA|CONTENTS_SLIME|CONTENTS_NODROP)))return;
    if(OVA_VisualSpawnScope(&ovaVisualLifecycle,0)==OVA_SCOPE_WARMUP) {
        for(i=0;i<32;i++)if(ovaGrowingPools[i]<=cg.time)break;
        if(i==32)return;
        ovaGrowingPools[i]=cg.time+OVA_PoolDuration();
    }
    ovaPoolProjection=1;
    CG_ImpactMark(cgs.media.bloodMarkShader,tr.endpos,tr.plane.normal,(float)(cg.time%360),1,1,1,0.8f,qtrue,radius,qfalse);
    ovaPoolProjection=0;
    /* Terminal beads cannot start a chain of new pools down a staircase. */
    if(radius>1.0f)OVA_PoolEdgeRuns(tr.endpos,tr.plane.normal,radius*OVA_POOL_SCALE);
}
static void OVA_ExpireMarkScope(int scope,int lifetime) {
    markPoly_t *head=&ovaMarkLists[scope];
    while(head->prevMark!=head && cg.time-head->prevMark->time>=lifetime)
        CG_FreeMarkPoly(head->prevMark);
}
/* Existing renderer multi-poly syscall, consecutive compatible marks only.
 * Preserve submission order, per-poly fog/bounds and every authored vertex.
 * Fixed scratch storage: no allocation, no shader/pass or quality change. */
#define OVA_MARK_BATCH_POLYS 32
static polyVert_t ovaMarkBatch[OVA_MARK_BATCH_POLYS*MAX_VERTS_ON_POLY];
static int ovaMarkBatchCount,ovaMarkBatchVerts;
static qhandle_t ovaMarkBatchShader;
static void OVA_FlushMarkBatch(void) {
    if(!ovaMarkBatchCount)return;
    trap_R_AddPolysToScene(ovaMarkBatchShader,ovaMarkBatchVerts,ovaMarkBatch,ovaMarkBatchCount);
    ovaMarkBatchCount=0;
}
void CG_GibImpactMark(qhandle_t shader,const vec3_t origin,const vec3_t normal,float angle,float radius) {
    OVA_ImpactMark(shader,origin,normal,angle,1,1,1,1,radius,qfalse,0,qtrue);
}
void CG_ImpactMark(qhandle_t shader, const vec3_t origin, const vec3_t normal,
        float angle, float red, float green, float blue, float alpha,
        qboolean alphaFade, float radius, qboolean temporary) {
    (void)alphaFade;
    OVA_ImpactMark(shader, origin, normal, angle, red, green, blue, alpha, radius, temporary, 0, qfalse);
}

qboolean CG_WeaponImpactMark(qhandle_t shader, const vec3_t origin, const vec3_t normal, qboolean alphaFade, float radius) {
    const int admitted = OVA_ImpactMark(shader,origin,normal,random()*360,1,1,1,1,radius,qfalse,0,qtrue);
    (void)alphaFade;
    if (cg_debugEvents.integer)
        CG_Printf("OVA WEAPON MARK radius=%.1f fragments=%i\n", radius, admitted);
    return admitted > 0;
}

void CG_EnergyContactMark(qhandle_t shader, const vec3_t origin, const vec3_t normal,
        float angle, float red, float green, float blue, float radius, int opacity) {
    OVA_ImpactMark(shader, origin, normal, angle, red, green, blue, 1, radius, qfalse, opacity + 1, qtrue);
}

static polyVert_t *OVA_BatchMark(qhandle_t shader,int count,const polyVert_t *verts) {
    polyVert_t *dest;
    if(count<3 || count>MAX_VERTS_ON_POLY)return NULL;
    if(ovaMarkBatchCount && (shader!=ovaMarkBatchShader || count!=ovaMarkBatchVerts ||
       ovaMarkBatchCount==OVA_MARK_BATCH_POLYS))OVA_FlushMarkBatch();
    ovaMarkBatchShader=shader;ovaMarkBatchVerts=count;
    dest=ovaMarkBatch+ovaMarkBatchCount*count;
    memcpy(dest,verts,count*sizeof(*verts));
    ovaMarkBatchCount++;
    return dest;
}
static qboolean OVA_MarkClusterVisible(int index, int viewCluster) {
    ovaMarkCluster_t *bucket = &ovaMarkClusters[index];
    if(bucket->viewCluster!=viewCluster) {
        bucket->viewCluster=viewCluster;
        bucket->visible=index==0 || trap_OVA_ClusterVisible(viewCluster,index-1);
    }
    return bucket->visible;
}

static void OVA_SubmitMark(markPoly_t *mark, qboolean drawBlood, qboolean drawOther,
                           int warmupLifetime, int warmupFade) {
    int remaining, i;
    polyVert_t *submitted;
    /* Admission already caches this immutable classification. Avoid an
     * eight-handle shader search for every retained mark, every frame. */
    if((mark->ovaFlags & OVA_MARK_BLOOD)?!drawBlood:!drawOther)return;
    if(mark->ovaEffectOpacity && cg_effectOpacity[mark->ovaEffectOpacity-1] <= 0)return;
    if(mark->ovaScope==OVA_SCOPE_TRANSIENT) {
        remaining=mark->time+OVA_ENERGY_GLOW_MS-cg.time;
        {byte alpha=(byte)(mark->alpha*255*remaining/OVA_ENERGY_GLOW_MS);
         if(mark->verts[0].modulate[3]!=alpha)
             for(i=0;i<mark->numVerts;i++)mark->verts[i].modulate[3]=alpha;}
    }
    if(mark->ovaScope==OVA_SCOPE_WARMUP) {
        if(cg.time-mark->time>=warmupLifetime)return;
        remaining=MIN(warmupFade,MAX(0,warmupLifetime-(cg.time-mark->time)));
        {byte alpha=(byte)(mark->alpha*255*remaining/warmupFade);
         if(mark->verts[0].modulate[3]!=alpha)
             for(i=0;i<mark->numVerts;i++)mark->verts[i].modulate[3]=alpha;}
    }
    /* Adjust the submitted copy only. Never accumulate opacity in the retained vertices. */
    {
        float a=cg_effectOpacity[OVA_OPACITY_MARKS];
        qhandle_t shader=mark->markShader;
        qboolean bullet=shader==cgs.media.bulletMarkShader && a<1 && cgs.media.ovaFadeBulletShader;
        submitted=OVA_BatchMark(bullet?cgs.media.ovaFadeBulletShader:shader,mark->numVerts,mark->verts);
        if(!submitted)return;
        if(!(mark->ovaFlags & OVA_MARK_BLOOD) && a<1) {
            if(bullet) {
                /* Two stages multiply by (1+k)*(1-alpha+k*T) = 1-a+2*a*T.
                 * Neutral grey stays neutral even at very low opacity. */
                float k=sqrt(.25f+2*a)-.5f;
                byte v=(byte)(255*k+.5f), alpha=(byte)(255*(1-(1-a)/(1+k))+.5f);
                for(i=0;i<mark->numVerts;i++) {
                    byte *rgba=submitted[i].modulate;
                    rgba[0]=rgba[1]=rgba[2]=v;
                    rgba[3]=alpha;
                }
            } else {
                qboolean multiply=shader==cgs.media.burnMarkShader ||
                    shader==cgs.media.ovaRocketMarkShader || shader==cgs.media.holeMarkShader;
                for(i=0;i<mark->numVerts;i++) {
                    byte *rgba=submitted[i].modulate;
                    int k;
                    if(multiply)for(k=0;k<3;k++)rgba[k]=(byte)(a*rgba[k]+.5f);
                    else rgba[3]=(byte)(a*rgba[3]+.5f);
                }
            }
        }
    }
    if((mark->ovaFlags & OVA_MARK_POOL) && cg.time-mark->time<OVA_PoolDuration()) {
        int k;
        float fraction=OVA_PoolSpread(cg.time-mark->time);
        /* All BSP fragments share the original projection UVs.
         * Grow the image about that one impact center, not each
         * fragment's centroid (which exposed inward-moving seams).
         * Fixed clipped geometry cannot leak over walls or steps. */
        for(i=0;i<mark->numVerts;i++)for(k=0;k<2;k++)
            submitted[i].st[k]=0.5f+(mark->verts[i].st[k]-0.5f)/fraction;
    }
}

void CG_AddMarks(void) {
    enum { MARK_PRIORITY_WINDOW = 128 };
    unsigned int priorityGeneration[3] = {0, 0, 0};
    int index,viewCluster,i,scope,warmupLifetime,warmupFade;
    qboolean drawBlood=cg_gore.integer && cg_bloodDecals.integer,drawOther=cg_addMarks.integer!=0 && cg_effectOpacity[OVA_OPACITY_MARKS]>0;
    markPoly_t *mark;
    ovaMarkCluster_t *bucket;
    OVA_CompleteVisualRound();
    /* Expire old tails before walking visible clusters. */
    warmupLifetime=OVA_ARENA_WARMUP_EFFECT_MS;
    warmupFade=1000;
    OVA_ExpireMarkScope(OVA_SCOPE_WARMUP,warmupLifetime);
    OVA_ExpireMarkScope(OVA_SCOPE_TRANSIENT,OVA_ENERGY_GLOW_MS);
    /* Retire expired parents before a child can paint once more this frame. */
    OVA_UpdateBloodRuns();
    if(!drawOther && !drawBlood)return;
    ovaMarkBatchCount=0;
    viewCluster=trap_OVA_PointCluster(cg.refdef.vieworg);
    /* The oldest retained decals must not exhaust the scene before new
     * impacts in a different leaf. Keep the full visible history eligible. */
    if(ovaMarkCount[0]+ovaMarkCount[1]+ovaMarkCount[2]>=ovaMarkPriorityThreshold) {
        for(scope=0;scope<3;scope++) {
            markPoly_t *head = &ovaMarkLists[scope];
            for(mark=head->nextMark,i=0;mark!=head && i<MARK_PRIORITY_WINDOW;mark=mark->nextMark,i++) {
                priorityGeneration[scope] = mark->ovaGeneration;
                if (mark->ovaCluster >= 0 && OVA_MarkClusterVisible(mark->ovaCluster, viewCluster))
                    OVA_SubmitMark(mark, drawBlood, drawOther, warmupLifetime, warmupFade);
            }
        }
    }
    for(index=ovaFirstMarkCluster;index>=0;index=bucket->next) {
        bucket=&ovaMarkClusters[index];
        if(!OVA_MarkClusterVisible(index,viewCluster))continue;
        for(mark=bucket->head;mark;mark=mark->ovaClusterNext) {
            if (priorityGeneration[mark->ovaScope] &&
                (int)(mark->ovaGeneration - priorityGeneration[mark->ovaScope]) >= 0) continue;
            OVA_SubmitMark(mark, drawBlood, drawOther, warmupLifetime, warmupFade);
        }
    }
    OVA_FlushMarkBatch();
}
