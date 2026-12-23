/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Shared prediction and authority exercise real Pmove on synthetic brushes. */
#include "edge_geometry_fixture.h"

static void Begin(int classic,int geometry,float x,float z) {
    ovaMovementConfig_t cfg;
    Setup(0,0,0,0,0,320);
    OVA_MoveDecode(classic?"1 0 1 1 3":"1 3 0 1 3",&cfg);
    OVA_MoveApply(&movement,&cfg);
    movement.ovaArenaSteps=qtrue;
    movement.pmove_ratflags|=RAT_SMOOTHSTAIRS|RAT_NOOVERBOUNCE;
    if(!classic) movement.pmove_ratflags|=RAT_ADDITIVEJUMP|RAT_RAMPJUMP;
    world=geometry;
    state.origin[0]=x;
    state.origin[2]=z;
    state.velocity[1]=0;
    movement.cmd.forwardmove=127;
    movement.cmd.upmove=0;
    state.commandTime=movement.cmd.serverTime=1000;
}

static void Step(int ms,int up) {
    movement.cmd.upmove=up;
    movement.cmd.serverTime+=ms;
    Pmove(&movement);
}
int main(void) {
    int classic,ms,i,cases=0;
    for(classic=0;classic<=1;classic++) for(ms=2;ms<=10;ms+=2) {
        Begin(classic,5,14.9f,24);
        Step(ms,0);
        assert(state.groundEntityNum==ENTITYNUM_NONE);
        Step(ms,127);
        assert(state.velocity[2]<0 && state.stats[STAT_EDGEJUMPTIME]==0);
        Begin(classic,5,14.9f,24);
        Step(ms,127);
        assert(state.groundEntityNum==ENTITYNUM_NONE && state.velocity[2]>250);
        Begin(classic,3,0,24);
        for(i=0;i<920/ms;i++) {
            Step(ms,0);
            assert(state.stats[STAT_EDGEJUMPTIME]==0);
            assert(state.velocity[2]<1);
        }
        assert(state.origin[2]>83.9f && state.origin[2]<84.1f);
        Begin(classic,4,0,27.75f);
        for(i=0;i<100/ms;i++) Step(ms,0);
        assert(state.origin[2]>33 && state.velocity[2]>40 && state.velocity[2]<100);
        Step(ms,127);
        assert(classic?state.velocity[2]<276:state.velocity[2]>300);
        printf("classic=%d dt=%d ramp=%.6g %.6g %.6g\n",classic,ms,state.origin[0],state.velocity[0],state.velocity[2]);
        cases+=4;
    }
    printf("PLATFORM_RAMP_STAIRS cases=%d\n",cases);
    return 0;
}
