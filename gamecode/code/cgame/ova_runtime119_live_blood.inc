/* Fixed, bounded cosmetic sources. Trails sample each swept segment before
 * collision response changes the trajectory, so they cannot cut through walls. */
typedef struct {
    vec3_t origin,velocity;
    int start,next,end,round,scope;
    qboolean hit, heavy;
    unsigned int seed;
} ovaBloodSource_t;
static ovaBloodSource_t ovaBloodSources[16];
void OVA_BloodFountain(const vec3_t origin,const vec3_t velocity,int damage,unsigned int seed,qboolean hit) {
    int i;vec3_t delta;
    if(!cg_gore.integer || !cg_blood.integer || !OVA_GS(FOUNTAINS) || !OVA_GS(PARTICLES))return;
    VectorSubtract(origin,cg.refdef.vieworg,delta);
    if(VectorLengthSquared(delta)>OVA_GS(LOD)*OVA_GS(LOD))return;
    for(i=0;i<16;i++)if(ovaBloodSources[i].end<=cg.time) {
        ovaBloodSource_t *s=&ovaBloodSources[i];
        VectorCopy(origin,s->origin);VectorCopy(velocity,s->velocity);
        s->start=s->next=cg.time;s->end=cg.time+MIN(650,200+MAX(0,damage)*2);
        s->round=ovaVisualLifecycle.roundId;s->scope=OVA_VisualSpawnScope(&ovaVisualLifecycle,0);
        s->hit=hit;s->heavy=!hit || damage>=70;s->seed=seed;return;
    }
}
static void OVA_UpdateBloodSources(void) {
    int i,j;vec3_t velocity;ovaBloodSource_t *s;
    for(i=0;i<16;i++) {
        s=&ovaBloodSources[i];
        if(!cg_gore.integer || !cg_blood.integer || !OVA_GS(FOUNTAINS) || !OVA_GS(PARTICLES) ||
           (s->hit && !cg_hitBlood.integer) ||
           s->round!=ovaVisualLifecycle.roundId || cg.time<s->start ||
           (s->scope==OVA_SCOPE_ROUND && (ovaVisualLifecycle.pendingEnd || s->round<=ovaVisualLifecycle.completedRoundId)))s->end=0;
        if(cg.time>=s->end || cg.time<s->next)continue;
        s->next=cg.time+70; /* no stalled-frame catch-up storm */
        for(j=0;j<3;j++) {
            s->seed=s->seed*1664525u+1013904223u;
            velocity[j]=s->velocity[j]*0.35f+((s->seed&65535u)/32767.5f-1)*90;
        }
        velocity[2]+=70;CG_SpurtBlood(s->origin,velocity,1);
        if(s->heavy && cg.time-s->start<180 && !(CG_PointContents(s->origin,-1)&CONTENTS_WATER)) {
            velocity[0]=s->velocity[0]*.7f-velocity[0];
            velocity[1]=s->velocity[1]*.7f-velocity[1];
            velocity[2]*=.7f;
            CG_SpurtBlood(s->origin,velocity,1);
        }
    }
}
void OVA_BloodSegment(localEntity_t *le,const vec3_t start,const vec3_t end,int from,int to) {
    vec3_t delta,origin,velocity;float distance,fraction,speed;int t,period,count=0,j; qboolean water;
    if(!cg_gore.integer || !cg_blood.integer || !OVA_GS(PARTICLES) || to<=from)return;
    VectorSubtract(end,start,delta);distance=VectorLength(delta);speed=distance*1000/(to-from);
    if(distance<0.01f || speed<10)return;
    VectorSubtract(end,cg.refdef.vieworg,velocity);
    if(VectorLengthSquared(velocity)>OVA_GS(LOD)*OVA_GS(LOD))return;
    period=(int)OVA_GS(TRAIL_MS);
    if (!le->ovaTrailTime)
        le->ovaTrailTime=from+MAX(1,(int)(period*(.25f+OVA_GoreTrailRandom(le))));
    t=MAX(from+1,le->ovaTrailTime);
    if(t>to)return;
    water=(CG_PointContents(end,-1)&CONTENTS_WATER)!=0;
    if(!water && speed>=140 && from-le->startTime<550)period=MAX(25,period*2/3);
    if(water)period=MAX(225,period);
    else if(from-le->startTime>2400 || speed<55) {
        le->ovaTrailTime=t+period;
        return;
    }
    for(;t<=to && count<3;count++) {
        fraction=(float)(t-from)/(to-from);
        for(j=0;j<3;j++){origin[j]=start[j]+delta[j]*fraction;velocity[j]=delta[j]*1000/(to-from);}
        /* Carry real lateral momentum. The drop traces its own arc and
         * hits the first solid it meets, including steps and overhangs. */
        if(water) { OVA_WaterBloodCloud(origin,velocity,Com_Clamp(4,10,le->ovaGibRadius)); }
        else if(le->ovaGoreFlightStamps<(le->ovaGibSecondary ? 2 : 4)) {
            le->ovaGoreFlightStamps++;
            velocity[2]=MIN(95.0f,velocity[2]) - 55.0f;
            CG_ShedBlood(origin,velocity);
        } else CG_SpurtBlood(origin,velocity,0);
        t+=MAX(1,(int)(period*(.58f+.86f*OVA_GoreTrailRandom(le))));
    }
    le->ovaTrailTime=t;
}
