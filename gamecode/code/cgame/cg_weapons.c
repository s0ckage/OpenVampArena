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
// cg_weapons.c -- events and effects dealing with weapons
#include "cg_local.h"
#include "weapon_blood.inc"
#include "../game/ova_runtime119_factory_shotgun.h"
#include "ova_runtime119_contact_visuals.inc"

/*
==========================
CG_MachineGunEjectBrass
==========================
*/
static void CG_MachineGunEjectBrass( centity_t *cent ) {
	localEntity_t	*le;
	refEntity_t		*re;
	vec3_t			velocity, xvelocity;
	vec3_t			offset, xoffset;
	float			waterScale = 1.0f;
	vec3_t			v[3];

	if ( cg_brassTime.integer <= 0 ) {
		return;
	}

	le = OVA_AllocPhysical();
        if(!le)return;
	re = &le->refEntity;

	velocity[0] = 0;
	velocity[1] = -50 + 40 * crandom();
	velocity[2] = 100 + 50 * crandom();

	le->leType = LE_FRAGMENT;
	le->startTime = cg.time;
	le->endTime = le->startTime + cg_brassTime.integer + ( cg_brassTime.integer / 4 ) * random();

	le->pos.trType = TR_GRAVITY;
	le->pos.trTime = cg.time - (rand()&15);

	AnglesToAxis( cent->lerpAngles, v );

	offset[0] = 8;
	offset[1] = -4;
	offset[2] = 24;

	xoffset[0] = offset[0] * v[0][0] + offset[1] * v[1][0] + offset[2] * v[2][0];
	xoffset[1] = offset[0] * v[0][1] + offset[1] * v[1][1] + offset[2] * v[2][1];
	xoffset[2] = offset[0] * v[0][2] + offset[1] * v[1][2] + offset[2] * v[2][2];
	VectorAdd( cent->lerpOrigin, xoffset, re->origin );

	VectorCopy( re->origin, le->pos.trBase );

	if ( CG_PointContents( re->origin, -1 ) & CONTENTS_WATER ) {
		waterScale = 0.10f;
	}

	xvelocity[0] = velocity[0] * v[0][0] + velocity[1] * v[1][0] + velocity[2] * v[2][0];
	xvelocity[1] = velocity[0] * v[0][1] + velocity[1] * v[1][1] + velocity[2] * v[2][1];
	xvelocity[2] = velocity[0] * v[0][2] + velocity[1] * v[1][2] + velocity[2] * v[2][2];
	VectorScale( xvelocity, waterScale, le->pos.trDelta );

	AxisCopy( axisDefault, re->axis );
	re->hModel = cgs.media.machinegunBrassModel;

	le->bounceFactor = 0.4 * waterScale;

	le->angles.trType = TR_LINEAR;
	le->angles.trTime = cg.time;
	le->angles.trBase[0] = rand()&31;
	le->angles.trBase[1] = rand()&31;
	le->angles.trBase[2] = rand()&31;
	le->angles.trDelta[0] = 180 + crandom()*180;
	le->angles.trDelta[1] = 180 + crandom()*180;
	le->angles.trDelta[2] = 0;
    if(cg_modernWeaponEffects.integer) {
        le->angles.trDelta[0]+=360.f*waterScale;
        le->angles.trDelta[2]=(520.f+le->angles.trBase[1]*13.f)*waterScale;
    }

	le->leFlags = LEF_TUMBLE | LEF_OVA_BRASS;
        OVA_SetPhysicalLifetime(le);
	le->leBounceSoundType = LEBS_BRASS;
	le->leMarkType = LEMT_NONE;
}



/*
==========================
CG_ShotgunEjectBrass
==========================
*/
static void CG_ShotgunEjectBrass( centity_t *cent ) {
	localEntity_t	*le;
	refEntity_t		*re;
	vec3_t			velocity, xvelocity;
	vec3_t			offset, xoffset;
	vec3_t			v[3];
	int				i;
	const int shellCount = cg_weapons[WP_SHOTGUN].ovaWeaponModel ? 1 : 2;

	if ( cg_brassTime.integer <= 0 ) {
		return;
	}

	for ( i = 0; i < shellCount; i++ ) {
		float	waterScale = 1.0f;

		le = OVA_AllocPhysical();
        if(!le)return;
		re = &le->refEntity;

		velocity[0] = 60 + 60 * crandom();
		if ( i == 0 ) {
			velocity[1] = 40 + 10 * crandom();
		} else {
			velocity[1] = -40 + 10 * crandom();
		}
		velocity[2] = 100 + 50 * crandom();

		le->leType = LE_FRAGMENT;
		le->startTime = cg.time;
		le->endTime = le->startTime + cg_brassTime.integer*3 + cg_brassTime.integer * random();

		le->pos.trType = TR_GRAVITY;
		le->pos.trTime = cg.time;

		AnglesToAxis( cent->lerpAngles, v );

		offset[0] = 8;
		offset[1] = 0;
		offset[2] = 24;

		xoffset[0] = offset[0] * v[0][0] + offset[1] * v[1][0] + offset[2] * v[2][0];
		xoffset[1] = offset[0] * v[0][1] + offset[1] * v[1][1] + offset[2] * v[2][1];
		xoffset[2] = offset[0] * v[0][2] + offset[1] * v[1][2] + offset[2] * v[2][2];
		VectorAdd( cent->lerpOrigin, xoffset, re->origin );
		VectorCopy( re->origin, le->pos.trBase );
		if ( CG_PointContents( re->origin, -1 ) & CONTENTS_WATER ) {
			waterScale = 0.10f;
		}

		xvelocity[0] = velocity[0] * v[0][0] + velocity[1] * v[1][0] + velocity[2] * v[2][0];
		xvelocity[1] = velocity[0] * v[0][1] + velocity[1] * v[1][1] + velocity[2] * v[2][1];
		xvelocity[2] = velocity[0] * v[0][2] + velocity[1] * v[1][2] + velocity[2] * v[2][2];
		VectorScale( xvelocity, waterScale, le->pos.trDelta );

		AxisCopy( axisDefault, re->axis );
		re->hModel = cgs.media.shotgunBrassModel;
		le->bounceFactor = 0.3f;

		le->angles.trType = TR_LINEAR;
		le->angles.trTime = cg.time;
		le->angles.trBase[0] = rand()&31;
		le->angles.trBase[1] = rand()&31;
		le->angles.trBase[2] = rand()&31;
		le->angles.trDelta[0] = 180 + crandom()*180;
		le->angles.trDelta[1] = 180 + crandom()*180;
		le->angles.trDelta[2] = 0;
        if(cg_modernWeaponEffects.integer) {
            le->angles.trDelta[0]+=195.f*waterScale;
            le->angles.trDelta[2]=(-355.f-le->angles.trBase[1]*8.f)*waterScale;
        }

		le->leFlags = LEF_TUMBLE | LEF_OVA_BRASS;
        OVA_SetPhysicalLifetime(le);
		le->leBounceSoundType = LEBS_SHELL; // LEILEI shell noises
		le->leMarkType = LEMT_NONE;
	}
}


//#ifdef MISSIONPACK
/*
==========================
CG_NailgunEjectBrass
==========================
*/
static void CG_NailgunEjectBrass( centity_t *cent ) {
	localEntity_t	*smoke;
	vec3_t			origin;
	vec3_t			v[3];
	vec3_t			offset;
	vec3_t			xoffset;
	vec3_t			up;

	AnglesToAxis( cent->lerpAngles, v );

	offset[0] = 0;
	offset[1] = -12;
	offset[2] = 24;

	xoffset[0] = offset[0] * v[0][0] + offset[1] * v[1][0] + offset[2] * v[2][0];
	xoffset[1] = offset[0] * v[0][1] + offset[1] * v[1][1] + offset[2] * v[2][1];
	xoffset[2] = offset[0] * v[0][2] + offset[1] * v[1][2] + offset[2] * v[2][2];
	VectorAdd( cent->lerpOrigin, xoffset, origin );

	VectorSet( up, 0, 0, 64 );

	smoke = CG_SmokePuff( origin, up, 32, 1, 1, 1, 0.33f, 700, cg.time, 0, 0, cgs.media.smokePuffShader );
	// use the optimized local entity add
	smoke->leType = LE_SCALE_FADE;
}
//#endif


void CG_RailSpiral(clientInfo_t *ci, vec3_t start, vec3_t end) {
	vec3_t axis[36], move, move2, vec, temp;
	float  len;
	int    i, j, skip;
	localEntity_t *le;
	refEntity_t   *re;
 
#define RAIL_RADIUS   4
#define RAIL_ROTATION 1
#define RAIL_SPACING  5

	VectorCopy (start, move);
	VectorSubtract (end, start, vec);
	len = VectorNormalize (vec);
	PerpendicularVector(temp, vec);
	for (i = 0 ; i < 36; i++)
	{
		RotatePointAroundVector(axis[i], vec, temp, i * 10);//banshee 2.4 was 10
	}

	VectorMA(move, 20, vec, move);
	VectorScale (vec, RAIL_SPACING, vec);

	skip = -1;
 
	j = 18;
	for (i = 0; i < len; i += RAIL_SPACING)
	{
		if (i != skip)
		{
			skip = i + RAIL_SPACING;
			le = CG_AllocLocalEntity();
			re = &le->refEntity;
			le->leFlags = LEF_PUFF_DONT_SCALE;
			le->leType = LE_MOVE_SCALE_FADE;
			le->startTime = cg.time;
			le->endTime = cg.time + (i>>1) + 600;
			le->lifeRate = 1.0 / (le->endTime - le->startTime);

			re->shaderTime = cg.time / 1000.0f;
			re->reType = RT_SPRITE;
			re->radius = 1.1f;
			re->customShader = cgs.media.railRingsShader;

			re->shaderRGBA[0] = ci->color2[0] * 255;
			re->shaderRGBA[1] = ci->color2[1] * 255;
			re->shaderRGBA[2] = ci->color2[2] * 255;
			re->shaderRGBA[3] = 255;

			le->color[0] = ci->color2[0] * 0.75;
			le->color[1] = ci->color2[1] * 0.75;
			le->color[2] = ci->color2[2] * 0.75;
			le->color[3] = 1.0f;

			le->pos.trType = TR_LINEAR;
			le->pos.trTime = cg.time;

			VectorCopy( move, move2);
			if (cg_ratRail.integer) {
				VectorMA(move2, cg_ratRailRadius.value , axis[j], move2);
			} else {
				VectorMA(move2, RAIL_RADIUS , axis[j], move2);
			}
			VectorCopy(move2, le->pos.trBase);

			if (cg_ratRail.integer) {
				le->pos.trDelta[0] = axis[j][0]*4;
				le->pos.trDelta[1] = axis[j][1]*4;
				le->pos.trDelta[2] = axis[j][2]*4;
			} else {
				le->pos.trDelta[0] = axis[j][0]*6;
				le->pos.trDelta[1] = axis[j][1]*6;
				le->pos.trDelta[2] = axis[j][2]*6;
			}
		}

		VectorAdd (move, vec, move);

		j = (j + RAIL_ROTATION) % 36;
	}
}

void CG_RailSpiral2(clientInfo_t *ci, vec3_t start, vec3_t end) {
	vec3_t axis[36], move, move2, vec, temp, last;
	trajectory_t lastTraj;
	float  len;
	int    i, j, skip, k;
	localEntity_t *le;
	refEntity_t   *re;

#define RAIL2_ROTATION 1
#define RAIL2_SPACING  5

	VectorCopy (start, move);
	VectorSubtract (end, start, vec);
	len = VectorNormalize (vec);
	PerpendicularVector(temp, vec);
	for (i = 0 ; i < 36; i++)
	{
		RotatePointAroundVector(axis[i], vec, temp, i * 10);//banshee 2.4 was 10
	}

	VectorMA(move, 20, vec, move);
	VectorScale (vec, RAIL2_SPACING, vec);

	skip = -1;
 
	j = 18;
	VectorCopy(start, last);
	memset(&lastTraj, 0, sizeof(lastTraj));
	k = 0;
	for (i = 0; i < len; i += RAIL2_SPACING)
	{
		if (i != skip)
		{
			trajectory_t traj;
			skip = i + RAIL2_SPACING;

			VectorCopy( move, move2);
			VectorMA(move2, cg_ratRailRadius.value, axis[j], move2);

			traj.trType = TR_LINEAR;
			traj.trTime = cg.time;
			VectorCopy(move2, traj.trBase);
			traj.trDelta[0] = axis[j][0]*6;
			traj.trDelta[1] = axis[j][1]*6;
			traj.trDelta[2] = axis[j][2]*6;

			if (i <= RAIL2_SPACING) {
				VectorCopy(move2, last);
				memcpy(&lastTraj, &traj, sizeof(lastTraj));
				continue;
			}


			le = CG_AllocLocalEntity();
			re = &le->refEntity;

			le->leType = LE_FADE_RGB;
			le->startTime = cg.time;
			le->endTime = cg.time + 800;
			le->lifeRate = 1.0 / (le->endTime - le->startTime);

			re->shaderTime = cg.time / 1000.0f;
			if (cg_ratRailBeefy.integer) {
				re->reType = RT_LIGHTNING;
			} else {
				re->reType = RT_RAIL_CORE;
			}

			re->customShader = cgs.media.ratRailSpiralShaders[(k++) % NUM_RAILSPIRALSHADERS];

			re->shaderRGBA[0] = ci->color2[0] * 255;
			re->shaderRGBA[1] = ci->color2[1] * 255;
			re->shaderRGBA[2] = ci->color2[2] * 255;

			re->shaderRGBA[3] = 255;

			le->color[0] = ci->color2[0] * 0.75;
			le->color[1] = ci->color2[1] * 0.75;
			le->color[2] = ci->color2[2] * 0.75;

			le->color[3] = 1.0f;

			AxisClear( re->axis );

			if (cg_ratRailBeefy.integer) {
				// for RT_LIGHTNING, these must be reversed
				VectorCopy(move2, re->oldorigin);
				VectorCopy(last, re->origin);

				memcpy(&le->pos2, &traj, sizeof(le->pos2));
				memcpy(&le->pos, &lastTraj, sizeof(le->pos));
			} else {
				VectorCopy(move2, re->origin);
				VectorCopy(last, re->oldorigin);

				memcpy(&le->pos, &traj, sizeof(le->pos));
				memcpy(&le->pos2, &lastTraj, sizeof(le->pos2));
			}


			VectorCopy(move2, last);
			memcpy(&lastTraj, &traj, sizeof(lastTraj));

			le->leFlags = LEF_PUFF_DONT_SCALE | LEF_FADE_RGB | LEF_MOVE_OLDORIGIN;
			le->leType = LE_MOVE_SCALE_FADE;
		}

		VectorAdd (move, vec, move);

		j = (j + RAIL2_ROTATION) % 36;
	}
}

#define RAIL3_SPIRALLENGTH 180
#define RAIL3_NUMROT	6
void CG_RailSpiral3(clientInfo_t *ci, vec3_t start, vec3_t end) {
	vec3_t rotaxis[RAIL3_NUMROT];
	vec3_t rotaxis2[RAIL3_NUMROT];
	vec3_t second;
	vec3_t direction;
	vec3_t s;
	localEntity_t *le;
	refEntity_t   *re;
	float l, len, remaining, tubelength;
	int i, numTubes;

	VectorSubtract(end, start, direction);

	// create other 2 axies
	len = VectorNormalize(direction);
	//MakeNormalVectors(direction, axis[1], axis[2]);
	PerpendicularVector(second, direction);
	for (i = 0 ; i < RAIL3_NUMROT; i++)
	{
		RotatePointAroundVector(rotaxis[i], direction, second, i * 360.0/RAIL3_NUMROT);
		CrossProduct(direction, rotaxis[i], rotaxis2[i]);
		VectorScale(rotaxis[i], 10, rotaxis[i]);
		VectorScale(rotaxis2[i], 10, rotaxis2[i]);
	}
	
	numTubes = len/(float)RAIL3_SPIRALLENGTH;
	if (numTubes < 1) {
		numTubes = 1;
	}
	tubelength = len/(float)numTubes;

	VectorScale(direction, tubelength, direction);

	VectorCopy(start, s);
	i = 0;
	for (l = 0; l < len; l += tubelength) {

		remaining = (len - l)/(float)RAIL3_SPIRALLENGTH;
		if (remaining < 0.1) {
			// don't draw very short spirals at all
			return;
		}

		le = CG_AllocLocalEntity();
		re = &le->refEntity;

		le->leType = LE_RAILTUBE;
		le->startTime = cg.time;
		le->endTime = cg.time + 800;
		le->lifeRate = 1.0 / (le->endTime - le->startTime);

		re->shaderTime = cg.time / 1000.0f;

		re->shaderRGBA[0] = ci->color2[0] * 255;
		re->shaderRGBA[1] = ci->color2[1] * 255;
		re->shaderRGBA[2] = ci->color2[2] * 255;

		re->shaderRGBA[3] = 255;

		le->color[0] = ci->color2[0] * 0.75;
		le->color[1] = ci->color2[1] * 0.75;
		le->color[2] = ci->color2[2] * 0.75;

		le->color[3] = 1.0f;


		re->nonNormalizedAxes = qtrue;

		VectorCopy(direction, re->axis[0]);
		VectorCopy(rotaxis[i % RAIL3_NUMROT], re->axis[1]);
		VectorCopy(rotaxis2[i % RAIL3_NUMROT], re->axis[2]);

		// use scaled shader for short tubes
		re->customShader = cgs.media.ratRailTubeShader100;
		if (remaining < 0.5) {
			re->customShader = cgs.media.ratRailTubeShader50;
		}

		re->reType = RT_MODEL;
		re->rotation = 0;
		re->hModel = cgs.media.ratRailSpiralModel;
		re->renderfx = RF_NOSHADOW;

		VectorCopy(s, re->origin);
		VectorAdd(s, direction, s);
		++i;
	}

}

/*
==========================
CG_RailTrail
==========================
*/
void CG_RailTrail (clientInfo_t *ci, vec3_t start, vec3_t end, qboolean predicted) {
    localEntity_t *le;
    refEntity_t *re;
    byte color[4];
    int i;
    if(cg_effectOpacity[OVA_OPACITY_RAIL]<=0)return;
    OVA_OwnerColor((int)(ci-cgs.clientinfo),color);
    le=CG_AllocLocalEntity();
    re=&le->refEntity;
    le->leType=LE_FADE_RGB;
    le->startTime=cg.time;
    le->endTime=cg.time+MAX(300,cg_railTrailTime.integer);
    le->lifeRate=1.0f/(le->endTime-le->startTime);
    re->reType=RT_RAIL_CORE; /* OVA114: one quad, not four additive crossed quads. */
    re->radius=cg_railBaseWidth.value*CG_RaceActorVisualScale((int)(ci-cgs.clientinfo))*cg_effectScale[OVA_OPACITY_RAIL];
    re->customShader=cgs.media.ovaRailBeamShader;
    VectorCopy(start,re->origin);
    VectorCopy(end,re->oldorigin);
    CG_TrackRailTrail(le,(int)(ci-cgs.clientinfo),predicted);
    for(i=0;i<3;i++) { re->shaderRGBA[i]=color[i]; le->color[i]=color[i]/255.0f; }
    re->shaderRGBA[3]=128;
    le->color[3]=128.0f/255.0f;
    AxisClear(re->axis);
}

/*
==========================
CG_RatRocketTrail
==========================
*/
static void CG_RatRocketTrail( centity_t *ent, const weaponInfo_t *wi ) {
	int		step;
	vec3_t	origin, lastPos;
	int		t;
	int		startTime, contents;
	int		lastContents;
	entityState_t	*es;
	vec3_t	up;
	localEntity_t	*smoke;
	int currentTime;

	if ( cg_noProjectileTrail.integer ) {
		return;
	}

	up[0] = 0;
	up[1] = 0;
	up[2] = 0;

	step = cg_ratRocketTrailStep.integer;

	es = &ent->currentState;
	startTime = ent->trailTime;
	t = step * ( (startTime + step) / step );

	// if missile exploded, only draw trail to position of explosion
	if (es->time2 > 0) {
		currentTime = es->time2;
	} else if (cg_delagProjectileTrail.integer) {
		currentTime = cg.time + MAX(CG_ProjectileNudgeTimeshift(ent)-10, 0);
	} else {
		currentTime = cg.time;
	}

	// if object (e.g. grenade) is stationary, don't toss up smoke
	if ( es->pos.trType == TR_STATIONARY ) {
		ent->trailTime = currentTime;
		return;
	}

	BG_EvaluateTrajectory( &es->pos, startTime, lastPos );
	lastContents = CG_PointContents( lastPos, -1 );

	ent->trailTime = currentTime;

	for ( ; t <= ent->trailTime; t += step ) {
		BG_EvaluateTrajectory( &es->pos, t, origin );
		contents = CG_PointContents( origin, -1 );
		if ( t > startTime && (contents & lastContents & CONTENTS_WATER) ) {
			CG_BubbleTrail( lastPos, origin, 8 );
			continue;
		}
		if ( contents & ( CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA ) ) {
			continue;
		}

		smoke = CG_SmokePuff( origin, up, 
					  cg_ratRocketTrailRadius.value,
					  0.9, 0.9, 0.9, cg_ratRocketTrailAlpha.value,
					  wi->wiTrailTime*cg_ratRocketTrailTime.value, 
					  t,
					  0,
					  LEF_PUFF_DONT_SCALE, 
					  cgs.media.smokePuffShader );
		// use the optimized local entity add
		smoke->leType = LE_SCALE_FADE;
	}

}


#if 0
/*
==========================
CG_OldRocketTrail	(for the crappy old rocket trail.)
==========================
*/
static void CG_OldRocketTrail( centity_t *ent, const weaponInfo_t *wi ) {
	int		step;
	vec3_t	origin, lastPos;
	int		t;
	int		startTime, contents;
	int		lastContents;
	entityState_t	*es;
	vec3_t	up;
	localEntity_t	*smoke;

	if ( cg_noProjectileTrail.integer ) {
		return;
	}

	up[0] = 0;
	up[1] = 0;
	up[2] = 0;

	step = 50;

	es = &ent->currentState;
	startTime = ent->trailTime;
	t = step * ( (startTime + step) / step );

	BG_EvaluateTrajectory( &es->pos, cg.time, origin );
	contents = CG_PointContents( origin, -1 );

	// if object (e.g. grenade) is stationary, don't toss up smoke
	if ( es->pos.trType == TR_STATIONARY ) {
		ent->trailTime = cg.time;
		return;
	}

	BG_EvaluateTrajectory( &es->pos, ent->trailTime, lastPos );
	lastContents = CG_PointContents( lastPos, -1 );

	ent->trailTime = cg.time;

	if ( contents & ( CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA ) ) {
		if ( contents & lastContents & CONTENTS_WATER ) {
			CG_BubbleTrail( lastPos, origin, 8 );
		}
		return;
	}

	for ( ; t <= ent->trailTime ; t += step ) {
		BG_EvaluateTrajectory( &es->pos, t, lastPos );

		smoke = CG_SmokePuff( lastPos, up, 
					  wi->trailRadius, 
					  1, 1, 1, 0.33f,
					  wi->wiTrailTime, 
					  t,
					  0,
					  0, 
					  cgs.media.smokePuffShader );
		// use the optimized local entity add
		smoke->leType = LE_SCALE_FADE;
	}

}

/*
==========================
CG_LeiSmokeTrail 
==========================
*/

static void CG_LeiSmokeTrail( centity_t *ent, const weaponInfo_t *wi ) {
	int		step;
	vec3_t	origin, lastPos;
	int		t;
	int		startTime, contents;
	int		lastContents;
	entityState_t	*es;
	vec3_t	up;
	localEntity_t	*smoke;
	int		therando;

	if ( cg_noProjectileTrail.integer ) {
		return;
	}

	up[0] = 5 - 10 * crandom();
	up[1] = 5 - 10 * crandom();
	up[2] = 8 - 5 * crandom();

	step = 18;

	es = &ent->currentState;
	startTime = ent->trailTime;
	t = step * ( (startTime + step) / step );

	BG_EvaluateTrajectory( &es->pos, cg.time, origin );
	contents = CG_PointContents( origin, -1 );

	// if object (e.g. grenade) is stationary, don't toss up smoke
	if ( es->pos.trType == TR_STATIONARY ) {
		ent->trailTime = cg.time;
		return;
	}

	BG_EvaluateTrajectory( &es->pos, ent->trailTime, lastPos );
	lastContents = CG_PointContents( lastPos, -1 );

	ent->trailTime = cg.time;

	if ( contents & ( CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA ) ) {
		if ( contents & lastContents & CONTENTS_WATER ) {
			CG_BubbleTrail( lastPos, origin, 8 );
		}
		return;
	}

	for ( ; t <= ent->trailTime ; t += step ) {
		BG_EvaluateTrajectory( &es->pos, t, lastPos );
		therando = crandom() * 4;
		
	if (therando == 3)		smoke = CG_SmokePuff( lastPos, up, 27, 1, 1, 1, 0.9f, wi->wiTrailTime,  t, 0, 0,  cgs.media.lsmkShader1 );
	else if (therando == 1)		smoke = CG_SmokePuff( lastPos, up, 27, 1, 1, 1, 0.9f, wi->wiTrailTime,  t, 0, 0,  cgs.media.lsmkShader2 );
	else	if (therando == 2)	smoke = CG_SmokePuff( lastPos, up, 27, 1, 1, 1, 0.9f, wi->wiTrailTime,  t, 0, 0,  cgs.media.lsmkShader3 );
	else				smoke = CG_SmokePuff( lastPos, up, 27, 1, 1, 1, 0.9f, wi->wiTrailTime,  t, 0, 0,  cgs.media.lsmkShader4 );
		// use the optimized local entity add
		smoke->leType = LE_MOVE_SCALE_FADE;
		//smoke->trType = TR_GRAVITY;
	}

}

static void CG_LeiPlasmaTrail( centity_t *ent, const weaponInfo_t *wi ) {
	int		step;
	vec3_t	origin, lastPos;
	int		t;
	int		startTime, contents;
	entityState_t	*es;
	vec3_t	up;
	localEntity_t	*smoke;

	if ( cg_noProjectileTrail.integer ) {
		return;
	}

	up[0] = 0;
	up[1] = 0;
	up[2] = 0;

	step = 16;

	es = &ent->currentState;
	startTime = ent->trailTime;
	t = step * ( (startTime + step) / step );

	BG_EvaluateTrajectory( &es->pos, cg.time, origin );
	contents = CG_PointContents( origin, -1 );

	// if object (e.g. grenade) is stationary, don't toss up smoke
	if ( es->pos.trType == TR_STATIONARY ) {
		ent->trailTime = cg.time;
		return;
	}

	BG_EvaluateTrajectory( &es->pos, ent->trailTime, lastPos );

	ent->trailTime = cg.time;

	if ( contents & ( CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA ) ) {
		return;
	}

	for ( ; t <= ent->trailTime ; t += step ) {
		BG_EvaluateTrajectory( &es->pos, t, lastPos );

		smoke = CG_SmokePuff( lastPos, up, 27, 1, 1, 1, 0.9f, wi->wiTrailTime,  t, 0, 0,  cgs.media.lsmkShader1 );
		// use the optimized local entity add
		smoke->leType = LE_SCALE_FADE;
		//smoke->trType = TR_GRAVITY;
	}

}
#endif 


//#ifdef MISSIONPACK
/*
==========================
CG_NailTrail
==========================
*/
static void CG_NailTrail( centity_t *ent, const weaponInfo_t *wi ) {
	int		step;
	vec3_t	origin, lastPos;
	int		t;
	int		startTime, contents;
	int		lastContents;
	entityState_t	*es;
	vec3_t	up;
	localEntity_t	*smoke;
	int currentTime;

	if ( cg_noProjectileTrail.integer ) {
		return;
	}


	up[0] = 0;
	up[1] = 0;
	up[2] = 0;

	step = 50;

	es = &ent->currentState;
	startTime = ent->trailTime;
	t = step * ( (startTime + step) / step );

	// if missile exploded, only draw trail to position of explosion
	if (es->time2 > 0) {
		currentTime = es->time2;
	} else if (cg_delagProjectileTrail.integer) {
		currentTime = cg.time + MAX(CG_ProjectileNudgeTimeshift(ent)-10, 0);
	} else {
		currentTime = cg.time;
	}

	// if object (e.g. grenade) is stationary, don't toss up smoke
	if ( es->pos.trType == TR_STATIONARY ) {
		ent->trailTime = currentTime;
		return;
	}

	BG_EvaluateTrajectory( &es->pos, startTime, lastPos );
	lastContents = CG_PointContents( lastPos, -1 );

	ent->trailTime = currentTime;

	for ( ; t <= ent->trailTime ; t += step ) {
		BG_EvaluateTrajectory( &es->pos, t, origin );
		contents = CG_PointContents( origin, -1 );
		if ( t > startTime && (contents & lastContents & CONTENTS_WATER) ) {
			CG_BubbleTrail( lastPos, origin, 8 );
			continue;
		}
		if ( contents & ( CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA ) ) {
			continue;
		}

		smoke = CG_SmokePuff( origin, up, 
					  wi->trailRadius, 
					  1, 1, 1, 0.33f,
					  wi->wiTrailTime, 
					  t,
					  0,
					  0, 
					  cgs.media.nailPuffShader );
		// use the optimized local entity add
		smoke->leType = LE_SCALE_FADE;
	}

}
//#endif

/*
==========================
CG_RatPlasmaTrail
==========================
*/
static void CG_RatPlasmaTrail( centity_t *ent, const weaponInfo_t *wi ) {
	vec3_t 		origin;
	int		step;
	int		t;
	int		startTime, contents;
	entityState_t	*es;
	vec3_t	up;
	localEntity_t	*smoke;
	int currentTime;

	if ( cg_noProjectileTrail.integer ) {
		return;
	}

	es = &ent->currentState;
	// if missile exploded, only draw trail to position of explosion
	if (es->time2 > 0) {
		currentTime = es->time2;
	} else if (cg_delagProjectileTrail.integer) {
		currentTime = cg.time + MAX(CG_ProjectileNudgeTimeshift(ent)-10, 0);
	} else {
		currentTime = cg.time;
	}

	startTime = ent->trailTime;
	ent->trailTime = currentTime;
    if (cg_effectOpacity[OVA_OPACITY_PLASMA] <= 0 || es->pos.trType == TR_STATIONARY) {
        return;
    }

    VectorClear(up);
    step = cg_ratPlasmaTrailStep.integer;
    t = step * ( (startTime + step) / step );
	for ( ; t <= ent->trailTime ; t += step ) {
		BG_EvaluateTrajectory( &es->pos, t, origin );
		contents = CG_PointContents( origin, -1 );
		if ( contents & ( CONTENTS_SLIME | CONTENTS_LAVA ) ) {
			continue;
		}

		smoke = CG_SmokePuff( origin, up, 
					  5,
					  1, 1, 1, 
					  cg_ratPlasmaTrailAlpha.value,
					  cg_ratPlasmaTrailTime.value, 
					  t,
					  0,
					  LEF_PUFF_DONT_SCALE|LEF_OVA_OPACITY_PLASMA,
					  cgs.media.plasmaTrailShader );
		// use the optimized local entity add
		smoke->leType = LE_SCALE_FADE;
	}

}

#if 0
/*
==========================
CG_NailTrail
==========================
*/
static void CG_OldPlasmaTrail( centity_t *cent, const weaponInfo_t *wi ) {
	localEntity_t	*le;
	refEntity_t		*re;
	entityState_t	*es;
	vec3_t			velocity, xvelocity, origin;
	vec3_t			offset, xoffset;
	vec3_t			v[3];

	float	waterScale = 1.0f;

	if ( cg_noProjectileTrail.integer || cg_oldPlasma.integer ) {
		return;
	}

	es = &cent->currentState;

	BG_EvaluateTrajectory( &es->pos, cg.time, origin );

	le = CG_AllocLocalEntity();
	re = &le->refEntity;

	velocity[0] = 60 - 120 * crandom();
	velocity[1] = 40 - 80 * crandom();
	velocity[2] = 100 - 200 * crandom();

	le->leType = LE_MOVE_SCALE_FADE;
	le->leFlags = LEF_TUMBLE;
	le->leBounceSoundType = LEBS_NONE;
	le->leMarkType = LEMT_NONE;

	le->startTime = cg.time;
	le->endTime = le->startTime + 600;

	le->pos.trType = TR_GRAVITY;
	le->pos.trTime = cg.time;

	AnglesToAxis( cent->lerpAngles, v );

	offset[0] = 2;
	offset[1] = 2;
	offset[2] = 2;

	xoffset[0] = offset[0] * v[0][0] + offset[1] * v[1][0] + offset[2] * v[2][0];
	xoffset[1] = offset[0] * v[0][1] + offset[1] * v[1][1] + offset[2] * v[2][1];
	xoffset[2] = offset[0] * v[0][2] + offset[1] * v[1][2] + offset[2] * v[2][2];

	VectorAdd( origin, xoffset, re->origin );
	VectorCopy( re->origin, le->pos.trBase );

	if ( CG_PointContents( re->origin, -1 ) & CONTENTS_WATER ) {
		waterScale = 0.10f;
	}

	xvelocity[0] = velocity[0] * v[0][0] + velocity[1] * v[1][0] + velocity[2] * v[2][0];
	xvelocity[1] = velocity[0] * v[0][1] + velocity[1] * v[1][1] + velocity[2] * v[2][1];
	xvelocity[2] = velocity[0] * v[0][2] + velocity[1] * v[1][2] + velocity[2] * v[2][2];
	VectorScale( xvelocity, waterScale, le->pos.trDelta );

	AxisCopy( axisDefault, re->axis );
    re->shaderTime = cg.time / 1000.0f;
    re->reType = RT_SPRITE;
    re->radius = 0.25f;
	re->customShader = cgs.media.railRingsShader;
	le->bounceFactor = 0.3f;


    re->shaderRGBA[0] = wi->flashDlightColor[0] * 63;
    re->shaderRGBA[1] = wi->flashDlightColor[1] * 63;
    re->shaderRGBA[2] = wi->flashDlightColor[2] * 63;
    re->shaderRGBA[3] = 63;

    le->color[0] = wi->flashDlightColor[0] * 0.2;
    le->color[1] = wi->flashDlightColor[1] * 0.2;
    le->color[2] = wi->flashDlightColor[2] * 0.2;
    le->color[3] = 0.25f;

	le->angles.trType = TR_LINEAR;
	le->angles.trTime = cg.time;
	le->angles.trBase[0] = rand()&31;
	le->angles.trBase[1] = rand()&31;
	le->angles.trBase[2] = rand()&31;
	le->angles.trDelta[0] = 1;
	le->angles.trDelta[1] = 0.5;
	le->angles.trDelta[2] = 0;

}
#endif

/*
==========================
CG_GrappleTrail
==========================
*/
void CG_GrappleTrail( centity_t *ent, const weaponInfo_t *wi ) {
	vec3_t	origin;
	entityState_t	*es;
	vec3_t			forward, up;
	refEntity_t		beam;

	es = &ent->currentState;

	BG_EvaluateTrajectory( &es->pos, cg.time, origin );
	ent->trailTime = cg.time;

	memset( &beam, 0, sizeof( beam ) );
	//FIXME adjust for muzzle position
	VectorCopy ( cg_entities[ ent->currentState.otherEntityNum ].lerpOrigin, beam.origin );
	beam.origin[2] += 26;
	AngleVectors( cg_entities[ ent->currentState.otherEntityNum ].lerpAngles, forward, NULL, up );
	VectorMA( beam.origin, -6, up, beam.origin );
	VectorCopy( origin, beam.oldorigin );

	if (Distance( beam.origin, beam.oldorigin ) < 64 )
		return; // Don't draw if close

	beam.reType = RT_RAIL_CORE;
	beam.customShader = cgs.media.grappleShader;

	AxisClear( beam.axis );
	beam.shaderRGBA[0] = 0xff;
	beam.shaderRGBA[1] = 0xff;
	beam.shaderRGBA[2] = 0xff;
	beam.shaderRGBA[3] = 0xff;
	trap_R_AddRefEntityToScene( &beam );
}

#include "ova_missile_trail_window.h"
#include "ova_fire_missile_trail.inc"

/* Hold the emission cursor in render time so switching effects cannot
 * backfill a trail while the effect was disabled. */
static void CG_OVAMissileTrail( centity_t *ent, int mode, qboolean grenade ) {
	const trajectory_t *trajectory = &ent->currentState.pos;
	const qboolean thin = mode == 2;
	const int previous = ent->trailTime;
	int impact = ent->currentState.time2;
	int sample, step, start, end, samples;
	vec3_t point, drift;
	float visualScale, opacity;

	ent->trailTime = cg.time;
	if ( !mode || trajectory->trType == TR_STATIONARY ) return;
	if (mode != 3 && (previous >= cg.time || (impact > 0 && previous >= impact))) return;
	opacity = mode == 3 ? Com_Clamp(0.0f, 1.0f, cg_ovaFireTrailOpacity.value * 0.01f) :
		thin ? Com_Clamp(0.0f, 1.0f, cg_ovaThinTrailOpacity.value / 100.0f) : 1.0f;
	if (opacity <= 0.0f) return;
	if (impact > trajectory->trTime && impact > 0 && cgs.sv_fps > 0) {
		const int begin = MAX(trajectory->trTime, impact - 1000 / cgs.sv_fps);
		vec3_t before, after;
		BG_EvaluateTrajectory(trajectory, begin, before);
		BG_EvaluateTrajectory(trajectory, impact, after);
		impact = OVA_MissileTrailImpactTime(begin, impact, before, after, ent->currentState.origin2);
		if (impact <= 0) impact = 1;
	}
	if (mode == 3) {
		if (!impact && (ent->missileStatus.missileFlags & MF_EXPLODED))
			impact = cg.time;
		CG_TrackFireMissileTrail(ent, grenade, impact);
		return;
	}
	visualScale = CG_RaceActorVisualScale(CG_MissileOwner(ent));
	step = grenade ? 55 : 30;
	samples = 4;
	if (thin) {
		vec3_t velocity;
		if (!cgs.media.ovaThinTrailShader) {
			cgs.media.ovaThinTrailShader = trap_R_RegisterShader("ova/weapon/thin_missile_trail");
		}
		BG_EvaluateTrajectoryDelta(trajectory, cg.time, velocity);
		/* Keep the distance between puffs below their visible diameter at Race scale.
		 * A time budget preserves low-FPS continuity while bounding stall recovery. */
		step = OVA_ThinMissileTrailStep(VectorLength(velocity), visualScale, grenade);
		samples = (40 + step - 1) / step;
	}
	if ( !OVA_MissileTrailWindow(cg.time, previous, trajectory->trTime,
		impact, step, samples, &start, &end) ) return;

	for ( sample = start; sample <= end; sample += step ) {
		BG_EvaluateTrajectory( trajectory, sample, point );
		if ( CG_PointContents( point, -1 ) & ( CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA ) ) continue;
		BG_EvaluateTrajectoryDelta( trajectory, sample, drift );
		if (thin) {
			VectorScale(drift, -0.004f, drift);
			drift[2] += 4.0f;
			CG_SmokePuff(point, drift, (grenade ? 2.6f : 3.2f) * visualScale,
				0.22f, 0.24f, 0.27f, 0.38f * opacity, grenade ? 410 : 480,
				sample, 0, 0, cgs.media.ovaThinTrailShader);
			continue;
		}
		VectorScale( drift, grenade ? -0.04f : -0.025f, drift );
		drift[2] += grenade ? 14 : 7;
        if(cg_modernWeaponEffects.integer) {
            localEntity_t *puff;
            float phase=(sample&65535)*.01725728f+ent->currentState.number;
            drift[0]+=7.f*sin(phase);
            drift[1]+=6.f*cos(phase);
            drift[2]+=4.f+3.f*sin(phase*2.f);
            puff=CG_SmokePuff(point,drift,(grenade?3.f:4.5f)*visualScale,.55f,.48f,.42f,grenade?.27f:.34f,
                         grenade?530:610,sample,0,0,cgs.media.smokePuffShader);
            if(puff) puff->refEntity.renderfx|=RF_OVA_TRAIL_SMOKE;
            continue;
        }
		CG_SmokePuff( point, drift, (grenade ? 3.0f : 4.5f) * visualScale,
			grenade ? 0.72f : 0.92f, grenade ? 0.74f : 0.64f, grenade ? 0.70f : 0.38f,
			grenade ? 0.27f : 0.34f, grenade ? 530 : 610, sample, 0, 0, cgs.media.smokePuffShader );
	}
}

static void CG_RocketTrail( centity_t *ent, const weaponInfo_t *wi ) {
	(void)wi;
	CG_OVAMissileTrail( ent, cg_ovaMissileTrail.integer, qfalse );
}

static void CG_PlasmaTrail( centity_t *ent, const weaponInfo_t *wi ) {

	if (cg_ratPlasmaTrail.integer) {
		CG_RatPlasmaTrail(ent, wi);
	}
	// these aren't delagged correctly (yet)

#if 0
       	else if (cg_leiEnhancement.integer) {
		CG_LeiPlasmaTrail( ent, wi );
	}
	else
	{	
		CG_OldPlasmaTrail( ent, wi );
	}
#endif
}


static void CG_GrenadeTrail( centity_t *ent, const weaponInfo_t *wi ) {
	(void)wi;
	CG_OVAMissileTrail( ent, cg_ovaMissileTrail.integer, qtrue );
}

#include "../qcommon/ova_asset_routing.inc"


/* Match sound extension to the selected QL provider before using OA fallback. */
#include "ova_sound_routing.inc"

void CG_ResetAssetSounds(void) {
    OVA_ResetAssetSounds();
}

static sfxHandle_t OVA_AttributedSound(sfxHandle_t sound, int actor) {
    const clientInfo_t *ci;
    if (!ovaSoundQL || !sound) return sound;
    ci = actor >= 0 && actor < MAX_CLIENTS ? &cgs.clientinfo[actor] : NULL;
    return OVA_ActorSound(sound, ci && ci->infoValid ? ci->ovaQLWeaponProvider : qtrue);
}

/* Shared QVM/native playback boundary, preloaded handles only. */
void trap_S_StartSoundRaw(vec3_t origin, int entityNum, int entchannel, sfxHandle_t sfx);
void CG_StartActorSound(vec3_t origin, int emitter, int channel, sfxHandle_t sound, int actor) {
    sfxHandle_t resolved = OVA_AttributedSound(sound, actor);
    if (!resolved) return;
    if (cg_debugEvents.integer && channel == CHAN_WEAPON && ovaSoundQL) {
        ovaSoundRoute_t *route = OVA_SoundRoute(sound);
        if (route && route->key)
            CG_Printf("OVA weapon sound actor=%i provider=%s handle=%i\n",
                      actor, resolved == route->ql ? "ql" : "oa", resolved);
    }
    trap_S_StartSoundRaw(origin, emitter, channel, resolved);
}
void trap_S_StartSound(vec3_t origin, int entityNum, int entchannel, sfxHandle_t sfx) {
    CG_StartActorSound(origin, entityNum, entchannel, sfx, entityNum);
}
void trap_S_StartLocalSoundRaw(sfxHandle_t sfx, int channelNum);
void CG_StartAppearanceSound(sfxHandle_t sound, int channel, const clientInfo_t *appearance) {
    sfxHandle_t resolved = OVA_ActorSound(sound, appearance->ovaQLWeaponProvider);
    if (resolved) trap_S_StartLocalSoundRaw(resolved, channel);
}
void trap_S_StartLocalSound(sfxHandle_t sfx, int channelNum) {
    sfxHandle_t resolved = OVA_AttributedSound(sfx, cg.clientNum);
    if (resolved) trap_S_StartLocalSoundRaw(resolved, channelNum);
}
void trap_S_AddLoopingSoundRaw(int entityNum, const vec3_t origin, const vec3_t velocity, sfxHandle_t sfx);
void CG_LoopActorSound(int emitter, const vec3_t origin, const vec3_t velocity, sfxHandle_t sound, int actor) {
    sfxHandle_t resolved = OVA_AttributedSound(sound, actor);
    if (resolved) trap_S_AddLoopingSoundRaw(emitter, origin, velocity, resolved);
}
void trap_S_AddLoopingSound(int entityNum, const vec3_t origin, const vec3_t velocity, sfxHandle_t sfx) {
    CG_LoopActorSound(entityNum, origin, velocity, sfx, entityNum);
}
void trap_S_AddRealLoopingSoundRaw(int entityNum, const vec3_t origin, const vec3_t velocity, sfxHandle_t sfx);
void trap_S_AddRealLoopingSound(int entityNum, const vec3_t origin, const vec3_t velocity, sfxHandle_t sfx) {
    sfxHandle_t resolved = OVA_AttributedSound(sfx, entityNum);
    if (resolved) trap_S_AddRealLoopingSoundRaw(entityNum, origin, velocity, resolved);
}

sfxHandle_t CG_RegisterRailFireSound(void) {
return OVA_RegisterSelectedSound( "sound/weapons/railgun/railgf1a.wav", qfalse ); /* OPENVAMPARENA_RUNTIME24_NATIVE_RAIL_SOUND */
}


/*
=================
CG_RegisterWeapon

The server says this item is used on this level
=================
*/
void CG_UpdateLightningStyle(void) {
    unsigned int style=(unsigned int)cg_lightningStyle.integer;
    cgs.media.lightningShader=cgs.media.lightningStyles[style<6?style:0];
}

/* Resolve fixed weapon audio during map loading, including weapons a
 * server can grant after the initial item list has been sent. */
void CG_RegisterWeaponSounds( void ) {
	int weaponNum;
	for ( weaponNum = WP_NONE + 1; weaponNum < WP_NUM_WEAPONS; weaponNum++ ) {
		weaponInfo_t *weaponInfo = &cg_weapons[weaponNum];
		switch ( weaponNum ) {
		case WP_GAUNTLET:
			weaponInfo->firingSound = OVA_RegisterSelectedSound( "sound/weapons/melee/fstrun.wav", qfalse );
			weaponInfo->flashSound[0] = OVA_RegisterSelectedSound( "sound/weapons/melee/fstatck.wav", qfalse );
			break;
		case WP_LIGHTNING:
			weaponInfo->firingSound = OVA_RegisterSelectedSound( "sound/weapons/lightning/lg_hum.wav", qfalse );
			weaponInfo->flashSound[0] = OVA_RegisterSelectedSound( "sound/weapons/lightning/lg_fire.wav", qfalse );
			cgs.media.sfx_lghit1 = OVA_RegisterSelectedSound( "sound/weapons/lightning/lg_hit.wav", qfalse );
			cgs.media.sfx_lghit2 = cgs.media.sfx_lghit1;
			cgs.media.sfx_lghit3 = cgs.media.sfx_lghit1;
			break;
		case WP_GRAPPLING_HOOK:
			weaponInfo->flashSound[0] = OVA_RegisterSelectedSound( "sound/weapons/grapple/grapfire.wav", qfalse );
			weaponInfo->missileSound = OVA_RegisterSelectedSound( "sound/weapons/grapple/grappull.wav", qfalse );
			break;
		case WP_CHAINGUN:
			weaponInfo->firingSound = OVA_RegisterSelectedSound( "sound/weapons/vulcan/wvulfire.wav", qfalse );
			weaponInfo->flashSound[0] = OVA_RegisterSelectedSound( "sound/weapons/vulcan/vulcanf1b.wav", qfalse );
			weaponInfo->flashSound[1] = OVA_RegisterSelectedSound( "sound/weapons/vulcan/vulcanf2b.wav", qfalse );
			weaponInfo->flashSound[2] = OVA_RegisterSelectedSound( "sound/weapons/vulcan/vulcanf3b.wav", qfalse );
			weaponInfo->flashSound[3] = OVA_RegisterSelectedSound( "sound/weapons/vulcan/vulcanf4b.wav", qfalse );
			break;
		case WP_MACHINEGUN:
			weaponInfo->flashSound[0] = OVA_RegisterSelectedSound( "sound/weapons/machinegun/machgf1b.wav", qfalse );
			weaponInfo->flashSound[1] = OVA_RegisterSelectedSound( "sound/weapons/machinegun/machgf2b.wav", qfalse );
			weaponInfo->flashSound[2] = OVA_RegisterSelectedSound( "sound/weapons/machinegun/machgf3b.wav", qfalse );
			weaponInfo->flashSound[3] = OVA_RegisterSelectedSound( "sound/weapons/machinegun/machgf4b.wav", qfalse );
			break;
		case WP_SHOTGUN:
			weaponInfo->flashSound[0] = OVA_RegisterSelectedSound( "sound/weapons/shotgun/sshotf1b.wav", qfalse );
			break;
		case WP_ROCKET_LAUNCHER:
			weaponInfo->missileSound = OVA_RegisterSelectedSound( "sound/weapons/rocket/rockfly.wav", qfalse );
			weaponInfo->flashSound[0] = OVA_RegisterSelectedSound( "sound/weapons/rocket/rocklf1a.wav", qfalse );
			break;
		case WP_PROX_LAUNCHER:
			weaponInfo->flashSound[0] = OVA_RegisterSelectedSound( "sound/weapons/proxmine/wstbfire.wav", qfalse );
			break;
		case WP_GRENADE_LAUNCHER:
			weaponInfo->flashSound[0] = OVA_RegisterSelectedSound( "sound/weapons/grenade/grenlf1a.wav", qfalse );
			break;
		case WP_NAILGUN:
			weaponInfo->flashSound[0] = OVA_RegisterSelectedSound( "sound/weapons/nailgun/wnalfire.wav", qfalse );
			break;
		case WP_PLASMAGUN:
			weaponInfo->missileSound = OVA_RegisterSelectedSound( "sound/weapons/plasma/lasfly.wav", qfalse );
			weaponInfo->flashSound[0] = OVA_RegisterSelectedSound( "sound/weapons/plasma/hyprbf1a.wav", qfalse );
			break;
		case WP_RAILGUN:
			weaponInfo->readySound = OVA_RegisterSelectedSound( "sound/weapons/railgun/rg_hum.wav", qfalse );
			weaponInfo->flashSound[0] = cgs.media.sfx_railg;
			break;
		case WP_BFG:
			weaponInfo->readySound = OVA_RegisterSelectedSound( "sound/weapons/bfg/bfg_hum.wav", qfalse );
			weaponInfo->flashSound[0] = OVA_RegisterSelectedSound( "sound/weapons/bfg/bfg_fire.wav", qfalse );
			weaponInfo->missileSound = OVA_RegisterSelectedSound( "sound/weapons/rocket/rockfly.wav", qfalse );
			break;
		default:
			weaponInfo->flashSound[0] = OVA_RegisterSelectedSound( "sound/weapons/rocket/rocklf1a.wav", qfalse );
			break;
		}
	}
}

static void OVA_LoadWeaponGeometry(weaponInfo_t *weaponInfo, const gitem_t *item) {
    char path[MAX_QPATH], worldmodel[MAX_QPATH];
    vec3_t mins, maxs;
    int i;

    weaponInfo->weaponModel = OVA_RegisterWeaponModel(item, worldmodel);
    weaponInfo->qlWeaponModel = !Q_stricmpn(worldmodel, "ova/ql/", 7);
    weaponInfo->ovaWeaponModel = !Q_stricmpn(worldmodel, "models/ova/weapons/", sizeof("models/ova/weapons/") - 1);
    VectorClear(weaponInfo->weaponMidpoint);
    VectorClear(weaponInfo->weaponHalfBounds);
    if (weaponInfo->weaponModel) {
        trap_R_ModelBounds(weaponInfo->weaponModel, mins, maxs);
        for (i = 0; i < 3; i++) {
            weaponInfo->weaponMidpoint[i] = (mins[i] + maxs[i]) * 0.5f;
            weaponInfo->weaponHalfBounds[i] = (maxs[i] - mins[i]) * 0.5f;
        }
    } else {
        CG_Printf("OpenVampArena provider warning: weapon %i model missing: %s\n", item->giTag, worldmodel);
    }

    weaponInfo->flashModel = 0; /* The muzzle effect is shader-driven. */
    COM_StripExtension(worldmodel, path, sizeof(path));
    strcat(path, "_barrel.md3");
    weaponInfo->barrelModel = trap_FS_FOpenFile(path, NULL, FS_READ) > 0 ? trap_R_RegisterModel(path) : 0;

    COM_StripExtension(worldmodel, path, sizeof(path));
    strcat(path, "_hand.md3");
    weaponInfo->handsModel = trap_FS_FOpenFile(path, NULL, FS_READ) > 0 ? trap_R_RegisterModel(path) : 0;

    if (!weaponInfo->handsModel && !weaponInfo->qlWeaponModel) {
        COM_StripExtension(item->world_model[0], path, sizeof(path));
        strcat(path, "_hand.md3");
        weaponInfo->handsModel = trap_FS_FOpenFile(path, NULL, FS_READ) > 0 ? trap_R_RegisterModel(path) : 0;
        if (!weaponInfo->handsModel) {
            weaponInfo->handsModel = trap_R_RegisterModel("models/weapons2/shotgun/shotgun_hand.md3");
        }
    }
}

static vmCvar_t ovaWeaponModelChoices[OVA_WEAPON_MODEL_COUNT];
static vmCvar_t ovaViewWeaponNear;

void CG_RegisterWeaponModelChoices(void) {
    int i;
    trap_Cvar_Register(&ovaViewWeaponNear, "r_znear", "4", 0);
    for (i = 0; i < OVA_WEAPON_MODEL_COUNT; i++) {
        trap_Cvar_Register(&ovaWeaponModelChoices[i], ovaWeaponModelCvars[i], "0", CVAR_ARCHIVE);
    }
}

void CG_UpdateWeaponModels(void) {
    int i;
    trap_Cvar_Update(&ovaViewWeaponNear);
    for (i = 0; i < OVA_WEAPON_MODEL_COUNT; i++) {
        vmCvar_t *choice = &ovaWeaponModelChoices[i];
        int previous = choice->modificationCount;
        weaponInfo_t *weapon = &cg_weapons[i + WP_GAUNTLET];
        trap_Cvar_Update(choice);
        if (choice->modificationCount != previous && weapon->registered) {
            OVA_LoadWeaponGeometry(weapon, weapon->item);
            cg_items[weapon->item - bg_itemlist].models[0] = weapon->weaponModel;
        }
    }
}

void CG_RegisterWeapon( int weaponNum ) {
	weaponInfo_t	*weaponInfo;
	gitem_t			*item, *ammo;
	int i;

	weaponInfo = &cg_weapons[weaponNum];

	if ( weaponNum == 0 ) {
		return;
	}

	if ( weaponInfo->registered ) {
		return;
	}

	weaponInfo->registered = qtrue;

	for ( item = bg_itemlist + 1 ; item->classname ; item++ ) {
		if ( item->giType == IT_WEAPON && item->giTag == weaponNum ) {
			weaponInfo->item = item;
			break;
		}
	}
	if ( !item->classname ) {
		CG_Error( "Couldn't find weapon %i", weaponNum );
	}
	CG_RegisterItemVisuals( item - bg_itemlist );

	OVA_LoadWeaponGeometry(weaponInfo, item);
	weaponInfo->weaponIcon = trap_R_RegisterShader( item->icon );
	weaponInfo->ammoIcon = trap_R_RegisterShader( item->icon );

	for ( ammo = bg_itemlist + 1 ; ammo->classname ; ammo++ ) {
		if ( ammo->giType == IT_AMMO && ammo->giTag == weaponNum ) {
			break;
		}
	}
	if ( ammo->classname && ammo->world_model[0] ) {
		weaponInfo->ammoModel = trap_R_RegisterModel( ammo->world_model[0] );
	}

	weaponInfo->loopFireSound = qfalse;

	switch ( weaponNum ) {
	case WP_GAUNTLET:
		VectorClear( weaponInfo->flashDlightColor );
		break;

	case WP_LIGHTNING:
		MAKERGB( weaponInfo->flashDlightColor, 0.6f, 0.6f, 1.0f );
        {
            static const char *names[6]={"lightningBoltNew","lightningBoltRat1","lightningBoltRat2","lightningBoltRat3","lightningBoltRat4","openvamparena/beamThin"};
            int style;
            for(style=0;style<6;style++)cgs.media.lightningStyles[style]=trap_R_RegisterShader(names[style]);
            if(!cgs.media.lightningStyles[0])cgs.media.lightningStyles[0]=trap_R_RegisterShader("openvamparenaLightningBolt");
            CG_UpdateLightningStyle();
        }
		cgs.media.lightningExplosionModel = trap_R_RegisterModel( "models/weaphits/crackle.md3" );

		break;

	case WP_GRAPPLING_HOOK:
		MAKERGB( weaponInfo->flashDlightColor, 0.6f, 0.6f, 1.0f );
		weaponInfo->missileModel = trap_R_RegisterModel( "models/ammo/hook/hook.md3" );
		weaponInfo->missileTrailFunc = CG_GrappleTrail;
		weaponInfo->missileDlight = 0;
		weaponInfo->wiTrailTime = 2000;
		weaponInfo->trailRadius = 64;
		MAKERGB( weaponInfo->missileDlightColor, 1, 0.75f, 0 );
		cgs.media.grappleShader = trap_R_RegisterShader( "grappleRope");
                //cgs.media.lightningShader = trap_R_RegisterShader( "lightningBoltNew");
		break;

//#ifdef MISSIONPACK
	case WP_CHAINGUN:
		weaponInfo->loopFireSound = qtrue;
		MAKERGB( weaponInfo->flashDlightColor, 1, 1, 0 );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		cgs.media.bulletExplosionShader = trap_R_RegisterShader( "bulletExplosion" );
		break;
//#endif

	case WP_MACHINEGUN:
		MAKERGB( weaponInfo->flashDlightColor, 1, 1, 0 );
		weaponInfo->ejectBrassFunc = CG_MachineGunEjectBrass;
		cgs.media.bulletExplosionShader = trap_R_RegisterShader( "bulletExplosion" );
		break;

	case WP_SHOTGUN:
		MAKERGB( weaponInfo->flashDlightColor, 1, 1, 0 );
		weaponInfo->ejectBrassFunc = CG_ShotgunEjectBrass;
		break;

	case WP_ROCKET_LAUNCHER:
        /* OPENVAMPARENA_RUNTIME109B_CANONICAL_ROCKET:
         * Use the selected provider's projectile. QL flash/flare materials are
         * resolved from the local models.shader through the isolated material
         * namespace. Keep the native exhaust at classic default settings. */
        {
            char mode[16];
            qboolean localQL;
            trap_Cvar_VariableStringBuffer("ova_assetMode",mode,sizeof(mode));
            localQL = !Q_stricmp(mode, "ql");
            weaponInfo->missileModel = trap_R_RegisterModel(localQL ?
                "ova/ql/models/ammo/rocket/rocket.md3" : "models/ammo/rocket/ova/rocket_body.md3");
            weaponInfo->nativeExhaust = localQL;
            if (weaponInfo->missileModel) {
                weaponInfo->missileFireball = trap_R_RegisterShader("ova/weapon/rocket_fireball");
            }
        }
		weaponInfo->missileTrailFunc = CG_RocketTrail;
		weaponInfo->missileDlight = 200;
		weaponInfo->wiTrailTime = 2000;
		weaponInfo->trailRadius = 64;
		
		MAKERGB( weaponInfo->missileDlightColor, 1, 0.75f, 0 );
		MAKERGB( weaponInfo->flashDlightColor, 1, 0.75f, 0 );

		/* OVA global explosion media already registered. */
		break;

//#ifdef MISSIONPACK
	case WP_PROX_LAUNCHER:
		weaponInfo->missileModel = trap_R_RegisterModel( "models/weaphits/proxmine.md3" );
		weaponInfo->missileTrailFunc = CG_GrenadeTrail;
		weaponInfo->wiTrailTime = 700;
		weaponInfo->trailRadius = 32;
		MAKERGB( weaponInfo->flashDlightColor, 1, 0.70f, 0 );
		/* OVA global explosion media already registered. */
		break;
//#endif

	case WP_GRENADE_LAUNCHER:
		weaponInfo->missileModel = trap_R_RegisterModel( "models/openvamparena/grenade/grenade.md3" );
		weaponInfo->missileTrailFunc = CG_GrenadeTrail;
		weaponInfo->wiTrailTime = 700;
		weaponInfo->trailRadius = 32;
		MAKERGB( weaponInfo->flashDlightColor, 1, 0.70f, 0 );
		/* OVA global explosion media already registered. */
		cgs.media.grenadeBrightSkinShader = trap_R_RegisterShader( "models/ammo/grenadecpma" );
		cgs.media.grenadeBrightSkinShaderWhite = trap_R_RegisterShader( "openvamparena/grenadeOwner" );
		cgs.media.grenadeBrightSkinShaderBlue = trap_R_RegisterShader( "models/ammo/grenadeBrightSkinBlue" );
		cgs.media.grenadeBrightSkinShaderRed = trap_R_RegisterShader( "models/ammo/grenadeBrightSkinRed" ); /* OPENVAMPARENA_RUNTIME106_GRENADE_COLOR */
		break;

//#ifdef MISSIONPACK
	case WP_NAILGUN:
		weaponInfo->ejectBrassFunc = CG_NailgunEjectBrass;
		weaponInfo->missileTrailFunc = CG_NailTrail;
//		weaponInfo->missileSound = OVA_RegisterSelectedSound( "sound/weapons/nailgun/wnalflit.wav", qfalse );
		weaponInfo->trailRadius = 16;
		weaponInfo->wiTrailTime = 250;
		weaponInfo->missileModel = trap_R_RegisterModel( "models/weaphits/nail.md3" );
		MAKERGB( weaponInfo->flashDlightColor, 1, 0.75f, 0 );
		break;
//#endif

	case WP_PLASMAGUN:
//		weaponInfo->missileModel = cgs.media.invulnerabilityPowerupModel;
		weaponInfo->missileDlight = 112;
		MAKERGB(weaponInfo->missileDlightColor, 0.20f, 0.57f, 1.0f);
		weaponInfo->missileTrailFunc = CG_PlasmaTrail;
		MAKERGB( weaponInfo->flashDlightColor, 0.6f, 0.6f, 1.0f );
		cgs.media.plasmaExplosionShader = trap_R_RegisterShader( "plasmaExplosion" );
		cgs.media.railRingsShader = trap_R_RegisterShader( "railDisc" );
		break;

	case WP_RAILGUN:
		MAKERGB( weaponInfo->flashDlightColor, 1, 0.5f, 0 );
		cgs.media.railExplosionShader = trap_R_RegisterShader( "railExplosion" );
		cgs.media.railRingsShader = trap_R_RegisterShader( "railDisc" );
		cgs.media.railCoreShader = trap_R_RegisterShader( "railCore" );
		switch (cg_ratRail.integer) {
			case 4:
				cgs.media.ratRailCoreShader = trap_R_RegisterShader( "ratRailCoreFat" );
				cgs.media.ratRailCoreShaderOverlay = trap_R_RegisterShader( "ratRailCoreOverlayFat" );
				break;
			case 1:
				cgs.media.ratRailCoreShader = trap_R_RegisterShader( "ratRailCore" );
				cgs.media.ratRailCoreShaderOverlay = trap_R_RegisterShader( "ratRailCoreOverlay" );
				break;
			case 3:
				cgs.media.ratRailCoreShader = trap_R_RegisterShader( "ratRailCore" );
				cgs.media.ratRailCoreShaderOverlay = trap_R_RegisterShader( "ratRailCoreOverlay" );
				cgs.media.ratRailSpiralModel = trap_R_RegisterModel("models/ammo/rail/railTube.md3");
				cgs.media.ratRailTubeShader100 = trap_R_RegisterShader("railTube100");
				cgs.media.ratRailTubeShader50 = trap_R_RegisterShader("railTube50");
				break;
			case 2:
			default:
				cgs.media.ratRailCoreShader = trap_R_RegisterShader( "ratRailCore" );
				cgs.media.ratRailCoreShaderOverlay = trap_R_RegisterShader( "ratRailCoreOverlay" );
				for (i = 0; i < NUM_RAILSPIRALSHADERS ; ++i) {
					cgs.media.ratRailSpiralShaders[i] = trap_R_RegisterShader( va("ratRailSpiralLightning%i", i) );
				}
				break;
		}
		break;

	case WP_BFG:
		MAKERGB( weaponInfo->flashDlightColor, 1, 0.7f, 1 );
		cgs.media.bfgExplosionShader = trap_R_RegisterShader( "bfgExplosion" );
		weaponInfo->missileModel = trap_R_RegisterModel( "models/weaphits/bfg.md3" );
		break;

	 default:
		MAKERGB( weaponInfo->flashDlightColor, 1, 1, 1 );
		break;
	}
}

/*
=================
CG_RegisterItemVisuals

The server says this item is used on this level
=================
*/
void CG_RegisterItemVisuals( int itemNum ) {
	itemInfo_t		*itemInfo;
	gitem_t			*item;
	char worldmodel[MAX_QPATH];

	if ( itemNum < 0 || itemNum >= bg_numItems ) {
		CG_Error( "CG_RegisterItemVisuals: itemNum %d out of range [0-%d]", itemNum, bg_numItems-1 );
	}

	itemInfo = &cg_items[ itemNum ];
	if ( itemInfo->registered ) {
		return;
	}

	item = &bg_itemlist[ itemNum ];

	memset( itemInfo, 0, sizeof( &itemInfo ) );
	itemInfo->registered = qtrue;

	itemInfo->models[0] = item->giType == IT_WEAPON ? OVA_RegisterWeaponModel( item, worldmodel ) :
		trap_R_RegisterModel( item->world_model[0] );

	itemInfo->icon = trap_R_RegisterShader( item->icon );

	if ( item->giType == IT_WEAPON ) {
		CG_RegisterWeapon( item->giTag );
	}

	//
	// powerups have an accompanying ring or sphere
	//
	if ( item->giType == IT_POWERUP || item->giType == IT_HEALTH || 
		item->giType == IT_ARMOR || item->giType == IT_HOLDABLE ) {
		if ( item->world_model[1] ) {
			itemInfo->models[1] = trap_R_RegisterModel( item->world_model[1] );
		}
	}
}


/*
========================================================================================

VIEW WEAPON

========================================================================================
*/

/*
=================
CG_MapTorsoToWeaponFrame

=================
*/
/* Authored body animations may share frame numbers (OA Liz does).
 * Resolve the semantic torso state before mapping it onto standard hand tags.
 * This does not alter world animation, weapon timing, movement or MG spin. */
static int CG_MapTorsoToWeaponFrame(clientInfo_t *ci,int frame,int animationNumber) {
    int animation=animationNumber & ~ANIM_TOGGLEBIT,index;
    animation_t *anim;
    if(animation!=TORSO_DROP && animation!=TORSO_RAISE &&
       animation!=TORSO_ATTACK && animation!=TORSO_ATTACK2)return 0;
    anim=&ci->animations[animation];index=frame-anim->firstFrame;
    if(index<0 || index>=anim->numFrames)return 0;
    if(animation==TORSO_DROP)return 6+(index<5?index:4);
    if(animation==TORSO_RAISE)return 11+(index<4?index:3);
    return 1+(index<6?index:5);
}


/*
==============
CG_CalculateWeaponPosition
==============
*/
static void CG_CalculateWeaponPosition( vec3_t origin, vec3_t angles ) {
	float	scale;
	int		delta;
	float	fracsin;

	VectorCopy( cg.refdef.vieworg, origin );
	VectorCopy( cg.refdefViewAngles, angles );

	if (cg_drawGun.integer != 1) {
		return;
	}

	// on odd legs, invert some angles
	if ( cg.gunPhase & 1024 ) {
		scale = -cg.xyspeed;
	} else {
		scale = cg.xyspeed;
	}

	// gun angles from bobbing
	angles[ROLL] += scale * cg.gunSwing * 0.005;
	angles[YAW] += scale * cg.gunSwing * 0.01;
	angles[PITCH] += cg.xyspeed * cg.gunSwing * 0.005;

	// drop the weapon when landing
	delta = cg.time - cg.landTime;
	if ( delta < LAND_DEFLECT_TIME ) {
		origin[2] += cg.landChange*0.25 * delta / LAND_DEFLECT_TIME;
	} else if ( delta < LAND_DEFLECT_TIME + LAND_RETURN_TIME ) {
		origin[2] += cg.landChange*0.25 * 
			(LAND_DEFLECT_TIME + LAND_RETURN_TIME - delta) / LAND_RETURN_TIME;
	}

#if 0
	// drop the weapon when stair climbing
	delta = cg.time - cg.stepTime;
	if ( delta < STEP_TIME/2 ) {
		origin[2] -= cg.stepChange*0.25 * delta / (STEP_TIME/2);
	} else if ( delta < STEP_TIME ) {
		origin[2] -= cg.stepChange*0.25 * (STEP_TIME - delta) / (STEP_TIME/2);
	}
#endif

	// idle drift
	scale = cg.xyspeed + 40;
	fracsin = sin( cg.time * 0.001 );
	angles[ROLL] += scale * fracsin * 0.01;
	angles[YAW] += scale * fracsin * 0.01;
	angles[PITCH] += scale * fracsin * 0.01;
}
#include "ova_beta090_view_muzzle.inc"


/*
===============
CG_LightningBolt

Origin will be the exact tag point, which is slightly
different than the muzzle point used for determining hits.
The cent should be the non-predicted cent if it is from the player,
so the endpoint will reflect the simulated strike (lagging the predicted
angle)
===============
*/
#include "ova_beta090_gauntlet_contact.inc"

static void CG_LightningBolt( centity_t *cent, vec3_t origin ) {
	trace_t  trace;
	refEntity_t  beam;
	vec3_t   forward;
	vec3_t   muzzlePoint, endPoint;
    qboolean goreReady;
    const float opacity = cg_effectOpacity[OVA_OPACITY_LIGHTNING];

	if (cent->currentState.weapon != WP_LIGHTNING) {
		return;
	}

    goreReady = OVA_GoreLightningReady(cent);
    if (opacity <= 0 && !goreReady) {
        return;
    }

//unlagged - attack prediction #1
	// if the entity is us, unlagged is on server-side, and we've got it on for the lightning gun
	if ( (cent->currentState.number == cg.predictedPlayerState.clientNum) && cgs.delagHitscan &&
			( 1 ) ) {
		// always shoot straight forward from our current position
		AngleVectors( cg.predictedPlayerState.viewangles, forward, NULL, NULL );
		VectorCopy( cg.predictedPlayerState.origin, muzzlePoint );
		muzzlePoint[2] += cg.predictedPlayerState.viewheight;
	}
	else
//unlagged - attack prediction #1

	// CPMA  "true" lightning
        if ((cent->currentState.number == cg.predictedPlayerState.clientNum) && (cg_trueLightning.value != 0)) {
		vec3_t angle;
		int i;

//unlagged - true lightning
		// might as well fix up true lightning while we're at it
		//vec3_t viewangles;
		//VectorCopy( cg.predictedPlayerState.viewangles, viewangles );
//unlagged - true lightning

		for (i = 0; i < 3; i++) {
			float a = cent->lerpAngles[i] - cg.refdefViewAngles[i];
			if (a > 180) {
				a -= 360;
			}
			if (a < -180) {
				a += 360;
			}

			angle[i] = cg.refdefViewAngles[i] + a * (1.0 - cg_trueLightning.value);
			if (angle[i] < 0) {
				angle[i] += 360;
			}
			if (angle[i] > 360) {
				angle[i] -= 360;
			}
		}

		AngleVectors(angle, forward, NULL, NULL );
//unlagged - true lightning
//		VectorCopy(cent->lerpOrigin, muzzlePoint );
//		VectorCopy(cg.refdef.vieworg, muzzlePoint );
		// *this* is the correct origin for true lightning
		VectorCopy(cg.predictedPlayerState.origin, muzzlePoint );
		muzzlePoint[2] += cg.predictedPlayerState.viewheight;
//unlagged - true lightning
	} else {
		// !CPMA
		AngleVectors( cent->lerpAngles, forward, NULL, NULL );
		VectorCopy(cent->lerpOrigin, muzzlePoint );
		if (cent->currentState.number == cg.predictedPlayerState.clientNum) {
			muzzlePoint[2] += cg.predictedPlayerState.viewheight;
		} else {
			int anim;
			anim = cent->currentState.legsAnim & ~ANIM_TOGGLEBIT;
			if ( anim == LEGS_WALKCR || anim == LEGS_IDLECR ) {
				muzzlePoint[2] += CROUCH_VIEWHEIGHT;
			} else {
				muzzlePoint[2] += DEFAULT_VIEWHEIGHT;
			}
		}
	}

	VectorMA( muzzlePoint, 14, forward, muzzlePoint );

	// project forward by the lightning range
	VectorMA( muzzlePoint, LIGHTNING_RANGE, forward, endPoint );

	// see if it hit a wall
	CG_Trace( &trace, muzzlePoint, vec3_origin, vec3_origin, endPoint, 
		cent->currentState.number, MASK_SHOT );

    if (goreReady) {
        OVA_HitGibRay(muzzlePoint,trace.endpos,OVA_GoreWeaponDamage(WP_LIGHTNING));
    }
    if (opacity <= 0) {
        return;
    }

    memset( &beam, 0, sizeof( beam ) );
	// this is the endpoint
	VectorCopy( trace.endpos, beam.oldorigin );
    /* The view camera smooths a physical step for STEP_TIME; the native hit
     * ray above must keep its unsmoothed origin. Project only this rendered
     * endpoint from the same smoothed eye onto the already-hit plane. No
     * extra trace, change to the hit ray, damage, prediction or gib contacts. */
    if(cg_stepSmooth.integer && cent->currentState.number==cg.predictedPlayerState.clientNum &&
       !cg.renderingThirdPerson && cg.stepChange && cg.time>=cg.stepTime &&
       cg.time-cg.stepTime<STEP_TIME && !trace.startsolid && !trace.allsolid) {
        vec3_t eye;float reach=LIGHTNING_RANGE,denom=DotProduct(forward,trace.plane.normal);
        VectorCopy(muzzlePoint,eye);
        eye[2]-=cg.stepChange*(STEP_TIME-(cg.time-cg.stepTime))/STEP_TIME;
        if(trace.fraction<1) {
            reach=fabs(denom)>.001f?(trace.plane.dist-DotProduct(eye,trace.plane.normal))/denom:-1;
        }
        if(reach>=0 && reach<=LIGHTNING_RANGE)VectorMA(eye,reach,forward,beam.oldorigin);
    }

	// use the provided origin, even though it may be slightly
	// different than the muzzle origin
	VectorCopy( origin, beam.origin );

    /* The displayed muzzle sits below the shot ray. Stop its cosmetic
       segment at a ledge instead of resuming it beyond the obstacle.
       Leave the eye trace, prediction and damage completely independent. */
    if (cg_modernWeaponEffects.integer && cent->currentState.number==cg.predictedPlayerState.clientNum &&
        !cg.renderingThirdPerson) {
        trace_t visual;
        CG_Trace(&visual,beam.origin,vec3_origin,vec3_origin,beam.oldorigin,
                 cent->currentState.number,CONTENTS_SOLID);
        if (visual.startsolid || visual.allsolid) return;
        if (visual.fraction < 1.f) {
            trace=visual;
            VectorCopy(visual.endpos,beam.oldorigin);
        }
    }

    {
        unsigned int style=(unsigned int)cg_lightningStyle.integer;
        const float raceScale=CG_RaceActorVisualScale(cent->currentState.clientNum);
        beam.reType=RT_LIGHTNING;beam.customShader=cgs.media.lightningShader;
        beam.radius=8.0f*raceScale*cg_effectScale[OVA_OPACITY_LIGHTNING];
        OVA_OwnerColor(cent->currentState.clientNum,beam.shaderRGBA);
        if(style==5) {
            beam.rotation=6.f; /* Distinguish thin lightning from rail in the modern pass. */
            beam.reType=RT_RAIL_CORE;beam.radius=cg_railBaseWidth.value*raceScale*cg_effectScale[OVA_OPACITY_LIGHTNING];beam.shaderRGBA[3]=96;
        } else if (opacity < 1) {
            beam.customShader=cgs.media.opacityLightning[style<5?style:0];beam.shaderRGBA[3]=255;
        }
        if (opacity < 1) beam.shaderRGBA[3] *= opacity;
        if(beam.shaderRGBA[0] || beam.shaderRGBA[1] || beam.shaderRGBA[2]) {
            trap_R_AddRefEntityToScene(&beam);
            if (cg_ovaLighting.integer==2 && cg_weaponLight.integer>0 &&
                cent->currentState.number==cg.predictedPlayerState.clientNum &&
                trace.fraction<1.f && !trace.startsolid && !trace.allsolid &&
                !(trace.contents & CONTENTS_BODY) && !(trace.surfaceFlags & (SURF_NOIMPACT|SURF_SKY|SURF_NODRAW))) {
                vec3_t light;
                float gain=(cg_weaponLight.integer>100 ? 1.f : cg_weaponLight.integer*.01f)*opacity;
                gain*=.84f+.16f*sin((cg.time&65535)*.072f);
                VectorMA(beam.oldorigin,5.f,trace.plane.normal,light);
                trap_R_AddLightToScene(light,115.f*raceScale,
                    gain*beam.shaderRGBA[0]/255.f,gain*beam.shaderRGBA[1]/255.f,gain*beam.shaderRGBA[2]/255.f);
            }
        }
    }

    VectorCopy(beam.oldorigin,trace.endpos); /* cosmetic contact follows its beam */
    OVA_LightningBeamContact(cent, &trace);
    /* OPENVAMPARENA_RUNTIME66_NO_LG_IMPACT: beam remains; impact flare removed. */
}
/*

static void CG_LightningBolt( centity_t *cent, vec3_t origin ) {
	trace_t		trace;
	refEntity_t		beam;
	vec3_t			forward;
	vec3_t			muzzlePoint, endPoint;

	if ( cent->currentState.weapon != WP_LIGHTNING ) {
		return;
	}

	memset( &beam, 0, sizeof( beam ) );

	// find muzzle point for this frame
	VectorCopy( cent->lerpOrigin, muzzlePoint );
	AngleVectors( cent->lerpAngles, forward, NULL, NULL );

	// FIXME: crouch
	muzzlePoint[2] += DEFAULT_VIEWHEIGHT;

	VectorMA( muzzlePoint, 14, forward, muzzlePoint );

	// project forward by the lightning range
	VectorMA( muzzlePoint, LIGHTNING_RANGE, forward, endPoint );

	// see if it hit a wall
	CG_Trace( &trace, muzzlePoint, vec3_origin, vec3_origin, endPoint, 
		cent->currentState.number, MASK_SHOT );

	// this is the endpoint
	VectorCopy( trace.endpos, beam.oldorigin );

	// use the provided origin, even though it may be slightly
	// different than the muzzle origin
	VectorCopy( origin, beam.origin );

	beam.reType = RT_LIGHTNING;
	beam.customShader = cgs.media.lightningShader;
	trap_R_AddRefEntityToScene( &beam );

	// add the impact flare if it hit something
	if ( trace.fraction < 1.0 ) {
		vec3_t	angles;
		vec3_t	dir;

		VectorSubtract( beam.oldorigin, beam.origin, dir );
		VectorNormalize( dir );

		memset( &beam, 0, sizeof( beam ) );
		beam.hModel = cgs.media.lightningExplosionModel;

		VectorMA( trace.endpos, -16, dir, beam.origin );

		// make a random orientation
		angles[0] = rand() % 360;
		angles[1] = rand() % 360;
		angles[2] = rand() % 360;
		AnglesToAxis( angles, beam.axis );
		trap_R_AddRefEntityToScene( &beam );
	}
}
*/

/*
===============
CG_SpawnRailTrail

Origin will be the exact tag point, which is slightly
different than the muzzle point used for determining hits.
===============
*/
static void CG_SpawnRailTrail( centity_t *cent, vec3_t origin ) {
	clientInfo_t	*ci;

	if ( cent->currentState.weapon != WP_RAILGUN ) {
		return;
	}
	if ( !cent->pe.railgunFlash ) {
		return;
	}
	cent->pe.railgunFlash = qtrue;
	ci = &cgs.clientinfo[ cent->currentState.clientNum ];
	CG_RailTrail( ci, origin, cent->pe.railgunImpact, qfalse );
}


/*
======================
CG_MachinegunSpinAngle
======================
*/
#define		SPIN_SPEED	0.9
#define		COAST_TIME	1000
static float	CG_MachinegunSpinAngle( centity_t *cent ) {
	int		delta;
	float	angle;
	float	speed;

	delta = cg.time - cent->pe.barrelTime;
	if ( cent->pe.barrelSpinning ) {
		angle = cent->pe.barrelAngle + delta * SPIN_SPEED;
	} else {
		if ( delta > COAST_TIME ) {
			delta = COAST_TIME;
		}

		speed = 0.5 * ( SPIN_SPEED + (float)( COAST_TIME - delta ) / COAST_TIME );
		angle = cent->pe.barrelAngle + delta * speed;
	}

	if ( cent->pe.barrelSpinning == !(cent->currentState.eFlags & EF_FIRING) ) {
		cent->pe.barrelTime = cg.time;
		cent->pe.barrelAngle = AngleMod( angle );
		cent->pe.barrelSpinning = !!(cent->currentState.eFlags & EF_FIRING);
//#ifdef MISSIONPACK
		if ( cent->currentState.weapon == WP_CHAINGUN && !cent->pe.barrelSpinning ) {
			trap_S_StartSound( NULL, cent->currentState.number, CHAN_WEAPON, OVA_RegisterSelectedSound( "sound/weapons/vulcan/wvulwind.wav", qfalse ) );
		}
//#endif
	}

	return angle;
}


/*
========================
CG_AddWeaponWithPowerups
========================
*/
static void CG_AddWeaponWithPowerups( refEntity_t *gun, int powerups ) {
	const qhandle_t invis = CG_InvisibilityShader(powerups);
	if ( invis ) {
		gun->customShader = invis;
		trap_R_AddRefEntityToScene( gun );
	} else {
        if((gun->renderfx&RF_FIRST_PERSON) && cg_drawGun.integer==3) {
            static qhandle_t depth,ghost;
            if(!depth)depth=trap_R_RegisterShader("openvamparena/viewweaponDepth");
            if(!ghost)ghost=trap_R_RegisterShader("openvamparena/viewweaponTranslucent");
            gun->customShader=depth;trap_R_AddRefEntityToScene(gun);
            gun->customShader=ghost;trap_R_AddRefEntityToScene(gun);
            return;
        }
		trap_R_AddRefEntityToScene( gun );

		if ( powerups & ( 1 << PW_BATTLESUIT ) ) {
			gun->customShader = cgs.media.battleWeaponShader;
			trap_R_AddRefEntityToScene( gun );
		}
		if ( powerups & ( 1 << PW_QUAD ) ) {
			gun->customShader = cgs.media.quadWeaponShader;
			trap_R_AddRefEntityToScene( gun );
		}
	}
}


/*
=============
CG_AddPlayerWeapon

Used for both the view weapon (ps is valid) and the world modelother character models (ps is NULL)
The main player will have this called for BOTH cases, so effects like light and
sound should only be done on the world model case.
=============
*/
#include "ova_runtime119_weapon_visuals.inc"

void CG_AddPlayerWeapon( refEntity_t *parent, playerState_t *ps, centity_t *cent, int team ) {
	refEntity_t	gun;
	refEntity_t	barrel;
	refEntity_t	flash;
	vec3_t		angles;
	weapon_t	weaponNum;
	weaponInfo_t	*weapon;
	centity_t	*nonPredictedCent;
    qboolean enemyFlash;
    float flashLightScale=1.0f;
	orientation_t	lerped;

	weaponNum = cent->currentState.weapon;
	if ( weaponNum <= WP_NONE || weaponNum >= WP_NUM_WEAPONS ) return;

	CG_RegisterWeapon( weaponNum );
	weapon = &cg_weapons[weaponNum];

	// add the weapon
	memset( &gun, 0, sizeof( gun ) );
	VectorCopy( parent->lightingOrigin, gun.lightingOrigin );
	gun.shadowPlane = parent->shadowPlane;
	gun.renderfx = parent->renderfx;

	OVA_RailWeaponColor(&gun,cent,ps,weaponNum);
	gun.hModel = weapon->weaponModel;
	if (!gun.hModel) {
		return;
	}

	if ( !ps && !cent->quiet) {
		// add weapon ready sound
		cent->pe.lightningFiring = qfalse;
		if ( ( cent->currentState.eFlags & EF_FIRING ) && weapon->firingSound ) {
			// lightning gun and guantlet make a different sound when fire is held down
            if(weaponNum!=WP_GAUNTLET || !(cent->currentState.eFlags&EF_DEAD)) {
                vec3_t loopOrigin;VectorCopy(cent->lerpOrigin,loopOrigin);
                if(weaponNum==WP_GAUNTLET)CG_GauntletContactPoint(cent,loopOrigin);
                trap_S_AddLoopingSound(cent->currentState.number,loopOrigin,vec3_origin,weapon->firingSound);
                if(weaponNum==WP_GAUNTLET && cg_debugEvents.integer>1)
                    CG_Printf("OVA_GAUNTLET_LOOP owner=%i time=%i sound=%i origin=%.2f,%.2f,%.2f\n",cent->currentState.number,cg.time,weapon->firingSound,loopOrigin[0],loopOrigin[1],loopOrigin[2]);
            }
			cent->pe.lightningFiring = qtrue;
		} else if ( weapon->readySound ) {
			trap_S_AddLoopingSound( cent->currentState.number, cent->lerpOrigin, vec3_origin, weapon->readySound );
		}
	}

    if (ps) {
        OVA_PositionViewWeapon(&gun, parent, weapon, weaponNum);
    } else {
        CG_PositionWorldWeaponOnTag(&gun,parent);
        if (cg_debugAnim.integer>=4 && cg.snap && cent->currentState.number==cg.snap->ps.clientNum) {
            static qhandle_t lastTorso;
            static int lastWeapon;
            if (lastTorso!=parent->hModel || lastWeapon!=weaponNum) {
                lastTorso=parent->hModel;
                lastWeapon=weaponNum;
                CG_Printf("OVA WORLD WEAPON torso=%i weapon=%i orthogonality=%.5f/%.5f/%.5f\n",
                    lastTorso,lastWeapon,DotProduct(gun.axis[0],gun.axis[1]),
                    DotProduct(gun.axis[0],gun.axis[2]),DotProduct(gun.axis[1],gun.axis[2]));
            }
        }
    }
	gun.backlerp = parent->backlerp;

	CG_AddWeaponWithPowerups( &gun, cent->currentState.powerups );
        if (!ps) OVA_DrawOutline(&gun, &cent->currentState, qtrue);
        if(cg_gore.integer && !CG_InvisibilityShader(cent->currentState.powerups) &&
           !((gun.renderfx&RF_FIRST_PERSON) && cg_drawGun.integer==3))
            CG_Deposit(&gun,cent->currentState.clientNum,weaponNum,qfalse);

	// add the spinning barrel
	if ( weapon->barrelModel ) {
		memset( &barrel, 0, sizeof( barrel ) );
		VectorCopy( parent->lightingOrigin, barrel.lightingOrigin );
		barrel.shadowPlane = parent->shadowPlane;
		barrel.renderfx = parent->renderfx;

		barrel.hModel = weapon->barrelModel;
        /* Project onto clean steel. The baked OVA blood would otherwise
         * show through as a second bright red layer under map lights. */
        barrel.skinNum = weaponNum==WP_GAUNTLET ? 0 : gun.skinNum;
		barrel.nonNormalizedAxes = gun.nonNormalizedAxes;
		angles[YAW] = 0;
		angles[PITCH] = 0;
		angles[ROLL] = CG_MachinegunSpinAngle( cent );
		AnglesToAxis( angles, barrel.axis );

		CG_PositionRotatedEntityOnTag( &barrel, &gun, weapon->weaponModel, "tag_barrel" );

		CG_AddWeaponWithPowerups( &barrel, cent->currentState.powerups );
        if (!ps) OVA_DrawOutline(&barrel, &cent->currentState, qtrue);
        if(cg_gore.integer && !CG_InvisibilityShader(cent->currentState.powerups) &&
           !((gun.renderfx&RF_FIRST_PERSON) && cg_drawGun.integer==3))
            CG_Deposit(&barrel,cent->currentState.clientNum,weaponNum,qtrue);
	}

    if (weaponNum == WP_GAUNTLET) return;

	// make sure we aren't looking at cg.predictedPlayerEntity for LG
	nonPredictedCent = &cg_entities[cent->currentState.clientNum];

	// if the index of the nonPredictedCent is not the same as the clientNum
	// then this is a fake player (like on teh single player podiums), so
	// go ahead and use the cent
	if( ( nonPredictedCent - cg_entities ) != cent->currentState.clientNum ) {
		nonPredictedCent = cent;
	}

	// add the flash
	if ( ( weaponNum == WP_LIGHTNING || weaponNum == WP_GRAPPLING_HOOK )
		&& ( nonPredictedCent->currentState.eFlags & EF_FIRING ) ) 
	{
		// continuous flash
	} else {
		// impulse flash
		if ( cg.time - cent->muzzleFlashTime > MUZZLE_FLASH_TIME && !cent->pe.railgunFlash ) {
			return;
		}
	}

	memset( &flash, 0, sizeof( flash ) );
	VectorCopy( parent->lightingOrigin, flash.lightingOrigin );
	flash.shadowPlane = parent->shadowPlane;
	flash.renderfx = parent->renderfx;

	flash.hModel = 0;
    flash.reType = RT_SPRITE;
    flash.customShader = cgs.media.ovaMuzzleShader;
    flash.radius = 7.0f + (rand() & 3);
    if (!ps) flash.radius *= CG_RaceActorVisualScale(cent->currentState.clientNum);
    flash.shaderRGBA[0] = 255; flash.shaderRGBA[1] = 190;
    flash.shaderRGBA[2] = 105; flash.shaderRGBA[3] = 160;
    if(weaponNum==WP_LIGHTNING || weaponNum==WP_PLASMAGUN) {
        flash.customShader=cgs.media.ovaOwnerMuzzleShader;
        OVA_OwnerColor(cent->currentState.clientNum,flash.shaderRGBA);
        flash.shaderRGBA[3]=160;
        if(weaponNum==WP_LIGHTNING)flash.radius*=.5f;
    }
    angles[YAW] = 0;
    angles[PITCH] = 0;
    angles[ROLL] = crandom() * 10;
    AnglesToAxis( angles, flash.axis );

    if ( trap_R_LerpTag( &lerped, weapon->weaponModel, gun.oldframe, gun.frame,
        1.0 - gun.backlerp, "tag_flash" ) ) {
        CG_PositionRotatedEntityOnTag( &flash, &gun, weapon->weaponModel, "tag_flash" );
    } else { /* OPENVAMPARENA_RUNTIME25_LG_BEAM_FALLBACK */
        VectorCopy( gun.origin, flash.origin );
        AxisCopy( gun.axis, flash.axis );
    }
    /* Fade only the other team's cosmetic flare near the camera. Preserve
     * the flash tag, shots, weapon timing, beam, and the viewer's own light. */
    enemyFlash=!ps && cg.snap && cent->currentState.clientNum!=cg.snap->ps.clientNum &&
        cg.snap->ps.persistant[PERS_TEAM]!=TEAM_SPECTATOR &&
        (!CG_IsTeamGametype() || team!=cg.snap->ps.persistant[PERS_TEAM]);
    if(cg_modernWeaponEffects.integer && cg_muzzleFlash.integer &&
       (weaponNum==WP_MACHINEGUN || weaponNum==WP_SHOTGUN || weaponNum==WP_ROCKET_LAUNCHER ||
        weaponNum==WP_PLASMAGUN || weaponNum==WP_RAILGUN)) {
        float age=Com_Clamp(0,1,(cg.time-cent->muzzleFlashTime)/(float)MUZZLE_FLASH_TIME);
        float heat=(1.f-age)*(1.f-age);
        flash.radius*=(weaponNum==WP_SHOTGUN?1.35f:1.f)*(.82f+.48f*heat);
        flash.shaderRGBA[3]=(byte)(210.f*heat);
        if(weaponNum!=WP_PLASMAGUN) {
            flash.shaderRGBA[1]=(byte)(145.f+92.f*heat);
            flash.shaderRGBA[2]=(byte)(54.f+123.f*heat);
        }
    }
    if(enemyFlash && cg_muzzleFlash.integer) {
        float farFactor=Com_Clamp(0,1,(Distance(cg.refdef.vieworg,flash.origin)-48)/232.0f);
        float energy=.48f+.32f*farFactor;
        int channel;
        flash.radius*=.62f+.23f*farFactor;
        for(channel=0;channel<3;channel++)flash.shaderRGBA[channel]=(byte)(flash.shaderRGBA[channel]*energy);
        flash.shaderRGBA[3]=(byte)(flash.shaderRGBA[3]*(.75f+.15f*farFactor));
        flashLightScale=.54f+.26f*farFactor;
    }
    if ( cg_muzzleFlash.integer && flash.customShader ) trap_R_AddRefEntityToScene( &flash );

	if ( ps || cg.renderingThirdPerson ||
		cent->currentState.number != cg.predictedPlayerState.clientNum ) {
		// add lightning bolt
		CG_LightningBolt( nonPredictedCent, flash.origin );

		// add rail trail
		CG_SpawnRailTrail( cent, flash.origin );

		if ( cg_muzzleFlash.integer && (weapon->flashDlightColor[0] || weapon->flashDlightColor[1] || weapon->flashDlightColor[2]) ) {
			CG_MuzzleLight(flash.origin,weaponNum,cg.time-cent->muzzleFlashTime,ps!=NULL,
                flashLightScale*CG_RaceActorVisualScale(cent->currentState.clientNum),weapon->flashDlightColor);
		}
	}
}

/*
==============
CG_AddViewWeapon

Add the weapon, and flash for the player's view
==============
*/
void CG_AddViewWeapon( playerState_t *ps ) {
	refEntity_t	hand;

	if ( ps->persistant[PERS_TEAM] == TEAM_SPECTATOR ) {
		return;
	}

	if ( ps->pm_type == PM_INTERMISSION || ps->pm_type == PM_SPECTATOR || ps->pm_type == PM_DEAD ) {
		return;
	}

	// no gun if in third person view or a camera is active
	//if ( cg.renderingThirdPerson || cg.cameraMode) {
	if ( cg.renderingThirdPerson ) {
		return;
	}


	// allow the gun to be completely removed
	if ( !cg_drawGun.integer || 
			(cg_drawZoomScope.integer && cg.zoomed 
			 && (ps->weapon == WP_RAILGUN || ps->weapon == WP_MACHINEGUN)
			)) {
		vec3_t		origin;

		if ( cg.predictedPlayerState.eFlags & EF_FIRING ) {
			// special hack for lightning gun...
            CG_ViewWeaponMuzzle(origin);
			CG_LightningBolt( &cg_entities[ps->clientNum], origin );
		}
		return;
	}

	// don't draw if testing a gun model
	if ( cg.testGun ) {
		return;
	}

    OVA_BuildViewHand(ps,&hand);
	if ( cg_debugAnim.integer >= 3 && OVA_ClassicWeaponSwitchDuration() ) {
		vec3_t relative;
		VectorSubtract( hand.origin, cg.refdef.vieworg, relative );
		CG_Printf( "Classic view weapon %d %d %d %d %d %.3f\n",
			cg.time, ps->weapon, ps->weaponstate, ps->weaponTime, ps->commandTime,
			DotProduct( relative, cg.refdef.viewaxis[2] ) );
	}
	// add everything onto the hand
	CG_AddPlayerWeapon( &hand, ps, &cg.predictedPlayerEntity, ps->persistant[PERS_TEAM] );
}

/*
==============================================================================

WEAPON SELECTION

==============================================================================
*/

int CG_GetWeaponSelect( void ) {
	return ((cg.snap->ps.pm_flags & PMF_FOLLOW) || cg.demoPlayback) ? 
		cg.predictedPlayerState.weapon : cg.weaponSelect;
}

/*
===================
CG_DrawWeaponSelect
===================
*/
void CG_DrawWeaponSelect( void ) {
	int		i;
	int		bits;
	int		count;
	float		*color;
	vec4_t		realColor; 
	
	

	// don't display if dead
	if ( cg.predictedPlayerState.stats[STAT_HEALTH] <= 0 ) {
		return;
	}

	color = CG_FadeColor( cg.weaponSelectTime, WEAPON_SELECT_TIME );

	//Elimination: Always show weapon bar
	if(cg_liveBar.integer || cg_alwaysWeaponBar.integer) {
		realColor[0] = 1.0;
		realColor[1] = 1.0;
		realColor[2] = 1.0;
		realColor[3] = 1.0;
		color = realColor;
	}

	if ( !color ) {
		return;
	}
	trap_R_SetColor( color );

	if (cg_drawPickup.integer == 2) {
		// showing weapon select clears pickup item display, but not the blend blob
		cg.itemPickupTime = 0;
	}

	// count the number of weapons owned
	if (cg_predictWeapons.integer) {
		bits = cg.predictedPlayerState.stats[ STAT_WEAPONS ];
	} else {
		bits = cg.snap->ps.stats[ STAT_WEAPONS ];
	}
	count = 0;
	for ( i = 1 ; i < MAX_WEAPONS ; i++ ) {
		if ( bits & ( 1 << i ) ) {
			count++;
		}
	}
	
	switch(cg_weaponBarStyle.integer){
		case 15:
			CG_DrawWeaponBar15(count,bits, color);
			break;
		case 14:
			CG_DrawWeaponBar14(count,bits, color);
			break;
		case 13:
			CG_DrawWeaponBar13(count,bits, color);
			break;
		case 10:
		case 11:
			CG_DrawWeaponBar10(count,bits, color);
			break;
		case 12:
			CG_DrawWeaponBar12(count,bits, color);
			break;
		// older versions
		case 0:
			CG_DrawWeaponBar0(count,bits);
			break;
		case 1:
			CG_DrawWeaponBar1(count,bits);
			break;
		case 2:
			CG_DrawWeaponBar2(count,bits, color);
			break;
		case 3:
			CG_DrawWeaponBar3(count,bits, color);
			break;
		case 4:
			CG_DrawWeaponBar4(count,bits, color);
			break;
		case 5:
			CG_DrawWeaponBar5(count,bits, color);
			break;
		case 6:
			CG_DrawWeaponBar6(count,bits, color);
			break;
		case 7:
			CG_DrawWeaponBar7(count,bits, color);
			break;
		case 8:
			CG_DrawWeaponBar8(count,bits, color);
			break;
		case 9:
			CG_DrawWeaponBar9(count,bits, color);
			break;
		default:
			CG_DrawWeaponBar13(count,bits, color);
			break;
	}
	trap_R_SetColor(NULL);
	return;
}

int CG_FullAmmo(int weapon) {
	switch(weapon) {
		case WP_MACHINEGUN: 
			return 100;
		case WP_SHOTGUN: 
			return 10;
		case WP_GRENADE_LAUNCHER:
			return 10;
		case WP_ROCKET_LAUNCHER:
			return 10;
		case WP_LIGHTNING:
			return 100;
		case WP_RAILGUN:
			return 10;
		case WP_PLASMAGUN:
			return 50;
		case WP_BFG:
			return 10;
		case WP_NAILGUN:
			return 10;
		case WP_PROX_LAUNCHER:
			return 5;
		case WP_CHAINGUN:
			return 100;
		default:
			break;
	}

	return 1;
}


/*
===============
CG_DrawWeaponBar0
===============
*/

void CG_DrawWeaponBar0(int count, int bits){

	int ammoSaved;
	int y = 380;
	int x = 320 - count * 20;
	int i;
	int weaponSelect = CG_GetWeaponSelect();
	
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}

		CG_RegisterWeapon( i );
		// draw weapon icon
		CG_DrawPic( x, y, 32, 32, cg_weapons[i].weaponIcon );

		// draw selection marker
		if ( i == weaponSelect ) {
			CG_DrawPic( x-4, y-4, 40, 40, cgs.media.selectShader );
		}

		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}

		// no ammo cross on top
		if ( !ammoSaved ) {
			  CG_DrawPic( x, y, 32, 32, cgs.media.noammoShader );
		}

		x += 40;
                //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}
}

/*
===============
CG_DrawWeaponBar1
===============
*/

void CG_DrawWeaponBar1(int count, int bits){

	int y = 380;
	int x = 320 - count * 20;
	int i;
	int ammo;
	int ammoSaved;
	int br;
	int max;
	float red[4];
	float yellow[4];
	float green[4];
	int weaponSelect = CG_GetWeaponSelect();
	
	red[0] = 1.0f;
	red[1] = 0;
	red[2] = 0;
	red[3] = 1.0f;
	
	yellow[0] = 1.0f;
	yellow[1] = 0.6f;
	yellow[2] = 0;
	yellow[3] = 1.0f;
	
	green[0] = 0;
	green[1] = 1.0f;
	green[2] = 0;
	green[3] = 1.0f;
	
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}
		
		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}
		ammo=ammoSaved;

		max = CG_FullAmmo(i);
			
		ammo = (ammo*100)/max;
		if(ammo >=100)
			ammo=100;
			
		br=ammo*32/100;
			
		if(i!=WP_GAUNTLET && i!=WP_GRAPPLING_HOOK){
			if(ammo <= 20)
				CG_FillRect( x, y+38, br,4, red);
			if(ammo > 20 && ammo <= 50)
				CG_FillRect( x, y+38, br, 4, yellow);
			if(ammo > 50)
				CG_FillRect( x, y+38, br, 4, green);
		}

		CG_RegisterWeapon( i );
		// draw weapon icon
		CG_DrawPic( x, y, 32, 32, cg_weapons[i].weaponIcon );

		// draw selection marker
		if ( i == weaponSelect ) {
			CG_DrawPic( x-4, y-4, 40, 40, cgs.media.selectShader );
		}

		// no ammo cross on top
		if ( !ammoSaved ) {
			  CG_DrawPic( x, y, 32, 32, cgs.media.noammoShader );
		}

		x += 40;
                //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}
}

/*
===============
CG_DrawWeaponBar2
===============
*/

void CG_DrawWeaponBar2(int count, int bits, float *color){

	int y = 200 + count * 12;
	int x = 0;
	int i;
	int ammoSaved;
	int w;
	char *s;
	float red[4];
	float yellow[4];
	float blue[4];
	int weaponSelect = CG_GetWeaponSelect();
	
	red[0] = 1.0f;
	red[1] = 0;
	red[2] = 0;
	red[3] = 0.4f;
	
	yellow[0] = 1.0f;
	yellow[1] = 1.0f;
	yellow[2] = 0;
	yellow[3] = 1.0f;
	
	blue[0] = 0;
	blue[1] = 0;
	blue[2] = 1.0f;
	blue[3] = 0.4f;
	
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}

		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}
			
		if(ammoSaved){
			if ( i == weaponSelect) {
				CG_FillRect( x, y, 50, 24, blue );
				CG_DrawRect( x, y, 50, 24, 2, yellow); 
			}
			else{   
				CG_FillRect( x, y,50, 24, blue );
			}
		}
		else{ 
			if ( i == weaponSelect) { 
				CG_FillRect( x, y, 50, 24, red );
				CG_DrawRect( x, y, 50, 24, 2, yellow);
			}
			else{
				CG_FillRect( x, y,50, 24, red );
			}
		}
		     
                CG_RegisterWeapon( i );
			// draw weapon icon
			CG_DrawPic( x+2, y+4, 16, 16, cg_weapons[i].weaponIcon );
		
			/** Draw Weapon Ammo **/
			if(ammoSaved!=-1){
				s = va("%i", ammoSaved );
				w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
				CG_DrawSmallStringColor(x - w/2 + 32, y+4, s, color);
			}

			y -= 24;
                //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}	
}

/*
===============
CG_DrawWeaponBar3
===============
*/

void CG_DrawWeaponBar3(int count, int bits, float *color){

	int y = 200 + count * 12;
	int x = 0;
	int i;
	int ammo;
	int ammoSaved;
	int max;
	int br;
	int w;
	char *s;
	float red[4];
	float yellow[4];
	float green[4];
	float blue[4];
	int weaponSelect = CG_GetWeaponSelect();
	
	red[0] = 1.0f;
	red[1] = 0;
	red[2] = 0;
	red[3] = 0.4f;
	
	yellow[0] = 1.0f;
	yellow[1] = 1.0f;
	yellow[2] = 0;
	yellow[3] = 1.0f;
	
	green[0] = 0;
	green[1] = 1.0f;
	green[2] = 0;
	green[3] = 1.0f;
	
	blue[0] = 0;
	blue[1] = 0;
	blue[2] = 1.0f;
	blue[3] = 0.4f;
	
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}
		
		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}
		ammo = ammoSaved;

		max = CG_FullAmmo(i);

		ammo = (ammo*100)/max;
		if(ammo >=100)
			ammo=100;
			
		br=ammo*20/100;
				
		if(i!=WP_GAUNTLET && i!=WP_GRAPPLING_HOOK){
			if(ammo <= 20)
				CG_FillRect( 51, y+2+20-br, 4,br, red);
			if(ammo > 20 && ammo <= 50)
				CG_FillRect( 51, y+2+20-br, 4,br, yellow);
			if(ammo > 50)
				CG_FillRect( 51, y+2+20-br, 4,br, green);
		}
			
		if(cg.snap->ps.ammo[i]){
			if ( i == weaponSelect) {
				CG_FillRect( x, y, 50, 24, blue );
				CG_DrawRect( x, y, 50, 24, 2, yellow); 
			}
			else{   
				CG_FillRect( x, y,50, 24, blue );
			}
		}
		else{ 
			if ( i == weaponSelect) { 
				CG_FillRect( x, y, 50, 24, red );
				CG_DrawRect( x, y, 50, 24, 2, yellow);
			}
			else{
					CG_FillRect( x, y,50, 24, red );
			}
		}
		     CG_RegisterWeapon( i );
			// draw weapon icon
			CG_DrawPic( x+2, y+4, 16, 16, cg_weapons[i].weaponIcon );
		
			/** Draw Weapon Ammo **/
			if(ammoSaved!=-1){
				s = va("%i", ammoSaved );
				w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
				CG_DrawSmallStringColor(x - w/2 + 32, y+4, s, color);
			}

			y -= 24;
                        //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}
}

/*
===============
CG_DrawWeaponBar4
===============
*/

void CG_DrawWeaponBar4(int count, int bits, float *color){

	int y = 200 + count * 12;
	int x = 0;
	int i;
	float ammo;
	int ammoSaved;
	int max;
	int w;
	char *s;
	float boxColor[4];
	float yellow[4];
	int weaponSelect = CG_GetWeaponSelect();
	
	boxColor[1]=0;
	boxColor[3]=0.4f;
	
	yellow[0] = 1.0f;
	yellow[1] = 1.0f;
	yellow[2] = 0;
	yellow[3] = 1.0f;
	
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}
		
		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}
		ammo = ammoSaved;

		max = CG_FullAmmo(i);
			
		ammo = (ammo*100)/max;
			
		if((ammo >=100) || (ammo < 0))
			ammo=100;
			
		boxColor[2]=(ammo/100.0f)*1.0f;
		boxColor[0]=1.0f-(ammo/100.0f)*1.0f;	
		
		if ( i == weaponSelect) {
			CG_FillRect( x, y, 50, 24, boxColor );
			CG_DrawRect( x, y, 50, 24, 2, yellow); 
		}
		else{   
			CG_FillRect( x, y,50, 24, boxColor );
		}
			CG_RegisterWeapon( i );
			// draw weapon icon
			CG_DrawPic( x+2, y+4, 16, 16, cg_weapons[i].weaponIcon );
		
			/** Draw Weapon Ammo **/
			if(ammoSaved!=-1){
				s = va("%i", ammoSaved );
				w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
				CG_DrawSmallStringColor(x - w/2 + 32, y+4, s, color);
			}

			y -= 24;
                        //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}
}

/*
===============
CG_DrawWeaponBar5
===============
*/

void CG_DrawWeaponBar5(int count, int bits, float *color){

	int y = 380;
	int x = 320 - count * 15;
	int i;
	int ammoSaved;
	int w;
	char *s;
	float red[4];
	float yellow[4];
	float blue[4];
	int weaponSelect = CG_GetWeaponSelect();
	
	red[0] = 1.0f;
	red[1] = 0;
	red[2] = 0;
	red[3] = 0.4f;
	
	yellow[0] = 1.0f;
	yellow[1] = 1.0f;
	yellow[2] = 0;
	yellow[3] = 1.0f;
	
	blue[0] = 0;
	blue[1] = 0;
	blue[2] = 1.0f;
	blue[3] = 0.4f;
	
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}
		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}
			
		if(ammoSaved){
			if ( i == weaponSelect) {
				CG_FillRect( x, y , 30 , 38, blue );
				CG_DrawRect( x, y, 30 ,38 ,2, yellow); 
			}
			else{   
				CG_FillRect( x, y,30, 38, blue );
			}
		}
		else{ 
			if ( i == weaponSelect) {
				CG_FillRect( x, y , 30 , 38, red );
				CG_DrawRect( x , y, 30,38,2, yellow); 
			}
			else{
				CG_FillRect( x, y,30, 38, red );
			}
		}
		CG_RegisterWeapon( i );		
		CG_DrawPic( x+7, y+2, 16, 16, cg_weapons[i].weaponIcon );
			
		if(ammoSaved!=-1){
			s = va("%i", ammoSaved );
			w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
			CG_DrawSmallStringColor(x - w/2 + 15, y+20, s, color);
		}
			
		x += 30;
                //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}
}

/*
===============
CG_DrawWeaponBar6
===============
*/

void CG_DrawWeaponBar6(int count, int bits, float *color){

	int y = 380;
	int x = 320 - count * 15;
	int i;
	int ammo;
	int ammoSaved;
	int max;
	int br;
	int w;
	char *s;
	float red[4];
	float yellow[4];
	float green[4];
	float blue[4];
	int weaponSelect = CG_GetWeaponSelect();
	
	red[0] = 1.0f;
	red[1] = 0;
	red[2] = 0;
	red[3] = 0.4f;
	
	yellow[0] = 1.0f;
	yellow[1] = 1.0f;
	yellow[2] = 0;
	yellow[3] = 1.0f;
	
	green[0] = 0;
	green[1] = 1.0f;
	green[2] = 0;
	green[3] = 1.0f;
	
	blue[0] = 0;
	blue[1] = 0;
	blue[2] = 1.0f;
	blue[3] = 0.4f;
	
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}
		
		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}
		ammo = ammoSaved;
		
		max = CG_FullAmmo(i);
			
		ammo = (ammo*100)/max;
			
		if(ammo >=100)
			ammo=100;
			
		br=ammo*26/100;
				
		if(i!=WP_GAUNTLET && i!=WP_GRAPPLING_HOOK){
			if(ammo <= 20)
				CG_FillRect( x+2, y +40, br, 4, red);
			if(ammo > 20 && ammo <= 50)
				CG_FillRect( x+2, y+40, br, 4, yellow);
			if(ammo > 50)
				CG_FillRect( x+2, y+40, br, 4, green);
		}
			
		if(ammoSaved){
			if ( i == weaponSelect) {
				CG_FillRect( x, y , 30 , 38, blue );
				CG_DrawRect( x, y, 30 ,38 ,2, yellow); 
			}
			else{   
					CG_FillRect( x, y,30, 38, blue );
			}
		}
		else{ 
			if ( i == weaponSelect) {
				CG_FillRect( x, y , 30 , 38, red );
				CG_DrawRect( x , y, 30,38,2, yellow); 
			}
			else{
					CG_FillRect( x, y,30, 38, red );
			}
		}	
		CG_RegisterWeapon( i );	
		CG_DrawPic( x+7, y+2, 16, 16, cg_weapons[i].weaponIcon );
			
		if(ammoSaved!=-1){
			s = va("%i", ammoSaved );
			w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
			CG_DrawSmallStringColor(x - w/2 + 15, y+20, s, color);
		}
			
		x += 30;
                //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}	
}

/*
===============
CG_DrawWeaponBar7
===============
*/

void CG_DrawWeaponBar7(int count, int bits, float *color){

	int y = 380;
	int x = 320 - count * 15;
	int i;
	float ammo;
	int ammoSaved;
	float max;
	int w;
	char *s;
	float yellow[4];
	float boxColor[4];
	int weaponSelect = CG_GetWeaponSelect();
	
	boxColor[1]=0;
	boxColor[3]=0.4f;
	
	yellow[0] = 1.0f;
	yellow[1] = 1.0f;
	yellow[2] = 0;
	yellow[3] = 1.0f;
	
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}
		
		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}
		ammo = ammoSaved;
		
		max = CG_FullAmmo(i);
			
		ammo = (ammo*100)/max;
			
		if((ammo >=100) || (ammo < 0))
			ammo=100;
			
		boxColor[2]=(ammo/100.0f)*1.0f;
		boxColor[0]=1.0f-(ammo/100.0f)*1.0f;
				
		if ( i == weaponSelect) {
			CG_FillRect( x, y , 30 , 38, boxColor );
			CG_DrawRect( x, y, 30 ,38 ,2, yellow); 
		}
		else{   
				CG_FillRect( x, y,30, 38, boxColor );
		}
		CG_RegisterWeapon( i );	
		CG_DrawPic( x+7, y+2, 16, 16, cg_weapons[i].weaponIcon );
			
		if(ammoSaved!=-1){
			s = va("%i", ammoSaved );
			w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
			CG_DrawSmallStringColor(x - w/2 + 15, y+20, s, color);
		}
		
		x += 30;
                //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}
}

/*
===============
CG_DrawWeaponBar8
===============
*/

void CG_DrawWeaponBar8(int count, int bits, float *color){

	int y = 372;
	int x = 320 - count * 15;
	int i;
	int ammo;
	int ammoSaved;
	int max;
	int br;
	int w;
	char *s;
	float red[4];
	float yellow[4];
	float grey[4];
	float green[4];
	float blue[4];
	int weaponSelect = CG_GetWeaponSelect();
	
	red[0] = 1.0f;
	red[1] = 0;
	red[2] = 0;
	red[3] = 1.0f;
	
	grey[0] = 0.8f;
	grey[1] = 0.8f;
	grey[2] = 0.8f;
	grey[3] = 0.8f;
	
	yellow[0] = 1.0f;
	yellow[1] = 1.0f;
	yellow[2] = 0;
	yellow[3] = 1.0f;
	
	green[0] = 0;
	green[1] = 1.0f;
	green[2] = 0;
	green[3] = 1.0f;
	
	blue[0] = 0;
	blue[1] = 0.33;
	blue[2] = 1.0f;
	blue[3] = 0.3f;
	
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}
		
		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}
		ammo = ammoSaved;
		
		max = CG_FullAmmo(i);
			
		ammo = (ammo*100)/max;
			
		if(ammo >=100)
			ammo=100;
			
		br=ammo*26/100;
				
		if(i!=WP_GAUNTLET && i!=WP_GRAPPLING_HOOK){
			if(ammo <= 20)
				CG_FillRect( x+2, y +48, br, 4, red);
			if(ammo > 20 && ammo <= 50)
				CG_FillRect( x+2, y+48, br, 4, yellow);
			if(ammo > 50)
				CG_FillRect( x+2, y+48, br, 4, green);
		}
			
		if ( i == weaponSelect) {
			CG_FillRect( x, y , 30 , 46, blue );
			CG_DrawRect( x , y, 30,46,2, grey); 
		}
		CG_RegisterWeapon( i );	
		CG_DrawPic( x+3, y+2, 24, 24, cg_weapons[i].weaponIcon );

		if (!ammoSaved){
			CG_DrawPic( x, y, 30, 38, cgs.media.noammoShader );
		}	
			
		if(ammoSaved!=-1){
			s = va("%i", ammoSaved );
			w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
			CG_DrawSmallStringColor(x - w/2 + 15, y+28, s, color);
		}
			
		x += 30;
                //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}	
}

/*
===============
CG_DrawWeaponBar9
===============
*/

void CG_DrawWeaponBar9(int count, int bits, float *color){

	int y = 90 + count * 20;
	int x = 0;
	int i;
	int ammo;
	int ammoSaved;
	int max;
	int br;
	int w;
	char *s;
	float red[4];
	float yellow[4];
	float grey[4];
	float green[4];
	float blue[4];
	int weaponSelect = CG_GetWeaponSelect();
	
	red[0] = 1.0f;
	red[1] = 0;
	red[2] = 0;
	red[3] = 1.0f;
	
	grey[0] = 0.8f;
	grey[1] = 0.8f;
	grey[2] = 0.8f;
	grey[3] = 0.8f;
	
	yellow[0] = 1.0f;
	yellow[1] = 1.0f;
	yellow[2] = 0;
	yellow[3] = 1.0f;
	
	green[0] = 0;
	green[1] = 1.0f;
	green[2] = 0;
	green[3] = 1.0f;
	
	blue[0] = 0;
	blue[1] = 0.33;
	blue[2] = 1.0f;
	blue[3] = 0.3f;
	
	//for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
	for ( i = WP_NUM_WEAPONS-1 > MAX_WEAPONS ? MAX_WEAPONS : WP_NUM_WEAPONS-1 ; i >= 0 ; --i ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}
		
		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}
		ammo = ammoSaved;

		max = CG_FullAmmo(i);
			
		ammo = (ammo*100)/max;
		if(ammo >=100)
			ammo=100;
			
		br=ammo*16/100;
				
		if(i!=WP_GAUNTLET && i!=WP_GRAPPLING_HOOK){
			if(ammo <= 20)
				CG_FillRect( x, y+2+16-br, 4,br, red);
			if(ammo > 20 && ammo <= 50)
				CG_FillRect( x, y+2+16-br, 4,br, yellow);
			if(ammo > 50)
				CG_FillRect( x, y+2+16-br, 4,br, green);
		}
			
		if ( i == weaponSelect) {
			CG_FillRect( x+4, y, 46, 20, blue );
			CG_DrawRect( x+4, y, 46, 20, 2, grey);
		}
		CG_RegisterWeapon( i );
		// draw weapon icon
		//CG_DrawPic( x+6, y+2, 24, 24, cg_weapons[i].weaponIcon );
		CG_DrawPic( x+6, y+2, 16, 16, cg_weapons[i].weaponIcon );

		if(!ammoSaved){
			//CG_DrawPic( x+6, y+2, 24, 24, cgs.media.noammoShader );
			CG_DrawPic( x+6, y+2, 16, 16, cgs.media.noammoShader );
		}

		/** Draw Weapon Ammo **/
		if(ammoSaved!=-1){
			s = va("%i", ammoSaved );
			w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
			CG_DrawSmallStringColor(x+13 - w/2 + 20, y+3, s, color);
		}

		y -= 20;
                        //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}
}

/*
===============
CG_DrawWeaponBar10
===============
*/

void CG_DrawWeaponBar10(int count, int bits, float *color){

	int x,y;
	int i;
	int ammo;
	int ammoSaved;
	int max;
	float br;
	int w;
	char *s;
	float red[4];
	float yellow[4];
	float green[4];
	float bg[4];
	int weaponSelect = CG_GetWeaponSelect();
	float boxwidth = CG_HeightToWidth(28.0);
	float barwidth = CG_HeightToWidth(24.0);

	y = 376;
	x = 320 - count * boxwidth/2.0;
	
	red[0] = 1.0f;
	red[1] = 0;
	red[2] = 0;
	red[3] = 1.0f;
	
	yellow[0] = 1.0f;
	yellow[1] = 1.0f;
	yellow[2] = 0;
	yellow[3] = 1.0f;
	
	green[0] = 0;
	green[1] = 1.0f;
	green[2] = 0;
	green[3] = 1.0f;

	if (cg_weaponBarStyle.integer == 11 && !cgs.media.weaponSelectShader11) {
		cgs.media.weaponSelectShader11 = trap_R_RegisterShaderNoMip("weapselect");
	}

	memcpy(bg, green, sizeof(bg));
	
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}
		
		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}
		ammo = ammoSaved;
		
		max = CG_FullAmmo(i);
			
		ammo = (ammo*100)/max;
			
		if(ammo >=100)
			ammo=100;
			
		br=ammo * barwidth / 100;
				
		if(i!=WP_GAUNTLET && i!=WP_GRAPPLING_HOOK){
			if(ammo <= 20) {
				CG_FillRect( x+CG_HeightToWidth(2), y+43, br, 2, red);
				memcpy(bg, red, sizeof(bg));
			} else if(ammo <= 50) {
				CG_FillRect( x+CG_HeightToWidth(2), y+43, br, 2, yellow);
				memcpy(bg, yellow, sizeof(bg));
			} else {
				CG_FillRect( x+CG_HeightToWidth(2), y+43, br, 2, green);
				memcpy(bg, green, sizeof(bg));
			}
		}
			
		if ( i == weaponSelect) {
			if (cg_weaponBarStyle.integer == 11) {
				trap_R_SetColor(bg);
				CG_DrawPic( x, y, boxwidth, 41, cgs.media.weaponSelectShader11);
				trap_R_SetColor(NULL);
			} else {
				bg[3] = 0.25f;
				CG_FillRect( x, y, boxwidth, 41, bg );
				bg[3] = 1.0f;
				CG_DrawRectAspect( x, y, boxwidth, 41, 1, bg); 
			}
		}
		CG_RegisterWeapon( i );	
		CG_DrawPic( x+CG_HeightToWidth(3), y+2, CG_HeightToWidth(22), 22, cg_weapons[i].weaponIcon );

		if (!ammoSaved){
			CG_DrawPic( x, y, boxwidth, 36, cgs.media.noammoShader );
		}	
			
		if(ammoSaved!=-1){
			s = va("%i", ammoSaved );
			w = CG_DrawStrlen( s ) * 6;
			CG_DrawStringExtFloat(x + CG_HeightToWidth(14.0 - (float)(w)/2.0), y+26, s, color, qtrue, qfalse, CG_HeightToWidth(6), 14, 0);
		}
			
		x += boxwidth;
                //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}	
}

/*
===============
CG_DrawWeaponBar12
===============
*/

void CG_DrawWeaponBar12(int count, int bits, float *color){

	int y = 90 + count * 20;
	int x = 0;
	int i;
	int w;
	int ammo;
	int ammoSaved;
	int max;
	int br;
	char *s;
	float red[4];
	float yellow[4];
	float green[4];
	float bg[4];
	int weaponSelect = CG_GetWeaponSelect();
	
	red[0] = 1.0f;
	red[1] = 0;
	red[2] = 0;
	red[3] = 1.0f;
	
	yellow[0] = 1.0f;
	yellow[1] = 1.0f;
	yellow[2] = 0;
	yellow[3] = 1.0f;
	
	green[0] = 0;
	green[1] = 1.0f;
	green[2] = 0;
	green[3] = 1.0f;
	
	memcpy(bg, green, sizeof(bg));
	
	//for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
	for ( i = WP_NUM_WEAPONS-1 > MAX_WEAPONS ? MAX_WEAPONS : WP_NUM_WEAPONS-1 ; i >= 0 ; --i ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}
		
		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}
		ammo = ammoSaved;

		max = CG_FullAmmo(i);
			
		ammo = (ammo*100)/max;
		if(ammo >=100)
			ammo=100;
			
		br=ammo*16/100;
				
		if(i!=WP_GAUNTLET && i!=WP_GRAPPLING_HOOK){
			if(ammo <= 20) {
				CG_FillRect( x, y+2+16-br, CG_HeightToWidth(2),br, red);
				memcpy(bg, red, sizeof(bg));
			} else if(ammo <= 50) {
				CG_FillRect( x, y+2+16-br, CG_HeightToWidth(2),br, yellow);
				memcpy(bg, yellow, sizeof(bg));
			} else {
				CG_FillRect( x, y+2+16-br, CG_HeightToWidth(2),br, green);
				memcpy(bg, green, sizeof(bg));
			}
		}
			
		if ( i == weaponSelect) {
			bg[3] = 0.25f;
			CG_FillRect( x+CG_HeightToWidth(3), y, CG_HeightToWidth(46), 20, bg );
			bg[3] = 1.0f;
			CG_DrawRectAspect( x+CG_HeightToWidth(3), y, CG_HeightToWidth(46), 20, 1, bg);
		}
		CG_RegisterWeapon( i );
		// draw weapon icon
		//CG_DrawPic( x+6, y+2, 24, 24, cg_weapons[i].weaponIcon );
		CG_DrawPic( x+CG_HeightToWidth(5), y+2, CG_HeightToWidth(16), 16, cg_weapons[i].weaponIcon );

		if(!ammoSaved){
			//CG_DrawPic( x+6, y+2, 24, 24, cgs.media.noammoShader );
			CG_DrawPic( x+CG_HeightToWidth(5), y+2, CG_HeightToWidth(16), 16, cgs.media.noammoShader );
		}

		/** Draw Weapon Ammo **/
		if(ammoSaved!=-1){
			s = va("%i", ammoSaved );
			w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
			CG_DrawStringExtFloat( x + CG_HeightToWidth(12.0 - (float)w/2.0 + 20.0), y+3, s, color,
				       	qtrue, qfalse, CG_HeightToWidth(SMALLCHAR_WIDTH), SMALLCHAR_HEIGHT, 0 );
		}

		y -= 20;
                        //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}
}

void CG_DrawWeaponBar13(int count, int bits, float *color){

	int x,y;
	int i;
	int ammo;
	int ammoSaved;
	int max;
	float br;
	float w;
	char *s;
	float red[4];
	float yellow[4];
	float green[4];
	float bg[4];
	int weaponSelect = CG_GetWeaponSelect();
	float boxheight = 41.0;
	float boxwidthreal = boxheight*0.8;
	float boxwidth = CG_HeightToWidth(boxwidthreal);
	float boxshaderwidth = CG_HeightToWidth(boxheight);
	float barindent = CG_HeightToWidth(4);
	float barwidth = boxwidth-barindent*2;
	float iconheight = 22.0;
	float iconwidth = CG_HeightToWidth(iconheight);
	float iconindent = (boxwidth-iconwidth)/2.0;
	float bar_y;
	float char_width = 7;
	float char_height = 12;

	y = 376;
	x = 320 - count * boxwidth/2.0;

	bar_y = y + boxheight + 1;
	
	red[0] = 1.0f;
	red[1] = 0;
	red[2] = 0;
	red[3] = 1.0f;
	
	yellow[0] = 1.0f;
	yellow[1] = 1.0f;
	yellow[2] = 0;
	yellow[3] = 1.0f;
	
	green[0] = 0;
	green[1] = 1.0f;
	green[2] = 0;
	green[3] = 1.0f;

	if (!cgs.media.weaponSelectShader13) {
		cgs.media.weaponSelectShader13 = trap_R_RegisterShaderNoMip("weapselectRect2");
	}

	memcpy(bg, green, sizeof(bg));
	
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}
		
		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}
		ammo = ammoSaved;
		
		max = CG_FullAmmo(i);
			
		ammo = (ammo*100)/max;
			
		if(ammo >=100)
			ammo=100;
			
		br=ammo * barwidth / 100;
				
		if(i!=WP_GAUNTLET && i!=WP_GRAPPLING_HOOK){
			if(ammo <= 20) {
				CG_FillRect( x+barindent, bar_y, br, 2, red);
				memcpy(bg, red, sizeof(bg));
			} else if(ammo <= 50) {
				CG_FillRect( x+barindent, bar_y, br, 2, yellow);
				memcpy(bg, yellow, sizeof(bg));
			} else {
				CG_FillRect( x+barindent, bar_y, br, 2, green);
				memcpy(bg, green, sizeof(bg));
			}
		}
			
		if ( i == weaponSelect) {
			trap_R_SetColor(bg);
			CG_DrawPic( x - (boxshaderwidth - boxwidth)/2.0, y, boxshaderwidth, boxheight, cgs.media.weaponSelectShader13);
			trap_R_SetColor(NULL);
		}
		CG_RegisterWeapon( i );	
		CG_DrawPic( x+iconindent, y+3, iconwidth, iconheight, cg_weapons[i].weaponIcon );

		if (!ammoSaved){
			//CG_DrawPic( x, y, boxwidth, boxheight, cgs.media.noammoShader );
			CG_DrawPic( x, y, CG_HeightToWidth(boxwidthreal-1), boxheight-1, cgs.media.noammoShader );
		}	
			
		if(ammoSaved!=-1){
			s = va("%i", ammoSaved );
			w = CG_HeightToWidth(CG_DrawStrlen( s ) * char_width);
			CG_DrawStringExtFloat(x + (boxwidth - w)/2.0, y+3+iconheight+2, s, color, qtrue, qfalse, CG_HeightToWidth(char_width), char_height, 0);
		}
			
		x += boxwidth;
                //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}	
}

void CG_DrawWeaponBar14(int count, int bits, float *color){

	int x,y;
	int i;
	int ammo;
	int ammoSaved;
	int max;
	float br;
	float w;
	char *s;
	float red[4];
	float yellow[4];
	float cyan[4];
	float bg[4];
	int weaponSelect = CG_GetWeaponSelect();
	float boxheight = 41.0;
	float boxwidthreal = boxheight*0.8;
	float boxwidth = CG_HeightToWidth(boxwidthreal);
	float boxshaderwidth = CG_HeightToWidth(boxheight);
	float barindent = CG_HeightToWidth(4);
	float barwidth = boxwidth-barindent*2;
	float iconheight = 22.0;
	float iconwidth = CG_HeightToWidth(iconheight);
	float iconindent = (boxwidth-iconwidth)/2.0;
	float bar_y;
	float char_width = 7;
	float char_height = 12;

	y = 376;
	x = 320 - count * boxwidth/2.0;

	bar_y = y + boxheight + 1;
	
	red[0] = 1.0f;
	red[1] = 0;
	red[2] = 0;
	red[3] = 1.0f;
	
	yellow[0] = 1.0f;
	yellow[1] = 1.0f;
	yellow[2] = 0;
	yellow[3] = 1.0f;
	
	cyan[0] = 0.138;
	cyan[1] = 0.812;
	cyan[2] = 1.0;
	cyan[3] = 1.0f;

	memcpy(bg, cyan, sizeof(bg));
	
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}
		
		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}
		ammo = ammoSaved;
		
		max = CG_FullAmmo(i);
			
		ammo = (ammo*100)/max;
			
		if(ammo >=100)
			ammo=100;
			
		br=ammo * barwidth / 100;
				
		if(i!=WP_GAUNTLET && i!=WP_GRAPPLING_HOOK){
			if(ammo <= 20) {
				CG_FillRect( x+barindent, bar_y, br, 2, red);
				memcpy(bg, red, sizeof(bg));
			} else if(ammo <= 50) {
				CG_FillRect( x+barindent, bar_y, br, 2, yellow);
				memcpy(bg, yellow, sizeof(bg));
			} else {
				CG_FillRect( x+barindent, bar_y, br, 2, cyan);
				memcpy(bg, cyan, sizeof(bg));
			}
		}
			
		if ( i == weaponSelect) {
			trap_R_SetColor(bg);
			CG_DrawPic( x - (boxshaderwidth - boxwidth)/2.0, y, boxshaderwidth, boxheight, cgs.media.weaponSelectShaderTech);
			CG_DrawPic( x - (boxshaderwidth - boxwidth)/2.0, y, boxshaderwidth, boxheight, cgs.media.weaponSelectShaderTechBorder);
			trap_R_SetColor(NULL);
		}
		CG_RegisterWeapon( i );	
		CG_DrawPic( x+iconindent, y+3, iconwidth, iconheight, cg_weapons[i].weaponIcon );

		if (!ammoSaved){
			//CG_DrawPic( x, y, boxwidth, boxheight, cgs.media.noammoShader );
			CG_DrawPic( x, y, CG_HeightToWidth(boxwidthreal-1), boxheight-1, cgs.media.noammoShader );
		}	
			
		if(ammoSaved!=-1){
			s = va("%i", ammoSaved );
			w = CG_HeightToWidth(CG_DrawStrlen( s ) * char_width);
			CG_DrawStringExtFloat(x + (boxwidth - w)/2.0, y+3+iconheight+2, s, color, qtrue, qfalse, CG_HeightToWidth(char_width), char_height, 0);
		}
			
		x += boxwidth;
                //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}	
}

void CG_DrawWeaponBar15(int count, int bits, float *color){

	int x,y;
	int i;
	int ammo;
	int ammoSaved;
	int max;
	float br;
	float w;
	char *s;
	float red[4];
	float yellow[4];
	float cyan[4];
	float bg[4];
	int weaponSelect = CG_GetWeaponSelect();
	//float circleSz = 42;
	float circleSz = 43;
	float circleWidth = CG_HeightToWidth(circleSz);
	//float iconheight = 22.0;
	float iconheight = 20.0;
	float iconwidth = CG_HeightToWidth(iconheight);
	float bar_y;
	float text_y;
	float bar_xoffset = 0.6 * circleWidth/2.0;
	float char_width = 7;
	float char_height = 12;
	float circleDistance = 0.75 * circleWidth;

	y = 376 + circleSz/2.0;
	x = 320 - (count > 0 ? count-1 : 0) * circleDistance/2.0;

	text_y = y + circleSz/2.0 - 7;
	bar_y = text_y + char_height + 1;


	red[0] = 1.0f;
	red[1] = 0;
	red[2] = 0;
	red[3] = 1.0f;
	
	yellow[0] = 1.0f;
	yellow[1] = 1.0f;
	yellow[2] = 0;
	yellow[3] = 1.0f;
	
	cyan[0] = 0.138;
	cyan[1] = 0.812;
	cyan[2] = 1.0;
	cyan[3] = 1.0f;

	memcpy(bg, cyan, sizeof(bg));
	
	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
                //Sago: Do mad change of grapple placement:
                if(i==10)
                    continue;
                if(i==0)
                    i=10;
		if ( !( bits & ( 1 << i ) ) ) {
                    if(i==10)
                        i=0;
		    continue;
		}
		
		if (cg_predictWeapons.integer) {
			ammoSaved=cg.predictedPlayerState.ammo[i];
		} else {
			ammoSaved=cg.snap->ps.ammo[i];
		}
		ammo = ammoSaved;
		
		max = CG_FullAmmo(i);
			
		ammo = (ammo*100)/max;
			
		if(ammo >=100)
			ammo=100;
			
		br=ammo * (bar_xoffset*2) / 100;

		if(i!=WP_GAUNTLET && i!=WP_GRAPPLING_HOOK){
			if(ammo <= 20) {
				CG_FillRect( x - bar_xoffset, bar_y, br, 2, red);
				memcpy(bg, red, sizeof(bg));
			} else if(ammo <= 50) {
				CG_FillRect( x - bar_xoffset, bar_y, br, 2, yellow);
				memcpy(bg, yellow, sizeof(bg));
			} else {
				CG_FillRect( x - bar_xoffset, bar_y, br, 2, cyan);
				memcpy(bg, cyan, sizeof(bg));
			}
		}
			
		if ( i == weaponSelect) {
			trap_R_SetColor(bg);
			CG_DrawPic( x - circleWidth/2.0, y - circleSz/2.0, circleWidth, circleSz, cgs.media.weaponSelectShaderCircleGlow);
			bg[3] = 0.5;
			trap_R_SetColor(bg);
			CG_DrawPic( x - circleWidth/2.0, y - circleSz/2.0, circleWidth, circleSz, cgs.media.weaponSelectShaderCircle);
			trap_R_SetColor(NULL);
		}
		CG_RegisterWeapon( i );	
		CG_DrawPic( x - iconwidth/2.0, y - iconheight/2.0, iconwidth, iconheight, cg_weapons[i].weaponIcon );

		//if (!ammoSaved){
		//	bg[3] = 0.25;
		//	trap_R_SetColor(bg);
		//	CG_DrawPic( x - circleWidth/2.0, y - circleSz/2.0, circleWidth, circleSz, cgs.media.noammoCircleShader );
		//	trap_R_SetColor(NULL);
		//}	
			
		if(ammoSaved!=-1){
			s = va("%i", ammoSaved );
			w = CG_HeightToWidth(CG_DrawStrlen( s ) * char_width);
			if (ammoSaved > 0) {
				memcpy(bg, color, sizeof(bg));
			} else {
				bg[3] = color[3];
			}
			CG_DrawStringExtFloat(x - w/2.0, text_y, s, bg, qtrue, qfalse, CG_HeightToWidth(char_width), char_height, 0);
		}
			
		x += circleDistance;
		
                //Sago: Undo mad change of weapons
                if(i==10)
                        i=0;
	}	
}


/*
===============
CG_WeaponSelectable
===============
*/
static qboolean CG_WeaponSelectable( int i ) {
	snapshot_t *snap = cg.nextSnap ? cg.nextSnap : cg.snap;
	if ( !snap->ps.ammo[i] ) {
		return qfalse;
	}
	if (cg_predictWeapons.integer) {
		if ( ! (cg.predictedPlayerState.stats[ STAT_WEAPONS ] & ( 1 << i ))) {
			return qfalse;
		}
	} else if ( ! (snap->ps.stats[ STAT_WEAPONS ] & ( 1 << i ) ) ) {
			return qfalse;
	}

	return qtrue;
}

/*
===============
CG_NextWeapon_f
===============
*/
void CG_NextWeapon_f( void ) {
	int		i;
	int		original;

	if ( !cg.snap ) {
		return;
	}
	if ( cg.snap->ps.pm_flags & PMF_FOLLOW ) {
		return;
	}

	cg.weaponSelectTime = cg.time;
	original = cg.weaponSelect;
        //Part of mad hook select code:
        if(cg.weaponSelect == WP_GRAPPLING_HOOK)
            cg.weaponSelect = 0;

	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
		cg.weaponSelect++;
		if ( cg.weaponSelect == MAX_WEAPONS ) {
			cg.weaponSelect = 0;
		}
		if ( cg.weaponSelect == WP_GAUNTLET ) {
			continue;		// never cycle to gauntlet
		}
                //Sago: Mad change of grapple order
                if( cg.weaponSelect == WP_GRAPPLING_HOOK)  {
                    continue;
                }
                if( cg.weaponSelect == 0)
                    cg.weaponSelect = WP_GRAPPLING_HOOK;
                if ( cg.weaponSelect == WP_GRAPPLING_HOOK && !cg_cyclegrapple.integer ) {
                    cg.weaponSelect = 0;
                    continue;		// never cycle to grapple unless the client wants it
		}
		if ( CG_WeaponSelectable( cg.weaponSelect ) ) {
			break;
		}
                if( cg.weaponSelect == WP_GRAPPLING_HOOK)
                    cg.weaponSelect = 0;
	}
	if ( i == MAX_WEAPONS ) {
		cg.weaponSelect = original;
	}
}

/*
===============
CG_PrevWeapon_f
===============
*/
void CG_PrevWeapon_f( void ) {
	int		i;
	int		original;

	if ( !cg.snap ) {
		return;
	}
	if ( cg.snap->ps.pm_flags & PMF_FOLLOW ) {
		return;
	}

	cg.weaponSelectTime = cg.time;
	original = cg.weaponSelect;
        //Part of mad hook select code:
        if(cg.weaponSelect == WP_GRAPPLING_HOOK)
            cg.weaponSelect = 0;

	for ( i = 0 ; i < MAX_WEAPONS ; i++ ) {
		cg.weaponSelect--;
		if ( cg.weaponSelect == -1 ) {
			cg.weaponSelect = MAX_WEAPONS - 1;
		}
		if ( cg.weaponSelect == WP_GAUNTLET ) {
			continue;		// never cycle to gauntlet
		}
                //Sago: Mad change of grapple order
                if( cg.weaponSelect == WP_GRAPPLING_HOOK)  {
                    continue;
                }
                if( cg.weaponSelect == 0)
                    cg.weaponSelect = WP_GRAPPLING_HOOK;
                if ( cg.weaponSelect == WP_GRAPPLING_HOOK && !cg_cyclegrapple.integer ) {
                    cg.weaponSelect = 0;
                    continue;		// never cycle to grapple unless the client wants it
		}
		if ( CG_WeaponSelectable( cg.weaponSelect ) ) {
			break;
		}
                if( cg.weaponSelect == WP_GRAPPLING_HOOK)
                    cg.weaponSelect = 0;
	}
	if ( i == MAX_WEAPONS ) {
		cg.weaponSelect = original;
	}
}

/*
===============
CG_Weapon_f
===============
*/
void CG_Weapon_f( void ) {
	int		num;

	if ( !cg.snap ) {
		return;
	}
    if(cgs.gametype==GT_ELIMINATION && cg.clientNum>=0 && cg.clientNum<MAX_CLIENTS && atoi(CG_Argv(1))==7 &&
       cgs.clientinfo[cg.clientNum].team!=TEAM_SPECTATOR &&
       ((cg.snap->ps.pm_flags&PMF_FOLLOW) || cg.snap->ps.pm_type==PM_SPECTATOR || cg.snap->ps.stats[STAT_HEALTH]<=0)) {
        trap_SendClientCommand("followprev");return;
    }
	if ( cg.snap->ps.pm_flags & PMF_FOLLOW ) {
		return;
	}

	num = atoi( CG_Argv( 1 ) );

	if ( num < 1 || num > MAX_WEAPONS-1 ) {
		return;
	}

	cg.weaponSelectTime = cg.time;

	if ( !( cg.snap->ps.stats[STAT_WEAPONS] & ( 1 << num )) 
			&& (!cg_predictWeapons.integer 
				|| (cg_predictWeapons.integer && !( cg.predictedPlayerState.stats[STAT_WEAPONS] & ( 1 << num )))
			   )
	   ) {
		return;		// don't have the weapon
	}

	cg.weaponSelect = num;
}

/*
===================
CG_OutOfAmmoChange

The current weapon has just run out of ammo
===================
*/
void CG_OutOfAmmoChange( void ) {
	int		i;
	char *p1, *p2;
	qboolean formatError = qfalse;

    if(!cg_autoSwitchEmpty.integer)return;
	cg.weaponSelectTime = cg.time;

	p1 = cg_weaponOrder.string;
	p2 = p1 + strlen(p1);

	do {
		if (p2 <= p1) {
			// in case of empty string
			break;
		}
		p2--;
		if (*p2 != '/') {
			formatError = qtrue;
			break;
		}
		if (p2 <= p1) {
			// we just passed the first '/', stop
			break;
		}
		do {
			p2--;
			if (!isdigit(*p2)) {
				formatError = qtrue;
				break;
			}
		} while (p2 > p1 && *(p2-1) != '/');
		if (formatError) {
			break;
		}
		i = atoi(p2);

		if (i <= WP_NONE || i >= WP_NUM_WEAPONS) {
			CG_Printf("Error: weapon in cg_weaponOrder out of range!\n");
			continue;
		}

		if ( CG_WeaponSelectable( i ) ) {
			cg.weaponSelect = i;
			return;
		}
	} while (p2 > p1);

	if (formatError) {
		CG_Printf("Error: invalid cg_weaponOrder format\n");
	}

	for ( i = MAX_WEAPONS-1 ; i > 0 ; i-- ) {
		if ( CG_WeaponSelectable( i ) && i != WP_GRAPPLING_HOOK ) {
			cg.weaponSelect = i;
			break;
		}
	}
}



/*
===================================================================================================

WEAPON EVENTS

===================================================================================================
*/

/*
================
CG_FireWeapon

Caused by an EV_FIRE_WEAPON event
================
*/
void CG_FireWeapon( centity_t *cent ) {
	entityState_t *ent;
	int				c;
	weaponInfo_t	*weap;

	//if(BG_IsElimTeamGT(cgs.gametype) && cgs.roundStartTime>cg.time && cg.warmup == 0)
	//	return; //if we havn't started in ELIMINATION then do not fire

	ent = &cent->currentState;
	if ( ent->weapon == WP_NONE ) {
		return;
	}
	if ( ent->weapon >= WP_NUM_WEAPONS ) {
		CG_Error( "CG_FireWeapon: ent->weapon >= WP_NUM_WEAPONS" );
		return;
	}
    if(cg_debugEvents.integer)CG_Printf("OVA_WEAPON_FIRE weapon=%i owner=%i\n",ent->weapon,ent->number);
	weap = &cg_weapons[ ent->weapon ];

	// mark the entity as muzzle flashing, so when it is added it will
	// append the flash to the weapon model
	cent->muzzleFlashTime = cg.time;

	// lightning gun only does this this on initial press
	if ( ent->weapon == WP_LIGHTNING ) {
		// we could get EV_FIRE_WEAPON as a separate event (not on the player entity)
		// due to SendPendingPredictableEvents()
		if (ent->eType != ET_PLAYER && ent->clientNum >= 0 && ent->clientNum < MAX_CLIENTS) {
			centity_t *playerCEnt = &cg_entities[ent->clientNum];
			if (!playerCEnt->currentValid || playerCEnt->pe.lightningFiring) {
				// make sure the impact sounds still get played
				CG_PredictWeaponEffects(cent);
				return;
			}
		} else if ( cent->pe.lightningFiring ) {
			// make sure the impact sounds still get played
			CG_PredictWeaponEffects(cent);
			return;
		}
	}

	// play quad sound if needed
	if ( cent->currentState.powerups & ( 1 << PW_QUAD ) ) {
		trap_S_StartSound (NULL, cent->currentState.number, CHAN_ITEM, cgs.media.quadSound );
	}

	// play a sound
	for ( c = 0 ; c < 4 ; c++ ) {
		if ( !weap->flashSound[c] ) {
			break;
		}
	}
	if ( c > 0 ) {
		c = rand() % c;
		if ( weap->flashSound[c] )
		{
			trap_S_StartSound( NULL, ent->number, CHAN_WEAPON, weap->flashSound[c] );
		}
	}

	// do brass ejection
	if ( weap->ejectBrassFunc && cg_brassTime.integer > 0 ) {
		weap->ejectBrassFunc( cent );
	}

//unlagged - attack prediction #1
	CG_PredictWeaponEffects( cent );
//unlagged - attack prediction #1
}


/*
==========================
CG_Explosionia LEILEI
==========================

static void CG_Explosionia ( centity_t *cent ) {
	localEntity_t	*le;
	ec3_t			velocity, xvelocity;
	vec3_t			offset, xoffset;
	float			waterScale = 1.0f;
	vec3_t			v[3];

	if ( cg_brassTime.integer <= 0 ) {
		return;
	}

	le = CG_AllocLocalEntity();
	

	velocity[0] = -50 + 100 * crandom();
	velocity[1] = -50 + 100 * crandom();
	velocity[2] = -50 + 100 * crandom();

	le->leType = LE_FALL_SCALE_FADE;
	le->startTime = cg.time;
	le->endTime = le->startTime + cg_brassTime.integer + ( cg_brassTime.integer / 4 ) * random();

	//le->pos.trType = TR_GRAVITY;
	le->pos.trTime = cg.time - (rand()&15);

	AnglesToAxis( cent->lerpAngles, v );

	offset[0] = 8;
	offset[1] = -4;
	offset[2] = 24;

	xoffset[0] = offset[0] * v[0][0] + offset[1] * v[1][0] + offset[2] * v[2][0];
	xoffset[1] = offset[0] * v[0][1] + offset[1] * v[1][1] + offset[2] * v[2][1];
	xoffset[2] = offset[0] * v[0][2] + offset[1] * v[1][2] + offset[2] * v[2][2];
	VectorAdd( cent->lerpOrigin, xoffset, re->origin );

	VectorCopy( re->origin, le->pos.trBase );

	if ( CG_PointContents( re->origin, -1 ) & CONTENTS_WATER ) {
		waterScale = 0.10f;
	}

	xvelocity[0] = velocity[0] * v[0][0] + velocity[1] * v[1][0] + velocity[2] * v[2][0];
	xvelocity[1] = velocity[0] * v[0][1] + velocity[1] * v[1][1] + velocity[2] * v[2][1];
	xvelocity[2] = velocity[0] * v[0][2] + velocity[1] * v[1][2] + velocity[2] * v[2][2];
	VectorScale( xvelocity, waterScale, le->pos.trDelta );

	le->bounceFactor = 0.4 * waterScale;

	le->angles.trType = TR_LINEAR;
	le->angles.trTime = cg.time;
	le->angles.trBase[0] = rand()&31;
	le->angles.trBase[1] = rand()&31;
	le->angles.trBase[2] = rand()&31;
	le->angles.trDelta[0] = 2;
	le->angles.trDelta[1] = 1;
	le->angles.trDelta[2] = 0;
	le = CG_SmokePuff( le->origin, le->velocity, 
					  30,		// radius
					  1, 1, 1, 1,	// color
					  2000,		// trailTime
					  cg.time,		// startTime
					  0,		// fadeInTime
					  0,		// flags
					  cgs.media.lbumShader1 );
	le->leFlags = LEF_TUMBLE;
	le->leBounceSoundType = LEBS_NONE;
	le->leMarkType = LEMT_NONE;
}

*/

/*
=================
CG_MissileHitWall

Caused by an EV_MISSILE_MISS event, or directly by local bullet tracing
=================
*/
/* RUNTIME110: bounded local-entity pool, collision and normal gravity; round cleanup
 * is shared with casings. No additional impact marks are emitted by fragments. */
/* RUNTIME111: one small glowing collision sprite per bullet/pellet wall hit. */
/* Preserve every High event. Carry fractional particles across events so
 * small bursts and individual pellets obey the same half/quarter amounts. */
int CG_WeaponSparkCount(int weapon, int highCount) {
    static unsigned int remainder[WP_NUM_WEAPONS];
    unsigned int amount;
    const int density = cg_wallSparkDensity.integer;

    if (density >= 2) {
        return highCount;
    }
    amount = remainder[weapon] + (unsigned int)highCount * (density == 1 ? 2 : 1);
    remainder[weapon] = amount & 3u;
    return amount >> 2;
}
static void OVA_WallSpark(vec3_t origin, vec3_t normal, qboolean blue, qboolean metal) {
    localEntity_t *le;
    vec3_t n,side,tangent;
    VectorCopy(normal,n);
    if(VectorNormalize(n)<0.1f) return;
    PerpendicularVector(side,n); CrossProduct(n,side,tangent);
    le=CG_AllocLocalEntity(); le->leType=LE_FRAGMENT; le->leFlags=LEF_OVA_SPARK;
    le->startTime=cg.time; le->endTime=cg.time+2200+(rand()%601);
    if(cg_modernWeaponEffects.integer && !metal && cg_addMarks.integer &&
       cg_effectOpacity[OVA_OPACITY_MARKS]>0.f && cgs.media.smokePuffShader) {
        vec3_t drift;
        VectorScale(n,23.f,drift);
        drift[2]+=7.f;
        CG_SmokePuff(le->pos.trBase,drift,4.2f,.59f,.52f,.43f,
            .18f*cg_effectOpacity[OVA_OPACITY_MARKS],215,cg.time,0,0,cgs.media.smokePuffShader);
    }
    if(cg_modernWeaponEffects.integer) le->endTime=cg.time+260+(le->endTime-cg.time-2200)/3;
    le->bounceFactor=0.48f; le->pos.trType=TR_GRAVITY; le->pos.trTime=cg.time;
    VectorMA(origin,1.8f,n,le->pos.trBase); VectorCopy(le->pos.trBase,le->refEntity.origin);
    VectorScale(n,150.0f+random()*90.0f,le->pos.trDelta);
    VectorMA(le->pos.trDelta,crandom()*85.0f,side,le->pos.trDelta);
    VectorMA(le->pos.trDelta,crandom()*85.0f,tangent,le->pos.trDelta);
    le->pos.trDelta[2]+=55.0f;
    le->refEntity.reType=RT_SPRITE; le->refEntity.radius=(1.15f+random()*0.3f)*(blue?0.60f:0.75f);
    le->refEntity.customShader=cgs.media.ovaImpactSparkShader;
    le->refEntity.shaderRGBA[0]=blue?95:(cg_modernWeaponEffects.integer?255:210); le->refEntity.shaderRGBA[1]=blue?195:(cg_modernWeaponEffects.integer?188:130);
    le->refEntity.shaderRGBA[2]=blue?255:42; le->refEntity.shaderRGBA[3]=255;
    if(metal && cg_modernWeaponEffects.integer) {
        VectorMA(le->pos.trDelta,95.f,n,le->pos.trDelta);
        le->refEntity.shaderRGBA[1]=220;
        le->refEntity.shaderRGBA[2]=132;
        le->refEntity.radius*=1.32f;
        le->endTime=cg.time+235;
    }
}
/* One bounded burst per explosion event. The existing local-entity pool owns
 * collision, sleeping and expiry. No renderer registration or world scan here. */
static void OVA_ImpactFragments(vec3_t origin, vec3_t normal, int count) {
    int i;byte color[4];vec3_t n,side,tangent,direction;
    VectorCopy(normal,n);if(VectorNormalize(n)<0.1f)return;
    PerpendicularVector(side,n);CrossProduct(n,side,tangent);
    color[0]=255;color[1]=165;color[2]=70;color[3]=255;
    for(i=0;i<count;i++) {
        localEntity_t *le=CG_AllocLocalEntity();
        le->leType=LE_FRAGMENT;le->leFlags=LEF_OVA_SPARK|LEF_OVA_OPACITY_EXPLOSION;
        le->startTime=cg.time;le->endTime=cg.time+900+rand()%501;
        le->bounceFactor=.45f;le->pos.trType=TR_GRAVITY;le->pos.trTime=cg.time;
        VectorMA(origin,2,n,le->pos.trBase);VectorCopy(le->pos.trBase,le->refEntity.origin);
        VectorMA(n,crandom()*.8f,side,direction);VectorMA(direction,crandom()*.8f,tangent,direction);
        VectorNormalize(direction);VectorScale(direction,250+random()*50,le->pos.trDelta);
        le->refEntity.reType=RT_SPRITE;le->refEntity.radius=.75f+random()*.75f;
        le->refEntity.customShader=cgs.media.ovaImpactSparkShader;
        memcpy(le->refEntity.shaderRGBA,color,4);
        OVA_ImpactLog("fragment",origin,normal,le->id);
    }
    /* Keep flying sparks; the normal burn mark is the sole wall decal. */
}
static void OVA_LightningSparks(vec3_t origin,vec3_t normal,int owner) {
    const int count = CG_WeaponSparkCount(WP_LIGHTNING, 2);
    int i;byte color[4];vec3_t n,side,tangent,direction;
    if (!count) return;
    VectorCopy(normal,n);if(VectorNormalize(n)<.1f)return;
    PerpendicularVector(side,n);CrossProduct(n,side,tangent);OVA_OwnerColor(owner,color);
    for(i=0;i<count;i++) {
        localEntity_t *le=CG_AllocLocalEntity();
        le->leType=LE_FRAGMENT;le->leFlags=LEF_OVA_SPARK|LEF_OVA_OPACITY_LIGHTNING;
        le->startTime=cg.time;le->endTime=cg.time+1000+rand()%251;
        le->bounceFactor=.45f;le->pos.trType=TR_GRAVITY;le->pos.trTime=cg.time;
        VectorMA(origin,1.8f,n,le->pos.trBase);VectorCopy(le->pos.trBase,le->refEntity.origin);
        VectorMA(n,crandom()*.4f,side,direction);VectorMA(direction,crandom()*.4f,tangent,direction);
        VectorNormalize(direction);VectorScale(direction,(i?200:250)+random()*50,le->pos.trDelta);
        le->refEntity.reType=RT_SPRITE;le->refEntity.radius=.6f+random()*.4f;
        /* Additive black is invisible regardless of alpha. A cached alpha
         * material preserves the existing black tint and fragment lifetime. */
        le->refEntity.customShader=(color[0] || color[1] || color[2])?
            cgs.media.ovaImpactSparkShader:cgs.media.ovaBlackSparkShader;
        memcpy(le->refEntity.shaderRGBA,color,4);
    }
}

void CG_RocketImpactDecal(const vec3_t origin, const vec3_t dir, predictedMissileStatus_t *status) {
    const qhandle_t shader = cgs.media.ovaRocketMarkShader ? cgs.media.ovaRocketMarkShader : cgs.media.burnMarkShader;
    const float radius = 64.0f;
    vec3_t start, end;
    trace_t surface;
    qboolean drawn;

    if (!shader || !cg_addMarks.integer) return;
    /* Impact positions can be rounded by the server event. Anchor the mark
     * to the actual nearby plane when the trace verifies it. */
    VectorMA(origin, 4.0f, dir, start);
    VectorMA(origin, -8.0f, dir, end);
    CG_Trace(&surface, start, NULL, NULL, end, -1, CONTENTS_SOLID);
    if (!surface.startsolid && surface.fraction < 1.0f && surface.entityNum == ENTITYNUM_WORLD &&
        DotProduct(dir, surface.plane.normal) > 0.5f) {
        if (surface.surfaceFlags & (SURF_NOIMPACT | SURF_NOMARKS | SURF_NODRAW | SURF_SKY)) return;
        drawn = CG_WeaponImpactMark(shader, surface.endpos, surface.plane.normal, qfalse, radius);
    } else {
        drawn = CG_WeaponImpactMark(shader, origin, dir, qfalse, radius);
    }
    if (drawn && status) status->missileFlags |= MF_ROCKET_DECAL_DRAWN;
}

static void CG_MissileHitWallEffect( int weapon, int clientNum, vec3_t origin, vec3_t dir,
        impactSound_t soundType, predictedMissileStatus_t *missileStatus, qboolean bulletSpark ) {
	qhandle_t		mod;
	qhandle_t		mark;
	qhandle_t		shader;
	sfxHandle_t		sfx;
	float			radius;
	float			light;
	vec3_t			lightColor;
	localEntity_t	*le;
	int				r;
	qboolean		alphaFade;
	qboolean		isSprite;
	int				duration;
	vec3_t			sprOrg;
	vec3_t			sprVel;

	mark = 0;
	radius = 32;
	sfx = 0;
	mod = 0;
	shader = 0;
	light = 0;
	lightColor[0] = 1;
	lightColor[1] = 1;
	lightColor[2] = 0;

    if(weapon==WP_PLASMAGUN)OVA_PlasmaImpactGibs(origin,dir);
    else if(weapon==WP_ROCKET_LAUNCHER || weapon==WP_GRENADE_LAUNCHER)
        OVA_BlastGibs(origin,dir,weapon);
	// set defaults
	isSprite = qfalse;
	duration = 600;

	switch ( weapon ) {
	default:
//#ifdef MISSIONPACK
	case WP_NAILGUN:
		if( soundType == IMPACTSOUND_FLESH ) {
			sfx = cgs.media.sfx_nghitflesh;
		} else if( soundType == IMPACTSOUND_METAL ) {
			sfx = cgs.media.sfx_nghitmetal;
		} else {
			sfx = cgs.media.sfx_nghit;
		}
		mark = cgs.media.holeMarkShader;
		radius = 16;
		break;
//#endif
	case WP_LIGHTNING:
		// no explosion at LG impact, it is added with the beam
		r = rand() & 3;
		if ( r < 2 ) {
			sfx = cgs.media.sfx_lghit2;
		} else if ( r == 2 ) {
			sfx = cgs.media.sfx_lghit1;
		} else {
			sfx = cgs.media.sfx_lghit3;
		}
		mark = cgs.media.energyMarkShader;
		radius = 2;
		break;
//#ifdef MISSIONPACK
	case WP_PROX_LAUNCHER:
		mod = cgs.media.dishFlashModel;
		shader = cgs.media.grenadeExplosionShader;
		sfx = cgs.media.sfx_proxexp;
		mark = cgs.media.burnMarkShader;
		radius = 64;
		light = 300;
		isSprite = qtrue;
		// LEILEI START enhancement
		if (cg_leiEnhancement.integer) {
		// some more fireball, fireball, fireball, fire fire!
		VectorMA( origin, 24, dir, sprOrg );
		VectorScale( dir, 64, sprVel );
		lightColor[0] = 0.7;	// subtler explosion colors
		lightColor[1] = 0.6;
		lightColor[2] = 0.4;
		VectorMA( origin, 4, dir, sprOrg );
		VectorScale( dir, 2, sprVel );
		VectorMA( origin, 4, dir, sprOrg );
		VectorScale( dir, 42, sprVel );
		CG_ParticleExplosion( "explode1", sprOrg, sprVel, 700, 10, 108 );
		VectorMA( origin, 4, dir, sprOrg );
		VectorScale( dir, 82, sprVel );
		CG_ParticleExplosion( "explode1", sprOrg, sprVel, 400, 11, 158 );
		VectorMA( origin, -5, dir, sprOrg );
		VectorScale( dir, 182, sprVel );
		CG_ParticleExplosion( "explode1", sprOrg, sprVel, 600, 47, 88 );
		VectorMA( origin, -5, dir, sprOrg );
		VectorScale( dir, 64, sprVel );
		CG_ParticleExplosion( "explode1", sprOrg, sprVel, 110, 72, 28 );
		mod = 0; // turns off the sprite (unfortunately, disables dlight)
		}
		// LEILEI END enhancement

		break;
//#endif
	case WP_GRENADE_LAUNCHER:
		mod = cgs.media.dishFlashModel;
		shader = cgs.media.grenadeExplosionShader;
		sfx = cgs.media.sfx_rockexp;
		mark = cgs.media.burnMarkShader;
		radius = 64;
		light = 300;
		isSprite = qtrue;
		duration = 750; /* Same GL3 + tail cycle in75% of its original time. */
		/* Runtime119: retain the single original animated explosion. */
		break;
	case WP_ROCKET_LAUNCHER:
		mod = cgs.media.dishFlashModel;
		shader = cgs.media.rocketExplosionShader;
		sfx = cgs.media.sfx_rockexp;
		light = 300;
		isSprite = qtrue;
		duration = 1000;
		VectorSet( lightColor, 1.0f, 0.58f, 0.27f );
		/* OPENVAMPARENA_RUNTIME108_SINGLE_ROCKET_IMPACT:
		 * Do not launch Rat's secondary moving explode1 particle cloud.
		 * The normal CG_MakeExplosion below is the single authoritative wall impact. */
		/* Runtime119: retain the single original animated explosion. */
		break;
	case WP_RAILGUN:
		/* RUNTIME111: no visual wall impact; damage events and sound remain. */
		sfx = cgs.media.sfx_plasmaexp;
		break;
	case WP_PLASMAGUN:
		/* RUNTIME111: no visual wall impact; damage events and sound remain. */
		sfx = cgs.media.sfx_plasmaexp;
		break;
	case WP_BFG:
		mod = cgs.media.dishFlashModel;
		shader = cgs.media.bfgExplosionShader;
		sfx = cgs.media.sfx_rockexp;
		mark = cgs.media.burnMarkShader;
		radius = 32;
		isSprite = qtrue;
		break;
	case WP_SHOTGUN:
		mod = 0;
		shader = cgs.media.bulletExplosionShader;
		mark = cgs.media.bulletMarkShader;
#if 0
//Some problems here
		if (cg_leiEnhancement.integer) {
			if( soundType == IMPACTSOUND_FLESH ) {
				mark = cgs.media.lbldShader2;
				} else if( soundType == IMPACTSOUND_METAL ) {
				r = rand() & 4;		if ( r < 3 ) {	mark = cgs.media.lmarkmetal1;
				} else if ( r == 2 ) { mark = cgs.media.lmarkmetal2;
				} else if ( r == 1 ) { mark = cgs.media.lmarkmetal3;
				} else { mark = cgs.media.lmarkmetal4;	}	
				} else {
				r = rand() & 4;		if ( r < 3 ) {	mark = cgs.media.lmarkbullet1;
				} else if ( r == 2 ) { mark = cgs.media.lmarkbullet2;
				} else if ( r == 1 ) { mark = cgs.media.lmarkbullet3;
				} else { mark = cgs.media.lmarkbullet4;
				}       }
			}
#endif
		sfx = 0;
		radius = 3;
		break;

//#ifdef MISSIONPACK
	case WP_CHAINGUN:
		mod = cgs.media.bulletFlashModel;
		if( soundType == IMPACTSOUND_FLESH ) {
			sfx = cgs.media.sfx_chghitflesh;
		} else if( soundType == IMPACTSOUND_METAL ) {
			sfx = cgs.media.sfx_chghitmetal;
		} else {
			sfx = cgs.media.sfx_chghit;
		}

		mark = cgs.media.bulletMarkShader;
#if 0
//Some problems here
		if (cg_leiEnhancement.integer) {

			if( soundType == IMPACTSOUND_FLESH ) {
				mark = cgs.media.lbldShader2;
			} else if( soundType == IMPACTSOUND_METAL ) {
				r = rand() & 4;		if ( r < 3 ) {	mark = cgs.media.lmarkmetal1;
				} else if ( r == 2 ) { mark = cgs.media.lmarkmetal2;
				} else if ( r == 1 ) { mark = cgs.media.lmarkmetal3;
				} else { mark = cgs.media.lmarkmetal4;	}	
				} else {
				r = rand() & 4;		if ( r < 3 ) {	mark = cgs.media.lmarkbullet1;
				} else if ( r == 2 ) { mark = cgs.media.lmarkbullet2;
				} else if ( r == 1 ) { mark = cgs.media.lmarkbullet3;
				} else { mark = cgs.media.lmarkbullet4;	}
				}
			}
#endif
		r = rand() & 3;
		if ( r < 2 ) {
			sfx = cgs.media.sfx_ric1;
		} else if ( r == 2 ) {
			sfx = cgs.media.sfx_ric2;
		} else {
			sfx = cgs.media.sfx_ric3;
		}

		radius = 8;
		break;
//#endif

	case WP_MACHINEGUN:
		mod = 0; /* keep only the decal and sparks */
		shader = 0;
		mark = cgs.media.bulletMarkShader;
#if 0
//Some problems here
		if (cg_leiEnhancement.integer) {
			if( soundType == IMPACTSOUND_FLESH ) {
				mark = cgs.media.lbldShader2;
				} else if( soundType == IMPACTSOUND_METAL ) {
				r = rand() & 4;		if ( r < 3 ) {	mark = cgs.media.lmarkmetal1;
				} else if ( r == 2 ) { mark = cgs.media.lmarkmetal2;
				} else if ( r == 1 ) { mark = cgs.media.lmarkmetal3;
				} else { mark = cgs.media.lmarkmetal4;	}	
				} else {
				r = rand() & 4;		if ( r < 3 ) {	mark = cgs.media.lmarkbullet1;
				} else if ( r == 2 ) { mark = cgs.media.lmarkbullet2;
				} else if ( r == 1 ) { mark = cgs.media.lmarkbullet3;
				} else { mark = cgs.media.lmarkbullet4;
				}   	 
			VectorMA( origin, 4, dir, sprOrg );
			VectorScale( dir, 82, sprVel );

 }
			}
#endif
		r = rand() & 3;
		if ( r == 0 ) {
			sfx = cgs.media.sfx_ric1;
		} else if ( r == 1 ) {
			sfx = cgs.media.sfx_ric2;
		} else {
			sfx = cgs.media.sfx_ric3;
		}

		radius = 6;
		break;
	}

	if ( sfx && (weapon != WP_ROCKET_LAUNCHER ||
	     (!CG_OVARocketSoundSuppressed() && (!missileStatus ||
	      !(missileStatus->missileFlags & MF_ROCKET_SOUND_PLAYED)))) ) {
		if (weapon == WP_ROCKET_LAUNCHER && missileStatus)
			missileStatus->missileFlags |= MF_ROCKET_SOUND_PLAYED;
        if(cg_debugEvents.integer && (weapon==WP_NAILGUN || weapon==WP_CHAINGUN || weapon==WP_MACHINEGUN))
            CG_Printf("OVA_IMPACT_PLAY weapon=%i type=%i sound=%i\n",weapon,soundType,sfx);
		CG_StartActorSound( origin, ENTITYNUM_WORLD, CHAN_AUTO, sfx, clientNum );
	}

    mark=OVA_SelectedWeaponMark(weapon,mark);
	if(weapon==WP_RAILGUN)radius=24;
	if(weapon==WP_PLASMAGUN)radius=16;
	OVA_ImpactLog("CG_MissileHitWall",origin,dir,-1);
	//
	// create the explosion
	//
    if((weapon==WP_ROCKET_LAUNCHER || weapon==WP_GRENADE_LAUNCHER) && cg_effectOpacity[OVA_OPACITY_EXPLOSION]<=0) {
        if(missileStatus)CG_RemoveOldMissileExplosion(missileStatus);
        /* Scorch marks and the existing gib impulse are independent. */
        if(weapon==WP_GRENADE_LAUNCHER)radius*=0.75f;
    } else if ( mod ) {
		le = CG_MakeExplosion( origin, dir, mod, shader, duration, isSprite);
        if (isSprite && soundType != IMPACTSOUND_FLESH &&
            (weapon == WP_ROCKET_LAUNCHER || weapon == WP_GRENADE_LAUNCHER))
            CG_SetBlastSupport(le, dir);
		OVA_ImpactLog("CG_MakeExplosion",origin,dir,le->id);
		if (weapon == WP_ROCKET_LAUNCHER || weapon == WP_GRENADE_LAUNCHER) { le->leFlags|=LEF_OVA_OPACITY_EXPLOSION; le->radius=0.75f; light*=0.75f; if(weapon==WP_GRENADE_LAUNCHER)radius*=0.75f; }
		if (CG_RaceActorVisualScale(clientNum)<1.0f) {
			int axis;
			le->radius = 0.5f * (le->radius > 0.0f ? le->radius : 1.0f);
			light *= 0.5f;
			if (!isSprite) {
				for (axis = 0; axis < 3; ++axis) VectorScale(le->refEntity.axis[axis], 0.5f, le->refEntity.axis[axis]);
				le->refEntity.nonNormalizedAxes = qtrue;
			}
		}
		if (missileStatus) {
			// if this explosion replaces a wrongfully predicted
			// explosion of a missile, remove the old explosion now
			CG_RemoveOldMissileExplosion(missileStatus);
			missileStatus->expLEntityID = le->id;
		}
		le->light = light;
		VectorCopy( lightColor, le->lightColor );
		if ( weapon == WP_RAILGUN ) {
			// colorize with client color
			VectorCopy( cgs.clientinfo[clientNum].color1, le->color );
			le->refEntity.shaderRGBA[0] = le->color[0] * 0xff;
			le->refEntity.shaderRGBA[1] = le->color[1] * 0xff;
			le->refEntity.shaderRGBA[2] = le->color[2] * 0xff;
			le->refEntity.shaderRGBA[3] = 0xff;
		}
	}

	//
	// impact mark
	//
		/* OPENVAMPARENA_RUNTIME108_IMPACT_DEBRIS:
	 * Short, small and fast fragments. The LG has no separate impact particles by default. */
	if (bulletSpark) {
		OVA_WallSpark(origin,dir,qfalse,soundType==IMPACTSOUND_METAL);
	}
	/* Runtime118: one randomized burst replaces parallel legacy streaks. */
    if (soundType != IMPACTSOUND_FLESH && (weapon == WP_ROCKET_LAUNCHER || weapon == WP_GRENADE_LAUNCHER) &&
        cg_effectOpacity[OVA_OPACITY_EXPLOSION] > 0) {
        OVA_ImpactFragments(origin, dir, CG_WeaponSparkCount(weapon, 12));
    }
    if (weapon == WP_RAILGUN || weapon == WP_PLASMAGUN) {
        const int opacity = weapon == WP_RAILGUN ? OVA_OPACITY_RAIL : OVA_OPACITY_PLASMA;
        if (soundType != IMPACTSOUND_FLESH && cg_effectOpacity[opacity] > 0) {
            OVA_EnergyWallContact(weapon,clientNum,origin,dir);
        }
        return; /* Fading energy contact only; no additional black mark. */
    }
    if (weapon == WP_LIGHTNING) {
        if (soundType != IMPACTSOUND_FLESH && cg_effectOpacity[OVA_OPACITY_LIGHTNING] > 0) {
            OVA_LightningSparks(origin,dir,clientNum); /* Event only, never the render40Hz path. */
            OVA_LightningWallContact(clientNum,origin,dir);
        }
        return;
    }
    if (soundType == IMPACTSOUND_FLESH) return;
    if (weapon == WP_ROCKET_LAUNCHER) {
        CG_RocketImpactDecal(origin, dir, missileStatus);
        return;
    }
    if (!mark) return;
    if (weapon == WP_GRENADE_LAUNCHER &&
        dir[2] > .99f && cg_addMarks.integer) {
        vec3_t start, end;
        trace_t surface;

        /* A fuse expiry supplies an upward placeholder normal. Anchor a
         * nearby scorch mark to real terrain under the grenade. */
        VectorCopy(origin, start);
        VectorCopy(origin, end);
        start[2] += 2;
        end[2] -= 48;
        CG_Trace(&surface, start, NULL, NULL, end, -1, CONTENTS_SOLID);
        if (!surface.startsolid && !surface.allsolid && surface.fraction < 1 &&
            surface.entityNum == ENTITYNUM_WORLD && surface.plane.normal[2] >= .5f &&
            !(surface.surfaceFlags & (SURF_NOIMPACT | SURF_NOMARKS | SURF_NODRAW | SURF_SKY))) {
            CG_WeaponImpactMark(mark, surface.endpos, surface.plane.normal, qfalse, radius);
            return;
        }
    }
    alphaFade = (mark == cgs.media.energyMarkShader);	// plasma fades alpha, all others fade color
	CG_WeaponImpactMark( mark, origin, dir, alphaFade, radius );
}


void CG_MissileHitWall(int weapon, int clientNum, vec3_t origin, vec3_t dir,
        impactSound_t soundType, predictedMissileStatus_t *missileStatus) {
    const qboolean bulletSpark = soundType != IMPACTSOUND_FLESH &&
        (weapon == WP_MACHINEGUN || weapon == WP_SHOTGUN) && CG_WeaponSparkCount(weapon, 1);
    CG_MissileHitWallEffect(weapon, clientNum, origin, dir, soundType, missileStatus, bulletSpark);
}


/*
=================
CG_MissileHitPlayer
=================
*/
/* Cosmetic MG/SG continuation after an existing flesh-hit decision.
 * One first-solid world trace; never skip a brush to find a nicer wall.
 * Existing ImpactMark owns clipping, material selection, lifetime and quotas. */
static void OVA_HitscanWallBlood(const vec3_t start,const vec3_t hit,int victim,int weapon) {
    static int window,attempts,lastAt[MAX_CLIENTS],markedAt[MAX_CLIENTS];
    static vec3_t markedPoint[MAX_CLIENTS];
    vec3_t direction,end,delta;trace_t tr;float distance,radius;
    if(weapon!=WP_MACHINEGUN && weapon!=WP_SHOTGUN)return;
    if(!cg_gore.integer || !cg_blood.integer || !cg_bloodDecals.integer ||
       !cgs.media.bloodMarkShader || victim<0 || victim>=MAX_CLIENTS)return;
    if(cg.time<window) {
        memset(lastAt,0,sizeof(lastAt));memset(markedAt,0,sizeof(markedAt));
        attempts=0;window=cg.time;
    }
    if(cg.time-window>=100){attempts=0;window=cg.time;}
    if(attempts>=8 || (lastAt[victim] && cg.time-lastAt[victim]<250))return;
    VectorSubtract(hit,start,direction);distance=VectorNormalize(direction);
    if(distance<1)return;
    lastAt[victim]=cg.time?cg.time:1;attempts++;
    if(CG_PointContents(hit,-1)&(CONTENTS_WATER|CONTENTS_LAVA|CONTENTS_SLIME|CONTENTS_NODROP))return;
    VectorMA(hit,192,direction,end);
    CG_Trace(&tr,hit,NULL,NULL,end,victim,CONTENTS_SOLID);
    if(tr.fraction>=1 || tr.startsolid || tr.allsolid || tr.entityNum!=ENTITYNUM_WORLD ||
       (tr.surfaceFlags&(SURF_NOIMPACT|SURF_NOMARKS|SURF_SKY|SURF_NODRAW)) ||
       fabs(tr.plane.normal[2])>=.65f)return;
    /* Repeated pellets/MG hits at the same place do not stack a fresh mark. */
    VectorSubtract(tr.endpos,markedPoint[victim],delta);
    if(markedAt[victim] && cg.time-markedAt[victim]<1000 && VectorLengthSquared(delta)<24*24)return;
    VectorCopy(tr.endpos,markedPoint[victim]);markedAt[victim]=cg.time?cg.time:1;
    /* Close walls receive a stronger first mark. Distant impacts remain
     * small, and the existing first-solid trace and mark limits still apply. */
    distance=tr.fraction*192.0f;
    radius=(weapon==WP_SHOTGUN?7.0f:5.0f)*(1.0f-.60f*distance/192.0f);
    CG_ImpactMark(cgs.media.bloodMarkShader,tr.endpos,tr.plane.normal,
        (float)((cg.time+victim*37)%360),1,1,1,.8f,qtrue,radius,qfalse);
    if(OVA_GS(DEBUG))CG_Printf("OVA HIT WALL BLOOD weapon=%d victim=%d point=%.3f,%.3f,%.3f distance=%.3f\n",
        weapon,victim,tr.endpos[0],tr.endpos[1],tr.endpos[2],tr.fraction*192);
}

static void CG_HitBloodPuff(const vec3_t origin, const vec3_t velocity, float radius, int duration) {
	localEntity_t *puff;

	if (!cg_gore.integer || !cg_blood.integer || !OVA_AdmitBlood()) {
		return;
	}
	puff = CG_SmokePuff(origin, velocity, radius, 1, 1, 1, 1, duration,
	                    cg.time, 0, 0, cgs.media.lbldShader1);
	OVA_TagBlood(puff);
}

void CG_MissileHitPlayer( int weapon, vec3_t origin, vec3_t dir, int entityNum, 
	       predictedMissileStatus_t *missileStatus) {
	if (weapon == WP_LIGHTNING) {
		CG_MissileHitWall( weapon, 0, origin, dir, IMPACTSOUND_FLESH, missileStatus );
		return;
	}
// LEILEI ENHANCEMENT
	if (cg_hitBlood.integer && cg_leiEnhancement.integer) {
		CG_HitBloodPuff(origin, dir, 22, 900);
		CG_SpurtBlood( origin, dir, 1);
//		CG_SpurtBlood( origin, dir, 4);
//		CG_SpurtBlood( origin, dir, -12);
		}

	else
	CG_Bleed( origin, dir, entityNum );

	// some weapons will make an explosion with the blood, while
	// others will just make the blood
	switch ( weapon ) {
	case WP_GRENADE_LAUNCHER:
	case WP_ROCKET_LAUNCHER:
//#ifdef MISSIONPACK
	case WP_NAILGUN:
	case WP_CHAINGUN:
	case WP_PROX_LAUNCHER:
//#endif
		CG_MissileHitWall( weapon, 0, origin, dir, IMPACTSOUND_FLESH, missileStatus );
		break;
	default:
		break;
	}
}



/*
============================================================================

SHOTGUN TRACING

============================================================================
*/

/*
================
CG_ShotgunPellet
================
*/
static void CG_ShotgunPellet( vec3_t start, vec3_t end, int skipNum ) {
	trace_t		tr;
	int sourceContentType, destContentType;

// LEILEI ENHACNEMENT
	vec3_t  kapow;



	CG_Trace( &tr, start, NULL, NULL, end, skipNum, MASK_SHOT );
    OVA_HitGibRay(start,tr.endpos,OVA_GoreWeaponDamage(WP_SHOTGUN));

	sourceContentType = CG_PointContents( start, 0 );
	destContentType = CG_PointContents( tr.endpos, 0 );

	// FIXME: should probably move this cruft into CG_BubbleTrail
	if ( sourceContentType == destContentType ) {
		if ( sourceContentType & CONTENTS_WATER ) {
			CG_BubbleTrail( start, tr.endpos, 32 );
		}
	} else if ( sourceContentType & CONTENTS_WATER ) {
		trace_t trace;

		trap_CM_BoxTrace( &trace, end, start, NULL, NULL, 0, CONTENTS_WATER );
		CG_BubbleTrail( start, trace.endpos, 32 );

// LEILEI ENHANCEMENT
				if (cg_leiEnhancement.integer) {
				// Water Splash
					VectorCopy( trace.plane.normal, kapow );
					
					kapow[0] = kapow[0] * (crandom() * 22);
					kapow[1] = kapow[1] * (crandom() * 22);
					kapow[2] = kapow[2] * (crandom() * 65 + 37);
					CG_SmokePuff( trace.endpos, kapow, 14, 1, 1, 1, 1.0f, 400, cg.time, 0, 0,  cgs.media.lsplShader );
					CG_SmokePuff( trace.endpos, kapow, 6, 1, 1, 1, 1.0f, 200, cg.time, 0, 0,  cgs.media.lsplShader );
					CG_SmokePuff( trace.endpos, kapow, 10, 1, 1, 1, 1.0f, 300, cg.time, 0, 0,  cgs.media.lsplShader );
						
				}
// END LEIHANCMENET
	} else if ( destContentType & CONTENTS_WATER ) {
		trace_t trace;

		trap_CM_BoxTrace( &trace, start, end, NULL, NULL, 0, CONTENTS_WATER );
		CG_BubbleTrail( tr.endpos, trace.endpos, 32 );

// LEILEI ENHANCEMENT
				if (cg_leiEnhancement.integer) {
				// Water Splash
					VectorCopy( trace.plane.normal, kapow );
					
					kapow[0] = kapow[0] * (crandom() * 22);
					kapow[1] = kapow[1] * (crandom() * 22);
					kapow[2] = kapow[2] * (crandom() * 65 + 37);
					CG_SmokePuff( trace.endpos, kapow, 14, 1, 1, 1, 1.0f, 400, cg.time, 0, 0,  cgs.media.lsplShader );
					CG_SmokePuff( trace.endpos, kapow, 6, 1, 1, 1, 1.0f, 200, cg.time, 0, 0,  cgs.media.lsplShader );
					CG_SmokePuff( trace.endpos, kapow, 10, 1, 1, 1, 1.0f, 300, cg.time, 0, 0,  cgs.media.lsplShader );
				}
// END LEIHANCMENET
	}

	if (  tr.surfaceFlags & SURF_NOIMPACT ) {
		return;
	}

	if ( cg_entities[tr.entityNum].currentState.eType == ET_PLAYER ) {
		CG_MissileHitPlayer( WP_SHOTGUN, tr.endpos, tr.plane.normal, tr.entityNum, NULL );
        OVA_HitscanWallBlood(start,tr.endpos,tr.entityNum,WP_SHOTGUN);
	} else {
        const qboolean spark = CG_WeaponSparkCount(WP_SHOTGUN, 1) != 0;
		if ( tr.surfaceFlags & SURF_METALSTEPS ) {
			CG_MissileHitWallEffect( WP_SHOTGUN, skipNum, tr.endpos, tr.plane.normal, IMPACTSOUND_METAL, NULL, spark );
// LEILEI ENHANCEMENT
			if (spark && cg_leiEnhancement.integer) {
					VectorCopy( tr.plane.normal, kapow );

					kapow[0] = kapow[0] * (crandom() * 65 + 37);
					kapow[1] = kapow[1] * (crandom() * 65 + 37);
					kapow[2] = kapow[2] * (crandom() * 65 + 37);
					CG_LeiSparks(tr.endpos, tr.plane.normal, 800, 0, 0, 7);
					CG_LeiSparks(tr.endpos, tr.plane.normal, 800, 0, 0, 3);
					CG_LeiSparks(tr.endpos, tr.plane.normal, 800, 0, 0, 1);
				
				}
// END LEIHANCMENET
		} else {
			CG_MissileHitWallEffect( WP_SHOTGUN, skipNum, tr.endpos, tr.plane.normal, IMPACTSOUND_DEFAULT, NULL, spark );
	
// LEILEI ENHANCEMENT
				if (spark && cg_leiEnhancement.integer) {
					VectorCopy( tr.plane.normal, kapow );

					kapow[0] = kapow[0] * (crandom() * 65 + 37);
					kapow[1] = kapow[1] * (crandom() * 65 + 37);
					kapow[2] = kapow[2] * (crandom() * 65 + 37);
					CG_LeiSparks(tr.endpos, tr.plane.normal, 800, 0, 0, 7);
					CG_LeiSparks(tr.endpos, tr.plane.normal, 800, 0, 0, 2);
					
                    /* Shotgun pellet contacts retain sparks/marks, never smoke. */
					//smoke = CG_SmokePuff( tr.endpos, kapow, 21, 1, 1, 1, 0.9f, 1200, cg.time, 0, 0,  cgs.media.lbumShader1 );
#if 0
					CG_LeiPuff(tr.endpos, kapow, 500, 0, 0, 177, 6);
					CG_LeiPuff(tr.endpos, tr.plane.normal, 500, 0, 0, 127, 12);
					CG_LeiPuff(tr.endpos, tr.plane.normal, 500, 0, 0, 77, 16);
					CG_LeiPuff(tr.endpos, tr.plane.normal, 500, 0, 0, 127, 12);
					CG_LeiPuff(tr.endpos, tr.plane.normal, 500, 0, 0, 77, 16);
					CG_LeiPuff(tr.endpos, tr.plane.normal, 500, 0, 0, 127, 12);
					CG_LeiPuff(tr.endpos, tr.plane.normal, 500, 0, 0, 77, 16);
#endif
				}
// END LEIHANCMENET
		}
	}
}

/*
================
CG_ShotgunPattern

Perform the same traces the server did to locate the
hit splashes
================
*/
//unlagged - attack prediction
// made this non-static for access from cg_unlagged.c
void CG_ShotgunPattern( vec3_t origin, vec3_t origin2, int seed, int otherEntNum ) {
	int			i;
	float		r, u;
	vec3_t		end;
	vec3_t		forward, right, up;

	// derive the right and up vectors from the forward vector, because
	// the client won't have any other information
	VectorNormalize2( origin2, forward );
	PerpendicularVector( right, forward );
	CrossProduct( forward, right, up );

	// generate the "random" spread pattern
	if(cgs.ovaQlPhysics) {
        for(i=0;i<OVA_FACTORY_SHOTGUN_COUNT;i++) {
            OVA_FactoryShotgunEnd(origin,forward,right,up,i,end);
            CG_ShotgunPellet(origin,end,otherEntNum);
        }
    } else if (cgs.ratFlags & RAT_NEWSHOTGUN) {
		for ( i = 0 ; i < NEW_SHOTGUN_COUNT ; i++ ) {
                        int randomness = 100;
                        // creates a pentagon inside a hexagon, with one pellet in the center
                        if (i < 5) {
                                float t = i*(72.0*M_PI/180.0) + M_PI/5.0;
                                r = 300 * 16 * cos(t);
                                u = 300 * 16 * sin(t);
                        } else if (i < 11) {
                                float t = (i-5)*(60.0*M_PI/180.0) + M_PI/6.0;
                                r = 600 * 16 * cos(t);
                                u = 600 * 16 * sin(t);
                        } else {
                                r = 0;
                                u = 0;
                        }
                        // add some randomness
                        r += Q_crandom( &seed ) * randomness * 16;
                        u += Q_crandom( &seed ) * randomness * 16;

			VectorMA( origin, 8192 * 16, forward, end);
			VectorMA (end, r, right, end);
			VectorMA (end, u, up, end);

			CG_ShotgunPellet( origin, end, otherEntNum );
		}
	} else {
		for ( i = 0 ; i < DEFAULT_SHOTGUN_COUNT ; i++ ) {
			r = Q_crandom( &seed ) * DEFAULT_SHOTGUN_SPREAD * 16;
			u = Q_crandom( &seed ) * DEFAULT_SHOTGUN_SPREAD * 16;
			VectorMA( origin, 8192 * 16, forward, end);
			VectorMA (end, r, right, end);
			VectorMA (end, u, up, end);

			CG_ShotgunPellet( origin, end, otherEntNum );
		}
	}
}

/*
==============
CG_ShotgunFire
==============
*/
void CG_ShotgunFire( entityState_t *es ) {
    /* No shot cloud, including the optional Lei smoke branch. Pellet impacts
     * and muzzle presentation keep their existing independent paths. */
    CG_ShotgunPattern( es->pos.trBase, es->origin2, es->eventParm, es->otherEntityNum );
}

/*
============================================================================

BULLETS

============================================================================
*/


/*
===============
CG_Tracer
===============
*/
static void CG_Tracer( vec3_t source, vec3_t dest, int actor ) {
	vec3_t		forward, right;
	polyVert_t	verts[4];
	vec3_t		line;
	float		len, begin, end;
	vec3_t		start, finish;
	vec3_t		midpoint;

	// tracer
	VectorSubtract( dest, source, forward );
	len = VectorNormalize( forward );

	// start at least a little ways from the muzzle
	if ( len < 100 ) {
		return;
	}
	begin = 50 + random() * (len - 60);
	end = begin + cg_tracerLength.value;
	if ( end > len ) {
		end = len;
	}
	VectorMA( source, begin, forward, start );
	VectorMA( source, end, forward, finish );

	line[0] = DotProduct( forward, cg.refdef.viewaxis[1] );
	line[1] = DotProduct( forward, cg.refdef.viewaxis[2] );

	VectorScale( cg.refdef.viewaxis[1], line[1], right );
	VectorMA( right, -line[0], cg.refdef.viewaxis[2], right );
	VectorNormalize( right );

	VectorMA( finish, cg_tracerWidth.value, right, verts[0].xyz );
	verts[0].st[0] = 0;
	verts[0].st[1] = 1;
	verts[0].modulate[0] = 255;
	verts[0].modulate[1] = 255;
	verts[0].modulate[2] = 255;
	verts[0].modulate[3] = 255;

	VectorMA( finish, -cg_tracerWidth.value, right, verts[1].xyz );
	verts[1].st[0] = 1;
	verts[1].st[1] = 0;
	verts[1].modulate[0] = 255;
	verts[1].modulate[1] = 255;
	verts[1].modulate[2] = 255;
	verts[1].modulate[3] = 255;

	VectorMA( start, -cg_tracerWidth.value, right, verts[2].xyz );
	verts[2].st[0] = 1;
	verts[2].st[1] = 1;
	verts[2].modulate[0] = 255;
	verts[2].modulate[1] = 255;
	verts[2].modulate[2] = 255;
	verts[2].modulate[3] = 255;

	VectorMA( start, cg_tracerWidth.value, right, verts[3].xyz );
	verts[3].st[0] = 0;
	verts[3].st[1] = 0;
	verts[3].modulate[0] = 255;
	verts[3].modulate[1] = 255;
	verts[3].modulate[2] = 255;
	verts[3].modulate[3] = 255;

	trap_R_AddPolyToScene( cgs.media.tracerShader, 4, verts );

	midpoint[0] = ( start[0] + finish[0] ) * 0.5;
	midpoint[1] = ( start[1] + finish[1] ) * 0.5;
	midpoint[2] = ( start[2] + finish[2] ) * 0.5;

	// add the tracer sound
	CG_StartActorSound( midpoint, ENTITYNUM_WORLD, CHAN_AUTO, cgs.media.tracerSound, actor );

}


/*
======================
CG_CalcMuzzlePoint
======================
*/
static qboolean	CG_CalcMuzzlePoint( int entityNum, vec3_t muzzle ) {
	vec3_t		forward;
	centity_t	*cent;
	int			anim;

	if ( entityNum == cg.snap->ps.clientNum ) {
		VectorCopy( cg.snap->ps.origin, muzzle );
		muzzle[2] += cg.snap->ps.viewheight;
		AngleVectors( cg.snap->ps.viewangles, forward, NULL, NULL );
		VectorMA( muzzle, 14, forward, muzzle );
		return qtrue;
	}

	cent = &cg_entities[entityNum];
	if ( !cent->currentValid ) {
		return qfalse;
	}

	VectorCopy( cent->currentState.pos.trBase, muzzle );

	AngleVectors( cent->currentState.apos.trBase, forward, NULL, NULL );
	anim = cent->currentState.legsAnim & ~ANIM_TOGGLEBIT;
	if ( anim == LEGS_WALKCR || anim == LEGS_IDLECR ) {
		muzzle[2] += CROUCH_VIEWHEIGHT;
	} else {
		muzzle[2] += DEFAULT_VIEWHEIGHT;
	}

	VectorMA( muzzle, 14, forward, muzzle );

	return qtrue;

}

/*
======================
CG_Bullet

Renders bullet effects.
======================
*/
void CG_Bullet( vec3_t end, int sourceEntityNum, vec3_t normal, qboolean flesh, int fleshEntityNum ) {
	trace_t trace;
	int sourceContentType, destContentType;
	vec3_t		start;
	qboolean hasMuzzle = sourceEntityNum >= 0 && sourceEntityNum < MAX_GENTITIES && CG_CalcMuzzlePoint( sourceEntityNum, start );
// LEILEI ENHACNEMENT
	vec3_t	kapew;	
	vec3_t  kapow;




	// if the shooter is currently valid, calc a source point and possibly
	// do trail effects
	if ( hasMuzzle && cg_tracerChance.value > 0 ) {
		sourceContentType = CG_PointContents( start, 0 );
		destContentType = CG_PointContents( end, 0 );

		// do a complete bubble trail if necessary
		if ( ( sourceContentType == destContentType ) && ( sourceContentType & CONTENTS_WATER ) ) {
			CG_BubbleTrail( start, end, 32 );
		}
		// bubble trail from water into air
		else if ( ( sourceContentType & CONTENTS_WATER ) ) {
			trap_CM_BoxTrace( &trace, end, start, NULL, NULL, 0, CONTENTS_WATER );
			CG_BubbleTrail( start, trace.endpos, 32 );


// LEILEI ENHANCEMENT
			if (cg_leiEnhancement.integer) {
			// Water Splash
				VectorCopy( trace.plane.normal, kapow );
				kapow[0] = kapow[0] * (crandom() * 22);
				kapow[1] = kapow[1] * (crandom() * 22);
				kapow[2] = kapow[2] * (crandom() * 65 + 37);
				CG_SmokePuff( trace.endpos, kapow, 14, 1, 1, 1, 1.0f, 400, cg.time, 0, 0,  cgs.media.lsplShader );
				CG_SmokePuff( trace.endpos, kapow, 6, 1, 1, 1, 1.0f, 200, cg.time, 0, 0,  cgs.media.lsplShader );
				CG_SmokePuff( trace.endpos, kapow, 10, 1, 1, 1, 1.0f, 300, cg.time, 0, 0,  cgs.media.lsplShader );
			//	CG_LeiSplash2(trace.endpos, kapow, 900, 0, 0, 444);

			}
// END LEIHANCMENET


		}
		// bubble trail from air into water
		else if ( ( destContentType & CONTENTS_WATER ) ) {
			trap_CM_BoxTrace( &trace, start, end, NULL, NULL, 0, CONTENTS_WATER );
			CG_BubbleTrail( trace.endpos, end, 32 );

// LEILEI ENHANCEMENT
			if (cg_leiEnhancement.integer) {
			// Water Splash
				VectorCopy( trace.plane.normal, kapow );

				kapow[0] = kapow[0] * (crandom() * 22);
				kapow[1] = kapow[1] * (crandom() * 22);
				kapow[2] = kapow[2] * (crandom() * 65 + 37);
				CG_SmokePuff( trace.endpos, kapow, 14, 1, 1, 1, 1.0f, 400, cg.time, 0, 0,  cgs.media.lsplShader );
				CG_SmokePuff( trace.endpos, kapow, 6, 1, 1, 1, 1.0f, 200, cg.time, 0, 0,  cgs.media.lsplShader );
				CG_SmokePuff( trace.endpos, kapow, 10, 1, 1, 1, 1.0f, 300, cg.time, 0, 0,  cgs.media.lsplShader );
		//CG_LeiSplash2(trace.endpos, kapow, 500, 0, 0, 1);
			}
// END LEIHANCMENET
		}

		// draw a tracer
		if ( random() < cg_tracerChance.value ) {
			CG_Tracer( start, end, sourceEntityNum );
		}
	}

    /* Cosmetic gib hits use the real shot segment, even with tracer chance zero. */
    if (hasMuzzle)
        OVA_HitGibMachinegun(start,end);
    // impact splash and mark
    if ( flesh ) {
        if(hasMuzzle)
            OVA_HitscanWallBlood(start,end,fleshEntityNum,WP_MACHINEGUN);
        if(!cg_hitBlood.integer)return;
// LEILEI ENHANCEMENT
	if (cg_leiEnhancement.integer) {


						// Blood Hack
				if ( normal ) {
					VectorCopy( normal, kapow );
				} else if ( hasMuzzle ) {
					/* Remote flesh events carry the victim number in place of a normal. */
					VectorSubtract( start, end, kapow );
					VectorNormalize( kapow );
				} else {
					VectorClear( kapow );
				}

				kapow[0] = kapow[0] * (crandom() * 65 + 37);
				kapow[1] = kapow[1] * (crandom() * 65 + 37);
				kapow[2] = kapow[2] * (crandom() * 65 + 37);
				VectorCopy( kapow, kapew );

				kapew[0] = kapew[0] * (crandom() * 2 + 37);
				kapew[1] = kapew[1] * (crandom() * 2 + 37);
				kapew[2] = kapew[2] * (crandom() * 2 + 37);

		CG_HitBloodPuff(end, kapow, 6, 600);
//		CG_SpurtBlood( end, kapow, 2);
		CG_SpurtBlood( end, kapew, 1);
		//CG_Particle_Bleed(cgs.media.lbldShader1,kapew,'0 0 0', 0, 100);
//		CG_Particle_Bleed(cgs.media.lbldShader1,kapew,kapow, 0, 100);
//		CG_Particle_BloodCloud(self,end,'0 0 0');

if (cg_leiSuperGoreyAwesome.integer) {
		CG_SpurtBlood( end, kapow, -2);
			}
		}

	else
		CG_Bleed( end, normal, fleshEntityNum );
	} else {
		CG_MissileHitWall( WP_MACHINEGUN, 0, end, normal, IMPACTSOUND_DEFAULT, NULL );

// LEILEI ENHANCEMENT
				if (cg_leiEnhancement.integer) {

				// Smoke puff
					VectorCopy( normal, kapow );

					kapow[0] = kapow[0] * (crandom() * 65 + 37);
					kapow[1] = kapow[1] * (crandom() * 65 + 37);
					kapow[2] = kapow[2] * (crandom() * 65 + 37);
					VectorCopy( kapow, kapew );

					kapew[0] = kapew[0] * (crandom() * 65 + 37);
					kapew[1] = kapew[1] * (crandom() * 65 + 37);
					kapew[2] = kapew[2] * (crandom() * 65 + 37);


					CG_SmokePuff( end, kapow, 14, 1, 1, 1, 1.0f, 600, cg.time, 0, 0,  cgs.media.lsmkShader1 );
			//		CG_LeiSparks(end, normal, 600, 0, 0, 177);
			//		CG_LeiSparks(end, normal, 600, 0, 0, 155);
			//		CG_LeiSparks(end, normal, 600, 0, 0, 444);
			//		CG_LeiSparks(trace.endpos, trace.plane.normal, 800, 0, 0, 7);
			//		CG_LeiSparks(trace.endpos, trace.plane.normal, 800, 0, 0, 3);
			//		CG_LeiSparks(trace.endpos, trace.plane.normal, 800, 0, 0, 1);

				}
// END LEIHANCMENET
	}

}
