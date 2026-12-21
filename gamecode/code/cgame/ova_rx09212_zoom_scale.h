/* Optional multiplier on the existing zoom result. Default 1 preserves the
 * previous formula exactly; unzoomed mouse input is never scaled here. */
static float OVA_ZoomScale(float legacy,int zoomed,float scale) {
    if(!zoomed)return legacy;
    if(!(scale>=0.001f && scale<=100.0f))scale=1.0f;
    return legacy*scale;
}
