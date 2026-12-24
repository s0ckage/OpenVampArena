#include <assert.h>
#define OVA_GORE_FIXTURE
#include "cg_local.h"
#include "ova_runtime119_live_gore_settings.h"

cg_t cg;
cgs_t cgs;
vmCvar_t cg_gore, cg_goreSounds, cg_blood, cg_bloodDecals;
/* This fixture drives the linear contact path, not the network event. */
void BG_EvaluateTrajectoryDelta(const trajectory_t *tr,int at,vec3_t out) {
    assert(tr->trType==TR_LINEAR);
    VectorCopy(tr->trDelta,out);
}
float Com_Clamp(float a,float b,float x){return x<a?a:x>b?b:x;}
void CG_GibPlayer(vec3_t point){assert(0);}
void CG_OVAGibBurst(const vec3_t point,int damage,float impulse){assert(0);}
void OVA_HideLocalCorpse(int client){assert(0);}
static qboolean ovaSpawnEvent = qtrue;
static int marks, mist, contents;
static int waterClouds;
qboolean OVA_WaterBloodCloud(const vec3_t pos,const vec3_t velocity,float radius) {
    assert(contents & CONTENTS_WATER);
    assert(radius>0);
    ++waterClouds;
    return qtrue;
}
void CG_CloseGib(int attacker,int target,int mod,const vec3_t origin){assert(0);}
void QDECL CG_Printf(const char *msg,...){assert(0);}
void trap_R_ModelBounds(clipHandle_t model,vec3_t mins,vec3_t maxs){assert(0);}
static float lastMarkRadius;

static float OVA_SpawnRandom(void) { return 0.5f; }
static float OVA_GoreTrailRandom(localEntity_t *le) { (void)le; return 0.5f; }

static void OVA_GoreContactPoint(localEntity_t *le, const trace_t *trace, vec3_t point) {
    (void)le;
    VectorCopy(trace->endpos, point);
}
static void OVA_GoreMist(const vec3_t point, const vec3_t normal, int count) {
    (void)point;
    (void)normal;
    mist += count;
}

float OVA_GoreRelativeMass(float radius) {return radius==8 ? 1.0f : .2f;}
#include "ova_runtime119_gib_response.h"
/* Only the event cleanup assigns this pointer in the fixture. */
static void *gibSource;
static void CG_StartGibPose(int id,const vec3_t center){assert(0);}
#include "ova_runtime119_better_gibs.inc"
#include "ova_runtime119_gore_contacts.inc"

void CG_GibImpactMark(qhandle_t shader, const vec3_t origin, const vec3_t normal, float angle, float radius) {
    (void)shader;
    (void)origin;
    (void)normal;
    (void)angle;
    assert(radius > 0);
    lastMarkRadius = radius;
    ++marks;
}
int CG_PointContents(const vec3_t point, int passEntityNum) {
    (void)point;
    (void)passEntityNum;
    return contents;
}
void OVA_RegisterCeilingBleedSized(const vec3_t point, const vec3_t normal, float radius) {
    (void)point;
    (void)normal;
    (void)radius;
}
qboolean CG_OVAUserGoreSound(const vec3_t point, int pool) {
    (void)point;
    (void)pool;
    return qfalse;
}
qboolean CG_OVAGibContact(const vec3_t point, float radius, float normalSpeed) {
    (void)point;
    (void)radius;
    (void)normalSpeed;
    return qfalse;
}
void trap_S_StartSound(vec3_t origin, int client, int channel, sfxHandle_t sound) {
    (void)origin;
    (void)client;
    (void)channel;
    (void)sound;
}
qboolean OVA_BloodBudgetAvailable(void){return qtrue;}
void CG_ShedBlood(const vec3_t p,const vec3_t v){(void)p;(void)v;}
void CG_SpurtBlood(vec3_t origin, vec3_t velocity, int hard) {
    (void)origin;
    (void)velocity;
    (void)hard;
}

/* The test delivers only the trace and incoming speed to the real CGAME handler. */
static void contactSized(float x, float z, qboolean wall, int materialFlags, float radius) {
    localEntity_t gib = {0};
    trace_t hit = {0};
    gib.ovaGibRadius = radius;
    gib.leFlags = LEF_OVA_GIB;
    gib.pos.trType = TR_LINEAR;
    VectorSet(gib.pos.trDelta, x, 0, z);
    hit.entityNum = ENTITYNUM_WORLD;
    hit.fraction = 0.5f;
    hit.surfaceFlags = materialFlags;
    if (wall)
        hit.plane.normal[0] = 1;
    else
        hit.plane.normal[2] = 1;
    assert(OVA_GoreWorldContact(&gib, &hit));
    assert(gib.ovaContactValid);
}

static void contact(float x, float z, qboolean wall, int materialFlags) {
    contactSized(x, z, wall, materialFlags, 8.0f);
}

static float pieceScale(float impulse, int index, qboolean radial) {
    vec3_t size;
    OVA_BetterPrepare(vec3_origin, vec3_origin, vec3_origin, impulse, vec3_origin, radial);
    ovaBetter.pieces = OVA_BetterPrimaryCount();
    ovaBetterPieceIndex = index;
    OVA_BetterPieceScale(size,qfalse);
    return size[0];
}

/* Fixed random stream makes these launch checks independent of the renderer. */
static void checkBurst(void) {
    vec3_t shot={1,0,0},post={300,0,0},side={0,12,0},a,b,c;
    OVA_BetterPrepare(vec3_origin,post,shot,300,vec3_origin,qfalse);
    ovaBetter.pieces=OVA_BetterPrimaryCount();
    OVA_BetterPieceVelocity(vec3_origin,vec3_origin,0,.73f,a);
    OVA_BetterPieceVelocity(vec3_origin,vec3_origin,0,1.24f,b);
    OVA_BetterPieceVelocity(vec3_origin,vec3_origin,1,.73f,c);
    assert(a[0]>0 && a[0]==b[0] && a[0]==c[0]);
    assert(fabsf(b[1])>fabsf(a[1]) && a[1]*c[1]<0);
    OVA_BetterPrepare(vec3_origin,post,shot,300,vec3_origin,qtrue);
    ovaBetter.randomVelocity=ovaBetter.jump=0;
    OVA_BetterPieceVelocity(vec3_origin,side,1,1,a);
    assert(a[1]>0 && a[2]==0);
    ovaBetter.perPiece=0;
    OVA_BetterPieceVelocity(vec3_origin,side,1,1,b);
    assert(VectorLengthSquared(b)==0);
    {
        localEntity_t p[2]={0},*parts[2]={p,p+1};
        vec3_t after={-130,290,60};
        float slip;
        p[0].ovaGibRadius=8;p[1].ovaGibRadius=3;
        OVA_BetterPrepare(vec3_origin,after,shot,190,vec3_origin,qfalse);
        assert(ovaBetter.velocity[0]==-320 && ovaBetter.velocity[1]==290);
        VectorSet(p[0].pos.trDelta,-181,200,135);
        VectorSet(p[1].pos.trDelta,38,460,30);
        OVA_BalanceBurst(parts,2);
        for(int k=0;k<3;k++)assert(fabsf((p[0].pos.trDelta[k]+.2f*p[1].pos.trDelta[k])/1.2f-after[k])<.001f);
        assert(OVA_AdhesionTime(12,10,8,1,225,10,0,&slip)>0);
        assert(OVA_AdhesionTime(12,10,8,1,225,460,0,&slip)==0);
        assert(OVA_AdhesionTime(12,10,8,1,20,0,-1,&slip)==0);
        assert(OVA_AdhesionTime(12,10,8,1,725,0,0,&slip)==0);
        assert(OVA_TangentRetention(300,18,5,.4f)>.95f);
        assert(OVA_TangentRetention(20,160,35,.4f)==0);
    }
}

int main(void) {
    int i;
    checkBurst();
    float low = pieceScale(140, 0, qfalse);
    float mid = pieceScale(240, 0, qfalse);
    float high = pieceScale(340, 0, qfalse);
    assert(fabsf(mid / low - 1.125f) < 0.0001f);
    assert(fabsf(OVA_BetterLargeScale(25.0f, 5) - 0.8f) < 0.0001f);
    assert(fabsf(OVA_BetterLargeScale(50.0f, 90) - 1.0f) < 0.0001f);
    assert(fabsf(high / low - 1.25f) < 0.0001f);
    assert(fabsf(pieceScale(0, 0, qfalse) - low) < 0.0001f);
    assert(fabsf(pieceScale(800, 0, qfalse) - high) < 0.0001f);
    assert(pieceScale(140, 0, qtrue) < pieceScale(340, 0, qtrue));
    assert(fabsf(pieceScale(140, 1, qtrue) - pieceScale(340, 1, qtrue)) < 0.0001f);
    assert(fabsf(pieceScale(140, 1, qfalse) - pieceScale(340, 1, qfalse)) < 0.0001f);
    assert(fabsf(pieceScale(140, 8, qfalse) - pieceScale(340, 8, qfalse)) < 0.0001f);

    cg.time = 500;
    cg_gore.integer = cg_blood.integer = cg_bloodDecals.integer = 1;
    cgs.media.bloodMarkShader = cgs.media.lbldShader2 = 1;
    contact(200, 0, qfalse, 0); /* Almost pure tangential movement. */
    contact(200, -39.0f, qfalse, 0);
    assert(marks == 0 && mist == 0);
    contact(0, -40.0f, qfalse, 0);
    contact(-180, 0, qtrue, 0);
    assert(marks == 2 && mist == 0);
    contact(0, -180, qfalse, SURF_SKY);
    assert(marks == 2 && mist == 1);
    contents = CONTENTS_WATER;
    contact(200, -12, qfalse, 0);
    /* Submerged solid surfaces take a mark and emit a cloud instead of mist. */
    assert(marks == 3 && mist == 1 && waterClouds == 1);
    contents = 0;
    for (i = 0; i < 25; ++i)
        contact(0, -180, qfalse, 0);
    assert(marks == OVA_GORE_CONTACT_MARK_BUDGET);
    cg.time += 100;
    contact(0, -180, qfalse, 0);
    assert(marks == OVA_GORE_CONTACT_MARK_BUDGET + 1);
    {
        float small;
        contactSized(0, -180, qfalse, 0, 3.0f);
        small = lastMarkRadius;
        contactSized(0, -180, qfalse, 0, 11.0f);
        assert(marks == OVA_GORE_CONTACT_MARK_BUDGET + 3);
        assert(small < 4.0f && lastMarkRadius > small * 3.0f);
    }
    return 0;
}
