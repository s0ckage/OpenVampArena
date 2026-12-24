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

// cg_localents.c -- every frame, generate renderer commands for locally
// processed entities, like smoke puffs, gibs, shells, etc.

#include "cg_local.h"

//#define	MAX_LOCAL_ENTITIES	512 
// increase to accomodate plasma trails / dense rocket trails (XXX: might cause problems, reduce again)
// Predicted Missiles also need to be rendered, make sure they together don't exceed 512
#define	MAX_LOCAL_ENTITIES	(2048 - MAX_PREDICTED_MISSILES)
localEntity_t	cg_localEntities[MAX_LOCAL_ENTITIES];
localEntity_t	cg_activeLocalEntities;		// double linked list
localEntity_t	*cg_freeLocalEntities;		// single linked list

void CG_FreeLocalEntity(localEntity_t *le);
#include "../qcommon/qfiles.h"
static void OVA_ResetCeilingBleed(void);
static void OVA_InitCorpses(void);
static void OVA_ResetGoreContacts(void);
static void OVA_ResetGauntletGore(void);
static void OVA_FreeCorpseSlot(localEntity_t *le);
static void OVA_DrawCorpse(localEntity_t *le);
static qboolean OVA_CorpseCapturedThisScene(localEntity_t *le);
static void OVA_DebugGibSplit(qboolean small);
static void OVA_ApplyGibStyle(localEntity_t *le) {
    if((le->leFlags&(LEF_OVA_GIB|LEF_OVA_CORPSE))!=LEF_OVA_GIB)return;
    if(cg_gibStyle.integer==1 && cgs.media.ovaGibTwoToneShader) {
        if (le->refEntity.customShader==cgs.media.ovaGibTwoToneShader) return;
        le->refEntity.customShader=cgs.media.ovaGibTwoToneShader;
        le->refEntity.shaderRGBA[0]=76;le->refEntity.shaderRGBA[1]=13;le->refEntity.shaderRGBA[2]=12;
    } else if (le->refEntity.customShader==cgs.media.ovaGibTwoToneShader && le->refEntity.customShader) {
        le->refEntity.shaderRGBA[0]=le->refEntity.shaderRGBA[1]=le->refEntity.shaderRGBA[2]=255;
        le->refEntity.customShader=0;
    }
}
float OVA_VisibleFloorReach(const vec3_t origin,const vec3_t normal);
#include "ova_runtime119_physical.inc"
#include "ova_rx09210_ceiling_bleed.inc"

float OVA_GoreRelativeMass(float radius);
static void OVA_GoreHull(localEntity_t *le,vec3_t mins,vec3_t maxs);
static void OVA_GoreTrace(localEntity_t *le,trace_t *trace,const vec3_t start,const vec3_t end);
static void OVA_GoreContactPoint(localEntity_t *le,const trace_t *trace,vec3_t point);
static qboolean OVA_GoreWorldContact(localEntity_t *le,const trace_t *trace);
static void OVA_GoreReleaseSound(localEntity_t *le);
#include "ova_gib_support.inc"
#include "ova_runtime119_gore_physics.inc"
#include "ova_runtime119_gib_damage.inc"
static int cg_localentityId = 0;
#include "ova_runtime119_dynamic_blood.inc"

/*
===================
CG_InitLocalEntities

This is called at startup and for tournement restarts
===================
*/
void	CG_InitLocalEntities( void ) {
	int		i;

    CG_ClearGibPoses();
	memset( cg_localEntities, 0, sizeof( cg_localEntities ) );
	cg_activeLocalEntities.next = &cg_activeLocalEntities;
	cg_activeLocalEntities.prev = &cg_activeLocalEntities;
	cg_freeLocalEntities = cg_localEntities;
	for ( i = 0 ; i < MAX_LOCAL_ENTITIES - 1 ; i++ ) {
		cg_localEntities[i].next = &cg_localEntities[i+1];
	}

	cg_localentityId = 0;
    ovaBloodCount=ovaBloodPeak=ovaBloodAdmissions=ovaBloodWindow=0;
    OVA_ResetCeilingBleed();
    CG_ResetRailFeedback();
    OVA_InitPhysical();
    OVA_ResetGibDamage();
}


/*
==================
CG_FreeLocalEntity
==================
*/
void CG_FreeLocalEntity( localEntity_t *le ) {
    if(le->ovaScope){OVA_FreePhysical(le);return;}
	if ( !le->prev ) {
		CG_Error( "CG_FreeLocalEntity: not active" );
	}

    if(le->leFlags&LEF_OVA_BLOOD_PARTICLE)ovaBloodCount--;
	le->id = 0;

	// remove from the doubly linked active list
	le->prev->next = le->next;
	le->next->prev = le->prev;

	// the free list is only singly linked
	le->next = cg_freeLocalEntities;
	cg_freeLocalEntities = le;
}

/*
===================
CG_AllocLocalEntity

Will allways succeed, even if it requires freeing an old active entity
===================
*/
localEntity_t	*CG_AllocLocalEntity( void ) {
	localEntity_t	*le;

	if ( !cg_freeLocalEntities ) {
		// no free entities, so free the one at the end of the chain
		// remove the oldest active entity
		CG_FreeLocalEntity( cg_activeLocalEntities.prev );
	}

	le = cg_freeLocalEntities;
	cg_freeLocalEntities = cg_freeLocalEntities->next;

	memset( le, 0, sizeof( *le ) );

	// link into the active list
	le->next = cg_activeLocalEntities.next;
	le->prev = &cg_activeLocalEntities;
	cg_activeLocalEntities.next->prev = le;
	cg_activeLocalEntities.next = le;

	if (++cg_localentityId == 0) {
		le->id = ++cg_localentityId;
	} else {
		le->id = cg_localentityId;
	}
	return le;
}

void CG_FreeLocalEntityById(int id) {
	localEntity_t *le, *next;

	if (id == 0) {
		// only free entities have id == 0
		return;
	}

	le = cg_activeLocalEntities.next;
	for ( ; le != &cg_activeLocalEntities ; le = next ) {
		next = le->next;

		if (le->id == id) {
			CG_FreeLocalEntity(le);
			return;
		}
	}
}


/*
====================================================================================

FRAGMENT PROCESSING

A fragment localentity interacts with the environment in some way (hitting walls),
or generates more localentities along a trail.

====================================================================================
*/

/*
================
CG_BloodTrail

Leave expanding blood puffs behind gibs
================
*/
#include "ova_runtime119_live_blood.inc"
void CG_BloodTrail(localEntity_t *le) { /* Swept segment emission owns Gore trails. */ }


// LEILEI
void CG_SmallBloodTrail( localEntity_t *le ) {
	int		t;
	int		t2;
	int		step;
	vec3_t	newOrigin;
	localEntity_t	*blood;

    /* Blood spray is already transient: no secondary trail cloud. */
    if(le->leFlags&LEF_OVA_BLOOD_PARTICLE)return;
	step = 61;
	t = step * ( (cg.time - cg.frametime + step ) / step );
	t2 = step * ( cg.time / step );

	for ( ; t <= t2; t += step ) {
		BG_EvaluateTrajectory( &le->pos, t, newOrigin );

		blood = CG_SmokePuff( newOrigin, vec3_origin, 
					  3,		// radius
					  1, 1, 1, 1,	// color
					  770,		// trailTime
					  t,		// startTime
					  0,		// fadeInTime
					  0,		// flags
					  cgs.media.lbldShader1 );
		// use the optimized version
		blood->leType = LE_FALL_SCALE_FADE;
		// drop a total of 40 units over its lifetime
		blood->pos.trDelta[2] = 120;
	}
}



/*
================
CG_FragmentBounceMark
================
*/
void CG_FragmentBounceMark( localEntity_t *le, trace_t *trace ) {
	    int radius;
    if(!cg_gore.integer || (trace->surfaceFlags&(SURF_SKY|SURF_NOMARKS|SURF_NODRAW))){le->leMarkType=LEMT_NONE;return;}
    if (le->leMarkType == LEMT_BLOOD) OVA_RegisterCeilingBleed(trace->endpos,trace->plane.normal);
    if(le->leMarkType==LEMT_BLOOD && !cg_bloodDecals.integer){le->leMarkType=LEMT_NONE;return;}

	if ( le->leMarkType == LEMT_BLOOD ) {

		radius = 16 + (rand()&31);
		CG_ImpactMark( cgs.media.bloodMarkShader, trace->endpos, trace->plane.normal, random()*360,
			1,1,1,1, qtrue, radius, qfalse );
	} else if ( le->leMarkType == LEMT_BURN ) {

		radius = 8 + (rand()&15);
		CG_ImpactMark( cgs.media.burnMarkShader, trace->endpos, trace->plane.normal, random()*360,
			1,1,1,1, qtrue, radius, qfalse );
	}


	// don't allow a fragment to make multiple marks, or they
	// pile up while settling
	/* Blood marks follow up to four substantial collisions; settling stops marking. */
	if ( le->leMarkType == LEMT_BLOOD && ++le->radius2 < 4 &&
		VectorLength( le->pos.trDelta ) > 100.0f ) return;
	le->leMarkType = LEMT_NONE;
}

/*
================
CG_FragmentBounceSound
================
*/
void CG_FragmentBounceSound( localEntity_t *le, trace_t *trace ) {
    if(le->leBounceSoundType==LEBS_OVA_ROCKET_DEBRIS) {
        if(!trace->startsolid && !trace->allsolid && trace->fraction>0 && trace->fraction<1 &&
           trace->entityNum==ENTITYNUM_WORLD && !(trace->surfaceFlags&(SURF_SKY|SURF_NODRAW|SURF_NOIMPACT)))
            CG_OVARocketTail(trace->endpos,trace->plane.normal,
                trace->surfaceFlags&SURF_METALSTEPS?IMPACTSOUND_METAL:IMPACTSOUND_DEFAULT);
        le->leBounceSoundType=LEBS_NONE;return;
    }
    if(le->leBounceSoundType==LEBS_BLOOD && (!cg_gore.integer || !cg_goreSounds.integer))return;
	if ( le->leBounceSoundType == LEBS_BLOOD ) {
		// half the gibs will make splat sounds
		if ( rand() & 1 ) {
			int r = rand()&3;
			sfxHandle_t	s;

			if ( r == 0 ) {
				s = cgs.media.gibBounce1Sound;
			} else if ( r == 1 ) {
				s = cgs.media.gibBounce2Sound;
			} else {
				s = cgs.media.gibBounce3Sound;
			}
			trap_S_StartSound( trace->endpos, ENTITYNUM_WORLD, CHAN_AUTO, s );
		}
	} else if ( le->leBounceSoundType == LEBS_BRASS ) {
		if ( cg_leiBrassNoise.integer ) {
		// half the casings will make  casing sounds
		if ( rand() & 1 ) {
			int r = rand()&3;
			sfxHandle_t	s;

			if ( r == 0 ) {
				s = cgs.media.lbul1Sound;
			} else if ( r == 1 ) {
				s = cgs.media.lbul2Sound;
			} else {
				s = cgs.media.lbul3Sound;
			}
			trap_S_StartSound( trace->endpos, ENTITYNUM_WORLD, CHAN_AUTO, s );
			}
		}

	} else if ( le->leBounceSoundType == LEBS_SHELL ) {
		
		if ( cg_leiBrassNoise.integer ) {
			
		// half the casings will make  casing sounds
		if ( rand() & 1 ) {
			int r = rand()&3;
			sfxHandle_t	s;

			if ( r == 0 ) {
				s = cgs.media.lshl1Sound;
			} else if ( r == 1 ) {
				s = cgs.media.lshl2Sound;
			} else {
				s = cgs.media.lshl3Sound;
			}
			trap_S_StartSound( trace->endpos, ENTITYNUM_WORLD, CHAN_AUTO, s );
		}
		}

	}

	// don't allow a fragment to make multiple bounce sounds,
	// or it gets too noisy as they settle
	le->leBounceSoundType = LEBS_NONE;
}


// LEILEI 
void CG_GoreMark( localEntity_t *le, trace_t *trace ) {
	    int radius;
    if(!cg_gore.integer || (trace->surfaceFlags&(SURF_SKY|SURF_NOMARKS|SURF_NODRAW))){le->leMarkType=LEMT_NONE;return;}
    if(!cg_bloodDecals.integer){le->leMarkType=LEMT_NONE;return;}

	if ( le->leMarkType == LEMT_BURN ) {

        radius=(le->leFlags&LEF_OVA_BLOOD_PARTICLE)?
            (int)Com_Clamp(2,8,1.0f+le->radius*.47f+random()*1.35f):6+(rand()&16);
        if(cg_modernBlood.integer && (le->leFlags & LEF_OVA_DRIP)) {
            vec3_t velocity;
            BG_EvaluateTrajectoryDelta(&le->pos,cg.time,velocity);
            radius=(int)Com_Clamp(2,8,radius*(.76f+.0011f*MAX(0.f,-DotProduct(velocity,trace->plane.normal))));
        }
        CG_ImpactMark( (le->leFlags & LEF_OVA_DRIP) ? cgs.media.bloodMarkShader : cgs.media.lbldShader2,
            trace->endpos, trace->plane.normal, random()*360,
            1,1,1,1, qtrue, radius, qfalse );
        /* A ceiling emitter must be registered after its clipped parent.
         * Only the first drop per site opens a growing pool on the floor. */
        if(le->leFlags&LEF_OVA_DRIP) {
            if(!le->ovaPoolSpawned && trace->plane.normal[2]>=.85f)
                OVA_BloodPool(trace->endpos,trace->plane.normal,MIN(7.0f,1.7f*le->radius));
        } else if(trace->plane.normal[2]<-.65f && radius>=4)
            OVA_RegisterCeilingBleedSized(trace->endpos,trace->plane.normal,radius);
	
	}

	le->leMarkType = LEMT_NONE;
}


/*
================
CG_SplatSound LEILEI
================
*/
void CG_SplatSound(localEntity_t *le,trace_t *trace) {
    if(le->leBounceSoundType!=LEBS_BLOOD)return;
    if((le->leFlags&LEF_OVA_DRIP) ||
       ((le->leFlags&LEF_OVA_BLOOD_PARTICLE) && le->refEntity.customShader==cgs.media.ovaBloodDropShader)) {
        vec3_t velocity;
        if(trace->fraction>=1 || trace->startsolid || trace->allsolid ||
           trace->entityNum!=ENTITYNUM_WORLD || trace->plane.normal[2]<.65f ||
           (trace->surfaceFlags&SURF_SKY))return;
        BG_EvaluateTrajectoryDelta(&le->pos,cg.time,velocity);
        if(-DotProduct(velocity,trace->plane.normal)>=60.0f)OVA_GoreDripSound(trace->endpos);
        le->leBounceSoundType=LEBS_NONE;
        return;
    }
    if(!cg_leiGoreNoise.integer)return;
    if(le->leFlags&LEF_OVA_BLOOD_PARTICLE) {
        static int lastAirSplat;
        vec3_t distance,velocity;
        /* One nearby large-spray floor contact at most per 300 ms. */
        if(le->refEntity.radius<8.0f || trace->plane.normal[2]<0.5f ||
           trace->fraction>=1 || trace->startsolid || trace->allsolid ||
           trace->entityNum!=ENTITYNUM_WORLD ||
           (trace->surfaceFlags&(SURF_SKY|SURF_NOMARKS|SURF_NODRAW)))return;
        BG_EvaluateTrajectoryDelta(&le->pos,cg.time,velocity);
        if(-DotProduct(velocity,trace->plane.normal)<60.0f)return;
        VectorSubtract(trace->endpos,cg.refdef.vieworg,distance);
        if(VectorLengthSquared(distance)>768.0f*768.0f)return;
        if(cg.time>=lastAirSplat && lastAirSplat && cg.time-lastAirSplat<300)return;
        lastAirSplat=cg.time;
    }
    OVA_GoreSound(trace->endpos,OVA_GORE_LIGHT);
}



/*
================
CG_ReflectVelocity
================
*/
void CG_ReflectVelocity( localEntity_t *le, trace_t *trace ) {
	vec3_t	velocity;
	float	dot;
	int		hitTime;

	// reflect the velocity on the trace plane
	hitTime = cg.time - cg.frametime + cg.frametime * trace->fraction;
	BG_EvaluateTrajectoryDelta( &le->pos, hitTime, velocity );
	dot = DotProduct( velocity, trace->plane.normal );
	VectorMA( velocity, -2*dot, trace->plane.normal, le->pos.trDelta );

	VectorScale( le->pos.trDelta, le->bounceFactor, le->pos.trDelta );
    if(cg_modernWeaponEffects.integer && (le->leFlags & LEF_OVA_BRASS)) {
        vec3_t now;
        BG_EvaluateTrajectory(&le->angles,cg.time,now);
        VectorCopy(now,le->angles.trBase);
        le->angles.trTime=cg.time;
        VectorScale(le->angles.trDelta,.44f,le->angles.trDelta);
        le->angles.trDelta[2]*=1.36f;
    }

	VectorCopy( trace->endpos, le->pos.trBase );
	le->pos.trTime = cg.time;


	// check for stop, making sure that even on low FPS systems it doesn't bobble
	if ( trace->allsolid || 
		( trace->plane.normal[2] > 0 && 
		( le->pos.trDelta[2] < 40 || le->pos.trDelta[2] < -cg.frametime * le->pos.trDelta[2] ) ) ) {
		le->pos.trType = TR_STATIONARY;
        if((le->leFlags & LEF_OVA_BRASS) && trace->plane.normal[2]>0.5f) {
            vec3_t axis, tangent;
            float projection;
            /* Cylinder long axis lies in the actual support plane. */
            VectorCopy(le->refEntity.axis[0],axis);
            projection=DotProduct(axis,trace->plane.normal);
            VectorMA(axis,-projection,trace->plane.normal,tangent);
            if(VectorNormalize(tangent)<0.01f) PerpendicularVector(tangent,trace->plane.normal);
            VectorCopy(tangent,le->refEntity.axis[0]);
            VectorCopy(trace->plane.normal,le->refEntity.axis[2]);
            CrossProduct(le->refEntity.axis[2],le->refEntity.axis[0],le->refEntity.axis[1]);
            VectorMA(trace->endpos,0.8f,trace->plane.normal,le->refEntity.origin);
            VectorCopy(le->refEntity.origin,le->pos.trBase);
            le->leFlags &= ~LEF_TUMBLE;
        }
	} else {

	}
}

/*
================
CG_AddFragment
================
*/
#include "ova_runtime119_gore_contacts.inc"
#include "ova_runtime119_dynamic_flight.inc"

void CG_AddFragment( localEntity_t *le ) {
	vec3_t	newOrigin;
	trace_t	trace;
    OVA_ApplyGibStyle(le);
    if((le->leFlags&LEF_OVA_CORPSE) && OVA_CorpseCapturedThisScene(le)) return;
    if(OVA_DrawWarmupSinking(le))return;
    if(OVA_GoreTick(le)){if(le->id)OVA_DrawSupportedFragment(le);return;}
    if(OVA_GoreFlight(le)) {
        if(le->id) {
            if(le->gibPoseToken && le->ovaGoreState==GIB_FLYING && cg.time-le->startTime<96)
                CG_DrawGibPose(le->gibPoseToken,&le->refEntity);
            else trap_R_AddRefEntityToScene(&le->refEntity);
            CG_BloodTrail(le);
        }
        return;
    }
    if (le->leFlags & LEF_OVA_SPARK)
        le->refEntity.shaderRGBA[3]=255*(le->endTime-cg.time)/(le->endTime-le->startTime);
    if(le->pos.trType==TR_STATIONARY && (le->leFlags & LEF_OVA_BRASS) && OVA_SleepCasing(le)) return;
    if(le->pos.trType==TR_STATIONARY && le->ovaScope==OVA_SCOPE_ROUND) {
        if((le->leFlags&LEF_OVA_GIB) && OVA_SleepGib(le))return;
        if(le->leFlags&LEF_OVA_CORPSE) OVA_DrawCorpse(le); else OVA_DrawSupportedFragment(le);return;
    }
    if(le->pos.trType==TR_STATIONARY && (le->leFlags & (LEF_OVA_SPARK|LEF_OVA_CORPSE|LEF_OVA_GIB))) {
        if(le->leFlags&LEF_OVA_CORPSE) OVA_DrawCorpse(le); else OVA_DrawSupportedFragment(le); return;
    }

	if ( le->pos.trType == TR_STATIONARY ) {
		// sink into the ground if near the removal time
		int		t;
		float	oldZ;
		
		t = le->endTime - cg.time;
		if ( t < SINK_TIME ) {
			// we must use an explicit lighting origin, otherwise the
			// lighting would be lost as soon as the origin went
			// into the ground
			VectorCopy( le->refEntity.origin, le->refEntity.lightingOrigin );
			le->refEntity.renderfx |= RF_LIGHTING_ORIGIN;
			oldZ = le->refEntity.origin[2];
			le->refEntity.origin[2] -= 16 * ( 1.0 - (float)t / SINK_TIME );
			if(le->leFlags&LEF_OVA_CORPSE) OVA_DrawCorpse(le); else trap_R_AddRefEntityToScene(&le->refEntity);
			le->refEntity.origin[2] = oldZ;
		} else {
			if(le->leFlags&LEF_OVA_CORPSE) OVA_DrawCorpse(le); else trap_R_AddRefEntityToScene(&le->refEntity);
		}

		return;
	}

	// calculate new position
	BG_EvaluateTrajectory( &le->pos, cg.time, newOrigin );

	// trace a line from previous position to new position
    if(OVA_GorePart(le) || (le->leFlags&LEF_OVA_CORPSE))OVA_GoreTrace(le,&trace,le->refEntity.origin,newOrigin);
    else CG_Trace(&trace,le->refEntity.origin,NULL,NULL,newOrigin,-1,CONTENTS_SOLID);
	if ( trace.fraction == 1.0 ) {
		// still in free fall
		VectorCopy( newOrigin, le->refEntity.origin );

		if ( le->leFlags & LEF_TUMBLE ) {
			vec3_t angles;

			BG_EvaluateTrajectory( &le->angles, cg.time, angles );
			AnglesToAxis( angles, le->refEntity.axis );
            if(cg_modernWeaponEffects.integer && (le->leFlags & LEF_OVA_BRASS) &&
               cg.time-le->startTime<270 && cgs.media.ovaImpactSparkShader) {
                vec3_t view;
                float glint;
                VectorSubtract(cg.refdef.vieworg,newOrigin,view);
                if(VectorNormalize(view)<240.f) {
                    glint=1.f-7.f*fabs(DotProduct(view,le->refEntity.axis[0]));
                    if(glint>0.f) {
                        refEntity_t flash;
                        memset(&flash,0,sizeof(flash));
                        flash.reType=RT_SPRITE;
                        VectorMA(newOrigin,.65f,view,flash.origin);
                        flash.radius=.82f;
                        flash.customShader=cgs.media.ovaImpactSparkShader;
                        flash.shaderRGBA[0]=185; flash.shaderRGBA[1]=148; flash.shaderRGBA[2]=80;
                        flash.shaderRGBA[3]=(byte)(glint*125.f);
                        trap_R_AddRefEntityToScene(&flash);
                    }
                }
            }
		}

		if(le->leFlags&LEF_OVA_CORPSE) OVA_DrawCorpse(le); else trap_R_AddRefEntityToScene(&le->refEntity);

		// add a blood trail
		if ( le->leBounceSoundType == LEBS_BLOOD ) {
			CG_BloodTrail( le );
		}

		return;
	}

	// if it is in a nodrop zone, remove it
	// this keeps gibs from waiting at the bottom of pits of death
	// and floating levels
	if ( CG_PointContents( trace.endpos, 0 ) & CONTENTS_NODROP ) {
		CG_FreeLocalEntity( le );
		return;
	}

    if(!OVA_GoreWorldContact(le,&trace)) {
        CG_FragmentBounceMark(le,&trace);
        CG_FragmentBounceSound(le,&trace);
    }

	// reflect the velocity on the trace plane
	if(!OVA_GoreReflect(le,&trace)) {
        CG_ReflectVelocity(le,&trace);
        if(le->leFlags&LEF_OVA_GIB)VectorCopy(trace.endpos,le->refEntity.origin);
    }

	if(le->leFlags&LEF_OVA_CORPSE) OVA_DrawCorpse(le); else trap_R_AddRefEntityToScene(&le->refEntity);
}

// LEILEI

void CG_JustSplat( localEntity_t *le, trace_t *trace ) {
	vec3_t	velocity;
	float	dot;
	int		hitTime;

	// reflect the velocity on the trace plane
	hitTime = cg.time - cg.frametime + cg.frametime * trace->fraction;
	BG_EvaluateTrajectoryDelta( &le->pos, hitTime, velocity );
	dot = DotProduct( velocity, trace->plane.normal );
	VectorMA( velocity, -2*dot, trace->plane.normal, le->pos.trDelta );

	VectorScale( le->pos.trDelta, le->bounceFactor, le->pos.trDelta );
    if(cg_modernWeaponEffects.integer && (le->leFlags & LEF_OVA_BRASS)) {
        vec3_t now;
        BG_EvaluateTrajectory(&le->angles,cg.time,now);
        VectorCopy(now,le->angles.trBase);
        le->angles.trTime=cg.time;
        VectorScale(le->angles.trDelta,.44f,le->angles.trDelta);
        le->angles.trDelta[2]*=1.36f;
    }

	VectorCopy( trace->endpos, le->pos.trBase );
	le->pos.trTime = cg.time;


	// check for stop, making sure that even on low FPS systems it doesn't bobble
	if ( trace->allsolid || 
		( trace->plane.normal[2] > 0 && 
		( le->pos.trDelta[2] < 40 || le->pos.trDelta[2] < -cg.frametime * le->pos.trDelta[2] ) ) ) {
		le->pos.trType = TR_STATIONARY;
	} else {

	}
}

// Close drops use a short, velocity-aligned double cone. Submit one
// triangle batch per droplet. Far spray keeps its low-cost projected shape.
static qboolean CG_WetDrop(const refEntity_t *ent,const vec3_t velocity) {
    static int frame,submitted;
    static const float ring[6][2]={{1,0},{.5f,.866f},{-.5f,.866f},{-1,0},{-.5f,-.866f},{.5f,-.866f}};
    polyVert_t v[8],tri[12][3];
    vec3_t axis,side,up,view,ambient,direct,sun,halfway,n;
    float length,radius,brightness,glint;
    int i,j;
    if(frame!=cg.clientFrame){frame=cg.clientFrame;submitted=0;}
    if(submitted>=16 || ent->radius<.74f)return qfalse;
    VectorSubtract(cg.refdef.vieworg,ent->origin,view);
    if(VectorLengthSquared(view)>MIN(240.f*240.f,12000.f*ent->radius*ent->radius))return qfalse;
    if(VectorNormalize(view)<3.f || DotProduct(view,cg.refdef.viewaxis[0])>-.18f)return qfalse;
    VectorCopy(velocity,axis);
    length=VectorNormalize(axis);
    if(length<.1f)VectorSet(axis,0,0,-1);
    PerpendicularVector(side,axis);
    CrossProduct(axis,side,up);
    radius=ent->radius*.52f;
    length=radius*(1.18f+Com_Clamp(0,1.18f,length*.003f));
    VectorSet(sun,.21f,.36f,.91f);
    VectorSet(ambient,64,64,64);VectorSet(direct,96,96,96);
    trap_R_LightForPoint((float *)ent->origin,ambient,direct,sun);
    VectorAdd(sun,view,halfway);VectorNormalize(halfway);
    for(i=0;i<8;i++) {
        if(i<6) {
            VectorScale(side,ring[i][0],n);
            VectorMA(n,ring[i][1],up,n);
            VectorMA(ent->origin,radius,n,v[i].xyz);
        } else {
            VectorScale(axis,i==6?1.f:-1.f,n);
            VectorMA(ent->origin,i==6?length*.79f:length,n,v[i].xyz);
        }
        brightness=Com_Clamp(.32f,1.32f,.22f+(ambient[0]+MAX(0.f,DotProduct(n,sun))*direct[0])*.005f);
        glint=Com_Clamp(0,1,DotProduct(n,halfway));
        glint*=glint;glint*=glint;glint*=glint;
        glint*=MIN(82.f,direct[0]*.55f);
        for(j=0;j<3;j++)v[i].modulate[j]=(byte)Com_Clamp(0,255,ent->shaderRGBA[j]*brightness+glint);
        v[i].modulate[3]=ent->shaderRGBA[3];v[i].st[0]=v[i].st[1]=.5f;
    }
    for(i=0;i<6;i++) {
        tri[i][0]=v[6];tri[i][1]=v[i];tri[i][2]=v[(i+1)%6];
        tri[i+6][0]=v[7];tri[i+6][1]=v[(i+1)%6];tri[i+6][2]=v[i];
    }
    trap_R_AddPolysToScene(ent->customShader,3,tri[0],12);
    submitted++;
    return qtrue;
}

static void CG_DrawAirBloodDrop(const localEntity_t *drop) {
    static const float corners[4][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}};
    const refEntity_t *ent = &drop->refEntity;
    const float *forward = cg.refdef.viewaxis[0];
    polyVert_t verts[4];
    vec3_t velocity, length, width;
    float speed, stretch;
    int i;

    if (!ent->shaderRGBA[3]) return;
    BG_EvaluateTrajectoryDelta(&drop->pos, cg.time, velocity);
    if(cg_modernBlood.integer && CG_WetDrop(ent,velocity))return;
    VectorMA(velocity, -DotProduct(velocity, forward), forward, length);
    speed = VectorNormalize(length);
    if (speed < 20.0f) {
        trap_R_AddRefEntityToScene(ent);
        return;
    }

    /* Stretch along the projected trajectory using the existing sprite budget. */
    CrossProduct(forward, length, width);
    stretch = Com_Clamp(0, 1, (speed - 20.0f) / 180.0f);
    VectorScale(length, ent->radius * (1.0f + .52f * stretch), length);
    VectorScale(width, ent->radius * (1.0f - .22f * stretch), width);
    for (i = 0; i < 4; ++i) {
        VectorMA(ent->origin, corners[i][0], width, verts[i].xyz);
        VectorMA(verts[i].xyz, corners[i][1], length, verts[i].xyz);
        verts[i].st[0] = (i < 2) == (((int)ent->rotation & 1) != 0) ? 0 : 1;
        verts[i].st[1] = i == 0 || i == 3 ? 0 : 1;
        memcpy(verts[i].modulate, ent->shaderRGBA, sizeof(verts[i].modulate));
    }
    trap_R_AddPolyToScene(ent->customShader, 4, verts);
}

void CG_AddGore( localEntity_t *le ) {
	vec3_t	newOrigin,waterVelocity;
	trace_t	trace;
    float waterRadius;
    int waterContents;

    /* CG_SmokePuff stores requested opacity in color[3], but LE_GORE bypasses
     * the normal puff fade. Apply it explicitly to these existing sprites. */
    if((le->leFlags&LEF_OVA_BLOOD_PARTICLE) && le->refEntity.reType==RT_SPRITE) {
        float fade=MIN(1.0f,MAX(0.0f,(le->endTime-cg.time)/200.0f));
        if (!(le->leFlags & LEF_OVA_DRIP) && le->refEntity.customShader == cgs.media.ovaBloodDropShader) {
            /* End the visible spray early without shortening its collision path. */
            const int visibleUntil = le->fadeInTime;
            fade = Com_Clamp(0, 1, (visibleUntil - cg.time) / 140.0f);
            fade *= fade;
        }
        le->refEntity.shaderRGBA[3] = (byte)(255.0f * Com_Clamp(0, 1, le->color[3]) * fade);
        if (le->refEntity.customShader == cgs.media.bloodExplosionShader)
            le->refEntity.radius = le->radius * (1.0f + .22f *
                Com_Clamp(0,1,(cg.time-le->startTime)*le->lifeRate));
    }
	if ( le->pos.trType == TR_STATIONARY ) {
		// sink into the ground if near the removal time
		//int		t;
		//float	oldZ;
		
		CG_FreeLocalEntity( le ); // kill it

		return;
	}

	// calculate new position
	BG_EvaluateTrajectory( &le->pos, cg.time, newOrigin );
    if(le->leFlags&LEF_OVA_BLOOD_PARTICLE) {
        waterContents=CG_PointContents(le->refEntity.origin,-1);
        if((waterContents&CONTENTS_WATER) || (CG_PointContents(newOrigin,-1)&CONTENTS_WATER)) {
            if(waterContents&CONTENTS_WATER)VectorCopy(le->refEntity.origin,newOrigin);
            BG_EvaluateTrajectoryDelta(&le->pos,cg.time,waterVelocity);
            waterRadius=le->refEntity.radius;
            /* Free before admission, even when the shared pool was full.
             * Test both endpoints so a fast drop converts on its entry frame. */
            CG_FreeLocalEntity(le);
            OVA_WaterBloodCloud(newOrigin,waterVelocity,waterRadius);
            return;
        }
    }

	// trace a line from previous position to new position
	CG_Trace( &trace, le->refEntity.origin, NULL, NULL, newOrigin, -1, CONTENTS_SOLID );
	if ( trace.fraction == 1.0 ) {
		// still in free fall
		VectorCopy( newOrigin, le->refEntity.origin );

		if ( le->leFlags & LEF_TUMBLE ) {
			vec3_t angles;

			BG_EvaluateTrajectory( &le->angles, cg.time, angles );
			AnglesToAxis( angles, le->refEntity.axis );
		}

        if ((le->leFlags & LEF_OVA_BLOOD_PARTICLE) &&
            le->refEntity.customShader == cgs.media.ovaBloodDropShader)
            CG_DrawAirBloodDrop(le);
        else if(le->gibPoseToken)CG_DrawGibPose(le->gibPoseToken,&le->refEntity);
        else
            trap_R_AddRefEntityToScene(&le->refEntity);
        CG_SmallBloodTrail(le);
	
		return;
	}

	// if it is in a nodrop zone, remove it
	// this keeps gibs from waiting at the bottom of pits of death
	// and floating levels
	if ( trap_CM_PointContents( trace.endpos, 0 ) & CONTENTS_NODROP ) {
		CG_FreeLocalEntity( le );
		return;
	}

	// leave a mark
    if(!trace.startsolid && !trace.allsolid && trace.entityNum==ENTITYNUM_WORLD)
        CG_GoreMark(le,&trace);
    if(le->leFlags&LEF_OVA_BLOOD_PARTICLE){
        CG_SplatSound(le,&trace);
        CG_FreeLocalEntity(le);return;
    }

	// do a juicy sound
	CG_SplatSound( le, &trace );

	CG_JustSplat( le, &trace );

	trap_R_AddRefEntityToScene( &le->refEntity );
}

/*
=====================================================================

TRIVIAL LOCAL ENTITIES

These only do simple scaling or modulation before passing to the renderer
=====================================================================
*/

/*
====================
CG_AddFadeRGB
====================
*/
void CG_AddFadeRGB( localEntity_t *le ) {
	refEntity_t *re;
	float c;
    /* Retain the invisible entity for existing confirmation bookkeeping, but
     * skip muzzle-tag resolution, fade math and submission for a black beam. */
    if(le->refEntity.reType==RT_RAIL_CORE && le->refEntity.customShader==cgs.media.ovaRailBeamShader &&
        le->color[0]==0 && le->color[1]==0 && le->color[2]==0)return;
    if(le->refEntity.reType==RT_RAIL_CORE && le->refEntity.customShader==cgs.media.ovaRailBeamShader &&
       cg_effectOpacity[OVA_OPACITY_RAIL]<=0)return;
    if(le->leFlags&LEF_OVA_RAIL_START)CG_ResolveRailOrigin(le);

	re = &le->refEntity;

	c = ( le->endTime - cg.time ) * le->lifeRate;
	c *= 0xff;

	re->shaderRGBA[0] = le->color[0] * c;
	re->shaderRGBA[1] = le->color[1] * c;
	re->shaderRGBA[2] = le->color[2] * c;
	re->shaderRGBA[3] = le->color[3] * c;
    if(re->reType==RT_RAIL_CORE && re->customShader==cgs.media.ovaRailBeamShader &&
       cg_effectOpacity[OVA_OPACITY_RAIL]<1)re->shaderRGBA[3]*=cg_effectOpacity[OVA_OPACITY_RAIL];

    /* Single owner-colored beam; no extra white envelope submission. */
	trap_R_AddRefEntityToScene( re );
}

/*
====================
CG_AddFadeRGBSin
====================
*/
void CG_AddFadeRGBSin( localEntity_t *le ) {
	refEntity_t *re;
	float c;

	re = &le->refEntity;

	// fade using cosine instead of linear fade
	c = 1.0 - (float)( le->endTime - cg.time) / (float)( le->endTime - le->startTime);
	//c = cos(c*M_PI/2.0);
	c = (cos(c*M_PI)+1.0)/2.0;
	c *= 0xff;

	re->shaderRGBA[0] = le->color[0] * c;
	re->shaderRGBA[1] = le->color[1] * c;
	re->shaderRGBA[2] = le->color[2] * c;
	re->shaderRGBA[3] = le->color[3] * c;

	trap_R_AddRefEntityToScene( re );
}

#define RAIL3_EXPAND_DIAMETER 12
void CG_AddRailtube( localEntity_t *le ) {
	refEntity_t *re;
	float f, c;

	re = &le->refEntity;

	f = ( le->endTime - cg.time ) * le->lifeRate;
	c = f * 0xff;

	re->shaderRGBA[0] = le->color[0] * c;
	re->shaderRGBA[1] = le->color[1] * c;
	re->shaderRGBA[2] = le->color[2] * c;
	re->shaderRGBA[3] = le->color[3] * c;

	VectorNormalize(re->axis[1]);
	VectorNormalize(re->axis[2]);
	f = 1.0 - f;
	VectorScale(re->axis[1], f * RAIL3_EXPAND_DIAMETER + cg_ratRailRadius.value * 2, re->axis[1]);
	VectorScale(re->axis[2], f * RAIL3_EXPAND_DIAMETER + cg_ratRailRadius.value * 2, re->axis[2]);

	trap_R_AddRefEntityToScene( re );
}

/*
==================
CG_AddMoveScaleFade
==================
*/
static void CG_AddMoveScaleFade( localEntity_t *le ) {
	refEntity_t	*re;
	float		c;
	vec3_t		delta;
	float		len;

	re = &le->refEntity;

	if ( le->fadeInTime > le->startTime && cg.time < le->fadeInTime ) {
		// fade / grow time
		c = 1.0 - (float) ( le->fadeInTime - cg.time ) / ( le->fadeInTime - le->startTime );
	}
	else {
		// fade / grow time
		c = ( le->endTime - cg.time ) * le->lifeRate;
	}

	re->shaderRGBA[3] = 0xff * c * le->color[3];
	if ( le->leFlags & LEF_FADE_RGB ) {
		re->shaderRGBA[0] = 0xff * c * le->color[0];
		re->shaderRGBA[1] = 0xff * c * le->color[1];
		re->shaderRGBA[2] = 0xff * c * le->color[2];
	}

	if ( le->leFlags & LEF_OVA_WATER_BLOOD ) {
		re->radius = le->radius * ( 1.0f + 0.85f * ( 1.0f - c ) );
	} else if ( !( le->leFlags & LEF_PUFF_DONT_SCALE ) ) {
		re->radius = le->radius * ( 1.0 - c ) + 8;
	}

	BG_EvaluateTrajectory( &le->pos, cg.time, re->origin );
	if ( le->leFlags & LEF_MOVE_OLDORIGIN) {
		BG_EvaluateTrajectory( &le->pos2, cg.time, re->oldorigin );
	}

	// if the view would be "inside" the sprite, kill the sprite
	// so it doesn't add too much overdraw
	VectorSubtract( re->origin, cg.refdef.vieworg, delta );
	len = VectorLength( delta );
	if ( len < le->radius ) {
		CG_FreeLocalEntity( le );
		return;
	}

	trap_R_AddRefEntityToScene( re );
}


/*
===================
CG_AddScaleFade

For rocket smokes that hang in place, fade out, and are
removed if the view passes through them.
There are often many of these, so it needs to be simple.
===================
*/
static void CG_AddScaleFade( localEntity_t *le ) {
	refEntity_t	*re;
	float		c;
	vec3_t		delta;
	float		len;

	re = &le->refEntity;

	// fade / grow time
	c = ( le->endTime - cg.time ) * le->lifeRate;

	re->shaderRGBA[3] = 0xff * c * le->color[3] *
        ((le->leFlags & LEF_OVA_OPACITY_PLASMA) ? cg_effectOpacity[OVA_OPACITY_PLASMA] : 1);
	if (!(le->leFlags & LEF_PUFF_DONT_SCALE)) {
		re->radius = le->radius * ( 1.0 - c ) + 8;
	}

	// if the view would be "inside" the sprite, kill the sprite
	// so it doesn't add too much overdraw
	VectorSubtract( re->origin, cg.refdef.vieworg, delta );
	len = VectorLength( delta );
	// LEILEI
	if (!cg_leiEnhancement.integer) {
	if ( len < le->radius ) {
		CG_FreeLocalEntity( le );
		return;
	}
		}
	trap_R_AddRefEntityToScene( re );
}

static void CG_AddLocationPing( localEntity_t *le ) {
	refEntity_t	*re;
	float		c;
	vec3_t		delta;
	float		len;
	float finalRadius;

	re = &le->refEntity;

	// fade / grow time
	c = ( le->endTime - cg.time ) * le->lifeRate;

	re->shaderRGBA[3] = 0xff * c * le->color[3];
	if (!(le->leFlags & LEF_PUFF_DONT_SCALE)) {
		re->radius = le->radius + (le->radius2-le->radius) * ( 1.0 - c );
		finalRadius = le->radius2;
	}  else {
		finalRadius = re->radius;
	}

	if (cg_pingLocationHud.integer && (le->leFlags & LEF_PINGLOC_HUD)) {
		qhandle_t hudShader = cgs.media.pingLocationHudMarker;
		if (le->generic == LOCPING_ENEMY) {
			hudShader = cgs.media.pingLocationEnemyHudMarker;
		} else if (le->generic == LOCPING_REDFLAG) {
			hudShader = cgs.media.pingLocationRedFlagHudMarker;
		} else if (le->generic == LOCPING_BLUEFLAG) {
			hudShader = cgs.media.pingLocationBlueFlagHudMarker;
		} else if (le->generic == LOCPING_NEUTRALFLAG) {
			hudShader = cgs.media.pingLocationNeutralFlagHudMarker;
		}
		CG_PingHudMarker ( re->origin, c * le->color[3], hudShader );
	}


	// if the view would be "inside" the sprite, kill the sprite
	// so it doesn't add too much overdraw
	VectorSubtract( re->origin, cg.refdef.vieworg, delta );
	len = VectorLength( delta );
	if ( len < finalRadius ) {
		CG_FreeLocalEntity( le );
		return;
	}
	trap_R_AddRefEntityToScene( re );
}


/*
=================
CG_AddFallScaleFade

This is just an optimized CG_AddMoveScaleFade
For blood mists that drift down, fade out, and are
removed if the view passes through them.
There are often 100+ of these, so it needs to be simple.
=================
*/
static void CG_AddFallScaleFade( localEntity_t *le ) {
	refEntity_t	*re;
	float		c;
	vec3_t		delta;
	float		len;

	re = &le->refEntity;

	// fade time
	c = ( le->endTime - cg.time ) * le->lifeRate;

	re->shaderRGBA[3] = 0xff * c * le->color[3];

	re->origin[2] = le->pos.trBase[2] - ( 1.0 - c ) * le->pos.trDelta[2];

	/* Blood droplets keep their authored size; smoke retains legacy growth. */
	re->radius = (le->leFlags&LEF_OVA_BLOOD_PARTICLE) ? le->radius : le->radius * (1.0-c) + 16;

	// if the view would be "inside" the sprite, kill the sprite
	// so it doesn't add too much overdraw
	VectorSubtract( re->origin, cg.refdef.vieworg, delta );
	len = VectorLength( delta );
	
	// LEILEI
if (!cg_leiEnhancement.integer) {
	if ( len < le->radius ) {
		CG_FreeLocalEntity( le );
		return;
	}
	}
	trap_R_AddRefEntityToScene( re );
}



/*
================
CG_AddExplosion
================
*/
static void CG_AddExplosion( localEntity_t *ex ) {
	refEntity_t	*ent;

	ent = &ex->refEntity;
    if(ex->leFlags&LEF_OVA_BLOOD_PARTICLE) {
        float remaining=(float)(ex->endTime-cg.time)/(float)MAX(1,ex->endTime-ex->startTime);
        if (ex->pos.trType == TR_LINEAR && ent->customShader == cgs.media.bloodExplosionShader) {
            BG_EvaluateTrajectory(&ex->pos, cg.time, ent->origin);
            ent->radius = ex->radius * (1.0f + .75f * (1.0f - remaining));
            remaining *= remaining;
        }
        ent->shaderRGBA[3]=(byte)(255.0f*ex->color[3]*Com_Clamp(0,1,remaining));
    }

	// add the entity
	trap_R_AddRefEntityToScene(ent);

	// add the dlight
	if ( ex->light ) {
		float		light;

		light = (float)( cg.time - ex->startTime ) / ( ex->endTime - ex->startTime );
		if ( light < 0.5 ) {
			light = 1.0;
		} else {
			light = 1.0 - ( light - 0.5 ) * 2;
		}
		light = ex->light * light;
		trap_R_AddLightToScene(ent->origin, light, ex->lightColor[0], ex->lightColor[1], ex->lightColor[2] );
	}
}

/*
================
CG_AddSpriteExplosion
================
*/
/* A camera-facing fireball used to grow through the wall once the
 * projected radius exceeded the fixed 16-unit lighting offset. Cache the
 * actual impact sheet and, at a corner, its two adjacent world planes.
 * Ignore players, moving entities, and airbursts. No traces during draw. */
void CG_SetBlastSupport(localEntity_t *le, const vec3_t dir) {
    blastSupport_t *s = &le->blast;
    const float *start = le->refEntity.origin;
    trace_t tr;
    vec3_t end, tangent[2], delta;
    int i,j;
    VectorMA(start,-24.0f,dir,end);
    trap_CM_BoxTrace(&tr,start,end,vec3_origin,vec3_origin,0,CONTENTS_SOLID);
    if (tr.startsolid || tr.fraction >= 1 || DotProduct(dir,tr.plane.normal) < .65f) return;
    VectorCopy(tr.plane.normal,s->normal[0]);
    VectorSubtract(start,tr.endpos,delta);
    s->clearance[0] = DotProduct(s->normal[0],delta);
    s->count = 1;
    s->maxRadius = 72.0f;
    PerpendicularVector(tangent[0],s->normal[0]);
    CrossProduct(s->normal[0],tangent[0],tangent[1]);
    /* An opposite wall limits growth into a narrow passage. */
    VectorMA(start,132.0f,s->normal[0],end);
    trap_CM_BoxTrace(&tr,start,end,vec3_origin,vec3_origin,0,CONTENTS_SOLID);
    if (!tr.startsolid && tr.fraction < 1 && DotProduct(tr.plane.normal,s->normal[0]) < -.95f)
        s->maxRadius = (s->clearance[0] + 132.0f * tr.fraction) * .5f - 1.0f;
    if (s->maxRadius < 1.0f) s->maxRadius = 1.0f;
    for (i=0; i<4 && s->count<3; i++) {
        VectorMA(start,(i&1) ? -74.0f : 74.0f,tangent[i>>1],end);
        trap_CM_BoxTrace(&tr,start,end,vec3_origin,vec3_origin,0,CONTENTS_SOLID);
        if (tr.startsolid || tr.fraction >= 1) continue;
        for (j=0; j<s->count; j++) {
            if (fabs(DotProduct(s->normal[j],tr.plane.normal)) > .35f) break;
        }
        if (j != s->count) continue;
        VectorSubtract(start,tr.endpos,delta);
        VectorCopy(tr.plane.normal,s->normal[j]);
        s->clearance[j] = DotProduct(delta,s->normal[j]);
        s->count++;
    }
}

/* The extent of a disc along a surface normal is independent of the
 * sprite's random roll. Only move the visible fireball, keeping the
 * original light, impact, depth test and damage position. */
static void CG_FitBlast(const blastSupport_t *s, const vec3_t forward, refEntity_t *re) {
    float reach[3];
    vec3_t shift;
    int pass,i;
    if (!s->count) return;
    if (re->radius > s->maxRadius) re->radius = s->maxRadius;
    VectorClear(shift);
    for (i=0; i<s->count; i++) {
        float facing = DotProduct(forward,s->normal[i]);
        float width = 1.0f - facing*facing;
        reach[i] = re->radius * (width>0 ? sqrt(width) : 0) + 1.0f - s->clearance[i];
    }
    for (pass=0; pass<(s->count==1 ? 1 : 3); pass++) {
        for (i=0; i<s->count; i++) {
            float push = reach[i] - DotProduct(shift,s->normal[i]);
            if (push > 0) { VectorMA(shift,push,s->normal[i],shift); }
        }
    }
    VectorAdd(re->origin,shift,re->origin);
}

static void CG_AddSpriteExplosion( localEntity_t *le ) {
	refEntity_t	re;
	float c;

	re = le->refEntity;

	c = ( le->endTime - cg.time ) / ( float ) ( le->endTime - le->startTime );
	if ( c > 1 ) {
		c = 1.0;	// can happen during connection problems
	}

	re.shaderRGBA[0] = 0xff;
	re.shaderRGBA[1] = 0xff;
	re.shaderRGBA[2] = 0xff;
	re.shaderRGBA[3] = 0xff * c * 0.33;
    if(le->leFlags&LEF_OVA_OPACITY_EXPLOSION) {
        float opacity=cg_effectOpacity[OVA_OPACITY_EXPLOSION];
        if(opacity<1) {
            re.customShader=cgs.media.opacityExplosion[le->refEntity.customShader==cgs.media.grenadeExplosionShader];
            /* Original material alpha0.50 is constant, not the unused sprite fade. */
            re.shaderRGBA[3]=127*opacity;
        }
    }

	re.reType = RT_SPRITE;
	re.radius = (42 * ( 1.0 - c ) + 30) * (le->radius > 0.0f ? le->radius : 1.0f);
    if(le->leFlags&LEF_OVA_OPACITY_EXPLOSION)re.radius*=cg_effectScale[OVA_OPACITY_EXPLOSION];
    CG_FitBlast(&le->blast, cg.refdef.viewaxis[0], &re);
    /* Keep the legacy billboard clear of geometry, but give the modern
       depth-clipped fireball a contact anchor independent of view angle. */
    if (cg_modernWeaponEffects.integer && le->blast.count &&
        (le->leFlags&LEF_OVA_OPACITY_EXPLOSION)) {
        VectorMA(le->refEntity.origin,.16f*re.radius-le->blast.clearance[0],
                 le->blast.normal[0],re.oldorigin);
    }

	trap_R_AddRefEntityToScene( &re );

	// A shrinking full-bright point outlives the hot core of the fireball.
	// Fade radiance at a stable radius, independent of the billboard angle.
	if ( le->light && (le->leFlags & LEF_OVA_OPACITY_EXPLOSION) ) {
		float energy = Com_Clamp(0.0f, 1.0f, (c - 0.25f) / 0.65f);
		float gain = Com_Clamp(0.0f, 1.0f, cg_weaponLight.integer * 0.01f);
		vec3_t center;

		gain *= energy * energy * (3.0f - 2.0f * energy) * cg_effectOpacity[OVA_OPACITY_EXPLOSION];
		if(!cg_ovaLighting.integer) return;
        if(cg_ovaLighting.integer==2)
            gain*=.88f+.38f*energy;
		if ( gain <= 0.0f )
			return;
		VectorCopy(le->refEntity.origin, center);
		if ( le->blast.count ) {
			float lift = Com_Clamp(0.0f, 16.0f, le->blast.maxRadius - le->blast.clearance[0]);
			VectorMA(center, lift, le->blast.normal[0], center);
		}
		trap_R_AddLightToScene(center, le->light, gain * le->lightColor[0],
			gain * le->lightColor[1], gain * le->lightColor[2]);
	} else if ( le->light ) {
		float radius = le->light * Com_Clamp(0.0f, 1.0f, 2.0f * c);
		trap_R_AddLightToScene(le->refEntity.origin, radius, le->lightColor[0],
			le->lightColor[1], le->lightColor[2]);
	}
}


//#ifdef MISSIONPACK
/*
====================
CG_AddKamikaze
====================
*/
void CG_AddKamikaze( localEntity_t *le ) {
	refEntity_t	*re;
	refEntity_t shockwave;
	float		c;
	vec3_t		test, axis[3];
	int			t;

	re = &le->refEntity;

	t = cg.time - le->startTime;
	VectorClear( test );
	AnglesToAxis( test, axis );

	if (t > KAMI_SHOCKWAVE_STARTTIME && t < KAMI_SHOCKWAVE_ENDTIME) {

		if (!(le->leFlags & LEF_SOUND1)) {
//			trap_S_StartSound (re->origin, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.kamikazeExplodeSound );
			trap_S_StartLocalSound(cgs.media.kamikazeExplodeSound, CHAN_AUTO);
			le->leFlags |= LEF_SOUND1;
		}
		// 1st kamikaze shockwave
		memset(&shockwave, 0, sizeof(shockwave));
		shockwave.hModel = cgs.media.kamikazeShockWave;
		shockwave.reType = RT_MODEL;
		shockwave.shaderTime = re->shaderTime;
		VectorCopy(re->origin, shockwave.origin);

		c = (float)(t - KAMI_SHOCKWAVE_STARTTIME) / (float)(KAMI_SHOCKWAVE_ENDTIME - KAMI_SHOCKWAVE_STARTTIME);
		VectorScale( axis[0], c * KAMI_SHOCKWAVE_MAXRADIUS / KAMI_SHOCKWAVEMODEL_RADIUS, shockwave.axis[0] );
		VectorScale( axis[1], c * KAMI_SHOCKWAVE_MAXRADIUS / KAMI_SHOCKWAVEMODEL_RADIUS, shockwave.axis[1] );
		VectorScale( axis[2], c * KAMI_SHOCKWAVE_MAXRADIUS / KAMI_SHOCKWAVEMODEL_RADIUS, shockwave.axis[2] );
		shockwave.nonNormalizedAxes = qtrue;

		if (t > KAMI_SHOCKWAVEFADE_STARTTIME) {
			c = (float)(t - KAMI_SHOCKWAVEFADE_STARTTIME) / (float)(KAMI_SHOCKWAVE_ENDTIME - KAMI_SHOCKWAVEFADE_STARTTIME);
		}
		else {
			c = 0;
		}
		c *= 0xff;
		shockwave.shaderRGBA[0] = 0xff - c;
		shockwave.shaderRGBA[1] = 0xff - c;
		shockwave.shaderRGBA[2] = 0xff - c;
		shockwave.shaderRGBA[3] = 0xff - c;

		trap_R_AddRefEntityToScene( &shockwave );
	}

	if (t > KAMI_EXPLODE_STARTTIME && t < KAMI_IMPLODE_ENDTIME) {
		// explosion and implosion
		c = ( le->endTime - cg.time ) * le->lifeRate;
		c *= 0xff;
		re->shaderRGBA[0] = le->color[0] * c;
		re->shaderRGBA[1] = le->color[1] * c;
		re->shaderRGBA[2] = le->color[2] * c;
		re->shaderRGBA[3] = le->color[3] * c;

		if( t < KAMI_IMPLODE_STARTTIME ) {
			c = (float)(t - KAMI_EXPLODE_STARTTIME) / (float)(KAMI_IMPLODE_STARTTIME - KAMI_EXPLODE_STARTTIME);
		}
		else {
			if (!(le->leFlags & LEF_SOUND2)) {
//				trap_S_StartSound (re->origin, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.kamikazeImplodeSound );
				trap_S_StartLocalSound(cgs.media.kamikazeImplodeSound, CHAN_AUTO);
				le->leFlags |= LEF_SOUND2;
			}
			c = (float)(KAMI_IMPLODE_ENDTIME - t) / (float) (KAMI_IMPLODE_ENDTIME - KAMI_IMPLODE_STARTTIME);
		}
		VectorScale( axis[0], c * KAMI_BOOMSPHERE_MAXRADIUS / KAMI_BOOMSPHEREMODEL_RADIUS, re->axis[0] );
		VectorScale( axis[1], c * KAMI_BOOMSPHERE_MAXRADIUS / KAMI_BOOMSPHEREMODEL_RADIUS, re->axis[1] );
		VectorScale( axis[2], c * KAMI_BOOMSPHERE_MAXRADIUS / KAMI_BOOMSPHEREMODEL_RADIUS, re->axis[2] );
		re->nonNormalizedAxes = qtrue;

		trap_R_AddRefEntityToScene( re );
		// add the dlight
		trap_R_AddLightToScene( re->origin, c * 1000.0, 1.0, 1.0, c );
	}

	if (t > KAMI_SHOCKWAVE2_STARTTIME && t < KAMI_SHOCKWAVE2_ENDTIME) {
		// 2nd kamikaze shockwave
		if (le->angles.trBase[0] == 0 &&
			le->angles.trBase[1] == 0 &&
			le->angles.trBase[2] == 0) {
			le->angles.trBase[0] = random() * 360;
			le->angles.trBase[1] = random() * 360;
			le->angles.trBase[2] = random() * 360;
		}
		else {
			c = 0;
		}
		memset(&shockwave, 0, sizeof(shockwave));
		shockwave.hModel = cgs.media.kamikazeShockWave;
		shockwave.reType = RT_MODEL;
		shockwave.shaderTime = re->shaderTime;
		VectorCopy(re->origin, shockwave.origin);

		test[0] = le->angles.trBase[0];
		test[1] = le->angles.trBase[1];
		test[2] = le->angles.trBase[2];
		AnglesToAxis( test, axis );

		c = (float)(t - KAMI_SHOCKWAVE2_STARTTIME) / (float)(KAMI_SHOCKWAVE2_ENDTIME - KAMI_SHOCKWAVE2_STARTTIME);
		VectorScale( axis[0], c * KAMI_SHOCKWAVE2_MAXRADIUS / KAMI_SHOCKWAVEMODEL_RADIUS, shockwave.axis[0] );
		VectorScale( axis[1], c * KAMI_SHOCKWAVE2_MAXRADIUS / KAMI_SHOCKWAVEMODEL_RADIUS, shockwave.axis[1] );
		VectorScale( axis[2], c * KAMI_SHOCKWAVE2_MAXRADIUS / KAMI_SHOCKWAVEMODEL_RADIUS, shockwave.axis[2] );
		shockwave.nonNormalizedAxes = qtrue;

		if (t > KAMI_SHOCKWAVE2FADE_STARTTIME) {
			c = (float)(t - KAMI_SHOCKWAVE2FADE_STARTTIME) / (float)(KAMI_SHOCKWAVE2_ENDTIME - KAMI_SHOCKWAVE2FADE_STARTTIME);
		}
		else {
			c = 0;
		}
		c *= 0xff;
		shockwave.shaderRGBA[0] = 0xff - c;
		shockwave.shaderRGBA[1] = 0xff - c;
		shockwave.shaderRGBA[2] = 0xff - c;
		shockwave.shaderRGBA[3] = 0xff - c;

		trap_R_AddRefEntityToScene( &shockwave );
	}
}

/*
===================
CG_AddInvulnerabilityImpact
===================
*/
void CG_AddInvulnerabilityImpact( localEntity_t *le ) {
	trap_R_AddRefEntityToScene( &le->refEntity );
}

/*
===================
CG_AddInvulnerabilityJuiced
===================
*/
void CG_AddInvulnerabilityJuiced( localEntity_t *le ) {
	int t;

	t = cg.time - le->startTime;
	if ( t > 3000 ) {
		le->refEntity.axis[0][0] = (float) 1.0 + 0.3 * (t - 3000) / 2000;
		le->refEntity.axis[1][1] = (float) 1.0 + 0.3 * (t - 3000) / 2000;
		le->refEntity.axis[2][2] = (float) 0.7 + 0.3 * (2000 - (t - 3000)) / 2000;
	}
	if ( t > 5000 ) {
		le->endTime = 0;
		CG_GibPlayer( le->refEntity.origin );
	}
	else {
		trap_R_AddRefEntityToScene( &le->refEntity );
	}
}

/*
===================
CG_AddRefEntity
===================
*/
void CG_AddRefEntity( localEntity_t *le ) {
	if (le->endTime < cg.time) {
		CG_FreeLocalEntity( le );
		return;
	}
	trap_R_AddRefEntityToScene( &le->refEntity );
}



//#endif
/*
===================
CG_AddScorePlum
===================
*/
#define NUMBER_SIZE		8

#define MAX_PLUM_DIGITS	10

void CG_AddScorePlum( localEntity_t *le ) {
	refEntity_t	*re;
	vec3_t		origin, delta, dir, vec, up = {0, 0, 1};
	float		c, len;
	int			i, score, digits[MAX_PLUM_DIGITS], numdigits, negative;

	re = &le->refEntity;

	c = ( le->endTime - cg.time ) * le->lifeRate;

	score = le->radius;
	if (score < 0) {
		re->shaderRGBA[0] = 0xff;
		re->shaderRGBA[1] = 0x11;
		re->shaderRGBA[2] = 0x11;
	}
	else {
		re->shaderRGBA[0] = 0xff;
		re->shaderRGBA[1] = 0xff;
		re->shaderRGBA[2] = 0xff;
		if (score >= 50) {
			re->shaderRGBA[1] = 0;
		} else if (score >= 20) {
			re->shaderRGBA[0] = re->shaderRGBA[1] = 0;
		} else if (score >= 10) {
			re->shaderRGBA[2] = 0;
		} else if (score >= 2) {
			re->shaderRGBA[0] = re->shaderRGBA[2] = 0;
		}

	}
	if (c < 0.25)
		re->shaderRGBA[3] = 0xff * 4 * c;
	else
		re->shaderRGBA[3] = 0xff;

	re->radius = NUMBER_SIZE / 2;

	VectorCopy(le->pos.trBase, origin);
	origin[2] += 110 - c * 100;

	VectorSubtract(cg.refdef.vieworg, origin, dir);
	CrossProduct(dir, up, vec);
	VectorNormalize(vec);

	VectorMA(origin, -10 + 20 * sin(c * 2 * M_PI), vec, origin);

	// if the view would be "inside" the sprite, kill the sprite
	// so it doesn't add too much overdraw
	VectorSubtract( origin, cg.refdef.vieworg, delta );
	len = VectorLength( delta );
	if ( len < 20 ) {
		CG_FreeLocalEntity( le );
		return;
	}

	negative = qfalse;
	if (score < 0) {
		negative = qtrue;
		score = -score;
	}

	for (numdigits = 0; !(numdigits && !score) && numdigits < MAX_PLUM_DIGITS - 1; numdigits++) {
		digits[numdigits] = score % 10;
		score = score / 10;
	}

	if (negative) {
		digits[numdigits] = 10;
		numdigits++;
	}

	for (i = 0; i < numdigits; i++) {
		VectorMA(origin, ((float)numdigits / 2.0 - 0.5 - (float) i) * NUMBER_SIZE, vec, re->origin);
		re->customShader = cgs.media.numberShaders[digits[numdigits-1-i]];
		trap_R_AddRefEntityToScene( re );
	}
}

static localEntity_t *damagePlums[MAX_LOCAL_ENTITIES];
static int damagePlumCount;

/* Project the animated world position after the scene's optical effects.
 * Reject world occlusion before drawing the original number atlas. */
void CG_DrawDamagePlums(void) {
    const refdef_t *view = &cg.refdef;
    const int mask = CG_DamagePlumMask();
    float halfW, halfH, tanY, cameraX, cameraY, baseSize;
    int n;
    if (!damagePlumCount || !mask || !cgs.media.ovaPlumShader) return;
    halfW = view->width * .5f;
    halfH = view->height * .5f;
    tanY = tan(DEG2RAD(view->fov_y * .5f));
    cameraX = halfW / tan(DEG2RAD(view->fov_x * .5f));
    cameraY = halfH / tanY;
    baseSize = Com_Clamp(2, 16, cg_damagePlumSize.value);

    for (n = 0; n < damagePlumCount; ++n) {
        const localEntity_t *le = damagePlums[n];
        const byte *rgb = le->refEntity.shaderRGBA;
        vec3_t position, delta;
        vec4_t color;
        trace_t trace;
        float age, depth, x, y, size, w, h;
        int value, digits[MAX_PLUM_DIGITS], count = 0, i;
        if (le->leType != LE_DAMAGEPLUM || cg.time >= le->endTime || le->generic <= WP_NONE ||
            le->generic >= WP_NUM_WEAPONS || !(mask & (1 << le->generic))) continue;
        age = MAX(0, cg.time - le->startTime) * .001f;
        VectorMA(le->pos.trBase, age, le->pos.trDelta, position);
        position[2] -= (le->generic == WP_LIGHTNING ? 40.0f : 6.0f) * age * age;
        VectorSubtract(position, view->vieworg, delta);
        depth = DotProduct(delta, view->viewaxis[0]);
        if (depth < 4.0f) continue;
        x = view->x + halfW - DotProduct(delta, view->viewaxis[1]) * cameraX / depth;
        y = view->y + halfH - DotProduct(delta, view->viewaxis[2]) * cameraY / depth;
        size = Com_Clamp(baseSize, baseSize * 4.0f, depth * baseSize * .006f * tanY);
        w = .75f * size * cameraX / depth;
        h = size * cameraY / depth;
        value = (int)le->radius;
        do { digits[count++] = value % 10; value /= 10; } while (value && count < MAX_PLUM_DIGITS);
        x -= (count - 1) * .29f * size * cameraX / depth + w * .5f;
        y -= h * .5f;
        if (x + count * w <= view->x || x >= view->x + view->width ||
            y + h <= view->y || y >= view->y + view->height) continue;
        CG_Trace(&trace, view->vieworg, NULL, NULL, position, cg.snap->ps.clientNum, CONTENTS_SOLID);
        if (trace.fraction < 1.0f || trace.startsolid) continue;
        VectorSet(color, rgb[0] / 255.0f, rgb[1] / 255.0f, rgb[2] / 255.0f);
        color[3] = MIN(1.0f, 4.0f * (le->endTime - cg.time) * le->lifeRate);
        trap_R_SetColor(color);
        for (i = count - 1; i >= 0; --i) {
            const float left = MAX(view->x, x), right = MIN(view->x + view->width, x + w);
            const float top = MAX(view->y, y), bottom = MIN(view->y + view->height, y + h);
            if (left < right && top < bottom)
                trap_R_DrawStretchPic(left, top, right-left, bottom-top,
                    (digits[i]*48+.5f+47*(left-x)/w)/512, (.5f+63*(top-y)/h)/64,
                    (digits[i]*48+.5f+47*(right-x)/w)/512, (.5f+63*(bottom-y)/h)/64,
                    cgs.media.ovaPlumShader);
            x += .58f * size * cameraX / depth;
        }
    }
    trap_R_SetColor(NULL);
}




//==============================================================================

/*
===================
CG_AddLocalEntities

===================
*/
static void OVA_UpdateVisualToggles(void) {
    static int previous=-1;
    int current=(cg_brassTime.integer>0?1:0)|(cg_gore.integer && cg_gibs.integer?2:0)|
        (cg_addMarks.integer?4:0)|(cg_gore.integer && cg_bloodDecals.integer?8:0)|
        (cg_gore.integer && cg_goreCorpses.integer?16:0)|(cg_gore.integer?32:0);
    int scope;
    localEntity_t *entity,*next,*head;
    if(current==previous)return; /* No history scan with unchanged settings. */
    if(!(current&4))OVA_ClearMarksByKind(0);
    if(!(current&8))OVA_ClearMarksByKind(1);
    if((current&19)!=(previous&19)) {
        for(scope=1;scope<=2;scope++) {
            head=&ovaPhysicalLists[scope];
            for(entity=head->ovaPhysicalNext;entity!=head;entity=next) {
                next=entity->ovaPhysicalNext;
                if((!(current&1)&&(entity->leFlags&LEF_OVA_BRASS)) ||
                   (!(current&16)&&(entity->leFlags&LEF_OVA_CORPSE)) ||
                   (!(current&2)&&(entity->leFlags&LEF_OVA_GIB) && !(entity->leFlags&LEF_OVA_CORPSE)))OVA_FreePhysical(entity);
            }
        }
    }
    if(!(current&32)) {
        for(entity=cg_activeLocalEntities.next;entity!=&cg_activeLocalEntities;entity=next) {
            next=entity->next;
            if(entity->leFlags&LEF_OVA_BLOOD_PARTICLE)CG_FreeLocalEntity(entity);
        }
    }
    previous=current;
}

void CG_AddLocalEntities( void ) {
    localEntity_t *le, *next;
    const int hidden =
        (cg_effectOpacity[OVA_OPACITY_EXPLOSION] <= 0 ? LEF_OVA_OPACITY_EXPLOSION : 0) |
        (cg_effectOpacity[OVA_OPACITY_PLASMA] <= 0 ? LEF_OVA_OPACITY_PLASMA : 0) |
        (cg_effectOpacity[OVA_OPACITY_LIGHTNING] <= 0 ? LEF_OVA_OPACITY_LIGHTNING : 0);
    OVA_UpdateVisualToggles();
    OVA_UpdateCeilingBleed();
    OVA_UpdateGoreDripSound();
    OVA_UpdateBloodSources();
    OVA_DrawSleepingPhysical();
    damagePlumCount = 0;

	// walk the list backwards, so any new local entities generated
	// (trails, marks, etc) will be present this frame
	le = cg_activeLocalEntities.prev;
	for ( ; le != &cg_activeLocalEntities ; le = next ) {
		// grab next now, so if the local entity is freed we
		// still have it
		next = le->prev;

        if (cg.time >= le->endTime || (le->leFlags & hidden)) {
			CG_FreeLocalEntity( le );
			continue;
		}
		switch ( le->leType ) {
		default:
			CG_Error( "Bad leType: %i", le->leType );
			break;

		case LE_MARK:
			break;

		case LE_SPRITE_EXPLOSION:
			CG_AddSpriteExplosion( le );
			break;

		case LE_EXPLOSION:
			CG_AddExplosion( le );
			break;

		case LE_FRAGMENT:			// gibs and brass
			CG_AddFragment( le );
			break;

		case LE_MOVE_SCALE_FADE:		// water bubbles
			CG_AddMoveScaleFade( le );
			break;

		case LE_FADE_RGB:				// teleporters, railtrails
			CG_AddFadeRGB( le );
			break;
		case LE_FADE_RGB_SIN:				// railtrails
			CG_AddFadeRGBSin( le );
			break;
		case LE_RAILTUBE:				// railtrails
			CG_AddRailtube( le );
			break;

		case LE_FALL_SCALE_FADE: // gib blood trails
			CG_AddFallScaleFade( le );
			break;

		case LE_SCALE_FADE:		// rocket trails
			CG_AddScaleFade( le );
			break;

		case LE_LOCATIONPING:		// location pings
			CG_AddLocationPing( le );
			break;

		case LE_DAMAGEPLUM:
			if (damagePlumCount < MAX_LOCAL_ENTITIES) damagePlums[damagePlumCount++] = le;
			break;

		case LE_SCOREPLUM:
			CG_AddScorePlum( le );
			break;

//#ifdef MISSIONPACK
		case LE_KAMIKAZE:
			CG_AddKamikaze( le );
			break;
		case LE_INVULIMPACT:
			CG_AddInvulnerabilityImpact( le );
			break;
		case LE_INVULJUICED:
			CG_AddInvulnerabilityJuiced( le );
			break;
		case LE_SHOWREFENTITY:
			CG_AddRefEntity( le );
			break;
//#endif

		case LE_GORE:			// blood
			CG_AddGore( le );
			break;
		}
	}
}





#include "ova_runtime119_client_corpses.inc"
#include "ova_runtime119_gauntlet_gore.inc"
