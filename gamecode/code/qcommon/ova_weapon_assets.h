/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_WEAPON_ASSETS_H
#define OVA_WEAPON_ASSETS_H

enum {
    OVA_WEAPON_MODEL_AUTO,
    OVA_WEAPON_MODEL_CLASSIC,
    OVA_WEAPON_MODEL_NEW,
    OVA_WEAPON_MODEL_QL
};

#define OVA_WEAPON_MODEL_COUNT (WP_PLASMAGUN - WP_GAUNTLET + 1)
extern const char *const ovaWeaponModelCvars[OVA_WEAPON_MODEL_COUNT];
qboolean OVA_WeaponQLActive(void);
qhandle_t OVA_ResolveWeaponModel(const gitem_t *item, char path[MAX_QPATH], int choice);
void OVA_NewWeaponPath(const gitem_t *item, char path[MAX_QPATH]);

#ifdef OVA_WEAPON_ASSETS_DEFINE
/* The archive adds these eight models. Expansion weapons keep stock models. */
const char *const ovaWeaponModelCvars[OVA_WEAPON_MODEL_COUNT] = {
    "cg_weaponModel_g", "cg_weaponModel_mg", "cg_weaponModel_sg", "cg_weaponModel_gl",
    "cg_weaponModel_rl", "cg_weaponModel_lg", "cg_weaponModel_rg", "cg_weaponModel_pg"
};

qboolean OVA_WeaponQLActive(void) {
    char mode[16];
    trap_Cvar_VariableStringBuffer("ova_assetMode", mode, sizeof(mode));
    if (Q_stricmp(mode, "ql")) return qfalse;
    trap_Cvar_VariableStringBuffer("cl_qlPreparation", mode, sizeof(mode));
    return !Q_stricmp(mode, "ready");
}

void OVA_NewWeaponPath(const gitem_t *item, char path[MAX_QPATH]) {
    const char *stock = item->world_model[0];
    const char *name = strrchr(stock, '/');
    Com_sprintf(path, MAX_QPATH, "models/ova/weapons/%s", name ? name + 1 : stock);
}

#endif
#endif
