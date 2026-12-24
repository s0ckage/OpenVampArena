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
// cg_effects.c -- these functions generate localentities, usually as a result
// of event processing

#include "cg_local.h"

/* RUNTIME110: opt-in complete event/trace provenance. No gameplay state changes. */
static struct { const char *caller; int weapon, entity, owner, event, sequence;
    vec3_t start, end, velocity; } ovaImpact;
void OVA_ImpactContext(const char *caller, int weapon, int entity, int owner, int event,
    int sequence, const vec3_t start, const vec3_t end, const vec3_t velocity) {
    ovaImpact.caller=caller; ovaImpact.weapon=weapon; ovaImpact.entity=entity;
    ovaImpact.owner=owner; ovaImpact.event=event; ovaImpact.sequence=sequence;
    VectorCopy(start,ovaImpact.start); VectorCopy(end,ovaImpact.end);
    VectorCopy(velocity,ovaImpact.velocity);
}
void OVA_ImpactLog(const char *fx, const vec3_t origin, const vec3_t normal, int id) {
    char enabled[16];
    trap_Cvar_VariableStringBuffer("ova_debugImpact",enabled,sizeof(enabled));
    if (!atoi(enabled)) return;
    CG_Printf("OVA_IMPACT time=%i caller=%s weapon=%i entity=%i owner=%i event=%i sequence=%i fx=%s id=%i origin=%.2f,%.2f,%.2f normal=%.2f,%.2f,%.2f traceStart=%.2f,%.2f,%.2f traceEnd=%.2f,%.2f,%.2f trajectory=%.2f,%.2f,%.2f\n",
        cg.time,ovaImpact.caller ? ovaImpact.caller : "unknown",ovaImpact.weapon,
        ovaImpact.entity,ovaImpact.owner,ovaImpact.event,ovaImpact.sequence,fx,id,
        origin[0],origin[1],origin[2],normal[0],normal[1],normal[2],
        ovaImpact.start[0],ovaImpact.start[1],ovaImpact.start[2],
        ovaImpact.end[0],ovaImpact.end[1],ovaImpact.end[2],
        ovaImpact.velocity[0],ovaImpact.velocity[1],ovaImpact.velocity[2]);
}



/*
==================
CG_BubbleTrail

Bullets shot underwater
==================
*/
void CG_BubbleTrail( vec3_t start, vec3_t end, float spacing ) {
	vec3_t		move;
	vec3_t		vec;
	float		len;
	int			i;

	if ( cg_noProjectileTrail.integer || cg_noBubbleTrail.integer) {
		return;
	}

	VectorCopy (start, move);
	VectorSubtract (end, start, vec);
	len = VectorNormalize (vec);

	// advance a random amount first
	i = rand() % (int)spacing;
	VectorMA( move, i, vec, move );

	VectorScale (vec, spacing, vec);

	for ( ; i < len; i += spacing ) {
		localEntity_t	*le;
		refEntity_t		*re;

		le = CG_AllocLocalEntity();
		le->leFlags = LEF_PUFF_DONT_SCALE;
		le->leType = LE_MOVE_SCALE_FADE;
		le->startTime = cg.time;
		le->endTime = cg.time + 1000 + random() * 250;
		le->lifeRate = 1.0 / ( le->endTime - le->startTime );

		re = &le->refEntity;
		re->shaderTime = cg.time / 1000.0f;

		re->reType = RT_SPRITE;
		re->rotation = 0;
		re->radius = 3;
		re->customShader = cgs.media.waterBubbleShader;
		re->shaderRGBA[0] = 0xff;
		re->shaderRGBA[1] = 0xff;
		re->shaderRGBA[2] = 0xff;
		re->shaderRGBA[3] = 0xff;

		le->color[3] = 1.0;

		le->pos.trType = TR_LINEAR;
		le->pos.trTime = cg.time;
		VectorCopy( move, le->pos.trBase );
		le->pos.trDelta[0] = crandom()*5;
		le->pos.trDelta[1] = crandom()*5;
		le->pos.trDelta[2] = crandom()*5 + 6;

		VectorAdd (move, vec, move);
	}
}

/*
=====================
CG_SmokePuff

Adds a smoke puff or blood trail localEntity.
=====================
*/
localEntity_t *CG_SmokePuff( const vec3_t p, const vec3_t vel, 
				   float radius,
				   float r, float g, float b, float a,
				   float duration,
				   int startTime,
				   int fadeInTime,
				   int leFlags,
				   qhandle_t hShader ) {
	static int	seed = 0x92;
	localEntity_t	*le;
	refEntity_t		*re;
//	int fadeInTime = startTime + duration / 2;

	le = CG_AllocLocalEntity();
	le->leFlags = leFlags;
	le->radius = radius;

	re = &le->refEntity;
	re->rotation = Q_random( &seed ) * 360;
	re->radius = radius;
	re->shaderTime = startTime / 1000.0f;

	le->leType = LE_MOVE_SCALE_FADE;
	le->startTime = startTime;
	le->fadeInTime = fadeInTime;
	le->endTime = startTime + duration;
	if ( fadeInTime > startTime ) {
		le->lifeRate = 1.0 / ( le->endTime - le->fadeInTime );
	}
	else {
		le->lifeRate = 1.0 / ( le->endTime - le->startTime );
	}
	le->color[0] = r;
	le->color[1] = g; 
	le->color[2] = b;
	le->color[3] = a;

	le->pos.trType = TR_LINEAR_STOP;
	le->pos.trTime = startTime;
	VectorCopy( vel, le->pos.trDelta );
	VectorCopy( p, le->pos.trBase );

	VectorCopy( p, re->origin );
	re->customShader = hShader;

	// rage pro can't alpha fade, so use a different shader
	if ( cgs.glconfig.hardwareType == GLHW_RAGEPRO ) {
		re->customShader = cgs.media.smokePuffRageProShader;
		re->shaderRGBA[0] = 0xff;
		re->shaderRGBA[1] = 0xff;
		re->shaderRGBA[2] = 0xff;
		re->shaderRGBA[3] = 0xff;
	} else {
		re->shaderRGBA[0] = le->color[0] * 0xff;
		re->shaderRGBA[1] = le->color[1] * 0xff;
		re->shaderRGBA[2] = le->color[2] * 0xff;
		re->shaderRGBA[3] = 0xff;
	}

	re->reType = RT_SPRITE;
	re->radius = le->radius;

	return le;
}

// LEILEI same as above, but slows down.......
localEntity_t *CG_SlowPuff( const vec3_t p, const vec3_t vel, 
				   float radius,
				   float r, float g, float b, float a,
				   float duration,
				   int startTime,
				   int fadeInTime,
				   int leFlags,
				   qhandle_t hShader ) {
	static int	seed = 0x92;
	localEntity_t	*le;
	refEntity_t		*re;

	le = CG_AllocLocalEntity();
	le->leFlags = leFlags;
	le->radius = radius;

	re = &le->refEntity;
	re->rotation = Q_random( &seed ) * 360;
	re->radius = radius;
	re->shaderTime = startTime / 1000.0f;

	le->leType = LE_MOVE_SCALE_FADE;
	le->startTime = startTime;
	le->fadeInTime = fadeInTime;
	le->endTime = startTime + duration;
	if ( fadeInTime > startTime ) {
		le->lifeRate = 1.0 / ( le->endTime - le->fadeInTime );
	}
	else {
		le->lifeRate = 1.0 / ( le->endTime - le->startTime );
	}
	le->color[0] = r;
	le->color[1] = g; 
	le->color[2] = b;
	le->color[3] = a;


	le->pos.trType = TR_LINEAR;
	le->pos.trTime = startTime;
	VectorCopy( vel, le->pos.trDelta );
	VectorCopy( p, le->pos.trBase );

	VectorCopy( p, re->origin );
	re->customShader = hShader;

	// rage pro can't alpha fade, so use a different shader
	if ( cgs.glconfig.hardwareType == GLHW_RAGEPRO ) {
		re->customShader = cgs.media.smokePuffRageProShader;
		re->shaderRGBA[0] = 0xff;
		re->shaderRGBA[1] = 0xff;
		re->shaderRGBA[2] = 0xff;
		re->shaderRGBA[3] = 0xff;
	} else {
		re->shaderRGBA[0] = le->color[0] * 0xff;
		re->shaderRGBA[1] = le->color[1] * 0xff;
		re->shaderRGBA[2] = le->color[2] * 0xff;
		re->shaderRGBA[3] = 0xff;
	}

	re->reType = RT_SPRITE;
	re->radius = le->radius;

	return le;
}

/*
==================
CG_SpawnEffect

Player teleporting in or out
==================
*/
void CG_SpawnEffect( vec3_t org ) {
	localEntity_t	*le;
	refEntity_t		*re;

    if(!cgs.media.teleportEffectModel)return;
	le = CG_AllocLocalEntity();
	le->leFlags = 0;
	le->leType = LE_FADE_RGB;
	le->startTime = cg.time;
	le->endTime = cg.time + 500;
	le->lifeRate = 1.0 / ( le->endTime - le->startTime );

	le->color[0] = le->color[1] = le->color[2] = le->color[3] = 1.0;

	re = &le->refEntity;

	re->reType = RT_MODEL;
	re->shaderTime = cg.time / 1000.0f;

#ifndef MISSIONPACK
	re->customShader = cgs.media.teleportEffectShader;
#endif
	re->hModel = cgs.media.teleportEffectModel;
	AxisClear( re->axis );

	VectorCopy( org, re->origin );
    /* Native pop is centered around the torso; the OA base mesh starts at feet. */
    re->origin[2] += cgs.media.teleportEffectShader ? -24 : 16;
}

/*
===============
CG_LightningBoltBeam
===============
*/
void CG_LightningBoltBeam( vec3_t start, vec3_t end ) {
	localEntity_t	*le;
	refEntity_t		*beam;

	le = CG_AllocLocalEntity();
	le->leFlags = 0;
	le->leType = LE_SHOWREFENTITY;
	le->startTime = cg.time;
	le->endTime = cg.time + 50;

	beam = &le->refEntity;

	VectorCopy( start, beam->origin );
	// this is the end point
	VectorCopy( end, beam->oldorigin );

	beam->reType = RT_LIGHTNING;
	beam->customShader = cgs.media.lightningShader;
}

/*
==================
CG_KamikazeEffect
==================
*/
void CG_KamikazeEffect( vec3_t org ) {
	localEntity_t	*le;
	refEntity_t		*re;

	le = CG_AllocLocalEntity();
	le->leFlags = 0;
	le->leType = LE_KAMIKAZE;
	le->startTime = cg.time;
	le->endTime = cg.time + 3000;//2250;
	le->lifeRate = 1.0 / ( le->endTime - le->startTime );

	le->color[0] = le->color[1] = le->color[2] = le->color[3] = 1.0;

	VectorClear(le->angles.trBase);

	re = &le->refEntity;

	re->reType = RT_MODEL;
	re->shaderTime = cg.time / 1000.0f;

	re->hModel = cgs.media.kamikazeEffectModel;

	VectorCopy( org, re->origin );

}

/*
==================
CG_ObeliskExplode
==================
*/
void CG_ObeliskExplode( vec3_t org, int entityNum ) {
	localEntity_t	*le;
	vec3_t origin;

	// create an explosion
	VectorCopy( org, origin );
	origin[2] += 64;
	le = CG_MakeExplosion( origin, vec3_origin,
						   cgs.media.dishFlashModel,
						   cgs.media.rocketExplosionShader,
						   600, qtrue );
	le->light = 300;
	le->lightColor[0] = 1;
	le->lightColor[1] = 0.75;
	le->lightColor[2] = 0.0;
}

/*
==================
CG_ObeliskPain
==================
*/
void CG_ObeliskPain( vec3_t org ) {
	float r;
	sfxHandle_t sfx;

	// hit sound
	r = rand() & 3;
	if ( r < 2 ) {
		sfx = cgs.media.obeliskHitSound1;
	} else if ( r == 2 ) {
		sfx = cgs.media.obeliskHitSound2;
	} else {
		sfx = cgs.media.obeliskHitSound3;
	}
	trap_S_StartSound ( org, ENTITYNUM_NONE, CHAN_BODY, sfx );
}


/*
==================
CG_InvulnerabilityImpact
==================
*/
void CG_InvulnerabilityImpact( vec3_t org, vec3_t angles ) {
	localEntity_t	*le;
	refEntity_t		*re;
	int				r;
	sfxHandle_t		sfx;

	le = CG_AllocLocalEntity();
	le->leFlags = 0;
	le->leType = LE_INVULIMPACT;
	le->startTime = cg.time;
	le->endTime = cg.time + 1000;
	le->lifeRate = 1.0 / ( le->endTime - le->startTime );

	le->color[0] = le->color[1] = le->color[2] = le->color[3] = 1.0;

	re = &le->refEntity;

	re->reType = RT_MODEL;
	re->shaderTime = cg.time / 1000.0f;

	re->hModel = cgs.media.invulnerabilityImpactModel;

	VectorCopy( org, re->origin );
	AnglesToAxis( angles, re->axis );

	r = rand() & 3;
	if ( r < 2 ) {
		sfx = cgs.media.invulnerabilityImpactSound1;
	} else if ( r == 2 ) {
		sfx = cgs.media.invulnerabilityImpactSound2;
	} else {
		sfx = cgs.media.invulnerabilityImpactSound3;
	}
	trap_S_StartSound (org, ENTITYNUM_NONE, CHAN_BODY, sfx );
}

/*
==================
CG_InvulnerabilityJuiced
==================
*/
void CG_InvulnerabilityJuiced( vec3_t org ) {
	localEntity_t	*le;
	refEntity_t		*re;
	vec3_t			angles;

	le = CG_AllocLocalEntity();
	le->leFlags = 0;
	le->leType = LE_INVULJUICED;
	le->startTime = cg.time;
	le->endTime = cg.time + 10000;
	le->lifeRate = 1.0 / ( le->endTime - le->startTime );

	le->color[0] = le->color[1] = le->color[2] = le->color[3] = 1.0;

	re = &le->refEntity;

	re->reType = RT_MODEL;
	re->shaderTime = cg.time / 1000.0f;

	re->hModel = cgs.media.invulnerabilityJuicedModel;

	VectorCopy( org, re->origin );
	VectorClear(angles);
	AnglesToAxis( angles, re->axis );

	trap_S_StartSound (org, ENTITYNUM_NONE, CHAN_BODY, cgs.media.invulnerabilityJuicedSound );
}

/*
==================
CG_ScorePlum
==================
*/
void CG_ScorePlum( int client, vec3_t org, int score ) {
	localEntity_t	*le;
	refEntity_t		*re;
	vec3_t			angles;
	static vec3_t lastPos;

	// only visualize for the client that scored
	if (client != cg.predictedPlayerState.clientNum || cg_scorePlum.integer == 0) {
		return;
	}

	le = CG_AllocLocalEntity();
	le->leFlags = 0;
	le->leType = LE_SCOREPLUM;
	le->startTime = cg.time;
	le->endTime = cg.time + 4000;
	le->lifeRate = 1.0 / ( le->endTime - le->startTime );

	
	le->color[0] = le->color[1] = le->color[2] = le->color[3] = 1.0;
	le->radius = score;
	
	VectorCopy( org, le->pos.trBase );
	if (org[2] >= lastPos[2] - 20 && org[2] <= lastPos[2] + 20) {
		le->pos.trBase[2] -= 20;
	}

	//CG_Printf( "Plum origin %i %i %i -- %i\n", (int)org[0], (int)org[1], (int)org[2], (int)Distance(org, lastPos));
	VectorCopy(org, lastPos);


	re = &le->refEntity;

	re->reType = RT_SPRITE;
	re->radius = 16;

	VectorClear(angles);
	AnglesToAxis( angles, re->axis );
}

static void OVA_DamagePlumRGB(int weapon,int damage,int mode,byte rgb[3]) {
    static const byte colors[9][3]={{255,255,255},{255,255,255},{255,230,32},{255,136,32},
        {32,220,64},{255,48,48},{255,255,48},{32,255,96},{220,64,255}};
    int selected;
    if(mode==2) {
        /* Original pinned RatMod thresholds and RGB values, not QL guesses. */
        rgb[0]=255;rgb[1]=damage<30?255:damage<50?178:80;
        rgb[2]=damage<10?255:80;return;
    }
    selected=mode==1 && weapon>WP_NONE && weapon<=WP_PLASMAGUN?weapon:0;
    memcpy(rgb,colors[selected],3);
}

void CG_DamagePlum( int client, vec3_t org, int damage, int weapon ) {
    const int lifetime = 850;
    static unsigned int sequence;
    unsigned int seed;
    localEntity_t *le;
    float jitter;
    vec3_t away;
    if(client!=cg.predictedPlayerState.clientNum || weapon<=WP_NONE || weapon>=WP_NUM_WEAPONS ||
       !(CG_DamagePlumMask()&(1<<weapon)) || damage<=0)return;
    le=CG_AllocLocalEntity();
    le->leFlags=0;le->leType=LE_DAMAGEPLUM;
    le->startTime=cg.time;le->endTime=cg.time+lifetime;
    le->lifeRate=1.0f/lifetime;le->radius=damage;le->generic=weapon;
    OVA_DamagePlumRGB(weapon,damage,cg_damagePlumColors.integer,le->refEntity.shaderRGBA);
    le->color[0]=le->color[1]=le->color[2]=le->color[3]=1;
    seed=++sequence*1664525u+1013904223u;
    jitter=((seed>>16)&255)/127.5f-1.0f;
    VectorMA(org,jitter*3.0f,cg.refdef.viewaxis[1],le->pos.trBase);
    le->pos.trBase[2]+=3.0f; /* Cosmetic label only; applied once at spawn. */
    VectorClear(le->pos.trDelta);le->pos.trDelta[2]=18.0f;
    if(weapon==WP_LIGHTNING) {
        VectorSubtract(org,cg.refdef.vieworg,away);away[2]=0;VectorNormalize(away);
        VectorScale(away,24.0f,le->pos.trDelta);
        VectorMA(le->pos.trDelta,jitter*14.0f,cg.refdef.viewaxis[1],le->pos.trDelta);
        le->pos.trDelta[2]=26.0f+(seed&7);
    }
    /* Jitter is chosen once; drawing never moves the saved spawn point. */
    if(cg_debugEvents.integer)CG_Printf("OVA_DAMAGE_PLUM damage=%i weapon=%i time=%i\n",damage,weapon,cg.time);
}


/*
====================
CG_MakeExplosion
====================
*/
localEntity_t *CG_MakeExplosion( vec3_t origin, vec3_t dir, 
								qhandle_t hModel, qhandle_t shader,
								int msec, qboolean isSprite ) {
	float			ang;
	localEntity_t	*ex;
	int				offset;
	vec3_t			tmpVec, newOrigin;

	if ( msec <= 0 ) {
		CG_Error( "CG_MakeExplosion: msec = %i", msec );
	}

	// skew the time a bit so they aren't all in sync
	offset = rand() & 63;

	ex = CG_AllocLocalEntity();
	if ( isSprite ) {
		ex->leType = LE_SPRITE_EXPLOSION;

		// randomly rotate sprite orientation
		ex->refEntity.rotation = rand() % 360;
		VectorScale( dir, 16, tmpVec );
		VectorAdd( tmpVec, origin, newOrigin );
	} else {
		ex->leType = LE_EXPLOSION;
		VectorCopy( origin, newOrigin );

		// set axis with random rotate
		if ( !dir ) {
			AxisClear( ex->refEntity.axis );
		} else {
			ang = rand() % 360;
			VectorCopy( dir, ex->refEntity.axis[0] );
			RotateAroundDirection( ex->refEntity.axis, ang );
		}
	}

	ex->startTime = cg.time - offset;
	ex->endTime = ex->startTime + msec;

	// bias the time so all shader effects start correctly
	ex->refEntity.shaderTime = ex->startTime / 1000.0f;

	ex->refEntity.hModel = hModel;
	ex->refEntity.customShader = shader;

	// set origin
	VectorCopy( newOrigin, ex->refEntity.origin );
	VectorCopy( newOrigin, ex->refEntity.oldorigin );

	ex->color[0] = ex->color[1] = ex->color[2] = 1.0;

	return ex;
}


/*
=================
CG_Bleed

This is the spurt of blood when a character gets hit
=================
*/
void CG_Bleed( vec3_t origin, vec3_t direction, int entityNum ) {
	localEntity_t	*ex;

    if(!cg_hitBlood.integer)return;
    if(CG_PointContents(origin,-1)&CONTENTS_WATER) {
        OVA_WaterBloodCloud(origin,vec3_origin,7.0f);return;
    }

	if ( !cg_gore.integer || !cg_blood.integer ) {
		return;
	}

    if(!OVA_AdmitBlood())return;
	ex = CG_AllocLocalEntity();
	ex->leType = LE_EXPLOSION;
    OVA_TagBlood(ex);

	ex->startTime = cg.time;
	ex->endTime = ex->startTime + 340;
	
	VectorCopy( origin, ex->refEntity.origin );
	VectorCopy( origin, ex->pos.trBase );
	VectorScale( direction, 26.0f, ex->pos.trDelta );
	ex->pos.trDelta[2] += 8.0f;
	ex->pos.trType = TR_LINEAR;
	ex->pos.trTime = cg.time;
	ex->refEntity.reType = RT_SPRITE;
	ex->refEntity.rotation = rand() % 360;
	ex->radius = 8.0f + random() * 4.5f;
	ex->refEntity.radius = ex->radius;

	ex->refEntity.customShader = cgs.media.bloodExplosionShader;
    /* The free blood material consumes vertex alpha, unlike the old animation. */
    ex->refEntity.shaderRGBA[0]=ex->refEntity.shaderRGBA[1]=ex->refEntity.shaderRGBA[2]=255;
    ex->color[3] = .82f;
    ex->refEntity.shaderRGBA[3] = (byte)(255.0f * ex->color[3]);

	// don't show player's own blood in view
	if ( entityNum == cg.snap->ps.clientNum ) {
		ex->refEntity.renderfx |= RF_THIRD_PERSON;
	} else {
		int drop;
		for (drop = 0; drop < 4; ++drop)
			CG_SpurtBlood( origin, direction, drop + 1 );
	}
}



/*
==================
CG_SpurtBlood (LEILEI)
==================
*/
#include "ova_phasea_water_blood.inc"
static void CG_EmitBloodDrop(const vec3_t origin,const vec3_t velocity,int hard,qboolean shed) {
    localEntity_t *blood;
    vec3_t launch;
    float speed, spread, size, visibleFade, tint;
    if(!cg_gore.integer || !cg_blood.integer || !OVA_BloodBudgetAvailable())return;
    if(CG_PointContents(origin,-1)&CONTENTS_WATER) {
        OVA_WaterBloodCloud(origin,velocity,5.0f+MIN(3,MAX(0,hard)));
        return;
    }
    if(!OVA_AdmitWarmupEffect(OVA_WARMUP_BLOOD_PARTICLE))return;
    /* A normalized impact direction and a moving fragment both use this path. */
    speed = VectorLength(velocity);
    VectorCopy(velocity, launch);
    if (speed > 0.01f) {
        VectorScale(launch, (speed <= 1.01f ? 85.0f + 105.0f * random() : Com_Clamp(24, 170, speed * .24f)) / speed, launch);
    }
    if(shed && speed>.01f)VectorScale(velocity,MIN(.68f,340.0f/speed),launch);
    spread = 11.0f + MIN(8, MAX(0, hard)) * 4.0f;
    launch[0] += crandom() * spread;
    launch[1] += crandom() * spread;
    launch[2] += 16.0f + crandom() * spread;

    size = random();
    size = .42f + 2.10f * size * size;
    if(shed)size=1.55f+size*.67f;
    visibleFade = shed ? 1150.0f : 180.0f + size * 115.0f;
    tint = .36f + .16f * random();
    blood = CG_SmokePuff(origin, launch, size, tint, tint * .18f, tint * .15f,
        .76f + .13f * Com_Clamp(0, 1, size / 2.5f),
        shed ? 1650 : 650, cg.time, cg.time + (int)visibleFade, LEF_PUFF_DONT_SCALE, cgs.media.ovaBloodDropShader);
    if(!blood)return;
    blood->leType=LE_GORE;
    OVA_TagBlood(blood);
    blood->pos.trType=TR_GRAVITY;
    VectorCopy(launch,blood->pos.trDelta);
    blood->leMarkType=LEMT_BURN; /* Existing blood projection marker, not a scorch. */
    blood->leBounceSoundType=shed ? LEBS_BLOOD : LEBS_NONE;
}
void CG_SpurtBlood(vec3_t origin,vec3_t velocity,int hard) {
    CG_EmitBloodDrop(origin,velocity,hard,qfalse);
}
void CG_ShedBlood(const vec3_t origin,const vec3_t velocity) {
    CG_EmitBloodDrop(origin,velocity,1,qtrue);
}
/*
==================
CG_LaunchGib
==================
*/
/* Added to each fragment while a gib event is being processed. */
static unsigned int ovaSpawnSeed;
static vec3_t ovaSpawnCenter;
static qboolean ovaSpawnEvent;
static float OVA_SpawnRandom(void) {
    ovaSpawnSeed=ovaSpawnSeed*1664525u+1013904223u;
    return (float)(ovaSpawnSeed&65535u)/65536.0f;
}

#include "gib_pose.inc"
#include "ova_runtime119_better_gibs.inc"
static localEntity_t *CG_LaunchGib(vec3_t origin,vec3_t velocity,qhandle_t hModel,qboolean extraLarge) {
	localEntity_t	*le;
	refEntity_t		*re;

    if(!cg_gore.integer || !cg_gibs.integer)return NULL; /* Includes skull: no pool/physics allocation. */
	le = OVA_AllocGorePhysical(qfalse);
    if(!le)return NULL;
	re = &le->refEntity;

	le->leType = LE_FRAGMENT;
	le->startTime = cg.time;
	le->endTime = le->startTime + (cgs.gametype == GT_ELIMINATION ? 600000 : 5000 + random() * 3000);
	le->leFlags |= LEF_OVA_GIB;
    OVA_SetPhysicalLifetime(le);

	VectorCopy( origin, re->origin );
	AxisCopy( axisDefault, re->axis );
	re->hModel = hModel;
    {
        int axis;vec3_t angles,scales;float scale=OVA_BetterPieceScale(scales,extraLarge);
        for(axis=0;axis<3;axis++)angles[axis]=OVA_SpawnRandom()*360.0f;
        AnglesToAxis(angles,re->axis);
        for(axis=0;axis<3;axis++)VectorScale(re->axis[axis],scales[axis],re->axis[axis]);
        re->nonNormalizedAxes=qtrue;
        OVA_InitGibState(le);
        if (ovaSpawnEvent) {
            const float limits[] = {9.0f, 14.0f, 20.0f};
            vec3_t mins,maxs,extent;
            float diameter,fit;
            trap_R_ModelBounds(hModel,mins,maxs);
            VectorSubtract(maxs,mins,extent);
            diameter=MAX(extent[0]*scales[0],MAX(extent[1]*scales[1],extent[2]*scales[2]));
            if (diameter>limits[ovaBetterPieceSize]) {
                fit=limits[ovaBetterPieceSize]/diameter;
                for(axis=0;axis<3;axis++)VectorScale(re->axis[axis],fit,re->axis[axis]);
                scale*=fit;
            }
        }
        le->ovaGibRadius*=scale;
        le->ovaGibSize=ovaBetterPieceSize;
        le->ovaGoreSeed=ovaSpawnSeed?ovaSpawnSeed:1u;
        if(!OVA_PlaceGib(le,ovaSpawnEvent?ovaSpawnCenter:origin,origin)){CG_FreeLocalEntity(le);return NULL;}
    }

	le->pos.trType = TR_GRAVITY;
	VectorCopy( re->origin, le->pos.trBase );
	VectorCopy( velocity, le->pos.trDelta );
	le->pos.trTime = cg.time;

	le->bounceFactor = 0.6f;

	le->leBounceSoundType = LEBS_BLOOD;
	le->leMarkType = LEMT_BLOOD;
		if ( cg_leiSuperGoreyAwesome.integer ) {
			CG_SpurtBlood( origin, velocity, 7); // LEILEI toss some extra juice
			CG_SpurtBlood( origin, velocity, 22); 
			CG_SpurtBlood( origin, velocity, 11); 
			}

    return le;
}





/*
===================
CG_GibPlayer

Generated a bunch of gibs launching out from the bodies location
===================
*/
/* Gameplay state supplies the movement, incoming shot angle and hit strength. */
void CG_GibPlayerDirected(int victim,vec3_t origin,const vec3_t victimVelocity,const vec3_t attackerOrigin,
        const vec3_t hitDirection,qboolean hasAttacker,int mod,int damage,int overkill) {
    vec3_t direction,post;float impulse=MAX(0,damage)*5.0f;
    /* Legacy/local-corpse fallback has no authoritative knockback metadata.
     * Never infer a weapon-specific extra force from an attacker snapshot. */
    VectorCopy(hitDirection,direction);VectorNormalize(direction);
    VectorMA(victimVelocity,impulse,direction,post); /* Local corpse impulse is cosmetic, not already in a player snapshot. */
    OVA_BetterPrepare(origin,post,direction,impulse,attackerOrigin,qfalse);
    ovaBetterSeed=(unsigned int)cg.time;ovaBetterActive=qtrue;
    CG_StartGibPose(victim,origin);
    CG_GibPlayer(origin);ovaBetterActive=qfalse;
    gibSource=NULL;
}

#define	GIB_VELOCITY	250
#define	GIB_JUMP		250
void CG_GibPlayer(vec3_t playerOrigin) {
    vec3_t origin,velocity; qhandle_t models[9];int i,j,order[9],slot,count;
    localEntity_t *parts[49],*part; /* hard cap 48 plus the bonus piece */
    int placed=0; qboolean submerged;
    if(!cg_gore.integer)return;
    /* Seed from event location/time, not allocation order or render RNG.
     * Pixel-identical clients are unnecessary; no new network field. */
    ovaSpawnSeed=ovaBetterActive?ovaBetterSeed:(unsigned int)cg.time*2654435761u;
    if(!ovaBetterActive)OVA_BetterPrepare(playerOrigin,vec3_origin,vec3_origin,0,vec3_origin,qfalse);
    count=OVA_BetterPrimaryCount();ovaBetter.pieces=count;
    /* Retain the nominal count for the existing physical size/velocity policy.
     * Few keeps the first four large/medium bands, not three tiny fragments. */
    if(cg_gibQuantity.integer<2)
        count=cg_gibQuantity.integer==1?(count+1)/2:MIN(count,4);
    else if(OVA_GS(COUNT)==5 && OVA_GS(PIECES_KB)==0)
        ++count;
    // Keep the existing primary quota. Distribute the bonus volume over
    // smaller pieces at high impulse instead of adding a second large torso.
    if(cg_modernBlood.integer && count>ovaBetter.pieces && ovaBetter.radial) {
        count=MIN(48,count+1);
        ovaBetter.pieces=count;
    }
    for(i=0;i<3;i++)ovaSpawnSeed=ovaSpawnSeed*1664525u+(unsigned int)((int)(playerOrigin[i]*8));
    VectorCopy(playerOrigin,ovaSpawnCenter);ovaSpawnEvent=qtrue;
    models[0]=cgs.media.gibSkull;models[1]=cgs.media.gibAbdomen;
    models[2]=cgs.media.gibArm;models[3]=cgs.media.gibFist;
    models[4]=cgs.media.gibIntestine;models[5]=cgs.media.gibLeg;
    models[6]=cgs.media.gibBrain;models[7]=cgs.media.ovaGoreSkull;models[8]=cgs.media.gibFoot;
    for(i=0;i<9;i++)order[i]=i;
    for(i=8;i>0;i--){j=(int)(OVA_SpawnRandom()*(i+1));slot=order[i];order[i]=order[j];order[j]=slot;}
    if(cg_gibs.integer)for(i=0;i<count;i++) {
        const qboolean extraLarge=i>=ovaBetter.pieces;
        /* The extra piece is flesh and has its own large size band. */
        slot=extraLarge ? (order[0]==4 ? 5 : 4) : order[i%9];
        if(!models[slot])continue;
        for(j=0;j<3;j++)origin[j]=playerOrigin[j]+(OVA_SpawnRandom()*2-1)*(j==2?12:8);
        /* BetterGibs anatomical outward scatter, adapted to the nine existing
         * OVA models (rather than assuming vanilla Q3 model bounds/animations). */
        if(slot==0 || slot==6 || slot==7) {
            origin[2]=playerOrigin[2]+20;
        } else if(slot==2 || slot==3 || slot==5 || slot==8) {
            float side=(i&1)?1.0f:-1.0f;
            VectorMA(playerOrigin,side*ovaBetter.shoulder,ovaBetter.right,origin);
            origin[2]+=slot==5?-12:slot==8?-20:5;
        }
        OVA_BetterPieceVelocity(playerOrigin,origin,i,
            i==0 || extraLarge ? .73f : i<=3 ? .98f : 1.24f,velocity);
        part=CG_LaunchGib(origin,velocity,models[slot],extraLarge);
        if(part)parts[placed++]=part;
    }
    if(ovaBetter.perPiece>0 || VectorLengthSquared(ovaBetter.velocity)>1)OVA_BalanceBurst(parts,placed);
    if(gibSource)for(i=0;i<placed;i++) {
        part=parts[i];
        for(slot=0;slot<9;slot++)if(part->refEntity.hModel==models[slot])break;
        part->gibPoseToken=CG_LinkGibPose(slot,i,part->refEntity.origin,part->pos.trDelta);
    }
    /* Primary bodies allocate first. Use the same budget for drifting
     * cloud sprites and the existing ballistic droplets. */
    submerged=(CG_PointContents(playerOrigin,-1)&CONTENTS_WATER)!=0;
    if (cg_blood.integer && OVA_GS(PARTICLES) && submerged) {
        OVA_WaterBloodCloud(playerOrigin, ovaBetter.velocity, 18.0f);
        for(i=0;i<MIN(placed,3);i++)
            OVA_WaterBloodCloud(parts[i]->refEntity.origin,parts[i]->pos.trDelta,8.0f);
    } else if (cg_blood.integer && OVA_GS(PARTICLES)) {
        const int cloudCount = 2 + 2 * (int)Com_Clamp(0, 2, cg_gibQuantity.integer);
        for (i = 0; i < cloudCount && OVA_AdmitBlood(); ++i) {
            localEntity_t *cloud;
            for (j = 0; j < 3; ++j) {
                origin[j] = i ? ovaBetter.bloodOrigin[j] + (OVA_SpawnRandom() * 2 - 1) * 11.0f : playerOrigin[j];
                velocity[j] = ovaBetter.velocity[j] * .12f + (OVA_SpawnRandom() * 2 - 1) * 26.0f;
            }
            VectorMA(velocity,MIN(96.0f,ovaBetter.perPiece*.19f),ovaBetter.direction,velocity);
            if(i && placed)VectorMA(velocity,.32f,parts[(i-1)%placed]->pos.trDelta,velocity);
            velocity[2] += 32.0f;
            cloud = CG_SmokePuff(origin, velocity, 10.0f + 7.0f * OVA_SpawnRandom(),
                .83f, .55f, .50f, .45f, 370, cg.time, 0, 0, cgs.media.bloodExplosionShader);
            if (!cloud) continue;
            if(gibSource)cloud->gibPoseToken=CG_LinkGibPose(i%3==0?1:i%3==1?2:4,i,origin,velocity);
            OVA_TagBlood(cloud);
            cloud->leType = LE_GORE;
            cloud->pos.trType = TR_GRAVITY;
            cloud->leMarkType = LEMT_BURN;
        }
    }
    for(i=0;!submerged && i<(int)OVA_GS(PARTICLES) && cg_blood.integer;i++) {
        if(i<placed) {
            CG_ShedBlood(playerOrigin,parts[i]->pos.trDelta);
            continue;
        }
        OVA_BetterPieceVelocity(playerOrigin,ovaBetter.bloodOrigin,i+count,1.31f,velocity);
        CG_SpurtBlood(ovaBetter.bloodOrigin,velocity,2);
    }
    VectorMA(ovaBetter.velocity,ovaBetter.perPiece,ovaBetter.direction,velocity);
    if(!submerged)OVA_BloodFountain(ovaBetter.bloodOrigin,velocity,(int)(ovaBetter.knockback/5),ovaSpawnSeed,qfalse);
    ovaSpawnEvent=qfalse;
}

/*
==================
CG_LaunchGib
==================
*/
void CG_LaunchExplode( vec3_t origin, vec3_t velocity, qhandle_t hModel ) {
	localEntity_t	*le;
	refEntity_t		*re;

	le = CG_AllocLocalEntity();
	re = &le->refEntity;

	le->leType = LE_FRAGMENT;
	le->startTime = cg.time;
	le->endTime = le->startTime + 10000 + random() * 6000;

	VectorCopy( origin, re->origin );
	AxisCopy( axisDefault, re->axis );
	re->hModel = hModel;

	le->pos.trType = TR_GRAVITY;
	VectorCopy( origin, le->pos.trBase );
	VectorCopy( velocity, le->pos.trDelta );
	le->pos.trTime = cg.time;

	le->bounceFactor = 0.1f;

	le->leBounceSoundType = LEBS_BRASS;
	le->leMarkType = LEMT_NONE;
}

#define	EXP_VELOCITY	100
#define	EXP_JUMP		150
/*
===================
CG_GibPlayer

Generated a bunch of gibs launching out from the bodies location
===================
*/
void CG_BigExplosion( vec3_t playerOrigin ) {
	vec3_t	origin, velocity;

	if ( !cg_blood.integer ) {
		return;
	}

	VectorCopy( playerOrigin, origin );
	velocity[0] = crandom()*EXP_VELOCITY;
	velocity[1] = crandom()*EXP_VELOCITY;
	velocity[2] = EXP_JUMP + crandom()*EXP_VELOCITY;
	CG_LaunchExplode( origin, velocity, cgs.media.smoke2 );

	VectorCopy( playerOrigin, origin );
	velocity[0] = crandom()*EXP_VELOCITY;
	velocity[1] = crandom()*EXP_VELOCITY;
	velocity[2] = EXP_JUMP + crandom()*EXP_VELOCITY;
	CG_LaunchExplode( origin, velocity, cgs.media.smoke2 );

	VectorCopy( playerOrigin, origin );
	velocity[0] = crandom()*EXP_VELOCITY*1.5;
	velocity[1] = crandom()*EXP_VELOCITY*1.5;
	velocity[2] = EXP_JUMP + crandom()*EXP_VELOCITY;
	CG_LaunchExplode( origin, velocity, cgs.media.smoke2 );

	VectorCopy( playerOrigin, origin );
	velocity[0] = crandom()*EXP_VELOCITY*2.0;
	velocity[1] = crandom()*EXP_VELOCITY*2.0;
	velocity[2] = EXP_JUMP + crandom()*EXP_VELOCITY;
	CG_LaunchExplode( origin, velocity, cgs.media.smoke2 );

	VectorCopy( playerOrigin, origin );
	velocity[0] = crandom()*EXP_VELOCITY*2.5;
	velocity[1] = crandom()*EXP_VELOCITY*2.5;
	velocity[2] = EXP_JUMP + crandom()*EXP_VELOCITY;
	CG_LaunchExplode( origin, velocity, cgs.media.smoke2 );
}

/*
 * Draw an indicator at the screen border
 */
void CG_HudBorderMarker ( vec3_t origin, float alpha, float radius, qhandle_t shader, int baseAngle ) {
	vec3_t dir;
	float front, left, up;
	vec3_t flu;
	float r, inc, az;
	// half FOV
	float hfov_y = cg.refdef.fov_y * M_PI/360;
	float hfov_x = cg.refdef.fov_x * M_PI/360;

	if (CG_BrokenEngine()) {
		// no point in trying to do this if the engine messes with the FOV
		return;
	}

	VectorSubtract(origin, cg.refdef.vieworg, dir);

	front = DotProduct (dir, cg.refdef.viewaxis[0] );
	left = DotProduct (dir, cg.refdef.viewaxis[1] );
	up = DotProduct (dir, cg.refdef.viewaxis[2] );

	flu[0] = front;
	flu[1] = left;
	flu[2] = up;

	r = VectorLength(flu);
	az = atan2(flu[1],flu[0]);
	inc = acos(flu[2]/r);
	inc = M_PI/2.0 - inc;

	if (fabs(az) < hfov_x && fabs(inc) < hfov_y) {
		// inside fov, no need to draw marker
		// Note: this isn't entirely accurate
		return;
	}  else {
		refEntity_t ent;
		float phi;
		float dist = 8;
		vec3_t middleOfPlane;
		vec3_t planeAxis[2];
		float ratio;
		float circleSz = 100;
		float r;
		float h1,h2;

		memset( &ent, 0, sizeof( ent ) );
		ent.reType = RT_SPRITE;
		ent.renderfx = RF_FIRST_PERSON;

		phi = atan2(-flu[2], flu[1]);
		ent.rotation = phi/M_PI*180;
		ent.rotation += baseAngle;

		// make sure it stays the same size regardless of fov
		ent.radius =  0.5 * radius * tan(hfov_x);
		ent.customShader = shader;
		ent.shaderRGBA[0] = 255;
		ent.shaderRGBA[1] = 255;
		ent.shaderRGBA[2] = 255;
		ent.shaderRGBA[3] = 0xff * alpha;

		ratio = tan(hfov_y)/tan(hfov_x);
	
		VectorScale(cg.refdef.viewaxis[0], dist, middleOfPlane);
		r = dist/cos(hfov_x);
		VectorScale(cg.refdef.viewaxis[1], r * sin(hfov_x) - ent.radius, planeAxis[0]);

		r = dist/cos(hfov_y);
		VectorScale(cg.refdef.viewaxis[2], -(r * sin(hfov_y) - ent.radius), planeAxis[1]);

		r = cos(phi) * circleSz;
		VectorScale(planeAxis[0], r, ent.origin);

		r = sin(phi) * circleSz * 1.0/ratio;
		VectorMA(ent.origin, r, planeAxis[1], ent.origin);

		h1 = fabs(VectorLength(planeAxis[0])/cos(phi));
		h2 = fabs(VectorLength(planeAxis[1])/sin(phi));
		if (h2 < h1) {
			h1 = h2;
		}
		if (VectorLength(ent.origin) > h1) {
			VectorNormalize(ent.origin);
			VectorScale(ent.origin, h1, ent.origin);
		}

		VectorAdd(middleOfPlane, ent.origin, ent.origin);
		VectorAdd(cg.refdef.vieworg, ent.origin, ent.origin);
		trap_R_AddRefEntityToScene( &ent );
	}
}

void CG_PingHudMarker ( vec3_t pingOrigin, float alpha, qhandle_t shader ) {
	CG_HudBorderMarker ( pingOrigin, alpha, MIN(cg_pingLocationHudSize.value,2.0), shader, 180);
}

void CG_PingLocation( centity_t *cent ) {
	localEntity_t	*le;
	refEntity_t		*re;
	int startTime = cg.time;
	int durationBg = cg_pingLocationTime.integer;
	int durationFg = cg_pingLocationTime2.integer;
	int radiusBg = cg_pingLocationSize.integer;
	int radiusFg = cg_pingLocationSize2.integer;
	locationping_t locping;

	if (!CG_IsTeamGametype()) {
		return;
	}

	if (!cg_pingLocation.integer) {
		return;
	}

	if (!cent->currentValid 
			|| cent->currentState.otherEntityNum < 0
			|| cent->currentState.otherEntityNum >= MAX_CLIENTS) {
		return;
	} else {
		cgs.clientinfo[cent->currentState.otherEntityNum].lastPinglocationTime = cg.time;
	}

	// BG //
	le = CG_AllocLocalEntity();
	le->leFlags = 0;
	le->radius = radiusFg/2.0;
	le->radius2 = radiusBg;

	re = &le->refEntity;
	re->rotation = 0;
	re->shaderTime = startTime / 1000.0f;

	le->leType = LE_LOCATIONPING;
	le->startTime = startTime;
	le->fadeInTime = 0;
	le->endTime = startTime + durationBg;
	le->lifeRate = 1.0 / ( le->endTime - le->startTime );
	le->color[0] = 1;
	le->color[1] = 1; 
	le->color[2] = 1;
	le->color[3] = 1;

	le->pos.trType = TR_STATIONARY;
	le->pos.trTime = startTime;
	VectorSet( le->pos.trDelta, 0, 0, 0);
	VectorCopy( cent->lerpOrigin, le->pos.trBase );

	VectorCopy( cent->lerpOrigin, re->origin );

	re->shaderRGBA[0] = le->color[0] * 0xff;
	re->shaderRGBA[1] = le->color[1] * 0xff;
	re->shaderRGBA[2] = le->color[2] * 0xff;
	re->shaderRGBA[3] = 0xff;

	re->reType = RT_SPRITE;
	re->radius = le->radius;

	switch ((locationping_t)cent->currentState.generic1) {
		case LOCPING_WARN:
			re->customShader = cgs.media.pingLocationWarn;

			trap_S_StartSound (cent->lerpOrigin, ENTITYNUM_NONE, CHAN_AUTO, cgs.media.pingLocationWarnSound );
			trap_S_StartLocalSound( cgs.media.pingLocationWarnLowSound, CHAN_LOCAL_SOUND );
			// was a warning ping, no foreground to draw
			return;
		case LOCPING_DEAD:
			re->customShader = cgs.media.pingLocationDead;

			trap_S_StartSound (cent->lerpOrigin, ENTITYNUM_NONE, CHAN_AUTO, cgs.media.pingLocationWarnSound );
			trap_S_StartLocalSound( cgs.media.pingLocationWarnLowSound, CHAN_LOCAL_SOUND );
			// was a "dead" ping, no foreground to draw
			return;
		case LOCPING_ENEMY:
			re->customShader = cgs.media.pingLocationEnemyBg;

			break;
		case LOCPING_REDFLAG:
			re->customShader = cgs.media.pingLocationRedFlagBg;
			break;
		case LOCPING_BLUEFLAG:
			re->customShader = cgs.media.pingLocationBlueFlagBg;
			break;
		case LOCPING_NEUTRALFLAG:
			re->customShader = cgs.media.pingLocationNeutralFlagBg;
			break;
		case LOCPING_PING:
		default:
			re->customShader = cgs.media.pingLocationBg;
			break;
	}
	if (cg_pingLocationBeep.integer) {
		trap_S_StartSound (cent->lerpOrigin, ENTITYNUM_NONE, CHAN_AUTO, cgs.media.pingLocationSound );
		//trap_S_StartLocalSound( cgs.media.pingLocationLowSound, CHAN_LOCAL_SOUND );
		trap_S_StartLocalSound( cgs.media.pingLocationSound, CHAN_LOCAL_SOUND );
	}

	// FG //
	le = CG_AllocLocalEntity();
	le->leFlags = 0;
	le->radius = radiusFg;

	re = &le->refEntity;
	re->rotation = 0;
	re->shaderTime = startTime / 1000.0f;

	le->leType = LE_LOCATIONPING;
	le->leFlags = LEF_PUFF_DONT_SCALE | LEF_PINGLOC_HUD;
	le->startTime = startTime;
	le->fadeInTime = 0;
	le->endTime = startTime + durationFg;
	le->lifeRate = 1.0 / ( le->endTime - le->startTime );
	le->color[0] = 1;
	le->color[1] = 1; 
	le->color[2] = 1;
	le->color[3] = 1;

	le->pos.trType = TR_STATIONARY;
	le->pos.trTime = startTime;
	VectorSet( le->pos.trDelta, 0, 0, 0);
	VectorCopy( cent->lerpOrigin, le->pos.trBase );

	VectorCopy( cent->lerpOrigin, re->origin );

	le->generic = (locationping_t)cent->currentState.generic1;
	locping = (locationping_t)cent->currentState.generic1;
	if (locping == LOCPING_ENEMY) {
		re->customShader = cgs.media.pingLocationEnemyFg;
	} else if (locping == LOCPING_REDFLAG && (cgs.gametype == GT_CTF || cgs.gametype == GT_CTF_ELIMINATION)) {
		re->customShader = cgs.media.pingLocationRedFlagFg;
	} else if (locping == LOCPING_BLUEFLAG && (cgs.gametype == GT_CTF || cgs.gametype == GT_CTF_ELIMINATION)) {
		re->customShader = cgs.media.pingLocationBlueFlagFg;
	} else if (locping == LOCPING_NEUTRALFLAG && cgs.gametype == GT_1FCTF) {
		re->customShader = cgs.media.pingLocationNeutralFlagFg;
	} else {
		re->customShader = cgs.media.pingLocationFg;
	}

	re->shaderRGBA[0] = le->color[0] * 0xff;
	re->shaderRGBA[1] = le->color[1] * 0xff;
	re->shaderRGBA[2] = le->color[2] * 0xff;
	re->shaderRGBA[3] = 0xff;

	re->reType = RT_SPRITE;
	re->radius = le->radius;

}
