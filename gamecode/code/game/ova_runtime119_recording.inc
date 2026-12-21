/* One first-Fight and one final-score event per match; no per-hit work. */
static int ovaMatchRecordingPhase;
void OVA_InitMatchRecording(void){ovaMatchRecordingPhase=0;}
void OVA_StartMatchRecording(void) {
    if(g_gametype.integer!=GT_ELIMINATION || ovaMatchRecordingPhase)return;
    ovaMatchRecordingPhase=1;trap_SendServerCommand(-1,"ova_matchrecord 1");
}
void OVA_EndMatchRecording(void) {
    if(g_gametype.integer!=GT_ELIMINATION || ovaMatchRecordingPhase==2)return;
    ovaMatchRecordingPhase=2;trap_SendServerCommand(-1,"ova_matchrecord 2");
}
void OVA_SendMatchRecording(int target) {
    if(g_gametype.integer!=GT_ELIMINATION || !ovaMatchRecordingPhase)return;
    if(ovaMatchRecordingPhase==2)DeathmatchScoreboardMessageAuto(&g_entities[target]);
    trap_SendServerCommand(target,ovaMatchRecordingPhase==1?"ova_matchrecord 1":"ova_matchrecord 2");
}
