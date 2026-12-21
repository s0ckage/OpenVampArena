/* Shared map and asset preparation progress bar. Coordinates are framebuffer pixels. */
OVA_LOAD_BAR_SCOPE void OVA_LOAD_BAR_NAME(float x, float y, float w, float h, float progress, qhandle_t shader) {
    const vec4_t track = {.31f, .31f, .325f, 1};
    const vec4_t wine = {.416f, .051f, .133f, 1};
    const float fill = w * Com_Clamp(0, 1, progress);

    trap_R_SetColor(track);
    trap_R_DrawStretchPic(x, y, w, h, 0, 0, 0, 0, shader);
    if (fill > 0) {
        trap_R_SetColor(wine);
        trap_R_DrawStretchPic(x, y, fill, h, 0, 0, 0, 0, shader);
    }
    trap_R_SetColor(NULL);
}

#undef OVA_LOAD_BAR_SCOPE
#undef OVA_LOAD_BAR_NAME
