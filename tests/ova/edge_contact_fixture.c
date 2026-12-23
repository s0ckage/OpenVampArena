#include "edge_geometry_fixture.h"
#include "edge_step_observations.h"

static int calls,inner;static float innerX,innerDrop,innerMin,innerMax;
static void ReferenceBox(trace_t*t,const float*s,const float*mi,const float*ma,const float*e,const float*lo,const float*hi){
 float en=-1,ex=1,nearFraction,farFraction,a,b,delta;int axis=-1,sgn=0,j,inside=1,endinside=1;
 for(j=0;j<3;j++){
  a=lo[j]-ma[j];b=hi[j]-mi[j];delta=e[j]-s[j];if(s[j]<a||s[j]>b)inside=0;if(e[j]<a||e[j]>b)endinside=0;
  if(delta==0){if(s[j]<a||s[j]>b)return;continue;}
  if(delta>0){nearFraction=(a-s[j]-.125f)/delta;farFraction=(b-s[j]+.125f)/delta;}else{nearFraction=(b-s[j]+.125f)/delta;farFraction=(a-s[j]-.125f)/delta;}
  if(nearFraction>en){en=nearFraction;axis=j;sgn=delta>0?-1:1;}if(farFraction<ex)ex=farFraction;if(en>ex)return;
 }
 if(inside){t->startsolid=1;if(endinside){t->allsolid=1;t->fraction=0;}return;}
 if(axis<0||en<0||en>ex||en>=t->fraction)return;t->fraction=en;memset(t->plane.normal,0,12);t->plane.normal[axis]=(float)sgn;t->entityNum=1022;t->contents=1;
 for(j=0;j<3;j++)t->endpos[j]=s[j]+en*(e[j]-s[j]);
}
static void ReferenceTrace(trace_t*t,const float*s,const float*mi,const float*ma,const float*e,int who,int mask){
 float floorlo[]={-1000,-1000,-232},floorhi[]={1000,1000,-200},liplo[]={10.125f,-64,0},liphi[]={1000,64,20};
 memset(t,0,sizeof(*t));t->fraction=1;memcpy(t->endpos,e,12);t->entityNum=1023;calls++;
 if(fabsf(ma[0]-14)<.01f){inner++;innerX=s[0];innerDrop=s[2]-e[2];innerMin=mi[0];innerMax=ma[0];}
 ReferenceBox(t,s,mi,ma,e,floorlo,floorhi);ReferenceBox(t,s,mi,ma,e,liplo,liphi);
}

static void Profile(int mode){ovaMovementConfig_t c;OVA_MoveDecode(mode==1?"1 0 1 1 3":"1 3 0 1 3",&c);OVA_MoveApply(&movement,&c);movement.ovaArenaSteps=qtrue;}
static void Start(int mode,int action,float vz,float gap){
    Setup(0,137,action==2,gap,vz,320);Profile(mode);movement.trace=ReferenceTrace;
    state.origin[0]=10.125f-15-gap;state.origin[2]=34.125f;state.velocity[1]=0;
    state.pm_flags=action==2?PMF_DUCKED:0;movement.cmd.upmove=action==1?127:action==2?-127:0;
    movement.maxs[2]=action==2?16:32;state.commandTime=movement.cmd.serverTime=2000;
    pml.frametime=.005f;pml.msec=5;calls=inner=0;
}
static int Jumps(void){int i,n=0;for(i=0;i<state.eventSequence;i++)if(state.events[i&(MAX_PS_EVENTS-1)]==EV_JUMP)n++;return n;}
int main(void){int mode,n,key,checks=0,controls=0;playerState_t expected,before;float prior;
/* Test real StepSlide physics, not merely the admission helper. Released XY
 * commands and unrelated key combinations must give identical same-state
 * contact results. Jump/duck outputs retain the established Owner mode scales. */
for(mode=0;mode<3;mode++)for(n=0;n<sizeof(observedSteps)/sizeof(*observedSteps);n++){
    const observedStep_t *o=&observedSteps[n];
    for(key=0;key<5;key++){
        Start(mode,o->action,o->vz,o->gap);
        movement.cmd.forwardmove=key==1?127:key==2?-127:0;movement.cmd.rightmove=key==3?127:key==4?-127:0;
        PM_StepSlideMove(qtrue);
        if(Jumps()!=o->jumps){fprintf(stderr,"step event mismatch mode=%d action=%d vz=%g gap=%g expected=%d got=%d\n",mode,o->action,o->vz,o->gap,o->jumps,Jumps());return 3;}
        /* No-input movement is an ordinary control: do not silently modify
         * the existing non-Edge air-step cap to make this comparison pass. */
        if(o->action){
            assert(fabsf(state.origin[0]-o->x)<.00003f);
            assert(fabsf(state.origin[2]-o->z)<.00003f);
            if(fabsf(state.velocity[0]-o->vx)>=.00004f){fprintf(stderr,"XY mismatch row=%d mode=%d action=%d vz=%g gap=%.9g expected=%.9g got=%.9g z=%.9g jumps=%d\n",n,mode,o->action,o->vz,o->gap,o->vx,state.velocity[0],state.origin[2],Jumps());return 5;}
        }
        if(o->jumps){assert(state.stats[STAT_EXTFLAGS]&EXTFL_EDGEASSIST_USED);assert(state.stats[STAT_EDGEJUMPTIME]==500);assert(state.velocity[2]>200);}
        if(!key)expected=state;else assert(!memcmp(&state,&expected,sizeof(state)));
        checks++;
    }
}
/* Real QL age boundaries, walking, masks and no-action controls. The
 * timer occupies the previously unused final existing16-stat slot; ramp
 * and ordinary jump countdowns keep their original 500 ms semantics. */
for(mode=0;mode<3;mode++)for(n=0;n<=501;n++){
    Start(mode,2,100,1);state.stats[STAT_EDGEJUMPTIME]=n;
    assert(PM_OpenVampArenaEdgeStepReady()==(n==0));
    Start(mode,1,100,1);state.stats[STAT_EDGEJUMPTIME]=n;
    assert(PM_OpenVampArenaEdgeStepReady()==(n<=(mode==1?400:450)));controls+=2;
}
for(mode=0;mode<3;mode++)for(n=0;n<8;n++){
    Start(mode,1,400,1);
    if(n==0)movement.ovaEdgeMask=2;
    if(n==1)movement.pmove_ratflags&=~RAT_EDGEASSIST;
    if(n==2)state.groundEntityNum=ENTITYNUM_WORLD;
    if(n==3)pml.walking=qtrue;
    if(n==4)state.stats[STAT_EXTFLAGS]|=EXTFL_EDGEASSIST_USED;
    if(n==5)movement.waterlevel=2;
    if(n==6)state.pm_type=PM_DEAD;
    if(n==7)movement.cmd.upmove=0;
    before=state;assert(!PM_OpenVampArenaEdgeStepReady());assert(!memcmp(&state,&before,sizeof(state)));controls++;
}
/* No horizontal velocity is not a key requirement. In this vertical-only
 * fixture no swept side crossing occurs; ordinary ascent must not launch. */
for(mode=0;mode<3;mode++)for(n=1;n<=2;n++){
    Start(mode,n,400,1);state.velocity[0]=0;prior=state.velocity[2];PM_StepSlideMove(qtrue);
    assert(Jumps()==0 && state.velocity[2]<=prior);controls++;
}
/* Exercise recovery through actual Pmove, independently of the admission
 * predicate. The ordinary jump/ramp countdown uses the same 500 ms window. */
for(mode=0;mode<3;mode++){
    int tick;Start(mode,1,0,1);state.origin[0]=-200;state.origin[2]=-175.875f;
    state.velocity[0]=state.velocity[1]=state.velocity[2]=0;movement.cmd.serverTime=2005;
    Pmove(&movement);assert(Jumps()==1 && state.stats[STAT_JUMPTIME]==500);
    assert(state.stats[STAT_EDGEJUMPTIME]==500);
    movement.cmd.upmove=0;
    for(tick=1;tick<=100;tick++){
        movement.cmd.serverTime=2005+tick*5;Pmove(&movement);
        assert(state.stats[STAT_EDGEJUMPTIME]==500-tick*5);
        assert(state.stats[STAT_JUMPTIME]==(tick<100?500-tick*5:0));
    }
}
puts("RECOVERY_PMOVE cases=303 ordinary_jump_timer500=PASS shared_edge_recovery500=PASS");
printf("OFFICIAL_STEP cases=%d controls=%d observed_QL_rows=270 no_horizontal_key_gate=PASS actual_physics=PASS recovery=PASS ordinary_no_input_cap_preserved=1\n",checks,controls);
puts("Measured functional QL samples; synthetic collision component, not complete network/WAN or all geometry acceptance.");return 0;
}
