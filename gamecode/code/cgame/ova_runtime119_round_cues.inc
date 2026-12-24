/* Reliable round cues use the announcer media already selected/registered by
 * cgame. No HUD toggle, render pass or downloaded sound path controls timing. */
static int ovaRoundCueDeadline, ovaRoundCueMask, ovaThirtySecondRound;
static int ovaFirstRoundNumber, ovaRoundSpeechUntil, ovaLastFightStamp;
static int ovaLastStandingRound,ovaLastStandingMask;
static int ovaMatchEndStamp,ovaCancelledRoundDeadline;
static void OVA_CancelRoundCues(void) {
    ovaCancelledRoundDeadline=MAX(ovaCancelledRoundDeadline,ovaRoundCueDeadline);
    ovaRoundCueMask=~0;
    cgs.ovaRoundCountdownEnd=cgs.ovaRoundFightEnd=cgs.ovaRoundNumberCue=0;
}
static const int clipMillis[4] = {
    OVA_FIGHT_CLIP_MS, OVA_COUNT_ONE_CLIP_MS, OVA_COUNT_TWO_CLIP_MS, OVA_COUNT_THREE_CLIP_MS
};
void OVA_ResetRoundCues(void) {ovaMatchEndStamp=ovaCancelledRoundDeadline=0;ovaLastStandingRound=ovaLastStandingMask=0;ovaRoundCueDeadline=ovaRoundCueMask=ovaThirtySecondRound=0;ovaFirstRoundNumber=ovaRoundSpeechUntil=ovaLastFightStamp=cgs.ovaRoundNumberCue=0;cgs.ovaRoundDrawEnd=cgs.ovaRoundDrawRound=0;}
static void OVA_PlayFight(int end,int stamp) {
    if(!end || end<=ovaCancelledRoundDeadline || stamp<end || stamp<=ovaLastFightStamp ||
       (end==ovaRoundCueDeadline && (ovaRoundCueMask&1)))return;
    ovaLastFightStamp=stamp;ovaRoundCueDeadline=end;ovaRoundCueMask|=1;
    cgs.ovaRoundCountdownEnd=0;cgs.ovaRoundFightEnd=cg.time+1000;
    if (!OVA_ENABLED(OVA_MOD_CUES)) return;
    ovaRoundSpeechUntil=cg.time+OVA_FIGHT_CLIP_MS+OVA_ROUND_CUE_GAP_MS;
    cg.soundTime=MAX(cg.soundTime,ovaRoundSpeechUntil);
    cg.rewardSoundTime=MAX(cg.rewardSoundTime,cg.soundTime);
    trap_S_StartLocalSound(cgs.media.countFightSound,CHAN_ANNOUNCER);
    if(cg_debugEvents.integer)CG_Printf("OVA_ROUND_CUE_PLAY cue=0 deadline=%i clientTime=%i sound=%i\n",end,cg.time,cgs.media.countFightSound);
}
void OVA_RoundSnapshotCue(const snapshot_t *snap) {
    /* Prediction already consumes this received authoritative snapshot before
     * interpolation executes its reliable commands. Match that exact boundary;
     * never guess a future unlock from a timer or an audio offset. */
    if(cgs.gametype!=GT_ELIMINATION || cg.demoPlayback || !cgs.ovaRoundCountdownEnd ||
       !(snap->ps.stats[STAT_EXTFLAGS]&EXTFL_OVA_ROUND_ACTIVE) ||
       snap->serverTime<cgs.ovaRoundCountdownEnd)return;
    OVA_PlayFight(cgs.ovaRoundCountdownEnd,snap->serverTime);
}
void OVA_PlayMatchEndSound(int stamp) {
    if (ovaMatchEndStamp || stamp <= 0 || stamp > cg.time + 200) return;
    ovaMatchEndStamp = stamp;
    OVA_CancelRoundCues();
    if (!OVA_ENABLED(OVA_MOD_CUES)) return;
    /* Keep the announcer queue clear while the buzzer plays. */
    ovaRoundSpeechUntil = cg.time + 1250 + OVA_ROUND_CUE_GAP_MS;
    cg.soundTime = MAX(cg.soundTime, ovaRoundSpeechUntil);
    cg.rewardSoundTime = MAX(cg.rewardSoundTime, cg.soundTime);
    if (cgs.media.ovaMatchEndSound) {
        trap_S_StartLocalSound(cgs.media.ovaMatchEndSound, CHAN_ANNOUNCER);
        if (cg_debugEvents.integer)
            CG_Printf("OVA_ROUND_CUE_PLAY cue=11 deadline=%i clientTime=%i sound=%i\n",
                ovaRoundCueDeadline, cg.time, cgs.media.ovaMatchEndSound);
    }
}

static void OVA_RoundCueCommand(void) {
    int cue=atoi(CG_Argv(1)),team,end;
    sfxHandle_t sound=0;
    if(cgs.gametype!=GT_ELIMINATION)return;
    if (cue == 0 && trap_Argc() == 4) {
        int stamp = atoi(CG_Argv(3));
        end = atoi(CG_Argv(2));
        if (!end || end <= ovaCancelledRoundDeadline || end < ovaRoundCueDeadline || stamp < end || stamp <= ovaLastFightStamp ||
            stamp > cg.time + 200 || cg.time - stamp > 500) return;
        OVA_PlayFight(end,stamp);
        return;

    } else if (cue >= 0 && cue <= 3) {
        int expected, next;
        if (!ovaRoundCueDeadline || (ovaRoundCueMask & (1 << cue))) return;
        expected = ovaRoundCueDeadline - cue * 1000;
        if (trap_Argc() == 4) {
            int stamp = atoi(CG_Argv(3));
            if (atoi(CG_Argv(2)) != ovaRoundCueDeadline || stamp < expected ||
                stamp > cg.time + 200 || cg.time - stamp > 500) return;
        } else if (trap_Argc() != 2) return; /* Read previously recorded demos. */
        if (cg.time < expected - 100 || cg.time >= expected + 500) return;
        next = expected + 1000;
        if (cue && (cue > ovaFirstRoundNumber || cg.time < ovaRoundSpeechUntil ||
            next - cg.time < clipMillis[cue] + OVA_ROUND_CUE_GAP_MS)) return;
        ovaRoundCueMask |= 1 << cue;
        if (cue) cgs.ovaRoundNumberCue = cue;
    }
    switch(cue) {
    case 11:
        if (trap_Argc() == 3) OVA_PlayMatchEndSound(atoi(CG_Argv(2)));
        return;
    case 0:
        cgs.ovaRoundCountdownEnd=0;cgs.ovaRoundFightEnd=cg.time+1000;
        sound=cgs.media.countFightSound;break;
    case 1:sound=cgs.media.count1Sound;break;
    case 2:sound=cgs.media.count2Sound;break;
    case 3:sound=cgs.media.count3Sound;break;
    case 4:
        team=atoi(CG_Argv(2));
        if(team==TEAM_RED)sound=cgs.media.redWinsSound;
        else if(team==TEAM_BLUE)sound=cgs.media.blueWinsSound;
        break;
    case 5: {
        int round,stamp,bit;
        if(trap_Argc()!=5 || cg.warmup || cgs.ovaRoundCountdownEnd>cg.time ||
           cg.snap->ps.pm_type==PM_INTERMISSION || CG_OVAPresentationActive())return;
        round=atoi(CG_Argv(2));team=atoi(CG_Argv(3));stamp=atoi(CG_Argv(4));
        if((team!=TEAM_RED && team!=TEAM_BLUE) || round<=0 || round<ovaLastStandingRound ||
           stamp>cg.time+200 || cg.time-stamp>1500)return;
        if(round!=ovaLastStandingRound){ovaLastStandingRound=round;ovaLastStandingMask=0;}
        bit=1<<team;if(ovaLastStandingMask&bit)return;ovaLastStandingMask|=bit;
        CG_CenterPrint("LAST STANDING",160,BIGCHAR_WIDTH);
        /* Low-priority existing preloaded Treb last-man asset and shared
         * award queue/ducking; important spree/match/countdown cues win. */
        if(OVA_ENABLED(OVA_MOD_CUES) && cg_fragAnnouncer.integer && !cg.warmup && cgs.ovaMvpEnd<=cg.time) {
            cg.lastStandingSoundTime=cg.time;
            CG_AddBufferedSound(cgs.media.ovaLastManSound);
        }
        return;
    }
    case 6:
        if (!OVA_ENABLED(OVA_MOD_CUES)) return;
        if(cg.time<ovaRoundSpeechUntil){CG_AddBufferedSound(cgs.media.perfectSound);return;}
        sound=cgs.media.perfectSound;break;
    case 7:
        if (trap_Argc() != 3 && trap_Argc() != 4) return;
        end = atoi(CG_Argv(2));
        if (end <= cg.time || end - cg.time > 30000 || end <= ovaRoundCueDeadline) return;
        ovaFirstRoundNumber = trap_Argc() == 4 ? atoi(CG_Argv(3)) : 3;
        if (ovaFirstRoundNumber < 1 || ovaFirstRoundNumber > 3) return;
        cgs.ovaRoundCountdownEnd = end;
        cgs.ovaRoundFightEnd = cgs.ovaRoundNumberCue = 0;
        ovaRoundCueDeadline = end;
        ovaRoundCueMask = 0;
        if (!OVA_ENABLED(OVA_MOD_CUES)) return;
        /* Silence buffered awards during preparation, including on rejoin. */
        cg.soundTime = MAX(cg.soundTime, end);
        cg.rewardSoundTime = MAX(cg.rewardSoundTime, end);
        break;
    case 10: {
        int stamp, cutoff;
        if (trap_Argc() != 4 || (ovaRoundCueMask & (1 << 10))) return;
        end = atoi(CG_Argv(2));
        stamp = atoi(CG_Argv(3));
        cutoff = end - ovaFirstRoundNumber * 1000;
        if (end != ovaRoundCueDeadline || !end || stamp > cg.time + 200 ||
            cg.time - stamp > 300 || cg.time < ovaRoundSpeechUntil ||
            cutoff - cg.time < OVA_PREPARE_CLIP_MS + OVA_ROUND_CUE_GAP_MS) return;
        ovaRoundCueMask |= 1 << 10;
        sound = cgs.media.countPrepareSound;
        break;
    }
    case 8:
        if(trap_Argc()!=4)return;
        team=atoi(CG_Argv(2));end=atoi(CG_Argv(3));
        if(team<=cgs.ovaRoundDrawRound || end<=cg.time || end-cg.time>12000)return;
        cgs.ovaRoundDrawRound=team;cgs.ovaRoundDrawEnd=end;
        sound=cgs.media.teamsTiedSound;break;
    case 9:
        if(trap_Argc()!=4)return;
        team=atoi(CG_Argv(2));end=atoi(CG_Argv(3));
        if(team<=ovaThirtySecondRound || end-cg.time>30000 || end-cg.time<25000)return;
        ovaThirtySecondRound=team;
        CG_CenterPrint("30 SECONDS REMAINING",120,BIGCHAR_WIDTH);
        sound=cgs.media.ovaThirtySecondSound;break;
    default:return;
    }
    if(sound && OVA_ENABLED(OVA_MOD_CUES)) {
        if ((cue >= 0 && cue <= 3) || cue == 10) {
            int length = cue == 10 ? OVA_PREPARE_CLIP_MS : clipMillis[cue];
            ovaRoundSpeechUntil = cg.time + length + OVA_ROUND_CUE_GAP_MS;
            /* Keep buffered awards behind the full preparation sequence. */
            cg.soundTime = MAX(cg.soundTime, MAX(ovaRoundSpeechUntil, ovaRoundCueDeadline));
            cg.rewardSoundTime = MAX(cg.rewardSoundTime, cg.soundTime);
        }
        trap_S_StartLocalSound(sound,CHAN_ANNOUNCER);
        if(cg_debugEvents.integer)CG_Printf("OVA_ROUND_CUE_PLAY cue=%i deadline=%i clientTime=%i sound=%i\n",cue,ovaRoundCueDeadline,cg.time,sound);
    }
}
