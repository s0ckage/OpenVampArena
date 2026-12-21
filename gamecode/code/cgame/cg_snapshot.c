/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
//
// cg_snapshot.c -- things that happen on snapshot transition,
// not necessarily every single rendered frame

#include "cg_local.h"
#include "../../../code/qcommon/ova_race_ghost.h"

/* Use the real snapshot and CGAME's model state to distinguish an omitted
 * player from a received player whose model is still loading. */
static void CG_DebugJoinPlayers(qboolean initial) {
    static unsigned int previous[2];
    static unsigned int previousModeled[2];
    static int mapStart;
    unsigned int players[2]={0,0},modeled[2]={0,0};
    int i;
    if (!cg_debugEvents.integer) return;
    if (initial || cg.mapRestart) mapStart = cg.snap->serverTime;
    if (cg.snap->serverTime - mapStart > 12000) return;

    for (i=0;i<cg.snap->numEntities;++i) {
        const entityState_t *state = &cg.snap->entities[i];
        const int client = state->clientNum;
        const clientInfo_t *info;
        unsigned int bit;
        if (state->eType != ET_PLAYER || state->eFlags & EF_DEAD ||
            client < 0 || client >= MAX_CLIENTS || state->number != client) continue;
        info = &cgs.clientinfo[client];
        bit = 1u << (client & 31);
        players[client >> 5] |= bit;
        if (info->infoValid && info->headModel && info->legsModel && info->torsoModel)
            modeled[client >> 5] |= bit;
    }
    if (initial || players[0]!=previous[0] || players[1]!=previous[1] ||
        modeled[0]!=previousModeled[0] || modeled[1]!=previousModeled[1]) {
        CG_Printf("OVA_JOIN_PLAYERS time=%i client=%i snapshot=%08x/%08x ready=%08x/%08x\n",
                  cg.snap->serverTime,cg.snap->ps.clientNum,players[0],players[1],modeled[0],modeled[1]);
        memcpy(previous,players,sizeof(players));
        memcpy(previousModeled,modeled,sizeof(modeled));
    }
}


/*
==================
CG_ResetEntity
==================
*/
static void CG_ResetEntity( centity_t *cent ) {
	// if the previous snapshot this entity was updated in is at least
	// an event window back in time then we can reset the previous event
	if ( cent->snapShotTime < cg.time - EVENT_VALID_MSEC ) {
		cent->previousEvent = 0;
	}

	cent->ovaPlasmaFlightValid = cent->ovaPlasmaFlightHit = qfalse;
	cent->ovaMissileMotionReset = qtrue;
	cent->trailTime = cg.snap->serverTime;
	if (cent->currentState.eType == ET_MISSILE) {
		cent->trailTime = MIN(cent->currentState.pos.trTime+cgs.predictedMissileNudge, cent->trailTime);
	}
	if (cent->currentState.eType == ET_MISSILE) {
		cent->projectileNudge = CG_ReliablePing();
		memset(&cent->missileStatus, 0, sizeof(cent->missileStatus));
	}

	VectorCopy (cent->currentState.origin, cent->lerpOrigin);
	VectorCopy (cent->currentState.angles, cent->lerpAngles);
	if ( cent->currentState.eType == ET_PLAYER ) {
		CG_ResetPlayerEntity( cent );
	} else if (cent->currentState.eType == ET_GENERAL && !cent->currentState.modelindex &&
	           cent->currentState.generic1 == OVA_RACE_GHOST_ENTITY) {
		memset(&cent->pe, 0, sizeof(cent->pe));
		cent->pe.legs.yawAngle = cent->pe.torso.yawAngle = cent->currentState.apos.trBase[YAW];
	}
}

void CG_UpdateQuiet ( centity_t *cent ) {
	if (cent->currentState.eType == ET_PLAYER) {
		// this may be set by ratmod/rat server engine to indicate
		// that this player entity was broadcast only for teleporter prediction
		// and may not make any sounds
		if (cent->currentState.time2 == 1) {
			cent->quiet = qtrue;
		} else {
			cent->quiet = qfalse;
		}
	} else {
		cent->quiet = qfalse;
	}
}


/*
===============
CG_TransitionEntity

cent->nextState is moved to cent->currentState and events are fired
===============
*/
//unlagged - early transitioning
// used to be static, now needed to transition entities from within cg_ents.c
void CG_TransitionEntity( centity_t *cent ) {
	cent->currentState = cent->nextState;
	cent->currentValid = qtrue;

	// reset if the entity wasn't in the last frame or was teleported
	if ( !cent->interpolate ) {
		CG_ResetEntity( cent );
	}

	// clear the next state.  if will be set by the next CG_SetNextSnap
	cent->interpolate = qfalse;

	CG_UpdateQuiet( cent );

	// check for events
	CG_CheckEvents( cent );
}


/*
==================
CG_SetInitialSnapshot

This will only happen on the very first snapshot, or
on tourney restarts.  All other times will use 
CG_TransitionSnapshot instead.

FIXME: Also called by map_restart?
==================
*/
void CG_SetInitialSnapshot( snapshot_t *snap ) {
	int				i;
	centity_t		*cent;
	entityState_t	*state;

	cg.snap = snap;
	if ( cg.replayPlayback ) cg.replayCueTime = cg.time;

	BG_PlayerStateToEntityState( &snap->ps, &cg_entities[ snap->ps.clientNum ].currentState, qfalse );
	cg_entities[ cg.snap->ps.clientNum ].quiet = qfalse;

	// sort out solid entities
	CG_BuildSolidList();

	CG_ExecuteNewServerCommands( snap->serverCommandSequence );

	// set our local weapon selection pointer to
	// what the server has indicated the current weapon is
	CG_Respawn();

	for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
		state = &cg.snap->entities[ i ];
		cent = &cg_entities[ state->number ];

		memcpy(&cent->currentState, state, sizeof(entityState_t));
		//cent->currentState = *state;
		cent->interpolate = qfalse;
		cent->currentValid = qtrue;

		CG_ResetEntity( cent );

		CG_UpdateQuiet( cent );

		// check for events
		CG_CheckEvents( cent );
	}
	CG_DebugJoinPlayers(qtrue);
}


/*
===================
CG_TransitionSnapshot

The transition point from snap to nextSnap has passed
===================
*/
static void CG_SnapshotHealthFeedback( const snapshot_t *previous, const snapshot_t *current ) {
	const playerState_t *ps = &current->ps;
	const playerState_t *old = &previous->ps;
	int loss, healing;
	unsigned slot;

	if ( ps->clientNum != old->clientNum || ps->persistant[PERS_SPAWN_COUNT] != old->persistant[PERS_SPAWN_COUNT] ||
	     ps->persistant[PERS_TEAM] != old->persistant[PERS_TEAM] || cg.mapRestart ||
	     ((current->snapFlags ^ previous->snapFlags) & SNAPFLAG_SERVERCOUNT) ) {
		memset(cg.ovaHealthLoss, 0, sizeof(cg.ovaHealthLoss));
		cg.ovaHealthLossNext = 0;
		memset(cg.ovaVampHeal, 0, sizeof(cg.ovaVampHeal));
		cg.ovaVampHealNext = 0;
		return;
	}
	if ( ps->pm_type == PM_INTERMISSION || ps->persistant[PERS_TEAM] == TEAM_SPECTATOR )
		return;

	healing = (OVA_VAMP_HEAL(ps->stats[STAT_MOVEMENT_KEYS]) -
		OVA_VAMP_HEAL(old->stats[STAT_MOVEMENT_KEYS])) & OVA_VAMP_HEAL_MAX;
	if ( healing ) {
		slot = cg.ovaVampHealNext++ % (sizeof(cg.ovaVampHeal) / sizeof(cg.ovaVampHeal[0]));
		cg.ovaVampHeal[slot].amount = healing;
		cg.ovaVampHeal[slot].time = current->serverTime;
		if (cg_debugEvents.integer)
			CG_Printf("OVA_VAMP_HEAL: time=%d client=%d gain=%d health=%d\n",
				current->serverTime, ps->clientNum, healing, ps->stats[STAT_HEALTH]);
	}
	loss = (OVA_HEALTH_LOSS(ps->stats[STAT_EXTFLAGS]) -
		OVA_HEALTH_LOSS(old->stats[STAT_EXTFLAGS])) & OVA_HEALTH_LOSS_MAX;
	if ( !loss ) return;

	slot = cg.ovaHealthLossNext++ % (sizeof(cg.ovaHealthLoss) / sizeof(cg.ovaHealthLoss[0]));
	cg.ovaHealthLoss[slot].amount = loss;
	cg.ovaHealthLoss[slot].time = current->serverTime;
	if ( ps->stats[STAT_HEALTH] > 0 && ps->pm_type != PM_DEAD )
		CG_PainEvent(&cg.predictedPlayerEntity, ps->clientNum, ps->stats[STAT_HEALTH]);
	if (cg_debugEvents.integer)
		CG_Printf("OVA_RECEIVED_DAMAGE: time=%d client=%d loss=%d health=%d\n",
			current->serverTime, ps->clientNum, loss, ps->stats[STAT_HEALTH]);
}

static void CG_TransitionSnapshot( void ) {
	centity_t			*cent;
	snapshot_t			*oldFrame;
	int					i;

	if ( !cg.snap ) {
		CG_Error( "CG_TransitionSnapshot: NULL cg.snap" );
	}
	if ( !cg.nextSnap ) {
		CG_Error( "CG_TransitionSnapshot: NULL cg.nextSnap" );
	}

	// execute any server string commands before transitioning entities
	CG_ExecuteNewServerCommands( cg.nextSnap->serverCommandSequence );

	// if we had a map_restart, set everthing with initial
	if ( !cg.snap ) {
	}

	// clear the currentValid flag for all entities in the existing snapshot
	for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
		cent = &cg_entities[ cg.snap->entities[ i ].number ];
		cent->currentValid = qfalse;
	}

	// move nextSnap to snap and do the transitions
	oldFrame = cg.snap;
	cg.snap = cg.nextSnap;
	CG_SnapshotHealthFeedback(oldFrame, cg.snap);
	/* Elimination uses the authoritative match cue. A player-state transition
	 * alone also occurs during resets and does not establish a match result. */
	if ( cgs.gametype != GT_ELIMINATION && cgs.ovaQLMatchEnd &&
	     !cg.warmup && oldFrame->ps.pm_type != PM_INTERMISSION &&
	     cg.snap->ps.pm_type == PM_INTERMISSION )
		OVA_PlayMatchEndSound(cg.snap->serverTime);

	BG_PlayerStateToEntityState( &cg.snap->ps, &cg_entities[ cg.snap->ps.clientNum ].currentState, qfalse );
	cg_entities[ cg.snap->ps.clientNum ].interpolate = qfalse;
	cg_entities[ cg.snap->ps.clientNum ].quiet = qfalse;

	for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
		cent = &cg_entities[ cg.snap->entities[ i ].number ];
		CG_TransitionEntity( cent );

		// remember time of snapshot this entity was last updated in
		cent->snapShotTime = cg.snap->serverTime;
	}
	CG_DebugJoinPlayers(qfalse);

	cg.nextSnap = NULL;

	// check for playerstate transition events
	if ( oldFrame ) {
		playerState_t	*ops, *ps;

		ops = &oldFrame->ps;
		ps = &cg.snap->ps;
		// teleporting checks are irrespective of prediction
		if ( ( ps->eFlags ^ ops->eFlags ) & EF_TELEPORT_BIT ) {
			cg.thisFrameTeleport = qtrue;	// will be cleared by prediction code
			cg.cameraCut = qtrue;
		}

		// if we are not doing client side movement prediction for any
		// reason, then the client events and view changes will be issued now
		if ( cg.demoPlayback || (cg.snap->ps.pm_flags & PMF_FOLLOW)
			|| cg_nopredict.integer || cg_synchronousClients.integer ) {
			CG_TransitionPlayerState( ps, ops );
		}
	}

}


/*
===================
CG_SetNextSnap

A new snapshot has just been read in from the client system.
===================
*/
static void CG_SetNextSnap( snapshot_t *snap ) {
	int					num;
	entityState_t		*es;
	centity_t			*cent;

	cg.nextSnap = snap;
    OVA_RoundSnapshotCue(snap);

	BG_PlayerStateToEntityState( &snap->ps, &cg_entities[ snap->ps.clientNum ].nextState, qfalse );
	cg_entities[ cg.snap->ps.clientNum ].interpolate = qtrue;

	// check for extrapolation errors
	for ( num = 0 ; num < snap->numEntities ; num++ ) {
		es = &snap->entities[num];
		cent = &cg_entities[ es->number ];

		memcpy(&cent->nextState, es, sizeof(entityState_t));
		//cent->nextState = *es;

		// if this frame is a teleport, or the entity wasn't in the
		// previous frame, don't interpolate
		if ( !cent->currentValid || ( ( cent->currentState.eFlags ^ es->eFlags ) & EF_TELEPORT_BIT )  ) {
			cent->interpolate = qfalse;
		} else {
			cent->interpolate = qtrue;
		}

		if (es->eType == ET_MISSILE) {
			// either teleport bit was flipped or it's at least set
			// ( can happen if the missile teleported already the
			// first tiem it's seen)
			if (cent->currentValid) {
				cent->missileTeleported |= ( ( cent->currentState.eFlags ^ es->eFlags ) & EF_TELEPORT_BIT );
			} else {
				cent->missileTeleported = es->eFlags & EF_TELEPORT_BIT;
			}
		} else {
			cent->missileTeleported = qfalse;
		}
	}

	// if the next frame is a teleport for the playerstate, we
	// can't interpolate during demos
	if ( cg.snap && ( ( snap->ps.eFlags ^ cg.snap->ps.eFlags ) & EF_TELEPORT_BIT ) ) {
		cg.nextFrameTeleport = qtrue;
	} else {
		cg.nextFrameTeleport = qfalse;
	}

	// if changing follow mode, don't interpolate
	if ( cg.nextSnap->ps.clientNum != cg.snap->ps.clientNum ) {
		cg.nextFrameTeleport = qtrue;
	}

	// if changing server restarts, don't interpolate
	if ( ( cg.nextSnap->snapFlags ^ cg.snap->snapFlags ) & SNAPFLAG_SERVERCOUNT ) {
		cg.nextFrameTeleport = qtrue;
	}

	// sort out solid entities
	CG_BuildSolidList();
}


/*
========================
CG_ReadNextSnapshot

This is the only place new snapshots are requested
This may increment cgs.processedSnapshotNum multiple
times if the client system fails to return a
valid snapshot.
========================
*/
static snapshot_t *CG_ReadNextSnapshot( void ) {
	qboolean	r;
	snapshot_t	*dest;

	if ( cg.latestSnapshotNum > cgs.processedSnapshotNum + 1000 ) {
		CG_Printf( "WARNING: CG_ReadNextSnapshot: way out of range, %i > %i", 
			cg.latestSnapshotNum, cgs.processedSnapshotNum );
	}

	while ( cgs.processedSnapshotNum < cg.latestSnapshotNum ) {
		// decide which of the two slots to load it into
		if ( cg.snap == &cg.activeSnapshots[0] ) {
			dest = &cg.activeSnapshots[1];
		} else {
			dest = &cg.activeSnapshots[0];
		}

		// try to read the snapshot from the client system
		cgs.processedSnapshotNum++;
		r = trap_GetSnapshot( cgs.processedSnapshotNum, dest );

		// FIXME: why would trap_GetSnapshot return a snapshot with the same server time
		if ( cg.snap && r && dest->serverTime == cg.snap->serverTime ) {
			//continue;
		}

		// if it succeeded, return
		if ( r ) {
			CG_AddLagometerSnapshotInfo( dest );
			return dest;
		}

		// a GetSnapshot will return failure if the snapshot
		// never arrived, or  is so old that its entities
		// have been shoved off the end of the circular
		// buffer in the client system.

		// record as a dropped packet
		CG_AddLagometerSnapshotInfo( NULL );

		// If there are additional snapshots, continue trying to
		// read them.
	}

	// nothing left to read
	return NULL;
}


/*
============
CG_ProcessSnapshots

We are trying to set up a renderable view, so determine
what the simulated time is, and try to get snapshots
both before and after that time if available.

If we don't have a valid cg.snap after exiting this function,
then a 3D game view cannot be rendered.  This should only happen
right after the initial connection.  After cg.snap has been valid
once, it will never turn invalid.

Even if cg.snap is valid, cg.nextSnap may not be, if the snapshot
hasn't arrived yet (it becomes an extrapolating situation instead
of an interpolating one)

============
*/
void CG_ProcessSnapshots( void ) {
	snapshot_t		*snap;
	int				n;

	// see what the latest snapshot the client system has is
	trap_GetCurrentSnapshotNumber( &n, &cg.latestSnapshotTime );
	if ( n != cg.latestSnapshotNum ) {
		if ( n < cg.latestSnapshotNum ) {
			// this should never happen
			CG_Error( "CG_ProcessSnapshots: n < cg.latestSnapshotNum" );
		}
		cg.latestSnapshotNum = n;
	}

	// If we have yet to receive a snapshot, check for it.
	// Once we have gotten the first snapshot, cg.snap will
	// always have valid data for the rest of the game
	while ( !cg.snap ) {
		snap = CG_ReadNextSnapshot();
		if ( !snap ) {
			// we can't continue until we get a snapshot
			return;
		}

		// set our weapon selection to what
		// the playerstate is currently using
		if ( !( snap->snapFlags & SNAPFLAG_NOT_ACTIVE ) ) {
			CG_SetInitialSnapshot( snap );
            if(cgs.gametype==GT_RACE)CG_RadarMeasure();
		}
	}

	// loop until we either have a valid nextSnap with a serverTime
	// greater than cg.time to interpolate towards, or we run
	// out of available snapshots
	do {
		// if we don't have a nextframe, try and read a new one in
		if ( !cg.nextSnap ) {
			snap = CG_ReadNextSnapshot();

			// if we still don't have a nextframe, we will just have to
			// extrapolate
			if ( !snap ) {
				break;
			}

			CG_SetNextSnap( snap );


			// if time went backwards, we have a level restart
			if ( cg.nextSnap->serverTime < cg.snap->serverTime ) {
				CG_Error( "CG_ProcessSnapshots: Server time went backwards" );
			}
		}

		// if our time is < nextFrame's, we have a nice interpolating state
		// The time below is clamped to the current snapshot after this loop.
		// Retain the next snapshot when the clock is behind the current one.
		if ( cg.time < cg.nextSnap->serverTime ) {
			break;
		}

		// we have passed the transition from nextFrame to frame
		CG_TransitionSnapshot();
        if(cgs.gametype==GT_RACE)CG_RadarMeasure();
	} while ( 1 );

	// assert our valid conditions upon exiting
	if ( cg.snap == NULL ) {
		CG_Error( "CG_ProcessSnapshots: cg.snap == NULL" );
	}
	if ( cg.time < cg.snap->serverTime ) {
		// this can happen right after a vid_restart
		cg.time = cg.snap->serverTime;
	}
	if ( cg.nextSnap != NULL && cg.nextSnap->serverTime <= cg.time ) {
		CG_Error( "CG_ProcessSnapshots: cg.nextSnap->serverTime <= cg.time" );
	}

}

