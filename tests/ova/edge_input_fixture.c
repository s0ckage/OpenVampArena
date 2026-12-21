#include "edge_geometry_fixture.h"

static unsigned StateHash(void){unsigned h=2166136261u;unsigned char*p=(unsigned char*)&state;int i;for(i=0;i<sizeof(state);i++)h=(h^p[i])*16777619u;return h;}
static void Profile(int mode){ovaMovementConfig_t c;OVA_MoveDecode(mode==1?"1 0 1 1 3":"1 3 0 1 3",&c);OVA_MoveApply(&movement,&c);}
int main(void){int mode,a,d,key,z,g,hit,n=0,up=0,down=0,disabled=0,ms,t,i;float r,vz[]={-400,0,1,300,700};float gaps[]={.125f,6,11.8f,12.6f};playerState_t expected,before,cp[40],final;unsigned fingerprint=2166136261u;
for(mode=0;mode<3;mode++)for(a=0;a<360;a+=15)for(d=0;d<2;d++)for(z=0;z<5;z++)for(g=0;g<4;g++){
 for(key=0;key<5;key++){
  Setup(a,137,d,gaps[g],vz[z],0);Profile(mode);r=a*M_PI/180;state.velocity[0]=320*cosf(r);state.velocity[1]=320*sinf(r);
  movement.cmd.forwardmove=key==1?127:key==2?-127:0;movement.cmd.rightmove=key==3?127:key==4?-127:0;movement.ovaQlPhysics=0;before=state;hit=PM_OpenVampArenaEdgeAssist();
  if(vz[z]>0&&g<3){assert(hit && state.eventSequence==1 && state.events[0]==EV_JUMP);assert(!memcmp(state.velocity,before.velocity,2*sizeof(float)));assert(!memcmp(state.origin,before.origin,sizeof(vec3_t)));assert(!PM_OpenVampArenaEdgeAssist());up++;}
  else{assert(!hit && !memcmp(&state,&before,sizeof(state)));down++;}
  if(key==0)expected=state;else assert(!memcmp(&expected,&state,sizeof(state)));
  fingerprint=(fingerprint^StateHash())*16777619u;n++;
 }
}
/* Masks remain authoritative for both separate input paths. */
for(mode=0;mode<3;mode++)for(d=0;d<2;d++){Setup(0,0,d,6,300,320);Profile(mode);movement.ovaEdgeMask=d?1:2;before=state;assert(!PM_OpenVampArenaEdgeAssist()&&!memcmp(&state,&before,sizeof(state)));disabled++;}
/* Observe existing zero-horizontal-velocity guard, do not mislabel QL parity. */
for(d=0;d<2;d++){Setup(0,0,d,6,300,0);Profile(0);assert(!PM_OpenVampArenaEdgeAssist());}
/* Full physical Pmove at100Hz commands; no key movement, real convex-brush trace.
 * Initial upward impulse is prescribed state, not a simulated rocket damage event. */
for(mode=0;mode<3;mode++)for(d=0;d<2;d++)for(ms=2;ms<=10;ms+=2){
 Setup(0,0,d,320*ms*.001f-.5f,500,320);Profile(mode);state.origin[2]=100;lipHeight=90;state.velocity[1]=0;
 hit=0;for(t=0;t<40;t++){int wasUsed=state.stats[STAT_EXTFLAGS]&EXTFL_EDGEASSIST_USED;movement.cmd.serverTime=(t+1)*ms;Pmove(&movement);if(!wasUsed && (state.stats[STAT_EXTFLAGS]&EXTFL_EDGEASSIST_USED))hit++;cp[t]=state;}
 final=state;assert(hit==1);assert(final.eventSequence>=1);
 for(t=0;t<20;t++){state=cp[t];for(i=t+1;i<40;i++){movement.cmd.serverTime=(i+1)*ms;Pmove(&movement);}assert(!memcmp(&state,&final,sizeof(state)));}
 printf("PHYSICS descriptor=%d action=%s command_ms=%d final=%.9g,%.9g,%.9g velocity=%.9g,%.9g,%.9g hash=%08x rollback=20\n",mode,d?"duck":"jump",ms,final.origin[0],final.origin[1],final.origin[2],final.velocity[0],final.velocity[1],final.velocity[2],StateHash());
}
printf("COMPONENT cases=%d triggered=%d negative=%d mask=%d fingerprint=%u; legacy sensor input-independent; official physical traces; no claim of complete QL parity\n",n,up,down,disabled,fingerprint);return 0;}
