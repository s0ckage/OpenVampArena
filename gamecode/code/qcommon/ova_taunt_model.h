/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_TAUNT_MODEL_H
#define OVA_TAUNT_MODEL_H
#include "qfiles.h"

#ifndef OVA_TAUNT_LERP_TAG
#define OVA_TAUNT_LERP_TAG trap_R_LerpTag
#endif

/* Companions are validated once on character registration. Stock, UI and
 * match presentations resolve the same authoring manifest and frame ranges. */
static int OVA_TauntReadNumber(char **cursor, int limit) {
    const char *token = COM_Parse(cursor);
    int number = 0;

    if (!*token) return -1;
    for (; *token; ++token) {
        if (*token < '0' || *token > '9') return -1;
        number = number * 10 + *token - '0';
        if (number > limit) return -1;
    }
    return number;
}

static int OVA_TauntMd3Frames(const char *path) {
    md3Header_t header;
    fileHandle_t file = 0;
    int length = trap_FS_FOpenFile(path, &file, FS_READ);
    int frames;

    if (!file) return length < 0 ? 0 : -1;
    if (length < sizeof(header)) {
        trap_FS_FCloseFile(file);
        return -1;
    }
    trap_FS_Read(&header, sizeof(header), file);
    trap_FS_FCloseFile(file);
    frames = LittleLong(header.numFrames);
    if (LittleLong(header.ident) != MD3_IDENT || LittleLong(header.version) != MD3_VERSION ||
        LittleLong(header.ofsEnd) != length || frames < 1 || frames > MD3_MAX_FRAMES)
        return -1;
    return frames;
}

/* Stock and optional LODs share frame indices with the primary clip. */
static qhandle_t OVA_RegisterTauntCompanion(const char *stem, int expected) {
    char path[MAX_QPATH];
    int i;

    for (i = 1; i < MD3_MAX_LODS; ++i) {
        int frames;
        Com_sprintf(path, sizeof(path), "%s_%d.md3", stem, i);
        frames = OVA_TauntMd3Frames(path);
        if (frames && frames != expected) return 0;
    }
    Com_sprintf(path, sizeof(path), "%s.md3", stem);
    if (OVA_TauntMd3Frames(path) != expected) return 0;
    return trap_R_RegisterModel(path);
}

static qhandle_t OVA_RegisterTauntModel(const char *stockPath, qhandle_t stockModel,
    animation_t *animations, int *gauntletOffset, qhandle_t *lowerModel) {
    const int compactClipCount = 3;
    static const char *names[OVA_TAUNT_COUNT] = { "offensive", "defensive", "dance", "mockery" };
    char stem[MAX_QPATH], companion[MAX_QPATH], path[MAX_QPATH], manifest[256], *cursor = manifest;
    animation_t clips[OVA_TAUNT_COUNT];
    int length, expected, upperFrames, i, clipCount;
    const char *version;
    qboolean localQL = qfalse, gauntlet, fullBody;
    fileHandle_t file = 0;
    qhandle_t model;
    orientation_t tag;

    *gauntletOffset = 0;
    *lowerModel = 0;
    length = strlen(stockPath) - 4;
    if (length <= 0 || length + sizeof("_taunt_2.md3") > sizeof(path)) return 0;
    Q_strncpyz(stem, stockPath, length + 1);
    if (!Q_stricmpn(stockPath, "ova/ql/models/players/", 22)) {
        const char *relative = stockPath + 22;
        const char *suffix = strchr(relative, '/');
        if (!suffix || suffix == relative || strcmp(suffix, "/upper.md3")) return 0;
        Com_sprintf(stem, sizeof(stem), "ova/ql/taunts/%.*s/upper", (int)(suffix - relative), relative);
        localQL = qtrue;
    }
    Com_sprintf(path, sizeof(path), "%s_taunt.cfg", stem);
    length = trap_FS_FOpenFile(path, &file, FS_READ);
    if (!file) return 0;
    if (length <= 0 || length >= sizeof(manifest)) {
        trap_FS_FCloseFile(file);
        return 0;
    }
    trap_FS_Read(manifest, length, file);
    trap_FS_FCloseFile(file);
    for (i = 0; i < length; ++i) if (!manifest[i]) return 0;
    manifest[length] = 0;

    version = COM_Parse(&cursor);
    fullBody = !strcmp(version, "OVA_TAUNT_6") || !strcmp(version, "OVA_TAUNT_7");
    gauntlet = !strcmp(version, "OVA_TAUNT_3") || !strcmp(version, "OVA_TAUNT_5") || !strcmp(version, "OVA_TAUNT_7");
    clipCount = (!strcmp(version, "OVA_TAUNT_4") || !strcmp(version, "OVA_TAUNT_5")) ?
        compactClipCount : OVA_TAUNT_COUNT;
    if (fullBody || gauntlet || clipCount == compactClipCount || !strcmp(version, "OVA_TAUNT_2")) {
        expected = 0;
    } else if (!localQL && !strcmp(version, "OVA_TAUNT_1")) {
        expected = OVA_TauntMd3Frames(stockPath);
        if (expected <= 0) return 0;
    } else {
        return 0;
    }
    memset(clips, 0, sizeof(clips));
    for (i = 0; i < clipCount; ++i) {
        int first, count, msec;
        int maxDuration = 3000;
        if (i == 0) maxDuration = OVA_OFFENSIVE_MAX_MSEC;
        else if (fullBody && i == TORSO_OVA_DANCE - TORSO_OVA_OFFENSIVE)
            maxDuration = OVA_TAUNT_DANCE_DURATION;
        if (strcmp(COM_Parse(&cursor), names[i])) return 0;
        first = OVA_TauntReadNumber(&cursor, MD3_MAX_FRAMES - 1);
        count = OVA_TauntReadNumber(&cursor, MD3_MAX_FRAMES);
        msec = OVA_TauntReadNumber(&cursor, 200);
        if (first != expected || count < 2 || msec < 8 ||
            count > MD3_MAX_FRAMES - first || count * msec > maxDuration) return 0;
        clips[i].firstFrame = first;
        clips[i].numFrames = count;
        clips[i].frameLerp = clips[i].initialLerp = msec;
        expected += count;
    }
    if (*COM_Parse(&cursor)) return 0;

    /* The second weapon stance uses the same ranges as the first. */
    upperFrames = gauntlet ? 2 * expected : expected;
    if (upperFrames > MD3_MAX_FRAMES) return 0;
    Com_sprintf(companion, sizeof(companion), "%s_taunt", stem);
    model = OVA_RegisterTauntCompanion(companion, upperFrames);
    if (!model || !OVA_TAUNT_LERP_TAG(&tag, model, 0, upperFrames - 1, 1.0f, "tag_head") ||
        !OVA_TAUNT_LERP_TAG(&tag, model, 0, upperFrames - 1, 1.0f, "tag_weapon")) return 0;
    if (OVA_TAUNT_LERP_TAG(&tag, stockModel, 0, 0, 0.0f, "tag_flag") &&
        !OVA_TAUNT_LERP_TAG(&tag, model, 0, upperFrames - 1, 1.0f, "tag_flag")) return 0;

    /* Old recordings retain their animation ID. The compact asset uses
     * Defensive for that ID, while older companions use their original clip. */
    if (clipCount == compactClipCount) {
        clips[TORSO_OVA_MOCKERY - TORSO_OVA_OFFENSIVE] = clips[TORSO_OVA_DEFENSIVE - TORSO_OVA_OFFENSIVE];
    }
    if (fullBody) {
        int stemLength = strlen(stem);
        qhandle_t lower;
        if (stemLength < 6 || strcmp(stem + stemLength - 6, "/upper")) return 0;
        Com_sprintf(companion, sizeof(companion), "%.*s/lower_dance", stemLength - 6, stem);
        lower = OVA_RegisterTauntCompanion(companion, clips[TORSO_OVA_DANCE - TORSO_OVA_OFFENSIVE].numFrames);
        if (!lower || !OVA_TAUNT_LERP_TAG(&tag, lower, 0, clips[TORSO_OVA_DANCE - TORSO_OVA_OFFENSIVE].numFrames - 1, 1.0f, "tag_torso")) return 0;
        *lowerModel = lower;
        /* New full-body clips retain their authored cadence. Older torso-only
         * banks keep the historical two-second normalized Dance phase. */
        clips[TORSO_OVA_DANCE - TORSO_OVA_OFFENSIVE].loopFrames = clips[TORSO_OVA_DANCE - TORSO_OVA_OFFENSIVE].numFrames;
    }
    memcpy(&animations[TORSO_OVA_OFFENSIVE], clips, sizeof(clips));
    *gauntletOffset = gauntlet ? expected : 0;
    return model;
}

#endif
