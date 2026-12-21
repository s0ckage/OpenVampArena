/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Prepared companions use the resolved stock torso path as their namespace.
 * Read the small manifest and MD3 headers only during model registration. */
static int CG_TauntFallback(const entityState_t *state) {
    return (state->torsoAnim & ANIM_TOGGLEBIT) |
        (state->weapon == WP_GAUNTLET ? TORSO_STAND2 : TORSO_STAND);
}

#include "../qcommon/ova_taunt_model.h"

static void CG_RegisterTauntModel(clientInfo_t *ci, const char *stockPath) {
    ci->ovaTauntTorsoModel = OVA_RegisterTauntModel(stockPath, ci->torsoModel,
        ci->animations, &ci->ovaTauntGauntletOffset, &ci->ovaTauntLowerModel);
    {
        ci->ovaIntegratedTauntModel=trap_OVA_IntegratedTauntTag(NULL,ci->legsModel,0,0,1.0f,0,0);
    }
    if (ci->ovaTauntTorsoModel && cg_debugAnim.integer)
        CG_Printf("Taunt clips registered for %s\n", stockPath);
}
