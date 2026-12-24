/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "../../../code/qcommon/ova_highlight.h"

typedef struct {
	int shotTime, impactTime, firstTime;
	int distance, flightMsec, height;
	int victimSpeed, observedSpeed, relativeSpeed, attackerSpeed;
	int healthBefore, airborneMsec, framing, flickAngle, flickTime;
	int doubleRailScore;
} ovaHighlightInput_t;

static int OVA_HighlightBound( int value, int lo, int hi ) {
	return value < lo ? lo : value > hi ? hi : value;
}

/* A collision can leave a nonzero velocity while the player stands still.
 * Confirm motion from authoritative positions already kept for unlagged. */
static int OVA_ObservedHighlightSpeed( const gclient_t *client ) {
	int i, index = client->historyHead;
	for ( i = 0; i < NUM_CLIENT_HISTORY; ++i ) {
		const clientHistory_t *sample = &client->history[index];
		const int elapsed = level.time - sample->leveltime;
		if ( elapsed >= 80 ) {
			if ( elapsed > 160 || sample->leveltime < client->lastTeleportTime ) break;
			return (int)(1000.f * Distance( sample->currentOrigin, client->ps.origin ) / elapsed);
		}
		index = index ? index - 1 : NUM_CLIENT_HISTORY - 1;
	}
	return 0;
}

/* Measure a settled view, a directed turn across multiple server samples,
 * and the actual firing alignment. Reject single-command jumps and broad sweeps. */
static void OVA_MeasureRailFlick( const gclient_t *client, const vec3_t sight, ovaHighlightInput_t *in ) {
	const int size = sizeof(client->ovaAim) / sizeof(client->ovaAim[0]);
	const int newest = client->ovaAimLatest;
	int movingSteps = 0, oldestMotion = 0, quiet = 0, i;
	float path = 0.f;
	vec3_t current, facing;

	if ( client->ovaAimCount < 8 || client->ovaAim[newest].time != level.time ) return;
	VectorSet( current, client->ovaAim[newest].pitch, client->ovaAim[newest].yaw, 0.f );
	AngleVectors( current, facing, NULL, NULL );
	if ( DotProduct( facing, sight ) < 0.985f ) return;
	for ( i = 1; i < client->ovaAimCount; ++i ) {
		const int recent = (newest + size - i + 1) % size;
		const int older = (newest + size - i) % size;
		const int age = level.time - client->ovaAim[older].time;
		const int stepTime = client->ovaAim[recent].time - client->ovaAim[older].time;
		const float yaw = AngleSubtract( client->ovaAim[recent].yaw, client->ovaAim[older].yaw );
		const float pitch = AngleSubtract( client->ovaAim[recent].pitch, client->ovaAim[older].pitch );
		const float step = sqrt( yaw * yaw + pitch * pitch );
		if ( age > 220 || stepTime <= 0 || stepTime > 32 || step > 28.f ) return;
		if ( step >= 1.75f ) {
			if ( (!movingSteps && age > 55) || age > 140 ) return;
			oldestMotion = age;
			++movingSteps;
			quiet = 0;
		} else if ( movingSteps ) {
			quiet += stepTime;
		}
		path += step;
		if ( quiet >= 50 ) {
			vec3_t old;
			const float dy = AngleSubtract( current[YAW], client->ovaAim[older].yaw );
			const float dp = AngleSubtract( current[PITCH], client->ovaAim[older].pitch );
			const float angle = sqrt( dy * dy + dp * dp );
			VectorSet( old, client->ovaAim[older].pitch, client->ovaAim[older].yaw, 0.f );
			AngleVectors( old, facing, NULL, NULL );
			if ( movingSteps >= 3 && oldestMotion >= 36 && angle >= 25.f &&
				path <= angle * 1.24f && DotProduct( facing, sight ) < 0.94f ) {
				in->flickAngle = (int)angle;
				in->flickTime = level.time - oldestMotion;
			}
			return;
		}
	}
}

/* The caller supplies verified direct lethal damage and pre-hit measurements.
 * Keep the category gates independent of any Gameplay Award. */
static qboolean OVA_ScoreHighlight( const ovaHighlightInput_t *in, qboolean rail, ovaHighlight_t *clip ) {
	int difficulty, sequence, penalties, lead, tail;
	if ( in->shotTime < in->firstTime || in->impactTime > 2147483647 - 1420 ||
		in->victimSpeed < 240 || in->healthBefore < 20 || in->framing < 12 ) return qfalse;
	if ( rail && in->doubleRailScore ) {
		clip->kind = OVA_HIGHLIGHT_DOUBLE_RAIL;
		clip->score = in->doubleRailScore;
		clip->start = MAX( in->firstTime, in->shotTime - 2350 );
		clip->impact = in->impactTime;
		clip->end = in->impactTime + 1420;
		if ( g_debugDamage.integer >= 2 )
			G_Printf( "OVA_HIGHLIGHT_SCORE impact=%d kind=%d total=%d required=%d lead=%d result=%s\n",
				in->impactTime, clip->kind, clip->score, OVA_HIGHLIGHT_MIN_SCORE, in->shotTime - clip->start,
				in->shotTime - clip->start < 420 ? "missing-pre-roll" : "qualified" );
		return clip->score >= OVA_HIGHLIGHT_MIN_SCORE && in->shotTime - clip->start >= 420;
	}
	if ( rail && in->flickAngle >= 25 && in->healthBefore >= 50 &&
		 in->victimSpeed >= 300 && in->distance >= 280 ) {
		clip->kind = OVA_HIGHLIGHT_RAIL_FLICKSHOT;
		difficulty = 42 + OVA_HighlightBound( (in->flickAngle - 15) / 2, 0, 32 ) +
			OVA_HighlightBound( in->distance / 42, 0, 21 );
	} else if ( rail ) {
		if ( in->airborneMsec < 310 || in->height < 95 || in->distance < 460 ||
			 in->victimSpeed < 360 || in->healthBefore < 40 ) return qfalse;
		clip->kind = OVA_HIGHLIGHT_MIDAIR_RAIL;
		difficulty = 25 + OVA_HighlightBound( in->height / 10, 0, 28 ) +
			OVA_HighlightBound( in->airborneMsec / 40, 0, 20 ) +
			OVA_HighlightBound( (in->distance - 420) / 40, 0, 26 );
	} else if ( in->flightMsec < 170 || in->flightMsec > 3300 || in->distance < 220 ) {
		return qfalse;
	} else if ( in->airborneMsec >= 260 && in->height >= 80 ) {
		clip->kind = OVA_HIGHLIGHT_MIDAIR_ROCKET;
		difficulty = 38 + OVA_HighlightBound( in->airborneMsec / 35, 0, 35 ) +
			OVA_HighlightBound( in->height / 9, 0, 28 );
	} else if ( in->distance >= 870 && in->flightMsec >= 620 ) {
		clip->kind = OVA_HIGHLIGHT_LONG_ROCKET;
		difficulty = 31 + OVA_HighlightBound( (in->distance - 700) / 18, 0, 38 );
	} else {
		return qfalse;
	}
	difficulty += OVA_HighlightBound( in->victimSpeed / 15, 0, 38 ) +
		OVA_HighlightBound( in->relativeSpeed / 25, 0, 22 ) +
		OVA_HighlightBound( in->attackerSpeed / 45, 0, 15 );
	sequence = rail ? 0 : 18 + OVA_HighlightBound( in->flightMsec / 80, 0, 17 );
	if ( clip->kind == OVA_HIGHLIGHT_RAIL_FLICKSHOT )
		sequence += OVA_HighlightBound( (140 - (in->shotTime - in->flickTime)) / 5, 0, 20 );
	penalties = in->healthBefore < 40 ? 15 : 0;
	if ( in->flightMsec > 1700 ) penalties += (in->flightMsec - 1700) / 64;
	clip->score = difficulty + sequence + in->framing - penalties;

	lead = rail ? OVA_HighlightBound( 650 + in->relativeSpeed / 4, 650, 1050 ) :
		OVA_HighlightBound( 700 + in->attackerSpeed / 3 - in->flightMsec / 5, 500, 1150 );
	tail = OVA_HighlightBound( 650 + in->victimSpeed / 3, 650, 900 );
	clip->start = in->shotTime - lead - 1550;
	if ( clip->kind == OVA_HIGHLIGHT_RAIL_FLICKSHOT ) clip->start = in->flickTime - 2050;
	if ( clip->start < in->firstTime ) clip->start = in->firstTime;
	clip->impact = in->impactTime;
	clip->end = in->impactTime + tail + 520;
	if ( g_debugDamage.integer >= 2 )
		G_Printf( "OVA_HIGHLIGHT_SCORE impact=%d kind=%d difficulty=%d sequence=%d framing=%d deductions=%d "
			"total=%d required=%d lead=%d result=%s\n",
			in->impactTime, clip->kind, difficulty, sequence, in->framing, penalties, clip->score,
			OVA_HIGHLIGHT_MIN_SCORE, in->shotTime - clip->start, clip->score < OVA_HIGHLIGHT_MIN_SCORE ? "below-score" :
			in->shotTime - clip->start < 420 ? "missing-pre-roll" : "qualified" );
	return clip->score >= OVA_HIGHLIGHT_MIN_SCORE && in->shotTime - clip->start >= 420;
}

static void OVA_MeasureDoubleRail( gclient_t *client, int victim, ovaHighlightInput_t *in ) {
	int spacing;
	if ( in->healthBefore < 50 || in->distance < 280 || in->victimSpeed < 300 || in->framing < 21 ) return;
	if ( client->ovaRailFragVictim == ENTITYNUM_NONE ) {
		client->ovaRailFragVictim = victim;
		client->ovaRailFragDistance = in->distance;
		client->ovaRailFragSpeed = in->victimSpeed;
		return;
	}
	if ( client->ovaRailFragVictim == victim ) return;
	spacing = in->distance - client->ovaRailFragDistance;
	if ( spacing < 80 ) return;
	in->doubleRailScore = 94 + OVA_HighlightBound( spacing / 35, 0, 16 ) +
		OVA_HighlightBound( (client->ovaRailFragDistance - 280) / 55, 0, 15 ) +
		OVA_HighlightBound( (MIN( in->victimSpeed, client->ovaRailFragSpeed ) - 300) / 12, 0, 22 );
	if ( in->doubleRailScore < OVA_HIGHLIGHT_MIN_SCORE ) in->doubleRailScore = 0;
}

static qboolean OVA_HighlightCombat( const gentity_t *attacker ) {
	return OVA_ENABLED(OVA_MOD_HIGHLIGHT) && ovaReplayConfigured && attacker && attacker->client &&
		attacker->client->pers.connected == CON_CONNECTED && attacker->health > 0 &&
		!(attacker->r.svFlags & SVF_BOT) && !level.warmupTime && !level.intermissionQueued &&
		!level.intermissiontime && (g_gametype.integer == GT_ELIMINATION || g_gametype.integer == GT_FFA) &&
		(!G_IsElimGT() || (!level.ovaRoundCountdown && level.roundNumber == level.roundNumberStarted));
}

static int OVA_HighlightFirstTime( void ) {
	return G_IsElimGT() ? MAX( level.startTime, level.roundStartTime ) : level.startTime;
}

/* Lower tier, verified against the actual obituary by the decoder. Keep
 * strict specialty gates and never displace a qualified combat highlight. */
static void OVA_ConsiderFinish(gentity_t *target,gentity_t *attacker,int mod,int damage) {
    int start,score,travel;
    vec3_t eye,forward,bearing;
    trace_t trace;
    float facing;
    if (!target->client || target==attacker || damage<target->health || target->health<=0 ||
        target->client->ps.pm_type!=PM_NORMAL || mod<1 || mod>11 ||
        !OVA_HighlightCombat(attacker) || OnSameTeam(target,attacker)) return;
    start=MAX(OVA_HighlightFirstTime(),level.time-3300);
    if (level.time-start<600 || target->client->pers.connected!=CON_CONNECTED ||
        level.time-target->client->respawnTime<750 || level.time-target->client->lastTeleportTime<180) return;
    travel=OVA_ObservedHighlightSpeed(target->client);
    /* Exclude AFK targets and out-of-frame splash cleanups from the reserves. */
    if (travel<40 || (travel<110 && OVA_ObservedHighlightSpeed(attacker->client)<150)) return;
    VectorCopy(attacker->client->ps.origin,eye);
    eye[2]+=attacker->client->ps.viewheight;
    AngleVectors(attacker->client->ps.viewangles,forward,NULL,NULL);
    VectorSubtract(target->r.currentOrigin,eye,bearing);
    VectorNormalize(bearing);
    facing=DotProduct(bearing,forward);
    if (facing<.72f) return;
    trap_Trace(&trace,eye,vec3_origin,vec3_origin,target->r.currentOrigin,attacker->s.number,MASK_SOLID);
    if (trace.startsolid || trace.fraction<1.f) return;
    score=8+(int)(36*(facing-.72f))+MIN(22,target->health/4)+MIN(22,travel/16)
        +MIN(18,(int)VectorLength(attacker->client->ps.velocity)/22)
        +MIN(15,(int)Distance(target->r.currentOrigin,attacker->r.currentOrigin)/80);
    if(target->r.svFlags & SVF_BOT) score=MAX(1,score/3);
    trap_SetConfigstring(CS_OVA_REPLAY_HIGHLIGHT,va("%i %i %i %i %i %i %i 1 %i",
        OVA_HIGHLIGHT_FINISH,attacker->s.number,target->s.number,start,level.time,level.time+2100,score,mod));
}

static qboolean OVA_HighlightEligible( gentity_t *target, gentity_t *attacker,
		const gentity_t *source, int mod ) {
	if ( (!OVA_HighlightDirectMod( mod ) && mod != MOD_ROCKET_SPLASH) ||
		!source || target == attacker || !target->client || !OVA_HighlightCombat( attacker ) ||
		target->health <= 0 || target->client->ps.pm_type != PM_NORMAL ||
		target->client->pers.connected != CON_CONNECTED || (target->r.svFlags & SVF_BOT) ||
		OnSameTeam( target, attacker ) ) return qfalse;
	if ( mod == MOD_ROCKET || mod == MOD_ROCKET_SPLASH ) {
		return (mod == MOD_ROCKET ? source->s.eType == ET_MISSILE : source->freeAfterEvent) &&
			source->s.weapon == WP_ROCKET_LAUNCHER &&
			source->r.ownerNum == attacker->s.number && !source->missileTeleportCount &&
			source->ovaHighlightLaunchTime > 0 &&
			source->ovaHighlightLaunchTime >= attacker->client->pers.enterTime;
	}
	if ( mod == MOD_PLASMA ) return source->s.eType == ET_MISSILE && source->r.ownerNum == attacker->s.number &&
		!source->missileTeleportCount;
	return source == attacker;
}

static void OVA_PublishHighlight( int kind, const gentity_t *attacker, const gentity_t *target,
		int start, int impact, int end, int score, int metric ) {
	trap_SetConfigstring( CS_OVA_REPLAY_HIGHLIGHT, va( "%i %i %i %i %i %i %i %i",
		kind, attacker->s.number, target->s.number, start, impact, end, score, metric ) );
}

static qboolean OVA_HighlightBearing( const gentity_t *attacker, const vec3_t hit, vec3_t bearing, qboolean checkWorld ) {
	vec3_t eye, forward;
	trace_t trace;
	VectorCopy( attacker->client->ps.origin, eye );
	eye[2] += attacker->client->ps.viewheight;
	VectorSubtract( hit, eye, bearing );
	VectorNormalize( bearing );
	AngleVectors( attacker->client->ps.viewangles, forward, NULL, NULL );
	if ( DotProduct( bearing, forward ) < .94f ) return qfalse;
	if ( !checkWorld ) return qtrue;
	trap_Trace( &trace, eye, vec3_origin, vec3_origin, hit, attacker->s.number, MASK_SOLID );
	return trace.fraction == 1.f && !trace.startsolid;
}

static void OVA_RecordShotgunHighlight( const ovaShotgunTarget_t *hit ) {
	const gentity_t *target = hit->target, *attacker = hit->attacker;
	int motion, distance, start, score;
	vec3_t bearing;
	if ( target->s.eType != ET_INVISIBLE || hit->highlightHealth < 65 ||
		 hit->highlightPellets < 9 || hit->cosmeticDamage < hit->highlightHealth - GIB_HEALTH ) return;
	motion = OVA_ObservedHighlightSpeed( target->client );
	distance = (int)Distance( attacker->client->ps.origin, target->client->ps.origin );
	start = MAX( OVA_HighlightFirstTime(), level.time - 2250 );
	if ( motion < 220 || VectorLength( hit->highlightVelocity ) < 260.f ||
		 distance < 90 || distance > 320 || level.time - start < 420 ||
		 !OVA_HighlightBearing( attacker, hit->point, bearing, qtrue ) ) return;
	score = 90 + OVA_HighlightBound( (motion - 200) / 16, 0, 22 ) +
		OVA_HighlightBound( (hit->highlightPellets - 8) * 4, 0, 24 ) +
		OVA_HighlightBound( (distance - 90) / 9, 0, 20 ) +
		OVA_HighlightBound( (hit->highlightHealth - 65) / 3, 0, 16 );
	if ( g_debugDamage.integer >= 2 )
		G_Printf( "OVA_HIGHLIGHT_SHOTGUN score=%d health=%d damage=%d pellets=%d motion=%d distance=%d\n",
			score, hit->highlightHealth, hit->cosmeticDamage, hit->highlightPellets, motion, distance );
	if ( score >= OVA_HIGHLIGHT_MIN_SCORE )
		OVA_PublishHighlight( OVA_HIGHLIGHT_SHOTGUN_GIB, attacker, target, start, level.time,
			level.time + 1400, score, hit->cosmeticDamage );
}

void G_HighlightLightningPulse( gentity_t *attacker ) {
	gclient_t *client = attacker->client;
	if ( !OVA_HighlightCombat( attacker ) ) return;
	if ( !client->ovaLightning.pulses || level.time - client->ovaLightning.pulseTime > 115 ||
		 level.time - client->ovaLightning.firstPulse > 2300 ||
		 client->ovaLightning.attackerLife != client->ps.persistant[PERS_SPAWN_COUNT] ||
		 client->ovaLightning.round != OVA_HighlightFirstTime() ) {
		memset( &client->ovaLightning, 0, sizeof(client->ovaLightning) );
		client->ovaLightning.target = ENTITYNUM_NONE;
		client->ovaLightning.firstPulse = level.time;
		client->ovaLightning.attackerLife = client->ps.persistant[PERS_SPAWN_COUNT];
		client->ovaLightning.round = OVA_HighlightFirstTime();
	}
	client->ovaLightning.pulseTime = level.time;
	++client->ovaLightning.pulses;
}

static void OVA_RecordLightningHit( gentity_t *target, gentity_t *attacker, int take,
		const vec3_t targetVelocity, const vec3_t point ) {
	gclient_t *client = attacker->client;
	const int life = target->client->ps.persistant[PERS_SPAWN_COUNT];
	vec3_t bearing, travel, transverse;
	int elapsed, accuracy, motion, score, start;
	if ( take <= 0 || !point || client->ovaLightning.pulseTime != level.time ||
		 !client->ovaLightning.pulses || client->ovaLightning.lastHitPulse == client->ovaLightning.pulses ||
		 !OVA_HighlightBearing( attacker, point, bearing, take >= target->health ) ) return;
	if ( client->ovaLightning.target != target->s.number ||
		 client->ovaLightning.targetLife != life || client->ovaLightning.targetJoined != target->client->pers.enterTime ||
		 client->ovaLightning.firstHit < target->client->lastTeleportTime ) {
		client->ovaLightning.target = target->s.number;
		client->ovaLightning.targetLife = life;
		client->ovaLightning.targetJoined = target->client->pers.enterTime;
		client->ovaLightning.firstHit = level.time;
		client->ovaLightning.firstPulse = level.time;
		client->ovaLightning.pulses = 1;
		client->ovaLightning.lastHitPulse = client->ovaLightning.hits = client->ovaLightning.streak = client->ovaLightning.damage = 0;
		client->ovaLightning.startHealth = target->health;
		VectorCopy( target->client->ps.origin, client->ovaLightning.targetOrigin );
		VectorCopy( bearing, client->ovaLightning.firstBearing );
	}
	if ( client->ovaLightning.lastHitPulse + 1 != client->ovaLightning.pulses ) client->ovaLightning.streak = 0;
	client->ovaLightning.lastHitPulse = client->ovaLightning.pulses;
	++client->ovaLightning.hits;
	++client->ovaLightning.streak;
	client->ovaLightning.damage += MIN( take, target->health );
	if ( take < target->health ) return;
	elapsed = level.time - client->ovaLightning.firstHit;
	accuracy = 100 * client->ovaLightning.hits / client->ovaLightning.pulses;
	motion = OVA_ObservedHighlightSpeed( target->client );
	VectorSubtract( target->client->ps.origin, client->ovaLightning.targetOrigin, travel );
	CrossProduct( travel, client->ovaLightning.firstBearing, transverse );
	start = MAX( client->ovaLightning.round, client->ovaLightning.firstHit - 470 );
	if ( client->ovaLightning.startHealth < 65 || client->ovaLightning.damage < 65 ||
		 elapsed < 620 || client->ovaLightning.hits < 12 || client->ovaLightning.streak < 7 ||
		 accuracy < 76 || motion < 210 || VectorLength( targetVelocity ) < 240.f ||
		 VectorLength( transverse ) < 46.f || client->ovaLightning.firstHit - start < 360 ) {
		if ( g_debugDamage.integer >= 2 )
			G_Printf( "OVA_HIGHLIGHT_LG rejected hits=%d pulses=%d streak=%d elapsed=%d health=%d damage=%d motion=%d transverse=%d\n",
				client->ovaLightning.hits, client->ovaLightning.pulses, client->ovaLightning.streak, elapsed,
				client->ovaLightning.startHealth, client->ovaLightning.damage, motion, (int)VectorLength( transverse ) );
		return;
	}
	score = 82 + (accuracy - 76) + OVA_HighlightBound( elapsed / 85, 0, 24 ) +
		OVA_HighlightBound( (motion - 200) / 13, 0, 24 ) +
		OVA_HighlightBound( (int)VectorLength( transverse ) / 14, 0, 22 );
	if ( g_debugDamage.integer >= 2 )
		G_Printf( "OVA_HIGHLIGHT_LG score=%d hits=%d pulses=%d elapsed=%d accuracy=%d motion=%d transverse=%d\n",
			score, client->ovaLightning.hits, client->ovaLightning.pulses, elapsed, accuracy, motion,
			(int)VectorLength( transverse ) );
	if ( score >= OVA_HIGHLIGHT_MIN_SCORE )
		OVA_PublishHighlight( OVA_HIGHLIGHT_LIGHTNING_TRACKING, attacker, target, start, level.time,
			level.time + 740, score, accuracy );
}

static void OVA_PublishCombatHighlight( int kind, const gentity_t *attacker, const gentity_t *target,
		int start, int action, int score, int metric, int mod ) {
	start = MAX( start, OVA_HighlightFirstTime() );
	if ( action - start < 360 || level.time - start > 6600 || score < OVA_HIGHLIGHT_MIN_SCORE ||
		 level.time > 2147483647 - 1400 ) return;
	if ( g_debugDamage.integer >= 2 )
		G_Printf( "OVA_HIGHLIGHT_COMBAT kind=%d attacker=%d victim=%d mod=%d score=%d metric=%d start=%d impact=%d end=%d\n",
			kind, attacker->s.number, target->s.number, mod, score, metric, start, level.time, level.time + 1400 );
	trap_SetConfigstring( CS_OVA_REPLAY_HIGHLIGHT, va( "%i %i %i %i %i %i %i %i %i",
		kind, attacker->s.number, target->s.number, start, level.time, level.time + 1400,
		MIN( score, OVA_HIGHLIGHT_MAX_SCORE ), MIN( metric, 65535 ), mod ) );
}

static qboolean OVA_HighlightAirborne( const gclient_t *client, int duration ) {
	return client->ps.groundEntityNum == ENTITYNUM_NONE && client->lastGroundTime > 0 &&
		level.time - client->lastGroundTime >= duration;
}

static void OVA_ObserveRocketImpulse( gentity_t *attacker, const vec3_t impulse ) {
	gclient_t *client = attacker->client;
	const qboolean jump = impulse[2] > 260 && client->ps.groundEntityNum != ENTITYNUM_NONE;
	const float x = client->ps.velocity[0], y = client->ps.velocity[1];
	const float dx = x + impulse[0], dy = y + impulse[1];
	qboolean boost;
	if ( !OVA_HighlightCombat( attacker ) ) return;
	boost = sqrt( dx * dx + dy * dy ) - sqrt( x * x + y * y ) >= 145.f;
	if ( !jump && !boost ) return;
	if ( !client->ovaHighlightBoost.last || level.time - client->ovaHighlightBoost.last > 1450 ||
		 level.time - client->ovaHighlightBoost.first > 3000 ||
		 client->ovaHighlightBoost.life != client->ps.persistant[PERS_SPAWN_COUNT] ||
		 client->ovaHighlightBoost.round != OVA_HighlightFirstTime() ||
		 client->ovaHighlightBoost.teleport != client->lastTeleportTime ) {
		memset( &client->ovaHighlightBoost, 0, sizeof(client->ovaHighlightBoost) );
		client->ovaHighlightBoost.first = level.time;
		client->ovaHighlightBoost.round = OVA_HighlightFirstTime();
		client->ovaHighlightBoost.life = client->ps.persistant[PERS_SPAWN_COUNT];
		client->ovaHighlightBoost.teleport = client->lastTeleportTime;
	}
	if ( level.time == client->ovaHighlightBoost.last ) return;
	client->ovaHighlightBoost.last = level.time;
	if ( jump ) client->ovaHighlightBoost.jump = level.time;
	if ( boost ) ++client->ovaHighlightBoost.boosts;
}

static void OVA_ObserveHighlightChain( gentity_t *attacker, const gentity_t *target, int mod, int quality ) {
	gclient_t *client = attacker->client;
	int i, remaining = 0, opponents = 0;
	if ( !client->ovaHighlightChain.count || level.time - client->ovaHighlightChain.last > 1750 ||
		 level.time - client->ovaHighlightChain.first > 4100 ||
		 client->ovaHighlightChain.life != client->ps.persistant[PERS_SPAWN_COUNT] ||
		 client->ovaHighlightChain.round != OVA_HighlightFirstTime() ||
		 client->ovaHighlightChain.teleport != client->lastTeleportTime ) {
		memset( &client->ovaHighlightChain, 0, sizeof(client->ovaHighlightChain) );
		client->ovaHighlightChain.first = level.time;
		client->ovaHighlightChain.round = OVA_HighlightFirstTime();
		client->ovaHighlightChain.life = client->ps.persistant[PERS_SPAWN_COUNT];
		client->ovaHighlightChain.teleport = client->lastTeleportTime;
	}
	if ( client->ovaHighlightChain.count >= 3 ) return;
	for ( i = 0; i < client->ovaHighlightChain.count; ++i )
		if ( client->ovaHighlightChain.victims[i] == target->s.number ) return;
	if ( !client->ovaHighlightChain.count && G_IsElimGT() &&
		 TeamLivingCount( -1, client->sess.sessionTeam ) == 1 )
		client->ovaHighlightChain.openingEnemies = TeamLivingCount( -1, target->client->sess.sessionTeam );
	client->ovaHighlightChain.victims[client->ovaHighlightChain.count++] = target->s.number;
	client->ovaHighlightChain.last = level.time;
	client->ovaHighlightChain.quality += quality;
	if ( client->ovaHighlightChain.openingEnemies >= 2 ) {
		remaining = TeamLivingCount( -1, client->sess.sessionTeam );
		opponents = TeamLivingCount( -1, target->client->sess.sessionTeam );
	}
	if ( remaining == 1 && opponents == 1 && client->ovaHighlightChain.count >= 2 )
		OVA_PublishCombatHighlight( OVA_HIGHLIGHT_CLUTCH, attacker, target,
			client->ovaHighlightChain.first - 720, client->ovaHighlightChain.first,
			111 + MIN( 28, client->ovaHighlightChain.quality / 3 ) + (attacker->health <= 35 ? 8 : 0),
			client->ovaHighlightChain.count, mod );
	else if ( client->ovaHighlightChain.count == 3 )
		OVA_PublishCombatHighlight( OVA_HIGHLIGHT_MULTIKILL, attacker, target,
			client->ovaHighlightChain.first - 660, client->ovaHighlightChain.first,
			96 + MIN( 22, client->ovaHighlightChain.quality / 4 ), client->ovaHighlightChain.count, mod );
}

static void OVA_ObserveHighlightDamage( gentity_t *attacker, gentity_t *target, int mod,
		int take, const vec3_t velocity, const vec3_t point ) {
	gclient_t *client = attacker->client;
	const int weapon = G_WeaponForMOD( mod );
	const int round = OVA_HighlightFirstTime();
	const int life = client->ps.persistant[PERS_SPAWN_COUNT];
	const int targetLife = target->client->ps.persistant[PERS_SPAWN_COUNT];
	int observed, speed, travel, duration, quality;
	vec3_t bearing, transverse;
	const qboolean sameFight = client->ovaHighlightHit.time && client->ovaHighlightHit.target == target->s.number &&
		client->ovaHighlightHit.targetLife == targetLife && client->ovaHighlightHit.targetJoined == target->client->pers.enterTime &&
		client->ovaHighlightHit.time >= target->client->lastTeleportTime && client->ovaHighlightHit.round == round &&
		client->ovaHighlightHit.life == life && client->ovaHighlightHit.teleport == client->lastTeleportTime;
	if ( take <= 0 || weapon <= WP_NONE ) return;
	if ( take < target->health ) {
		if ( sameFight && client->ovaHighlightHit.weapon == weapon &&
			 level.time - client->ovaHighlightHit.time <= 380 && level.time - client->ovaHighlightHit.start <= 1350 ) {
			client->ovaHighlightHit.time = level.time;
			client->ovaHighlightHit.damage = MIN( 300, client->ovaHighlightHit.damage + take );
			client->ovaHighlightHit.airborne &= OVA_HighlightAirborne( target->client, 180 );
			return;
		}
		client->ovaHighlightHit.start = level.time;
		client->ovaHighlightHit.time = level.time;
		client->ovaHighlightHit.round = round;
		client->ovaHighlightHit.life = life;
		client->ovaHighlightHit.teleport = client->lastTeleportTime;
		client->ovaHighlightHit.target = target->s.number;
		client->ovaHighlightHit.targetLife = targetLife;
		client->ovaHighlightHit.targetJoined = target->client->pers.enterTime;
		client->ovaHighlightHit.damage = take;
		client->ovaHighlightHit.weapon = weapon;
		client->ovaHighlightHit.airborne = OVA_HighlightAirborne( target->client, 180 );
		return;
	}
	if ( !point || target->health < 23 || !OVA_HighlightBearing( attacker, point, bearing, qtrue ) ) return;
	observed = OVA_ObservedHighlightSpeed( target->client );
	if ( observed < 195 || VectorLength( velocity ) < 245.f ) return;
	if ( target->health >= 45 )
		OVA_ObserveHighlightChain( attacker, target, mod, MIN( 30, observed / 24 + (target->health - 45) / 5 ) );
	speed = (int)VectorLength( client->ps.velocity );
	if ( speed >= 850 && target->health >= 45 ) {
		travel = OVA_ObservedHighlightSpeed( client );
		CrossProduct( client->ps.velocity, bearing, transverse );
		if ( travel >= 740 && VectorLength( transverse ) >= 355.f )
			OVA_PublishCombatHighlight( OVA_HIGHLIGHT_HIGH_SPEED, attacker, target,
				level.time - 710, level.time,
				103 + MIN( 28, (travel - 740) / 27 ) + MIN( 15, (observed - 195) / 25 ), travel, mod );
	}
	duration = level.time - client->ovaHighlightBoost.last;
	if ( client->ovaHighlightBoost.last && duration >= 120 && duration <= 1650 &&
		 client->ovaHighlightBoost.life == life && client->ovaHighlightBoost.round == round &&
		 client->ovaHighlightBoost.teleport == client->lastTeleportTime && target->health >= 45 ) {
		if ( client->ovaHighlightBoost.boosts >= 2 && speed >= 760 && OVA_ObservedHighlightSpeed( client ) >= 660 )
			OVA_PublishCombatHighlight( OVA_HIGHLIGHT_REBOOST_COMBO, attacker, target,
				client->ovaHighlightBoost.first - 430, client->ovaHighlightBoost.first,
				113 + MIN( 27, (speed - 760) / 22 ), client->ovaHighlightBoost.boosts, mod );
		duration = level.time - client->ovaHighlightBoost.jump;
		if ( client->ovaHighlightBoost.jump && duration >= 160 && duration <= 1400 &&
			 OVA_HighlightAirborne( client, 150 ) && speed >= 440 )
			OVA_PublishCombatHighlight( OVA_HIGHLIGHT_ROCKETJUMP_COMBO, attacker, target,
				client->ovaHighlightBoost.jump - 540, client->ovaHighlightBoost.jump,
				104 + MIN( 27, (speed - 440) / 28 ) + MIN( 14, observed / 35 ), speed, mod );
	}
	duration = level.time - client->ovaHighlightHit.time;
	if ( !sameFight || duration < 120 || duration > 1260 ||
		 client->ovaHighlightHit.damage + target->health < 75 ) return;
	quality = MIN( 19, (observed - 195) / 17 ) + MIN( 22, client->ovaHighlightHit.damage / 5 );
	if ( client->ovaHighlightHit.weapon != weapon && client->ovaHighlightHit.damage >= 28 )
		OVA_PublishCombatHighlight( OVA_HIGHLIGHT_WEAPON_COMBO, attacker, target,
			client->ovaHighlightHit.start - 600, client->ovaHighlightHit.start,
			94 + quality, client->ovaHighlightHit.damage + target->health, mod );
	if ( client->ovaHighlightHit.airborne &&
		 OVA_HighlightAirborne( target->client, level.time - client->ovaHighlightHit.start + 170 ) )
		OVA_PublishCombatHighlight( OVA_HIGHLIGHT_MIDAIR_COMBO, attacker, target,
			client->ovaHighlightHit.start - 650, client->ovaHighlightHit.start,
			105 + quality, client->ovaHighlightHit.damage + target->health, mod );
}

static void OVA_HighlightPair( gclient_t *client, int victim, qboolean rail, int projectile,
		const ovaHighlightInput_t *in, ovaHighlight_t *clip ) {
	const int previous = rail ? 0 : 1;
	const int life = client->ps.persistant[PERS_SPAWN_COUNT];
	const int kind = clip->kind;
	const int individualScore = clip->score;
	const int individualStart = kind ? clip->start : MAX( in->firstTime, in->shotTime - 2230 );
	int pairKind, pairScore;
	if ( !kind && (!rail || in->healthBefore < 50 || in->distance < 280 ||
		 in->victimSpeed < 300 || in->framing < 21) ) return;
	if ( in->shotTime - individualStart < 420 || in->impactTime > 2147483647 - 1400 ) return;
	if ( rail ) {
		pairKind = kind == OVA_HIGHLIGHT_RAIL_FLICKSHOT &&
			client->ovaHighlightFrags[previous].kind == OVA_HIGHLIGHT_RAIL_FLICKSHOT ?
			OVA_HIGHLIGHT_MULTI_FLICKSHOT : OVA_HIGHLIGHT_DOUBLE_RAIL;
		if ( pairKind == OVA_HIGHLIGHT_MULTI_FLICKSHOT ) {
			pairScore = MAX( individualScore, client->ovaHighlightFrags[previous].score ) + 18;
		} else {
			/* Two ordinary aligned rails should not outrank an exceptional flick. */
			pairScore = 101 + OVA_HighlightBound( (in->victimSpeed - 300) / 21, 0, 16 ) +
				OVA_HighlightBound( (in->distance - 280) / 95, 0, 12 );
		}
	} else {
		pairKind = kind == OVA_HIGHLIGHT_MIDAIR_ROCKET &&
			client->ovaHighlightFrags[previous].kind == OVA_HIGHLIGHT_MIDAIR_ROCKET ?
			OVA_HIGHLIGHT_DOUBLE_MIDAIR_ROCKET : OVA_HIGHLIGHT_DOUBLE_ROCKET;
		pairScore = MAX( individualScore, client->ovaHighlightFrags[previous].score ) +
			(pairKind == OVA_HIGHLIGHT_DOUBLE_MIDAIR_ROCKET ? 24 : 14);
	}
	if ( client->ovaHighlightFrags[previous].impact > 0 &&
		 client->ovaHighlightFrags[previous].firstTime == in->firstTime &&
		 client->ovaHighlightFrags[previous].life == life &&
		 client->ovaHighlightFrags[previous].teleport == client->lastTeleportTime &&
		 client->ovaHighlightFrags[previous].victim != victim &&
		 in->shotTime > client->ovaHighlightFrags[previous].shot &&
		 in->impactTime - client->ovaHighlightFrags[previous].impact >= 120 &&
		 in->impactTime - client->ovaHighlightFrags[previous].impact <= OVA_HighlightPairWindow( pairKind ) &&
		 in->impactTime + 1400 - client->ovaHighlightFrags[previous].start <= 7800 &&
		 pairScore > clip->score ) {
		clip->kind = pairKind;
		clip->score = MIN( pairScore, OVA_HIGHLIGHT_MAX_SCORE );
		clip->start = client->ovaHighlightFrags[previous].start;
		clip->impact = in->impactTime;
		clip->end = in->impactTime + 1400;
	}
	if ( in->shotTime == client->ovaHighlightFrags[previous].shot ) return;
	client->ovaHighlightFrags[previous].firstTime = in->firstTime;
	client->ovaHighlightFrags[previous].life = life;
	client->ovaHighlightFrags[previous].teleport = client->lastTeleportTime;
	client->ovaHighlightFrags[previous].victim = victim;
	client->ovaHighlightFrags[previous].start = individualStart;
	client->ovaHighlightFrags[previous].shot = in->shotTime;
	client->ovaHighlightFrags[previous].impact = in->impactTime;
	client->ovaHighlightFrags[previous].score = individualScore;
	client->ovaHighlightFrags[previous].kind = kind;
	client->ovaHighlightFrags[previous].projectile = projectile;
}

static void OVA_RecordRocketSplashPair( gentity_t *target, gentity_t *attacker, const gentity_t *source,
		int take, const vec3_t velocity ) {
	const gclient_t *client = attacker->client;
	const int first = 1; /* Direct rocket observations use the second weapon slot. */
	vec3_t bearing;
	int score;
	if ( take < 55 || target->health < 50 || take < target->health ||
		 client->ovaHighlightFrags[first].impact != level.time ||
		 client->ovaHighlightFrags[first].shot != source->ovaHighlightLaunchTime ||
		 client->ovaHighlightFrags[first].projectile != source->s.number ||
		 client->ovaHighlightFrags[first].victim == target->s.number ||
		 (client->ovaHighlightFrags[first].kind != OVA_HIGHLIGHT_LONG_ROCKET &&
		  client->ovaHighlightFrags[first].kind != OVA_HIGHLIGHT_MIDAIR_ROCKET) ||
		 VectorLength( velocity ) < 280.f || OVA_ObservedHighlightSpeed( target->client ) < 210 ||
		 !OVA_HighlightBearing( attacker, target->r.currentOrigin, bearing, qtrue ) ||
		 level.time > 2147483647 - 1400 ) return;
	score = MIN( OVA_HIGHLIGHT_MAX_SCORE, client->ovaHighlightFrags[first].score + 12 );
	if ( g_debugDamage.integer >= 2 )
		G_Printf( "OVA_HIGHLIGHT_ROCKET_PAIR score=%d projectile=%d splash=%d victim=%d\n",
			score, source->s.number, take, target->s.number );
	trap_SetConfigstring( CS_OVA_REPLAY_HIGHLIGHT, va( "%i %i %i %i %i %i %i 2 %i",
		OVA_HIGHLIGHT_DOUBLE_ROCKET, attacker->s.number, target->s.number,
		client->ovaHighlightFrags[first].start, level.time, level.time + 1400, score, OVA_HIGHLIGHT_ROCKET_SPLASH_MOD ) );
}

static void OVA_RecordHighlight( gentity_t *target, gentity_t *attacker, gentity_t *source,
		int mod, int damage, const vec3_t targetVelocity, const vec3_t impactPoint ) {
	const qboolean rail = mod == MOD_RAILGUN;
	ovaHighlightInput_t in;
	ovaHighlight_t clip;
	vec3_t relative, eye, forward, sight;
	trace_t trace;
	float facing;

	if ( damage < target->health ) return;
	in.shotTime = rail ? level.time : source->ovaHighlightLaunchTime;
	in.impactTime = level.time;
	in.firstTime = OVA_HighlightFirstTime();
	in.flightMsec = in.impactTime - in.shotTime;
	in.distance = (int)Distance( target->client->ps.origin,
		rail ? attacker->client->ps.origin : source->s.pos.trBase );
	in.victimSpeed = (int)VectorLength( targetVelocity );
	in.observedSpeed = OVA_ObservedHighlightSpeed( target->client );
	if ( in.observedSpeed < 160 ) {
		if ( g_debugDamage.integer >= 2 )
			G_Printf( "OVA_HIGHLIGHT_REJECT impact=%d attacker=%d victim=%d mod=%d reason=target-travel "
				"reported=%d observed=%d required=160\n",
				in.impactTime, attacker->s.number, target->s.number, mod, in.victimSpeed, in.observedSpeed );
		return;
	}
	in.attackerSpeed = (int)VectorLength( attacker->client->ps.velocity );
	VectorSubtract( targetVelocity, attacker->client->ps.velocity, relative );
	in.relativeSpeed = (int)VectorLength( relative );
	in.healthBefore = target->health;
	in.height = in.airborneMsec = in.flickAngle = in.flickTime = in.doubleRailScore = 0;
	/* Use the match-time eye and the target actually used by the hit trace.
	 * Rail can hit a rewound target, whereas the floor test uses its current pose. */
	VectorCopy( attacker->client->ps.origin, eye );
	eye[2] += attacker->client->ps.viewheight;
	AngleVectors( attacker->client->ps.viewangles, forward, NULL, NULL );
	VectorSubtract( rail && impactPoint ? impactPoint : target->r.currentOrigin, eye, sight );
	VectorNormalize( sight );
	facing = DotProduct( forward, sight );
	if ( facing < 0.7f ) return;
	trap_Trace( &trace, eye, vec3_origin, vec3_origin, rail && impactPoint ? impactPoint : target->r.currentOrigin,
		attacker->s.number, MASK_SOLID );
	if ( trace.fraction < 1.f ) return;
	in.framing = 12 + OVA_HighlightBound( (int)((facing - 0.7f) * 40.f), 0, 12 );
	if ( target->client->ps.groundEntityNum == ENTITYNUM_NONE && target->client->lastGroundTime > 0 ) {
		in.airborneMsec = level.time - target->client->lastGroundTime;
		if ( in.airborneMsec >= 260 ) {
			vec3_t below;
			VectorCopy( target->client->ps.origin, below );
			below[2] -= 384;
			trap_Trace( &trace, target->client->ps.origin, vec3_origin, vec3_origin,
				below, target->s.number, MASK_SOLID );
			if ( !trace.startsolid ) in.height = (int)(384.f * trace.fraction);
		}
	}
	if ( rail ) {
		OVA_MeasureRailFlick( attacker->client, sight, &in );
		OVA_MeasureDoubleRail( attacker->client, target->s.number, &in );
	}
	if ( !OVA_ScoreHighlight( &in, rail, &clip ) ) memset( &clip, 0, sizeof(clip) );
	OVA_HighlightPair( attacker->client, target->s.number, rail, source->s.number, &in, &clip );
	if ( !clip.kind ) return;
	if ( g_debugDamage.integer >= 2 )
		G_Printf( "OVA_HIGHLIGHT_CANDIDATE kind=%d score=%d attacker=%d victim=%d start=%d impact=%d end=%d "
			"distance=%d victimSpeed=%d observedSpeed=%d relativeSpeed=%d attackerSpeed=%d health=%d air=%d height=%d framing=%d flick=%d\n",
			clip.kind, clip.score, attacker->s.number, target->s.number, clip.start, clip.impact, clip.end,
			in.distance, in.victimSpeed, in.observedSpeed, in.relativeSpeed, in.attackerSpeed, in.healthBefore, in.airborneMsec,
			in.height, in.framing, in.flickAngle );
	OVA_PublishHighlight( clip.kind, attacker, target, clip.start, clip.impact, clip.end, clip.score,
		clip.kind == OVA_HIGHLIGHT_RAIL_FLICKSHOT ? in.flickAngle :
		(OVA_HighlightPairWindow( clip.kind ) ? 2 : MIN( in.distance, 65535 )) );
}
