/* Only successful authoritative round start/end change this state.
 * Timer messages, ready changes and warmup rescheduling cannot clear it. */
void OVA_SendVisualRoundState(int clientNum, qboolean refresh) {
    const char *status;

    if (g_gametype.integer != GT_ELIMINATION) return;
    status = va("ova_visualround %i %i", level.ovaVisualRoundId, level.ovaVisualRoundActive);
    if (refresh) {
        trap_OVA_SendClientTelemetry(clientNum, status);
    } else {
        trap_SendServerCommand(clientNum, status);
    }
}
static void OVA_StartVisualRound(void) {
    if (g_gametype.integer != GT_ELIMINATION) return;
    if(level.ovaVisualRoundActive)return;
    /* Existing per-map epoch identifies attempts, including repeated null rounds. */
    level.ovaVisualRoundId++;
    level.ovaVisualRoundActive = qtrue;
    OVA_SendVisualRoundState(-1, qfalse);
}
static void OVA_EndVisualRound(void) {
    if (!level.ovaVisualRoundActive) return;
    OVA_RosterMatchClock(qfalse);
    level.ovaVisualRoundActive = qfalse;
    OVA_SendVisualRoundState(-1, qfalse);
}
