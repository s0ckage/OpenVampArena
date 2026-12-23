/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../qcommon/ova_taunt_timing.h"

#define INTRO_RUN introRunMs
static int introRunMs;
static int introWeapon;
static sfxHandle_t introBoot[4], introVoice, introSplat, introDrop[4];
static int introNextDrop;
static int introNextStep, introStepInterval, introStepIndex;
#define INTRO_TURN_MS 205
#define INTRO_POSE (INTRO_RUN + 125)
static playerInfo_t introPlayer;
static int introClock, introPrevious, introHit;
static qhandle_t introFilm, introStain;
static int introLastFrame;
static qboolean introGore;
static qhandle_t introMask,introFlare;

static float IntroUnit(float t) {
    return Com_Clamp(0.0f,1.0f,t);
}

static void IntroPrepare(void) {
    char value[64];
    int clip=OVA_TAUNT_COOLDOWN;
    qboolean keel;
    UI_OVAActiveProvider(value,sizeof(value));
    keel=!Q_stricmp(value,"ql") && trap_FS_FOpenFile("ova/ql/models/players/keel/lower.md3",NULL,FS_READ)>0;
    if(keel)
        UI_PlayerInfo_SetModelForStyle(&introPlayer,"ql-keel/default",1,qfalse);
    else
        UI_PlayerInfo_SetModelForStyle(&introPlayer,"gargoyle/default",1,qfalse);
    if(!introPlayer.legsModel || !introPlayer.headModel || !introPlayer.torsoModel) {
        UI_PlayerInfo_SetModelForStyle(&introPlayer,"gargoyle/default",1,qfalse);
        keel=qfalse;
    }
    /* Start interpolation in the actual standing pose. Frame zero on
     * Keel belongs to a death animation. */
    introPlayer.torso.oldFrame=introPlayer.torso.frame=introPlayer.animations[TORSO_STAND].firstFrame;
    introPlayer.legs.oldFrame=introPlayer.legs.frame=introPlayer.animations[LEGS_RUN].firstFrame;
    introWeapon=keel?WP_SHOTGUN:WP_MACHINEGUN;
    /* A full run cycle has two foot contacts. Skip the off-screen lead-in. */
    {
        animation_t *run=&introPlayer.animations[LEGS_RUN];
        int i;
        /* Slow only this scene's Keel stride and contacts, never the taunt. */
        if(keel) {
            run->frameLerp=(run->frameLerp*5+2)/4;
            run->initialLerp=(run->initialLerp*5+2)/4;
        }
        introStepInterval=(int)Com_Clamp(150,320,run->numFrames*run->frameLerp*.5f);
        introStepIndex=0;
        introNextStep=240;
        for(i=0;i<4;i++)
            introBoot[i]=trap_S_RegisterSound(va("sound/player/footsteps/boot%d.wav",i+1),qfalse);
    }
    introVoice=trap_S_RegisterSound(
        keel && trap_FS_FOpenFile("ova/ql/sound/player/keel/taunt.wav",NULL,FS_READ)>0
        ? "ova/ql/sound/player/keel/taunt.wav" : "sound/player/gargoyle/taunt.wav",qfalse);
    if(introPlayer.ovaTauntTorsoModel) {
        const animation_t *a=&introPlayer.animations[TORSO_OVA_OFFENSIVE];
        if(a->frameLerp>0 && a->numFrames>0)
            clip=(int)Com_Clamp(500,OVA_OFFENSIVE_MAX_MSEC,a->frameLerp*a->numFrames);
    }
    /* Use 256 units/s for Keel and 320 for Gargoyle with the same 64-unit
     * player height used in UI_DrawIntroPlayer. Brake only on the last step. */
    {
        float h=uis.glconfig.vidHeight;
        if(h>uis.glconfig.vidWidth*.5625f)h=uis.glconfig.vidWidth*.5625f;
        h*=OVA_INTRO_SCALE;
        introRunMs=(int)(1000.0f*(uis.glconfig.vidWidth*.5f/(.084f*h)+1.22f)*64.0f/(keel?256.0f:320.0f))+80;
    }
    introHit=INTRO_POSE+clip-190;
    trap_Cvar_VariableStringBuffer("cg_gibs",value,sizeof(value));
    introGore=(!value[0] || atoi(value)>0);
    trap_Cvar_VariableStringBuffer("com_blood",value,sizeof(value));
    if(value[0] && !atoi(value)) introGore=qfalse;
    if(introGore) {
        introSplat=trap_S_RegisterSound("sound/openvamparena/title_splat.wav",qfalse);
        introDrop[0]=trap_S_RegisterSound("sound/openvamparena/title_contact1.wav",qfalse);
        introDrop[1]=trap_S_RegisterSound("sound/openvamparena/title_contact2.wav",qfalse);
        introDrop[2]=trap_S_RegisterSound("sound/openvamparena/title_contact3.wav",qfalse);
        introDrop[3]=trap_S_RegisterSound("sound/openvamparena/title_contact4.wav",qfalse);
        introNextDrop=0;
        introMask=trap_R_RegisterShaderNoMip("ova/title/letterMask");
        introStain=trap_R_RegisterShaderNoMip("gfx/openvamparena/impact/stain.tga");
        introLastFrame=-1;
        introFlare=trap_R_RegisterShaderNoMip("gfx/openvamparena/impact/flare.tga");
    }
    introClock=0;
    introPrevious=uis.realtime;
}

static void IntroRunner(void) {
    vec3_t angles;
    float left=INTRO_RUN-introClock;
    float turn=IntroUnit((float)(introClock-INTRO_POSE+INTRO_TURN_MS)/INTRO_TURN_MS);
    float width=(float)uis.glconfig.vidWidth/uis.xscale;
    float screenH=uis.glconfig.vidHeight;
    float pos;
    float travel=left>160?left-80:left>0?left*left/320.0f:0;
    float alpha=IntroUnit(introClock/160.0f);
    float yaw=270-90*turn*turn*(3-2*turn);
    int legs=introClock<INTRO_RUN?LEGS_RUN:LEGS_IDLE;
    if (screenH>uis.glconfig.vidWidth*.5625f) screenH=uis.glconfig.vidWidth*.5625f;
    screenH*=OVA_INTRO_SCALE;
    pos=-0.5f*width-1.22f*.084f*screenH/uis.xscale;
    pos*=travel/(INTRO_RUN-80);
    VectorSet(angles,0,yaw,0);
    UI_PlayerInfo_SetInfo(&introPlayer,legs,TORSO_STAND,angles,angles,introWeapon,qfalse);
    if(legs==LEGS_RUN && introClock>=introNextStep) {
        sfxHandle_t step=introBoot[introStepIndex++ & 3];
        introNextStep+=introStepInterval;
        if(step && OVA_StartupIntroFocused() && trap_Cvar_VariableValue("s_ovaAudioActive"))
            trap_S_StartLocalSound(step,CHAN_BODY);
    }
    introPlayer.legs.yawAngle=introPlayer.torso.yawAngle=yaw;
    introPlayer.legs.yawing=introPlayer.torso.yawing=qfalse;
    if(introClock>=INTRO_POSE) {
        if(introVoice && OVA_StartupIntroFocused() && trap_Cvar_VariableValue("s_ovaAudioActive")) {
            trap_S_StartLocalSound(introVoice,CHAN_VOICE);
            introVoice=0;
        }
        /* The second bound taunt is the first custom gesture. */
        UI_StartTauntPreview(&introPlayer,1);
        introPlayer.ovaTauntStart=uis.realtime-(introClock-INTRO_POSE);
    }
    UI_DrawIntroPlayer(&introPlayer,pos,introClock);
    if(alpha<1) OVA_DrawBlackOverlay(1-alpha);
}

static void IntroStamp(qhandle_t image,float x,float y,float w,float h,float alpha) {
    vec4_t tint={1,1,1,1};
    if(!image || w<=0 || h<=0 || alpha<=0)return;
    if(image==introFilm || image==introStain) {
        tint[0]=.55f; tint[1]=.45f; tint[2]=.48f;
    }
    tint[3]=IntroUnit(alpha);
    trap_R_SetColor(tint);
    trap_R_DrawStretchPic(x-w*.5f,y-h*.5f,w,h,0,0,1,1,image);
}

/* The Cycles deposits share the lighting of the liquid below. Multiply
 * by the original title to preserve counters and slanted glyph edges. */
static void IntroLetters(float cx,float foot,float size,float t) {
    float titleH=size*INTRO_TYPE_SCALE;
    float titleW=titleH*(16.0f/9.0f);
    float cy=foot-INTRO_TYPE_HEIGHT*size;
    if(!introMask || !introStain)return;
    IntroStamp(uis.whiteShader,cx,cy,titleW,titleH,1);
    IntroStamp(introStain,cx,foot-.05473f*size,.55f*size,.275f*size,IntroUnit(t*25));
    IntroStamp(introMask,cx,cy,titleW,titleH,1);
}

/* Cycles renders only the transparent fragment pass. One shared foot
 * position anchors the title, the runner and the invisible contact plane.
 * A frame is registered only once, and only when playback reaches it. */
static void IntroImpact(int ms) {
    float width=uis.glconfig.vidWidth,height=uis.glconfig.vidHeight;
    float size=height<width*.5625f?height:width*.5625f;
    float cx=width*.5f,foot=height*.5f+INTRO_FOOT*size;
    float flash=IntroUnit(1-ms/178.0f);
    static const int contactMs[4]={190,670,1040,1550};
    int frame=(ms*24)/1000;
    if(!introGore || size<1)return;
    if(introLastFrame<0 && introSplat && trap_Cvar_VariableValue("s_ovaAudioActive"))
        trap_S_StartLocalSound(introSplat,CHAN_AUTO);
    if(introNextDrop<4 && ms>=contactMs[introNextDrop]) {
        sfxHandle_t hit=introDrop[introNextDrop++];
        if(hit && trap_Cvar_VariableValue("s_ovaAudioActive"))
            trap_S_StartLocalSound(hit,CHAN_AUTO);
    }
    if(frame>48)frame=48;
    if(frame!=introLastFrame) {
        introFilm=trap_R_RegisterShaderNoMip(va("gfx/openvamparena/impact/f%02d.tga",frame));
        introLastFrame=frame;
    }
    size*=OVA_INTRO_SCALE;
    IntroLetters(cx,foot,size,ms*.001f);
    IntroStamp(introFilm,cx,foot-.05473f*size,.55f*size,.275f*size,1);
    IntroStamp(introFlare,cx,foot-.052f*size,size*.38f,size*.32f,flash);
    IntroStamp(introFlare,cx,foot-.05f*size,size*.50f,size*.04f,flash);
    trap_R_SetColor(NULL);
}
