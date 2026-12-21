/* OVA Race: bounded linear course validation and swept checkpoint timing.
 * Independent of rendering FPS; called with authoritative movement segments.
 * No heap allocation, filesystem access or per-frame entity discovery. */
#define OVA_RACE_MAX_POINTS 128
typedef struct {
    const char *name, *target;
    float origin[3],angles[3];
} ovaRacePoint_t;
typedef struct {
    int count, order[OVA_RACE_MAX_POINTS], valid;
    int startCount, starts[OVA_RACE_MAX_POINTS];
    int nextPoint[OVA_RACE_MAX_POINTS], pointCount;
} ovaRaceCourse_t;
typedef struct {
    int active, next, startTime, finishTime, bestTime, startInside;
    int route, point, bestByRoute[OVA_RACE_MAX_POINTS];
} ovaRaceRun_t;

static int OVA_RaceValidate(const ovaRacePoint_t *points,int count,ovaRaceCourse_t *course) {
    int i,j,root,roots=0,ends=0,n,next[OVA_RACE_MAX_POINTS];
    int incoming[OVA_RACE_MAX_POINTS],seen[OVA_RACE_MAX_POINTS],path[OVA_RACE_MAX_POINTS];
    memset(course,0,sizeof(*course));
    if(count<2 || count>OVA_RACE_MAX_POINTS)return 0;
    memset(incoming,0,sizeof(incoming));memset(seen,0,sizeof(seen));
    for(i=0;i<count;i++) {
        next[i]=-1;
        if(points[i].name && *points[i].name)
            for(j=0;j<i;j++)if(points[j].name && !strcmp(points[i].name,points[j].name))return 0;
        if(!points[i].target || !*points[i].target){ends++;continue;}
        for(j=0;j<count;j++)if(points[j].name && !strcmp(points[i].target,points[j].name)) {
            if(next[i]!=-1)return 0;
            next[i]=j;
        }
        if(next[i]<0 || next[i]==i)return 0;
        incoming[next[i]]++;
    }
    for(i=0;i<count;i++)if(!incoming[i])course->starts[roots++]=i;
    if(!roots || !ends)return 0;
    /* Each authored start selects its own complete ordered path. Several
     * starts may merge, and disjoint courses retain their separate finish.
     * All points must belong to an acyclic start-to-finish path. */
    for(i=0;i<roots;i++) {
        memset(path,0,sizeof(path));root=course->starts[i];n=0;
        while(root>=0) {
            if(path[root])return 0;
            path[root]=seen[root]=1;
            if(!i)course->order[n]=root;
            n++;root=next[root];
        }
        if(n<2)return 0;
        if(!i)course->count=n;
    }
    for(j=0;j<count;j++){if(!seen[j])return 0;course->nextPoint[j]=next[j];}
    course->pointCount=count;
    course->startCount=roots;course->valid=1;return 1;
}

/* Authored point markers extend upwards from their origin. Keep the existing
 * horizontal start/finish plane, but accept jumping through the marker too.
 * Brush-based timer maps retain their own geometry. Not measured QL parity. */
static float OVA_RacePointUpper(int axis) {return axis==2?128.0f:32.0f;}
/* RX owner: each point-trigger axis x2 relative to the delivered RX04
 * bounds, including the previous flag cbrt(2) and checkpoint tolerance.
 * Keep the original box centers (z=48), marker models and brush timers. */
#define OVA_RACE_POINT_AXIS_SCALE 2.0f
#define OVA_RACE_FLAG_SCALE (OVA_RACE_POINT_AXIS_SCALE*1.259921049895f)
static float OVA_RaceFlagLower(int axis) {
    return axis==2?48.0f-80.0f*OVA_RACE_FLAG_SCALE:-32.0f*OVA_RACE_FLAG_SCALE;
}
static float OVA_RaceFlagUpper(int axis) {
    return axis==2?48.0f+80.0f*OVA_RACE_FLAG_SCALE:32.0f*OVA_RACE_FLAG_SCALE;
}
static int OVA_RaceInside(const float *p,const float *centre) {
    int axis;
    for(axis=0;axis<3;axis++)if(p[axis]<centre[axis]+OVA_RaceFlagLower(axis) || p[axis]>centre[axis]+OVA_RaceFlagUpper(axis))return 0;
    return 1;
}
static int OVA_RaceCrossingMargin(const float *a,const float *b,const float *centre,float *fraction,float margin) {
    float lo=0,hi=1;
    int axis;
    for(axis=0;axis<3;axis++) {
        float d=b[axis]-a[axis],x,y,t;
        if(d>-0.000001f && d<0.000001f) {
            if(a[axis]<centre[axis]-32-margin || a[axis]>centre[axis]+OVA_RacePointUpper(axis)+margin)return 0;
            continue;
        }
        x=(centre[axis]-32-margin-a[axis])/d;y=(centre[axis]+OVA_RacePointUpper(axis)+margin-a[axis])/d;
        if(x>y){t=x;x=y;y=t;}
        if(x>lo)lo=x;if(y<hi)hi=y;
        if(lo>hi)return 0;
    }
    *fraction=lo;return 1;
}

/* Small tolerance only for intermediate point checkpoints. Start/finish
 * planes retain their exact old extents and timing; authored brush triggers
 * and the movement hull are untouched. No extra traces or entity scans. */
static int OVA_RaceCrossing(const float *a,const float *b,const float *centre,float *fraction) {
    float scaledA[3],scaledB[3],offset;int axis;
    for(axis=0;axis<3;axis++) {
        offset=axis==2?48.0f:0.0f;
        scaledA[axis]=centre[axis]+offset+(a[axis]-centre[axis]-offset)/OVA_RACE_FLAG_SCALE;
        scaledB[axis]=centre[axis]+offset+(b[axis]-centre[axis]-offset)/OVA_RACE_FLAG_SCALE;
    }
    return OVA_RaceCrossingMargin(scaledA,scaledB,centre,fraction,0.0f);
}

/* Double the complete existing checkpoint box, including its8u margin,
 * about its actual geometric center. Same sweep fraction and route checks;
 * no extra trace, entity, or change to the visible marker's origin/scale. */
static int OVA_RaceCheckpointCrossing(const float *a,const float *b,const float *centre,float *fraction) {
    float scaledA[3],scaledB[3],offset;int axis;
    for(axis=0;axis<3;axis++) {
        offset=axis==2?48.0f:0.0f;
        scaledA[axis]=centre[axis]+offset+(a[axis]-centre[axis]-offset)/OVA_RACE_POINT_AXIS_SCALE;
        scaledB[axis]=centre[axis]+offset+(b[axis]-centre[axis]-offset)/OVA_RACE_POINT_AXIS_SCALE;
    }
    return OVA_RaceCrossingMargin(scaledA,scaledB,centre,fraction,8.0f);
}

/* Ordered point-course timing, independent of marker presentation. */
/* Return the last valid event on this authoritative movement segment.
 * Consume only the ordered authored route, with monotone crossing fractions.
 * This includes start plus subsequent checkpoints during fast traversal;
 * overlapping or out-of-order boxes cannot award free/skipped checkpoints. */
static int OVA_RaceAdvance(const ovaRacePoint_t *points,const ovaRaceCourse_t *course,
                          ovaRaceRun_t *run,const float *a,const float *b,int from,int to) {
    int inside=0,event=0,time,i,entering=0,route=0,steps;
    float fraction,entryFraction=2.0f,consumed=-1.0f;
    const float *start;
    if(!course->valid || to<=from)return 0;
    for(i=0;i<course->startCount;i++) {
        start=points[course->starts[i]].origin;
        if(OVA_RaceInside(b,start))inside=1;
        if(!OVA_RaceInside(a,start) && OVA_RaceCrossing(a,b,start,&fraction) && fraction<entryFraction) {
            entering=1;entryFraction=fraction;route=i;
        }
    }
    if(entering) {
        run->active=1;run->next=1;run->finishTime=0;
        run->route=route;run->point=course->nextPoint[course->starts[route]];
        run->bestTime=run->bestByRoute[route];
        run->startTime=from+(int)((to-from)*entryFraction);
        event=1;consumed=entryFraction;
    }
    for(steps=0;run->active && steps<course->pointCount;steps++) {
        if(run->point<0 || run->point>=course->pointCount)break;
        if(course->nextPoint[run->point]>=0) {
            if(!OVA_RaceCheckpointCrossing(a,b,points[run->point].origin,&fraction))break;
        } else if(!OVA_RaceCrossing(a,b,points[run->point].origin,&fraction))break;
        if(fraction<=consumed+0.000001f)break;
        time=from+(int)((to-from)*fraction);
        if(time<=run->startTime)break;
        consumed=fraction;run->next++;
        if(course->nextPoint[run->point]<0) {
            run->finishTime=time-run->startTime;run->active=0;
            if(!run->bestTime || run->finishTime<run->bestTime)run->bestTime=run->finishTime;
            run->bestByRoute[run->route]=run->bestTime;event=3;
        } else {run->point=course->nextPoint[run->point];event=2;}
    }
    run->startInside=inside;return event;
}

