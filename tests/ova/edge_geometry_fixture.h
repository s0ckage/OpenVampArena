/* Project-authored convex-brush fixture, adapted from retained Runtime119 QA.
 * Calls the real shared Pmove. Test geometry is not a measured QL tolerance.
 */
/* Native test world: swept player boxes against convex brushes, not canned
 * trace answers. Full production Pmove/SlideMove and real shared headers. */
#include "q_shared.h"
#include "bg_public.h"
#include "bg_pmove.c"
#include <assert.h>
#undef assert
#define assert(x) do { if (!(x)) { fprintf(stderr,"QA assertion line %d: %s\n",__LINE__,#x); exit(1); } } while (0)

static playerState_t state;
static pmove_t movement;
static int world, traceCount, ceiling, steep;
static float wallNormal[2], wallDistance, lipHeight;

void QDECL Com_Printf(const char *fmt, ...) {}
void QDECL Com_Error(int code, const char *fmt, ...) { fprintf(stderr,"Com_Error: %s\n",fmt); exit(2); }
void trap_SnapVector(float *v) { int i; for(i=0;i<3;i++) v[i]=roundf(v[i]); }

/* Solid brush intersection of inward halfspaces. Minkowski expansion uses
 * the full axis-aligned player hull; tests include arbitrarily rotated lips. */
static void Brush(trace_t *t, const vec3_t s, const vec3_t mi, const vec3_t ma,
                  const vec3_t e, float planes[][4], int count) {
    float enter=0, exit=1, ds, de, support, f;
    int i,j,enterPlane=-1;
    qboolean inside=qtrue;
    for(i=0;i<count;i++) {
        support=0;
        for(j=0;j<3;j++) support+=planes[i][j]*(planes[i][j]>=0 ? ma[j] : mi[j]);
        ds=DotProduct(s,planes[i])+support-planes[i][3];
        de=DotProduct(e,planes[i])+support-planes[i][3];
        if(ds <= 0.00001f) inside=qfalse;
        if(ds<=0 && de<=0) return;
        if(ds>0 && de>0) continue;
        f=ds/(ds-de);
        if(ds<=de) { if(f>=enter) {enter=f;enterPlane=i;} }
        else if(f<exit) exit=f;
        if(enter>exit) return;
    }
    if(inside) {t->startsolid=qtrue;t->allsolid=exit>=1;return;}
    if(enterPlane<0 || enter>=t->fraction || enter>exit) return;
    t->fraction=enter>0.001f ? enter-0.001f : 0;
    for(j=0;j<3;j++) {t->endpos[j]=s[j]+t->fraction*(e[j]-s[j]);t->plane.normal[j]=-planes[enterPlane][j];}
    t->entityNum=ENTITYNUM_WORLD;
    if(steep && t->plane.normal[2]>.7f) t->plane.normal[2]=.4f;
}
static void Trace(trace_t *t,const vec3_t s,const vec3_t mi,const vec3_t ma,const vec3_t e,int who,int mask) {
    float ground[1][4]={{0,0,-1,0}};
    float lip[2][4]={{0,0,0,0},{0,0,-1,0}};
    float roof[1][4]={{0,0,1,60}};
    float ramp[1][4]={{.242535625f,0,-.9701425f,0}};
    int i;
    memset(t,0,sizeof(*t));t->fraction=1;VectorCopy(e,t->endpos);t->entityNum=ENTITYNUM_NONE;traceCount++;
    if(world==1 || world==2 || world==3) Brush(t,s,mi,ma,e,ground,1);
    if(world==2) {
        lip[0][0]=wallNormal[0];lip[0][1]=wallNormal[1];lip[0][3]=wallDistance;lip[1][3]=-lipHeight;
        Brush(t,s,mi,ma,e,lip,2);
    }
    if(world==3) for(i=0;i<5;i++) {lip[0][0]=1;lip[0][3]=64+i*48;lip[1][3]=-(i+1)*12;Brush(t,s,mi,ma,e,lip,2);}
    if(world==4) Brush(t,s,mi,ma,e,ramp,1);
    if(world==5) {
        float platform[2][4]={{-1,0,0,0},{0,0,-1,0}};
        Brush(t,s,mi,ma,e,platform,2);
    }
    if(ceiling) Brush(t,s,mi,ma,e,roof,1);
}
static int Contents(const vec3_t p,int who) {return 0;}
static void Setup(int angle,int view,int duck,float gap,float vz,float speed) {
    float radians=angle*M_PI/180;
    memset(&state,0,sizeof(state));memset(&movement,0,sizeof(movement));memset(&pml,0,sizeof(pml));
    movement.ps=&state;movement.trace=Trace;movement.pointcontents=Contents;movement.tracemask=MASK_PLAYERSOLID;
    movement.pmove_ratflags=RAT_EDGEASSIST|RAT_AUTOHOP;movement.pmove_float=1;
    movement.mins[0]=movement.mins[1]=-15;movement.mins[2]=-24;
    movement.maxs[0]=movement.maxs[1]=15;movement.maxs[2]=32;
    state.groundEntityNum=ENTITYNUM_NONE;state.origin[2]=24;state.velocity[0]=speed;state.velocity[1]=-speed*.3f;state.velocity[2]=vz;
    state.stats[STAT_HEALTH]=100;state.gravity=800;state.speed=320;state.weapon=WP_MACHINEGUN;state.stats[STAT_WEAPONS]=1<<WP_MACHINEGUN;state.ammo[WP_MACHINEGUN]=100;
    wallNormal[0]=cosf(radians);wallNormal[1]=sinf(radians);wallDistance=15*(fabsf(wallNormal[0])+fabsf(wallNormal[1]))+gap;
    lipHeight=10;world=2;ceiling=steep=traceCount=0;
    movement.cmd.upmove=duck?-127:127;state.viewangles[1]=view;pm=&movement;
}
