#ifndef OVA_ARENA_HIGHLIGHTS_H
#define OVA_ARENA_HIGHLIGHTS_H

/* Keep the original three fields at the front of the round message. */
enum {
    OVA_ARENA_LG,
    OVA_ARENA_RAIL,
    OVA_ARENA_HEAL,
    OVA_ARENA_MG,
    OVA_ARENA_PLASMA,
    OVA_ARENA_SHOTGUN,
    OVA_ARENA_HIGHLIGHTS
};

#define OVA_ARENA_MINIMUM_SHOTS {20, 8, 0, 25, 20, 10}
#define OVA_ARENA_NAME_GLYPHS 18
#define OVA_ARENA_NAME_BYTES (4 * OVA_ARENA_NAME_GLYPHS + 1)

enum {
    OVA_ARENA_DAMAGE = OVA_ARENA_HIGHLIGHTS,
    OVA_ARENA_MULTIFRAG,
    OVA_ARENA_BEST_COUNT
};

#define OVA_ARENA_FEATURED_ACCURACY {55, 70, 0, 45, 50, 65}
#define OVA_ARENA_FEATURED_DAMAGE 200
#define OVA_ARENA_FEATURED_FRAGS 2

typedef struct {
    int round, client, amount, attempts, nameKey;
    char name[OVA_ARENA_NAME_BYTES];
} ovaArenaBest_t;

#endif
