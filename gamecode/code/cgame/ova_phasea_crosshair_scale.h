/* Canonical free OVA crosshair ink normalization. No image/CVar I/O at draw.
 * Alpha>=32 bounds retain deliberate faint rings, exclude negligible fringe.
 * Keep existing Dot65/Square66 footprint:1/8 of requested size. Source artwork
 * and saved global/per-weapon sizes stay untouched. Missing shaders use the
 * resolved fallback ID before calling this function. Shared UI/CGAME helper. */
#ifndef OVA_PHASEA_CROSSHAIR_SCALE_H
#define OVA_PHASEA_CROSSHAIR_SCALE_H
static float OVA_CrosshairDrawScale(int selection) {
    static const float scale[66]={
        1.882352941f,0.333333333f,0.333333333f,0.307692308f,0.307692308f,0.307692308f,
        0.438356164f,0.126984127f,0.125984252f,0.125984252f,0.228571429f,0.228571429f,
        0.125984252f,0.149532710f,0.253968254f,0.126984127f,0.126482213f,0.421052632f,
        0.347826087f,0.250000000f,0.134453782f,0.140350877f,0.173913043f,0.150234742f,
        0.134453782f,0.131147541f,0.210526316f,0.210526316f,0.210526316f,0.181818182f,
        0.133333333f,0.307692308f,0.333333333f,0.333333333f,0.307692308f,0.307692308f,
        0.290909091f,0.285714286f,0.666666667f,1.000000000f,1.000000000f,1.000000000f,
        1.000000000f,1.000000000f,1.000000000f,1.000000000f,1.000000000f,1.000000000f,
        1.000000000f,1.000000000f,1.000000000f,1.000000000f,1.000000000f,1.000000000f,
        1.000000000f,1.000000000f,1.000000000f,1.000000000f,1.000000000f,1.000000000f,
        1.000000000f,1.000000000f,1.000000000f,1.000000000f,1.000000000f,1.000000000f
    };
    if(selection<1)selection=1;
    return scale[(selection-1)%66];
}
#endif
