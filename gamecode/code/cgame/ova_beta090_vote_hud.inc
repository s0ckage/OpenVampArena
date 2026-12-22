/* The ballot already publishes its counts through configstrings. Only
 * rebuild the display cache when the server changes the proposal or totals. */
static void OVA_DrawVoteNotice(int x, const char *proposal, int yes, int no, qboolean teamVote, qboolean changed, const ovaPreparedName_t *caller, qboolean preview) {
    static struct {
        char title[256], totals[64];
        int second, longest;
    } cache[3];
    const char *prefix = "Pre-round countdown: ";
    const int index = preview ? 2 : teamVote ? 1 : 0;
    char line[64];
    int compact, row;
    float height, step, cell, titleCell, y, start;
    const ovaPreparedName_t *name = caller && caller->width ? caller : NULL;
    vec4_t white = {1,1,1,1}, back = {0,0,0,.60f};
    if (changed || !cache[index].totals[0]) {
        OVA_TextPlain(cache[index].title, sizeof(cache[index].title), proposal);
        if (!Q_strncmp(cache[index].title, prefix, strlen(prefix))) {
            int seconds = atoi(cache[index].title + strlen(prefix));
            Com_sprintf(cache[index].title, sizeof(cache[index].title), "Preround counter %i sec", seconds);
        }
        Com_sprintf(cache[index].totals, sizeof(cache[index].totals), "YES: %i   NO: %i", yes, no);
        /* Split at a word or Unicode boundary, never inside a player name's
         * multibyte character. Bound pathological server text to two lines. */
        cache[index].second = 0;
        cache[index].longest = CG_UnicodeStrlen(cache[index].title);
        if (cache[index].longest > 40) {
            char *title = cache[index].title;
            const char *p = title, *space = NULL;
            int n;
            for (n=0; *p && n<40; n++) {
                if (*p==' ' && n>=20) space=p;
                OVA_TextScalar(&p);
            }
            if (space) {
                title[space-title]=0;
                cache[index].second=space-title+1;
            } else if (*p) {
                char tail[256];
                Q_strncpyz(tail,p,sizeof(tail));
                title[p-title]=0;
                cache[index].second=p-title+1;
                if (cache[index].second < sizeof(cache[index].title))
                    Q_strncpyz(title+cache[index].second,tail,sizeof(cache[index].title)-cache[index].second);
                else cache[index].second=0;
            }
            cache[index].longest=MAX(CG_UnicodeStrlen(title),CG_UnicodeStrlen(title+cache[index].second));
        }
    }
    compact = !preview && (cg.showScores || CG_OVAPresentationActive() ||
        (cg.snap && cg.snap->ps.pm_type == PM_INTERMISSION));
    height = compact ? 12 : 13;
    step = height+1;
    start = compact ? 0 : 77;
    cell = CG_HeightToWidth(height*.5f);
    titleCell = MIN(cell,240.0f / MAX(1,MIN(48,cache[index].longest)));
    row = (compact ? 2 : 4) + (name ? 1 : 0) + (cache[index].second ? 1 : 0);
    CG_FillRect(x-4,start,248,row*step+4,back);
    y=start+2;
    CG_DrawStringExtFloat(x,y,cache[index].title,white,qtrue,qtrue,titleCell,height,48);
    if (cache[index].second) {
        y+=step;
        CG_DrawStringExtFloat(x,y,cache[index].title+cache[index].second,white,qtrue,qtrue,titleCell,height,48);
    }
    y+=step;
    CG_DrawStringExtFloat(x,y,cache[index].totals,white,qtrue,qtrue,cell,height,36);
    if (!compact) {
        Com_sprintf(line, sizeof(line), "%s: YES", OVA_BindingHint(teamVote ? OVA_HINT_TEAMYES : OVA_HINT_YES));
        y+=step;
        CG_DrawStringExtFloat(x,y,line,white,qtrue,qtrue,cell,height,36);
        Com_sprintf(line, sizeof(line), "%s: NO", OVA_BindingHint(teamVote ? OVA_HINT_TEAMNO : OVA_HINT_NO));
        y+=step;
        CG_DrawStringExtFloat(x,y,line,white,qtrue,qtrue,cell,height,36);
    }
    if (name) CG_DrawFrozenName(x,y+step,name,white,MIN(cell,240.0f/name->width),height,OVA_NAME_VISIBLE_LIMIT);
}
