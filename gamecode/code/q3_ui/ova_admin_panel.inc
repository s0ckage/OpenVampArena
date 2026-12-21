#include "../game/ova_client_identity.h"
#include "../game/ova_admin_settings.h"
#include "../game/ova_admin_sanctions.h"
#include "../qcommon/ova_admin_password.h"
#define OVA097_UTF8_DECLARATIONS_ONLY
#include "../game/ova_rx097_utf8.h"
#undef OVA097_UTF8_DECLARATIONS_ONLY

enum {
    ADMIN_ROOT, ADMIN_PLAYERS, ADMIN_TEAMS, ADMIN_MATCH, ADMIN_MAPS,
    ADMIN_WEAPONS, ADMIN_SERVER, ADMIN_VOTES, ADMIN_TOOLS, ADMIN_ACCESS,
    ADMIN_TARGET, ADMIN_CONFIRM, ADMIN_SETTINGS_LIST, ADMIN_SETTINGS_INPUT, ADMIN_SETTINGS_CONFIRM, ADMIN_MAP_LIST, ADMIN_DURATION,
    ADMIN_BAN_LIST, ADMIN_BAN_CONFIRM, ADMIN_CUSTOM_LIST
};

enum { ADMIN_PLAYER_NAME_WIDTH = 240 };

typedef struct {
    int team;
    unsigned int serial;
    char name[OVA_NAME_PLAIN_CAPACITY];
} uiAdminPlayer_t;

typedef struct {
    int count;
    int players[MAX_CLIENTS];
} uiAdminGroup_t;

typedef struct {
    unsigned int index, revision, seconds;
    char name[OVA_ADMIN_BAN_NAME_BYTES + 1];
} uiAdminBan_t;

static unsigned int adminBanRequestId, adminAccessRequestId, adminSettingRequestId;

static struct {
    menuframework_s menu;
    int page, group, first, origin, action, choice;
    unsigned int epoch;
    int settingGroup, settingOffset, settingIndex;
    char currentValue[OVA_ADMIN_SETTING_VALUE_BYTES], proposedValue[9];
    qboolean settingInvalid, settingConfirmWaiting;
    unsigned int settingRequest;
    int settingRequestedAt;
    char selectedMap[MAX_MAPNAME_LENGTH];
    char customActions[OVA_CUSTOM_VOTE_MENU_ITEMS][OVA_CUSTOM_VOTE_NAME_BYTES];
    int customFirst, customCount;
    t_mappage maps;
    int mapRequest, mapRequestedAt, mapFirst, mapCount;
    int durationFirst, selectedDuration;
    unsigned int banRequest, banOffset, banCount;
    int banRequestedAt;
    qboolean banPending, banHasNext;
    uiAdminBan_t bans[OVA_ADMIN_BAN_PAGE_SIZE];
    int access;
    unsigned int accessRequest;
    int accessRequestedAt;
    char passwordNonce[2 * OVA_ADMIN_NONCE_BYTES + 1];
    char password[MAX_CVAR_VALUE_STRING];
    int passwordLength;
    qboolean passwordSubmitted;
    qboolean pressed[10];
    uiAdminPlayer_t players[MAX_CLIENTS];
    uiAdminGroup_t groups[TEAM_NUM_TEAMS];
} adminPanel;

/* Keep the target page order independent of the TEAM_* enumeration. */
static const int adminTeamOrder[] = { TEAM_RED, TEAM_BLUE, TEAM_SPECTATOR, TEAM_FREE };

static const char *adminSections[] = {
    "Players", "Teams", "Match Control", "Maps", "Weapons",
    "Server Settings", "Votes & Rules", "Team control", "Permissions & ranking"
};

static const char *adminAccessActions[] = {
    "Inspect player permission", "Grant 2 - Gameplay admin", "Grant 1 - Full admin",
    "Revoke permission", "Inspect arena ranking", "Archive & reset arena ranking"
};
static const char *gameplaySections[] = {
    "Players", "Teams", "Match Control", "Maps", "Team control", "Cancel vote"
};
static const int gameplayPages[] = {
    ADMIN_PLAYERS, ADMIN_TEAMS, ADMIN_MATCH, ADMIN_MAPS, ADMIN_TOOLS, ADMIN_VOTES
};
static const int gameplayPlayers[] = {0,1,4,5};
static qboolean AdminTargetsPlayer(void) {
    return adminPanel.origin == ADMIN_PLAYERS || adminPanel.origin == ADMIN_TEAMS ||
           (adminPanel.origin == ADMIN_ACCESS && adminPanel.action < 4);
}

static const char *adminPlayers[] = {
    "Player information", "Kick", "Kill", "Slap", "Mute", "Unmute", "Ban", "Unban"
};

enum { ADMIN_PLAYER_MUTE = 4, ADMIN_PLAYER_BAN = 6, ADMIN_PLAYER_UNBAN = 7 };

typedef struct {
    const char *label;
    int seconds;
} uiAdminDuration_t;

#define ADMIN_DURATION_ROW(label, seconds) { label, seconds },
static const uiAdminDuration_t adminMuteDurations[] = { OVA_ADMIN_MUTE_DURATIONS(ADMIN_DURATION_ROW) };
static const uiAdminDuration_t adminBanDurations[] = { OVA_ADMIN_BAN_DURATIONS(ADMIN_DURATION_ROW) };
#undef ADMIN_DURATION_ROW

static const uiAdminDuration_t *AdminDurations(int *count) {
    if (adminPanel.action == ADMIN_PLAYER_BAN) {
        *count = sizeof(adminBanDurations) / sizeof(adminBanDurations[0]);
        if (adminPanel.access != OVA_ADMIN_ACCESS_PERMANENT) --*count;
        return adminBanDurations;
    }
    *count = sizeof(adminMuteDurations) / sizeof(adminMuteDurations[0]);
    if (adminPanel.access != OVA_ADMIN_ACCESS_PERMANENT) *count = 4;
    return adminMuteDurations;
}

static qboolean AdminNeedsDuration(void) {
    return adminPanel.origin == ADMIN_PLAYERS &&
        (adminPanel.action == ADMIN_PLAYER_MUTE || adminPanel.action == ADMIN_PLAYER_BAN);
}

static const char *adminTeams[] = { "Move to Red", "Move to Blue", "Move to Spectators" };
static const char *adminMatch[] = {
    "Force Ready", "Restart Match", "Pause Match", "Resume Match", "End Match", "Start Match", "Force Warm-up"
};
static const char *adminTeamControl[] = {
    "Lock teams", "Unlock teams", "Shuffle teams", "Balance teams now", "Remove all bots"
};
static const char *adminMaps[] = { "Restart Map", "Next Map", "Change Map" };
static const char *adminVotes[] = { "Cancel Vote", "Pass Vote", "Rule settings", "Custom actions" };

static const char *const *AdminOptions(int page, int *count) {
    switch (page) {
    case ADMIN_ROOT:
        if (adminPanel.access == OVA_ADMIN_ACCESS_STANDARD) { *count = 6; return gameplaySections; }
        *count = 9; return adminSections;
    case ADMIN_ACCESS: *count = 6; return adminAccessActions;
    case ADMIN_PLAYERS: *count = sizeof(adminPlayers) / sizeof(adminPlayers[0]); return adminPlayers;
    case ADMIN_TEAMS: *count = 3; return adminTeams;
    case ADMIN_MATCH: *count = sizeof(adminMatch) / sizeof(adminMatch[0]); return adminMatch;
    case ADMIN_MAPS: *count = 3; return adminMaps;
    case ADMIN_VOTES: *count = adminPanel.access == OVA_ADMIN_ACCESS_STANDARD ? 1 : sizeof(adminVotes) / sizeof(adminVotes[0]); return adminVotes;
    case ADMIN_TOOLS: *count = sizeof(adminTeamControl) / sizeof(adminTeamControl[0]); return adminTeamControl;
    default: *count = 0; return NULL;
    }
}

qboolean UI_AdminPanelActive(void) {
    return uis.activemenu == &adminPanel.menu;
}

static void AdminRequestAccess(void) {
    if (!++adminAccessRequestId) ++adminAccessRequestId;
    adminPanel.accessRequest=adminAccessRequestId;
    adminPanel.accessRequestedAt=uis.realtime;
    adminPanel.passwordSubmitted=qfalse;
    adminPanel.passwordNonce[0]=0;
    OVA_AdminWipe(adminPanel.password, sizeof(adminPanel.password));
    adminPanel.passwordLength=0;
    trap_Cmd_ExecuteText(EXEC_APPEND,va("cmd ova_admin status %u\n",adminPanel.accessRequest));
}

void UI_OpenAdminPanel(void) {
    uiClientState_t state;
    trap_GetClientState(&state);
    if (state.connState != CA_ACTIVE || uis.activemenu || trap_Key_GetCatcher()) return;
    memset(&adminPanel, 0, sizeof(adminPanel));
    UI_PushMenu(&adminPanel.menu);
    AdminRequestAccess();
}

void UI_AdminPanelPassword(void) {
    unsigned int request;
    const char *scan = UI_Argv(1), *nonce;
    if (!UI_AdminPanelActive() || adminPanel.passwordSubmitted || !adminPanel.accessRequest ||
        !OVA_BotUnsigned(&scan, &request) || *scan || request != adminPanel.accessRequest) return;
    nonce = UI_Argv(2);
    if (OVA_AdminHexToken(nonce, OVA_ADMIN_NONCE_BYTES)) {
        Q_strncpyz(adminPanel.passwordNonce, nonce, sizeof(adminPanel.passwordNonce));
        adminPanel.accessRequestedAt=uis.realtime;
    }
}

void UI_AdminPanelAccess(void) {
    unsigned int request;
    const char *scan = UI_Argv(1), *access;
    if (!UI_AdminPanelActive() || !adminPanel.accessRequest ||
        !OVA_BotUnsigned(&scan, &request) || *scan || request != adminPanel.accessRequest) return;
    access = UI_Argv(2);
    if (access[0] < '0' || access[0] > '2' || access[1]) return;
    adminPanel.access = access[0] - '0';
    adminPanel.accessRequest = 0;
    adminPanel.passwordNonce[0] = 0;
    OVA_AdminWipe(adminPanel.password, sizeof(adminPanel.password));
    adminPanel.passwordLength = 0;
}

static int AdminGroupSize(void) {
    return adminPanel.groups[adminTeamOrder[adminPanel.group]].count;
}

static void AdminNextGroup(void) {
    int attempts;
    adminPanel.first += 8;
    if (adminPanel.first < AdminGroupSize()) return;
    adminPanel.first = 0;
    for (attempts = 0; attempts < TEAM_NUM_TEAMS; attempts++) {
        adminPanel.group = (adminPanel.group + 1) % TEAM_NUM_TEAMS;
        if (AdminGroupSize()) return;
    }
}

static int AdminPlayerRow(int row) {
    const uiAdminGroup_t *group = &adminPanel.groups[adminTeamOrder[adminPanel.group]];
    int offset = adminPanel.first + row;
    return offset < group->count ? group->players[offset] : -1;
}

static void AdminFitPlayerName(char name[OVA_NAME_PLAIN_CAPACITY]) {
    char clipped[OVA_NAME_PLAIN_CAPACITY];
    int bytes;
    if (UI_OVATextWidth(name, UI_SMALLFONT) <= ADMIN_PLAYER_NAME_WIDTH) return;
    bytes = strlen(name);
    do {
        do {
            --bytes;
        } while (bytes > 0 && ((unsigned char)name[bytes] & 0xc0) == 0x80);
        if (bytes > sizeof(clipped) - 4) continue;
        memcpy(clipped, name, bytes);
        strcpy(clipped + bytes, "...");
        if (UI_OVATextWidth(clipped, UI_SMALLFONT) <= ADMIN_PLAYER_NAME_WIDTH) break;
    } while (bytes > 0);
    Q_strncpyz(name, clipped, OVA_NAME_PLAIN_CAPACITY);
}

static void AdminReadRoster(void) {
    char info[BIG_INFO_STRING];
    int i;
    memset(adminPanel.groups, 0, sizeof(adminPanel.groups));
    adminPanel.group = 0;
    adminPanel.first = 0;
    trap_GetConfigString(CS_SYSTEMINFO, info, sizeof(info));
    if (!OVA_ParseBotGeneration(Info_ValueForKey(info, "sv_serverid"), &adminPanel.epoch)) return;
    for (i = 0; i < MAX_CLIENTS; i++) {
        unsigned int serial;
        int team;
        uiAdminGroup_t *group;
        uiAdminPlayer_t *player;
        trap_GetConfigString(CS_PLAYERS + i, info, sizeof(info));
        if (!info[0]) continue;
        if (!OVA_ParseBotSerial(Info_ValueForKey(info, "ci"), &serial) &&
            !OVA_ParseBotSerial(Info_ValueForKey(info, "bi"), &serial)) continue;
        team = atoi(Info_ValueForKey(info, "t"));
        if (team < 0 || team >= TEAM_NUM_TEAMS) continue;
        player = &adminPanel.players[i];
        player->team = team;
        player->serial = serial;
        OVA_TextPlain(player->name, sizeof(player->name), Info_ValueForKey(info, "n"));
        AdminFitPlayerName(player->name);
        group = &adminPanel.groups[team];
        group->players[group->count++] = i;
    }
    if (!AdminGroupSize()) AdminNextGroup();
}

static void AdminRequestMapPage(int page) {
    adminPanel.mapRequest = page;
    adminPanel.mapRequestedAt = uis.realtime;
    trap_Cmd_ExecuteText(EXEC_APPEND, va("cmd getmappage %d\n", page));
}

qboolean UI_AdminMapPage(void) {
    if (!UI_AdminPanelActive() || adminPanel.page != ADMIN_MAP_LIST ||
        adminPanel.mapRequest < 0) return qfalse;
    if (UI_ReadMapPage() && (mappage.pagenumber == adminPanel.mapRequest || mappage.pagenumber == 0)) {
        adminPanel.maps = mappage;
        adminPanel.mapFirst = adminPanel.mapCount = 0;
        while (adminPanel.mapCount < MAPPAGE_NUM &&
               strcmp(mappage.mapname[adminPanel.mapCount], "---")) {
            adminPanel.mapCount++;
        }
        adminPanel.mapRequest = -1;
    }
    return qtrue;
}

static void AdminRequestBans(unsigned int offset) {
    if (++adminBanRequestId == 0) ++adminBanRequestId;
    adminPanel.banRequest = adminBanRequestId;
    adminPanel.banOffset = offset;
    adminPanel.banRequestedAt = uis.realtime;
    adminPanel.banPending = qtrue;
    trap_Cmd_ExecuteText(EXEC_APPEND, va("cmd ova_admin bans %u %u\n", offset, adminPanel.banRequest));
}

static qboolean AdminReadUnsigned(int index, unsigned int *value) {
    const char *scan = UI_Argv(index);
    return OVA_BotUnsigned(&scan, value) && !*scan;
}

void UI_AdminBanPage(void) {
    unsigned int request, offset, more, count, i;
    if (!UI_AdminPanelActive() || !adminPanel.access || adminPanel.page != ADMIN_BAN_LIST ||
        !adminPanel.banPending || !AdminReadUnsigned(1, &request) || request != adminPanel.banRequest ||
        !AdminReadUnsigned(2, &offset) || (offset && offset != adminPanel.banOffset) ||
        !AdminReadUnsigned(3, &more) || more > 1 ||
        !AdminReadUnsigned(4, &count) || count > OVA_ADMIN_BAN_PAGE_SIZE ||
        trap_Argc() != (int)(5 + 3 * count)) return;

    for (i = 0; i < count; ++i) {
        uiAdminBan_t *ban = &adminPanel.bans[i];
        if (!OVA_ParseBotIdentity(UI_Argv(5 + 3 * i), &ban->index, &ban->revision) ||
            !ban->index || ban->index > OVA_ADMIN_BAN_LIMIT ||
            !AdminReadUnsigned(6 + 3 * i, &ban->seconds) ||
            !OVA097_HexDecode(UI_Argv(7 + 3 * i), ban->name, sizeof(ban->name))) return;
    }
    adminPanel.banPending = qfalse;
    adminPanel.banOffset = offset;
    adminPanel.banHasNext = more != 0;
    adminPanel.banCount = count;
}

static void AdminReadCustomActions(void) {
    char commands[MAX_CVAR_VALUE_STRING], *scan = commands;
    adminPanel.customFirst = adminPanel.customCount = 0;
    trap_Cvar_VariableStringBuffer("cg_vote_custom_commands", commands, sizeof(commands));
    while (adminPanel.customCount < OVA_CUSTOM_VOTE_MENU_ITEMS) {
        const char *name = COM_Parse(&scan);
        if (!*name) break;
        if (!BG_ValidCustomVoteName(name)) continue;
        Q_strncpyz(adminPanel.customActions[adminPanel.customCount++], name, OVA_CUSTOM_VOTE_NAME_BYTES);
    }
}

static void AdminSubmit(void) {
    static const char *playerActions[] = { "info", "kick", "frag", "slap", "mute", "unmute", "ban" };
    static const char *moves[] = { "red", "blue", "spectator" };
    static const char *matchActions[] = { "ready", "restart", "pause", "resume", "end", "start", "warmup" };
    static const char *teamActions[] = { "lock", "unlock", "shuffle", "balance", "nobots" };
    char command[128];
    if (!adminPanel.access) return;
    if (AdminTargetsPlayer()) {
        const uiAdminPlayer_t *player = &adminPanel.players[adminPanel.choice];
        const char *argument = "-";
        if (adminPanel.origin == ADMIN_ACCESS) {
            static const char *permissions[] = { "-", "2", "1", "0" };
            argument = permissions[adminPanel.action];
        } else if (adminPanel.origin == ADMIN_TEAMS) {
            argument = moves[adminPanel.action];
        } else if (AdminNeedsDuration()) {
            int count;
            const uiAdminDuration_t *durations = AdminDurations(&count);
            argument = va("%d", durations[adminPanel.selectedDuration].seconds);
        }
        Com_sprintf(command, sizeof(command), "cmd ova_admin %s %d %u:%u %d %s\n",
            adminPanel.origin == ADMIN_PLAYERS ? playerActions[adminPanel.action] :
                adminPanel.origin == ADMIN_ACCESS ? (adminPanel.action ? "permission" : "info") : "move",
            adminPanel.choice, adminPanel.epoch, player->serial, player->team, argument);
    } else if (adminPanel.origin == ADMIN_MAPS && adminPanel.action == 2) {
        Com_sprintf(command, sizeof(command), "cmd ova_admin map %s\n", adminPanel.selectedMap);
    } else if (adminPanel.origin == ADMIN_VOTES && adminPanel.action == 3) {
        Com_sprintf(command, sizeof(command), "cmd ova_admin custom %s\n", adminPanel.customActions[adminPanel.choice]);
    } else {
        const char *action;
        if (adminPanel.origin == ADMIN_ACCESS) action = adminPanel.action == 4 ? "rankinfo" : "rankreset";
        else if (adminPanel.origin == ADMIN_MATCH) action = matchActions[adminPanel.action];
        else if (adminPanel.origin == ADMIN_MAPS) action = adminPanel.action ? "nextmap" : "restart";
        else if (adminPanel.origin == ADMIN_TOOLS) action = teamActions[adminPanel.action];
        else action = adminPanel.action ? "passvote" : "cancelvote";
        Com_sprintf(command, sizeof(command), "cmd ova_admin %s\n", action);
    }
    trap_Cmd_ExecuteText(EXEC_APPEND, command);
    UI_PopMenu();
}

static int AdminSettingRow(int row) {
    int i;
    for (i = 0; i < OVA_ADMIN_SETTING_COUNT; ++i) {
        if (ovaAdminSettings[i].group == adminPanel.settingGroup && row-- == 0) return i;
    }
    return -1;
}

static void AdminOpenSettings(ovaAdminSettingGroup_t group) {
    adminPanel.settingGroup = group;
    adminPanel.settingOffset = 0;
    adminPanel.page = ADMIN_SETTINGS_LIST;
}

static void AdminSelectSetting(int row) {
    int index = AdminSettingRow(adminPanel.settingOffset + row);
    if (index < 0) return;
    adminPanel.settingIndex = index;
    adminPanel.proposedValue[0] = '\0';
    adminPanel.settingInvalid = qfalse;
    adminPanel.settingConfirmWaiting = qfalse;
    adminPanel.currentValue[0] = '\0';
    if (!++adminSettingRequestId) ++adminSettingRequestId;
    adminPanel.settingRequest = adminSettingRequestId;
    adminPanel.settingRequestedAt = uis.realtime;
    adminPanel.page = ADMIN_SETTINGS_INPUT;
    trap_Cmd_ExecuteText(EXEC_APPEND, va("cmd ova_admin getsetting %u %d\n", adminPanel.settingRequest, index));
}

void UI_AdminPanelSetting(void) {
    unsigned int request, index;
    const char *scan = UI_Argv(1);
    if (!UI_AdminPanelActive() || !adminPanel.access || adminPanel.page != ADMIN_SETTINGS_INPUT ||
        !OVA_BotUnsigned(&scan, &request) || *scan || request != adminPanel.settingRequest) return;
    scan = UI_Argv(2);
    if (!OVA_BotUnsigned(&scan, &index) || *scan || index != (unsigned int)adminPanel.settingIndex) return;
    scan = UI_Argv(3);
    if (OVA_AdminSettingValueToken(scan)) {
        Q_strncpyz(adminPanel.currentValue, scan, sizeof(adminPanel.currentValue));
        if (adminPanel.settingConfirmWaiting)
            adminPanel.page = ADMIN_SETTINGS_CONFIRM;
    }
    adminPanel.settingConfirmWaiting = qfalse;
    adminPanel.settingRequest = 0;
}

static void AdminSettingInput(int key) {
    const ovaAdminSetting_t *setting = &ovaAdminSettings[adminPanel.settingIndex];
    int len = strlen(adminPanel.proposedValue);
    qboolean decimal = adminPanel.settingIndex == OVA_ADMIN_SETTING_PREROUND;
    unsigned int proposed;
    if (key == K_KP_DEL && decimal) key = '.';

    if (key == K_BACKSPACE && len) {
        adminPanel.proposedValue[len - 1] = '\0';
        adminPanel.settingInvalid = qfalse;
        adminPanel.settingConfirmWaiting = qfalse;
    } else if (setting->locked) {
        return;
    } else if (((key >= '0' && key <= '9') ||
                (key == '.' && decimal && len && !strchr(adminPanel.proposedValue, '.'))) &&
               len < sizeof(adminPanel.proposedValue) - 1) {
        adminPanel.proposedValue[len] = key;
        adminPanel.proposedValue[len + 1] = '\0';
        adminPanel.settingInvalid = qfalse;
        adminPanel.settingConfirmWaiting = qfalse;
    } else if (key == K_ENTER || key == K_KP_ENTER) {
        adminPanel.settingInvalid = !OVA_AdminParseProposedValue(
            adminPanel.settingIndex, adminPanel.proposedValue, &proposed);
        adminPanel.settingConfirmWaiting = !adminPanel.settingInvalid && !adminPanel.currentValue[0] &&
            adminPanel.settingRequest != 0;
        if (!adminPanel.settingInvalid && adminPanel.currentValue[0])
            adminPanel.page = ADMIN_SETTINGS_CONFIRM;
    }
}

static void AdminApplySetting(void) {
    if (!OVA_AdminSettingValueToken(adminPanel.currentValue)) return;
    trap_Cmd_ExecuteText(EXEC_APPEND, va("cmd ova_admin setting %d %s %s\n",
        adminPanel.settingIndex, adminPanel.currentValue, adminPanel.proposedValue));
    UI_PopMenu();
}

static void AdminPasswordKey(int key) {
    if (key == K_ESCAPE) {
        OVA_AdminWipe(adminPanel.password, sizeof(adminPanel.password));
        adminPanel.passwordLength = 0;
        UI_PopMenu();
    } else if (!adminPanel.passwordSubmitted && (key == K_ENTER || key == K_KP_ENTER)) {
        char proof[2 * OVA_ADMIN_PROOF_BYTES + 1];
        qboolean ready;
        if (!adminPanel.passwordLength) return;
        if (uis.realtime-adminPanel.accessRequestedAt>=25000) {
            AdminRequestAccess();
            return;
        }
        ready = trap_Cvar_VariableValue("cl_ovaAdminProofSupported") &&
                trap_OVA_AdminPasswordProof(adminPanel.password, adminPanel.passwordLength,
                                            adminPanel.passwordNonce, proof);
        OVA_AdminWipe(adminPanel.password, sizeof(adminPanel.password));
        adminPanel.passwordLength = 0;
        if (!ready) {
            Com_Printf("Admin sign-in requires the matching OpenVampArena client.\n");
            return;
        }
        adminPanel.passwordSubmitted = qtrue;
        adminPanel.accessRequestedAt = uis.realtime;
        trap_Cmd_ExecuteText(EXEC_APPEND, va("cmd ova_admin password %u %s\n", adminPanel.accessRequest, proof));
        OVA_AdminWipe(proof, sizeof(proof));
    } else if (!adminPanel.passwordSubmitted && key == K_BACKSPACE) {
        if (adminPanel.passwordLength) adminPanel.password[--adminPanel.passwordLength] = 0;
    } else if (!adminPanel.passwordSubmitted && (key & K_CHAR_FLAG)) {
        int ch = key & ~K_CHAR_FLAG;
        if (ch >= 32 && ch < 127 && adminPanel.passwordLength < sizeof(adminPanel.password) - 1) {
            adminPanel.password[adminPanel.passwordLength++] = ch;
            adminPanel.password[adminPanel.passwordLength] = 0;
        }
    }
}

void UI_AdminPanelKey(int key, int down) {
    static const char keypadDigits[] = "789456123";
    int row, count;
    if (adminPanel.passwordNonce[0] && !adminPanel.access &&
        (!adminPanel.passwordSubmitted || uis.realtime-adminPanel.accessRequestedAt<2500)) {
        if (down) AdminPasswordKey(key);
        return;
    }
    if (!adminPanel.access && down && (key==K_ENTER || key==K_KP_ENTER) &&
        (!adminPanel.accessRequest || uis.realtime-adminPanel.accessRequestedAt>=2500)) {
        AdminRequestAccess();
        return;
    }
    if (key >= K_KP_HOME && key <= K_KP_PGDN) key = keypadDigits[key - K_KP_HOME];
    else if (key == K_KP_INS) key = '0';
    if (key >= '0' && key <= '9') {
        row = key - '0';
        if (!down) {
            adminPanel.pressed[row] = qfalse;
            return;
        }
        if (adminPanel.pressed[row]) return;
        adminPanel.pressed[row] = qtrue;
    }
    if (adminPanel.page == ADMIN_SETTINGS_INPUT && key != K_ESCAPE) {
        /* Zero belongs to the numeric field. Escape still closes the panel. */
        if (down) {
            if (key == K_LEFTARROW && !adminPanel.proposedValue[0]) adminPanel.page = ADMIN_SETTINGS_LIST;
            else AdminSettingInput(key);
        }
        return;
    }
    if ((key == K_ESCAPE || key == '0') && down) {
        if (key == K_ESCAPE || adminPanel.page == ADMIN_ROOT) {
            UI_PopMenu();
        } else {
            if (adminPanel.page == ADMIN_SETTINGS_CONFIRM) {
                adminPanel.page = ADMIN_SETTINGS_INPUT;
            } else if (adminPanel.page == ADMIN_SETTINGS_LIST) {
                adminPanel.page = adminPanel.settingGroup == ADMIN_SETTING_RULE ? ADMIN_VOTES : ADMIN_ROOT;
            } else if (adminPanel.page == ADMIN_CONFIRM) {
                if (adminPanel.origin == ADMIN_MAPS && adminPanel.action == 2) {
                    adminPanel.page = ADMIN_MAP_LIST;
                } else if (adminPanel.origin == ADMIN_VOTES && adminPanel.action == 3) {
                    adminPanel.page = ADMIN_CUSTOM_LIST;
                } else if (AdminNeedsDuration()) {
                    adminPanel.page = ADMIN_DURATION;
                } else {
                    adminPanel.page = AdminTargetsPlayer() ? ADMIN_TARGET : adminPanel.origin;
                }
            } else if (adminPanel.page == ADMIN_DURATION) {
                adminPanel.page = ADMIN_TARGET;
            } else if (adminPanel.page == ADMIN_BAN_LIST) {
                adminPanel.page = ADMIN_PLAYERS;
            } else if (adminPanel.page == ADMIN_BAN_CONFIRM) {
                adminPanel.page = ADMIN_BAN_LIST;
            } else if (adminPanel.page == ADMIN_CUSTOM_LIST) {
                adminPanel.page = ADMIN_VOTES;
            } else if (adminPanel.page == ADMIN_MAP_LIST) {
                adminPanel.page = ADMIN_MAPS;
            } else if (adminPanel.page == ADMIN_TARGET) {
                adminPanel.page = adminPanel.origin;
            } else {
                adminPanel.page = ADMIN_ROOT;
            }
        }
        return;
    }
    if (key < '1' || key > '9') return;
    if (row == 9 && adminPanel.page != ADMIN_ROOT) {
        if (adminPanel.page == ADMIN_TARGET) AdminNextGroup();
        if (adminPanel.page == ADMIN_DURATION) {
            AdminDurations(&count);
            adminPanel.durationFirst = !adminPanel.durationFirst && count > 8 ? 8 : 0;
        }
        if (adminPanel.page == ADMIN_BAN_LIST) {
            if (!adminPanel.banPending)
                AdminRequestBans(adminPanel.banHasNext ? adminPanel.banOffset + OVA_ADMIN_BAN_PAGE_SIZE : 0);
            else if (uis.realtime - adminPanel.banRequestedAt >= 1500)
                AdminRequestBans(adminPanel.banOffset);
        }
        if (adminPanel.page == ADMIN_MAP_LIST) {
            if (adminPanel.mapRequest < 0) {
                if (adminPanel.mapFirst + 8 < adminPanel.mapCount) adminPanel.mapFirst += 8;
                else AdminRequestMapPage(adminPanel.maps.pagenumber + 1);
            } else if (uis.realtime - adminPanel.mapRequestedAt >= 1500) {
                AdminRequestMapPage(adminPanel.mapRequest);
            }
        }
        if (adminPanel.page == ADMIN_CUSTOM_LIST) {
            adminPanel.customFirst += 8;
            if (adminPanel.customFirst >= adminPanel.customCount) adminPanel.customFirst = 0;
        }
        if (adminPanel.page == ADMIN_SETTINGS_LIST) {
            adminPanel.settingOffset += 8;
            if (AdminSettingRow(adminPanel.settingOffset) < 0) adminPanel.settingOffset = 0;
        }
        return;
    }
    if (!adminPanel.access) return;
    if (adminPanel.page == ADMIN_ROOT) {
        AdminOptions(ADMIN_ROOT,&count);
        if (row > count) return;
        adminPanel.page = adminPanel.access == OVA_ADMIN_ACCESS_STANDARD ?
            gameplayPages[row-1] : ADMIN_PLAYERS + row - 1;
        if (adminPanel.page == ADMIN_WEAPONS) AdminOpenSettings(ADMIN_SETTING_WEAPON);
        if (adminPanel.page == ADMIN_SERVER) AdminOpenSettings(ADMIN_SETTING_SERVER);
        return;
    }
    if (adminPanel.page == ADMIN_SETTINGS_LIST) {
        AdminSelectSetting(row - 1);
        return;
    }
    if (adminPanel.page == ADMIN_SETTINGS_CONFIRM) {
        if (row == 1) AdminApplySetting();
        return;
    }
    if (adminPanel.access == OVA_ADMIN_ACCESS_STANDARD && adminPanel.page == ADMIN_VOTES && row != 1) return;
    if (adminPanel.page == ADMIN_VOTES && row == 3) {
        AdminOpenSettings(ADMIN_SETTING_RULE);
        return;
    }
    if (adminPanel.page == ADMIN_VOTES && row == 4) {
        AdminReadCustomActions();
        adminPanel.page = ADMIN_CUSTOM_LIST;
        return;
    }
    if (adminPanel.page == ADMIN_CUSTOM_LIST) {
        int index = adminPanel.customFirst + row - 1;
        if (index < adminPanel.customCount) {
            adminPanel.choice = index;
            adminPanel.origin = ADMIN_VOTES;
            adminPanel.action = 3;
            adminPanel.page = ADMIN_CONFIRM;
        }
        return;
    }
    if (adminPanel.page == ADMIN_CONFIRM) {
        if (row == (adminPanel.origin == ADMIN_ACCESS && adminPanel.action == 5 ? 7 : 1)) AdminSubmit();
        return;
    }
    if (adminPanel.page == ADMIN_BAN_LIST) {
        if (!adminPanel.banPending && (unsigned int)row <= adminPanel.banCount) {
            adminPanel.choice = row - 1;
            adminPanel.page = ADMIN_BAN_CONFIRM;
        }
        return;
    }
    if (adminPanel.page == ADMIN_BAN_CONFIRM) {
        if (row == 1) {
            const uiAdminBan_t *ban = &adminPanel.bans[adminPanel.choice];
            trap_Cmd_ExecuteText(EXEC_APPEND, va("cmd ova_admin unban %u:%u %u\n",
                ban->index, ban->revision, adminPanel.epoch));
            UI_PopMenu();
        }
        return;
    }
    if (adminPanel.page == ADMIN_MAP_LIST) {
        int index = adminPanel.mapFirst + row - 1;
        if (adminPanel.mapRequest < 0 && index < adminPanel.mapCount) {
            Q_strncpyz(adminPanel.selectedMap, adminPanel.maps.mapname[index], sizeof(adminPanel.selectedMap));
            adminPanel.page = ADMIN_CONFIRM;
        }
        return;
    }
    if (adminPanel.page == ADMIN_DURATION) {
        int choice = adminPanel.durationFirst + row - 1;
        AdminDurations(&count);
        if (choice < count) {
            adminPanel.selectedDuration = choice;
            adminPanel.page = ADMIN_CONFIRM;
        }
        return;
    }
    if (adminPanel.page == ADMIN_TARGET) {
        adminPanel.choice = AdminPlayerRow(row - 1);
        if (adminPanel.choice >= 0) {
            if (AdminNeedsDuration()) {
                adminPanel.durationFirst = 0;
                adminPanel.page = ADMIN_DURATION;
            } else {
                adminPanel.page = ADMIN_CONFIRM;
            }
        }
        return;
    }
    AdminOptions(adminPanel.page, &count);
    if (row > count) return;
    if (adminPanel.access == OVA_ADMIN_ACCESS_STANDARD && adminPanel.page == ADMIN_PLAYERS) {
        if (row > 4) return;
        adminPanel.action = gameplayPlayers[row-1];
    } else adminPanel.action = row - 1;
    adminPanel.origin = adminPanel.page;
    if (adminPanel.page == ADMIN_PLAYERS && adminPanel.action == ADMIN_PLAYER_UNBAN) {
        char info[BIG_INFO_STRING];
        trap_GetConfigString(CS_SYSTEMINFO, info, sizeof(info));
        if (!OVA_ParseBotGeneration(Info_ValueForKey(info, "sv_serverid"), &adminPanel.epoch)) return;
        adminPanel.page = ADMIN_BAN_LIST;
        AdminRequestBans(0);
    } else if (AdminTargetsPlayer()) {
        AdminReadRoster();
        adminPanel.page = ADMIN_TARGET;
    } else if (adminPanel.page == ADMIN_MAPS && adminPanel.action == 2) {
        adminPanel.page = ADMIN_MAP_LIST;
        AdminRequestMapPage(0);
    } else {
        adminPanel.page = ADMIN_CONFIRM;
    }
}

static void AdminDrawPlayerName(float x, int y, int slot) {
    const char *name = adminPanel.players[slot].name;
    if (!UI_OVADisplayString(x, y, name, color_white, 12, ADMIN_PLAYER_NAME_WIDTH, 0)) {
        UI_DrawString(x, y, name, UI_SMALLFONT, color_white);
    }
}

void UI_DrawAdminPanel(void) {
    static const vec4_t panel = { 0, 0, 0, 0.5f };
    static const char *teamTitles[] = { "RED TEAM", "BLUE TEAM", "SPECTATORS", "FREE PLAYERS" };
    const char *const *options;
    const char *title = adminPanel.page == ADMIN_ROOT ?
        (adminPanel.access == OVA_ADMIN_ACCESS_PERMANENT ? "1   FULL ADMIN" :
         adminPanel.access == OVA_ADMIN_ACCESS_STANDARD ? "2   GAMEPLAY ADMIN" : "SERVER ADMIN") :
        adminPanel.page <= ADMIN_ACCESS ? adminSections[adminPanel.page - ADMIN_PLAYERS] :
        adminPanel.page == ADMIN_MAP_LIST ? "CHANGE MAP" :
        adminPanel.page == ADMIN_CUSTOM_LIST ? "CUSTOM ACTIONS" :
        adminPanel.page == ADMIN_BAN_LIST || adminPanel.page == ADMIN_BAN_CONFIRM ? "UNBAN PLAYER" :
        adminPanel.page == ADMIN_DURATION ? (adminPanel.action == ADMIN_PLAYER_BAN ? "BAN DURATION" : "MUTE DURATION") :
        "SELECT PLAYER";
    uiClientState_t state;
    float x = 12 - uis.bias / uis.xscale;
    int count, row;
    trap_GetClientState(&state);
    if (state.connState != CA_ACTIVE) {
        OVA_AdminWipe(adminPanel.password, sizeof(adminPanel.password));
        adminPanel.passwordLength = 0;
        UI_PopMenu();
        return;
    }
    UI_FillRect(x, 12, 308, 232, panel);
    UI_OVADisplayString(x + 10, 22, title, color_white, 15, 288, 0);
    if (!adminPanel.access) {
        qboolean pending = adminPanel.accessRequest && uis.realtime - adminPanel.accessRequestedAt < 2500;
        if (adminPanel.passwordNonce[0] && !adminPanel.passwordSubmitted) {
            char mask[29];
            int shown = adminPanel.passwordLength < sizeof(mask) - 1 ? adminPanel.passwordLength : sizeof(mask) - 1;
            memset(mask, '*', shown);
            mask[shown] = 0;
            UI_OVADisplayString(x + 10, 52, "RCON password", color_white, 12, 288, 0);
            UI_FillRect(x + 10, 73, 285, 23, colorMdGrey);
            UI_OVADisplayString(x + 15, 78, mask, color_white, 12, 273, 0);
            UI_OVADisplayString(x + 10, 109, "Enter  Sign in   /   Esc  Cancel", color_white, 12, 288, 0);
        } else {
            const char *message;
            if (pending)
                message = adminPanel.passwordSubmitted ? "Checking password..." : "Checking admin access...";
            else if (adminPanel.passwordSubmitted && !adminPanel.accessRequest)
                message = "Password rejected. Enter to retry.";
            else if (!adminPanel.accessRequest)
                message = "Admin sign-in unavailable on this connection.";
            else
                message = "No response. Enter to retry.";
            UI_OVADisplayString(x + 10, 52, message, color_white, 12, 288, 0);
        }
    } else if (adminPanel.page == ADMIN_SETTINGS_LIST) {
        for (row = 0; row < 8; ++row) {
            int index = AdminSettingRow(adminPanel.settingOffset + row);
            if (index < 0) break;
            UI_OVADisplayString(x + 10, 49 + row * 19,
                va("%d   %s", row + 1, ovaAdminSettings[index].label), color_white, 12, 288, 0);
        }
        UI_OVADisplayString(x + 10, 218, "9  Next page", color_white, 12, 130, 0);
    } else if (adminPanel.page == ADMIN_SETTINGS_INPUT || adminPanel.page == ADMIN_SETTINGS_CONFIRM) {
        const ovaAdminSetting_t *setting = &ovaAdminSettings[adminPanel.settingIndex];
        UI_OVADisplayString(x + 10, 52, setting->name, color_white, 13, 288, 0);
        if (!adminPanel.currentValue[0]) {
            qboolean pending = adminPanel.settingRequest && uis.realtime - adminPanel.settingRequestedAt < 2500;
            UI_OVADisplayString(x + 10, 73, pending ? "Reading server setting..." : "Server value unavailable",
                color_white, 12, 288, 0);
            if (adminPanel.proposedValue[0])
                UI_OVADisplayString(x + 10, 116, va("Proposed  %s", adminPanel.proposedValue), color_white, 12, 288, 0);
            if (adminPanel.settingInvalid)
                UI_OVADisplayString(x + 10, 156, "Enter a value in the allowed range", color_white, 12, 288, 0);
        } else if (setting->locked) {
            UI_OVADisplayString(x + 10, 73, va("Current  %s", adminPanel.currentValue), color_white, 12, 288, 0);
            UI_OVADisplayString(x + 10, 95, "Locked server setting", color_white, 12, 288, 0);
        } else {
            UI_OVADisplayString(x + 10, 73, va("Current  %s", adminPanel.currentValue), color_white, 12, 288, 0);
            UI_OVADisplayString(x + 10, 95, va("Range  %d - %d", setting->min, setting->max), color_white, 12, 288, 0);
            UI_OVADisplayString(x + 10, 116, va("Proposed  %s", adminPanel.proposedValue), color_white, 12, 288, 0);
            UI_OVADisplayString(x + 10, 137, setting->latched ? "Applies on full map load" : "Applies in this server session",
                color_white, 12, 288, 0);
            if (adminPanel.settingInvalid) {
                UI_OVADisplayString(x + 10, 156, "Enter a value in the allowed range", color_white, 12, 288, 0);
            } else if (adminPanel.settingIndex == OVA_ADMIN_SETTING_DOWNLOAD_FLAGS) {
                UI_OVADisplayString(x + 10, 153, va("Add flags: %d Enable, %d No redirect, %d No UDP",
                    DLF_ENABLE, DLF_NO_REDIRECT, DLF_NO_UDP), color_white, 11, 288, 0);
                UI_OVADisplayString(x + 10, 167, va("%d Stay connected during redirect", DLF_NO_DISCONNECT),
                    color_white, 11, 288, 0);
            }
            UI_OVADisplayString(x + 10, 182, adminPanel.page == ADMIN_SETTINGS_CONFIRM ?
                "1  Confirm change" : adminPanel.settingIndex == OVA_ADMIN_SETTING_PREROUND ?
                "Digits and decimal point, Enter" : "Digits, Enter / Left to go back", color_white, 12, 288, 0);
        }
    } else if (adminPanel.page == ADMIN_CUSTOM_LIST) {
        for (row = 0; row < 8 && adminPanel.customFirst + row < adminPanel.customCount; ++row) {
            UI_OVADisplayString(x + 10, 49 + row * 19,
                va("%d   %s", row + 1, adminPanel.customActions[adminPanel.customFirst + row]),
                color_white, 12, 288, 0);
        }
        if (!row)
            UI_OVADisplayString(x + 10, 52, "No configured actions", color_white, 12, 288, 0);
        if (adminPanel.customCount > 8)
            UI_OVADisplayString(x + 10, 218, "9  Next page", color_white, 12, 130, 0);
    } else if (adminPanel.page == ADMIN_MAP_LIST) {
        if (adminPanel.mapRequest >= 0 || !adminPanel.mapCount) {
            UI_OVADisplayString(x + 10, 52, adminPanel.mapRequest >= 0 ? "Waiting for maps" : "No maps available",
                color_white, 12, 288, 0);
        } else {
            for (row = 0; row < 8 && adminPanel.mapFirst + row < adminPanel.mapCount; row++) {
                UI_OVADisplayString(x + 10, 49 + row * 19,
                    va("%d   %s", row + 1, adminPanel.maps.mapname[adminPanel.mapFirst + row]),
                    color_white, 12, 288, 0);
            }
        }
        UI_OVADisplayString(x + 10, 218, "9  Next page", color_white, 12, 130, 0);
    } else if (adminPanel.page == ADMIN_DURATION) {
        const uiAdminDuration_t *durations = AdminDurations(&count);
        for (row = 0; row < 8 && adminPanel.durationFirst + row < count; ++row) {
            UI_OVADisplayString(x + 10, 49 + row * 19,
                va("%d   %s", row + 1, durations[adminPanel.durationFirst + row].label),
                color_white, 12, 288, 0);
        }
        if (count > 8) UI_OVADisplayString(x + 10, 218, "9  Next page", color_white, 12, 130, 0);
    } else if (adminPanel.page == ADMIN_BAN_LIST) {
        if (adminPanel.banPending || !adminPanel.banCount) {
            UI_OVADisplayString(x + 10, 52, adminPanel.banPending ? "Waiting for bans" : "No active bans",
                color_white, 12, 288, 0);
        } else {
            for (row = 0; row < (int)adminPanel.banCount; ++row) {
                const uiAdminBan_t *ban = &adminPanel.bans[row];
                UI_OVADisplayString(x + 10, 49 + row * 19, va("%d   #%u  %s", row + 1, ban->index, ban->name),
                    color_white, 12, 288, 0);
            }
        }
        UI_OVADisplayString(x + 10, 218, "9  Next page", color_white, 12, 130, 0);
    } else if (adminPanel.page == ADMIN_BAN_CONFIRM) {
        const uiAdminBan_t *ban = &adminPanel.bans[adminPanel.choice];
        UI_OVADisplayString(x + 10, 52, va("#%u  %s", ban->index, ban->name), color_white, 12, 288, 0);
        UI_OVADisplayString(x + 10, 72, ban->seconds ? va("%u min remaining", 1 + (ban->seconds - 1) / 60) : "Permanent",
            color_white, 12, 288, 0);
        if (adminPanel.origin == ADMIN_ACCESS && adminPanel.action == 5) {
            UI_OVADisplayString(x + 10, 74, "All players in the current pool.", color_white, 12, 288, 0);
            UI_OVADisplayString(x + 10, 93, "Inspect ranking first. Warm-up only.", color_white, 12, 288, 0);
            UI_OVADisplayString(x + 10, 119, "7  Archive & reset", color_white, 12, 288, 0);
        } else {
            if (adminPanel.origin == ADMIN_ACCESS && adminPanel.action == 2)
                UI_OVADisplayString(x + 10, 90, "Full control, including permissions.", color_white, 12, 288, 0);
            UI_OVADisplayString(x + 10, 109, "1  Confirm", color_white, 12, 288, 0);
        }
    } else if (adminPanel.page == ADMIN_TARGET) {
        UI_OVADisplayString(x + 10, 48, teamTitles[adminPanel.group], color_white, 12, 288, 0);
        for (row = 0; row < 8; row++) {
            int index = AdminPlayerRow(row);
            if (index < 0) break;
            UI_OVADisplayString(x + 10, 67 + row * 17, va("%d  [%d]", row + 1, index), color_white, 12, 48, 0);
            AdminDrawPlayerName(x + 58, 67 + row * 17, index);
        }
        UI_OVADisplayString(x + 10, 218, "9  Next page", color_white, 12, 130, 0);
    } else if (adminPanel.page == ADMIN_CONFIRM) {
        options = AdminOptions(adminPanel.origin, &count);
        UI_OVADisplayString(x + 10, 52, options[adminPanel.action], color_white, 12, 288, 0);
        if (AdminTargetsPlayer()) {
            UI_OVADisplayString(x + 10, 71, va("[%d]", adminPanel.choice), color_white, 12, 48, 0);
            AdminDrawPlayerName(x + 58, 71, adminPanel.choice);
        } else if (adminPanel.origin == ADMIN_MAPS && adminPanel.action == 2) {
            UI_OVADisplayString(x + 10, 71, adminPanel.selectedMap, color_white, 12, 288, 0);
        } else if (adminPanel.origin == ADMIN_VOTES && adminPanel.action == 3) {
            UI_OVADisplayString(x + 10, 71, adminPanel.customActions[adminPanel.choice], color_white, 12, 288, 0);
        }
        if (AdminNeedsDuration()) {
            const uiAdminDuration_t *durations = AdminDurations(&count);
            UI_OVADisplayString(x + 10, 90, durations[adminPanel.selectedDuration].label, color_white, 12, 288, 0);
        }
        if (adminPanel.origin == ADMIN_ACCESS && adminPanel.action == 5) {
            UI_OVADisplayString(x + 10, 74, "All players in the current pool.", color_white, 12, 288, 0);
            UI_OVADisplayString(x + 10, 93, "Inspect ranking first. Warm-up only.", color_white, 12, 288, 0);
            UI_OVADisplayString(x + 10, 119, "7  Archive & reset", color_white, 12, 288, 0);
        } else {
            if (adminPanel.origin == ADMIN_ACCESS && adminPanel.action == 2)
                UI_OVADisplayString(x + 10, 90, "Full control, including permissions.", color_white, 12, 288, 0);
            UI_OVADisplayString(x + 10, 109, "1  Confirm", color_white, 12, 288, 0);
        }
    } else {
        options = AdminOptions(adminPanel.page, &count);
        if (adminPanel.page == ADMIN_PLAYERS && adminPanel.access == OVA_ADMIN_ACCESS_STANDARD) count = 4;
        for (row = 0; row < count; row++) {
            int index = adminPanel.page == ADMIN_PLAYERS && adminPanel.access == OVA_ADMIN_ACCESS_STANDARD ?
                gameplayPlayers[row] : row;
            UI_OVADisplayString(x + 10, 49 + row * 18, va("%d   %s", row + 1, options[index]), color_white, 12, 288, 0);
        }
    }
    UI_OVADisplayString(x + 151, 218, adminPanel.page == ADMIN_ROOT ? "0 / Esc  Close" :
        adminPanel.page == ADMIN_SETTINGS_INPUT ? "Esc  Close" : "0  Back   Esc  Close",
        color_white, 12, 147, 0);
}
