#ifndef OVA_TITLE_AUDIO_H
#define OVA_TITLE_AUDIO_H

#define OVA_INTRO_CUE "sound/openvamparena/intro_shotgun.wav"
#define OVA_INTRO_MUSIC "sound/openvamparena/MainMenuIntro.ogg"
/* The recording already has a gentle lead-in. Only soften the onset. */
#define OVA_INTRO_FADE_SECONDS 0.8f

static inline float OVA_IntroFadeGain( int frame, int frames ) {
    const float t = (float)frame / frames;
    return t * t * (3.0f - 2.0f * t);
}

#endif
