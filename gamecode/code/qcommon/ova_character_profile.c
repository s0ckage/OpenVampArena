#include "q_shared.h"
#include "ova_rx097_character_profile.h"
#include "../q3_ui/ova_player_roster.h"

const char *const ovaOAPlayers[OVA_OA_PLAYER_COUNT] = {
    "sarge", "smarine", "angelyss", "arachna", "assassin", "ayumi", "beret",
    "gargoyle", "kyonshi", "liz", "major", "merman", "neko", "penguin",
    "sergei", "skelebot", "tony"
};

qboolean OVA097_QLProfile(const char *mode) {
    return !Q_stricmp(mode, "ql");
}

qboolean OVA_CharacterPart(const char *name) {
    if (!*name) return qfalse;
    for (; *name; ++name) {
        if (!Q_isalpha(*name) && !(*name >= '0' && *name <= '9') &&
            *name != '-' && *name != '_') return qfalse;
    }
    return qtrue;
}

qboolean OVA_ExplicitQLCharacter(const char *model) {
    return !Q_stricmpn(model, "ql-", 3);
}

const char *OVA_CharacterStem(const char *model) {
    return OVA_ExplicitQLCharacter(model) ? model + 3 : model;
}

const char *OVA_CharacterRoot(const char *model) {
    return OVA_ExplicitQLCharacter(model) ? "ova/ql/models/players/" : "models/players/";
}

static qboolean OVA_KnownQLCharacter(const char *name) {
    int i;
    for (i = 0; i < sizeof(ovaPlayerRoster) / sizeof(ovaPlayerRoster[0]); ++i)
        if (!Q_stricmp(name, ovaPlayerRoster[i])) return qtrue;
    return qfalse;
}

static qboolean OVA_QLCharacterSelection(const char *model) {
    int i;
    const char *name = OVA_CharacterStem(model);
    if (name != model) return qtrue;
    if (!OVA_KnownQLCharacter(name)) return qfalse;
    /* Old configs and replays have unqualified QL-only names. Shared names
     * resolve to the standalone character unless explicitly qualified. */
    for (i = 0; i < sizeof(ovaOAPlayers) / sizeof(ovaOAPlayers[0]); ++i)
        if (!Q_stricmp(name, ovaOAPlayers[i])) return qfalse;
    return qtrue;
}

const char *OVA_CharacterOAFallback(const char *model) {
    const char *name = OVA_CharacterStem(model);
    int i;
    for (i = 0; i < sizeof(ovaOAPlayers) / sizeof(ovaOAPlayers[0]); ++i)
        if (!Q_stricmp(name, ovaOAPlayers[i])) return ovaOAPlayers[i];
    if (!Q_stricmp(name, "keel") || !Q_stricmp(name, "tankjr")) return "smarine";
    return "sarge";
}

void OVA_ResolveCharacterPart(char *model, char *skin, qboolean ql) {
    const char *name = OVA_CharacterStem(model);
    if (!OVA_CharacterPart(model + (model[0] == '*')) || !OVA_CharacterPart(skin)) {
        Q_strncpyz(model, "sarge", MAX_QPATH);
        Q_strncpyz(skin, "default", MAX_QPATH);
    } else if (OVA_QLCharacterSelection(model)) {
        if (!ql) {
            Q_strncpyz(model, OVA_CharacterOAFallback(model), MAX_QPATH);
            Q_strncpyz(skin, "default", MAX_QPATH);
        } else if (name == model) {
            char qualified[MAX_QPATH];
            Com_sprintf(qualified, sizeof(qualified), "ql-%s", model);
            Q_strncpyz(model, qualified, MAX_QPATH);
        }
    }
}

void OVA097_ResolveCharacterProfile(char *body, char *skin, char *head, char *headSkin, qboolean ql) {
    OVA_ResolveCharacterPart(body, skin, ql);
    if (!head[0]) {
        Q_strncpyz(head, body, MAX_QPATH);
        Q_strncpyz(headSkin, skin, MAX_QPATH);
    } else {
        OVA_ResolveCharacterPart(head, headSkin, ql);
    }
}
