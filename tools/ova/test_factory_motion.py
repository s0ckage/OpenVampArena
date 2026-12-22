# SPDX-License-Identifier: GPL-2.0-or-later
"""Check built movement, weapon geometry and warm-cache paths without a live server."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
game = root / 'gamecode/code/game'
ui = game.parent / 'q3_ui'
move = (game / 'bg_pmove.c').read_text()
edge = (game / 'ova_runtime119_edge.inc').read_text()
slide = (game / 'bg_slidemove.c').read_text()
cache = (ui / 'ova_rx0972_map_preview.inc').read_text()


def function(source, start):
    n = source.index(start)
    return source[n:source.index('\n}', n)+2] + '\n'


src = r'''
#include "../qcommon/q_shared.h"
#include "bg_public.h"
#include "bg_local.h"
#include "bg_ova_hit.h"
#undef assert
#define assert(x) do { if(!(x)){fprintf(stderr,"check failed %s\n",#x);exit(1);} } while(0)
float VectorNormalize(vec3_t a) {
    float n=sqrt(DotProduct(a,a));
    if(n>0)VectorScale(a,1.0f/n,a);
    return n;
}
pmove_t sim, *pm=&sim;
playerState_t ps;
pml_t pml;
int c_pmove, jumps, mode, registrations;
void PM_AddEvent(int event) { if(event==EV_JUMP)jumps++; }
void PM_ForceLegsAnim(int i) {}
#define Com_Printf(...) ((void)0)
#define Com_sprintf snprintf
#define Q_stricmpn strncmp
#define Q_stricmp strcmp
#define Q_strncpyz(dst,src,n) snprintf(dst,n,"%s",src)
static int trap_R_RegisterShaderNoMip(const char *path) { return ++registrations; }
qboolean PM_OpenVampArenaEdgeSweep(const vec3_t a,const vec3_t b,qboolean c){return qfalse;}
qboolean PM_OpenVampArenaEdgeAfterSlide(const vec3_t a,const trace_t *b){return qfalse;}
void PM_ConsumeEdgeAfterFallingClip(float z){}
void PM_ClipVelocity(vec3_t a,vec3_t b,vec3_t c,float f) {}
void PM_OneSidedClipVelocity(vec3_t a,vec3_t b,vec3_t c,float f) {}
qboolean PM_SlideMove(qboolean gravity, trace_t *side, float *elapsed){
    if(side){
        memset(side,0,sizeof(*side));
        side->fraction=mode==3 ? 1 : 0.2f;
        *elapsed=0.001f;
        return qtrue;
    }
    VectorMA(ps.origin,pml.frametime,ps.velocity,ps.origin);
    return qfalse;
}
static void testTrace(trace_t *out,const vec3_t a,const vec3_t mi,const vec3_t ma,const vec3_t end,int n,int mask){
    memset(out,0,sizeof(*out));
    out->entityNum=ENTITYNUM_WORLD; out->plane.normal[2]=1; out->fraction=1;
    VectorCopy(end,out->endpos);
    if(a[0]==0 && end[0]>0){out->fraction=.3f;return;}
    if(a[2]<=end[2] || !a[0])return;
    if(mi[0]>-15 && mode!=4)return;
    if(mode==1 || (mode==2 && end[2]<0))return;
    out->fraction=.5f; out->endpos[2]=12;
}
'''
src += move[move.index('static qboolean PM_OVAJumpReady'):move.index('static qboolean PM_CheckJump(')]
src += edge[edge.index('qboolean PM_OpenVampArenaEdgeStepReady'):]
src += slide[slide.index('static float PM_GetUpStepVelocityCap'):]
src += cache[cache.index('#define OVA_SHOT_BUCKETS'):cache.index('static qboolean ovaShotOnline')]
src += 'static qhandle_t ovaMapUnknown;\n'+function(cache,'qhandle_t UI_MapPreview(')
src += r'''
static float step(float speed,int up,int test,int remaining,float z){
    memset(pm,0,sizeof(*pm));memset(&ps,0,sizeof(ps));memset(&pml,0,sizeof(pml));
    pm->ps=&ps;pm->trace=testTrace;mode=test;jumps=0;
    pm->mins[0]=pm->mins[1]=-15;pm->maxs[0]=pm->maxs[1]=15;
    pm->ovaQlPhysics=pm->ovaMovementValid=qtrue;pm->ovaEdgeMask=3;
    pm->pmove_ratflags=RAT_EDGEASSIST|RAT_AUTOHOP;pm->cmd.upmove=up;
    ps.pm_flags=up<0?PMF_DUCKED:0;
    ps.stats[STAT_JUMPTIME]=ps.stats[STAT_EDGEJUMPTIME]=remaining;
    ps.groundEntityNum=ENTITYNUM_NONE;ps.gravity=800;
    ps.velocity[0]=speed;ps.velocity[2]=z;pml.frametime=.008f;
    PM_StepSlideMove(qtrue);
    assert(jumps<=1);
    if(jumps){assert(!PM_OpenVampArenaEdgeStepReady());assert(ps.velocity[0]==speed*.97f);}
    return jumps ? ps.velocity[2] : 0;
}
int main(void) {
    int i,j;
    char path[60];
    vec3_t a={-100,0,0},b={100,0,0},o={0,0,0},lo={-15,-15,-24},hi={15,15,32};
    trace_t t;
    assert(PM_OVAJumpReady(400,1)&&!PM_OVAJumpReady(401,1));
    assert(PM_OVAJumpReady(450,0)&&!PM_OVAJumpReady(451,0));
    assert(PM_OVAJumpSpeed(0)==275 && PM_OVAJumpSpeed(250)==330);
    for(i=320;i<=2560;i*=2){
        assert(step(i,127,0,250,90)==330);
        assert(step(i,127,0,0,620)==620);
        assert(step(i,-127,0,0,90)==275);
        assert(step(i,-127,4,0,90)==0);
        assert(step(i,127,0,499,90)==0);
        assert(step(i,127,0,0,-10)==0);
        for(j=1;j<=3;j++)assert(step(i,127,j,0,90)==0);
    }
    OVA_PlayerShot(&t,a,b,o,lo,hi);assert(fabs(t.fraction-.425)<.00001);
    a[1]=b[1]=15.1f;OVA_PlayerShot(&t,a,b,o,lo,hi);assert(t.fraction==1);
    a[1]=b[1]=0;a[2]=b[2]=30;
    OVA_PlayerShot(&t,a,b,o,lo,hi);assert(t.fraction<1);
    hi[2]=16;OVA_PlayerShot(&t,a,b,o,lo,hi);assert(t.fraction==1);
    VectorSet(a,0,0,100);VectorSet(b,0,0,-100);
    OVA_PlayerShot(&t,a,b,o,lo,hi);assert(fabs(t.endpos[2]-26.5)<.001);
    VectorClear(a);VectorClear(b);OVA_PlayerShot(&t,a,b,o,lo,hi);assert(t.startsolid && t.allsolid);
    for(i=0;i<20;i++)for(j=0;j<512;j++){
        snprintf(path,sizeof(path),"levelshots/map%d",j);
        assert(UI_MapPreview(path)==j+1);
    }
    assert(registrations==512 && !UI_MapPreview("levelshots/../other"));
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    home = Path(tmp)
    (home / 'check.c').write_text(src, encoding='utf-8')
    args = (['cl', '/nologo', '/DVSTUDIO', '/I'+str(game), 'check.c'] if shutil.which('cl')
            else ['cc', '-I'+str(game), 'check.c', '-lm', '-o', 'check'])
    subprocess.run(args, cwd=home, check=True)
    subprocess.run([home / ('check.exe' if os.name=='nt' else 'check')], cwd=home, check=True)
print('PASS supported ledges, duck, wall rejection, shot bounds and 512 warm previews')
