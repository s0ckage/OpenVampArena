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
// cg_servercmds.c -- reliably sequenced text commands sent by the server
// these are processed at snapshot transition time, so there will definately
// be a valid snapshot this frame

#include "cg_local.h"
#include "../qcommon/ova_name_style.h"
/* Award statistics remain on the authoritative server; no UI response bridge. */
#include "ova_beta090_funsounds.inc"
#include "../../ui/menudef.h" // bk001205 - for Q3_ui as well

#define MAX_NETNAME 32
#define MAX_CHAT_TEXT (OVA_NAME_RAW_CAPACITY + MAX_RAT_SAY_TEXT + MAX_QPATH + 20)

typedef struct {
	const char *order;
	int taskNum;
} orderTask_t;

#ifdef MISSIONPACK // bk001204

static const orderTask_t validOrders[] = {
	{ VOICECHAT_GETFLAG,						TEAMTASK_OFFENSE },
	{ VOICECHAT_OFFENSE,						TEAMTASK_OFFENSE },
	{ VOICECHAT_DEFEND,							TEAMTASK_DEFENSE },
	{ VOICECHAT_DEFENDFLAG,					TEAMTASK_DEFENSE },
	{ VOICECHAT_PATROL,							TEAMTASK_PATROL },
	{ VOICECHAT_CAMP,								TEAMTASK_CAMP },
	{ VOICECHAT_FOLLOWME,						TEAMTASK_FOLLOW },
	{ VOICECHAT_RETURNFLAG,					TEAMTASK_RETRIEVE },
	{ VOICECHAT_FOLLOWFLAGCARRIER,	TEAMTASK_ESCORT }
};

static const int numValidOrders = sizeof(validOrders) / sizeof(orderTask_t);

static int CG_ValidOrder(const char *p) {
	int i;
	for (i = 0; i < numValidOrders; i++) {
		if (Q_stricmp(p, validOrders[i].order) == 0) {
			return validOrders[i].taskNum;
		}
	}
	return -1;
}
#endif

/*
=================
CG_ParseTimeout

=================
*/
static void CG_ParseTimeout( void ) {
	cgs.timeoutEnd = atoi(CG_Argv(1));
}

/*
=================
CG_ParseOvertime

=================
*/
static void CG_ParseOvertime( void ) {
	cgs.timeoutOvertime = atoi(CG_Argv(1));
}



/*
=================
CG_ParseRatScores

=================
*/
static void CG_ParseRatScores( void ) {
	int		i, powerups;

    cgs.ovaFinalScoresReceived=qtrue;
	cg.numScores = atoi( CG_Argv( 1 ) );
	if ( cg.numScores > MAX_CLIENTS ) {
		cg.numScores = MAX_CLIENTS;
	}

	cg.teamScores[0] = atoi( CG_Argv( 2 ) );
	cg.teamScores[1] = atoi( CG_Argv( 3 ) );

	cgs.roundStartTime = atoi( CG_Argv( 4 ) );

	//Update thing in lower-right corner
	if(BG_IsElimTeamGT(cgs.gametype))
	{
		cgs.scores1 = cg.teamScores[0];
		cgs.scores2 = cg.teamScores[1];
	}

	memset( cg.scores, 0, sizeof( cg.scores ) );

#define NUM_RAT_DATA 21
#define FIRST_RAT_DATA 4

	for ( i = 0 ; i < cg.numScores ; i++ ) {
		//
		cg.scores[i].client = atoi( CG_Argv( i * NUM_RAT_DATA + FIRST_RAT_DATA + 1 ) );
		cg.scores[i].score = atoi( CG_Argv( i * NUM_RAT_DATA + FIRST_RAT_DATA + 2 ) );
		cg.scores[i].ping = atoi( CG_Argv( i * NUM_RAT_DATA + FIRST_RAT_DATA + 3 ) );
		cg.scores[i].time = atoi( CG_Argv( i * NUM_RAT_DATA + FIRST_RAT_DATA + 4 ) );
		cg.scores[i].scoreFlags = atoi( CG_Argv( i * NUM_RAT_DATA + FIRST_RAT_DATA + 5 ) );
		powerups = atoi( CG_Argv( i * NUM_RAT_DATA + FIRST_RAT_DATA + 6 ) );
		cg.scores[i].accuracy = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 7));
		cg.scores[i].impressiveCount = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 8));
		cg.scores[i].excellentCount = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 9));
		cg.scores[i].guantletCount = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 10));
		cg.scores[i].defendCount = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 11));
		cg.scores[i].assistCount = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 12));
		cg.scores[i].perfect = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 13));
		cg.scores[i].captures = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 14));
		cg.scores[i].isDead = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 15));
		cg.scores[i].kills = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 16));
		cg.scores[i].deaths = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 17));
		cg.scores[i].dmgGiven = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 18));
		cg.scores[i].dmgTaken = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 19));
		cg.scores[i].spectatorGroup = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 20));
		cg.scores[i].flagrecovery = atoi(CG_Argv(i * NUM_RAT_DATA + FIRST_RAT_DATA + 21));
		//cgs.roundStartTime = 

		if ( cg.scores[i].client < 0 || cg.scores[i].client >= MAX_CLIENTS ) {
			cg.scores[i].client = 0;
		}
		cgs.clientinfo[ cg.scores[i].client ].score = cg.scores[i].score;
		cgs.clientinfo[ cg.scores[i].client ].powerups = powerups;
		cgs.clientinfo[ cg.scores[i].client ].isDead = cg.scores[i].isDead;

		cg.scores[i].team = cgs.clientinfo[cg.scores[i].client].team;
	}
}


static void CG_PurgeScoreBuf(void) {
	cg.received_ratscores = 0;
	cg.numScores_buf = 0;
	memset( cg.scores_buf, 0, sizeof( cg.scores_buf ) );
}

static void CG_CheckScoreUpdate(void) {
	if (cg.ratscores_expected != cg.received_ratscores) {
		return;
	}

	// TODO: switching pointers would be more efficient
	memcpy( cg.scores, cg.scores_buf, sizeof(cg.scores));
	cg.numScores = cg.numScores_buf;
    cgs.ovaFinalScoresReceived=qtrue;
	cg.medals_available = (cg.received_ratscores >= 4);
	cg.stats_available = (cg.received_ratscores == 5);

	CG_PurgeScoreBuf();
}

/*
=================
CG_ParseRatScores1

=================
*/
static void CG_ParseRatScores1( void ) {
	int		i, powerups;
	int numScores;

	// defines whether we have to wait for medals as well (ratscores3)
	cg.ratscores_expected = atoi( CG_Argv( 1 ) );
	if (cg.ratscores_expected != 2 && cg.ratscores_expected != 4 && cg.ratscores_expected != 5) {
		cg.ratscores_expected = 2;
	}

	numScores = atoi( CG_Argv( 2 ) );
	if ( numScores > MAX_CLIENTS ) {
		numScores = MAX_CLIENTS;
	}

	cg.teamScores[0] = atoi( CG_Argv( 3 ) );
	cg.teamScores[1] = atoi( CG_Argv( 4 ) );

	cgs.roundStartTime = atoi( CG_Argv( 5 ) );

	cg.teamsLocked = (qboolean)atoi( CG_Argv( 6 ) );
	cg.teamQueueSystem = (qboolean)atoi( CG_Argv( 7 ) );

	//Update thing in lower-right corner
	if(BG_IsElimTeamGT(cgs.gametype))
	{
		cgs.scores1 = cg.teamScores[0];
		cgs.scores2 = cg.teamScores[1];
	}

	CG_PurgeScoreBuf();
	cg.received_ratscores = 1;

	cg.numScores_buf = numScores;
	//memset( cg.scores, 0, sizeof( cg.scores ) );

#define NUM_RAT1_DATA 17
#define FIRST_RAT1_DATA 7

	for ( i = 0 ; i < numScores ; i++ ) {
		//
		cg.scores_buf[i].client = atoi( CG_Argv( i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 1 ) );
		cg.scores_buf[i].score = atoi( CG_Argv( i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 2 ) );
		cg.scores_buf[i].ping = atoi( CG_Argv( i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 3 ) );
		cg.scores_buf[i].time = atoi( CG_Argv( i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 4 ) );
		cg.scores_buf[i].scoreFlags = atoi( CG_Argv( i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 5 ) );
		powerups = atoi( CG_Argv( i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 6 ) );
		cg.scores_buf[i].accuracy = atoi(CG_Argv(i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 7));
		cg.scores_buf[i].impressiveCount = atoi(CG_Argv(i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 8));
		cg.scores_buf[i].excellentCount = atoi(CG_Argv(i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 9));
		cg.scores_buf[i].guantletCount = atoi(CG_Argv(i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 10));
		cg.scores_buf[i].defendCount = atoi(CG_Argv(i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 11));
		cg.scores_buf[i].assistCount = atoi(CG_Argv(i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 12));
		cg.scores_buf[i].perfect = atoi(CG_Argv(i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 13));
		cg.scores_buf[i].captures = atoi(CG_Argv(i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 14));
		cg.scores_buf[i].isDead = atoi(CG_Argv(i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 15));
		cg.scores_buf[i].kills = atoi(CG_Argv(i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 16));
		cg.scores_buf[i].deaths = atoi(CG_Argv(i * NUM_RAT1_DATA + FIRST_RAT1_DATA + 17));

		if ( cg.scores_buf[i].client < 0 || cg.scores_buf[i].client >= MAX_CLIENTS ) {
			cg.scores_buf[i].client = 0;
		}
		cgs.clientinfo[ cg.scores_buf[i].client ].score = cg.scores_buf[i].score;
		cgs.clientinfo[ cg.scores_buf[i].client ].powerups = powerups;
		cgs.clientinfo[ cg.scores_buf[i].client ].isDead = cg.scores_buf[i].isDead;

		cg.scores_buf[i].team = cgs.clientinfo[cg.scores_buf[i].client].team;
	}

	CG_CheckScoreUpdate();
}

/*
=================
CG_ParseRatScores2

=================
*/
static void CG_ParseRatScores2( void ) {
	int		i;
	int numScores;

	if (cg.ratscores_expected < 2 || cg.received_ratscores >= 2) {
		return;
	}
	cg.received_ratscores++;

	numScores = atoi( CG_Argv( 1 ) );
	if ( numScores > MAX_CLIENTS ) {
		numScores = MAX_CLIENTS;
	}


	if (cg.numScores_buf != numScores) {
		CG_PurgeScoreBuf();
		return;
	}

#ifdef WITH_MULTITOURNAMENT
#define NUM_RAT2_DATA 9
#else
#define NUM_RAT2_DATA 8
#endif
#define FIRST_RAT2_DATA 1

	for ( i = 0 ; i < numScores ; i++ ) {
		cg.scores_buf[i].dmgGiven = atoi(CG_Argv(i * NUM_RAT2_DATA + FIRST_RAT2_DATA + 1));
		cg.scores_buf[i].dmgTaken = atoi(CG_Argv(i * NUM_RAT2_DATA + FIRST_RAT2_DATA + 2));
		cg.scores_buf[i].spectatorGroup = atoi(CG_Argv(i * NUM_RAT2_DATA + FIRST_RAT2_DATA + 3));
		cg.scores_buf[i].flagrecovery = atoi(CG_Argv(i * NUM_RAT2_DATA + FIRST_RAT2_DATA + 4));
		cg.scores_buf[i].topweapon1 = atoi(CG_Argv(i * NUM_RAT2_DATA + FIRST_RAT2_DATA + 5));
		cg.scores_buf[i].topweapon2 = atoi(CG_Argv(i * NUM_RAT2_DATA + FIRST_RAT2_DATA + 6));
		cg.scores_buf[i].topweapon3 = atoi(CG_Argv(i * NUM_RAT2_DATA + FIRST_RAT2_DATA + 7));
		cg.scores_buf[i].ratclient = atoi(CG_Argv(i * NUM_RAT2_DATA + FIRST_RAT2_DATA + 8));
#ifdef WITH_MULTITOURNAMENT
		cg.scores_buf[i].gameId = atoi(CG_Argv(i * NUM_RAT2_DATA + FIRST_RAT2_DATA + 9));
#endif

		if (cg.scores_buf[i].topweapon1 >= WP_NUM_WEAPONS || cg.scores_buf[i].topweapon1 < WP_NONE) {
			cg.scores_buf[i].topweapon1 = WP_NONE;
		}
		if (cg.scores_buf[i].topweapon2 >= WP_NUM_WEAPONS || cg.scores_buf[i].topweapon2 < WP_NONE) {
			cg.scores_buf[i].topweapon2 = WP_NONE;
		}
		if (cg.scores_buf[i].topweapon3 >= WP_NUM_WEAPONS || cg.scores_buf[i].topweapon3 < WP_NONE) {
			cg.scores_buf[i].topweapon3 = WP_NONE;
		}


	}

	CG_CheckScoreUpdate();
}

/*
=================
CG_ParseRatScores3

=================
*/
static void CG_ParseRatScores3( void ) {
	int		i;
	int numScores;

	if (cg.ratscores_expected < 3 || cg.received_ratscores >= 3) {
		return;
	}
	cg.received_ratscores++;

	numScores = atoi( CG_Argv( 1 ) );
	if ( numScores > MAX_CLIENTS ) {
		numScores = MAX_CLIENTS;
	}

	if (cg.numScores_buf != numScores) {
		CG_PurgeScoreBuf();
		return;
	}
	//memset( cg.scores, 0, sizeof( cg.scores ) );

#define NUM_RAT3_DATA 16
#define FIRST_RAT3_DATA 1

	for ( i = 0 ; i < numScores ; i++ ) {
		cg.scores_buf[i].eaward_counts[EAWARD_FRAGS] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 1));
		cg.scores_buf[i].eaward_counts[EAWARD_ACCURACY]= atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 2));
		cg.scores_buf[i].eaward_counts[EAWARD_TELEFRAG] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 3));
		cg.scores_buf[i].eaward_counts[EAWARD_TELEMISSILE_FRAG] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 4));
		cg.scores_buf[i].eaward_counts[EAWARD_ROCKETSNIPER] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 5));
		cg.scores_buf[i].eaward_counts[EAWARD_FULLSG] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 6));
		cg.scores_buf[i].eaward_counts[EAWARD_IMMORTALITY] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 7));
		cg.scores_buf[i].eaward_counts[EAWARD_AIRROCKET] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 8));
		cg.scores_buf[i].eaward_counts[EAWARD_AIRGRENADE] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 9));
		cg.scores_buf[i].eaward_counts[EAWARD_ROCKETRAIL] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 10));
		cg.scores_buf[i].eaward_counts[EAWARD_LGRAIL] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 11));
		cg.scores_buf[i].eaward_counts[EAWARD_RAILTWO] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 12));
		cg.scores_buf[i].eaward_counts[EAWARD_DEADHAND] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 13));
		cg.scores_buf[i].eaward_counts[EAWARD_SHOWSTOPPER] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 14));
		cg.scores_buf[i].eaward_counts[EAWARD_AMBUSH] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 15));
		cg.scores_buf[i].eaward_counts[EAWARD_KAMIKAZE] = atoi(CG_Argv(i * NUM_RAT3_DATA + FIRST_RAT3_DATA + 16));
	}

	CG_CheckScoreUpdate();
}

static void CG_ParseRatScores4( void ) {
	int		i;
	int numScores;

	if (cg.ratscores_expected < 4 || cg.received_ratscores >= 4) {
		return;
	}
	cg.received_ratscores++;

	numScores = atoi( CG_Argv( 1 ) );
	if ( numScores > MAX_CLIENTS ) {
		numScores = MAX_CLIENTS;
	}

	if (cg.numScores_buf != numScores) {
		CG_PurgeScoreBuf();
		return;
	}
	//memset( cg.scores, 0, sizeof( cg.scores ) );

#define NUM_RAT4_DATA 14
#define FIRST_RAT4_DATA 1

	for ( i = 0 ; i < numScores ; i++ ) {
		cg.scores_buf[i].eaward_counts[EAWARD_STRONGMAN] = atoi(CG_Argv(i * NUM_RAT4_DATA + FIRST_RAT4_DATA + 1));
		cg.scores_buf[i].eaward_counts[EAWARD_HERO]= atoi(CG_Argv(i * NUM_RAT4_DATA + FIRST_RAT4_DATA + 2));
		cg.scores_buf[i].eaward_counts[EAWARD_BUTCHER]= atoi(CG_Argv(i * NUM_RAT4_DATA + FIRST_RAT4_DATA + 3));
		cg.scores_buf[i].eaward_counts[EAWARD_KILLINGSPREE]= atoi(CG_Argv(i * NUM_RAT4_DATA + FIRST_RAT4_DATA + 4));
		cg.scores_buf[i].eaward_counts[EAWARD_RAMPAGE]= atoi(CG_Argv(i * NUM_RAT4_DATA + FIRST_RAT4_DATA + 5));
		cg.scores_buf[i].eaward_counts[EAWARD_MASSACRE]= atoi(CG_Argv(i * NUM_RAT4_DATA + FIRST_RAT4_DATA + 6));
		cg.scores_buf[i].eaward_counts[EAWARD_UNSTOPPABLE]= atoi(CG_Argv(i * NUM_RAT4_DATA + FIRST_RAT4_DATA + 7));
		cg.scores_buf[i].eaward_counts[EAWARD_GRIMREAPER]= atoi(CG_Argv(i * NUM_RAT4_DATA + FIRST_RAT4_DATA + 8));

		cg.scores_buf[i].eaward_counts[EAWARD_REVENGE]= atoi(CG_Argv(i * NUM_RAT4_DATA + FIRST_RAT4_DATA + 9));
		cg.scores_buf[i].eaward_counts[EAWARD_BERSERKER]= atoi(CG_Argv(i * NUM_RAT4_DATA + FIRST_RAT4_DATA + 10));
		cg.scores_buf[i].eaward_counts[EAWARD_VAPORIZED]= atoi(CG_Argv(i * NUM_RAT4_DATA + FIRST_RAT4_DATA + 11));
		cg.scores_buf[i].eaward_counts[EAWARD_TWITCHRAIL]= atoi(CG_Argv(i * NUM_RAT4_DATA + FIRST_RAT4_DATA + 12));
		cg.scores_buf[i].eaward_counts[EAWARD_RAT]= atoi(CG_Argv(i * NUM_RAT4_DATA + FIRST_RAT4_DATA + 13));
		cg.scores_buf[i].eaward_counts[EAWARD_THAWBUDDY]= atoi(CG_Argv(i * NUM_RAT4_DATA + FIRST_RAT4_DATA + 14));
	}

	CG_CheckScoreUpdate();
}

static void CG_ParseRatScores5( void ) {
	int		i;
	int numScores;

	if (cg.ratscores_expected < 5 || cg.received_ratscores >= 5) {
		return;
	}
	cg.received_ratscores++;

	numScores = atoi( CG_Argv( 1 ) );
	if ( numScores > MAX_CLIENTS ) {
		numScores = MAX_CLIENTS;
	}

	if (cg.numScores_buf != numScores) {
		CG_PurgeScoreBuf();
		return;
	}
#define NUM_RAT5_DATA 3
#define FIRST_RAT5_DATA 1

	for ( i = 0 ; i < numScores ; i++ ) {
		cg.scores_buf[i].yellow_armors = atoi(CG_Argv(i * NUM_RAT5_DATA + FIRST_RAT5_DATA + 1));
		cg.scores_buf[i].red_armors = atoi(CG_Argv(i * NUM_RAT5_DATA + FIRST_RAT5_DATA + 2));
		cg.scores_buf[i].mega_healths = atoi(CG_Argv(i * NUM_RAT5_DATA + FIRST_RAT5_DATA + 3));
	}

	CG_CheckScoreUpdate();
}


/*
=================
CG_ParseScores

=================
*/
static void CG_ParseScores( void ) {
	int		i, powerups;

    cgs.ovaFinalScoresReceived=qtrue;
	cg.numScores = atoi( CG_Argv( 1 ) );
	if ( cg.numScores > MAX_CLIENTS ) {
		cg.numScores = MAX_CLIENTS;
	}

	cg.teamScores[0] = atoi( CG_Argv( 2 ) );
	cg.teamScores[1] = atoi( CG_Argv( 3 ) );

	cgs.roundStartTime = atoi( CG_Argv( 4 ) );

	//Update thing in lower-right corner
	if(BG_IsElimTeamGT(cgs.gametype))
	{
		cgs.scores1 = cg.teamScores[0];
		cgs.scores2 = cg.teamScores[1];
	}

	memset( cg.scores, 0, sizeof( cg.scores ) );

#define NUM_DATA 15
#define FIRST_DATA 4

	for ( i = 0 ; i < cg.numScores ; i++ ) {
		//
		cg.scores[i].client = atoi( CG_Argv( i * NUM_DATA + FIRST_DATA + 1 ) );
		cg.scores[i].score = atoi( CG_Argv( i * NUM_DATA + FIRST_DATA + 2 ) );
		cg.scores[i].ping = atoi( CG_Argv( i * NUM_DATA + FIRST_DATA + 3 ) );
		cg.scores[i].time = atoi( CG_Argv( i * NUM_DATA + FIRST_DATA + 4 ) );
		cg.scores[i].scoreFlags = atoi( CG_Argv( i * NUM_DATA + FIRST_DATA + 5 ) );
		powerups = atoi( CG_Argv( i * NUM_DATA + FIRST_DATA + 6 ) );
		cg.scores[i].accuracy = atoi(CG_Argv(i * NUM_DATA + FIRST_DATA + 7));
		cg.scores[i].impressiveCount = atoi(CG_Argv(i * NUM_DATA + FIRST_DATA + 8));
		cg.scores[i].excellentCount = atoi(CG_Argv(i * NUM_DATA + FIRST_DATA + 9));
		cg.scores[i].guantletCount = atoi(CG_Argv(i * NUM_DATA + FIRST_DATA + 10));
		cg.scores[i].defendCount = atoi(CG_Argv(i * NUM_DATA + FIRST_DATA + 11));
		cg.scores[i].assistCount = atoi(CG_Argv(i * NUM_DATA + FIRST_DATA + 12));
		cg.scores[i].perfect = atoi(CG_Argv(i * NUM_DATA + FIRST_DATA + 13));
		cg.scores[i].captures = atoi(CG_Argv(i * NUM_DATA + FIRST_DATA + 14));
		cg.scores[i].isDead = atoi(CG_Argv(i * NUM_DATA + FIRST_DATA + 15));
		//cgs.roundStartTime = 
		
		cg.scores[i].time *= 60;

		if ( cg.scores[i].client < 0 || cg.scores[i].client >= MAX_CLIENTS ) {
			cg.scores[i].client = 0;
		}
		cgs.clientinfo[ cg.scores[i].client ].score = cg.scores[i].score;
		cgs.clientinfo[ cg.scores[i].client ].powerups = powerups;
		cgs.clientinfo[ cg.scores[i].client ].isDead = cg.scores[i].isDead;

		cg.scores[i].team = cgs.clientinfo[cg.scores[i].client].team;
	}
#ifdef MISSIONPACK
	CG_SetScoreSelection(NULL);
#endif

}

static void CG_ParseAccuracy( void ) {
	int		i;
    const int subjectArg = 1 + 2 * (WP_NUM_WEAPONS - WP_MACHINEGUN);
    int subject = trap_Argc() > subjectArg ? atoi(CG_Argv(subjectArg)) : cg.clientNum;
    if (subject < 0 || subject >= MAX_CLIENTS) return;
    cg.accSubject = subject;

	for ( i = WP_MACHINEGUN ; i < WP_NUM_WEAPONS ; i++ ) {
		cg.accuracys[i-WP_MACHINEGUN][0] = atoi( CG_Argv( (i-WP_MACHINEGUN)*2 + 1 ) );
		cg.accuracys[i-WP_MACHINEGUN][1] = atoi( CG_Argv( (i-WP_MACHINEGUN)*2 + 2 ) );
                #if DEBUG
		CG_Printf("W: %i   shots: %i   Hits: %i\n", i,cg.accuracys[i][0], cg.accuracys[i][1]);
                #endif
	}

}
/* The complete packet describes one subject. Ignore truncated updates. */
#include "ova_decimal.h"
static void CG_ParseAccuracyWindows(void) {
    int weapon, column, arg = 2;
    int subject;
    char pending[WP_NUM_WEAPONS-1][3][8];
    memset(pending,0,sizeof(pending));
    if (trap_Argc() != 2 + (WP_NUM_WEAPONS - 1) * 6 ||
        !OVA_WireInteger(CG_Argv(1),&subject) || subject >= MAX_CLIENTS)
        return;
    for (weapon = 0; weapon < WP_NUM_WEAPONS - 1; ++weapon) {
        for (column = 0; column < 3; ++column) {
            char *text = pending[weapon][column];
            int shots,hits;
            if(!OVA_WireInteger(CG_Argv(arg++),&shots) || !OVA_WireInteger(CG_Argv(arg++),&hits) ||
               hits>shots)return;
            if (shots <= 0) Q_strncpyz(text, "\xe2\x80\x94", 8);
            else Com_sprintf(text, 8, "%i %%", (int)(100.0 * MIN(shots, MAX(0, hits)) / shots));
        }
    }
    memcpy(cg.ovaAccuracyText,pending,sizeof(pending));
    cg.ovaAccuracySubject = subject;
    cg.ovaAccuracyValid = qtrue;
}

typedef struct {
	int clientnum;
	int greenarmor;
	int yellowarmor;
	int redarmor;
	int megahealth;
	int dmgGiven;
	int dmgTaken;
	int damage[WP_NUM_WEAPONS];
	int accuracy[WP_NUM_WEAPONS][2];
} duelstats_t;

static duelstats_t CG_ParseDuelStatPlayer(int startarg) {
	duelstats_t st;
	int i, j;

	memset(&st, 0, sizeof(st));

	st.clientnum = atoi( CG_Argv( startarg + 1 ) );
	if (st.clientnum < 0 || st.clientnum >= MAX_CLIENTS) {
		st.clientnum = 0;
		CG_Error("Invalid client num in duelstats");
	}
	st.greenarmor = atoi(CG_Argv(startarg + 2));
	st.yellowarmor = atoi(CG_Argv(startarg + 3));
	st.redarmor = atoi(CG_Argv(startarg + 4));
	st.megahealth = atoi(CG_Argv(startarg + 5));
	st.dmgGiven = atoi(CG_Argv(startarg + 6));
	st.dmgTaken = atoi(CG_Argv(startarg + 7));

	j = startarg + 8;
	for (i = WP_GAUNTLET; i < WP_NUM_WEAPONS; ++i) {
		if (i == WP_GRAPPLING_HOOK) {
			continue;
		}
		st.damage[i] = atoi(CG_Argv(j));
		j++;
	}

	for (i = WP_MACHINEGUN; i < WP_NUM_WEAPONS; ++i) {
		if (i == WP_GRAPPLING_HOOK) {
			continue;
		}
		st.accuracy[i][0] = atoi(CG_Argv(j));
		j++;
		st.accuracy[i][1] = atoi(CG_Argv(j));
		j++;
	}
	return st;
}

static void CG_PrintDuelStatsWeapon( const char *wpname, int weap, duelstats_t *st1, duelstats_t *st2 ) {
	if (!cg_weapons[weap].registered) {
		return;
	}
	CG_Printf(
		"%-5s:"
		" %3i%%"
		" %6i/%-6i"
		" %6i"
		" ||"
		" %6i"
		" %6i/%-6i"
		" %3i%%"
		"\n"
		,
		wpname,
		st1->accuracy[weap][0] > 0 ? round((float)(100*st1->accuracy[weap][1])/(float)(st1->accuracy[weap][0])) : 0,
		st1->accuracy[weap][1], st1->accuracy[weap][0],
		st1->damage[weap],
		st2->damage[weap],
		st2->accuracy[weap][1], st2->accuracy[weap][0],
		st2->accuracy[weap][0] > 0 ? round((float)(100*st2->accuracy[weap][1])/(float)(st2->accuracy[weap][0])) : 0
		);

}

static void CG_PrintDuelStats(duelstats_t st1, duelstats_t st2) {
	CG_Printf(
		"%*s"
		S_COLOR_WHITE " || "
		"%s\n", 
		32-CG_DrawStrlen(cgs.clientinfo[st1.clientnum].ovaPlainName) + strlen(cgs.clientinfo[st1.clientnum].ovaPlainName),
		cgs.clientinfo[st1.clientnum].ovaPlainName,
		cgs.clientinfo[st2.clientnum].ovaPlainName );
	CG_Printf("Weapon  Acc     Hits      Damage || Damage     Hits       Acc\n");
	CG_PrintDuelStatsWeapon("Gaunt", WP_GAUNTLET, &st1, &st2);
	CG_PrintDuelStatsWeapon("MG", WP_MACHINEGUN, &st1, &st2);
	CG_PrintDuelStatsWeapon("SG", WP_SHOTGUN, &st1, &st2);
	CG_PrintDuelStatsWeapon("GL", WP_GRENADE_LAUNCHER, &st1, &st2);
	CG_PrintDuelStatsWeapon("RL", WP_ROCKET_LAUNCHER, &st1, &st2);
	CG_PrintDuelStatsWeapon("LG", WP_LIGHTNING, &st1, &st2);
	CG_PrintDuelStatsWeapon("RG", WP_RAILGUN, &st1, &st2);
	CG_PrintDuelStatsWeapon("PG", WP_PLASMAGUN, &st1, &st2);
	CG_PrintDuelStatsWeapon("BFG", WP_BFG, &st1, &st2);
	CG_PrintDuelStatsWeapon("NG", WP_NAILGUN, &st1, &st2);
	CG_PrintDuelStatsWeapon("PL", WP_PROX_LAUNCHER, &st1, &st2);
	CG_PrintDuelStatsWeapon("CG", WP_CHAINGUN, &st1, &st2);
	CG_Printf(
		"Items:  "
		S_COLOR_GREEN    " %3iGA"
		S_COLOR_YELLOW   " %3iYA"
		S_COLOR_RED      " %3iRA"
		S_COLOR_CYAN     " %3iMH"
		S_COLOR_WHITE " ||"
		S_COLOR_CYAN     " %3iMH"
		S_COLOR_RED      " %3iRA"
		S_COLOR_YELLOW   " %3iYA"
		S_COLOR_GREEN    " %3iGA"
		"\n"
		,
		st1.greenarmor,
		st1.yellowarmor,
		st1.redarmor,
		st1.megahealth,
		st2.megahealth,
		st2.redarmor,
		st2.yellowarmor,
		st2.greenarmor);

	CG_Printf(
		"Damage Given:"
		S_COLOR_GREEN    " %18i"
		S_COLOR_WHITE " ||"
		S_COLOR_GREEN    " %i"
		"\n"
		,
		st1.dmgGiven,
		st2.dmgGiven);
	CG_Printf(
		"Damage Taken:"
		S_COLOR_RED    " %18i"
		S_COLOR_WHITE " ||"
		S_COLOR_RED    " %i"
		"\n"
		,
		st1.dmgTaken,
		st2.dmgTaken);


}

static void CG_ParseDuelStats( void ) {
	duelstats_t st1, st2;

	if (!cg_printDuelStats.integer) {
		return;
	}

	st1 = CG_ParseDuelStatPlayer(0);
	st2 = CG_ParseDuelStatPlayer(41);

	if (st1.clientnum == cg.predictedPlayerState.clientNum) {
		CG_PrintDuelStats(st1, st2);
	} else {
		CG_PrintDuelStats(st2, st1);
	}
}

/*
=================
CG_ParseElimination

=================
*/
static void CG_ParseElimination( void ) {
	if(BG_IsElimTeamGT(cgs.gametype))
	{
		cgs.scores1 = atoi( CG_Argv( 1 ) );
		cgs.scores2 = atoi( CG_Argv( 2 ) );
	}
	cgs.roundStartTime = atoi( CG_Argv( 3 ) );
	cgs.elimStartHealth = atoi( CG_Argv( 4 ) );
	cgs.elimStartArmor = atoi( CG_Argv( 5 ) );
}

static void CG_ParseCustomVotes(void) {
    char customvotes[MAX_CVAR_VALUE_STRING] = "";
    int i;

    for (i = 1; i <= OVA_CUSTOM_VOTE_MENU_ITEMS && i < trap_Argc(); ++i) {
        const char *name = CG_Argv(i);
        if (!BG_ValidCustomVoteName(name)) continue;
        if (strlen(customvotes) + strlen(name) + 1 >= sizeof(customvotes)) break;
        Q_strcat(customvotes, sizeof(customvotes), name);
        Q_strcat(customvotes, sizeof(customvotes), " ");
    }
    trap_Cvar_Set("cg_vote_custom_commands", customvotes);
}

#define NEXTMAPVOTE_NUM_MAPS 6

static void CG_ParseNextMapVotes( void ) {
    char votes[1024] = "";
    int i;

    for(i=1;i<NEXTMAPVOTE_NUM_MAPS+1;i++) {
        Q_strcat(votes,sizeof(votes),va("%i ",atoi(CG_Argv(i))));
    }
    trap_Cvar_Set("ui_nextmapvote_votes", votes);
}

/*
=================
CG_ParseNextMapVote
Rat: Based on CG_ParseMappage, same security considerations apply
Rat: Update: now doesn't pass data as command arguments anymore
=================
*/
static void CG_ParseNextMapVote( void ) {
    char maps[1024] = "";
    const char *temp;
    const char*	c;
    int i;

    cgs.nextmapVoteEndTime = atoi(CG_Argv(1));
    if (cgs.nextmapVoteEndTime < cg.time) {
	    cgs.nextmapVoteEndTime = cg.time;
    }

    for(i=2;i<NEXTMAPVOTE_NUM_MAPS+2;i++) {
        temp = CG_Argv( i );
        for( c = temp; *c; ++c) {
		if (!(isalnum(*c) 
			|| *c == '-' 
			|| *c == '_'
			|| *c == '+'
		    		 )) {
			//The server tried something bad!
			Com_Printf("Error: illegal character %c in nextmapvote received from server\n", *c);
			return;
		}
            }
        if(strlen(temp)<1)
            temp = "---";
        Q_strcat(maps,sizeof(maps),va("%s ",temp));
    }
    trap_Cvar_Set("ui_nextmapvote_votes", "");
    trap_Cvar_Set("ui_nextmapvote_maps", maps);
    trap_SendConsoleCommand("ui_nextmapvote\n");
}

/*
=================
CG_ParseTreasureHunt

=================
*/
static void CG_ParseTreasureHunt( void ) {
	if(cgs.gametype != GT_TREASURE_HUNTER) {
		return;
	}
	cgs.th_phase = atoi( CG_Argv( 1 ) );
	if (cgs.th_phase > TH_SEEK || cgs.th_phase < TH_INIT) {
		cgs.th_phase = TH_INIT;
	}
	cgs.th_roundDuration = atoi( CG_Argv( 2 ) );
	cgs.th_roundStart = atoi( CG_Argv( 3 ) );
	cgs.th_redTokens = atoi( CG_Argv( 4 ) );
	cgs.th_blueTokens = atoi( CG_Argv( 5 ) );
	cgs.th_tokenStyle = atoi( CG_Argv( 6 ) );
}

/*
=================
CG_ParseMappage
Rat: This uses a Cvar to transmit the data isntead
=================
*/
static void CG_ParseMappage( void ) {
    char maplist[MAX_CVAR_VALUE_STRING] = "";
    const char *temp;
    const char*	c;
    int i;
    int nummaps = 30;
    int pagenum = 0;
    const int pageSize = !strcmp(CG_Argv(0),"mappagel") ? 30 : 10;
    int cvarNum;
    int cvarMaps;

    temp = CG_Argv( 1 );
    for( c = temp; *c; ++c) {
	    if (!(isalnum(*c) 
			|| *c == '-' 
			|| *c == '_'
			|| *c == '+'
				)) {
		    //The server tried something bad!
		    Com_Printf("Error: illegal character %c in mappage received from server\n", *c);
		    return;
	    }
    }
    pagenum = atoi(temp);
    if (pagenum < 0) {
	    pagenum = 0;
    }
    trap_Cvar_Set("ui_mappage_pagenum", va("%i", pagenum));
    trap_Cvar_Set("ui_mappage_pagesize", va("%i", pageSize));
    trap_Cvar_Set("ui_mappage_entries", va("%i", MIN(pageSize, MAX(0,trap_Argc()-2))));

    cvarNum = 0;
    cvarMaps = 0;
    for(i=2;i<nummaps+2;i++) {
	if (cvarMaps == 7) {
		trap_Cvar_Set(va("ui_mappage_page%i", cvarNum), maplist);
		++cvarNum;
		cvarMaps = 0;
		maplist[0] = '\0';
	}
        temp = CG_Argv( i );
        for( c = temp; *c; ++c) {
		if (!(isalnum(*c) 
			|| *c == '-' 
			|| *c == '_'
			|| *c == '+'
		    		 )) {
		    /* A non-votable name must not discard the rest of the page. */
		    temp = "---";
		    break;
		}
            }
        if(strlen(temp)<1)
            temp = "---";
        Q_strcat(maplist,sizeof(maplist),va("%s ",temp));
	++cvarMaps;
    }
    trap_Cvar_Set(va("ui_mappage_page%i", cvarNum), maplist);
    trap_SendConsoleCommand("ui_mappage_update\n");

}

///*
//=================
//CG_ParseMappage2
//Sago: This parses values from the server rather directly. Some checks are performed, but beware if you change it or new
//security holes are found
//=================
//*/
//static void CG_ParseMappage2( void ) {
//    char command[1024];
//    const char *temp;
//    const char*	c;
//    int i;
//    int nummaps = 30;
//
//    temp = CG_Argv( 1 );
//    for( c = temp; *c; ++c) {
//	    if (!(isalnum(*c) 
//			|| *c == '-' 
//			|| *c == '_'
//			|| *c == '+'
//				)) {
//		    //The server tried something bad!
//		    Com_Printf("Error: illegal character %c in mappage received from server\n", *c);
//		    return;
//	    }
//		//switch(*c) {
//		//	case '\n':
//		//	case '\r':
//		//	case ';':
//		//		//The server tried something bad!
//		//		return;
//		//	break;
//		//}
//        }
//    Q_strncpyz(command,va("ui_mappage %s",temp),sizeof(command));
//    for(i=2;i<nummaps+2;i++) {
//        temp = CG_Argv( i );
//        for( c = temp; *c; ++c) {
//		if (!(isalnum(*c) 
//			|| *c == '-' 
//			|| *c == '_'
//			|| *c == '+'
//		    		 )) {
//			//The server tried something bad!
//			Com_Printf("Error: illegal character %c in mappage received from server\n", *c);
//			return;
//		}
//                //    switch(*c) {
//                //            case '\n':
//                //            case '\r':
//                //            case ';':
//                //                    //The server tried something bad!
//                //                    return;
//                //            break;
//                //    }
//            }
//        if(strlen(temp)<1)
//            temp = "---";
//        Q_strcat(command,sizeof(command),va(" %s ",temp));
//    }
//    trap_SendConsoleCommand(command);
//
//}

/*
=================
CG_ParseDDtimetaken

=================
*/
static void CG_ParseDDtimetaken( void ) {
	cgs.timetaken = atoi( CG_Argv( 1 ) );
}

/*
=================
CG_ParseDomPointNames
=================
*/

static void CG_ParseDomPointNames( void ) {
	int i,j;
	cgs.domination_points_count = atoi( CG_Argv( 1 ) );
	if(cgs.domination_points_count>=MAX_DOMINATION_POINTS)
		cgs.domination_points_count = MAX_DOMINATION_POINTS;
	for(i = 0;i<cgs.domination_points_count;i++) {
		Q_strncpyz(cgs.domination_points_names[i],CG_Argv(2)+i*MAX_DOMINATION_POINTS_NAMES,MAX_DOMINATION_POINTS_NAMES-1);
		for(j=MAX_DOMINATION_POINTS_NAMES-1; cgs.domination_points_names[i][j] < '0' && j>0; j--) {
			cgs.domination_points_names[i][j] = 0;
		}
	}
}

/*
=================
CG_ParseDomScores
=================
*/

static void CG_ParseDomStatus( void ) {
	int i;
	if( cgs.domination_points_count!=atoi( CG_Argv(1) ) ) {
		cgs.domination_points_count = 0;
		return;
	}
	for(i = 0;i<cgs.domination_points_count;i++) {
		cgs.domination_points_status[i] = atoi( CG_Argv(2+i) );
	}
}

/*
=================
CG_ParseChallenge
=================
*/

static void CG_ParseChallenge( void ) {
	addChallenge(atoi( CG_Argv(1) ) );
}

static void CG_ParseObeliskHealth( void ) {
    cg.redObeliskHealth = atoi( CG_Argv(1) );
    cg.blueObeliskHealth = atoi( CG_Argv(2) );
}


static void CG_ParseSpecGroup ( void ) {
     cg.spectatorGroup = (spectatorGroup_t) atoi ( CG_Argv ( 1 ) );
}

static void CG_ParseQueueJoin ( void ) {
	int myteam = cgs.clientinfo[cg.clientNum].team;
	char *s_team = "";
	if (!CG_IsTeamGametype()) {
		return;
	}
	trap_S_StartLocalSound( cgs.media.queueJoinSound, CHAN_AUTO );
	switch (myteam) {
		case TEAM_RED:
			s_team = S_COLOR_RED "Red";
			break;
		case TEAM_BLUE:
			s_team = S_COLOR_BLUE "Blue";
			break;
		default:
			return;
	}
	CG_CenterPrint ( va (S_COLOR_YELLOW "Joined Team %s", s_team ), 120, BIGCHAR_WIDTH );
}

static void CG_ParseReadyMask ( void ) {
    const unsigned int readyMask = (unsigned int)atoi(CG_Argv(1));
    const unsigned int changed = (unsigned int)cg.readyMask ^ readyMask;
    int i;

    cg.readyMask = (int)readyMask;
    /* A bulk sync can change several slots at once. It has no single actor. */
    if (cg.warmup >= 0 || !changed || (changed & (changed - 1u))) return;

    for (i = 0; i < MIN(MAX_CLIENTS, 32); ++i) {
        const char *name;
        qboolean ready;

        if (!(changed & (1u << i))) continue;
        name = Info_ValueForKey(CG_ConfigString(CS_PLAYERS + i), "n");
        if (!name[0]) return;
        ready = (readyMask & (1u << i)) != 0;
        CG_CenterPrint(ready ? "^2is ready" : "^1is not ready", 120, BIGCHAR_WIDTH);
        CG_PreparePlainName(&cg.ovaReadyNoticeName, name);
        cg.ovaReadyNoticeValue = ready;
        return;
    }
}

/**
 * Sets the respawn counter for the client.
 */
static void CG_ParseRespawnTime( void ) {
    cg.respawnTime = atoi( CG_Argv(1) );
}

static void CG_QueueExtendedAward( int award, int count ) {
	if (count < 1 || count > 1000000000) {
		return;
	}

	if (award < 0 || award >= EAWARD_NUM_AWARDS) {
		return;
	}
	CG_PushReward(cgs.media.eaward_sounds[award], cgs.media.eaward_medals[award], count);
}

static void CG_ParseAward( void ) {
	int award = atoi( CG_Argv( 1 ) );
	CG_QueueExtendedAward( award, atoi( CG_Argv( 2 ) ) );
}

static void CG_ParseReplayAwards( void ) {
	const int argc = trap_Argc();
	int i;
	if ( !cg.replayPlayback || !(argc & 1) || argc > 2 * EAWARD_NUM_AWARDS + 1 ) return;
	for ( i = 1; i < argc; i += 2 ) {
		int award = atoi( CG_Argv( i ) );
		int earned = atoi( CG_Argv( i + 1 ) );
		if ( !cg.replayAudioManaged ) {
			CG_QueueExtendedAward( award, earned );
		} else if ( (unsigned)award < EAWARD_NUM_AWARDS && earned > 0 && earned <= 1000000000 ) {
			CG_PushReward( 0, cgs.media.eaward_medals[award], earned );
		}
		if ( cg_debugEvents.integer ) CG_Printf( "OVA_REPLAY_AWARD: %i %i at %i\n", award, earned, cg.time );
	}
}

static void CG_ParseTaunt( void ) {
	int clientNum = atoi( CG_Argv( 1 ) );

	if( clientNum < 0 || clientNum >= MAX_CLIENTS ) {
		return;
	}

	CG_PlayTaunt(clientNum, CG_Argv(2));

	//trap_S_StartSound (NULL, clientNum, CHAN_VOICE, CG_CustomSound( clientNum, "*taunt.wav" ) );
}

/*
=================
CG_ParseTeam
=================
*/

static void CG_ParseTeam( void ) {
    //TODO: Add code here
    if(cg_voip_teamonly.integer)
	trap_Cvar_Set("cl_voipSendTarget",CG_Argv(1));
}

static void CG_ParseVoteResult( void ) {
	const char *r = CG_Argv( 1 );
	if (*r == 'p') {
		trap_S_StartLocalSound( cgs.media.votePassed, CHAN_ANNOUNCER );
	} else if (*r == 'f') {
		trap_S_StartLocalSound( cgs.media.voteFailed, CHAN_ANNOUNCER );

	}
}

/*
=================
CG_ParseAttackingTeam

=================
*/
static void CG_ParseAttackingTeam( void ) {
	int temp;
	temp = atoi( CG_Argv( 1 ) );
	if(temp==TEAM_RED)
		cgs.attackingTeam = TEAM_RED;
	else if (temp==TEAM_BLUE)
		cgs.attackingTeam = TEAM_BLUE;
	else
		cgs.attackingTeam = TEAM_NONE; //Should never happen.
}

static void CG_ParseTeamPlayerCounts( void ) {
	int livingRed, livingBlue, totalRed, totalBlue;
	int team = TEAM_SPECTATOR;
	qboolean dead = qfalse;

	if (cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR && cg.snap->ps.pm_flags & PMF_FOLLOW) {
		team = cg.snap->ps.persistant[PERS_TEAM];
		dead = (cg.snap->ps.pm_type == PM_DEAD);
	} else if (cg.snap->ps.persistant[PERS_TEAM] != TEAM_SPECTATOR) {
		team = cg.predictedPlayerState.persistant[PERS_TEAM];
		dead = (cg.predictedPlayerState.pm_type == PM_DEAD);
	}
		

	totalRed = atoi ( CG_Argv ( 3 ) );
	totalBlue = atoi ( CG_Argv ( 4 ) );

	if ( cg.warmup < 0 ) {
		cgs.redLivingCount = totalRed;
		cgs.blueLivingCount = totalBlue;
		return;
	}

	livingRed = atoi ( CG_Argv ( 1 ) );
	livingBlue = atoi ( CG_Argv ( 2 ) );
	totalRed = atoi ( CG_Argv ( 3 ) );
	totalBlue = atoi ( CG_Argv ( 4 ) );

	cgs.elimNextRespawnTime = MAX(0,atoi ( CG_Argv ( 5 ) ));


	if ( totalRed != 1 && livingRed == 1 && livingRed != cgs.redLivingCount && team == TEAM_RED && !dead ) {
		cg.elimLastPlayerTime = cg.time;
		//CG_CenterPrint ( va ( "You are the chosen one!" ), 100, BIGCHAR_WIDTH );
	}
	if ( totalBlue != 1 && livingBlue == 1 && livingBlue != cgs.blueLivingCount && team == TEAM_BLUE && !dead ) {
		cg.elimLastPlayerTime = cg.time;
		//CG_CenterPrint ( va ( "You are the chosen one!" ), 100, BIGCHAR_WIDTH );
	}

	cgs.redLivingCount = livingRed;
	cgs.blueLivingCount = livingBlue;


}

/*
=================
CG_ParseTeamInfo

=================
*/
static void CG_ParseTeamInfo( void ) {
	int		i;
	int		client;

	numSortedTeamPlayers = atoi( CG_Argv( 1 ) );
        if( numSortedTeamPlayers < 0 || numSortedTeamPlayers > TEAM_MAXOVERLAY )
	{
		CG_Error( "CG_ParseTeamInfo: numSortedTeamPlayers out of range (%d)",
				numSortedTeamPlayers );
		return;
	}

	for ( i = 0 ; i < numSortedTeamPlayers ; i++ ) {
		client = atoi( CG_Argv( i * 7 + 2 ) );
                if( client < 0 || client >= MAX_CLIENTS )
		{
		  CG_Error( "CG_ParseTeamInfo: bad client number: %d", client );
		  return;
		}


		sortedTeamPlayers[i] = client;

		cgs.clientinfo[ client ].location = atoi( CG_Argv( i * 7 + 3 ) );
		cgs.clientinfo[ client ].health = atoi( CG_Argv( i * 7 + 4 ) );
		cgs.clientinfo[ client ].armor = atoi( CG_Argv( i * 7 + 5 ) );
		cgs.clientinfo[ client ].curWeapon = atoi( CG_Argv( i * 7 + 6 ) );
		cgs.clientinfo[ client ].powerups = atoi( CG_Argv( i * 7 + 7 ) );
		cgs.clientinfo[ client ].respawnTime = atoi( CG_Argv( i * 7 + 8 ) );
	}
}


/*
================
CG_ParseServerinfo

This is called explicitly when the gamestate is first received,
and whenever the server updates any serverinfo flagged cvars
================
*/
void CG_ParseServerinfo( void ) {
	const char	*info;
	char *mapname;
    char selectedAssets[16];
    const char *requiredAssets, *gameplayProfile;
    qboolean vamp;

	info = CG_ConfigString( CS_SERVERINFO );
    cg.ovaAccuracyWindows = atoi(Info_ValueForKey(info, "ova_accWindows"));
    requiredAssets = Info_ValueForKey(info, "ova_requiredAssets");
    trap_Cvar_VariableStringBuffer("ova_assetMode", selectedAssets, sizeof(selectedAssets));
    if (!selectedAssets[0]) Q_strncpyz(selectedAssets, "oa", sizeof(selectedAssets));
    if(requiredAssets[0] && Q_stricmp(requiredAssets,"oa") && Q_stricmp(requiredAssets,"ql")){
        CG_Error("Server requests an unsupported asset provider.");return;
    }
    if(!Q_stricmp(requiredAssets,"ql")){
        char tagPath[MAX_QPATH],tag[4];fileHandle_t tagFile;int tagLength;
        Com_sprintf(tagPath,sizeof(tagPath),"ova_provider_maps/%s.tag",Info_ValueForKey(info,"mapname"));
        tagLength=trap_FS_FOpenFile(tagPath,&tagFile,FS_READ);tag[0]=0;
        if(tagLength>=0){
            if(tagLength==2){trap_FS_Read(tag,2,tagFile);tag[2]=0;}
            trap_FS_FCloseFile(tagFile);
        }
        if(Q_stricmp(selectedAssets,"ql") || Q_stricmp(tag,"ql")){
            CG_Error("This map requires a locally validated Steam provider. Restart with your local QL assets; proprietary assets are not downloaded.");return;
        }
    }
	cgs.sv_fps = MAX(1, atoi( Info_ValueForKey( info, "sv_fps" ) ));
	cgs.gametype = atoi( Info_ValueForKey( info, "g_gametype" ) );
	cgs.team_gt = BG_IsTeamGametype(cgs.gametype);
	trap_Cvar_Set("g_gametype", va("%i", cgs.gametype));
	cgs.dmflags = atoi( Info_ValueForKey( info, "dmflags" ) );
        cgs.videoflags = atoi( Info_ValueForKey( info, "videoflags" ) );
        cgs.elimflags = atoi( Info_ValueForKey( info, "elimflags" ) );
	cgs.teamflags = atoi( Info_ValueForKey( info, "teamflags" ) );
	cgs.fraglimit = atoi( Info_ValueForKey( info, "fraglimit" ) );
	cgs.capturelimit = atoi( Info_ValueForKey( info, "capturelimit" ) );
	cgs.timelimit = atoi( Info_ValueForKey( info, "timelimit" ) );
	cgs.overtime = atoi( Info_ValueForKey( info, "g_overtime" ) );
	cgs.maxclients = atoi( Info_ValueForKey( info, "sv_maxclients" ) );
	if (cgs.maxclients > MAX_CLIENTS) {
		cgs.maxclients = MAX_CLIENTS;
	} else if (cgs.maxclients < 0 ) {
		cgs.maxclients = 0;
	}
	cgs.roundtime = atoi( Info_ValueForKey( info, "elimination_roundtime" ) );
	cgs.nopickup = atoi( Info_ValueForKey( info, "g_rockets" ) ) + atoi( Info_ValueForKey( info, "g_instantgib" ) ) + atoi( Info_ValueForKey( info, "g_elimination" ) );
	cgs.lms_mode = atoi( Info_ValueForKey( info, "g_lms_mode" ) );
	cgs.altExcellent = atoi( Info_ValueForKey( info, "g_altExcellent" ) );
	mapname = Info_ValueForKey( info, "mapname" );
	Com_sprintf( cgs.mapbasename, sizeof( cgs.mapbasename ), "%s", mapname );
	Com_sprintf( cgs.mapname, sizeof( cgs.mapname ), "maps/%s.bsp", mapname );
	Q_strncpyz( cgs.redTeam, Info_ValueForKey( info, "g_redTeam" ), sizeof(cgs.redTeam) );
	trap_Cvar_Set("g_redTeam", cgs.redTeam);
	Q_strncpyz( cgs.blueTeam, Info_ValueForKey( info, "g_blueTeam" ), sizeof(cgs.blueTeam) );
	trap_Cvar_Set("g_blueTeam", cgs.blueTeam);
	
	Q_strncpyz( cgs.sv_hostname, Info_ValueForKey( info, "sv_hostname" ), sizeof(cgs.sv_hostname) );

//unlagged - server options
	// we'll need this for deciding whether or not to predict weapon effects
	cgs.delagHitscan = atoi( Info_ValueForKey( info, "g_delagHitscan" ) );
//unlagged - server options
//
	cgs.rocketSpeed = atoi( Info_ValueForKey( info, "g_rocketSpeed" ) );

	cgs.delagMissileMaxLatency = atoi( Info_ValueForKey( info, "g_delagMissileMaxLatency" ) );

	cgs.predictedMissileNudge = atoi( Info_ValueForKey( info, "g_delagMissileBaseNudge" ) );
    cgs.ovaPlayerCylinders = strcmp(Info_ValueForKey(CG_ConfigString(CS_SYSTEMINFO),"g_playerCylinders"),"0") != 0;
    cgs.ovaPreRoundShooting = atoi(Info_ValueForKey(info,"g_preroundShooting")) == 1;

	cgs.ratFlags = atoi( Info_ValueForKey( info, "g_ratFlags" ) );
    cgs.ovaFootsteps=*Info_ValueForKey(info,"g_footsteps") ?
        (atoi(Info_ValueForKey(info,"g_footsteps"))!=0) : -1;

    gameplayProfile=Info_ValueForKey(CG_ConfigString(CS_SYSTEMINFO),"g_gameplayProfile");
    cgs.ovaVanilla=!Q_stricmp(gameplayProfile,"QL_VANILLA");
    vamp=!Q_stricmp(gameplayProfile,"OVA_COMPETITIVE");
    cgs.ovaClanArenaProfile=cgs.gametype==GT_ELIMINATION && (cgs.ovaVanilla || vamp);
    cgs.ovaQlPhysics=cgs.ovaVanilla || vamp ||
        !Q_stricmp(gameplayProfile,"RACE");
	cgs.movement = atoi( Info_ValueForKey( info, "g_movement" ) );
    {
        char wire[40],hash[65];
        Q_strncpyz(wire,Info_ValueForKey(CG_ConfigString(CS_SYSTEMINFO),"ova_move"),sizeof(wire));
        Q_strncpyz(hash,Info_ValueForKey(CG_ConfigString(CS_SYSTEMINFO),"ova_movementHash"),sizeof(hash));
        if(strcmp(wire,cgs.ovaMovementWire) || strcmp(hash,cgs.ovaMovementHash)) {
            Q_strncpyz(cgs.ovaMovementWire,wire,sizeof(cgs.ovaMovementWire));
            Q_strncpyz(cgs.ovaMovementHash,hash,sizeof(cgs.ovaMovementHash));
            OVA_MoveDecode(wire,&cgs.ovaMovement);
            cg.validPPS=qfalse;cg.lastPredictedCommand=0;
            cg.lastServerTime=-1;cg.stateTail=cg.stateHead;
            cg.thisFrameTeleport=qtrue;
        }
    }
	if ((cgs.movement >= MOVEMENT_NUM_MOVEMENTS) || (cgs.movement < MOVEMENT_VQ3)) {
		cgs.movement = MOVEMENT_VQ3;
	}
	
	cgs.maxBrightshellAlpha = atof( Info_ValueForKey( info, "g_maxBrightshellAlpha" ) );
	// don't allow the server to set values that are too high / low
	cgs.maxBrightshellAlpha = MAX(MIN(cgs.maxBrightshellAlpha, 0.8), 0.1);

	cgs.startWhenReady = atoi( Info_ValueForKey( info, "g_startWhenReady" ) );

        //Copy allowed votes directly to the client:
        trap_Cvar_Set("cg_voteflags",Info_ValueForKey( info, "voteflags" ) );
}

/*
==================
CG_ParseWarmup
==================
*/
static void CG_ParseWarmup( void ) {
	const char	*info;
	int			warmup;

	info = CG_ConfigString( CS_WARMUP );

	warmup = atoi( info );
	cg.warmupCount = -1;

	if ( warmup == 0 && cg.warmup ) {

	} else if (warmup > 0 && cg.warmup <= 0) {
        /* Respect an in-progress match horn/announcement on a quick Ready
         * transition. The existing buffer owns playback; no new scheduler. */
        if(cgs.gametype==GT_ELIMINATION) {
            CG_AddBufferedSound(cgs.media.countPrepareSound);
        } else
#ifdef MISSIONPACK
		if (CG_IsTeamGametype() && cgs.gametype != GT_TEAM && cgs.gametype < GT_MAX_GAME_TYPE) {
			trap_S_StartLocalSound( cgs.media.countPrepareTeamSound, CHAN_ANNOUNCER );
		} else
#endif
		{
			trap_S_StartLocalSound( cgs.media.countPrepareSound, CHAN_ANNOUNCER );
		}
	}

	if ( warmup && !cg.warmup ) OVA_ResetWarmupEffects();
	cg.warmup = warmup;
}

#ifdef WITH_MULTITOURNAMENT
long CG_ParseMtrnGameFlags(const char *s) {
	return strtol(s, NULL, 16);
}

long CG_GetMtrnGameFlags(int gameId) {
	if (gameId < 0 || gameId >= MULTITRN_MAX_GAMES) {
		return 0;
	}
	return (cgs.mtrnGameFlags >> (gameId*MTRN_CSFLAGS_SHIFT) & MTRN_CSFLAGS_MASK);
}

void CG_SetMtrnScoresIdx( int scoreIdx ) {
	int i;
	const char *str = CG_ConfigString(scoreIdx);
	int *scores;

	if (scoreIdx == CS_SCORES1) {
		scores = cgs.scores1Mtrn;
	} else {
		scores = cgs.scores2Mtrn;
	}

	memset(scores, 0, sizeof(cgs.scores1Mtrn));

	for (i = 0; i < MULTITRN_MAX_GAMES; ++i) {
		if (*str) {
			scores[i] = atoi(str);
		}
		while (*str && *str != ' ') {
			++str;
		}
		while (*str == ' ') {
			++str;
		}
	}
}
#endif // WITH_MULTITOURNAMENT

void CG_SetScores(void) {
#ifdef WITH_MULTITOURNAMENT
	if (cgs.gametype == GT_MULTITOURNAMENT) {
		CG_SetMtrnScoresIdx(CS_SCORES1);
		CG_SetMtrnScoresIdx(CS_SCORES2);
		return;
	}
#endif
	cgs.scores1 = atoi(CG_ConfigString(CS_SCORES1));
	cgs.scores2 = atoi(CG_ConfigString(CS_SCORES2));
}

/*
================
CG_SetConfigValues

Called on load to set the initial values from configure strings
================
*/
static void OVA_ParseVoteTitle(const char *value, char *title, int size, int slot) {
    const char *end = strchr(value,'\t');
    ovaPreparedName_t *caller = &cgs.ovaVoteCallers[slot];
    caller->width = 0;
    if (end && end > value && end-value < OVA_NAME_RAW_CAPACITY) {
        char raw[OVA_NAME_RAW_CAPACITY];
        memcpy(raw,value,end-value);
        raw[end-value] = 0;
        if (OVA_TextValidate(raw,OVA_NAME_RAW_CAPACITY-1,OVA_NAME_VISIBLE_LIMIT,0)) {
            CG_PreparePlainName(caller,raw);
            value = end+1;
        }
    }
    Q_strncpyz(title,value,size);
}

#include "../qcommon/ova_module_decode.h"
ovaModulePolicy_t ovaPolicy = OVA_POLICY_DEFAULT;
void CG_SetConfigValues( void ) {
    const char *s;
    int side;
    OVA_ReadPolicy(&ovaPolicy, CG_ConfigString(CS_OVA_MODULES));
    CG_LayoutRead(-1);

    cgs.voteTime = atoi(CG_ConfigString(CS_VOTE_TIME));
    cgs.voteYes = atoi(CG_ConfigString(CS_VOTE_YES));
    cgs.voteNo = atoi(CG_ConfigString(CS_VOTE_NO));
    OVA_ParseVoteTitle(CG_ConfigString(CS_VOTE_STRING),cgs.voteString,sizeof(cgs.voteString),0);
    cgs.voteModified = cgs.voteTime != 0;
    for (side = 0; side < 2; ++side) {
        cgs.teamVoteTime[side] = atoi(CG_ConfigString(CS_TEAMVOTE_TIME + side));
        cgs.teamVoteYes[side] = atoi(CG_ConfigString(CS_TEAMVOTE_YES + side));
        cgs.teamVoteNo[side] = atoi(CG_ConfigString(CS_TEAMVOTE_NO + side));
        OVA_ParseVoteTitle(CG_ConfigString(CS_TEAMVOTE_STRING+side),cgs.teamVoteString[side],sizeof(cgs.teamVoteString[side]),side+1);
        cgs.teamVoteModified[side] = cgs.teamVoteTime[side] != 0;
    }
    CG_SetScores();
	cgs.levelStartTime = atoi( CG_ConfigString( CS_LEVEL_START_TIME ) );
	if( cgs.gametype == GT_CTF || cgs.gametype == GT_CTF_ELIMINATION || cgs.gametype == GT_DOUBLE_D) {
		s = CG_ConfigString( CS_FLAGSTATUS );
		cgs.redflag = MIN(2,MAX(0,s[0] - '0'));
		cgs.blueflag = MIN(2,MAX(0,s[1] - '0'));
	}
//#ifdef MISSIONPACK
	else if( cgs.gametype == GT_1FCTF ) {
		s = CG_ConfigString( CS_FLAGSTATUS );
		cgs.flagStatus = MIN(2,MAX(0,s[0] - '0'));
	}
//#endif
	cg.warmup = atoi( CG_ConfigString( CS_WARMUP ) );
}

/*
=====================
CG_ShaderStateChanged
=====================
*/
void CG_ShaderStateChanged(void) {
	char originalShader[MAX_QPATH];
	char newShader[MAX_QPATH];
	char timeOffset[16];
	const char *entry = CG_ConfigString( CS_SHADERSTATE );
	const char *end;

	while ( (end = strchr( entry, '@' )) != NULL ) {
		const char *equals = strchr( entry, '=' );
		if ( equals && equals < end ) {
			const char *colon = strchr( equals + 1, ':' );
			if ( colon && colon < end && equals > entry && colon > equals + 1 &&
			     equals - entry < sizeof(originalShader) && colon - equals - 1 < sizeof(newShader) &&
			     end - colon - 1 < sizeof(timeOffset) ) {
				memcpy( originalShader, entry, equals - entry );
				originalShader[equals - entry] = '\0';
				memcpy( newShader, equals + 1, colon - equals - 1 );
				newShader[colon - equals - 1] = '\0';
				memcpy( timeOffset, colon + 1, end - colon - 1 );
				timeOffset[end - colon - 1] = '\0';
				trap_R_RemapShader( originalShader, newShader, timeOffset );
			}
		}
		entry = end + 1;
	}
}

/*
================
CG_ConfigStringModified

================
*/
static void CG_ApplyConfigString( int num ) {
	const char	*str;

	// look up the individual string that was modified
	str = CG_ConfigString( num );

	// do something with it if necessary
	if(num>=CS_OVA_LAYOUTS && num<CS_OVA_LAYOUTS+OVA_LAYOUT_SLOTS){
        CG_LayoutRead(num);
    } else if ( num == CS_OVA_MODULES ) {
        OVA_ReadPolicy(&ovaPolicy, str);
        CG_LayoutRead(num);
    } else if ( num == CS_MUSIC ) {
		CG_StartMusic();	
	} else if ( num == CS_SERVERINFO || num == CS_SYSTEMINFO ) {
		CG_ParseServerinfo();
	} else if ( num == CS_WARMUP ) {
		CG_ParseWarmup();
	} else if ( num == CS_SCORES1 ) {
		CG_SetScores();
	} else if ( num == CS_SCORES2 ) {
		CG_SetScores();
	} else if ( num == CS_LEVEL_START_TIME ) {
		cgs.levelStartTime = atoi( str );
	} else if ( num == CS_VOTE_TIME ) {
		cgs.voteTime = atoi( str );
		cgs.voteModified = qtrue;
		if (cgs.voteTime) {
			trap_S_StartLocalSound( cgs.media.voteNow, CHAN_ANNOUNCER );
		}
	} else if ( num == CS_VOTE_YES ) {
		cgs.voteYes = atoi( str );
		cgs.voteModified = qtrue;
	} else if ( num == CS_VOTE_NO ) {
		cgs.voteNo = atoi( str );
		cgs.voteModified = qtrue;
	} else if ( num == CS_VOTE_STRING ) {
		OVA_ParseVoteTitle(str,cgs.voteString,sizeof(cgs.voteString),0);
        cgs.voteModified = qtrue;
//#ifdef MISSIONPACK
		//trap_S_StartLocalSound( cgs.media.voteNow, CHAN_ANNOUNCER );
//#endif //MISSIONPACK
	} else if ( num >= CS_TEAMVOTE_TIME && num <= CS_TEAMVOTE_TIME + 1) {
		cgs.teamVoteTime[num-CS_TEAMVOTE_TIME] = atoi( str );
		cgs.teamVoteModified[num-CS_TEAMVOTE_TIME] = qtrue;
	} else if ( num >= CS_TEAMVOTE_YES && num <= CS_TEAMVOTE_YES + 1) {
		cgs.teamVoteYes[num-CS_TEAMVOTE_YES] = atoi( str );
		cgs.teamVoteModified[num-CS_TEAMVOTE_YES] = qtrue;
	} else if ( num >= CS_TEAMVOTE_NO && num <= CS_TEAMVOTE_NO + 1) {
		cgs.teamVoteNo[num-CS_TEAMVOTE_NO] = atoi( str );
		cgs.teamVoteModified[num-CS_TEAMVOTE_NO] = qtrue;
	} else if ( num >= CS_TEAMVOTE_STRING && num <= CS_TEAMVOTE_STRING + 1) {
		OVA_ParseVoteTitle(str,cgs.teamVoteString[num-CS_TEAMVOTE_STRING],sizeof(cgs.teamVoteString[0]),num-CS_TEAMVOTE_STRING+1);
        cgs.teamVoteModified[num-CS_TEAMVOTE_STRING] = qtrue;
#ifdef MISSIONPACK
		trap_S_StartLocalSound( cgs.media.voteNow, CHAN_ANNOUNCER );
#endif	
	} else if ( num == CS_INTERMISSION ) {
		cg.intermissionStarted = atoi( str );
#ifdef WITH_MULTITOURNAMENT
	} else if ( num == CS_MTRNFLAGS ) {
		cgs.mtrnGameFlags = CG_ParseMtrnGameFlags( str );
#endif
	} else if ( num >= CS_MODELS && num < CS_MODELS+MAX_MODELS ) {
		cgs.gameModels[ num-CS_MODELS ] = trap_R_RegisterModel( str );
	} else if ( num >= CS_SOUNDS && num < CS_SOUNDS+MAX_SOUNDS ) {
		cgs.playerLiquidLoop[num-CS_SOUNDS] = !Q_stricmp(str, "sound/player/fry.wav");
		if ( str[0] != '*' ) {	// player specific sounds don't register here
			cgs.gameSounds[num - CS_SOUNDS] = CG_RegisterServerEventSound(str);
		}
	} else if ( num >= CS_PLAYERS && num < CS_PLAYERS+MAX_CLIENTS ) {
		CG_NewClientInfo( num - CS_PLAYERS );
		if (!cg.replayPlayback && num - CS_PLAYERS == cg.clientNum) {
			// make sure to update all other player models in case we switched teams
			CG_ForceModelChange();
			CG_ParseForcedColors();
		}
		CG_BuildSpectatorString();
	} else if ( num == CS_FLAGSTATUS ) {
		if( cgs.gametype == GT_CTF || cgs.gametype == GT_CTF_ELIMINATION || cgs.gametype == GT_DOUBLE_D) {
			// format is rb where its red/blue, 0 is at base, 1 is taken, 2 is dropped
			cgs.redflag = str[0] - '0';
			cgs.blueflag = str[1] - '0';
		}
//#ifdef MISSIONPACK
		else if( cgs.gametype == GT_1FCTF ) {
			cgs.flagStatus = str[0] - '0';
		}
//#endif
	}
	else if ( num == CS_SHADERSTATE ) {
		CG_ShaderStateChanged();
	}
		
}

static void CG_ConfigStringModified( void ) {
	int index = atoi( CG_Argv( 1 ) );
	trap_GetGameState( &cgs.gameState );
	CG_ApplyConfigString( index );
}

static void CG_ReplaySyncConfigStrings( void ) {
	static gameState_t previous;
	int i;
	previous = cgs.gameState;
	trap_GetGameState( &cgs.gameState );
    for(i=CS_OVA_MODULES;i<CS_OVA_LAYOUTS+OVA_LAYOUT_SLOTS;i++){
        if(strcmp(previous.stringData+previous.stringOffsets[i],CG_ConfigString(i))){
            OVA_ReadPolicy(&ovaPolicy,CG_ConfigString(CS_OVA_MODULES));
            CG_LayoutRead(-1);break;
        }
    }
	for ( i = 0; i < CS_MAX; ++i ) {
		if ( strcmp( previous.stringData + previous.stringOffsets[i], CG_ConfigString(i) ) ) {
			CG_ApplyConfigString( i );
		}
	}
}


/*
=======================
CG_AddToTeamChat

=======================
*/
static void CG_AddToTeamChat( const char *str ) {
    int height=MIN(TEAMCHAT_HEIGHT,cg_teamChatHeight.integer),i;
    static console_t wrapped;
    int start,count;
    if(height<=0 || cg_teamChatTime.integer<=0) {
        cgs.teamChatPos=cgs.teamLastChatPos=0;return;
    }
    wrapped.insertIdx=0;
    CG_AddToSingleLineConsole(str,&wrapped);
    count=MIN(wrapped.insertIdx,MIN(height,CONSOLE_MAXHEIGHT-1));
    start=wrapped.insertIdx-count;
    for(i=start;i<wrapped.insertIdx;i++) {
        int dst=cgs.teamChatPos%height;
        Q_strncpyz(cgs.teamChatMsgs[dst],wrapped.msgs[i%CONSOLE_MAXHEIGHT],sizeof(cgs.teamChatMsgs[dst]));
        cgs.teamChatMsgTimes[dst]=cg.time;cgs.teamChatPos++;
    }
    if(cgs.teamChatPos-cgs.teamLastChatPos>height)cgs.teamLastChatPos=cgs.teamChatPos-height;
}

/*
===============
CG_MapRestart

The server has issued a map_restart, so the next snapshot
is completely new and should not be interpolated to.

A tournement restart will clear everything, but doesn't
require a reload of all the media
===============
*/
static void OVA_ResetMvpPresentation(void) {
    CG_LayoutReset();
    memset(cgs.ovaScoreStatsValid,0,sizeof(cgs.ovaScoreStatsValid));
    cg.ovaAccuracyValid=qfalse;
    cg.ovaRaceTopCount=cg.ovaRacePlayerCount=0;
    cgs.ovaMvpRound=cgs.ovaMvpEnd=cgs.ovaMvpCount=0;
    cgs.ovaArenaRound=0;
    memset(cgs.ovaArenaBest,0,sizeof(cgs.ovaArenaBest));
    CG_OVA_ResetArenaDisplayCycle();
    cgs.ovaMvpWinner=TEAM_NONE;
    memset(cgs.ovaMvpClients,0,sizeof(cgs.ovaMvpClients));
    memset(cgs.ovaMvpTeamValues,0,sizeof(cgs.ovaMvpTeamValues));
    memset(cgs.ovaMvpTeamNames,0,sizeof(cgs.ovaMvpTeamNames));
    cgs.ovaOvertimeRound=cgs.ovaOvertimeEnd=cgs.ovaFlawlessTeam=cgs.ovaFlawlessEnd=0;
    cgs.ovaMatchMvpStart=cgs.ovaMatchMvpWeaponsEpoch=0;
    cgs.ovaMatchMvpClient=-1;cgs.ovaMatchMvpName[0]=0;
    memset(cgs.ovaMatchMvpValues,0,sizeof(cgs.ovaMatchMvpValues));
    memset(cgs.ovaMatchMvpWeapons,0,sizeof(cgs.ovaMatchMvpWeapons));
    memset(cgs.ovaRoundWeaponsRound,0,sizeof(cgs.ovaRoundWeaponsRound));
    memset(cgs.ovaRoundWeaponsEnd,0,sizeof(cgs.ovaRoundWeaponsEnd));
    memset(cgs.ovaRoundWeapons,0,sizeof(cgs.ovaRoundWeapons));
    memset(&cgs.ovaTop,0,sizeof(cgs.ovaTop));
    memset(&cgs.ovaTopStage,0,sizeof(cgs.ovaTopStage));
    cgs.ovaRankSequenceStart=0;cgs.ovaRankCardReady=qfalse;
    cgs.ovaFinalScoresReceived=qfalse;cgs.ovaEndShotPending=qfalse;
    cgs.ovaRoundCountdownEnd=cgs.ovaRoundFightEnd=0;
    cg.scoreBoardShowing=qfalse;
    CG_OVAMvpPoseReset();
    CG_OVASetPresentation(qfalse);
}

static void CG_MapRestart( void ) {
    cg.ovaAccuracyValid = qfalse;
    OVA_ResetRoundCues();
    OVA_ResetKillFeed();
    OVA_ResetMvpPresentation();
    CG_ResetGauntletContacts();
    /* Server-only awards: no client statistics Cvars to reset. */
    OVA_ResetFunSounds();
	if ( cg_showmiss.integer ) {
		CG_Printf( "CG_MapRestart\n" );
	}

	CG_InitPMissilles();
	CG_InitLocalEntities();
    CG_RadarReset();
	CG_InitMarkPolys();
	CG_ClearParticles ();

	// make sure the "3 frags left" warnings play again
	cg.fraglimitWarnings = 0;

	cg.timelimitWarnings = 0;

	cg.intermissionStarted = qfalse;

	cgs.voteTime = 0;

	cgs.timeoutOvertime = 0;
	cgs.timeoutEnd = 0;

	cg.readyMask = 0;

	cg.mapRestart = qtrue;
	// Discard queued warmup medals without flushing the match countdown.
	cg.rewardStack = 0;
	cg.rewardTime = -REWARD_TIME;
	cg.rewardRowActive = qfalse;
	cg.rewardSoundBufferIn = cg.rewardSoundBufferOut = cg.rewardSoundTime = 0;
	memset(cg.rewardSoundBuffer, 0, sizeof(cg.rewardSoundBuffer));
	memset(cg.rewardSound, 0, sizeof(cg.rewardSound));
	memset(cg.rewardShader, 0, sizeof(cg.rewardShader));
	memset(cg.reward2RowTimes, 0, sizeof(cg.reward2RowTimes));
    OVA_InitClientRecording();

	CG_StartMusic();

	trap_S_ClearLoopingSounds(qtrue);

	// we really should clear more parts of cg here and stop sounds

	// play the "fight" sound if this is a restart without warmup
	if ( cg.warmup == 0 /* && cgs.gametype == GT_TOURNAMENT */) {
        if(cgs.gametype!=GT_ELIMINATION) {
		trap_S_StartLocalSound( cgs.media.countFightSound, CHAN_ANNOUNCER );
		CG_CenterPrint( "FIGHT!", 120, GIANTCHAR_WIDTH*2 );
        }
	}
#ifdef MISSIONPACK
	if (cg_singlePlayerActive.integer) {
		trap_Cvar_Set("ui_matchStartTime", va("%i", cg.time));
		if (cg_recordSPDemo.integer && cg_recordSPDemoName.string && *cg_recordSPDemoName.string) {
			trap_SendConsoleCommand(va("set g_synchronousclients 1 ; record %s \n", cg_recordSPDemoName.string));
		}
	}
#endif
	trap_Cvar_Set("cg_thirdPerson", "0");
}

void CG_ReplayReset( int clientNum, qboolean reset ) {
	const qboolean viewChanged = cg.replayPlayback && clientNum != cg.clientNum;
	const qboolean cameraCut = reset || viewChanged || !cg.replayPlayback;
	if ( reset ) {
		CG_HudStop();
		memset( &cg, 0, sizeof(cg) );
		memset( cg_entities, 0, sizeof(cg_entities) );
	}
	if ( cameraCut ) cg.cameraCut = qtrue;
	cg.clientNum = clientNum;
	cg.replayPlayback = qtrue;
	cg.demoPlayback = qtrue;
	cg.replayScoreTime = -1;
	if ( reset ) {
		cg.weaponSelect = WP_MACHINEGUN;
		cgs.processedSnapshotNum = 0;
		cgs.serverCommandSequence = 0;
		cgs.ovaFinalScoresReceived = qfalse;
		OVA_ResetRoundCues();
		OVA_ResetKillFeed();
		OVA_ResetMvpPresentation();
		CG_OVAMvpPoseReset();
		CG_ResetGauntletContacts();
		OVA_ResetFunSounds();
		CG_InitPMissilles();
		CG_InitLocalEntities();
		CG_RadarReset();
		CG_InitMarkPolys();
		CG_ClearParticles();
		CG_ReplaySyncConfigStrings();
		CG_SetConfigValues();
		cgs.levelStartTime = atoi( CG_ConfigString( CS_LEVEL_START_TIME ) );
		cg.intermissionStarted = atoi( CG_ConfigString( CS_INTERMISSION ) );
		CG_StartMusic();
		trap_S_ClearLoopingSounds( qtrue );
	}
	if ( viewChanged ) CG_ForceModelChange();
}

#define MAX_VOICEFILESIZE	16384
#define MAX_VOICEFILES		8
#define MAX_VOICECHATS		64
#define MAX_VOICESOUNDS		64
#define MAX_CHATSIZE		64
#define MAX_HEADMODELS		64

typedef struct voiceChat_s
{
	char id[64];
	int numSounds;
	sfxHandle_t sounds[MAX_VOICESOUNDS];
	char chats[MAX_VOICESOUNDS][MAX_CHATSIZE];
} voiceChat_t;

typedef struct voiceChatList_s
{
	char name[64];
	int gender;
	int numVoiceChats;
	voiceChat_t voiceChats[MAX_VOICECHATS];
} voiceChatList_t;

typedef struct headModelVoiceChat_s
{
	char headmodel[64];
	int voiceChatNum;
} headModelVoiceChat_t;

voiceChatList_t voiceChatLists[MAX_VOICEFILES];
headModelVoiceChat_t headModelVoiceChat[MAX_HEADMODELS];

/*
=================
CG_ParseVoiceChats
=================
*/
int CG_ParseVoiceChats( const char *filename, voiceChatList_t *voiceChatList, int maxVoiceChats ) {
	int	len, i;
	fileHandle_t f;
	char buf[MAX_VOICEFILESIZE];
	char **p, *ptr;
	char *token;
	voiceChat_t *voiceChats;
	qboolean compress;
	sfxHandle_t sound;

	compress = qtrue;
	if (cg_buildScript.integer) {
		compress = qfalse;
	}

	len = trap_FS_FOpenFile( filename, &f, FS_READ );
	if ( !f ) {
		trap_Print( va( S_COLOR_RED "voice chat file not found: %s\n", filename ) );
		return qfalse;
	}
	if ( len >= MAX_VOICEFILESIZE ) {
		trap_Print( va( S_COLOR_RED "voice chat file too large: %s is %i, max allowed is %i\n", filename, len, MAX_VOICEFILESIZE ) );
		trap_FS_FCloseFile( f );
		return qfalse;
	}

	trap_FS_Read( buf, len, f );
	buf[len] = 0;
	trap_FS_FCloseFile( f );

	ptr = buf;
	p = &ptr;

	Com_sprintf(voiceChatList->name, sizeof(voiceChatList->name), "%s", filename);
	voiceChats = voiceChatList->voiceChats;
	for ( i = 0; i < maxVoiceChats; i++ ) {
		voiceChats[i].id[0] = 0;
	}
	token = COM_ParseExt(p, qtrue);
	if (!token || token[0] == 0) {
		return qtrue;
	}
	if (!Q_stricmp(token, "female")) {
		voiceChatList->gender = GENDER_FEMALE;
	}
	else if (!Q_stricmp(token, "male")) {
		voiceChatList->gender = GENDER_MALE;
	}
	else if (!Q_stricmp(token, "neuter")) {
		voiceChatList->gender = GENDER_NEUTER;
	}
	else {
		trap_Print( va( S_COLOR_RED "expected gender not found in voice chat file: %s\n", filename ) );
		return qfalse;
	}

	voiceChatList->numVoiceChats = 0;
	while ( 1 ) {
		token = COM_ParseExt(p, qtrue);
		if (!token || token[0] == 0) {
			return qtrue;
		}
		Com_sprintf(voiceChats[voiceChatList->numVoiceChats].id, sizeof( voiceChats[voiceChatList->numVoiceChats].id ), "%s", token);
		token = COM_ParseExt(p, qtrue);
		if (Q_stricmp(token, "{")) {
			trap_Print( va( S_COLOR_RED "expected { found %s in voice chat file: %s\n", token, filename ) );
			return qfalse;
		}
		voiceChats[voiceChatList->numVoiceChats].numSounds = 0;
		while(1) {
			token = COM_ParseExt(p, qtrue);
			if (!token || token[0] == 0) {
				return qtrue;
			}
			if (!Q_stricmp(token, "}"))
				break;
			sound = trap_S_RegisterSound( token, compress );
			voiceChats[voiceChatList->numVoiceChats].sounds[voiceChats[voiceChatList->numVoiceChats].numSounds] = sound;
			token = COM_ParseExt(p, qtrue);
			if (!token || token[0] == 0) {
				return qtrue;
			}
			Com_sprintf(voiceChats[voiceChatList->numVoiceChats].chats[
							voiceChats[voiceChatList->numVoiceChats].numSounds], MAX_CHATSIZE, "%s", token);
			if (sound)
				voiceChats[voiceChatList->numVoiceChats].numSounds++;
			if (voiceChats[voiceChatList->numVoiceChats].numSounds >= MAX_VOICESOUNDS)
				break;
		}
		voiceChatList->numVoiceChats++;
		if (voiceChatList->numVoiceChats >= maxVoiceChats)
			return qtrue;
	}
	return qtrue;
}

/*
=================
CG_LoadVoiceChats
=================
*/
void CG_LoadVoiceChats( void ) {
	int size;

	size = trap_MemoryRemaining();
	CG_ParseVoiceChats( "scripts/female1.voice", &voiceChatLists[0], MAX_VOICECHATS );
	CG_ParseVoiceChats( "scripts/female2.voice", &voiceChatLists[1], MAX_VOICECHATS );
	CG_ParseVoiceChats( "scripts/female3.voice", &voiceChatLists[2], MAX_VOICECHATS );
	CG_ParseVoiceChats( "scripts/male1.voice", &voiceChatLists[3], MAX_VOICECHATS );
	CG_ParseVoiceChats( "scripts/male2.voice", &voiceChatLists[4], MAX_VOICECHATS );
	CG_ParseVoiceChats( "scripts/male3.voice", &voiceChatLists[5], MAX_VOICECHATS );
	CG_ParseVoiceChats( "scripts/male4.voice", &voiceChatLists[6], MAX_VOICECHATS );
	CG_ParseVoiceChats( "scripts/male5.voice", &voiceChatLists[7], MAX_VOICECHATS );
	CG_Printf("voice chat memory size = %d\n", size - trap_MemoryRemaining());
}

/*
=================
CG_HeadModelVoiceChats
=================
*/
int CG_HeadModelVoiceChats( char *filename ) {
	int	len, i;
	fileHandle_t f;
	char buf[MAX_VOICEFILESIZE];
	char **p, *ptr;
	char *token;

	len = trap_FS_FOpenFile( filename, &f, FS_READ );
	if ( !f ) {
		//trap_Print( va( "voice chat file not found: %s\n", filename ) );
		return -1;
	}
	if ( len >= MAX_VOICEFILESIZE ) {
		trap_Print( va( S_COLOR_RED "voice chat file too large: %s is %i, max allowed is %i\n", filename, len, MAX_VOICEFILESIZE ) );
		trap_FS_FCloseFile( f );
		return -1;
	}

	trap_FS_Read( buf, len, f );
	buf[len] = 0;
	trap_FS_FCloseFile( f );

	ptr = buf;
	p = &ptr;

	token = COM_ParseExt(p, qtrue);
	if (!token || token[0] == 0) {
		return -1;
	}

	for ( i = 0; i < MAX_VOICEFILES; i++ ) {
		if ( !Q_stricmp(token, voiceChatLists[i].name) ) {
			return i;
		}
	}

	//FIXME: maybe try to load the .voice file which name is stored in token?

	return -1;
}


/*
=================
CG_GetVoiceChat
=================
*/
int CG_GetVoiceChat( voiceChatList_t *voiceChatList, const char *id, sfxHandle_t *snd, char **chat) {
	int i, rnd;

	for ( i = 0; i < voiceChatList->numVoiceChats; i++ ) {
		if ( !Q_stricmp( id, voiceChatList->voiceChats[i].id ) ) {
			rnd = random() * voiceChatList->voiceChats[i].numSounds;
			*snd = voiceChatList->voiceChats[i].sounds[rnd];
			*chat = voiceChatList->voiceChats[i].chats[rnd];
			return qtrue;
		}
	}
	return qfalse;
}

/*
=================
CG_VoiceChatListForClient
=================
*/
voiceChatList_t *CG_VoiceChatListForClient( int clientNum ) {
	clientInfo_t *ci;
	int voiceChatNum, i, j, k, gender;
	char filename[MAX_QPATH], headModelName[MAX_QPATH];

	if ( clientNum < 0 || clientNum >= MAX_CLIENTS ) {
		clientNum = 0;
	}
	ci = &cgs.clientinfo[ clientNum ];

	for ( k = 0; k < 2; k++ ) {
		if ( k == 0 ) {
			if (ci->headModelName[0] == '*') {
				Com_sprintf( headModelName, sizeof(headModelName), "%s/%s", ci->headModelName+1, ci->headSkinName );
			}
			else {
				Com_sprintf( headModelName, sizeof(headModelName), "%s/%s", ci->headModelName, ci->headSkinName );
			}
		}
		else {
			if (ci->headModelName[0] == '*') {
				Com_sprintf( headModelName, sizeof(headModelName), "%s", ci->headModelName+1 );
			}
			else {
				Com_sprintf( headModelName, sizeof(headModelName), "%s", ci->headModelName );
			}
		}
		// find the voice file for the head model the client uses
		for ( i = 0; i < MAX_HEADMODELS; i++ ) {
			if (!Q_stricmp(headModelVoiceChat[i].headmodel, headModelName)) {
				break;
			}
		}
		if (i < MAX_HEADMODELS) {
			return &voiceChatLists[headModelVoiceChat[i].voiceChatNum];
		}
		// find a <headmodelname>.vc file
		for ( i = 0; i < MAX_HEADMODELS; i++ ) {
			if (!strlen(headModelVoiceChat[i].headmodel)) {
				Com_sprintf(filename, sizeof(filename), "scripts/%s.vc", headModelName);
				voiceChatNum = CG_HeadModelVoiceChats(filename);
				if (voiceChatNum == -1)
					break;
				Com_sprintf(headModelVoiceChat[i].headmodel, sizeof ( headModelVoiceChat[i].headmodel ),
							"%s", headModelName);
				headModelVoiceChat[i].voiceChatNum = voiceChatNum;
				return &voiceChatLists[headModelVoiceChat[i].voiceChatNum];
			}
		}
	}
	gender = ci->gender;
	for (k = 0; k < 2; k++) {
		// just pick the first with the right gender
		for ( i = 0; i < MAX_VOICEFILES; i++ ) {
			if (strlen(voiceChatLists[i].name)) {
				if (voiceChatLists[i].gender == gender) {
					// store this head model with voice chat for future reference
					for ( j = 0; j < MAX_HEADMODELS; j++ ) {
						if (!strlen(headModelVoiceChat[j].headmodel)) {
							Com_sprintf(headModelVoiceChat[j].headmodel, sizeof ( headModelVoiceChat[j].headmodel ),
									"%s", headModelName);
							headModelVoiceChat[j].voiceChatNum = i;
							break;
						}
					}
					return &voiceChatLists[i];
				}
			}
		}
		// fall back to male gender because we don't have neuter in the mission pack
		if (gender == GENDER_MALE)
			break;
		gender = GENDER_MALE;
	}
	// store this head model with voice chat for future reference
	for ( j = 0; j < MAX_HEADMODELS; j++ ) {
		if (!strlen(headModelVoiceChat[j].headmodel)) {
			Com_sprintf(headModelVoiceChat[j].headmodel, sizeof ( headModelVoiceChat[j].headmodel ),
					"%s", headModelName);
			headModelVoiceChat[j].voiceChatNum = 0;
			break;
		}
	}
	// just return the first voice chat list
	return &voiceChatLists[0];
}

#define MAX_VOICECHATBUFFER		32

typedef struct bufferedVoiceChat_s
{
	int clientNum;
	sfxHandle_t snd;
	int voiceOnly;
	char cmd[MAX_RAT_SAY_TEXT];
	char message[MAX_RAT_SAY_TEXT];
} bufferedVoiceChat_t;

bufferedVoiceChat_t voiceChatBuffer[MAX_VOICECHATBUFFER];

/*
=================
CG_PlayVoiceChat
=================
*/
void CG_PlayVoiceChat( bufferedVoiceChat_t *vchat ) {
#ifdef MISSIONPACK
	// if we are going into the intermission, don't start any voices
	if ( cg.intermissionStarted ) {
		return;
	}

	if ( !cg_noVoiceChats.integer ) {
		trap_S_StartLocalSound( vchat->snd, CHAN_VOICE);
		if (vchat->clientNum != cg.snap->ps.clientNum) {
			int orderTask = CG_ValidOrder(vchat->cmd);
			if (orderTask > 0) {
				cgs.acceptOrderTime = cg.time + 5000;
				Q_strncpyz(cgs.acceptVoice, vchat->cmd, sizeof(cgs.acceptVoice));
				cgs.acceptTask = orderTask;
				cgs.acceptLeader = vchat->clientNum;
			}
			// see if this was an order
			CG_ShowResponseHead();
		}
	}
	if (!vchat->voiceOnly && !cg_noVoiceText.integer) {
		CG_AddToTeamChat( vchat->message );
		CG_Printf( "%s\n", vchat->message );
	}
	voiceChatBuffer[cg.voiceChatBufferOut].snd = 0;
#endif
}

/*
=====================
CG_PlayBufferedVoieChats
=====================
*/
void CG_PlayBufferedVoiceChats( void ) {
#ifdef MISSIONPACK
	if ( cg.voiceChatTime < cg.time ) {
		if (cg.voiceChatBufferOut != cg.voiceChatBufferIn && voiceChatBuffer[cg.voiceChatBufferOut].snd) {
			//
			CG_PlayVoiceChat(&voiceChatBuffer[cg.voiceChatBufferOut]);
			//
			cg.voiceChatBufferOut = (cg.voiceChatBufferOut + 1) % MAX_VOICECHATBUFFER;
			cg.voiceChatTime = cg.time + 1000;
		}
	}
#endif
}

/*
=====================
CG_AddBufferedVoiceChat
=====================
*/
void CG_AddBufferedVoiceChat( bufferedVoiceChat_t *vchat ) {
#ifdef MISSIONPACK
	// if we are going into the intermission, don't start any voices
	if ( cg.intermissionStarted ) {
		return;
	}

	memcpy(&voiceChatBuffer[cg.voiceChatBufferIn], vchat, sizeof(bufferedVoiceChat_t));
	cg.voiceChatBufferIn = (cg.voiceChatBufferIn + 1) % MAX_VOICECHATBUFFER;
	if (cg.voiceChatBufferIn == cg.voiceChatBufferOut) {
		CG_PlayVoiceChat( &voiceChatBuffer[cg.voiceChatBufferOut] );
		cg.voiceChatBufferOut++;
	}
#endif
}

/*
=================
CG_VoiceChatLocal
=================
*/
void CG_VoiceChatLocal( int mode, qboolean voiceOnly, int clientNum, int color, const char *cmd ) {
#ifdef MISSIONPACK
	char *chat;
	voiceChatList_t *voiceChatList;
	clientInfo_t *ci;
	sfxHandle_t snd;
	bufferedVoiceChat_t vchat;

	// if we are going into the intermission, don't start any voices
	if ( cg.intermissionStarted ) {
		return;
	}

	if ( clientNum < 0 || clientNum >= MAX_CLIENTS ) {
		clientNum = 0;
	}
	ci = &cgs.clientinfo[ clientNum ];

	cgs.currentVoiceClient = clientNum;

	voiceChatList = CG_VoiceChatListForClient( clientNum );

	if ( CG_GetVoiceChat( voiceChatList, cmd, &snd, &chat ) ) {
		//
		if ( mode == SAY_TEAM || !cg_teamChatsOnly.integer ) {
			vchat.clientNum = clientNum;
			vchat.snd = snd;
			vchat.voiceOnly = voiceOnly;
			Q_strncpyz(vchat.cmd, cmd, sizeof(vchat.cmd));
			if ( mode == SAY_TELL ) {
				Com_sprintf(vchat.message, sizeof(vchat.message), "[%s]: %c%c%s", ci->ovaPlainName, Q_COLOR_ESCAPE, color, chat);
			}
			else if ( mode == SAY_TEAM ) {
				Com_sprintf(vchat.message, sizeof(vchat.message), "(%s): %c%c%s", ci->ovaPlainName, Q_COLOR_ESCAPE, color, chat);
			}
			else {
				Com_sprintf(vchat.message, sizeof(vchat.message), "%s: %c%c%s", ci->ovaPlainName, Q_COLOR_ESCAPE, color, chat);
			}
			CG_AddBufferedVoiceChat(&vchat);
		}
	}
#endif
}

/*
=================
CG_VoiceChat
=================
*/
void CG_VoiceChat( int mode ) {
#ifdef MISSIONPACK
	const char *cmd;
	int clientNum, color;
	qboolean voiceOnly;

	voiceOnly = atoi(CG_Argv(1));
	clientNum = atoi(CG_Argv(2));
	color = atoi(CG_Argv(3));
	cmd = CG_Argv(4);

	if (cg_taunts.integer != 0) {
		if (!strcmp(cmd, VOICECHAT_KILLINSULT)  || !strcmp(cmd, VOICECHAT_TAUNT) || \
			!strcmp(cmd, VOICECHAT_DEATHINSULT) || !strcmp(cmd, VOICECHAT_KILLGAUNTLET) || \
			!strcmp(cmd, VOICECHAT_PRAISE)) {
			return;
		}
	}

	CG_VoiceChatLocal( mode, voiceOnly, clientNum, color, cmd );
#endif
}

#define MAX_TAUNTFILESIZE	16384
#define MAX_TAUNTS		128

struct taunt_s
{
	char id[64];
	sfxHandle_t sound;
};

struct tauntList_s 
{
	int numTaunts;
	struct taunt_s taunts[MAX_TAUNTS];
};

struct tauntList_s tauntList;

void CG_LoadTaunts(void) {
	int	len;
	fileHandle_t f;
	char buf[MAX_TAUNTFILESIZE];
	char **p, *ptr;
	char *token;
	sfxHandle_t sound;

	memset(&tauntList, 0, sizeof(tauntList));

	len = trap_FS_FOpenFile( "sound/taunts/tauntlist.cfg", &f, FS_READ );
	if ( !f ) {
		return;
	}
	if ( len >= MAX_TAUNTFILESIZE ) {
		trap_Print( va( S_COLOR_RED "taunt file too large: is %i, max allowed is %i\n", len, MAX_TAUNTFILESIZE ) );
		trap_FS_FCloseFile( f );
		return;
	}

	trap_FS_Read( buf, len, f );
	buf[len] = 0;
	trap_FS_FCloseFile( f );

	ptr = buf;
	p = &ptr;

	for (tauntList.numTaunts = 0; tauntList.numTaunts < MAX_TAUNTS; tauntList.numTaunts++) {
		token = COM_ParseExt(p, qtrue);
		if (!token || token[0] == 0) {
			return;
		}
		Com_sprintf(tauntList.taunts[tauntList.numTaunts].id, sizeof( tauntList.taunts[tauntList.numTaunts].id ), "%s", token);
		token = COM_ParseExt(p, qtrue);
		if (Q_stricmp(token, "{")) {
			trap_Print( va( S_COLOR_RED "expected { found %s in taunt file\n", token ) );
			return;
		}

		token = COM_ParseExt(p, qtrue);
		if (!token || token[0] == 0) {
			return;
		}
		if (!Q_stricmp(token, "}"))
			break;
		sound = trap_S_RegisterSound( token, qtrue );
		tauntList.taunts[tauntList.numTaunts].sound = sound;
		token = COM_ParseExt(p, qtrue);
		if (!token || token[0] == 0) {
			return;
		}
	}
}

void CG_PlayTaunt(int clientNum, const char *id) {
	int i;

	if (!(cg_taunts.integer || cgs.ratFlags & RAT_FORCETAUNTS)) {
		return;
	}

	for (i = 0; i < tauntList.numTaunts; ++i) {
		if (!Q_stricmp(tauntList.taunts[i].id, id)) {
			trap_S_StartSound (NULL, clientNum, CHAN_VOICE, tauntList.taunts[i].sound );
			return;
		}
	}
}

void CG_PrintTaunts( void ) {
	int i;

	CG_Printf("List of taunts:\n");
	for (i = 0; i < tauntList.numTaunts; ++i) {
		CG_Printf(" %s\n", tauntList.taunts[i].id);
	}
}

/*
=================
CG_RemoveChatEscapeChar
=================
*/
/* Older servers sent a colored player prefix. Clear only the name segment
 * and preserve the chat message's palette colors. */
static void CG_StaticPlayerChat(char *text) {
    char *write = text;
    const char *read = text;
    char *boundary = strchr(text, OVA_NAME_BOUNDARY);

    if (boundary) {
        *boundary = 0;
        OVA_PlainPlayerName(text, boundary - text + 1, text);
        write += strlen(text);
        read = boundary + 1;
    }
    while (*read) {
        int token = *read == '^' ? OVA_NameToken(read, NULL) : 0;
        if (token && (read[1] < '0' || read[1] > '9')) {
            /* Keep a literal caret before a removed token from binding to the
             * next character. N has no effect on the remaining palette ink. */
            if (write > text && write[-1] == '^') {
                *write++ = '^';
                *write++ = 'N';
            }
            read += token;
            continue;
        }
        if (token) *write++ = *read++;
        *write++ = *read++;
    }
    *write = 0;
}

static void CG_PlayerChat(qboolean team, char *text) {
    CG_StaticPlayerChat(text);
    if (team) CG_AddToTeamChat(text);
    CG_PrintfChat(team, "%s\n", text);
}

static void CG_RemoveChatEscapeChar( char *text ) {
	int i, l;

	l = 0;
	for ( i = 0; text[i]; i++ ) {
		if (text[i] == '\x19')
			continue;
		text[l++] = text[i];
	}
	text[l] = '\0';
}


/*
=================
CG_ServerCommand

The string has been tokenized and can be retrieved with
Cmd_Argc() / Cmd_Argv()
=================
*/
#include "ova_runtime119_round_cues.inc"
#include "ova_runtime119_client_queue.inc"
#include "ova_runtime119_client_round_mvp.inc"
#include "ova_runtime119_client_notices.inc"
#include "ova_runtime119_client_match_mvp.inc"
#include "ova_beta090_mvp_weapons.inc"
#include "ova_beta090_mvp_pose_client.inc"

#include "../../../code/qcommon/ova_replay.h"

sfxHandle_t CG_ReplayCueSound( int cue, int kind ) {
	if ( kind == OVA_REPLAY_AUDIO_AWARD ) {
		return (unsigned)cue < EAWARD_NUM_AWARDS ? cgs.media.eaward_sounds[cue] : 0;
	}
	if ( kind == OVA_REPLAY_AUDIO_BASIC ) {
		switch ( cue ) {
		case 0: return cgs.media.captureAwardSound;
		case 1: return cgs.media.impressiveSound;
		case 2: return cgs.altExcellent ? -1 : cgs.media.excellentSound;
		case 3: return cgs.media.humiliationSound;
		case 4: return cgs.media.defendSound;
		case 5: return cgs.media.assistSound;
		default: return 0;
		}
	}
	if ( kind != OVA_REPLAY_AUDIO_ROUND || !OVA_ENABLED(OVA_MOD_CUES) ) return 0;
	switch ( cue ) {
	case 0: return cgs.media.countFightSound;
	case 1: return cgs.media.count1Sound;
	case 2: return cgs.media.count2Sound;
	case 3: return cgs.media.count3Sound;
	case 10: return cgs.media.countPrepareSound;
	case OVA_REPLAY_MATCH_END_CUE: return cgs.media.ovaMatchEndSound;
	default: return 0;
	}
}

static void CG_ReplayPlayRoundCue( void ) {
	static const char prefix[] = "ova_replay_cue ";
	const char *recorded = CG_ConfigString( CS_OVA_REPLAY_CUE );
	const int previous = cg.replayCueTime;
	char fields[24], *cueText;
	int stamp, cue;
	sfxHandle_t sound;

	cg.replayCueTime = cg.time;
	if ( previous >= cg.time || Q_strncmp( recorded, prefix, sizeof(prefix) - 1 ) ) return;
	Q_strncpyz( fields, recorded + sizeof(prefix) - 1, sizeof(fields) );
	cueText = strchr( fields, ' ' );
	if ( !cueText ) return;
	*cueText++ = '\0';
	if ( !OVA_MvpInteger( fields, &stamp ) || !OVA_MvpInteger( cueText, &cue ) ||
		stamp <= previous || stamp > cg.time || cg.time - stamp > 125 ) return;

	sound = CG_ReplayCueSound( cue, OVA_REPLAY_AUDIO_ROUND );
	if ( sound ) {
		trap_S_StartLocalSound( sound, CHAN_ANNOUNCER );
		if ( cg_debugEvents.integer )
			CG_Printf( "OVA_REPLAY_CUE_PLAY cue=%i time=%i\n", cue, stamp );
	}
}

void CG_ReplayRoundPresentation( void ) {
	const char *recorded;
	char state[24], *number;
	int deadline, display;

	cgs.ovaRoundCountdownEnd = cgs.ovaRoundFightEnd = cgs.ovaRoundNumberCue = 0;
	if ( cgs.gametype != GT_ELIMINATION ) return;
	if ( !cg.replayAudioManaged ) CG_ReplayPlayRoundCue();
	recorded = CG_ConfigString( CS_OVA_REPLAY_ROUND );
	if ( !*recorded ) recorded = CG_ConfigString( CS_OVA_REPLAY_LEGACY_ROUND );
	Q_strncpyz( state, recorded, sizeof(state) );
	number = strchr( state, ' ' );
	if ( !number ) return;
	*number++ = '\0';
	if ( !OVA_MvpInteger( state, &deadline ) || !OVA_MvpInteger( number, &display ) ||
		deadline <= 0 || display > 4 ) return;
	if ( display > 0 && deadline > cg.time && deadline - cg.time <= 30000 ) {
		int second = (deadline - cg.time + 999) / 1000;
		cgs.ovaRoundCountdownEnd = deadline;
		if ( second < display ) cgs.ovaRoundNumberCue = second;
	} else if ( !display && deadline <= cg.time && cg.time - deadline < 1000 && deadline <= INT_MAX - 1000 ) {
		cgs.ovaRoundFightEnd = deadline + 1000;
	}
}
#include "ova_runtime119_score_stats.inc"
#include "ova_runtime119_recording.inc"
#include "ova_rx097_identity.inc"

#include "../game/ova_admin_sanctions.h"
#include "../game/ova_admin_settings.h"
#include "../game/ova_client_identity.h"

static void CG_AdminBanPage(void) {
    char command[MAX_STRING_CHARS] = "ui_ova_admin_bans";
    int i, argc = trap_Argc();

    if (cg.demoPlayback || argc < 5 || argc > 5 + 3 * OVA_ADMIN_BAN_PAGE_SIZE) return;
    for (i = 1; i < argc; ++i) {
        const char *token = CG_Argv(i), *ch;
        unsigned int limit = (i >= 5 && (i - 5) % 3 == 2) ? 2 * OVA_ADMIN_BAN_NAME_BYTES : 21;
        if (!*token || strlen(token) > limit) return;
        for (ch = token; *ch; ++ch) {
            if (!strchr("0123456789abcdef:", *ch)) return;
        }
        if (strlen(command) + strlen(token) + 3 > sizeof(command)) return;
        Q_strcat(command, sizeof(command), " ");
        Q_strcat(command, sizeof(command), token);
    }
    Q_strcat(command, sizeof(command), "\n");
    trap_SendConsoleCommand(command);
}

#include "../qcommon/ova_admin_password.h"

static void CG_ServerCommand( void ) {
	const char	*cmd;
	char		text[MAX_CHAT_TEXT];

	cmd = CG_Argv(0);
    if (!strcmp(cmd, "ova_admin_password")) {
        unsigned int request;
        const char *scan = CG_Argv(1);
        if (!cg.demoPlayback && trap_Argc() == 3 && OVA_BotUnsigned(&scan, &request) && !*scan && request) {
            const char *nonce = CG_Argv(2);
            if (OVA_AdminHexToken(nonce, OVA_ADMIN_NONCE_BYTES))
                trap_SendConsoleCommand(va("ui_ova_admin_password %u %s\n", request, nonce));
        }
        return;
    }
    if (!strcmp(cmd, "ova_admin_access")) {
        unsigned int request;
        const char *scan = CG_Argv(1);
        if (!cg.demoPlayback && trap_Argc() == 3 && OVA_BotUnsigned(&scan, &request) && !*scan && request) {
            const char *access = CG_Argv(2);
            if (access[0] >= '0' && access[0] <= '2' && !access[1])
                trap_SendConsoleCommand(va("ui_ova_admin_access %u %s\n", request, access));
        }
        return;
    }
    if (!strcmp(cmd, "ova_admin_setting")) {
        unsigned int request, index;
        const char *scan = CG_Argv(1);
        if (cg.demoPlayback || trap_Argc() != 4 ||
            !OVA_BotUnsigned(&scan, &request) || *scan || !request) return;
        scan = CG_Argv(2);
        if (!OVA_BotUnsigned(&scan, &index) || *scan || index >= OVA_ADMIN_SETTING_COUNT) return;
        scan = CG_Argv(3);
        if (OVA_AdminSettingValueToken(scan) || !strcmp(scan, "-"))
            trap_SendConsoleCommand(va("ui_ova_admin_setting %u %u %s\n", request, index, scan));
        return;
    }
    if (!strcmp(cmd, "ova_admin_bans")) {
        CG_AdminBanPage();
        return;
    }
    if(!strcmp(cmd,"ova_identity")){OVA097_IdentityCommand();return;}
    if(cgs.gametype==GT_RACE && !strcmp(cmd,"ova_raceplayers")) {
        int i,j,n=(trap_Argc()-1)/2,client,best,clients[8],times[8];
        if(n>8 || trap_Argc()!=1+2*n)return;
        for(i=0;i<n;i++) {
            if(!OVA_MvpInteger(CG_Argv(1+2*i),&client) || client>=MAX_CLIENTS ||
               !OVA_MvpInteger(CG_Argv(2+2*i),&best) || best>86400000)return;
            for(j=0;j<i;j++)if(clients[j]==client)return;
            clients[i]=client;times[i]=best;
        }
        memcpy(cg.ovaRacePlayers,clients,n*sizeof(int));
        memcpy(cg.ovaRacePlayerBest,times,n*sizeof(int));
        cg.ovaRacePlayerCount=n;return;
    }
    if(cgs.gametype==GT_RACE && !strcmp(cmd,"ova_racetop")) {
        int n,route;
        if(trap_Argc()!=3 || !OVA_MvpInteger(CG_Argv(2),&n) || n>8 ||
           !OVA_MvpInteger(CG_Argv(1),&route) || route>=128)return;
        cg.ovaRaceTopCount=0;memset(cg.ovaRaceTopNames,0,sizeof(cg.ovaRaceTopNames));
        memset(cg.ovaRaceTopTime,0,sizeof(cg.ovaRaceTopTime));
        cg.ovaRaceTopCount=n;cg.ovaRaceTopRoute=route;return;
    }
    if(cgs.gametype==GT_RACE && !strcmp(cmd,"ova_racetoprow")) {
        int row,time,i,hi,lo;char hex[OVA_NAME_PLAIN_CAPACITY*2],name[OVA_NAME_PLAIN_CAPACITY];
        if(trap_Argc()!=4 || !OVA_MvpInteger(CG_Argv(1),&row) || row>=cg.ovaRaceTopCount ||
           cg.ovaRaceTopTime[row] || !OVA_MvpInteger(CG_Argv(2),&time) || time<1 ||
           time>86400000 || strlen(CG_Argv(3))>=sizeof(hex))return;
        Q_strncpyz(hex,CG_Argv(3),sizeof(hex));
        if(!*hex || strlen(hex)%2 || strlen(hex)>(OVA_NAME_PLAIN_CAPACITY-1)*2)return;
        for(i=0;hex[i*2];i++) {
            hi=hex[i*2];lo=hex[i*2+1];
            hi=hi>='0' && hi<='9'?hi-'0':hi>='a' && hi<='f'?hi-'a'+10:-1;
            lo=lo>='0' && lo<='9'?lo-'0':lo>='a' && lo<='f'?lo-'a'+10:-1;
            if(hi<0 || lo<0 || (hi*16+lo)<32 || (hi*16+lo)==127)return;
            name[i]=(char)(hi*16+lo);
        }
        name[i]=0;OVA_TextPlain(cg.ovaRaceTopNames[row],sizeof(cg.ovaRaceTopNames[row]),name);cg.ovaRaceTopTime[row]=time;return;
    }
    if(!strcmp(cmd,"ova_race")) {
        int oldActive=cg.ovaRaceActive,oldStart=cg.ovaRaceStart,oldNext=cg.ovaRaceNext;
        cg.ovaRaceValid=atoi(CG_Argv(1));cg.ovaRaceActive=atoi(CG_Argv(2));
        cg.ovaRaceStart=atoi(CG_Argv(3));cg.ovaRaceTime=atoi(CG_Argv(4));
        cg.ovaRaceBest=atoi(CG_Argv(5));cg.ovaRaceNext=atoi(CG_Argv(6));
        CG_OVA_RaceVisualProgress(trap_Argc()>7?atoi(CG_Argv(7)):0);
        /* Existing reliable state updates, no new server sound event. Initial
         * PB/reconnect reports and duplicate notifications remain silent. */
        if(cgs.gametype==GT_RACE && cg.ovaRaceValid && cg.snap &&
           !(cg.snap->ps.pm_flags&PMF_FOLLOW) && cg.snap->ps.pm_type!=PM_SPECTATOR) {
            if(!cg.ovaRaceActive && cg.ovaRaceTime>0 && cg.ovaRaceStart>0 &&
               ((oldActive && oldStart==cg.ovaRaceStart) || oldStart!=cg.ovaRaceStart))
                trap_S_StartLocalSound(cgs.media.ovaRaceFinishSound,CHAN_LOCAL_SOUND);
            else if(cg.ovaRaceActive && ((!oldActive || oldStart!=cg.ovaRaceStart) || cg.ovaRaceNext>oldNext))
                trap_S_StartLocalSound(cgs.media.ovaRaceCheckpointSound,CHAN_LOCAL_SOUND);
        }
        return;
    }
    if(!strcmp(cmd,"ova_matchabort")){if(cgs.gametype==GT_ELIMINATION){cg.ovaAccuracyValid=qfalse;OVA_CancelRoundCues();OVA_ResetMvpPresentation();OVA_InitClientRecording();}return;}
    if(!strcmp(cmd,"ova_visualround")){OVA_SetVisualRound(atoi(CG_Argv(1)),atoi(CG_Argv(2)));return;}
    if(!strcmp(cmd,"ova_gauntlet_clean")){
        int owner=atoi(CG_Argv(1));
        if(owner>=0 && owner<MAX_CLIENTS) {
            cg.ovaGauntletStain[owner]=0;
            memset(cg.muzzleBlood[owner],0,sizeof(cg.muzzleBlood[owner]));
            cg.ovaGauntletSpawn[owner]=atoi(CG_Argv(2));
            if(cg_debugEvents.integer) CG_Printf("OVA GAUNTLET CLEAN owner=%i spawn=%i\n",owner,cg.ovaGauntletSpawn[owner]);
        }
        return;
    }
    /* No private statistics-to-UI command. */
    if(!strcmp(cmd,"ova_roundcue")){OVA_RoundCueCommand();return;}
    if(!strcmp(cmd,"ova_queue")){OVA_QueueCommand();return;}
    if(!strcmp(cmd,"ova_roundmvp")){OVA_RoundMvpCommand();return;}
    if(!strcmp(cmd,"ova_arenaround")){OVA_ArenaRoundCommand();return;}
    if(!strcmp(cmd,"ova_arenabest")){OVA_ArenaBestCommand();return;}
    if(!strcmp(cmd,"ova_notice")){OVA_ViewNoticeCommand();return;}
    if(!strcmp(cmd,"ova_overtime")){OVA_OvertimeCommand();return;}
    if(!strcmp(cmd,"ova_flawless")){OVA_FlawlessCommand();return;}
    if(!strcmp(cmd,"ova_balancepair")){OVA_BalancePairCommand();return;}
    if(!strcmp(cmd,"ova_mvppose") || !strcmp(cmd,"ova_mvppose2") || !strcmp(cmd,"ova_mvpsound")){OVA_MvpPoseCommand();return;}
    if(!strcmp(cmd,"ova_mvpweapons")){OVA_MvpWeaponsCommand();return;}
    if(!strcmp(cmd,"ova_roundweapons")){OVA_RoundWeaponsCommand();return;}
    if(!strcmp(cmd,"ova_matchmvp")){OVA_MatchMvpCommand();return;}
    if(!strcmp(cmd,"ova_stats") || !strcmp(cmd,"ova_stats2")){OVA_ScoreStatsCommand();return;}
    if(!strcmp(cmd,"ova_matchrecord")){OVA_RecordCommand();return;}
    if(!strcmp(cmd,"ova_topbegin")){OVA_TopBeginCommand();return;}
    if(!strcmp(cmd,"ova_toprow")){OVA_TopRowCommand();return;}
    if(!strcmp(cmd,"ova_topend")){OVA_TopEndCommand();return;}
    if(!strcmp(cmd,"ova_rankcard")){OVA_RankCardCommand();return;}
    if(!strcmp(cmd,"ova_funlist")) { OVA_ListLocalFunSounds();return; }
    if(!strcmp(cmd,"ova_funsound")) { OVA_PlayFunSound();return; }
	if ( !strcmp( cmd, "ovahud" ) ) {
		OVA_ParseHudState();
		return;
	}
	if ( !strcmp( cmd, "ovars" ) ) {
		OVA_ParseRoundStats();
		return;
	}

	if ( !cmd[0] ) {
		// server claimed the command
		return;
	}

	if ( !strcmp( cmd, "ova_mapgen" ) ) {
		const char *state = CG_Argv(1);
		const qboolean working = !strcmp(state, "working");
		const qboolean result = !strcmp(state, "result");

		if (!cg.demoPlayback && (working || result)) {
			Q_strncpyz(cg.mapGenerationNotice, CG_Argv(2), sizeof(cg.mapGenerationNotice));
			cg.mapGenerationWorking = working;
			cg.mapGenerationNoticeUntil = working ? 0 : cg.time + 7000;
		}
		return;
	}

	if ( !strcmp( cmd, "cp" ) ) {
		//CG_CenterPrint( CG_Argv(1), SCREEN_HEIGHT * 0.30, BIGCHAR_WIDTH );
		CG_CenterPrint( CG_Argv(1), SCREEN_HEIGHT * 0.30, CENTERPRINT_WIDTH );
		return;
	}

	if ( !strcmp( cmd, "cs" ) ) {
		CG_ConfigStringModified();
		return;
	}
	if ( cg.replayPlayback && !strcmp( cmd, "ova_replay_config" ) ) {
		CG_ReplaySyncConfigStrings();
		return;
	}

	if ( !strcmp( cmd, "print" ) ) {
		CG_Printf( "%s", CG_Argv(1) );
#ifdef MISSIONPACK
		cmd = CG_Argv(1);			// yes, this is obviously a hack, but so is the way we hear about
									// votes passing or failing
		if ( !Q_stricmp( cmd, "vote failed.\n" ) || !Q_stricmp( cmd, "team vote failed.\n" )) {
			trap_S_StartLocalSound( cgs.media.voteFailed, CHAN_ANNOUNCER );
		} else if ( !Q_stricmp( cmd, "vote passed.\n" ) || !Q_stricmp( cmd, "team vote passed.\n" ) ) {
			trap_S_StartLocalSound( cgs.media.votePassed, CHAN_ANNOUNCER );
		}
#endif
		return;
	}

    if(!strcmp(cmd,"ova_communication")) {
        char bits[MAX_CLIENTS+2];int enabled,i;
        if(trap_Argc()!=3)return;
        if(!strcmp(CG_Argv(1),"0"))enabled=0;
        else if(!strcmp(CG_Argv(1),"1"))enabled=1;
        else return;
        Q_strncpyz(bits,CG_Argv(2),sizeof(bits));
        if(strlen(bits)!=MAX_CLIENTS)return;
        for(i=0;i<MAX_CLIENTS;i++)if(bits[i]!='0' && bits[i]!='1')return;
        trap_Cvar_Set("cg_ovaMutedPlayers",bits);
        trap_Cvar_Set("cg_ovaFunSounds",enabled?"1":"0");return;
    }
	if ( !strcmp( cmd, "printChat" ) ) {
        const char *text=CG_Argv(1);int lines=0;
        /* Help is still available in the scrollback, without entering either
         * chat queue or the native console's on-screen notification overlay. */
        if(!Q_stricmpn(text,"=== OPENVAMPARENA COMMANDS ===",29)) {
            trap_Print(va("[skipnotify]%s",text));return;
        }
        CG_PrintfChat(qfalse,"%s",text);
        if(!Q_stricmpn(text,"=== OPENVAMPARENA COMMANDS ===",29))lines=13;
        else if(!Q_stricmpn(text,"=== OVA AWARDS & RECORDS ===",27))lines=18;
        else if(!Q_stricmpn(text,"Awards: ",8) && strstr(text," | page "))lines=18;
        if(lines) {
            cgs.chat.ovaHelpAt=cgs.commonConsole.ovaHelpAt=cg.time;
            cgs.chat.ovaHelpLines=cgs.commonConsole.ovaHelpLines=lines;
        }
		return;
	}

	if ( !strcmp( cmd, "chat" ) ) {
		if (!cg_chat.integer) {
			return;
		}
		if ( !cg_teamChatsOnly.integer ) {
                        if( cg_chatBeep.integer )
                                trap_S_StartLocalSound( cgs.media.talkSound, CHAN_LOCAL_SOUND );
			Q_strncpyz( text, CG_Argv(1), MAX_CHAT_TEXT );
			CG_RemoveChatEscapeChar( text );
			CG_PlayerChat(qfalse, text);
		}
		return;
	}

	if ( !strcmp( cmd, "tchat" ) ) {
		if (!cg_chat.integer) {
			return;
		}
                if( cg_teamChatBeep.integer )
                        trap_S_StartLocalSound( cgs.media.teamTalkSound, CHAN_LOCAL_SOUND );
		Q_strncpyz( text, CG_Argv(1), MAX_CHAT_TEXT );
		CG_RemoveChatEscapeChar( text );
		CG_PlayerChat(qtrue, text);
		return;
	}
	if ( !strcmp( cmd, "vchat" ) ) {
		if (!cg_chat.integer) {
			return;
		}
		CG_VoiceChat( SAY_ALL );
		return;
	}

	if ( !strcmp( cmd, "vtchat" ) ) {
		if (!cg_chat.integer) {
			return;
		}
		CG_VoiceChat( SAY_TEAM );
		return;
	}

	if ( !strcmp( cmd, "vtell" ) ) {
		if (!cg_chat.integer) {
			return;
		}
		CG_VoiceChat( SAY_TELL );
		return;
	}

	if ( !strcmp( cmd, "scores" ) ) {
		CG_ParseScores();
		return;
	}

	if ( !strcmp( cmd, "ratscores" ) ) {
		CG_ParseRatScores();
		return;
	}

	if ( !strcmp( cmd, "ratscores1" ) ) {
		CG_ParseRatScores1();
		return;
	}

	if ( !strcmp( cmd, "ratscores2" ) ) {
		CG_ParseRatScores2();
		return;
	}

	if ( !strcmp( cmd, "ratscores3" ) ) {
		CG_ParseRatScores3();
		return;
	}

	if ( !strcmp( cmd, "ratscores4" ) ) {
		CG_ParseRatScores4();
		return;
	}

	if ( !strcmp( cmd, "ratscores5" ) ) {
		CG_ParseRatScores5();
		return;
	}

	if ( !strcmp( cmd, "duelstats" ) ) {
		CG_ParseDuelStats();
		return;
	}

	if ( !strcmp( cmd, "timeout" ) ) {
		CG_ParseTimeout();
		return;
	}

	if ( !strcmp( cmd, "overtime" ) ) {
		CG_ParseOvertime();
		return;
	}


    if (!strcmp(cmd, "ova_acc3")) {
        CG_ParseAccuracyWindows();
        return;
    }

        if ( !strcmp( cmd, "accs" ) ) {
                CG_ParseAccuracy();
                return;
        }


	if ( !strcmp( cmd, "ddtaken" ) ) {
		CG_ParseDDtimetaken();
		return;
	}

	if ( !strcmp( cmd, "dompointnames" ) ) {
		CG_ParseDomPointNames();
		return;
	}

	if ( !strcmp( cmd, "domStatus" ) ) {
		CG_ParseDomStatus();
		return;
	}

	if ( !strcmp( cmd, "elimination" ) ) {
		CG_ParseElimination();
		return;
	}

	if ( !strcmp( cmd, "mappage" ) || !strcmp( cmd, "mappagel" ) ) {
		CG_ParseMappage();
		return;
	}

	if ( !strcmp( cmd, "nextmapvotes" ) ) {
		CG_ParseNextMapVotes();
		return;
	}

	if ( !strcmp( cmd, "nextmapvote" ) ) {
		CG_ParseNextMapVote();
		return;
	}

	if ( !strcmp( cmd, "attackingteam" ) ) {
		CG_ParseAttackingTeam();
		return;
	}

	if ( !strcmp( cmd, "tplayerCounts" ) ) {
		CG_ParseTeamPlayerCounts();
		return;
	}

	if ( !strcmp( cmd, "tinfo" ) ) {
		CG_ParseTeamInfo();
		return;
	}


	if ( !strcmp( cmd, "map_restart" ) ) {
		CG_MapRestart();
		return;
	}

	if ( Q_stricmp (cmd, "remapShader") == 0 )
	{
		if (trap_Argc() == 4)
		{
			char shader1[MAX_QPATH];
			char shader2[MAX_QPATH];
			char shader3[MAX_QPATH];

			Q_strncpyz(shader1, CG_Argv(1), sizeof(shader1));
			Q_strncpyz(shader2, CG_Argv(2), sizeof(shader2));
			Q_strncpyz(shader3, CG_Argv(3), sizeof(shader3));

			trap_R_RemapShader(shader1, shader2, shader3);
		}
		
		return;
	}

	// loaddeferred can be both a servercmd and a consolecmd
	if ( !strcmp( cmd, "loaddefered" ) ) {	// FIXME: spelled wrong, but not changing for demo
		CG_LoadDeferredPlayers();
		return;
	}

	// clientLevelShot is sent before taking a special screenshot for
	// the menu system during development
	if ( !strcmp( cmd, "clientLevelShot" ) ) {
		cg.levelShot = qtrue;
		return;
	}

	// challenge completed is determened by the server. A client should consider this message valid:
	if ( !strcmp( cmd, "ch" ) ) {
		CG_ParseChallenge();
		return;
	}
        
        if ( !strcmp (cmd, "oh") ) {
            CG_ParseObeliskHealth();
            return;
        }

	if ( !strcmp ( cmd, "readyMask" ) ) {
		CG_ParseReadyMask();
		return;
	}

        if ( !strcmp( cmd, "respawn" ) ) {
		CG_ParseRespawnTime();
		return;
	}

        if ( !strcmp( cmd, "spawnPoints" ) ) {
		/* Existing servers can still send this legacy warmup overlay data. */
		return;
	}

        if ( !strcmp( cmd, "award" ) ) {
		CG_ParseAward();
		return;
	}
	if ( !strcmp( cmd, "ova_replay_awards" ) ) {
		CG_ParseReplayAwards();
		return;
	}

        if ( !strcmp( cmd, "team" ) ) {
		CG_ParseTeam();
		return;
	}
	
        if ( !strcmp( cmd, "taunt" ) ) {
		CG_ParseTaunt();
		return;
	}

	if ( !strcmp( cmd, "treasureHunt" ) ) {
		CG_ParseTreasureHunt();
		return;
	}

        if ( !strcmp( cmd, "vresult" ) ) {
		CG_ParseVoteResult();
		return;
	}

        if ( !strcmp( cmd, "specgroup" ) ) {
		CG_ParseSpecGroup();
		return;
	}

        if ( !strcmp( cmd, "qjoin" ) ) {
		CG_ParseQueueJoin();
		return;
	}

        if ( !strcmp( cmd, "helpmotdclear" ) ) {
		CG_ClearGenericConsole(&cgs.helpMotdConsole);
		if (cgs.sv_hostname[0]) {
			CG_Printf( "%s%s\n", CG_Argv(1), cgs.sv_hostname );
			CG_PrintfHelpMotd( "%s%s\n", CG_Argv(1), cgs.sv_hostname );
		}
		cgs.helpMotdState = HELPMOTDSTATE_RECEIVED;
		return;
	}

        if ( !strcmp( cmd, "helpprint" ) ) {
		CG_Printf( "%s", CG_Argv(1) );
		CG_PrintfHelpMotd( "%s", CG_Argv(1) );
		return;
	}

        if ( !strcmp( cmd, "motdprint" ) ) {
		CG_Printf( "%s", CG_Argv(1) );
		CG_PrintfHelpMotd( "%s", CG_Argv(1) );
		return;
	}


        if ( !strcmp( cmd, "customvotes" ) ) {
		CG_ParseCustomVotes();
		return;
	}

	CG_Printf( "Unknown client game command: %s\n", cmd );
}


/*
====================
CG_ExecuteNewServerCommands

Execute all of the server commands that were received along
with this this snapshot.
====================
*/
void CG_ExecuteNewServerCommands( int latestSequence ) {
	while ( cgs.serverCommandSequence < latestSequence ) {
		if ( trap_GetServerCommand( ++cgs.serverCommandSequence ) ) {
			CG_ServerCommand();
		}
	}
}
