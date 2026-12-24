#define OVA_CEILING_BLEEDS 32
#define OVA_CEILING_BLEED_TIME 40000
typedef struct {
    vec3_t origin,origins[3];float densities[3];int sources;
    int siteNext[3],siteEnd[3],siteCount[3];
    int started,count;float radius;const markPoly_t *parent;
    unsigned int generation,seed;
} ovaCeilingBleed_t;
static ovaCeilingBleed_t ovaCeilingBleeds[OVA_CEILING_BLEEDS];
static int ovaCeilingSlot;
static int ovaCeilingBirthTime,ovaCeilingBirths;
void OVA_StopCeilingBleedsForMark(const markPoly_t *mark) {
    int i;
    for(i=0;i<OVA_CEILING_BLEEDS;i++)if(!mark || ovaCeilingBleeds[i].parent==mark) {
        ovaCeilingBleeds[i].started=0;ovaCeilingBleeds[i].parent=NULL;
    }
}

static void OVA_ResetCeilingBleed(void) {
    memset(ovaCeilingBleeds,0,sizeof(ovaCeilingBleeds));
    ovaCeilingSlot=0;
    ovaCeilingBirthTime=ovaCeilingBirths=0;
}

/* Equivalent half-width from the admitted polygon area. ImpactMark scales
 * the requested art radius, and BSP clipping can shrink it again. Count sites
 * from the real parent, never its unscaled request; no extra world traces. */
static float OVA_CeilingParentRadius(const markPoly_t *parent){
    vec3_t a,b,cross,area;int i;VectorClear(area);
    for(i=1;i<parent->numVerts-1;i++){
        VectorSubtract(parent->verts[i].xyz,parent->verts[0].xyz,a);
        VectorSubtract(parent->verts[i+1].xyz,parent->verts[0].xyz,b);
        CrossProduct(a,b,cross);VectorAdd(area,cross,area);
    }
    return .5f*sqrt(.5f*VectorLength(area));
}
void OVA_RegisterCeilingBleedSized(const vec3_t point,const vec3_t normal,float radius) {
    ovaCeilingBleed_t *emitter;vec3_t waterPoint,source;const markPoly_t *parent;float density;int i,j,attempt,distinct,sites;
    if(!cg_gore.integer || !cg_blood.integer || OVA_GS(PARTICLES)<=0 || normal[2]>-0.65f)return;
    /* Test the free-space side, not the solid/water boundary itself. */
    VectorMA(point,2.0f,normal,waterPoint);
    if(CG_PointContents(waterPoint,-1)&CONTENTS_WATER) {
        OVA_WaterBloodCloud(waterPoint,vec3_origin,MIN(12.0f,radius*.35f));
        return;
    }
    parent=OVA_ConsumeCeilingBloodParent(point,normal);
    if(!cg_bloodDecals.integer || !parent || parent->numVerts<3 || parent->numVerts>MAX_VERTS_ON_POLY)return;
    radius=OVA_CeilingParentRadius(parent);if(!(radius>0.0f))return;
    if(!OVA_FindDenseBloodSource(parent,parent->ovaGeneration,source,&density))return;
    emitter = &ovaCeilingBleeds[ovaCeilingSlot++ % OVA_CEILING_BLEEDS];
    emitter->parent=parent;emitter->generation=parent->ovaGeneration;
    emitter->seed=parent->ovaGeneration*2654435761u+(unsigned int)cg.time;
    VectorCopy(source,emitter->origin);
    VectorMA(emitter->origin,3.0f,normal,emitter->origin);
    emitter->sources=1;VectorCopy(emitter->origin,emitter->origins[0]);emitter->densities[0]=density;
    /* Find distinct, dense locations in the actual projected polygon once.
     * No extra collision traces or per-frame texture sampling. */
    sites=radius>=16.0f?3:radius>=8.0f?2:1;
    for(i=1;i<sites;i++)for(attempt=0;attempt<8;attempt++) {
        if(!OVA_FindDenseBloodSource(parent,emitter->seed+i*2246822519u+attempt*3266489917u,source,&density))continue;
        VectorMA(source,3.0f,normal,source);distinct=1;
        for(j=0;j<emitter->sources;j++)if(Distance(source,emitter->origins[j])<2.0f)distinct=0;
        if(!distinct)continue;
        VectorCopy(source,emitter->origins[emitter->sources]);
        emitter->densities[emitter->sources++]=density;break;
    }
    emitter->started=cg.time ? cg.time : 1;
    emitter->radius=MAX(1.0f,MIN(48.0f,radius));emitter->count=0;
    for(i=0;i<emitter->sources;i++) {
        emitter->seed=emitter->seed*1664525u+1013904223u;
        emitter->siteNext[i]=cg.time+(sites==1?370:135)+(emitter->seed%(i?1051u:521u));
        emitter->siteEnd[i]=cg.time+22000+(emitter->seed%18001);
        emitter->siteCount[i]=0;
    }
}

void OVA_RegisterCeilingBleed(const vec3_t point,const vec3_t normal) {
    OVA_RegisterCeilingBleedSized(point,normal,8.0f);
}

/* A thin film sheds mostly small beads. Size and delay use separate
 * samples from the stain, so they stay stable across views and frames. */
static float OVA_DripRadius(unsigned int bits,int age) {
    float u=(bits>>8&255u)*(1.0f/255.0f);
    return (.72f+1.04f*u*u)*Com_Clamp(.73f,1.0f,1.0f-age*.000012f);
}

static void OVA_UpdateCeilingBleed(void) {
    int i;
    if(ovaCeilingBirthTime!=cg.time){ovaCeilingBirthTime=cg.time;ovaCeilingBirths=0;}
    if(!cg_gore.integer || !cg_blood.integer || !cg_bloodDecals.integer || OVA_GS(PARTICLES)<=0){OVA_ResetCeilingBleed();return;}
    for (i=0;i<OVA_CEILING_BLEEDS;i++) {
        ovaCeilingBleed_t *emitter=&ovaCeilingBleeds[i];
        int age,remaining,source=-1,site,active=0,gap;
        unsigned int sample;
        localEntity_t *drop;
        if(!emitter->started)continue;
        if(!OVA_BloodSourceAlive(emitter->parent,emitter->generation,1)) {emitter->started=0;emitter->parent=NULL;continue;}
        age=cg.time-emitter->started;remaining=OVA_CEILING_BLEED_TIME-age;
        if(remaining<=0 || emitter->count>=48 || age<0) {
            emitter->started=0;emitter->parent=NULL;continue;
        }
        if(ovaCeilingBirths>=4)continue;
        /* Independently scheduled sites, not one shared round-robin clock.
         * Retain a late reserve: 6 fresh, 6 fading and 4 late drops per site.
         * Deadlines advance from now, never catch up after a stalled frame. */
        for(site=0;site<emitter->sources;site++) {
            if(cg.time>=emitter->siteEnd[site] || emitter->siteCount[site]>=16 ||
               !OVA_BloodSourceAlive(emitter->parent,emitter->generation,emitter->densities[site]))continue;
            active=1;
            if(cg.time>=emitter->siteNext[site] &&
               (source<0 || emitter->siteNext[site]<emitter->siteNext[source]))source=site;
        }
        if(!active){emitter->started=0;emitter->parent=NULL;continue;}
        if(source<0)continue;
        emitter->seed=emitter->seed*1664525u+1013904223u;sample=emitter->seed;
        if(age<3000) {
            if(emitter->siteCount[source]>=6){emitter->siteNext[source]=emitter->started+3000+(sample%701);continue;}
            gap=240+(sample%631);
        }else if(age<14000) {
            if(emitter->siteCount[source]>=12){emitter->siteNext[source]=emitter->started+14000+(sample%2801);continue;}
            gap=790+(sample%2061);
        }else gap=1800+(sample%4201);
        /* A small stain gives occasional isolated drops. Large dense pools
         * drip earlier and retain their own independently timed outlets. */
        gap=(int)(gap*Com_Clamp(.82f,1.65f,1.6f-emitter->radius*.018f));
        if(emitter->sources==1 && gap<900)gap=900+((sample>>8)%781);
        emitter->seed=emitter->seed*1664525u+1013904223u;
        sample=emitter->seed;
        emitter->siteNext[source]=cg.time+gap;
        VectorCopy(emitter->origins[source],emitter->origin);
        if(!OVA_BloodBudgetAvailable())continue;
        /* Also handle a previously dry emitter that is submerged later. */
        if(CG_PointContents(emitter->origin,-1)&CONTENTS_WATER) {
            if(OVA_WaterBloodCloud(emitter->origin,vec3_origin,MIN(12.0f,emitter->radius*.35f))){emitter->count++;emitter->siteCount[source]++;ovaCeilingBirths++;}
            continue;
        }
        if(!OVA_AdmitWarmupEffect(OVA_WARMUP_BLOOD_PARTICLE))continue;
        drop=CG_SmokePuff(emitter->origin,vec3_origin,OVA_DripRadius(sample,age),
                          .38f+(sample&31u)*.003f,.088f,.11f,.82f+(sample&31u)*.004f,
                          5500,cg.time,0,LEF_PUFF_DONT_SCALE,cgs.media.ovaBloodDropShader);
        if (!drop) continue;
        drop->leType=LE_GORE;
        drop->leFlags |= LEF_OVA_DRIP;OVA_TagBlood(drop);
        drop->ovaPoolSpawned=emitter->siteCount[source]>0;
        drop->pos.trType=TR_GRAVITY;
        VectorCopy(emitter->origin,drop->pos.trBase);
        drop->pos.trTime=cg.time;
        VectorClear(drop->pos.trDelta);
        drop->pos.trDelta[0]=((int)(sample>>16&15)-7)*.32f;
        drop->pos.trDelta[1]=((int)(sample>>20&15)-7)*.32f;
        drop->pos.trDelta[2]=-6.0f-(sample>>24&15);
        if(cg_modernBlood.integer) {
            // Begin close to rest at the lip, then let the existing gravity
            // and segment trace handle the entire fall, including low rooms.
            VectorScale(drop->pos.trDelta,.36f,drop->pos.trDelta);
        }
        drop->leMarkType=LEMT_BURN;
        /* The existing floor-contact handler dispatches only blood drops. */
        drop->leBounceSoundType=LEBS_BLOOD;
        emitter->count++;emitter->siteCount[source]++;
        ovaCeilingBirths++;
    }
}

