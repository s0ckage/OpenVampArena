/* UI and CGAME share the original button mask. Each VM owns its shader handle. */
OVA_BUTTON_PLATE_SCOPE void OVA_BUTTON_PLATE(float x, float y, float w, float h,
                                            const float *color) {
    static qhandle_t selectionShader;
    const vec4_t gloss = {1, 1, 1, .17f};
    const vec4_t shade = {0, 0, 0, .38f};
    const float edge = w * .05f + 1;
    const float left = x + edge;
    const float top = y;
    const float bottom = y + h;
    const float stroke = w - 2 * edge;

    if (!selectionShader)
        selectionShader = trap_R_RegisterShaderNoMip("gfx/openvamparena/ui/final/selection");
    OVA_BUTTON_ADJUST(&x, &y, &w, &h);
    trap_R_SetColor(color);
    trap_R_DrawStretchPic(x, y, w, h, 0, 0, 1, 1, selectionShader);
    trap_R_SetColor(NULL);
    OVA_BUTTON_FILL(left, top + 1, stroke, 1, gloss);
    OVA_BUTTON_FILL(left, bottom - 2, stroke, 1, shade);
}

#undef OVA_BUTTON_PLATE_SCOPE
#undef OVA_BUTTON_PLATE
#undef OVA_BUTTON_ADJUST
#undef OVA_BUTTON_FILL
