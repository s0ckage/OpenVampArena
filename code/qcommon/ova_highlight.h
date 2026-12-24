/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_HIGHLIGHT_H
#define OVA_HIGHLIGHT_H

#include "ova_replay.h"
/* Decoder context available to a client fitting its localized audio. */
#define OVA_HIGHLIGHT_AUDIO_PREROLL 2500
#define OVA_HIGHLIGHT_AUDIO_POSTROLL 3500
#define OVA_HIGHLIGHT_MIN_SCORE 100
#define OVA_HIGHLIGHT_MAX_SCORE 300
#define OVA_HIGHLIGHT_BOARD_COUNT 3
#define OVA_HIGHLIGHT_TEXT 80
#define OVA_HIGHLIGHT_ROCKET_SPLASH_MOD 7

enum {
	OVA_HIGHLIGHT_MIDAIR_ROCKET = 1,
	OVA_HIGHLIGHT_LONG_ROCKET,
	OVA_HIGHLIGHT_MIDAIR_RAIL,
	OVA_HIGHLIGHT_RAIL_FLICKSHOT,
	OVA_HIGHLIGHT_DOUBLE_RAIL,
	OVA_HIGHLIGHT_SHOTGUN_GIB,
	OVA_HIGHLIGHT_LIGHTNING_TRACKING,
	OVA_HIGHLIGHT_DOUBLE_ROCKET,
	OVA_HIGHLIGHT_DOUBLE_MIDAIR_ROCKET,
	OVA_HIGHLIGHT_MULTI_FLICKSHOT,
	OVA_HIGHLIGHT_HIGH_SPEED,
	OVA_HIGHLIGHT_ROCKETJUMP_COMBO,
	OVA_HIGHLIGHT_REBOOST_COMBO,
	OVA_HIGHLIGHT_WEAPON_COMBO,
	OVA_HIGHLIGHT_MIDAIR_COMBO,
	OVA_HIGHLIGHT_MULTIKILL,
	OVA_HIGHLIGHT_CLUTCH,
	OVA_HIGHLIGHT_ROUND_END,
	OVA_HIGHLIGHT_FINISH
};

typedef struct {
	int kind, attacker, victim;
	int start, impact, end;
	int score;
	int metric; /* Zero for older archives. Degrees, frag count, or world units depending on kind. */
	int finishMod; /* Wire obituary value for categories that can end with more than one weapon. */
} ovaHighlight_t;

/* Stable direct-weapon obituary IDs shared by GAME and CGAME. */
static ID_INLINE qboolean OVA_HighlightDirectMod( int mod ) {
	return mod == 1 || mod == 3 || mod == 6 || mod == 8 || mod == 10 || mod == 11;
}

/* Maximum source-time distance between frags in a verified pair. */
static ID_INLINE int OVA_HighlightPairWindow( int kind ) {
	switch ( kind ) {
	case OVA_HIGHLIGHT_DOUBLE_RAIL:
	case OVA_HIGHLIGHT_MULTI_FLICKSHOT:
		return 1650;
	case OVA_HIGHLIGHT_DOUBLE_ROCKET:
	case OVA_HIGHLIGHT_DOUBLE_MIDAIR_ROCKET:
		return 2350;
	default:
		return 0;
	}
}

#ifndef Q3_VM
/* GAME already includes the opening shot of a combination. Keep six
 * seconds before that setup and at least eight before the final hit. */
static ID_INLINE void OVA_HighlightWindow( ovaHighlight_t *clip, int earliest ) {
	int start = MIN( clip->start - 6000, clip->impact - 8000 );
	clip->end = MAX( clip->end, clip->impact + 4000 );
	clip->start = MAX( earliest, MAX( start, clip->end - OVA_HIGHLIGHT_MAX_MSEC ) );
}

static ID_INLINE qboolean OVA_HighlightMetricValid( int kind, int metric ) {
	if ( !metric || metric > 65535 ) return qfalse;
	if ( OVA_HighlightPairWindow( kind ) ) return metric == 2;
	switch ( kind ) {
	case OVA_HIGHLIGHT_RAIL_FLICKSHOT: return metric <= 254;
	case OVA_HIGHLIGHT_SHOTGUN_GIB: return metric >= 105;
	case OVA_HIGHLIGHT_LIGHTNING_TRACKING: return metric >= 76 && metric <= 100;
	case OVA_HIGHLIGHT_HIGH_SPEED: return metric >= 740;
	case OVA_HIGHLIGHT_ROCKETJUMP_COMBO: return metric >= 440;
	case OVA_HIGHLIGHT_REBOOST_COMBO: return metric >= 2;
	case OVA_HIGHLIGHT_WEAPON_COMBO:
	case OVA_HIGHLIGHT_MIDAIR_COMBO: return metric >= 75;
	case OVA_HIGHLIGHT_MULTIKILL: return metric == 3;
	case OVA_HIGHLIGHT_CLUTCH: return metric == 2 || metric == 3;
	default: return qtrue;
	}
}

/* Parse the exact archive value without integer overflow or reliance on NUL
 * termination. Metadata never contains a client-provided name or command. */
static ID_INLINE qboolean OVA_HighlightParse( const char *body, size_t length, ovaHighlight_t *clip ) {
	int args[9] = { 0 };
	size_t offset = 0;
	int i;
	for ( i = 0; i < ARRAY_LEN(args); ++i ) {
		int value = 0;
		size_t first = offset;
		while ( offset < length && body[offset] >= '0' && body[offset] <= '9' ) {
			int digit = body[offset++] - '0';
			if ( value > (2147483647 - digit) / 10 ) return qfalse;
			value = value * 10 + digit;
		}
		if ( offset == first || offset - first > 10 ) return qfalse;
		args[i] = value;
		if ( offset == length ) {
			if ( i < 6 ) return qfalse;
			break;
		}
		if ( i == ARRAY_LEN(args) - 1 || body[offset++] != ' ' ) return qfalse;
	}
	if ( offset == length && args[0] == OVA_HIGHLIGHT_ROUND_END && i == 6 &&
		 args[1] < MAX_CLIENTS && args[2] == args[1] && args[3] < args[4] &&
		 args[4] < args[5] && args[5] - args[3] <= OVA_HIGHLIGHT_MAX_MSEC && !args[6] ) {
		*clip = (ovaHighlight_t){ OVA_HIGHLIGHT_ROUND_END, args[1], args[2], args[3], args[4], args[5], 0, 0, 0 };
		return qtrue;
	}
	if ( offset != length || args[0] < OVA_HIGHLIGHT_MIDAIR_ROCKET ||
		(args[0] > OVA_HIGHLIGHT_CLUTCH && args[0] != OVA_HIGHLIGHT_FINISH) || args[1] >= MAX_CLIENTS ||
		args[2] >= MAX_CLIENTS || args[1] == args[2] || args[3] >= args[4] ||
		args[4] >= args[5] || args[5] - args[3] > OVA_HIGHLIGHT_MAX_MSEC ||
		(args[0] == OVA_HIGHLIGHT_FINISH ?
		 (args[6] < 1 || args[6] >= OVA_HIGHLIGHT_MIN_SCORE || args[7] != 1) :
		 (args[6] < OVA_HIGHLIGHT_MIN_SCORE || args[6] > OVA_HIGHLIGHT_MAX_SCORE)) ||
		(args[0] >= OVA_HIGHLIGHT_HIGH_SPEED ? i != 8 || (!OVA_HighlightDirectMod( args[8] ) &&
		 !(args[0] == OVA_HIGHLIGHT_FINISH && args[8] >= 1 && args[8] <= 11)) :
		 i > 7 && (args[0] != OVA_HIGHLIGHT_DOUBLE_ROCKET || args[8] != OVA_HIGHLIGHT_ROCKET_SPLASH_MOD)) ||
		(args[0] >= OVA_HIGHLIGHT_SHOTGUN_GIB && i < 7) ||
		(i >= 7 && !OVA_HighlightMetricValid( args[0], args[7] )) ) return qfalse;
	clip->kind = args[0];
	clip->attacker = args[1];
	clip->victim = args[2];
	clip->start = args[3];
	clip->impact = args[4];
	clip->end = args[5];
	clip->score = args[6];
	clip->metric = args[7];
	clip->finishMod = args[8];
	return qtrue;
}

static ID_INLINE void OVA_HighlightFormat( char *text, size_t size, const ovaHighlight_t *clip ) {
	Com_sprintf( text, size, "%i %i %i %i %i %i %i", clip->kind, clip->attacker, clip->victim,
		clip->start, clip->impact, clip->end, clip->score );
	if ( clip->metric ) {
		const size_t used = strlen( text );
		Com_sprintf( text + used, size - used, " %i", clip->metric );
	}
	if ( clip->finishMod ) {
		const size_t used = strlen( text );
		Com_sprintf( text + used, size - used, " %i", clip->finishMod );
	}
}

static ID_INLINE int OVA_HighlightParseList( const char *text, size_t len, ovaHighlight_t *clips ) {
	int count = 0;
	while ( len ) {
		const char *sep = memchr( text, '|', len );
		const size_t field = sep ? (size_t)(sep - text) : len;
		if ( count == OVA_HIGHLIGHT_BOARD_COUNT || !field || field >= OVA_HIGHLIGHT_TEXT ||
			 !OVA_HighlightParse( text, field, &clips[count] ) ) return -1;
		++count;
		if ( !sep ) return count;
		text = sep + 1;
		len -= field + 1;
		if ( !len ) return -1;
	}
	return count;
}
#endif
#endif
