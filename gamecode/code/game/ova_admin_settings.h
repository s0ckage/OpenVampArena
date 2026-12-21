#ifndef OVA_ADMIN_SETTINGS_H
#define OVA_ADMIN_SETTINGS_H

#include "../../../code/qcommon/ova_download_flags.h"
#include "../../../code/qcommon/ova_replay.h"

typedef enum {
    ADMIN_SETTING_WEAPON, ADMIN_SETTING_SERVER, ADMIN_SETTING_RULE
} ovaAdminSettingGroup_t;

enum { OVA_ADMIN_SETTING_DOWNLOAD_FLAGS = 19, OVA_ADMIN_SETTING_PREROUND = 26 };

typedef struct {
    const char *name;
    const char *label;
    int min;
    int max;
    ovaAdminSettingGroup_t group;
    qboolean latched;
    qboolean locked;
} ovaAdminSetting_t;

/* Numeric bounds for the panel. The server owns all actual CVAR values. */
static const ovaAdminSetting_t ovaAdminSettings[] = {
    { "g_mgDamage", "Machinegun damage", 0, 200, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "g_lgDamage", "Lightning damage", 0, 200, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "g_railgunDamage", "Railgun damage", 0, 300, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "g_gauntDamage", "Gauntlet damage", 0, 300, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "g_knockback", "Global knockback", 0, 2000, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "g_lgKnockback", "Enable Lightning knockback", 0, 1, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "g_fastSwitch", "Fast weapon switch", 0, 1, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "g_fastWeapons", "Fast weapon refire", 0, 1, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "elimination_machinegun", "Machinegun ammo", 0, 999, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "elimination_shotgun", "Shotgun ammo", 0, 999, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "elimination_grenade", "Grenade ammo", 0, 999, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "elimination_rocket", "Rocket ammo", 0, 999, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "elimination_railgun", "Rail ammo", 0, 999, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "elimination_lightning", "Lightning ammo", 0, 999, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "elimination_plasmagun", "Plasma ammo", 0, 999, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "elimination_roundweapons", "Round weapon count", 0, 8, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "sv_fps", "Server tick rate", 0, 0, ADMIN_SETTING_SERVER, qfalse, qtrue },
    { "sv_maxclients", "Client slots", 1, MAX_CLIENTS, ADMIN_SETTING_SERVER, qtrue, qfalse },
    { "sv_pure", "Pure validation", 1, 1, ADMIN_SETTING_SERVER, qtrue, qtrue },
    { "sv_allowDownload", "Download policy", 0,
      DLF_ENABLE | DLF_NO_REDIRECT | DLF_NO_UDP | DLF_NO_DISCONNECT, ADMIN_SETTING_SERVER, qfalse, qfalse },
    { "sv_dlRate", "UDP download rate", 0, 500, ADMIN_SETTING_SERVER, qfalse, qfalse },
    { "bot_minplayers", "Minimum players", 0, MAX_CLIENTS, ADMIN_SETTING_SERVER, qfalse, qfalse },
    { "g_adminSlapForce", "Slap force", 0, 600, ADMIN_SETTING_SERVER, qfalse, qfalse },
    { "g_allowVote", "Allow voting", 0, 1, ADMIN_SETTING_RULE, qfalse, qfalse },
    { "g_doWarmup", "Enable warmup", 0, 1, ADMIN_SETTING_RULE, qfalse, qfalse },
    { "g_warmup", "Warmup seconds", 0, 120, ADMIN_SETTING_RULE, qfalse, qfalse },
    { "elimination_activewarmup", "Pre-round seconds", 4, 10, ADMIN_SETTING_RULE, qfalse, qfalse },
    { "timelimit", "Time limit", 0, 180, ADMIN_SETTING_RULE, qfalse, qfalse },
    { "fraglimit", "Frag limit", 0, 200, ADMIN_SETTING_RULE, qfalse, qfalse },
    { "capturelimit", "Capture limit", 0, 100, ADMIN_SETTING_RULE, qfalse, qfalse },
    { "g_maxTeamSize", "Team size", 1, 8, ADMIN_SETTING_RULE, qfalse, qfalse },
    { "g_friendlyFire", "Friendly fire", 0, 1, ADMIN_SETTING_RULE, qfalse, qfalse },
    { "g_preroundShooting", "Pre-round weapons", 0, 1, ADMIN_SETTING_RULE, qfalse, qfalse },
    { "g_ovaBalanceEnable", "Auto balance", 0, 1, ADMIN_SETTING_RULE, qfalse, qfalse },
    { "g_teamBalance", "Auto even teams", 0, 1, ADMIN_SETTING_RULE, qfalse, qfalse },
    { "g_teleMissiles", "Shoot through teleporters", 0, 1, ADMIN_SETTING_RULE, qfalse, qfalse },
    { "g_pushGrenades", "Jumppad grenades", 0, 1, ADMIN_SETTING_RULE, qfalse, qfalse },
    /* Append entries so clients and servers preserve the established indices. */
    { "g_mgTeamDamage", "Team machinegun damage", 0, 200, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "g_rocketSpeed", "Rocket speed", 100, 4000, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "elimination_bfg", "BFG ammo", 0, 999, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "elimination_chain", "Chaingun ammo", 0, 999, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "elimination_mine", "Proximity mine ammo", 0, 999, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "elimination_nail", "Nailgun ammo", 0, 999, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "elimination_grapple", "Grapple availability", 0, 1, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "g_spSkill", "Bot skill", 1, 5, ADMIN_SETTING_SERVER, qfalse, qfalse },
    { "g_lgKnockbackPercent", "Lightning knockback (%)", 0, 200, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "g_rocketKnockbackPercent", "Rocket knockback (%)", 0, 200, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "g_grenadeKnockbackPercent", "Grenade knockback (%)", 0, 200, ADMIN_SETTING_WEAPON, qfalse, qfalse },
    { "sv_replay", "Record match replays", 0, 1, ADMIN_SETTING_SERVER, qtrue, qfalse },
    { "sv_replayMaxMiB", "Replay file limit (MiB)", 1, OVA_REPLAY_MAX_MIB, ADMIN_SETTING_SERVER, qtrue, qfalse },
    { "sv_replayTotalMiB", "Replay profile limit (MiB)", 0, OVA_REPLAY_TOTAL_MAX_MIB, ADMIN_SETTING_SERVER, qtrue, qfalse },
};

#define OVA_ADMIN_SETTING_COUNT (sizeof(ovaAdminSettings) / sizeof(ovaAdminSettings[0]))
#define OVA_ADMIN_SETTING_VALUE_BYTES 32

/* This value is displayed and later echoed as a single command argument. */
static qboolean OVA_AdminSettingValueToken(const char *value) {
    const char *scan = value;
    qboolean digits = qfalse, point = qfalse;
    if (*scan == '-') ++scan;
    for (; *scan; ++scan) {
        if (*scan >= '0' && *scan <= '9') digits = qtrue;
        else if (*scan == '.' && !point) point = qtrue;
        else return qfalse;
    }
    return digits && scan - value < OVA_ADMIN_SETTING_VALUE_BYTES;
}
/* Use integer thousandths for range checks and canonical writes. The
 * existing pre-round CVAR normalizer uses the same millisecond resolution. */
static qboolean OVA_AdminParseProposedValue(unsigned int index, const char *text, unsigned int *scaled) {
    const ovaAdminSetting_t *setting = &ovaAdminSettings[index];
    const char *scan = text;
    unsigned int whole = 0, fraction = 0, places = 0;

    if (*scan < '0' || *scan > '9' || strlen(text) >= OVA_ADMIN_SETTING_VALUE_BYTES)
        return qfalse;
    do {
        whole = whole * 10 + *scan++ - '0';
        if (whole > (unsigned int)setting->max) return qfalse;
    } while (*scan >= '0' && *scan <= '9');
    if (*scan == '.' && index == OVA_ADMIN_SETTING_PREROUND) {
        ++scan;
        if (*scan < '0' || *scan > '9') return qfalse;
        do {
            if (++places > 3) return qfalse;
            fraction = fraction * 10 + *scan++ - '0';
        } while (*scan >= '0' && *scan <= '9');
        while (places++ < 3) fraction *= 10;
    }
    if (*scan || whole < (unsigned int)setting->min ||
        (whole == (unsigned int)setting->max && fraction))
        return qfalse;
    *scaled = whole * 1000 + fraction;
    return qtrue;
}
#endif
