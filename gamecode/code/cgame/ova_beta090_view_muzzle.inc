/* Shared cosmetic hand/tag transforms. No trace, damage or usercmd changes. */
static void OVA_WeaponTagPose(refEntity_t *child,const refEntity_t *parent,qhandle_t model,const char *tag) {
    orientation_t lerped;int i;
    VectorCopy(parent->origin,child->origin);AxisCopy(((refEntity_t*)parent)->axis,child->axis);
    if(!trap_R_LerpTag(&lerped,model,parent->oldframe,parent->frame,1.0f-parent->backlerp,tag))return;
    for(i=0;i<3;i++)VectorMA(child->origin,lerped.origin[i],parent->axis[i],child->origin);
    MatrixMultiply(lerped.axis,((refEntity_t*)parent)->axis,child->axis);
}
static int OVA_ViewAnimationFrame(const animation_t *anim,float index) {
    int frame,total=anim->numFrames*(anim->flipflop?2:1);
    if(index>=total) {
        if(anim->loopFrames) {
            index-=total;index-=floor(index/anim->loopFrames)*anim->loopFrames;
            index+=anim->numFrames-anim->loopFrames;
        }
        else index=total-1;
    }
    frame=(int)MAX(0,index);
    if(anim->reversed)return anim->firstFrame+anim->numFrames-1-frame;
    if(anim->flipflop && frame>=anim->numFrames)return anim->firstFrame+anim->numFrames-1-(frame%anim->numFrames);
    return anim->firstFrame+frame;
}
static void OVA_ViewWeaponFrames(const lerpFrame_t *pose,float speed,int *oldFrame,int *frame,float *backlerp) {
    const animation_t *anim=pose->animation;int elapsed,slot;
    *oldFrame=pose->oldFrame;*frame=pose->frame;*backlerp=pose->backlerp;
    /* Preserve the existing cross-animation initial blend. Once it has begun,
     * local hands follow absolute animation time, including after a render
     * stall. World players and gameplay animation state are never advanced here. */
    if(!cg_animSpeed.integer || !anim || anim->frameLerp<=0 || anim->numFrames<=0 || cg.time<pose->animationTime)return;
    elapsed=cg.time-pose->animationTime;slot=elapsed/anim->frameLerp;
    *oldFrame=OVA_ViewAnimationFrame(anim,slot*speed);
    *frame=OVA_ViewAnimationFrame(anim,(slot+1.0f)*speed);
    *backlerp=1.0f-(float)(elapsed%anim->frameLerp)/anim->frameLerp;
    if(*oldFrame==*frame)*backlerp=0;
}

static float OVA_WeaponSwitchAmount(int now, int start, int end, float from, float to) {
    float fraction;
    if (end <= start) return to;
    fraction = Com_Clamp(0.0f, 1.0f, (float)(now - start) / (end - start));
    fraction = fraction * fraction * (3.0f - 2.0f * fraction);
    return from + (to - from) * fraction;
}

static int OVA_ClassicWeaponSwitchDuration(void) {
    const qboolean fast = (cgs.ratFlags & RAT_FASTSWITCH) != 0;
    if (cg.replayPlayback)
        return atoi(CG_ConfigString(CS_OVA_REPLAY_CLASSIC_SWITCH));
    if (!cgs.ovaVanilla || (fast && (cgs.dmflags & DF_INSTANT_WEAPON_CHANGE))) return 0;
    return fast ? 100 : 200;
}

/* The hand MD3 frames belong to the character's torso animation. Classic uses
 * the weapon clock for the handoff, so sample the viewmodel translation from
 * that clock as well. The player state still chooses the visible weapon. */
static qboolean OVA_ClassicWeaponSwitch(const playerState_t *ps, float *lower) {
    const int state = ps->weaponstate;
    const int duration = OVA_ClassicWeaponSwitchDuration();
    const qboolean snapshotPose = cg.demoPlayback || (ps->pm_flags & PMF_FOLLOW) ||
        cg_nopredict.integer || cg_synchronousClients.integer;
    const int sampleTime = snapshotPose && cg.snap ? cg.snap->serverTime : ps->commandTime;
    const int end = sampleTime + MAX(0, ps->weaponTime);
    const int now = MAX(sampleTime, cg.time);
    const qboolean dropping = state == WEAPON_DROPPING;
    const qboolean samePlayer = cg.classicWeaponSwitch.client == ps->clientNum &&
        cg.classicWeaponSwitch.spawnCount == ps->persistant[PERS_SPAWN_COUNT] &&
        cg.time >= cg.classicWeaponSwitch.renderTime;

    if (!duration || (!dropping && state != WEAPON_RAISING)) {
        cg.classicWeaponSwitch.phase = WEAPON_READY;
        return qfalse;
    }
    if (!samePlayer || cg.classicWeaponSwitch.phase != state || cg.classicWeaponSwitch.weapon != ps->weapon) {
        cg.classicWeaponSwitch.from = dropping ? 0.0f : 1.0f;
        cg.classicWeaponSwitch.startTime = end - duration;
        /* Switching again while raising carries the remaining raise delay
         * into the lowering timer. Start at the current raised pose. */
        if (dropping && samePlayer && cg.classicWeaponSwitch.phase == WEAPON_RAISING &&
            cg.classicWeaponSwitch.weapon == ps->weapon) {
            cg.classicWeaponSwitch.from = OVA_WeaponSwitchAmount(sampleTime,
                cg.classicWeaponSwitch.endTime - duration, cg.classicWeaponSwitch.endTime, 1.0f, 0.0f);
            cg.classicWeaponSwitch.startTime = sampleTime;
        }
    }
    cg.classicWeaponSwitch.phase = state;
    cg.classicWeaponSwitch.weapon = ps->weapon;
    cg.classicWeaponSwitch.client = ps->clientNum;
    cg.classicWeaponSwitch.spawnCount = ps->persistant[PERS_SPAWN_COUNT];
    cg.classicWeaponSwitch.endTime = end;
    cg.classicWeaponSwitch.renderTime = cg.time;
    *lower = OVA_WeaponSwitchAmount(now, cg.classicWeaponSwitch.startTime, end,
        cg.classicWeaponSwitch.from, dropping ? 1.0f : 0.0f);
    return qtrue;
}

static void OVA_BuildViewHand(playerState_t *ps,refEntity_t *hand) {
    centity_t *cent;clientInfo_t *ci;weaponInfo_t *weapon;vec3_t angles;float backlerp;int oldFrame,frame;
    float switchLower;
    float forward = cg_gun_x.value;
    float lateral = cg_gun_y.value;
    float vertical = cg_gun_z.value - 2.0f;
    qboolean classicSwitch;

	cent = &cg.predictedPlayerEntity;	// &cg_entities[cg.snap->ps.clientNum];
	CG_RegisterWeapon( ps->weapon );
	weapon = &cg_weapons[ ps->weapon ];

    /* Camera-space grip correction measured against the stock QL pose.
     * The same hand drives the visible barrel and tag_flash. */
    if (weapon->ovaWeaponModel && ps->weapon >= WP_GAUNTLET && ps->weapon <= WP_PLASMAGUN) {
        static const vec3_t grip[] = {
            /* forward, lateral, vertical */
            { 6.00f,  2.00f, -5.25f }, /* gauntlet, keep the head visible at zero offsets */
            {-6.25f,  1.50f, -7.75f }, /* machinegun */
            {-5.00f,  1.75f, -4.90f }, /* shotgun */
            {-2.75f,  0.10f, -6.00f }, /* grenade */
            {-5.00f, -1.35f, -4.25f }, /* rocket */
            {-7.00f,  0.00f, -9.10f }, /* lightning */
            {-5.00f,  0.25f, -2.00f }, /* rail */
            {-5.00f,  2.50f, -3.30f }  /* plasma */
        };
        const float *offset = grip[ps->weapon - WP_GAUNTLET];
        forward += offset[0];
        lateral += offset[1];
        vertical += offset[2];
    } else if (weapon->qlWeaponModel && ps->weapon == WP_GAUNTLET) {
        /* The QL hand tag is lower in this view. Keep the teeth in frame
         * without moving the world model or the melee contact trace. */
        forward += 3.50f;
        vertical += .50f;
    }

	memset(hand,0,sizeof(*hand));

	// set up gun position
	CG_CalculateWeaponPosition( hand->origin, angles );
	classicSwitch = OVA_ClassicWeaponSwitch( ps, &switchLower );
	if ( classicSwitch && !cg_gun_frame.integer )
		VectorMA( hand->origin, -24.0f * switchLower, cg.refdef.viewaxis[2], hand->origin );

	VectorMA( hand->origin, forward, cg.refdef.viewaxis[0], hand->origin );
	VectorMA( hand->origin, lateral, cg.refdef.viewaxis[1], hand->origin );
	VectorMA( hand->origin, vertical, cg.refdef.viewaxis[2], hand->origin );

	AnglesToAxis( angles, hand->axis );

	// map torso animations to weapon animations
    if((classicSwitch && !cg_gun_frame.integer) || cg_drawGun.integer==2 || cg_drawGun.integer==3) {
        hand->frame=hand->oldframe=0;hand->backlerp=0;
    } else if ( cg_gun_frame.integer ) {
		// development tool
		hand->frame = hand->oldframe = cg_gun_frame.integer;
		hand->backlerp = 0;
	} else {
		// get clientinfo for animation map
		ci = &cgs.clientinfo[ cent->currentState.clientNum ];
        OVA_ViewWeaponFrames(&cent->pe.torso,(cent->currentState.powerups&(1<<PW_HASTE))?1.5f:1.0f,&oldFrame,&frame,&backlerp);
		hand->frame = CG_MapTorsoToWeaponFrame(ci,frame,cent->pe.torso.animationNumber);
		hand->oldframe = CG_MapTorsoToWeaponFrame(ci,oldFrame,cent->pe.torso.animationNumber);
		hand->backlerp = backlerp;
	}

	hand->hModel = weapon->handsModel;
	hand->renderfx = RF_DEPTHHACK | RF_FIRST_PERSON | RF_MINLIGHT | RF_LIGHTING_ORIGIN;
	VectorCopy(cg.refdef.vieworg,hand->lightingOrigin);

}
static void OVA_PositionViewWeapon(refEntity_t *gun, const refEntity_t *hand, const weaponInfo_t *weapon, int weaponNum) {
    float scale = 1.0f;
    int axis;

    OVA_WeaponTagPose(gun, hand, hand->hModel, "tag_weapon");
    if (weapon->ovaWeaponModel && weaponNum == WP_GRENADE_LAUNCHER)
        scale = .82f;
    else if (weapon->ovaWeaponModel && weaponNum == WP_ROCKET_LAUNCHER)
        scale = 1.16f;
    else if (weapon->ovaWeaponModel && weaponNum == WP_GAUNTLET)
        scale = 1.12f;
    if (scale != 1.0f) {
        for (axis = 0; axis < 3; axis++)
            VectorScale(gun->axis[axis], scale, gun->axis[axis]);
        gun->nonNormalizedAxes = qtrue;
    }

    /* Bound the animated viewmodel in camera space. The same pose also
     * drives tag_flash, barrel and local beam origins. World models and
     * gameplay traces use their original transforms. */
    if (weapon->weaponModel) {
        const float near = MAX(0.1f, ovaViewWeaponNear.value) + 0.25f;
        vec3_t relative;
        float nearest, top, bottom, shift;
        VectorSubtract(gun->origin, cg.refdef.vieworg, relative);
        nearest = DotProduct(relative, cg.refdef.viewaxis[0]);
        top = DotProduct(relative, cg.refdef.viewaxis[2]);
        for (axis = 0; axis < 3; axis++) {
            const float forward = DotProduct(gun->axis[axis], cg.refdef.viewaxis[0]);
            const float up = DotProduct(gun->axis[axis], cg.refdef.viewaxis[2]);
            nearest += forward * weapon->weaponMidpoint[axis] -
                fabs(forward) * weapon->weaponHalfBounds[axis];
            top += up * weapon->weaponMidpoint[axis] +
                fabs(up) * weapon->weaponHalfBounds[axis];
        }
        if (weapon->ovaWeaponModel && (weaponNum == WP_MACHINEGUN || weaponNum == WP_GRENADE_LAUNCHER)) {
            shift = MAX(0.f, near - nearest);
            // Apply the MG adjustment after the grip correction, even for
            // poses where the old guard cancelled the entire hand offset.
            if (weaponNum == WP_MACHINEGUN) shift -= 1.5f;
            VectorMA(gun->origin, shift, cg.refdef.viewaxis[0], gun->origin);
            nearest = MAX(nearest, near) - (weaponNum == WP_MACHINEGUN ? 1.5f : 0.f);
        }
        /* Where the stock extends behind the eye, the plane that cuts it
         * must fall below the bottom of the frustum. The top support of the
         * oriented bounds covers every vertex, including during bob/roll.
         * Use actual vertical FOV after zoom and aspect conversion. */
        bottom = -near * tan(DEG2RAD(cg.refdef.fov_y * .5f)) - .12f;
        if (nearest < near + .5f && top > bottom) {
            // Fade in over the last half unit before the bounds enter the plane.
            shift = MIN(1.f, 2.f * (near + .5f - nearest));
            VectorMA(gun->origin, (bottom - top) * shift, cg.refdef.viewaxis[2], gun->origin);

        }
    }
}

void CG_ViewWeaponMuzzle(vec3_t origin) {
    playerState_t *ps=&cg.predictedPlayerState;refEntity_t hand,gun,flash;
    VectorCopy(cg.refdef.vieworg,origin);
    if(!cg_drawGun.integer || cg.testGun ||
       (cg_drawZoomScope.integer && cg.zoomed && (ps->weapon==WP_RAILGUN || ps->weapon==WP_MACHINEGUN))) {
        /* A rail-core quad starting at the eye has zero screen-space width.
         * Keep the hidden cosmetic muzzle below the eye; gameplay traces and
         * visible weapon tags retain their existing positions. */
        VectorMA(origin,-8.0f,cg.refdef.viewaxis[2],origin);
        return;
    }
    if(ps->weapon<=WP_NONE || ps->weapon>=MAX_WEAPONS)return;
    OVA_BuildViewHand(ps,&hand);memset(&gun,0,sizeof(gun));memset(&flash,0,sizeof(flash));
    OVA_PositionViewWeapon(&gun, &hand, &cg_weapons[ps->weapon], ps->weapon);
    OVA_WeaponTagPose(&flash,&gun,cg_weapons[ps->weapon].weaponModel,"tag_flash");
    VectorCopy(flash.origin,origin);
}
#define OVA_RAIL_FEEDBACK_SLOTS 8
static struct {localEntity_t *entity;int owner,id,confirmed;} ovaRailFeedback[OVA_RAIL_FEEDBACK_SLOTS];
static int ovaRailFeedbackNext;
void CG_ResetRailFeedback(void) {
    memset(ovaRailFeedback,0,sizeof(ovaRailFeedback));ovaRailFeedbackNext=0;
}
void CG_TrackRailTrail(localEntity_t *le,int owner,qboolean predicted) {
    int slot;
    if(owner!=cg.predictedPlayerState.clientNum)return;
    if(cg.predictedPlayerState.weapon==WP_RAILGUN)
        le->leFlags|=LEF_OVA_RAIL_START;
    if(!predicted)return;
    slot=ovaRailFeedbackNext;ovaRailFeedbackNext=(slot+1)%OVA_RAIL_FEEDBACK_SLOTS;
    ovaRailFeedback[slot].entity=le;ovaRailFeedback[slot].owner=owner;
    ovaRailFeedback[slot].id=le->id;ovaRailFeedback[slot].confirmed=0;
}
void CG_ResolveRailOrigin(localEntity_t *le) {
    /* Snapshot/prediction events precede current camera calculation. Resolve
     * once at first actual drawing, then keep the shot origin fixed in space. */
    if(!(le->leFlags&LEF_OVA_RAIL_START))return;
    if(!cg.renderingThirdPerson && cg.predictedPlayerState.weapon==WP_RAILGUN)
        CG_ViewWeaponMuzzle(le->refEntity.origin);
    le->leFlags&=~LEF_OVA_RAIL_START;
}
qboolean CG_ConfirmRailTrail(int owner,vec3_t end) {
    int i,best=-1;localEntity_t *le;
    if(owner!=cg.predictedPlayerState.clientNum)return qfalse;
    for(i=0;i<OVA_RAIL_FEEDBACK_SLOTS;i++) {
        le=ovaRailFeedback[i].entity;
        if(!le || ovaRailFeedback[i].confirmed || ovaRailFeedback[i].owner!=owner ||
           le->id!=ovaRailFeedback[i].id || le->endTime<=cg.time ||
           le->startTime>cg.time ||
           le->leType!=LE_FADE_RGB || le->refEntity.reType!=RT_RAIL_CORE)continue;
        if(best<0 || le->startTime<ovaRailFeedback[best].entity->startTime)best=i;
    }
    if(best>=0) {
        /* Existing server rail event confirms the endpoint; do not spawn a
         * second trail or change prediction/hit decisions. Expired refs inert. */
        VectorCopy(end,ovaRailFeedback[best].entity->refEntity.oldorigin);
        ovaRailFeedback[best].confirmed=1;
        return qtrue;
    }
    return qfalse;
}
