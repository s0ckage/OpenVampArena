#ifndef OVA_MVP_TAUNT_SELECTION_H
#define OVA_MVP_TAUNT_SELECTION_H
/* Weapon-only recordings need no gesture. Keep the existing fallback for
 * legacy clips with no animation metadata or only retired gestures. */
static qboolean OVA_MvpCanPresentClip(const ovaMvpAnimations_t *ids) {
    unsigned int i;
    qboolean retired = qfalse;

    if (!ids || !ids->valid) return qfalse;
    for (i = 1; i < sizeof(ids->index); i += 2) {
        const int animation = ids->index[i];
        if (animation == TORSO_GESTURE || animation == TORSO_OVA_OFFENSIVE)
            return qtrue;
        if (OVA_TAUNT_IS_ANIM(animation)) retired = qtrue;
    }
    return !retired;
}

static int OVA_MvpFallbackTaunt(int start, int id) {
    unsigned int seed = (unsigned int)start ^ ((unsigned int)id * 0x9e3779b9u);
    seed ^= seed >> 16;
    seed *= 0x7feb352du;
    seed ^= seed >> 15;
    return (seed & 1u) ? TORSO_OVA_OFFENSIVE : TORSO_GESTURE;
}
#endif
