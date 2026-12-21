/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_TAUNT_POSE_H
#define OVA_TAUNT_POSE_H
qboolean OVA_TauntLowerAllowed(qboolean active, int start, qboolean eligible,
    int *previous, qboolean *interrupted);
qboolean OVA_TauntIdleFrames(const animation_t *idle, const refEntity_t *legs);
qboolean OVA_ApplyLowerTaunt(refEntity_t *legs, const refEntity_t *torso,
    qhandle_t tauntTorso, qhandle_t lower, const animation_t *dance, int gauntletOffset);
typedef qboolean (*ovaIntegratedTauntTag_t)(orientation_t *,qhandle_t,int,int,float,unsigned,unsigned);
qboolean OVA_ApplyIntegratedTaunt(refEntity_t *legs,refEntity_t *torso,int anim,int elapsed,int duration,
    qhandle_t nativeLower,qhandle_t danceLower,ovaIntegratedTauntTag_t query);
qboolean OVA_RestoreIntegratedDanceAttachments(refEntity_t *torso,const refEntity_t *legs,
    qboolean integrated,int anim,qhandle_t nativeLower,qhandle_t nativeUpper,
    qhandle_t tauntUpper,qhandle_t danceLower,const animation_t *stance);
#ifdef OVA_TAUNT_POSE_IMPLEMENTATION
/* Reuse the existing renderer atlas and its validated tag for integrated
 * bodies. A dedicated full-body Dance takes precedence; locomotion must not
 * reactivate an interrupted Dance through the atlas. Offensive keeps gait. */
qboolean OVA_ApplyIntegratedTaunt(refEntity_t *legs,refEntity_t *torso,int anim,int elapsed,int duration,
    qhandle_t nativeLower,qhandle_t danceLower,ovaIntegratedTauntTag_t query) {
    orientation_t tag;vec3_t axis[3];int i,gesture;
    if (!query || !OVA_TAUNT_IS_ANIM(anim) || elapsed < 0 || legs->hModel != nativeLower ||
        ((anim & ~ANIM_TOGGLEBIT) == TORSO_OVA_DANCE && danceLower)) return qfalse;
    if (duration <= 0 || elapsed >= duration) return qfalse;
    gesture=OVA_TAUNT_ANIM_ID(anim)-TORSO_OVA_OFFENSIVE;
    if (duration == OVA_TAUNT_DANCE_DURATION) gesture=OVA_TAUNT_ATLAS_LOOP_DANCE;
    if (!query(&tag,legs->hModel,legs->oldframe,legs->frame,
        legs->oldframe == legs->frame ? 1.0f : 1.0f-legs->backlerp,gesture,elapsed)) return qfalse;
    legs->renderfx |= RF_OVA_INTEGRATED_TAUNT;legs->radius=gesture;legs->rotation=elapsed;
    VectorCopy(legs->origin,torso->origin);
    for (i=0;i<3;i++) VectorMA(torso->origin,tag.origin[i],legs->axis[i],torso->origin);
    MatrixMultiply(torso->axis,tag.axis,axis);MatrixMultiply(axis,legs->axis,torso->axis);
    return qtrue;
}
/* A tag-only upper counter-transforms head/weapon attachments against the
 * animated full-body lower. Once locomotion rejects that lower, its animated
 * attachment bank must also yield to the native stance. State/timers, recorded
 * animation IDs, segmented torsos and all physics remain unchanged. */
qboolean OVA_RestoreIntegratedDanceAttachments(refEntity_t *torso,const refEntity_t *legs,
    qboolean integrated,int anim,qhandle_t nativeLower,qhandle_t nativeUpper,
    qhandle_t tauntUpper,qhandle_t danceLower,const animation_t *stance) {
    if (!integrated || (anim&~ANIM_TOGGLEBIT)!=TORSO_OVA_DANCE || !danceLower ||
        !nativeUpper || !tauntUpper || legs->hModel!=nativeLower ||
        torso->hModel!=tauntUpper || stance->numFrames<=0) return qfalse;
    torso->hModel=nativeUpper;torso->oldframe=torso->frame=stance->firstFrame;
    torso->backlerp=0;return qtrue;
}
/* Cosmetic companions share the already sampled torso phase. Original gait
 * frames remain in the recording/prediction state; only submission changes. */
/* Once locomotion interrupts a full-body clip, do not snap back into a
 * different leg pose halfway through that same gesture. */
qboolean OVA_TauntLowerAllowed(qboolean active, int start, qboolean eligible,
    int *previous, qboolean *interrupted) {
    if (!active || start <= 1) { *previous = 0; *interrupted = qfalse; return qfalse; }
    if (*previous != start) { *previous = start; *interrupted = !eligible; }
    else if (!eligible) *interrupted = qtrue;
    return !*interrupted;
}
qboolean OVA_TauntIdleFrames(const animation_t *idle, const refEntity_t *legs) {
    return idle->numFrames > 0 && legs->oldframe >= idle->firstFrame &&
        legs->oldframe < idle->firstFrame + idle->numFrames &&
        legs->frame >= idle->firstFrame && legs->frame < idle->firstFrame + idle->numFrames;
}
qboolean OVA_ApplyLowerTaunt(refEntity_t *legs, const refEntity_t *torso,
    qhandle_t tauntTorso, qhandle_t lower, const animation_t *dance, int gauntletOffset) {
    int first, end;
    if (!lower || !tauntTorso || torso->hModel != tauntTorso || dance->numFrames <= 0) return qfalse;
    first = dance->firstFrame;
    end = first + dance->numFrames;
    /* Both upper weapon stances use the same independently indexed leg clip.
     * Offensive never substitutes legs. MVP can decode either upper bank
     * directly, without relying on a separately selected/current weapon. */
    if (gauntletOffset > 0 && torso->oldframe >= first + gauntletOffset &&
        torso->frame >= first + gauntletOffset) {
        first += gauntletOffset; end += gauntletOffset;
    }
    if (torso->oldframe < first || torso->oldframe >= end ||
        torso->frame < first || torso->frame >= end) return qfalse;
    legs->hModel = lower;
    legs->oldframe = torso->oldframe - first;
    legs->frame = torso->frame - first;
    legs->backlerp = torso->backlerp;
    return qtrue;
}
#endif /* implementation */
#endif
