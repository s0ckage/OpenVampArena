/* SPDX-License-Identifier: GPL-2.0-or-later
 * Native regression fixture for CGAME. A tread at z=0 ends at x=0.
 * Only a real, paintable riser can connect it to the tread at z=-18. */
#include <assert.h>
#define OVA_GORE_FIXTURE
#include "cg_local.h"
#include "ova_runtime119_live_gore_settings.h"
cg_t cg;
cgs_t cgs;
vmCvar_t cg_gore,cg_bloodDecals,cg_modernBlood;
ovaVisualLifecycle_t ovaVisualLifecycle;
static qhandle_t ovaUserBloodMarks[8],ovaWetBloodMarks[3]={1,2,3};
static struct {const markPoly_t *mark;unsigned int generation;} ovaPoolFragments[1];
static int ovaPoolFragmentCount=1,painted,landed,riser,firstPaint;
static float previous[16];
static int started;
#include "ova_rx09210_blood_source.inc"
#include "ova_beta092_blood_flow.inc"

float Com_Clamp(float a,float b,float x){return x<a?a:x>b?b:x;}
int OVA_VisualSpawnScope(const ovaVisualLifecycle_t *state,int transient){
    return transient?OVA_SCOPE_TRANSIENT:OVA_SCOPE_ROUND;
}
void CG_Trace(trace_t *t,const vec3_t a,const vec3_t mins,const vec3_t maxs,
              const vec3_t b,int skip,int mask){
    int ax=-1;
    float plane=0;
    memset(t,0,sizeof(*t));
    t->entityNum=ENTITYNUM_WORLD;
    t->fraction=1;
    if(a[0]>0 && b[0]<=0 && a[2]<0 && riser) {
        ax=0;
        if(riser==2)t->surfaceFlags=SURF_NOMARKS;
    } else if(a[2]>0 && b[2]<=0 && b[0]<=0)ax=2;
    else if(a[2]>-18 && b[2]<=-18 && b[0]>0){ax=2;plane=-18;}
    if(ax>=0) {
        t->fraction=(a[ax]-plane)/(a[ax]-b[ax]);
        t->plane.normal[ax]=1;
    }
    for(int i=0;i<3;i++)t->endpos[i]=a[i]+t->fraction*(b[i]-a[i]);
}
void CG_ImpactMark(qhandle_t h,const vec3_t p,const vec3_t n,float angle,
    float r,float g,float b,float alpha,qboolean fade,float size,qboolean temp){
    assert(ovaBloodRunParent && ovaBloodRunProjection);
    assert(fabs(p[0])<.001f && n[0]>.99f);
    int slot=-1;
    for(int i=0;i<16;i++)if(ovaBloodRuns[i].parent==ovaBloodRunParent &&
        fabs(ovaBloodRuns[i].point[1]-p[1])<.001f)slot=i;
    assert(slot>=0);
    if(!previous[slot])started++;
    assert(p[2]<previous[slot] && p[2]>=-18 && previous[slot]-p[2]<1.3f);
    previous[slot]=p[2];
    if(!painted)firstPaint=cg.time;
    painted++;
}
void OVA_BloodPool(const vec3_t p,const vec3_t n,float r){
    assert(p[0]>0 && fabs(p[2]+18)<.001f && n[2]>.99f && r<=1);
    landed++;
}
static void exercise(int shader,int wall,int recycle,int step) {
    const vec3_t start={-4,0,0},up={0,0,1};
    markPoly_t m={0};
    m.ovaScope=OVA_SCOPE_ROUND;m.ovaGeneration=1;m.ovaFlags=OVA_MARK_BLOOD|OVA_MARK_POOL;
    m.alpha=.88f;m.prevMark=&m;m.numVerts=4;m.markShader=shader;
    for(int i=0;i<4;i++){
        float x=i==1 || i==2 ? 0:-14, y=i<2?-10:10;
        VectorSet(m.verts[i].xyz,x,y,0);
        m.verts[i].st[0]=.5f+(x+4)/20;
        m.verts[i].st[1]=.5f+y/20;
    }
    ovaPoolFragments[0].mark=&m;ovaPoolFragments[0].generation=1;
    memset(ovaBloodRuns,0,sizeof(ovaBloodRuns));
    cg.time=0;painted=landed=firstPaint=0;riser=wall;started=0;memset(previous,0,sizeof(previous));
    cg_gore.integer=cg_bloodDecals.integer=1;
    ovaVisualLifecycle.roundId=1;
    OVA_PoolEdgeRuns(start,up,10);
    if(recycle)m.ovaGeneration++;
    for(cg.time=step;cg.time<6000;cg.time+=step)OVA_UpdateBloodRuns();
    if(wall==1 && !recycle) {
        assert(firstPaint>100 && firstPaint<2400);
        assert(started>=1 && started<=2 && painted>12*started && landed==started);
    } else assert(!painted && !landed);
    OVA_StopBloodRunsForMark(&m);
}
int main(void){
    for(cg_modernBlood.integer=0;cg_modernBlood.integer<=1;++cg_modernBlood.integer)
    for(int i=1;i<=3;i++){
        exercise(i,1,0,7);exercise(i,1,0,33);
        exercise(i,0,0,10);exercise(i,2,0,10);exercise(i,1,1,10);
    }
    return 0;
}
