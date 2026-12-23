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
// cg_predict.c -- this file generates cg.predictedPlayerState by either
// interpolating between snapshots from the server or locally predicting
// ahead the client's movement.
// It also handles local physics interaction, like fragments bouncing off walls

#include "cg_local.h"

static pmove_t cg_pmove;

/* The playerstate event buffer retains event IDs, but no shot pose.
 * Record the pose on the command that generates each predicted rail event. */
typedef struct {
    qboolean valid;
    int sequence;
    int commandTime;
    vec3_t origin;
    vec3_t angles;
} predictedRailShot_t;
static predictedRailShot_t predictedRailShots[MAX_PS_EVENTS];

static void CG_RememberRailShot( const playerState_t *ps, int previousSequence ) {
    int sequence;
    if ( ps->weapon != WP_RAILGUN || ps->eventSequence == previousSequence ) {
        return;
    }
    for ( sequence = MAX(previousSequence, ps->eventSequence - MAX_PS_EVENTS);
          sequence < ps->eventSequence; ++sequence ) {
        const int slot = sequence & (MAX_PS_EVENTS - 1);
        predictedRailShot_t *shot = &predictedRailShots[slot];
        if ( ps->events[slot] != EV_FIRE_WEAPON ) {
            continue;
        }
        shot->valid = qtrue;
        shot->sequence = sequence;
        shot->commandTime = ps->commandTime;
        VectorCopy( ps->origin, shot->origin );
        shot->origin[2] += ps->viewheight;
        VectorCopy( ps->viewangles, shot->angles );
    }
}

railFireEvent_t CG_PresentRailFire( const playerState_t *ps, int eventSequence, int weapon ) {
    const predictedRailShot_t *shot = &predictedRailShots[eventSequence & (MAX_PS_EVENTS - 1)];
    const int history = eventSequence & (MAX_PREDICTED_EVENTS - 1);
    const qboolean predicted = shot->valid && shot->sequence == eventSequence;
    const int commandTime = predicted ? shot->commandTime : -1;
    const int owner = ps->clientNum;
    vec3_t muzzle, forward, right, up, end;
    trace_t trace;

    if ( cg.demoPlayback || owner != cg.clientNum || (ps->pm_flags & PMF_FOLLOW) ||
         cg_nopredict.integer || cg_synchronousClients.integer ||
         ( !predicted && weapon != WP_RAILGUN ) ) {
        return RAIL_FIRE_NORMAL;
    }

    // A snapshot acknowledging a displayed shot can make the same event
    // sequence new again to the prediction transition. Suppress that echo.
    // A newly predicted command can reuse an index after a rejected prediction.
    if ( cg.presentedRailFires[history].valid &&
         cg.presentedRailFires[history].sequence == eventSequence &&
         ( !predicted || cg.presentedRailFires[history].commandTime == commandTime ) ) {
        return RAIL_FIRE_ALREADY_PLAYED;
    }
    cg.presentedRailFires[history].valid = qtrue;
    cg.presentedRailFires[history].sequence = eventSequence;
    cg.presentedRailFires[history].commandTime = commandTime;

    if ( !predicted ) {
        return RAIL_FIRE_NORMAL;
    }
    if ( cgs.delagHitscan && cg_effectOpacity[OVA_OPACITY_RAIL] > 0.0f ) {
        AngleVectors( shot->angles, forward, right, up );
        VectorMA( shot->origin, 14, forward, muzzle );
        VectorMA( muzzle, 8192, forward, end );
        CG_Trace( &trace, muzzle, vec3_origin, vec3_origin, end, owner, CONTENTS_SOLID );
        VectorMA( muzzle, 4, right, muzzle );
        VectorMA( muzzle, -1, up, muzzle );
        CG_RailTrail( &cgs.clientinfo[owner], muzzle, trace.endpos, qtrue );
        if ( cg_debugEvents.integer > 1 ) {
            CG_Printf( "OVA_RAIL_PREDICT cmd=%d yaw=%.3f pitch=%.3f end=%.3f,%.3f,%.3f\n",
                shot->commandTime, shot->angles[YAW], shot->angles[PITCH],
                trace.endpos[0], trace.endpos[1], trace.endpos[2] );
        }
    }
    return RAIL_FIRE_PREDICTED;
}

static	int			cg_numSolidEntities;
 // MAX_ENTITIES_IN_SNAPSHOT + 1 to make sure predictedPlayerEntity fits in there
typedef struct {
	centity_t *cent;
	const entityState_t *brush;
	qboolean presentationSolid;
} cgSolidEntity_t;

static cgSolidEntity_t cg_solidEntities[MAX_ENTITIES_IN_SNAPSHOT + 1];
static const entityState_t *cg_predictionBrushes[MAX_ENTITIES_IN_SNAPSHOT];
static int cg_numPredictionBrushes;
static const snapshot_t *cg_solidSnapshot;
static	int			cg_numTriggerEntities;
static	centity_t	*cg_triggerEntities[MAX_ENTITIES_IN_SNAPSHOT];

/*
====================
CG_BuildSolidList

When a new cg.snap has been set, this function builds a sublist
of the entities that are actually solid, to make for more
efficient collision detection
====================
*/
static const snapshot_t *CG_PredictionSnapshot( void ) {
	return cg.nextSnap && !cg.nextFrameTeleport && !cg.thisFrameTeleport ? cg.nextSnap : cg.snap;
}

static qboolean CG_IsPredictionTrigger( int type ) {
	return type == ET_ITEM || type == ET_PUSH_TRIGGER || type == ET_TELEPORT_TRIGGER;
}

void CG_BuildSolidList( void ) {
	const snapshot_t *snap = CG_PredictionSnapshot();
	cgSolidEntity_t *solid;
	int i;

	cg_solidSnapshot = snap;
	cg_numSolidEntities = 0;
	cg_numTriggerEntities = 0;
	cg_numPredictionBrushes = 0;

	if ( cg.validPPS && cg.predictedPlayerState.pm_type == PM_NORMAL &&
		 cg.predictedPlayerEntity.currentState.eType == ET_PLAYER &&
		 cg.predictedPlayerEntity.currentState.solid ) {
		solid = &cg_solidEntities[cg_numSolidEntities++];
		solid->cent = &cg.predictedPlayerEntity;
		solid->brush = NULL;
		solid->presentationSolid = qtrue;
	}
	for ( i = 0; i < snap->numEntities; ++i ) {
		const entityState_t *state = &snap->entities[i];
		const entityState_t *brush = state->solid == SOLID_BMODEL && !CG_IsPredictionTrigger( state->eType ) ? state : NULL;
		centity_t *cent = &cg_entities[state->number];
		qboolean presentationSolid;

		if (brush) {
			cg_predictionBrushes[cg_numPredictionBrushes++] = brush;
		}
		if ( CG_IsPredictionTrigger( cent->currentState.eType ) ) {
			cg_triggerEntities[cg_numTriggerEntities++] = cent;
			presentationSolid = qfalse;
		} else {
			presentationSolid = cent->nextState.solid != 0;
		}
		if ( brush || presentationSolid ) {
			solid = &cg_solidEntities[cg_numSolidEntities++];
			solid->cent = cent;
			solid->brush = brush;
			solid->presentationSolid = presentationSolid;
		}
	}
}

void CG_EncodePlayerBBox( pmove_t *pm, entityState_t *ent) {
	int i, j, k;

	ent->solid = 0;
	if (!pm || !pm->ps ||pm->ps->pm_type != PM_NORMAL) {
		return;
	}

	// Encoding logic from trap_LinkEntity
	
	// assume that x/y are equal and symetric
	i = pm->maxs[0];
	if (i<1)
		i = 1;
	if (i>255)
		i = 255;

	// z is not symetric
	j = (-pm->mins[2]);
	if (j<1)
		j = 1;
	if (j>255)
		j = 255;

	// and z maxs can be negative...
	k = (pm->maxs[2]+32);
	if (k<1)
		k = 1;
	if (k>255)
		k = 255;

	ent->solid = (k<<16) | (j<<8) | i;
}

/*
====================
CG_ClipMoveToEntities

====================
*/
/* Movement queries use brush translation and rotation from the same snapshot as playerState. */
static void CG_PredictionBrushPose( const entityState_t *brush, vec3_t origin, vec3_t angles ) {
	BG_EvaluateTrajectory( &brush->pos, cg.physicsTime, origin );
	BG_EvaluateTrajectory( &brush->apos, cg.physicsTime, angles );
}

#include "../game/bg_ova_hit.h"
static void CG_ClipMoveToEntities ( const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end,
							int skipNumber, int mask, qboolean predict, trace_t *tr ) {
	int			i, x, zd, zu;
	trace_t		trace;
	const entityState_t *ent;
	clipHandle_t 	cmodel;
	vec3_t		bmins, bmaxs;
	vec3_t		origin, angles;
	centity_t	*cent;

	for ( i = 0 ; i < cg_numSolidEntities ; i++ ) {
		const cgSolidEntity_t *solid = &cg_solidEntities[i];

		cent = solid->cent;
		ent = &cent->currentState;
		if ( predict && solid->brush ) {
			ent = solid->brush;
		} else if ( !solid->presentationSolid || (predict && ent->solid == SOLID_BMODEL) ) {
			continue;
		}

        if(cgs.gametype==GT_ELIMINATION && (ent->eFlags&EF_DEAD))continue;
		if ( ent->number == skipNumber ) {
			continue;
		}

		if ( ent->solid == SOLID_BMODEL ) {
			// special value for bmodel
			cmodel = trap_CM_InlineModel( ent->modelindex );
			if ( predict ) {
				CG_PredictionBrushPose( ent, origin, angles );
			} else {
				VectorCopy( cent->lerpAngles, angles );
				BG_EvaluateTrajectory( &ent->pos, cg.physicsTime, origin );
			}
		} else {
			// encoded bbox
			x = (ent->solid & 255);
			zd = ((ent->solid>>8) & 255);
			zu = ((ent->solid>>16) & 255) - 32;

			bmins[0] = bmins[1] = -x;
			bmaxs[0] = bmaxs[1] = x;
			bmins[2] = -zd;
			bmaxs[2] = zu;

            if (!predict && mask==MASK_SHOT && cgs.ovaQlPhysics && ent->eType==ET_PLAYER &&
                !(ent->eFlags & EF_DEAD) && (!mins || VectorCompare(mins,vec3_origin)) &&
                (!maxs || VectorCompare(maxs,vec3_origin))) {
                OVA_PlayerShot(&trace,start,end,cent->lerpOrigin,bmins,bmaxs);
                if(trace.fraction<tr->fraction) {
                    trace.entityNum=ent->number;
                    *tr=trace;
                }
                if(tr->allsolid)return;
                continue;
            }
            cmodel = trap_CM_TempBoxModel( bmins, bmaxs );
			VectorCopy( vec3_origin, angles );
			VectorCopy( cent->lerpOrigin, origin );
		}


		trap_CM_TransformedBoxTrace ( &trace, start, end,
			mins, maxs, cmodel,  mask, origin, angles);

		if (trace.allsolid || trace.fraction < tr->fraction) {
			trace.entityNum = ent->number;
			*tr = trace;
		} else if (trace.startsolid) {
			tr->startsolid = qtrue;
		}
		if ( tr->allsolid ) {
			return;
		}
	}
}

/*
================
CG_Trace
================
*/
static void CG_TraceEntities( trace_t *result, const vec3_t start, const vec3_t mins, const vec3_t maxs,
							  const vec3_t end, int skipNumber, int mask, qboolean predict ) {
	trace_t trace;

	trap_CM_BoxTrace( &trace, start, end, mins, maxs, 0, mask );
	trace.entityNum = trace.fraction != 1.0f ? ENTITYNUM_WORLD : ENTITYNUM_NONE;
	CG_ClipMoveToEntities( start, mins, maxs, end, skipNumber, mask, predict, &trace );
	*result = trace;
}

void CG_Trace( trace_t *result, const vec3_t start, const vec3_t mins, const vec3_t maxs,
			   const vec3_t end, int skipNumber, int mask ) {
	CG_TraceEntities( result, start, mins, maxs, end, skipNumber, mask, qfalse );
}

static void CG_PredictionTrace( trace_t *result, const vec3_t start, const vec3_t mins, const vec3_t maxs,
							   const vec3_t end, int skipNumber, int mask ) {
	CG_TraceEntities( result, start, mins, maxs, end, skipNumber, mask, qtrue );
}

/*
================
CG_PointContents
================
*/
static int CG_EntityPointContents( const vec3_t point, int passEntityNum, qboolean predict ) {
	int i;
	int contents = trap_CM_PointContents( point, 0 );
	const int count = predict ? cg_numPredictionBrushes : cg_numSolidEntities;

	for ( i = 0; i < count; ++i ) {
		const cgSolidEntity_t *solid = predict ? NULL : &cg_solidEntities[i];
		const entityState_t *ent = predict ? cg_predictionBrushes[i] : &solid->cent->currentState;
		clipHandle_t cmodel;

		if ( (solid && (!solid->presentationSolid || ent->solid != SOLID_BMODEL)) ||
			 ent->number == passEntityNum ) {
			continue;
		}
		cmodel = trap_CM_InlineModel( ent->modelindex );
		if ( !cmodel ) {
			continue;
		}

		if ( predict ) {
			vec3_t origin, angles;
			CG_PredictionBrushPose( ent, origin, angles );
			contents |= trap_CM_TransformedPointContents( point, cmodel, origin, angles );
		} else {
			const centity_t *cent = solid->cent;
			contents |= trap_CM_TransformedPointContents( point, cmodel, cent->lerpOrigin, cent->lerpAngles );
		}
	}

	return contents;
}

int CG_PointContents( const vec3_t point, int passEntityNum ) {
	return CG_EntityPointContents( point, passEntityNum, qfalse );
}

static int CG_PredictionPointContents( const vec3_t point, int passEntityNum ) {
	return CG_EntityPointContents( point, passEntityNum, qtrue );
}


/*
========================
CG_InterpolatePlayerState

Generates cg.predictedPlayerState by interpolating between
cg.snap->player_state and cg.nextFrame->player_state
========================
*/
static void CG_InterpolatePlayerState( qboolean grabAngles ) {
	float			f;
	int				i;
	playerState_t	*out;
	snapshot_t		*prev, *next;

	out = &cg.predictedPlayerState;
	prev = cg.snap;
	next = cg.nextSnap;

	*out = cg.snap->ps;

	// if we are still allowing local input, short circuit the view angles
	if ( grabAngles ) {
		usercmd_t	cmd;
		int			cmdNum;

		cmdNum = trap_GetCurrentCmdNumber();
		if ( trap_GetUserCmd( cmdNum, &cmd ) ) {
			PM_UpdateViewAngles( out, &cmd );
		}
	}

	// if the next frame is a teleport, we can't lerp to it
	if ( cg.nextFrameTeleport ) {
		return;
	}

	if ( !next || next->serverTime <= prev->serverTime ) {
		return;
	}

	f = (float)( cg.time - prev->serverTime ) / ( next->serverTime - prev->serverTime );

	i = next->ps.bobCycle;
	if ( i < prev->ps.bobCycle ) {
		i += 256;		// handle wraparound
	}
	out->bobCycle = prev->ps.bobCycle + f * ( i - prev->ps.bobCycle );

	for ( i = 0 ; i < 3 ; i++ ) {
		out->origin[i] = prev->ps.origin[i] + f * (next->ps.origin[i] - prev->ps.origin[i] );
		if ( !grabAngles ) {
			out->viewangles[i] = LerpAngle( 
				prev->ps.viewangles[i], next->ps.viewangles[i], f );
		}
		out->velocity[i] = prev->ps.velocity[i] + 
			f * (next->ps.velocity[i] - prev->ps.velocity[i] );
	}

}

qboolean CG_ItemPredictionDangerous(centity_t *item) {
	if (item->currentState.time2 > 0 
			&& cg.time + CG_ReliablePing() + 10 >= item->currentState.time2) {
		// item is about to disappear, so don't predict it
		return qtrue;
	}
	if (!cg_predictItemsNearPlayers.integer) {
		int i;
		centity_t *player;
		for (i = 0; i < MAX_CLIENTS; ++i) {
			if (i == cg.clientNum) {
				continue;
			}
			player = &cg_entities[i];

			if (!player->currentValid || player->currentState.eType != ET_PLAYER) {
				continue;
			}

			//CG_Printf("porigin = %f %f %f, iorigin = %f %f %f \nDistance = %f\n", 
			//		player->lerpOrigin[0],
			//		player->lerpOrigin[1],
			//		player->lerpOrigin[2],
			//		item->currentState.origin[0],
			//		item->currentState.origin[1],
			//		item->currentState.origin[2],
			//		Distance(item->currentState.origin, player->currentState.origin));

			if (Distance(item->currentState.origin, player->lerpOrigin) > 192) {
				continue;
			}

			// TODO: trace maybe?

			// player is close by, don't predict
			return qtrue;

		}
	}
	return qfalse;
}

/*
===================
CG_TouchItem
===================
*/
static void CG_TouchItem( centity_t *cent ) {
	gitem_t		*item;
	//For instantgib
	//qboolean	canBePicked;

	//if(cgs.gametype == GT_ELIMINATION || cgs.gametype == GT_LMS)
	//	return; //No weapon pickup in elimination
	
	// items can only be picked up during the round
	if (BG_IsElimGT(cgs.gametype) && cgs.roundStartTime > cg.time && cg.warmup == 0) {
		return;
	}

	//normally we can
	//canBePicked = qtrue;

	//// TODO: is this even needed? 
	////But in instantgib, rocket arena, and CTF_ELIMINATION we normally can't:
	//if(cgs.nopickup || cgs.gametype == GT_CTF_ELIMINATION)
	//	canBePicked = qfalse;

	if ( !cg_predictItems.integer ) {
		return;
	}
	if ( !BG_PlayerTouchesItem( &cg.predictedPlayerState, &cent->currentState, cg.time, (cgs.ratFlags & RAT_EASYPICKUP) ? 1 : 0) ) {
		return;
	}

	// never pick an item up twice in a prediction
	if ( cent->miscTime == cg.time ) {
		return;
	}

	if ( !BG_CanItemBeGrabbed( cgs.gametype, &cent->currentState, &cg.predictedPlayerState ) ) {
		return;		// can't hold it
	}

	if (cent->currentState.time && cent->currentState.time  > cg.time) {
		// item was recently dropped by player using \drop, prevent
		// pickup (so dropping player doesn't re-pickup it immediately
		return;
	}

	item = &bg_itemlist[ cent->currentState.modelindex ];

	if (item->giType == IT_TEAM) {
		//// Special case for flags.  
		//// We don't predict touching our own flag
		//if( cgs.gametype == GT_1FCTF ) {
		//	if( item->giTag == PW_NEUTRALFLAG ) {
		//		canBePicked = qtrue;
		//	}
		//}
		//	//if( cgs.gametype == GT_CTF || cgs.gametype == GT_CTF_ELIMINATION || cgs.gametype == GT_HARVESTER ) {
		//	//	if (cg.predictedPlayerState.persistant[PERS_TEAM] == TEAM_RED &&
		//	//		item->giTag == PW_REDFLAG) {
		//	//		return;
		//	//	}
		//	//	if (cg.predictedPlayerState.persistant[PERS_TEAM] == TEAM_BLUE &&
		//	//		item->giTag == PW_BLUEFLAG) {
		//	//		return;
		//	//	}
		//	//Even in instantgib, we can predict our enemy flag
		//	if (cg.predictedPlayerState.persistant[PERS_TEAM] == TEAM_RED &&
		//			item->giTag == PW_BLUEFLAG && (!(cgs.elimflags&EF_ONEWAY) || cgs.attackingTeam == TEAM_RED)) {
		//		canBePicked = qtrue;
		//	}
		//	if (cg.predictedPlayerState.persistant[PERS_TEAM] == TEAM_BLUE &&
		//			item->giTag == PW_REDFLAG && (!(cgs.elimflags&EF_ONEWAY) || cgs.attackingTeam == TEAM_BLUE)) {
		//		canBePicked = qtrue;
		//	}
		//}
		
		if( cgs.gametype == GT_CTF_ELIMINATION ) {
			if (cgs.elimflags & EF_ONEWAY && cg.predictedPlayerState.persistant[PERS_TEAM] != cgs.attackingTeam) {
				return;
			}
		}

		//Currently we don't predict anything in Double Domination because it looks like we take a flag
		if( cgs.gametype == GT_DOUBLE_D ) {
			if(cgs.redflag == TEAM_NONE)
				return; //Can never pick if just one flag is NONE (because then the other is too)
			if(item->giTag == PW_REDFLAG){ //at point A
				//if(cgs.redflag != cg.predictedPlayerState.persistant[PERS_TEAM]) //not already taken
				//	trap_S_StartLocalSound( cgs.media.hitSound , CHAN_ANNOUNCER );
				return;
			}	
			if(item->giTag == PW_BLUEFLAG){ //at point B
				//if(cgs.blueflag != cg.predictedPlayerState.persistant[PERS_TEAM]) //already taken
				//	trap_S_StartLocalSound( cgs.media.hitSound , CHAN_ANNOUNCER );
				return;
			}	
		}
	}

	if (CG_ItemPredictionDangerous(cent)) {
		return;
	}

	// grab it
	//if(canBePicked)
	//{
	
	BG_AddPredictableEventToPlayerstate( EV_ITEM_PICKUP, cent->currentState.modelindex , &cg.predictedPlayerState);

	// remove it from the frame so it won't be drawn
	cent->currentState.eFlags |= EF_NODRAW;
	cent->nextState.eFlags |= EF_NODRAW;

	// don't touch it again this prediction
	cent->miscTime = cg.time;

	// if its a weapon, give them some predicted ammo so the autoswitch will work
	if ( item->giType == IT_WEAPON ) {
		cg.predictedPlayerState.stats[ STAT_WEAPONS ] |= 1 << item->giTag;
		if (cg_predictWeapons.integer && cg.predictedPlayerState.ammo[ item->giTag ] < item->quantity) {
			cg.predictedPlayerState.ammo[ item->giTag ] = item->quantity;
		} else if ( !cg.predictedPlayerState.ammo[ item->giTag ] ) {
			cg.predictedPlayerState.ammo[ item->giTag ] = 1;
		}
	}
	//}
}


qboolean CG_MissileTouchedPortal(const vec3_t start, const vec3_t end) {
	int			i;
	trace_t		trace;
	entityState_t	*ent;
	clipHandle_t cmodel;
	centity_t	*cent;

	for ( i = 0 ; i < cg_numTriggerEntities ; i++ ) {
		cent = cg_triggerEntities[ i ];
		ent = &cent->currentState;

		if ( ent->solid != SOLID_BMODEL ) {
			continue;
		}

		cmodel = trap_CM_InlineModel( ent->modelindex );
		if ( !cmodel ) {
			continue;
		}

		trap_CM_BoxTrace( &trace, start, end,
			NULL, NULL, cmodel, -1 );

		//if ( !trace.startsolid ) {
		//	continue;
		//}
		if (trace.fraction == 1.0) {
			continue;
		}

		if ( ent->eType == ET_TELEPORT_TRIGGER ) {
			return qtrue;
		}
	}
	return qfalse;
}

/*
=========================
CG_TouchTriggerPrediction

Predict push triggers and items
=========================
*/
static void CG_TouchTriggerPrediction( void ) {
	int			i;
	trace_t		trace;
	entityState_t	*ent;
	clipHandle_t cmodel;
	centity_t	*cent;
	qboolean	spectator;

	// dead clients don't activate triggers
	if ( cg.predictedPlayerState.stats[STAT_HEALTH] <= 0 ) {
		return;
	}

	spectator = ( cg.predictedPlayerState.pm_type == PM_SPECTATOR );

	if ( cg.predictedPlayerState.pm_type != PM_NORMAL && !spectator ) {
		return;
	}

	for ( i = 0 ; i < cg_numTriggerEntities ; i++ ) {
		cent = cg_triggerEntities[ i ];
		ent = &cent->currentState;

		if ( ent->eType == ET_ITEM && !spectator ) {
			CG_TouchItem( cent );
			continue;
		}

		if ( ent->solid != SOLID_BMODEL ) {
			continue;
		}

		cmodel = trap_CM_InlineModel( ent->modelindex );
		if ( !cmodel ) {
			continue;
		}

		trap_CM_BoxTrace( &trace, cg.predictedPlayerState.origin, cg.predictedPlayerState.origin, 
			cg_pmove.mins, cg_pmove.maxs, cmodel, -1 );

		if ( !trace.startsolid ) {
			continue;
		}

		if ( ent->eType == ET_TELEPORT_TRIGGER ) {
			if (cg_predictTeleport.integer && ent->generic1 && !cg.predictedTeleports) {
				qboolean noAngles;

				// only predict 1 teleport until we get confirmation from the server
				cg.predictedTeleports++;
				if ( cg.cameraTeleportCommandTime != cg_pmove.cmd.serverTime ) {
					cg.cameraTeleportCommandTime = cg_pmove.cmd.serverTime;
					cg.cameraCut = qtrue;
				}
						
				// teleporter has unique destination
				VectorCopy( ent->origin2, cg.predictedPlayerState.origin );

				cg.predictedPlayerState.origin[2] += 1;
				noAngles = (ent->angles2[0] > 999999.0);
				if (!noAngles) {
					int			i;
					// spit the player out
					AngleVectors( ent->angles2, cg.predictedPlayerState.velocity, NULL, NULL );
					VectorScale( cg.predictedPlayerState.velocity, 400, cg.predictedPlayerState.velocity );
					cg.predictedPlayerState.pm_time = 160;
					cg.predictedPlayerState.pm_flags |= PMF_TIME_KNOCKBACK;

					switch (cgs.movement) {
					case MOVEMENT_CPM_CPMA:
					case MOVEMENT_CPM_DEFRAG:
						break;
					default:
						// reset rampjump
						cg.predictedPlayerState.stats[STAT_JUMPTIME] = 0;
					}
					// Reset crouch slide.
					cg.predictedPlayerState.stats[STAT_EXTFLAGS] &= EXTFL_SLIDING;
					cg.predictedPlayerState.stats[STAT_SLIDETIMEOUT] = 0;

					// set the delta angle
					for (i=0 ; i<3 ; i++) {
						int		cmdAngle;

						cmdAngle = ANGLE2SHORT(ent->angles2[i]);
						cg.predictedPlayerState.delta_angles[i] = cmdAngle - cg_pmove.cmd.angles[i];
					}
					VectorCopy (ent->angles2, cg.predictedPlayerState.viewangles );
				}
			} else {
				cg.hyperspace = qtrue;
			}
			//cg.hyperspace = qtrue;
		} else if ( ent->eType == ET_PUSH_TRIGGER ) {
			BG_TouchJumpPad( &cg.predictedPlayerState, ent );
		}
	}

	// if we didn't touch a jump pad this pmove frame
	if ( cg.predictedPlayerState.jumppad_frame != cg.predictedPlayerState.pmove_framecount ) {
		cg.predictedPlayerState.jumppad_frame = 0;
		cg.predictedPlayerState.jumppad_ent = 0;
	}
}

//unlagged - optimized prediction
#define ABS(x) ((x) < 0 ? (-(x)) : (x))

static int IsUnacceptableError( playerState_t *ps, playerState_t *pps ) {
	vec3_t delta;
	int i;

	if ( pps->pm_type != ps->pm_type ||
			pps->pm_flags != ps->pm_flags ||
			pps->pm_time != ps->pm_time ) {
		return 1;
	}

	VectorSubtract( pps->origin, ps->origin, delta );
	if ( VectorLengthSquared( delta ) > 0.1f * 0.1f ) {
		if ( cg_showmiss.integer ) {
			CG_Printf("delta: %.2f  ", VectorLength(delta) );
		}
		return 2;
	}

	VectorSubtract( pps->velocity, ps->velocity, delta );
	if ( VectorLengthSquared( delta ) > 0.1f * 0.1f ) {
		if ( cg_showmiss.integer ) {
			CG_Printf("delta: %.2f  ", VectorLength(delta) );
		}
		return 3;
	}

	if ( pps->weaponTime != ps->weaponTime ||
			pps->gravity != ps->gravity ||
			pps->speed != ps->speed ||
			pps->delta_angles[0] != ps->delta_angles[0] ||
			pps->delta_angles[1] != ps->delta_angles[1] ||
			pps->delta_angles[2] != ps->delta_angles[2] || 
			pps->groundEntityNum != ps->groundEntityNum ) {
		return 4;
	}

	if ( pps->legsTimer != ps->legsTimer ||
			pps->legsAnim != ps->legsAnim ||
			pps->torsoTimer != ps->torsoTimer ||
			pps->torsoAnim != ps->torsoAnim ||
			pps->movementDir != ps->movementDir ) {
		return 5;
	}

	VectorSubtract( pps->grapplePoint, ps->grapplePoint, delta );
	if ( VectorLengthSquared( delta ) > 0.1f * 0.1f ) {
		return 6;
	}

	if ( pps->eFlags != ps->eFlags ) {
		return 7;
	}

	if ( pps->eventSequence != ps->eventSequence ) {
		return 8;
	}

	for ( i = 0; i < MAX_PS_EVENTS; i++ ) {
		if ( pps->events[i] != ps->events[i] ||
				pps->eventParms[i] != ps->eventParms[i] ) {
			return 9;
		}
	}

	if ( pps->externalEvent != ps->externalEvent ||
			pps->externalEventParm != ps->externalEventParm ||
			pps->externalEventTime != ps->externalEventTime ) {
		return 10;
	}

	if ( pps->clientNum != ps->clientNum ||
			pps->weapon != ps->weapon ||
			pps->weaponstate != ps->weaponstate ) {
		return 11;
	}

	if ( ABS(pps->viewangles[0] - ps->viewangles[0]) > 1.0f ||
			ABS(pps->viewangles[1] - ps->viewangles[1]) > 1.0f ||
			ABS(pps->viewangles[2] - ps->viewangles[2]) > 1.0f ) {
		return 12;
	}

	if ( pps->viewheight != ps->viewheight ) {
		return 13;
	}

	if ( pps->damageEvent != ps->damageEvent ||
			pps->damageYaw != ps->damageYaw ||
			pps->damagePitch != ps->damagePitch ||
			pps->damageCount != ps->damageCount ) {
		return 14;
	}

	for ( i = 0; i < MAX_STATS; i++ ) {
		if ( pps->stats[i] != ps->stats[i] ) {
			return 15;
		}
	}

	for ( i = 0; i < MAX_PERSISTANT; i++ ) {
		if ( pps->persistant[i] != ps->persistant[i] ) {
			return 16;
		}
	}

	for ( i = 0; i < MAX_POWERUPS; i++ ) {
		if ( pps->powerups[i] != ps->powerups[i] ) {
			return 17;
		}
	}

	for ( i = 0; i < MAX_WEAPONS; i++ ) {
		if ( pps->ammo[i] != ps->ammo[i] ) {
			return 18;
		}
	}

	if ( pps->generic1 != ps->generic1 ||
			pps->loopSound != ps->loopSound ||
			pps->jumppad_ent != ps->jumppad_ent ) {
		return 19;
	}

	return 0;
}
//unlagged - optimized prediction

float CG_PredictionErrorFraction( int time ) {
	if ( cg_errorDecay.value <= 0.0f )
		return 0.0f;
	return Com_Clamp( 0.0f, 1.0f, 1.0f - ( time - cg.predictedErrorTime ) / cg_errorDecay.value );
}

static void CG_ReconcilePredictionError( const playerState_t *oldPlayerState ) {
	vec3_t	delta;
	float	len;

	if ( cg.thisFrameTeleport ) {
		// a teleport will not cause an error decay
		VectorClear( cg.predictedError );
		if ( cg_showmiss.integer ) {
			CG_Printf( "PredictionTeleport\n" );
		}
		cg.thisFrameTeleport = qfalse;
	} else {
		vec3_t	adjusted;
		CG_AdjustPositionForMover( cg.predictedPlayerState.origin,
			cg.predictedPlayerState.groundEntityNum, cg.physicsTime, cg.oldTime, adjusted );

		if ( cg_showmiss.integer ) {
			if (!VectorCompare( oldPlayerState->origin, adjusted )) {
				CG_Printf("prediction error\n");
			}
		}
		VectorSubtract( oldPlayerState->origin, adjusted, delta );
		len = VectorLength( delta );
		if ( len > 0.1 ) {
			if ( cg_showmiss.integer ) {
				CG_Printf( "Prediction miss: %f snap=%d cmd=%d render=%d "
					"originDelta=(%f %f %f) velocityBefore=(%f %f %f) velocityAfter=(%f %f %f)\n",
					len, cg.physicsTime, oldPlayerState->commandTime, cg.time,
					delta[0], delta[1], delta[2],
					oldPlayerState->velocity[0], oldPlayerState->velocity[1], oldPlayerState->velocity[2],
					cg.predictedPlayerState.velocity[0], cg.predictedPlayerState.velocity[1],
					cg.predictedPlayerState.velocity[2] );
			}
			if ( cg_errorDecay.value > 0.0f ) {
				// The correction is anchored to the previous rendered position.
				const float f = CG_PredictionErrorFraction( cg.oldTime );
				if ( f > 0 && cg_showmiss.integer ) {
					CG_Printf("Double prediction decay: %f\n", f);
				}
				VectorScale( cg.predictedError, f, cg.predictedError );
			} else {
				VectorClear( cg.predictedError );
			}
			VectorAdd( delta, cg.predictedError, cg.predictedError );
			cg.predictedErrorTime = cg.oldTime;
		}
	}
}

/*
=================
CG_PredictPlayerState

Generates cg.predictedPlayerState for the current cg.time
cg.predictedPlayerState is guaranteed to be valid after exiting.

For demo playback, this will be an interpolation between two valid
playerState_t.

For normal gameplay, it will be the result of predicted usercmd_t on
top of the most recent playerState_t received from the server.

Each new snapshot will usually have one or more new usercmd over the last,
but we simulate all unacknowledged commands each time, not just the new ones.
This means that on an internet connection, quite a few pmoves may be issued
each frame.

OPTIMIZE: don't re-simulate unless the newly arrived snapshot playerState_t
differs from the predicted one.  Would require saving all intermediate
playerState_t during prediction.

We detect prediction errors and allow them to be decayed off over several frames
to ease the jerk.
=================
*/
void CG_PredictPlayerState( void ) {
	int			cmdNum, current, firstCmd;
	playerState_t	oldPlayerState;
	qboolean	moved;
	usercmd_t	oldestCmd;
	usercmd_t	latestCmd;
	const snapshot_t *physicsSnap;
//unlagged - optimized prediction
	int stateIndex = 0, predictCmd = 0; //Sago: added initializing
	int numPredicted = 0, numPlayedBack = 0; // debug code
//unlagged - optimized prediction

	memset( predictedRailShots, 0, sizeof(predictedRailShots) );
	cg.hyperspace = qfalse;	// will be set if touching a trigger_teleport
	cg.predictedTeleports = 0;

	// if this is the first frame we must guarantee
	// predictedPlayerState is valid even if there is some
	// other error condition
	if ( !cg.validPPS ) {
		cg.validPPS = qtrue;
		cg.predictedPlayerState = cg.snap->ps;
	}


	// demo playback just copies the moves
	if ( cg.demoPlayback || (cg.snap->ps.pm_flags & PMF_FOLLOW) ) {
		CG_InterpolatePlayerState( qfalse );
		CG_EncodePlayerBBox(NULL, &cg.predictedPlayerEntity.currentState);
		return;
	}

	// non-predicting local movement will grab the latest angles
    if(cgs.gametype==GT_ELIMINATION && cg.clientNum>=0 && cg.clientNum<MAX_CLIENTS &&
       cgs.clientinfo[cg.clientNum].team!=TEAM_SPECTATOR && cg.snap->ps.pm_type==PM_SPECTATOR &&
       !(cg.snap->ps.pm_flags&PMF_FOLLOW)) {CG_InterpolatePlayerState(qtrue);return;}
	if ( cg_nopredict.integer || cg_synchronousClients.integer ) {
		CG_InterpolatePlayerState( qtrue );
		CG_EncodePlayerBBox(NULL, &cg.predictedPlayerEntity.currentState);
		return;
	}

	// prepare for pmove
	cg_pmove.ps = &cg.predictedPlayerState;
	cg_pmove.trace = CG_PredictionTrace;
	cg_pmove.pointcontents = CG_PredictionPointContents;
	if ( cg_pmove.ps->pm_type == PM_DEAD ) {
		cg_pmove.tracemask = MASK_PLAYERSOLID & ~CONTENTS_BODY;
	}
	else {
		cg_pmove.tracemask = MASK_PLAYERSOLID;
        if(cgs.gametype==GT_RACE)cg_pmove.tracemask &= ~CONTENTS_BODY;
	}
	if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR ) {
		cg_pmove.tracemask &= ~CONTENTS_BODY;	// spectators can fly through bodies
	}
	if (cgs.ratFlags & RAT_NOINVISWALLS) {
		cg_pmove.tracemask &= ~CONTENTS_PLAYERCLIP;
	}
	cg_pmove.noFootsteps = cgs.ovaFootsteps<0 ?
        ((cgs.dmflags & DF_NO_FOOTSTEPS)>0) : !cgs.ovaFootsteps;

	// save the state before the pmove so we can detect transitions
	oldPlayerState = cg.predictedPlayerState;

	current = trap_GetCurrentCmdNumber();

	if ( !trap_GetUserCmd( current, &latestCmd ) ) {
		return;
	}

	// Find the oldest retained command. A failed read does not write its
	// output, and older engines may expose a shorter history.
	firstCmd = MAX( 0, current - CMD_BACKUP + 1 );
	while ( firstCmd < current && !trap_GetUserCmd( firstCmd, &oldestCmd ) ) {
		++firstCmd;
	}
	if ( firstCmd == current ) {
		oldestCmd = latestCmd;
	}

	// If the inputs right after the snapshot are gone, retain the last
	// good prediction instead of applying a later input across the gap.
	physicsSnap = CG_PredictionSnapshot();
	if ( oldestCmd.serverTime > physicsSnap->ps.commandTime
		&& oldestCmd.serverTime < cg.time ) {	// special check for map_restart
		if ( cg_showmiss.integer ) {
			CG_Printf ("exceeded PACKET_BACKUP on commands\n");
		}
		// Position cannot be replayed across missing commands. The matching
		// latest usercmd still supplies the current aim for this player.
		if ( !cg.thisFrameTeleport && !cg.nextFrameTeleport &&
			cg.predictedPlayerState.clientNum == physicsSnap->ps.clientNum &&
			cg.predictedPlayerState.pm_type == physicsSnap->ps.pm_type ) {
			PM_UpdateViewAngles( &cg.predictedPlayerState, &latestCmd );
		}
		return;
	}


	// get the most recent information we have, even if
	// the server time is beyond our current cg.time,
	// because predicted player positions are going to 
	// be ahead of everything else anyway
	if ( cg_solidSnapshot != physicsSnap ) {
		CG_BuildSolidList();
	}
	cg.predictedPlayerState = physicsSnap->ps;
	cg.physicsTime = physicsSnap->serverTime;

	if ( pmove_msec.integer < 8 ) {
		trap_Cvar_Set("pmove_msec", "8");
	}
	else if (pmove_msec.integer > 33) {
		trap_Cvar_Set("pmove_msec", "33");
	}

	cg_pmove.pmove_fixed = pmove_fixed.integer;// | cg_pmove_fixed.integer;
	cg_pmove.pmove_msec = pmove_msec.integer;
        cg_pmove.pmove_float = pmove_float.integer;
        cg_pmove.pmove_flags = cgs.dmflags;
        cg_pmove.pmove_ratflags = cgs.ratFlags;
        cg_pmove.pmove_movement = cgs.movement;
        cg_pmove.ovaVanilla = cgs.ovaVanilla;
        cg_pmove.ovaQlPhysics = cgs.ovaQlPhysics;
        cg_pmove.ovaClanArenaLanding = BG_UsesArenaLanding(cgs.gametype, cgs.ovaQlPhysics);
        OVA_MoveApply(&cg_pmove,&cgs.ovaMovement);
        cg_pmove.ovaCurveBoost=OVA_UseVampMovementBoost(cgs.gametype,&cgs.ovaMovement);
        cg_pmove.ovaArenaSteps = cgs.gametype==GT_ELIMINATION && cgs.ovaMovement.official;
        cg_pmove.ovaRaceDownhill = cgs.gametype==GT_RACE && !cgs.ovaMovement.official;

//unlagged - optimized prediction
	// Like the comments described above, a player's state is entirely
	// re-predicted from the last valid snapshot every client frame, which
	// can be really, really, really slow.  Every old command has to be
	// run again.  For every client frame that is *not* directly after a
	// snapshot, this is unnecessary, since we have no new information.
	// For those, we'll play back the predictions from the last frame and
	// predict only the newest commands.  Essentially, we'll be doing
	// an incremental predict instead of a full predict.
	//
	// If we have a new snapshot, we can compare its player state's command
	// time to the command times in the queue to find a match.  If we find
	// a matching state, and the predicted version has not deviated, we can
	// use the predicted state as a base - and also do an incremental predict.
	//
	// With this method, we get incremental predicts on every client frame
	// except a frame following a new snapshot in which there was a prediction
	// error.  This yeilds anywhere from a 15% to 40% performance increase,
	// depending on how much of a bottleneck the CPU is.

	if ( cg_optimizePrediction.integer ) {
		if ( cg.nextFrameTeleport || cg.thisFrameTeleport ) {
			// do a full predict
			cg.lastPredictedCommand = 0;
			cg.stateTail = cg.stateHead;
			predictCmd = firstCmd;
		}
		// cg.physicsTime is the current snapshot's serverTime
		// if it's the same as the last one
		else if ( cg.physicsTime == cg.lastServerTime ) {
			// we have no new information, so do an incremental predict
			predictCmd = cg.lastPredictedCommand + 1;
		}
		else {
			// we have a new snapshot

			int i;
			qboolean error = qtrue;

			// loop through the saved states queue
			for ( i = cg.stateHead; i != cg.stateTail; i = (i + 1) % NUM_SAVED_STATES ) {
				// if we find a predicted state whose commandTime matches the snapshot player state's commandTime
				if ( cg.savedPmoveStates[i].commandTime == cg.predictedPlayerState.commandTime ) {
					// make sure the state differences are acceptable
					int errorcode = IsUnacceptableError( &cg.predictedPlayerState, &cg.savedPmoveStates[i] );

					// too much change?
					if ( errorcode ) {
						if ( cg_showmiss.integer ) {
							CG_Printf("errorcode %d at %d\n", errorcode, cg.time);
						}
						// yeah, so do a full predict
						break;
					}

					// this one is almost exact, so we'll copy it in as the starting point
					*cg_pmove.ps = cg.savedPmoveStates[i];
					// advance the head
					cg.stateHead = (i + 1) % NUM_SAVED_STATES;

					// set the next command to predict
					predictCmd = cg.lastPredictedCommand + 1;

					// a saved state matched, so flag it
					error = qfalse;
					break;
				}
			}

			// if no saved states matched
			if ( error ) {
				// do a full predict
				cg.lastPredictedCommand = 0;
				cg.stateTail = cg.stateHead;
				predictCmd = firstCmd;
			}
		}

		// keep track of the server time of the last snapshot so we
		// know when we're starting from a new one in future calls
		cg.lastServerTime = cg.physicsTime;
		stateIndex = cg.stateHead;
	}
//unlagged - optimized prediction

	// run cmds
	moved = qfalse;
	for ( cmdNum = firstCmd ; cmdNum <= current ; cmdNum++ ) {
		const int previousSequence = cg.predictedPlayerState.eventSequence;

		// get the command
		if ( !trap_GetUserCmd( cmdNum, &cg_pmove.cmd ) ) {
			continue;
		}
		if ( cgs.ovaTaunts ) {
			// The server admits the cosmetic pulse. Predict the original weapon.
			cg_pmove.cmd.weapon &= OVA_TAUNT_WEAPON_MASK;
			cg_pmove.cmd.buttons &= ~BUTTON_GESTURE;
		}

		if ( cg_pmove.pmove_fixed ) {
			PM_UpdateViewAngles( cg_pmove.ps, &cg_pmove.cmd );
		}

		// don't do anything if the time is before the snapshot player time
		if ( cg_pmove.cmd.serverTime <= cg.predictedPlayerState.commandTime ) {
            if(cmdNum==current && cg_pmove.cmd.serverTime==cg.predictedPlayerState.commandTime)
                PM_UpdateViewAngles(cg_pmove.ps,&cg_pmove.cmd);
			continue;
		}

		// don't do anything if the command was from a previous map_restart
		if ( cg_pmove.cmd.serverTime > latestCmd.serverTime ) {
			continue;
		}

		// check for a prediction error from last frame
		// on a lan, this will often be the exact value
		// from the snapshot, but on a wan we will have
		// to predict several commands to get to the point
		// we want to compare
		if ( cg.predictedPlayerState.commandTime == oldPlayerState.commandTime ) {
			CG_ReconcilePredictionError( &oldPlayerState );
		}

		// don't predict gauntlet firing, which is only supposed to happen
		// when it actually inflicts damage
		cg_pmove.gauntletHit = qfalse;

		if ( cg_pmove.pmove_fixed ) {
			cg_pmove.cmd.serverTime = ((cg_pmove.cmd.serverTime + pmove_msec.integer-1) / pmove_msec.integer) * pmove_msec.integer;
		}

//unlagged - optimized prediction
		if ( cg_optimizePrediction.integer ) {
			// if we need to predict this command, or we've run out of space in the saved states queue
			if ( cmdNum >= predictCmd || (stateIndex + 1) % NUM_SAVED_STATES == cg.stateHead ) {
				// run the Pmove
				Pmove (&cg_pmove);

				numPredicted++; // debug code

				// record the last predicted command
				cg.lastPredictedCommand = cmdNum;

				// if we haven't run out of space in the saved states queue
				if ( (stateIndex + 1) % NUM_SAVED_STATES != cg.stateHead ) {
					// save the state for the false case (of cmdNum >= predictCmd)
					// in later calls to this function
					cg.savedPmoveStates[stateIndex] = *cg_pmove.ps;
					stateIndex = (stateIndex + 1) % NUM_SAVED_STATES;
					cg.stateTail = stateIndex;
				}
			}
			else {
				numPlayedBack++; // debug code

				if ( cg_showmiss.integer && 
						cg.savedPmoveStates[stateIndex].commandTime != cg_pmove.cmd.serverTime) {
					// this should ONLY happen just after changing the value of pmove_fixed
					CG_Printf( "saved state miss\n" );
				}

				// play back the command from the saved states
				*cg_pmove.ps = cg.savedPmoveStates[stateIndex];

				// go to the next element in the saved states array
				stateIndex = (stateIndex + 1) % NUM_SAVED_STATES;
			}
		}
		else {
			// run the Pmove
			Pmove (&cg_pmove);

			numPredicted++; // debug code
		}
//unlagged - optimized prediction

		CG_RememberRailShot( &cg.predictedPlayerState, previousSequence );
		moved = qtrue;

		// add push trigger movement effects
		CG_TouchTriggerPrediction();

		// check for predictable events that changed from previous predictions
		if (cg_checkChangedEvents.integer) {
			if (!cg_optimizePrediction.integer || cmdNum == cg.lastPredictedCommand) {
				CG_CheckChangedPredictableEvents(&cg.predictedPlayerState);
			}
		}
	}

//unlagged - optimized prediction
	// do a /condump after a few seconds of this
	//CG_Printf("cg.time: %d, numPredicted: %d, numPlayedBack: %d\n", cg.time, numPredicted, numPlayedBack); // debug code
	// if everything is working right, numPredicted should be 1 more than 98%
	// of the time, meaning only ONE predicted move was done in the frame
	// you should see other values for numPredicted after IsUnacceptableError
	// returns nonzero, and that's it
//unlagged - optimized prediction

	if ( cg_showmiss.integer > 1 ) {
		CG_Printf( "[%i : %i] ", cg_pmove.cmd.serverTime, cg.time );
	}

	// A snapshot can correct the last predicted command without a new move.
	if ( !moved && cg.predictedPlayerState.commandTime == oldPlayerState.commandTime ) {
		CG_ReconcilePredictionError( &oldPlayerState );
	}

	// The snapshot origin is still at physicsTime when no command ran.
	// Keep the player on the mover at the same time used to render it.
	{
		float yaw = CG_AdjustPositionForMover( cg.predictedPlayerState.origin,
			cg.predictedPlayerState.groundEntityNum,
			cg.physicsTime, cg.time, cg.predictedPlayerState.origin );
		cg.predictedPlayerState.viewangles[YAW] += yaw;
	}
	if ( !moved && cg_showmiss.integer ) {
		CG_Printf( "not moved\n" );
	}

	// A snapshot can advance the player state without an unacknowledged move.
	// Reconcile its events before the new state becomes the next frame's baseline.

	if ( cg_showmiss.integer ) {
		if (cg.predictedPlayerState.eventSequence > oldPlayerState.eventSequence + MAX_PS_EVENTS) {
			CG_Printf("WARNING: dropped event\n");
		}
	}

	// fire events and other transition triggered things
	CG_TransitionPlayerState( &cg.predictedPlayerState, &oldPlayerState );

	if ( (cg_checkChangedEvents.integer || cg_showmiss.integer) &&
			cg.eventSequence > cg.predictedPlayerState.eventSequence) {
		if (cg_showmiss.integer) {
			CG_Printf("WARNING: double event\n");
		}
		cg.eventSequence = cg.predictedPlayerState.eventSequence;
	}

	CG_EncodePlayerBBox(&cg_pmove, &cg.predictedPlayerEntity.currentState);
}


