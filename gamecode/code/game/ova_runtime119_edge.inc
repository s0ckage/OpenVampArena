/* Runtime119.13: shared prediction/server low-lip interaction.
 * Hull clearance and support only; never consult view angles or move input.
 * The networked latch lives in playerState, so prediction rollback restores it.
 * No position correction: the ordinary swept movement advances the player.
 */
#define OVA_EDGE_REACH 12.0f
#define OVA_EDGE_PROBE_REACH 13.0f /* covers 22.5-degree gaps between probes */
#define OVA_EDGE_RISE (STEPSIZE + 2.0f)
#define OVA_EDGE_TOP_OVERLAP 2.0f
/* A small riser is ordinary step geometry, not a full-height edge launch.
 * Reuse the common step scale; keep the established response for real ledges.
 * Also rejects shallow catches on the far lip of a floor opening. */
#define OVA_EDGE_MIN_RISE (STEPSIZE * 0.5f)
/* Phase A owner target 2026-10-20: relative to the captured current build,
 * Vamp Jump gains30% platform-relative height and Vamp Duck loses half.
 * Classic response is unchanged. Race follows its selected movement profile.
 * Ordinary movement, collision sensor/latch and weapon impulses stay shared. */
static float PM_OpenVampArenaEdgeVertical(float before, qboolean jump, float rise) {
    float heightScale=1.3875f; /* Captured pre-correction platform-relative height. */
    float target,actionScale,normal=pm->ovaQlPhysics?275.0f:JUMP_VELOCITY;
    qboolean classic=pm->ovaMovementValid?pm->ovaClassicMovement:pm->ovaVanilla;
    float extraRise = jump ? 28.0f : 0.0f;
    if(classic)jump=qfalse;
    /* Owner Phase A: Vamp Jump +30% HEIGHT, Vamp Duck half HEIGHT.
     * Keep both Classic inputs, support-rise compensation, horizontal motion,
     * normal jump and any stronger incoming Jump ascent unchanged. */
    actionScale=classic?1.0f:jump?(3.0f*1.35252f):.5f;
    target=sqrt(normal*normal*actionScale*heightScale+2.0f*pm->ps->gravity*(rise + extraRise));
    return jump && before>target ? before : target;
}

static qboolean PM_OpenVampArenaEdgeAssistWithApproach(const vec3_t approachVelocity,const trace_t *contact) {
    static const float probes[8][2] = {
        {1,0},{0.70710678f,0.70710678f},{0,1},{-0.70710678f,0.70710678f},
        {-1,0},{-0.70710678f,-0.70710678f},{0,-1},{0.70710678f,-0.70710678f}
    };
    trace_t wallTrace, riseTrace, clearTrace, floorTrace, supportTrace;
    vec3_t direction, ahead, raised, raisedAhead, down, delta, support, supportDown;
    qboolean wantsJump, wantsDuck, used, riseChecked, bevelContact, checkJumpStep;
    float gap, before, riseLimit, minimumRise;
    int i, traces, groundBefore;

    /* Neutral direction input cannot sweep into a wall after the collision
     * solver removes the normal velocity. Accept only hull contact with a
     * verified lip on this path; moving approaches still use StepSlide. */
    qboolean hullProbe = contact == NULL;
    if (!(pm->pmove_ratflags & RAT_EDGEASSIST)) return qfalse;
    if (pm->ovaQlPhysics && !contact && !PM_OpenVampArenaEdgeStepReady()) return qfalse;
    if (pm->ovaQlPhysics && contact && contact->fraction == 1.0f) return qfalse;
    if (pm->ps->groundEntityNum != ENTITYNUM_NONE || pml.walking) return qfalse;
    /* Owner .06: Jump and Duck may catch a lip only during ascent. Check
     * the incoming substep, not a frame-counted grace period. Gravity may
     * cross zero within that same official collision substep. Legacy custom
     * physics retains its second post-slide ascent guard. A falling incoming
     * velocity cannot become eligible by clipping against a bevel.
     * Exact zero (including -0) and NaN fail closed; no new speed threshold. */
    if (!(approachVelocity[2] > 0.0f) ||
        (!pm->ovaQlPhysics && !(pm->ps->velocity[2] > 0.0f))) return qfalse;
    wantsJump = pm->cmd.upmove >= 10;
    wantsDuck = pm->cmd.upmove < -10;
    if(pm->ovaMovementValid) {
        wantsJump=wantsJump && (pm->ovaEdgeMask&1);
        wantsDuck=wantsDuck && (pm->ovaEdgeMask&2);
    }
    used = (pm->ps->stats[STAT_EXTFLAGS] & EXTFL_EDGEASSIST_USED) != 0;
    /* Once triggered, crossing the gaps between stair risers must not rearm
     * another airborne impulse. The shared grounded transition clears this
     * networked bit, so prediction and authority agree without a private timer. */
    if (used || (!wantsJump && !wantsDuck)) return qfalse;

    /* A supported normal-height step encountered during a grounded jump
     * uses StepSlide and the ordinary jump chain. Preserve independent
     * EdgeDuck, water exit, knockback, and independent ascent. */
    checkJumpStep = wantsJump && PM_OvaQlJumpPhysics() &&
        pm->ps->stats[STAT_JUMPTIME] > 0 &&
        !(pm->ps->pm_flags & (PMF_TIME_WATERJUMP | PMF_TIME_KNOCKBACK));

    riseLimit=pm->ovaQlPhysics?OVA_QL_STEP_HEIGHT:OVA_EDGE_RISE;
    minimumRise=pm->ovaQlPhysics?0.0f:OVA_EDGE_MIN_RISE;
    riseChecked = qfalse;
    traces = 0;
    VectorCopy(pm->ps->origin, raised);
    raised[2] += riseLimit;
    for (i = 0; i < 8; i++) {
        VectorSet(direction, probes[i][0], probes[i][1], 0);
        VectorMA(pm->ps->origin, OVA_EDGE_PROBE_REACH, direction, ahead);
        pm->trace(&wallTrace, pm->ps->origin, pm->mins, pm->maxs, ahead, pm->ps->clientNum, pm->tracemask);
        traces++;
        if (wallTrace.allsolid || wallTrace.startsolid || wallTrace.fraction == 1.0f) continue;
        /* Players obstruct normal movement, but are not map ledges.
         * Keep the collision mask intact; reject only this Edge candidate. */
        if (wallTrace.entityNum >= 0 && wallTrace.entityNum < MAX_CLIENTS) continue;
        if (fabs(wallTrace.plane.normal[2]) > 0.25f) continue;
        VectorSet(direction, -wallTrace.plane.normal[0], -wallTrace.plane.normal[1], 0);
        if (VectorNormalize(direction) < 0.1f) continue;
        /* A nearby riser alone is not a crossing: approach its outward
         * normal with actual XY motion. Numeric epsilon rejects parallel
         * roundoff; no view/input direction, new state or speed bonus. */
        if (contact && DotProduct(approachVelocity,direction) <= 0.01f) continue;
        /* Match the actual swept world/mover contact, including timed
         * knockback which restores primal velocity after clipping. */
        if(pm->ovaQlPhysics && contact && (wallTrace.entityNum!=contact->entityNum ||
            !VectorCompare(wallTrace.plane.normal,contact->plane.normal) ||
            wallTrace.plane.dist!=contact->plane.dist))continue;
        VectorSubtract(wallTrace.endpos, pm->ps->origin, delta);
        gap = DotProduct(delta, direction);
        if (hullProbe && gap > 0.125f && (pm->ovaQlPhysics || DotProduct(approachVelocity,direction)<=0.01f)) continue;
        if (gap < -0.125f || gap > OVA_EDGE_REACH + 0.125f) continue;
        if (!riseChecked) {
            pm->trace(&riseTrace, pm->ps->origin, pm->mins, pm->maxs, raised, pm->ps->clientNum, pm->tracemask);
            traces++;
            riseChecked = qtrue;
        }
        if (riseTrace.allsolid || riseTrace.startsolid || riseTrace.fraction < 1.0f) return qfalse;
        VectorMA(raised, gap + OVA_EDGE_TOP_OVERLAP, direction, raisedAhead);
        pm->trace(&clearTrace, raised, pm->mins, pm->maxs, raisedAhead, pm->ps->clientNum, pm->tracemask);
        traces++;
        if (clearTrace.allsolid || clearTrace.startsolid || clearTrace.fraction < 1.0f) continue;
        VectorCopy(raisedAhead, down);
        down[2] -= riseLimit + OVA_EDGE_TOP_OVERLAP;
        pm->trace(&floorTrace, raisedAhead, pm->mins, pm->maxs, down, pm->ps->clientNum, pm->tracemask);
        traces++;
        if (floorTrace.allsolid || floorTrace.startsolid || floorTrace.fraction == 1.0f) continue;
        /* Players obstruct normal movement, but are not map ledges.
         * Keep the collision mask intact; reject only this Edge candidate. */
        if (floorTrace.entityNum >= 0 && floorTrace.entityNum < MAX_CLIENTS) continue;
        if (floorTrace.plane.normal[2] < MIN_WALK_NORMAL) continue;
        if (floorTrace.endpos[2] <= pm->ps->origin[2] + minimumRise ||
            floorTrace.endpos[2] > pm->ps->origin[2] + riseLimit) continue;

        /* Measured QL: a supported ordinary step is not an Edge impulse,
         * including pad ascent with no previous grounded jump.
         * A steep bevel on an ordinary step is not a vertical ledge.
         * Inspect real support behind this wall contact before applying a
         * full Edge impulse. Preserve true vertical faces and higher ledges;
         * do not cap jump/RJ velocity or change the accepted Edge strength. */
        bevelContact = fabs(wallTrace.plane.normal[2]) > 0.001f;
        if (!bevelContact) {
            /* At the exact bottom corner the axial brush plane may win
             * the trace tie. A small raised hull probe distinguishes the
             * adjoining bevel from a genuinely vertical ledge. */
            VectorCopy(pm->ps->origin, support);
            VectorCopy(ahead, supportDown);
            support[2] += 0.125f;
            supportDown[2] += 0.125f;
            pm->trace(&supportTrace, support, pm->mins, pm->maxs, supportDown,
                pm->ps->clientNum, pm->tracemask);
            traces++;
            bevelContact = !supportTrace.allsolid && !supportTrace.startsolid &&
                supportTrace.fraction < 1.0f &&
                fabs(supportTrace.plane.normal[2]) > 0.001f &&
                fabs(supportTrace.plane.normal[2]) <= 0.25f;
        }
        if (bevelContact || checkJumpStep || pm->ovaQlPhysics) {
            VectorMA(wallTrace.endpos, -OVA_EDGE_TOP_OVERLAP, direction, support);
            VectorCopy(support, supportDown);
            supportDown[2] -= riseLimit + OVA_EDGE_TOP_OVERLAP;
            pm->trace(&supportTrace, support, pm->mins, pm->maxs, supportDown,
                pm->ps->clientNum, pm->tracemask);
            traces++;
            if (!supportTrace.allsolid && !supportTrace.startsolid &&
                supportTrace.fraction < 1.0f && supportTrace.plane.normal[2] >= MIN_WALK_NORMAL &&
                floorTrace.endpos[2] - supportTrace.endpos[2] <=
                    ((checkJumpStep || pm->ovaQlPhysics) ? OVA_QL_STEP_HEIGHT : STEPSIZE) + 0.125f) continue;
        }

        /* Official geometry is only a candidate. Commit the event/impulse
         * after the ordinary swept step actually finds walkable support.
         * A failed step must not spend the latch or manufacture a launch. */
        if(pm->ovaQlPhysics && !hullProbe)return qtrue;

        /* ENTER: valid hull geometry; input selects Jump or Duck.
         * TRIGGER consumes the airborne assist until grounded LEAVE/rearm.
         * Released/tapped/held input cannot stack another airborne boost. */
        before = pm->ps->velocity[2];
        groundBefore = pm->ps->groundEntityNum;
        pm->ps->stats[STAT_EXTFLAGS] |= EXTFL_EDGEASSIST_USED;
        if (pm->ovaQlPhysics) pm->ps->stats[STAT_EDGEJUMPTIME] = OVA_QL_EDGE_RECOVERY;
        pm->ps->velocity[2] = PM_OpenVampArenaEdgeVertical(before,wantsJump,
            floorTrace.endpos[2]-pm->ps->origin[2]);
        pm->ps->groundEntityNum = ENTITYNUM_NONE;
        pml.walking = pml.groundPlane = qfalse;
        if (wantsJump) pm->ps->pm_flags |= PMF_JUMP_HELD;
        PM_AddEvent(EV_JUMP);
        PM_ForceLegsAnim(LEGS_JUMP);
        if (pm->debugLevel >= 2) {
            Com_Printf("EDGE_TRIGGER action=%s gap=%.3f probe=%d traces=%d pre_vz=%.3f post_vz=%.3f ground=%d/%d\n",
                wantsJump ? "JUMP" : "DUCK", gap, i, traces, before, pm->ps->velocity[2], groundBefore, pm->ps->groundEntityNum);
        }
        return qtrue;
    }
    /* No valid edge. A spent assist stays latched across stair-riser gaps;
     * Pmove rearms it on genuine walkable ground contact. */
    return qfalse;
}

static qboolean PM_OpenVampArenaEdgeAssist(void) {
    return PM_OpenVampArenaEdgeAssistWithApproach(pm->ps->velocity,NULL);
}

/* Called after an actual swept collision, before the generic step-up path.
 * Catches a lip reached within a high-speed substep without looking ahead
 * or forcing the player onto its top. */
qboolean PM_OpenVampArenaEdgeAfterSlide(const vec3_t approachVelocity,const trace_t *contact) {
    /* Official profiles decide at real step support, never by a reach probe. */
    if(pm->ovaQlPhysics)return qfalse;
    /* SlideMove has already clipped the wall-normal velocity. The incoming
     * movement interval proves approach; no saved state, input/view inference
     * or restoration of blocked horizontal speed is needed. */
    return PM_OpenVampArenaEdgeAssistWithApproach(approachVelocity,contact);
}

/* Observe a ledge crossed during a collision-free movement interval. The old
 * endpoint-only sensor can step completely over its valid window at125FPS.
 * Broad phase uses an expanded hull; ordinary free movement is unchanged.
 * Only a real intermediate edge event replaces the remaining free trajectory.
 * Sampling is bounded; no allocation, new jump strength, or network state. */
qboolean PM_OpenVampArenaEdgeSweep(const vec3_t start, const vec3_t velocity, qboolean gravity) {
    vec3_t end, endVelocity, broadMins, broadMaxs;
    trace_t nearby;
    float duration, elapsed, remaining;
    int i, count;
    if(pm->ovaQlPhysics)return qfalse; /* Actual collision path owns official Edge. */
    if (!(pm->pmove_ratflags & RAT_EDGEASSIST) || pml.groundPlane || pml.walking ||
        pm->ps->groundEntityNum != ENTITYNUM_NONE ||
        (pm->ps->stats[STAT_EXTFLAGS] & EXTFL_EDGEASSIST_USED) ||
        (pm->cmd.upmove < 10 && pm->cmd.upmove >= -10) ||
        (pm->ovaMovementValid && !(pm->ovaEdgeMask&(pm->cmd.upmove>=10?1:2))) ||
        !(velocity[2] > 0.0f) ||
        pml.msec <= 1) return qfalse;
    VectorCopy(pm->ps->origin,end);
    VectorCopy(pm->ps->velocity,endVelocity);
    VectorCopy(pm->mins,broadMins);VectorCopy(pm->maxs,broadMaxs);
    broadMins[0]-=OVA_EDGE_PROBE_REACH;broadMins[1]-=OVA_EDGE_PROBE_REACH;
    broadMaxs[0]+=OVA_EDGE_PROBE_REACH;broadMaxs[1]+=OVA_EDGE_PROBE_REACH;
    /* Existing sensor requires the lip to stand more than1u above the feet. */
    broadMins[2]+=1.0f;
    pm->trace(&nearby,start,broadMins,broadMaxs,end,pm->ps->clientNum,pm->tracemask);
    if(!nearby.startsolid && !nearby.allsolid && nearby.fraction==1.0f)return qfalse;
    duration=pml.frametime;
    count=pml.msec<16 ? pml.msec : 16;
    for(i=1;i<count;i++) {
        elapsed=duration*(float)i/(float)count;
        VectorMA(start,elapsed,velocity,pm->ps->origin);
        VectorCopy(velocity,pm->ps->velocity);
        if(gravity) {
            pm->ps->origin[2]-=.5f*pm->ps->gravity*elapsed*elapsed;
            pm->ps->velocity[2]-=pm->ps->gravity*elapsed;
        }
        if(PM_OpenVampArenaEdgeAssist()) {
            remaining=duration-elapsed;
            pml.frametime=remaining;
            PM_SlideMove(gravity,NULL,NULL);
            pml.frametime=duration;
            return qtrue;
        }
    }
    VectorCopy(end,pm->ps->origin);VectorCopy(endVelocity,pm->ps->velocity);
    return qfalse;
}

/* No input-direction or guessed edge-distance gate. The official path
 * evaluates the real step result; custom legacy physics keeps its old sensor. */
qboolean PM_OpenVampArenaEdgeStepReady(void) {
    qboolean jump=pm->cmd.upmove>=10,duck=pm->cmd.upmove < -10;
    int recovery=pm->ps->stats[STAT_EDGEJUMPTIME];
    if(!pm->ovaQlPhysics || !(pm->pmove_ratflags&RAT_EDGEASSIST) ||
       pm->ps->pm_type!=PM_NORMAL || pm->waterlevel>=2 || pml.walking ||
       pm->ps->groundEntityNum!=ENTITYNUM_NONE || (!pm->ovaArenaSteps && !(pm->ps->velocity[2]>0.0f)) ||
       (pm->ps->stats[STAT_EXTFLAGS]&EXTFL_EDGEASSIST_USED))return qfalse;
    if(pm->ovaMovementValid){jump=jump&&(pm->ovaEdgeMask&1);duck=duck&&(pm->ovaEdgeMask&2);}
    /* Takeoff eligibility is determined before SlideMove can clip the
     * incoming velocity upward against geometry. */
    if(jump)return PM_OVAJumpReady(recovery,pm->ovaClassicMovement) &&
        (!(pm->ps->pm_flags&PMF_JUMP_HELD) || (pm->pmove_ratflags&RAT_AUTOHOP));
    return duck && (pm->ps->pm_flags&PMF_DUCKED) && recovery==0 &&
        (!pm->ovaArenaSteps || !pml.groundPlane);
}

/* Caller has already found an upward step and real walkable map support.
 * QL distinguishes a shallow edge overlap from an ordinary supported Duck
 * step with a narrower footprint, not a threshold on the incoming VZ. */
qboolean PM_OpenVampArenaEdgeStepComplete(float incomingZ) {
    qboolean jump=pm->cmd.upmove>=10;
    if(!pm->ovaArenaSteps && !(incomingZ>0.0f))return qfalse;
    if(!jump){
        vec3_t mins,maxs,down;trace_t support;int i;
        if(!(pm->ps->velocity[2]>=0.0f))return qfalse;
        VectorCopy(pm->mins,mins);VectorCopy(pm->maxs,maxs);
        for(i=0;i<2;i++){mins[i]+=1.0f;maxs[i]-=1.0f;}
        VectorCopy(pm->ps->origin,down);down[2]-=64.0f;
        pm->trace(&support,pm->ps->origin,mins,maxs,down,pm->ps->clientNum,pm->tracemask);
        if(support.allsolid || support.startsolid || support.fraction!=1.0f)return qfalse;
    }
    pm->ps->stats[STAT_EXTFLAGS]|=EXTFL_EDGEASSIST_USED;
    pm->ps->stats[STAT_EDGEJUMPTIME]=OVA_QL_EDGE_RECOVERY;
    pm->ps->groundEntityNum=ENTITYNUM_NONE;
    pml.walking=pml.groundPlane=qfalse;
    if(jump)pm->ps->pm_flags|=PMF_JUMP_HELD;
    PM_AddEvent(EV_JUMP);
    PM_ForceLegsAnim(LEGS_JUMP);
    /* A step replaces vertical takeoff. Neither the lip height nor
     * horizontal speed supplies a second ramp impulse. Preserve stronger
     * incoming momentum, including a rocket already in flight. */
    if (incomingZ < PM_OVAJumpSpeed(pm->ps->stats[STAT_JUMPTIME]))
        pm->ps->velocity[2]=PM_OVAJumpSpeed(pm->ps->stats[STAT_JUMPTIME]);
    else pm->ps->velocity[2]=incomingZ;
    pm->ps->stats[STAT_JUMPTIME]=OVA_QL_EDGE_RECOVERY;
    if(pm->debugLevel>=2)Com_Printf("EDGE_TRIGGER action=%s step_supported=1 pre_vz=%.3f post_vz=%.3f\n",
        jump?"JUMP":"DUCK",incomingZ,pm->ps->velocity[2]);
    return qtrue;
}
