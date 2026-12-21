/* Rolling client diagnostics. A report uses completed one-second buckets
 * from this gamestate (up to 30 s). No network traffic is driven by sampling. */
#include "../qcommon/ova_net_profile.h"

#define PC_WINDOW_SECONDS 30
#define PC_FRAME_BINS 512
#define PC_FRAME_BIN_US 100
#define PC_LONG_GAP_US 100000

typedef struct {
	int64_t second;
	unsigned int sent, received, missing, snapshots;
	unsigned int intervals, longGaps, jitterSamples, pingSamples;
	uint64_t jitterUs, pingMs;
	unsigned int frames, clockSamples, clockAtLatest;
	int64_t clockReserveMs, maxClockAheadMs;
	uint64_t frameUs;
	unsigned int frameBins[PC_FRAME_BINS];
} playerConfigBucket_t;

static struct {
	qboolean started;
	int64_t firstSecond;
	int64_t lastSnapshotUs, lastIntervalUs, lastFrameUs;
	playerConfigBucket_t buckets[PC_WINDOW_SECONDS + 1];
} cl_playerConfig;

static qboolean CL_PlayerConfigActive( void ) {
	return cls.state == CA_ACTIVE && !clc.demoplaying && !CL_ReplayActive();
}

static playerConfigBucket_t *CL_PlayerConfigBucket( int64_t now ) {
	int64_t second = now / 1000000 + 1;
	playerConfigBucket_t *bucket = &cl_playerConfig.buckets[second % ARRAY_LEN( cl_playerConfig.buckets )];

	if ( !cl_playerConfig.started ) {
		cl_playerConfig.firstSecond = second;
		cl_playerConfig.started = qtrue;
	}
	if ( bucket->second != second ) {
		Com_Memset( bucket, 0, sizeof( *bucket ) );
		bucket->second = second;
	}
	return bucket;
}

void CL_PlayerConfigDatagram( const netadr_t *to ) {
	if ( CL_PlayerConfigActive() && NET_CompareAdr( to, &clc.netchan.remoteAddress ) ) {
		++CL_PlayerConfigBucket( Sys_Microseconds() )->sent;
	}
}

static void CL_PlayerConfigReceived( void ) {
	if ( CL_PlayerConfigActive() ) {
		playerConfigBucket_t *bucket = CL_PlayerConfigBucket( Sys_Microseconds() );
		++bucket->received;
		bucket->missing += clc.netchan.dropped;
	}
}

void CL_PlayerConfigSnapshot( void ) {
	int64_t now, interval, jitter;
	playerConfigBucket_t *bucket;

	if ( !CL_PlayerConfigActive() ) {
		return;
	}

	now = Sys_Microseconds();
	bucket = CL_PlayerConfigBucket( now );
	++bucket->snapshots;
	if ( cl.snap.ping >= 0 && cl.snap.ping < 999 ) {
		bucket->pingMs += cl.snap.ping;
		++bucket->pingSamples;
	}
	if ( cl_playerConfig.lastSnapshotUs ) {
		interval = now - cl_playerConfig.lastSnapshotUs;
		++bucket->intervals;
		if ( interval > PC_LONG_GAP_US ) {
			++bucket->longGaps;
		}
		if ( cl_playerConfig.lastIntervalUs ) {
			jitter = interval - cl_playerConfig.lastIntervalUs;
			bucket->jitterUs += jitter < 0 ? -jitter : jitter;
			++bucket->jitterSamples;
		}
		cl_playerConfig.lastIntervalUs = interval;
	}
	cl_playerConfig.lastSnapshotUs = now;
}

static void CL_PlayerConfigFrame( int64_t now ) {
	playerConfigBucket_t *bucket = CL_PlayerConfigBucket( now );
	int64_t elapsed = now - cl_playerConfig.lastFrameUs;
	int64_t bin = elapsed / PC_FRAME_BIN_US;

	if ( cl_playerConfig.lastFrameUs && elapsed > 0 ) {
		++bucket->frames;
		bucket->frameUs += elapsed;
		++bucket->frameBins[bin < PC_FRAME_BINS ? (int)bin : PC_FRAME_BINS - 1];
	}
	cl_playerConfig.lastFrameUs = now;

	/* Use the clock selected for this frame and the newest accepted
	 * snapshot. This margin says nothing about an individual entity. */
	if ( cl.snap.valid ) {
		int64_t reserve = (int64_t)cl.snap.serverTime - cl.serverTime;
		++bucket->clockSamples;
		bucket->clockReserveMs += reserve;
		if ( reserve <= 0 ) {
			++bucket->clockAtLatest;
			bucket->maxClockAheadMs = MAX( bucket->maxClockAheadMs, -reserve );
		}
	}
}

static void CL_PlayerConfigWindow( playerConfigBucket_t *window, int *seconds, int64_t now ) {
	int i, j;
	int64_t second = now / 1000000 + 1;
	int64_t available = second - cl_playerConfig.firstSecond - 1;

	Com_Memset( window, 0, sizeof( *window ) );
	*seconds = 0;
	if ( !cl_playerConfig.started || available <= 0 ) {
		return;
	}
	*seconds = available < PC_WINDOW_SECONDS ? (int)available : PC_WINDOW_SECONDS;
	for ( i = 1; i <= *seconds; ++i ) {
		int64_t sample = second - i;
		const playerConfigBucket_t *bucket = &cl_playerConfig.buckets[sample % ARRAY_LEN( cl_playerConfig.buckets )];
		if ( bucket->second != sample ) {
			continue;
		}
		window->sent += bucket->sent;
		window->received += bucket->received;
		window->missing += bucket->missing;
		window->snapshots += bucket->snapshots;
		window->pingMs += bucket->pingMs;
		window->pingSamples += bucket->pingSamples;
		window->jitterUs += bucket->jitterUs;
		window->jitterSamples += bucket->jitterSamples;
		window->intervals += bucket->intervals;
		window->longGaps += bucket->longGaps;
		window->frames += bucket->frames;
		window->clockSamples += bucket->clockSamples;
		window->clockAtLatest += bucket->clockAtLatest;
		window->clockReserveMs += bucket->clockReserveMs;
		window->maxClockAheadMs = MAX( window->maxClockAheadMs, bucket->maxClockAheadMs );
		window->frameUs += bucket->frameUs;
		for ( j = 0; j < PC_FRAME_BINS; ++j ) {
			window->frameBins[j] += bucket->frameBins[j];
		}
	}
}

static int CL_PlayerConfigNumber( const char *value, int min, int max ) {
	char *end;
	long number = strtol( value, &end, 10 );
	if ( end == value || *end || number < min || number > max ) {
		return -1;
	}
	return (int)number;
}

static void CL_PlayerConfigRatio( const char *label, double numerator, double denominator, const char *unit ) {
	if ( denominator > 0 ) {
		Com_Printf( "%-27s %7.2f%s\n", label, numerator / denominator, unit );
	} else {
		Com_Printf( "%-27s N/A\n", label );
	}
}

/* Report observed delivery only. A clean window does not qualify a link
 * for an earlier presentation clock. */
static const char *CL_PlayerConfigConnectionQuality( const playerConfigBucket_t *window,
    int seconds, int64_t now ) {
	if ( cl_playerConfig.lastSnapshotUs && now - cl_playerConfig.lastSnapshotUs > PC_LONG_GAP_US ) {
		return "SNAPSHOTS STALLED (current gap >100 ms)";
	}
	if ( seconds < PC_WINDOW_SECONDS || !window->intervals || !window->received ) {
		return "N/A (requires 30 completed seconds of observations)";
	}
	if ( window->longGaps ) {
		return "SNAPSHOT GAPS OBSERVED (>100 ms)";
	}
	if ( window->missing ) {
		return "DOWNSTREAM SEQUENCE GAPS OBSERVED";
	}
	return "NO DOWNSTREAM SEQUENCE GAPS OR LONG SNAPSHOT GAPS OBSERVED";
}

void CL_PlayerConfigReport( void ) {
	playerConfigBucket_t window;
	int seconds, version, tick, median, players, rate = -1, snapshots = -1;
	int64_t now;

	if ( ( Cmd_Argc() != 5 && Cmd_Argc() != 7 ) || !CL_PlayerConfigActive() ) {
		return;
	}
	version = CL_PlayerConfigNumber( Cmd_Argv( 1 ), 0, 999 );
	tick = CL_PlayerConfigNumber( Cmd_Argv( 2 ), 1, 1000 );
	median = CL_PlayerConfigNumber( Cmd_Argv( 3 ), 0, 998 );
	players = CL_PlayerConfigNumber( Cmd_Argv( 4 ), 0, MAX_CLIENTS );
	if ( Cmd_Argc() == 7 && version == OVA_NET_PROFILE_VERSION ) {
		rate = CL_PlayerConfigNumber( Cmd_Argv( 5 ), 0, 1000000 );
		snapshots = CL_PlayerConfigNumber( Cmd_Argv( 6 ), 1, 1000 );
	}
	now = Sys_Microseconds();
	CL_PlayerConfigWindow( &window, &seconds, now );

	Com_Printf( "\nOPENVAMPARENA - PLAYER CONFIG\n" );
	Com_Printf( "NETWORK (%d s, completed seconds)\n", seconds );
	if ( tick >= 0 ) {
		Com_Printf( "Server Tick Target          %d Hz\n", tick );
	} else {
		Com_Printf( "Server Tick Target          N/A\n" );
	}
	if ( snapshots > 0 ) {
		Com_Printf( "Snapshot Target (snaps)     %d /s\n", snapshots );
	} else {
		Com_Printf( "Snapshot Target (snaps)     N/A (client requests %d /s)\n", Cvar_VariableIntegerValue( "snaps" ) );
	}
	CL_PlayerConfigRatio( "Snapshots Received", window.snapshots, seconds, " /s" );
	Com_Printf( "Client Packet Limit         %d /s\n", Cvar_VariableIntegerValue( "cl_maxpackets" ) );
	CL_PlayerConfigRatio( "Client Datagrams Sent", window.sent, seconds, " /s" );
	if ( rate > 0 ) {
		Com_Printf( "Rate Limit                  %d B/s\n", rate );
	} else if ( rate == 0 && NET_IsLocalAddress( &clc.netchan.remoteAddress ) ) {
		Com_Printf( "Rate Limit                  In-process transport (no UDP rate limit)\n" );
	} else {
		Com_Printf( "Rate Limit                  N/A (client requests %d B/s)\n", Cvar_VariableIntegerValue( "rate" ) );
	}
	Com_Printf( "Usercmd Packet Duplication  %d\n", Cvar_VariableIntegerValue( "cl_packetdup" ) );

	Com_Printf( "CONNECTION\n" );
	CL_PlayerConfigRatio( "Snapshot Ping (mean)", window.pingMs, window.pingSamples, " ms" );
	if ( median >= 0 && players > 0 ) {
		Com_Printf( "Server Median Ping          %d ms (%d active)\n", median, players );
	} else {
		Com_Printf( "Server Median Ping          N/A\n" );
	}
	CL_PlayerConfigRatio( "Snapshot Jitter", window.jitterUs / 1000.0, window.jitterSamples, " ms" );
	CL_PlayerConfigRatio( "Downstream Sequence Loss", 100.0 * window.missing,
		(double)window.received + window.missing, " %" );
	CL_PlayerConfigRatio( "Snapshot Gaps >100 ms", 100.0 * window.longGaps, window.intervals, " %" );
	Com_Printf( "Connection Quality          %s\n", CL_PlayerConfigConnectionQuality( &window, seconds, now ) );

	Com_Printf( "TIME CONTROL (live client clock)\n" );
	CL_PlayerConfigRatio( "Snapshot Clock Reserve", (double)window.clockReserveMs,
		window.clockSamples, " ms (mean)" );
	CL_PlayerConfigRatio( "Clock At/After Latest", 100.0 * window.clockAtLatest,
		window.clockSamples, " % of sampled frames" );
	if ( window.clockSamples ) {
		Com_Printf( "Clock Ahead (max)           %.0f ms\n", (double)window.maxClockAheadMs );
	} else {
		Com_Printf( "Clock Ahead (max)           N/A\n" );
	}
	Com_Printf( "cl_timeNudge                %d ms [OVA AUTO / LOCKED]\n", cl_timeNudge->integer );
	Com_Printf( "Reason                      Fixed profile (adaptive control inactive)\n"
	            "Last Adjustment             N/A\n" );

	Com_Printf( "CLIENT (engine-frame cadence)\n" );
	if ( cls.rendererStarted ) {
#ifdef USE_RENDERER_DLOPEN
		const char *renderer = Cvar_VariableString( "cl_rendererActive" );
		if ( !Q_stricmp( renderer, "opengl" ) ) {
			renderer = "GL1";
		} else if ( !Q_stricmp( renderer, "opengl2" ) ) {
			renderer = "GL2";
		} else if ( !Q_stricmp( renderer, "vulkan" ) ) {
			renderer = "Vulkan";
		}
		Com_Printf( "Renderer                    %s\n", renderer[0] ? renderer : "N/A" );
#endif
		Com_Printf( "Resolution                  %dx%d\n", cls.glconfig.vidWidth, cls.glconfig.vidHeight );
	} else {
		Com_Printf( "Renderer                    N/A\nResolution                  N/A\n" );
	}
	Com_Printf( "FPS Limit (active)          %d\n", Com_ClientFpsLimit() );
	CL_PlayerConfigRatio( "Actual FPS", 1000000.0 * window.frames, (double)window.frameUs, "" );
	if ( window.frames >= 100 ) {
		unsigned int rank = ( 99 * window.frames + 99 ) / 100;
		unsigned int count = 0;
		int bin;
		for ( bin = 0; bin < PC_FRAME_BINS - 1; ++bin ) {
			count += window.frameBins[bin];
			if ( count >= rank ) {
				break;
			}
		}
		if ( bin == PC_FRAME_BINS - 1 ) {
			Com_Printf( "Frame Time P99              >= %.1f ms\n", bin * (PC_FRAME_BIN_US / 1000.0) );
		} else {
			Com_Printf( "Frame Time P99              %.1f-%.1f ms\n", bin * (PC_FRAME_BIN_US / 1000.0),
				(bin + 1) * (PC_FRAME_BIN_US / 1000.0) );
		}
	} else {
		Com_Printf( "Frame Time P99              N/A\n" );
	}

	if ( version == OVA_NET_PROFILE_VERSION ) {
		Com_Printf( "Network Profile             OVA COMPETITIVE (v%d)\n", version );
	} else {
		Com_Printf( "Network Profile             Server revision unavailable or unsupported (client v%d)\n",
			OVA_NET_PROFILE_VERSION );
	}
	Com_Printf( "Manual Network Changes      DISABLED\n\n" );
}
