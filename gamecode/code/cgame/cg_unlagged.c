/*
===========================================================================
Copyright (C) 2006 Neil Toronto.

This file is part of the Unlagged source code.

Unlagged source code is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or (at your
option) any later version.

Unlagged source code is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY
or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
for more details.

You should have received a copy of the GNU General Public License
along with Unlagged source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

//#include "cg_local.h"

#include "cg_local.h"

// we'll need these prototypes
void CG_ShotgunPattern( vec3_t origin, vec3_t origin2, int seed, int otherEntNum );
void CG_Bullet( vec3_t end, int sourceEntityNum, vec3_t normal, qboolean flesh, int fleshEntityNum );

predictedMissile_t *CG_BasePredictMissile( entityState_t *ent,  vec3_t muzzlePoint );
void CG_FinishPredictMissileModel( entityState_t *ent, predictedMissile_t *pm );
void CG_PredictNailgunMissile( entityState_t *ent, vec3_t muzzlePoint, vec3_t forward, vec3_t right, vec3_t up );

// and this as well
//Must be in sync with g_weapon.c
#define MACHINEGUN_SPREAD	200
#define CHAINGUN_SPREAD		600


// similar to localentites
predictedMissile_t	cg_predictedMissiles[MAX_PREDICTED_MISSILES];
predictedMissile_t	cg_activePMissiles;		// double linked list
predictedMissile_t	*cg_freePMissiles;		// single linked list

// how much longer than the player's roundtrip time  a predicted missile will
// stay alive awaiting confirmation from the server
// if the player's firing command arrives right after the start of the frame,
// the missile will be included in the next snapshot (1000/sv_fps later), so it
// should be at least that long
#define PMISSILE_WINDOWTIME(fps) (1.5*1000/fps)

/*
===================
CG_InitPMissilles

This is called at startup and for tournement restarts
===================
*/
void	CG_InitPMissilles( void ) {
	int		i;

	memset( cg_predictedMissiles, 0, sizeof( cg_predictedMissiles ) );
	cg_activePMissiles.next = &cg_activePMissiles;
	cg_activePMissiles.prev = &cg_activePMissiles;
	cg_freePMissiles = cg_predictedMissiles;
	for ( i = 0 ; i < MAX_PREDICTED_MISSILES - 1 ; i++ ) {
		cg_predictedMissiles[i].next = &cg_predictedMissiles[i+1];
	}
}


/*
==================
CG_FreePMissile
==================
*/
void CG_FreePMissile( predictedMissile_t *pm ) {
	if ( !pm->prev ) {
		CG_Error( "CG_FreePMissile: not active" );
	}

	// remove from the doubly linked active list
	pm->prev->next = pm->next;
	pm->next->prev = pm->prev;

	// the free list is only singly linked
	pm->next = cg_freePMissiles;
	cg_freePMissiles = pm;
}

/*
===================
CG_AllocPMissile

Will allways succeed, even if it requires freeing an old active PMissile
===================
*/
predictedMissile_t	*CG_AllocPMissile( void ) {
	predictedMissile_t	*pm;

	if ( !cg_freePMissiles ) {
		// no free PMissiles, so free the one at the end of the chain
		// remove the oldest active one
		CG_FreePMissile( cg_activePMissiles.prev );
	}

	pm = cg_freePMissiles;
	cg_freePMissiles = cg_freePMissiles->next;

	memset( pm, 0, sizeof( *pm ) );

	// link into the active list
	pm->next = cg_activePMissiles.next;
	pm->prev = &cg_activePMissiles;
	cg_activePMissiles.next->prev = pm;
	cg_activePMissiles.next = pm;
	return pm;
}

void CG_RemoveOldMissileExplosion(predictedMissileStatus_t *pms) {
	if (pms->expLEntityID) {
		// localentity drawing the explosion is still active,
		// free it
		CG_FreeLocalEntityById(pms->expLEntityID);
	}
	pms->expLEntityID = 0;
}

// if an explosion was predicted wrongfully, this will try to recover it
// early
void CG_RecoverMissile(centity_t *missile) {
	predictedMissileStatus_t *pms = &missile->missileStatus;
	
	if (!(pms->missileFlags & (MF_EXPLODED | MF_DISAPPEARED))
			|| (pms->missileFlags & MF_EXPLOSIONCONFIRMED)) {
		// explosion/portal wasn't predicted or explosion was already confirmed
		// by server
		return;
	}

	//if (pms->explosionTime + 1000/cgs.sv_fps + CG_ProjectileNudgeTimeshift(missile) < cg.time) {
	// only actually recover if there really was an explosion drawn
	if (pms->explosionTime && pms->explosionTime + 1000/cgs.sv_fps + CG_ProjectileNudgeTimeshift(missile) < cg.time) {
		// missile is still around at a time when we should have the
		// confirmation from the server that it exploded. Prediction was
		// wrong, recover the missile
		pms->missileFlags &= ~(MF_EXPLODED | MF_DISAPPEARED | MF_HITPLAYER | MF_HITWALLMETAL | MF_HITWALL | MF_TRAILFINISHED);

		CG_RemoveOldMissileExplosion(pms);

	}
}


void CG_RemovePredictedMissile( centity_t *missile) {
	predictedMissile_t	*pm, *next;

	if (!cg_ratPredictMissiles.integer) {
		return;
	}

	if (missile->missileStatus.missileFlags & MF_REMOVEDPMISSILE) {
		// already ran;
		return;
	}
	// mark that we ran on this
	missile->missileStatus.missileFlags |= MF_REMOVEDPMISSILE;

	if (!CG_IsOwnMissile(missile)) {
		return;
	}

	pm = cg_activePMissiles.next;
	for ( ; pm != &cg_activePMissiles ; pm = next ) {
        const trajectory_t *server = &missile->currentState.pos;
        const float window = PMISSILE_WINDOWTIME(cgs.sv_fps);
        const int launchDelta = server->trTime - pm->pos.trTime;
        next = pm->next;
        if (pm->weapon != missile->currentState.weapon || launchDelta < -window) {
            continue;
        }
        if (launchDelta > window) {
            /* QL-physics Rockets start on the receiving server frame. Allow
             * that additional flight-clock difference only for the same launch
             * path. Moving players may differ by a few predicted commands. */
            if (pm->weapon != WP_ROCKET_LAUNCHER || !cgs.ovaQlPhysics ||
                server->trType != TR_LINEAR || cg.time > pm->removeTime ||
                server->trTime > pm->removeTime ||
                DistanceSquared(server->trBase, pm->pos.trBase) > 128 * 128 ||
                DistanceSquared(server->trDelta, pm->pos.trDelta) > 16 * 16) {
                continue;
            }
        }
		
		if (pm->status.missileFlags & MF_EXPLODED) {
			// copy status so we don't predict another explosion if
			// it already did explode
            memcpy(&missile->missileStatus, &pm->status, sizeof(missile->missileStatus));
            missile->missileStatus.missileFlags |= MF_REMOVEDPMISSILE;
        } else if (pm->weapon == WP_ROCKET_LAUNCHER && cgs.ovaQlPhysics &&
                   !missile->currentState.time2 && server->trType == TR_LINEAR &&
                   !(pm->status.missileFlags & MF_DISAPPEARED)) {
            vec3_t difference;
            const float speedSquared = DotProduct(server->trDelta, server->trDelta);
            VectorSubtract(pm->refEntity.origin, missile->lerpOrigin, difference);
            if (speedSquared > 0) {
                float lead = 1000.0f * DotProduct(difference, server->trDelta) / speedSquared;
                if (lead > 0) {
                    missile->missileStatus.rocketVisualLeadMs = MIN(lead, 256.0f);
                    missile->missileStatus.rocketVisualHandoffTime = cg.time;
                    missile->missileStatus.rocketVisualTrajectoryTime = server->trTime;
                }
            }
        }

        CG_FreePMissile(pm);
		return;
	}
}

qboolean CG_ShouldPredictExplosion(void) {
	return !(CG_ReliablePing() + 20 > cgs.delagMissileMaxLatency);
}

#define PMISSILE_DOUBLE_EXPLOSION_DISTANCE 128
qboolean CG_ExplosionPredicted(centity_t *cent, int checkFlags, vec3_t realExpOrigin, int realHitEnt) {
	int flags = checkFlags;
	if (cent->currentState.eType != ET_MISSILE
			|| cg_ratPredictMissiles.integer <= 0
			|| !(cgs.ratFlags & RAT_PREDICTMISSILES) 
			|| !cg_predictExplosions.integer) {
		return qfalse;
	}
	CG_RemovePredictedMissile(cent);

	// don't check MF_HITPLAYER/MF_HITWALL(METAL),
	// as it is unreliable.
	// e.g. if the player was killed by the missile, the game will
	// create an EV_MISSILE_MISS event, not a HIT!
	flags &= ~(MF_HITPLAYER | MF_HITWALL | MF_HITWALLMETAL);
	flags |= MF_EXPLODED;
	
	if ((cent->missileStatus.missileFlags & flags) != flags) {
		return qfalse;
	}
	if (Distance(realExpOrigin, cent->missileStatus.explosionPos) > PMISSILE_DOUBLE_EXPLOSION_DISTANCE) {
		return qfalse;
	}
	if (checkFlags & MF_HITPLAYER 
			&& cent->missileStatus.missileFlags & MF_HITPLAYER 
			&& realHitEnt != cent->missileStatus.hitEntity) {
		return qfalse;
	}

	return qtrue;
}


void CG_UpdateMissileStatus(predictedMissileStatus_t *pms, int addedFlags, vec3_t explosionOrigin, int hitEntity) {
	pms->missileFlags |= addedFlags;
	VectorCopy(explosionOrigin, pms->explosionPos);
	pms->explosionTime = cg.time + 1000 / cgs.sv_fps;
	pms->hitEntity = hitEntity;
}


void CG_PredictedExplosion(trace_t *tr, int weapon, predictedMissile_t *predMissile, centity_t *missileEnt)  {
	centity_t *hitEnt;
	predictedMissileStatus_t *pms;

	if (missileEnt) {
		CG_RemovePredictedMissile(missileEnt);
	}

	if (!cg_predictExplosions.integer 
			|| cg_ratPredictMissiles.integer <= 0
			|| !(cgs.ratFlags & RAT_PREDICTMISSILES)
			|| tr->surfaceFlags & SURF_NOIMPACT
			|| !(predMissile || missileEnt)) {
		return;
	}

	switch (weapon) {
		// TODO: predict grenade bounce
		case WP_GRENADE_LAUNCHER:
		case WP_PROX_LAUNCHER:
		// TODO: PREDICT NAILGUN HITS
		case WP_NAILGUN:
		case WP_GRAPPLING_HOOK:
			return;
	}

	if (predMissile) {
		if (!CG_ShouldPredictExplosion()) {
			// prediction might not be accurate because we're close
			// to the delag ping limit, so don't predict the
			// explosion
			return;
		}
		pms = &predMissile->status;
	}  else {
		if (cg_projectileNudgeAuto.integer != 1) {
			// can't accurately predict these missiles if they're
			// not properly nudged
			return;
		}
		pms = &missileEnt->missileStatus;
	}

	if (pms->missileFlags & (MF_EXPLODED | MF_DISAPPEARED)) {
		// some explosion was already predicted, so don't bother
		// until we have the confirmed information from the server
		return;
	}


	hitEnt = &cg_entities[tr->entityNum];
	if (hitEnt->currentState.eType == ET_PLAYER ) {
		if (!cg_predictPlayerExplosions.integer) {
			return;
		}
		if (missileEnt) {
			int missileOwner = CG_MissileOwner(missileEnt);
		       	if (missileOwner == tr->entityNum) {
				// missiles never hit their owner
				return;
			} else if (missileOwner != cg.clientNum
					&& cg_projectileNudgeAuto.integer != 1) {
				// cannot accurately predict other's missile
				// hits on players if automatic nudge is disabled
				return;
			}
		}
		if (tr->entityNum != cg.clientNum && cg_predictPlayerExplosions.integer <= 1) {
			// missile hit other player, only predict this on setting >= 2
			// as this is less accurate
			return;
		}
		CG_MissileHitPlayer( weapon, tr->endpos, tr->plane.normal, tr->entityNum, pms );
		CG_UpdateMissileStatus(pms, MF_EXPLODED | MF_HITPLAYER, tr->endpos, tr->entityNum);
	} else if (tr->surfaceFlags & SURF_METALSTEPS) {
		CG_MissileHitWall(weapon, missileEnt?CG_MissileOwner(missileEnt):cg.predictedPlayerState.clientNum, tr->endpos, tr->plane.normal, IMPACTSOUND_METAL, pms);
		CG_UpdateMissileStatus(pms, MF_EXPLODED | MF_HITWALLMETAL, tr->endpos, tr->entityNum);
	} else {
		CG_MissileHitWall(weapon, missileEnt?CG_MissileOwner(missileEnt):cg.predictedPlayerState.clientNum, tr->endpos, tr->plane.normal, IMPACTSOUND_DEFAULT, pms);
		CG_UpdateMissileStatus(pms, MF_EXPLODED | MF_HITWALL, tr->endpos, tr->entityNum);
	}
}



void CG_RunPredictedMissile( predictedMissile_t *pm) {
	vec3_t	newOrigin;
	trace_t	trace;
	int timeshift = 0;
	int time;
	const weaponInfo_t *weapon = &cg_weapons[pm->weapon];

	if (pm->removeTime < cg.time) {
		CG_FreePMissile(pm);
		return;
	}

	if (pm->status.missileFlags & (MF_EXPLODED | MF_DISAPPEARED)) {
		// this missile exploded / disappeared
		return;
	}

	timeshift = 1000 / cgs.sv_fps;
	time = cg.time + timeshift;

	// calculate new position
	BG_EvaluateTrajectory( &pm->pos, time < pm->pos.trTime ? pm->pos.trTime : time, newOrigin);

	// trace a line from previous position to new position
	if (cg_predictExplosions.integer) {
		if (CG_MissileTouchedPortal(pm->refEntity.origin, newOrigin)) {
			pm->status.missileFlags |= MF_DISAPPEARED;
			return; 
		}
	}
	CG_Trace( &trace,  pm->refEntity.origin, NULL, NULL, newOrigin, cg.snap->ps.clientNum, MASK_SHOT );

	if ( trace.fraction == 1.0 ) {

		// still in free fall
		VectorCopy( newOrigin, pm->refEntity.origin );
        if(weapon->missileDlight && (pm->weapon!=WP_PLASMAGUN || cg_effectOpacity[OVA_OPACITY_PLASMA]>0)) {
            float opacity=pm->weapon==WP_PLASMAGUN?cg_effectOpacity[OVA_OPACITY_PLASMA]:1;
            trap_R_AddLightToScene(newOrigin,weapon->missileDlight*opacity,
                weapon->missileDlightColor[0],weapon->missileDlightColor[1],weapon->missileDlightColor[2]);
        }

		if (pm->weapon == WP_PLASMAGUN) {
            CG_AddPlasmaBall(&pm->refEntity);
			return;
		}

		if ( VectorNormalize2( pm->pos.trDelta, pm->refEntity.axis[0] ) == 0 ) {
			pm->refEntity.axis[0][2] = 1;
		}
		if ( pm->pos.trType != TR_STATIONARY ) {
			RotateAroundDirection( pm->refEntity.axis, cg.time / 4 );
		}

		if (weapon->missileFireball && pm->pos.trType != TR_STATIONARY) {
			CG_AddRocketFireball(&pm->refEntity, weapon->missileFireball, CG_RaceActorVisualScale(cg.snap->ps.clientNum));
		}
		trap_R_AddRefEntityToScene( &pm->refEntity );

		return;
	} else {
        OVA_ImpactContext("predicted:CG_RunPredictedMissile",pm->weapon,-1,cg.clientNum,0,0,
            pm->refEntity.origin,newOrigin,pm->pos.trDelta);
        CG_PredictedExplosion(&trace, pm->weapon, pm, NULL);
		pm->status.missileFlags |= MF_DISAPPEARED;
		return; 
	}
}

void CG_AddPredictedMissiles(void ) {
	predictedMissile_t	*pm, *next;

	// walk the list backwards, so any new PMissiles generated
	// will be present this frame
	pm = cg_activePMissiles.prev;
	for ( ; pm != &cg_activePMissiles ; pm = next ) {
		// grab next now, so if the PMissile is freed we
		// still have it
		next = pm->prev;

		CG_RunPredictedMissile(pm);
	}
}

int CG_MissileOwner(centity_t *missile) {
	if (missile->currentState.time2 <= 0) {
		return missile->currentState.otherEntityNum;
	} 
	return missile->currentState.otherEntityNum2;
}

qboolean CG_IsOwnMissile(centity_t *missile) {
	return CG_MissileOwner(missile) == cg.clientNum;
}


/*
=======================
CG_PredictWeaponEffects

Draws predicted effects for the railgun, shotgun, and machinegun.  The
lightning gun is done in CG_LightningBolt, since it was just a matter
of setting the right origin and angles.
=======================
*/
void CG_PredictWeaponEffects( centity_t *cent ) {
	vec3_t		muzzlePoint, forward, right, up;
	entityState_t *ent = &cent->currentState;

	// if the client isn't us, forget it
	if ( cent->currentState.number != cg.predictedPlayerState.clientNum ) {
		return;
	}

	// if it's not switched on server-side, forget it
	if ( !cgs.delagHitscan || ent->weapon == WP_RAILGUN ) {
		return;
	}

	// get the muzzle point
	VectorCopy( cg.predictedPlayerState.origin, muzzlePoint );
	muzzlePoint[2] += cg.predictedPlayerState.viewheight;

	// get forward, right, and up
	AngleVectors( cg.predictedPlayerState.viewangles, forward, right, up );
	VectorMA( muzzlePoint, 14, forward, muzzlePoint );

	if ( ent->weapon == WP_LIGHTNING ) {
		if ( 1 ) {
			// This only predicts the impact sounds. The actual beam is drawn by CG_LightningBolt()
			trace_t trace;
			vec3_t endPoint;

			VectorMA( muzzlePoint, LIGHTNING_RANGE, forward, endPoint );
			CG_Trace( &trace, muzzlePoint, vec3_origin, vec3_origin, endPoint, cg.predictedPlayerState.clientNum, MASK_SHOT );
			if (trace.fraction < 1.0) {
				if (trace.entityNum < MAX_CLIENTS) {
					CG_MissileHitPlayer(WP_LIGHTNING, trace.endpos, trace.plane.normal, trace.entityNum, NULL);
				} else if (!(trace.surfaceFlags & SURF_NOIMPACT)) {
					CG_MissileHitWall(WP_LIGHTNING, cg.predictedPlayerState.clientNum, trace.endpos, trace.plane.normal, IMPACTSOUND_DEFAULT, NULL);
				}
			}
		}
	}
	// was it a shotgun attack?
	else if ( ent->weapon == WP_SHOTGUN ) {
		// do we have it on for the shotgun?
		if ( 1 ) {
			vec3_t endPoint;

			// do everything like the server does

			SnapVector( muzzlePoint );

			VectorScale( forward, 4096, endPoint );
			SnapVector( endPoint );

			/* Match the confirmed shot path: no local muzzle smoke.
			 * Pellet prediction and its original seed remain unchanged. */

			// do the shotgun pellets
			CG_ShotgunPattern( muzzlePoint, endPoint, cg.oldTime % 256, cg.predictedPlayerState.clientNum );
			//Com_Printf( "Predicted shotgun pattern\n" );
		}
	}
	// was it a machinegun attack?
	else if ( ent->weapon == WP_MACHINEGUN ) {
		// do we have it on for the machinegun?
		if ( 1 ) {
			// the server will use this exact time (it'll be serverTime on that end)
			int seed = cg.oldTime % 256;
			float r, u;
			trace_t tr;
			qboolean flesh;
			int fleshEntityNum = 0;
			vec3_t endPoint;

			// do everything exactly like the server does

			r = Q_random(&seed) * M_PI * 2.0f;
			u = sin(r) * Q_crandom(&seed) * MACHINEGUN_SPREAD * 16;
			r = cos(r) * Q_crandom(&seed) * MACHINEGUN_SPREAD * 16;

			VectorMA( muzzlePoint, 8192*16, forward, endPoint );
			VectorMA( endPoint, r, right, endPoint );
			VectorMA( endPoint, u, up, endPoint );

			CG_Trace(&tr, muzzlePoint, NULL, NULL, endPoint, cg.predictedPlayerState.clientNum, MASK_SHOT );

			if ( tr.surfaceFlags & SURF_NOIMPACT ) {
				return;
			}

			// snap the endpos to integers, but nudged towards the line
			SnapVectorTowards( tr.endpos, muzzlePoint );

			// do bullet impact
			if ( tr.entityNum < MAX_CLIENTS ) {
				flesh = qtrue;
				fleshEntityNum = tr.entityNum;
			} else {
				flesh = qfalse;
			}

			// do the bullet impact
			CG_Bullet( tr.endpos, cg.predictedPlayerState.clientNum, tr.plane.normal, flesh, fleshEntityNum );
			//Com_Printf( "Predicted bullet\n" );
		}
	}
        // was it a chaingun attack?
	else if ( ent->weapon == WP_CHAINGUN ) {
		// do we have it on for the machinegun?
		if ( 1 ) {
			// the server will use this exact time (it'll be serverTime on that end)
			int seed = cg.oldTime % 256;
			float r, u;
			trace_t tr;
			qboolean flesh;
			int fleshEntityNum = 0;
			vec3_t endPoint;

			// do everything exactly like the server does

			r = Q_random(&seed) * M_PI * 2.0f;
			u = sin(r) * Q_crandom(&seed) * CHAINGUN_SPREAD * 16;
			r = cos(r) * Q_crandom(&seed) * CHAINGUN_SPREAD * 16;

			VectorMA( muzzlePoint, 8192*16, forward, endPoint );
			VectorMA( endPoint, r, right, endPoint );
			VectorMA( endPoint, u, up, endPoint );

			CG_Trace(&tr, muzzlePoint, NULL, NULL, endPoint, cg.predictedPlayerState.clientNum, MASK_SHOT );

			if ( tr.surfaceFlags & SURF_NOIMPACT ) {
				return;
			}

			// snap the endpos to integers, but nudged towards the line
			SnapVectorTowards( tr.endpos, muzzlePoint );

			// do bullet impact
			if ( tr.entityNum < MAX_CLIENTS ) {
				flesh = qtrue;
				fleshEntityNum = tr.entityNum;
			} else {
				flesh = qfalse;
			}

			// do the bullet impact
			CG_Bullet( tr.endpos, cg.predictedPlayerState.clientNum, tr.plane.normal, flesh, fleshEntityNum );
			//Com_Printf( "Predicted bullet\n" );
		}
	} else if ((cg_ratPredictMissiles.integer > 0 && (cgs.ratFlags & RAT_PREDICTMISSILES))
		       	&& (ent->weapon == WP_PLASMAGUN
			    || ent->weapon == WP_ROCKET_LAUNCHER 
			    || ent->weapon == WP_GRENADE_LAUNCHER
			    || ent->weapon == WP_BFG
			    || ent->weapon == WP_PROX_LAUNCHER
			    || ent->weapon == WP_NAILGUN
			   )
		   ) {
		predictedMissile_t	*pm;
		refEntity_t	*bolt;

		if (cg.snap->ps.pm_flags & PMF_FOLLOW) {
			return;
		}

		if (CG_ReliablePing() > cgs.delagMissileMaxLatency) {
			return;
		}

		// calculate the muzzle point the way the server sees it (snapped vectors)
		VectorCopy( cg.predictedPlayerState.origin, muzzlePoint );
		//SnapVector(muzzlePoint);
		muzzlePoint[2] += cg.predictedPlayerState.viewheight;
		// get forward, right, and up
		AngleVectors( cg.predictedPlayerState.viewangles, forward, right, up );
		VectorMA( muzzlePoint, 14, forward, muzzlePoint );
		// snap again
		//SnapVector(muzzlePoint);

		if (ent->weapon == WP_NAILGUN) {
			CG_PredictNailgunMissile(ent, muzzlePoint, forward, right, up);
			return;
		}


		if(ent->weapon==WP_ROCKET_LAUNCHER && cgs.ovaQlPhysics)
            BG_QLRocketMuzzle(cg.predictedPlayerState.origin,cg.predictedPlayerState.viewheight,
                             cg.predictedPlayerState.pm_flags,forward,muzzlePoint);
        pm = CG_BasePredictMissile(ent, muzzlePoint);

		bolt = &pm->refEntity;

		switch (ent->weapon) {
			case WP_PLASMAGUN:
				VectorScale(forward, PLASMA_VELOCITY, pm->pos.trDelta);
				SnapVector(pm->pos.trDelta);
				pm->pos.trType = TR_LINEAR;
				bolt->reType = RT_SPRITE;
				bolt->radius = 10.0f;
				bolt->rotation = 0;
				bolt->customShader = cgs.media.plasmaBallShader;
                OVA_OwnerColor(cg.predictedPlayerState.clientNum,bolt->shaderRGBA); /* Predicted plasma owner, before selective FX greyscale. */
				// NOTE RETURN!
				return;
			case WP_ROCKET_LAUNCHER:
				VectorScale(forward, cgs.rocketSpeed, pm->pos.trDelta);
				SnapVector(pm->pos.trDelta);
				pm->pos.trType = TR_LINEAR;
				break;
			case WP_GRENADE_LAUNCHER:
				forward[2] += 0.2f;
				VectorNormalize( forward );
				VectorScale(forward,cgs.ovaVanilla?700:GRENADE_VELOCITY,pm->pos.trDelta);
				SnapVector(pm->pos.trDelta);
				pm->pos.trType = TR_GRAVITY;
                /* RUNTIME113: prediction uses the same owner color as server missiles. */
                /* Runtime119: same two-band model as authoritative rendering. */
                OVA_OwnerColor(cg.predictedPlayerState.clientNum,bolt->shaderRGBA);
                break;
			case WP_BFG:
				VectorScale(forward, BFG_VELOCITY, pm->pos.trDelta);
				SnapVector(pm->pos.trDelta);
				pm->pos.trType = TR_LINEAR;
				break;
			case WP_PROX_LAUNCHER:
				forward[2] += 0.2f;
				VectorScale(forward, PROXMINE_VELOCITY, pm->pos.trDelta);
				SnapVector(pm->pos.trDelta);
				pm->pos.trType = TR_GRAVITY;
				break;
		}
		CG_FinishPredictMissileModel(ent, pm);
		if (ent->weapon == WP_PROX_LAUNCHER && cg.predictedPlayerState.persistant[PERS_TEAM] == TEAM_BLUE) {
			bolt->hModel = cgs.media.blueProxMine;
		}
	}
}

predictedMissile_t *CG_BasePredictMissile( entityState_t *ent,  vec3_t muzzlePoint ) {
	predictedMissile_t	*pm;
	refEntity_t	*bolt;
	int lifetime = CG_ReliablePing() + PMISSILE_WINDOWTIME(cgs.sv_fps);
    int nudge=(ent->weapon==WP_ROCKET_LAUNCHER && cgs.ovaQlPhysics)?BG_QLRocketPrestep():cgs.predictedMissileNudge;

    /* A delayed snapshot can arrive one server frame after the nominal
     * prediction window. Keep the same Rocket alive for its visual handoff. */
    if (ent->weapon == WP_ROCKET_LAUNCHER && cgs.ovaQlPhysics)
        lifetime += 1000 / cgs.sv_fps;
	pm = CG_AllocPMissile();
	pm->removeTime = cg.time + lifetime;
	pm->weapon = ent->weapon;

	bolt = &pm->refEntity;

	VectorCopy(muzzlePoint, pm->pos.trBase);
	// oldTime is our attackTime
	pm->pos.trTime = cg.oldTime-nudge;

	/* The authoritative server launches Preshoot missiles immediately.
     * Keep the legacy FIGHT clamp only when Preshoot is not active. */
    if (BG_IsElimGT(cgs.gametype)
            && !(cgs.gametype == GT_ELIMINATION && cgs.ovaPreRoundShooting &&
                 cgs.ovaRoundCountdownEnd > cg.time)
			&& cg.warmup == 0 && cgs.roundStartTime 
			&& (pm->pos.trTime + nudge) < cgs.roundStartTime) {
		pm->pos.trTime = cgs.roundStartTime - nudge;
	}

	VectorCopy( muzzlePoint, bolt->origin );
	VectorCopy( muzzlePoint, bolt->oldorigin );

	return pm;
}

int CG_ReliablePing( void ) {
	return CG_ReliablePingFromSnaps(cg.snap, cg.nextSnap);
}

int CG_ReliablePingFromSnaps(snapshot_t *snap, snapshot_t *nextSnap) {
	int ping = 999;

	if (snap) {
		ping = snap->ping;
	}

	if (ping >= 999 && snap && nextSnap && (snap != nextSnap)) {
		// cg.snap->ping caps out at around 248
		// so try calculating the ping a different way
		ping = (snap->serverTime - nextSnap->ps.commandTime);
	}

	if (ping > 999) {
		ping = 999;
	} else if (ping < 0) {
		ping = 0;
	}

	return ping;
}

void CG_FinishPredictMissileModel( entityState_t *ent, predictedMissile_t *pm ) {
	refEntity_t	*bolt = &pm->refEntity;

	bolt->reType = RT_MODEL;
	bolt->rotation = 0;
	bolt->hModel = cg_weapons[ent->weapon].missileModel;
	bolt->renderfx = cg_weapons[ent->weapon].missileRenderfx | RF_NOSHADOW;
}

void CG_PredictNailgunMissile( entityState_t *ent, vec3_t muzzlePoint, vec3_t forward, vec3_t right, vec3_t up ) {
	predictedMissile_t	*pm;
	int i;
	int seed = cg.oldTime % 256;
	float		r, u, scale;
	vec3_t		dir;
	vec3_t		end;

	for (i = 0; i < NUM_NAILSHOTS; ++i) {
		pm = CG_BasePredictMissile(ent, muzzlePoint);

		r = Q_random(&seed) * M_PI * 2.0f;
		u = sin(r) * Q_crandom(&seed) * NAILGUN_SPREAD * 16;
		r = cos(r) * Q_crandom(&seed) * NAILGUN_SPREAD * 16;
		VectorMA( muzzlePoint, 8192 * 16, forward, end);
		VectorMA (end, r, right, end);
		VectorMA (end, u, up, end);
		VectorSubtract( end, muzzlePoint, dir );
		VectorNormalize( dir );

		scale = NAIL_BASE_VELOCITY + Q_random(&seed) * NAIL_RND_VELOCITY;
		VectorScale( dir, scale, pm->pos.trDelta );
		SnapVector( pm->pos.trDelta );

		pm->pos.trType = TR_LINEAR;

		CG_FinishPredictMissileModel(ent, pm);
	}

}



/*
=================
CG_AddBoundingBox

Draws a bounding box around a player.  Called from CG_Player.
=================
*/
void CG_AddBoundingBox( centity_t *cent ) {
	polyVert_t verts[4];
	clientInfo_t *ci;
	int i;
	vec3_t mins = {-15, -15, -24};
	vec3_t maxs = {15, 15, 32};
	float extx, exty, extz;
	vec3_t corners[8];
	qhandle_t bboxShader, bboxShader_nocull;

	if ( !cg_drawBBox.integer ) {
		return;
	}

	// don't draw it if it's us in first-person
	if ( cent->currentState.number == cg.predictedPlayerState.clientNum &&
			!cg.renderingThirdPerson ) {
		return;
	}

	// don't draw it for dead players
	if ( cent->currentState.eFlags & EF_DEAD ) {
		return;
	}

	// get the shader handles
	bboxShader = trap_R_RegisterShader( "bbox" );
	bboxShader_nocull = trap_R_RegisterShader( "bbox_nocull" );

	// if they don't exist, forget it
	if ( !bboxShader || !bboxShader_nocull ) {
		return;
	}

	// get the player's client info
	ci = &cgs.clientinfo[cent->currentState.clientNum];

	// if it's us
	if ( cent->currentState.number == cg.predictedPlayerState.clientNum ) {
		// use the view height
		maxs[2] = cg.predictedPlayerState.viewheight + 6;
	}
	else {
		int x, zd, zu;

		// otherwise grab the encoded bounding box
		x = (cent->currentState.solid & 255);
		zd = ((cent->currentState.solid>>8) & 255);
		zu = ((cent->currentState.solid>>16) & 255) - 32;

		mins[0] = mins[1] = -x;
		maxs[0] = maxs[1] = x;
		mins[2] = -zd;
		maxs[2] = zu;
	}

	// get the extents (size)
	extx = maxs[0] - mins[0];
	exty = maxs[1] - mins[1];
	extz = maxs[2] - mins[2];

	
	// set the polygon's texture coordinates
	verts[0].st[0] = 0;
	verts[0].st[1] = 0;
	verts[1].st[0] = 0;
	verts[1].st[1] = 1;
	verts[2].st[0] = 1;
	verts[2].st[1] = 1;
	verts[3].st[0] = 1;
	verts[3].st[1] = 0;

	// set the polygon's vertex colors
	if ( ci->team == TEAM_RED ) {
		for ( i = 0; i < 4; i++ ) {
			verts[i].modulate[0] = 160;
			verts[i].modulate[1] = 0;
			verts[i].modulate[2] = 0;
			verts[i].modulate[3] = 255;
		}
	}
	else if ( ci->team == TEAM_BLUE ) {
		for ( i = 0; i < 4; i++ ) {
			verts[i].modulate[0] = 0;
			verts[i].modulate[1] = 0;
			verts[i].modulate[2] = 192;
			verts[i].modulate[3] = 255;
		}
	}
	else {
		for ( i = 0; i < 4; i++ ) {
			verts[i].modulate[0] = 0;
			verts[i].modulate[1] = 128;
			verts[i].modulate[2] = 0;
			verts[i].modulate[3] = 255;
		}
	}

	VectorAdd( cent->lerpOrigin, maxs, corners[3] );

	VectorCopy( corners[3], corners[2] );
	corners[2][0] -= extx;

	VectorCopy( corners[2], corners[1] );
	corners[1][1] -= exty;

	VectorCopy( corners[1], corners[0] );
	corners[0][0] += extx;

	for ( i = 0; i < 4; i++ ) {
		VectorCopy( corners[i], corners[i + 4] );
		corners[i + 4][2] -= extz;
	}

	// top
	VectorCopy( corners[0], verts[0].xyz );
	VectorCopy( corners[1], verts[1].xyz );
	VectorCopy( corners[2], verts[2].xyz );
	VectorCopy( corners[3], verts[3].xyz );
	trap_R_AddPolyToScene( bboxShader, 4, verts );

	// bottom
	VectorCopy( corners[7], verts[0].xyz );
	VectorCopy( corners[6], verts[1].xyz );
	VectorCopy( corners[5], verts[2].xyz );
	VectorCopy( corners[4], verts[3].xyz );
	trap_R_AddPolyToScene( bboxShader, 4, verts );

	// top side
	VectorCopy( corners[3], verts[0].xyz );
	VectorCopy( corners[2], verts[1].xyz );
	VectorCopy( corners[6], verts[2].xyz );
	VectorCopy( corners[7], verts[3].xyz );
	trap_R_AddPolyToScene( bboxShader_nocull, 4, verts );

	// left side
	VectorCopy( corners[2], verts[0].xyz );
	VectorCopy( corners[1], verts[1].xyz );
	VectorCopy( corners[5], verts[2].xyz );
	VectorCopy( corners[6], verts[3].xyz );
	trap_R_AddPolyToScene( bboxShader_nocull, 4, verts );

	// right side
	VectorCopy( corners[0], verts[0].xyz );
	VectorCopy( corners[3], verts[1].xyz );
	VectorCopy( corners[7], verts[2].xyz );
	VectorCopy( corners[4], verts[3].xyz );
	trap_R_AddPolyToScene( bboxShader_nocull, 4, verts );

	// bottom side
	VectorCopy( corners[1], verts[0].xyz );
	VectorCopy( corners[0], verts[1].xyz );
	VectorCopy( corners[4], verts[2].xyz );
	VectorCopy( corners[5], verts[3].xyz );
	trap_R_AddPolyToScene( bboxShader_nocull, 4, verts );
}

/*
================
CG_Cvar_ClampInt

Clamps a cvar between two integer values, returns qtrue if it had to.
================
*/
qboolean CG_Cvar_ClampInt( const char *name, vmCvar_t *vmCvar, int min, int max ) {
	if ( vmCvar->integer > max ) {
		CG_Printf( "Allowed values are %d to %d.\n", min, max );

		Com_sprintf( vmCvar->string, MAX_CVAR_VALUE_STRING, "%d", max );
		vmCvar->value = max;
		vmCvar->integer = max;

		trap_Cvar_Set( name, vmCvar->string );
		return qtrue;
	}

	if ( vmCvar->integer < min ) {
		CG_Printf( "Allowed values are %d to %d.\n", min, max );

		Com_sprintf( vmCvar->string, MAX_CVAR_VALUE_STRING, "%d", min );
		vmCvar->value = min;
		vmCvar->integer = min;

		trap_Cvar_Set( name, vmCvar->string );
		return qtrue;
	}

	return qfalse;
}
