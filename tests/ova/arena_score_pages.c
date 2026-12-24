#include <assert.h>
#include "cg_local.h"
#include "ova_live_arena_displays.inc"

cg_t cg;
cgs_t cgs;
vmCvar_t cg_ovaArenaHighlights, cg_debugEvents, cg_ovaArenaDisplays;
void QDECL CG_Printf(const char *text, ...) { (void)text; }
void CG_PlayerGetColors(clientInfo_t *ci, qboolean dead, int part, byte *out) {
    (void)ci; (void)dead; (void)part; (void)out;
    abort();
}
static int replayRefreshes;
void CG_ReplayScoreboard(void) { replayRefreshes++; }
void trap_Cvar_VariableStringBuffer(const char *key, char *value, int size) {
    (void)key;
    if (size > 0) value[0] = 0;
}
static void Advance(ovaArenaDisplayCache_t *cache) {
    ++cache->pending;
    OVA_UpdateArenaDisplay(cache);
    assert(cache->pending == 0);
}

qboolean CG_IsTeamGametype(void) { return qtrue; }
void QDECL Com_Printf(const char *text, ...) { (void)text; }
void QDECL Com_Error(int code, const char *text, ...) {
    (void)code; (void)text;
    abort();
}

int main(void) {
    const char *names[] = {"Amber", "Observer", "Blue", "Invalid", "Copper", "Azure", "Coral"};
    const int count = sizeof(names) / sizeof(names[0]);
    static snapshot_t snap;
    static ovaArenaDisplayCache_t first, second;
    int i;
    cg.snap = &snap;
    cgs.gametype = GT_ELIMINATION;
    cgs.maxclients = count;
    cg.numScores = count;
    for (i = 0; i < cg.numScores; ++i) {
        cg.scores[i].client = i;
        cg.scores[i].team = i & 1 ? TEAM_BLUE : TEAM_RED;
        cg.scores[i].score = 20 - i;
        cgs.clientinfo[i].infoValid = qtrue;
        strcpy(cgs.clientinfo[i].ovaPlainName, names[i]);
    }
    cg.scores[1].team = TEAM_SPECTATOR;
    cg.scores[3].client = MAX_CLIENTS;

    cg.time = 1000;
    OVA_UpdateArenaDisplay(&first);
    assert(!strcmp(ovaDisplayRows[0], "LIVE ARENA"));
    Advance(&first);
    assert(!strcmp(ovaDisplayRows[0], "TEAM SCOREBOARD"));
    assert(strstr(ovaDisplayRows[1], "4 PLAYERS") && strstr(ovaDisplayRows[2], "1 PLAYER  "));
    Advance(&first);
    assert(!strcmp(ovaDisplayRows[0], "PLAYER SCORES 1/3"));
    assert(strstr(ovaDisplayRows[1], "Amber") && strstr(ovaDisplayRows[2], "Blue"));
    Advance(&first);
    assert(!strcmp(ovaDisplayRows[0], "PLAYER SCORES 2/3"));
    assert(strstr(ovaDisplayRows[1], "Copper") && strstr(ovaDisplayRows[2], "Azure"));
    Advance(&first);
    assert(!strcmp(ovaDisplayRows[0], "PLAYER SCORES 3/3"));
    assert(strstr(ovaDisplayRows[1], "Coral") && !ovaDisplayRows[2][0]);
    Advance(&first);
    assert(!strcmp(ovaDisplayRows[0], "YOUR SCORE"));
    Advance(&first);
    assert(!strcmp(ovaDisplayRows[0], "LIVE ARENA"));
    // Each display retains its selected channel across seeks and score refreshes.
    cg.replayPlayback = qtrue;
    first.page = -3;
    second.page = -1;
    OVA_UpdateArenaDisplay(&first);
    assert(!strcmp(ovaDisplayRows[0], "PLAYER SCORES 3/3"));
    cg.time = 50;
    OVA_UpdateArenaDisplay(&second);
    assert(!strcmp(ovaDisplayRows[0], "PLAYER SCORES 1/3"));
    assert(first.page == -3 && replayRefreshes == 2);
    cg.numScores = 1;
    OVA_UpdateArenaDisplay(&first);
    assert(!strcmp(ovaDisplayRows[0], "AWAITING RESULTS"));
    Advance(&first);
    assert(!strcmp(ovaDisplayRows[0], "LIVE ARENA"));
    return 0;
}
