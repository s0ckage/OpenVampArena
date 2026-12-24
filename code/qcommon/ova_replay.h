/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_REPLAY_H
#define OVA_REPLAY_H

#define OVA_REPLAY_MAGIC "OVAREP02"
#define OVA_REPLAY_METADATA_BYTES 96
#define OVA_REPLAY_CHUNK_BYTES 16
#define OVA_REPLAY_MAX_PAYLOAD (384 * 1024)
#define OVA_REPLAY_MAX_CONFIG (24 * 1024)
#define OVA_REPLAY_MAX_EVENTS 2048
#define OVA_REPLAY_MAX_MIB 1024
#define OVA_REPLAY_TOTAL_MAX_MIB 1048576
#define OVA_REPLAY_KEY_MSEC 2000
#define OVA_REPLAY_ENTITY_WORDS 52
#define OVA_REPLAY_PLAYER_WORDS 117
/* These IDs are owned by OVA GAME. The engine's upstream missionpack enum
 * describes a different set of game types and weapons. */
#define OVA_REPLAY_MAX_GAMETYPE 15
#define OVA_REPLAY_MAX_WEAPON 13
#define OVA_REPLAY_AWARD_TYPES 30
#define OVA_REPLAY_BASIC_AWARDS 6
#define OVA_REPLAY_MATCH_END_CUE 11
#define OVA_HIGHLIGHT_MAX_MSEC 18000
#define OVA_HIGHLIGHT_LIVE_LEAD_MAX 7500
#define OVA_HIGHLIGHT_TITLE_LEAD_MS 2600
/* Negative values are presentation states, positive values are server times. */
#define OVA_REVIEW_PLAYING (-1)
#define OVA_REVIEW_SELECT (-2)
#define OVA_REVIEW_SCORE (-3)
#define OVA_REVIEW_DONE (-4)
#define OVA_PODIUM_SIZE 3
#define OVA_PODIUM_GAP_MS 1700
#define OVA_PODIUM_GRACE_MS 2000
#define OVA_PODIUM_LIMIT_MS (OVA_HIGHLIGHT_TITLE_LEAD_MS + OVA_PODIUM_GRACE_MS + OVA_PODIUM_SIZE * (OVA_HIGHLIGHT_MAX_MSEC + OVA_PODIUM_GAP_MS))

enum { OVA_REPLAY_AUDIO_ROUND, OVA_REPLAY_AUDIO_AWARD, OVA_REPLAY_AUDIO_BASIC, OVA_REPLAY_AUDIO_KINDS };

#ifndef Q3_VM
static ID_INLINE qboolean OVA_ReplayClassicSwitchValid( const char *text, size_t length ) {
	return length == 0 || (length == 3 && (!memcmp( text, "100", 3 ) || !memcmp( text, "200", 3 )));
}

/* Only these public GAME messages can be reissued by the replay viewer.
 * Player names in presentation payloads are hex-encoded by GAME. */
static ID_INLINE const char *OVA_ReplayPresentationCommand( int index ) {
	switch ( index ) {
	case CS_OVA_REPLAY_ARENA_ROUND: return "ova_arenaround ";
	case CS_OVA_REPLAY_ROUND_MVP: return "ova_roundmvp ";
	case CS_OVA_REPLAY_ROUND_WEAPONS: return "ova_roundweapons ";
	case CS_OVA_REPLAY_MATCH_MVP: return "ova_matchmvp ";
	case CS_OVA_REPLAY_MATCH_WEAPONS: return "ova_mvpweapons ";
	case CS_OVA_REPLAY_CUE: return "ova_replay_cue ";
	default: return NULL;
	}
}

static ID_INLINE qboolean OVA_ReplayPresentationValid( int index, const char *text, size_t length ) {
	const char *prefix = OVA_ReplayPresentationCommand( index );
	size_t start;
	if ( !length ) return qtrue;
	if ( !prefix || length >= MAX_STRING_CHARS ) return qfalse;
	start = strlen( prefix );
	if ( length <= start || memcmp( prefix, text, start ) ) return qfalse;
	for ( ; start < length; ++start ) {
		const char ch = text[start];
		if ( ch != ' ' && ch != '-' && (ch < '0' || ch > '9') && (ch < 'a' || ch > 'f') ) return qfalse;
	}
	return qtrue;
}
#endif

typedef enum {
	OVA_REPLAY_WAITING,
	OVA_REPLAY_LIVE,
	OVA_REPLAY_INTERMISSION,
	OVA_REPLAY_REVIEW
} ovaReplayPhase_t;

typedef struct {
	int kind;
	int gameTime;
	union {
		struct {
			int attacker;
			int target;
			int inflictor;
			int meansOfDeath;
			int healthDamage;
			int armorDamage;
		} damage;
		struct {
			int client;
			int weapon;
			float muzzle[3];
			int reserved;
		} shot;
		struct {
			int client;
			int award;
			int count;
			int reserved[3];
		} award;
	} data;
} ovaReplayEvent_t;

enum {
	OVA_REPLAY_DAMAGE = 1,
	OVA_REPLAY_SHOT = 2,
	OVA_REPLAY_AWARD = 3
};

#endif
