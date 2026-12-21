#include <assert.h>
#include "cg_local.h"
#include "ova_live_arena_displays.inc"

cg_t cg;
cgs_t cgs;

qboolean CG_IsTeamGametype(void) { return qtrue; }
void QDECL Com_Printf(const char *text, ...) { (void)text; }
void QDECL Com_Error(int code, const char *text, ...) {
    (void)code; (void)text;
    abort();
}

int main(void) {
    const char *names[] = {"Amber", "Observer", "Blue", "Invalid", "Copper", "Azure", "Coral"};
    const int count = sizeof(names) / sizeof(names[0]);
    int i;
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
    OVA_UpdateArenaDisplay();
    assert(!strcmp(ovaDisplayRows[0], "LIVE ARENA"));
    cg.time += OVA_DISPLAY_PAGE_MS;
    OVA_UpdateArenaDisplay();
    assert(!strcmp(ovaDisplayRows[0], "TEAM SCOREBOARD"));
    assert(strstr(ovaDisplayRows[1], "4 PLAYERS") && strstr(ovaDisplayRows[2], "1 PLAYER  "));
    cg.time += OVA_DISPLAY_PAGE_MS;
    OVA_UpdateArenaDisplay();
    assert(!strcmp(ovaDisplayRows[0], "PLAYER SCORES 1/3"));
    assert(strstr(ovaDisplayRows[1], "Amber") && strstr(ovaDisplayRows[2], "Blue"));
    cg.time += OVA_DISPLAY_PAGE_MS;
    OVA_UpdateArenaDisplay();
    assert(!strcmp(ovaDisplayRows[0], "PLAYER SCORES 2/3"));
    assert(strstr(ovaDisplayRows[1], "Copper") && strstr(ovaDisplayRows[2], "Azure"));
    cg.time += OVA_DISPLAY_PAGE_MS;
    OVA_UpdateArenaDisplay();
    assert(!strcmp(ovaDisplayRows[0], "PLAYER SCORES 3/3"));
    assert(strstr(ovaDisplayRows[1], "Coral") && !ovaDisplayRows[2][0]);
    cg.time += OVA_DISPLAY_PAGE_MS;
    OVA_UpdateArenaDisplay();
    assert(!strcmp(ovaDisplayRows[0], "LIVE ARENA"));
    // Replay seeks select by epoch, independent of the live page cursor.
    cg.replayPlayback = qtrue;
    cg.time = 4 * OVA_DISPLAY_PAGE_MS;
    OVA_UpdateArenaDisplay();
    assert(!strcmp(ovaDisplayRows[0], "PLAYER SCORES 3/3"));
    cg.time = 2 * OVA_DISPLAY_PAGE_MS;
    OVA_UpdateArenaDisplay();
    assert(!strcmp(ovaDisplayRows[0], "PLAYER SCORES 1/3"));
    return 0;
}
