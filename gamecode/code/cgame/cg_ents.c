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
// cg_ents.c -- present snapshot entities, happens every single frame

#include "cg_local.h"
#include "../../../code/qcommon/ova_race_ghost.h"

float CG_RaceActorVisualScale(int clientNum) {
	if (cgs.gametype == GT_RACE && cg.snap && !cg.demoPlayback && !cg.replayPlayback &&
	    cg.snap->ps.persistant[PERS_TEAM] != TEAM_SPECTATOR &&
	    clientNum >= 0 && clientNum < MAX_CLIENTS && clientNum != cg.snap->ps.clientNum)
		return 0.5f;
	return 1.0f;
}


/*
======================
CG_PositionEntityOnTag

Modifies the entities position and axis by the given
tag location
======================
*/
void CG_PositionEntityOnTag( refEntity_t *entity, const refEntity_t *parent, 
							qhandle_t parentModel, char *tagName ) {
	int				i;
	orientation_t	lerped;
	
	// lerp the tag
	trap_R_LerpTag( &lerped, parentModel, parent->oldframe, parent->frame,
		1.0 - parent->backlerp, tagName );

	// FIXME: allow origin offsets along tag?
	VectorCopy( parent->origin, entity->origin );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorMA( entity->origin, lerped.origin[i], parent->axis[i], entity->origin );
	}

	// had to cast away the const to avoid compiler problems...
	MatrixMultiply( lerped.axis, ((refEntity_t *)parent)->axis, entity->axis );
	entity->backlerp = parent->backlerp;
}


/* Player MD3 tags can contain sheared axes, particularly while blending
 * authored grips. Keep the wrist location and make the weapon basis rigid. */
void CG_PositionWorldWeaponOnTag(refEntity_t *weapon, const refEntity_t *torso) {
    orientation_t grip;
    vec3_t basis[3];
    int i;

    VectorCopy(torso->origin,weapon->origin);
    AxisCopy(((refEntity_t *)torso)->axis,weapon->axis);
    weapon->nonNormalizedAxes=torso->nonNormalizedAxes;
    if (!trap_R_LerpTag(&grip,torso->hModel,torso->oldframe,torso->frame,
        1.0f-torso->backlerp,"tag_weapon")) return;

    for (i=0;i<3;i++) VectorMA(weapon->origin,grip.origin[i],torso->axis[i],weapon->origin);
    if (VectorNormalize(grip.axis[0])<0.001f) return;
    VectorMA(grip.axis[1],-DotProduct(grip.axis[1],grip.axis[0]),grip.axis[0],grip.axis[1]);
    if (VectorNormalize(grip.axis[1])<0.001f) {
        CrossProduct(grip.axis[2],grip.axis[0],grip.axis[1]);
        if (VectorNormalize(grip.axis[1])<0.001f) PerpendicularVector(grip.axis[1],grip.axis[0]);
    }
    CrossProduct(grip.axis[0],grip.axis[1],grip.axis[2]);
    MatrixMultiply(grip.axis,((refEntity_t *)torso)->axis,basis);
    AxisCopy(basis,weapon->axis);
}

/*
======================
CG_PositionRotatedEntityOnTag

Modifies the entities position and axis by the given
tag location
======================
*/
void CG_PositionRotatedEntityOnTag( refEntity_t *entity, const refEntity_t *parent, 
							qhandle_t parentModel, char *tagName ) {
	int				i;
	orientation_t	lerped;
	vec3_t			tempAxis[3];

//AxisClear( entity->axis );
	// lerp the tag
	trap_R_LerpTag( &lerped, parentModel, parent->oldframe, parent->frame,
		1.0 - parent->backlerp, tagName );

	// FIXME: allow origin offsets along tag?
	VectorCopy( parent->origin, entity->origin );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorMA( entity->origin, lerped.origin[i], parent->axis[i], entity->origin );
	}

	// had to cast away the const to avoid compiler problems...
	MatrixMultiply( entity->axis, lerped.axis, tempAxis );
	MatrixMultiply( tempAxis, ((refEntity_t *)parent)->axis, entity->axis );
}



/*
==========================================================================

FUNCTIONS CALLED EACH FRAME

==========================================================================
*/

/*
======================
CG_SetEntitySoundPosition

Also called by event processing code
======================
*/
void CG_SetEntitySoundPosition( centity_t *cent ) {
	if ( cent->currentState.solid == SOLID_BMODEL ) {
		vec3_t	origin;
		float	*v;

		v = cgs.inlineModelMidpoints[ cent->currentState.modelindex ];
		VectorAdd( cent->lerpOrigin, v, origin );
		trap_S_UpdateEntityPosition( cent->currentState.number, origin );
	} else {
		trap_S_UpdateEntityPosition( cent->currentState.number, cent->lerpOrigin );
	}
}

/*
==================
CG_EntityEffects

Add continuous entity effects, like local entity emission and lighting
==================
*/
static void CG_EntityEffects( centity_t *cent ) {

	// update sound origins
	CG_SetEntitySoundPosition( cent );

	// add loop sound
    /* Map backgrounds only: player, projectile, item and gameplay loops remain. */
    if ( cent->currentState.loopSound &&
         !(cent->currentState.eType == ET_PLAYER && cgs.playerLiquidLoop[cent->currentState.loopSound]) &&
         (s_ambient.integer ||
         (cent->currentState.eType!=ET_GENERAL && cent->currentState.eType!=ET_MOVER &&
          cent->currentState.eType!=ET_SPEAKER)) ) {
		if (cent->currentState.eType != ET_SPEAKER) {
			trap_S_AddLoopingSound( cent->currentState.number, cent->lerpOrigin, vec3_origin, 
				cgs.gameSounds[ cent->currentState.loopSound ] );
		} else {
			trap_S_AddRealLoopingSound( cent->currentState.number, cent->lerpOrigin, vec3_origin, 
				cgs.gameSounds[ cent->currentState.loopSound ] );
		}
	}


	// constant light glow
	if(cent->currentState.constantLight)
	{
		int		cl;
		float		i, r, g, b;

		cl = cent->currentState.constantLight;
		r = (float) (cl & 0xFF) / 255.0;
		g = (float) ((cl >> 8) & 0xFF) / 255.0;
		b = (float) ((cl >> 16) & 0xFF) / 255.0;
		i = (float) ((cl >> 24) & 0xFF) * 4.0;
		trap_R_AddLightToScene(cent->lerpOrigin, i, r, g, b);
	}

}


/*
==================
CG_General
==================
*/
static void CG_General( centity_t *cent ) {
	refEntity_t			ent;
	entityState_t		*s1;

	s1 = &cent->currentState;

	// if set to invisible, skip
	if (!s1->modelindex) {
		if (cg_raceGhost.integer && s1->generic1 == OVA_RACE_GHOST_ENTITY && cgs.gametype == GT_RACE &&
		    !cg.demoPlayback && !cg.replayPlayback && s1->clientNum == cg.clientNum &&
		    !(cg.snap->ps.pm_flags & PMF_FOLLOW) && cg.snap->ps.persistant[PERS_TEAM] != TEAM_SPECTATOR)
			CG_RaceGhost(cent);
		return;
	}

	memset (&ent, 0, sizeof(ent));

	// set frame

	ent.frame = s1->frame;
	ent.oldframe = ent.frame;
	ent.backlerp = 0;

	VectorCopy( cent->lerpOrigin, ent.origin);
	VectorCopy( cent->lerpOrigin, ent.oldorigin);

	ent.hModel = cgs.gameModels[s1->modelindex];

	// player model
	if (s1->number == cg.snap->ps.clientNum) {
		ent.renderfx |= RF_THIRD_PERSON;	// only draw from mirrors
	}

	// convert angles to axis
	AnglesToAxis( cent->lerpAngles, ent.axis );

	// add to refresh list
	trap_R_AddRefEntityToScene (&ent);
}

/*
==================
CG_Speaker

Speaker entities can automatically play sounds
==================
*/
static void CG_Speaker( centity_t *cent ) {
    if(!s_ambient.integer)return;
	if ( ! cent->currentState.clientNum ) {	// FIXME: use something other than clientNum...
		return;		// not auto triggering
	}

	if ( cg.time < cent->miscTime ) {
		return;
	}

	trap_S_StartSound (NULL, cent->currentState.number, CHAN_ITEM, cgs.gameSounds[cent->currentState.eventParm] );

	//	ent->s.frame = ent->wait * 10;
	//	ent->s.clientNum = ent->random * 10;
	cent->miscTime = cg.time + cent->currentState.frame * 100 + cent->currentState.clientNum * 100 * crandom();
}

static void CG_TreasureHuntToken ( centity_t *cent ) {
	refEntity_t		ent;
	entityState_t	*es;
	gitem_t			*item;
	float			scale;
	int team = cgs.clientinfo[ cg.clientNum ].team;

	es = &cent->currentState;
	item = &bg_itemlist[ es->modelindex ];

	memset (&ent, 0, sizeof(ent));

	if (cgs.th_tokenStyle == -999) {
		// restore tokenstyle after vid_restart
		cgs.th_tokenStyle = cg_thTokenstyle.integer;
	}

	if (cgs.th_oldTokenStyle != cgs.th_tokenStyle) {
		cgs.media.thToken = trap_R_RegisterModel( 
				cgs.th_tokenStyle > 0 ? 
					va("models/powerups/treasure/thToken%i.md3", cgs.th_tokenStyle )
					:
					"models/powerups/treasure/thToken.md3" 
				);
		cgs.th_oldTokenStyle = cgs.th_tokenStyle;
		trap_Cvar_Set("cg_thTokenstyle", va("%i", cgs.th_tokenStyle));
	}


	if (cgs.th_tokenStyle == -1
			//((item->giTag == HARVESTER_REDCUBE && team == TEAM_RED)
			// || (item->giTag == HARVESTER_BLUECUBE && team == TEAM_BLUE)
			 ) {
		ent.hModel = cg_items[es->modelindex].models[0];

		// items bob up and down continuously
		scale = 0.005 + cent->currentState.number * 0.00001;
		cent->lerpOrigin[2] += 4 + cos( ( cg.time + 1000 ) *  scale ) * 4;
		VectorCopy( cg.autoAngles, cent->lerpAngles );
		AxisCopy( cg.autoAxis, ent.axis );

		//cent->lerpOrigin[2] -= 10;
	} else {
		// tokenstyle == 0 -> make enemy token harder to see
		ent.hModel = cgs.media.thToken;
		//cent->lerpOrigin[2] += 8; // good for OA model
		//cent->lerpOrigin[2] -= 9; // for new token model
		//cent->lerpOrigin[2] -= 4; // for new token model
		//cent->lerpOrigin[2] -= 5; // for new token model

		cent->lerpOrigin[2] -= ITEM_RADIUS; // for new token model with anchor at the bottom

		// make it stationary
		VectorSet( cent->lerpAngles, 0, 0, 0);
		AnglesToAxis(cent->lerpAngles, ent.axis);

		//// use blue/red shaders for your own team's tokens:
		//if (item->giTag == HARVESTER_REDCUBE && team == TEAM_RED) {
		//	ent.customShader = cgs.media.thTokenRedShader;
		//	//ent.customShader = cgs.media.thTokenTeamShader;
		//	//ent.shaderRGBA[0] = 255;
		//	//ent.shaderRGBA[1] = 0;
		//	//ent.shaderRGBA[2] = 0;
		//	//ent.shaderRGBA[3] = 255;
		//} else if (item->giTag == HARVESTER_BLUECUBE && team == TEAM_BLUE) {
		//	ent.customShader = cgs.media.thTokenBlueShader;
		//	//ent.customShader = cgs.media.thTokenTeamShader;
		//	//ent.shaderRGBA[0] = 0;
		//	//ent.shaderRGBA[1] = 0;
		//	//ent.shaderRGBA[2] = 255;
		//	//ent.shaderRGBA[3] = 255;
		//}
	}

	VectorCopy( cent->lerpOrigin, ent.origin);
	VectorCopy( cent->lerpOrigin, ent.oldorigin);

	ent.nonNormalizedAxes = qfalse;

	if (cgs.th_tokenStyle != -1 && ((item->giTag == HARVESTER_REDCUBE && team == TEAM_RED)
				|| (item->giTag == HARVESTER_BLUECUBE && team == TEAM_BLUE))) {
		switch (cg_thTokenIndicator.integer) {
			case 1:
				if (cgs.th_phase != TH_SEEK) {
					trap_R_AddRefEntityToScene(&ent);
				}
				//ent.radius = 7;
				ent.radius = 8;
				//ent.origin[2] += 21; 
				//ent.oldorigin[2] += 21; 
				ent.origin[2] += ITEM_RADIUS * 2 + 1;
				ent.oldorigin[2] += ITEM_RADIUS * 2 + 1;
				ent.customShader = (team == TEAM_BLUE) ? cgs.media.thTokenBlueISolidShader : cgs.media.thTokenRedISolidShader;
				break;
			case 2:
				trap_R_AddRefEntityToScene(&ent);
				ent.radius = 17;
				ent.origin[2] += 11; 
				ent.oldorigin[2] += 11; 
				ent.customShader = (team == TEAM_BLUE) ? cgs.media.thTokenBlueIShader : cgs.media.thTokenRedIShader;
				break;
			default:
				return;
		}
		ent.reType = RT_SPRITE;
		ent.shaderRGBA[0] = 255;
		ent.shaderRGBA[1] = 255;
		ent.shaderRGBA[2] = 255;
		ent.shaderRGBA[3] = 255;
		trap_R_AddRefEntityToScene(&ent);
	} else {
		// always add enemy tokens
		trap_R_AddRefEntityToScene(&ent);
	}
}

/*
==================
CG_Item
==================
*/
static void CG_Item( centity_t *cent ) {
	refEntity_t		ent;
	entityState_t	*es;
	gitem_t			*item;
	int				msec;
	float			frac;
	float			scale;
	weaponInfo_t	*wi;

	es = &cent->currentState;
	if ( es->modelindex >= bg_numItems ) {
		CG_Error( "Bad item index %i on entity", es->modelindex );
	}

	// if set to invisible, skip
	if ( !es->modelindex || ( es->eFlags & EF_NODRAW ) ) {
		return;
	}

	item = &bg_itemlist[ es->modelindex ];
	if ( (cg_simpleItems.integer && item->giType != IT_TEAM &&
	      !(cgs.gametype == GT_RACE && item->giType == IT_POWERUP && item->giTag == PW_HASTE &&
	        es->generic1 == OVA_RACE_HASTE_MARKER)) || item->giType == IT_COIN ) {
		memset( &ent, 0, sizeof( ent ) );
		ent.reType = RT_SPRITE;
		VectorCopy( cent->lerpOrigin, ent.origin );
		ent.radius = 14;
		ent.customShader = cg_items[es->modelindex].icon;
		ent.shaderRGBA[0] = 255;
		ent.shaderRGBA[1] = 255;
		ent.shaderRGBA[2] = 255;
		// fade out if the item is about to disappear (for dropped items)
		if (es->time2 > 0 
				&& cg_itemFade.integer == 1
				&& es->time2 < cg.time + cg_itemFadeTime.value
				) {
			ent.shaderRGBA[3] = 255 * 
				MIN(1.0,MAX(0.0,(((float)(cg_itemFadeTime.value - es->time2 + cg.time))/cg_itemFadeTime.value)));
		} else {
			// 0 -> full alpha, as the shaders use 'alphaGen oneMinusEntity'
			// this is so that the icons can still drawn on the HUD/UI
			ent.shaderRGBA[3] = 0;
		}
		trap_R_AddRefEntityToScene(&ent);
		return;
	}

	if (cgs.gametype == GT_TREASURE_HUNTER && item->giType == IT_TEAM) {
		CG_TreasureHuntToken( cent );
		return;
	}

	// items bob up and down continuously
	scale = 0.005 + cent->currentState.number * 0.00001;
	cent->lerpOrigin[2] += 4 + cos( ( cg.time + 1000 ) *  scale ) * 4;

	memset (&ent, 0, sizeof(ent));

	// autorotate at one of two speeds
	if ( item->giType == IT_HEALTH ) {
		VectorCopy( cg.autoAnglesFast, cent->lerpAngles );
		AxisCopy( cg.autoAxisFast, ent.axis );
	} else {
		VectorCopy( cg.autoAngles, cent->lerpAngles );
		AxisCopy( cg.autoAxis, ent.axis );
	}

	wi = NULL;
	// the weapons have their origin where they attatch to player
	// models, so we need to offset them or they will rotate
	// eccentricly
	if ( item->giType == IT_WEAPON ) {
		wi = &cg_weapons[item->giTag];
		cent->lerpOrigin[0] -= 
			wi->weaponMidpoint[0] * ent.axis[0][0] +
			wi->weaponMidpoint[1] * ent.axis[1][0] +
			wi->weaponMidpoint[2] * ent.axis[2][0];
		cent->lerpOrigin[1] -= 
			wi->weaponMidpoint[0] * ent.axis[0][1] +
			wi->weaponMidpoint[1] * ent.axis[1][1] +
			wi->weaponMidpoint[2] * ent.axis[2][1];
		cent->lerpOrigin[2] -= 
			wi->weaponMidpoint[0] * ent.axis[0][2] +
			wi->weaponMidpoint[1] * ent.axis[1][2] +
			wi->weaponMidpoint[2] * ent.axis[2][2];

		cent->lerpOrigin[2] += 8;	// an extra height boost
	}

	ent.hModel = cg_items[es->modelindex].models[0];

	VectorCopy( cent->lerpOrigin, ent.origin);
	VectorCopy( cent->lerpOrigin, ent.oldorigin);

	ent.nonNormalizedAxes = qfalse;

	// if just respawned, slowly scale up
	msec = cg.time - cent->miscTime;
	if ( msec >= 0 && msec < ITEM_SCALEUP_TIME ) {
		frac = (float)msec / ITEM_SCALEUP_TIME;
		VectorScale( ent.axis[0], frac, ent.axis[0] );
		VectorScale( ent.axis[1], frac, ent.axis[1] );
		VectorScale( ent.axis[2], frac, ent.axis[2] );
		ent.nonNormalizedAxes = qtrue;
	} else if (es->time2 > 0 
			&& cg_itemFade.integer == 1
			&& es->time2 < cg.time + cg_itemFadeTime.value) {
		// if they're about to disappear, slowly scale down
		frac = MIN(1.0,MAX(0.0,(((float)(es->time2 - cg.time))/cg_itemFadeTime.value)));
		VectorScale( ent.axis[0], frac, ent.axis[0] );
		VectorScale( ent.axis[1], frac, ent.axis[1] );
		VectorScale( ent.axis[2], frac, ent.axis[2] );
		ent.nonNormalizedAxes = qtrue;
	} else {
		frac = 1.0;
	}

	// items without glow textures need to keep a minimum light value
	// so they are always visible
	if ( ( item->giType == IT_WEAPON ) ||
		 ( item->giType == IT_ARMOR ) ) {
		ent.renderfx |= RF_MINLIGHT;
	}

	// increase the size of the weapons when they are presented as items
	if ( item->giType == IT_WEAPON ) {
		VectorScale( ent.axis[0], 1.5, ent.axis[0] );
		VectorScale( ent.axis[1], 1.5, ent.axis[1] );
		VectorScale( ent.axis[2], 1.5, ent.axis[2] );
		ent.nonNormalizedAxes = qtrue;
		// remove weird weapon looping sound
		//trap_S_AddLoopingSound( cent->currentState.number, cent->lerpOrigin, vec3_origin, cgs.media.weaponHoverSound );
	}

	if ( item->giType == IT_HOLDABLE && item->giTag == HI_KAMIKAZE ) {
		VectorScale( ent.axis[0], 2, ent.axis[0] );
		VectorScale( ent.axis[1], 2, ent.axis[1] );
		VectorScale( ent.axis[2], 2, ent.axis[2] );
		ent.nonNormalizedAxes = qtrue;
	}

	// add to refresh list
	trap_R_AddRefEntityToScene(&ent);
    if (item->giType == IT_WEAPON) OVA_DrawOutline(&ent,NULL,qtrue);

	if ( item->giType == IT_WEAPON && wi->barrelModel ) {
		refEntity_t	barrel;

		memset( &barrel, 0, sizeof( barrel ) );

		barrel.hModel = wi->barrelModel;

		VectorCopy( ent.lightingOrigin, barrel.lightingOrigin );
		barrel.shadowPlane = ent.shadowPlane;
		barrel.renderfx = ent.renderfx;

		CG_PositionEntityOnTag( &barrel, &ent, wi->weaponModel, "tag_barrel" );
		barrel.nonNormalizedAxes = ent.nonNormalizedAxes;

		trap_R_AddRefEntityToScene( &barrel );
        OVA_DrawOutline(&barrel,NULL,qtrue);
	}

	// accompanying rings / spheres for powerups
	if ( !cg_simpleItems.integer ) 
	{
		vec3_t spinAngles;

		VectorClear( spinAngles );

		if ( item->giType == IT_HEALTH || item->giType == IT_POWERUP )
		{
			if ( ( ent.hModel = cg_items[es->modelindex].models[1] ) != 0 )
			{
				if ( item->giType == IT_POWERUP )
				{
					ent.origin[2] += 12;
					spinAngles[1] = ( cg.time & 1023 ) * 360 / -1024.0f;
				}
				AnglesToAxis( spinAngles, ent.axis );
				
				// scale up if respawning
				if ( frac != 1.0 ) {
					VectorScale( ent.axis[0], frac, ent.axis[0] );
					VectorScale( ent.axis[1], frac, ent.axis[1] );
					VectorScale( ent.axis[2], frac, ent.axis[2] );
					ent.nonNormalizedAxes = qtrue;
				}
				trap_R_AddRefEntityToScene( &ent );
			}
		}
	}
}

//============================================================================

/*
===============
CG_Missile
===============
*/
/* A smooth handoff prevents the near rocket and muzzle from doubling
 * the exposure. Only the light colour fades, preserving a soft footprint. */
static float CG_LightFade(float t) {
    if(t<=0)return 0;
    if(t>=1)return 1;
    return t*t*(3.f-2.f*t);
}

void CG_ProjectileLight(const vec3_t origin, int weapon, float radius, const vec3_t rgb) {
    float gain=CG_LightFade(cg_weaponLight.integer*.01f);
    if(!cg_ovaLighting.integer || radius<=0 || gain<=0)return;
    if(weapon==WP_ROCKET_LAUNCHER) {
        float t=CG_LightFade((Distance(origin,cg.refdef.vieworg)-12.f)/116.f);
        gain*=.28f+.72f*t;
        if(cg_ovaLighting.integer==2) {
            float pulse=.94f+.06f*sin((cg.time&65535)*.0625f);
            gain*=pulse*cg_effectOpacity[OVA_OPACITY_ROCKET_FLAME]*1.65f;
            radius*=1.14f;
        }
        trap_R_AddLightToScene(origin,radius*(.68f+.38f*t),gain,.62f*gain,.26f*gain);
    } else trap_R_AddLightToScene(origin,radius,rgb[0]*gain,rgb[1]*gain,rgb[2]*gain);
}

void CG_MuzzleLight(const vec3_t origin,int weapon,int age,qboolean local,float scale,const vec3_t rgb) {
    float gain=CG_LightFade(cg_weaponLight.integer*.01f);
    float fade=1.f-CG_LightFade((float)age/MUZZLE_FLASH_TIME);
    float radius=local?133.f:187.f;
    if(weapon==WP_LIGHTNING || weapon==WP_GAUNTLET)fade=.65f;
    if(weapon==WP_PLASMAGUN)radius=local?95.f:126.f;
    if(weapon==WP_ROCKET_LAUNCHER)radius=local?150.f:202.f;
    if(!cg_ovaLighting.integer)return;
    if(cg_ovaLighting.integer==2 && weapon==WP_LIGHTNING)
        fade*=cg_effectOpacity[OVA_OPACITY_LIGHTNING]*(1.f+.24f*sin((cg.time&65535)*.072f));
    gain*=fade*(local?.78f:1.f);
    if(gain<=0 || scale<=0)return;
    trap_R_AddLightToScene(origin,radius*scale*(.76f+.24f*fade),
        rgb[0]*gain,rgb[1]*gain,(rgb[2]+.18f*(1.f-rgb[2]))*gain);
}

void CG_AddPlasmaBall(refEntity_t *entity) {
    float opacity=cg_effectOpacity[OVA_OPACITY_PLASMA];
    refEntity_t ball;
    int i;
    if(opacity<=0 || !(entity->shaderRGBA[0] || entity->shaderRGBA[1] || entity->shaderRGBA[2]))return;
    /* A predicted missile is reused across frames. Never accumulate scale on it. */
    ball=*entity;
    ball.radius*=cg_effectScale[OVA_OPACITY_PLASMA];
    for(i=0;i<3;i++)ball.shaderRGBA[i]*=opacity;
    trap_R_AddRefEntityToScene(&ball);
}

void CG_AddRocketFireball(refEntity_t *rocket, qhandle_t shader, float scale) {
	refEntity_t fireball;
    float alpha=cg_effectOpacity[OVA_OPACITY_ROCKET_FLAME];
    float nozzle=-5.0f;
    if (cg_weapons[WP_ROCKET_LAUNCHER].nativeExhaust) {
        // The predicted entity survives across frames, including style changes.
        rocket->renderfx &= ~RF_OVA_SEPARATE_EXHAUST;
        if (!cg_modernWeaponEffects.integer && alpha==.5f && cg_effectScale[OVA_OPACITY_ROCKET_FLAME]==1.f) return;
        rocket->renderfx |= RF_OVA_SEPARATE_EXHAUST;
        nozzle=-2.0f;
    }
    if (alpha<=0) return;

	memset(&fireball, 0, sizeof(fireball));
	VectorMA(rocket->origin, nozzle * scale, rocket->axis[0], fireball.origin);
	fireball.reType = RT_SPRITE;
    if(cg_modernWeaponEffects.integer && cg_rocketHeat.integer) fireball.rotation=1.f;
	fireball.radius = (7.6f + 0.6f * sin(cg.time * 0.063f)) * scale * cg_effectScale[OVA_OPACITY_ROCKET_FLAME];
    VectorMA(fireball.origin, -fireball.radius, rocket->axis[0], fireball.oldorigin);
    fireball.shaderRGBA[3] = (byte)(255*alpha+.5f);
	fireball.customShader = shader;
	trap_R_AddRefEntityToScene(&fireball);
}

static void CG_Missile( centity_t *cent ) {
	refEntity_t			ent;
	entityState_t		*s1;
	const weaponInfo_t		*weapon;
//	int	col;

	CG_RemovePredictedMissile(cent);
	CG_RecoverMissile(cent);

	s1 = &cent->currentState;
	if ( s1->weapon >= WP_NUM_WEAPONS ) {
		s1->weapon = 0;
	}
	weapon = &cg_weapons[s1->weapon];

	// calculate the axis
	VectorCopy( s1->angles, cent->lerpAngles);

	if (cent->missileStatus.missileFlags & MF_TRAILFINISHED) {
		// explosion was predicted, and last bit of trail was drawn
		// already
		return;
	}

	if (s1->weapon == WP_PLASMAGUN && s1->time2 == 0 &&
	    !(cent->missileStatus.missileFlags & MF_EXPLODED))
		OVA_PlasmaFlightGibs(cent, cent->lerpOrigin, qfalse, qfalse);

	// add trails
	if ( weapon->missileTrailFunc ) 
	{
		weapon->missileTrailFunc( cent, weapon );
	}

	if (cent->missileStatus.missileFlags & MF_EXPLODED) {
		// explosion was predicted, don't render the missile anymore
		// make sure that we don't continue to draw the trail next time
		cent->missileStatus.missileFlags |= MF_TRAILFINISHED;
		return;
	}


	if (s1->time2 > 0) {
		// missile already exploded, don't render it
		return;
	}
/*
	if ( cent->currentState.modelindex == TEAM_RED ) {
		col = 1;
	}
	else if ( cent->currentState.modelindex == TEAM_BLUE ) {
		col = 2;
	}
	else {
		col = 0;
	}

	// add dynamic light
	if ( weapon->missileDlight ) {
		trap_R_AddLightToScene(cent->lerpOrigin, weapon->missileDlight, 
			weapon->missileDlightColor[col][0], weapon->missileDlightColor[col][1], weapon->missileDlightColor[col][2] );
	}
*/
	// add dynamic light
    if(weapon->missileDlight && (s1->weapon!=WP_PLASMAGUN || cg_effectOpacity[OVA_OPACITY_PLASMA]>0)) {
        float opacity=s1->weapon==WP_PLASMAGUN?cg_effectOpacity[OVA_OPACITY_PLASMA]:1;
        CG_ProjectileLight(cent->lerpOrigin,s1->weapon,weapon->missileDlight*opacity,weapon->missileDlightColor);
    }

	// add missile sound
	if ( weapon->missileSound ) {
		vec3_t	velocity;

        /* Only a flying Rocket supplies Doppler velocity. Other projectile
         * and entity loops retain their existing position/gain with no pitch. */
        VectorClear(velocity);
        if(cent->currentState.weapon==WP_ROCKET_LAUNCHER)
            BG_EvaluateTrajectoryDelta( &cent->currentState.pos, cg.time, velocity );

		CG_LoopActorSound( cent->currentState.number, cent->lerpOrigin, velocity, weapon->missileSound, CG_MissileOwner(cent) );
	}

    if (s1->weapon == WP_PLASMAGUN && cg_effectOpacity[OVA_OPACITY_PLASMA] <= 0) {
        return;
    }

    // create the render entity
    memset(&ent, 0, sizeof(ent));
    VectorCopy(cent->lerpOrigin, ent.origin);
    if (cent->missileStatus.rocketVisualLeadMs > 0) {
        predictedMissileStatus_t *status = &cent->missileStatus;
        const int elapsed = cg.time - status->rocketVisualHandoffTime;
        const float speedSquared = DotProduct(s1->pos.trDelta, s1->pos.trDelta);
        float decay = 0.25f;
        float lead;
        if (speedSquared > 0) {
            float shooterFraction = DotProduct(cg.predictedPlayerState.velocity, s1->pos.trDelta) / speedSquared;
            decay = MIN(decay, MAX(0.0f, (1.0f - shooterFraction) * 0.5f));
        }
        lead = status->rocketVisualLeadMs - elapsed * decay;
        if (lead > 0 && elapsed >= 0 && s1->pos.trType == TR_LINEAR &&
            status->rocketVisualTrajectoryTime == s1->pos.trTime) {
            trace_t trace;
            vec3_t ahead;
            /* Retain at least half of the Rocket's speed advantage over its
             * shooter while converging. This keeps a slower shooter from
             * overtaking the model solely because of reconciliation. */
            status->rocketVisualLeadMs = lead;
            status->rocketVisualHandoffTime = cg.time;
            VectorMA(cent->lerpOrigin, lead * 0.001f, s1->pos.trDelta, ahead);
            CG_Trace(&trace, cent->lerpOrigin, NULL, NULL, ahead, CG_MissileOwner(cent), MASK_SHOT);
            VectorCopy(trace.endpos, ent.origin);
        } else {
            status->rocketVisualLeadMs = 0;
        }
    }
    VectorCopy(ent.origin, ent.oldorigin);


	//CG_Printf("cent->currentState.pos.trTime = %i, trBase = %f %f %f\n", cent->currentState.pos.trTime,
	//		cent->currentState.pos.trBase[0],
	//		cent->currentState.pos.trBase[1],
	//		cent->currentState.pos.trBase[2]
	//		);

	if ( cent->currentState.weapon == WP_PLASMAGUN ) {
		ent.reType = RT_SPRITE;
		ent.radius = 10.0f * CG_RaceActorVisualScale(CG_MissileOwner(cent));
		ent.rotation = 0;
		ent.customShader = cgs.media.plasmaBallShader;
        OVA_OwnerColor(s1->otherEntityNum,ent.shaderRGBA); /* Same own/team/enemy palette as beams. */
        CG_AddPlasmaBall(&ent);
		return;
    }

/* runtime104: selected provider supplies the rocket projectile. */
    // flicker between two skins
    ent.skinNum = cg.clientFrame & 1;
    ent.hModel = weapon->missileModel;
	ent.renderfx = weapon->missileRenderfx | RF_NOSHADOW;

    if (cent->currentState.weapon == WP_GRENADE_LAUNCHER) {
        /* Runtime119: model materials colour only the two outer bands. */
        OVA_OwnerColor(s1->otherEntityNum,ent.shaderRGBA);
    }

//#ifdef MISSIONPACK
	if ( cent->currentState.weapon == WP_PROX_LAUNCHER ) {
		if (s1->generic1 == TEAM_BLUE) {
			ent.hModel = cgs.media.blueProxMine;
		}
	}
//#endif

	// convert direction of travel into axis
	if ( VectorNormalize2( s1->pos.trDelta, ent.axis[0] ) == 0 ) {
		ent.axis[0][2] = 1;
	}

	// spin as it moves
	if ( s1->pos.trType != TR_STATIONARY ) {
		RotateAroundDirection( ent.axis, cg.time / 4 );
	} else {
//#ifdef MISSIONPACK
		if ( s1->weapon == WP_PROX_LAUNCHER ) {
			AnglesToAxis( cent->lerpAngles, ent.axis );
		}
		else
//#endif
		{
			RotateAroundDirection( ent.axis, s1->time );
		}
	}

	if (weapon->missileFireball && s1->pos.trType != TR_STATIONARY) {
		CG_AddRocketFireball(&ent, weapon->missileFireball, CG_RaceActorVisualScale(CG_MissileOwner(cent)));
	}
	if ( cgs.gametype == GT_RACE ) {
		const float scale = CG_RaceActorVisualScale(CG_MissileOwner(cent));
		if ( scale < 1.0f ) {
			int i;
			for ( i = 0; i < 3; ++i ) VectorScale(ent.axis[i], scale, ent.axis[i]);
			ent.nonNormalizedAxes = qtrue;
		}
	}
	// Model slot zero is reserved for non-player entities. A changed
	// trajectory can represent a bounce, teleport or prediction correction.
	if ( ent.hModel && s1->number > 0 && s1->number < ENTITYNUM_MAX_NORMAL &&
	     cent == &cg_entities[s1->number] ) {
		if ( cent->ovaMissileMotionReset || cent->ovaMissileMotionTrajectory != s1->pos.trTime ) {
			cent->ovaMissileMotionEpoch = !cent->ovaMissileMotionEpoch;
			cent->ovaMissileMotionTrajectory = s1->pos.trTime;
			cent->ovaMissileMotionReset = qfalse;
		}
		ent.renderfx |= RF_OVA_MOTION_TAG | ((unsigned)s1->number << (RF_OVA_MOTION_SHIFT + 2));
		if ( cent->ovaMissileMotionEpoch )
			ent.renderfx |= RF_OVA_MOTION_TELEPORT;
	}
	// add to refresh list, possibly with quad glow
	CG_AddRefEntityWithPowerups( &ent, s1, TEAM_FREE, qtrue, NULL, 0, qfalse );
}

/*
===============
CG_Grapple

This is called when the grapple is sitting up against the wall
===============
*/
static void CG_Grapple( centity_t *cent ) {
	refEntity_t			ent;
	entityState_t		*s1;
	const weaponInfo_t		*weapon;

	s1 = &cent->currentState;
	if ( s1->weapon >= WP_NUM_WEAPONS ) {
		s1->weapon = 0;
	}
	weapon = &cg_weapons[s1->weapon];

	// calculate the axis
	VectorCopy( s1->angles, cent->lerpAngles);

 // FIXME add grapple pull sound here..?
	// add missile sound
	if ( weapon->missileSound ) {
		CG_LoopActorSound( cent->currentState.number, cent->lerpOrigin, vec3_origin, weapon->missileSound, CG_MissileOwner(cent) );
	}


	// Will draw cable if needed
	CG_GrappleTrail ( cent, weapon );

	// create the render entity
	memset (&ent, 0, sizeof(ent));
	VectorCopy( cent->lerpOrigin, ent.origin);
	VectorCopy( cent->lerpOrigin, ent.oldorigin);

	// flicker between two skins
	ent.skinNum = cg.clientFrame & 1;
	ent.hModel = weapon->missileModel;
	ent.renderfx = weapon->missileRenderfx | RF_NOSHADOW;

	// convert direction of travel into axis
	if ( VectorNormalize2( s1->pos.trDelta, ent.axis[0] ) == 0 ) {
		ent.axis[0][2] = 1;
	}

	trap_R_AddRefEntityToScene( &ent );
}

/*
===============
CG_Mover
===============
*/
static void CG_Mover( centity_t *cent ) {
	refEntity_t			ent;
	entityState_t		*s1;

	s1 = &cent->currentState;

	// create the render entity
	memset (&ent, 0, sizeof(ent));
	VectorCopy( cent->lerpOrigin, ent.origin);
	VectorCopy( cent->lerpOrigin, ent.oldorigin);
	AnglesToAxis( cent->lerpAngles, ent.axis );

	ent.renderfx = RF_NOSHADOW;

	// flicker between two skins (FIXME?)
	ent.skinNum = ( cg.time >> 6 ) & 1;

	// get the model, either as a bmodel or a modelindex
	if ( s1->solid == SOLID_BMODEL ) {
		ent.hModel = cgs.inlineDrawModel[s1->modelindex];
	} else {
		ent.hModel = cgs.gameModels[s1->modelindex];
	}

	// add to refresh list
	trap_R_AddRefEntityToScene(&ent);

	// add the secondary model
	if ( s1->modelindex2 ) {
		ent.skinNum = 0;
		ent.hModel = cgs.gameModels[s1->modelindex2];
		trap_R_AddRefEntityToScene(&ent);
	}

}

/*
===============
CG_Beam

Also called as an event
===============
*/
void CG_Beam( centity_t *cent ) {
	refEntity_t			ent;
	entityState_t		*s1;

	s1 = &cent->currentState;

	// create the render entity
	memset (&ent, 0, sizeof(ent));
	VectorCopy( s1->pos.trBase, ent.origin );
	VectorCopy( s1->origin2, ent.oldorigin );
	AxisClear( ent.axis );
	ent.reType = RT_BEAM;

	ent.renderfx = RF_NOSHADOW;

	// add to refresh list
	trap_R_AddRefEntityToScene(&ent);
}


/*
===============
CG_Portal
===============
*/
static void CG_Portal( centity_t *cent ) {
	refEntity_t			ent;
	entityState_t		*s1;

	s1 = &cent->currentState;

	// create the render entity
	memset (&ent, 0, sizeof(ent));
	VectorCopy( cent->lerpOrigin, ent.origin );
	VectorCopy( s1->origin2, ent.oldorigin );
	ByteToDir( s1->eventParm, ent.axis[0] );
	PerpendicularVector( ent.axis[1], ent.axis[0] );

	// negating this tends to get the directions like they want
	// we really should have a camera roll value
	VectorSubtract( vec3_origin, ent.axis[1], ent.axis[1] );

	CrossProduct( ent.axis[0], ent.axis[1], ent.axis[2] );
	ent.reType = RT_PORTALSURFACE;
	ent.oldframe = s1->powerups;
	ent.frame = s1->frame;		// rotation speed
	ent.skinNum = s1->clientNum/256.0 * 360;	// roll offset

	// add to refresh list
	trap_R_AddRefEntityToScene(&ent);
}


/*
=========================
CG_AdjustPositionForMover

Also called by client movement prediction code
=========================
*/
float CG_AdjustPositionForMover( const vec3_t in, int moverNum, int fromTime, int toTime, vec3_t out ) {
	const entityState_t *mover;
	vec3_t oldOrigin, origin, translation;
	vec3_t oldAngles, angles, rotation;
	vec3_t axis[3], offset, rotated;
	vec3_t push;

	if ( fromTime == toTime || moverNum <= 0 || moverNum >= ENTITYNUM_MAX_NORMAL ) {
		VectorCopy( in, out );
		return 0;
	}

	mover = &cg_entities[moverNum].currentState;
	if ( mover->eType != ET_MOVER ) {
		VectorCopy( in, out );
		return 0;
	}

	BG_EvaluateTrajectory( &mover->pos, fromTime, oldOrigin );
	BG_EvaluateTrajectory( &mover->pos, toTime, origin );
	VectorSubtract( origin, oldOrigin, translation );
	if ( mover->apos.trType == TR_STATIONARY || mover->apos.trType == TR_INTERPOLATE ) {
		VectorAdd( in, translation, out );
		return 0;
	}

	BG_EvaluateTrajectory( &mover->apos, fromTime, oldAngles );
	BG_EvaluateTrajectory( &mover->apos, toTime, angles );
	VectorSubtract( angles, oldAngles, rotation );
	if ( VectorCompare( rotation, vec3_origin ) ) {
		VectorAdd( in, translation, out );
		return 0;
	}

	// Unpush a future snapshot using the inverse of the forward GAME push.
	if ( toTime < fromTime ) {
		VectorNegate( rotation, rotation );
		AnglesToAxis( rotation, axis );
		VectorSubtract( in, oldOrigin, offset );
		VectorAdd( offset, translation, offset );
		out[0] = oldOrigin[0] + DotProduct( axis[0], offset );
		out[1] = oldOrigin[1] + DotProduct( axis[1], offset );
		out[2] = oldOrigin[2] + DotProduct( axis[2], offset );
		return -rotation[YAW];
	}

	// Match the pusher's angular displacement about its destination origin.
	AnglesToAxis( rotation, axis );
	VectorSubtract( in, origin, offset );
	VectorScale( axis[0], offset[0], rotated );
	VectorMA( rotated, offset[1], axis[1], rotated );
	VectorMA( rotated, offset[2], axis[2], rotated );
	VectorSubtract( rotated, offset, push );
	VectorAdd( in, translation, out );
	VectorAdd( out, push, out );
	return rotation[YAW];
}


/*
=============================
CG_InterpolateEntityPosition
=============================
*/
static void CG_InterpolateEntityPosition( centity_t *cent ) {
	vec3_t		current, next;
	float		f;

	// it would be an internal error to find an entity that interpolates without
	// a snapshot ahead of the current one
	if ( cg.nextSnap == NULL ) {
		CG_Error( "CG_InterpoateEntityPosition: cg.nextSnap == NULL" );
	}

	f = cg.frameInterpolation;

	// this will linearize a sine or parabolic curve, but it is important
	// to not extrapolate player positions if more recent data is available
	BG_EvaluateTrajectory( &cent->currentState.pos, cg.snap->serverTime, current );
	BG_EvaluateTrajectory( &cent->nextState.pos, cg.nextSnap->serverTime, next );

	cent->lerpOrigin[0] = current[0] + f * ( next[0] - current[0] );
	cent->lerpOrigin[1] = current[1] + f * ( next[1] - current[1] );
	cent->lerpOrigin[2] = current[2] + f * ( next[2] - current[2] );

	BG_EvaluateTrajectory( &cent->currentState.apos, cg.snap->serverTime, current );
	BG_EvaluateTrajectory( &cent->nextState.apos, cg.nextSnap->serverTime, next );

	cent->lerpAngles[0] = LerpAngle( current[0], next[0], f );
	cent->lerpAngles[1] = LerpAngle( current[1], next[1], f );
	cent->lerpAngles[2] = LerpAngle( current[2], next[2], f );

}

int CG_ProjectileNudgeTimeshift(centity_t *cent) {
	const int serverFrame = 1000 / cgs.sv_fps;

	/* One frame aligns local reconciliation, followed snapshots and grenade bounces. */
	if ( cent->currentState.otherEntityNum == cg.clientNum ||
	     (cg.snap && (cg.snap->ps.pm_flags & PMF_FOLLOW)) ||
	     cent->currentState.weapon == WP_GRENADE_LAUNCHER ) {
		return serverFrame;
	}

	switch (cg_projectileNudgeAuto.integer) {
		case 1:
			return cent->projectileNudge + serverFrame;
		case 2:
			return cent->projectileNudge / 2.0 + serverFrame;
		default:
			return cg_projectileNudge.integer + serverFrame;
	}
}

/*
===============
CG_CalcEntityLerpPositions

===============
*/
static void CG_CalcEntityLerpPositions( centity_t *cent ) {

//unlagged - projectile nudge
	// this will be set to how far forward projectiles will be extrapolated
	int timeshift = 0;
//unlagged - projectile nudge

//unlagged - smooth clients #2
	// this is done server-side now - cg_smoothClients is undefined
	// players will always be TR_INTERPOLATE
/*
	// if this player does not want to see extrapolated players
	if ( !cg_smoothClients.integer ) {
		// make sure the clients use TR_INTERPOLATE
		if ( cent->currentState.number < MAX_CLIENTS ) {
			cent->currentState.pos.trType = TR_INTERPOLATE;
			cent->nextState.pos.trType = TR_INTERPOLATE;
		}
	}
*/
//unlagged - smooth clients #2

	if ( cent->interpolate && cent->currentState.pos.trType == TR_INTERPOLATE ) {
		CG_InterpolateEntityPosition( cent );
		return;
	}

	// first see if we can interpolate between two snaps for
	// linear extrapolated clients
	if ( cent->interpolate && cent->currentState.pos.trType == TR_LINEAR_STOP &&
											cent->currentState.number < MAX_CLIENTS) {
		CG_InterpolateEntityPosition( cent );
		return;
	}

//unlagged - timenudge extrapolation
	// interpolating failed (probably no nextSnap), so extrapolate
	// this can also happen if the teleport bit is flipped, but that
	// won't be noticeable
	if ( cent->currentState.number < MAX_CLIENTS &&
			cent->currentState.clientNum != cg.predictedPlayerState.clientNum ) {
		cent->currentState.pos.trType = TR_LINEAR_STOP;
		cent->currentState.pos.trTime = cg.snap->serverTime;
		cent->currentState.pos.trDuration = 1000 / cgs.sv_fps;
	}
//unlagged - timenudge extrapolation

//unlagged - projectile nudge
	// if it's a missile but not a grappling hook
	if ( cent->currentState.eType == ET_MISSILE && cent->currentState.weapon != WP_GRAPPLING_HOOK ) {
		timeshift = CG_ProjectileNudgeTimeshift(cent);
	}

	// just use the current frame and evaluate as best we can
//	BG_EvaluateTrajectory( &cent->currentState.pos, cg.time, cent->lerpOrigin );
//	BG_EvaluateTrajectory( &cent->currentState.apos, cg.time, cent->lerpAngles );
	/* RUNTIME110: nextSnap can expose a missile whose trTime is still in the future.
	 * Evaluating before trTime extrapolates BEHIND its muzzle and hits rear walls. */
	BG_EvaluateTrajectory( &cent->currentState.pos,
		cent->currentState.eType == ET_MISSILE ? (cg.time + timeshift < cent->currentState.pos.trTime ? cent->currentState.pos.trTime : cg.time + timeshift) : cg.time + timeshift,
		cent->lerpOrigin );
	BG_EvaluateTrajectory( &cent->currentState.apos, cg.time + timeshift, cent->lerpAngles );

	// if there's a time shift
	if ( timeshift != 0 && cent->currentState.time2 <= 0 ) {
		trace_t tr;
		vec3_t lastOrigin;

		BG_EvaluateTrajectory( &cent->currentState.pos, (cg.time < cent->currentState.pos.trTime ? cent->currentState.pos.trTime : cg.time), lastOrigin );

		if (cent->currentState.eType == ET_MISSILE 
				&& cg_predictExplosions.integer
				&& CG_MissileTouchedPortal(lastOrigin, cent->lerpOrigin)) {
			cent->missileStatus.missileFlags |= MF_DISAPPEARED;
		}

		CG_Trace( &tr, lastOrigin, vec3_origin, vec3_origin, cent->lerpOrigin,
				// missiles fly through their owners
				// they cannot hit themselves because they are not solid
				cent->currentState.eType == ET_MISSILE ?
					CG_MissileOwner(cent) : cent->currentState.number,
				MASK_SHOT );

		// don't let the projectile go through the floor
		if ( tr.fraction < 1.0f ) {
			cent->lerpOrigin[0] = lastOrigin[0] + tr.fraction * ( cent->lerpOrigin[0] - lastOrigin[0] );
			cent->lerpOrigin[1] = lastOrigin[1] + tr.fraction * ( cent->lerpOrigin[1] - lastOrigin[1] );
			cent->lerpOrigin[2] = lastOrigin[2] + tr.fraction * ( cent->lerpOrigin[2] - lastOrigin[2] );
			if (cent->currentState.eType == ET_MISSILE) {
                OVA_ImpactContext("predicted:CG_CalcEntityLerpPositions",cent->currentState.weapon,
                    cent->currentState.number,CG_MissileOwner(cent),0,0,lastOrigin,
                    cent->lerpOrigin,cent->currentState.pos.trDelta);
                CG_PredictedExplosion(&tr, cent->currentState.weapon, NULL, cent);
				cent->missileStatus.missileFlags |= MF_DISAPPEARED;
			}
		} 
	}
//unlagged - projectile nudge

	// adjust for riding a mover if it wasn't rolled into the predicted
	// player state
	if ( cent != &cg.predictedPlayerEntity ) {
		CG_AdjustPositionForMover( cent->lerpOrigin, cent->currentState.groundEntityNum, 
		cg.snap->serverTime, cg.time, cent->lerpOrigin );
	}
}

/*
===============
CG_TeamBase
===============
*/
static void CG_TeamBase( centity_t *cent ) {
	refEntity_t model;
//#ifdef MISSIONPACK
	vec3_t angles;
	int t, h;
	float c;

	if ( cgs.gametype == GT_CTF || cgs.gametype == GT_1FCTF ) {
//#else
//	if ( cgs.gametype == GT_CTF) {
//#endif
		// show the flag base
		memset(&model, 0, sizeof(model));
		model.reType = RT_MODEL;
		VectorCopy( cent->lerpOrigin, model.lightingOrigin );
		VectorCopy( cent->lerpOrigin, model.origin );
		AnglesToAxis( cent->currentState.angles, model.axis );
		if ( cent->currentState.modelindex == TEAM_RED ) {
			model.hModel = cgs.media.redFlagBaseModel;
		}
		else if ( cent->currentState.modelindex == TEAM_BLUE ) {
			model.hModel = cgs.media.blueFlagBaseModel;
		}
		else {
			model.hModel = cgs.media.neutralFlagBaseModel;
		}
		trap_R_AddRefEntityToScene( &model );
	}
//#ifdef MISSIONPACK
	else if ( cgs.gametype == GT_OBELISK ) {
		// show the obelisk
		memset(&model, 0, sizeof(model));
		model.reType = RT_MODEL;
		VectorCopy( cent->lerpOrigin, model.lightingOrigin );
		VectorCopy( cent->lerpOrigin, model.origin );
		AnglesToAxis( cent->currentState.angles, model.axis );

		model.hModel = cgs.media.overloadBaseModel;
		trap_R_AddRefEntityToScene( &model );
		// if hit
		if ( cent->currentState.frame == 1) {
			// show hit model
			// modelindex2 is the health value of the obelisk
			c = cent->currentState.modelindex2;
			model.shaderRGBA[0] = 0xff;
			model.shaderRGBA[1] = c;
			model.shaderRGBA[2] = c;
			model.shaderRGBA[3] = 0xff;
			//
			model.hModel = cgs.media.overloadEnergyModel;
			trap_R_AddRefEntityToScene( &model );
		}
		// if respawning
		if ( cent->currentState.frame == 2) {
			if ( !cent->miscTime ) {
				cent->miscTime = cg.time;
			}
			t = cg.time - cent->miscTime;
			h = (cg_obeliskRespawnDelay.integer - 5) * 1000;
			//
			if (t > h) {
				c = (float) (t - h) / h;
				if (c > 1)
					c = 1;
			}
			else {
				c = 0;
			}
			// show the lights
			AnglesToAxis( cent->currentState.angles, model.axis );
			//
			model.shaderRGBA[0] = c * 0xff;
			model.shaderRGBA[1] = c * 0xff;
			model.shaderRGBA[2] = c * 0xff;
			model.shaderRGBA[3] = c * 0xff;

			model.hModel = cgs.media.overloadLightsModel;
			trap_R_AddRefEntityToScene( &model );
			// show the target
			if (t > h) {
				if ( !cent->muzzleFlashTime ) {
					trap_S_StartSound (cent->lerpOrigin, ENTITYNUM_NONE, CHAN_BODY,  cgs.media.obeliskRespawnSound);
					cent->muzzleFlashTime = 1;
				}
				VectorCopy(cent->currentState.angles, angles);
				angles[YAW] += (float) 16 * acos(1-c) * 180 / M_PI;
				AnglesToAxis( angles, model.axis );

				VectorScale( model.axis[0], c, model.axis[0]);
				VectorScale( model.axis[1], c, model.axis[1]);
				VectorScale( model.axis[2], c, model.axis[2]);

				model.shaderRGBA[0] = 0xff;
				model.shaderRGBA[1] = 0xff;
				model.shaderRGBA[2] = 0xff;
				model.shaderRGBA[3] = 0xff;
				//
				model.origin[2] += 56;
				model.hModel = cgs.media.overloadTargetModel;
				trap_R_AddRefEntityToScene( &model );
			}
			else {
				//FIXME: show animated smoke
			}
		}
		else {
			cent->miscTime = 0;
			cent->muzzleFlashTime = 0;
			// modelindex2 is the health value of the obelisk
			c = cent->currentState.modelindex2;
			model.shaderRGBA[0] = 0xff;
			model.shaderRGBA[1] = c;
			model.shaderRGBA[2] = c;
			model.shaderRGBA[3] = 0xff;
			// show the lights
			model.hModel = cgs.media.overloadLightsModel;
			trap_R_AddRefEntityToScene( &model );
			// show the target
			model.origin[2] += 56;
			model.hModel = cgs.media.overloadTargetModel;
			trap_R_AddRefEntityToScene( &model );
		}
	}
	else if ( cgs.gametype == GT_HARVESTER ) {
		// show harvester model
		memset(&model, 0, sizeof(model));
		model.reType = RT_MODEL;
		VectorCopy( cent->lerpOrigin, model.lightingOrigin );
		VectorCopy( cent->lerpOrigin, model.origin );
		AnglesToAxis( cent->currentState.angles, model.axis );

		if ( cent->currentState.modelindex == TEAM_RED ) {
			model.hModel = cgs.media.harvesterModel;
			model.customSkin = cgs.media.harvesterRedSkin;
		}
		else if ( cent->currentState.modelindex == TEAM_BLUE ) {
			model.hModel = cgs.media.harvesterModel;
			model.customSkin = cgs.media.harvesterBlueSkin;
		}
		else {
			model.hModel = cgs.media.harvesterNeutralModel;
			model.customSkin = 0;
		}
		trap_R_AddRefEntityToScene( &model );
	}
//#endif
}

/*
===============
CG_AddCEntity

===============
*/
static void CG_AddCEntity( centity_t *cent ) {
	// event-only entities will have been dealt with already
	if ( cent->currentState.eType >= ET_EVENTS ) {
		return;
	}

	// calculate the current origin
	CG_CalcEntityLerpPositions( cent );

	// add automatic effects
	CG_EntityEffects( cent );

	switch ( cent->currentState.eType ) {
	default:
		CG_Error( "Bad entity type: %i\n", cent->currentState.eType );
		break;
	case ET_INVISIBLE:
	case ET_PUSH_TRIGGER:
	case ET_TELEPORT_TRIGGER:
		break;
	case ET_GENERAL:
		CG_General( cent );
		break;
	case ET_PLAYER:
        CG_GauntletWallContact(cent);
		CG_Player( cent );
		break;
	case ET_ITEM:
		CG_Item( cent );
		break;
	case ET_MISSILE:
		CG_Missile( cent );
		break;
	case ET_MOVER:
		CG_Mover( cent );
		break;
	case ET_BEAM:
		CG_Beam( cent );
		break;
	case ET_PORTAL:
		CG_Portal( cent );
		break;
	case ET_SPEAKER:
		CG_Speaker( cent );
		break;
	case ET_GRAPPLE:
		CG_Grapple( cent );
		break;
	case ET_TEAM:
		CG_TeamBase( cent );
		break;
	}
}

/*
===============
CG_AddPacketEntities

===============
*/
void CG_AddPacketEntities( void ) {
	int					num;
	centity_t			*cent;
	playerState_t		*ps;
	byte earlyAdded[MAX_GENTITIES];

	OVA_ClearPlayerNameAnchors();

	// set cg.frameInterpolation
	if ( cg.nextSnap ) {
		int		delta;

		delta = (cg.nextSnap->serverTime - cg.snap->serverTime);
		if ( delta == 0 ) {
			cg.frameInterpolation = 0;
		} else {
			cg.frameInterpolation = (float)( cg.time - cg.snap->serverTime ) / delta;
		}
	} else {
		cg.frameInterpolation = 0;	// actually, it should never be used, because 
									// no entities should be marked as interpolating
	}

	// the auto-rotating items will all have the same axis
	cg.autoAngles[0] = 0;
	cg.autoAngles[1] = ( cg.time & 2047 ) * 360 / 2048.0;
	cg.autoAngles[2] = 0;

	cg.autoAnglesFast[0] = 0;
	cg.autoAnglesFast[1] = ( cg.time & 1023 ) * 360 / 1024.0f;
	cg.autoAnglesFast[2] = 0;

	AnglesToAxis( cg.autoAngles, cg.autoAxis );
	AnglesToAxis( cg.autoAnglesFast, cg.autoAxisFast );

	// generate and add the entity from the playerstate
	ps = &cg.predictedPlayerState;
	BG_PlayerStateToEntityState( ps, &cg.predictedPlayerEntity.currentState, qfalse );
	CG_AddCEntity( &cg.predictedPlayerEntity );

	CG_BuildSolidList();

	// lerp the non-predicted value for lightning gun origins
	CG_CalcEntityLerpPositions( &cg_entities[ cg.snap->ps.clientNum ] );

//unlagged - early transitioning
	if ( cg.nextSnap ) {
		memset(earlyAdded, 0, sizeof(earlyAdded));
		// pre-add some of the entities sent over by the server
		// we have data for them and they don't need to interpolate
		for ( num = 0 ; num < cg.nextSnap->numEntities ; num++ ) {
			cent = &cg_entities[ cg.nextSnap->entities[ num ].number ];
			if ( cent->nextState.eType == ET_MISSILE 
					|| cent->nextState.eType == ET_GENERAL
			  		|| cent->nextState.eType == ET_ITEM ) {
				// transition it immediately and add it
				CG_TransitionEntity( cent );
				cent->interpolate = qtrue;
				CG_AddCEntity( cent );
				earlyAdded[cg.nextSnap->entities[num].number] = 1;
			}
		}
	}
//unlagged - early transitioning

	// add each entity sent over by the server
	for ( num = 0 ; num < cg.snap->numEntities ; num++ ) {
		cent = &cg_entities[ cg.snap->entities[ num ].number ];
		/* A slot absent from nextSnap can still carry its old nextState. */
		if ( !cg.nextSnap || !earlyAdded[cg.snap->entities[num].number] ) {
			CG_AddCEntity( cent );
		}
	}
}

