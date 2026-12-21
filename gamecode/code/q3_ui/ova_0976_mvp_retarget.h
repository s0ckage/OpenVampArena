#ifndef OVA_0976_MVP_RETARGET_H
#define OVA_0976_MVP_RETARGET_H
/* Cosmetic poses only. Resolve native frames to the existing animation ID and
 * normalized phase, then prepare target-model frames once at presentation.
 * Never change the saved file, events, playerState or per-frame movement. */
static qboolean OVA_MvpAnimationOwnsFrame(const animation_t *anim, int frame) {
    return anim->firstFrame >= 0 && anim->firstFrame < 1024 &&
        anim->numFrames > 0 && anim->numFrames <= 1024 - anim->firstFrame &&
        frame >= anim->firstFrame && frame - anim->firstFrame < anim->numFrames;
}
static qboolean OVA_MvpRetargetFrame(int *out,int frame,qboolean lower,int requested,
    const animation_t *source,const animation_t *target) {
    int i,phase,offset,result=-1;const animation_t *a,*b;
    /* Older V3 recordings can label the last frame of a sequence with the
     * next sequence's ID. Use the checked legacy mapping only when that ID
     * cannot own the frame. Ambiguous source ranges still fail closed. */
    if (requested >= 0 && requested < MAX_ANIMATIONS &&
        !OVA_MvpAnimationOwnsFrame(&source[requested], frame)) {
        requested = -1;
    }
    for(i=0;i<MAX_ANIMATIONS;i++) {
        qboolean part=lower?(i<=BOTH_DEAD3 || (i>=LEGS_WALKCR && i<=LEGS_TURN)):
            (i<=TORSO_STAND2 || (i>=TORSO_GETFLAG && i<=TORSO_NEGATIVE));
        if(!part || (requested>=0 && requested!=i))continue;a=&source[i];b=&target[i];
        if(!OVA_MvpAnimationOwnsFrame(a, frame))continue;
        if(b->firstFrame<0 || b->firstFrame>=1024 || b->numFrames<1 || b->numFrames>1024-b->firstFrame)return qfalse;
        offset=frame-a->firstFrame;phase=a->reversed?a->numFrames-1-offset:offset;
        offset=a->numFrames>1?(phase*(b->numFrames-1)+(a->numFrames-1)/2)/(a->numFrames-1):0;
        if(b->reversed)offset=b->numFrames-1-offset;
        offset=b->firstFrame+offset;
        /* Legacy frame-only clips cannot disambiguate shared frame ranges.
         * Preserve identical mappings; never guess a different target pose. */
        if(result>=0 && result!=offset)return qfalse;
        result=offset;
    }
    if(result<0)return qfalse;*out=result;return qtrue;
}
static qboolean OVA_MvpRetargetPose(ovaMvpPose_t *out,const ovaMvpPose_t *input,
    const animation_t *source,const animation_t *target,const ovaMvpAnimations_t *ids) {
    ovaMvpPose_t result;ovaMvpPoseFrame_t frame;int i,taunt;
    if(!out || !input || !source || !target)return qfalse;
    for(i=0;i<OVA_MVP_POSE_FRAMES;i++) {
        OVA_MvpPoseUnpack(&frame,input->frames[i]);
        if(!OVA_MvpRetargetFrame(&frame.legsFrame,frame.legsFrame,qtrue,ids&&ids->valid?ids->index[2*i]:-1,source,target))return qfalse;
        taunt=OVA_MvpTauntId(ids,i);
        if(taunt) {
            if(frame.torsoFrame*OVA_MVP_TAUNT_PHASE_STEP >= OVA_MvpTauntDuration(taunt)) return qfalse;
        } else if(!OVA_MvpRetargetFrame(&frame.torsoFrame,frame.torsoFrame,qfalse,
            ids&&ids->valid?ids->index[2*i+1]:-1,source,target))return qfalse;
        OVA_MvpPosePack(result.frames[i],&frame);
    }
    *out=result;return qtrue;
}
#endif
