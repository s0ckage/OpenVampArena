/* Cosmetic world contact feedback, shared by primary/mini gibs and local bodies.
 * No gameplay trace/damage, heap, filesystem or per-frame history scan. */
#define OVA_GORE_CONTACT_JITTER_MS 12
#define OVA_GORE_IMPACT_SOUND_SPEED 60.0f
#define OVA_GORE_CONTACT_MARK_BUDGET 16
#define OVA_GORE_CONTACT_SOUND_BUDGET 8
#define OVA_GORE_FLOOR_MARK_BUDGET 4
static int ovaGoreContactFrame,ovaGoreContactMarks,ovaGoreContactSounds,ovaGoreFloorMarks;
static sfxHandle_t ovaLastGoreSound[OVA_GORE_SOUND_POOLS];
/* Only valid nearby ceiling-drop impacts enter this fixed history. */
static struct {
    vec3_t points[3],pendingPoint;
    int times[3], next, count, lastTime, lastSingle, lastDense, variant, pendingAt;
} ovaDrips;
static void OVA_ResetGoreContacts(void) {
    memset(&ovaDrips,0,sizeof(ovaDrips));
    memset(ovaLastGoreSound,0,sizeof(ovaLastGoreSound));
    ovaGoreContactFrame=ovaGoreContactMarks=ovaGoreContactSounds=ovaGoreFloorMarks=0;
}
void OVA_GoreSound(const vec3_t point,int pool) {
    vec3_t origin;sfxHandle_t sound=0,previous=0;
    int i,first;
    if(!cg_gore.integer || !cg_goreSounds.integer || pool<0 || pool>=OVA_GORE_SOUND_POOLS)return;
    if(CG_OVAUserGoreSound(point,pool))return;
    if(cg.time<ovaGoreContactFrame || cg.time-ovaGoreContactFrame>=100) {
        ovaGoreContactFrame=cg.time;ovaGoreContactMarks=ovaGoreContactSounds=ovaGoreFloorMarks=0;
    }
    if(ovaGoreContactSounds>=OVA_GORE_CONTACT_SOUND_BUDGET)return;
    first=rand()%3;
    for (i=0;i<3;++i) {
        sound=cgs.media.ovaGoreSounds[pool][(first+i)%3];
        if (!sound) continue;
        if (sound!=ovaLastGoreSound[pool]) break;
        previous=sound;
    }
    if (i==3) sound=previous;
    if(!sound)return;
    ovaLastGoreSound[pool]=sound;
    ovaGoreContactSounds++;VectorCopy(point,origin);
    trap_S_StartSound(origin,ENTITYNUM_WORLD,CHAN_AUTO,sound);
}
static void OVA_PlayGoreDrip(const vec3_t point,qboolean dense) {
    vec3_t origin;
    sfxHandle_t sound=cgs.media.ovaDripSounds[dense?1+ovaDrips.variant:0];
    if(!sound)return;
    if(cg.time<ovaGoreContactFrame || cg.time-ovaGoreContactFrame>=100) {
        ovaGoreContactFrame=cg.time;ovaGoreContactMarks=ovaGoreContactSounds=ovaGoreFloorMarks=0;
    }
    if(ovaGoreContactSounds>=OVA_GORE_CONTACT_SOUND_BUDGET)return;
    if(dense){ovaDrips.lastDense=cg.time+1;ovaDrips.variant^=1;}
    else ovaDrips.lastSingle=cg.time+1;
    ovaGoreContactSounds++;
    VectorCopy(point,origin);
    trap_S_StartSound(origin,ENTITYNUM_WORLD,CHAN_AUTO,sound);
}

static void OVA_UpdateGoreDripSound(void) {
    if(!cg_gore.integer || !cg_goreSounds.integer || !cg_blood.integer || cg.time<ovaDrips.lastTime) {
        memset(&ovaDrips,0,sizeof(ovaDrips));
        return;
    }
    if(ovaDrips.pendingAt && cg.time>=ovaDrips.pendingAt) {
        ovaDrips.pendingAt=0;
        OVA_PlayGoreDrip(ovaDrips.pendingPoint,qfalse);
    }
}

void OVA_GoreDripSound(const vec3_t point) {
    int i,slot,nearby=1;
    if(!cg_gore.integer || !cg_goreSounds.integer || !cg_blood.integer ||
       DistanceSquared(point,cg.refdef.vieworg)>640.0f*640.0f)return;
    if(cg.time<ovaDrips.lastTime)memset(&ovaDrips,0,sizeof(ovaDrips));
    ovaDrips.lastTime=cg.time;
    for(i=0;i<ovaDrips.count;i++) {
        if(cg.time-ovaDrips.times[i]<=430 && DistanceSquared(point,ovaDrips.points[i])<=112.0f*112.0f)
            nearby++;
    }
    slot=ovaDrips.next;ovaDrips.next=(slot+1)%3;
    VectorCopy(point,ovaDrips.points[slot]);ovaDrips.times[slot]=cg.time;
    if(ovaDrips.count<3)ovaDrips.count++;
    if(nearby>=2) {
        if(ovaDrips.pendingAt && DistanceSquared(point,ovaDrips.pendingPoint)<=112.0f*112.0f)
            ovaDrips.pendingAt=0;
        if(!ovaDrips.lastDense || cg.time-(ovaDrips.lastDense-1)>=900)
            OVA_PlayGoreDrip(point,qtrue);
    } else if(!ovaDrips.pendingAt &&
              (!ovaDrips.lastSingle || cg.time-(ovaDrips.lastSingle-1)>=650) &&
              (!ovaDrips.lastDense || cg.time-(ovaDrips.lastDense-1)>=450)) {
        VectorCopy(point,ovaDrips.pendingPoint);
        ovaDrips.pendingAt=cg.time+115;
    }
}
static qboolean OVA_GoreWorldContact(localEntity_t *le,const trace_t *trace) {
    vec3_t delta,velocity,point,emissionPoint;
    float normalSpeed,radius;
    qhandle_t shader;
    int hitTime;qboolean marked=qfalse,settling,water,impact;
    if(!(le->leFlags&LEF_OVA_GIB))return qfalse; /* Existing casing path. */
    if(!cg_gore.integer || trace->fraction>=1 || trace->startsolid || trace->allsolid ||
       trace->entityNum!=ENTITYNUM_WORLD)return qtrue;
    OVA_GoreContactPoint(le,trace,point);
    VectorSubtract(point,le->ovaContactOrigin,delta);
    /* A timer expiry is not a fresh impact. Resting/settling contacts at
     * the same footprint must not refill the round history or emit fallback
     * mist. Reuse the existing physics rest threshold; renewed incoming
     * impulses and contacts at a new point/plane still produce feedback. */
    hitTime=le->ovaGoreContactClock>0?le->ovaGoreContactClock-1:cg.time-cg.frametime+(int)(cg.frametime*trace->fraction);
    BG_EvaluateTrajectoryDelta(&le->pos,hitTime,velocity);
    normalSpeed=MAX(0.0f,-DotProduct(velocity,trace->plane.normal));
    /* A slow part wedged between floor/wall planes alternates hull support
     * points within its own diameter. That is sustained settling, not a new
     * impact on every normal change. Contact metadata still follows the
     * actual support, so later floor pools/residue use the correct plane. */
    settling=le->ovaContactValid && cg.time>=le->ovaContactTime &&
       VectorLengthSquared(velocity)<OVA_GORE_REST_NORMAL_SPEED*OVA_GORE_REST_NORMAL_SPEED &&
       DotProduct(delta,delta)<4.0f*le->ovaGibRadius*le->ovaGibRadius;
    if(le->ovaContactValid && cg.time>=le->ovaContactTime &&
       DotProduct(delta,delta)<1.0f &&
       DotProduct(trace->plane.normal,le->ovaContactNormal)>0.99f &&
       (cg.time-le->ovaContactTime<OVA_GORE_CONTACT_JITTER_MS ||
        normalSpeed<OVA_GORE_REST_NORMAL_SPEED))return qtrue;
    le->ovaContactTime=cg.time;le->ovaContactValid=1;le->ovaContactSurfaceFlags=trace->surfaceFlags;
    if(!settling || DotProduct(le->ovaContactNormal,trace->plane.normal)<.9f) {
        VectorCopy(point,le->ovaGoreTrailOrigin);
        le->ovaGoreTrailSpacing=0;
    }
    VectorCopy(point,le->ovaContactOrigin);
    VectorCopy(trace->plane.normal,le->ovaContactNormal);
    if(settling)return qtrue;
    if(cg.time<ovaGoreContactFrame || cg.time-ovaGoreContactFrame>=100) {
        ovaGoreContactFrame=cg.time;ovaGoreContactMarks=ovaGoreContactSounds=ovaGoreFloorMarks=0;
    }
    /* A grazing floor contact may update support, but leaves its residue
     * to the distance-limited slide and the eventual settling pool. */
    impact=trace->plane.normal[2]<=0.65f || normalSpeed>=OVA_GORE_REST_NORMAL_SPEED;
    radius=Com_Clamp(2.0f,26.0f,le->ovaGibRadius*(.70f+MIN(normalSpeed,720.0f)/615.0f));
    VectorMA(point,1.0f,trace->plane.normal,emissionPoint);
    water=(CG_PointContents(emissionPoint,-1)&CONTENTS_WATER)!=0;
    if(water && normalSpeed>7.0f)impact=qtrue;
    shader=(rand()&1)?cgs.media.bloodMarkShader:cgs.media.lbldShader2;
    if(impact && cg_bloodDecals.integer && shader && ovaGoreContactMarks<OVA_GORE_CONTACT_MARK_BUDGET &&
       !(trace->surfaceFlags&SURF_SKY) &&
       (!(trace->surfaceFlags&(SURF_NOMARKS|SURF_NODRAW)) ||
        ((trace->surfaceFlags&SURF_NODRAW) && (trace->contents&CONTENTS_SOLID) && trace->plane.normal[2]>.65f)) &&
       !(CG_PointContents(point,-1)&(CONTENTS_SLIME|CONTENTS_LAVA))) {
        ovaGoreContactMarks++;marked=qtrue;
        CG_GibImpactMark(shader,point,trace->plane.normal,random()*360,radius);
        /* Consume only this just-admitted, clipped parent. Rejected marks
         * leave no handoff and cannot create an emitter. */
        if(!water)OVA_RegisterCeilingBleedSized(point,trace->plane.normal,radius);

    }
    if(water && impact) {
        /* Spread a thin veil out from the receiving plane. No persistent
         * emitter or re-projection while a chunk is resting. */
        vec3_t plume;
        VectorMA(velocity,normalSpeed,trace->plane.normal,plume);
        VectorScale(plume,.24f,plume);
        VectorMA(plume,86+MIN(94,normalSpeed*.4f),trace->plane.normal,plume);
        OVA_WaterBloodCloud(emissionPoint,plume,Com_Clamp(5,14,radius*.77f));
    } else if(!water && impact && !marked)OVA_GoreMist(point,trace->plane.normal,1);
    if(!water && normalSpeed>120 && cg_blood.integer && OVA_GS(PARTICLES)>0) {
        vec3_t spray;
        VectorScale(trace->plane.normal,MIN(220,normalSpeed*0.3f),spray);
        CG_SpurtBlood(emissionPoint,spray,0);
        if(!water && normalSpeed>195 && OVA_BloodBudgetAvailable()) {
            vec3_t lateral;
            VectorMA(velocity,normalSpeed,trace->plane.normal,lateral);
            VectorMA(spray,.47f,lateral,spray);
            CG_ShedBlood(emissionPoint,spray);
        }
    }
    /* Wet impact pools distinguish relative mass and actual incoming energy.
     * A genuine no-mark contact still has sound; all pools share the same quota. */
    if(normalSpeed>=OVA_GORE_IMPACT_SOUND_SPEED && !CG_OVAGibContact(point,le->ovaGibRadius,normalSpeed))
    OVA_GoreSound(point,(le->ovaGibRadius>=8.0f || normalSpeed>=400.0f)?
        OVA_GORE_HEAVY:OVA_GORE_LIGHT);
    return qtrue;
}

/* Advance by world distance. A sliding part can leave both closely joined
 * marks and breaks without painting repeatedly over the same footprint. */
static qboolean OVA_GoreTrailReady(localEntity_t *le,const vec3_t point,qboolean wall) {
    vec3_t delta;
    if (le->ovaGoreTrailSpacing <= 0) {
        float footprint=wall?.37f:.71f;
        float base=MAX(wall?2.0f:4.0f,MIN(wall?8.0f:12.0f,le->ovaGibRadius*footprint));
        le->ovaGoreTrailSpacing=base*(.65f+1.35f*OVA_GoreTrailRandom(le));
    }
    VectorSubtract(point,le->ovaGoreTrailOrigin,delta);
    return VectorLengthSquared(delta)>=le->ovaGoreTrailSpacing*le->ovaGoreTrailSpacing;
}
static void OVA_GoreTrailAdvance(localEntity_t *le,const vec3_t point) {
    VectorCopy(point,le->ovaGoreTrailOrigin);
    le->ovaGoreTrailSpacing=0;
}

/* Only a fresh, validated wall support footprint can add a stamp. */
static void OVA_GoreWallSlideMark(localEntity_t *le,const vec3_t point) {
    float width;
    vec3_t outside;
    if(!cg_gore.integer || !cg_bloodDecals.integer || !cgs.media.bloodMarkShader ||
       VectorLengthSquared(le->pos.trDelta)<1.0f ||
       (le->ovaContactSurfaceFlags&(SURF_SKY|SURF_NOMARKS|SURF_NODRAW)))return;
    if(cg.time<ovaGoreContactFrame || cg.time-ovaGoreContactFrame>=100) {
        ovaGoreContactFrame=cg.time;ovaGoreContactMarks=ovaGoreContactSounds=ovaGoreFloorMarks=0;
    }
    if(ovaGoreContactMarks>=OVA_GORE_CONTACT_MARK_BUDGET ||
       !OVA_GoreTrailReady(le,point,qtrue))return;
    VectorMA(point,1.0f,le->ovaGoreSupport,outside);
    if(CG_PointContents(outside,-1)&(CONTENTS_WATER|CONTENTS_SLIME|CONTENTS_LAVA|CONTENTS_NODROP))return;
    width=Com_Clamp(.85f,5.0f,le->ovaGibRadius*.44f*(.82f+.36f*OVA_GoreTrailRandom(le)));
    /* Seed one runoff from a substantial fresh slide. Subsequent
     * stamps retain their smaller footprint and never start a new run. */
    if (!le->ovaGoreWallRunSeeded && le->ovaGibRadius >= 7.0f) {
        width=4.0f;
        le->ovaGoreWallRunSeeded=qtrue;
    }
    OVA_GoreTrailAdvance(le,point);
    ovaGoreContactMarks++;
    CG_ImpactMark(cgs.media.bloodMarkShader,point,le->ovaGoreSupport,
        14.0f*OVA_GoreTrailRandom(le)-7.0f,1,1,1,.55f,qtrue,width,qfalse);
}

/* Turn sustained tangential contact into short marks, at a spacing measured
 * along the actual sweep. Bounces and unsupported hull corners reset travel. */
static void OVA_GoreFloorSlideMark(localEntity_t *le,const trace_t *center,const vec3_t displacement) {
    vec3_t direction,u,v;
    float distance,speed,angle,width,spacing;
    if(!cg_gore.integer || !cg_blood.integer || !cg_bloodDecals.integer || !cgs.media.bloodMarkShader ||
       le->ovaGoreState!=GIB_SLIDING || le->ovaGoreFloorStamps>=3 ||
       center->fraction>=1 || center->startsolid || center->allsolid ||
       center->entityNum!=ENTITYNUM_WORLD || center->plane.normal[2]<=.65f ||
       (center->surfaceFlags&SURF_SKY) ||
       ((center->surfaceFlags&(SURF_NOMARKS|SURF_NODRAW)) &&
        !((center->surfaceFlags&SURF_NODRAW) && (center->contents&CONTENTS_SOLID)))) {
        le->ovaGoreFloorTravel=0;
        return;
    }
    VectorMA(le->pos.trDelta,-DotProduct(le->pos.trDelta,center->plane.normal),
             center->plane.normal,direction);
    speed=VectorNormalize(direction);
    distance=DotProduct(displacement,direction);
    if(speed<28.0f || distance<=0 ||
       (CG_PointContents(center->endpos,-1)&(CONTENTS_WATER|CONTENTS_SLIME|CONTENTS_LAVA|CONTENTS_NODROP))) {
        le->ovaGoreFloorTravel=0;
        return;
    }
    spacing=Com_Clamp(20.0f,40.0f,13.0f+3.0f*le->ovaGibRadius);
    le->ovaGoreFloorTravel=MIN(spacing,le->ovaGoreFloorTravel+distance);
    if(le->ovaGoreFloorTravel<spacing)return;
    if(cg.time<ovaGoreContactFrame || cg.time-ovaGoreContactFrame>=100) {
        ovaGoreContactFrame=cg.time;
        ovaGoreContactMarks=ovaGoreContactSounds=ovaGoreFloorMarks=0;
    }
    if(ovaGoreContactMarks>=OVA_GORE_CONTACT_MARK_BUDGET || ovaGoreFloorMarks>=OVA_GORE_FLOOR_MARK_BUDGET)return;
    PerpendicularVector(u,center->plane.normal);CrossProduct(center->plane.normal,u,v);
    angle=atan2(DotProduct(direction,v),DotProduct(direction,u))*180.0f/M_PI;
    width=Com_Clamp(.75f,4.2f,le->ovaGibRadius*(.19f+.09f*MIN(speed,260.0f)/260.0f));
    le->ovaGoreFloorTravel=0;
    width*=1.0f/(1.0f+.23f*le->ovaGoreFloorStamps);
    le->ovaGoreFloorStamps++;
    ovaGoreFloorMarks++;
    ovaGoreContactMarks++;
    CG_GibImpactMark(cgs.media.bloodMarkShader,center->endpos,center->plane.normal,angle,width);
}
/* Timed release shares the global quota with impact/stick/primary cues. */
static void OVA_GoreReleaseSound(localEntity_t *le) {
    OVA_GoreSound(le->refEntity.origin,OVA_GORE_DETACH);
}
