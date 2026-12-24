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
// ui_players.c

#include "ui_local.h"
#define OVA_TAUNT_POSE_IMPLEMENTATION
#include "../qcommon/ova_taunt_pose.h"
#undef OVA_TAUNT_POSE_IMPLEMENTATION
extern void UI_OVAResolveCharacterProfile(char *model,char *skin);
#include "../qcommon/ova_rx097_character_profile.h"
#define OVA_TAUNT_LERP_TAG trap_CM_LerpTag
#include "../qcommon/ova_taunt_model.h"
#undef OVA_TAUNT_LERP_TAG


#define UI_TIMER_GESTURE		2300
#define UI_TIMER_JUMP			1000
#define UI_TIMER_LAND			130
#define UI_TIMER_WEAPON_SWITCH	300
#define UI_TIMER_ATTACK			500
#define	UI_TIMER_MUZZLE_FLASH	20
#define	UI_TIMER_WEAPON_DELAY	250

#define JUMP_HEIGHT				56

#define SWINGSPEED				0.3f

#define SPIN_SPEED				0.9f
#define COAST_TIME				1000


static int			dp_realtime;
static float		jumpHeight;


/*
===============
UI_PlayerInfo_SetWeapon
===============
*/
#include "../qcommon/ova_asset_routing.inc"
static qhandle_t ovaMvpFlashShader,ovaMvpOwnerFlashShader;
static void UI_PlayerInfo_SetWeapon( playerInfo_t *pi, weapon_t weaponNum ) {
	gitem_t *	item;
	char		path[MAX_QPATH];
	char		worldmodel[MAX_QPATH];

	pi->currentWeapon = weaponNum;

	pi->realWeapon = weaponNum;
	pi->weaponModel = 0;
	pi->barrelModel = 0;
	pi->flashModel = 0;

	if ( weaponNum == WP_NONE ) {
		return;
	}

	for ( item = bg_itemlist + 1; item->classname ; item++ ) {
		if ( item->giType != IT_WEAPON ) {
			continue;
		}
		if ( item->giTag == weaponNum ) {
			break;
		}
	}

	if ( item->classname ) {
		pi->weaponModel = OVA_RegisterWeaponModel( item, worldmodel );
	}

	if( pi->weaponModel == 0 ) {
        Com_Printf("OVA ASSET weapon/%i missing selected provider model; preview omitted\n",weaponNum);
        pi->realWeapon = WP_NONE;
        return;
	}

	if ( weaponNum == WP_MACHINEGUN || weaponNum == WP_GAUNTLET || weaponNum == WP_BFG ) {
		Q_strncpyz( path, worldmodel, sizeof(path) );
		COM_StripExtension( path, path, sizeof(path) );
		strcat( path, "_barrel.md3" );
		pi->barrelModel = trap_FS_FOpenFile(path, NULL, FS_READ) > 0 ? trap_R_RegisterModel( path ) : 0;
	}

	Q_strncpyz( path, worldmodel, sizeof(path) );
	COM_StripExtension( path, path, sizeof(path) );
	strcat( path, "_flash.md3" );
	pi->flashModel = trap_FS_FOpenFile(path, NULL, FS_READ) > 0 ? trap_R_RegisterModel( path ) : 0;

	switch( weaponNum ) {
	case WP_GAUNTLET:
		MAKERGB( pi->flashDlightColor, 0.6f, 0.6f, 1 );
		break;

	case WP_MACHINEGUN:
		MAKERGB( pi->flashDlightColor, 1, 1, 0 );
		break;

	case WP_SHOTGUN:
		MAKERGB( pi->flashDlightColor, 1, 1, 0 );
		break;

	case WP_GRENADE_LAUNCHER:
		MAKERGB( pi->flashDlightColor, 1, 0.7f, 0.5f );
		break;

	case WP_ROCKET_LAUNCHER:
		MAKERGB( pi->flashDlightColor, 1, 0.75f, 0 );
		break;

	case WP_LIGHTNING:
		MAKERGB( pi->flashDlightColor, 0.6f, 0.6f, 1 );
		break;

	case WP_RAILGUN:
		MAKERGB( pi->flashDlightColor, 1, 0.5f, 0 );
		break;

	case WP_PLASMAGUN:
		MAKERGB( pi->flashDlightColor, 0.6f, 0.6f, 1 );
		break;

	case WP_BFG:
		MAKERGB( pi->flashDlightColor, 1, 0.7f, 1 );
		break;

	case WP_GRAPPLING_HOOK:
		MAKERGB( pi->flashDlightColor, 0.6f, 0.6f, 1 );
		break;

	default:
		MAKERGB( pi->flashDlightColor, 1, 1, 1 );
		break;
	}
}


/*
===============
UI_ForceLegsAnim
===============
*/
static void UI_ForceLegsAnim( playerInfo_t *pi, int anim ) {
	pi->legsAnim = ( ( pi->legsAnim & ANIM_TOGGLEBIT ) ^ ANIM_TOGGLEBIT ) | anim;

	if ( anim == LEGS_JUMP ) {
		pi->legsAnimationTimer = UI_TIMER_JUMP;
	}
}


/*
===============
UI_SetLegsAnim
===============
*/
static void UI_SetLegsAnim( playerInfo_t *pi, int anim ) {
	if ( pi->pendingLegsAnim ) {
		anim = pi->pendingLegsAnim;
		pi->pendingLegsAnim = 0;
	}
	UI_ForceLegsAnim( pi, anim );
}


/*
===============
UI_ForceTorsoAnim
===============
*/
static void UI_ForceTorsoAnim( playerInfo_t *pi, int anim ) {
	pi->torsoAnim = ( ( pi->torsoAnim & ANIM_TOGGLEBIT ) ^ ANIM_TOGGLEBIT ) | anim;

	if ( anim == TORSO_GESTURE ) {
		pi->torsoAnimationTimer = UI_TIMER_GESTURE;
	}

	if ( anim == TORSO_ATTACK || anim == TORSO_ATTACK2 ) {
		pi->torsoAnimationTimer = UI_TIMER_ATTACK;
	}
}


/*
===============
UI_SetTorsoAnim
===============
*/
static void UI_SetTorsoAnim( playerInfo_t *pi, int anim ) {
	if ( pi->pendingTorsoAnim ) {
		anim = pi->pendingTorsoAnim;
		pi->pendingTorsoAnim = 0;
	}

	UI_ForceTorsoAnim( pi, anim );
}


/*
===============
UI_TorsoSequencing
===============
*/
static void UI_TorsoSequencing( playerInfo_t *pi ) {
	int		currentAnim;

	currentAnim = pi->torsoAnim & ~ANIM_TOGGLEBIT;

	if ( pi->weapon != pi->currentWeapon ) {
		if ( currentAnim != TORSO_DROP ) {
			pi->torsoAnimationTimer = UI_TIMER_WEAPON_SWITCH;
			UI_ForceTorsoAnim( pi, TORSO_DROP );
		}
	}

	if ( pi->torsoAnimationTimer > 0 ) {
		return;
	}

	if( currentAnim == TORSO_GESTURE ) {
		UI_SetTorsoAnim( pi, TORSO_STAND );
		return;
	}

	if( currentAnim == TORSO_ATTACK || currentAnim == TORSO_ATTACK2 ) {
		UI_SetTorsoAnim( pi, TORSO_STAND );
		return;
	}

	if ( currentAnim == TORSO_DROP ) {
		UI_PlayerInfo_SetWeapon( pi, pi->weapon );
		pi->torsoAnimationTimer = UI_TIMER_WEAPON_SWITCH;
		UI_ForceTorsoAnim( pi, TORSO_RAISE );
		return;
	}

	if ( currentAnim == TORSO_RAISE ) {
		UI_SetTorsoAnim( pi, TORSO_STAND );
		return;
	}
}


/*
===============
UI_LegsSequencing
===============
*/
static void UI_LegsSequencing( playerInfo_t *pi ) {
	int		currentAnim;

	currentAnim = pi->legsAnim & ~ANIM_TOGGLEBIT;

	if ( pi->legsAnimationTimer > 0 ) {
		if ( currentAnim == LEGS_JUMP ) {
			jumpHeight = JUMP_HEIGHT * sin( M_PI * ( UI_TIMER_JUMP - pi->legsAnimationTimer ) / UI_TIMER_JUMP );
		}
		return;
	}

	if ( currentAnim == LEGS_JUMP ) {
		UI_ForceLegsAnim( pi, LEGS_LAND );
		pi->legsAnimationTimer = UI_TIMER_LAND;
        if (UI_OVAMvpRecordPreview(pi)) {
            const animation_t *land = &pi->animations[LEGS_LAND];
            pi->legsAnimationTimer = land->initialLerp + land->numFrames * land->frameLerp;
        }
		jumpHeight = 0;
		return;
	}

	if ( currentAnim == LEGS_LAND ) {
		UI_SetLegsAnim( pi, LEGS_IDLE );
		return;
	}
}


/*
======================
UI_PositionEntityOnTag
======================
*/
static void UI_PositionEntityOnTag( refEntity_t *entity, const refEntity_t *parent, 
							clipHandle_t parentModel, char *tagName ) {
	int				i;
	orientation_t	lerped;
	
	// lerp the tag
	trap_CM_LerpTag( &lerped, parentModel, parent->oldframe, parent->frame,
		1.0 - parent->backlerp, tagName );

	// FIXME: allow origin offsets along tag?
	VectorCopy( parent->origin, entity->origin );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorMA( entity->origin, lerped.origin[i], parent->axis[i], entity->origin );
	}

	// cast away const because of compiler problems
	MatrixMultiply( lerped.axis, ((refEntity_t*)parent)->axis, entity->axis );
	entity->backlerp = parent->backlerp;
}


/*
======================
UI_PositionRotatedEntityOnTag
======================
*/
static void UI_PositionRotatedEntityOnTag( refEntity_t *entity, const refEntity_t *parent, 
							clipHandle_t parentModel, char *tagName ) {
	int				i;
	orientation_t	lerped;
	vec3_t			tempAxis[3];

	// lerp the tag
	trap_CM_LerpTag( &lerped, parentModel, parent->oldframe, parent->frame,
		1.0 - parent->backlerp, tagName );

	// FIXME: allow origin offsets along tag?
	VectorCopy( parent->origin, entity->origin );
	for ( i = 0 ; i < 3 ; i++ ) {
		VectorMA( entity->origin, lerped.origin[i], parent->axis[i], entity->origin );
	}

	// cast away const because of compiler problems
	MatrixMultiply( entity->axis, ((refEntity_t *)parent)->axis, tempAxis );
	MatrixMultiply( lerped.axis, tempAxis, entity->axis );
}


/*
===============
UI_SetLerpFrameAnimation
===============
*/
static void UI_SetLerpFrameAnimation( playerInfo_t *ci, lerpFrame_t *lf, int newAnimation ) {
	animation_t	*anim;

	lf->animationNumber = newAnimation;
	newAnimation &= ~ANIM_TOGGLEBIT;

	if ( newAnimation < 0 || newAnimation >= MAX_ANIMATIONS ) {
		trap_Error( va("Bad animation number: %i", newAnimation) );
	}

	anim = &ci->animations[ newAnimation ];

	lf->animation = anim;
	lf->animationTime = lf->frameTime + anim->initialLerp;
}


/*
===============
UI_RunLerpFrame
===============
*/
static void UI_RunLerpFrame( playerInfo_t *ci, lerpFrame_t *lf, int newAnimation ) {
	int			f;
	animation_t	*anim;

	// see if the animation sequence is switching
	if ( newAnimation != lf->animationNumber || !lf->animation ) {
		UI_SetLerpFrameAnimation( ci, lf, newAnimation );
	}

	// if we have passed the current frame, move it to
	// oldFrame and calculate a new frame
	if ( dp_realtime >= lf->frameTime ) {
		lf->oldFrame = lf->frame;
		lf->oldFrameTime = lf->frameTime;

		// get the next frame based on the animation
		anim = lf->animation;
		if ( dp_realtime < lf->animationTime ) {
			lf->frameTime = lf->animationTime;		// initial lerp
		} else {
			lf->frameTime = lf->oldFrameTime + anim->frameLerp;
		}
		f = ( lf->frameTime - lf->animationTime ) / anim->frameLerp;
		if ( f >= anim->numFrames ) {
			f -= anim->numFrames;
			if ( anim->loopFrames ) {
				f %= anim->loopFrames;
				f += anim->numFrames - anim->loopFrames;
			} else {
				f = anim->numFrames - 1;
				// the animation is stuck at the end, so it
				// can immediately transition to another sequence
				lf->frameTime = dp_realtime;
			}
		}
		lf->frame = anim->firstFrame + (anim->reversed?anim->numFrames-1-f:f);
		lf->frameAnimationNumber = lf->animationNumber & ~ANIM_TOGGLEBIT;
		if ( dp_realtime > lf->frameTime ) {
			lf->frameTime = dp_realtime;
		}
	}

	if ( lf->frameTime > dp_realtime + 200 ) {
		lf->frameTime = dp_realtime;
	}

	if ( lf->oldFrameTime > dp_realtime ) {
		lf->oldFrameTime = dp_realtime;
	}
	// calculate current lerp value
	if ( lf->frameTime == lf->oldFrameTime ) {
		lf->backlerp = 0;
	} else {
		lf->backlerp = 1.0 - (float)( dp_realtime - lf->oldFrameTime ) / ( lf->frameTime - lf->oldFrameTime );
	}
}


/*
===============
UI_PlayerAnimation
===============
*/
static void UI_PlayerAnimation( playerInfo_t *pi, int *legsOld, int *legs, float *legsBackLerp,
						int *torsoOld, int *torso, float *torsoBackLerp ) {

	// legs animation
	pi->legsAnimationTimer -= uis.frametime;
	if ( pi->legsAnimationTimer < 0 ) {
		pi->legsAnimationTimer = 0;
	}

	UI_LegsSequencing( pi );

	if ( pi->legs.yawing && ( pi->legsAnim & ~ANIM_TOGGLEBIT ) == LEGS_IDLE ) {
		UI_RunLerpFrame( pi, &pi->legs, LEGS_TURN );
	} else {
		UI_RunLerpFrame( pi, &pi->legs, pi->legsAnim );
	}
	*legsOld = pi->legs.oldFrame;
	*legs = pi->legs.frame;
	*legsBackLerp = pi->legs.backlerp;

	// torso animation
	pi->torsoAnimationTimer -= uis.frametime;
	if ( pi->torsoAnimationTimer < 0 ) {
		pi->torsoAnimationTimer = 0;
	}

	UI_TorsoSequencing( pi );

	UI_RunLerpFrame( pi, &pi->torso, pi->torsoAnim );
	*torsoOld = pi->torso.oldFrame;
	*torso = pi->torso.frame;
	*torsoBackLerp = pi->torso.backlerp;
}


/*
==================
UI_SwingAngles
==================
*/
static void UI_SwingAngles( float destination, float swingTolerance, float clampTolerance,
					float speed, float *angle, qboolean *swinging ) {
	float	swing;
	float	move;
	float	scale;

	if ( !*swinging ) {
		// see if a swing should be started
		swing = AngleSubtract( *angle, destination );
		if ( swing > swingTolerance || swing < -swingTolerance ) {
			*swinging = qtrue;
		}
	}

	if ( !*swinging ) {
		return;
	}
	
	// modify the speed depending on the delta
	// so it doesn't seem so linear
	swing = AngleSubtract( destination, *angle );
	scale = fabs( swing );
	if ( scale < swingTolerance * 0.5 ) {
		scale = 0.5;
	} else if ( scale < swingTolerance ) {
		scale = 1.0;
	} else {
		scale = 2.0;
	}

	// swing towards the destination angle
	if ( swing >= 0 ) {
		move = uis.frametime * scale * speed;
		if ( move >= swing ) {
			move = swing;
			*swinging = qfalse;
		}
		*angle = AngleMod( *angle + move );
	} else if ( swing < 0 ) {
		move = uis.frametime * scale * -speed;
		if ( move <= swing ) {
			move = swing;
			*swinging = qfalse;
		}
		*angle = AngleMod( *angle + move );
	}

	// clamp to no more than tolerance
	swing = AngleSubtract( destination, *angle );
	if ( swing > clampTolerance ) {
		*angle = AngleMod( destination - (clampTolerance - 1) );
	} else if ( swing < -clampTolerance ) {
		*angle = AngleMod( destination + (clampTolerance - 1) );
	}
}


/*
======================
UI_MovedirAdjustment
======================
*/
static float UI_MovedirAdjustment( playerInfo_t *pi ) {
	vec3_t		relativeAngles;
	vec3_t		moveVector;

	VectorSubtract( pi->viewAngles, pi->moveAngles, relativeAngles );
	AngleVectors( relativeAngles, moveVector, NULL, NULL );
	if ( Q_fabs( moveVector[0] ) < 0.01 ) {
		moveVector[0] = 0.0;
	}
	if ( Q_fabs( moveVector[1] ) < 0.01 ) {
		moveVector[1] = 0.0;
	}

	if ( moveVector[1] == 0 && moveVector[0] > 0 ) {
		return 0;
	}
	if ( moveVector[1] < 0 && moveVector[0] > 0 ) {
		return 22;
	}
	if ( moveVector[1] < 0 && moveVector[0] == 0 ) {
		return 45;
	}
	if ( moveVector[1] < 0 && moveVector[0] < 0 ) {
		return -22;
	}
	if ( moveVector[1] == 0 && moveVector[0] < 0 ) {
		return 0;
	}
	if ( moveVector[1] > 0 && moveVector[0] < 0 ) {
		return 22;
	}
	if ( moveVector[1] > 0 && moveVector[0] == 0 ) {
		return  -45;
	}

	return -22;
}


/*
===============
UI_PlayerAngles
===============
*/
static void UI_PlayerAngles( playerInfo_t *pi, vec3_t legs[3], vec3_t torso[3], vec3_t head[3] ) {
	vec3_t		legsAngles, torsoAngles, headAngles;
	float		dest;
	float		adjust;

	VectorCopy( pi->viewAngles, headAngles );
	headAngles[YAW] = AngleMod( headAngles[YAW] );
	VectorClear( legsAngles );
	VectorClear( torsoAngles );

	// --------- yaw -------------

	// allow yaw to drift a bit
	if ( ( pi->legsAnim & ~ANIM_TOGGLEBIT ) != LEGS_IDLE 
		|| ( pi->torsoAnim & ~ANIM_TOGGLEBIT ) != TORSO_STAND  ) {
		// if not standing still, always point all in the same direction
		pi->torso.yawing = qtrue;	// always center
		pi->torso.pitching = qtrue;	// always center
		pi->legs.yawing = qtrue;	// always center
	}

	// adjust legs for movement dir
	adjust = UI_MovedirAdjustment( pi );
	legsAngles[YAW] = headAngles[YAW] + adjust;
	torsoAngles[YAW] = headAngles[YAW] + 0.25 * adjust;


	// torso
	UI_SwingAngles( torsoAngles[YAW], 25, 90, SWINGSPEED, &pi->torso.yawAngle, &pi->torso.yawing );
	UI_SwingAngles( legsAngles[YAW], 40, 90, SWINGSPEED, &pi->legs.yawAngle, &pi->legs.yawing );

	torsoAngles[YAW] = pi->torso.yawAngle;
	legsAngles[YAW] = pi->legs.yawAngle;

	// --------- pitch -------------

	// only show a fraction of the pitch angle in the torso
	if ( headAngles[PITCH] > 180 ) {
		dest = (-360 + headAngles[PITCH]) * 0.75;
	} else {
		dest = headAngles[PITCH] * 0.75;
	}
	UI_SwingAngles( dest, 15, 30, 0.1f, &pi->torso.pitchAngle, &pi->torso.pitching );
	torsoAngles[PITCH] = pi->torso.pitchAngle;

	/* Some legal provider models (including TankJr) author a single-frame
	 * standing pose. Add a subtle upper-body idle only in the menu, instead
	 * of substituting their walk/gesture animation. Feet and root stay fixed.
	 * Animated standing poses and action previews remain unchanged. */
	if ((pi->legsAnim & ~ANIM_TOGGLEBIT)==LEGS_IDLE &&
	    ((pi->torsoAnim & ~ANIM_TOGGLEBIT)==TORSO_STAND ||
	     (pi->torsoAnim & ~ANIM_TOGGLEBIT)==TORSO_STAND2) &&
	    pi->animations[LEGS_IDLE].numFrames<=1 &&
	    pi->animations[pi->torsoAnim & ~ANIM_TOGGLEBIT].numFrames<=1) {
		float phase=(dp_realtime%24000)*0.001f;
		torsoAngles[PITCH]+=0.65f*sin(phase*1.570796327f);
		headAngles[YAW]+=1.5f*sin(phase*0.785398163f);
		headAngles[PITCH]+=0.4f*sin(phase*1.570796327f);
	}

	// pull the angles back out of the hierarchial chain
	AnglesSubtract( headAngles, torsoAngles, headAngles );
	AnglesSubtract( torsoAngles, legsAngles, torsoAngles );
	AnglesToAxis( legsAngles, legs );
	AnglesToAxis( torsoAngles, torso );
	AnglesToAxis( headAngles, head );
}


/*
===============
UI_PlayerFloatSprite
===============
*/
static void UI_PlayerFloatSprite( playerInfo_t *pi, vec3_t origin, qhandle_t shader ) {
	refEntity_t		ent;

	memset( &ent, 0, sizeof( ent ) );
	VectorCopy( origin, ent.origin );
	ent.origin[2] += 48;
	ent.reType = RT_SPRITE;
	ent.customShader = shader;
	ent.radius = 10;
	ent.renderfx = 0;
	trap_R_AddRefEntityToScene( &ent );
}


/*
======================
UI_MachinegunSpinAngle
======================
*/
float	UI_MachinegunSpinAngle( playerInfo_t *pi ) {
	int		delta;
	float	angle;
	float	speed;
	int		torsoAnim;

	delta = dp_realtime - pi->barrelTime;
	if ( pi->barrelSpinning ) {
		angle = pi->barrelAngle + delta * SPIN_SPEED;
	} else {
		if ( delta > COAST_TIME ) {
			delta = COAST_TIME;
		}

		speed = 0.5 * ( SPIN_SPEED + (float)( COAST_TIME - delta ) / COAST_TIME );
		angle = pi->barrelAngle + delta * speed;
	}

	torsoAnim = pi->torsoAnim  & ~ANIM_TOGGLEBIT;
	if( torsoAnim == TORSO_ATTACK2 ) {
		torsoAnim = TORSO_ATTACK;
	}
	if ( pi->barrelSpinning == !(torsoAnim == TORSO_ATTACK) ) {
		pi->barrelTime = dp_realtime;
		pi->barrelAngle = AngleMod( angle );
		pi->barrelSpinning = !!(torsoAnim == TORSO_ATTACK);
	}

	return angle;
}


/*
===============
UI_DrawPlayer
===============
*/
/* Menu preview only. Fit the assembled model and weapon, never player hulls.
 * MD3 bounds cover authored frames; tag transforms come from this draw. */
/* Existing UI_R_MODELBOUNDS syscall, present in both engine and UI wrapper.
 * Legacy q3_ui/ui_local.h omitted this declaration. No new VM syscall. */
void trap_R_ModelBounds(clipHandle_t model,vec3_t mins,vec3_t maxs);
/* MD3 frame zero can be a death pose: cache real frame bounds at registration.
 * No filesystem calls or allocations in the draw path. */
#define OVA_PREVIEW_MODELS 16
#define OVA_PREVIEW_FRAMES 512
typedef struct {qhandle_t model;int count;vec3_t bounds[OVA_PREVIEW_FRAMES][2];} ovaPreviewBounds_t;
static ovaPreviewBounds_t ovaPreviewBounds[OVA_PREVIEW_MODELS];
static int ovaPreviewBoundsNext;
static void OVA_PreviewCacheBounds(qhandle_t model,const char *filename) {
    int header[27],length,count,offset,i,j;float frame[14];fileHandle_t f;
    ovaPreviewBounds_t *cache;
    if(!model)return;
    for(i=0;i<OVA_PREVIEW_MODELS;i++)if(ovaPreviewBounds[i].model==model)return;
    length=trap_FS_FOpenFile(filename,&f,FS_READ);if(!f)return;
    if(length<108){trap_FS_FCloseFile(f);return;}
    trap_FS_Read(header,108,f);
    count=LittleLong(header[19]);offset=LittleLong(header[23]);
    if(LittleLong(header[0])!=0x33504449 || LittleLong(header[1])!=15 ||
       count<1 || count>OVA_PREVIEW_FRAMES || offset!=108 || length<108+count*56) {
        trap_FS_FCloseFile(f);return;
    }
    cache=&ovaPreviewBounds[ovaPreviewBoundsNext++%OVA_PREVIEW_MODELS];
    cache->model=model;cache->count=count;
    for(i=0;i<count;i++) {
        trap_FS_Read(frame,56,f);
        for(j=0;j<3;j++){cache->bounds[i][0][j]=LittleFloat(frame[j]);cache->bounds[i][1][j]=LittleFloat(frame[j+3]);}
    }
    trap_FS_FCloseFile(f);
}
static void OVA_PreviewBounds(const refEntity_t *part,vec3_t mins,vec3_t maxs) {
    vec3_t localMin,localMax,point;int corner,axis,k;
    if(!part->hModel)return;
    trap_R_ModelBounds(part->hModel,localMin,localMax);
    for(k=0;k<OVA_PREVIEW_MODELS;k++)if(ovaPreviewBounds[k].model==part->hModel) {
        ovaPreviewBounds_t *cache=&ovaPreviewBounds[k];
        int a=part->frame,b=part->oldframe;
        if(a>=0 && b>=0 && a<cache->count && b<cache->count)for(axis=0;axis<3;axis++) {
            localMin[axis]=(cache->bounds[a][0][axis]<cache->bounds[b][0][axis]?cache->bounds[a][0][axis]:cache->bounds[b][0][axis]);
            localMax[axis]=(cache->bounds[a][1][axis]>cache->bounds[b][1][axis]?cache->bounds[a][1][axis]:cache->bounds[b][1][axis]);
        }
        break;
    }
    for(corner=0;corner<8;corner++) {
        VectorCopy(part->origin,point);
        for(axis=0;axis<3;axis++) {
            float value=(corner&(1<<axis))?localMax[axis]:localMin[axis];
            VectorMA(point,value,part->axis[axis],point);
        }
        for(k=0;k<3;k++){if(point[k]<mins[k])mins[k]=point[k];if(point[k]>maxs[k])maxs[k]=point[k];}
    }
}
static void OVA_PreviewFrame(refdef_t *view,const vec3_t mins,const vec3_t maxs) {
    float horizontal,vertical,distance=0,margin,verticalFit;int corner;
    if(mins[0]>maxs[0])return;
    horizontal=tan(DEG2RAD(view->fov_x)*0.5f);
    vertical=tan(DEG2RAD(view->fov_y)*0.5f);
    if(horizontal<=0 || vertical<=0)return;
    view->vieworg[1]=(mins[1]+maxs[1])*0.5f;
    view->vieworg[2]=(mins[2]+maxs[2])*0.5f;
    /* A small viewport margin keeps interpolated tags away from the scissor.
     * Preserve the existing camera distance unless assembled bounds need more. */
    margin=1.04f;
    for(corner=0;corner<8;corner++) {
        float x=(corner&1)?maxs[0]:mins[0];
        float y=((corner&2)?maxs[1]:mins[1])-view->vieworg[1];
        float z=((corner&4)?maxs[2]:mins[2])-view->vieworg[2];
        float horizontalNeed=fabs(y)/horizontal,verticalNeed=fabs(z)/vertical;
        float needed=(horizontalNeed>verticalNeed?horizontalNeed:verticalNeed)*margin-x;
        if(needed>distance)distance=needed;
    }
    /* Anchor the complete bounds near the preview floor. Wide models fit by
     * width and otherwise float above narrow models when vertically centered.
     * Keep distance unless a two-percent top/bottom margin requires more. */
    verticalFit=(maxs[2]-mins[2])/(1.92f*vertical)-mins[0];
    if(verticalFit>distance)distance=verticalFit;
    view->vieworg[0]=-distance;
    view->vieworg[2]=mins[2]+0.96f*(mins[0]+distance)*vertical;
}
#include "ova_beta090_preview_stable.inc"
/* The UI tag trap has no boolean return. Required body tags may validly
 * have a zero origin; preserve the renderer-provided fallback in that case. */
static int OVA_MvpFramingTag(orientation_t *tag,clipHandle_t model,int oldFrame,
                           int frame,float fraction,const char *name){
    trap_CM_LerpTag(tag,model,oldFrame,frame,fraction,name);return 1;
}
#define OVA_MVP_FRAME_LERPTAG OVA_MvpFramingTag
#include "ova_rx096_mvp_framing.h"
#undef OVA_MVP_FRAME_LERPTAG
/* The historical UI trap discards the renderer boolean. Missing MD3 tags
 * clear their origin; reject that result rather than treating trap zero as
 * failure for every valid Rocket attachment. Only cached preview metadata. */
static int OVA_MvpUiLerpTag(orientation_t *tag,clipHandle_t model,int oldFrame,
                          int frame,float fraction,const char *name) {
    trap_CM_LerpTag(tag,model,oldFrame,frame,fraction,name);
    return tag->origin[0]!=0 || tag->origin[1]!=0 || tag->origin[2]!=0;
}
#define OVA_MVP_LERP_TAG OVA_MvpUiLerpTag
void trap_R_ModelBounds(clipHandle_t model,vec3_t mins,vec3_t maxs);
#include "../qcommon/ova_0974_mvp_muzzle_alignment.h"
void UI_OVAMvpPrimeWeapons(void) {
    playerInfo_t spare;int weapon;memset(&spare,0,sizeof(spare));
    for(weapon=WP_GAUNTLET;weapon<=WP_PLASMAGUN;weapon++){UI_PlayerInfo_SetWeapon(&spare,weapon);OVA_MvpMuzzleAdvance(spare.weaponModel,weapon);}
    ovaMvpFlashShader=trap_R_RegisterShaderNoMip("openvamparena/muzzleflash");
    ovaMvpOwnerFlashShader=trap_R_RegisterShaderNoMip("openvamparena/muzzleflashOwner");
}
void UI_OVAMvpEndPreview(void){jumpHeight=0;}
void UI_OVAMvpFire(playerInfo_t *pi){
    UI_ForceTorsoAnim(pi,pi->currentWeapon==WP_GAUNTLET?TORSO_ATTACK2:TORSO_ATTACK);
    pi->muzzleFlashTime=uis.realtime+50;
}
void UI_OVAMvpExactWeapon(playerInfo_t *pi,int weapon){
    if(weapon<WP_NONE || weapon>=WP_NUM_WEAPONS)return;
    pi->pendingWeapon=-1;pi->weaponTimer=0;pi->weapon=pi->lastWeapon=weapon;
    if(pi->currentWeapon!=weapon)UI_PlayerInfo_SetWeapon(pi,weapon);
}

static qboolean ovaIntegratedTauntUi;
void UI_InitIntegratedTaunts(void) {
    ovaIntegratedTauntUi=trap_Cvar_VariableValue("ova_integratedTauntUiApi")==1;
}
void UI_StartTauntPreview(playerInfo_t *pi, int choice) {
    pi->ovaTauntAnim = choice > 0 && choice <= OVA_TAUNT_COUNT && (pi->ovaTauntTorsoModel || pi->ovaIntegratedTauntModel) ?
        TORSO_OVA_OFFENSIVE + choice - 1 : TORSO_GESTURE;
    pi->ovaTauntStart = uis.realtime;
}

int UI_TauntPreviewAnim(const playerInfo_t *pi) {
    const int anim = pi->ovaTauntAnim;
    const int elapsed = uis.realtime - pi->ovaTauntStart;
    const int duration = anim == TORSO_OVA_OFFENSIVE && pi->ovaTauntTorsoModel ?
        pi->animations[anim].numFrames * pi->animations[anim].frameLerp :
        (anim == TORSO_OVA_DANCE ? OVA_TAUNT_DANCE_DURATION : OVA_TAUNT_COOLDOWN);
    return (anim == TORSO_GESTURE || OVA_TAUNT_IS_ANIM(anim)) && elapsed >= 0 &&
        elapsed < duration ? anim : 0;
}

void UI_ApplyTauntPreview(const playerInfo_t *pi, refEntity_t *torso, int anim, int elapsed, int weapon) {
    int offset = 0;
    if (OVA_TAUNT_IS_ANIM(anim)) {
        if (!pi->ovaTauntTorsoModel) anim = pi->ovaIntegratedTauntModel ?
            (weapon==WP_GAUNTLET?TORSO_STAND2:TORSO_STAND) : TORSO_GESTURE;
        else {
            torso->hModel = pi->ovaTauntTorsoModel;
            if (weapon == WP_GAUNTLET) offset = pi->ovaTauntGauntletOffset;
        }
    }
    if (pi->animations[anim].numFrames > 0 && pi->animations[anim].frameLerp > 0)
        BG_SampleTaunt(&pi->animations[anim], elapsed, anim == TORSO_OVA_DANCE, offset,
            &torso->oldframe, &torso->frame, &torso->backlerp);
}

static playerInfo_t *introActor;
/* Project the closed silhouette behind the assembled preview. The source
 * mesh is never expanded along split normals, even at skin and weapon seams.
 * Only the isolated menu view uses these offsets. */
static void OVA_PreviewContour(playerInfo_t *pi, const refEntity_t *part, int weapon, const refdef_t *rd) {
    static qhandle_t flat;
    static const float widths[]={0,1.0f,1.75f,2.5f};
    static const float offsets[][2]={
        {1,0},{.7071f,.7071f},{0,1},{-.7071f,.7071f},
        {-1,0},{-.7071f,-.7071f},{0,-1},{.7071f,-.7071f}
    };
    refEntity_t shell;
    int pass,i,j,level=pi->ovaOutline[weapon][0];
    float depth,unit;
    if (!level || !part->hModel || rd->height<=0)return;
    if(!flat)flat=trap_R_RegisterShaderNoMip("ova/player/previewOutline");
    if(!flat)return;
    depth=part->origin[0]-rd->vieworg[0];
    if(depth<=0)return;
    unit=depth*2*tan(DEG2RAD(rd->fov_y*.5f))/rd->height;
    shell=*part;
    shell.customSkin=0;
    shell.customShader=flat;
    shell.nonNormalizedAxes=qtrue;
    shell.renderfx=(shell.renderfx & ~RF_SHADOW_PLANE)|RF_NOSHADOW;
    shell.shaderRGBA[3]=255;
    for(pass=pi->ovaOutline[weapon][1];pass>=0;--pass) {
        float scale=1.0f+(weapon?0.032f:.31f)+pass*(weapon?.025f:.25f);
        float radius=(widths[level]+pass)*unit*scale;
        if(pass)memset(shell.shaderRGBA,0,3);
        else memcpy(shell.shaderRGBA,pi->ovaOutlineRGB[weapon],3);
        for(j=0;j<3;j++)VectorScale(part->axis[j],scale,shell.axis[j]);
        for(i=0;i<8;i++) {
            VectorSubtract(part->origin,rd->vieworg,shell.origin);
            VectorMA(rd->vieworg,scale,shell.origin,shell.origin);
            shell.origin[1]+=radius*offsets[i][0];
            shell.origin[2]+=radius*offsets[i][1];
            VectorCopy(shell.origin,shell.oldorigin);
            trap_R_AddRefEntityToScene(&shell);
        }
    }
}

static float introOffset;
void UI_DrawIntroPlayer(playerInfo_t *pi,float offset,int ms) {
    introActor=pi;
    introOffset=offset;
    UI_DrawPlayer(212,128,216,224,pi,ms);
    introActor=NULL;
}

void UI_DrawPlayer( float x, float y, float w, float h, playerInfo_t *pi, int time ) {
	refdef_t		refdef;
	refEntity_t		legs;
	refEntity_t		torso;
	refEntity_t		head;
	refEntity_t		gun;
	refEntity_t		barrel;
	refEntity_t		flash;
	vec3_t			origin;
    static ovaMvpFraming_t mvpFrame;
    vec3_t previewMin={1e30f,1e30f,1e30f},previewMax={-1e30f,-1e30f,-1e30f};
	int				renderfx;
	vec3_t			mins = {-16, -16, -24};
	vec3_t			maxs = {16, 16, 32};
	float			len;
	float			xx;
    int renderTaunt=0,tauntPhase=0;

	if ( !pi->legsModel || !pi->torsoModel || !pi->headModel || !pi->animations[0].numFrames ) {
		return;
	}

	dp_realtime = time;

	if ( pi->pendingWeapon != -1 && dp_realtime > pi->weaponTimer ) {
		pi->weapon = pi->pendingWeapon;
		pi->lastWeapon = pi->pendingWeapon;
		pi->pendingWeapon = -1;
		pi->weaponTimer = 0;
		if( pi->currentWeapon != pi->weapon ) {
			trap_S_StartLocalSound( weaponChangeSound, CHAN_LOCAL );
		}
	}

    if(pi!=introActor && !UI_OVAMvpRecordPreview(pi))OVA_PreviewDrag(pi,x,y,w,h);
	UI_AdjustFrom640( &x, &y, &w, &h );

	if(!UI_OVAMvpRecordPreview(pi))y -= jumpHeight;

	memset( &refdef, 0, sizeof( refdef ) );
	memset( &legs, 0, sizeof(legs) );
	memset( &torso, 0, sizeof(torso) );
	memset( &head, 0, sizeof(head) );

	refdef.rdflags = RDF_NOWORLDMODEL;

	AxisClear( refdef.viewaxis );

	refdef.x = x;
	refdef.y = y;
	refdef.width = w;
	refdef.height = h;

	refdef.fov_x = UI_OVAMvpRecordPreview(pi)?40.0f:30.0f; /* Native MVP card projection */
	xx = refdef.width / tan( refdef.fov_x / 360 * M_PI );
	refdef.fov_y = atan2( refdef.height, xx );
	refdef.fov_y *= ( 360 / M_PI );

	// calculate distance so the player nearly fills the box
	len = 0.7 * ( maxs[2] - mins[2] );		
	origin[0] = len / tan( DEG2RAD(refdef.fov_x) * 0.5 );
	origin[1] = 0.5 * ( mins[1] + maxs[1] );
	origin[2] = -0.5 * ( mins[2] + maxs[2] );

    if(UI_OVAMvpRecordPreview(pi))VectorClear(origin);
	refdef.time = dp_realtime;

	trap_R_ClearScene();

	// get the rotation information
	UI_PlayerAngles( pi, legs.axis, torso.axis, head.axis );
    {
        vec3_t rotation[3],rotated[3],yaw={0,0,0};yaw[YAW]=pi->ovaPreviewYaw;
        AnglesToAxis(yaw,rotation);MatrixMultiply(legs.axis,rotation,rotated);AxisCopy(rotated,legs.axis);
    }
	
	// get the animation state (after rotation, to allow feet shuffle)
	UI_PlayerAnimation( pi, &legs.oldframe, &legs.frame, &legs.backlerp,
		 &torso.oldframe, &torso.frame, &torso.backlerp );
    torso.hModel = pi->torsoModel;
    {
    qboolean lowerAllowed=qtrue;
    const qboolean playing=UI_OVAMvpPlayback(pi,&legs,&torso,&head,&jumpHeight,&lowerAllowed,&renderTaunt,&tauntPhase);
    if (!playing) {
        int taunt = UI_TauntPreviewAnim(pi);
        if (taunt) {
            tauntPhase=uis.realtime-pi->ovaTauntStart;renderTaunt=taunt;
            UI_ApplyTauntPreview(pi,&torso,taunt,tauntPhase,pi->currentWeapon);
        }
    }
    /* Integrated-body previews use the source idle anchor, not the breathing
     * gait cycling through a fresh async decode block every100ms. Walking,
     * jumping, Standard and dedicated Dance companions keep their own frames.
     * Capture this actual cosmetic pose so saved MVP playback agrees. */
    if (pi->ovaIntegratedTauntModel && OVA_TAUNT_IS_ANIM(renderTaunt) &&
        (renderTaunt!=TORSO_OVA_DANCE || !pi->ovaTauntLowerModel) &&
        (pi->legsAnim&~ANIM_TOGGLEBIT)==LEGS_IDLE && jumpHeight==0 &&
        OVA_TauntIdleFrames(&pi->animations[LEGS_IDLE],&legs)) {
        legs.oldframe=legs.frame=pi->animations[LEGS_IDLE].firstFrame;legs.backlerp=0;
    }
    UI_OVAMvpCapture(pi,legs.frame,torso.frame,legs.axis,torso.axis,head.axis,jumpHeight);
    if(UI_OVAMvpRecordPreview(pi))origin[2]+=jumpHeight;

	renderfx = RF_LIGHTING_ORIGIN | RF_NOSHADOW;

	//
	// add the legs
	//
	legs.hModel = pi->legsModel;
    if (!playing) lowerAllowed=OVA_TauntLowerAllowed(UI_TauntPreviewAnim(pi)==TORSO_OVA_DANCE,
        pi->ovaTauntStart>1?pi->ovaTauntStart:2,(pi->legsAnim&~ANIM_TOGGLEBIT)==LEGS_IDLE &&
        OVA_TauntIdleFrames(&pi->animations[LEGS_IDLE], &legs) && jumpHeight==0,
        &pi->ovaLowerTauntStart,&pi->ovaLowerTauntInterrupted);
    if (lowerAllowed && OVA_TauntIdleFrames(&pi->animations[LEGS_IDLE], &legs) && jumpHeight == 0)
        OVA_ApplyLowerTaunt(&legs, &torso, pi->ovaTauntTorsoModel, pi->ovaTauntLowerModel,
                &pi->animations[TORSO_OVA_DANCE], pi->ovaTauntGauntletOffset);
    }
    OVA_RestoreIntegratedDanceAttachments(&torso,&legs,pi->ovaIntegratedTauntModel,
        renderTaunt,pi->legsModel,pi->torsoModel,pi->ovaTauntTorsoModel,pi->ovaTauntLowerModel,
        &pi->animations[pi->currentWeapon==WP_GAUNTLET?TORSO_STAND2:TORSO_STAND]);
	legs.customSkin = pi->legsSkin;

	VectorCopy( origin, legs.origin );

	VectorCopy( origin, legs.lightingOrigin );
	legs.renderfx = renderfx;
	memset(legs.shaderRGBA,255,sizeof(legs.shaderRGBA)); /* OVA preview entity tint */
	if(pi->ovaPreviewRGBA[3]) memcpy(legs.shaderRGBA,pi->ovaPreviewRGBA,sizeof(legs.shaderRGBA));
    if(pi->ovaPreviewPartRGBA[2][3])memcpy(legs.shaderRGBA,pi->ovaPreviewPartRGBA[2],sizeof(legs.shaderRGBA));
	VectorCopy (legs.origin, legs.oldorigin);

    /* Submit legs after the complete pose is framed. */

	if (!legs.hModel) {
		return;
	}

	//
	// add the torso
	//
	if (!torso.hModel) {
		return;
	}

	torso.customSkin = pi->torsoSkin;

	VectorCopy( origin, torso.lightingOrigin );

	/* Full-body Dance frames belong to the active companion lower model. */
    if (!OVA_ApplyIntegratedTaunt(&legs,&torso,renderTaunt,tauntPhase,
        renderTaunt==TORSO_OVA_DANCE?OVA_TAUNT_DANCE_DURATION:OVA_TAUNT_COOLDOWN,
        pi->legsModel,pi->ovaTauntLowerModel,ovaIntegratedTauntUi && pi->ovaIntegratedTauntModel?trap_OVA_IntegratedTauntTag:0))
        UI_PositionRotatedEntityOnTag(&torso,&legs,legs.hModel,"tag_torso");

	torso.renderfx = renderfx;
	memset(torso.shaderRGBA,255,sizeof(torso.shaderRGBA)); /* OVA preview entity tint */
	if(pi->ovaPreviewRGBA[3]) memcpy(torso.shaderRGBA,pi->ovaPreviewRGBA,sizeof(torso.shaderRGBA));
    if(pi->ovaPreviewPartRGBA[1][3])memcpy(torso.shaderRGBA,pi->ovaPreviewPartRGBA[1],sizeof(torso.shaderRGBA));

    /* Submit torso after the complete pose is framed. */

	//
	// add the head
	//
	head.hModel = pi->headModel;
	if (!head.hModel) {
		return;
	}
	head.customSkin = pi->headSkin;

	VectorCopy( origin, head.lightingOrigin );

	UI_PositionRotatedEntityOnTag( &head, &torso, torso.hModel, "tag_head");

	head.renderfx = renderfx;
	memset(head.shaderRGBA,255,sizeof(head.shaderRGBA)); /* OVA preview entity tint */
	if(pi->ovaPreviewRGBA[3]) memcpy(head.shaderRGBA,pi->ovaPreviewRGBA,sizeof(head.shaderRGBA));
    if(pi->ovaPreviewPartRGBA[0][3])memcpy(head.shaderRGBA,pi->ovaPreviewPartRGBA[0],sizeof(head.shaderRGBA));

    /* Fixed selection envelope replaces pose-driven camera fitting: head. */
    if(UI_OVAMvpRecordPreview(pi)) {
        OVA_MvpFrameParts(&mvpFrame,&legs,&torso,&head,&refdef,UI_OVAMvpRecordToken(),1,jumpHeight,
            pi->ovaTauntLowerModel?pi->ovaTauntLowerModel:pi->legsModel,
            pi->ovaTauntTorsoModel?pi->ovaTauntTorsoModel:pi->torsoModel);
        VectorCopy(legs.origin,origin);VectorCopy(origin,legs.lightingOrigin);VectorCopy(origin,torso.lightingOrigin);VectorCopy(origin,head.lightingOrigin);
        VectorCopy(legs.origin,legs.oldorigin);VectorCopy(torso.origin,torso.oldorigin);VectorCopy(head.origin,head.oldorigin);
    }
    {
        int i;
        refEntity_t *parts[3];
        parts[0]=&legs; parts[1]=&torso; parts[2]=&head;
        for(i=0;i<3;i++) {
            if(pi->ovaPreviewMaterial)parts[i]->customShader=pi->ovaPreviewMaterial;
            trap_R_AddRefEntityToScene(parts[i]);
        }
    }

	//
	// add the gun
	//
	if ( pi->weaponModel ) {
		memset( &gun, 0, sizeof(gun) );
		gun.hModel = pi->weaponModel;
		VectorCopy( origin, gun.lightingOrigin );
		UI_PositionEntityOnTag( &gun, &torso, torso.hModel, "tag_weapon");
		gun.renderfx = renderfx;
        if(pi->currentWeapon==WP_RAILGUN && pi->ovaPreviewWeaponRGBA[3])memcpy(gun.shaderRGBA,pi->ovaPreviewWeaponRGBA,4);
	    /* Fixed selection envelope replaces pose-driven camera fitting: gun. */
	trap_R_AddRefEntityToScene( &gun );
	}

	//
	// add the spinning barrel
	//
	if ( pi->weaponModel && pi->barrelModel ) {
		vec3_t	angles;
		vec3_t	spin[3], tagAxis[3];

		memset( &barrel, 0, sizeof(barrel) );
		VectorCopy( origin, barrel.lightingOrigin );
		barrel.renderfx = renderfx;

		barrel.hModel = pi->barrelModel;
		angles[YAW] = 0;
		angles[PITCH] = 0;
		angles[ROLL] = UI_OVAMvpRecordPreview(pi)?UI_OVAMvpBarrelAngle(pi):UI_MachinegunSpinAngle(pi);
		AnglesToAxis( angles, spin );
		UI_PositionEntityOnTag( &barrel, &gun, pi->weaponModel, "tag_barrel" );
		AxisCopy( barrel.axis, tagAxis );
		MatrixMultiply( spin, tagAxis, barrel.axis );

	    /* Fixed selection envelope replaces pose-driven camera fitting: barrel. */
	trap_R_AddRefEntityToScene( &barrel );
	}

	//
	// add muzzle flash
	//
	if ( pi->weaponModel && dp_realtime <= pi->muzzleFlashTime &&
		 ( !UI_OVAMvpRecordPreview(pi) || pi->currentWeapon != WP_GAUNTLET ) ) {
        memset(&flash,0,sizeof(flash));memset(flash.shaderRGBA,255,4);VectorCopy(origin,flash.lightingOrigin);
        UI_PositionEntityOnTag(&flash,&gun,pi->weaponModel,"tag_flash");
        if(UI_OVAMvpRecordPreview(pi)) {
            OVA_MvpAlignMuzzle(&flash,&gun,pi->currentWeapon);
            flash.reType=RT_SPRITE;flash.renderfx=renderfx;flash.radius=8;
            flash.customShader=ovaMvpFlashShader;
            flash.shaderRGBA[0]=255;flash.shaderRGBA[1]=190;flash.shaderRGBA[2]=105;flash.shaderRGBA[3]=160;
            if(pi->currentWeapon==WP_LIGHTNING || pi->currentWeapon==WP_PLASMAGUN) {
                flash.customShader=ovaMvpOwnerFlashShader;memcpy(flash.shaderRGBA,pi->ovaPreviewPartRGBA[1][3]?pi->ovaPreviewPartRGBA[1]:pi->ovaPreviewRGBA,4);flash.shaderRGBA[3]=160;
                if(pi->currentWeapon==WP_LIGHTNING)flash.radius*=.5f;
            }
            if(flash.customShader)trap_R_AddRefEntityToScene(&flash);
        } else if(pi->flashModel) {
            flash.hModel=pi->flashModel;flash.renderfx=renderfx;trap_R_AddRefEntityToScene(&flash);
        }

		// make a dlight for the flash
		if ( pi->flashDlightColor[0] || pi->flashDlightColor[1] || pi->flashDlightColor[2] ) {
			trap_R_AddLightToScene( flash.origin, 200 + (rand()&31), pi->flashDlightColor[0],
				pi->flashDlightColor[1], pi->flashDlightColor[2] );
		}
	}

	//
	// add the chat icon
	//
	if ( pi->chat ) {
		UI_PlayerFloatSprite( pi, origin, trap_R_RegisterShaderNoMip( "sprites/balloon3" ) );
	}

	//
	// add an accent light
	//
    if (pi==introActor) {
        /* Keep the key neutral as the runner turns. The old front-facing
         * red fill also tinted the skin and the entire gun. */
        VectorCopy(legs.origin, origin);
        origin[0]-=80; origin[1]+=48; origin[2]+=64;
        trap_R_AddLightToScene(origin, 322, 1.0f, .95f, .88f);
        origin[0]+=128; origin[1]-=106; origin[2]-=20;
        trap_R_AddLightToScene(origin, 244, .55f, .74f, 1.0f);
    } else {
        origin[0] -= 100;	// + = behind, - = in front
        origin[1] += 100;	// + = left, - = right
        origin[2] += 100;	// + = above, - = below
        trap_R_AddLightToScene( origin, 500, 1.0, 1.0, 1.0 );

        origin[0] -= 100;
        origin[1] -= 100;
        origin[2] -= 100;
        trap_R_AddLightToScene( origin, 500, 1.0, 0.0, 0.0 );
    }

    if(pi->ovaPreviewFramed && !UI_OVAMvpRecordPreview(pi)) {
        VectorAdd(legs.origin,pi->ovaPreviewMin,previewMin);
        VectorAdd(legs.origin,pi->ovaPreviewMax,previewMax);
        if(UI_OVAMvpRecordPreview(pi)){previewMin[2]-=jumpHeight;previewMax[2]-=jumpHeight;}
        OVA_PreviewFrame(&refdef,previewMin,previewMax);
        OVA_PreviewContour(pi,&legs,0,&refdef);
        OVA_PreviewContour(pi,&torso,0,&refdef);
        OVA_PreviewContour(pi,&head,0,&refdef);
        if(pi->weaponModel) {
            OVA_PreviewContour(pi,&gun,1,&refdef);
            if(pi->barrelModel)OVA_PreviewContour(pi,&barrel,1,&refdef);
        }
    }
    if (pi==introActor) {
        float screenH=uis.glconfig.vidHeight;
        float pixelX=uis.glconfig.vidWidth*.5f+introOffset*uis.xscale;
        float h;
        if(screenH>uis.glconfig.vidWidth*.5625f)screenH=uis.glconfig.vidWidth*.5625f;
        screenH*=OVA_INTRO_SCALE;
        h=.084f*screenH;
        if(h<1)return;
        refdef.width=(int)(4*h+.5f);
        refdef.height=uis.glconfig.vidHeight;
        refdef.x=(int)Com_Clamp(0,uis.glconfig.vidWidth-refdef.width,pixelX-.5f*refdef.width);
        refdef.y=0;
        refdef.fov_y=atan2(32*refdef.height,1250*h)*360/M_PI;
        refdef.fov_x=atan2(32*refdef.width,1250*h)*360/M_PI;
        refdef.vieworg[0]=legs.origin[0]-1250;
        refdef.vieworg[1]=legs.origin[1]+(pixelX-refdef.x-.5f*refdef.width)*64/h;
        refdef.vieworg[2]=legs.origin[2]-24+.1255f*screenH*64/h;
    }
    trap_R_RenderScene( &refdef );
}


/*
==========================
UI_RegisterClientSkin
==========================
*/
static qboolean UI_RegisterClientSkin( playerInfo_t *pi, const char *modelName, const char *skinName ) {
	char		filename[MAX_QPATH];

    memset(pi->ovaOutline,0,sizeof(pi->ovaOutline));
    pi->ovaPreviewMaterial=pi->ovaPreviewStyle>1 ? trap_R_RegisterShaderNoMip(
        pi->ovaPreviewStyle==4 ? "ova/player/darkToneV2" :
        pi->ovaPreviewStyle==5 ? "ova/player/brightToneV2" : "ova/player/fullbrightV2") : 0;
/* Register only on model/style changes, never while drawing a frame. */
    if (!Q_stricmp(skinName, "bright") && !OVA_ExplicitQLCharacter(modelName)) {
        char provider[16],path[MAX_QPATH];qhandle_t lower,upper,head;
        const char *style;
        int mode=(int)Com_Clamp(1,5,pi->ovaPreviewStyle);
        style=mode==1?"bright":mode==4?"two":mode==5?"two_bright":"full";
        Q_strncpyz(provider, OVA_ExplicitQLCharacter(modelName) ? "ql" : "oa", sizeof(provider));
        Com_sprintf(path,sizeof(path),"ova/styles/%s/%s/lower_%s.skin",provider,OVA_CharacterStem(modelName),style);lower=trap_R_RegisterSkin(path);
        Com_sprintf(path,sizeof(path),"ova/styles/%s/%s/upper_%s.skin",provider,OVA_CharacterStem(modelName),style);upper=trap_R_RegisterSkin(path);
        Com_sprintf(path,sizeof(path),"ova/styles/%s/%s/head_%s.skin",provider,OVA_CharacterStem(modelName),style);head=trap_R_RegisterSkin(path);
        if(lower && upper && head){pi->legsSkin=lower;pi->torsoSkin=upper;pi->headSkin=head;return qtrue;}
    }


	Com_sprintf( filename, sizeof( filename ), "%s%s/lower_%s.skin", OVA_CharacterRoot(modelName), OVA_CharacterStem(modelName), skinName );
	pi->legsSkin = trap_R_RegisterSkin( filename );

	Com_sprintf( filename, sizeof( filename ), "%s%s/upper_%s.skin", OVA_CharacterRoot(modelName), OVA_CharacterStem(modelName), skinName );
	pi->torsoSkin = trap_R_RegisterSkin( filename );

	Com_sprintf( filename, sizeof( filename ), "%s%s/head_%s.skin", OVA_CharacterRoot(modelName), OVA_CharacterStem(modelName), skinName );
	pi->headSkin = trap_R_RegisterSkin( filename );

	if ( !pi->legsSkin || !pi->torsoSkin || !pi->headSkin ) {
		return qfalse;
	}

	return qtrue;
}


/*
======================
UI_ParseAnimationFile
======================
*/
qboolean UI_ParseAnimationFile( const char *filename, animation_t *animations, char *footsteps, int footstepSize ) {
	char		*text_p, *prev;
	int			len;
	int			i;
	char		*token;
	float		fps;
	int			skip;
	char		text[20000];
	fileHandle_t	f;

	memset( animations, 0, sizeof( animation_t ) * MAX_ANIMATIONS );

	// load the file
	len = trap_FS_FOpenFile( filename, &f, FS_READ );
	if ( len <= 0 ) {
		return qfalse;
	}
	if ( len >= ( sizeof( text ) - 1 ) ) {
		Com_Printf( "File %s too long\n", filename );
		trap_FS_FCloseFile( f );
		return qfalse;
	}
	trap_FS_Read( text, len, f );
	text[len] = 0;
	trap_FS_FCloseFile( f );

	// parse the text
	text_p = text;
	skip = 0;	// quite the compiler warning

	// read optional parameters
	while ( 1 ) {
		prev = text_p;	// so we can unget
		token = COM_Parse( &text_p );
		if ( !*token ) {
			break;
		}
		if ( !Q_stricmp( token, "footsteps" ) ) {
			token = COM_Parse( &text_p );
			if ( !*token ) {
				break;
			}
            if(!Q_stricmp(token,"boot") || !Q_stricmp(token,"flesh") || !Q_stricmp(token,"mech") || !Q_stricmp(token,"energy"))Q_strncpyz(footsteps,token,footstepSize);
			continue;
		} else if ( !Q_stricmp( token, "headoffset" ) ) {
			for ( i = 0 ; i < 3 ; i++ ) {
				token = COM_Parse( &text_p );
				if ( !*token ) {
					break;
				}
			}
			continue;
		} else if ( !Q_stricmp( token, "sex" ) ) {
			token = COM_Parse( &text_p );
			if ( !*token ) {
				break;
			}
			continue;
		}

		if(!Q_stricmp(token,"fixedlegs") || !Q_stricmp(token,"fixedtorso"))continue;
		// if it is a number, start parsing animations
		if ( token[0] >= '0' && token[0] <= '9' ) {
			text_p = prev;	// unget the token
			break;
		}

		Com_Printf( "unknown token '%s' is %s\n", token, filename );
	}

	// read information for each frame
	for ( i = 0 ; i < MAX_ANIMATIONS ; i++ ) {

		token = COM_Parse( &text_p );
		if ( !*token ) {
            /* Match native CGAME's missing optional team-gesture layout. */
            if(i>=TORSO_GETFLAG && i<=TORSO_NEGATIVE){animations[i]=animations[TORSO_GESTURE];continue;}
			break;
		}
		animations[i].firstFrame = atoi( token );
		// leg only frames are adjusted to not count the upper body only frames
		if ( i == LEGS_WALKCR ) {
			skip = animations[LEGS_WALKCR].firstFrame - animations[TORSO_GESTURE].firstFrame;
		}
		if ( i >= LEGS_WALKCR && i < TORSO_GETFLAG ) {
			animations[i].firstFrame -= skip;
		}

		token = COM_Parse( &text_p );
		if ( !*token ) {
			break;
		}
		animations[i].numFrames = atoi( token );
        if(animations[i].numFrames<0){animations[i].numFrames=-animations[i].numFrames;animations[i].reversed=qtrue;}

		token = COM_Parse( &text_p );
		if ( !*token ) {
			break;
		}
		animations[i].loopFrames = atoi( token );

		token = COM_Parse( &text_p );
		if ( !*token ) {
			break;
		}
		fps = atof( token );
		if ( fps == 0 ) {
			fps = 1;
		}
		animations[i].frameLerp = 1000 / fps;
		animations[i].initialLerp = 1000 / fps;
	}

	if ( i != MAX_ANIMATIONS ) {
		Com_Printf( "Error parsing animation file: %s\n", filename );
		return qfalse;
	}

	return qtrue;
}


/*
==========================
UI_RegisterClientModelname
==========================
*/
qboolean UI_RegisterClientModelname( playerInfo_t *pi, const char *modelSkinName ) {
	char		modelName[MAX_QPATH];
	char		skinName[MAX_QPATH];
	char		filename[MAX_QPATH];
	char		*slash;

	pi->torsoModel = 0;
	pi->headModel = 0;

	if ( !modelSkinName[0] ) {
		return qfalse;
	}

	Q_strncpyz( modelName, modelSkinName, sizeof( modelName ) );

	slash = strchr( modelName, '/' );
	if ( !slash ) {
		// modelName did not include a skin name
		Q_strncpyz( skinName, "default", sizeof( skinName ) );
	} else {
		Q_strncpyz( skinName, slash + 1, sizeof( skinName ) );
		// truncate modelName
		*slash = 0;
	}

	    /* Preview the local content profile without overwriting the saved model
     * preference or changing the selected color/style. */
    UI_OVAResolveCharacterProfile(modelName,skinName);
// load cmodels before models so filecache works

	Com_sprintf( filename, sizeof( filename ), "%s%s/lower.md3", OVA_CharacterRoot(modelName), OVA_CharacterStem(modelName) );
	pi->legsModel = trap_R_RegisterModel( filename );
    OVA_PreviewCacheBounds(pi->legsModel,filename);
	if ( !pi->legsModel ) {
		Com_Printf( "Failed to load model file %s\n", filename );
		return qfalse;
	}

	Com_sprintf( filename, sizeof( filename ), "%s%s/upper.md3", OVA_CharacterRoot(modelName), OVA_CharacterStem(modelName) );
	pi->torsoModel = trap_R_RegisterModel( filename );
    OVA_PreviewCacheBounds(pi->torsoModel,filename);
	if ( !pi->torsoModel ) {
		Com_Printf( "Failed to load model file %s\n", filename );
		return qfalse;
	}

	Com_sprintf( filename, sizeof( filename ), "%s%s/head.md3", OVA_CharacterRoot(modelName), OVA_CharacterStem(modelName) );
	pi->headModel = trap_R_RegisterModel( filename );
    OVA_PreviewCacheBounds(pi->headModel,filename);
	if ( !pi->headModel ) {
		Com_Printf( "Failed to load model file %s\n", filename );
		return qfalse;
	}

	// if any skins failed to load, fall back to default
	if ( !UI_RegisterClientSkin( pi, modelName, skinName ) ) {
		if ( !UI_RegisterClientSkin( pi, modelName, "default" ) ) {
			Com_Printf( "Failed to load skin file: %s : %s\n", modelName, skinName );
			return qfalse;
		}
	}

	Com_sprintf(filename, sizeof(filename), "%s%s/upper.md3", OVA_CharacterRoot(modelName), OVA_CharacterStem(modelName));
	pi->ovaTauntTorsoModel = OVA_RegisterTauntModel(filename, pi->torsoModel,
	    pi->animations, &pi->ovaTauntGauntletOffset, &pi->ovaTauntLowerModel);
	// load the stock animations
	Com_sprintf( filename, sizeof( filename ), "%s%s/animation.cfg", OVA_CharacterRoot(modelName), OVA_CharacterStem(modelName) );
	if ( !UI_ParseAnimationFile( filename, pi->animations, pi->ovaPreviewFootstep, sizeof(pi->ovaPreviewFootstep) ) ) {
		Com_Printf( "Failed to load animation file %s\n", filename );
		return qfalse;
	}
    pi->ovaIntegratedTauntModel=qfalse;
    if (ovaIntegratedTauntUi) {
        pi->ovaIntegratedTauntModel=trap_OVA_IntegratedTauntTag(NULL,pi->legsModel,0,0,1.0f,0,0);
        if (pi->ovaIntegratedTauntModel) {
            orientation_t tag;const int idle=pi->animations[LEGS_IDLE].firstFrame;
            /* Bounded existing worker jobs at registration; never wait or
             * decode synchronously in a menu frame. */
            trap_OVA_IntegratedTauntTag(&tag,pi->legsModel,idle,idle,1.0f,0,0);
            trap_OVA_IntegratedTauntTag(&tag,pi->legsModel,idle,idle,1.0f,2,0);
        }
    }

	return qtrue;
}


/*
===============
UI_PlayerInfo_SetModel
===============
*/
void UI_PlayerInfo_SetModel( playerInfo_t *pi, const char *model ) {
    UI_PlayerInfo_SetModelForStyle(pi,model,(int)trap_Cvar_VariableValue("cg_playerVisualMode"),qtrue);
}

void UI_PlayerInfo_SetModelForStyle(playerInfo_t *pi,const char *model,int style,qboolean fitAllPoses) {
	memset( pi, 0, sizeof(*pi) );
    pi->ovaPreviewStyle=(int)Com_Clamp(1,5,style);
	UI_RegisterClientModelname( pi, model );
	pi->weapon = WP_MACHINEGUN;
	pi->currentWeapon = pi->weapon;
	pi->lastWeapon = pi->weapon;
	pi->pendingWeapon = -1;
	pi->weaponTimer = 0;
	pi->chat = qfalse;
	pi->newModel = qtrue;
	if (fitAllPoses) {
        UI_PlayerInfo_SetWeapon(pi, pi->weapon);
        OVA_PreviewStableEnvelope(pi);
    }
}


/*
===============
UI_PlayerInfo_SetInfo
===============
*/
void UI_PlayerInfo_SetInfo( playerInfo_t *pi, int legsAnim, int torsoAnim, vec3_t viewAngles, vec3_t moveAngles, weapon_t weaponNumber, qboolean chat ) {
	int			currentAnim;
	weapon_t	weaponNum;

	pi->chat = chat;

	// view angles
	VectorCopy( viewAngles, pi->viewAngles );

	// move angles
	VectorCopy( moveAngles, pi->moveAngles );

	if ( pi->newModel ) {
		pi->newModel = qfalse;

		jumpHeight = 0;
		pi->pendingLegsAnim = 0;
		UI_ForceLegsAnim( pi, legsAnim );
		pi->legs.yawAngle = viewAngles[YAW];
		pi->legs.yawing = qfalse;

		pi->pendingTorsoAnim = 0;
		UI_ForceTorsoAnim( pi, torsoAnim );
		pi->torso.yawAngle = viewAngles[YAW];
		pi->torso.yawing = qfalse;

		if ( weaponNumber != -1 ) {
			pi->weapon = weaponNumber;
			pi->currentWeapon = weaponNumber;
			pi->lastWeapon = weaponNumber;
			pi->pendingWeapon = -1;
			pi->weaponTimer = 0;
			UI_PlayerInfo_SetWeapon( pi, pi->weapon );
		}

		return;
	}

	// weapon
	if ( weaponNumber == -1 ) {
		pi->pendingWeapon = -1;
		pi->weaponTimer = 0;
	}
	else if ( weaponNumber != WP_NONE ) {
		pi->pendingWeapon = weaponNumber;
		pi->weaponTimer = dp_realtime + UI_TIMER_WEAPON_DELAY;
	}
	weaponNum = pi->lastWeapon;
	pi->weapon = weaponNum;

	if ( torsoAnim == BOTH_DEATH1 || legsAnim == BOTH_DEATH1 ) {
		torsoAnim = legsAnim = BOTH_DEATH1;
		pi->weapon = pi->currentWeapon = WP_NONE;
		UI_PlayerInfo_SetWeapon( pi, pi->weapon );

		jumpHeight = 0;
		pi->pendingLegsAnim = 0;
		UI_ForceLegsAnim( pi, legsAnim );

		pi->pendingTorsoAnim = 0;
		UI_ForceTorsoAnim( pi, torsoAnim );

		return;
	}

	// leg animation
	currentAnim = pi->legsAnim & ~ANIM_TOGGLEBIT;
	if ( legsAnim != LEGS_JUMP && ( currentAnim == LEGS_JUMP || currentAnim == LEGS_LAND ) ) {
		pi->pendingLegsAnim = legsAnim;
	}
	else if ( legsAnim != currentAnim ) {
		jumpHeight = 0;
		pi->pendingLegsAnim = 0;
		UI_ForceLegsAnim( pi, legsAnim );
	}

	// torso animation
	if ( torsoAnim == TORSO_STAND || torsoAnim == TORSO_STAND2 ) {
		if ( weaponNum == WP_NONE || weaponNum == WP_GAUNTLET ) {
			torsoAnim = TORSO_STAND2;
		}
		else {
			torsoAnim = TORSO_STAND;
		}
	}

	if ( torsoAnim == TORSO_ATTACK || torsoAnim == TORSO_ATTACK2 ) {
		if ( weaponNum == WP_NONE || weaponNum == WP_GAUNTLET ) {
			torsoAnim = TORSO_ATTACK2;
		}
		else {
			torsoAnim = TORSO_ATTACK;
		}
		if(!UI_OVAMvpRecordPreview(pi))pi->muzzleFlashTime = dp_realtime + UI_TIMER_MUZZLE_FLASH;
		//FIXME play firing sound here
	}

	currentAnim = pi->torsoAnim & ~ANIM_TOGGLEBIT;

	if ( weaponNum != pi->currentWeapon || currentAnim == TORSO_RAISE || currentAnim == TORSO_DROP ) {
		pi->pendingTorsoAnim = torsoAnim;
	}
	else if ( ( currentAnim == TORSO_GESTURE || currentAnim == TORSO_ATTACK ) && ( torsoAnim != currentAnim ) ) {
		pi->pendingTorsoAnim = torsoAnim;
	}
	else if ( torsoAnim != currentAnim ) {
		pi->pendingTorsoAnim = 0;
		UI_ForceTorsoAnim( pi, torsoAnim );
	}
}
