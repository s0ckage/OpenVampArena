/* Numeric, versioned presentation contract, shared by game, cgame and replay.
 * No implicit ABI over the wire. Only the server constructs the policy. */
#ifndef OVA_MODULE_POLICY_H
#define OVA_MODULE_POLICY_H
#define OVA_MOD_ROUND_MVP 1
#define OVA_MOD_MATCH_MVP 2
#define OVA_MOD_HIGHLIGHT 4
#define OVA_MOD_POTM 8
#define OVA_MOD_SERIES 16
#define OVA_MOD_RANK_UI 32
#define OVA_MOD_ELO_UI 64
#define OVA_MOD_STATS_UI 128
#define OVA_MOD_BALANCE_UI 256
#define OVA_MOD_RANKING 512
#define OVA_MOD_CUES 1024
#define OVA_MOD_ALL 2047
#define OVA_BOARD_SCORE 1
#define OVA_BOARD_KD 2
#define OVA_BOARD_DAMAGE 4
#define OVA_BOARD_WEAPON 8
#define OVA_BOARD_MVP 16
#define OVA_BOARD_PING 32
#define OVA_BOARD_ALL 63
#define OVA_ACC_ALL 7
typedef struct {
    int flags, roundMvpMs, matchMvpMs, rankMs, introMs, scoreMs;
    int board, accuracy;
} ovaModulePolicy_t;
#define OVA_POLICY_DEFAULT { OVA_MOD_ALL, 2500, 3200, 4000, 1000, 5500, OVA_BOARD_ALL, OVA_ACC_ALL }
extern ovaModulePolicy_t ovaPolicy;
#define OVA_ENABLED(bit) ((ovaPolicy.flags & (bit)) != 0)
#endif
