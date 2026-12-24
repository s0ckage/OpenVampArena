/* Short surface-following rivulets, sharing the existing decal pool/quota.
 * Sixteen sources, at most four updates per rendered frame and ten per second
 * per source. No catch-up bursts, no network state or new texture/model. */
typedef struct {vec3_t point,normal,sourcePoint;float width,speed,orientation,density;int next,end,round,scope,waitingForPool;const markPoly_t *parent;unsigned int generation;} ovaBloodRun_t;
static ovaBloodRun_t ovaBloodRuns[16];
static unsigned int ovaBloodRunCursor;
/* Lifetime upper bound. Early cancellations can only shorten a run. */
static int ovaBloodRunLatestEnd,ovaBloodRunProjection;
/* Borrowed only during one paint call; free/recycle clears this handoff. */
static const markPoly_t *ovaBloodRunParent;
static unsigned int ovaBloodRunStarts,ovaBloodRunFull,ovaBloodRunEdges,ovaBloodRunPaints,ovaBloodRunFloors;
/* Fixed decal slots may be reused immediately. Cancel children before freeing
 * their exact parent, rather than trusting its address/time on a later frame. */
static void OVA_StopBloodRunsForMark(const markPoly_t *mark) {
    int i;
    for(i=0;i<16;i++)if(ovaBloodRuns[i].parent==mark) {
        ovaBloodRuns[i].end=0;ovaBloodRuns[i].parent=NULL;
    }
}
static ovaBloodRun_t *OVA_StartBloodRun(const vec3_t point,const vec3_t normal,float width,int delay,int lifetime) {
    int i;ovaBloodRun_t *run;
    if(fabs(normal[2])>.65f)return NULL;
    for(i=0;i<16;i++)if(ovaBloodRuns[i].end<=cg.time)break;
    if(i==16){ovaBloodRunFull++;return NULL;}
    ovaBloodRunStarts++;
    run=&ovaBloodRuns[i];run->parent=NULL;run->generation=0;run->density=0;VectorCopy(point,run->point);VectorCopy(normal,run->normal);
    VectorCopy(point,run->sourcePoint);
    run->waitingForPool=0;
    run->orientation=0;run->width=MAX(.18f,MIN(.4f,width)); /* ImpactMark applies its existing4.5x art scale. */
    /* Slow drips: denser overlapping marks on risers, and enough lifetime for
     * the slowest variant to reach the bottom of a standard18-unit step. */
    run->speed=3.0f+((i*7+cg.time)%11)*.2f;
    run->next=cg.time+MAX(0,delay);run->end=run->next+lifetime;
    if(run->end>ovaBloodRunLatestEnd)ovaBloodRunLatestEnd=run->end;
    run->round=ovaVisualLifecycle.roundId;run->scope=OVA_VisualSpawnScope(&ovaVisualLifecycle,0);
    return run;
}
/* Use points inside one actually admitted convex BSP polygon. The existing
 *16-source/four-update/100ms budgets stay shared with pool-edge rivulets.
 * No additional traces, allocations, textures or random-generator draws. */
static void OVA_StartWallBloodRuns(const markPoly_t *mark,const vec3_t normal,float radius,unsigned int seed) {
    vec3_t point;float density;int i,count;ovaBloodRun_t *run;unsigned int variant;
    if(mark->numVerts<3 || mark->numVerts>MAX_VERTS_ON_POLY)return;
    count=radius>=12?3:(radius>=8?2:1);
    for(i=0;i<count;i++) {
        variant=seed*1664525u+1013904223u+(unsigned int)i*2246822519u;
        if(!OVA_FindDenseBloodSource(mark,variant,point,&density))continue;
        run=OVA_StartBloodRun(point,normal,MAX(.18f,MIN(.4f,(.18f+radius*.008f)*( .85f+(variant%31)*.01f))),120+(int)((variant>>20)%421),6000+(int)((variant>>12)%5001));
        if(!run)break;
        run->parent=mark;run->generation=mark->ovaGeneration;run->density=density;
        run->speed=2.5f+((variant>>5)%26)*.1f;
        run->orientation=(float)((variant>>16)%360);
    }
}
/* Find a real exposed lip, not just a seam in the triangles of a tread.
 * Probe only on creation. Keep at most two distinct runs per pool. */
static void OVA_PoolEdgeRuns(const vec3_t point,const vec3_t normal,float radius) {
    static const float directions[8][2]={{1,0},{-1,0},{0,1},{0,-1},
        {.707f,.707f},{-.707f,.707f},{.707f,-.707f},{-.707f,-.707f}};
    int side,j,started=0;
    float low,high,dist,u,v;
    vec3_t direction,p,a,b,first,delta;
    trace_t trace;
    ovaBloodRun_t *run;
    if(radius<2 || !ovaPoolFragmentCount)return;
    VectorClear(first);
    for(side=0;side<8 && started<2;side++) {
        VectorSet(direction,directions[side][0],directions[side][1],0);
        VectorMA(direction,-DotProduct(direction,normal),normal,direction);
        VectorNormalize(direction);
        low=0;high=radius*.82f;
        for(j=0;j<7;j++) {
            dist=j?((low+high)*.5f):high;VectorMA(point,dist,direction,p);
            VectorMA(p,1,normal,a);VectorMA(p,-1,normal,b);
            CG_Trace(&trace,a,NULL,NULL,b,-1,CONTENTS_SOLID);
            if(trace.startsolid || trace.allsolid)break;
            if(trace.fraction<1 && DotProduct(trace.plane.normal,normal)>.985f) {
                low=dist;if(!j)break;
            } else high=dist;
        }
        if(j<7 || low<.05f)continue;
        VectorMA(point,low,direction,p);
        VectorMA(point,high+1,direction,a);VectorMA(point,low-1,direction,b);
        a[2]-=.45f;b[2]-=.45f;
        CG_Trace(&trace,a,NULL,NULL,b,-1,CONTENTS_SOLID);
        if(trace.startsolid || trace.allsolid || trace.fraction>=1 || trace.entityNum!=ENTITYNUM_WORLD ||
           fabs(trace.plane.normal[2])>.3f || DotProduct(trace.plane.normal,direction)<.35f ||
           (trace.surfaceFlags&(SURF_NOMARKS|SURF_NODRAW|SURF_SKY)))continue;
        VectorSubtract(trace.endpos,first,delta);
        if(started && VectorLengthSquared(delta)<16)continue;
        for(j=0;j<ovaPoolFragmentCount;j++) {
            const markPoly_t *parent=ovaPoolFragments[j].mark;
            unsigned int generation=ovaPoolFragments[j].generation;
            if(!OVA_BloodSourceAlive(parent,generation,1) || !OVA_BloodMarkUV(parent,p,&u,&v))continue;
            /* Do not reserve a scarce slot at a permanently transparent edge. */
            if(u<0 || u>=1 || v<0 || v>=1)continue;
            {
                int k;
                for(k=0;k<3;k++)if(parent->markShader==ovaWetBloodMarks[k])break;
                if(k==3 || ovaRoundPoolAlphaMin[k][(int)(v*32)*32+(int)(u*32)]<150)continue;
            }
            run=OVA_StartBloodRun(trace.endpos,trace.plane.normal,.29f,60,5400);
            if(!run)return;
            run->parent=parent;run->generation=generation;
            run->waitingForPool=1;VectorCopy(p,run->sourcePoint);
            run->speed=8.0f+MIN(3.0f,radius*.12f);
            VectorCopy(trace.endpos,first);
            ovaBloodRunEdges++;started++;
            break;
        }
    }
}
static void OVA_UpdateBloodRuns(void) {
    int n,updated=0;vec3_t next,a,b,down;trace_t wall,travel;ovaBloodRun_t *run;
    if(cg.time>=ovaBloodRunLatestEnd)return;
    for(n=0;n<16 && updated<4;n++) {
        run=&ovaBloodRuns[ovaBloodRunCursor++&15];
        if(run->end<=cg.time)continue;
        if(!OVA_BloodSourceAlive(run->parent,run->generation,1)) {run->end=0;run->parent=NULL;continue;}
        if(!cg_gore.integer || !cg_bloodDecals.integer || run->round!=ovaVisualLifecycle.roundId ||
           (run->scope==OVA_SCOPE_ROUND && (ovaVisualLifecycle.pendingEnd || run->round<=ovaVisualLifecycle.completedRoundId))) {
            run->end=0;continue;
        }
        if(cg.time<run->next)continue;
        run->density=OVA_BloodDensityAtPoint(run->parent,run->sourcePoint);
        if(!OVA_BloodSourceAlive(run->parent,run->generation,run->density)) {
            if(run->waitingForPool && cg.time-run->parent->time<OVA_PoolDuration()){run->next=cg.time+100;continue;}
            run->end=0;run->parent=NULL;continue;
        }
        if(run->waitingForPool) {
            /* Anchor the first bead to the lip before advancing down the face. */
            run->waitingForPool=0;
            ovaBloodRunProjection=1;ovaBloodRunParent=run->parent;
            CG_ImpactMark(cgs.media.bloodMarkShader,run->point,run->normal,0,1,1,1,.75f,qtrue,run->width,qfalse);
            ovaBloodRunProjection=0;ovaBloodRunParent=NULL;
            updated++;run->next=cg.time+100;
            continue;
        }
        updated++;run->next=cg.time+100;
        VectorSet(down,0,0,-1);VectorMA(down,run->normal[2],run->normal,down);
        if(cg_modernBlood.integer) {
            float bead=.88f+.12f*sin((run->end-cg.time)*.008f+run->orientation);
            VectorMA(run->point,run->speed*.1f*bead,down,next);
        } else VectorMA(run->point,run->speed*.1f,down,next);
        VectorMA(run->point,.2f,run->normal,a);VectorMA(next,.2f,run->normal,b);
        CG_Trace(&travel,a,NULL,NULL,b,-1,CONTENTS_SOLID);
        if(travel.startsolid || travel.allsolid){run->end=0;continue;}
        if(travel.fraction<1) {
            run->end=0;
            if(travel.entityNum==ENTITYNUM_WORLD && travel.plane.normal[2]>.85f) {
                ovaBloodRunFloors++;
                OVA_BloodPool(travel.endpos,travel.plane.normal,1.0f);
            }
            continue;
        }
        VectorMA(next,.8f,run->normal,a);VectorMA(next,-1.2f,run->normal,b);
        CG_Trace(&wall,a,NULL,NULL,b,-1,CONTENTS_SOLID);
        if(wall.startsolid || wall.allsolid || wall.fraction>=1 || wall.entityNum!=ENTITYNUM_WORLD ||
           DotProduct(wall.plane.normal,run->normal)<.8f ||
           (wall.surfaceFlags&(SURF_NOMARKS|SURF_NODRAW|SURF_SKY))) {run->end=0;continue;}
        VectorCopy(wall.endpos,run->point);VectorCopy(wall.plane.normal,run->normal);
        ovaBloodRunProjection=1;ovaBloodRunParent=run->parent;
        ovaBloodRunPaints++;
        CG_ImpactMark(cgs.media.bloodMarkShader,run->point,run->normal,run->orientation,1,1,1,.65f,qtrue,
            cg_modernBlood.integer ? run->width*(1.f+.19f*sin((run->end-cg.time)*.012f)) : run->width,qfalse);
        ovaBloodRunProjection=0;ovaBloodRunParent=NULL;
    }
}
