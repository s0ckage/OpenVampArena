/* BetterGibs restitution/rotation adapted from WofWca/ioquake3, GPL-2.0.
 * Reference ioq3 branch 2b931e60a63a5f073b1357f9c8aa2ef24a2acb39.
 * https://github.com/WofWca/quake3-better-gibs-mod
 * OVA extensions: swept hull contact, tangential friction, support orientation,
 * cosmetic sticking/release, actual model axes and existing pooled lifecycle. */
#define OVA_GORE_REST_SPEED 20.0f
#include "ova_runtime119_gib_response.h"
static void OVA_GoreFloorSlideMark(localEntity_t *le,const trace_t *center,const vec3_t displacement);
static void OVA_GoreWallSlideMark(localEntity_t *le,const vec3_t point);
static unsigned int OVA_GoreRandom(localEntity_t *le) {
    le->ovaGoreSeed=le->ovaGoreSeed*1664525u+1013904223u;
    return le->ovaGoreSeed;
}
static float OVA_GoreTrailRandom(localEntity_t *le) {
    if (!le->ovaGoreTrailSeed)
        le->ovaGoreTrailSeed = (unsigned int)le->id * 2654435761u + 1u;
    le->ovaGoreTrailSeed = le->ovaGoreTrailSeed * 1664525u + 1013904223u;
    return (le->ovaGoreTrailSeed >> 16) / 65536.0f;
}
static int OVA_GoreHoldTime(localEntity_t *le,float approach,float shear,float nz) {
    vec3_t mins,maxs;
    float width,height,depth,slip;
    int duration;
    trap_R_ModelBounds(le->refEntity.hModel,mins,maxs);
    width=(maxs[0]-mins[0])*le->ovaGoreScale[0];
    height=(maxs[1]-mins[1])*le->ovaGoreScale[1];
    depth=(maxs[2]-mins[2])*le->ovaGoreScale[2];
    duration=OVA_AdhesionTime(width,height,depth,le->ovaGoreMass,approach,shear,nz,&slip);
    if(cg_modernBlood.integer && duration>0) {
        // Vary adhesion within the physical upper bound, once per contact.
        unsigned int h=le->ovaGoreSeed*1664525u+1013904223u;
        duration=MAX(1,(int)(duration*(.81f+.19f*((h>>16)/65535.f))));
    }
    le->ovaGoreSlideDistance=MIN(52.0f,MIN(3.5f*le->ovaGibRadius,.044f*duration))*slip;
    return duration;
}
static qboolean OVA_GorePart(localEntity_t *le) {
    return (le->leFlags&(LEF_OVA_GIB|LEF_OVA_CORPSE|LEF_OVA_RESIDUE))==LEF_OVA_GIB;
}
static qboolean OVA_GoreRolls(const localEntity_t *le) {
    return (le->ovaGoreRoundness>.64f || le->ovaGoreAxialRoll>.64f) && OVA_GS(ROTATION)>0;
}
/* Same cosmetic water response in warmup and rounds. Existing gravity and
 * swept hull contacts remain authoritative; large relative mass sinks faster.
 * Bound the existing substep drag, no player physics or extra world traces. */
static float OVA_GoreWaterDamping(const localEntity_t *le,float seconds) {
    float mass=MAX(0.2f,MIN(64.0f,le->ovaGoreMass));
    float drag=32.0f/(0.5f+sqrt(mass));
    return 1.0f/(1.0f+drag*MAX(0.0f,MIN(0.128f,seconds)));
}
static void OVA_GorePhysicsInit(localEntity_t *le) {
    int i,dominant;float spin;
    if(le->ovaGoreMass>0)return;
    le->ovaGoreMass=OVA_GoreRelativeMass(le->ovaGibRadius);
    {
        int seed=(int)(le->ovaGoreSeed?le->ovaGoreSeed:le->id);
        float randomBounce=(Q_random(&seed)+Q_random(&seed))*0.5f;
        le->bounceFactor=OVA_GS(BOUNCE)*(1-randomBounce*OVA_GS(BOUNCE_RANDOM));
        le->ovaGoreRestitution=le->bounceFactor;
    }
    if(!le->ovaGoreSeed)le->ovaGoreSeed=(unsigned int)le->id*2654435761u+
        (unsigned int)le->startTime+(unsigned int)le->refEntity.hModel*97u+1u;
    le->ovaGoreState=le->pos.trType==TR_STATIONARY?GIB_RESTING:GIB_FLYING;
    le->ovaGoreMotionTime=cg.time;le->ovaGoreFlightTime=le->startTime;
    for(i=0;i<3;i++)le->ovaGoreScale[i]=MAX(0.001f,VectorLength(le->refEntity.axis[i]));
    /* Measure the actual scaled silhouette once. Flat pieces skid. */
    {
        vec3_t lo,hi;
        float shortest=1e10f,longest=.001f,extent;
        trap_R_ModelBounds(le->refEntity.hModel,lo,hi);
        for(i=0;i<3;i++) {
            extent=(hi[i]-lo[i])*le->ovaGoreScale[i];
            shortest=MIN(shortest,extent);longest=MAX(longest,extent);
        }
        le->ovaGoreRoundness=shortest/longest;
        /* Limbs are long along the authored X axis. The YZ section
         * determines whether a crosswise impact can set them rolling. */
        {
            float x=(hi[0]-lo[0])*le->ovaGoreScale[0];
            float y=(hi[1]-lo[1])*le->ovaGoreScale[1];
            float z=(hi[2]-lo[2])*le->ovaGoreScale[2];
            le->ovaGoreAxialRoll=x>1.3f*MAX(y,z) ? MIN(y,z)/MAX(.01f,MAX(y,z)) : 0;
        }
    }
    le->ovaGoreFriction=Com_Clamp(.27f,.68f,.51f-.23f*le->ovaGoreRoundness+.025f*le->ovaGoreMass);
    /* Preserve scaled mini geometry; rotate the actual axes, never rebuild a
     * unit axis from Euler angles in the legacy LEF_TUMBLE branch. */
    le->leFlags&=~LEF_TUMBLE;
    /* Preserve angular impulse from a real local hit before first physics tick. */
    if(!le->ovaHitCount) {
        /* BetterGibs launch-speed / dominant-axis tumbling with OVA's event seed. Slow drops must not spin
         * as fast as blast fragments. Existing direct-hit torque stays intact. */
        dominant=(int)(OVA_GoreRandom(le)%3u);
        /* Seed the initial tumble before the first contact. */
        spin=VectorLength(le->pos.trDelta)*OVA_GS(ROTATION)*
            (1.05f+4.0f/MAX(2.0f,le->ovaGibRadius))*(.72f+.56f*(OVA_GoreRandom(le)>>16)/65536.0f);
        spin=MIN(1680.0f,spin);
        for (i=0;i<3;i++) {
            float direction=(float)(OVA_GoreRandom(le)&65535u)/32767.5f-1.0f;
            if (i==dominant)
                le->angles.trDelta[i]=(direction<0?-1.0f:1.0f)*spin*(.72f+.28f*fabs(direction));
            else le->angles.trDelta[i]=spin*.375f*direction;
        }
    }
}
static void OVA_GoreSurfaceAxes(localEntity_t *le,const vec3_t normal) {
    vec3_t tangent;
    float dot=DotProduct(le->refEntity.axis[0],normal);
    /* The authored +X end peels first. Bias it downhill so the free
     * end hangs below the remaining attachment on vertical surfaces. */
    /* Keep tangential heading on impact. The authored contact band is -Z.
     * A rolling part keeps its incoming orientation on the floor. */
    if(normal[2]>.65f && (OVA_GS(ROTATION)<=0 ||
       (le->ovaGoreState!=GIB_RESTING && OVA_GoreRolls(le))))return;
    VectorMA(le->refEntity.axis[0],-dot,normal,tangent);
    if(fabs(normal[2])<.65f && tangent[2]>0)VectorScale(tangent,-1.0f,tangent);
    if(VectorLengthSquared(tangent)<.0001f)
        CrossProduct(le->refEntity.axis[1],normal,tangent);
    if(VectorNormalize(tangent)<0.001f)PerpendicularVector(tangent,normal);
    VectorScale(tangent,le->ovaGoreScale[0],le->refEntity.axis[0]);
    VectorScale(normal,le->ovaGoreScale[2],le->refEntity.axis[2]);
    CrossProduct(normal,tangent,le->refEntity.axis[1]);
    VectorScale(le->refEntity.axis[1],le->ovaGoreScale[1],le->refEntity.axis[1]);
}
/* Bulky unsupported wall silhouettes fall through the ordinary rebound path.
 * The envelope is a conservative size bound, not a new collision shape.
 * Permit the existing thick flesh forms as well as the thin strips. The old
 * .75 ratio rejected five of nine primary models before contact was tested.
 * Reject extreme spikes, while full footprint/posed-hull checks remain final.
 * No new trace, mass/scale mutation or restriction on ceiling/floor contact. */
static qboolean OVA_GoreWallProfile(localEntity_t *le,const vec3_t normal) {
    vec3_t mins,maxs;float height,depth;
    if(fabs(normal[2])>=0.65f)return qtrue;
    trap_R_ModelBounds(le->refEntity.hModel,mins,maxs);
    height=MAX((maxs[0]-mins[0])*le->ovaGoreScale[0],
               (maxs[1]-mins[1])*le->ovaGoreScale[1]);
    depth=(maxs[2]-mins[2])*le->ovaGoreScale[2];
    return height>0.001f && depth<=height*1.5f;
}
/* Keep the actual hull outside its support after changing orientation. */
static qboolean OVA_GoreSupportPatch(localEntity_t *le,const vec3_t point,const vec3_t normal,vec3_t escape) {
    vec3_t u,v,p,start,end,mins,maxs,axes[3],center,delta,missing;
    float radiusU=0,radiusV=0,support=0,comU,comV;
    float contacts[13][2],hull[26][2],x,y,dx,dy,cross;
    trace_t t;int i,j,side,count=0,k,lower,limit=9,oppositeSupport=0; qboolean floor=normal[2]>0.65f;
    VectorClear(escape);VectorClear(missing);
    PerpendicularVector(u,normal);CrossProduct(normal,u,v);
    AxisCopy(le->refEntity.axis,axes);OVA_GoreSurfaceAxes(le,normal);
    OVA_GoreHull(le,mins,maxs);AxisCopy(axes,le->refEntity.axis);
    for(i=0;i<3;i++) {
        radiusU+=fabs(u[i])*MAX(fabs(mins[i]),fabs(maxs[i]));
        radiusV+=fabs(v[i])*MAX(fabs(mins[i]),fabs(maxs[i]));
        support-=normal[i]*(normal[i]>=0?mins[i]:maxs[i]);
    }
    /* Complete the hull support scalar before applying it to each axis. */
    for(i=0;i<3;i++)
        center[i]=point[i]+(support+0.5f)*normal[i]+0.5f*(mins[i]+maxs[i]);
    /* Project the posed bounding center along gravity, not the surface normal.
     * This matters on slopes and for asymmetric original/mini model bounds. */
    VectorSubtract(center,point,delta);
    if(floor)center[2]-=DotProduct(delta,normal)/normal[2];
    VectorSubtract(center,point,delta);comU=DotProduct(delta,u);comV=DotProduct(delta,v);
    /* Keep the original nine full-footprint probes. Walls/ceilings still need
     * all nine for cosmetic adhesion. Floors collect actual load-bearing
     * contacts; a missing corner alone cannot launch a well-supported piece.
     * At most four near-center probes resolve narrow/partial floor support,
     * only at the existing contact transition, never per sleeping frame. */
    for(side=0;side<limit;side++) {
        VectorCopy(point,p);
        if(side>=9) {
            VectorMA(p,comU+((side-9)&1?1:-1)*MIN(0.5f,radiusU*0.25f),u,p);
            VectorMA(p,comV+((side-9)&2?1:-1)*MIN(0.5f,radiusV*0.25f),v,p);
        } else if(side>4) {
            VectorMA(p,((side-5)&1?1:-1)*radiusU,u,p);
            VectorMA(p,((side-5)&2?1:-1)*radiusV,v,p);
        } else if(side)VectorMA(p,(side&1?1:-1)*(side<=2?radiusU:radiusV),side<=2?u:v,p);
        VectorMA(p,3,normal,start);VectorMA(p,-3,normal,end);
        CG_Trace(&t,start,NULL,NULL,end,-1,CONTENTS_SOLID);
        if(t.startsolid || t.allsolid || t.fraction>=1 || t.entityNum!=ENTITYNUM_WORLD ||
           (t.surfaceFlags&SURF_SKY) ||
           /* NODRAW/NOMARKS govern presentation, not load-bearing geometry.
            * Solid grates and weapclip floors still support a chunk. Keep the
            * visible-face requirement for cosmetic wall/ceiling adhesion. */
           (!floor && (t.surfaceFlags&(SURF_NODRAW|SURF_NOMARKS))) ||
           DotProduct(t.plane.normal,normal)<0.985f ||
           fabs(DotProduct(t.endpos,normal)-DotProduct(point,normal))>0.75f) {
            VectorSubtract(p,point,missing);
            if(!floor){VectorCopy(missing,escape);VectorNormalize(escape);return qfalse;}
        } else {
            if (side<=4) oppositeSupport|=1<<side;
            VectorSubtract(t.endpos,point,delta);
            contacts[count][0]=DotProduct(delta,u);contacts[count][1]=DotProduct(delta,v);count++;
        }
        if(floor && side==8 && count<9)limit=13;
    }
    if(!floor)return qtrue;
    /* Bounded monotone convex hull of <=13 real contacts. Collinear points or
     * center exactly on an exposed edge are not a stable support polygon.
     * Contacts on lower stairs are excluded above; full posed-hull clearance
     * remains mandatory in OVA_GoreSurfacePose before an actual RESTING pose. */
    for(i=1;i<count;i++) {
        x=contacts[i][0];y=contacts[i][1];j=i;
        while(j>0 && (contacts[j-1][0]>x || (contacts[j-1][0]==x && contacts[j-1][1]>y))) {
            contacts[j][0]=contacts[j-1][0];contacts[j][1]=contacts[j-1][1];j--;
        }
        contacts[j][0]=x;contacts[j][1]=y;
    }
    k=0;
    for(i=0;i<count;i++) {
        while(k>=2 && (hull[k-1][0]-hull[k-2][0])*(contacts[i][1]-hull[k-2][1])-
              (hull[k-1][1]-hull[k-2][1])*(contacts[i][0]-hull[k-2][0])<=0.000001f)k--;
        hull[k][0]=contacts[i][0];hull[k++][1]=contacts[i][1];
    }
    lower=k+1;
    for(i=count-2;i>=0;i--) {
        while(k>=lower && (hull[k-1][0]-hull[k-2][0])*(contacts[i][1]-hull[k-2][1])-
              (hull[k-1][1]-hull[k-2][1])*(contacts[i][0]-hull[k-2][0])<=0.000001f)k--;
        hull[k][0]=contacts[i][0];hull[k++][1]=contacts[i][1];
    }
    if(count>=3 && k>=4 && oppositeSupport==31) {
        for(i=0;i<k-1;i++) {
            dx=hull[i+1][0]-hull[i][0];dy=hull[i+1][1]-hull[i][1];
            cross=dx*(comV-hull[i][1])-dy*(comU-hull[i][0]);
            if(cross<=0.01f*(fabs(dx)+fabs(dy)))break;
        }
        if(i==k-1)return qtrue;
    }
    VectorClear(delta);
    for(i=0;i<count;i++){delta[0]+=contacts[i][0];delta[1]+=contacts[i][1];}
    VectorScale(u,comU-(count?delta[0]/count:0),escape);
    VectorMA(escape,comV-(count?delta[1]/count:0),v,escape);
    if(VectorNormalize(escape)<0.001f){VectorCopy(missing,escape);VectorNormalize(escape);}
    return qfalse;
}
/* Only tip into a real drop. Sweep the whole fragment so a wall,
 * railing or adjacent tread cannot cause repeated sideways kicks. */
static qboolean OVA_GoreOpenEdge(localEntity_t *le,const vec3_t escape,const vec3_t normal) {
    trace_t tr;
    vec3_t start,end,down,dir;
    VectorMA(escape,-DotProduct(escape,normal),normal,dir);
    if(VectorNormalize(dir)<.001f)return qfalse;
    VectorMA(le->refEntity.origin,.5f,normal,start);
    VectorMA(start,MAX(2.0f,1.5f*le->ovaGibRadius),dir,end);
    OVA_GoreTrace(le,&tr,start,end);
    if(tr.startsolid || tr.allsolid || tr.fraction<1)return qfalse;
    VectorCopy(end,down);down[2]-=3.5f;
    OVA_GoreTrace(le,&tr,end,down);
    return !tr.startsolid && !tr.allsolid && tr.fraction==1;
}
/* An enclosing hull corner cannot hold an unsupported centre indefinitely.
 * Keep incoming tangent momentum (there is no load-bearing floor friction),
 * then integrate bounded gravity-driven tipping toward the missing support.
 * Unlike the old impact-speed kick, this scales with elapsed time, starts at
 * zero and never turns impact normal energy into an arbitrary launch. */
static void OVA_GoreContactFall(localEntity_t *le,const vec3_t escape,const vec3_t incoming) {
    vec3_t velocity,direction;float normal,dt,tip,along;
    normal=DotProduct(incoming,le->ovaGoreSupport);
    VectorMA(incoming,-normal,le->ovaGoreSupport,velocity);
    VectorMA(escape,-DotProduct(escape,le->ovaGoreSupport),le->ovaGoreSupport,direction);
    dt=MAX(0,MIN(cg.frametime,50))/1000.0f;
    if(le->ovaGoreEdgeTime && cg.time>=le->ovaGoreEdgeTime-1)
        dt=MIN(dt,(cg.time-(le->ovaGoreEdgeTime-1))/1000.0f);
    le->ovaGoreEdgeTime=cg.time+1;
    if(le->ovaGoreSupport[2]>.65f && VectorNormalize(direction)>.001f && dt>0) {
        along=DotProduct(velocity,direction);
        tip=MIN(DEFAULT_GRAVITY*dt/3.0f,MAX(0,OVA_GORE_REST_NORMAL_SPEED-along));
        VectorMA(velocity,tip,direction,velocity);
        if (OVA_GS(ROTATION)>0) {
            CrossProduct(le->ovaGoreSupport,direction,le->angles.trDelta);
            VectorScale(le->angles.trDelta,Com_Clamp(70.0f,300.0f,70.0f+along*2.0f),le->angles.trDelta);
        }
    }
    VectorCopy(velocity,le->pos.trDelta);
    le->pos.trType=TR_GRAVITY;
}
static qboolean OVA_GoreSurfacePose(localEntity_t *le,const vec3_t point,const vec3_t normal) {
    vec3_t mins,maxs,previous,axes[3];float support=0;int i;trace_t clearance;
    VectorCopy(le->refEntity.origin,previous);AxisCopy(le->refEntity.axis,axes);
    le->ovaGoreFloorSettled=qfalse;
    OVA_GoreSurfaceAxes(le,normal);
    OVA_GoreHull(le,mins,maxs);
    for(i=0;i<3;i++)support-=normal[i]*(normal[i]>=0?mins[i]:maxs[i]);
    VectorMA(point,support+0.5f,normal,le->refEntity.origin);
    /* A support plane does not describe adjacent brushes/patches. Flattening
     * an asymmetric part can widen it into that neighboring geometry. Check
     * the complete cosmetic hull once, at contact only; sleeping parts retain
     * their cached pose. Playerclip and gameplay traces remain untouched. */
    OVA_GoreTrace(le,&clearance,le->refEntity.origin,le->refEntity.origin);
    if(clearance.startsolid || clearance.allsolid) {
        AxisCopy(axes,le->refEntity.axis);VectorCopy(previous,le->refEntity.origin);
        OVA_GoreTrace(le,&clearance,previous,previous);
        if(!clearance.startsolid && !clearance.allsolid && le->ovaGoreState==GIB_RESTING &&
           !le->ovaSupportEntity && normal[2]>.65f) {
            /* Wedged at a corner: fit the incoming mesh once instead of
             * repeatedly dropping and realigning the same broad hull. */
            VectorCopy(point,le->ovaContactOrigin);VectorCopy(normal,le->ovaContactNormal);
            le->ovaContactValid=1;
            OVA_GibSeatFloor(le,qtrue);
            VectorCopy(le->refEntity.origin,le->pos.trBase);
            return qtrue;
        }
        if((clearance.startsolid || clearance.allsolid) && !OVA_PlaceGib(le,previous,previous))
            return qfalse;
        /* A recovered free-space position is not a supported resting pose.
         * Keep falling instead of parking in the air beside a concave brush. */
        OVA_EndGoreStick(le);le->pos.trType=TR_GRAVITY;
        le->pos.trTime=cg.time;le->ovaGoreState=GIB_BOUNCING;
    }
    if(le->pos.trType==TR_STATIONARY && normal[2]>.65f && !le->ovaSupportEntity) {
        VectorCopy(point,le->ovaContactOrigin);
        VectorCopy(normal,le->ovaContactNormal);
        le->ovaContactValid=1;
        OVA_GibSeatFloor(le,qtrue);
    }
    VectorCopy(le->refEntity.origin,le->pos.trBase);
    return qtrue;
}
static void OVA_GoreSpin(localEntity_t *le,const vec3_t velocity,const vec3_t normal,float loss) {
    vec3_t torque;int i;float retained=0.5f+0.5f*le->ovaGoreRestitution;
    CrossProduct(normal,velocity,torque);
    /* Couple angular loss to this part's restitution (BetterGibs principle).
     * Only tangential velocity lost to friction contributes new contact spin;
     * a grazing contact must not repeatedly add the full incoming velocity. */
    for(i=0;i<3;i++)le->angles.trDelta[i]=MAX(-720.0f,MIN(720.0f,
        le->angles.trDelta[i]*retained+
        torque[i]*loss*18.0f*OVA_GS(ROTATION)/MAX(2.0f,le->ovaGibRadius)));
}
static int OVA_GorePeelDuration(const localEntity_t *le,int started) {
    int hold=MAX(0,le->ovaGoreReleaseTime-started);
    int peel=(int)Com_Clamp(45,135,45+le->ovaGibRadius*6);
    /* Begin with contact compression even when a heavy part releases early. */
    return MIN(peel,hold-MIN(85,hold/3));
}

static qboolean OVA_GoreAnimate(localEntity_t *le) {
    int age,started=le->startTime,i,peel,step,period; qhandle_t model=le->refEntity.hModel;
    qboolean animated=model && (model==cgs.media.gibSkull || model==cgs.media.gibAbdomen ||
        model==cgs.media.gibArm || model==cgs.media.gibFist || model==cgs.media.gibIntestine ||
        model==cgs.media.gibLeg || model==cgs.media.gibBrain || model==cgs.media.gibFoot ||
        model==cgs.media.ovaGoreSkull);
    for(i=0;i<6 && !animated;i++)if(model && model==cgs.media.ovaGoreMini[i])animated=qtrue;
    /* .12 reference is the exact original V0.9.2 Beta's fifteen meshes.
     * Keep its existing contact animation; later contact variants are not
     * selected. Collision, release timing and floor traces remain unchanged. */
    if(!animated)return qfalse;
    if(le->ovaContactValid)started=MAX(started,le->ovaContactTime);
    started=MAX(started,le->ovaLastHitTime);
    i=0;
    if(le->ovaGoreState==GIB_STUCK_WALL || le->ovaGoreState==GIB_STUCK_CEILING)i=8;
    else if(le->ovaGoreState==GIB_RELEASING){i=20;started=le->ovaGoreReleaseTime;}
    else if((le->ovaGoreState==GIB_RESTING || le->ovaGoreState==GIB_SLIDING) &&
            le->pos.trType!=TR_GRAVITY && le->ovaGoreSupport[2]>0.65f)i=24;
    if(cg.time>=started && (i==8 || i==24)) {
        /* Model-specific contact animation, followed by one-sided peeling. */
        peel=i==8?OVA_GorePeelDuration(le,started):0;
        if(peel>=3 &&
           cg.time>=le->ovaGoreReleaseTime-peel && cg.time<le->ovaGoreReleaseTime) {
            float phase=(cg.time-(le->ovaGoreReleaseTime-peel))*3.0f/peel;
            step=MIN(2,(int)phase);
            le->refEntity.oldframe=16+step;
            le->refEntity.frame=le->refEntity.oldframe+1;
            le->refEntity.backlerp=1.0f-(phase-step);return qtrue;
        }
        /* Show the authored underside yielding at the actual contact. These
         * frames share the same validated envelope and support minimum; axes,
         * whole-body scale, upper flesh and collision bounds never morph.
         * Floor contact settles in 70 ms, adhesion in 98 ms. */
        age=cg.time-started;period=i==8?14:10;
        if(age<period*7) {
            le->refEntity.oldframe=i+age/period;
            le->refEntity.frame=le->refEntity.oldframe+1;
            le->refEntity.backlerp=1.0f-(age%period)/(float)period;return qtrue;
        }
        /* Keep the final contact pose after the bounded impact response. */
        le->refEntity.frame=le->refEntity.oldframe=i==8?15:31;
        le->refEntity.backlerp=0;return qfalse;
    }
    age=cg.time-started;
    period=i==20?22:40;
    if(i==20) {
        /* Blend from the held pose, including a slide interrupted by geometry. */
        if(age>=0 && age<period) {
            le->refEntity.oldframe=le->ovaGoreReleaseFrame;le->refEntity.frame=20;
            le->refEntity.backlerp=1.0f-age/(float)period;return qtrue;
        }
        age-=period;
    }
    if(age<0 || age>=(i==20?period*3:280)) {
        /* Hold attached and settled poses. A real new impulse restores the
         * original flying geometry; no entity-axis scale changes are used. */
        le->refEntity.frame=le->refEntity.oldframe=age>=280?(i==8?15:i==24?31:0):0;
        le->refEntity.backlerp=0;return qfalse;
    }
    le->refEntity.oldframe=i+age/period;le->refEntity.frame=le->refEntity.oldframe+1;
    le->refEntity.backlerp=1.0f-(age%period)/(float)period;return qtrue;
}
static qboolean OVA_GoreReflect(localEntity_t *le,const trace_t *trace) {
    vec3_t velocity,tangent,point,escape;float normalSpeed,shear,outNormal,retention;
    int hitTime,hold=0;
    if(!OVA_GorePart(le))return qfalse;
    OVA_GorePhysicsInit(le);OVA_GoreContactPoint(le,trace,point);
    if(trace->startsolid || trace->allsolid) {
        /* Sliding/moving geometry can invalidate a previously valid hull.
         * Use the same bounded recovery as flight, never freeze in solid. */
        BG_EvaluateTrajectoryDelta(&le->pos,cg.time,velocity);
        if(!OVA_PlaceGib(le,le->refEntity.origin,le->refEntity.origin)) {
            CG_FreeLocalEntity(le);return qtrue;
        }
        VectorCopy(le->refEntity.origin,le->pos.trBase);
        VectorCopy(velocity,le->pos.trDelta);le->pos.trTime=cg.time;
        le->pos.trType=TR_GRAVITY;le->ovaGoreState=GIB_FLYING;
        le->ovaGoreMotionTime=le->ovaGoreFlightTime=cg.time;
        return qtrue;
    }
    hitTime=le->ovaGoreContactClock>0?le->ovaGoreContactClock-1:cg.time-cg.frametime+(int)(cg.frametime*trace->fraction);
    BG_EvaluateTrajectoryDelta(&le->pos,hitTime,velocity);
    {
        int seed=(int)(le->bounceFactor*0x1000000);
        float r=(Q_random(&seed)+Q_random(&seed))*0.5f;
        le->bounceFactor=OVA_GS(BOUNCE)*(1-r*OVA_GS(BOUNCE_RANDOM));
        le->ovaGoreRestitution=le->bounceFactor;
    }
    le->ovaSupportEntity=trace->entityNum>=MAX_CLIENTS && trace->entityNum<ENTITYNUM_WORLD?trace->entityNum+1:0;
    normalSpeed=DotProduct(velocity,trace->plane.normal);
    VectorMA(velocity,-normalSpeed,trace->plane.normal,tangent);
    shear=VectorLength(tangent);
    VectorMA(trace->endpos,0.125f,trace->plane.normal,le->refEntity.origin);
    VectorCopy(le->refEntity.origin,le->pos.trBase);le->pos.trTime=hitTime;
    VectorCopy(trace->plane.normal,le->ovaGoreSupport);
    le->ovaGoreMotionTime=cg.time;
    if(trace->entityNum==ENTITYNUM_WORLD && trace->plane.normal[2]<0.65f &&
       !(trace->surfaceFlags&(SURF_SKY|SURF_NODRAW|SURF_NOMARKS)) &&
       normalSpeed<=-40 && normalSpeed>=-700 &&
       OVA_GoreWallProfile(le,trace->plane.normal) &&
       (hold=OVA_GoreHoldTime(le,-normalSpeed,shear,trace->plane.normal[2]))>0 &&
       OVA_GoreSupportPatch(le,point,trace->plane.normal,escape) && OVA_BeginGoreStick(le)) {
        le->ovaGoreState=trace->plane.normal[2]<-0.65f?GIB_STUCK_CEILING:GIB_STUCK_WALL;
        le->ovaContactTime=cg.time;
        le->ovaGoreReleaseTime=cg.time>0x7fffffff-hold?0x7fffffff:cg.time+hold;
        le->pos.trType=TR_STATIONARY;
        if(!OVA_GoreSurfacePose(le,point,trace->plane.normal)) {
            CG_FreeLocalEntity(le);return qtrue;
        }
        VectorClear(le->pos.trDelta);VectorClear(le->angles.trDelta);
        OVA_GoreAnimate(le);
        if(le->ovaGoreState==GIB_STUCK_WALL || le->ovaGoreState==GIB_STUCK_CEILING) {
            float overhang;
            le->ovaGoreSeatOffset=OVA_GibContactBand(le,escape,&overhang);
        }
        /* WorldContact already emitted the one actual-impact cue. */
        return qtrue;
    }
    /* Normal restitution and tangential friction are separate: glancing hits
     * preserve lateral motion; no collision adds kinetic energy. */
    /* Most floor hits flatten into contact. Some light pieces make one short
     * rebound after a hard fall. A later contact follows the normal rest path. */
    outNormal=0.0f;
    if(trace->plane.normal[2]<=0.65f)
        outNormal=MAX(0.0f,-normalSpeed*le->ovaGoreRestitution/(1.0f+0.12f*le->ovaGoreMass));
    else if(le->ovaGoreState==GIB_FLYING && normalSpeed< -240.0f)
        outNormal=MIN(74.0f,-normalSpeed*le->ovaGoreRestitution*.55f*
            le->ovaGoreRoundness/(1.0f+.4f*le->ovaGoreMass));
    retention=OVA_TangentRetention(shear,-normalSpeed,outNormal,le->ovaGoreFriction);
    VectorScale(tangent,retention,le->pos.trDelta);
    VectorMA(le->pos.trDelta,outNormal,trace->plane.normal,le->pos.trDelta);
    OVA_GoreSpin(le,velocity,trace->plane.normal,1.0f-retention);
    if(trace->plane.normal[2]>0.65f && outNormal<OVA_GORE_REST_NORMAL_SPEED) {
        if(trace->entityNum==ENTITYNUM_WORLD && !OVA_GoreSupportPatch(le,point,trace->plane.normal,escape) &&
           OVA_GoreOpenEdge(le,escape,trace->plane.normal)) {
            /* No stable support polygon: bounded settling clears the corner
             * instead of repeatedly cancelling gravity at the same spot. */
            OVA_GoreContactFall(le,escape,velocity);
            le->pos.trType=TR_GRAVITY;le->ovaGoreState=GIB_BOUNCING;return qtrue;
        }
        /* Rounded pieces retain enough tangent speed to roll out after a bounce.
         * The slide group still loses more speed and leaves contact smears. */
        retention=OVA_TangentRetention(shear,-normalSpeed,0,le->ovaGoreFriction*(OVA_GoreRolls(le) ? .48f : .77f));
        VectorScale(tangent,retention,le->pos.trDelta);
        le->ovaGoreState=VectorLength(le->pos.trDelta)>OVA_GORE_REST_SPEED?GIB_SLIDING:GIB_RESTING;
        le->pos.trType=le->ovaGoreState==GIB_SLIDING?TR_LINEAR:TR_STATIONARY;
        if(le->ovaGoreState==GIB_RESTING)VectorClear(le->pos.trDelta);
        VectorClear(le->angles.trDelta);
        if(!OVA_GoreSurfacePose(le,point,trace->plane.normal)) {
            CG_FreeLocalEntity(le);return qtrue;
        }
        OVA_GoreAnimate(le);
    } else {le->pos.trType=TR_GRAVITY;le->ovaGoreState=GIB_BOUNCING;}
    return qtrue;
}
static void OVA_GoreSlideVelocity(localEntity_t *le,float dt) {
    vec3_t gravity;float speed,drop;
    VectorSet(gravity,0,0,-DEFAULT_GRAVITY);
    VectorMA(gravity,-DotProduct(gravity,le->ovaGoreSupport),le->ovaGoreSupport,gravity);
    VectorMA(le->pos.trDelta,dt,gravity,le->pos.trDelta);
    speed=VectorLength(le->pos.trDelta);
    drop=DEFAULT_GRAVITY*le->ovaGoreFriction*(OVA_GoreRolls(le) ? .68f : 1.0f)*MAX(0.0f,le->ovaGoreSupport[2])*dt;
    if(speed<=drop)VectorClear(le->pos.trDelta);
    else if(speed>0)VectorScale(le->pos.trDelta,(speed-drop)/speed,le->pos.trDelta);
}
/* Sample displacement in contact time so the motion is independent of FPS.
 * The two slide variants yield at different times and accelerate before release. */
/* Roll about the direction of travel and seat the rotated hull on the
 * same plane. The clearance check keeps the larger diagonal out of the floor. */
static void OVA_GoreRollOnFloor(localEntity_t *le,const vec3_t point,const vec3_t normal,float distance,float dt) {
    vec3_t spin,axes[3],rotated,mins,maxs,rest;
    trace_t clearance;
    float rollingFraction,alignment;
    float degrees,offset=0,settling;
    int i;

    if (distance<.01f || dt<=0 || OVA_GS(ROTATION)<=0) return;
    CrossProduct(normal,le->pos.trDelta,spin);
    if (VectorNormalize(spin)<.01f) return;
    alignment=DotProduct(spin,le->refEntity.axis[0])/MAX(.001f,le->ovaGoreScale[0]);
    rollingFraction=MAX(le->ovaGoreRoundness*le->ovaGoreRoundness,le->ovaGoreAxialRoll*alignment*alignment);
    rollingFraction=Com_Clamp(0,.94f,1.28f*rollingFraction-.14f);
    settling=Com_Clamp(0.0f,1.0f,(distance/dt-OVA_GORE_REST_SPEED)/60.0f);
    degrees=MIN(1000.0f*dt,distance*57.3f/MAX(2.0f,le->ovaGibRadius)*rollingFraction)*settling;
    if (degrees<.001f) return;
    AxisCopy(le->refEntity.axis,axes);
    for (i=0;i<3;i++) {
        RotatePointAroundVector(rotated,spin,axes[i],degrees);
        VectorCopy(rotated,le->refEntity.axis[i]);
    }
    OVA_GoreHull(le,mins,maxs);
    for (i=0;i<3;i++) offset-=normal[i]*(normal[i]>=0?mins[i]:maxs[i]);
    VectorMA(point,offset+.125f,normal,rest);
    CG_Trace(&clearance,rest,mins,maxs,rest,-1,CONTENTS_SOLID);
    if (clearance.startsolid || clearance.allsolid) {
        AxisCopy(axes,le->refEntity.axis);
        return;
    }
    VectorCopy(rest,le->refEntity.origin);
    VectorCopy(rest,le->pos.trBase);
}

static float OVA_GoreWallSlideStep(const localEntity_t *le,int elapsed) {
    const int duration = MAX(1, le->ovaGoreReleaseTime - le->ovaContactTime);
    const float hold = Com_Clamp(.12f,.43f,.43f-.31f*le->ovaGoreSlideDistance/MAX(1.0f,3.5f*le->ovaGibRadius));
    const float distance = le->ovaGoreSlideDistance;
    const float age = (float)(cg.time - le->ovaContactTime);
    const float from = (age - Com_Clamp(0, 100, elapsed)) / duration;
    const float to = age / duration;
    const float prev = Com_Clamp(0, 1, (from - hold) / (1 - hold));
    const float next = Com_Clamp(0, 1, (to - hold) / (1 - hold));

    return distance * (next * next * next - prev * prev * prev);
}
static qboolean OVA_GoreTick(localEntity_t *le) {
    qboolean animating;int elapsed,i,contents;float dt,spinSpeed;vec3_t spinAxis,rotated,end,gravity;vec3_t savedAxes[3];
    trace_t trace,support;
    if(!OVA_GorePart(le))return qfalse;
    OVA_GorePhysicsInit(le);
    animating=(le->ovaGoreState!=GIB_STUCK_WALL && le->ovaGoreState!=GIB_STUCK_CEILING) ||
        cg.time<le->ovaGoreReleaseTime ? OVA_GoreAnimate(le) : qtrue;
    elapsed=cg.time-le->ovaGoreMotionTime;
    if(elapsed<0){le->ovaGoreMotionTime=cg.time;elapsed=0;}
    /* An ordinary cosmetic hit sets gravity and wakes this same pooled object.
     * This also cancels sticking/sliding without making Generation1 fragmentable. */
    if(le->pos.trType==TR_GRAVITY && (le->ovaGoreState==GIB_RESTING ||
       le->ovaGoreState==GIB_SLIDING || le->ovaGoreState==GIB_STUCK_WALL ||
       le->ovaGoreState==GIB_STUCK_CEILING)){
        if(le->ovaGoreState==GIB_STUCK_WALL || le->ovaGoreState==GIB_STUCK_CEILING)
            OVA_GoreReleaseSound(le);
        OVA_EndGoreStick(le);le->ovaGoreState=GIB_FLYING;
    }
    if(le->ovaGoreState==GIB_STUCK_WALL || le->ovaGoreState==GIB_STUCK_CEILING) {
        vec3_t lever;
        float overhang,arm,omega;
        // Cross one event-relative deadline. Long holds never emit a
        // stream and a frame hitch cannot backfill a burst.
        if(cg_modernBlood.integer && cg_blood.integer && OVA_GS(PARTICLES) &&
           cg.time<le->ovaGoreReleaseTime && cg.time>le->ovaContactTime) {
            int deadline=le->ovaContactTime+145+(int)((le->ovaGoreSeed>>9)&255u);
            if(cg.time>=deadline && cg.time-cg.frametime<deadline) {
                vec3_t bead,drift;
                VectorMA(le->refEntity.origin,1.f,le->ovaGoreSupport,bead);
                VectorScale(le->ovaGoreSupport,16.f,drift);
                drift[2]-=56.f;
                CG_ShedBlood(bead,drift);
            }
        }
        /* The fixed hold is an upper bound. Detach earlier if the contact
         * band has retreated far enough to overload the remaining edge. */
        if(animating && cg.time<le->ovaGoreReleaseTime) {
            le->ovaGoreSeatOffset=OVA_GibContactBand(le,lever,&overhang);
            if(le->refEntity.oldframe>=16 && le->refEntity.oldframe<=18 &&
               overhang*(1.0f+.12f*le->ovaGoreMass)>.57f)
                le->ovaGoreReleaseTime=cg.time;
        }
        if(cg.time<le->ovaGoreReleaseTime) {
            /* Smooth per-frame sweep; expensive footprint checks remain at
             * ten per second. Missing support releases, floor contact settles. */
            if(le->ovaGoreState==GIB_STUCK_WALL && le->ovaGoreSlideDistance>0 && elapsed>0) {
                float step=OVA_GoreWallSlideStep(le,elapsed);
                qboolean checkSupport=cg.time>=le->ovaGoreSlideProbe;
                VectorSet(gravity,0,0,-1);
                VectorMA(gravity,-DotProduct(gravity,le->ovaGoreSupport),le->ovaGoreSupport,gravity);
                VectorMA(le->refEntity.origin,step,gravity,end);
                OVA_GoreTrace(le,&trace,le->refEntity.origin,end);
                VectorMA(le->ovaContactOrigin,step,gravity,spinAxis);
                VectorScale(gravity,step*1000.0f/MIN(elapsed,100),le->pos.trDelta);
                if(trace.fraction<1 && !trace.startsolid && !trace.allsolid && trace.plane.normal[2]>.65f) {
                    OVA_EndGoreStick(le);le->pos.trType=TR_GRAVITY;le->pos.trTime=cg.time;
                    OVA_GoreWorldContact(le,&trace);OVA_GoreReflect(le,&trace);return qtrue;
                }
                if(trace.fraction<1 || trace.startsolid || trace.allsolid ||
                   (checkSupport && !OVA_GoreSupportPatch(le,spinAxis,le->ovaGoreSupport,rotated)))le->ovaGoreReleaseTime=cg.time;
                else {
                    VectorCopy(end,le->refEntity.origin);VectorCopy(end,le->pos.trBase);
                    VectorCopy(spinAxis,le->ovaContactOrigin);le->ovaGoreMotionTime=cg.time;
                    if(checkSupport) {
                        le->ovaGoreSlideProbe=cg.time+100;
                        OVA_GoreWallSlideMark(le,spinAxis);
                    }
                }
            }
            if(cg.time<le->ovaGoreReleaseTime)return qtrue;
        }
        le->ovaGoreReleaseFrame=le->refEntity.backlerp>=0.5f?le->refEntity.oldframe:le->refEntity.frame;
        OVA_EndGoreStick(le);le->ovaGoreState=GIB_RELEASING;le->pos.trType=TR_GRAVITY;
        le->pos.trTime=cg.time;VectorCopy(le->refEntity.origin,le->pos.trBase);
        /* Gravity acts at the centre, about the hinge left by the actual
         * peeling vertices. Transfer its rotation to the free body's initial
         * velocity, then let the ordinary swept flight own every contact. */
        OVA_GibContactBand(le,lever,&overhang);
        VectorSet(gravity,0,0,-1);
        CrossProduct(lever,gravity,spinAxis);
        arm=VectorNormalize(spinAxis);
        VectorClear(le->angles.trDelta);
        if(arm>.01f && OVA_GS(ROTATION)>0) {
            float inertia=.4f*le->ovaGibRadius*le->ovaGibRadius+VectorLengthSquared(lever);
            omega=DEFAULT_GRAVITY*arm/MAX(1.0f,inertia)*(.035f+.045f*MIN(1.0f,overhang));
            omega=MIN(6.0f,omega);
            VectorScale(spinAxis,omega*57.29578f*OVA_GS(ROTATION),le->angles.trDelta);
            CrossProduct(spinAxis,lever,end);
            VectorMA(le->pos.trDelta,omega,end,le->pos.trDelta);
        }
        arm=DotProduct(le->pos.trDelta,le->ovaGoreSupport);
        if(arm<0)VectorMA(le->pos.trDelta,-arm,le->ovaGoreSupport,le->pos.trDelta);
        OVA_GoreReleaseSound(le);le->ovaGoreReleaseTime=cg.time;le->ovaGoreMotionTime=cg.time;elapsed=0;
    }
    if(le->pos.trType==TR_STATIONARY){
        le->ovaGoreState=GIB_RESTING;
        if(le->ovaSupportEntity && elapsed>0) {
            CG_AdjustPositionForMover(le->refEntity.origin,le->ovaSupportEntity-1,le->ovaGoreMotionTime,cg.time,end);
            VectorCopy(end,le->refEntity.origin);VectorCopy(end,le->pos.trBase);le->ovaGoreMotionTime=cg.time;
            VectorCopy(end,gravity);gravity[2]-=3;OVA_GoreTrace(le,&support,end,gravity);
            if(support.fraction>=1 || support.startsolid || support.allsolid) {
                le->ovaSupportEntity=0;le->pos.trType=TR_GRAVITY;le->pos.trTime=cg.time;le->ovaGoreFlightTime=cg.time;
                le->ovaGoreState=GIB_FLYING;
            }
            return qtrue;
        }
        if(!le->ovaPoolSpawned && le->ovaContactValid) {
            le->ovaPoolSpawned=1;
            if(le->ovaContactNormal[2]>0.85f && OVA_GS(POOLS))
                OVA_BloodPool(le->ovaContactOrigin,le->ovaContactNormal,Com_Clamp(1.75f,20.0f,le->ovaGibRadius*1.65f));
        }
        if (!le->ovaGoreFloorSettled && le->ovaContactValid && le->ovaGoreSupport[2]>.65f) {
            if (elapsed>=12) {
                OVA_GibSeatFloor(le,qfalse);
                le->ovaGoreFloorSettled=!animating;
                le->ovaGoreMotionTime=cg.time;
            }
            return qtrue;
        }
        return animating;
    }
    dt=MIN(elapsed,100)/1000.0f;le->ovaGoreMotionTime=cg.time;
    if(le->ovaGoreState==GIB_SLIDING) {
        vec3_t displacement;
        if(!elapsed)return qtrue;
        OVA_GoreSlideVelocity(le,dt);
        /* Sweep from the current contact pose. Apply the distance-driven
         * rotation only after the support and hull clearance checks. */
        VectorMA(le->refEntity.origin,dt,le->pos.trDelta,end);
        OVA_GoreTrace(le,&trace,le->refEntity.origin,end);
        contents=CG_PointContents(trace.endpos,-1);
        if(contents&CONTENTS_NODROP) {
            CG_FreeLocalEntity(le);return qtrue;
        }
        if(trace.fraction<1 || trace.startsolid || trace.allsolid) {
            OVA_GoreWorldContact(le,&trace);OVA_GoreReflect(le,&trace);return qtrue;
        }
        if(contents&CONTENTS_WATER)
            VectorScale(le->pos.trDelta,OVA_GoreWaterDamping(le,dt),le->pos.trDelta);
        VectorSubtract(end,le->refEntity.origin,displacement);
        VectorCopy(end,le->refEntity.origin);VectorCopy(end,le->pos.trBase);le->pos.trTime=cg.time;
        VectorMA(end,0.5f,le->ovaGoreSupport,gravity);VectorMA(end,-2.0f,le->ovaGoreSupport,end);
        OVA_GoreTrace(le,&support,gravity,end);
        if(support.fraction>=1 || support.startsolid || support.allsolid || support.plane.normal[2]<=0.65f) {
            le->ovaGoreFloorTravel=0;
            VectorCopy(le->pos.trDelta,gravity);
            OVA_GoreContactFall(le,gravity,gravity);
            le->ovaGoreState=GIB_FLYING;
        } else {
            trace_t center;vec3_t probe;qboolean centerOnTread,stopping;
            OVA_GoreContactPoint(le,&support,end);
            /* A hull corner touching the upper tread is not support for the
             * center over the next tread. Previously only slow pieces checked
             * this, so fast chunks slid in the air one stair above the floor. */
            VectorMA(end,1.0f,support.plane.normal,probe);
            VectorMA(end,-2.0f,support.plane.normal,gravity);
            CG_Trace(&center,probe,NULL,NULL,gravity,-1,CONTENTS_SOLID);
            centerOnTread = !center.startsolid && !center.allsolid &&
                center.fraction<1 && center.entityNum==support.entityNum &&
                DotProduct(center.plane.normal,support.plane.normal)>.95f;
            stopping = VectorLengthSquared(le->pos.trDelta) <=
                OVA_GORE_REST_SPEED*OVA_GORE_REST_SPEED;
            VectorCopy(le->pos.trDelta,gravity);
            if (support.entityNum==ENTITYNUM_WORLD &&
                (!centerOnTread || ((stopping || cg.time>=le->ovaGoreSlideProbe) &&
                    !OVA_GoreSupportPatch(le,end,support.plane.normal,gravity))) &&
                OVA_GoreOpenEdge(le,gravity,support.plane.normal)) {
                le->ovaGoreFloorTravel=0;
                OVA_GoreContactFall(le,gravity,le->pos.trDelta);
                le->pos.trType=TR_GRAVITY;le->ovaGoreState=GIB_FLYING;
            } else {
                /* Follow the actual support sweep rather than keeping the
                 * previous tread's height. Geometry/volume are unchanged. */
                VectorMA(support.endpos,.125f,support.plane.normal,le->refEntity.origin);
                VectorCopy(le->refEntity.origin,le->pos.trBase);
                VectorCopy(support.plane.normal,le->ovaGoreSupport);
                VectorCopy(end,le->ovaContactOrigin);VectorCopy(support.plane.normal,le->ovaContactNormal);
                OVA_GoreFloorSlideMark(le,&center,displacement);
                if (cg.time>=le->ovaGoreSlideProbe) le->ovaGoreSlideProbe=cg.time+80;
                if(stopping) {
                    le->pos.trType=TR_STATIONARY;le->ovaGoreState=GIB_RESTING;VectorClear(le->pos.trDelta);
                    if (!OVA_GoreSurfacePose(le,end,support.plane.normal)) CG_FreeLocalEntity(le);
                } else {
                    OVA_GoreRollOnFloor(le,end,support.plane.normal,VectorLength(displacement),dt);
                }
            }
        }
        return qtrue;
    }
    VectorCopy(le->angles.trDelta,spinAxis);spinSpeed=VectorLength(spinAxis);
    /* Repeated corner bounces can decay spin into float subnormals. Their
     * squared norm loses precision before sqrt; normalizing that tiny vector
     * produces a non-unit rotation basis and scales/shears the actual mesh,
     * even when the intended rotation is effectively zero. Stop only invisible
     * sub-thousandth-degree/s rotation, before division. Never clamp/rebuild
     * model axes or touch the ordinary positive-speed tumble/linear physics. */
    if(spinSpeed>0.001f)VectorScale(spinAxis,1.0f/spinSpeed,spinAxis);
    else spinSpeed=0;
    AxisCopy(le->refEntity.axis,savedAxes);
    if(dt>0 && spinSpeed>0)for(i=0;i<3;i++) {
        RotatePointAroundVector(rotated,spinAxis,le->refEntity.axis[i],spinSpeed*dt);
        VectorCopy(rotated,le->refEntity.axis[i]);
    }
    if(dt>0 && spinSpeed>0) {
        OVA_GoreTrace(le,&trace,le->refEntity.origin,le->refEntity.origin);
        if(trace.startsolid || trace.allsolid)AxisCopy(savedAxes,le->refEntity.axis);
    }
    return qfalse;
}
