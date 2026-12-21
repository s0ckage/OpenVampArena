/* One CPU-side tonal rule shared by the three renderers. The binary region mask,
 * original entity RGB, MD3 geometry and existing single draw stay unchanged. */
#ifndef OVA_PLAYER_TONE_H
#define OVA_PLAYER_TONE_H
static void OVA_PlayerToneContrast(const unsigned char *rgba,int bright,float *out) {
    float base[3],hi,lo;int i;
    for(i=0;i<3;i++)base[i]=rgba[i]/255.0f;
    hi=base[0];lo=base[0];
    for(i=1;i<3;i++){if(base[i]>hi)hi=base[i];if(base[i]<lo)lo=base[i];}
    if(bright) {
        /* Preserve the exact chosen main surface. Near white, a darker
         * same-hue contrast is the only available visible bounded interval. */
        for(i=0;i<3;i++)out[i]=lo>.85f?base[i]*.72f:base[i]*.55f+.45f;
    }else {
        /* Near black, retain its exact main surface and lift only contrast,
         * retaining channel ratios/hue whenever the input has a hue. */
        for(i=0;i<3;i++)out[i]=hi<.12f?(hi>0?base[i]*(.24f/hi):.14f):base[i]*.35f;
    }
    out[3]=1.0f;
}
#endif
