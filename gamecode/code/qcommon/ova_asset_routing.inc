/* SPDX-License-Identifier: GPL-2.0-or-later */
#define OVA_WEAPON_ASSETS_DEFINE
#include "ova_weapon_assets.h"
#undef OVA_WEAPON_ASSETS_DEFINE

/* Both UI and cgame resolve the same per-weapon preference. */
qhandle_t OVA_ResolveWeaponModel(const gitem_t *item, char path[MAX_QPATH], int choice) {
    const char *stock = item->world_model[0];
    qhandle_t model = 0;
    char debug[16];
    const char *source = "classic";

    const qboolean customModel = item->giTag >= WP_GAUNTLET && item->giTag <= WP_PLASMAGUN;
    if (customModel && choice < 0) {
        char value[16];
        trap_Cvar_VariableStringBuffer(ovaWeaponModelCvars[item->giTag - WP_GAUNTLET], value, sizeof(value));
        choice = atoi(value);
        if (choice < OVA_WEAPON_MODEL_AUTO || choice > OVA_WEAPON_MODEL_QL) choice = OVA_WEAPON_MODEL_AUTO;
    }
    if (customModel || item->giTag == WP_BFG || item->giTag == WP_GRAPPLING_HOOK) {
        if ((choice == OVA_WEAPON_MODEL_AUTO || choice == OVA_WEAPON_MODEL_QL) &&
            OVA_WeaponQLActive()) {
            Com_sprintf(path, MAX_QPATH, "ova/ql/%s", stock);
            if (trap_FS_FOpenFile(path, NULL, FS_READ) > 0) {
                model = trap_R_RegisterModel(path);
                if (model) source = "ql";
            }
        }
        if (!model && customModel && choice != OVA_WEAPON_MODEL_CLASSIC) {
            OVA_NewWeaponPath(item, path);
            if (trap_FS_FOpenFile(path, NULL, FS_READ) > 0) {
                model = trap_R_RegisterModel(path);
                if (model) source = "ova";
            }
        }
    }
    if (!model && (choice == OVA_WEAPON_MODEL_CLASSIC || !OVA_WeaponQLActive())) {
        const char *oaMaterialModel = NULL;
        switch (item->giTag) {
        case WP_PLASMAGUN: oaMaterialModel = "models/ova/oa/plasma/plasma.md3"; break;
        case WP_RAILGUN: oaMaterialModel = "models/ova/oa/railgun/railgun.md3"; break;
        case WP_ROCKET_LAUNCHER: oaMaterialModel = "models/ova/oa/rocketl/rocketl.md3"; break;
        case WP_GRENADE_LAUNCHER: oaMaterialModel = "models/ova/oa/grenadel/grenadel.md3"; break;
        case WP_SHOTGUN: oaMaterialModel = "models/ova/oa/shotgun/shotgun.md3"; break;
        case WP_LIGHTNING: oaMaterialModel = "models/ova/oa/lightning/lightning.md3"; break;
        case WP_MACHINEGUN: oaMaterialModel = "models/ova/oa/machinegun/machinegun.md3"; break;
        case WP_GAUNTLET: oaMaterialModel = "models/ova/oa/gauntlet/gauntlet.md3"; break;
        case WP_BFG: oaMaterialModel = "models/ova/oa/bfg/bfg.md3"; break;
        case WP_GRAPPLING_HOOK: oaMaterialModel = "models/ova/oa/grapple/grapple.md3"; break;
        case WP_NAILGUN: oaMaterialModel = "models/ova/oa/nailgun/nailgun.md3"; break;
        case WP_PROX_LAUNCHER: oaMaterialModel = "models/ova/oa/proxmine/proxmine.md3"; break;
        case WP_CHAINGUN: oaMaterialModel = "models/ova/oa/vulcan/vulcan.md3"; break;
        }
        if (oaMaterialModel && trap_FS_FOpenFile(oaMaterialModel, NULL, FS_READ) > 0) {
            Q_strncpyz(path, oaMaterialModel, MAX_QPATH);
            model = trap_R_RegisterModel(path);
            if (model) source = "oa-material";
        }
    }
    if (!model) {
        Q_strncpyz(path, stock, MAX_QPATH);
        model = trap_R_RegisterModel(path);
    }
    trap_Cvar_VariableStringBuffer("developer", debug, sizeof(debug));
    if (atoi(debug)) {
        Com_Printf("OVA ASSET weapon/%i provider=%s path=%s source=%s\n",
            item->giTag, !Q_stricmp(source, "ql") ? "ql" : "oa", path, source);
    }
    return model;
}

static qhandle_t OVA_RegisterWeaponModel(const gitem_t *item, char path[MAX_QPATH]) {
    return OVA_ResolveWeaponModel(item,path,-1);
}
