/* Only the heaviest local rocket muzzle coating. Preserve the lighter
 * stages, other weapons and the material lighting under the deposit. */
static void R_AdjustRocketSpray(refEntity_t *entity) {
    const char *modelName;
    if (entity->reType != RT_MODEL || !entity->customShader || !entity->hModel ||
        entity->shader.rgba[0] != 72 || entity->shader.rgba[1] != 6 || entity->shader.rgba[2] != 10)
        return;
    if (Q_stricmpn(R_GetShaderByHandle(entity->customShader)->name,
                   "gore/muzzle2_", sizeof("gore/muzzle2_") - 1))
        return;
    modelName = R_GetModelByHandle(entity->hModel)->name;
    if (!Q_stricmpn(modelName, "ova/ql/models/weapons2/rocketl/rocketl", sizeof("ova/ql/models/weapons2/rocketl/rocketl") - 1))
        entity->shader.rgba[3] = (byte)((entity->shader.rgba[3] * 3 + 2) / 4);
}
