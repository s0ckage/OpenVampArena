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
// cg_draw.c -- draw all of the graphical elements during
// active (after loading) gameplay

#include "cg_local.h"
#include "../qcommon/ova_runtime119_player_palette.h"
#include "ova_phasea_mvp_presentation.inc"
#include "ova_phasea_crosshair_scale.h"
/* OPENVAMPARENA_RUNTIME37_HUD
 *
 * Virtual canvas: 640x480.  The black/white guide boxes from the supplied
 * layout are NOT rendered.  They are only spacing boundaries.
 *
 * Normal HUD is white. BLUE/RED colors are reserved for TAB scoreboard.
 */
typedef struct {
	int valid;
	int client;
	int team;
	int damage;
	int weapon;
	int accuracy;
} ovaRoundStat_t;

static int ovaHudStateTime = 0;
static int ovaHudServerTime = 0;
static int ovaHudRoundStart = 0;
static int ovaHudRoundSeconds = 150;
static int ovaHudTimerPhase=0,ovaHudTimerRemaining=0;
static int ovaHudRedAlive = 0;
static int ovaHudBlueAlive = 0;
static int ovaHudRoundNumber = 0;
static int ovaHudRedScore = 0;
static int ovaHudBlueScore = 0;

static ovaRoundStat_t ovaRoundStats[MAX_CLIENTS];
static int ovaRoundStatsTime = 0;

static const vec4_t ovaWhite = { 1.0f, 1.0f, 1.0f, 1.0f };
static const vec4_t ovaBlue  = { 0.08f, 0.18f, 1.0f, 1.0f };
static const vec4_t ovaRed   = { 1.0f, 0.08f, 0.08f, 1.0f };
/* Permanent live HUD only; event/scoreboard colors retain their own opacity. */
static const vec4_t ovaHudWhite={1,1,1,.75f};
static const vec4_t ovaHudRed={1,.08f,.08f,.75f};
static const vec4_t ovaHudBlue={.08f,.18f,1,.75f};

static int OVA_HudAtoi( const char *s ) {
	int sign;
	int value;

	sign = 1;
	value = 0;
	if ( !s ) return 0;
	if ( *s == '-' ) {
		sign = -1;
		s++;
	}
	while ( *s >= '0' && *s <= '9' ) {
		value = value * 10 + ( *s - '0' );
		s++;
	}
	return value * sign;
}

#include "ova_runtime119_hud_health.h"

static void OVA_DrawPlayerPortrait(float x,float y,float w,float h,int clientNum,qboolean scoreboard);
static void OVA_DrawOwnPortrait(float x,float y,float w,float h,int clientNum);
void OVA_RegisterHudAssets(void) { /* The shared atlas supplies infinity. */ }
/* Static HUD uses the accepted 16:9 dimensions. World-space POI retains
 * its existing full-viewport projection coordinates. */
static float OVA_HudWidthScale(void) {
    float aspect;
    if(cgs.glconfig.vidWidth<=0 || cgs.glconfig.vidHeight<=0)return 1.0f;
    aspect=(float)cgs.glconfig.vidWidth/cgs.glconfig.vidHeight;
    return aspect>16.0f/9.0f?(16.0f/9.0f)/aspect:1.0f;
}
static float OVA_HudX(float x) {return 320.0f+(x-320.0f)*OVA_HudWidthScale();}
static void OVA_HudRect(float x,float y,float w,float h,const vec4_t color) {
    CG_FillRect(OVA_HudX(x),y,w*OVA_HudWidthScale(),h,color);
}
static void OVA_DrawHudInfinity(float anchor,float y) {
    float offset=CG_OVADisplayInkMid('0',32)-CG_OVADisplayInkMid(8734,25.6f);
    int align=CG_HudTextAlignment(OVA_HUD_AMMO);
    CG_OVADisplayString(OVA_HudX(anchor),y+offset,"\xe2\x88\x9e",ovaHudWhite,25.6f,32*OVA_HudWidthScale(),align==1?0:align==2?1:2);
}

static void OVA_DrawText( int x, int y, const char *text, const vec4_t color,
	int charWidth, int charHeight, int maxChars ) {
    float scale=OVA_HudWidthScale();
    if(charHeight>=20 && charWidth>=14 && (!maxChars || CG_DrawStrlen(text)<=maxChars) &&
       CG_OVADisplayString(OVA_HudX(x),y,text,color,charHeight,CG_DrawStrlen(text)*charWidth*scale,0))return;
    if(scale==1.0f) {
        CG_DrawStringExt(x,y,text,color,qtrue,qtrue,charWidth,charHeight,maxChars);
    } else {
        CG_DrawStringExtFloat(OVA_HudX(x),y,text,color,qtrue,qtrue,charWidth*scale,charHeight,maxChars);
    }
}

static void OVA_DrawTextRight( int x, int y, const char *text, const vec4_t color,
	int charWidth, int charHeight, int maxChars ) {
	int chars;
	int width;

	chars = CG_DrawStrlen( text );
	if ( maxChars > 0 && chars > maxChars ) chars = maxChars;
	width = chars * charWidth;
    if(charHeight>=20 && charWidth>=14 && (!maxChars || CG_DrawStrlen(text)<=maxChars) &&
       CG_OVADisplayString(OVA_HudX(x),y,text,color,charHeight,width*OVA_HudWidthScale(),2))return;
	OVA_DrawText( x - width, y, text, color, charWidth, charHeight, maxChars );
}

static void OVA_DrawTextCenter( int x, int y, const char *text, const vec4_t color,
	int charWidth, int charHeight, int maxChars ) {
	int chars;
	int width;

	chars = CG_DrawStrlen( text );
	if ( maxChars > 0 && chars > maxChars ) chars = maxChars;
	width = chars * charWidth;
    if(charHeight>=20 && charWidth>=14 && (!maxChars || CG_DrawStrlen(text)<=maxChars) &&
       CG_OVADisplayString(OVA_HudX(x),y,text,color,charHeight,width*OVA_HudWidthScale(),1))return;
	OVA_DrawText( x - width / 2, y, text, color, charWidth, charHeight, maxChars );
}

static const char *OVA_WeaponShortName( int weapon ) {
	switch ( weapon ) {
	case WP_GAUNTLET: return "G";
	case WP_MACHINEGUN: return "MG";
	case WP_SHOTGUN: return "SG";
	case WP_GRENADE_LAUNCHER: return "GL";
	case WP_ROCKET_LAUNCHER: return "RL";
	case WP_LIGHTNING: return "LG";
	case WP_RAILGUN: return "RG";
	case WP_PLASMAGUN: return "PG";
	case WP_BFG: return "BFG";
#ifdef MISSIONPACK
	case WP_NAILGUN: return "NG";
	case WP_PROX_LAUNCHER: return "PL";
	case WP_CHAINGUN: return "CG";
#endif
	default: return "-";
	}
}

void OVA_ParseHudState( void ) {
	ovaHudServerTime = OVA_HudAtoi( CG_Argv(1) );
	ovaHudRoundStart = OVA_HudAtoi( CG_Argv(2) );
	ovaHudRoundSeconds = OVA_HudAtoi( CG_Argv(3) );
	ovaHudRedAlive = OVA_HudAtoi( CG_Argv(4) );
	ovaHudBlueAlive = OVA_HudAtoi( CG_Argv(5) );
	ovaHudRoundNumber = OVA_HudAtoi( CG_Argv(6) );
	ovaHudRedScore = OVA_HudAtoi( CG_Argv(7) );
	ovaHudBlueScore = OVA_HudAtoi( CG_Argv(8) );
    /* Missing fields from an older server hide the new timer safely. */
    ovaHudTimerPhase=trap_Argc()>=11?OVA_HudAtoi(CG_Argv(9)):0;
    ovaHudTimerRemaining=trap_Argc()>=11?OVA_HudAtoi(CG_Argv(10)):0;
	ovaHudStateTime = cg.time;
}

void OVA_ParseRoundStats( void ) {
	int argc;
	int arg;
	int i;

	for ( i = 0; i < MAX_CLIENTS; i++ ) ovaRoundStats[i].valid = 0;

	argc = trap_Argc();
	arg = 1;
	while ( arg + 4 < argc ) {
		int client;

		client = OVA_HudAtoi( CG_Argv(arg) );
		if ( client >= 0 && client < MAX_CLIENTS ) {
			ovaRoundStats[client].valid = 1;
			ovaRoundStats[client].client = client;
			ovaRoundStats[client].team = OVA_HudAtoi( CG_Argv(arg + 1) );
			ovaRoundStats[client].damage = OVA_HudAtoi( CG_Argv(arg + 2) );
			ovaRoundStats[client].weapon = OVA_HudAtoi( CG_Argv(arg + 3) );
			ovaRoundStats[client].accuracy = OVA_HudAtoi( CG_Argv(arg + 4) );
		}
		arg += 5;
	}
	ovaRoundStatsTime = cg.time;
}

static void OVA_DrawAliveCounts(int redAlive, int blueAlive, int sample) {
    static int cachedRed, cachedBlue;
    static float cachedXScale, cachedYScale;
    static ovaHudGlyphRun_t vs, red, blue;
    if (!vs.count || cachedRed != redAlive || cachedBlue != blueAlive ||
        cachedXScale != cgs.screenXScale || cachedYScale != cgs.screenYScale) {
        float leftInk, rightInk, vsLeft, vsRight, vsX, gap;
        char left[12], right[12];
        cachedRed = redAlive;
        cachedBlue = blueAlive;
        cachedXScale = cgs.screenXScale;
        cachedYScale = cgs.screenYScale;
        Com_sprintf(left,sizeof(left),"%i",cachedRed);
        Com_sprintf(right,sizeof(right),"%i",cachedBlue);
        /* Preserve equal visible gaps even when the two digit widths differ. */
        gap = 10 * OVA_HudWidthScale();
        CG_OVADisplayInkBounds("vs",12,&vsLeft,&vsRight);
        vsX = 320 - (vsLeft + vsRight) * .5f;
        CG_PrepareHudGlyphRun(&vs,"vs",vsX,12,12,qtrue);
        CG_OVADisplayInkBounds(left,24,&leftInk,&rightInk);
        CG_PrepareHudGlyphRun(&red,left,vsX+vsLeft-gap-rightInk,6,24,qtrue);
        CG_OVADisplayInkBounds(right,24,&leftInk,&rightInk);
        CG_PrepareHudGlyphRun(&blue,right,vsX+vsRight+gap-leftInk,6,24,qtrue);
    }
    if (sample >= 0) {
        if (sample==OVA_HUD_ALIVE)CG_DrawPreparedHudGlyphRun(&vs,ovaHudWhite);
        if (sample==OVA_HUD_ALIVE_RED)CG_DrawPreparedHudGlyphRun(&red,ovaHudRed);
        if (sample==OVA_HUD_ALIVE_BLUE)CG_DrawPreparedHudGlyphRun(&blue,ovaHudBlue);
        return;
    }
    if (CG_HudBegin(OVA_HUD_ALIVE)) {
        CG_DrawPreparedHudGlyphRun(&vs,ovaHudWhite);CG_HudEnd();
    }
    if (CG_HudBegin(OVA_HUD_ALIVE_RED)) {
        CG_DrawPreparedHudGlyphRun(&red,ovaHudRed);CG_HudEnd();
    }
    if (CG_HudBegin(OVA_HUD_ALIVE_BLUE)) {
        CG_DrawPreparedHudGlyphRun(&blue,ovaHudBlue);CG_HudEnd();
    }
}

/* Use fresh server counts and hide the counter from free spectators. */
static void OVA_DrawAliveCounter(void) {
    int team;
    if (!cg.snap || !BG_IsElimTeamGT(cgs.gametype) || cg.showScores ||
        cg.predictedPlayerState.pm_type == PM_INTERMISSION ||
        !ovaHudStateTime || cg.time - ovaHudStateTime > 2000) return;
    team = cgs.clientinfo[cg.clientNum].team;
    if (team != TEAM_RED && team != TEAM_BLUE) team = cg.snap->ps.persistant[PERS_TEAM];
    if (team == TEAM_RED || team == TEAM_BLUE) OVA_DrawAliveCounts(ovaHudRedAlive, ovaHudBlueAlive, -1);
}

static void OVA_DrawTeamScores(void) {
    int redScore, blueScore;
    if (!cg_drawTeamScores.integer || !cg.snap || !BG_IsElimTeamGT(cgs.gametype) ||
        cg.showScores || cg.predictedPlayerState.pm_type == PM_INTERMISSION)
        return;
    if (ovaHudStateTime && cg.time - ovaHudStateTime <= 2000) {
        redScore = ovaHudRedScore;
        blueScore = ovaHudBlueScore;
    } else {
        redScore = cgs.scores1;
        blueScore = cgs.scores2;
    }
    if (redScore == SCORE_NOT_PRESENT || blueScore == SCORE_NOT_PRESENT)
        return;
    CG_DrawHudRoundScores(OVA_HudX(284), OVA_HudX(356), redScore, blueScore, ovaHudRed, ovaHudBlue);
}

/* Same server-time domain as snapshots. Pause is a server phase, never
 * inferred from local frame rate or a wall clock. Expired telemetry is hidden. */
static void OVA_DrawRoundSeconds(int seconds) {
    static int cachedSeconds = -1;
    static float cachedXScale, cachedYScale;
    static ovaHudGlyphRun_t run;
    if (!run.count || seconds != cachedSeconds ||
        cachedXScale != cgs.screenXScale || cachedYScale != cgs.screenYScale) {
        float left, right;
        char text[40];
        cachedSeconds = seconds;
        cachedXScale = cgs.screenXScale;
        cachedYScale = cgs.screenYScale;
        Com_sprintf(text,sizeof(text),"%02i:%02i",seconds/60,seconds%60);
        CG_OVADisplayInkBounds(text,12,&left,&right);
        CG_PrepareHudGlyphRun(&run,text,320-(left+right)*.5f,38,12,qtrue);
    }
    CG_DrawPreparedHudGlyphRun(&run,ovaHudWhite);
}

static void OVA_DrawRoundTimer(void) {
    int remaining = ovaHudTimerRemaining;
    if (!cg.snap || !BG_IsElimTeamGT(cgs.gametype) || cg.warmup || cg.showScores ||
        cg.predictedPlayerState.pm_type == PM_INTERMISSION || !ovaHudStateTime ||
        cg.time - ovaHudStateTime > 2000 || ovaHudTimerPhase != 2 || remaining < 0) return;
    if (cg.time > ovaHudServerTime) remaining -= cg.time - ovaHudServerTime;
    OVA_DrawRoundSeconds((MAX(0, remaining) + 999) / 1000);
}

/* Race presentation only: authoritative times, predicted planar speed.
 * Reuse the shared HUD font; no cvar writes, registrations or file access. */
static void OVA_DrawSpeedometer(void) {
    int speed;float amount;char text[32];
    const float *velocity=cg.predictedPlayerState.velocity;
    vec4_t ink={1,1,1,.75f};
    if(cg_speedometer.integer<=0 || !cg.snap || cg.showScores || cg.scoreBoardShowing ||
       cg.predictedPlayerState.pm_type==PM_INTERMISSION ||
       cg.snap->ps.pm_type==PM_SPECTATOR)return;
    speed=(int)sqrt(velocity[0]*velocity[0]+velocity[1]*velocity[1]);
    if(cg_speedometer.integer>=2) {
        amount=speed/2000.0f;if(amount>1)amount=1;
        /* Number remains uncapped; bar has the existing 2000-unit range. */
        if(speed>0)OVA_HudRect(272,300,96*amount,3,ink);
    }
    Com_sprintf(text,sizeof(text),"%i",speed);
    OVA_DrawTextCenter(320,309,text,ink,8,12,0);
}

static void OVA_DrawRaceHud(void) {
    int elapsed,best,hasteRemaining;
    char text[64];

    if(cgs.gametype!=GT_RACE || !cg.snap || !cg.ovaRaceValid ||
       cg.showScores || cg.scoreBoardShowing ||
       cg.snap->ps.pm_type==PM_SPECTATOR ||
       cg.predictedPlayerState.pm_type==PM_INTERMISSION)return;
    elapsed=cg.ovaRaceActive?cg.time-cg.ovaRaceStart:cg.ovaRaceTime;
    if(elapsed<0)elapsed=0;
    best=cg.ovaRaceBest;if(best<0)best=0;
    if(best)Com_sprintf(text,sizeof(text),"BEST %02i:%02i.%03i",
        best/60000,(best/1000)%60,best%1000);
    else Q_strncpyz(text,"BEST --:--.---",sizeof(text));
    OVA_DrawTextCenter(320,12,text,ovaHudWhite,8,12,0);
    Com_sprintf(text,sizeof(text),"%02i:%02i.%03i",
        elapsed/60000,(elapsed/1000)%60,elapsed%1000);
    OVA_DrawTextCenter(320,30,text,ovaHudWhite,14,20,0);
    hasteRemaining=cg.predictedPlayerState.powerups[PW_HASTE]-cg.time;
    if(hasteRemaining>0) {
        Com_sprintf(text,sizeof(text),"HASTE %iS",(hasteRemaining+999)/1000);
        OVA_DrawTextCenter(320,57,text,ovaHudWhite,8,12,0);
    }
}


/* Existing health origin/typeface preserved. Cache numeric text/layout only
 * when actual stats or viewport change; no new font, cvar, parsing or network. */
static void OVA_DrawAlignedStat(int element,float anchor,float y,const char *text,
                                const vec4_t color,float width,float height,int original) {
    int align=CG_HudTextAlignment(element);
    if(!align)align=original;
    if(align==3)OVA_DrawTextRight(anchor,y,text,color,width,height,8);
    else if(align==2)OVA_DrawTextCenter(anchor,y,text,color,width,height,8);
    else OVA_DrawText(anchor,y,text,color,width,height,8);
}
static float OVA_DrawHealthPopups(const ovaHealthPopup_t *popups, unsigned count, unsigned next, int now,
        float anchor, char sign, const char *colorToken, const vec3_t fallback,
        float duration, float size, float travel, float alpha, int mode, float ceiling) {
    const float originY = 437 - size;
    float nextY = originY, top = SCREEN_HEIGHT + 200;
    vec4_t color;
    qboolean haveColor = qfalse;
    unsigned i;

    if (!alpha) return top;
    CG_HudClearTint();

    /* Start each new loss at Health and keep closely spaced hits legible. */
    for (i = 0; i < count; i++) {
        const unsigned slot = (next + count - 1 - i) % count;
        const int age = now - popups[slot].time;
        float progress, y;
        char text[16];

        if (!popups[slot].amount || age < 0 || age >= duration) continue;
        if (!haveColor) {
            if (!OVA_ColorFromToken(colorToken, qfalse, color)) VectorCopy(fallback, color);
            haveColor = qtrue;
        }
        progress = age / duration;
        if (mode == 2) {
            unsigned seed = (unsigned)popups[slot].time * 1664525u + slot * 1013904223u;
            float arc = (72.0f + travel * 1.35f) * (0.9f + .02f * ((seed >> 8) % 11));
            y = originY - arc * 4.0f * progress * (1.0f - progress);
            color[3] = alpha * Com_Clamp(0, 1, (1.0f - progress) * 2.5f);
        } else {
            y = originY - travel * progress;
            color[3] = alpha * (1 - progress);
        }
        y = MIN(y, MIN(nextY, ceiling - size));
        nextY = y - size - 2;
        top = MIN(top, y);
        Com_sprintf(text, sizeof(text), "%c%d", sign, popups[slot].amount);
        OVA_DrawAlignedStat(OVA_HUD_HEALTH, anchor, y, text, color, size * .75f, size, 1);
    }
    return top;
}

void CG_DrawHudHealthFeedback(qboolean preview) {
    static const vec3_t red = {1, .19f, .19f}, green = {.33f, 1, .4f};
    static const ovaHealthPopup_t sampleDamage = {24, 0}, sampleHeal = {12, 0};
    const int now = preview ? 0 : cg.time;
    const float opacity = CG_HudElementOpacity(OVA_HUD_HEALTH);
    const float damageSize = Com_Clamp(8, 40, cg_receivedDamageSize.value);
    const float healSize = Com_Clamp(8, 40, cg_vampHealSize.value);
    const qboolean drawDamage = cg_receivedDamage.integer && cg_receivedDamageAlpha.value > 0;
    float damageTop = SCREEN_HEIGHT + 200;

    if (drawDamage)
        damageTop = OVA_DrawHealthPopups(preview ? &sampleDamage : cg.ovaHealthLoss,
            preview ? 1 : sizeof(cg.ovaHealthLoss) / sizeof(cg.ovaHealthLoss[0]), preview ? 1 : cg.ovaHealthLossNext, now,
            362, '-', cg_receivedDamageColor.string, red,
            Com_Clamp(150, 2000, cg_receivedDamageDuration.value), damageSize,
            Com_Clamp(0, 120, cg_receivedDamageTravel.value), opacity * Com_Clamp(0, 1, cg_receivedDamageAlpha.value),
            cg_receivedDamage.integer, damageTop);
    if (cg_vampHeal.integer)
        OVA_DrawHealthPopups(preview ? &sampleHeal : cg.ovaVampHeal,
            preview ? 1 : sizeof(cg.ovaVampHeal) / sizeof(cg.ovaVampHeal[0]), preview ? 1 : cg.ovaVampHealNext, now,
            362, '+', cg_vampHealColor.string, green, Com_Clamp(150, 2000, cg_vampHealDuration.value), healSize,
            Com_Clamp(0, 120, cg_vampHealTravel.value), opacity * Com_Clamp(0, 1, cg_vampHealAlpha.value),
            cg_vampHeal.integer, damageTop - 4);
}

static void OVA_DrawHealth(int health) {
    static int cachedHealth=-1;
    static char healthText[16];
    vec4_t healthColor;
    if(health!=cachedHealth) {
        Com_sprintf(healthText,sizeof(healthText),"%i",health);
        cachedHealth=health;
    }
    OVA_HudHealthColor(health,.75f,healthColor);
    CG_HudHealthColor(health,healthColor);
    OVA_DrawAlignedStat(OVA_HUD_HEALTH,362,441,healthText,healthColor,28,34,1);
}

static void OVA_DrawArmor(int armor) {
    static int cachedArmor=-1;
    static int layoutWidth=-1,layoutHeight=-1,armorX;
    static char armorText[16];
    if(armor<=0)return;
    if(armor!=cachedArmor) {
        Com_sprintf(armorText,sizeof(armorText),"%i",armor);
        cachedArmor=armor;
    }
    if(layoutWidth!=cgs.glconfig.vidWidth ||
       layoutHeight!=cgs.glconfig.vidHeight) {
        float scale=OVA_HudWidthScale();
        const float limit=84*scale;
        float width=CG_OVADisplayTextWidth("125",34);
        if(width<0 || width>limit)width=limit;
        armorX=362+(int)ceil(width/scale)+12;
        layoutWidth=cgs.glconfig.vidWidth;
        layoutHeight=cgs.glconfig.vidHeight;
    }
    OVA_DrawAlignedStat(OVA_HUD_ARMOR,armorX,441,armorText,ovaHudWhite,28,34,1);
}

#define OVA_HUD_DRAW(element, call) do { \
    if (CG_HudBegin(element)) { call; CG_HudEnd(); } \
} while (0)

static void OVA_DrawMainHud( void ) {
	int health;
	int ammo;
	int weapon;
	int countdown;
	char text[128];

	if ( !cg.snap ) return;
	if ( cg.showScores ) return;
	if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR ) return;
	if ( cg.predictedPlayerState.pm_type == PM_INTERMISSION ) return;

	health = cg.snap->ps.stats[STAT_HEALTH];
	if ( health < 0 ) health = 0;

	weapon = cg.snap->ps.weapon;
	ammo = 0;
	if ( weapon >= 0 && weapon < WP_NUM_WEAPONS )
		ammo = cg.snap->ps.ammo[weapon];

    for(countdown=0;countdown<4;countdown++){
    switch(CG_HudStatAt(countdown)){
    case OVA_HUD_HEALTH:
    OVA_HUD_DRAW(OVA_HUD_HEALTH, OVA_DrawHealth(health); CG_DrawHudHealthFeedback(qfalse));
    break;
    case OVA_HUD_ARMOR:
    OVA_HUD_DRAW(OVA_HUD_ARMOR, OVA_DrawArmor(cg.snap->ps.stats[STAT_ARMOR]));
    break;
    case OVA_HUD_AMMO:
    if (CG_HudBegin(OVA_HUD_AMMO)) {
        if (ammo < 0 || (weapon != WP_GRENADE_LAUNCHER && ammo >= 999)) {
            OVA_DrawHudInfinity(278, 443);
        } else {
            Com_sprintf(text, sizeof(text), "%i", ammo);
            OVA_DrawAlignedStat(OVA_HUD_AMMO,278,443,text,ovaHudWhite,26,32,3);
        }
        CG_HudEnd();
    }
    break;
    case OVA_HUD_PORTRAIT:
    OVA_HUD_DRAW(OVA_HUD_PORTRAIT, OVA_DrawOwnPortrait(299.2f, 432.4f, 41.6f, 41.6f, cg.snap->ps.clientNum));

    break;
    }
    }
    /* OVA elimination uses the cue-driven round notice. */
    if (cg_showPreRound.integer && cgs.gametype != GT_ELIMINATION && BG_IsElimTeamGT(cgs.gametype) &&
        cg.warmup == 0 && cgs.roundStartTime > 0 && CG_HudBegin(OVA_HUD_NOTICE)) {
        int ms = cgs.roundStartTime - cg.time;
        if (ms > 0 && ms <= 3000) {
            countdown = (ms + 999) / 1000;
            Com_sprintf(text, sizeof(text), "%i", countdown);
            OVA_DrawTextCenter(320, 82, text, ovaWhite, 24, 30, 4);
        } else if (ms <= 0 && ms > -850) {
            OVA_DrawTextCenter(320, 82, "FIGHT", ovaWhite, 18, 25, 5);
        }
        CG_HudEnd();
    }
}

static int OVA_FindRoundStat( int client ) {
	if ( client < 0 || client >= MAX_CLIENTS ) return -1;
	if ( !ovaRoundStats[client].valid ) return -1;
	return client;
}

static void OVA_DrawRoundStats( void ) {
	int i;
	int blueRow;
	int redRow;
	int bestBlue;
	int bestRed;
	int bestBlueDmg;
	int bestRedDmg;
	char name[OVA_NAME_PLAIN_CAPACITY];
	char line[128];

	if ( ovaRoundStatsTime <= 0 ) return;
	if ( cg.time - ovaRoundStatsTime > 8000 ) return;
	if ( cg.showScores ) return;
	if ( cg.predictedPlayerState.pm_type == PM_INTERMISSION ) return;

	bestBlue = -1;
	bestRed = -1;
	bestBlueDmg = -1;
	bestRedDmg = -1;

	for ( i = 0; i < MAX_CLIENTS; i++ ) {
		if ( !ovaRoundStats[i].valid ) continue;
		if ( ovaRoundStats[i].team == TEAM_BLUE && ovaRoundStats[i].damage > bestBlueDmg ) {
			bestBlueDmg = ovaRoundStats[i].damage;
			bestBlue = i;
		}
		if ( ovaRoundStats[i].team == TEAM_RED && ovaRoundStats[i].damage > bestRedDmg ) {
			bestRedDmg = ovaRoundStats[i].damage;
			bestRed = i;
		}
	}

	OVA_DrawTextCenter( 320, 128, "ROUND STATS", ovaWhite, 12, 16, 20 );
	OVA_DrawText( 48, 152, "TEAM BLUE", ovaWhite, 10, 14, 16 );
	OVA_DrawText( 344, 152, "TEAM RED", ovaWhite, 10, 14, 16 );

	blueRow = 0;
	redRow = 0;

	/* Use current scoreboard order when available so player ranking remains familiar. */
	for ( i = 0; i < cg.numScores; i++ ) {
		score_t *sp;
		int client;
		int statIndex;
		int x;
		int y;
		int bold;

		sp = &cg.scores[i];
		client = sp->client;
		statIndex = OVA_FindRoundStat( client );
		if ( statIndex < 0 ) continue;

		if ( ovaRoundStats[statIndex].team == TEAM_BLUE ) {
			if ( blueRow >= 8 ) continue;
			x = 48;
			y = 174 + blueRow * 18;
			blueRow++;
			bold = ( client == bestBlue );
		} else if ( ovaRoundStats[statIndex].team == TEAM_RED ) {
			if ( redRow >= 8 ) continue;
			x = 344;
			y = 174 + redRow * 18;
			redRow++;
			bold = ( client == bestRed );
		} else {
			continue;
		}

        {int used=CG_FitName(name,sizeof(name),cgs.clientinfo[client].ovaPlainName,12,qtrue);
         while(used++<12)Q_strcat(name,sizeof(name)," ");}
        Com_sprintf(line,sizeof(line),"%s %4i DMG  %-3s %3i%%",
			name,
			ovaRoundStats[statIndex].damage,
			OVA_WeaponShortName( ovaRoundStats[statIndex].weapon ),
			ovaRoundStats[statIndex].accuracy );

		OVA_DrawText( x, y, line, ovaWhite, 8, 12, 31 );
		if ( bold )
			OVA_DrawText( x + 1, y, line, ovaWhite, 8, 12, 31 );
	}
}

#include "ova_runtime119_player_portrait.inc"

/* First use of a head's OpenGL draw state can stall the presentation thread.
 * Submit the same static head that the scoreboard draws, before the opaque
 * loading background. Client registration already owns its model and skin. */
void CG_PrepareScoreboardPortraits(void) {
    int i, j, viewFlags = 0;
    char renderer[32];
    trap_Cvar_VariableStringBuffer("cl_renderer", renderer, sizeof(renderer));
    if (!Q_stricmp(renderer, "opengl")) {
        viewFlags = RDF_OVA_LOADING_PORTRAIT;
    } else if (Q_stricmp(renderer, "opengl2")) {
        return;
    }

    for (i = 0; i < MAX_CLIENTS; ++i) {
        const clientInfo_t *ci = &cgs.clientinfo[i];
        if (!ci->infoValid || !ci->ovaPortraitModel) continue;
        for (j = 0; j < i; ++j) {
            const clientInfo_t *prior = &cgs.clientinfo[j];
            if (prior->infoValid && prior->ovaPortraitModel == ci->ovaPortraitModel &&
                prior->ovaPortraitSkin == ci->ovaPortraitSkin) break;
        }
        if (j == i) OVA_RenderPlayerPortrait(20, 180, 16, 16, i, qfalse, viewFlags);
    }
}
static void OVA_ScoreText(float x,float y,const char *text,const float *ink,float height,float width,int align);
static void OVA_ScoreHeader(void);
typedef enum { OVA_PANEL_ROUND, OVA_PANEL_MATCH, OVA_PANEL_RANK } ovaPanelPhase_t;
static float OVA_PanelEntrance( int start );
static void OVA_PanelHeader( const char *title, int start, ovaPanelPhase_t phase );
static void OVA_MvpBar(float x,float y,float w,float h,const float *ink);
static void OVA_DrawRoundMvpWeapons(int slot);
static void OVA_ScoreWrapName(float x,float y,const char *name,float firstWidth,float width,const float *ink,int maxLines);
#include "ova_beta090_mvp_model.inc"
static void OVA097_RowName(float,float,const char *,const float *,float,float);
static void OVA_DrawScoreFooter(const float *,const float *);
static void OVA097_RowText(float,float,const char *,const float *,float,float,qboolean);
#include "ova_0975_score_clock.inc"
static void OVA_RaceScoreTime(char *text,int size,int time) {
    if(time>0)Com_sprintf(text,size,"%02i:%02i.%03i",time/60000,(time/1000)%60,time%1000);
    else Q_strncpyz(text,"--:--.---",size);
}
/* One existing scoreboard, two real server datasets: connected racers' PBs
 * and the persisted route Top8. No invented per-player last/CP/rating fields. */
static int OVA_RaceNameBytes(const unsigned char *s) {
    int n,i;
    if(*s<128)return 1;
    n=*s>=194 && *s<=223?2:*s>=224 && *s<=239?3:*s>=240 && *s<=244?4:1;
    for(i=1;i<n;i++)if(!s[i] || (s[i]&192)!=128)return 1;
    return n;
}
static void OVA_ScoreWrapName(float x,float y,const char *name,float firstWidth,float width,const float *ink,int maxLines) {
    const unsigned char *cursor=(const unsigned char*)name;
    char line[MAX_STRING_CHARS],active[3]={0,0,0};int row,length,bytes;
    float available,measured;
    /* Bounded14-unit lines fit the original capital/descender geometry. The
     * first line reserves room for its real time, all next lines use width.
     * Max producer names31bytes / accepted record names63bytes fit without
     * cutting glyphs, collapsing font contours or scrolling horizontally. */
    for(row=0;row<MAX(1,MIN(7,maxLines)) && *cursor;row++) {
        Q_strncpyz(line,active,sizeof(line));length=strlen(line);
        available=row?width:firstWidth;
        while(*cursor) {
            if(Q_IsColorString((const char*)cursor)) {
                line[length++]=active[0]=*cursor++;line[length++]=active[1]=*cursor++;
                line[length]=0;continue;
            }
            bytes=OVA_RaceNameBytes(cursor);
            if(length+bytes>=(int)sizeof(line))break;
            memcpy(line+length,cursor,bytes);line[length+bytes]=0;
            measured=CG_OVADisplayTextWidth(line,11);
            if(measured>=0)measured/=OVA_HudWidthScale();
            else measured=CG_DrawStrlen(line)*5.5f;
            if(measured>available){line[length]=0;break;}
            length+=bytes;cursor+=bytes;
        }
        OVA_ScoreText(x,y+row*14,line,ink,11,available,0);
    }
}
static qboolean OVA_DrawRaceScoreboard(void) {
    int i,client,y,shownPlayers=0,shownRecords=0;char time[32],name[128],label[64];
    vec4_t plate={.012f,.012f,.016f,.80f},stripe[2]={{.078f,.078f,.086f,.88f},{.098f,.098f,.11f,.88f}};
    vec4_t self={.20f,.13f,.16f,.94f},heading={.16f,.16f,.172f,.94f},muted={.714f,.714f,.737f,1};
    if(cgs.gametype!=GT_RACE || (!cg.showScores && cg.predictedPlayerState.pm_type!=PM_INTERMISSION))return qfalse;
    if(cg.scoresRequestTime+1000<cg.time){cg.scoresRequestTime=cg.time;trap_SendClientCommand("score");}
    trap_OVA_HudTransform(.90f, 32 * cgs.screenXScale, 6 * cgs.screenYScale);
    OVA_ScoreHeader();
    OVA_HudRect(16,108,260,30,heading);OVA_HudRect(288,108,336,30,heading);
    OVA_ScoreText(24,111,"RACE PLAYERS",ovaWhite,13,244,0);
    OVA_ScoreText(268,125,"PERSONAL BEST",muted,11,244,2);
    OVA_ScoreText(296,111,"TOP 8 MAP RECORDS",ovaWhite,13,320,0);
    Com_sprintf(label,sizeof(label),"ROUTE %i",cg.ovaRaceTopRoute+1);
    OVA_ScoreText(616,125,label,muted,11,320,2);
    OVA_HudRect(16,140,260,208,plate);OVA_HudRect(288,140,336,208,plate);
    for(i=0;i<8;i++) {
        y=140+i*26;
        if(i<cg.ovaRacePlayerCount) {
            client=cg.ovaRacePlayers[i];
            if(client>=0 && client<MAX_CLIENTS && cgs.clientinfo[client].infoValid) {
                OVA_HudRect(16,y,260,25,client==cg.clientNum?self:stripe[i&1]);
                if(client==cg.clientNum)OVA_HudRect(16,y,1,25,ovaWhite);
                CG_DrawPreparedName(OVA_HudX(24),y+8,&cgs.clientinfo[client].ovaPreparedName,ovaWhite,
                    16*.46f*OVA_HudWidthScale(),16,(int)(132/(16*.46f)));
                OVA_RaceScoreTime(time,sizeof(time),cg.ovaRacePlayerBest[i]);
                OVA097_RowText(268,y+8,time,ovaWhite,16,104,qtrue);shownPlayers++;
            }
        }
        if(i<cg.ovaRaceTopCount && cg.ovaRaceTopTime[i]>0) {
            OVA_HudRect(288,y,336,25,stripe[i&1]);
            Com_sprintf(name,sizeof(name),"%i. %s",i+1,cg.ovaRaceTopNames[i]);
            OVA097_RowName(296,y+8,name,ovaWhite,208,16);
            OVA_RaceScoreTime(time,sizeof(time),cg.ovaRaceTopTime[i]);
            OVA097_RowText(616,y+8,time,ovaWhite,16,104,qtrue);shownRecords++;
        }
    }
    if(!shownPlayers)OVA_ScoreText(24,150,cg.ovaRacePlayerCount?"PLAYERS LOADING":"NO RACERS",muted,11,244,0);
    if(!shownRecords)OVA_ScoreText(296,150,cg.ovaRaceTopCount?"RECORDS LOADING":"NO MAP RECORDS",muted,11,320,0);
    OVA_DrawScoreFooter(heading,muted);
    OVA975_DrawScoreClock(muted);
    trap_OVA_HudTransform(0, 0, 0);
    return qtrue;
}

#include "ova_runtime119_scoreboard.inc"


#ifdef MISSIONPACK
#include "../ui/ui_shared.h"

// used for scoreboard
extern displayContextDef_t cgDC;
menuDef_t *menuScoreboard = NULL;
#else
int drawTeamOverlayModificationCount = -1;
#endif

int sortedTeamPlayers[TEAM_MAXOVERLAY];
int	numSortedTeamPlayers;

char systemChat[256];
char teamChat1[256];
char teamChat2[256];

static float CG_DrawPickupItem( float y );
void CG_GetScoreColor(int team, float *color);

#ifdef MISSIONPACK

int CG_Text_Width(const char *text, float scale, int limit) {
  int count,len;
	float out;
	glyphInfo_t *glyph;
	float useScale;
// FIXME: see ui_main.c, same problem
//	const unsigned char *s = text;
	const char *s = text;
	fontInfo_t *font = &cgDC.Assets.textFont;
	if (scale <= cg_smallFont.value) {
		font = &cgDC.Assets.smallFont;
	} else if (scale > cg_bigFont.value) {
		font = &cgDC.Assets.bigFont;
	}
	useScale = scale * font->glyphScale;
  out = 0;
  if (text) {
    len = strlen(text);
		if (limit > 0 && len > limit) {
			len = limit;
		}
		count = 0;
		while (s && *s && count < len) {
			if ( Q_IsColorString(s) ) {
				s += 2;
				continue;
			} else {
				glyph = &font->glyphs[(int)*s]; // TTimo: FIXME: getting nasty warnings without the cast, hopefully this doesn't break the VM build
				out += glyph->xSkip;
				s++;
				count++;
			}
    }
  }
  return out * useScale;
}

int CG_Text_Height(const char *text, float scale, int limit) {
  int len, count;
	float max;
	glyphInfo_t *glyph;
	float useScale;
// TTimo: FIXME
//	const unsigned char *s = text;
	const char *s = text;
	fontInfo_t *font = &cgDC.Assets.textFont;
	if (scale <= cg_smallFont.value) {
		font = &cgDC.Assets.smallFont;
	} else if (scale > cg_bigFont.value) {
		font = &cgDC.Assets.bigFont;
	}
	useScale = scale * font->glyphScale;
  max = 0;
  if (text) {
    len = strlen(text);
		if (limit > 0 && len > limit) {
			len = limit;
		}
		count = 0;
		while (s && *s && count < len) {
			if ( Q_IsColorString(s) ) {
				s += 2;
				continue;
			} else {
				glyph = &font->glyphs[(int)*s]; // TTimo: FIXME: getting nasty warnings without the cast, hopefully this doesn't break the VM build
	      if (max < glyph->height) {
		      max = glyph->height;
			  }
				s++;
				count++;
			}
    }
  }
  return max * useScale;
}

void CG_Text_PaintChar(float x, float y, float width, float height, float scale, float s, float t, float s2, float t2, qhandle_t hShader) {
  float w, h;
  w = width * scale;
  h = height * scale;
  CG_AdjustFrom640( &x, &y, &w, &h );
  trap_R_DrawStretchPic( x, y, w, h, s, t, s2, t2, hShader );
}

void CG_Text_Paint(float x, float y, float scale, vec4_t color, const char *text, float adjust, int limit, int style) {
  int len, count;
	vec4_t newColor;
	glyphInfo_t *glyph;
	float useScale;
	fontInfo_t *font = &cgDC.Assets.textFont;
	if (scale <= cg_smallFont.value) {
		font = &cgDC.Assets.smallFont;
	} else if (scale > cg_bigFont.value) {
		font = &cgDC.Assets.bigFont;
	}
	useScale = scale * font->glyphScale;
  if (text) {
// TTimo: FIXME
//		const unsigned char *s = text;
		const char *s = text;
		trap_R_SetColor( color );
		memcpy(&newColor[0], &color[0], sizeof(vec4_t));
    len = strlen(text);
		if (limit > 0 && len > limit) {
			len = limit;
		}
		count = 0;
		while (s && *s && count < len) {
			glyph = &font->glyphs[(int)*s]; // TTimo: FIXME: getting nasty warnings without the cast, hopefully this doesn't break the VM build
      //int yadj = Assets.textFont.glyphs[text[i]].bottom + Assets.textFont.glyphs[text[i]].top;
      //float yadj = scale * (Assets.textFont.glyphs[text[i]].imageHeight - Assets.textFont.glyphs[text[i]].height);
			if ( Q_IsColorString( s ) ) {
				memcpy( newColor, g_color_table[ColorIndex(*(s+1))], sizeof( newColor ) );
				newColor[3] = color[3];
				trap_R_SetColor( newColor );
				s += 2;
				continue;
			} else {
				float yadj = useScale * glyph->top;
				if (style == ITEM_TEXTSTYLE_SHADOWED || style == ITEM_TEXTSTYLE_SHADOWEDMORE) {
					int ofs = style == ITEM_TEXTSTYLE_SHADOWED ? 1 : 2;
					colorBlack[3] = newColor[3];
					trap_R_SetColor( colorBlack );
					CG_Text_PaintChar(x + ofs, y - yadj + ofs, 
														glyph->imageWidth,
														glyph->imageHeight,
														useScale, 
														glyph->s,
														glyph->t,
														glyph->s2,
														glyph->t2,
														glyph->glyph);
					colorBlack[3] = 1.0;
					trap_R_SetColor( newColor );
				}
				CG_Text_PaintChar(x, y - yadj, 
													glyph->imageWidth,
													glyph->imageHeight,
													useScale, 
													glyph->s,
													glyph->t,
													glyph->s2,
													glyph->t2,
													glyph->glyph);
				// CG_DrawPic(x, y - yadj, scale * cgDC.Assets.textFont.glyphs[text[i]].imageWidth, scale * cgDC.Assets.textFont.glyphs[text[i]].imageHeight, cgDC.Assets.textFont.glyphs[text[i]].glyph);
				x += (glyph->xSkip * useScale) + adjust;
				s++;
				count++;
			}
    }
	  trap_R_SetColor( NULL );
  }
}


#endif

#ifndef MISSIONPACK

static void CG_DrawFieldFloat (float x, float y, int width, int value, qboolean centered, float char_width, float char_height) {
	char	num[16], *ptr;
	int		l;
	int		frame;

	if ( width < 1 ) {
		return;
	}

	// draw number string
	if ( width > 5 ) {
		width = 5;
	}

	switch ( width ) {
	case 1:
		value = value > 9 ? 9 : value;
		value = value < 0 ? 0 : value;
		break;
	case 2:
		value = value > 99 ? 99 : value;
		value = value < -9 ? -9 : value;
		break;
	case 3:
		value = value > 999 ? 999 : value;
		value = value < -99 ? -99 : value;
		break;
	case 4:
		value = value > 9999 ? 9999 : value;
		value = value < -999 ? -999 : value;
		break;
	}

	Com_sprintf (num, sizeof(num), "%i", value);
	l = strlen(num);
	if (l > width)
		l = width;
	if (centered) {
		x -= char_width*(l/2.0);
		if (l % 2 == 1) {
			x -= char_width/2.0;
		} 
	} else {
		x += char_width*(width - l);
	}

	ptr = num;
	while (*ptr && l)
	{
		if (*ptr == '-')
			frame = STAT_MINUS;
		else
			frame = *ptr -'0';

		CG_DrawPic( x,y, char_width, char_height, cgs.media.numberShaders[frame] );
		x += char_width;
		ptr++;
		l--;
	}
}
/*
==============
CG_DrawField

Draws large numbers for status bar and powerups
==============
*/
static void CG_DrawField (int x, int y, int width, int value, qboolean centered, int char_width, int char_height) {
	CG_DrawFieldFloat(x, y, width, value, centered, char_width, char_height);
}
#endif // MISSIONPACK

/*
================
CG_Draw3DModel

================
*/
void CG_Draw3DModel( float x, float y, float w, float h, qhandle_t model, qhandle_t skin, vec3_t origin, vec3_t angles ) {
	refdef_t		refdef;
	refEntity_t		ent;

	if ( !cg_draw3dIcons.integer || !cg_drawIcons.integer ) {
		return;
	}

	CG_AdjustFrom640( &x, &y, &w, &h );

	memset( &refdef, 0, sizeof( refdef ) );

	memset( &ent, 0, sizeof( ent ) );
	AnglesToAxis( angles, ent.axis );
	VectorCopy( origin, ent.origin );
	ent.hModel = model;
	ent.customSkin = skin;
	ent.renderfx = RF_NOSHADOW;		// no stencil shadows

	refdef.rdflags = RDF_NOWORLDMODEL;

	AxisClear( refdef.viewaxis );

	refdef.fov_x = 30;
	refdef.fov_y = 30;

	refdef.x = x;
	refdef.y = y;
	refdef.width = w;
	refdef.height = h;

	refdef.time = cg.time;

	trap_R_ClearScene();
	trap_R_AddRefEntityToScene( &ent );
	trap_R_RenderScene( &refdef );
}

/*
================
CG_Draw3DHead

================
*/
void CG_Draw3DHead( float x, float y, float w, float h, qhandle_t model, qhandle_t skin, vec3_t origin, vec3_t angles, clientInfo_t *ci) {
	refdef_t		refdef;
	refEntity_t		ent;
	qboolean autoHeadColors = qfalse;

	if ( !cg_draw3dIcons.integer || !cg_drawIcons.integer ) {
		return;
	}

	CG_AdjustFrom640( &x, &y, &w, &h );

	memset( &refdef, 0, sizeof( refdef ) );

	memset( &ent, 0, sizeof( ent ) );
	AnglesToAxis( angles, ent.axis );
	VectorCopy( origin, ent.origin );
	ent.hModel = model;
	ent.customSkin = skin;
	ent.renderfx = RF_NOSHADOW;		// no stencil shadows

	if ((ci->forcedBrightModel || (cgs.ratFlags & (RAT_BRIGHTSHELL | RAT_BRIGHTOUTLINE) 
					&& (cg_brightShells.integer || cg_brightOutline.integer) 
					&& (cgs.gametype != GT_FFA || cgs.ratFlags & RAT_ALLOWFORCEDMODELS)))
			&& ci->team != TEAM_SPECTATOR &&
			( (cg_teamHeadColorAuto.integer && ci->team == cg.snap->ps.persistant[PERS_TEAM])
			  || (cg_enemyHeadColorAuto.integer && ci->team != cg.snap->ps.persistant[PERS_TEAM])
			)) {
		CG_PlayerAutoHeadColor(ci, ent.shaderRGBA);
		autoHeadColors = qtrue;
	} else {
		CG_PlayerGetColors(ci, qfalse, MCIDX_HEAD, ent.shaderRGBA);
	}

	refdef.rdflags = RDF_NOWORLDMODEL;

	AxisClear( refdef.viewaxis );

	refdef.fov_x = 30;
	refdef.fov_y = 30;

	refdef.x = x;
	refdef.y = y;
	refdef.width = w;
	refdef.height = h;

	refdef.time = cg.time;

	trap_R_ClearScene();
	trap_R_AddRefEntityToScene( &ent );
	if (!ci->forcedBrightModel) {
		if (cgs.ratFlags & RAT_BRIGHTSHELL && cg_brightShells.integer) {
			ent.shaderRGBA[3] = CG_GetBrightShellAlpha();
			if (cg_brightShells.integer == 2) {
				ent.customShader = cgs.media.brightShellFlat;
			} else {
				ent.customShader = (autoHeadColors || cg_brightShells.integer == 3) ? 
					cgs.media.brightShellBlend : cgs.media.brightShell;
			}
			trap_R_AddRefEntityToScene( &ent );
		} else if (cgs.ratFlags & RAT_BRIGHTOUTLINE && cg_brightOutline.integer) {
			ent.shaderRGBA[3] = CG_GetBrightOutlineAlpha();
			ent.customShader = (autoHeadColors || cg_brightOutline.integer == 2) ? 
				cgs.media.brightOutlineSmallBlend : cgs.media.brightOutlineSmall;
			trap_R_AddRefEntityToScene( &ent );
		}
	}
	trap_R_RenderScene( &refdef );
}

/*
================
CG_DrawHead

Used for both the status bar and the scoreboard
================
*/
void CG_DrawHead( float x, float y, float w, float h, int clientNum, vec3_t headAngles ) {
	clipHandle_t	cm;
	clientInfo_t	*ci;
	float			len;
	vec3_t			origin;
	vec3_t			mins, maxs;

	ci = &cgs.clientinfo[ clientNum ];

	if ( cg_draw3dIcons.integer ) {
		cm = ci->headModel;
		if ( !cm ) {
			return;
		}

		// offset the origin y and z to center the head
		trap_R_ModelBounds( cm, mins, maxs );

		origin[2] = -0.5 * ( mins[2] + maxs[2] );
		origin[1] = 0.5 * ( mins[1] + maxs[1] );

		// calculate distance so the head nearly fills the box
		// assume heads are taller than wide
		len = 0.7 * ( maxs[2] - mins[2] );		
		origin[0] = len / 0.268;	// len / tan( fov/2 )

		// allow per-model tweaking
		VectorAdd( origin, ci->headOffset, origin );

		CG_Draw3DHead( x, y, w, h, ci->headModel, ci->headSkin, origin, headAngles, ci );
	} else if ( cg_drawIcons.integer ) {
		CG_DrawPic( x, y, w, h, ci->modelIcon );
	}

	// if they are deferred, draw a cross out
	if ( ci->deferred ) {
		CG_DrawPic( x, y, w, h, cgs.media.deferShader );
	}
}

/*
================
CG_DrawFlagModel

Used for both the status bar and the scoreboard
================
*/
void CG_DrawFlagModel( float x, float y, float w, float h, int team, qboolean force2D ) {
	qhandle_t		cm;
	float			len;
	vec3_t			origin, angles;
	vec3_t			mins, maxs;
	qhandle_t		handle;

	if ( !force2D && cg_draw3dIcons.integer ) {

		VectorClear( angles );

		cm = cgs.media.redFlagModel;

		// offset the origin y and z to center the flag
		trap_R_ModelBounds( cm, mins, maxs );

		origin[2] = -0.5 * ( mins[2] + maxs[2] );
		origin[1] = 0.5 * ( mins[1] + maxs[1] );

		// calculate distance so the flag nearly fills the box
		// assume heads are taller than wide
		len = 0.5 * ( maxs[2] - mins[2] );		
		origin[0] = len / 0.268;	// len / tan( fov/2 )

		angles[YAW] = 60 * sin( cg.time / 2000.0 );;

		if( team == TEAM_RED ) {
			handle = cgs.media.redFlagModel;
			if(cgs.gametype == GT_DOUBLE_D){
				if(cgs.redflag == TEAM_BLUE)
					handle = cgs.media.blueFlagModel;
				if(cgs.redflag == TEAM_FREE)
					handle = cgs.media.neutralFlagModel;
				if(cgs.redflag == TEAM_NONE)
					handle = cgs.media.neutralFlagModel;
			}
		} else if( team == TEAM_BLUE ) {
			handle = cgs.media.blueFlagModel;
			if(cgs.gametype == GT_DOUBLE_D){
				if(cgs.redflag == TEAM_BLUE)
					handle = cgs.media.blueFlagModel;
				if(cgs.redflag == TEAM_FREE)
					handle = cgs.media.neutralFlagModel;
				if(cgs.redflag == TEAM_NONE)
					handle = cgs.media.neutralFlagModel;
			}
		} else if( team == TEAM_FREE ) {
			handle = cgs.media.neutralFlagModel;
		} else {
			return;
		}
		CG_Draw3DModel( x, y, w, h, handle, 0, origin, angles );
	} else if ( cg_drawIcons.integer ) {
		gitem_t *item;

		if( team == TEAM_RED ) {
			item = BG_FindItemForPowerup( PW_REDFLAG );
		} else if( team == TEAM_BLUE ) {
			item = BG_FindItemForPowerup( PW_BLUEFLAG );
		} else if( team == TEAM_FREE ) {
			item = BG_FindItemForPowerup( PW_NEUTRALFLAG );
		} else {
			return;
		}
		if (item) {
		  CG_DrawPic( x, y, w, h, cg_items[ ITEM_INDEX(item) ].icon );
		}
	}
}

/*
================
CG_DrawStatusBarHead

================
*/
#ifndef MISSIONPACK

static void CG_DrawStatusBarHead( float x ) {
	vec3_t		angles;
	float		size, stretch;
	float		frac;

	VectorClear( angles );
    if(!cg_hudHeadAnimation.integer) {
        angles[YAW]=180;size=ICON_SIZE*1.25f;
        CG_DrawHead(x,480-size,size,size,cg.snap->ps.clientNum,angles);return;
    }


	if ( cg.damageTime && cg.time - cg.damageTime < DAMAGE_TIME ) {
		frac = (float)(cg.time - cg.damageTime ) / DAMAGE_TIME;
		size = ICON_SIZE * 1.25 * ( 1.5 - frac * 0.5 );

		stretch = size - ICON_SIZE * 1.25;
		// kick in the direction of damage
		x -= stretch * 0.5 + cg.damageX * stretch * 0.5;

		cg.headStartYaw = 180 + cg.damageX * 45;

		cg.headEndYaw = 180 + 20 * cos( crandom()*M_PI );
		cg.headEndPitch = 5 * cos( crandom()*M_PI );

		cg.headStartTime = cg.time;
		cg.headEndTime = cg.time + 100 + random() * 2000;
	} else {
		if ( cg.time >= cg.headEndTime ) {
			// select a new head angle
			cg.headStartYaw = cg.headEndYaw;
			cg.headStartPitch = cg.headEndPitch;
			cg.headStartTime = cg.headEndTime;
			cg.headEndTime = cg.time + 100 + random() * 2000;

			cg.headEndYaw = 180 + 20 * cos( crandom()*M_PI );
			cg.headEndPitch = 5 * cos( crandom()*M_PI );
		}

		size = ICON_SIZE * 1.25;
	}

	// if the server was frozen for a while we may have a bad head start time
	if ( cg.headStartTime > cg.time ) {
		cg.headStartTime = cg.time;
	}

	frac = ( cg.time - cg.headStartTime ) / (float)( cg.headEndTime - cg.headStartTime );
	frac = frac * frac * ( 3 - 2 * frac );
	angles[YAW] = cg.headStartYaw + ( cg.headEndYaw - cg.headStartYaw ) * frac;
	angles[PITCH] = cg.headStartPitch + ( cg.headEndPitch - cg.headStartPitch ) * frac;

	CG_DrawHead( x, 480 - size, size, size, 
				cg.snap->ps.clientNum, angles );
}
#endif // MISSIONPACK

/*
================
CG_DrawStatusBarFlag

================
*/
#ifndef MISSIONPACK
static void CG_DrawStatusBarFlag( float x, int team ) {
	CG_DrawFlagModel( x, 480 - ICON_SIZE, ICON_SIZE, ICON_SIZE, team, qfalse );
}
#endif // MISSIONPACK

/*
================
CG_DrawTeamBackground

================
*/
void CG_DrawTeamBackground( int x, int y, int w, int h, float alpha, int team )
{
	vec4_t		hcolor;

	hcolor[3] = alpha;
	if ( team == TEAM_RED ) {
		hcolor[0] = 1;
		hcolor[1] = 0;
		hcolor[2] = 0;
	} else if ( team == TEAM_BLUE ) {
		hcolor[0] = 0;
		hcolor[1] = 0;
		hcolor[2] = 1;
	} else {
		return;
	}
	trap_R_SetColor( hcolor );
	CG_DrawPic( x, y, w, h, cgs.media.teamStatusBar );
	trap_R_SetColor( NULL );
}

#ifndef MISSIONPACK

#define	RAT_ICON_HEIGHT			20
#define	RAT_CHAR_HEIGHT			24
static void CG_DrawRatStatusBar( void ) {
	int			color;
	centity_t	*cent;
	playerState_t	*ps;
	int			value;
	int flagx = 0;
	qhandle_t	icon_a;
	qhandle_t	icon_h;
	int team = TEAM_FREE;
	float rat_char_width = CG_HeightToWidth((float)RAT_CHAR_HEIGHT*2.0/3.0);
	float rat_icon_width = CG_HeightToWidth(RAT_ICON_HEIGHT);
	float char_width = CG_HeightToWidth((float)CHAR_HEIGHT*2.0/3.0);
	float healthx = 320.0 - rat_char_width*2 - rat_char_width*2.0/3.0;
	float armorx = 320.0 + rat_char_width*2 + rat_char_width*2.0/3.0;
	int flagteam = TEAM_NUM_TEAMS;
        

	static float colors[4][4] = { 
//		{ 0.2, 1.0, 0.2, 1.0 } , { 1.0, 0.2, 0.2, 1.0 }, {0.5, 0.5, 0.5, 1} };
		{ 1.0f, 0.69f, 0.0f, 1.0f },    // normal
		{ 1.0f, 0.2f, 0.2f, 1.0f },     // low health
		{ 0.5f, 0.5f, 0.5f, 1.0f },     // weapon firing
		{ 1.0f, 1.0f, 1.0f, 1.0f } };   // health > 100

	if ( cg_drawStatus.integer == 0 ) {
		return;
	}

	if ( !(cg.snap->ps.pm_flags & PMF_FOLLOW) ) {
		team = cg.snap->ps.persistant[PERS_TEAM];
	} else {
		team = cgs.clientinfo[ cg.snap->ps.clientNum ].team;
	}

	cent = &cg_entities[cg.snap->ps.clientNum];
	ps = &cg.snap->ps;


	if (cg_ratStatusbar.integer == 2) {
		//flagx = armorx + CG_HeightToWidth(ICON_SIZE + TEXT_ICON_SPACE*2) + char_width*3;
		
		// adjust for lagometer
		flagx = 640 - 16 - 48 - CG_HeightToWidth(ICON_SIZE);
	} else {
		flagx = 32;
	}
	if( cg.predictedPlayerState.powerups[PW_REDFLAG] ) {
		flagteam = TEAM_RED;
	} else if( cg.predictedPlayerState.powerups[PW_BLUEFLAG] ) {
		flagteam = TEAM_BLUE;
	} else if( cg.predictedPlayerState.powerups[PW_NEUTRALFLAG] ) {
		flagteam = TEAM_FREE;
	}
	if (flagteam != TEAM_NUM_TEAMS) {
		CG_DrawFlagModel( flagx, 480 - ICON_SIZE, CG_HeightToWidth(ICON_SIZE), ICON_SIZE, flagteam, qfalse );
	}

	//
	// ammo
	//
	if ( cent->currentState.weapon ) {
		qhandle_t icon;
		value = ps->ammo[cent->currentState.weapon];
		if ( value > -1 ) {
			if ( cg.predictedPlayerState.weaponstate == WEAPON_FIRING
				&& cg.predictedPlayerState.weaponTime > 100 ) {
				// draw as dark grey when reloading
				color = 2;	// dark grey
			} else {
				if ( value >= 1 ) {
					color = 0;	// green
				} else {
					color = 1;	// red
				}
			}
			trap_R_SetColor( colors[color] );
			
			CG_DrawField (320, 454, 3, value, qtrue, rat_char_width, RAT_CHAR_HEIGHT);
			trap_R_SetColor( NULL );

		}
		icon = cg_weapons[ cg.predictedPlayerState.weapon ].weaponIcon;
		if ( icon ) {
			CG_DrawPic( 320-rat_icon_width/2, 432, rat_icon_width, RAT_ICON_HEIGHT, icon );
		}
	}

	trap_R_SetColor( NULL );
	switch (team) {
		case TEAM_BLUE:
			icon_h = cgs.media.healthIconBlue;
			icon_a = cgs.media.armorIconBlue;
			break;
		case TEAM_RED:
			icon_h = cgs.media.healthIconRed;
			icon_a = cgs.media.armorIconRed;
			break;
		default:
			icon_h = cgs.media.healthIcon;
			icon_a = cgs.media.armorIcon;
			break;
	}

	//
	// health
	//
	value = ps->stats[STAT_HEALTH];
	if ( value > 100 ) {
		trap_R_SetColor( colors[3] );
	} else if (value > 30) {
		trap_R_SetColor( colors[0] );
	} else {
		trap_R_SetColor( colors[1] );
	}

	CG_DrawField ( healthx - CG_HeightToWidth(ICON_SIZE + TEXT_ICON_SPACE) - char_width*3, 432, 3, value, qfalse, char_width, CHAR_HEIGHT);
	CG_DrawPic( healthx - CG_HeightToWidth(ICON_SIZE), 432, CG_HeightToWidth(ICON_SIZE), ICON_SIZE, icon_h );

	//
	// armor
	//
	value = ps->stats[STAT_ARMOR];
	if (value > 0 ) {
		if (value > 100) {
			trap_R_SetColor( colors[3] );
		} else  {
			trap_R_SetColor( colors[0] );
		}
		CG_DrawField (armorx + CG_HeightToWidth(ICON_SIZE+TEXT_ICON_SPACE), 432, 3, value, qfalse, char_width, CHAR_HEIGHT);
		trap_R_SetColor( NULL );
	}
	CG_DrawPic( armorx, 432, CG_HeightToWidth(ICON_SIZE), ICON_SIZE, icon_a );
}

static vec4_t weaponColors[WP_NUM_WEAPONS] =
	{
	{ 1.0, 1.0, 1.0, 1.0 }, // WP_NONE
	{ 0.0, 0.8, 1.0, 1.0 }, // WP_GAUNTLET,
	{ 1.0, 1.0, 0.0, 1.0 }, // WP_MACHINEGUN,
	{ 1.0, 0.4, 0.0, 1.0 }, // WP_SHOTGUN,
	{ 0.0, 0.6, 0.0, 1.0 }, // WP_GRENADE_LAUNCHER,
	{ 1.0, 0.0, 0.0, 1.0 }, // WP_ROCKET_LAUNCHER,
	{ 1.0, 1.0, 0.6, 1.0 }, // WP_LIGHTNING,
	{ 0.0, 1.0, 0.0, 1.0 }, // WP_RAILGUN,
	{ 1.0, 0.0, 1.0, 1.0 }, // WP_PLASMAGUN,
	{ 0.0, 0.4, 1.0, 1.0 }, // WP_BFG,
	{ 0.4, 0.6, 0.0, 1.0 }, // WP_GRAPPLING_HOOK,
	{ 1.0, 0.6, 0.6, 1.0 }, // WP_NAILGUN,
	{ 1.0, 0.6, 0.4, 1.0 }, // WP_PROX_LAUNCHER,
	{ 0.8, 0.8, 0.8, 1.0 }, // WP_CHAINGUN,
	};

static float *CG_GetWeaponColor(int weapon) {
	if (weapon <= WP_NONE || weapon >= WP_NUM_WEAPONS) {
		return weaponColors[0];
	}
	return weaponColors[weapon];
}


#define	DOTBAR_UNLIT_ALPHA		0.2
//#define PULSEDELEMENT_PULSETIME		200
#define PULSEDELEMENT_PULSETIME		250
#define PULSEDELEMENT_CONTINUOUS_PERIOD	400
#define PULSEDELEMENT_OVERLAY_ALPHA	0.5

float CG_PulseFactor(int lastfilledtime) {
	float f;
	f = MAX(0,MIN(PULSEDELEMENT_PULSETIME, cg.time - lastfilledtime));

	// starts at 0, ends at 0
	f = sin(f/PULSEDELEMENT_PULSETIME * M_PI);
	return f;
}

float CG_PulseFactorContinuous(int lastfilledtime) {
	float f;
	f = (float)(cg.time - lastfilledtime)/PULSEDELEMENT_CONTINUOUS_PERIOD;

	f = sin(f * M_PI);
	return f;
}
void CG_DrawPulsedElementOverlay(float x, float y, float w, float h,
	       	qhandle_t shader, qhandle_t glowshader, qhandle_t additiveglowshader,
	       	int lastfilledtime, qboolean continuousPulse, float *color) {
	float f;

	if (continuousPulse) {
		f = CG_PulseFactorContinuous(lastfilledtime);
	} else {
		f = CG_PulseFactor(lastfilledtime);
	}

	if (f > 0.01) {
		color[3] = f;
		trap_R_SetColor(color);
		CG_DrawPic( x, y, w, h, glowshader);
	}
	color[3] = 1.0;
	trap_R_SetColor(color);
	CG_DrawPic( x, y, w, h, additiveglowshader);
	// This is done by the additive glow shader itself now
	//if (shader) {
	//	color[3] = PULSEDELEMENT_OVERLAY_ALPHA;
	//	trap_R_SetColor(color);
	//	CG_DrawPic( x, y, w, h, shader);
	//}
}

static float CG_DrawDottedBar(float x, float y, dotbar_t *dotbar, int num_elements, float dotheight, float xspace, float yspace, int weapon, int value, int maxvalue) {
	static float healthbarcolors[4][4] = { 
		{ 1.0f, 1.0f, 1.0f, 1.0f },      // white
		//{ 1.0f, 0.0f, 0.0f, 1.0f },     // red
		{ 1.0f, 0.071f, 0.1177f, 1.0f },     // red
		{ 0.138f, 0.812f, 1.0f, DOTBAR_UNLIT_ALPHA },     // health > 100, not lit
		{ 0.0f, 0.8f, 1.0f, 1.0f } };   // health > 100
		//{ 0.138f, 0.812f, 1.0f, 1.0f } };   // health > 100
	float dotwidth = CG_HeightToWidth(dotheight);
	int stepvalue = maxvalue/num_elements;
	int i;
	int v;
	float xx, yy;
	vec4_t color = { 1.0, 1.0, 1.0, 1.0 };

	if (num_elements > DOTBAR_MAX_ELEMENTS) {
		return 0;
	}


	if (weapon != WP_NONE) {
		memcpy(color, CG_GetWeaponColor(weapon), sizeof(color));
	}

	xspace = CG_HeightToWidth(xspace);
	xx = x;
	yy = y;
	v = 0;
	for (i = 0; i < num_elements; ++i) {
		v += stepvalue;
		if ((value >= v && weapon == WP_NONE) || (weapon != WP_NONE && value > v - stepvalue)) {
			// this element is active, because we have that much health/armor/ammo
			if (weapon == WP_NONE) {
				// this is a health/armor bar
				if (v <= 100) {
					memcpy(color, healthbarcolors[0], sizeof(color));
				} else {
					memcpy(color, healthbarcolors[3], sizeof(color));
				}
			} else {
				// this is a weapon bar
				color[3] = 1.0;
			}

			if (dotbar->filled[i] != DB_FILLED_FULL && dotbar->filled[i] != DB_FILLED_EMPTYGLOW) {
				dotbar->lastFilledTimes[i] = cg.time;
			}
			CG_DrawPulsedElementOverlay(xx, yy,
				       	dotwidth, dotheight,
				       	cgs.media.bardot, cgs.media.bardot_transparentglow, cgs.media.bardot_additiveglow,
				       	dotbar->lastFilledTimes[i],
					qfalse,
				       	color);

			dotbar->filled[i] = DB_FILLED_FULL;

			//color[3] = alpha;
			//trap_R_SetColor(color);
			//CG_DrawPic( xx, yy, dotwidth, dotheight, cgs.media.bardot );
		} else {
			// this element is empty
			if (v <= 100 && weapon == WP_NONE) {
				// element is lighting up to signify lack of health/armor
				memcpy(color, healthbarcolors[1], sizeof(color));

				if (dotbar->filled[i] != DB_FILLED_FULL && dotbar->filled[i] != DB_FILLED_EMPTYGLOW) {
					dotbar->lastFilledTimes[i] = cg.time;
				}
				CG_DrawPulsedElementOverlay(xx, yy,
						dotwidth, dotheight,
						cgs.media.bardot, cgs.media.bardot_transparentglow, cgs.media.bardot_additiveglow,
						dotbar->lastFilledTimes[i],
						qfalse,
					       	color);

				dotbar->filled[i] = DB_FILLED_EMPTYGLOW;
			} else {
				// element is unlit
				
				if (weapon == WP_NONE) {
					memcpy(color, healthbarcolors[2], sizeof(color));
				} else {
					color[3] = DOTBAR_UNLIT_ALPHA;
				}
				trap_R_SetColor(color);
				CG_DrawPic( xx, yy, dotwidth, dotheight, cgs.media.bardot );
				//CG_DrawPic( xx, yy, dotwidth, dotheight, cgs.media.bardot_outline );
				dotbar->filled[i] = DB_FILLED_EMPTY;
				dotbar->lastFilledTimes[i] = 0;
			}
		}
		xx += xspace;
		yy += yspace;
	}
	trap_R_SetColor(NULL);
	if (yspace != 0) {
		return yy;
	} 
	return xx;
}

void CG_ResetStatusbar(void) {
	if (cg_ratStatusbar.integer) {
		memset(&cg.healthbar, 0, sizeof(cg.healthbar));
		memset(&cg.armorbar, 0, sizeof(cg.armorbar));
		memset(&cg.weaponbar, 0, sizeof(cg.weaponbar));
	}
}

#define	RSB4_BIGCHAR_HEIGHT		28
#define	RSB5_BIGCHAR_HEIGHT		20

#define	RSB4_BIGICON_HEIGHT		27

#define	RSB4_WEAPICON_HEIGHT		16
#define	RSB4_WEAPCHAR_HEIGHT		RSB4_WEAPICON_HEIGHT
#define	RSB4_WEAPCHAR_YOFFSET		7

#define RSB4_BAR_MARGIN			4
#define RSB4_BOTTOM_MARGIN		2

#define	RSB4_CENTER_SPACING		5
#define RSB4_NUMBER_XOFFSET		12
#define RSB4_NUMBER_YOFFSET		1

#define RSB5_NUMBER_YOFFSET		14

#define RSB4_UNLIT_ALPHA		0.2
#define RSB4_DECOR_ALPHA		0.5

#define RSB4_HABAR_MAXVALUE		175
// excludes the extra element (ring) at the end that lights up together with the last real element
#define RSB4_HABAR_COUNTINGELEMENTS	7

// height of the statusbar relative to the 640x480 virtual screen
#define RSB4_HEIGHT			48.0
#define RSB4_HABAR_HEIGHT		RSB4_HEIGHT

/*
 * These sizes and offsets all refer to pixel measurements in the original (1024x256) image of the health bar
 */
// THIS SHOULD BE THE HEIGHT OF THE STATUS HEALTH/ARMOR BAR IN THE DIMENSIONS OF THE ORIGINAL IMAGE(s)
// It should correspond to RSB4_HABAR_HEIGHT, i.e. in the game,
// RSB4_HABAR_ORIGHEIGHT pixels of the original image will be scaled to
// RSB4_HABAR_HEIGHT pixels on the virtual 640x480 display
#define RSB4_HABAR_ORIGHEIGHT		256

// point in the original image where the actual content starts (bottom right corner)
#define RSB4_HABAR_BASE_XOFFSET		955
#define RSB4_HABAR_BASE_YOFFSET		222
#define RSB4_HABAR_ICON_XOFFSET		167
#define RSB4_HABAR_ICON_YOFFSET		126
// how much the image content needs to be scaled to fit into the statusbar
#define RSB4_HABAR_BASE_SCALE		1.13

#define RSB4_WABAR_ICON_XOFFSET		152
#define RSB4_WABAR_ICON_YOFFSET		623
// bottom left corner
#define RSB4_WABAR_BASE_XOFFSET 	20
#define RSB4_WABAR_BASE_YOFFSET	 	704

static const int habar_decor_xoffsets[RSB4_NUM_HA_BAR_DECOR_ELEMENTS] = {
	904,
	88,
	140,
};
static const int habar_decor_yoffsets[RSB4_NUM_HA_BAR_DECOR_ELEMENTS] = {
	0,
	44,
	147,
};
static const int habar_decor_widths[RSB4_NUM_HA_BAR_DECOR_ELEMENTS] = {
	64,
	128,
	128,
};
static const int habar_decor_heights[RSB4_NUM_HA_BAR_DECOR_ELEMENTS] = {
	256,
	32,
	64,
};

static const int habar_xoffsets[RSB4_NUM_HA_BAR_ELEMENTS] = {
	791,
	693,
	595,
	497,
	399,
	301,
	203,
	39,
};
static const int habar_yoffsets[RSB4_NUM_HA_BAR_ELEMENTS] = {
	16,
	16,
	16,
	16,
	16,
	16,
	16,
	0,
};
static const int habar_widths[RSB4_NUM_HA_BAR_ELEMENTS] = {
	128,
	128,
	128,
	128,
	128,
	128,
	128,
	256,
};
static const int habar_heights[RSB4_NUM_HA_BAR_ELEMENTS] = {
	128,
	128,
	128,
	128,
	128,
	128,
	128,
	256,
};

static const int wabar_decor_xoffsets[RSB4_NUM_W_BAR_DECOR_ELEMENTS] = {
	128,
	76,
	66,
};
static const int wabar_decor_yoffsets[RSB4_NUM_W_BAR_DECOR_ELEMENTS] = {
	549,
	598,
	286,
};
static const int wabar_decor_widths[RSB4_NUM_W_BAR_DECOR_ELEMENTS] = {
	128,
	32,
	64,
};
static const int wabar_decor_heights[RSB4_NUM_W_BAR_DECOR_ELEMENTS] = {
	256,
	32,
	256,
};

static const int wabar_xoffsets[RSB4_NUM_W_BAR_ELEMENTS] = {
	0,
	0,
	0,
	0,
	0,
	0,
	0,
	0,
	0,
	0,
	0,
};
static const int wabar_yoffsets[RSB4_NUM_W_BAR_ELEMENTS] = {
	622,
	579,
	536,
	493,
	450,
	407,
	364,
	321,
	278,
	235,
	500,
};
static const int wabar_widths[RSB4_NUM_W_BAR_ELEMENTS] = {
	256,
	128,
	128,
	128,
	128,
	128,
	128,
	128,
	128,
	128,
	256,

};
static const int wabar_heights[RSB4_NUM_W_BAR_ELEMENTS] = {
	128,
	128,
	128,
	128,
	128,
	128,
	128,
	128,
	128,
	128,
	256,
};

// Y scale relative to height
float CG_HABarElementScaleY(int elem_height) {
	return (float)elem_height/(float)RSB4_HABAR_ORIGHEIGHT * RSB4_HABAR_BASE_SCALE;
}
// X scale relative to height
float CG_HABarElementScaleX(int elem_width) {
	return (float)elem_width/(float)RSB4_HABAR_ORIGHEIGHT * RSB4_HABAR_BASE_SCALE;
}
// how much higher up to draw the image so that the edge is aligned with the desired Y coordinate
float CG_HABarOffsetY(int elem_yoffset, int elemHeight, float statusbarHeight, qboolean vflipped) {
	if (vflipped) {
		// for Ratstatusbar 5
		return (float)(-35 + elemHeight+elem_yoffset)/(float)RSB4_HABAR_ORIGHEIGHT * statusbarHeight * RSB4_HABAR_BASE_SCALE;
	}
	return (float)(RSB4_HABAR_BASE_YOFFSET - elem_yoffset)/(float)RSB4_HABAR_ORIGHEIGHT * statusbarHeight * RSB4_HABAR_BASE_SCALE;
}
// how much more to the right to draw the image so that the edge is aligned
float CG_HABarOffsetX(int elem_xoffset, int elem_width, float statusbarHeight, qboolean isArmor) {
	int dist_from_right = - (elem_xoffset - RSB4_HABAR_BASE_XOFFSET);
	if (isArmor) {
		dist_from_right -= elem_width;
	}
	return (float)(dist_from_right)/(float)RSB4_HABAR_ORIGHEIGHT * statusbarHeight * RSB4_HABAR_BASE_SCALE;
}

float CG_WABarOffsetY(int elem_yoffset, float statusbarHeight) {
	return (float)(RSB4_WABAR_BASE_YOFFSET - elem_yoffset)/(float)RSB4_HABAR_ORIGHEIGHT * statusbarHeight * RSB4_HABAR_BASE_SCALE;
}
float CG_WABarOffsetX(int elem_xoffset, float statusbarHeight) {
	int dist_from_left =  elem_xoffset - RSB4_WABAR_BASE_XOFFSET;
	return (float)(dist_from_left)/(float)RSB4_HABAR_ORIGHEIGHT * statusbarHeight * RSB4_HABAR_BASE_SCALE;
}

static void CG_DrawHABarDecor(float x, float y, float barheight, qboolean isArmor, qboolean vflipped) {
	float w;
	float h;
	float xx;
	float yy;
	int i;
	qhandle_t *shaders;
	float color[4] = { 1.0f, 1.0, 1.0f, RSB4_DECOR_ALPHA };

	if (!cg_drawHabarDecor.integer) {
		return;
	}

	trap_R_SetColor(color);

	if (isArmor) {
		shaders = cgs.media.rsb4_armor_decorShaders;
	} else {
		shaders = cgs.media.rsb4_health_decorShaders;
	}

	xx = x;
	for (i = 0; i < RSB4_NUM_HA_BAR_DECOR_ELEMENTS; ++i) {
		h = barheight * CG_HABarElementScaleY(habar_decor_heights[i]);
		w = CG_HeightToWidth(barheight * CG_HABarElementScaleX(habar_decor_widths[i]));

		yy = y - CG_HABarOffsetY(habar_decor_yoffsets[i], habar_decor_heights[i], barheight, vflipped);

		if (isArmor) {
			xx = x + CG_HeightToWidth(CG_HABarOffsetX(habar_decor_xoffsets[i], habar_decor_widths[i], barheight, isArmor));
		} else {
			xx = x - CG_HeightToWidth(CG_HABarOffsetX(habar_decor_xoffsets[i], habar_decor_widths[i], barheight, isArmor));
		}
		CG_DrawPic( xx, yy, w, h, shaders[i]);
	}
	trap_R_SetColor(NULL);
}

static void CG_DrawHABar(float x, float y, dotbar_t *dotbar, float barheight, int value, qboolean isArmor, qboolean vflipped) {
	static float healthbarcolors[4][4] = { 
		{ 1.0f, 1.0f, 1.0f, 1.0f },      // white
		//{ 1.0f, 0.0f, 0.0f, 1.0f },     // red
		{ 1.0f, 0.071f, 0.1177f, 1.0f },     // red
		{ 0.138f, 0.812f, 1.0f, RSB4_UNLIT_ALPHA },     // health > 100, not lit
		{ 0.0f, 0.8f, 1.0f, 1.0f } };   // health > 100
		//{ 0.138f, 0.812f, 1.0f, 1.0f } };   // health > 100
	float w;
	float h;
	float xx;
	float yy;
	int i;
	int v;
	vec4_t color = { 1.0, 1.0, 1.0, 1.0 };
	qhandle_t *shaders;
	qhandle_t *glowShaders;
	qhandle_t *additiveGlowShaders;

	if (isArmor) {
		shaders = cgs.media.rsb4_armor_shaders;
		glowShaders = cgs.media.rsb4_armor_glowShaders;
		additiveGlowShaders = cgs.media.rsb4_armor_additiveGlowShaders;
	} else {
		shaders = cgs.media.rsb4_health_shaders;
		glowShaders = cgs.media.rsb4_health_glowShaders;
		additiveGlowShaders = cgs.media.rsb4_health_additiveGlowShaders;
	}

	xx = x;
	v = 0;
	for (i = 0; i < RSB4_NUM_HA_BAR_ELEMENTS; ++i) {
		v += (RSB4_HABAR_MAXVALUE/RSB4_HABAR_COUNTINGELEMENTS);

		h = barheight * CG_HABarElementScaleY(habar_heights[i]);
		w = CG_HeightToWidth(barheight * CG_HABarElementScaleX(habar_widths[i]));

		yy = y - CG_HABarOffsetY(habar_yoffsets[i], habar_heights[i], barheight, vflipped);

		if (isArmor) {
			xx = x + CG_HeightToWidth(CG_HABarOffsetX(habar_xoffsets[i], habar_widths[i], barheight, isArmor));
		} else {
			xx = x - CG_HeightToWidth(CG_HABarOffsetX(habar_xoffsets[i], habar_widths[i], barheight, isArmor));
		}

		if (value >= v || value >= RSB4_HABAR_MAXVALUE) {
			// this element is active, because we have that much health/armor/ammo
			if (v <= 100) {
				memcpy(color, healthbarcolors[0], sizeof(color));
			} else {
				memcpy(color, healthbarcolors[3], sizeof(color));
			}

			if (dotbar->filled[i] != DB_FILLED_FULL && dotbar->filled[i] != DB_FILLED_EMPTYGLOW) {
				dotbar->lastFilledTimes[i] = cg.time;
			}
			CG_DrawPulsedElementOverlay(xx, yy,
					w, h,
					shaders[i], glowShaders[i], additiveGlowShaders[i],
					dotbar->lastFilledTimes[i],
					qfalse,
				       	color);

			dotbar->filled[i] = DB_FILLED_FULL;

		} else {
			// this element is empty
			if (v <= 100) {
				// element is lighting up to signify lack of health/armor
				memcpy(color, healthbarcolors[1], sizeof(color));

				if (dotbar->filled[i] != DB_FILLED_FULL && dotbar->filled[i] != DB_FILLED_EMPTYGLOW) {
					dotbar->lastFilledTimes[i] = cg.time;
				}
				CG_DrawPulsedElementOverlay(xx, yy,
						w, h,
						shaders[i], glowShaders[i], additiveGlowShaders[i],
						dotbar->lastFilledTimes[i],
						qfalse,
					       	color);

				dotbar->filled[i] = DB_FILLED_EMPTYGLOW;
			} else {
				// element is unlit

				memcpy(color, healthbarcolors[2], sizeof(color));
				trap_R_SetColor(color);
				CG_DrawPic( xx, yy, w, h, shaders[i] );
				dotbar->filled[i] = DB_FILLED_EMPTY;
				dotbar->lastFilledTimes[i] = 0;
			}
		}
	}
	trap_R_SetColor(NULL);
}

static float CG_DrawWABarDecor(float x, float y, float barheight) {
	float w;
	float h;
	float xx;
	float yy;
	int i;
	float max_x = 0.0;
	float color[4] = { 1.0f, 1.0, 1.0f, RSB4_DECOR_ALPHA };

	trap_R_SetColor(color);

	xx = x;
	for (i = 0; i < RSB4_NUM_W_BAR_DECOR_ELEMENTS; ++i) {
		h = barheight * CG_HABarElementScaleY(wabar_decor_heights[i]);
		w = CG_HeightToWidth(barheight * CG_HABarElementScaleX(wabar_decor_widths[i]));

		yy = y - CG_WABarOffsetY(wabar_decor_yoffsets[i], barheight);

		xx = x + CG_HeightToWidth(CG_WABarOffsetX(wabar_decor_xoffsets[i], barheight));
		if (cg_drawHabarDecor.integer) {
			CG_DrawPic( xx, yy, w, h, cgs.media.rsb4_weapon_decorShaders[i]);
		}

		if (xx + w > max_x) {
			max_x = xx + w;
		}
	}
	trap_R_SetColor(NULL);
	return max_x;
}

static qboolean CG_AmmoLow(int weapon, int ammo) {
	return MIN(100, (ammo*100)/CG_FullAmmo(weapon)) <= 20;
}

// excludes the extra element (ring) at the end that lights up together with the last real element
#define RSB4_WABAR_COUNTINGELEMENTS	10
static void CG_DrawWeaponAmmoBar(float x, float y, dotbar_t *dotbar, float barheight, int weapon, int value, int maxvalue) {
	float w;
	float h;
	float xx;
	float yy;
	int i;
	int v;
	int stepvalue = maxvalue/RSB4_WABAR_COUNTINGELEMENTS;
	vec4_t color = { 1.0, 1.0, 1.0, 1.0 };

	if (weapon != WP_NONE) {
		memcpy(color, CG_GetWeaponColor(weapon), sizeof(color));
	}

	xx = x;
	v = 0;
	for (i = 0; i < RSB4_NUM_W_BAR_ELEMENTS; ++i) {
		h = barheight * CG_HABarElementScaleY(wabar_heights[i]);
		w = CG_HeightToWidth(barheight * CG_HABarElementScaleX(wabar_widths[i]));

		yy = y - CG_WABarOffsetY(wabar_yoffsets[i], barheight);

		xx = x + CG_HeightToWidth(CG_WABarOffsetX(wabar_xoffsets[i], barheight));

		// ring only lights up with full ammo
		//if (value > v || value >= maxvalue) {
		// ring lights up as long as ammo > 0
		if (value > v || (i >= RSB4_WABAR_COUNTINGELEMENTS && value > 0)) {
			// this element is active, because we have that much ammo
			if (dotbar->filled[i] != DB_FILLED_FULL && dotbar->filled[i] != DB_FILLED_EMPTYGLOW) {
				dotbar->lastFilledTimes[i] = cg.time;
			}
			CG_DrawPulsedElementOverlay(xx, yy,
					w, h,
					cgs.media.rsb4_weapon_shaders[i],
					cgs.media.rsb4_weapon_glowShaders[i],
				       	cgs.media.rsb4_weapon_additiveGlowShaders[i],
					dotbar->lastFilledTimes[i],
					CG_AmmoLow(weapon, value),
				       	color);

			dotbar->filled[i] = DB_FILLED_FULL;

		} else {
			// element is unlit

			color[3] = RSB4_UNLIT_ALPHA;
			trap_R_SetColor(color);
			CG_DrawPic( xx, yy, w, h, cgs.media.rsb4_weapon_shaders[i] );
			dotbar->filled[i] = DB_FILLED_EMPTY;
			dotbar->lastFilledTimes[i] = 0;
		}
		v += stepvalue;
	}
	trap_R_SetColor(NULL);
}

void CG_Ratstatusbar4RegisterShaders(void) {
	int i;
	int rsbtype = cg_ratStatusbar.integer;
	if (rsbtype < 4 || rsbtype > 5) {
		rsbtype = 4;
	}
	for (i = 0; i < RSB4_NUM_HA_BAR_ELEMENTS; ++i) {
		if (i > 0 && i <= 2) {
			// some of these elements are identical, so just use the same shader
			cgs.media.rsb4_health_shaders[i] = cgs.media.rsb4_health_shaders[i-1];
			cgs.media.rsb4_health_glowShaders[i] = cgs.media.rsb4_health_glowShaders[i-1];
			cgs.media.rsb4_health_additiveGlowShaders[i] = cgs.media.rsb4_health_additiveGlowShaders[i-1];

			cgs.media.rsb4_armor_shaders[i] = cgs.media.rsb4_armor_shaders[i-1];
			cgs.media.rsb4_armor_glowShaders[i] = cgs.media.rsb4_armor_glowShaders[i-1];
			cgs.media.rsb4_armor_additiveGlowShaders[i] = cgs.media.rsb4_armor_additiveGlowShaders[i-1];
		} else {
			cgs.media.rsb4_health_shaders[i] = trap_R_RegisterShader(va("rsb%i_health_e%i", rsbtype, i+1));
			cgs.media.rsb4_health_glowShaders[i] = trap_R_RegisterShader(va("rsb%i_health_e%i_glow", rsbtype, i+1));
			cgs.media.rsb4_health_additiveGlowShaders[i] = trap_R_RegisterShader(va("rsb%i_health_e%i_glow_additive", rsbtype, i+1));

			cgs.media.rsb4_armor_shaders[i] = trap_R_RegisterShader(va("rsb%i_armor_e%i", rsbtype, i+1));
			cgs.media.rsb4_armor_glowShaders[i] = trap_R_RegisterShader(va("rsb%i_armor_e%i_glow", rsbtype, i+1));
			cgs.media.rsb4_armor_additiveGlowShaders[i] = trap_R_RegisterShader(va("rsb%i_armor_e%i_glow_additive", rsbtype, i+1));
		}
	}

	if (cg_drawHabarDecor.integer) {
		for (i = 0; i < RSB4_NUM_HA_BAR_DECOR_ELEMENTS; ++i) {
			cgs.media.rsb4_health_decorShaders[i] = trap_R_RegisterShader(va("rsb%i_health_decor%i", rsbtype, i+1));
			cgs.media.rsb4_armor_decorShaders[i] = trap_R_RegisterShader(va("rsb%i_armor_decor%i", rsbtype, i+1));
		}
	}

	for (i = 0; i < RSB4_NUM_W_BAR_ELEMENTS; ++i) {
		if (i > 3 && i <= 9) {
			// some of these elements are identical, so just use the same shader
			cgs.media.rsb4_weapon_shaders[i] = cgs.media.rsb4_weapon_shaders[i-1];
			cgs.media.rsb4_weapon_glowShaders[i] = cgs.media.rsb4_weapon_glowShaders[i-1];
			cgs.media.rsb4_weapon_additiveGlowShaders[i] = cgs.media.rsb4_weapon_additiveGlowShaders[i-1];
		} else {
			cgs.media.rsb4_weapon_shaders[i] = trap_R_RegisterShader(va("rsb_weapon_e%i", i+1));
			cgs.media.rsb4_weapon_glowShaders[i] = trap_R_RegisterShader(va("rsb_weapon_e%i_glow", i+1));
			cgs.media.rsb4_weapon_additiveGlowShaders[i] = trap_R_RegisterShader(va("rsb_weapon_e%i_glow_additive", i+1));
		}
	}

	if (cg_drawHabarDecor.integer) {
		for (i = 0; i < RSB4_NUM_W_BAR_DECOR_ELEMENTS; ++i) {
			cgs.media.rsb4_weapon_decorShaders[i] = trap_R_RegisterShader(va("rsb_weapon_decor%i", i+1));
		}
	}

	if (cg_drawHabarBackground.integer) {
		cgs.media.rsb4_health_bg = trap_R_RegisterShader("rsb4_health_bg");
		cgs.media.rsb4_health_bg_border = trap_R_RegisterShader("rsb4_health_bg_border");
		cgs.media.rsb4_armor_bg = trap_R_RegisterShader("rsb4_armor_bg");
		cgs.media.rsb4_armor_bg_border = trap_R_RegisterShader("rsb4_armor_bg_border");
	}
}

static void CG_DrawRatStatusBar4( void ) {
	float x;
	float y;
	playerState_t	*ps;
	int			value;
	int k;
	int numDigits;
	qhandle_t	icon_a;
	qhandle_t	icon_h;
	int team = TEAM_FREE;
	float bigchar_width;
	float bigchar_height;
	float weaponchar_width = CG_HeightToWidth(RSB4_WEAPCHAR_HEIGHT);
	int flagteam = TEAM_NUM_TEAMS;
	int weaponSelect = CG_GetWeaponSelect();
	float flag_x = RSB4_BAR_MARGIN;
	qboolean vflipped = (cg_ratStatusbar.integer == 5);
	int number_yoffset = vflipped ? RSB5_NUMBER_YOFFSET : RSB4_NUMBER_YOFFSET;

	static float colors[2][4] = { 
		{ 1.0f, 1.0f, 1.0f, 1.0f },    // normal
		{ 1.0f, 0.071f, 0.1177f, 1.0f },     // low health/armor
	};

	if ( cg_drawStatus.integer == 0 ) {
		return;
	}

	if (vflipped) {
		bigchar_height = RSB5_BIGCHAR_HEIGHT;
	} else { 
		bigchar_height = RSB4_BIGCHAR_HEIGHT;
	}
	bigchar_width = CG_HeightToWidth(bigchar_height);

	if (cgs.media.rsb4_shadersLoaded != cg_ratStatusbar.integer) {
		CG_Ratstatusbar4RegisterShaders();
	}


	ps = &cg.snap->ps;


	//////
	////// ammo
	//
	if ( weaponSelect && weaponSelect > WP_NONE && weaponSelect < WP_NUM_WEAPONS) {
		qhandle_t weapicon;

		if (cg_predictWeapons.integer) {
			value=cg.predictedPlayerState.ammo[weaponSelect];
		} else {
			value=cg.snap->ps.ammo[weaponSelect];
		}

		x = RSB4_BAR_MARGIN;
		y = SCREEN_HEIGHT - RSB4_BAR_MARGIN;

		flag_x = CG_DrawWABarDecor(x, y, RSB4_HABAR_HEIGHT);
		CG_DrawWeaponAmmoBar(x,
			       	y,
			       	&cg.weaponbar,
				RSB4_HABAR_HEIGHT, 
			       	weaponSelect,
				value > -1 ? value : 200,
				value > -1 ? CG_FullAmmo(weaponSelect)*2 : 200
				);

		y -= CG_WABarOffsetY(RSB4_WABAR_ICON_YOFFSET, RSB4_HABAR_HEIGHT) + RSB4_WEAPICON_HEIGHT/2.0,
		x += CG_HeightToWidth(CG_WABarOffsetX(RSB4_WABAR_ICON_XOFFSET, RSB4_HABAR_HEIGHT) - RSB4_WEAPICON_HEIGHT/2.0),
		weapicon = cg_weapons[ weaponSelect ].weaponIcon;
		if ( weapicon ) {
			CG_DrawPic( x,
					y,
					CG_HeightToWidth(RSB4_WEAPICON_HEIGHT),
					RSB4_WEAPICON_HEIGHT,
					weapicon );
		}
		y -= RSB4_WEAPCHAR_YOFFSET + RSB4_WEAPCHAR_HEIGHT;
		if (value > -1) {
			trap_R_SetColor( CG_GetWeaponColor(weaponSelect) );
			k = value;
			numDigits = 1;
			while ((k /= 10) > 0) {
				numDigits++;
			}
			CG_DrawFieldFloat(x - CG_HeightToWidth(RSB4_WEAPCHAR_HEIGHT)/2.0,
					y,
					numDigits, 
					value,
					qfalse,
					weaponchar_width,
					RSB4_WEAPCHAR_HEIGHT );
		}
	}

	if ( !(cg.snap->ps.pm_flags & PMF_FOLLOW) ) {
		team = cg.snap->ps.persistant[PERS_TEAM];
	} else {
		team = cgs.clientinfo[ cg.snap->ps.clientNum ].team;
	}

	if( cg.predictedPlayerState.powerups[PW_REDFLAG] ) {
		flagteam = TEAM_RED;
	} else if( cg.predictedPlayerState.powerups[PW_BLUEFLAG] ) {
		flagteam = TEAM_BLUE;
	} else if( cg.predictedPlayerState.powerups[PW_NEUTRALFLAG] ) {
		flagteam = TEAM_FREE;
	}
	if (flagteam != TEAM_NUM_TEAMS) {
		CG_DrawFlagModel( flag_x + CG_HeightToWidth(3), 480 - ICON_SIZE, CG_HeightToWidth(ICON_SIZE), ICON_SIZE, flagteam, qfalse );
	}


	trap_R_SetColor( NULL );
	switch (team) {
		case TEAM_BLUE:
			icon_h = cgs.media.healthIconBlue;
			icon_a = cgs.media.armorIconBlue;
			break;
		case TEAM_RED:
			icon_h = cgs.media.healthIconRed;
			icon_a = cgs.media.armorIconRed;
			break;
		default:
			//icon_h = cgs.media.healthIcon;
			//icon_a = cgs.media.armorIcon;
			icon_h = cgs.media.healthIconRed;
			icon_a = cgs.media.armorIconRed;
			break;
	}


	//
	// health
	//
	value = ps->stats[STAT_HEALTH];

	x = SCREEN_WIDTH/2.0 - CG_HeightToWidth(RSB4_CENTER_SPACING);
	y = SCREEN_HEIGHT - RSB4_BAR_MARGIN;
	CG_DrawPic( x - CG_HeightToWidth(CG_HABarOffsetX(RSB4_HABAR_ICON_XOFFSET, 0, RSB4_HABAR_HEIGHT, qfalse) + RSB4_BIGICON_HEIGHT/2.0),
			y - CG_HABarOffsetY(RSB4_HABAR_ICON_YOFFSET, 0, RSB4_HABAR_HEIGHT, vflipped) - RSB4_BIGICON_HEIGHT/2.0,
			CG_HeightToWidth(RSB4_BIGICON_HEIGHT),
			RSB4_BIGICON_HEIGHT,
		       	icon_h );

	if (value > 30) {
		trap_R_SetColor( colors[0] );
	} else {
		trap_R_SetColor( colors[1] );
	}


	CG_DrawFieldFloat(x - CG_HeightToWidth(RSB4_NUMBER_XOFFSET) - bigchar_width * 3,
		       	SCREEN_HEIGHT - RSB4_BOTTOM_MARGIN - number_yoffset - bigchar_height,
		       	3,
		       	value,
		       	qfalse,
		       	bigchar_width,
		       	bigchar_height);
	trap_R_SetColor( NULL );

	
	CG_DrawHABarDecor(x,
			y,
			RSB4_HABAR_HEIGHT, 
			qfalse,
			vflipped);
	CG_DrawHABar(x,
			y,
			&cg.healthbar,
			RSB4_HABAR_HEIGHT, 
			value,
			qfalse,
			vflipped);

	//
	// armor
	//
	value = ps->stats[STAT_ARMOR];

	x = SCREEN_WIDTH/2.0 + CG_HeightToWidth(RSB4_CENTER_SPACING);
	y = SCREEN_HEIGHT - RSB4_BAR_MARGIN;
	CG_DrawPic( x + CG_HeightToWidth(CG_HABarOffsetX(RSB4_HABAR_ICON_XOFFSET, 0, RSB4_HABAR_HEIGHT, qtrue) - RSB4_BIGICON_HEIGHT/2.0),
			y - CG_HABarOffsetY(RSB4_HABAR_ICON_YOFFSET, 0, RSB4_HABAR_HEIGHT, vflipped) - RSB4_BIGICON_HEIGHT/2.0,
			CG_HeightToWidth(RSB4_BIGICON_HEIGHT),
			RSB4_BIGICON_HEIGHT,
		       	icon_a );
	if (value > 0 ) {
		if (value > 30) {
			trap_R_SetColor( colors[0] );
		} else {
			trap_R_SetColor( colors[1] );
		}
		k = value;
		numDigits = 1;
		while ((k /= 10) > 0) {
			numDigits++;
		}
		CG_DrawFieldFloat (x + CG_HeightToWidth(RSB4_NUMBER_XOFFSET),
			       	SCREEN_HEIGHT - RSB4_BOTTOM_MARGIN - number_yoffset - bigchar_height,
			       	numDigits,
			       	value,
			       	qfalse,
			       	bigchar_width,
			       	bigchar_height);
		trap_R_SetColor( NULL );
	}

	CG_DrawHABarDecor(x,
			y,
			RSB4_HABAR_HEIGHT, 
			qtrue,
			vflipped);
	CG_DrawHABar(x,
			y,
			&cg.armorbar,
			RSB4_HABAR_HEIGHT, 
			value,
			qtrue,
			vflipped);


	trap_R_SetColor( NULL );
}

static void CG_DrawRatStatusBar4Bg( void ) {
	float bg_color[4] = { 0.0, 0.0, 0.0, 0.33 };
	float border_color[4] = { 0.33, 0.33, 0.33, 1.0 };
	float h = RSB4_HABAR_HEIGHT*RSB4_HABAR_BASE_SCALE;
	float w = CG_HeightToWidth(4*h);
	float y = SCREEN_HEIGHT - h * 0.92;
	int team = TEAM_FREE;

	if (!cg_drawHabarBackground.integer) {
		return;
	}

	trap_R_SetColor(bg_color);

	CG_DrawPic( SCREEN_WIDTH/2.0 - w,
			y,
			w,
			h,
			cgs.media.rsb4_health_bg );
	CG_DrawPic( SCREEN_WIDTH/2.0,
			y,
			w,
			h,
			cgs.media.rsb4_armor_bg );

	if ( !(cg.snap->ps.pm_flags & PMF_FOLLOW) ) {
		team = cg.snap->ps.persistant[PERS_TEAM];
	} else {
		team = cgs.clientinfo[ cg.snap->ps.clientNum ].team;
	}
	if (team != TEAM_FREE) {
		CG_GetScoreColor(team, border_color);
	}
	border_color[3] = RSB4_DECOR_ALPHA;
	trap_R_SetColor(border_color);

	CG_DrawPic( SCREEN_WIDTH/2.0 - w,
			y,
			w,
			h,
			cgs.media.rsb4_health_bg_border );
	CG_DrawPic( SCREEN_WIDTH/2.0,
			y,
			w,
			h,
			cgs.media.rsb4_armor_bg_border );

	trap_R_SetColor(NULL);
}

#define	RSB3_BIGCHAR_HEIGHT		32
#define	RSB3_BIGICON_HEIGHT		24
#define	RSB3_TEXT_ICON_SPACE		1
#define	RSB3_CENTER_SPACING		10

#define RSB3_WEAPONMARGIN		4
#define	RSB3_WEAPICON_HEIGHT		24
#define	RSB3_WEAPCHAR_HEIGHT		24
#define	RSB3_WEAPBAR_YSPACE		10
#define RSB3_WEAPBAR_DOT_HEIGHT		15


//#define RSB3_BAR_MARGIN			52
//#define RSB3_BAR_DOT_HEIGHT		15
#define RSB3_BAR_DOT_HEIGHT		20
//#define RSB3_BAR_BOTTOM_MARGIN		4
#define RSB3_BAR_MARGIN			4
#define RSB3_BAR_ALPHA			0.7
//#define RSB3_BARBORDER			1
//#define RSB3_BARBORDERALPHA		0.4
//
void CG_Ratstatusbar3RegisterShaders(void) {
	cgs.media.bardot = trap_R_RegisterShaderNoMip("rat_bardot");
	//cgs.media.bardot_outline = trap_R_RegisterShaderNoMip("rat_bardot_outline");
	cgs.media.bardot_additiveglow = trap_R_RegisterShaderNoMip("rat_bardot_additiveglow");
	cgs.media.bardot_transparentglow = trap_R_RegisterShaderNoMip("rat_bardot_transparentglow");
}

static void CG_DrawRatStatusBar3( void ) {
	float x;
	playerState_t	*ps;
	int			value;
	qhandle_t	icon_a;
	qhandle_t	icon_h;
	int team = TEAM_FREE;
	float bigchar_width = CG_HeightToWidth((float)RSB3_BIGCHAR_HEIGHT*2.0/3.0);
	float weaponchar_width = CG_HeightToWidth((float)RSB3_WEAPCHAR_HEIGHT*2.0/3.0);
	int flagteam = TEAM_NUM_TEAMS;
	int weaponSelect = CG_GetWeaponSelect();

	static float colors[4][4] = { 
		{ 1.0f, 0.69f, 0.0f, 1.0f },    // normal
		{ 1.0f, 0.2f, 0.2f, 1.0f },     // low health
		{ 0.5f, 0.5f, 0.5f, 1.0f },     // weapon firing
		{ 1.0f, 1.0f, 1.0f, 1.0f } };   // health > 100

	if ( cg_drawStatus.integer == 0 ) {
		return;
	}
	
	if (!cgs.media.bardot || !cgs.media.bardot_additiveglow || !cgs.media.bardot_transparentglow) {
		CG_Ratstatusbar3RegisterShaders();
	}

	if ( !(cg.snap->ps.pm_flags & PMF_FOLLOW) ) {
		team = cg.snap->ps.persistant[PERS_TEAM];
	} else {
		team = cgs.clientinfo[ cg.snap->ps.clientNum ].team;
	}

	ps = &cg.snap->ps;

	if( cg.predictedPlayerState.powerups[PW_REDFLAG] ) {
		flagteam = TEAM_RED;
	} else if( cg.predictedPlayerState.powerups[PW_BLUEFLAG] ) {
		flagteam = TEAM_BLUE;
	} else if( cg.predictedPlayerState.powerups[PW_NEUTRALFLAG] ) {
		flagteam = TEAM_FREE;
	}
	if (flagteam != TEAM_NUM_TEAMS) {
		CG_DrawFlagModel( 32, 480 - ICON_SIZE, CG_HeightToWidth(ICON_SIZE), ICON_SIZE, flagteam, qfalse );
	}

	//////
	////// ammo
	//
	if ( weaponSelect && weaponSelect > WP_NONE && weaponSelect < WP_NUM_WEAPONS) {
		qhandle_t weapicon;
		float y;

		if (cg_predictWeapons.integer) {
			value=cg.predictedPlayerState.ammo[weaponSelect];
		} else {
			value=cg.snap->ps.ammo[weaponSelect];
		}

		x = RSB3_BAR_MARGIN;


		CG_DrawDottedBar(x,
				SCREEN_HEIGHT - RSB3_BAR_MARGIN - RSB3_WEAPBAR_DOT_HEIGHT,
				&cg.weaponbar,
				10,
				RSB3_WEAPBAR_DOT_HEIGHT,
				0,
				-RSB3_WEAPBAR_YSPACE,
				weaponSelect,
				value > -1 ? value : 200,
				value > -1 ? CG_FullAmmo(weaponSelect)*2 : 200
				);

		x += CG_HeightToWidth(RSB3_WEAPBAR_DOT_HEIGHT + RSB3_TEXT_ICON_SPACE*3);
		y = SCREEN_HEIGHT - RSB3_WEAPONMARGIN - RSB3_WEAPICON_HEIGHT;
		weapicon = cg_weapons[ weaponSelect ].weaponIcon;
		if ( weapicon ) {
			CG_DrawPic( x, 
				y,
			       	CG_HeightToWidth(RSB3_WEAPICON_HEIGHT),
			       	RSB3_WEAPICON_HEIGHT,
			       	weapicon );
		}
		y -= 0 + RSB3_WEAPCHAR_HEIGHT;
		if (value > -1) {
			int k;
			int numDigits;
			trap_R_SetColor( CG_GetWeaponColor(weaponSelect) );
			k = value;
			numDigits = 1;
			while ((k /= 10) > 0) {
				numDigits++;
			}
			CG_DrawField(x, 
					y,
					numDigits, 
					value,
					qfalse,
					weaponchar_width,
					RSB3_WEAPCHAR_HEIGHT );
		}
	}

	trap_R_SetColor( NULL );
	switch (team) {
		case TEAM_BLUE:
			icon_h = cgs.media.healthIconBlue;
			icon_a = cgs.media.armorIconBlue;
			break;
		case TEAM_RED:
			icon_h = cgs.media.healthIconRed;
			icon_a = cgs.media.armorIconRed;
			break;
		default:
			icon_h = cgs.media.healthIcon;
			icon_a = cgs.media.armorIcon;
			break;
	}


	//
	// health
	//
	value = ps->stats[STAT_HEALTH];

	x = SCREEN_WIDTH/2.0 - CG_HeightToWidth(RSB3_BIGICON_HEIGHT + RSB3_CENTER_SPACING);
	CG_DrawPic( x, SCREEN_HEIGHT - (RSB3_BIGCHAR_HEIGHT + RSB3_BIGICON_HEIGHT)/2.0, CG_HeightToWidth(RSB3_BIGICON_HEIGHT), RSB3_BIGICON_HEIGHT, icon_h );

	if ( value > 100 ) {
		trap_R_SetColor( colors[3] );
	} else if (value > 30) {
		trap_R_SetColor( colors[0] );
	} else {
		trap_R_SetColor( colors[1] );
	}

	x -= CG_HeightToWidth(RSB3_TEXT_ICON_SPACE) + bigchar_width*3;
        CG_DrawField(x, SCREEN_HEIGHT-RSB3_BIGCHAR_HEIGHT, 3, value, qfalse, bigchar_width, RSB3_BIGCHAR_HEIGHT);

	x -= CG_HeightToWidth(RSB3_TEXT_ICON_SPACE + RSB3_BAR_DOT_HEIGHT);

	CG_DrawDottedBar(x,
		       	SCREEN_HEIGHT - RSB3_BAR_MARGIN - RSB3_BAR_DOT_HEIGHT,
			&cg.healthbar,
			7,
		       	RSB3_BAR_DOT_HEIGHT,
		       	-RSB3_BAR_DOT_HEIGHT,
			0,
			WP_NONE,
			value,
		       	175
			);


	//
	// armor
	//
	value = ps->stats[STAT_ARMOR];

	x = SCREEN_WIDTH/2.0 + CG_HeightToWidth(RSB3_CENTER_SPACING);
	CG_DrawPic( x, SCREEN_HEIGHT- (RSB3_BIGCHAR_HEIGHT + RSB3_BIGICON_HEIGHT)/2.0, CG_HeightToWidth(RSB3_BIGICON_HEIGHT), RSB3_BIGICON_HEIGHT, icon_a );
	x += CG_HeightToWidth(RSB3_BIGICON_HEIGHT + RSB3_TEXT_ICON_SPACE);
	if (value > 0 ) {
		if (value > 100) {
			trap_R_SetColor( colors[3] );
		} else  {
			trap_R_SetColor( colors[0] );
		}
		CG_DrawField (x, SCREEN_HEIGHT-RSB3_BIGCHAR_HEIGHT, 3, value, qfalse, bigchar_width, RSB3_BIGCHAR_HEIGHT);
		trap_R_SetColor( NULL );
	}
	x += bigchar_width*3 + CG_HeightToWidth( RSB3_TEXT_ICON_SPACE);

	CG_DrawDottedBar(x,
		       	SCREEN_HEIGHT - RSB3_BAR_MARGIN - RSB3_BAR_DOT_HEIGHT,
			&cg.armorbar,
			7,
		       	RSB3_BAR_DOT_HEIGHT,
		       	RSB3_BAR_DOT_HEIGHT,
			0,
			WP_NONE,
			value,
		       	175
			);

	trap_R_SetColor( NULL );
}


#endif
/*
================
CG_DrawStatusBar

================
*/
#ifndef MISSIONPACK
static void CG_DrawStatusBar( void ) {
	int			color;
	centity_t	*cent;
	playerState_t	*ps;
	int			value;
	vec4_t		hcolor;
	vec3_t		angles;
	vec3_t		origin;
        qhandle_t	handle;
        
	static float colors[4][4] = { 
//		{ 0.2, 1.0, 0.2, 1.0 } , { 1.0, 0.2, 0.2, 1.0 }, {0.5, 0.5, 0.5, 1} };
		{ 1.0f, 0.69f, 0.0f, 1.0f },    // normal
		{ 1.0f, 0.2f, 0.2f, 1.0f },     // low health
		{ 0.5f, 0.5f, 0.5f, 1.0f },     // weapon firing
		{ 1.0f, 1.0f, 1.0f, 1.0f } };   // health > 100

	if ( cg_drawStatus.integer == 0 ) {
		return;
	}

	if (cg_drawTeamBackground.integer) {
		// draw the team background
		if ( !(cg.snap->ps.pm_flags & PMF_FOLLOW) ) //If not following anybody:
			CG_DrawTeamBackground( 0, 420, 640, 60, 0.33f, cg.snap->ps.persistant[PERS_TEAM] );
		else //Sago: If we follow find the teamcolor of the guy we follow. It might not be our own team!
			CG_DrawTeamBackground( 0, 420, 640, 60, 0.33f, cgs.clientinfo[ cg.snap->ps.clientNum ].team );
	}

	cent = &cg_entities[cg.snap->ps.clientNum];
	ps = &cg.snap->ps;

	VectorClear( angles );

	// draw any 3D icons first, so the changes back to 2D are minimized
	if ( cent->currentState.weapon && cg_weapons[ cent->currentState.weapon ].ammoModel ) {
		origin[0] = 70;
		origin[1] = 0;
		origin[2] = 0;
		angles[YAW] = 90 + 20 * sin( cg.time / 1000.0 );
		CG_Draw3DModel( CHAR_WIDTH*3 + TEXT_ICON_SPACE, 432, ICON_SIZE, ICON_SIZE,
					   cg_weapons[ cent->currentState.weapon ].ammoModel, 0, origin, angles );
	}

	CG_DrawStatusBarHead( 185 + CHAR_WIDTH*3 + TEXT_ICON_SPACE );

	if( cg.predictedPlayerState.powerups[PW_REDFLAG] ) {
		CG_DrawStatusBarFlag( 185 + CHAR_WIDTH*3 + TEXT_ICON_SPACE + ICON_SIZE, TEAM_RED );
	} else if( cg.predictedPlayerState.powerups[PW_BLUEFLAG] ) {
		CG_DrawStatusBarFlag( 185 + CHAR_WIDTH*3 + TEXT_ICON_SPACE + ICON_SIZE, TEAM_BLUE );
	} else if( cg.predictedPlayerState.powerups[PW_NEUTRALFLAG] ) {
		CG_DrawStatusBarFlag( 185 + CHAR_WIDTH*3 + TEXT_ICON_SPACE + ICON_SIZE, TEAM_FREE );
	}

	if ( ps->stats[ STAT_ARMOR ] ) {
		origin[0] = 90;
		origin[1] = 0;
		origin[2] = -10;
		angles[YAW] = ( cg.time & 2047 ) * 360 / 2048.0;
		CG_Draw3DModel( 370 + CHAR_WIDTH*3 + TEXT_ICON_SPACE, 432, ICON_SIZE, ICON_SIZE,
					   cgs.media.armorModel, 0, origin, angles );
	}
        
        if( cgs.gametype == GT_HARVESTER || cgs.gametype == GT_TREASURE_HUNTER) {
		origin[0] = 90;
		origin[1] = 0;
		origin[2] = -10;
		angles[YAW] = ( cg.time & 2047 ) * 360 / 2048.0;
		if( cg.snap->ps.persistant[PERS_TEAM] == TEAM_BLUE ) {
			handle = cgs.gametype == GT_HARVESTER ? cgs.media.redCubeModel : cgs.media.blueCubeModel;
		} else {
			handle = cgs.gametype == GT_HARVESTER ? cgs.media.blueCubeModel : cgs.media.redCubeModel;
		}
		CG_Draw3DModel( 470 + CHAR_WIDTH*3 + TEXT_ICON_SPACE, 432, ICON_SIZE, ICON_SIZE, handle, 0, origin, angles );
	}
        
        
	//
	// ammo
	//
	if ( cent->currentState.weapon ) {
		value = ps->ammo[cent->currentState.weapon];
		if ( value > -1 ) {
			if ( cg.predictedPlayerState.weaponstate == WEAPON_FIRING
				&& cg.predictedPlayerState.weaponTime > 100 ) {
				// draw as dark grey when reloading
				color = 2;	// dark grey
			} else {
				if ( value >= 0 ) {
					color = 0;	// green
				} else {
					color = 1;	// red
				}
			}
			trap_R_SetColor( colors[color] );
			
			CG_DrawField (0, 432, 3, value, qfalse, CHAR_WIDTH, CHAR_HEIGHT);
			trap_R_SetColor( NULL );

			// if we didn't draw a 3D icon, draw a 2D icon for ammo
			if ( !cg_draw3dIcons.integer && cg_drawIcons.integer ) {
				qhandle_t	icon;

				icon = cg_weapons[ cg.predictedPlayerState.weapon ].ammoIcon;
				if ( icon ) {
					CG_DrawPic( CHAR_WIDTH*3 + TEXT_ICON_SPACE, 432, ICON_SIZE, ICON_SIZE, icon );
				}
			}
		}
	}

	//
	// health
	//
	value = ps->stats[STAT_HEALTH];
	if ( value > 100 ) {
		trap_R_SetColor( colors[3] );		// white
	} else if (value > 25) {
		trap_R_SetColor( colors[0] );	// green
	} else if (value > 0) {
		color = (cg.time >> 8) & 1;	// flash
		trap_R_SetColor( colors[color] );
	} else {
		trap_R_SetColor( colors[1] );	// red
	}

	// stretch the health up when taking damage
	CG_DrawField ( 185, 432, 3, value, qfalse, CHAR_WIDTH, CHAR_HEIGHT);
	CG_ColorForHealth( hcolor );
	trap_R_SetColor( hcolor );


	//
	// armor
	//
	value = ps->stats[STAT_ARMOR];
	if (value > 0 ) {
		trap_R_SetColor( colors[0] );
		CG_DrawField (370, 432, 3, value, qfalse, CHAR_WIDTH, CHAR_HEIGHT);
		trap_R_SetColor( NULL );
		// if we didn't draw a 3D icon, draw a 2D icon for armor
		if ( !cg_draw3dIcons.integer && cg_drawIcons.integer ) {
			CG_DrawPic( 370 + CHAR_WIDTH*3 + TEXT_ICON_SPACE, 432, ICON_SIZE, ICON_SIZE, cgs.media.armorIcon );
		}

	}
        
        //Skulls!
        if(cgs.gametype == GT_HARVESTER || cgs.gametype == GT_TREASURE_HUNTER)
        {
            value = ps->generic1;
            if (value > 0 ) {
                    trap_R_SetColor( colors[0] );
                    CG_DrawField (470, 432, 3, value, qfalse, CHAR_WIDTH, CHAR_HEIGHT);
                    trap_R_SetColor( NULL );
                    // if we didn't draw a 3D icon, draw a 2D icon for skull
                    if ( !cg_draw3dIcons.integer && cg_drawIcons.integer ) {
                            if( cg.snap->ps.persistant[PERS_TEAM] == TEAM_BLUE ) {
                                    handle = cgs.gametype == GT_HARVESTER ? cgs.media.redCubeIcon : cgs.media.blueCubeIcon;
                            } else {
                                    handle = cgs.gametype == GT_HARVESTER ? cgs.media.blueCubeIcon : cgs.media.redCubeIcon;
                            }
                            CG_DrawPic( 470 + CHAR_WIDTH*3 + TEXT_ICON_SPACE, 432, ICON_SIZE, ICON_SIZE, handle );
                    }

            }
        }
}
#endif

#define HUD_DAMAGE_TIME 500
#define HUD_DAMAGE_SIZE (48*2.25)
static void CG_DrawHudDamageIndicator(void) {
	int			t;
	int			maxTime;
	float color[4] = { 1.0, 0.0, 0.0, 0.5 };
	float x,y, w, h;
	//float damageModifier;
	float directionThreshold = 0.4;
	qboolean left, right, top, bottom;
	float size = HUD_DAMAGE_SIZE * cg_hudDamageIndicatorScale.value;
	float offsetFactor = MAX(0.0, MIN(1.0,cg_hudDamageIndicatorOffset.value));


	if (cg_hudDamageIndicator.integer != 1) {
		return;
	}

	if ( !cg.damageValue || !cg.snap ) {
		return;
	}

	maxTime = HUD_DAMAGE_TIME;
	t = cg.time - cg.damageTime;
	if ( t <= 0 || t >= maxTime ) {
		return;
	}

	//damageModifier = MIN(1.0, (float)cg.snap->ps.damageCount/100.0);

	//color[3] = (0.2 + 0.3 * damageModifier) * ( 1.0 - ((float)t / maxTime) );
	//color[3] = (0.4 + 0.5 * damageModifier) * ( 1.0 - ((float)t / maxTime) );
	color[3] = MAX(0.0, MIN(1.0, cg_hudDamageIndicatorAlpha.value)) * ( 1.0 - ((float)t / maxTime) );
	trap_R_SetColor(color);

	left = right = top = bottom = qfalse;
	top =    (cg.damageY > directionThreshold);
	bottom = (cg.damageY < -directionThreshold);
	left =   (cg.damageX < -directionThreshold);
	right =  (cg.damageX > directionThreshold);

	if (!(left || top || bottom || right)) {
		left = right = top = bottom = qtrue;
	}

	h = size;
	w = 4.0 * CG_HeightToWidth(h);
	x = (SCREEN_WIDTH - w)/2.0;
	if (bottom) {
		// bottom
		y = SCREEN_HEIGHT - h * (1-offsetFactor);
		CG_DrawPic( x, y, w, h, cgs.media.damageIndicatorBottom );
	}
	if (top) {
		// top
		y = 0 - h * offsetFactor;
		CG_DrawPic( x, y, w, h, cgs.media.damageIndicatorTop );
	}
	h = 4.0 * size;
	w = CG_HeightToWidth(size);
	y = (SCREEN_HEIGHT - h)/2.0;
	if (left) {
		// left
		x = 0 - w * offsetFactor;
		CG_DrawPic( x, y, w, h, cgs.media.damageIndicatorLeft );
	}
	if (right) {
		// right
		x = SCREEN_WIDTH - w * (1-offsetFactor);
		CG_DrawPic( x, y, w, h, cgs.media.damageIndicatorRight );
	}

	trap_R_SetColor(NULL);

}

#define HUD_MOVEMENT_SIZE (24)
static void CG_DrawMovementKeys(void) {
	float color[4] = { 1.0, 1.0, 1.0, 1.0 };
	float hue, sat, val;
	float x,y, w, h;
	qboolean left, right, up, down, jump, crouch;
	float size = HUD_MOVEMENT_SIZE * cg_hudMovementKeysScale.value;
	int movement_keys;


	if (cg_hudMovementKeys.integer != 1) {
		return;
	}

	if ( !cg.snap ) {
		return;
	}

	CG_PlayerColorFromString(cg_hudMovementKeysColor.string, &hue, &sat, &val);
	Q_HSV2RGB(hue,sat,val, color);
	color[3] = cg_hudMovementKeysAlpha.value;
	trap_R_SetColor(color);

	movement_keys = cg.predictedPlayerState.stats[STAT_MOVEMENT_KEYS];

	jump   = movement_keys & MOVEMENT_KEY_JUMP;
	crouch = movement_keys & MOVEMENT_KEY_CROUCH;
	up     = movement_keys & MOVEMENT_KEY_UP;
	down   = movement_keys & MOVEMENT_KEY_DOWN;
	left   = movement_keys & MOVEMENT_KEY_LEFT;
	right  = movement_keys & MOVEMENT_KEY_RIGHT;

	if (!(left || up || down || right || crouch || jump)) {
		return;
	}

	h = size;
	w = CG_HeightToWidth(h);
	x = (SCREEN_WIDTH - w)/2.0;
	y = (SCREEN_HEIGHT - h)/2.0 + h;
	if (down) {
		// down
		CG_DrawPic( x, y, w, h, cgs.media.movementKeyIndicatorDown );
	}
	if (crouch) {
		// crouch
		CG_DrawPic( x, y + h/4.0, w, h, cgs.media.movementKeyIndicatorCrouch );
	}
	y = (SCREEN_HEIGHT - h)/2.0 - h;
	if (up) {
		// up
		CG_DrawPic( x, y, w, h, cgs.media.movementKeyIndicatorUp );
	}
	if (jump) {
		// jump
		// y = 0 - h * offsetFactor;
		CG_DrawPic( x, y - h/4.0, w, h, cgs.media.movementKeyIndicatorJump );
	}
	y = (SCREEN_HEIGHT - h)/2.0;
	if (left) {
		// left
		x = (SCREEN_WIDTH - w)/2.0 - w;
		CG_DrawPic( x, y, w, h, cgs.media.movementKeyIndicatorLeft );
	}
	if (right) {
		// right
		x = (SCREEN_WIDTH - w)/2.0 + w;
		CG_DrawPic( x, y, w, h, cgs.media.movementKeyIndicatorRight );
	}

	trap_R_SetColor(NULL);

}

/*
===========================================================================================

  UPPER RIGHT CORNER

===========================================================================================
*/

/*
================
CG_DrawAttacker

================
*/
static float CG_DrawAttacker( float y ) {
	int			t;
	float		size;
	vec3_t		angles;
	const char	*info;
	const char	*name;
	int			clientNum;
	float color[4] = { 1.0, 1.0, 1.0, 1.0 };
	float char_width = CG_HeightToWidth(cg_attackerScale.value * MEDIUMCHAR_WIDTH);
	float char_height = cg_attackerScale.value * MEDIUMCHAR_HEIGHT;


	if ( cg.predictedPlayerState.stats[STAT_HEALTH] <= 0 ) {
		return y;
	}

	if ( !cg.attackerTime ) {
		return y;
	}

	clientNum = cg.predictedPlayerState.persistant[PERS_ATTACKER];
	if ( clientNum < 0 || clientNum >= MAX_CLIENTS || clientNum == cg.snap->ps.clientNum ) {
		return y;
	}

	t = cg.time - cg.attackerTime;
	if ( t > ATTACKER_HEAD_TIME ) {
		cg.attackerTime = 0;
		return y;
	}

	//size = ICON_SIZE * 1.25;
	size = ICON_SIZE * 0.75;

	angles[PITCH] = 0;
	angles[YAW] = 180;
	angles[ROLL] = 0;
	CG_DrawHead( SCREEN_WIDTH - CG_HeightToWidth(size), y, CG_HeightToWidth(size), size, clientNum, angles );

	info = CG_ConfigString( CS_PLAYERS + clientNum );
	name = Info_ValueForKey(  info, "n" );
	y += size;
	//CG_DrawBigString( 640 - ( Q_PrintStrlen( name ) * BIGCHAR_WIDTH), y, name, 0.5 );
	color[3] = 0.5;
	CG_DrawStringExtFloat( SCREEN_WIDTH - CG_DrawStrlen( name ) * char_width - CG_HeightToWidth(2),
		       	y,
		       	name,
		       	color, qfalse, qtrue,
			char_width,
			char_height,
		       	0 );

	return y + char_height + 2;
}

/*
================
CG_DrawSpeedMeter

================
*/
static float CG_DrawSpeedMeter( float y ) {
	char        *s;
	int         w;
	vec_t       *vel;
	int         speed;
	float	color[4];
	int char_width = CG_HeightToWidth(cg_speedScale.value * BIGCHAR_WIDTH);
	int char_height = cg_speedScale.value * BIGCHAR_WIDTH;

	/* speed meter can get in the way of the scoreboard */
	if ( cg.scoreBoardShowing ) {
		return y;
	}

	vel = cg.snap->ps.velocity;
	if (cg_drawSpeed3D.integer) { 
		speed = VectorLength(vel);
	} else {
		/* ignore vertical component of velocity */
		speed = sqrt(vel[0] * vel[0] + vel[1] * vel[1]);
	}


	color[0] = color[1] = color[2] = 1.0;
	color[3] = cg_speedAlpha.value;

	if (cg_drawSpeed.integer == 1) {
		s = va( "%iu/s", speed );
		w = CG_DrawStrlen( s ) * char_width;

		/* top left-hand corner of screen */
		//CG_DrawBigString( 635 - w, y + 2, s, 1.0F);
		CG_DrawStringExt( 635 -w, y + 2, s, color, qfalse, qtrue, char_width, char_height, 0 );
		return y + char_height + 4;
	} else {
		s = va( "%i", speed );
		w = CG_DrawStrlen( s ) * char_width;

		/* center of screen */
		//CG_DrawBigString( 320 - w / 2, 300, s, 1.0F);
		CG_DrawStringExt( 320 - w / 2, 300, s, color, qfalse, qtrue, char_width, char_height, 0 );
		return y;
	}
}

/*
==================
CG_DrawSnapshot
==================
*/
static float CG_DrawSnapshot( float y ) {
	char		*s;
	int			w;

	s = va( "time:%i snap:%i cmd:%i", cg.snap->serverTime, 
		cg.latestSnapshotNum, cgs.serverCommandSequence );
	w = CG_DrawStrlen( s ) * BIGCHAR_WIDTH;

	CG_DrawBigString( 635 - w, y + 2, s, 1.0F);

	return y + BIGCHAR_HEIGHT + 4;
}

#define	FPS_FRAMES	4
static int OVA_LegacyFPS( void ) {
	static int	previousTimes[FPS_FRAMES];
	static int	index;
	int		i, total;
	static	int	previous;
	int		t, frameTime;

	// don't use serverTime, because that will be drifting to
	// correct for internet lag changes, timescales, timedemos, etc
	t = trap_Milliseconds();
	frameTime = t - previous;
	previous = t;

	previousTimes[index % FPS_FRAMES] = frameTime;
	index++;
	if ( index > FPS_FRAMES ) {
		// average multiple frames together to smooth changes out a bit
		total = 0;
		for ( i = 0 ; i < FPS_FRAMES ; i++ ) {
			total += previousTimes[i];
		}
		if ( !total ) {
			total = 1;
		}
		return 1000 * FPS_FRAMES / total;
	}

	return -1;
}

static qboolean ovaFpsHighResolution, ovaPresentedFps;
static int ovaPresentedFpsValue, ovaPresentedFpsNextPoll;
static struct {unsigned int windowStart, frames, nextCheck; int lastFrame, lastFPS; float smoothed;} ovaFpsClock;
static qboolean OVA_FPSNativeVersionSupported(const char *version) {
    int v[4]={0,0,0,0},n=0,value,digits;
    const char *p=version,*prefix="OpenVampArena ";
    /* QVM sscanf ignores literals and returns zero: do not use it for this
     * native-import safety check. Parse once at initialization, bounded. */
    while(*prefix)if(*p++!=*prefix++)return qfalse;
    if (*p == 'v') ++p;
    while(n<4) {
        value=digits=0;
        while(*p>='0' && *p<='9') {
            if(++digits>3)return qfalse;
            value=value*10+(*p++-'0');
        }
        if(!digits)return qfalse;
        v[n++]=value;
        if(*p!='.')break;
        if(n==4)return qfalse;
        p++;
    }
    if(n<2 || (*p && *p!=' '))return qfalse;
    return v[0]>0 || (v[0]==0 && v[1]>9) ||
        (v[0]==0 && v[1]==9 && v[2]>7) ||
        (v[0]==0 && v[1]==9 && v[2]==7 && v[3]>=6);
}
void CG_InitFPSClock(void) {
    char capability[8],version[192];
    memset(&ovaFpsClock,0,sizeof(ovaFpsClock));ovaFpsClock.lastFrame=-1;ovaFpsClock.lastFPS=-1;
    trap_Cvar_VariableStringBuffer("cl_ovaHighResolutionClock",capability,sizeof(capability));
    trap_Cvar_VariableStringBuffer("version",version,sizeof(version));
    /* A user-created capability on an older native client must not invoke an
     * unknown trap. Native version is ROM; old engines retain the original API. */
    ovaFpsHighResolution=!strcmp(capability,"1") && OVA_FPSNativeVersionSupported(version);
    trap_Cvar_VariableStringBuffer("cl_ovaPresentedFPS",capability,sizeof(capability));
    ovaPresentedFps = capability[0] != '\0';
    ovaPresentedFpsValue = -1;
    ovaPresentedFpsNextPoll = 0;
}
#define OVA_FPS_CHECK_US 75000u
#define OVA_FPS_WINDOW_US 225000u
static int CG_FPS(void) {
    unsigned int now, elapsed;
    float sample;
    qboolean drop;
    if (ovaPresentedFps) {
        const int milliseconds = trap_Milliseconds();
        if (milliseconds >= ovaPresentedFpsNextPoll || milliseconds < ovaPresentedFpsNextPoll - 50) {
            char value[16];
            trap_Cvar_VariableStringBuffer("cl_ovaPresentedFPS",value,sizeof(value));
            ovaPresentedFpsValue = atoi(value);
            ovaPresentedFpsNextPoll = milliseconds + 50;
        }
        return ovaPresentedFpsValue;
    }
    if (!ovaFpsHighResolution) return OVA_LegacyFPS();
    if (ovaFpsClock.lastFrame == cg.clientFrame) return ovaFpsClock.lastFPS;
    now = trap_OVA_Microseconds();
    if (ovaFpsClock.lastFrame < 0 ||
        (unsigned int)cg.clientFrame - (unsigned int)ovaFpsClock.lastFrame != 1u) {
        ovaFpsClock.frames = 0;
        ovaFpsClock.windowStart = now;
        ovaFpsClock.nextCheck = OVA_FPS_CHECK_US;
        ovaFpsClock.lastFrame = cg.clientFrame;
        return ovaFpsClock.lastFPS = -1;
    }
    ovaFpsClock.lastFrame = cg.clientFrame;
    elapsed = now - ovaFpsClock.windowStart;
    ovaFpsClock.frames++;
    if (elapsed < ovaFpsClock.nextCheck && ovaFpsClock.frames < 4000u)
        return ovaFpsClock.lastFPS;
    /* The clock cannot resolve a sample above one frame per microsecond. */
    if (elapsed >= ovaFpsClock.frames) {
        sample = (ovaFpsClock.frames * 1000000u) / (float)elapsed;
        drop = ovaFpsClock.lastFPS >= 0 && sample < .8f * ovaFpsClock.smoothed;
        if (elapsed < OVA_FPS_WINDOW_US && ovaFpsClock.frames < 4000u && !drop) {
            ovaFpsClock.nextCheck = elapsed < 2u * OVA_FPS_CHECK_US
                ? 2u * OVA_FPS_CHECK_US : OVA_FPS_WINDOW_US;
            return ovaFpsClock.lastFPS;
        }
        /* Early checks only accelerate real drops. Every ordinary window
         * contributes, including differences smaller than one displayed FPS. */
        ovaFpsClock.smoothed = (drop || ovaFpsClock.lastFPS < 0) ? sample
            : .75f * sample + .25f * ovaFpsClock.smoothed;
        ovaFpsClock.lastFPS = (int)(ovaFpsClock.smoothed + .5f);
    }
    ovaFpsClock.frames = 0;
    ovaFpsClock.windowStart = now;
    ovaFpsClock.nextCheck = OVA_FPS_CHECK_US;
    return ovaFpsClock.lastFPS;
}

/*
==================
CG_DrawFPS
==================
*/
static void CG_DrawLatencyStack( void ) {
    char report[192], renderer[24], *line, *cut;
    int i, height, width, y;
    vec4_t color={1,1,1,1};
    trap_Cvar_VariableStringBuffer("cl_renderer",renderer,sizeof(renderer));
    if (Q_stricmp(renderer,"vulkan")) Q_strncpyz(report,"Timings: Vulkan only",sizeof(report));
    else trap_Cvar_VariableStringBuffer("r_latencyReport",report,sizeof(report));
    height=(int)(16*cg_fpsScale.value);
    width=CG_HeightToWidth(10*cg_fpsScale.value);
    y=2+(cg_drawFPS.integer==1?height+4:0);
    color[3]=cg_fpsAlpha.value;
    for (i=0,line=report;i<4 && *line;++i) {
        cut=strstr(line," | ");
        if (cut) *cut=0;
        CG_DrawStringExt(635-(int)strlen(line)*width,y,line,color,qfalse,qtrue,width,height,0);
        y+=height+4;
        if (!cut) break;
        line=cut+3;
    }
}

static float CG_DrawFPS( float y ) {
	static char fpsText[24];
	static int lastFPS = -1, cells;
	int		w;
	int		fps;
	float	color[4];
	int	char_height = 16 * cg_fpsScale.value;
	int	char_width = CG_HeightToWidth(10 * cg_fpsScale.value);

	fps = CG_FPS();
	if ( fps != -1 ) {
		if (fps != lastFPS) {
			lastFPS = fps;
			Com_sprintf(fpsText,sizeof(fpsText),"%ifps",fps);
			cells = strlen(fpsText);
		}

		color[0] = color[1] = color[2] = 1.0;
		color[3] = cg_fpsAlpha.value;
		if (cg_drawFPS.integer == 1) {
			w = cells * char_width;
			CG_DrawStringExt( 635-w, y + 2, fpsText, color, qfalse, qtrue, char_width, char_height, 0 );
		} else if (cg_drawFPS.integer == 2 || cg_drawFPS.integer == 3) {
			char_width *= 0.75;
			char_height *= 0.75;
			w = cells * char_width;
			CG_DrawStringExt( SCREEN_WIDTH - (48 + w)/2.0, SCREEN_HEIGHT - 48*1.0/3.0 - char_height/2.0,
				fpsText, color, qfalse, qtrue, char_width, char_height, 0 );
		}
	}

	return y + char_height + 4;
}

/*
=================
CG_DrawTimer
=================
*/
static float CG_DrawTimer( float y ) {
	char		*s;
	int			w;
	int			mins, seconds, tens;
	int			msec;
	float	color[4];
	int char_width = CG_HeightToWidth(BIGCHAR_WIDTH * cg_timerScale.value);
	int char_height = BIGCHAR_HEIGHT * cg_timerScale.value;
	qboolean negative = qfalse;

	color[0] = color[1] = color[2] = 1.0;
	color[3] = cg_timerAlpha.value*.75f;

	msec = cg.time - cgs.levelStartTime - cgs.timeoutOvertime;

	if (msec < 0) {
		msec = -msec;
		negative = qtrue;
	}

	seconds = msec / 1000;
	mins = seconds / 60;
	seconds -= mins * 60;
	tens = seconds / 10;
	seconds -= tens * 10;

	s = va( "%s%i:%i%i", negative ? "-" : "", mins, tens, seconds );
	w = CG_DrawStrlen( s ) * char_width;
	//CG_DrawBigString( 635 - w, y + 2, s, 1.0F);
	switch (cg_timerPosition.integer) {
		case 1:
			CG_DrawStringExt( (SCREEN_WIDTH-w)/2.0, 10, s, color, qfalse, qtrue, char_width, char_height, 0 );
			return y;
			break;
	        case 2:
			CG_DrawStringExt( (SCREEN_WIDTH-w)/2.0,
					  SCREEN_HEIGHT/2 + cg_crosshairSize.integer,
					  s, color, qfalse, qtrue, char_width, char_height, 0 );
			return y;
			break;
	        case 3:
			CG_DrawStringExt( (SCREEN_WIDTH-w)/2.0,
					  SCREEN_HEIGHT / 2 - cg_crosshairSize.integer - char_height,
					  s, color, qfalse, qtrue, char_width, char_height, 0 );
			return y;
			break;
		default:
			CG_DrawStringExt( 635-w, y+2, s, color, qfalse, qtrue, char_width, char_height, 0 );
			return y + char_height + 4;
			break;
	}

}

/*
=================
CG_DrawTimeout
=================
*/
static float CG_DrawTimeout( float y ) {
	char		*s;
	int			w;
	int			mins, seconds, tens;
	int			msec;
	float	color[4];
	int char_width = CG_HeightToWidth(BIGCHAR_WIDTH * cg_timerScale.value);
	int char_height = BIGCHAR_HEIGHT * cg_timerScale.value;

	if (cg.time >= cgs.timeoutEnd) {
		return y;
	}

	color[0] = color[1] = 0.0;
       	color[2] = 1.0;
	color[3] = cg_timerAlpha.value;

	msec = cgs.timeoutEnd - cg.time;

	seconds = msec / 1000;
	mins = seconds / 60;
	seconds -= mins * 60;
	tens = seconds / 10;
	seconds -= tens * 10;

	s = va( "Timeout ends: %i:%i%i", mins, tens, seconds );
	w = CG_DrawStrlen( s ) * char_width;

	//CG_DrawBigString( 635 - w, y + 2, s, 1.0F);
	CG_DrawStringExt( 635-w, y+2, s, color, qfalse, qtrue, char_width, char_height, 0 );

	return y + char_height + 4;
}

/*
CG_DrawDoubleDominationThings
 *
 *Sago: Might be relevant for debugging missionpack.
*/

/*static float CG_DrawDoubleDominationThings( float y ) {
	char		*s;
	int			w;
	int 		statusA, statusB;
	statusA = cgs.redflag;
	statusB = cgs.blueflag;

	if(statusA == TEAM_NONE) {
		s = va("Point A not spawned");
	} else
	if(statusA == TEAM_FREE) {
		s = va("Point A is not controlled");
	} else
	if(statusA == TEAM_RED) {
		s = va("Point A is controlled by RED");
	} else
	if(statusA == TEAM_BLUE) {
		s = va("Point A is controlled by BLUE");
	} else
		s = va("Point A has an error");
	w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
	CG_DrawSmallString( 635 - w, y + 2, s, 1.0F);
	y+=SMALLCHAR_HEIGHT+4;

	if(statusB == TEAM_NONE) {
		s = va("Point B not spawned");
	} else
	if(statusB == TEAM_FREE) {
		s = va("Point B is not controlled");
	} else
	if(statusB == TEAM_RED) {
		s = va("Point B is controlled by RED");
	} else
	if(statusB == TEAM_BLUE) {
		s = va("Point B is controlled by BLUE");
	} else
		s = va("Point B has an error");
	w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
	CG_DrawSmallString( 635 - w, y + 2, s, 1.0F);

	if( ( ( statusB == statusA ) && ( statusA == TEAM_RED ) ) ||
		( ( statusB == statusA ) && ( statusA == TEAM_BLUE ) ) ) {
		s = va("Capture in: %i",(cgs.timetaken+10*1000-cg.time)/1000+1);
		w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
		y+=SMALLCHAR_HEIGHT+4;
		CG_DrawSmallString( 635 - w, y + 2, s, 1.0F);
	}

	return y + SMALLCHAR_HEIGHT+4;
}*/

/*
=================
CG_DrawLMSmode
=================
*/

static float CG_DrawLMSmode( float y ) {
	char		*s;
	int		w;

	if(cgs.lms_mode == 0) {
		s = va("LMS: Point/round + OT");
	} else
	if(cgs.lms_mode == 1) {
		s = va("LMS: Point/round - OT");
	} else
	if(cgs.lms_mode == 2) {
		s = va("LMS: Point/kill + OT");
	} else
	if(cgs.lms_mode == 3) {
		s = va("LMS: Point/kill - OT");
	} else
		s = va("LMS: Unknown mode");

	w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
	CG_DrawSmallString( 635 - w, y + 2, s, 1.0F);

	return y + SMALLCHAR_HEIGHT+4;
}

/*
=================
CG_DrawCTFoneway
=================
*/

static float CG_DrawCTFoneway( float y ) {
	char		*s;
	int		w;
	vec4_t		color;

	if(cgs.gametype != GT_CTF_ELIMINATION)
		return y;

	memcpy(color,g_color_table[ColorIndex(COLOR_WHITE)],sizeof(color));

	if( (cgs.elimflags&EF_ONEWAY)==0) {
		return y; //nothing to draw
	} else
	if(cgs.attackingTeam == TEAM_BLUE) {
		memcpy(color,g_color_table[ColorIndex(COLOR_BLUE)],sizeof(color));
		s = va("Blue team on offence");
	} else
	if(cgs.attackingTeam == TEAM_RED) {
		memcpy(color,g_color_table[ColorIndex(COLOR_RED)],sizeof(color));
		s = va("Red team on offence");
	} else
		s = va("Unknown team on offence");

	w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
	CG_DrawSmallStringColor( 635 - w, y + 2, s, color);

	return y + SMALLCHAR_HEIGHT+4;
}

/*
=================
CG_DrawEliminationDeathMessage
=================
*/

/*static float CG_DrawEliminationDeathMessage( float y ) {
	char		*s;
	int			w;

	s = va("You are waiting for a new round");
	w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
	CG_DrawSmallString( 635 - w, y + 2, s, 1.0F);

	return y + SMALLCHAR_HEIGHT+4;
}*/

/*
=================
CG_DrawDomStatus
=================
*/

static float CG_DrawDomStatus( float y ) {
	int 		i,w; 
	char		*s;
	vec4_t		color;
	
	for(i = 0;i < cgs.domination_points_count;i++) {
		switch(cgs.domination_points_status[i]) {
			case TEAM_RED:
				memcpy(color,g_color_table[ColorIndex(COLOR_RED)],sizeof(color));
				break;
			case TEAM_BLUE:
				memcpy(color,g_color_table[ColorIndex(COLOR_BLUE)],sizeof(color));
				break;
			default:
				memcpy(color,g_color_table[ColorIndex(COLOR_WHITE)],sizeof(color));
				break;			
		}
		
		s = va("%s",cgs.domination_points_names[i]);
		w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
		CG_DrawSmallStringColor( 635 - w, y + 2, s, color);
		y += SMALLCHAR_HEIGHT+4;
			
	}

	return y;
}


/*
=================
CG_DrawEliminationTimer
=================
*/
static float CG_DrawEliminationTimer( float y ) {
	char		*s;
	float			w;
	int			mins, seconds, tens, sec;
	int			msec;
	vec4_t			color;
	const char	*st;
	//float scale;
	int cw;
	int rst;

        

	rst = cgs.roundStartTime;

        if(cg.time>rst && !cgs.roundtime) {
            return y;
        }

	//default color is white
	memcpy(color,g_color_table[ColorIndex(COLOR_WHITE)],sizeof(color));

	//msec = cg.time - cgs.levelStartTime;
	if(cg.time>rst) //We are started
	{
		msec = cgs.roundtime*1000 - (cg.time -rst);
		if(msec<=30*1000-1) //<= 30 seconds
			memcpy(color,g_color_table[ColorIndex(COLOR_YELLOW)],sizeof(color));
		if(msec<=10*1000-1) //<= 10 seconds
			memcpy(color,g_color_table[ColorIndex(COLOR_RED)],sizeof(color));
		msec += 1000; //120-1 instead of 119-0
	}
	else
	{
		//Warmup
		msec = -cg.time +rst;
		memcpy(color,g_color_table[ColorIndex(COLOR_GREEN)],sizeof(color));
		sec = msec/1000;
		msec += 1000; //5-1 instead of 4-0
/***
Lots of stuff
****/
	if(cg.warmup == 0 && cgs.gametype != GT_ELIMINATION)
	{
		st = va( "Round in: %i", sec + 1 );
		if ( sec != cg.warmupCount ) {
			cg.warmupCount = sec;
			switch ( sec ) {
			case 0:
				trap_S_StartLocalSound( cgs.media.count1Sound, CHAN_ANNOUNCER );
				break;
			case 1:
				trap_S_StartLocalSound( cgs.media.count2Sound, CHAN_ANNOUNCER );
				break;
			case 2:
				trap_S_StartLocalSound( cgs.media.count3Sound, CHAN_ANNOUNCER );
				break;
			default:
				break;
			}
		} 
		//scale = 0.45f;
		switch ( cg.warmupCount ) {
		case 0:
			cw = 28;
			//scale = 0.54f;
			break;
		case 1:
			cw = 24;
			//scale = 0.51f;
			break;
		case 2:
			cw = 20;
			//scale = 0.48f;
			break;
		default:
			cw = 16;
			//scale = 0.45f;
			break;
		}

    if(cgs.gametype==GT_ELIMINATION && cg.time<cgs.ovaOvertimeEnd && cgs.ovaOvertimeRound>0) {
        st=va("OVERTIME ROUND %02i",cgs.ovaOvertimeRound);cw=16;
    }
	#ifdef MISSIONPACK
			//w = CG_Text_Width(s, scale, 0);
			//CG_Text_Paint(320 - w / 2, 125, scale, colorWhite, st, 0, 0, ITEM_TEXTSTYLE_SHADOWEDMORE);
	#else
                
                    w = CG_DrawStrlen( st );
                    CG_DrawStringExt( 320 - CG_HeightToWidth(w * (float)cw/2.0), 70, st, colorWhite,
				qfalse, qtrue, (int)CG_HeightToWidth(cw), (int)(cw * 1.5), 0 );
	#endif
	}
/*
Lots of stuff
*/
	}

	seconds = msec / 1000;
	mins = seconds / 60;
	seconds -= mins * 60;
	tens = seconds / 10;
	seconds -= tens * 10;

	if(msec>=0)
		s = va( " %i:%i%i", mins, tens, seconds );
	else
		s = va( " Overtime");
	w = CG_DrawStrlen( s ) * CG_HeightToWidth(BIGCHAR_WIDTH);
	
	color[3]*=.75f;
	CG_DrawStringExt( 635 -w , y + 2, s, color, qtrue, qtrue, CG_HeightToWidth(BIGCHAR_WIDTH), BIGCHAR_HEIGHT, 0 );

	return y + BIGCHAR_HEIGHT + 4;
}

/*
=================
CG_DrawTreasureHuntTimer
=================
*/
static float CG_DrawTreasureHuntTimer( float y ) {
	char		*s, *phase;
	float			w;
	int			mins, seconds, sec;
	int			msec = -1;
	vec4_t			color;
	const char	*st;
	int cw;
	int rst;


	rst = cgs.th_roundStart;

	//default color is white
	memcpy(color,g_color_table[ColorIndex(COLOR_WHITE)],sizeof(color));

	if (rst == 0) {
		return y;
	}

	switch (cgs.th_phase) {
		case TH_INIT:
		case TH_HIDE:
			phase = "Hiding";
			break;
		case TH_INTER:
		case TH_SEEK:
			phase = "Seeking";
			break;
		default:
			return y;
			break;
	}

	//msec = cg.time - cgs.levelStartTime;
	if(cg.time > rst) { //We are started
		if (cgs.th_roundDuration > 0) {
			msec = cgs.th_roundDuration*1000 - (cg.time - rst);
			if(msec<=30*1000-1) //<= 30 seconds
				memcpy(color,g_color_table[ColorIndex(COLOR_YELLOW)],sizeof(color));
			if(msec<=10*1000-1) //<= 10 seconds
				memcpy(color,g_color_table[ColorIndex(COLOR_RED)],sizeof(color));
			msec += 1000; //120-1 instead of 119-0
		}
	}
	else
	{
		//Warmup
		msec = - cg.time + rst;
		memcpy(color,g_color_table[ColorIndex(COLOR_GREEN)],sizeof(color));
		sec = msec/1000;
		msec += 1000; //5-1 instead of 4-0

		if(cg.warmup == 0)
		{
			st = va( "%s in: %i", phase,sec + 1 );
			if ( sec != cg.warmupCount ) {
				cg.warmupCount = sec;
				switch ( sec ) {
					case 0:
						trap_S_StartLocalSound( cgs.media.count1Sound, CHAN_ANNOUNCER );
						break;
					case 1:
						trap_S_StartLocalSound( cgs.media.count2Sound, CHAN_ANNOUNCER );
						break;
					case 2:
						trap_S_StartLocalSound( cgs.media.count3Sound, CHAN_ANNOUNCER );
						break;
					default:
						break;
				}
			} 
			switch ( cg.warmupCount ) {
				case 0:
					cw = 28;
					break;
				case 1:
					cw = 24;
					break;
				case 2:
					cw = 20;
					break;
				default:
					cw = 16;
					break;
			}


			w = CG_DrawStrlen( st );
			CG_DrawStringExt( 320 - CG_HeightToWidth(w * (float)cw/2.0), 70, st, colorWhite,
					qfalse, qtrue, (int)CG_HeightToWidth(cw), (int)(cw * 1.5), 0 );
		}
	}

	seconds = msec / 1000;
	mins = seconds / 60;
	seconds -= mins * 60;


	if(msec>=0)
		s = va( "%.1s %i:%02i", phase, mins, seconds );
	else
		s = va( "%s", phase);
	w = CG_DrawStrlen( s ) * CG_HeightToWidth(BIGCHAR_WIDTH);
	
	CG_DrawStringExt( 635 -w , y + 2, s, color, qtrue, qtrue, CG_HeightToWidth(BIGCHAR_WIDTH), BIGCHAR_HEIGHT, 0 );

	return y + BIGCHAR_HEIGHT + 4;
}


static void CG_DrawHealthBar(float x, float y, float width, float height, int health, int armor) {
	int hp = CG_GetTotalHitPoints(health, armor);
	float r = hp/400.0;
	float color[4];

	
	if (r > 1.0) {
		r = 1.0;
	}

	// CROSSREF CG_GetPlayerSpriteShader()
	if (hp > 300) {
		color[0] = 0.0;
		color[1] = 0.31;
		color[2] = 1.0;
	} else if (hp > 200) {
		color[0] = 0.0;
		color[1] = 1.0;
		color[2] = 1.0;
	} else if (hp > 150) {
		color[0] = 0.0;
		color[1] = 1.0;
		color[2] = 0.0;
	} else if (hp > 100) {
		color[0] = 1.0;
		color[1] = 1.0;
		color[2] = 0.0;
	} else if (hp > 80) {
		color[0] = 1.0;
		color[1] = 0.47;
		color[2] = 0.0;
	} else {
		color[0] = 1.0;
		color[1] = 0.0;
		color[2] = 0.0;
	}

	color[3] = 0.6;
	CG_FillRect(x, y, r*width, height, color);
	color[0] = 0.5;
	color[1] = 0.5;
	color[2] = 0.5;
	color[3] = 0.6;
	CG_DrawRect(x, y, width, height, 1, color);

}

static vec_t *CG_GetColorFromLocation(const char *loc) {
	qboolean red = Q_stristr(loc, "red") != NULL;
	qboolean blue = Q_stristr(loc, "blue") != NULL;

	if (red && !blue) {
		return g_color_table[ColorIndex(COLOR_RED)];
	} else if (blue && !red) {
		return g_color_table[ColorIndex(COLOR_BLUE)];
	} else if (Q_stristr(loc, "mega")) {
		return  g_color_table[ColorIndex(COLOR_CYAN)];
	}
	return g_color_table[ColorIndex(COLOR_WHITE)];
}

/*
=================
CG_DrawTeamOverlay
=================
*/

static float CG_DrawTeamOverlay( float y, qboolean right, qboolean upper ) {
	float x, w, h, xx;
	int i, j, len;
	const char *p;
	vec4_t		hcolor;
	int pwidth, lwidth;
	int plyrs;
	char st[16];
	clientInfo_t *ci;
	gitem_t	*item;
	int ret_y, count;
	float char_width = 8 * cg_teamOverlayScale.value;
	float char_height = 12 * cg_teamOverlayScale.value;
	int team = TEAM_SPECTATOR;

	if ( !cg_drawTeamOverlay.integer ) {
		return y;
	}
	if ( cg.snap->ps.pm_flags & PMF_FOLLOW ) {
		if (!cgs.clientinfo[ cg.snap->ps.clientNum ].infoValid) {
			return y;
		}
		team = cgs.clientinfo[ cg.snap->ps.clientNum ].team;
	} else {
		team = cg.snap->ps.persistant[PERS_TEAM];
	}

	if (team != TEAM_BLUE && team != TEAM_RED) { 
		return y; // Not on any team
	}

	plyrs = 0;

	// max player name width
	pwidth = 0;
	count = (numSortedTeamPlayers > 8) ? 8 : numSortedTeamPlayers;
	for (i = 0; i < count; i++) {
		ci = cgs.clientinfo + sortedTeamPlayers[i];
		if ( ci->infoValid && ci->team == cg.snap->ps.persistant[PERS_TEAM]) {
			plyrs++;
			len = ci->ovaPreparedName.counts[OVA_NAME_STATIC_SLOT];
			if (len > pwidth)
				pwidth = len;
		}
	}

	if (!plyrs)
		return y;

	if (pwidth > TEAM_OVERLAY_MAXNAME_WIDTH)
		pwidth = TEAM_OVERLAY_MAXNAME_WIDTH;

	// max location name width
	lwidth = 0;
	for (i = 1; i < MAX_LOCATIONS; i++) {
		p = CG_ConfigString(CS_LOCATIONS + i);
		if (p && *p) {
			len = CG_DrawStrlen(p);
			if (len > lwidth)
				lwidth = len;
		}
	}

	if (lwidth > TEAM_OVERLAY_MAXLOCATION_WIDTH)
		lwidth = TEAM_OVERLAY_MAXLOCATION_WIDTH;

	w = CG_HeightToWidth((pwidth + lwidth + 5 + 7) * char_width);

	if ( right )
		x = 640 - w;
	else
		x = 0;

	h = plyrs * char_height;

	if ( upper ) {
		ret_y = y + h;
	} else {
		y -= h;
		ret_y = y;
	}

	if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_RED ) {
		hcolor[0] = 1.0f;
		hcolor[1] = 0.0f;
		hcolor[2] = 0.0f;
		hcolor[3] = 0.33f;
	} else { // if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_BLUE )
		hcolor[0] = 0.0f;
		hcolor[1] = 0.0f;
		hcolor[2] = 1.0f;
		hcolor[3] = 0.33f;
	}
	// don't draw blue background
	//trap_R_SetColor( hcolor );
	//CG_DrawPic( x, y, w, h, cgs.media.teamStatusBar );
	//trap_R_SetColor( NULL );

	for (i = 0; i < count; i++) {
		ci = cgs.clientinfo + sortedTeamPlayers[i];
		if ( ci->infoValid && ci->team == cg.snap->ps.persistant[PERS_TEAM]) {
			if (ci->powerups & (( 1<< PW_REDFLAG ) | ( 1<<PW_BLUEFLAG))) {
				hcolor[0] = 1.0f;
				hcolor[1] = 1.0f;
				hcolor[2] = 1.0f;
				hcolor[3] = 0.25;
				trap_R_SetColor( hcolor );
				CG_FillRect( x, y, w, char_height, hcolor);
				trap_R_SetColor( NULL );
			}

			hcolor[0] = hcolor[1] = hcolor[2] = hcolor[3] = 1.0;

			xx = x + CG_HeightToWidth(char_width);

            CG_DrawStaticName(xx,y,&ci->ovaPreparedName,hcolor,
                                CG_HeightToWidth(char_width),char_height,pwidth);

			xx = x + CG_HeightToWidth(char_width * (pwidth + 2));

			CG_DrawHealthBar(xx, y,
					       	CG_HeightToWidth(char_width * 9),
					       	char_height,
					      	ci->health, ci->armor);

			CG_GetColorForHealth( ci->health, ci->armor, hcolor );

			if (cgs.gametype != GT_ELIMINATION || ci->health > 0) {
				Com_sprintf (st, sizeof(st), "%3i %i", ci->health,	ci->armor);
			} else if (ci->respawnTime > 0 ) {
				hcolor[0] = hcolor[1] = 1.0;
				hcolor[2] = 0.0;
				hcolor[3] = 1.0;
				Com_sprintf (st, sizeof(st), "re: %i", MAX(0,(int)ceil(((float)(ci->respawnTime - cg.time)/1000.0))));
			} else {
				st[0] = '\0';
			}

			xx = x + CG_HeightToWidth(char_width * (pwidth + 2 + 1));

			CG_DrawStringExtFloat( xx, y,
				st, hcolor, qfalse, qfalse,
				CG_HeightToWidth(char_width), char_height, 0 );

			// draw weapon icon
			xx += CG_HeightToWidth(char_width * 3);

			if ( cg_weapons[ci->curWeapon].weaponIcon ) {
				CG_DrawPic( xx, y, CG_HeightToWidth(char_width), char_height, 
					cg_weapons[ci->curWeapon].weaponIcon );
			} else if (cgs.gametype != GT_ELIMINATION) {
				CG_DrawPic( xx, y, CG_HeightToWidth(char_width), char_height, 
					cgs.media.deferShader );
			}


			hcolor[0] = hcolor[1] = hcolor[2] = hcolor[3] = 1.0;

			if (lwidth) {
				vec_t *autocolor = hcolor;
				p = CG_ConfigString(CS_LOCATIONS + ci->location);
				if (!p || !*p) {
					p = "unknown";
				} else if (cg_teamOverlayAutoColor.integer) {
					autocolor = CG_GetColorFromLocation(p);
				}
				//len = CG_DrawStrlen(p);
				//if (len > lwidth)
				//	len = lwidth;

//				xx = x + TINYCHAR_WIDTH * 2 + TINYCHAR_WIDTH * pwidth + 
//					((lwidth/2 - len/2) * TINYCHAR_WIDTH);
				xx = x + CG_HeightToWidth(char_width * (3 + pwidth + 9));
				CG_DrawStringExtFloat( xx, y,
					p, autocolor, qfalse, qfalse, CG_HeightToWidth(char_width), char_height,
					lwidth);
			}

			// Draw powerup icons
			if (right) {
				xx = x;
			} else {
				xx = x + w - CG_HeightToWidth(char_width);
			}
			for (j = 0; j <= PW_NUM_POWERUPS; j++) {
				if (ci->powerups & (1 << j)) {

					item = BG_FindItemForPowerup( j );

					if (item) {
						CG_DrawPic( xx, y, CG_HeightToWidth(char_width), char_height, 
						trap_R_RegisterShader( item->icon ) );
						if (right) {
							xx -= CG_HeightToWidth(char_width);
						} else {
							xx += CG_HeightToWidth(char_width);
						}
					}
				}
			}
			// Draw pinglocation marker
			if (ci->lastPinglocationTime > 0 && cg.time - ci->lastPinglocationTime < cg_pingLocationTime.integer) {
				CG_DrawPic( xx, y, CG_HeightToWidth(char_width), char_height, cgs.media.pingLocation);
				//if (right) {
				//	xx -= CG_HeightToWidth(char_width);
				//} else {
				//	xx += CG_HeightToWidth(char_width);
				//}
			}

			y += char_height;
		}
	}

	return ret_y;
//#endif
}

//static float CG_DrawFollowMessage( float y ) {
//	char		*s;
//	int			w;	
//
//	if ( !(cg.snap->ps.pm_flags & PMF_FOLLOW) || ( ( cgs.elimflags & EF_NO_FREESPEC ) && BG_IsElimTeamGT(cgs.gametype) ) ) {
//		return y;
//	}
//
//	s = va("USE_ITEM to stop following");
//	w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
//	CG_DrawSmallString( 635 - w, y + 2, s, 1.0F);
//
//	return y + SMALLCHAR_HEIGHT+4;
//}

#define SCORE_BACKGROUND_ALPHA 0.33f
void CG_GetScoreColor(int team, float *color) {
	color[3] = SCORE_BACKGROUND_ALPHA;
	switch (team) {
		case TEAM_RED:
			color[0] = 1.0;
			color[1] = 0.0;
			color[2] = 0.0;
			break;
		case TEAM_BLUE:
			//color[0] = 0.0;
			//color[1] = 0.8;
			//color[2] = 1.0;

			//color[0] = 0.0;
			//color[1] = 0.0;
			//color[2] = 1.0;

			color[0] = 0.0628;
			color[1] = 0.326;
			color[2] = 1.0;
			break;
		default:
			color[0] = 0.5;
			color[1] = 0.5;
			color[2] = 0.5;
			break;
	}
}

#define SCOREBOX_HEIGHT (SCOREBOX_CHAR_HEIGHT+8)
#define SCOREBOX_CHAR_HEIGHT (BIGCHAR_HEIGHT)
#define SCOREBOX_CHAR_WIDTH (BIGCHAR_WIDTH)
#define SCOREBOX_CHAR_MIN_WIDTH (SCOREBOX_CHAR_WIDTH * 2 + 8)
#define SCOREBOX_TEAMINDICATOR_SIZE 10
float CG_DrawScoreBox(float x, float y, int team, const char *s, qboolean selected) {
	float color[4];
	float thickness = 1;
	float w;
	float h = SCOREBOX_HEIGHT;
	float char_width = CG_HeightToWidth(SCOREBOX_CHAR_WIDTH);
	float char_height = SCOREBOX_CHAR_HEIGHT;
	int len = CG_DrawStrlen(s);

	w = CG_HeightToWidth(SCOREBOX_CHAR_WIDTH * MAX(2,len) + 8);
	x -= w;

	CG_GetScoreColor(team, color);
	CG_FillRect(x, y, w, h, color);
	
	color[3] = 1.0;
	if (selected) {
		color[0] = 1.0;
		color[1] = 0.9883;
		color[2] = 0.193;
		CG_DrawCorners(x, y, w, h, h/5.0, thickness, color);
	}

	color[0] = color[1] = color[2] = color[3] = 1.0;
	CG_DrawStringExtFloat(
		       	x + (w - len * char_width)/2.0,
		       	y + (h - char_height)/2.0,
		       	s, color, qfalse, qfalse,
			char_width, char_height,
		       	0 );
	//if (selected) {
	//	color[0] = 1.0;
	//	color[1] = 0.9883;
	//	color[2] = 0.193;
	//	color[3] = 1.0;
	//	trap_R_SetColor(color);
	//	CG_DrawPic( x + w - CG_HeightToWidth(SCOREBOX_TEAMINDICATOR_SIZE),
	//		       	y + (h - SCOREBOX_TEAMINDICATOR_SIZE)/2.0,
	//		       	CG_HeightToWidth(SCOREBOX_TEAMINDICATOR_SIZE),
	//		       	SCOREBOX_TEAMINDICATOR_SIZE,
	//		       	cgs.media.teamIndicator );
	//	trap_R_SetColor(NULL);
	//}

	return w;
}

void CG_DrawEliminationStatus(void) {
	const char	*s;
	int y = 240;
	float x = 640;
	float xx;
	float	w;
	float color[4] = { 1.0, 1.0, 1.0, 1.0 };

	if (!BG_IsElimTeamGT(cgs.gametype)) {
		return;
	}
	
	if (cg.elimLastPlayerTime && cg.elimLastPlayerTime + 3000 > cg.time) {
		int w;
		float *c;
		s = "You are the chosen one!";
		c = CG_FadeColor( cg.elimLastPlayerTime, 3000);
		w = CG_HeightToWidth(BIGCHAR_WIDTH * CG_DrawStrlen(s));
		xx = ( SCREEN_WIDTH - w) / 2.0;
		CG_DrawStringExt( xx, 70 , s, c,
				qfalse, qtrue, CG_HeightToWidth(BIGCHAR_WIDTH), BIGCHAR_WIDTH * 1.5, 0 );
	}

	xx = x;
	s = va( "%i", cgs.blueLivingCount );
	w = CG_DrawScoreBox(xx, y, TEAM_BLUE, s, cg.snap->ps.persistant[PERS_TEAM] == TEAM_BLUE);
	xx -= w;

	s = va( "%i", cgs.redLivingCount );
	w = CG_DrawScoreBox(xx, y, TEAM_RED, s, cg.snap->ps.persistant[PERS_TEAM] == TEAM_RED);
	xx -= w;

	if (cg_drawTeamOverlay.integer) {
		int i;
		int numPlayers = 0;
		int totalhp = 0;
		int maxTeamHp;
		y -= SCOREBOX_CHAR_HEIGHT+4;
		xx = x;
		for (i = 0; i < MAX_CLIENTS; ++i) {
			clientInfo_t *ci = &cgs.clientinfo[i];
			if (!ci->infoValid) {
				continue;
			}
			if (ci->team != cg.snap->ps.persistant[PERS_TEAM]) {
				continue;
			}
			totalhp += CG_GetTotalHitPoints(ci->health, ci->armor);
			numPlayers++;
		}
		maxTeamHp = numPlayers * CG_GetTotalHitPoints(cgs.elimStartHealth, cgs.elimStartArmor);
		if (maxTeamHp > 0 && maxTeamHp >= totalhp) {
			s = va( "%i%%", (totalhp*100)/maxTeamHp );
			w = CG_HeightToWidth(CG_DrawStrlen( s ) * SCOREBOX_CHAR_WIDTH + 8);
			xx -= w;
			color[0] = color[1] = color[2] = color[3] = 1.0;
			CG_DrawStringExtFloat(
					xx + CG_HeightToWidth(4),
					y,
					s, color, qfalse, qfalse,
					CG_HeightToWidth(SCOREBOX_CHAR_WIDTH), SCOREBOX_CHAR_HEIGHT,
					0 );
		}
	}
	if (cgs.elimNextRespawnTime > 0 ) {
		int nextRespawnTime = MAX(0,ceil(((float)cgs.elimNextRespawnTime-cg.time)/1000.0));
		if (nextRespawnTime > 0) {
			y -= SCOREBOX_CHAR_HEIGHT+4;
			xx = x;
			s = va( "%i", nextRespawnTime);
			w = CG_HeightToWidth(CG_DrawStrlen( s ) * SCOREBOX_CHAR_WIDTH + 8);
			xx -= w;
			color[0] = color[1] = color[3] = 1.0;
			color[2] = 0;
			CG_DrawStringExtFloat(
					xx + CG_HeightToWidth(4),
					y,
					s, color, qfalse, qfalse,
					CG_HeightToWidth(SCOREBOX_CHAR_WIDTH), SCOREBOX_CHAR_HEIGHT,
					0 );
		}
	}

}

void CG_DrawTreasureHunterStatus(void) {
	const char	*s;
	int y;
	float		x, w;

	if (cgs.gametype != GT_TREASURE_HUNTER) {
		return;
	}

	y = 240;
	x = 640;

	s = va( "%i", cgs.th_blueTokens );
	w = CG_DrawScoreBox(x, y, TEAM_BLUE, s, cg.snap->ps.persistant[PERS_TEAM] == TEAM_BLUE);
	x -= w;


	s = va( "%i", cgs.th_redTokens );
	w = CG_DrawScoreBox(x, y, TEAM_RED, s, cg.snap->ps.persistant[PERS_TEAM] == TEAM_RED);
	x -= w;
}

#define PUSHNOTIFY_CHARS 7
void CG_DrawPushNotify(void) {
	const ovaPreparedName_t *pusherName;
	int y = 264;
	int t;
	float color[4] = { 1.0, 1.0, 1.0, 1.0 };
	float char_width = CG_HeightToWidth(MEDIUMCHAR_WIDTH);
	float char_height = MEDIUMCHAR_HEIGHT;
	int drawlen;

	if (!cg_pushNotifications.integer ||
			cgs.pushNotifyTime <= 0 
			|| cgs.pushNotifyTime + cg_pushNotificationTime.integer < cg.time) {
		return;
	}
	

    if(cgs.pushNotifyClientNum<0 || cgs.pushNotifyClientNum>=MAX_CLIENTS ||
       !cgs.clientinfo[cgs.pushNotifyClientNum].infoValid)return;
    pusherName=&cgs.clientinfo[cgs.pushNotifyClientNum].ovaPreparedName;

	t = cg_pushNotificationTime.integer - cg.time + cgs.pushNotifyTime;
	if (t < 100) {
		color[3] = (float)(t)/100.0;
	}

    drawlen=MIN(pusherName->counts[OVA_NAME_STATIC_SLOT],PUSHNOTIFY_CHARS);
    CG_DrawStaticName(SCREEN_WIDTH-drawlen*char_width-CG_HeightToWidth(2),
        y,pusherName,color,char_width,char_height,PUSHNOTIFY_CHARS);

}


/*
=====================
CG_DrawUpperRight

=====================
*/
static void CG_DrawUpperRight(stereoFrame_t stereoFrame)
{
	float	y;

	y = 0;

	if ( CG_IsTeamGametype() && cg_drawTeamOverlay.integer == 1 ) {
		y = CG_DrawTeamOverlay( y, qtrue, qtrue );
	}
	/*if ( cgs.gametype == GT_DOUBLE_D ) {
		y = CG_DrawDoubleDominationThings(y);
	} 
	else*/
	if ( cgs.gametype == GT_LMS && cg.showScores ) {
		y = CG_DrawLMSmode(y);
	}
	else
	if ( cgs.gametype == GT_CTF_ELIMINATION ) {
		y = CG_DrawCTFoneway(y);
	}
	else
	if ( cgs.gametype == GT_DOMINATION ) {
		y = CG_DrawDomStatus(y);
	}
	
	if ( cg_drawSnapshot.integer ) {
		y = CG_DrawSnapshot( y );
	}
	if (cg_drawFPS.integer == 1 && (stereoFrame == STEREO_CENTER || stereoFrame == STEREO_RIGHT)) {
		y = CG_DrawFPS( y );
	}
	/* OPENVAMPARENA_RUNTIME51_HUD_EXCLUSIVE:
	 * OVA_DrawMainHud owns elimination timer/countdown presentation. */

	if (cgs.gametype==GT_TREASURE_HUNTER) {
		y = CG_DrawTreasureHuntTimer( y );
	}

	//y = CG_DrawFollowMessage( y );
	
    /* cg_speedometer owns the single centered speed display. */

	if ( cg_drawTimer.integer) {
		y = CG_DrawTimer( y );
	}
	if ( cg_drawPickup.integer == 1) {
		y = CG_DrawPickupItem( y );
	}
	y = CG_DrawTimeout( y );
	if ( cg_drawAttacker.integer ) {
		y = CG_DrawAttacker( y );
	}

}

#ifdef WITH_MULTITOURNAMENT
int CG_GetScoresMtrn(int scoreNum) {
	clientInfo_t *ci = &cgs.clientinfo [ cg.snap->ps.clientNum ];
	if (!ci->infoValid
			|| ci->gameId < 0 
			|| ci->gameId >= MULTITRN_MAX_GAMES) {
		return SCORE_NOT_PRESENT;
	} else if (scoreNum == 1) {
		return cgs.scores1Mtrn[ci->gameId];
	} else {
		return cgs.scores2Mtrn[ci->gameId];
	}
}
#endif

/*
===========================================================================================

  LOWER RIGHT CORNER

===========================================================================================
*/

//static float CG_DrawScores( float y ) {
//	const char	*s;
//	int			s1, s2, score;
//	float			x, w;
//	int			v;
//	float		y1;
//	gitem_t		*item;
//        int statusA,statusB;
//        
//        statusA = cgs.redflag;
//        statusB = cgs.blueflag;
//
//	s1 = cgs.scores1;
//	s2 = cgs.scores2;
//
//	y -=  BIGCHAR_HEIGHT + 8;
//
//	y1 = y;
//
//	// draw from the right side to left
//	if (CG_IsTeamGametype()) {
//		x = 640;
//		s = va( "%2i", s2 );
//		w = CG_HeightToWidth(CG_DrawStrlen( s ) * BIGCHAR_WIDTH + 8);
//		x -= w;
//		CG_DrawScoreBox(x, y-4, w, BIGCHAR_HEIGHT+8, TEAM_BLUE);
//		if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_BLUE ) {
//			CG_DrawPic( x, y-4, w, BIGCHAR_HEIGHT+8, cgs.media.selectShader );
//		}
//		CG_DrawBigStringAspect( x + CG_HeightToWidth(4), y, s, 1.0F);
//
//		if ( cgs.gametype == GT_CTF || cgs.gametype == GT_CTF_ELIMINATION) {
//			// Display flag status
//			item = BG_FindItemForPowerup( PW_BLUEFLAG );
//
//			if (item) {
//				y1 = y - BIGCHAR_HEIGHT - 8;
//				if( cgs.blueflag >= 0 && cgs.blueflag <= 2 ) {
//					CG_DrawPic( x, y1-4, w, BIGCHAR_HEIGHT+8, cgs.media.blueFlagShader[cgs.blueflag] );
//					// TODO: use this for fixed aspect ratio, but needs a new icon:
//					//CG_DrawPic( x + (w - CG_HeightToWidth(BIGCHAR_HEIGHT+8))/2.0,
//					//	       	y1-4, CG_HeightToWidth(BIGCHAR_HEIGHT+8), BIGCHAR_HEIGHT+8, cgs.media.blueFlagShader[cgs.blueflag] );
//				}
//			}
//		}
//                
//                if ( cgs.gametype == GT_DOUBLE_D ) {
//			// Display Domination point status
//			
//				y1 = y - 32;//BIGCHAR_HEIGHT - 8;
//				if( cgs.redflag >= 0 && cgs.redflag <= 3 ) {
//					CG_DrawPic( x, y1-4, w, 32, cgs.media.ddPointSkinB[cgs.blueflag] );
//				}
//		}
//                
//		s = va( "%2i", s1 );
//		w = CG_HeightToWidth(CG_DrawStrlen( s ) * BIGCHAR_WIDTH + 8);
//		x -= w;
//		CG_DrawScoreBox(x, y-4, w, BIGCHAR_HEIGHT+8, TEAM_RED);
//		if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_RED ) {
//			CG_DrawPic( x, y-4, w, BIGCHAR_HEIGHT+8, cgs.media.selectShader );
//		}
//		CG_DrawBigStringAspect( x + CG_HeightToWidth(4), y, s, 1.0F);
//
//		if ( cgs.gametype == GT_CTF || cgs.gametype == GT_CTF_ELIMINATION ) {
//			// Display flag status
//			item = BG_FindItemForPowerup( PW_REDFLAG );
//
//			if (item) {
//				y1 = y - BIGCHAR_HEIGHT - 8;
//				if( cgs.redflag >= 0 && cgs.redflag <= 2 ) {
//					CG_DrawPic( x, y1-4, w, BIGCHAR_HEIGHT+8, cgs.media.redFlagShader[cgs.redflag] );
//					// TODO: use this for fixed aspect ratio, but needs a new icon:
//					//CG_DrawPic( x + (w - CG_HeightToWidth(BIGCHAR_HEIGHT+8))/2.0,
//					//	       	y1-4, CG_HeightToWidth(BIGCHAR_HEIGHT+8), BIGCHAR_HEIGHT+8, cgs.media.redFlagShader[cgs.redflag] );
//				}
//			}
//		}
//                
//                if ( cgs.gametype == GT_DOUBLE_D ) {
//			// Display Domination point status
//			
//				y1 = y - 32;//BIGCHAR_HEIGHT - 8;
//				if( cgs.redflag >= 0 && cgs.redflag <= 3 ) {
//					CG_DrawPic( x, y1-4, w, 32, cgs.media.ddPointSkinA[cgs.redflag] );
//				}
//                                
//                        
//                                
//                        //Time till capture:
//                        if( ( ( statusB == statusA ) && ( statusA == TEAM_RED ) ) ||
//                            ( ( statusB == statusA ) && ( statusA == TEAM_BLUE ) ) ) {
//                                s = va("%i",(cgs.timetaken+10*1000-cg.time)/1000+1);
//                                w = CG_HeightToWidth(CG_DrawStrlen( s ) * BIGCHAR_WIDTH);
//                                CG_DrawBigStringAspect( x + CG_HeightToWidth(32+8-w/2.0), y-28, s, 1.0F);
//                        }
//		}
//                
//                if ( cgs.gametype == GT_OBELISK ) {
//                    s = va("^1%3i%% ^4%3i%%",cg.redObeliskHealth,cg.blueObeliskHealth);
//                    CG_DrawSmallString( x, y-28, s, 1.0F);
//                }
//                
//                
//
//		if (CG_IsTeamGametype() && cgs.gametype != GT_TEAM) {
//			v = cgs.capturelimit;
//		} else {
//			v = cgs.fraglimit;
//		}
//		if ( v ) {
//			s = va( "%2i", v );
//			w = CG_HeightToWidth(CG_DrawStrlen( s ) * BIGCHAR_WIDTH + 8);
//			x -= w;
//			CG_DrawBigStringAspect( x + CG_HeightToWidth(4), y, s, 1.0F);
//		}
//
//	} else {
//		qboolean	spectator;
//
//		x = 640;
//		score = cg.snap->ps.persistant[PERS_SCORE];
//		spectator = ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR );
//
//		// always show your score in the second box if not in first place
//		if ( s1 != score ) {
//			s2 = score;
//		}
//		if ( s2 != SCORE_NOT_PRESENT ) {
//			s = va( "%2i", s2 );
//			w = CG_HeightToWidth(CG_DrawStrlen( s ) * BIGCHAR_WIDTH + 8);
//			x -= w;
//			if ( !spectator && score == s2 && score != s1 ) {
//				CG_DrawScoreBox(x, y-4, w, BIGCHAR_HEIGHT+8, TEAM_RED);
//				CG_DrawPic( x, y-4, w, BIGCHAR_HEIGHT+8, cgs.media.selectShader );
//			} else {
//				CG_DrawScoreBox(x, y-4, w, BIGCHAR_HEIGHT+8, TEAM_FREE);
//			}	
//			CG_DrawBigStringAspect( x + CG_HeightToWidth(4), y, s, 1.0F);
//		}
//
//		// first place
//		if ( s1 != SCORE_NOT_PRESENT ) {
//			s = va( "%2i", s1 );
//			w = CG_HeightToWidth(CG_DrawStrlen( s ) * BIGCHAR_WIDTH + 8);
//			x -= w;
//			if ( !spectator && score == s1 ) {
//				CG_DrawScoreBox(x, y-4, w, BIGCHAR_HEIGHT+8, TEAM_BLUE);
//				CG_DrawPic( x, y-4, w, BIGCHAR_HEIGHT+8, cgs.media.selectShader );
//			} else {
//				CG_DrawScoreBox(x, y-4, w, BIGCHAR_HEIGHT+8, TEAM_FREE);
//			}	
//			CG_DrawBigStringAspect( x + CG_HeightToWidth(4), y, s, 1.0F);
//		}
//
//		if ( cgs.fraglimit ) {
//			s = va( "%2i", cgs.fraglimit );
//			w = CG_HeightToWidth(CG_DrawStrlen( s ) * BIGCHAR_WIDTH + 8);
//			x -= w;
//			CG_DrawBigStringAspect( x + CG_HeightToWidth(4), y, s, 1.0F);
//		}
//
//	}
//
//	return y1 - 8;
//}

/*
=================
CG_DrawScores

Draw the small two score display
=================
*/
#ifndef MISSIONPACK
//#define SCORE_FLAGICON_HEIGHT (SCOREBOX_CHAR_MIN_WIDTH * 0.75)
#define SCORE_FLAGICON_HEIGHT (SCOREBOX_CHAR_MIN_WIDTH * 0.6)
static float CG_DrawScores( float y ) {
	const char	*s;
	int			s1, s2, score;
	float			x, w, w2;
	int			v;
	float		y1;
	gitem_t		*item;
        int statusA,statusB;
	float color[4] = { 1.0, 1.0, 1.0, 1.0 };
        
        statusA = cgs.redflag;
        statusB = cgs.blueflag;

#ifdef WITH_MULTITOURNAMENT
	if (cgs.gametype == GT_MULTITOURNAMENT) {
		s1 = CG_GetScoresMtrn(1);
		s2 = CG_GetScoresMtrn(2);
	} else {
#endif
		s1 = cgs.scores1;
		s2 = cgs.scores2;
#ifdef WITH_MULTITOURNAMENT
	}
#endif

	y -= SCOREBOX_HEIGHT + 4;

	y1 = y;

	// draw from the right side to left
	if (CG_IsTeamGametype()) {
		x = 640;
		s = va( "%i", s2 );
		w = CG_DrawScoreBox(x, y, TEAM_BLUE, s, cg.snap->ps.persistant[PERS_TEAM] == TEAM_BLUE);
		x -= w;
		if ( cgs.gametype == GT_CTF || cgs.gametype == GT_CTF_ELIMINATION) {
			// Display flag status
			item = BG_FindItemForPowerup( PW_BLUEFLAG );

			if (item) {
				y1 = y - SCORE_FLAGICON_HEIGHT;
				if( cgs.blueflag >= 0 && cgs.blueflag <= 2 ) {
					w2 = CG_HeightToWidth(SCORE_FLAGICON_HEIGHT);
					CG_DrawPic( x + (w - w2)/2.0, y1, w2, SCORE_FLAGICON_HEIGHT, cgs.media.blueFlagShader[cgs.blueflag] );
				}
			}
		}
                
                if ( cgs.gametype == GT_DOUBLE_D ) {
			// Display Domination point status
			
				y1 = y - 32 - 4;//BIGCHAR_HEIGHT - 8;
				if( cgs.redflag >= 0 && cgs.redflag <= 3 ) {
					CG_DrawPic( x, y1, w, 32, cgs.media.ddPointSkinB[cgs.blueflag] );
				}
		}
                
		s = va( "%i", s1 );
		w = CG_DrawScoreBox(x, y, TEAM_RED, s, cg.snap->ps.persistant[PERS_TEAM] == TEAM_RED);
		x -= w;

		if ( cgs.gametype == GT_CTF || cgs.gametype == GT_CTF_ELIMINATION ) {
			// Display flag status
			item = BG_FindItemForPowerup( PW_REDFLAG );

			if (item) {
				y1 = y - SCORE_FLAGICON_HEIGHT;
				if( cgs.redflag >= 0 && cgs.redflag <= 2 ) {
					w2 = CG_HeightToWidth(SCORE_FLAGICON_HEIGHT);
					CG_DrawPic( x + (w - w2)/2.0, y1, w2, SCORE_FLAGICON_HEIGHT, cgs.media.redFlagShader[cgs.redflag] );
				}
			}
		}
                
                if ( cgs.gametype == GT_DOUBLE_D ) {
			// Display Domination point status
			
				y1 = y - 32 - 4;//BIGCHAR_HEIGHT - 8;
				if( cgs.redflag >= 0 && cgs.redflag <= 3 ) {
					CG_DrawPic( x, y1, w, 32, cgs.media.ddPointSkinA[cgs.redflag] );
				}
                                
                        
                                
                        //Time till capture:
                        if( ( ( statusB == statusA ) && ( statusA == TEAM_RED ) ) ||
                            ( ( statusB == statusA ) && ( statusA == TEAM_BLUE ) ) ) {
                                s = va("%i",(cgs.timetaken+10*1000-cg.time)/1000+1);
                                w2 = CG_HeightToWidth(CG_DrawStrlen( s ) * BIGCHAR_WIDTH);
                                CG_DrawBigStringAspect( x + w - w2/2.0, y-28, s, 1.0F);
                        }
		}
                
                if ( cgs.gametype == GT_OBELISK ) {
			y1 = y - 28;
			s = va("^1%3i%% ^4%3i%%",cg.redObeliskHealth,cg.blueObeliskHealth);
			CG_DrawSmallString( x, y1, s, 1.0F);
                }
                
                

		if (CG_IsTeamGametype() && cgs.gametype != GT_TEAM) {
			v = cgs.capturelimit;
		} else {
			v = cgs.fraglimit;
		}
		if ( v ) {
			s = va( "%i", v );
			w = CG_HeightToWidth(CG_DrawStrlen( s ) * SCOREBOX_CHAR_WIDTH + 8);
			x -= w;
			CG_DrawStringExtFloat(
					x + CG_HeightToWidth(4),
					y + (SCOREBOX_HEIGHT - SCOREBOX_CHAR_HEIGHT)/2.0,
					s, 
					color, qfalse, qfalse,
					CG_HeightToWidth(SCOREBOX_CHAR_WIDTH),
					SCOREBOX_CHAR_HEIGHT,
					0);
		}

	} else {
		qboolean	spectator;

		x = 640;
		score = cg.snap->ps.persistant[PERS_SCORE];
		spectator = ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR );

		// always show your score in the second box if not in first place
		if ( s1 != score ) {
			s2 = score;
		}
		if ( s2 != SCORE_NOT_PRESENT ) {
			s = va( "%i", s2 );
			if ( !spectator && score == s2 && score != s1 ) {
				w = CG_DrawScoreBox(x, y, TEAM_RED, s, qtrue);
			} else {
				w = CG_DrawScoreBox(x, y, TEAM_FREE, s, qfalse);
			}	
			x -= w;
		}

		// first place
		if ( s1 != SCORE_NOT_PRESENT ) {
			s = va( "%i", s1 );
			if ( !spectator && score == s1 ) {
				w = CG_DrawScoreBox(x, y, TEAM_BLUE, s, qtrue);
			} else {
				w = CG_DrawScoreBox(x, y, TEAM_FREE, s, qfalse);
			}	
			x -= w;
		}

		if ( cgs.fraglimit ) {
			s = va( "%i", cgs.fraglimit );
			w = CG_HeightToWidth(CG_DrawStrlen( s ) * SCOREBOX_CHAR_WIDTH + 8);
			x -= w;
			CG_DrawStringExtFloat(
					x + CG_HeightToWidth(4),
					y + (SCOREBOX_HEIGHT - SCOREBOX_CHAR_HEIGHT)/2.0,
					s, 
					color, qfalse, qfalse,
					CG_HeightToWidth(SCOREBOX_CHAR_WIDTH),
					SCOREBOX_CHAR_HEIGHT,
					0);
		}

	}

	return y1 - 4;
}
#endif // MISSIONPACK

/*
================
CG_DrawPowerups
================
*/
#ifndef MISSIONPACK

//#define DPW_MARGIN 1
//#define DPW_DECOR_WIDTH 48
//#define DPW_DECOR_HEIGHT 43
//#define DPW_CHAR_SIZE 20
//#define DPW_NUMBER_XOFFSET (0.672*DPW_DECOR_WIDTH)
//#define DPW_NUMBER_YOFFSET (0.084*DPW_DECOR_WIDTH)
//#define DPW_ICON_XOFFSET (0.319*DPW_DECOR_WIDTH)
//#define DPW_ICON_YOFFSET (0.418*DPW_DECOR_WIDTH)
//#define DPW_ICON_SIZE 20

#define DPW_MARGIN 1
#define DPW_DECOR_WIDTH 58
#define DPW_DECOR_HEIGHT (0.75*DPW_DECOR_WIDTH)
#define DPW_CHAR_SIZE (DPW_DECOR_WIDTH*0.45)
#define DPW_NUMBER_XOFFSET (0.672*DPW_DECOR_WIDTH)
#define DPW_NUMBER_YOFFSET (0.084*DPW_DECOR_WIDTH)
#define DPW_ICON_XOFFSET (0.319*DPW_DECOR_WIDTH)
#define DPW_ICON_YOFFSET (0.418*DPW_DECOR_WIDTH)
#define DPW_ICON_SIZE 27
static float CG_DrawPowerups( float y ) {
	int		sorted[MAX_POWERUPS];
	int		sortedTime[MAX_POWERUPS];
	int		i, j, k;
	int		active;
	playerState_t	*ps;
	int		t;
	gitem_t	*item;
	float		decor_x = 0;
	float	size;
	float	f;
	float char_width, char_height;
	float icon_sz;
	float powerup_height;
	static float colors[3][4] = { 
		{ 1.0f, 1.0f, 1.0f, 1.0f } , 
		{ 1.0f, 0.2f, 0.2f, 1.0f } ,
		{ 1.0f, 0.071f, 0.1177f, 1.0f },
	};

	ps = &cg.snap->ps;

	if ( ps->stats[STAT_HEALTH] <= 0 ) {
		return y;
	}

	if (cg_ratStatusbar.integer >= 4 && cg_ratStatusbar.integer <= 5) {
		char_height = DPW_CHAR_SIZE;
		char_width = CG_HeightToWidth(char_height);
		icon_sz = DPW_ICON_SIZE;

		powerup_height = DPW_DECOR_HEIGHT;

		decor_x = SCREEN_WIDTH - char_width * 2 - CG_HeightToWidth(DPW_MARGIN + DPW_NUMBER_XOFFSET);
	} else {
		char_width = CG_HeightToWidth(CHAR_WIDTH);
		char_height = CHAR_HEIGHT;
		icon_sz = ICON_SIZE;

		powerup_height = icon_sz;
	}

	// sort the list by time remaining
	active = 0;
	for ( i = 0 ; i < MAX_POWERUPS ; i++ ) {
		if ( !ps->powerups[ i ] ) {
			continue;
		}
		t = ps->powerups[ i ] - cg.time;
		// ZOID--don't draw if the power up has unlimited time (999 seconds)
		// This is true of the CTF flags
		if ( t < 0 || t > 999000) {
			continue;
		}

                item = BG_FindItemForPowerup( i );
                if ( item && item->giType == IT_PERSISTANT_POWERUP)
                    continue; //Don't draw persistant powerups here!

		// insert into the list
		for ( j = 0 ; j < active ; j++ ) {
			if ( sortedTime[j] >= t ) {
				for ( k = active - 1 ; k >= j ; k-- ) {
					sorted[k+1] = sorted[k];
					sortedTime[k+1] = sortedTime[k];
				}
				break;
			}
		}
		sorted[j] = i;
		sortedTime[j] = t;
		active++;
	}

	// draw the icons and timers
	for ( i = 0 ; i < active ; i++ ) {
		item = BG_FindItemForPowerup( sorted[i] );

		if (item) {


			y -= powerup_height;

			if (cg_ratStatusbar.integer >= 4 && cg_ratStatusbar.integer <= 5) {
				int numDigits, v;

				CG_DrawPic( decor_x,
					       	y, 
						CG_HeightToWidth(DPW_DECOR_WIDTH),
					       	DPW_DECOR_WIDTH, 
						cgs.media.powerupFrameShader);

				v = sortedTime[ i ] / 1000;
				numDigits = 1;
				while (numDigits < 2 && (v /= 10)) {
					numDigits++;
				}
				if (sortedTime[ i ] / 1000 <= 5) {
					trap_R_SetColor( colors[2] );
				} else {
					trap_R_SetColor( colors[0] );
				}
				CG_DrawField( decor_x + CG_HeightToWidth(DPW_NUMBER_XOFFSET),
					       	y + DPW_NUMBER_YOFFSET, numDigits, sortedTime[ i ] / 1000, qfalse, char_width, char_height);
			} else {
				trap_R_SetColor( colors[1] );
				CG_DrawField( SCREEN_WIDTH - CG_HeightToWidth(icon_sz) - char_width * 2, y, 2, sortedTime[ i ] / 1000, qfalse, char_width, char_height);
			}

			t = ps->powerups[ sorted[i] ];
			if ( t - cg.time >= POWERUP_BLINKS * POWERUP_BLINK_TIME ) {
				trap_R_SetColor( NULL );
			} else {
				vec4_t	modulate;

				f = (float)( t - cg.time ) / POWERUP_BLINK_TIME;
				f -= (int)f;
				modulate[0] = modulate[1] = modulate[2] = modulate[3] = f;
				trap_R_SetColor( modulate );
			}

			if ( cg.powerupActive == sorted[i] && 
					cg.time - cg.powerupTime < PULSE_TIME ) {
				f = 1.0 - ( ( (float)cg.time - cg.powerupTime ) / PULSE_TIME );
				size = icon_sz * ( 1.0 + ( PULSE_SCALE - 1.0 ) * f );
			} else {
				size = icon_sz;
			}
			
			if (cg_ratStatusbar.integer >= 4 && cg_ratStatusbar.integer <= 5) {
				CG_DrawPic( decor_x + CG_HeightToWidth(DPW_ICON_XOFFSET - size/2.0),
					       	y + DPW_ICON_YOFFSET - size/2.0,
						CG_HeightToWidth(size), size, trap_R_RegisterShader( item->icon ) );
			} else {
				CG_DrawPic( SCREEN_WIDTH - CG_HeightToWidth(size), y + icon_sz / 2 - size / 2, 
						CG_HeightToWidth(size), size, trap_R_RegisterShader( item->icon ) );
			}
		}
	}
	trap_R_SetColor( NULL );

	return y;
}
#endif // MISSIONPACK

#define RADAR_SIZE 50
#define RADARDOT_SIZE 6
#define RADAR_RADIUS 16
#define RADAR_MINRADIUS 4
#define RADAR_RANGE 2000.0
#define RADAR_CARRIERINFO_HEIGHT (SUPERTINYCHAR_HEIGHT+1)
#define RADAR_CARRIERINFO_WIDTH (RADAR_SIZE*1.5)

static float CG_DrawRadar( float y ) {
	float		color[4];
	centity_t *cent;
	int i;
	clientInfo_t *ci;
	centity_t *fc = NULL;
	vec3_t viewvec;
	vec3_t angles;
	float flagangle;
	float u,r;
	float w,h;
	float x, y2 = 0;
	float ci_namewidth = 0;
	float distance;


	if (cgs.gametype != GT_CTF &&
			cgs.gametype != GT_CTF_ELIMINATION &&
			cgs.gametype != GT_1FCTF) {
		return y;
	}

	if (!(cgs.ratFlags & RAT_FLAGINDICATOR)
			|| !cg_radar.integer
			|| (cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR)
			|| (cg.snap->ps.pm_flags & PMF_FOLLOW)
			|| cg.scoreBoardShowing) {
		return y;
	}

	for (i = 0; i < MAX_CLIENTS; ++i) {
		if (i == cg.clientNum) {
			continue;
		}
		cent = &cg_entities[i];

		if (!cent->currentValid || cent->currentState.eType != ET_PLAYER) {
			continue;
		}

		ci = &cgs.clientinfo[cent->currentState.clientNum];

		if (cg.snap->ps.persistant[PERS_TEAM] != ci->team) {
			continue;
		}

		if (cent->currentState.powerups & 
				( ( 1 << PW_REDFLAG)
				 |( 1 << PW_BLUEFLAG)
				 |( 1 << PW_NEUTRALFLAG))) {
			fc = cent;
			break;
		}
	}

	if (!fc) {
		return y;
	}

	vectoangles(cg.refdef.viewaxis[0], angles);
	flagangle = angles[1];
	VectorSubtract( cent->lerpOrigin, cg.refdef.vieworg, viewvec);
	vectoangles(viewvec, angles);
	flagangle = flagangle - angles[1];
	if (flagangle < 0.0) {
		flagangle += 360.0;
	}

	flagangle = flagangle*M_PI/180.0;

	distance = VectorLength(viewvec);

	u = (RADAR_RADIUS * MIN(1.0, distance/RADAR_RANGE) + RADAR_MINRADIUS) * cos(flagangle);
	r = (RADAR_RADIUS * MIN(1.0, distance/RADAR_RANGE) + RADAR_MINRADIUS) * sin(flagangle);


	h = RADAR_SIZE;
	w = CG_HeightToWidth(h);

	switch (cg_radar.integer) {
		case 2:
			x = SCREEN_WIDTH - w/2.0 - 2.0;
			y = y - 2.0 - h/2.0;
			y2 = y - h/2.0 - RADAR_CARRIERINFO_HEIGHT;
			break;
		case 1:
		default:
			x = SCREEN_WIDTH/2.0;
			y = 32 + RADAR_CARRIERINFO_HEIGHT;
			//y = 48 - RADAR_CARRIERINFO_HEIGHT;
			break;
	}

	ci_namewidth = MIN(ci->ovaPreparedName.counts[OVA_NAME_STATIC_SLOT], (RADAR_CARRIERINFO_WIDTH-2)/SUPERTINYCHAR_WIDTH) * CG_HeightToWidth(SUPERTINYCHAR_WIDTH);
	CG_DrawHealthBar(cg_radar.integer == 2 ? (x + w/2.0 - CG_HeightToWidth(RADAR_CARRIERINFO_WIDTH)) : (x - CG_HeightToWidth(RADAR_CARRIERINFO_WIDTH/2.0)), 
			y - h/2.0 - RADAR_CARRIERINFO_HEIGHT,
			CG_HeightToWidth(RADAR_CARRIERINFO_WIDTH),
			RADAR_CARRIERINFO_HEIGHT,
			ci->health, ci->armor);
	color[0] = 1.0;
	color[1] = 1.0;
	color[2] = 1.0;
	color[3] = 1.0;
	CG_DrawStaticName(cg_radar.integer == 2 ? (x + w/2.0 - CG_HeightToWidth(RADAR_CARRIERINFO_WIDTH-2)/2.0 - ci_namewidth/2.0) : (x - ci_namewidth/2.0),
		       	y - h/2.0 - (RADAR_CARRIERINFO_HEIGHT-1),
			&ci->ovaPreparedName, color,
			CG_HeightToWidth(SUPERTINYCHAR_WIDTH), RADAR_CARRIERINFO_HEIGHT-1,
		       	(RADAR_CARRIERINFO_WIDTH-2)/SUPERTINYCHAR_WIDTH);



	color[0] = 0.8;
	color[1] = 0.8;
	color[2] = 0.8;
	color[3] = 0.75;
	trap_R_SetColor(color);

	//CG_DrawPic(320-w/2.0, 32 - h/2.0, w, h, cgs.media.radarShader);
	CG_DrawPic(x-w/2.0, y - h/2.0, w, h, cgs.media.radarShader);

	color[3] = 1.0;
	if (fc->currentState.powerups & ( 1 << PW_REDFLAG)) {
		color[0] = 1.0;
		color[1] = 0.0;
		color[2] = 0.0;
	} else if (fc->currentState.powerups & ( 1 << PW_BLUEFLAG)) {
		color[0] = 0.0;
		color[1] = 0.33;
		color[2] = 1.0;
	} else {
		color[0] = 1.0;
		color[1] = 1.0;
		color[2] = 1.0;
	}
	trap_R_SetColor(color);
	h = RADARDOT_SIZE;
	w = CG_HeightToWidth(h);

	CG_DrawPic(x + r - w/2.0, 
			y - u - h/2.0, w, h, cgs.media.radarDotShader);

	//CG_DrawPic(320 + r - w/2.0, 
	//		32 - u - h/2.0, w, h, cgs.media.radarDotShader);

	return y2;
}

/*
=================
CG_DrawFollow
=================
*/
static qboolean CG_DrawFollow( void ) {
    const ovaPreparedName_t *name;
    float cell, span, x, y;
    int limit, id;
    if (!(cg.snap->ps.pm_flags & PMF_FOLLOW) || cg.scoreBoardShowing)
        return qfalse;
    id = cg.snap->ps.clientNum;
    if (id < 0 || id >= MAX_CLIENTS || !cgs.clientinfo[id].infoValid)
        return qfalse;
    name = &cgs.clientinfo[id].ovaPreparedName;
    cell = SMALLCHAR_WIDTH * OVA_HudWidthScale();
    limit = OVA_NAME_VISIBLE_LIMIT;
    span = MIN(limit, name->counts[OVA_NAME_STATIC_SLOT]) * cell;
    if (cgs.gametype == GT_ELIMINATION || cgs.gametype == GT_RACE) {
        x = (640 - span) * .5f;
        y = 96;
    } else if (cg_drawFollowPosition.integer == 1) {
        x = OVA_HudX(544) - span;
        y = 4;
    } else {
        x = (640 - span) * .5f;
        y = 32;
    }
    CG_DrawStaticName(x,y,name,colorWhite,cell,SMALLCHAR_HEIGHT,limit);
    return qtrue;
}

/*
=====================
CG_DrawLowerRight

=====================
*/
#ifndef MISSIONPACK
static void CG_DrawLowerRight( void ) {
	float	y;

	y = 480 - ICON_SIZE;

	if ( CG_IsTeamGametype() && cg_drawTeamOverlay.integer == 2 ) {
		y = CG_DrawTeamOverlay( y, qtrue, qfalse );
	} 

	y = CG_DrawScores( y );

	if ( CG_IsTeamGametype() && cg_drawTeamOverlay.integer == 4 ) {
		y = CG_DrawTeamOverlay( y, qtrue, qfalse );
	} 

	if (cg_radar.integer == 2) {
		y = CG_DrawRadar( y );
	}

	//y = CG_DrawFollow( y );

	y = CG_DrawPowerups( y );
}
#endif // MISSIONPACK

/*
===================
CG_DrawPickupItem
===================
*/
#ifndef MISSIONPACK
static float CG_DrawPickupItem( float y ) {
	int		value;
	float	*fadeColor;
	float iconSz = cg_pickupScale.value * MEDIUMCHAR_HEIGHT;
	float char_width = CG_HeightToWidth(cg_pickupScale.value * MEDIUMCHAR_WIDTH);
	float char_height = cg_pickupScale.value * MEDIUMCHAR_HEIGHT;

	if (!cg_drawPickup.integer) {
		return y;
	}

	if ( cg.snap->ps.stats[STAT_HEALTH] <= 0 ) {
		return y;
	}

	if (cg_drawPickup.integer == 2) {
		y -= iconSz;
	} 

	value = cg.itemPickup;
	if ( value ) {
		fadeColor = CG_FadeColor( cg.itemPickupTime, 3000 );
		if ( fadeColor ) {
			CG_RegisterItemVisuals( value );
			trap_R_SetColor( fadeColor );
			if (cg_drawPickup.integer == 2) {
				CG_DrawPic( CG_HeightToWidth(8), y, CG_HeightToWidth(iconSz), iconSz, cg_items[ value ].icon );
				CG_DrawStringExtFloat( CG_HeightToWidth(iconSz + 8 + 4),
						y + (iconSz - char_height)/2.0,
						bg_itemlist[ value ].pickup_name,
						fadeColor,
						qfalse, qfalse, char_width, char_height, 0 );
			} else {
				int len = CG_DrawStrlen(bg_itemlist[ value ].pickup_name);
				float x = SCREEN_WIDTH - CG_HeightToWidth(iconSz + 6);
				CG_DrawPic( x, y, CG_HeightToWidth(iconSz), iconSz, cg_items[ value ].icon );
				x -= char_width/2.0 + len * char_width;
				CG_DrawStringExtFloat( x,
						y + (iconSz - char_height)/2.0,
						bg_itemlist[ value ].pickup_name,
						fadeColor,
						qfalse, qfalse, char_width, char_height, 0 );
				y += iconSz;
			}
			trap_R_SetColor( NULL );
		}
	}
	
	return	y;
}
#endif // MISSIONPACK

/*
=====================
CG_DrawLowerLeft

=====================
*/
#ifndef MISSIONPACK
static void CG_DrawLowerLeft( void ) {
	float	y;

	y = 480 - ICON_SIZE;

	if ( CG_IsTeamGametype() && cg_drawTeamOverlay.integer == 3 ) {
		y = CG_DrawTeamOverlay( y, qfalse, qfalse );
	} 


	if (cg_drawPickup.integer == 2) {
		y = CG_DrawPickupItem( y );
	}
}
#endif // MISSIONPACK


//===========================================================================================

/*
=================
CG_DrawTeamChat
=================
*/
#ifndef MISSIONPACK
static void CG_DrawTeamChat( void ) {
	//int w, h;
	int w;
	int i, len;
	vec4_t		hcolor;
	int		chatHeight;

	if (cg_newConsole.integer) {
		return;
	}

//#define CHATLOC_Y 420 // bottom end
#define CHATLOC_X 0

	if (cg_teamChatHeight.integer < TEAMCHAT_HEIGHT)
		chatHeight = cg_teamChatHeight.integer;
	else
		chatHeight = TEAMCHAT_HEIGHT;
	if (chatHeight <= 0)
		return; // disabled

	if (cgs.teamLastChatPos != cgs.teamChatPos) {
		if (cg.time - cgs.teamChatMsgTimes[cgs.teamLastChatPos % chatHeight] > cg_teamChatTime.integer) {
			cgs.teamLastChatPos++;
		}

		//h = (cgs.teamChatPos - cgs.teamLastChatPos) * TINYCHAR_HEIGHT * cg_teamChatScaleY.value;

		w = 0;

		for (i = cgs.teamLastChatPos; i < cgs.teamChatPos; i++) {
			len = CG_DrawStrlen(cgs.teamChatMsgs[i % chatHeight]);
			if (len > w)
				w = len;
		}
		w *= TINYCHAR_WIDTH * cg_teamChatScaleX.value;
		w += TINYCHAR_WIDTH * cg_teamChatScaleX.value * 2;

		if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_RED ) {
			hcolor[0] = 1.0f;
			hcolor[1] = 0.0f;
			hcolor[2] = 0.0f;
			hcolor[3] = 0.33f;
		} else if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_BLUE ) {
			hcolor[0] = 0.0f;
			hcolor[1] = 0.0f;
			hcolor[2] = 1.0f;
			hcolor[3] = 0.33f;
		} else {
			hcolor[0] = 0.0f;
			hcolor[1] = 1.0f;
			hcolor[2] = 0.0f;
			hcolor[3] = 0.33f;
		}

		// don't draw blue background
		//trap_R_SetColor( hcolor );
		//CG_DrawPic( CHATLOC_X, cg_teamChatY.integer - h, 640, h, cgs.media.teamStatusBar );
		//trap_R_SetColor( NULL );

		hcolor[0] = hcolor[1] = hcolor[2] = 1.0f;
		hcolor[3] = 1.0f;

		for (i = cgs.teamChatPos - 1; i >= cgs.teamLastChatPos; i--) {
			CG_DrawStringExt( CHATLOC_X + TINYCHAR_WIDTH * cg_teamChatScaleX.value, 
				cg_teamChatY.integer - (cgs.teamChatPos - i)*TINYCHAR_HEIGHT * cg_teamChatScaleY.value, 
				cgs.teamChatMsgs[i % chatHeight], hcolor, qfalse, qfalse,
				TINYCHAR_WIDTH * cg_teamChatScaleX.value, TINYCHAR_HEIGHT * cg_teamChatScaleY.value, 0 );
		}
	}
}
#endif // MISSIONPACK

float CG_FontResAdjust(void) {
	float f = 1.0;
	if (cgs.glconfig.vidHeight < 1024) {
		f *= 1024.0/cgs.glconfig.vidHeight;
	}
	return f;
}

float CG_ConsoleDistortionFactorX(void) {
	return ((cgs.screenXScale > cgs.screenYScale) ? (cgs.screenYScale / cgs.screenXScale) : 1.0);
}

float CG_ConsoleDistortionFactorY(void) {
	return ((cgs.screenYScale > cgs.screenXScale) ? (cgs.screenXScale / cgs.screenYScale) : 1.0);
}

float CG_ConsoleAdjustSizeX(float sizeX) {
	return CG_FontResAdjust() * sizeX * CG_ConsoleDistortionFactorX();
}

float CG_ConsoleAdjustSizeY(float sizeY) {
	return CG_FontResAdjust() * sizeY * CG_ConsoleDistortionFactorY();
}

int CG_GetChatHeight(int maxlines) {
	if (maxlines < CONSOLE_MAXHEIGHT)
		return maxlines;
	return CONSOLE_MAXHEIGHT;
}

int CG_ConsoleChatPositionY(float consoleSizeY, float chatSizeY) {
	return CG_GetChatHeight(cg_consoleLines.integer) * consoleSizeY + chatSizeY/2;
}


void CG_ConsoleUpdateIdx(console_t *console, int chatHeight) {
	if (console->insertIdx < console->displayIdx) {
		console->displayIdx = console->insertIdx;
	}

	if (console->insertIdx - console->displayIdx > chatHeight) {
		console->displayIdx = console->insertIdx - chatHeight;
	}
}

void CG_ClearGenericConsole(console_t *console) {
	memset(console, 0, sizeof(console_t));
}

// sets the message times to NOW so the contents are displayed again
void CG_ConsoleShowAgain(console_t *console) {
	int i;
	for (i = console->displayIdx; i < console->insertIdx ; ++i) {
		console->msgTimes[i % CONSOLE_MAXHEIGHT] = cg.time;
	}

}

int CG_ConsoleCountCurrentLines(console_t *console, int maxlines, int time) {
	int i;
	int count;

	CG_ConsoleUpdateIdx(console, maxlines);

	count = 0;
	for (i = console->displayIdx; i < console->insertIdx ; ++i) {
		if (console->msgTimes[i % CONSOLE_MAXHEIGHT] + time < cg.time) {
			continue;
		}
		count++;

	}
	return count;
}


static void CG_DrawGenericConsole( console_t *console, int maxlines, int time,
	       	int x, int y, float sizeX, float sizeY, qboolean background) {
	int i, j;
	vec4_t	hcolor;
	int	chatHeight;

	chatHeight = CG_GetChatHeight(maxlines);

	if (chatHeight <= 0)
		return; // disabled

	CG_ConsoleUpdateIdx(console, chatHeight);
	if (background) {
		int currentLines = CG_ConsoleCountCurrentLines(console, maxlines, time);
		if (currentLines > 0) {
			float yborder = 5;
			float xborder = CG_HeightToWidth(yborder);
			float width = 1 + xborder*2 + CONSOLE_WIDTH*sizeX;
			float height = yborder * 2 + currentLines * sizeY;
			hcolor[0] = hcolor[1] = hcolor[2] = 0.0f;
			hcolor[3] = 0.8;
			CG_FillRect(x-xborder, y-yborder, width, height, hcolor);
			hcolor[1] = hcolor[2] = 1.0f;
			hcolor[3] = 1.0f;
			CG_DrawCorners( x-xborder, y-yborder, width, height, 10, 1, hcolor);
		}
	}

	hcolor[0] = hcolor[1] = hcolor[2] = hcolor[3] = 1.0f;

	j = 0;
	for (i = console->displayIdx; i < console->insertIdx ; ++i) {
		if (console->msgTimes[i % CONSOLE_MAXHEIGHT] + time < cg.time) {
			continue;
		}
        CG_DrawConsoleRow(console, i % CONSOLE_MAXHEIGHT, x + 1,
            y + j * sizeY, hcolor, sizeX, sizeY);
		j++;

	}
}

#include "ova_rx097_console.inc"/*
===================
CG_DrawHoldableItem
===================
*/
#ifndef MISSIONPACK
static void CG_DrawHoldableItem( void ) { 
	int		value;

	value = cg.snap->ps.stats[STAT_HOLDABLE_ITEM];
	if ( value ) {
		CG_RegisterItemVisuals( value );
		CG_DrawPic( 640-CG_HeightToWidth(ICON_SIZE), (SCREEN_HEIGHT-ICON_SIZE)/2, CG_HeightToWidth(ICON_SIZE), ICON_SIZE, cg_items[ value ].icon );
	}

}
#endif // MISSIONPACK

#ifndef MISSIONPACK
/*
===================
CG_DrawPersistantPowerup
===================
*/
#if 1 // sos001208 - DEAD // sago - ALIVE
static void CG_DrawPersistantPowerup( void ) { 
	int		value;

	value = cg.snap->ps.stats[STAT_PERSISTANT_POWERUP];
	if ( value ) {
		CG_RegisterItemVisuals( value );
		CG_DrawPic( 640-ICON_SIZE, (SCREEN_HEIGHT-ICON_SIZE)/2 - ICON_SIZE, ICON_SIZE, ICON_SIZE, cg_items[ value ].icon );
	}
}
#endif
#endif // MISSIONPACK

int CG_Reward2Time(int idx) {
	return REWARD2_TIME + cg.reward2SoundDelay[idx] + 200;
}

static void CG_DrawReward( void ) { 
	float	*color;
	int	i;
	float	x,xx, y, yy;
	char	buf[16];
	int numMedals;
	int skip;
	float lineLength = 0.0;
	float iconWidth;
	float iconHeight;
	float charWidth;
	float charHeight;
	float scale,scales[MAX_REWARDROW];

	if (!cg.rewardRowActive) return;
	iconWidth = CG_HeightToWidth(24);
	skip = 0;
	numMedals = 0;
	for (i = 0; i < MAX_REWARDROW; ++i) {
		if (cg.reward2RowTimes[i] == -1) {
			cg.reward2RowTimes[i] = cg.time;
		}
		if (cg.reward2RowTimes[i] != 0 && cg.reward2RowTimes[i] + CG_Reward2Time(i) > cg.time) {
			scales[numMedals++]=CG_FadeScale(cg.reward2RowTimes[i],CG_Reward2Time(i));
            lineLength+=iconWidth*scales[numMedals-1];
			// shift backwards over empty slots
			if (skip) {
				cg.reward2RowTimes[i-skip] = cg.reward2RowTimes[i];
				cg.reward2Shader[i-skip] = cg.reward2Shader[i];
				cg.reward2Count[i-skip] = cg.reward2Count[i];
				cg.reward2SoundDelay[i-skip] = cg.reward2SoundDelay[i];

				cg.reward2RowTimes[i] = 0;
			}
		} else {
			skip++;
		}
	}


	if (!numMedals) { cg.rewardRowActive = qfalse; return; }
	y = 54;
	x = 320 - lineLength/2.0;
	for ( i = 0 ; i < numMedals ; ++i ) {
		color = CG_FadeColor( cg.reward2RowTimes[i], CG_Reward2Time(i) );
		scale=scales[i];
		iconHeight = 24.0f * scale;
		trap_R_SetColor( color );

		yy = y + (24 - iconHeight)/2.0;

		CG_DrawPicSquareByHeight( x+CG_HeightToWidth(2), yy, MAX(0.0,iconHeight-4), cg.reward2Shader[i] );

		charWidth  = CG_HeightToWidth((float)6 * scale);
		charHeight = (float)10 * scale;
		iconWidth = CG_HeightToWidth(iconHeight);

		Com_sprintf(buf, sizeof(buf), "%d", cg.reward2Count[i]);
		xx = x + (iconWidth - charWidth * CG_DrawStrlen(buf)) / 2;
		CG_DrawStringExt( xx, yy+iconHeight, buf, color, qfalse, qtrue,
								charWidth, charHeight, 0 );
		x += iconWidth;
	}

	trap_R_SetColor( NULL );
}

static void CG_DrawReward2( void ) { 
	float	*color;
	int		i, count;
	float	x, y;
	char	buf[32];

	CG_DrawReward();
	color = CG_FadeColor( cg.rewardTime, REWARD_TIME );
	if ( !color ) {
		if (cg.rewardStack > 0) {
			for(i = 0; i < cg.rewardStack; i++) {
				cg.rewardSound[i] = cg.rewardSound[i+1];
				
				cg.rewardShader[i] = cg.rewardShader[i+1];
				cg.rewardCount[i] = cg.rewardCount[i+1];
			}
			cg.rewardTime = cg.time;
			cg.rewardStack--;
			color = CG_FadeColor( cg.rewardTime, REWARD_TIME );
			
			// some awards may not have sounds
			if (cg.rewardSound[0]) {
				CG_AddBufferedRewardSound(cg.rewardSound[0]);
			}

		} else {
			return;
		}
	}

    if(!cg.rewardShader[0])return;
    trap_R_SetColor(color);
    CG_DrawPicSquareByHeight(320-CG_HeightToWidth(12),54,24,cg.rewardShader[0]);
    trap_R_SetColor(NULL);
    Com_sprintf(buf,sizeof(buf),"%i",cg.rewardCount[0]);
    CG_DrawStringExt(320-CG_HeightToWidth(3)*CG_DrawStrlen(buf),78,buf,color,qfalse,qtrue,CG_HeightToWidth(6),10,0);

}

/*
===================
CG_DrawReady
===================
*/
#include "ova_beta090_binding_hints.inc"

static void CG_DrawReady ( void ) {
	const char *s;
    char hint[48];
	float w, char_width, char_height;

	if ( !cgs.startWhenReady )
		return;
	if ( cg.warmup >= 0 )
		return;

	if ( cg.snap->ps.clientNum >= 0 && cg.snap->ps.clientNum < 32 &&
		((unsigned int)cg.readyMask & (1u << cg.snap->ps.clientNum)) ) {
		s = "^2You are ready!";
	} else {
        Com_sprintf(hint,sizeof(hint),"%s: READY",OVA_BindingHint(OVA_HINT_READY));
        s=hint;
	}

    /* Original OVA atlas, 75% of the former ready text; existing binding and
     * ready-state guards remain authoritative. Keep small-font fallback. */
    char_height = 11.25f;
    char_width = CG_HeightToWidth(7.5f);
	w = CG_UnicodeStrlen(s) * char_width;
	CG_DrawUnicodeStringExtFloat((SCREEN_WIDTH - w) * .5f, 90, s, ovaHudWhite,
		qfalse, qtrue, char_width, char_height, 0);
}

/*
===================
CG_DrawQueue
===================
*/
static void CG_DrawQueue ( void ) {
	char *s;
	int w;
	float char_width, char_height;

	if (!CG_IsTeamGametype()) {
		return;
	}

	if (!cgs.clientinfo[ cg.clientNum ].infoValid ||
		       	cgs.clientinfo[ cg.clientNum ].team != TEAM_SPECTATOR) {
		return;
	}

	switch (cg.spectatorGroup) {
		case SPECTATORGROUP_QUEUED:
			s = "Waiting to auto-join";
			break;
		case SPECTATORGROUP_QUEUED_BLUE:
			s = S_COLOR_BLUE "Waiting to join blue";
			break;
		case SPECTATORGROUP_QUEUED_RED:
			s = S_COLOR_RED "Waiting to join red";
			break;
		default:
			return;
	}

	char_height = 15;
	char_width = CG_HeightToWidth(10);
	w = CG_DrawStrlen( s ) * char_width;
	CG_DrawStringFloat((SCREEN_WIDTH - w)/2.0, 90, s, 1.0, char_width, char_height);
}


/*
===============================================================================

LAGOMETER

===============================================================================
*/

#define	LAG_SAMPLES		128


typedef struct {
	int		frameSamples[LAG_SAMPLES];
	int		frameCount;
	int		snapshotFlags[LAG_SAMPLES];
	int		snapshotSamples[LAG_SAMPLES];
	int		snapshotCount;
} lagometer_t;

lagometer_t		lagometer;

/*
==============
CG_AddLagometerFrameInfo

Adds the current interpolate / extrapolate bar for this frame
==============
*/
void CG_AddLagometerFrameInfo( void ) {
	int			offset;

	offset = cg.time - cg.latestSnapshotTime;
	lagometer.frameSamples[ lagometer.frameCount & ( LAG_SAMPLES - 1) ] = offset;
	lagometer.frameCount++;
}

/*
==============
CG_AddLagometerSnapshotInfo

Each time a snapshot is received, log its ping time and
the number of snapshots that were dropped before it.

Pass NULL for a dropped packet.
==============
*/
void CG_AddLagometerSnapshotInfo( snapshot_t *snap ) {
    static int received, dropped, startTime;
    char diagnostic[16];
    trap_Cvar_VariableStringBuffer("ova_netDiagnostics", diagnostic, sizeof(diagnostic));
    if (atoi(diagnostic)) {
        if (!startTime || cg.time < startTime) { startTime=cg.time; received=0; dropped=0; }
        if (snap) received++; else dropped++;
        if (cg.time-startTime >= 1000) {
            CG_Printf("OVA SNAP elapsed=%d received=%d dropped=%d\n", cg.time-startTime, received, dropped);
            startTime=cg.time; received=0; dropped=0;
        }
    }
	// dropped packet
	if ( !snap ) {
		lagometer.snapshotSamples[ lagometer.snapshotCount & ( LAG_SAMPLES - 1) ] = -1;
		lagometer.snapshotCount++;
		return;
	}

	// add this snapshot's info
	//lagometer.snapshotSamples[ lagometer.snapshotCount & ( LAG_SAMPLES - 1) ] = snap->ping;
	//
	// this might not be always 100% accurate, but it's better than
	// displaying a 999 ping whenever snap->ping is above 250 or so
	lagometer.snapshotSamples[ lagometer.snapshotCount & ( LAG_SAMPLES - 1) ] = CG_ReliablePingFromSnaps(cg.snap, snap);

	lagometer.snapshotFlags[ lagometer.snapshotCount & ( LAG_SAMPLES - 1) ] = snap->snapFlags;
	lagometer.snapshotCount++;
}

/*
==============
CG_DrawDisconnect

Should we draw something differnet for long lag vs no packets?
==============
*/
static void CG_DrawDisconnect( void ) {
	float		x, y;
	int			cmdNum;
	usercmd_t	cmd;
	const char		*s;
	int			w;  // bk010215 - FIXME char message[1024];

    static int nextDiagnostic;
    char diagnostic[16];
    usercmd_t latest;
    /* Menu and asset work can stall a listen server and its client together.
     * There is no network connection to lose in that process. */
    if (cgs.localServer || cg.demoPlayback) return;
    if (cg.time >= nextDiagnostic) {
        nextDiagnostic=cg.time+1000;
        trap_Cvar_VariableStringBuffer("ova_netDiagnostics", diagnostic, sizeof(diagnostic));
    } else {
        diagnostic[0]='\0';
    }
    if (atoi(diagnostic)) {
        trap_GetUserCmd(trap_GetCurrentCmdNumber(), &latest);
        CG_Printf("OVA NET time=%d snapshot=%d ack=%d latest=%d cmd=%d client=%d predicted=%d ping=%d\n",
            cg.time, cg.snap->serverTime, cg.snap->ps.commandTime, latest.serverTime,
            trap_GetCurrentCmdNumber(), cg.snap->ps.clientNum, cg.predictedPlayerState.commandTime, cg.snap->ping);
    }
	// Draw the warning when a remote connection has exhausted its command history.
	cmdNum = trap_GetCurrentCmdNumber() - CMD_BACKUP + 1;
	trap_GetUserCmd( cmdNum, &cmd );
	if ( cmd.serverTime <= cg.snap->ps.commandTime
		|| cmd.serverTime > cg.time ) {	// special check for map_restart // bk 0102165 - FIXME
		return;
	}

	if (cg.time < cgs.timeoutEnd) {
		return;
	}

	// also add text in center of screen
	s = "Connection Interrupted"; // bk 010215 - FIXME
	w = CG_DrawStrlen( s ) * BIGCHAR_WIDTH;
	CG_DrawBigString( 320 - w/2, 100, s, 1.0F);

	// blink the icon
	if ( ( cg.time >> 9 ) & 1 ) {
		return;
	}

	x = 640 - 48;
	y = 480 - 48;

	CG_DrawPic( x, y, 48, 48, cgs.media.networkWarningShader );
}


#define BOTTOM_FPS_SIZE 48
static void CG_DrawBottomFPS( void ) {
	float h = BOTTOM_FPS_SIZE;
	float w = CG_HeightToWidth(h);
	float w_s;
	float x = SCREEN_WIDTH - w;
	float y = SCREEN_HEIGHT - BOTTOM_FPS_SIZE;
	int fps;
	float	color[4];
	float	char_height = 15;
	float	char_width = CG_HeightToWidth(9);
	//float	char_height = 12;
	//float	char_width = CG_HeightToWidth(6);
	char		*s;

	if (cg_lagometer.integer && !cgs.localServer) {
		if (cg.scoreBoardShowing) {
			// draw it over the lagometer in case the scoreboard is
			// up
			CG_DrawFPS(0);
			return;
		}
		x -= 48;
	}

	fps = CG_FPS();

	color[0] = color[1] = color[2] = color[3] = 1.0;
	color[3] = RSB4_DECOR_ALPHA;
	trap_R_SetColor(color);
	CG_DrawPic(x, y, w, h, cgs.media.bottomFPSShaderDecor );
	trap_R_SetColor(NULL);
	CG_DrawPic(x, y, w, h, cgs.media.bottomFPSShaderColor );

	if (fps == -1) {
		return;
	}

	s = va( "%i", fps );
	w_s = CG_DrawStrlen( s ) * char_width;

	color[0] = color[1] = color[2] = color[3] = 1.0;
	CG_DrawStringExt( x + CG_HeightToWidth(33) - w_s, SCREEN_HEIGHT-2-char_height, s, color, qfalse, qfalse, char_width, char_height, 0 );
}


#define	MAX_LAGOMETER_PING	900
#define	MAX_LAGOMETER_RANGE	300
#define	LAGOMETER_ALPHA		0.25

/*
==============
CG_DrawLagometer
==============
*/
static void CG_DrawLagometer( void ) {
	int		a, x, y, i;
	float	v;
	float	ax, ay, aw, ah, mid, range;
	int		color;
	float	vscale;
	static const float colortable[5][4] = {
		{ 0.0, 0.8, 1.0, 1.0 },
		{ 0.0, 0.8, 1.0, LAGOMETER_ALPHA },
		{ 1.0, 0.9883, 0.193, 1.0 },
		{ 1.0, 0.9883, 0.193, LAGOMETER_ALPHA },
		{ 1.0, 0.0, 0.0, LAGOMETER_ALPHA },
	};

	if ( !cg_lagometer.integer ) {
		CG_DrawDisconnect();
		return;
	}

	//
	// draw the graph
	//
#ifdef MISSIONPACK
	x = 640 - 48;
	y = 480 - 144;
#else
	x = 640 - 48;
	y = 480 - 48;
#endif

	trap_R_SetColor( NULL );
	CG_DrawPic( x, y, 48, 48, cgs.media.lagometerShader );

	ax = x;
	ay = y;
	aw = 48;
	ah = 48;
	CG_AdjustFrom640( &ax, &ay, &aw, &ah );

	color = -1;
	range = ah / 3;
	mid = ay + range;

	vscale = range / MAX_LAGOMETER_RANGE;

	// draw the frame interpoalte / extrapolate graph
	for ( a = 0 ; a < aw ; a++ ) {
		i = ( lagometer.frameCount - 1 - a ) & (LAG_SAMPLES - 1);
		v = lagometer.frameSamples[i];
		v *= vscale;
		if ( v > 0 ) {
			if ( color != 1 ) {
				color = 1;
				//trap_R_SetColor( g_color_table[ColorIndex(COLOR_YELLOW)] );
				trap_R_SetColor(colortable[2]);
			}
			if ( v > range ) {
				v = range;
			}
			trap_R_DrawStretchPic ( ax + aw - a, mid - v, 1, v, 0, 0, 0, 0, cgs.media.whiteShader );
		} else if ( v < 0 ) {
			if ( color != 2 ) {
				color = 2;
				//trap_R_SetColor( g_color_table[ColorIndex(COLOR_BLUE)] );
				trap_R_SetColor(colortable[0]);
			}
			v = -v;
			if ( v > range ) {
				v = range;
			}
			trap_R_DrawStretchPic( ax + aw - a, mid, 1, v, 0, 0, 0, 0, cgs.media.whiteShader );
		}
	}

	// draw the snapshot latency / drop graph
	range = ah / 2;
	vscale = range / MAX_LAGOMETER_PING;

	for ( a = 0 ; a < aw ; a++ ) {
		i = ( lagometer.snapshotCount - 1 - a ) & (LAG_SAMPLES - 1);
		v = lagometer.snapshotSamples[i];
		if ( v > 0 ) {
			if ( lagometer.snapshotFlags[i] & SNAPFLAG_RATE_DELAYED ) {
				if ( color != 5 ) {
					color = 5;	// YELLOW for rate delay
					//trap_R_SetColor( g_color_table[ColorIndex(COLOR_YELLOW)] );
					trap_R_SetColor(colortable[3]);
				}
			} else {
				if ( color != 3 ) {
					color = 3;
					//trap_R_SetColor( g_color_table[ColorIndex(COLOR_GREEN)] );
					trap_R_SetColor(colortable[1]);
				}
			}
			v = v * vscale;
			if ( v > range ) {
				v = range;
			}
			trap_R_DrawStretchPic( ax + aw - a, ay + ah - v, 1, v, 0, 0, 0, 0, cgs.media.whiteShader );
		} else if ( v < 0 ) {
			if ( color != 4 ) {
				color = 4;		// RED for dropped snapshots
				//trap_R_SetColor( g_color_table[ColorIndex(COLOR_RED)] );
				trap_R_SetColor(colortable[4]);
			}
			trap_R_DrawStretchPic( ax + aw - a, ay + ah - range, 1, range, 0, 0, 0, 0, cgs.media.whiteShader );
		}
	}

	trap_R_SetColor( NULL );

	if ( cg_nopredict.integer || cg_synchronousClients.integer ) {
		CG_DrawBigString( ax, ay, "snc", 1.0 );
	}

	if ( cg_lagometer.integer == 2 && cg.snap && !cg.demoPlayback && cg.snap->ping >= 0 ) {
		static int lastPing = -1, cells;
		static char pingText[24];
		const float cellWidth = CG_HeightToWidth(6);
		if ( lastPing != cg.snap->ping ) {
			lastPing = cg.snap->ping;
			Com_sprintf(pingText,sizeof(pingText),"%d ms",lastPing);
			cells = strlen(pingText);
		}
		CG_DrawStringExtFloat(SCREEN_WIDTH-3-cells*cellWidth,y+2,pingText,
		    colorWhite,qtrue,qtrue,cellWidth,11,cells);
	}
	CG_DrawDisconnect();
}



/*
===============================================================================

CENTER PRINTING

===============================================================================
*/


/*
==============
CG_CenterPrint

Called for important messages that should stay in the center of the screen
for a few moments
==============
*/
void CG_CenterPrint( const char *str, int y, int charWidth ) {
	char	*s;

	Q_strncpyz( cg.centerPrint, str, sizeof(cg.centerPrint) );
    cg.ovaReadyNoticeName.width = 0;

	cg.centerPrintTime = cg.time;
	cg.centerPrintY = y;
	cg.centerPrintCharWidth = charWidth;

	// Count lines for centering and prepare their visible widths on arrival.
	cg.centerPrintLines = 1;
	s = cg.centerPrint;
#ifdef MISSIONPACK
	while ( *s ) {
		if ( *s++ == '\n' ) cg.centerPrintLines++;
	}
#else
	{
		char *line = s, *end;
		int limit = charWidth > 0 ? MIN(255,SCREEN_WIDTH/charWidth) : 50;
		for ( ;; ) {
			end = strchr(line,'\n');
			if ( end ) *end = 0;
			cg.centerPrintCells[line-s] = MIN(limit,CG_UnicodeStrlen(line));
			if ( !end ) break;
			line = end+1;
			cg.centerPrintLines++;
		}
	}
#endif
}


/*
===================
CG_DrawCenterString
===================
*/
static void CG_DrawCenterString( void ) {
	char	*start;
	int		l;
	int		x, y, w;
#ifdef MISSIONPACK // bk010221 - unused else
  int h;
#endif
	float	*color;

	if ( !cg.centerPrintTime ) {
		return;
	}

	color = CG_FadeColor( cg.centerPrintTime, 1000 * cg_centertime.value );
	if ( !color ) {
		return;
	}

	trap_R_SetColor( color );

	start = cg.centerPrint;

	y = cg.centerPrintY - cg.centerPrintLines * BIGCHAR_HEIGHT / 2;
    if (cg.ovaReadyNoticeName.width) {
        const float cell = 9 * OVA_HudWidthScale(), gap = cell;
        const char *status = cg.ovaReadyNoticeValue ? "is ready" : "is not ready";
        vec4_t statusInk = {1, 1, 1, 1};
        float nameWidth = cg.ovaReadyNoticeName.width * cell;
        float left = (640 - (nameWidth + gap + cell * strlen(status))) * .5f;
        statusInk[0] = cg.ovaReadyNoticeValue ? 0 : 1;
        statusInk[1] = cg.ovaReadyNoticeValue ? 1 : 0;
        statusInk[2] = 0;
        statusInk[3] = color[3];
        CG_DrawFrozenName(left,y,&cg.ovaReadyNoticeName,color,cell,18,OVA_NAME_VISIBLE_LIMIT);
        CG_DrawStringExtFloat(left+nameWidth+gap,y,status,statusInk,qtrue,qfalse,cell,18,0);
        return;
    }


#ifdef MISSIONPACK
	while ( 1 ) {
		char linebuffer[1024];

		for ( l = 0; l < 50; l++ ) {
			if ( !start[l] || start[l] == '\n' ) {
				break;
			}
			linebuffer[l] = start[l];
		}
		linebuffer[l] = 0;

		w = CG_Text_Width(linebuffer, 0.5, 0);
		h = CG_Text_Height(linebuffer, 0.5, 0);
		x = (SCREEN_WIDTH - w) / 2;
		CG_Text_Paint(x, y + h, 0.5, color, linebuffer, 0, 0, ITEM_TEXTSTYLE_SHADOWEDMORE);
		y += h + 6;
		while ( *start && ( *start != '\n' ) ) {
			start++;
		}
		if ( !*start ) {
			break;
		}
		start++;
	}
#else
	for ( l = 0; l < cg.centerPrintLines; l++ ) {
		const int cells = cg.centerPrintCells[start-cg.centerPrint];
		w = cg.centerPrintCharWidth*cells;
		x = (SCREEN_WIDTH-w)/2;
		if ( cells )
			CG_DrawStringExt(x,y,start,color,qfalse,qtrue,cg.centerPrintCharWidth,
			    (int)(cg.centerPrintCharWidth*1.5),cells);
		y += cg.centerPrintCharWidth*1.5;
		start += strlen(start)+1;
	}
#endif

	trap_R_SetColor( NULL );
}

/*
=====================
CG_DrawCenter1FctfString
=====================
*/
static void CG_DrawCenter1FctfString( void ) {
    #ifndef MISSIONPACK
    int		x, y, w;
    float       *color;
    char        *line;
    int status;
    
    if(cgs.gametype != GT_1FCTF)
        return;
    
    status = cgs.flagStatus;
    
    //Sago: TODO: Find the proper defines instead of hardcoded values.
    switch(status)
    {
        case 2:
            line = va("Red has the flag!");
            color = colorRed;
            break;
        case 3:
            line = va("Blue has the flag!");
            color = colorBlue;
            break;
        case 4:
            line = va("Flag dropped!");
            color = colorWhite;
            break;
        default:
            return;
            
    };
    y = 100;
    
    
    w = cg.centerPrintCharWidth * CG_DrawStrlen( line );

    x = ( SCREEN_WIDTH - w ) / 2;

    CG_DrawStringExt( x, y, line, color, qfalse, qtrue,
		cg.centerPrintCharWidth, (int)(cg.centerPrintCharWidth * 1.5), 0 );
    
    
    #endif
}



/*
=====================
CG_DrawCenterDDString
=====================
*/
static void CG_DrawCenterDDString( void ) {
    #ifndef MISSIONPACK
    int		x, y, w;
    float       *color;
    char        *line;
    int 		statusA, statusB;
    int sec;
    static int lastDDSec = -100;

    
    if (cgs.gametype != GT_DOUBLE_D) {
        return;
    }
    
    statusA = cgs.redflag;
    statusB = cgs.blueflag;
    
    if( ( ( statusB == statusA ) && ( statusA == TEAM_RED ) ) ||
            ( ( statusB == statusA ) && ( statusA == TEAM_BLUE ) ) ) {
      }
    else
        return; //No team is dominating
    
    if(statusA == TEAM_BLUE) {
        line = va("Blue scores in %i",(cgs.timetaken+10*1000-cg.time)/1000+1);
        color = colorBlue;
    } else if(statusA == TEAM_RED) {
        line = va("Red scores in %i",(cgs.timetaken+10*1000-cg.time)/1000+1);
        color = colorRed;
    } else {
        lastDDSec = -100;
        return;
    }

    sec = (cgs.timetaken+10*1000-cg.time)/1000+1;
    if(sec!=lastDDSec) {
        //A new number is being displayed... play the sound!
        switch ( sec ) {
            case 1:
                trap_S_StartLocalSound( cgs.media.count1Sound, CHAN_ANNOUNCER );
                break;
            case 2:
                trap_S_StartLocalSound( cgs.media.count2Sound, CHAN_ANNOUNCER );
                break;
            case 3:
                trap_S_StartLocalSound( cgs.media.count3Sound, CHAN_ANNOUNCER );
                break;
            case 10:
                trap_S_StartLocalSound( cgs.media.doublerSound , CHAN_ANNOUNCER );
                break;
            default:
                break;
        }
    }
    lastDDSec = sec;
    
    y = 100;
    
    
    w = cg.centerPrintCharWidth * CG_DrawStrlen( line );

    x = ( SCREEN_WIDTH - w ) / 2;

    CG_DrawStringExt( x, y, line, color, qfalse, qtrue,
		cg.centerPrintCharWidth, (int)(cg.centerPrintCharWidth * 1.5), 0 );
    
    #endif
}


/*
================================================================================

CROSSHAIR

================================================================================
*/


/*
=================
CG_DrawCrosshair
=================
*/
static void CG_CrosshairHitColor(vec4_t color) {
    static int colorRevision = -1;
    static float hue, saturation, value;
    int elapsed, duration, fadeTime, style;
    float h, damageFraction, blend = 1.0f;
    vec3_t hitColor;

    if (!cg_crosshairHit.integer || cg.lastHitDamage <= 0) {
        return;
    }
    elapsed = cg.time - cg.lastHitTime;
    duration = (int)Com_Clamp(0, OVA_CROSSHAIR_HIT_MAX_MS, cg_crosshairHitTime.integer);
    if (elapsed < 0 || elapsed >= duration) {
        return;
    }
    if (colorRevision != cg_crosshairHitColor.modificationCount) {
        CG_PlayerColorFromString(cg_crosshairHitColor.string, &hue, &saturation, &value);
        colorRevision = cg_crosshairHitColor.modificationCount;
    }

    h = hue;
    style = cg_crosshairHitStyle.integer;
    damageFraction = MIN(100, cg.lastHitDamage) / 100.0f;
    if (style == 1) {
        blend = 0.5f + 0.5f * damageFraction;
    } else if (style != 0) {
        h += (style == 2 ? 60.0f : -60.0f) * (1.0f - damageFraction);
        if (h >= 360.0f) h -= 360.0f;
        if (h < 0.0f) h += 360.0f;
    }
    Q_HSV2RGB(h, saturation, value, hitColor);
    fadeTime = MIN(75, duration);
    if (style != 0 && duration - elapsed < fadeTime) {
        blend *= (float)(duration - elapsed) / fadeTime;
    }
    color[0] += blend * (hitColor[0] - color[0]);
    color[1] += blend * (hitColor[1] - color[1]);
    color[2] += blend * (hitColor[2] - color[2]);
}

static void CG_DrawCrosshair(void)
{
	float		w, h;
	qhandle_t	hShader, hShaderOutline;
	float		f;
	float		x, y;
	int			ca = 0; //only to get rid of the warning(not useful)
	int			crosshairIndex;
	int 		currentWeapon;
	vec4_t         color;
	
	currentWeapon = cg.predictedPlayerState.weapon;

	if ( !cg_drawCrosshair.integer ) {
		return;
	}

	if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR) {
		return;
	}

	if ( cg.renderingThirdPerson ) {
		return;
	}

	// set color based on health
	if ( cg_crosshairHealth.integer ) {

		switch (cg_crosshairHealth.integer) {
			case 2:
				CG_ColorForHealth2( color );
				break;
			default:
				CG_ColorForHealth( color );
				break;
		}
	} else {
                color[0]=cg_crosshairColorRed.value;
                color[1]=cg_crosshairColorGreen.value;
                color[2]=cg_crosshairColorBlue.value;
                color[3]=1.0f;
	}
	CG_CrosshairHitColor(color);
    color[3]=Com_Clamp(0,1,cg_crosshairAlpha.value);
	trap_R_SetColor( color );

	if( cg_differentCrosshairs.integer == 1 ){
		switch( currentWeapon ){
			case 1:
				w = h = cg_ch1size.value;
				ca = cg_ch1.integer;
				break;
			case 2:
				w = h = cg_ch2size.value;
				ca = cg_ch2.integer;
				break;
			case 3:
				w = h = cg_ch3size.value;
				ca = cg_ch3.integer;
				break;
			case 4:
				w = h = cg_ch4size.value;
				ca = cg_ch4.integer;
				break;
			case 5:
				w = h = cg_ch5size.value;
				ca = cg_ch5.integer;
				break;
			case 6:
				w = h = cg_ch6size.value;
				ca = cg_ch6.integer;
				break;
			case 7:
				w = h = cg_ch7size.value;
				ca = cg_ch7.integer;
				break;
			case 8:
				w = h = cg_ch8size.value;
				ca = cg_ch8.integer;
				break;
			case 9:
				w = h = cg_ch9size.value;
				ca = cg_ch9.integer;
				break;
			case 10:
				w = h = cg_ch10size.value;
				ca = cg_ch10.integer;
				break;
			case 11:
				w = h = cg_ch11size.value;
				ca = cg_ch11.integer;
				break;
			case 12:
				w = h = cg_ch12size.value;
				ca = cg_ch12.integer;
				break;
			case 13:
				w = h = cg_ch13size.value;
				ca = cg_ch13.integer;
				break;
                        default:
                                w = h = cg_crosshairSize.value;
                                ca = cg_drawCrosshair.integer;
                                break;
		}
	}
	else{
		w = h = cg_crosshairSize.value;
		ca = cg_drawCrosshair.integer;
	}

	w = CG_HeightToWidth(h);
	
	if( cg_crosshairPulse.integer ){
		// pulse the size of the crosshair when picking up items
		f = cg.time - cg.itemPickupBlendTime;
		if ( f > 0 && f < ITEM_BLOB_TIME ) {
			f /= ITEM_BLOB_TIME;
			w *= ( 1 + f );
			h *= ( 1 + f );
		}
	}

	x = cg_crosshairX.integer;
	y = cg_crosshairY.integer;
	CG_AdjustFrom640( &x, &y, &w, &h );

	if (ca < 1) {
		ca = 1;
	}

	crosshairIndex = CG_RegisterCrosshair( ca );
	hShader = cgs.media.crosshairShader[crosshairIndex];
	hShaderOutline = cgs.media.crosshairOutlineShader[crosshairIndex];

        if(!hShader) {
            ca=1;hShader = cgs.media.crosshairShader[ 0 ];
	    hShaderOutline = cgs.media.crosshairOutlineShader[ 0 ];
	}
    {float scale=OVA_CrosshairDrawScale(ca);w*=scale;h*=scale;}

	// draw the outline under the white crosshair
	if (hShaderOutline && cg_crosshairOutline.integer) {
        vec4_t edge;
        edge[0]=cg_crosshairEdgeRed.value;edge[1]=cg_crosshairEdgeGreen.value;
        edge[2]=cg_crosshairEdgeBlue.value;edge[3]=cg_crosshairOutlineAlpha.value;
        trap_R_SetColor(edge);
		trap_R_DrawStretchPic( x + cg.refdef.x + 0.5 * (cg.refdef.width - w),
				y + cg.refdef.y + 0.5 * (cg.refdef.height - h),
				w, h, 0, 0, 1, 1, hShaderOutline );
        trap_R_SetColor(color);
	}

	trap_R_DrawStretchPic( x + cg.refdef.x + 0.5 * (cg.refdef.width - w),
		y + cg.refdef.y + 0.5 * (cg.refdef.height - h),
		w, h, 0, 0, 1, 1, hShader );
    trap_R_SetColor(NULL);
}

/*
=================
CG_DrawCrosshair3D
=================
*/
static void CG_DrawCrosshair3D(void)
{
	float		w, h;
	qhandle_t	hShader;
	float		f;
	int			ca;

	trace_t trace;
	vec3_t endpos;
	float stereoSep, zProj, maxdist, xmax;
	char rendererinfos[128];
	refEntity_t ent;

	if ( !cg_drawCrosshair.integer ) {
		return;
	}

	if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR) {
		return;
	}

	if ( cg.renderingThirdPerson ) {
		return;
	}

	w = h = cg_crosshairSize.value;

	// pulse the size of the crosshair when picking up items
	f = cg.time - cg.itemPickupBlendTime;
	if ( f > 0 && f < ITEM_BLOB_TIME ) {
		f /= ITEM_BLOB_TIME;
		w *= ( 1 + f );
		h *= ( 1 + f );
	}

	ca = cg_drawCrosshair.integer;
	if (ca < 1)ca=1;
	hShader = cgs.media.crosshairShader[CG_RegisterCrosshair( ca )];
        if(!hShader){ca=1;hShader=cgs.media.crosshairShader[0];}
    {float scale=OVA_CrosshairDrawScale(ca);w*=scale;h*=scale;}

	// Use a different method rendering the crosshair so players don't see two of them when
	// focusing their eyes at distant objects with high stereo separation
	// We are going to trace to the next shootable object and place the crosshair in front of it.

	// first get all the important renderer information
	trap_Cvar_VariableStringBuffer("r_zProj", rendererinfos, sizeof(rendererinfos));
	zProj = atof(rendererinfos);
	trap_Cvar_VariableStringBuffer("r_stereoSeparation", rendererinfos, sizeof(rendererinfos));
	stereoSep = zProj / atof(rendererinfos);
	
	xmax = zProj * tan(cg.refdef.fov_x * M_PI / 360.0f);
	
	// let the trace run through until a change in stereo separation of the crosshair becomes less than one pixel.
	maxdist = cgs.glconfig.vidWidth * stereoSep * zProj / (2 * xmax);
	VectorMA(cg.refdef.vieworg, maxdist, cg.refdef.viewaxis[0], endpos);
	CG_Trace(&trace, cg.refdef.vieworg, NULL, NULL, endpos, 0, MASK_SHOT);
	
	memset(&ent, 0, sizeof(ent));
	ent.reType = RT_SPRITE;
	ent.renderfx = RF_DEPTHHACK | RF_CROSSHAIR;
	
	VectorCopy(trace.endpos, ent.origin);
	
	// scale the crosshair so it appears the same size for all distances
	ent.radius = w / 640 * xmax * trace.fraction * maxdist / zProj;
	ent.customShader = hShader;

	trap_R_AddRefEntityToScene(&ent);
}



/*
=================
CG_ScanForCrosshairEntity
=================
*/
static int CG_ScanForCrosshairEntity( void ) {
	trace_t		trace;
	vec3_t		start, end;
	int			content;
	qboolean throughwall = (cgs.ratFlags & RAT_FRIENDSWALLHACK && cg.snap->ps.persistant[PERS_TEAM] != TEAM_SPECTATOR);
	qboolean lookedThroughWall = qfalse;
	int clientNum;

	VectorCopy( cg.refdef.vieworg, start );
	VectorMA( start, 131072, cg.refdef.viewaxis[0], end );


	CG_Trace( &trace, start, vec3_origin, vec3_origin, end, 
		cg.snap->ps.clientNum, 
		CONTENTS_SOLID |CONTENTS_BODY );
	if ( trace.entityNum >= MAX_CLIENTS 
			&& !CG_IsFrozenPlayer(&cg_entities[trace.entityNum])) {
		if (throughwall) {
			CG_Trace( &trace, start, vec3_origin, vec3_origin, end, 
					cg.snap->ps.clientNum, 
					CONTENTS_BODY );
			if ( trace.entityNum >= MAX_CLIENTS 
					&& !CG_IsFrozenPlayer(&cg_entities[trace.entityNum])) {
				return -1;
			}
			lookedThroughWall = qtrue;
		}  else {
			return -1;
		}
	}

	if (trace.entityNum >= MAX_CLIENTS) {
		clientNum = cg_entities[trace.entityNum].currentState.clientNum;
		if (clientNum < 0 || clientNum >= MAX_CLIENTS) {
			return -1;
		}
	} else {
		clientNum = trace.entityNum;
	}

	// if the player is in fog, don't show it
	content = CG_PointContents( trace.endpos, cg.snap->ps.clientNum );
	if ( content & CONTENTS_FOG ) {
		return -1;
	}

	// if the player is invisible, don't show it
	if ( cg_entities[ trace.entityNum ].currentState.powerups & ( 1 << PW_INVIS ) ) {
		return -1;
	}

	// hide enemies during Treasure Hunter Hiding phase
	if (cgs.gametype == GT_TREASURE_HUNTER 
			&& trace.entityNum < MAX_CLIENTS
			&& !CG_THPlayerVisible(&cg_entities[ trace.entityNum ])) {
		return -1;
	}

	if (throughwall && lookedThroughWall) {
		// XXX: technically, this could give an enemy's position away
		// when he obscures the position of a friend
		clientInfo_t	*ci;
		ci = &cgs.clientinfo[clientNum];
	       	if (!ci->infoValid) {
			return -1;
		}
		if (ci->team != cg.snap->ps.persistant[PERS_TEAM]) {
			return -1;
		}
	}

	// update the fade timer
	cg.crosshairClientNum = clientNum;
	cg.crosshairClientTime = cg.time;
	return lookedThroughWall ? -1 : clientNum;
}

static void CG_DrawZoomScope( void ) {
	int weapon = cg.predictedPlayerState.weapon;
	qhandle_t shader;
	float h,w;
	float color[4] = { 0.0, 0.0, 0.0, 1.0 };
	float hue, sat, val;

	if (!cg_drawZoomScope.integer || !cg.zoomed) {
		return;
	}

	switch (weapon) {
		case WP_MACHINEGUN:
			shader = cgs.media.zoomScopeMGShader;
			CG_PlayerColorFromString(cg_zoomScopeMGColor.string, &hue, &sat, &val);
			Q_HSV2RGB(hue,sat,val, color);
			break;
		case WP_RAILGUN:
			shader = cgs.media.zoomScopeRGShader;
			CG_PlayerColorFromString(cg_zoomScopeRGColor.string, &hue, &sat, &val);
			Q_HSV2RGB(hue,sat,val, color);
			break;
		default:
			return;
	}
	color[3] = 1.0;

	h = SCREEN_HEIGHT * cg_zoomScopeSize.value;
	w = CG_HeightToWidth(h);
	trap_R_SetColor(color);
	CG_DrawPic((SCREEN_WIDTH - w)/2.0, (SCREEN_HEIGHT-h)/2.0, w, h, shader);
	color[0] = color[1] = color[2] = 0.0;
	color[3] = 0.6;
	if (h < SCREEN_HEIGHT) {
		CG_FillRect((SCREEN_WIDTH - w)/2.0, 0, w, (SCREEN_HEIGHT-h)/2.0, color);
		CG_FillRect((SCREEN_WIDTH - w)/2.0, SCREEN_HEIGHT-(SCREEN_HEIGHT-h)/2.0, w, (SCREEN_HEIGHT-h)/2.0, color);
	}
	if (w < SCREEN_WIDTH) {
		CG_FillRect(0, 0, (SCREEN_WIDTH-w)/2.0, SCREEN_HEIGHT, color);
		CG_FillRect((SCREEN_WIDTH + w)/2.0, 0, (SCREEN_WIDTH-w)/2.0, SCREEN_HEIGHT, color);
	}
	trap_R_SetColor(NULL);
}


static void CG_DrawEmptyIndicator( void ) {
	int ammo, ammoSaved;
	vec4_t color = { 1.0, 0.0, 0.0, 1.0 };
	int weapon = cg.predictedPlayerState.weapon;
	int char_height;
	int char_width;
	char *s;
	float h;
	float w;

	if (!cg_emptyIndicator.integer) {
		return;
	}

	if (weapon < 0 || weapon >= MAX_WEAPONS) {
		return;
	}

	if (cg_predictWeapons.integer) {
		ammoSaved=cg.predictedPlayerState.ammo[weapon];
	} else {
		ammoSaved=cg.snap->ps.ammo[weapon];
	}

	ammo = ammoSaved;
	ammo = MIN(100, (ammo*100)/CG_FullAmmo(weapon));

	if (ammo > 20 
			|| ammo < 0
			|| cg.predictedPlayerState.weaponstate == WEAPON_DROPPING
			|| cg.predictedPlayerState.weaponstate == WEAPON_RAISING
			|| cg.predictedPlayerState.pm_type == PM_DEAD
			) {
		return;
	}

	char_height = 10; 
	char_width = CG_HeightToWidth(char_height);
	s = ammoSaved == 0 ? "EMPTY" : "LOW";

	h = 180;

	w = CG_DrawStrlen(s) * char_width;
	CG_DrawStringExtFloat( (SCREEN_WIDTH - w) / 2.0, (SCREEN_HEIGHT + h - char_height)/2.0,
			s, color, qtrue, qfalse,
			char_width,
			char_height, 0 );
	if (ammoSaved == 0) {
		color[3] = 0.5;
		w = CG_HeightToWidth(h*1.6);
		CG_DrawCorners((SCREEN_WIDTH - w)/2.0,
				(SCREEN_HEIGHT - h)/2.0,
				w,
				h,
				h/5.0,
				4,
				color);
	}
}

#define MAX_RELOADTIME RAIL_RELOAD_REGULAR
static void CG_DrawReloadIndicator( void ) {
	int time = cg.predictedPlayerState.weaponTime;
	float width;
	int ammo, ammoSaved;
	vec4_t color;
	int weapon = cg.predictedPlayerState.weapon;

	if (!cg_reloadIndicator.integer
			|| cg.predictedPlayerState.pm_type == PM_DEAD
			) {
		return;
	}

	if (weapon < 0 || weapon >= MAX_WEAPONS) {
		return;
	}

	if (cg_predictWeapons.integer) {
		ammoSaved=cg.predictedPlayerState.ammo[weapon];
	} else {
		ammoSaved=cg.snap->ps.ammo[weapon];
	}

	ammo = ammoSaved;
	ammo = MIN(100, (ammo*100)/CG_FullAmmo(weapon));

	if (ammo <= 20) {
		color[0] = 1.0;
		color[1] = 0.0;
		color[2] = 0.0;
	} else if (ammo <= 50) {
		color[0] = 1.0;
		color[1] = 1.0;
		color[2] = 0.0;
	} else {
		color[0] = 1.0;
		color[1] = 1.0;
		color[2] = 1.0;
	}
	color[3] = MAX(0.0, MIN(1.0, cg_reloadIndicatorAlpha.value));


	if (ammoSaved != 0) {
		if (cg.predictedPlayerState.weaponstate != WEAPON_FIRING || time <= 0) {
			return;
		}

		switch ( weapon ) {
			case WP_LIGHTNING:
			case WP_MACHINEGUN:
			case WP_PLASMAGUN:
			case WP_BFG:
			case WP_CHAINGUN:
				return;
		}
		width = MIN(1.0,(float)time/MAX_RELOADTIME) * CG_HeightToWidth(cg_reloadIndicatorWidth.value);
	} else {
		width = CG_HeightToWidth(cg_reloadIndicatorWidth.value);
	}

	CG_FillRect((SCREEN_WIDTH - width)/2,
			cg_reloadIndicatorY.value,
			width,
			cg_reloadIndicatorHeight.value,
			color);

}

/*
=====================
CG_DrawCrosshairNames
=====================
*/
static void CG_DrawCrosshairNames( void ) {
	float		*color;
	int	char_width;
	int	char_height = 8;


	int target, mode = cg_drawCrosshairNames.integer;
	if ( !mode || cg.renderingThirdPerson ) return;

	if ( mode != 2 ) OVA_DrawPlayerNames(-1);
	if ( !cg_drawCrosshair.integer ) return;

	target = CG_ScanForCrosshairEntity();
	if ( mode == 2 && target >= 0 ) OVA_DrawPlayerNames(target);
	if ( !CG_IsTeamGametype() || !cg_crosshairNamesHealth.integer ) return;

	// draw the name of the player being looked at
	color = CG_FadeColor( cg.crosshairClientTime, 1000 );
	if ( !color ) {
		trap_R_SetColor( NULL );
		return;
	}

#ifndef MISSIONPACK
	char_width = CG_HeightToWidth(char_height);
	color [0] = color[1] = color[2] = color[3] = 1.0;
	if (CG_IsTeamGametype() && cg_crosshairNamesHealth.integer) {
		if (cgs.clientinfo[cg.crosshairClientNum].team == cg.snap->ps.persistant[PERS_TEAM]) {
            int health=cgs.clientinfo[cg.crosshairClientNum].health;
            char healthText[16];
            vec4_t healthcolor;
            OVA_HudHealthColor(health,0.5f,healthcolor);
            Com_sprintf(healthText,sizeof(healthText),"%i",health);
            /* One centered HP value; armor is not part of this aiming readout. */
            CG_DrawStringExt(320-CG_DrawStrlen(healthText)*char_width/2,
                cg_crosshairNamesY.integer+(char_height*1.20),healthText,
                healthcolor,qtrue,qfalse,char_width,char_height,0);
        }
    }
#endif
	trap_R_SetColor( NULL );
}


//==============================================================================

/*
=================
CG_DrawSpectator
=================
*/
static void CG_DrawSpectator(void) {
    /* Feedback: no lower spectator label, join hint or Rat advertisement. */
}

/*
=================
CG_DrawVote
=================
*/
#include "ova_beta090_vote_hud.inc"

static void CG_DrawVote(void) {
    qboolean changed = cgs.voteModified;

	if ( !cgs.voteTime ) {
		return;
	}

	// play a talk beep whenever it is modified
	if ( cgs.voteModified ) {
		cgs.voteModified = qfalse;
		trap_S_StartLocalSound( cgs.media.talkSound, CHAN_LOCAL_SOUND );
	}

    OVA_DrawVoteNotice(16,cgs.voteString,cgs.voteYes,cgs.voteNo,qfalse,changed,&cgs.ovaVoteCallers[0],qfalse);
}

/*
=================
CG_DrawTeamVote
=================
*/
static void CG_DrawTeamVote(void) {
	int cs_offset;
    qboolean changed;

	if ( cgs.clientinfo[cg.clientNum].team == TEAM_RED )
		cs_offset = 0;
	else if ( cgs.clientinfo[cg.clientNum].team == TEAM_BLUE )
		cs_offset = 1;
	else
		return;

	if ( !cgs.teamVoteTime[cs_offset] ) {
		return;
	}

	// play a talk beep whenever it is modified
    changed = cgs.teamVoteModified[cs_offset];
	if ( changed ) {
		cgs.teamVoteModified[cs_offset] = qfalse;
		trap_S_StartLocalSound( cgs.media.talkSound, CHAN_LOCAL_SOUND );
	}

    OVA_DrawVoteNotice(380,cgs.teamVoteString[cs_offset],cgs.teamVoteYes[cs_offset],cgs.teamVoteNo[cs_offset],qtrue,changed,&cgs.ovaVoteCallers[cs_offset+1],qfalse);
}

static qboolean CG_DrawThawing(void) {
        char *s;
        int w;
	unsigned int frozenState = cg.snap->ps.stats[STAT_FROZENSTATE];
	float thawFrac;
	float color[4];
	float width, height, x, y;

	if (!(frozenState & FROZENSTATE_FROZEN)) {
		return qfalse;
	}

	thawFrac = (float)(frozenState >> 2)/0xff;
	s = va("Thawing: %i%%", (int)(thawFrac * 100));
	w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;
	CG_DrawSmallStringColor(320-w/2,350, s, colorYellow);

	color[3] = 1.0;
	if (frozenState & FROZENSTATE_THAWING) {
		color[0] = 0.0;
		color[1] = 1.0;
		color[2] = 0.0;
	} else {
		color[0] = 0.0;
		color[1] = 0.31;
		color[2] = 1.0;
	}

	height = 10;
	width = 180;
	x = 320 - width/2;
	y = 335;
	CG_FillRect(x,y, thawFrac*width, height, color);
	CG_DrawRect(x,y, width, height, 1, color);

	return qtrue;
}


void CG_ReplayScoreboard( void ) {
	int rows[MAX_CLIENTS][8];
	int count, i, j;
	if ( !cg.replayPlayback || !cg.snap || cg.replayScoreTime == cg.snap->serverTime ) return;
	cg.replayScoreTime = cg.snap->serverTime;
	count = trap_OVA_ReplayScores( cg.snap->serverTime, rows );
	if ( count < 0 || count > MAX_CLIENTS ) return;
	cg.numScores = 0;
	cg.teamScores[0] = cgs.scores1;
	cg.teamScores[1] = cgs.scores2;
	memset( cg.scores, 0, sizeof(cg.scores) );
	for ( i = 0; i < count; ++i ) {
		int slot = rows[i][0];
		score_t row;
		if ( slot < 0 || slot >= MAX_CLIENTS || !cgs.clientinfo[slot].infoValid ) continue;
		memset( &row, 0, sizeof(row) );
		row.client = slot;
        row.score = cgs.clientinfo[slot].ovaScorePhase && cgs.clientinfo[slot].team==TEAM_SPECTATOR ? 0 :
            rows[i][1]-cgs.clientinfo[slot].ovaScoreBase;
		row.ping = rows[i][2];
		row.impressiveCount = rows[i][4];
		row.excellentCount = rows[i][5];
		row.guantletCount = rows[i][6];
		row.isDead = rows[i][7] != 0;
		row.team = cgs.clientinfo[slot].team;
		cgs.clientinfo[slot].score = row.score;
		cgs.clientinfo[slot].isDead = row.isDead;
		for ( j = cg.numScores++; j > 0 && cg.scores[j - 1].score < row.score; --j ) {
			cg.scores[j] = cg.scores[j - 1];
		}
		cg.scores[j] = row;
	}
	cgs.ovaFinalScoresReceived = qtrue;
}

static qboolean CG_DrawScoreboard( void ) {
	if ( cg.replayPlayback && (cg.showScores || cg.snap->ps.pm_type == PM_INTERMISSION) ) {
		CG_ReplayScoreboard();
	}
#ifdef MISSIONPACK
	static qboolean firstTime = qtrue;
	float fade, *fadeColor;

	if (menuScoreboard) {
		menuScoreboard->window.flags &= ~WINDOW_FORCED;
	}
	if (cg_paused.integer) {
		cg.deferredPlayerLoading = 0;
		firstTime = qtrue;
		return qfalse;
	}

	// should never happen in Team Arena
	if (cgs.gametype == GT_SINGLE_PLAYER && cg.predictedPlayerState.pm_type == PM_INTERMISSION ) {
		cg.deferredPlayerLoading = 0;
		firstTime = qtrue;
		return qfalse;
	}

	// don't draw scoreboard during death while warmup up
	if ( cg.warmup && !cg.showScores ) {
		return qfalse;
	}

	if ( cg.showScores || cg.predictedPlayerState.pm_type == PM_DEAD || cg.predictedPlayerState.pm_type == PM_INTERMISSION ) {
		fade = 1.0;
		fadeColor = colorWhite;
	} else {
		fadeColor = CG_FadeColor( cg.scoreFadeTime, FADE_TIME );
		if ( !fadeColor ) {
			// next time scoreboard comes up, don't print killer
			cg.deferredPlayerLoading = 0;
			cg.killerName[0] = 0;
			firstTime = qtrue;
			return qfalse;
		}
		fade = *fadeColor;
	}																					  


	if (menuScoreboard == NULL) {
		if (CG_IsTeamGametype()) {
			menuScoreboard = Menus_FindByName("teamscore_menu");
		} else {
			menuScoreboard = Menus_FindByName("score_menu");
		}
	}

	if (menuScoreboard) {
		if (firstTime) {
			CG_SetScoreSelection(menuScoreboard);
			firstTime = qfalse;
		}
		Menu_Paint(menuScoreboard, qtrue);
	}

	// load any models that have been deferred
	if ( ++cg.deferredPlayerLoading > 10 ) {
		CG_LoadDeferredPlayers();
	}

	return qtrue;
#else
    CG_DrawThawing(); /* Respawn timing stays server-owned; no respawn text. */
    if(cgs.gametype==GT_RACE)return OVA_DrawRaceScoreboard();
	if (BG_IsElimTeamGT(cgs.gametype)) return OVA_DrawScoreboard();
	if (cg_ratScoreboard.integer) {
		return CG_DrawRatScoreboard();
	} else {
		return CG_DrawOldScoreboard();
	}
#endif
}

#define ACCBOARD_XPOS 500
#define ACCBOARD_YPOS 150
#define ACCBOARD_HEIGHT 20
#define ACCBOARD_WIDTH 75
#define ACCITEM_SIZE 16

static qboolean CG_DrawAccuracyWindows(qboolean preview) {
    static const char * const labels[][2] = {
        {"This", "round"}, {"Last", "round"}, {"Overall", NULL}
    };
    const int columns = sizeof(labels) / sizeof(labels[0]);
    const vec4_t panel = {.078f,.078f,.086f,.96f};
    const vec4_t header = {.16f,.16f,.172f,1};
    const vec4_t muted = {.90f,.90f,.92f,1};
    const qboolean current = cg.ovaAccuracyValid && cg.ovaAccuracySubject == CG_AccuracySubject();
    const float scale = OVA_HudWidthScale();
    const float width = 151 * scale;
    const float left = SCREEN_WIDTH - 10 * scale - width;
    const float top = ACCBOARD_YPOS;
    const float headerHeight = 24;
    const float rowHeight = 16;
    int weapons[WP_NUM_WEAPONS], count = 0;
    int weapon, row, column;
    float y;

    /* Refresh only while visible. Rapid toggles share the same subscription. */
    if (!preview && cg.showAcc && cg.ovaAccuracyWindows >= 2 && !cg.demoPlayback &&
        (!cg.accRequestTime || cg.time < cg.accRequestTime ||
         cg.time - cg.accRequestTime >= (current ? 5000 : 2000))) {
        cg.accRequestTime = cg.time;
        trap_SendClientCommand("accsubscribe");
    }

    for (weapon = WP_GAUNTLET; weapon < WP_NUM_WEAPONS; ++weapon) {
        if (weapon <= WP_PLASMAGUN ||
            (weapon != WP_GRAPPLING_HOOK && cg_weapons[weapon].weaponIcon))
            weapons[count++] = weapon;
    }

    CG_FillRect(left, top + headerHeight, width, 2 + rowHeight * count, panel);
    CG_FillRect(left, top, width, headerHeight, header);
    for (row = 0, y = top + headerHeight + 1; row < count; ++row, y += rowHeight) {
        weapon = weapons[row];
        if (cg_weapons[weapon].weaponIcon)
            CG_DrawPic(left + 7 * scale, y + 1, CG_HeightToWidth(13), 13, cg_weapons[weapon].weaponIcon);
    }
    for (column = 0; column < columns; ++column) {
        const float center = left + (43.5f + column * 41) * scale;
        const float cell = 5.3f * scale;
        const char *first = labels[column][0];
        const char *second = labels[column][1];
        if (!preview && column == 0 && cg.warmup) {
            first = "Warmup";
            second = NULL;
        }
        CG_DrawUnicodeStringExtFloat(center - CG_DrawStrlen(first) * cell * .5f,
            top + (second ? 1 : 7), first, muted, qtrue, qfalse, cell, 11, 0);
        if (second)
            CG_DrawUnicodeStringExtFloat(center - CG_DrawStrlen(second) * cell * .5f,
                top + 12, second, muted, qtrue, qfalse, cell, 11, 0);
    }

    for (row = 0, y = top + headerHeight + 1; row < count; ++row, y += rowHeight) {
        weapon = weapons[row];
        if (!cg_weapons[weapon].weaponIcon)
            CG_DrawUnicodeStringExtFloat(left + 4 * scale, y + 2, OVA_WeaponShortName(weapon),
                colorWhite, qtrue, qfalse, 4.5f * scale, 11, 0);
        for (column = 0; column < columns; ++column) {
            const float center = left + (43.5f + column * 41) * scale;
            const float cell = 5.5f * scale;
            const char *text = preview ? (row < 2 ? "\xe2\x80\x94" : "45%") :
                current ? cg.ovaAccuracyText[weapon - 1][column] : "\xe2\x80\x94";
            CG_DrawUnicodeStringExtFloat(center - CG_DrawStrlen(text) * cell * .5f,
                y + 2, text, colorWhite, qtrue, qfalse, cell, 12, 0);
        }
    }
    return qtrue;
}

qboolean CG_DrawAccboard( void ) {
        int counter, i;
        qboolean current;

        i = 0;

        if( !cg.showAcc ){
                return qfalse;
        }
        if (cgs.gametype == GT_ELIMINATION && cg.ovaAccuracyWindows)
                return CG_DrawAccuracyWindows(qfalse);
        current = cg.accSubject == CG_AccuracySubject();
        trap_R_SetColor( colorWhite );

        for( counter = 0; counter+2 <= WP_PLASMAGUN ; counter++ ){
                if( cg_weapons[counter+2].weaponIcon && counter != WP_PROX_LAUNCHER && counter != WP_GRAPPLING_HOOK )
                        i++;
        }

        { /* Same neutral gray as OVA settings; weapon colors remain unchanged. */
            const vec4_t panel={.078f,.078f,.086f,1};
            CG_FillRect(ACCBOARD_XPOS,ACCBOARD_YPOS,ACCBOARD_WIDTH,ACCBOARD_HEIGHT*(i+1),panel);
        }

        i = 0;

        for( counter = 0 ; counter+2 <= WP_PLASMAGUN ; counter++ ){
                if( cg_weapons[counter+2].weaponIcon && counter != WP_PROX_LAUNCHER && counter != WP_GRAPPLING_HOOK ){
                        CG_DrawPic( ACCBOARD_XPOS + 10, ACCBOARD_YPOS + 10 +i*ACCBOARD_HEIGHT, ACCITEM_SIZE, ACCITEM_SIZE, cg_weapons[counter+2].weaponIcon );
                        if( current && cg.accuracys[counter][0] > 0 )
                                CG_DrawSmallStringColor(ACCBOARD_XPOS + 10 + ACCITEM_SIZE + 10, ACCBOARD_YPOS + 10 +i*ACCBOARD_HEIGHT + ACCITEM_SIZE/2 - SMALLCHAR_HEIGHT/2 ,
                                         va("%i%s",(int)(((float)cg.accuracys[counter][1]*100)/((float)(cg.accuracys[counter][0]))),"%"), colorWhite);
                        else
                                CG_DrawSmallStringColor(ACCBOARD_XPOS + 10 + ACCITEM_SIZE + 10, ACCBOARD_YPOS + 10 +i*ACCBOARD_HEIGHT + ACCITEM_SIZE/2 - SMALLCHAR_HEIGHT/2 , "-%", colorWhite);
                        i++;
                }
        }

        trap_R_SetColor(NULL);
        return qtrue;
}


/*
=================
CG_DrawIntermission
=================
*/
static void CG_DrawIntermission( void ) {
//	int key;
#ifdef MISSIONPACK
	//if (cg_singlePlayer.integer) {
	//	CG_DrawCenterString();
	//	return;
	//}
#else
	if ( cgs.gametype == GT_SINGLE_PLAYER ) {
		CG_DrawCenterString();
		return;
	}
#endif
	cg.scoreFadeTime = cg.time;
	cg.scoreBoardShowing = CG_DrawScoreboard();


	if (cgs.nextmapVoteEndTime) {
		int remaining = ceil((float)(cgs.nextmapVoteEndTime - cg.time)/1000.0);
		if (remaining < 0) {
			remaining = 0;
		}
		trap_Cvar_Set("ui_nextmapvote_remaining", va("%i", remaining));
	}
}




/*
=================
CG_DrawAmmoWarning
=================
*/
static void CG_DrawAmmoWarning( void ) {
	const char	*s;
	int			w;

	//Don't report in instant gib same with RA
	if(cgs.nopickup)
		return;

	if ( cg_drawAmmoWarning.integer == 0 ) {
		return;
	}

	if ( !cg.lowAmmoWarning ) {
		return;
	}

	if ( cg.lowAmmoWarning == 2 ) {
		s = "OUT OF AMMO";
	} else {
		s = "LOW AMMO WARNING";
	}
	w = CG_DrawStrlen( s ) * BIGCHAR_WIDTH;
	CG_DrawBigString(320 - w / 2, 64, s, 1.0F);
}


//#ifdef MISSIONPACK
/*
=================
CG_DrawProxWarning
=================
*/
static void CG_DrawProxWarning( void ) {
	char s [32];
	int			w;
  static int proxTime;
  static int proxCounter;
  static int proxTick;

	if( !(cg.snap->ps.eFlags & EF_TICKING ) ) {
    proxTime = 0;
		return;
	}

  if (proxTime == 0) {
    proxTime = cg.time + 5000;
    proxCounter = 5;
    proxTick = 0;
  }

  if (cg.time > proxTime) {
    proxTick = proxCounter--;
    proxTime = cg.time + 1000;
  }

  if (proxTick != 0) {
    Com_sprintf(s, sizeof(s), "INTERNAL COMBUSTION IN: %i", proxTick);
  } else {
    Com_sprintf(s, sizeof(s), "YOU HAVE BEEN MINED");
  }

	w = CG_DrawStrlen( s ) * BIGCHAR_WIDTH;
	CG_DrawBigStringColor( 320 - w / 2, 64 + BIGCHAR_HEIGHT, s, g_color_table[ColorIndex(COLOR_RED)] );
}
//#endif


/*
=================
CG_DrawWarmup
=================
*/
static void CG_DrawWarmup( void ) {
	int			w;
	int			sec;
	int			i;
#ifdef MISSIONPACK
	float scale;
#endif 
	clientInfo_t	*ci1, *ci2;
	int			cw;
	const char	*s;

	sec = cg.warmup;
	if ( !sec ) {
		return;
	}

	if ( sec < 0 ) {
		if (cgs.voteTime) {
			return;
		}
		s = "Waiting for players";		
		w = CG_DrawStrlen( s ) * MEDIUMCHAR_WIDTH;
		//CG_DrawBigString(320 - w / 2, 24, s, 1.0F);
		CG_DrawMediumString(320 - w / 2, 10, s, 0.75F);
		cg.warmupCount = 0;
		return;
	}

	if (cgs.gametype == GT_TOURNAMENT) {
		// find the two active players
		ci1 = NULL;
		ci2 = NULL;
		for ( i = 0 ; i < cgs.maxclients ; i++ ) {
			if ( cgs.clientinfo[i].infoValid && cgs.clientinfo[i].team == TEAM_FREE ) {
				if ( !ci1 ) {
					ci1 = &cgs.clientinfo[i];
				} else {
					ci2 = &cgs.clientinfo[i];
				}
			}
		}

		if ( ci1 && ci2 ) {
			s = va( "%s %svs %s", ci1->ovaPlainName, S_COLOR_WHITE, ci2->ovaPlainName );
#ifdef MISSIONPACK
			w = CG_Text_Width(s, 0.6f, 0);
			CG_Text_Paint(320 - w / 2, 60, 0.6f, colorWhite, s, 0, 0, ITEM_TEXTSTYLE_SHADOWEDMORE);
#else
			w = CG_DrawStrlen( s );
			if ( w > 640 / BIGCHAR_WIDTH ) {
				cw = 640 / w;
			} else {
				cw = BIGCHAR_WIDTH;
			}
			CG_DrawStringExt( 320 - w * cw/2, 8,s, colorWhite, 
					qfalse, qtrue, cw, (int)(cw * 1.5f), 0 );
#endif
		}
	} 
//	else {
//		if ( cgs.gametype == GT_FFA ) {
//			s = "Free For All";
//		} else if ( cgs.gametype == GT_TEAM ) {
//			s = "Team Deathmatch";
//		} else if ( cgs.gametype == GT_CTF ) {
//			s = "Capture the Flag";
//		} else if ( cgs.gametype == GT_ELIMINATION ) {
//			s = "Elimination";
//		} else if ( cgs.gametype == GT_CTF_ELIMINATION ) {
//			s = "CTF Elimination";
//		} else if ( cgs.gametype == GT_LMS ) {
//			s = "Last Man Standing";
//		} else if ( cgs.gametype == GT_DOUBLE_D ) {
//			s = "Double Domination";
//		} else if ( cgs.gametype == GT_1FCTF ) {
//			s = "One Flag CTF";
//		} else if ( cgs.gametype == GT_OBELISK ) {
//			s = "Overload";
//		} else if ( cgs.gametype == GT_HARVESTER ) {
//			s = "Harvester";
//                } else if ( cgs.gametype == GT_DOMINATION ) {
//			s = "Domination";
//		} else {
//			s = "";
//		}
//#ifdef MISSIONPACK
//		w = CG_Text_Width(s, 0.6f, 0);
//		CG_Text_Paint(320 - w / 2, 90, 0.6f, colorWhite, s, 0, 0, ITEM_TEXTSTYLE_SHADOWEDMORE);
//#else
//		w = CG_DrawStrlen( s );
//		if ( w > 640 / BIGCHAR_WIDTH ) {
//			cw = 640 / w;
//		} else {
//			cw = BIGCHAR_WIDTH;
//		}
//		CG_DrawStringExt( 320 - w * cw/2, 8,s, colorWhite, 
//				qfalse, qtrue, cw, (int)(cw * 1.1f), 0 );
//#endif
//	}

	sec = ( sec - cg.time ) / 1000;
	if ( sec < 0 ) {
		cg.warmup = 0;
		sec = 0;
	}
	s = va( "Starts in: %i", sec + 1 );
	if ( sec != cg.warmupCount ) {
		cg.warmupCount = sec;
		switch ( sec ) {
		case 0:
			trap_S_StartLocalSound( cgs.media.count1Sound, CHAN_ANNOUNCER );
			break;
		case 1:
			trap_S_StartLocalSound( cgs.media.count2Sound, CHAN_ANNOUNCER );
			break;
		case 2:
			trap_S_StartLocalSound( cgs.media.count3Sound, CHAN_ANNOUNCER );
			break;
		default:
			break;
		}
	}
#ifdef MISSIONPACK
	scale = 0.45f;
#endif
	switch ( cg.warmupCount ) {
	case 0:
		cw = 28;
#ifdef MISSIONPACK
		scale = 0.54f;
#endif
		break;
	case 1:
		cw = 24;
#ifdef MISSIONPACK
		scale = 0.51f;
#endif
		break;
	case 2:
		cw = 20;
#ifdef MISSIONPACK
		scale = 0.48f;
#endif
		break;
	default:
		cw = 16;
#ifdef MISSIONPACK
		scale = 0.45f;
#endif
		break;
	}

#ifdef MISSIONPACK
		w = CG_Text_Width(s, scale, 0);
		CG_Text_Paint(320 - w / 2, 125, scale, colorWhite, s, 0, 0, ITEM_TEXTSTYLE_SHADOWEDMORE);
#else
	w = CG_DrawStrlen( s );
	CG_DrawStringExt( 320 - w * cw/2, 90, s, colorWhite, 
			qfalse, qtrue, cw, (int)(cw * 1.5), 0 );
#endif
}

//==================================================================================
#ifdef MISSIONPACK
/* 
=================
CG_DrawTimedMenus
=================
*/
void CG_DrawTimedMenus( void ) {
	if (cg.voiceTime) {
		int t = cg.time - cg.voiceTime;
		if ( t > 2500 ) {
			Menus_CloseByName("voiceMenu");
			trap_Cvar_Set("cl_conXOffset", "0");
			cg.voiceTime = 0;
		}
	}
}
#endif

void CG_DrawEngineSupport(void) {
	if (CG_BrokenEngine()) {
		const char *s = "WARNING: Using an unsupported/broken engine.";
		float char_h = 14;
		float char_w = CG_HeightToWidth(7);
		float color[4] = { 1.0, 1.0, 0.0, 1.0 };
		int y = SCREEN_HEIGHT/2 - char_h * 5;

		CG_DrawStringExt( SCREEN_WIDTH * 0.5 - (CG_DrawStrlen(s) * char_w)/2.0,
			       	y,
			       	s,
			       	color,
			       	qtrue,
			       	qtrue,
			       	char_w,
				char_h,
				0);
		s = "Some features may not work properly.";
		y += char_h*1.5;
		CG_DrawStringExt( SCREEN_WIDTH * 0.5 - (CG_DrawStrlen(s) * char_w)/2.0,
			       	y,
			       	s,
			       	color,
			       	qtrue,
			       	qtrue,
			       	char_w,
				char_h,
				0);
		return;
	}
	if (!cgs.ovaAudioUnavailable && !CG_SupportsOggVorbis()) {
		static int drawEngineMessageTime = 0;
		const char *s = "WARNING: Engine lacks Ogg Vorbis support, some sounds might not play!";
		float char_h = 12;
		float char_w = CG_HeightToWidth(6);
		float color[4] = { 1.0, 1.0, 0.0, 1.0 };

		if (drawEngineMessageTime == 0) {
			drawEngineMessageTime = cg.time;
		} else if (drawEngineMessageTime + 60 * 1000 < cg.time) {
			return;
		}
		CG_DrawStringExt( SCREEN_WIDTH * 0.5 - (CG_DrawStrlen(s) * char_w)/2.0,
			       	1,
			       	s,
			       	color,
			       	qtrue,
			       	qfalse,
			       	char_w,
				char_h,
				0);
	}
}

#define HELPMOTDOVERLAY_LINES CONSOLE_MAXHEIGHT
static void CG_DrawHelpMotdOverlay(void) {
	float sizeY = CG_ConsoleAdjustSizeY(10);
	float sizeX = CG_ConsoleAdjustSizeX(5);
	int lines = CG_GetChatHeight(HELPMOTDOVERLAY_LINES);
	float xoffset;
	float yoffset;
	// maximum height
	float height = HELPMOTDOVERLAY_LINES * sizeY;
	int numLines = CG_ConsoleCountCurrentLines(&cgs.helpMotdConsole, lines, cg.time);

	// scale down in case it doesn't fit vertically
	if (height > SCREEN_HEIGHT - 10) {
		float f = (SCREEN_HEIGHT - 10) / height;
		sizeY *= f;
		sizeX *= f;
	}

	// this is now the actual height (based on the # of lines actually in the buffer)
	height = numLines * sizeY;
	yoffset = (SCREEN_HEIGHT - height)/2.0;
	xoffset = SCREEN_WIDTH - (3 + CONSOLE_WIDTH) * sizeX;

	CG_DrawGenericConsole(&cgs.helpMotdConsole, lines, cg_helpMotdSeconds.integer * 1000, 
			xoffset,
			yoffset, 
			sizeX,
			sizeY,
			qtrue
			);

}

static void CG_ShowHelpMotdOverlay(void) {
    /* Follow snapshots describe the target, not the local spectator. */
    if(cgs.clientinfo[cg.clientNum].team==TEAM_SPECTATOR)return;
	if (cgs.helpMotdState & HELPMOTDSTATE_HIDDEN
			|| !(cgs.helpMotdState & HELPMOTDSTATE_RECEIVED)) {
		return;
	}
	if (cg.scoreBoardShowing || cg.accBoardShowing) {
		if (cgs.helpMotdState & HELPMOTDSTATE_SHOWN) {
			cgs.helpMotdState |= HELPMOTDSTATE_HIDDEN;
		}
		return;
	}
	if (!(cgs.helpMotdState & HELPMOTDSTATE_SHOWN)) {
		CG_ConsoleShowAgain(&cgs.helpMotdConsole);
		cgs.helpMotdState |= HELPMOTDSTATE_SHOWN;
	} else {
		// hide overlay as soon the player presses certain buttons
		usercmd_t latestCmd;
		int cmdNum = trap_GetCurrentCmdNumber();
		trap_GetUserCmd( cmdNum, &latestCmd );
		if (latestCmd.buttons & (BUTTON_ATTACK | BUTTON_USE_HOLDABLE)) {
			cgs.helpMotdState |= HELPMOTDSTATE_HIDDEN;
		}
	}
	CG_DrawHelpMotdOverlay();
}


/* OVA115: visible lines grow upward above the fixed engine chat input. */
static float OVA_DrawBottomConsole(console_t *console, int maxlines, int time,
        float bottom, float sizeX, float sizeY) {
    int lines, capacity;
    float top = cg.scoreBoardShowing ? 396.0f : 240.0f;
    if (sizeY <= 0 || sizeX <= 0 || maxlines <= 0 || bottom <= top)
        return bottom;
    capacity = (int)((bottom - top) / sizeY);
    if(console->ovaHelpLines && cg.time>=console->ovaHelpAt && cg.time-console->ovaHelpAt<time)
        maxlines=MAX(maxlines,console->ovaHelpLines);
    maxlines = MIN(CG_GetChatHeight(maxlines), capacity);
    if (maxlines <= 0) return bottom;
    lines = CG_ConsoleCountCurrentLines(console, maxlines, time);
    if (!lines) return bottom;
    bottom -= lines * sizeY;
    CG_DrawGenericConsole(console, maxlines, time, 8, (int)bottom,
            sizeX, sizeY, qfalse);
    return bottom - 4;
}

static qboolean OVA_ScoreboardChat(void) {
    return cg.showScores && cg.scoreBoardShowing;
}

static void OVA_DrawChatHistory(float minimumY, int maxLines) {
    int row,first,count,limit=MAX(1,MIN(CONSOLE_MAXHEIGHT,cg_chatHistoryLines.integer));
    float sizeY=CG_ConsoleAdjustSizeY(cg_chatSizeY.value)*cg_fontScale.value;
    float sizeX=CG_ConsoleAdjustSizeX(cg_chatSizeX.value)*cg_fontScale.value;
    float bottom=428.0f,top;vec4_t panel={0,0,0,.80f},ink={1,1,1,1};
    console_t *history=&cgs.ovaChatHistory;
    if(sizeY<=0 || sizeX<=0)return;
    if (maxLines > 0) limit = MIN(limit, maxLines);
    /* Preserve the requested line count even on low-resolution displays. */
    if(sizeY*limit>380.0f){sizeX*=380.0f/(sizeY*limit);sizeY=380.0f/limit;}
    if (minimumY > 0) limit = MIN(limit, (int)((bottom - minimumY - 4) / sizeY));
    count=MIN(limit,history->insertIdx);first=history->insertIdx-count;
    if(count<=0)return;top=bottom-count*sizeY;
    CG_FillRect(4,top-4,632,count*sizeY+8,panel);
    for(row=0;row<count;row++)CG_DrawConsoleRow(history,(first+row)%CONSOLE_MAXHEIGHT,
        8,top+row*sizeY,ink,sizeX,sizeY);
}

static void CG_DrawConsoles(void) {
    float bottom = 428.0f;
    float scale = cg_fontScale.value;
    if (cgs.ovaShowChatHistory) {
        const qboolean ranked = !cg.scoreBoardShowing && CG_OVAMatchPresentationActive() &&
            cg.time - (cgs.ovaRankSequenceStart ? cgs.ovaRankSequenceStart :
                cgs.ovaTop.epoch + OVA_MATCH_INTRO_MS) >= OVA_MATCH_MVP_MS;
        OVA_DrawChatHistory(ranked ? OVA_RANK_CHAT_TOP : 0, 0);
        return;
    }
    if (OVA_ScoreboardChat()) {
        OVA_DrawChatHistory(371, 4);
        return;
    }
    /* Public/team chat remains chat during warmup, countdown and intermission.
     * CG_Printf diagnostics still go to the engine console; never mix that
     * history into this lower-left HUD area, including legacy commonConsole. */
    bottom = OVA_DrawBottomConsole(&cgs.teamChat, cg_teamChatLines.integer,
            cg_teamChatTime.integer, bottom,
            CG_ConsoleAdjustSizeX(cg_teamChatSizeX.value) * scale,
            CG_ConsoleAdjustSizeY(cg_teamChatSizeY.value) * scale);
    OVA_DrawBottomConsole(&cgs.chat, cg_chatLines.integer,
            cg_chatTime.integer, bottom,
            CG_ConsoleAdjustSizeX(cg_chatSizeX.value) * scale,
            CG_ConsoleAdjustSizeY(cg_chatSizeY.value) * scale);
}


/*
=================
CG_Draw2D
=================
*/
#include "ova_beta090_mvp_weapon_row.inc"
#include "ova_runtime119_round_mvp_ui.inc"
#include "ova_rx097_cgame_utf8.h"
#include "ova_beta091_killfeed.inc"
static void CG_DrawMapGenerationNotice(void) {
	const vec4_t background = {.035f, .035f, .045f, .96f};
	const vec4_t accent = {.64f, .08f, .15f, 1.f};
	const char *text = cg.mapGenerationNotice;
	float cell, content, left;
	int pulse;

	if (cg.demoPlayback || !*text || (!cg.mapGenerationWorking && cg.time >= cg.mapGenerationNoticeUntil))
		return;

	cell = MIN(CG_HeightToWidth(7), (SCREEN_WIDTH - 48) / (float)strlen(text));
	content = cell * strlen(text);
	left = (SCREEN_WIDTH - content - 32) * .5f;
	CG_FillRect(left, 132, content + 32, 26, background);
	CG_FillRect(left, 132, content + 32, 2, accent);
	CG_DrawStringExtFloat(left + 16, 139, text, colorWhite, qtrue, qfalse, cell, 12, 0);

	if (cg.mapGenerationWorking) {
		pulse = (cg.time / 55) % 64;
		CG_FillRect(left + pulse * (content + 8) / 63, 156, 24, 2, accent);
	}
}

void CG_DrawLiveReplayOverlay( void ) {
	if ( !cg.snap || !cg_draw2D.integer ) return;
	cg.scoreBoardShowing = cg.showScores && CG_DrawScoreboard();
	cg.accBoardShowing = qfalse;
	OVA_HUD_DRAW(OVA_HUD_ACCURACY, cg.accBoardShowing = CG_DrawAccboard());
	OVA_HUD_DRAW(OVA_HUD_CHAT, CG_DrawConsoles());
}

static void CG_Draw2D(stereoFrame_t stereoFrame)
{
#ifdef MISSIONPACK
	if (cgs.orderPending && cg.time > cgs.orderTime) {
		CG_CheckOrderPending();
	}
#endif
	// if we are taking a levelshot for the menu, don't draw anything
	if ( cg.levelShot ) {
		return;
	}

	if ( cg_draw2D.integer == 0 && !OVA_EndShotPending() ) {
		return;
	}

	if ( cg.replayFreecam && cg.snap->ps.pm_type != PM_INTERMISSION ) {
		cg.scoreBoardShowing = cg.showScores && CG_DrawScoreboard();
		OVA_HUD_DRAW(OVA_HUD_KILLFEED, OVA_DrawKillFeed());
		if (OVA_ScoreboardChat() || cgs.ovaShowChatHistory) OVA_HUD_DRAW(OVA_HUD_CHAT, CG_DrawConsoles());
		return;
	}

    /* MVP first, requested scoreboard above it, communication last. */
    if(CG_OVAPresentationActive()) {
        cg.scoreBoardShowing=qfalse;
        if(cg.snap->ps.pm_type==PM_INTERMISSION) {
            if(cg.showScores) {
                vec4_t background={0,0,0,.72f};
                CG_FillRect(0,0,SCREEN_WIDTH,SCREEN_HEIGHT,background);
                cg.scoreBoardShowing=CG_DrawScoreboard();
            } else OVA_DrawRankEnd();
        } else cg.scoreBoardShowing=CG_DrawScoreboard();
        OVA_HUD_DRAW(OVA_HUD_NOTICE, OVA_DrawRoundDrawNotice());
        OVA_HUD_DRAW(OVA_HUD_VOTE, CG_DrawVote());
        OVA_HUD_DRAW(OVA_HUD_VOTE, CG_DrawTeamVote());
        cg.accBoardShowing=qfalse; OVA_HUD_DRAW(OVA_HUD_ACCURACY, cg.accBoardShowing=CG_DrawAccboard());
        OVA_HUD_DRAW(OVA_HUD_CHAT, CG_DrawConsoles());
        return;
    }
    OVA_HUD_DRAW(OVA_HUD_RACE, OVA_DrawRaceHud());
    OVA_HUD_DRAW(OVA_HUD_SPEED, OVA_DrawSpeedometer());
    if(!OVA_EndShotPending()){
        CG_DrawEngineSupport();
        /* Chat draws after the score/rank panels below. */
    }

	if ( cg.snap->ps.pm_type == PM_INTERMISSION ) {
        if(!OVA_DrawRankEnd())CG_DrawIntermission();
		CG_DrawMapGenerationNotice();
        if (!OVA_EndShotPending()) { OVA_HUD_DRAW(OVA_HUD_VOTE, CG_DrawVote()); OVA_HUD_DRAW(OVA_HUD_VOTE, CG_DrawTeamVote()); }
        if(!OVA_EndShotPending() && (cg_newConsole.integer || cgs.ovaShowChatHistory || OVA_ScoreboardChat()))OVA_HUD_DRAW(OVA_HUD_CHAT, CG_DrawConsoles());
		return;
	}


/*
	if (cg.cameraMode) {
		return;
	}
*/
	if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR /*|| cg.snap->ps.pm_type == PM_SPECTATOR*/ ) {
		CG_DrawSpectator();

		if(stereoFrame == STEREO_CENTER)
			CG_DrawCrosshair();

		OVA_HUD_DRAW(OVA_HUD_WEAPON_PROMPT, CG_DrawReloadIndicator());
		OVA_HUD_DRAW(OVA_HUD_WEAPON_PROMPT, CG_DrawEmptyIndicator());
		OVA_HUD_DRAW(OVA_HUD_TARGET_NAME, CG_DrawCrosshairNames());
	} else {
		// don't draw any status if dead or the scoreboard is being explicitly shown
		if ( !cg.showScores && cg.snap->ps.stats[STAT_HEALTH] > 0 ) {
			CG_DrawZoomScope();
			if ((cg_ratStatusbar.integer >= 4 && cg_ratStatusbar.integer <= 5) && cgs.gametype != GT_HARVESTER && cgs.gametype != GT_TREASURE_HUNTER) {
	/* OPENVAMPARENA_RUNTIME89_MINIMAL_HUD */
			}
	/* OPENVAMPARENA_RUNTIME89_MINIMAL_HUD */
	/* OPENVAMPARENA_RUNTIME89_MINIMAL_HUD */

#ifdef MISSIONPACK
			if ( cg_drawStatus.integer ) {
				Menu_PaintAll();
				CG_DrawTimedMenus();
			}
#else
			if (cg_ratStatusbar.integer && cgs.gametype != GT_HARVESTER && cgs.gametype != GT_TREASURE_HUNTER) {
				switch (cg_ratStatusbar.integer) {
					case 4:
					case 5:
	/* OPENVAMPARENA_RUNTIME89_MINIMAL_HUD */
						break;
					case 1:
					case 2:
	/* OPENVAMPARENA_RUNTIME89_MINIMAL_HUD */
						break;
					case 3:
	/* OPENVAMPARENA_RUNTIME89_MINIMAL_HUD */
						break;
					default:
	/* OPENVAMPARENA_RUNTIME89_MINIMAL_HUD */
						break;
				}
			} else {
	/* OPENVAMPARENA_RUNTIME89_MINIMAL_HUD */
			}
#endif
	/* OPENVAMPARENA_RUNTIME89_MINIMAL_HUD */

	/* OPENVAMPARENA_RUNTIME89_MINIMAL_HUD */

			CG_DrawProxWarning();
			CG_DrawHudDamageIndicator();
			if(stereoFrame == STEREO_CENTER)
				CG_DrawCrosshair();
			OVA_HUD_DRAW(OVA_HUD_WEAPON_PROMPT, CG_DrawReloadIndicator());
			OVA_HUD_DRAW(OVA_HUD_WEAPON_PROMPT, CG_DrawEmptyIndicator());
			OVA_HUD_DRAW(OVA_HUD_TARGET_NAME, CG_DrawCrosshairNames());
	/* OPENVAMPARENA_RUNTIME89_MINIMAL_HUD */

                        #ifndef MISSIONPACK
	/* OPENVAMPARENA_RUNTIME89_MINIMAL_HUD */
	/* OPENVAMPARENA_RUNTIME89_MINIMAL_HUD */
			#endif

			if (cg_drawRewards.integer) {
				if (cg_drawRewards.integer == 2) {
					OVA_HUD_DRAW(OVA_HUD_REWARD, CG_DrawReward2());
				} else {
					OVA_HUD_DRAW(OVA_HUD_REWARD, CG_DrawReward());
				}
			}
		}
    
	}

#ifndef MISSIONPACK
	OVA_DrawTeamPOI();
	OVA_HUD_DRAW(OVA_HUD_CHAT, CG_DrawTeamChat());
#endif


	OVA_HUD_DRAW(OVA_HUD_VOTE, CG_DrawVote());
	OVA_HUD_DRAW(OVA_HUD_VOTE, CG_DrawTeamVote());

	OVA_DrawAliveCounter();
    OVA_HUD_DRAW(OVA_HUD_TIMER, OVA_DrawRoundTimer());
    OVA_HUD_DRAW(OVA_HUD_SCORES, OVA_DrawTeamScores());
	if ( !cg.replayCapture ) {
		OVA_HUD_DRAW(OVA_HUD_NETGRAPH, CG_DrawLagometer());
		if (cg_latencyStats.integer) CG_DrawLatencyStack();
		if (cg_drawFPS.integer == 1 || cg_drawFPS.integer == 2) {
			OVA_HUD_DRAW(OVA_HUD_FPS, CG_DrawFPS(0));
		} else if (cg_drawFPS.integer == 3) {
			OVA_HUD_DRAW(OVA_HUD_FPS, CG_DrawBottomFPS());
		}
	}

#ifdef MISSIONPACK
	if (!cg_paused.integer) {
		/* OPENVAMPARENA_RUNTIME85_HUD_EXCLUSIVE: upper-right legacy info suppressed */
	}
#else
	/* OPENVAMPARENA_RUNTIME85_HUD_EXCLUSIVE: upper-right legacy info suppressed */
#endif

#ifndef MISSIONPACK
	/* OPENVAMPARENA_RUNTIME51_HUD_EXCLUSIVE: legacy HUD call suppressed */
	/* OPENVAMPARENA_RUNTIME51_HUD_EXCLUSIVE: legacy HUD call suppressed */
#endif

	OVA_HUD_DRAW(OVA_HUD_FOLLOW, CG_DrawFollow());
	if (cg_showWarmup.integer && !BG_IsElimTeamGT(cgs.gametype)) OVA_HUD_DRAW(OVA_HUD_NOTICE, CG_DrawWarmup());
    if(CG_IsTeamGametype() && cg_drawTeamOverlay.integer && !cg.showScores)
        CG_DrawTeamOverlay(cg_drawTeamOverlay.integer==1?58:395,cg_drawTeamOverlay.integer!=3,cg_drawTeamOverlay.integer==1);
    if(cg_liveBar.integer && !cg.showScores && !cg.replayCapture)CG_DrawWeaponSelect();

	if (cg_radar.integer == 1) {
		OVA_HUD_DRAW(OVA_HUD_RADAR, CG_DrawRadar(0));
	}

	// don't draw center string if scoreboard is up
	cg.scoreBoardShowing = CG_DrawScoreboard();
	if ( !cg.scoreBoardShowing) {
		/* OPENVAMPARENA_RUNTIME51_HUD_EXCLUSIVE: legacy HUD call suppressed */
		CG_DrawTreasureHunterStatus();
		/* OPENVAMPARENA_RUNTIME51_HUD_EXCLUSIVE: legacy HUD call suppressed */
                /* OPENVAMPARENA_RUNTIME51_HUD_EXCLUSIVE: legacy HUD call suppressed */
                CG_DrawCenter1FctfString();
		CG_DrawCenterString();


		if ( cgs.clientinfo[cg.clientNum].team != TEAM_SPECTATOR )
			if(cg_showWarmup.integer)OVA_HUD_DRAW(OVA_HUD_NOTICE, CG_DrawReady());

		OVA_HUD_DRAW(OVA_HUD_NOTICE, CG_DrawQueue());
	}

        cg.accBoardShowing=qfalse; OVA_HUD_DRAW(OVA_HUD_ACCURACY, cg.accBoardShowing=CG_DrawAccboard());

	if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR) {
		CG_ShowHelpMotdOverlay();
	}


	OVA_DrawMainHud();
	CG_DrawMapGenerationNotice();
    OVA_HUD_DRAW(OVA_HUD_KILLFEED, OVA_DrawKillFeed());
    OVA_HUD_DRAW(OVA_HUD_NOTICE, OVA_DrawRoundDrawNotice());
    if(!OVA_EndShotPending() && (cg_newConsole.integer || cgs.ovaShowChatHistory || OVA_ScoreboardChat()))OVA_HUD_DRAW(OVA_HUD_CHAT, CG_DrawConsoles());
    if(cg_showPreRound.integer && cgs.gametype==GT_ELIMINATION && cg.warmup>cg.time && !cg.showScores) {
        OVA_HUD_DRAW(OVA_HUD_NOTICE, OVA_DrawTextCenter(320,42,"PREPARE YOUR TEAM",colorWhite,10,15,0));
    }
}


static void CG_DrawTourneyScoreboard( void ) {
#ifdef MISSIONPACK
#else
	CG_DrawOldTourneyScoreboard();
#endif
}

void CG_DrawHudSample(int element, int health) {
    const vec4_t softRed = {1, .15f, .17f, .8f};
    float width;
    int i;

    switch (element) {
    case OVA_HUD_HEALTH: OVA_DrawHealth(health); break;
    case OVA_HUD_ARMOR: OVA_DrawArmor(100); break;
    case OVA_HUD_AMMO: OVA_DrawAlignedStat(OVA_HUD_AMMO,278,443,"17",ovaHudWhite,26,32,3); break;
    case OVA_HUD_PORTRAIT: OVA_RenderPlayerPortrait(299.2f, 432.4f, 41.6f, 41.6f, cg.clientNum, qtrue, 0); break;
    case OVA_HUD_ALIVE: case OVA_HUD_ALIVE_RED: case OVA_HUD_ALIVE_BLUE:
        OVA_DrawAliveCounts(3, 2, element); break;
    case OVA_HUD_TIMER: OVA_DrawRoundSeconds(64); break;
    case OVA_HUD_SCORES: CG_DrawHudRoundScores(OVA_HudX(284), OVA_HudX(356), 5, 4, ovaHudRed, ovaHudBlue); break;
    case OVA_HUD_RACE:
        OVA_DrawTextCenter(320, 12, "BEST 00:22.834", ovaHudWhite, 8, 12, 0);
        OVA_DrawTextCenter(320, 30, "00:24.128", ovaHudWhite, 14, 20, 0);
        break;
    case OVA_HUD_SPEED:
        if (cg_speedometer.integer >= 2) OVA_HudRect(272, 300, 35, 3, ovaHudWhite);
        OVA_DrawTextCenter(320, 309, "742", ovaHudWhite, 8, 12, 0);
        break;
    case OVA_HUD_FPS:
        if (cg_drawFPS.integer == 3) CG_DrawBottomFPS();
        else CG_DrawStringExtFloat(635 - CG_HeightToWidth(60), 2, "250fps",
            ovaHudWhite, qfalse, qtrue, CG_HeightToWidth(10), 16, 0);
        break;
    case OVA_HUD_NETGRAPH:
        CG_DrawPic(592, 432, 48, 48, cgs.media.lagometerShader);
        for (i = 0; i < 40; ++i) {
            const vec4_t bar = {.16f, .90f, .32f, .65f};
            const int h = 5 + (i * 13 + i / 3) % 6;
            CG_FillRect(596 + i, 477 - h, 1, h, bar);
        }
        CG_DrawStringExtFloat(597, 435, "28", ovaHudWhite, qtrue, qfalse, 6, 9, 0);
        break;
    case OVA_HUD_RADAR:
        width = CG_HeightToWidth(RADAR_SIZE);
        CG_DrawPic(320 - width / 2, 12, width, RADAR_SIZE, cgs.media.radarShader);
        CG_FillRect(318, 22, 4, 4, ovaHudRed);
        break;
    case OVA_HUD_KILLFEED:
        CG_DrawStringExtFloat(11, 10, "Vamp", ovaHudWhite, qtrue, qfalse, 5, 11, 0);
        CG_DrawPic(89, 9, 13, 13, cg_weapons[WP_ROCKET_LAUNCHER].weaponIcon);
        CG_DrawStringExtFloat(107, 10, "Runner", ovaHudWhite, qtrue, qfalse, 5, 11, 0);
        break;
    case OVA_HUD_CROSSHAIR: CG_DrawCrosshair(); break;
    case OVA_HUD_CHAT:
        CG_DrawStringExtFloat(8, 389, "Vamp: good game", ovaHudWhite, qtrue, qtrue, 6, 11, 0);
        CG_DrawStringExtFloat(8, 405, "Runner: ready", ovaHudWhite, qtrue, qtrue, 6, 11, 0);
        break;
    case OVA_HUD_FOLLOW:
        OVA_DrawTextCenter(320, 96, "Runner", ovaHudWhite, 8, 16, 0);
        break;
    case OVA_HUD_VOTE:
        OVA_DrawVoteNotice(16,"Change map to Campgrounds",3,1,qfalse,qfalse,NULL,qtrue);
        break;
    case OVA_HUD_NOTICE: OVA_DrawTextCenter(320, 82, "FIGHT", ovaHudWhite, 18, 25, 5); break;
    case OVA_HUD_WEAPON_PROMPT:
        OVA_DrawTextCenter(320, 325, "LOW", softRed, 7, 10, 0);
        width = CG_HeightToWidth(cg_reloadIndicatorWidth.value) * .65f;
        CG_FillRect(320 - width / 2, cg_reloadIndicatorY.value, width, cg_reloadIndicatorHeight.value, softRed);
        break;
    case OVA_HUD_TARGET_NAME:
        OVA_DrawTextCenter(320, cg_crosshairNamesY.integer, "Runner", ovaHudWhite, 6, 9, 0);
        break;
    case OVA_HUD_REWARD:
        CG_DrawPicSquareByHeight(320 - CG_HeightToWidth(12), 54, 24, cgs.media.medalImpressive);
        OVA_DrawTextCenter(320, 78, "1", ovaHudWhite, 6, 10, 0);
        break;
    case OVA_HUD_ACCURACY: CG_DrawAccuracyWindows(qtrue); break;
    }
}

/*
=====================
CG_DrawActive

Perform all drawing needed to completely fill the screen
=====================
*/
void CG_DrawActive( stereoFrame_t stereoView ) {
	// optionally draw the info screen instead
	if ( !cg.snap ) {
		CG_DrawInformation();
		return;
	}

	if ( !cg.replayCapture && CG_HudEditorActive() ) {
		CG_HudEditorDraw();
		return;
	}

	// optionally draw the tournement scoreboard instead
	if ( !cg.replayHideHUD && cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR &&
		( cg.snap->ps.pm_flags & PMF_SCOREBOARD ) && !CG_OVAPresentationActive() ) {
		CG_DrawTourneyScoreboard();
		return;
	}

	// clear around the rendered view if sized down
	CG_TileClear();

	if (!cg.replayHideHUD && stereoView != STEREO_CENTER && !CG_OVAPresentationActive())
		CG_DrawCrosshair3D();

	// draw 3D view
	trap_R_RenderScene( &cg.refdef );
	if ( !cg.hyperspace ) CG_DrawDamagePlums();

	// draw status bar and other floating elements
	if ( cg.replayHideHUD ) return;
	CG_Draw2D(stereoView);
    if(!cg.levelShot && cg_draw2D.integer && !OVA_EndShotPending() && !CG_OVAPresentationActive()){OVA_DrawRoundMvp();}
    OVA_ClientRecordingFrame(stereoView);
}



