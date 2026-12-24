/* Use the same round baselines and completed-match sums as Match MVP.
 * Cache only sent snapshots. A backlogged connection can receive the latest
 * state on a later HUD update without adding another reliable command. */
#define OVA_ACCURACY_COLUMNS 3
typedef struct {
    int subject, entered, matchStart;
    unsigned int matchEpoch;
    int counts[WP_NUM_WEAPONS - 1][OVA_ACCURACY_COLUMNS][2];
} ovaAccuracyWindow_t;

static void OVA_AccuracyWindow(int subject, ovaAccuracyWindow_t *state) {
    const gclient_t *client = &level.clients[subject];
    const int record = ovaMatchMvpSlots[subject];
    const ovaMatchMvpPlayer_t *match = record >= 0 ? &ovaMatchMvpPlayers[record] : NULL;
    /* The round snapshot stays in the original slot when a player reconnects.
     * The record check rejects snapshots from other players or older rounds. */
    const int roundSlot = match ? match->accuracyRoundSlot : subject;
    const ovaRoundPlayer_t *round = &ovaRoundPlayers[roundSlot];
    const gclient_t *roundClient = &level.clients[roundSlot];
    const qboolean live = match && ovaMatchMvpOpen && round->playing &&
        ovaMatchMvpRoundRecords[roundSlot] == record;
    int w;

    state->subject = subject;
    state->entered = client->pers.enterTime;
    state->matchStart = level.startTime;
    state->matchEpoch = ovaAccuracyMatchEpoch;
    for (w = 1; w < WP_NUM_WEAPONS; ++w) {
        int (*counts)[2] = state->counts[w - 1];
        int shots = 0, hits = 0;
        if (live) {
            shots = round->frozen ? round->shotsByWeapon[w] :
                OVA_StatDelta(roundClient->accuracy[w][0], round->baseAccuracy[w][0]);
            hits = round->frozen ? round->hitsByWeapon[w] :
                MIN(shots, OVA_StatDelta(roundClient->accuracy[w][1], round->baseAccuracy[w][1]));
        }
        /* Keep the current life visible during MVP playback. The round
         * aggregation closes before the next playable spawn. */
        counts[0][0] = OVA_StatDelta(client->accuracy[w][0], client->pers.ovaAccuracySpawnBase[w][0]);
        counts[0][1] = MIN(counts[0][0],
            OVA_StatDelta(client->accuracy[w][1], client->pers.ovaAccuracySpawnBase[w][1]));
        if (match && ovaAccuracyCompletedRound && match->lastAccuracyRound == ovaAccuracyCompletedRound) {
            counts[1][0] = match->lastWeaponShots[w];
            counts[1][1] = match->lastWeaponHits[w];
        }
        counts[2][0] = OVA_MatchAdd(match ? match->weaponShots[w] : 0, shots);
        counts[2][1] = OVA_MatchAdd(match ? match->weaponHits[w] : 0, hits);
        if (!(ovaPolicy.accuracy & 1)) counts[0][0]=counts[0][1]=0;
        if (!(ovaPolicy.accuracy & 2)) counts[1][0]=counts[1][1]=0;
        if (!(ovaPolicy.accuracy & 4)) counts[2][0]=counts[2][1]=0;
    }
}

static void OVA_UpdateAccuracyWindows(void) {
    static ovaAccuracyWindow_t sent[MAX_CLIENTS];
    static int entered[MAX_CLIENTS];
    static qboolean valid[MAX_CLIENTS];
    static ovaAccuracyWindow_t subjects[MAX_CLIENTS];
    qboolean prepared[MAX_CLIENTS];
    int id;

    if (g_gametype.integer != GT_ELIMINATION || !ovaPolicy.accuracy) return;
    memset(prepared, 0, sizeof(prepared));
    for (id = 0; id < level.maxclients; ++id) {
        const gclient_t *client = &level.clients[id];
        const ovaAccuracyWindow_t *state;
        char packet[MAX_STRING_CHARS], row[80];
        int subject, w;

        if ((!client->pers.ovaAccuracyOpen && client->pers.ovaAccuracySubscribedUntil <= level.time) ||
            client->pers.connected != CON_CONNECTED ||
            (g_entities[id].r.svFlags & SVF_BOT)) {
            valid[id] = qfalse;
            continue;
        }
        subject = OVA_AccuracySubject(id);
        state = &subjects[subject];
        if (!prepared[subject]) {
            memset(&subjects[subject], 0, sizeof(subjects[subject]));
            OVA_AccuracyWindow(subject, &subjects[subject]);
            prepared[subject] = qtrue;
        }
        if (valid[id] && entered[id] == client->pers.enterTime &&
            OVA_RankEqual(state, &sent[id], sizeof(*state))) continue;

        Com_sprintf(packet, sizeof(packet), "ova_acc3 %i", state->subject);
        for (w = 0; w < WP_NUM_WEAPONS - 1; ++w) {
            const int (*counts)[2] = state->counts[w];
            Com_sprintf(row, sizeof(row), " %i %i %i %i %i %i",
                counts[0][0], counts[0][1], counts[1][0], counts[1][1], counts[2][0], counts[2][1]);
            Q_strcat(packet, sizeof(packet), row);
        }
        if (trap_OVA_SendClientTelemetry(id, packet)) {
            sent[id] = *state;
            entered[id] = client->pers.enterTime;
            valid[id] = qtrue;
        }
    }
}
