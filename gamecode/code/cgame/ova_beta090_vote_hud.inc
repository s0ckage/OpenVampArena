/* The ballot already publishes its counts through configstrings. Only
 * rebuild the display cache when the server changes the proposal or totals. */
static void OVA_DrawVoteNotice(int x, const char *proposal, int yes, int no, qboolean teamVote, qboolean changed, const ovaPreparedName_t *caller, qboolean preview) {
    static struct {
        char title[256], totals[64];
        float titleCell;
    } cache[3];
    const char *prefix = "Pre-round countdown: ";
    const int index = preview ? 2 : teamVote ? 1 : 0;
    char line[64];
    const ovaPreparedName_t *name = caller && caller->width ? caller : NULL;
    vec4_t white = {1,1,1,1}, back = {0,0,0,.60f};
    if (changed || !cache[index].totals[0]) {
        OVA_TextPlain(cache[index].title, sizeof(cache[index].title), proposal);
        if (!Q_strncmp(cache[index].title, prefix, strlen(prefix))) {
            int seconds = atoi(cache[index].title + strlen(prefix));
            Com_sprintf(cache[index].title, sizeof(cache[index].title), "Preround counter %i sec", seconds);
        }
        Com_sprintf(cache[index].totals, sizeof(cache[index].totals), "YES: %i   NO: %i", yes, no);
        /* Keep a full player name visible in move, kick and team-leader votes. */
        cache[index].titleCell = Com_Clamp(4.0f, 6.0f, 240.0f / MAX(1, CG_UnicodeStrlen(cache[index].title)));
    }
    if (!preview && (cg.showScores || CG_OVAPresentationActive() || (cg.snap && cg.snap->ps.pm_type == PM_INTERMISSION))) {
        CG_FillRect(x - 4, 0, 248, name ? 33 : 22, back);
        CG_DrawUnicodeStringExtFloat(x, 0, cache[index].title, white, qtrue, qtrue, cache[index].titleCell, 10, (int)(240.0f / cache[index].titleCell));
        CG_DrawStringExt(x, 11, cache[index].totals, white, qtrue, qtrue, 6, 10, 40);
        if (name) CG_DrawFrozenName(x,22,name,white,6,10,40);
        return;
    }
    CG_FillRect(x - 4, 84, 248, name ? 61 : 50, back);
    CG_DrawUnicodeStringExtFloat(x, 86, cache[index].title, white, qtrue, qtrue, cache[index].titleCell, 11, (int)(240.0f / cache[index].titleCell));
    CG_DrawStringExt(x, 98, cache[index].totals, white, qtrue, qtrue, 6, 11, 40);
    Com_sprintf(line, sizeof(line), "%s: YES", OVA_BindingHint(teamVote ? OVA_HINT_TEAMYES : OVA_HINT_YES));
    CG_DrawStringExt(x, 110, line, white, qtrue, qtrue, 6, 11, 40);
    Com_sprintf(line, sizeof(line), "%s: NO", OVA_BindingHint(teamVote ? OVA_HINT_TEAMNO : OVA_HINT_NO));
    CG_DrawStringExt(x, 122, line, white, qtrue, qtrue, 6, 11, 40);
    if (name) CG_DrawFrozenName(x,133,name,white,6,11,40);
}
