/* Public version label only. Technical identity stays in OVA_BUILD.json,
 * engine diagnostics and the packaged BUILD_INFO.txt. */
static void OVA_FinalBuildLabel(void) {
    const char *version=RATMOD_VERSION;
    float right=(uis.glconfig.vidWidth*.98f-uis.bias)/uis.xscale;
    vec4_t ink={.78f,.78f,.78f,1};
    {float width=UI_OVASizedLabelWidth(version,9);UI_OVADrawSizedLabel(right-width,465,version,width,9,ink);}
}
