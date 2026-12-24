/* Cosmetic damage never modifies a gameplay trace or living target.
 * Iterate registered gib lists only on a weapon event. No damage cooldown: every
 * shotgun pellet contributes. Particle/audio budgets never suppress damage. */
#define OVA_GIB_MODEL_CACHE 32
#define OVA_GIB_REACTIONS 32
#define OVA_GIB_CHILD_BUDGET 32
#define OVA_GIB_PARTICLE_BUDGET 12
#define OVA_GIB_SOUND_INTERVAL 200
typedef struct {qhandle_t model;float radius;int health;vec3_t mins,maxs;} ovaGibModel_t;
typedef struct {
    vec3_t center,direction,velocity,normal,contact;
    refEntity_t model;
    localEntity_t *splitParent;
    float radius;
    int destroyed,size,corpse,supported,damage;
} ovaGibReaction_t;
static ovaGibModel_t ovaGibModels[OVA_GIB_MODEL_CACHE];
static int ovaGibParticleFrame,ovaGibParticles,ovaGibChildren,ovaGibSoundTime;
static int ovaGoreLightningTime[MAX_CLIENTS];
static qboolean ovaGoreLightningActive[MAX_CLIENTS];

static void OVA_ResetGibDamage(void) {
    memset(ovaGibModels,0,sizeof(ovaGibModels));
    memset(ovaGoreLightningTime,0,sizeof(ovaGoreLightningTime));
    memset(ovaGoreLightningActive,0,sizeof(ovaGoreLightningActive));
    ovaGibParticleFrame=ovaGibParticles=ovaGibChildren=0;ovaGibSoundTime=-OVA_GIB_SOUND_INTERVAL;
}
void OVA_InitGibState(localEntity_t *le) {
    vec3_t mins,maxs,extent;
    float radius;
    int i,slot=-1;
    OVA_RegisterPhysicalGib(le);
    for(i=0;i<OVA_GIB_MODEL_CACHE;i++) {
        if(ovaGibModels[i].model && ovaGibModels[i].model==le->refEntity.hModel) {
            le->ovaGibModelIndex=i;le->ovaGibRadius=ovaGibModels[i].radius;le->ovaGibHealth=ovaGibModels[i].health;return;
        }
        if(!ovaGibModels[i].model && slot<0)slot=i;
    }
    trap_R_ModelBounds(le->refEntity.hModel,mins,maxs);
    VectorSubtract(maxs,mins,extent);
    radius=0.5f*MAX(extent[0],MAX(extent[1],extent[2]));
    radius=MAX(3.0f,MIN(16.0f,radius));
    le->ovaGibModelIndex=slot;le->ovaGibRadius=radius;le->ovaGibHealth=(int)(radius*6.0f);
    if(slot>=0 && le->refEntity.hModel) {
        ovaGibModels[slot].model=le->refEntity.hModel;
        ovaGibModels[slot].radius=radius;ovaGibModels[slot].health=le->ovaGibHealth;
        VectorCopy(mins,ovaGibModels[slot].mins);VectorCopy(maxs,ovaGibModels[slot].maxs);
    }
}
/* Cached frame-zero model bounds transformed by current scaled orientation.
 * MD3 frame-zero bounds already enclose every animation pose. A small fixed
 * epsilon avoids visible hovering caused by the former extra five-percent pad. */
static void OVA_GoreHull(localEntity_t *le,vec3_t mins,vec3_t maxs) {
    int slot=le->ovaGibModelIndex,i,j;float lo,hi;
    /* Dead pose origins retain the player feet offset. A point trace would
     * lower the entire rendered body24 units through the supporting floor. */
    if(le->leFlags&LEF_OVA_CORPSE) {
        VectorSet(mins,-15,-15,MINS_Z);VectorSet(maxs,15,15,-8);return;
    }
    if(slot<0 || slot>=OVA_GIB_MODEL_CACHE || ovaGibModels[slot].model!=le->refEntity.hModel) {
        float r=MAX(1.5f,le->ovaGibRadius);VectorSet(mins,-r,-r,-r);VectorSet(maxs,r,r,r);return;
    }
    VectorClear(mins);VectorClear(maxs);
    for(j=0;j<3;j++)for(i=0;i<3;i++) {
        lo=le->refEntity.axis[i][j]*ovaGibModels[slot].mins[i];
        hi=le->refEntity.axis[i][j]*ovaGibModels[slot].maxs[i];
        mins[j]+=MIN(lo,hi);maxs[j]+=MAX(lo,hi);
    }
    for(j=0;j<3;j++){mins[j]-=0.125f;maxs[j]+=0.125f;}
}
static void OVA_GoreTrace(localEntity_t *le,trace_t *trace,const vec3_t start,const vec3_t end) {
    vec3_t mins,maxs;OVA_GoreHull(le,mins,maxs);
    CG_Trace(trace,start,mins,maxs,end,-1,CONTENTS_SOLID);
}
qboolean OVA_PlaceGib(localEntity_t *le,const vec3_t center,const vec3_t desired) {
    vec3_t base,goal,candidate,mins,maxs;trace_t point,hull;int attempt,axis;float distance;
    qboolean haveBounds=qfalse;
    VectorCopy(center,base);VectorCopy(desired,goal);
    for(attempt=0;attempt<20;attempt++) {
        if(attempt==0)VectorCopy(goal,candidate);
        else if(attempt==1)VectorCopy(base,candidate);
        else {
            VectorCopy(base,candidate);axis=(attempt-2)%6;
            distance=4.0f*(1+(attempt-2)/6);
            candidate[axis/2]+=(axis&1)?-distance:distance;
        }
        CG_Trace(&point,base,NULL,NULL,candidate,-1,CONTENTS_SOLID);
        if(point.startsolid || point.allsolid || point.fraction<1)continue;
        if(!haveBounds) {
            OVA_GoreHull(le,mins,maxs);
            haveBounds=qtrue;
        }
        CG_Trace(&hull,candidate,mins,maxs,candidate,-1,CONTENTS_SOLID);
        if(hull.startsolid || hull.allsolid ||
           (CG_PointContents(candidate,-1)&CONTENTS_NODROP))continue;
        VectorCopy(candidate,le->refEntity.origin);VectorCopy(candidate,le->pos.trBase);return qtrue;
    }
    return qfalse;
}
static void OVA_GoreContactPoint(localEntity_t *le,const trace_t *trace,vec3_t point) {
    vec3_t mins,maxs;float distance=0;int i;
    OVA_GoreHull(le,mins,maxs);
    for(i=0;i<3;i++)distance-=trace->plane.normal[i]*(trace->plane.normal[i]>=0?mins[i]:maxs[i]);
    VectorMA(trace->endpos,-distance,trace->plane.normal,point);
}
/* Shared bounds-derived cosmetic mass; no gameplay balance value. */
float OVA_GoreRelativeMass(float radius) {
    float size=MAX(1.5f,radius)/8.0f;
    /* Primary parts are radius<=16 (mass<=8); radius32 corpses weigh64. */
    return MAX(0.2f,MIN(64.0f,size*size*size));
}
/* Existing visual coefficients centralized; not gameplay/QL tuning values. */
static const struct {
    float hitBase,hitDamageScale,hitMax,hitLift;
    float childImpulse,childSpreadX,childSpreadY,childLift;
    float launchBase,launchDamageWeight,launchOverkillWeight,launchPowerMax;
    float launchNormal,launchIncidence,explosiveScale,continuousScale,unknownScale,explosiveLift;
} ovaGoreImpulseConfig={100,4,460,60,160,65,40,120,85,0.65f,0.45f,180,0.7f,0.15f,1.2f,0.78f,0.45f,55};
static float OVA_GoreHitForce(int damage) {
    return MIN(ovaGoreImpulseConfig.hitMax,ovaGoreImpulseConfig.hitBase+damage*ovaGoreImpulseConfig.hitDamageScale);
}
float OVA_GoreMassResponse(float radius) {return 1.0f/(1.0f+OVA_GoreRelativeMass(radius));}
int OVA_GoreWeaponDamage(int weapon) {
    switch(weapon) {
    case WP_GAUNTLET:return cgs.ovaVanilla?50:100;
    case WP_MACHINEGUN:return 5;
    case WP_SHOTGUN:return (cgs.ratFlags&RAT_NEWSHOTGUN)?9:10;
    case WP_LIGHTNING:return cgs.ovaVanilla?6:7;
    case WP_RAILGUN:return 80;
    default:return 0; /* No invented unsupported weapon damage. */
    }
}
float OVA_GoreBlastRadius(int weapon) {
    return weapon==WP_GRENADE_LAUNCHER?150.0f:weapon==WP_ROCKET_LAUNCHER?120.0f:0;
}
static qboolean OVA_GoreExplosiveMOD(int mod) {
    return mod==MOD_ROCKET || mod==MOD_ROCKET_SPLASH || mod==MOD_GRENADE || mod==MOD_GRENADE_SPLASH;
}
float OVA_GoreLaunchImpulse(int mod,int damage,int overkill,float incidence,qboolean knownDirection) {
    float power=MAX(0.0f,damage*ovaGoreImpulseConfig.launchDamageWeight+overkill*ovaGoreImpulseConfig.launchOverkillWeight);
    float impulse=ovaGoreImpulseConfig.launchBase+MIN(power,ovaGoreImpulseConfig.launchPowerMax)*
        (ovaGoreImpulseConfig.launchNormal+ovaGoreImpulseConfig.launchIncidence*incidence);
    if(OVA_GoreExplosiveMOD(mod))impulse*=ovaGoreImpulseConfig.explosiveScale;
    else if(mod==MOD_MACHINEGUN || mod==MOD_LIGHTNING)impulse*=ovaGoreImpulseConfig.continuousScale;
    return knownDirection?impulse:impulse*ovaGoreImpulseConfig.unknownScale;
}
float OVA_GoreLaunchLift(int mod) {return OVA_GoreExplosiveMOD(mod)?ovaGoreImpulseConfig.explosiveLift:0;}
/* Existing shared weapon cadence,50ms, not one cosmetic hit per draw frame. */
qboolean OVA_GoreLightningReady(const centity_t *cent) {
    int client=cent->currentState.clientNum;unsigned int elapsed;
    if(client<0 || client>=MAX_CLIENTS || cent->currentState.number!=client)return qfalse;
    if(cgs.gametype!=GT_ELIMINATION || !cg_gore.integer ||
       cent->currentState.weapon!=WP_LIGHTNING || !(cent->currentState.eFlags&EF_FIRING) ||
       (cent->currentState.eFlags&(EF_DEAD|EF_NODRAW)) || cgs.clientinfo[client].team==TEAM_SPECTATOR) {
        ovaGoreLightningActive[client]=qfalse;return qfalse;
    }
    if(!ovaGoreLightningActive[client] || cg.time<ovaGoreLightningTime[client]) {
        ovaGoreLightningActive[client]=qtrue;ovaGoreLightningTime[client]=cg.time;return qtrue;
    }
    elapsed=(unsigned int)cg.time-(unsigned int)ovaGoreLightningTime[client];
    if(elapsed<50u)return qfalse;
    /* Maintain phase at125/250/500FPS; skip missed pulses without catch-up bursts. */
    ovaGoreLightningTime[client]=cg.time-(int)(elapsed%50u);return qtrue;
}
static void OVA_GoreHitTorque(localEntity_t *le,const vec3_t point,
                              const vec3_t center,const vec3_t direction,int damage) {
    vec3_t lever,torque;float inertia,impulse;int i;
    if(le->leFlags&(LEF_OVA_CORPSE|LEF_OVA_RESIDUE))return;
    VectorSubtract(point,center,lever);CrossProduct(lever,direction,torque);
    inertia=(1.0f+OVA_GoreRelativeMass(le->ovaGibRadius))*MAX(1.0f,le->ovaGibRadius*le->ovaGibRadius);
    impulse=OVA_GoreHitForce(damage);
    for(i=0;i<3;i++)le->angles.trDelta[i]=MAX(-720.0f,MIN(720.0f,
        le->angles.trDelta[i]+torque[i]*impulse*0.8f/inertia));
}
static void OVA_GibCenter(localEntity_t *le,vec3_t center) {
    if(le->pos.trType==TR_STATIONARY)VectorCopy(le->refEntity.origin,center);
    else BG_EvaluateTrajectory(&le->pos,cg.time,center);
}
static void OVA_ApplyGibDamage(localEntity_t *le,int damage,const vec3_t center,
                               const vec3_t direction,ovaGibReaction_t *reaction) {
    vec3_t velocity;
    if(le->ovaGibHealth<=0)OVA_InitGibState(le);
    /* Every positive hit consumes a flesh piece. Corpse durability is separate
     * and keeps its existing primary-gib trigger. No gameplay damage changes. */
    if(damage<=0)return;
    le->ovaGibHealth=!(le->leFlags&LEF_OVA_CORPSE) || damage>=le->ovaGibHealth?
        0:le->ovaGibHealth-damage;
    le->ovaHitCount++;le->ovaLastHitTime=cg.time;
    if(reaction) {
        VectorCopy(center,reaction->center);VectorCopy(direction,reaction->direction);
        reaction->model=le->refEntity;reaction->radius=le->ovaGibRadius;
        reaction->damage=damage;reaction->size=MAX(0,MIN(2,le->ovaGibSize));
        reaction->destroyed=le->ovaGibHealth<=0;
        reaction->splitParent=NULL;
        reaction->corpse=(le->leFlags&LEF_OVA_CORPSE)!=0;
        reaction->supported=le->ovaContactValid &&
            (le->pos.trType==TR_STATIONARY || le->ovaGoreState==GIB_SLIDING ||
             le->ovaGoreState==GIB_STUCK_WALL || le->ovaGoreState==GIB_STUCK_CEILING);
        VectorCopy(le->ovaContactOrigin,reaction->contact);
        if (le->ovaGoreState==GIB_SLIDING || le->ovaGoreState==GIB_STUCK_WALL ||
            le->ovaGoreState==GIB_STUCK_CEILING) {
            VectorCopy(le->ovaGoreSupport,reaction->normal);
        } else {
            VectorCopy(le->ovaContactNormal,reaction->normal);
        }
        if(le->pos.trType==TR_STATIONARY) VectorClear(reaction->velocity);
        else BG_EvaluateTrajectoryDelta(&le->pos,cg.time,reaction->velocity);
    }
    if(le->ovaGibHealth<=0) {
        /* Small primaries still split. Only the last generation is terminal. */
        if(reaction && !reaction->corpse && cg_gibQuantity.integer>0 &&
           le->ovaGibRadius>=2.5f && (!le->ovaGibSecondary || le->ovaGibSize>0)) {
            reaction->splitParent=le;
            le->ovaGibHealth=1;
            return;
        }
        OVA_GibLocalCorpse(le);
        CG_FreeLocalEntity(le);
        return;
    }
    OVA_WakePhysical(le);
    if(le->pos.trType==TR_STATIONARY)VectorClear(velocity);
    else BG_EvaluateTrajectoryDelta(&le->pos,cg.time,velocity);
    VectorMA(velocity,OVA_GoreHitForce(damage)*OVA_GoreMassResponse(le->ovaGibRadius),direction,le->pos.trDelta);
    le->pos.trDelta[2]+=ovaGoreImpulseConfig.hitLift*OVA_GoreMassResponse(le->ovaGibRadius);
    VectorCopy(center,le->pos.trBase);le->pos.trTime=cg.time;
    le->pos.trType=TR_GRAVITY;le->leMarkType=LEMT_BLOOD;
}
/* Shared air-blood burst budget for weapon and real no-mark world feedback. */
static void OVA_GoreMist(const vec3_t point,const vec3_t normal,int count) {
    int i;vec3_t origin,direction;
    if(!cg_gore.integer || !cg_blood.integer)return;
    if(ovaGibParticleFrame!=cg.time){ovaGibParticleFrame=cg.time;ovaGibParticles=ovaGibChildren=0;}
    for(i=0;i<count && ovaGibParticles<OVA_GIB_PARTICLE_BUDGET;i++) {
        VectorCopy(point,origin);VectorCopy(normal,direction);
        CG_SpurtBlood(origin,direction,1);ovaGibParticles++;
    }
}
/* Children stay cosmetic and use the existing frame and physical pool budgets.
 * Keep their parent when geometry or quotas reject every child placement. */
static int OVA_SpawnGibChildren(const ovaGibReaction_t *hit) {
    static const float ratios[3]={.70f,.57f,.47f};
    const int count=cg_gibQuantity.integer>=2 && hit->radius>=5.5f ? 3 : 2;
    vec3_t normal,side,across;
    int i,axis,spawned=0;
    unsigned int seed=hit->splitParent->ovaGoreSeed ^ (unsigned int)cg.time*2654435761u;
    float phase=(seed&65535u)*(6.2831853f/65536.0f);

    if(hit->supported)VectorCopy(hit->normal,normal);
    else VectorCopy(hit->direction,normal);
    if(!VectorNormalize(normal))VectorSet(normal,0,0,1);
    PerpendicularVector(side,normal);
    CrossProduct(normal,side,across);
    for(i=0;i<count && ovaGibChildren<OVA_GIB_CHILD_BUDGET;i++) {
        /* Cycle through distinct chunks, organ and bone fragments per split. */
        const qhandle_t mesh=cgs.media.ovaGoreMini[((seed>>16)+i*5)%6];
        const float jitter=cg_modernBlood.integer ?
            ((seed>>(i*8))&255u)/255.f : random();
        const float radius=hit->radius*(ratios[i]+.035f*jitter);
        const float angle=phase+i*(6.2831853f/count);
        const float x=cos(angle),y=sin(angle);
        vec3_t desired,angles,fan;
        localEntity_t *child=OVA_AllocGorePart(qtrue,qfalse);
        float scale,response;
        if(!child)break;
        ++ovaGibChildren;
        child->leType=LE_FRAGMENT;
        child->leFlags=LEF_OVA_GIB;
        child->startTime=cg.time;
        OVA_SetPhysicalLifetime(child);
        child->refEntity=hit->model;
        if(mesh)child->refEntity.hModel=mesh;
        child->refEntity.frame=child->refEntity.oldframe=0;
        child->refEntity.backlerp=0;
        child->refEntity.nonNormalizedAxes=qtrue;
        for(axis=0;axis<3;++axis)angles[axis]=random()*360.0f;
        AnglesToAxis(angles,child->refEntity.axis);
        child->ovaGibSecondary=1;
        child->ovaGibSize=MAX(0,hit->size-1);
        child->pos.trType=TR_GRAVITY;
        child->pos.trTime=cg.time;
        VectorCopy(hit->center,child->refEntity.origin);
        OVA_InitGibState(child);
        scale=radius/MAX(.5f,child->ovaGibRadius);
        for(axis=0;axis<3;++axis)VectorScale(child->refEntity.axis[axis],scale,child->refEntity.axis[axis]);
        child->ovaGibRadius=radius;

        VectorScale(side,x,fan);
        VectorMA(fan,y,across,fan);
        VectorMA(hit->center,.48f*radius,fan,desired);
        if(hit->supported) {
            vec3_t mins,maxs,offset;
            float clearance=0;
            OVA_GoreHull(child,mins,maxs);
            for(axis=0;axis<3;++axis)
                clearance-=hit->normal[axis]*(hit->normal[axis]>=0 ? mins[axis] : maxs[axis]);
            VectorSubtract(desired,hit->contact,offset);
            VectorMA(desired,MAX(0.0f,clearance+.25f-DotProduct(offset,hit->normal)),hit->normal,desired);
        }
        if(!OVA_PlaceGib(child,hit->center,desired)) {
            CG_FreeLocalEntity(child);
            continue;
        }

        child->ovaGibHealth=1;
        response=OVA_GoreMassResponse(radius)*OVA_GoreHitForce(hit->damage)/160.0f;
        /* Keep inherited motion separate from the new impulse. Opposing
         * tangents separate pairs, the third chip gets a wider, faster arc. */
        response*=.84f+.14f*i;
        VectorMA(hit->velocity,ovaGoreImpulseConfig.childImpulse*response,hit->direction,child->pos.trDelta);
        VectorMA(child->pos.trDelta,ovaGoreImpulseConfig.childSpreadX*response,fan,child->pos.trDelta);
        child->pos.trDelta[2]+=ovaGoreImpulseConfig.childLift*(.48f+.57f*random())*response;
        child->angles.trType=TR_LINEAR;
        child->angles.trTime=cg.time;
        for(axis=0;axis<3;++axis)child->angles.trDelta[axis]=(random()*2-1)*180.0f*response;
        if(hit->supported) {
            /* A strike into a wall sheds fragments away from that wall.
             * Lose most normal energy without cancelling tangential travel. */
            const float vn=DotProduct(child->pos.trDelta,normal);
            const float release=ovaGoreImpulseConfig.childSpreadY*response+.16f*MAX(0.0f,-vn);
            if(vn<release)VectorMA(child->pos.trDelta,release-vn,normal,child->pos.trDelta);
        }
        child->bounceFactor=.3f;
        child->leMarkType=LEMT_BLOOD;
        ++spawned;
    }
    if(OVA_GS(DEBUG))
        CG_Printf("OVA GIB SPLIT id=%i size=%i radius=%.2f children=%i\n",
                  hit->splitParent->id,hit->size,hit->radius,spawned);
    return spawned;
}
static void OVA_GibFeedback(ovaGibReaction_t *reactions,int count,qboolean rocket) {
    int i,sounded=0;
    if(ovaGibParticleFrame!=cg.time){ovaGibParticleFrame=cg.time;ovaGibParticles=ovaGibChildren=0;}
    for(i=0;i<count;i++) {
        ovaGibReaction_t *hit=&reactions[i];
        const qboolean water=(CG_PointContents(hit->center,-1)&CONTENTS_WATER)!=0;
        if(hit->splitParent) {
            if(OVA_SpawnGibChildren(hit)) CG_FreeLocalEntity(hit->splitParent);
            else hit->destroyed=qfalse;
        }
        if(hit->destroyed && !sounded && cg_goreSounds.integer &&
            (cg.time<ovaGibSoundTime || cg.time-ovaGibSoundTime>=OVA_GIB_SOUND_INTERVAL)) {
            OVA_GoreSound(hit->center,hit->corpse?OVA_GORE_EXPLODE:OVA_GORE_SECONDARY);
            ovaGibSoundTime=cg.time;sounded=1;
        }
        if(cg_bloodDecals.integer && !water) {
            trace_t trace;vec3_t end;
            VectorMA(hit->center,96.0f,hit->direction,end);
            CG_Trace(&trace,hit->center,NULL,NULL,end,-1,CONTENTS_SOLID);
            /* A shot directed away from the supporting floor must still leave
             * blood at that floor. Only real visible world contacts admit marks. */
            if(trace.fraction==1) {
                if(hit->supported)VectorMA(hit->center,-96.0f,hit->normal,end);
                else {VectorCopy(hit->center,end);end[2]-=96.0f;}
                CG_Trace(&trace,hit->center,NULL,NULL,end,-1,CONTENTS_SOLID);
            }
            if(trace.fraction<1 && !trace.startsolid && !trace.allsolid &&
               trace.entityNum==ENTITYNUM_WORLD &&
               !(trace.surfaceFlags&(SURF_SKY|SURF_NOMARKS|SURF_NODRAW)) &&
               !(CG_PointContents(trace.endpos,-1)&(CONTENTS_SLIME|CONTENTS_LAVA))) {
                CG_ImpactMark(cgs.media.bloodMarkShader,trace.endpos,trace.plane.normal,
                    random()*360,1,1,1,1,qtrue,hit->destroyed?10.0f:6.0f,qfalse);
                OVA_RegisterCeilingBleed(trace.endpos,trace.plane.normal);
            }
        }
        {
            vec3_t burst;
            VectorScale(hit->direction,OVA_GoreHitForce(hit->damage)*0.35f,burst);
            burst[2]+=60.0f;
            if (water) {
                if (!hit->corpse || !hit->destroyed)
                    OVA_WaterBloodCloud(hit->center,burst,hit->radius*1.3f);
            } else {
                const int puffs = hit->destroyed ? (rocket ? 5 : 3) : 2;
                OVA_GoreMist(hit->center,burst,puffs);
            }
        }
        if(hit->corpse && hit->destroyed) {
            CG_CorpseSpray(hit->center);
            CG_GibPlayerDirected(-1,hit->center,hit->velocity,hit->center,hit->direction,qfalse,MOD_UNKNOWN,hit->damage,0);
        }
    }
}
static qboolean OVA_GoreLiesOnFloor(localEntity_t *le,const vec3_t center) {
    trace_t floor;vec3_t below;
    if((le->leFlags&LEF_OVA_CORPSE) && OVA_CorpseGrounded(le))return qtrue;
    if(le->ovaGoreState==GIB_SLIDING && le->ovaGoreSupport[2]>0.65f)return qtrue;
    if(le->pos.trType==TR_STATIONARY && le->ovaContactValid)
        return le->ovaContactNormal[2]>0.65f;
    VectorCopy(center,below);
    if(le->leFlags&LEF_OVA_CORPSE)below[2]-=le->ovaGibRadius+2.0f;
    else {vec3_t mins,maxs;OVA_GoreHull(le,mins,maxs);below[2]+=MIN(-1.5f,mins[2])-2.0f;}
    CG_Trace(&floor,center,NULL,NULL,below,-1,CONTENTS_SOLID);
    return !floor.startsolid && !floor.allsolid && floor.fraction<1 &&
        floor.entityNum!=ENTITYNUM_NONE && floor.plane.normal[2]>0.65f;
}
static qboolean OVA_HitGibRayFiltered(const vec3_t start,const vec3_t end,int damage,
                                     qboolean melee,qboolean crouched,qboolean checkWorld,
                                     qboolean allowWaterEndpoint,float impulseScale) {
    localEntity_t *le,*next,*head;
    ovaGibReaction_t reactions[OVA_GIB_REACTIONS];
    vec3_t segment,direction,center,delta,closest;
    float lengthSquared,t;int scope,count=0,hits=0;
    if(cgs.gametype!=GT_ELIMINATION || !cg_gore.integer || damage<=0)return qfalse;
    VectorSubtract(end,start,segment);lengthSquared=DotProduct(segment,segment);
    if(lengthSquared<1.0f)return qfalse;
    VectorCopy(segment,direction);VectorNormalize(direction);
    ovaGibRayQueries++;
    for(scope=1;scope<=2;scope++) {
        head=&ovaGibLists[scope];
        for(le=head->ovaGibNext;le!=head;le=next) {
            next=le->ovaGibNext;ovaGibCandidateVisits++;
            if(!cg_gibs.integer && !(le->leFlags&LEF_OVA_CORPSE))continue;
            /* Other pellets from this same render tick cannot erase newborn pieces. */
            if(le->ovaGibSecondary && le->startTime==cg.time)continue;
            OVA_GibCenter(le,center);VectorSubtract(center,start,delta);
            t=DotProduct(delta,segment)/lengthSquared;
            if(t<0)continue;
            if(le->ovaGibRadius<=0)OVA_InitGibState(le);
            VectorMA(start,MIN(t,1.0f),segment,closest);VectorSubtract(center,closest,delta);
            if(DotProduct(delta,delta)>le->ovaGibRadius*le->ovaGibRadius)continue;
            /* A floor can end a downward shot inside a submerged gib's hull.
             * Require a clear line to its center before allowing endpoint overlap. */
            if(t>1 && (!allowWaterEndpoint || !(CG_PointContents(center,-1)&CONTENTS_WATER)))continue;
            if(melee && !crouched && OVA_GoreLiesOnFloor(le,center))continue;
            if(checkWorld || t>1) {
                trace_t obstruction;
                CG_Trace(&obstruction,start,NULL,NULL,center,-1,CONTENTS_SOLID);
                if(obstruction.startsolid || obstruction.allsolid || obstruction.fraction<1)continue;
            }
            if(!cg_gibs.integer) {
                OVA_GibLocalCorpse(le);CG_FreeLocalEntity(le);hits++;continue;
            }
            OVA_GoreHitTorque(le,closest,center,direction,damage);
            {
                ovaGibReaction_t *hit=count<OVA_GIB_REACTIONS?&reactions[count++]:NULL;
                const qboolean survives=(le->leFlags&LEF_OVA_CORPSE) && le->ovaGibHealth>damage;
                OVA_ApplyGibDamage(le,damage,center,direction,hit);
                if (impulseScale > 1.0f) {
                    const float boost = OVA_GoreHitForce(damage)*(impulseScale-1.0f);
                    if (survives)
                        VectorMA(le->pos.trDelta,boost*OVA_GoreMassResponse(le->ovaGibRadius),direction,le->pos.trDelta);
                    if (hit && hit->destroyed)
                        VectorMA(hit->velocity,boost,direction,hit->velocity);
                }
                hits++;
            }
        }
    }
    OVA_GibFeedback(reactions,count,qfalse);return hits?qtrue:qfalse;
}
qboolean OVA_HitGibRay(const vec3_t start,const vec3_t end,int damage) {
    return OVA_HitGibRayFiltered(start,end,damage,qfalse,qfalse,qfalse,qtrue,1.0f);
}
void OVA_HitGibMachinegun(const vec3_t start,const vec3_t end) {
    OVA_HitGibRayFiltered(start,end,OVA_GoreWeaponDamage(WP_MACHINEGUN),qfalse,qfalse,qfalse,qtrue,1.32f);
}
qboolean OVA_HitGibMelee(const vec3_t start,const vec3_t end,int damage,qboolean crouched) {
    return OVA_HitGibRayFiltered(start,end,damage,qtrue,crouched,qtrue,qfalse,1.0f);
}
/* Floor-only splash scatter: local seed, no gameplay RNG or network state.
 * Retain an outward component, add varied lift, and pass the same impulse to
 * surviving pieces and fragments of destroyed pieces. Corpse/ray paths unchanged. */
static void OVA_GoreFloorBlast(localEntity_t *le,float strength,vec3_t direction,vec3_t extra) {
    unsigned int seed=le->ovaGoreSeed ^ (unsigned int)cg.time ^ (unsigned int)le->id;
    float jitter[4],force;int i;
    for(i=0;i<4;i++){seed=1664525u*seed+1013904223u;jitter[i]=(float)(seed>>16)/65535.0f;}
    le->ovaGoreSeed=seed;
    direction[0]+=(jitter[0]-.5f)*.9f;
    direction[1]+=(jitter[1]-.5f)*.9f;
    direction[2]=MAX(.25f,direction[2])+.35f+.4f*jitter[2];
    VectorNormalize(direction);
    force=(240.0f+160.0f*jitter[3])*strength*OVA_GoreMassResponse(le->ovaGibRadius);
    VectorScale(direction,force,extra);
}
static void OVA_BlastGibsScaled(const vec3_t origin,const vec3_t normal,float radius,float power,qboolean rocket) {
    localEntity_t *le,*next,*head;
    ovaGibReaction_t reactions[OVA_GIB_REACTIONS];
    vec3_t start,center,delta,extra;trace_t trace;ovaGibReaction_t hit;
    float distance,strength;int scope,count=0,damage;qboolean floor;
    if(cgs.gametype!=GT_ELIMINATION || !cg_gore.integer || radius<=0 || power<=0)return;
    VectorMA(origin,2.0f,normal,start);
    ovaGibBlastQueries++;
    for(scope=1;scope<=2;scope++) {
        head=&ovaGibLists[scope];
        for(le=head->ovaGibNext;le!=head;le=next) {
            next=le->ovaGibNext;ovaGibCandidateVisits++;
            if(!cg_gibs.integer && !(le->leFlags&LEF_OVA_CORPSE))continue;
            /* Other pellets from this same render tick cannot erase newborn pieces. */
            if(le->ovaGibSecondary && le->startTime==cg.time)continue;
            OVA_GibCenter(le,center);VectorSubtract(center,start,delta);distance=VectorNormalize(delta);
            if(distance>=radius)continue;
            CG_Trace(&trace,start,NULL,NULL,center,-1,CONTENTS_SOLID);
            if(trace.startsolid || trace.allsolid || trace.fraction<1)continue;
            if(!cg_gibs.integer) {
                OVA_GibLocalCorpse(le);CG_FreeLocalEntity(le);continue;
            }
            strength=(1.0f-distance/radius)*power;damage=MAX(1,(int)(100.0f*strength));
            if(distance<0.01f)VectorCopy(normal,delta);
            floor=!(le->leFlags&LEF_OVA_CORPSE) && OVA_GoreLiesOnFloor(le,center);
            if(floor) {
                if(le->ovaGibRadius<=0)OVA_InitGibState(le);
                damage=MAX(1,(int)(160.0f*strength));
                OVA_GoreFloorBlast(le,strength,delta,extra);
            }
            OVA_ApplyGibDamage(le,damage,center,delta,&hit);
            if(floor) {
                VectorAdd(hit.velocity,extra,hit.velocity);
                if(!hit.destroyed)VectorAdd(le->pos.trDelta,extra,le->pos.trDelta);
            }
            if(count<OVA_GIB_REACTIONS)reactions[count++]=hit;
        }
    }
    OVA_GibFeedback(reactions,count,rocket);
}

/* Existing Rocket/Grenade API retains its exact full-strength path. */
void OVA_BlastGibs(const vec3_t origin,const vec3_t normal,int weapon) {
    OVA_BlastGibsScaled(origin,normal,OVA_GoreBlastRadius(weapon),1.0f,weapon==WP_ROCKET_LAUNCHER);
}

static void OVA_DebugGibSplit(qboolean small) {
    localEntity_t *parent;
    const int scope=OVA_VisualSpawnScope(&ovaVisualLifecycle,0);
    vec3_t spot,start,end;
    int afterFirst,afterNext;
    qboolean hit,repeatHit;

    if(cgs.gametype!=GT_ELIMINATION || !cg_gore.integer || !cg_gibs.integer ||
       cg_gibQuantity.integer!=2 || ovaGibCount[1] || ovaGibCount[2]) return;
    parent=OVA_AllocGorePhysical(qfalse);
    if(!parent)return;
    parent->leType=LE_FRAGMENT;
    parent->leFlags=LEF_OVA_GIB;
    parent->startTime=cg.time;
    OVA_SetPhysicalLifetime(parent);
    parent->refEntity.hModel=cgs.media.gibAbdomen;
    AxisCopy(axisDefault,parent->refEntity.axis);
    parent->pos.trType=TR_STATIONARY;
    parent->ovaGibSize=small ? 0 : 2;
    OVA_InitGibState(parent);
    if(small) {
        int i;
        for(i=0;i<3;++i)VectorScale(parent->refEntity.axis[i],3.25f/parent->ovaGibRadius,parent->refEntity.axis[i]);
        parent->refEntity.nonNormalizedAxes=qtrue;
        parent->ovaGibRadius=3.25f;
    }
    VectorMA(cg.refdef.vieworg,64.0f,cg.refdef.viewaxis[0],spot);
    if(!OVA_PlaceGib(parent,cg.refdef.vieworg,spot)) {
        CG_FreeLocalEntity(parent);
        return;
    }
    VectorCopy(parent->refEntity.origin,spot);
    VectorMA(spot,-24.0f,cg.refdef.viewaxis[0],start);
    VectorMA(spot,24.0f,cg.refdef.viewaxis[0],end);
    hit=OVA_HitGibRay(start,end,100);
    afterFirst=ovaGibCount[scope];
    repeatHit=OVA_HitGibRay(start,end,100);
    afterNext=ovaGibCount[scope];
    CG_Printf("OVA GIB SPLIT QA small=%i hit=%i children=%i repeatHit=%i remaining=%i\n",
        small,hit,afterFirst,repeatHit,afterNext);
}
/* Cosmetic Plasma impacts reuse the same pooled/occluded/budgeted controller.
 * Match current projectile splash profile32/20 and its15-vs100 base strength;
 * the existing floor multiplier remains cosmetic. No gameplay trace/damage,
 * projectile blocking, new per-frame scan or separate Gib architecture. */
void OVA_PlasmaFlightGibs(centity_t *cent, const vec3_t end, qboolean terminal, qboolean hitPlayer) {
    vec3_t delta, start;
    float distanceSquared;

    if (cent->ovaPlasmaFlightHit || cgs.gametype != GT_ELIMINATION || !cg_gore.integer)
        return;
    if (cent->ovaPlasmaFlightValid)
        VectorCopy(cent->ovaPlasmaFlightOrigin, start);
    else if (terminal && cent->currentState.eType == ET_GENERAL)
        VectorCopy(cent->currentState.origin2, start);
    else
        VectorCopy(cent->currentState.pos.trBase, start);
    cent->ovaPlasmaFlightValid = qtrue;
    VectorSubtract(end, start, delta);
    distanceSquared = VectorLengthSquared(delta);
    if (distanceSquared < (terminal ? 1.0f : 12.0f*12.0f)) {
        VectorCopy(start, cent->ovaPlasmaFlightOrigin);
        return;
    }
    VectorCopy(end, cent->ovaPlasmaFlightOrigin);
    if (!ovaGibCount[OVA_SCOPE_WARMUP] && !ovaGibCount[OVA_SCOPE_ROUND])
        return;
    /* The first snapshot can be several frames late. Bound this catch-up to
     * the most recent portion of the trajectory if it starts far away. */
    if (distanceSquared > 512.0f*512.0f)
        VectorMA(end, -512.0f/sqrt(distanceSquared), delta, start);
    /* The submerged floor overlap rule is for world impact. A player impact
     * and an ordinary flight sample must not look past their endpoint. */
    cent->ovaPlasmaFlightHit = OVA_HitGibRayFiltered(start, end,
        20, qfalse, qfalse, qtrue, terminal && !hitPlayer, 1.0f);
    if (cent->ovaPlasmaFlightHit && cg_debugEvents.integer)
        CG_Printf("OVA PLASMA GIB CONTACT entity=%i terminal=%i\n",
            cent->currentState.number, terminal);
}

void OVA_PlasmaImpactGibs(const vec3_t origin,const vec3_t normal) {
    OVA_BlastGibsScaled(origin,normal,cgs.ovaVanilla?20.0f:32.0f,0.15f,qfalse);
}
