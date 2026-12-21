/* Shared spawn-time classification. Pool capacities are provisional safety
 * bounds; acceptance requires measured 8v8 and warmup load, not compilation. */
#ifndef OVA_VISUAL_POLICY_H
#define OVA_VISUAL_POLICY_H
#define OVA_MARK_WARMUP_CAPACITY 16384
#define OVA_MARK_ROUND_CAPACITY 32768
#define OVA_MARK_TRANSIENT_CAPACITY 1024
#define OVA_PHYSICAL_WARMUP_CAPACITY 4096
#define OVA_PHYSICAL_ROUND_CAPACITY 16384
#define OVA_WARMUP_HISTORY_MS 180000
#define OVA_ARENA_WARMUP_EFFECT_MS 15000
#define OVA_ARENA_WARMUP_CORPSE_MS 10000
#define OVA_ENERGY_GLOW_MS 1500
#define OVA_CLUSTER_LIMIT 65536
#define OVA_SCOPE_TRANSIENT 0
#define OVA_SCOPE_WARMUP 1
#define OVA_SCOPE_ROUND 2
typedef struct {
    int roundId;
    int completedRoundId;
    int active;
    int pendingEnd;
    unsigned int cleanups;
} ovaVisualLifecycle_t;
int OVA_VisualTransition(ovaVisualLifecycle_t *state,int id,int active);
int OVA_VisualSpawnScope(const ovaVisualLifecycle_t *state,int transient);
int OVA_VisualCleanupComplete(ovaVisualLifecycle_t *state);
#endif
