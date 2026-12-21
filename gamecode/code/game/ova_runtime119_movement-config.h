/* Shared resolved movement descriptor. No playerstate/event wire changes.
 * Absent descriptor means legacy server; callers preserve the old fields. */
#define OVA_MOVE_REVISION "ova-movement.4-floor-rocket-lift"
#define OVA_MOVE_EDGE_JUMP 1
#define OVA_MOVE_EDGE_DUCK 2
typedef struct {
    int valid,style,classic,official,edgeMask;
} ovaMovementConfig_t;
int OVA_UseVampMovementBoost(int mode,const ovaMovementConfig_t *config);
int OVA_MoveToggle(int value,int inherited);
void OVA_MoveDecode(const char *text,ovaMovementConfig_t *out);
void OVA_MoveApply(pmove_t *movement,const ovaMovementConfig_t *config);
