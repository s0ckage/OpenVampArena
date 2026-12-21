/* SPDX-License-Identifier: GPL-2.0-or-later */

/* Playback and export consume the same authoritative archive cue order.
 * The VM resolves the current asset-provider sound, the mixer supplies its duration. */
#define REPLAY_AUDIO_MAX_CUES 32768
#define REPLAY_AUDIO_MAX_DELAY 120
#define REPLAY_AUDIO_AWARD_QUEUE_MSEC 2600
#define REPLAY_AUDIO_AWARD_QUEUE 8

typedef struct {
	int time, order;
	int client, kind, cue;
} replayAudioCue_t;

typedef struct {
	sfxHandle_t sound;
	int duration;
} replayCueSound_t;

static struct {
	replayAudioCue_t *cues;
	int count, capacity, next;
	int lastRoundStamp, lastRoundCue;
	int basic[MAX_CLIENTS][OVA_REPLAY_BASIC_AWARDS];
	byte present[MAX_CLIENTS];
	qboolean limited, managed;
	double clock, voiceUntil, effectUntil;
	struct {
		int index;
		double expiration;
	} pending[REPLAY_AUDIO_AWARD_QUEUE];
	int pendingStart, pendingCount;
	replayCueSound_t sounds[OVA_REPLAY_AUDIO_KINDS][OVA_REPLAY_AWARD_TYPES];
} replayAudio;

static void Replay_IndexCue( int time, int client, int kind, int cue ) {
	replayAudioCue_t *entry;
	if ( replayAudio.limited || time < replay.firstTime ) return;
	if ( replayAudio.count == replayAudio.capacity ) {
		const int capacity = MIN( REPLAY_AUDIO_MAX_CUES, MAX( 64, replayAudio.capacity * 2 ) );
		replayAudioCue_t *data = capacity > replayAudio.capacity ?
			realloc( replayAudio.cues, (size_t)capacity * sizeof(*data) ) : NULL;
		if ( !data ) {
			replayAudio.limited = qtrue;
			return;
		}
		replayAudio.cues = data;
		replayAudio.capacity = capacity;
	}
	entry = &replayAudio.cues[replayAudio.count];
	entry->time = time;
	entry->order = replayAudio.count++;
	entry->client = client;
	entry->kind = kind;
	entry->cue = cue;
}

static void Replay_IndexAudio( int time ) {
	static const int medals[OVA_REPLAY_BASIC_AWARDS] = {
		PERS_CAPTURES, PERS_IMPRESSIVE_COUNT, PERS_EXCELLENT_COUNT,
		PERS_GAUNTLET_FRAG_COUNT, PERS_DEFEND_COUNT, PERS_ASSIST_COUNT
	};
	static const char prefix[] = "ova_replay_cue ";
	const char *value = replay.frame.config.stringData + replay.frame.config.stringOffsets[CS_OVA_REPLAY_CUE];
	int client, i;

	if ( replayAudio.limited ) return;
	if ( !strncmp( value, prefix, sizeof(prefix) - 1 ) ) {
		char *end;
		long stamp = strtol( value + sizeof(prefix) - 1, &end, 10 );
		if ( stamp >= replay.firstTime && stamp <= time && *end == ' ' ) {
			long cue = strtol( end + 1, &end, 10 );
			if ( !*end && (cue == 0 || cue == 1 || cue == 2 || cue == 3 || cue == 10 || cue == 11) &&
				 (stamp != replayAudio.lastRoundStamp || cue != replayAudio.lastRoundCue) ) {
				Replay_IndexCue( (int)stamp, -1, OVA_REPLAY_AUDIO_ROUND, (int)cue );
				replayAudio.lastRoundStamp = (int)stamp;
				replayAudio.lastRoundCue = (int)cue;
			}
		}
	}
	for ( client = 0; client < MAX_CLIENTS; ++client ) {
		const playerState_t *ps = &replay.frame.players[client];
		const qboolean present = replay.frame.hasPlayer[client] && ps->clientNum == client &&
			ps->pm_type != PM_INTERMISSION && ps->persistant[PERS_TEAM] != TEAM_SPECTATOR;
		if ( present ) {
			for ( i = 0; i < ARRAY_LEN(medals); ++i ) {
				const int earned = ps->persistant[medals[i]];
				if ( replayAudio.present[client] && earned > replayAudio.basic[client][i] )
					Replay_IndexCue( time, client, OVA_REPLAY_AUDIO_BASIC, i );
				replayAudio.basic[client][i] = earned;
			}
		}
		replayAudio.present[client] = present;
	}
}

static int QDECL Replay_CueOrder( const void *a, const void *b ) {
	const replayAudioCue_t *left = a, *right = b;
	if ( left->time != right->time ) return left->time < right->time ? -1 : 1;
	return left->order - right->order;
}

static void Replay_SortAudio( void ) {
	unsigned last[1 + MAX_CLIENTS][OVA_REPLAY_AUDIO_KINDS][OVA_REPLAY_AWARD_TYPES] = { { { 0 } } };
	int read, written = 0;
	if ( replayAudio.count < 2 ) return;
	qsort( replayAudio.cues, replayAudio.count, sizeof(replayAudio.cues[0]), Replay_CueOrder );
	for ( read = 0; read < replayAudio.count; ++read ) {
		const replayAudioCue_t *cue = &replayAudio.cues[read];
		unsigned *heard = &last[cue->client + 1][cue->kind][cue->cue];
		const unsigned stamp = (unsigned)cue->time + 1;
		/* A penetrating shot may award the same medal several times in one
		 * snapshot. Preserve those stats and play the coincident voice once. */
		if ( *heard == stamp ) continue;
		*heard = stamp;
		replayAudio.cues[written++] = *cue;
	}
	replayAudio.count = written;
}

static int Replay_FirstCue( int time, qboolean includeBoundary ) {
	int lower = 0, upper = replayAudio.count;
	while ( lower < upper ) {
		int middle = lower + (upper - lower) / 2;
		int cueTime = replayAudio.cues[middle].time;
		if ( cueTime < time || (cueTime == time && !includeBoundary) ) lower = middle + 1;
		else upper = middle;
	}
	return lower;
}

static const replayCueSound_t *Replay_AudioSound( const replayAudioCue_t *cue ) {
	replayCueSound_t *sound = &replayAudio.sounds[cue->kind][cue->cue];
	if ( !sound->duration ) {
		sound->sound = (sfxHandle_t)Replay_Call( CG_OVA_REPLAY_SOUND, cue->cue, cue->kind, 0 );
		sound->duration = S_SoundDuration( sound->sound );
		if ( !sound->duration ) sound->duration = sound->sound < 0 ? -2 : -1;
	}
	return sound;
}

void CL_ReplayInitAudio( void ) {
	const qboolean enable = !replayAudio.limited && !replay.fragIndexLimited;
	replayAudio.managed = enable && Replay_Call( CG_OVA_REPLAY_RESET, MAX( 0, replay.player ), qfalse, enable ) == 1;
	memset( replayAudio.sounds, 0, sizeof(replayAudio.sounds) );
}

static void Replay_SeekAudio( int time, qboolean includeBoundary ) {
	replayAudio.next = Replay_FirstCue( time, includeBoundary );
	replayAudio.clock = replayAudio.voiceUntil = replayAudio.effectUntil = 0;
	replayAudio.pendingStart = replayAudio.pendingCount = 0;
}

static qboolean Replay_CueApplies( const replayAudioCue_t *cue, int player, qboolean highlight ) {
	/* Match review owns its transition cue. Keep it in continuous playback,
	 * and keep the frag's recorded awards in the edited highlight. */
	if ( highlight && cue->kind == OVA_REPLAY_AUDIO_ROUND && cue->cue == OVA_REPLAY_MATCH_END_CUE ) return qfalse;
	return cue->client < 0 || cue->client == player;
}

static int Replay_CueQueueLimit( const replayAudioCue_t *cue, qboolean curated ) {
	if ( cue->kind == OVA_REPLAY_AUDIO_ROUND ) return REPLAY_AUDIO_MAX_DELAY;
	return curated ? OVA_HIGHLIGHT_MAX_MSEC : REPLAY_AUDIO_AWARD_QUEUE_MSEC;
}

/* Speech uses mixer time. Convert its duration to source time at this cut's
 * speed before deciding which decoder frames must be present. */
static qboolean Replay_FitAudioCut( int player, float speed, int *start, int *end, int limit ) {
	double tail = 0;
	double queued[REPLAY_AUDIO_AWARD_QUEUE];
	int front = 0, count = 0;
	int a = *start, b = *end;
	int i;
	if ( limit && (b-a) / (double)speed > limit ) return qfalse;
	if ( !replayAudio.managed || !replayAnnouncer->integer || !Cvar_VariableIntegerValue( "s_initsound" ) ) return qtrue;

	for ( i = Replay_FirstCue( MAX( replay.firstTime, a - OVA_HIGHLIGHT_MAX_MSEC ), qtrue );
		  i < replayAudio.count && replayAudio.cues[i].time <= b; ++i ) {
		const replayAudioCue_t *cue = &replayAudio.cues[i];
		const replayCueSound_t *sound;
		double playAt;
		if ( !Replay_CueApplies( cue, player, limit != 0 ) ) continue;
		sound = Replay_AudioSound( cue );
		if ( sound->duration == -2 ) continue; /* This medal is disabled in the recorded mode. */
		if ( sound->duration < 0 ) {
			if ( limit && cue->time >= a ) return qfalse;
			continue;
		}
		if ( tail - cue->time > Replay_CueQueueLimit( cue, limit != 0 ) * (double)speed ) {
			if ( limit && (cue->time >= a || tail > a) ) return qfalse;
			continue;
		}
		playAt = MAX( tail, cue->time );
		if ( limit ) {
			while ( count && queued[front] < cue->time ) {
				front = (front + 1) % REPLAY_AUDIO_AWARD_QUEUE;
				--count;
			}
			if ( count == REPLAY_AUDIO_AWARD_QUEUE ) return qfalse;
			queued[(front + count++) % REPLAY_AUDIO_AWARD_QUEUE] = playAt;
		}
		tail = playAt + sound->duration * (double)speed;
		if ( tail <= a ) continue;
		a = MIN( a, cue->time );
		if ( limit ) {
			/* Finish the queued speech over the last qualified frame. A
			 * recorded intermission after the cut has its own announcer. */
			if ( (MAX( tail, b )-a) / speed > limit ) return qfalse;
		} else {
			if ( tail > replay.lastTime ) return qfalse;
			b = MAX( b, (int)ceil( tail ) );
		}
	}
	*start = a;
	*end = b;
	return qtrue;
}

static void Replay_AdvanceAudio( int msec ) {
	const int player = replay.freecam ? -1 : replay.player;
	if ( !replayAudio.managed || (replay.live && !liveReplay.audible) ) return;
	replayAudio.clock += msec;
	if ( replay.paused ) return;
	while ( replayAudio.next < replayAudio.count ) {
		const replayAudioCue_t *cue = &replayAudio.cues[replayAudio.next];
		const double late = (replay.position - cue->time) / (double)replay.speed;
		int slot, index;
		if ( cue->time > replay.position ) break;
		index = replayAudio.next++;
		if ( !replayAnnouncer->integer || !Replay_CueApplies( cue, player, replay.curatedClip ) ||
			 late > REPLAY_AUDIO_MAX_DELAY || replayAudio.pendingCount >= REPLAY_AUDIO_AWARD_QUEUE ) continue;
		slot = (replayAudio.pendingStart + replayAudio.pendingCount++) % REPLAY_AUDIO_AWARD_QUEUE;
		replayAudio.pending[slot].index = index;
		replayAudio.pending[slot].expiration = replayAudio.clock + Replay_CueQueueLimit( cue, replay.curatedClip ) - late;
	}
	while ( replayAudio.pendingCount && replayAudio.clock >= replayAudio.voiceUntil ) {
		const int slot = replayAudio.pendingStart;
		const replayAudioCue_t *cue = &replayAudio.cues[replayAudio.pending[slot].index];
		const replayCueSound_t *sound;
		replayAudio.pendingStart = (slot + 1) % REPLAY_AUDIO_AWARD_QUEUE;
		--replayAudio.pendingCount;
		if ( !replayAnnouncer->integer || !Replay_CueApplies( cue, player, replay.curatedClip ) ||
			 replayAudio.clock > replayAudio.pending[slot].expiration ) continue;
		sound = Replay_AudioSound( cue );
		if ( sound->duration <= 0 ) continue;
		S_StartLocalSound( sound->sound, CHAN_ANNOUNCER );
		replayAudio.voiceUntil = replayAudio.clock + sound->duration;
		Com_DPrintf( "OVA_REPLAY_AUDIO kind=%i cue=%i time=%i duration=%i speed=%g\n",
			cue->kind, cue->cue, cue->time, sound->duration, replay.speed );
		break;
	}
}

void CL_ReplaySoundStarted( sfxHandle_t sound, int channel ) {
	int duration;
	if ( !replayAudio.managed || !replay.seriesActive || replay.paused ||
		 (channel != CHAN_AUTO && channel != CHAN_WEAPON && channel != CHAN_BODY && channel != CHAN_VOICE) ) return;
	duration = S_SoundDuration( sound );
	if ( duration > 0 ) replayAudio.effectUntil = MAX( replayAudio.effectUntil, replayAudio.clock + duration );
}

qboolean CL_ReplayAllowAnnouncer( sfxHandle_t sound ) {
	int duration, i;
	if ( replay.file && replayAnnouncer && !replayAnnouncer->integer ) return qfalse;
	if ( !replayAudio.managed ) return qtrue;
	/* Older transient sounds have no durable time stamp. Let them play only
	 * when they cannot interrupt a known cue or change an edited clip. */
	if ( replay.paused || replay.seekPending || replay.restorePresentation || replay.seriesActive || replayAudio.pendingCount ||
		 replayAudio.clock < replayAudio.voiceUntil ) return qfalse;
	duration = S_SoundDuration( sound );
	if ( duration <= 0 ) return qfalse;
	for ( i = replayAudio.next; i < replayAudio.count; ++i ) {
		const replayAudioCue_t *cue = &replayAudio.cues[i];
		if ( cue->time >= replay.position + duration * (double)replay.speed ) break;
		if ( Replay_CueApplies( cue, replay.freecam ? -1 : replay.player, qfalse ) ) return qfalse;
	}
	replayAudio.voiceUntil = replayAudio.clock + duration;
	return qtrue;
}

static qboolean Replay_AudioDraining( void ) {
	if ( !replayAudio.managed ) return qfalse;
	if ( replayAudio.clock < replayAudio.voiceUntil ) return qtrue;
	if ( replay.seriesActive && !replay.curatedClip && CL_OfflineReplayRecordingFps() )
		return S_CaptureEffectTail( replayAudio.clock < replayAudio.effectUntil );
	return replayAudio.clock < replayAudio.effectUntil;
}
