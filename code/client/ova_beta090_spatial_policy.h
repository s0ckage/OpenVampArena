/* OpenVampArena, GPL-2.0-or-later. Cosmetic acoustic policy, no gameplay state. */
#ifndef OVA_SPATIAL_POLICY_H
#define OVA_SPATIAL_POLICY_H
#include <math.h>
typedef struct { float gain, hf; } ovaAcousticTarget;
typedef struct {
    int valid,time,entity,scene,teleport;
    float origin[3],velocity[3];
} ovaDopplerListener;
static void OVA_DopplerListenerVelocity(ovaDopplerListener *state,int now,
    int entity,int scene,int teleport,int active,const float origin[3],const float simulatedVelocity[3],float out[3]) {
    unsigned elapsed=(unsigned)now-(unsigned)state->time;
    float velocity[3]={0,0,0},speed2=0,delta2=0;
    int i,reset=!active || !state->valid || entity!=state->entity ||
        scene!=state->scene || teleport!=state->teleport || elapsed>250;
    /* The sound listener follows a rendered eye, but its velocity is physical.
     * Bob, step smoothing, recoil and camera rotation are not translation.
     * Repeated calls at the same time do not advance the simulation sample. */
    if(!reset && elapsed==0) {
        for(i=0;i<3;i++)out[i]=state->velocity[i];
        return;
    }
    if(!reset)for(i=0;i<3;i++) {
        float delta=origin[i]-state->origin[i];
        velocity[i]=simulatedVelocity[i];
        speed2+=velocity[i]*velocity[i];delta2+=delta*delta;
    }
    /* A camera cut without a teleport bit must not become a supersonic sound.
     * Reject that sample rather than altering any player/source velocity. */
    if(delta2>256.0f*256.0f || speed2>8192.0f*8192.0f ||
        !(speed2>=0 && speed2<=8192.0f*8192.0f))reset=1;
    for(i=0;i<3;i++) {
        state->origin[i]=origin[i];
        state->velocity[i]=out[i]=reset?0:velocity[i];
    }
    state->valid=active;state->time=now;state->entity=entity;
    state->scene=scene;state->teleport=teleport;
}
static float OVA_AcousticClamp(float x,float lo,float hi) {
    return x<lo?lo:x>hi?hi:x;
}
static ovaAcousticTarget OVA_AcousticTarget(int sourceWater,int listenerWater,float obstruction) {
    ovaAcousticTarget out={1.0f,1.0f};
    float blocked=OVA_AcousticClamp(obstruction,0,1);
    /* Owner hearing feedback: a submerged listener needs much stronger
     * damping. Keep dry listeners/ordinary rooms and smoothing unchanged.
     * Cross-surface sound reaching a submerged ear is slightly more muffled. */
    if(listenerWater) {
        if(sourceWater){out.gain=.50f;out.hf=.055f;}
        else {out.gain=.42f;out.hf=.035f;}
    } else if(sourceWater) {out.gain=.75f;out.hf=.12f;}
    out.gain*=1.0f-.22f*blocked;
    out.hf*=1.0f-.62f*blocked;
    return out;
}
static float OVA_AcousticApproach(float current,float target,float elapsedMs) {
    /* Time based, not number of render frames. 180 ms smoothing time constant. */
    float alpha=1.0f-expf(-OVA_AcousticClamp(elapsedMs,0,1000)/180.0f);
    return current+(target-current)*alpha;
}
static void OVA_AcousticRoomDetail(const float distances[6],float *decay,float *gain,float *early,float *late) {
    float widthX=distances[0]+distances[1],widthY=distances[2]+distances[3];
    float narrow=widthX<widthY?widthX:widthY,wide=widthX>widthY?widthX:widthY;
    float height=distances[4]+distances[5];
    /* Short corridor reflections stay distinct from late hall reverberation. */
    /* +Z is probe4: a courtyard with nearby walls still has open sky.
     * A single nearby wall is not a corridor; require the opposing pair. */
    if(distances[4]>=1000 || (widthX>=1800 && widthY>=1800)) {
        *decay=.22f;*gain=0;*early=0;*late=0;
        if (narrow<560 && distances[4]>=1000) {
            *gain=.12f*(1.0f-narrow/560.0f);
            *early=.62f;
        }
    } else {
        const float corridor=OVA_AcousticClamp((400-narrow)/230,0,1) *
            OVA_AcousticClamp((wide-narrow)/400,0,1) *
            OVA_AcousticClamp((460-height)/230,0,1);
        const float hall=OVA_AcousticClamp((narrow-440)/600,0,1) *
            OVA_AcousticClamp((height-220)/400,0,1);
        const float openSide=OVA_AcousticClamp((wide-1100)/750,0,1);
        const float enclosedHall=hall*(1-.7f*openSide);
        *decay=.29f+.12f*corridor+.67f*enclosedHall;
        *gain=(.18f+.075f*corridor+.075f*enclosedHall)*(1-.35f*openSide);
        *early=.65f+.42f*corridor-.18f*enclosedHall;
        *late=.19f+.05f*corridor+.44f*enclosedHall;
    }
}
#endif
