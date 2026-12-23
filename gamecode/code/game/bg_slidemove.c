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
// bg_slidemove.c -- part of bg_pmove functionality

#include "../qcommon/q_shared.h"
#include "bg_public.h"
#include "bg_local.h"

/*

input: origin, velocity, bounds, groundPlane, trace function

output: origin, velocity, impacts, stairup boolean

*/

/*
==================
PM_SlideMove

Returns qtrue if the velocity was clipped in some way
==================
*/
#define	MAX_CLIP_PLANES	5
qboolean	PM_SlideMove( qboolean gravity, trace_t *edgeContact, float *edgeTime ) {
	int			bumpcount, numbumps;
	vec3_t		dir;
	float		d;
	int			numplanes;
	vec3_t		planes[MAX_CLIP_PLANES];
	vec3_t		primal_velocity;
	vec3_t		clipVelocity;
	int			i, j, k;
	trace_t	trace;
	vec3_t		end;
	float		time_left;
	float		into;
	vec3_t		endVelocity;
	vec3_t		endClipVelocity;
	
	numbumps = 4;
    if(edgeContact){memset(edgeContact,0,sizeof(*edgeContact));edgeContact->fraction=1.0f;}
    if (edgeTime) *edgeTime = pml.frametime;

	VectorCopy (pm->ps->velocity, primal_velocity);

	if ( gravity ) {
		VectorCopy( pm->ps->velocity, endVelocity );
		endVelocity[2] -= pm->ps->gravity * pml.frametime;
		pm->ps->velocity[2] = ( pm->ps->velocity[2] + endVelocity[2] ) * 0.5;
		primal_velocity[2] = endVelocity[2];
		if ( pml.groundPlane ) {
			// slide along the ground plane
			PM_ClipVelocity (pm->ps->velocity, pml.groundTrace.plane.normal, 
				pm->ps->velocity, OVERCLIP );
		}
	}

	time_left = pml.frametime;

	// never turn against the ground plane
	if ( pml.groundPlane ) {
		numplanes = 1;
		VectorCopy( pml.groundTrace.plane.normal, planes[0] );
	} else {
		numplanes = 0;
	}

	// never turn against original velocity
	VectorNormalize2( pm->ps->velocity, planes[numplanes] );
	numplanes++;

	for ( bumpcount=0 ; bumpcount < numbumps ; bumpcount++ ) {

		// calculate position we are trying to move to
		VectorMA( pm->ps->origin, time_left, pm->ps->velocity, end );

		// see if we can make it there
		pm->trace ( &trace, pm->ps->origin, pm->mins, pm->maxs, end, pm->ps->clientNum, pm->tracemask);

		if (trace.allsolid) {
			// entity is completely trapped in another solid
			pm->ps->velocity[2] = 0;	// don't build up falling damage, but allow sideways acceleration
			return qtrue;
		}

		if (trace.fraction > 0) {
			// actually covered some distance
			VectorCopy (trace.endpos, pm->ps->origin);
		}

		if (trace.fraction == 1) {
			 break;		// moved the entire distance
		}

		/* Optional actual side contact for the existing official Edge sensor.
         * No persistent state; regular movement/knockback integration unchanged. */
        if (edgeContact && edgeContact->fraction == 1.0f &&
            trace.entityNum >= MAX_CLIENTS && fabs(trace.plane.normal[2]) <= 0.25f) {
            *edgeContact = trace;
            if (edgeTime) *edgeTime = pml.frametime - time_left * (1.0f - trace.fraction);
        }

        // save entity for contact
		PM_AddTouchEnt( trace.entityNum );

		time_left -= time_left * trace.fraction;

		if (numplanes >= MAX_CLIP_PLANES) {
			// this shouldn't really happen
			VectorClear( pm->ps->velocity );
			return qtrue;
		}

		//
		// if this is the same plane we hit before, nudge velocity
		// out along it, which fixes some epsilon issues with
		// non-axial planes
		//
		for ( i = 0 ; i < numplanes ; i++ ) {
			if ( DotProduct( trace.plane.normal, planes[i] ) > 0.99 ) {
				VectorAdd( trace.plane.normal, pm->ps->velocity, pm->ps->velocity );
				break;
			}
		}
		if ( i < numplanes ) {
			continue;
		}
		VectorCopy (trace.plane.normal, planes[numplanes]);
		numplanes++;

		//
		// modify velocity so it parallels all of the clip planes
		//

		// find a plane that it enters
		for ( i = 0 ; i < numplanes ; i++ ) {
			into = DotProduct( pm->ps->velocity, planes[i] );
			if ( into >= 0.1 ) {
				continue;		// move doesn't interact with the plane
			}

			// see how hard we are hitting things
			if ( -into > pml.impactSpeed ) {
				pml.impactSpeed = -into;
			}

			// slide along the plane
			PM_ClipVelocity (pm->ps->velocity, planes[i], clipVelocity, OVERCLIP );

			// slide along the plane
			PM_ClipVelocity (endVelocity, planes[i], endClipVelocity, OVERCLIP );

			// see if there is a second plane that the new move enters
			for ( j = 0 ; j < numplanes ; j++ ) {
				if ( j == i ) {
					continue;
				}
				if ( DotProduct( clipVelocity, planes[j] ) >= 0.1 ) {
					continue;		// move doesn't interact with the plane
				}

				// try clipping the move to the plane
				PM_ClipVelocity( clipVelocity, planes[j], clipVelocity, OVERCLIP );
				PM_ClipVelocity( endClipVelocity, planes[j], endClipVelocity, OVERCLIP );

				// see if it goes back into the first clip plane
				if ( DotProduct( clipVelocity, planes[i] ) >= 0 ) {
					continue;
				}

				// slide the original velocity along the crease
				CrossProduct (planes[i], planes[j], dir);
				VectorNormalize( dir );
				d = DotProduct( dir, pm->ps->velocity );
				VectorScale( dir, d, clipVelocity );

				CrossProduct (planes[i], planes[j], dir);
				VectorNormalize( dir );
				d = DotProduct( dir, endVelocity );
				VectorScale( dir, d, endClipVelocity );

				// see if there is a third plane the the new move enters
				for ( k = 0 ; k < numplanes ; k++ ) {
					if ( k == i || k == j ) {
						continue;
					}
					if ( DotProduct( clipVelocity, planes[k] ) >= 0.1 ) {
						continue;		// move doesn't interact with the plane
					}

					// stop dead at a tripple plane interaction
					VectorClear( pm->ps->velocity );
					return qtrue;
				}
			}

			// if we have fixed all interactions, try another move
			VectorCopy( clipVelocity, pm->ps->velocity );
			VectorCopy( endClipVelocity, endVelocity );
			break;
		}
	}

	if ( gravity ) {
		VectorCopy( endVelocity, pm->ps->velocity );
	}

	// don't change velocity if in a timer (FIXME: is this correct?)
	if ( pm->ps->pm_time ) {
		VectorCopy( primal_velocity, pm->ps->velocity );
	}

	return ( bumpcount != 0 );
}

static float PM_GetUpStepVelocityCap(pmove_t *pm) {
	switch (pm->pmove_movement) {
	case MOVEMENT_CPM_CPMA:
	case MOVEMENT_CPM_DEFRAG:
	case MOVEMENT_RM:
		return 25.0f * pm->ps->gravity * pml.frametime;
	default:
		return 0.0f;
	}
}

/*
==================
PM_StepSlideMove

==================
*/
void PM_StepSlideMove( qboolean gravity ) {
	vec3_t		start_o, start_v;
	//vec3_t		down_o, down_v;
	trace_t		trace,edgeContact;
//	float		down_dist, up_dist;
//	vec3_t		delta, delta2;
	vec3_t		up, down;
	float		stepSize;
	float ovaStepHeight;
    qboolean edgeStep,officialEdgeReady, supportedBelow,detour=qfalse;
    float supportZ, edgeTime, edgeIncomingZ;
    vec3_t approach;

	/* Existing official profile step cap; not an activation distance. */
	ovaStepHeight=pm->ovaQlPhysics?OVA_QL_STEP_HEIGHT:STEPSIZE;
	VectorCopy (pm->ps->origin, start_o);
	VectorCopy (pm->ps->velocity, start_v);
    officialEdgeReady=PM_OpenVampArenaEdgeStepReady();

	if ( PM_SlideMove(gravity,&edgeContact,&edgeTime) == 0 ) {
        PM_OpenVampArenaEdgeSweep(start_o,start_v,gravity);
		return;		// we got exactly where we wanted to go first try	
	}

    /* Evaluate ascent at the real side contact. If there was no side
     * contact, the fallback step must still be ascending at its endpoint. */
    VectorCopy(start_v, approach);
    if (gravity) approach[2] -= pm->ps->gravity * edgeTime;
    edgeIncomingZ = start_v[2] <= 0.0f ? start_v[2] : approach[2];
    PM_ConsumeEdgeAfterFallingClip(edgeIncomingZ);
    /* An arena step is an obstructed upward detour onto a real top.
     * A small downward velocity before contact does not exclude it. */
    if (!pm->ovaArenaSteps) officialEdgeReady = officialEdgeReady && approach[2] > 0.0f;
    edgeStep=PM_OpenVampArenaEdgeAfterSlide(approach,&edgeContact);
    if(edgeStep)return; /* Custom legacy sensor already committed its action. */

	VectorCopy(start_o, down);
	down[2] -= ovaStepHeight;
	pm->trace (&trace, start_o, pm->mins, pm->maxs, down, pm->ps->clientNum, pm->tracemask);
	/* The 0.9.6 step guard compares the lip to the floor on the
     * approach side. Reuse the existing downward hull trace. */
    supportedBelow = !trace.startsolid && !trace.allsolid && trace.fraction < 1.0f &&
        trace.entityNum >= MAX_CLIENTS && trace.plane.normal[2] >= MIN_WALK_NORMAL;
    supportZ = trace.endpos[2];
	VectorSet(up, 0, 0, 1);
	// almost never step up when you still have up velocity
	if ( !pm->ovaQlPhysics && !officialEdgeReady && pm->ps->velocity[2] > PM_GetUpStepVelocityCap(pm) && (trace.fraction == 1.0 ||
										DotProduct(trace.plane.normal, up) < 0.7)) {
		return;
	}

	//VectorCopy (pm->ps->origin, down_o);
	//VectorCopy (pm->ps->velocity, down_v);

	VectorCopy (start_o, up);
	up[2] += ovaStepHeight;

	// test the player position if they were a stepheight higher
	pm->trace (&trace, start_o, pm->mins, pm->maxs, up, pm->ps->clientNum, pm->tracemask);
	if ( trace.allsolid ) {
		if ( pm->debugLevel ) {
			Com_Printf("%i:bend can't step\n", c_pmove);
		}
		return;		// can't step up
	}

	stepSize = trace.endpos[2] - start_o[2];
	// try slidemove from this position
	VectorCopy (trace.endpos, pm->ps->origin);
	VectorCopy (start_v, pm->ps->velocity);

	PM_SlideMove(gravity,NULL,NULL);

	// push down the final amount
	VectorCopy (pm->ps->origin, down);
	down[2] -= stepSize;
	pm->trace (&trace, pm->ps->origin, pm->mins, pm->maxs, down, pm->ps->clientNum, pm->tracemask);
	if ( !trace.allsolid ) {
		VectorCopy (trace.endpos, pm->ps->origin);
	}
	if ( trace.fraction < 1.0 ) {
		if (pm->ovaQlPhysics) {
            if (DotProduct(pm->ps->velocity,trace.plane.normal)<0.001f)
                PM_ClipVelocity(pm->ps->velocity,trace.plane.normal,pm->ps->velocity,OVERCLIP);
        } else if (pm->pmove_ratflags & RAT_SMOOTHSTAIRS) {
			/*
			Only clip double sided when...
			    Rampjump is enabled.
			    The player is alive.
			    Jump is pressed, but not held.
			    A ramp jump is about to occur.
			*/
			if ( (pm->pmove_ratflags & RAT_RAMPJUMP) &&
			    !(pm->ps->pm_flags & PMF_RESPAWNED) &&
			    !(pm->cmd.upmove < 10) &&
			    !(pm->ps->pm_flags & PMF_JUMP_HELD) &&
			    // I don't really need to check for this, but it should prevent interference with additive jump.
			     (pm->ps->stats[STAT_JUMPTIME] > 0)) {
				PM_ClipVelocity( pm->ps->velocity, trace.plane.normal, pm->ps->velocity, OVERCLIP );
			}
			else {
				PM_OneSidedClipVelocity( pm->ps->velocity, trace.plane.normal, pm->ps->velocity, OVERCLIP );
			}
		} else {
			PM_ClipVelocity( pm->ps->velocity, trace.plane.normal, pm->ps->velocity, OVERCLIP );
		}
	}

    if(pm->ovaQlPhysics && (pm->pmove_ratflags&RAT_EDGEASSIST) &&
       !pml.walking && (pm->ovaArenaSteps || start_v[2]>0.0f) && pm->ps->origin[2]>start_o[2]){
        trace_t direct;
        /* QL also damps a real upward detour whose final footprint narrowly
         * misses support. Test the obstructed straight path, not the final
         * support trace; a successful Edge impulse still requires support. */
        pm->trace(&direct,start_o,pm->mins,pm->maxs,pm->ps->origin,
            pm->ps->clientNum,pm->tracemask);
        if(!direct.allsolid && !direct.startsolid && direct.fraction<1.0f){
            detour=qtrue;
            if (!pm->ovaArenaSteps || (!pml.groundPlane && start_v[2]>0.0f)) {
                pm->ps->velocity[0]*=0.97f;
                pm->ps->velocity[1]*=0.97f;
            }
        }
    }
    PM_ConsumeEdgeAfterFallingClip(edgeIncomingZ);
    if(officialEdgeReady && detour && edgeContact.fraction < 1.0f &&
       !(supportedBelow && trace.endpos[2]-supportZ <= ovaStepHeight + 0.125f) &&
       !trace.allsolid && !trace.startsolid && trace.fraction<1.0f &&
       trace.entityNum>=MAX_CLIENTS && trace.plane.normal[2]>=MIN_WALK_NORMAL) {
        /* At speed a wall can deflect the hull sideways onto a different
         * floor. Require a real top under the intended, unclipped step too. */
        trace_t top;
        VectorMA(start_o,pml.frametime,start_v,up);
        VectorCopy(up,down);
        up[2]+=ovaStepHeight;
        down[2]-=ovaStepHeight;
        pm->trace(&top,up,pm->mins,pm->maxs,down,pm->ps->clientNum,pm->tracemask);
        if(!top.startsolid && !top.allsolid && top.fraction<1.0f &&
           top.entityNum>=MAX_CLIENTS && top.plane.normal[2]>=MIN_WALK_NORMAL &&
           top.endpos[2]>start_o[2] && top.endpos[2]<=start_o[2]+ovaStepHeight+0.125f)
            edgeStep=PM_OpenVampArenaEdgeStepComplete(start_v[2]);
    }

#if 0
	// if the down trace can trace back to the original position directly, don't step
	pm->trace( &trace, pm->ps->origin, pm->mins, pm->maxs, start_o, pm->ps->clientNum, pm->tracemask);
	if ( trace.fraction == 1.0 ) {
		// use the original move
		VectorCopy (down_o, pm->ps->origin);
		VectorCopy (down_v, pm->ps->velocity);
		if ( pm->debugLevel ) {
			Com_Printf("%i:bend\n", c_pmove);
		}
	} else 
#endif
	{
		// use the step move
		float	delta;

		delta = pm->ps->origin[2] - start_o[2];
		if ( !edgeStep && delta > 2 ) {
			if ( delta < 7 ) {
				PM_AddEvent( EV_STEP_4 );
			} else if ( delta < 11 ) {
				PM_AddEvent( EV_STEP_8 );
			} else if ( delta < 15 ) {
				PM_AddEvent( EV_STEP_12 );
			} else {
				PM_AddEvent( EV_STEP_16 );
			}
		}
		if ( pm->debugLevel ) {
			Com_Printf("%i:stepped\n", c_pmove);
		}
	}
}

