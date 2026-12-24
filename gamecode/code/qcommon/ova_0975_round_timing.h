#ifndef OVA_0975_ROUND_TIMING_H
#define OVA_0975_ROUND_TIMING_H

#define OVA_BALANCE_LOCK_WINS 5
/* The stored pose/event format is fixed, even when an operator shortens
 * or extends the panel. Standalone tools and older replay code use defaults. */
#define OVA_MVP_PLAYBACK_LEAD_MS 1000
#define OVA_MVP_RECORD_MS 2500
#ifdef OVA_VM_PRESENTATION
#define OVA_ROUND_MVP_MS (OVA_ENABLED(OVA_MOD_ROUND_MVP) ? ovaPolicy.roundMvpMs : 0)
#define OVA_MATCH_MVP_MS (OVA_ENABLED(OVA_MOD_MATCH_MVP) ? ovaPolicy.matchMvpMs : 0)
#define OVA_RANKED_MS (OVA_ENABLED(OVA_MOD_RANK_UI) ? ovaPolicy.rankMs : 0)
#define OVA_MATCH_INTRO_MS (ovaPolicy.introMs)
#define OVA_FINAL_SCOREBOARD_MS (ovaPolicy.scoreMs)
#else
#define OVA_ROUND_MVP_MS 2500
#define OVA_MATCH_MVP_MS 3200
#define OVA_RANKED_MS 4000
#define OVA_MATCH_INTRO_MS 1000
#define OVA_FINAL_SCOREBOARD_MS 5500
#endif
#define OVA_MATCH_PANELS_MS (OVA_MATCH_MVP_MS + OVA_RANKED_MS)
#define OVA_MATCH_REVIEW_MS (OVA_MATCH_INTRO_MS + OVA_MATCH_PANELS_MS + OVA_FINAL_SCOREBOARD_MS)
#ifdef OVA_VM_PRESENTATION
/* Let the replay worker report a selected clip before a zero-length review
 * exits the map. Both gates use the same intermission epoch and full intro. */
#define OVA_REVIEW_HOLD_MS ((OVA_ENABLED(OVA_MOD_HIGHLIGHT) && OVA_MATCH_REVIEW_MS < 250) ? 250 : OVA_MATCH_REVIEW_MS)
#endif

/* Existing packaged Treb audio. Durations rounded upward from decoded files. */
#define OVA_PREPARE_GAP_MS 250
#define OVA_PREPARE_CLIP_MS 1425
#define OVA_ROUND_CUE_GAP_MS 100
#define OVA_COUNT_THREE_CLIP_MS 508
#define OVA_COUNT_TWO_CLIP_MS 577
#define OVA_COUNT_ONE_CLIP_MS 694
#define OVA_FIGHT_CLIP_MS 781

/* Rank content, recent chat and history share a 640 x 480 reference space. */
#define OVA_RANK_CHAT_TOP 240

#endif
