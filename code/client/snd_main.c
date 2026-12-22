/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.
Copyright (C) 2005 Stuart Dalton (badcdev@gmail.com)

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

#include "client.h"
#include "snd_codec.h"
#include "snd_local.h"
#include "snd_public.h"

cvar_t *s_volume;
cvar_t *s_musicVolume, *s_introVolume;
qboolean s_ovaIntroPlaying;
cvar_t *s_doppler;
cvar_t *s_muteWhenMinimized;
cvar_t *s_muteWhenUnfocused;

cvar_t *s_masterVolume;
cvar_t *s_mixVolume[MIX_COUNT];

/* A local channel also carries UI clicks and funsounds. Only these registered
 * feedback resources belong to the hit/kill control (including old QVMs). */
qboolean S_IsFeedbackSound(const char *name) {
    static const char *const clips[] = {
        "hit", "hit_old", "hit0", "hit1", "hit2", "hit3", "hit4",
        "hit_teammate", "hithi", "hitlo", "impact1", "impact2", "impact3",
        "impact4", "impact5", "impact6"
    };
    char stem[MAX_QPATH];
    int i;
    if (!Q_stricmpn(name, "ova/ql/", 7) || !Q_stricmpn(name, "ova/oa/", 7)) name += 7;
    if (Q_stricmpn(name, "sound/feedback/", 15)) return qfalse;
    COM_StripExtension(name + 15, stem, sizeof(stem));
    for (i = 0; i < ARRAY_LEN(clips); ++i)
        if (!Q_stricmp(stem, clips[i])) return qtrue;
    return qfalse;
}

float S_OVADripGain( const char *name ) {
    // The three original 22050 Hz assets measure -46/-45/-45 dBFS RMS.
    if (!Q_stricmp(name,"sound/ova_gore/drip_01.wav")) return 2.34f;
    if (!Q_stricmp(name,"sound/ova_gore/drip_02.wav") ||
        !Q_stricmp(name,"sound/ova_gore/drip_03.wav")) return 2.48f;
    return 1.0f;
}

soundMix_t S_MixCategory(int channel, qboolean feedbackSound) {
    if (channel == CHAN_ANNOUNCER) return MIX_ANNOUNCER;
    if (channel == CHAN_LOCAL_SOUND && feedbackSound) return MIX_FEEDBACK;
    return MIX_EFFECTS;
}

#ifdef USE_OPENAL
cvar_t *s_muted;
#endif

static soundInterface_t si;

/*
=================
S_ValidateInterface
=================
*/
static qboolean S_ValidSoundInterface( const soundInterface_t *s )
{
	if( !s->Shutdown ) return qfalse;
	if( !s->StartSound ) return qfalse;
	if( !s->StartLocalSound ) return qfalse;
	if( !s->StartBackgroundTrack ) return qfalse;
	if( !s->StopBackgroundTrack ) return qfalse;
	if( !s->RawSamples ) return qfalse;
	if( !s->StopAllSounds ) return qfalse;
	if( !s->ClearLoopingSounds ) return qfalse;
	if( !s->AddLoopingSound ) return qfalse;
	if( !s->AddRealLoopingSound ) return qfalse;
	if( !s->StopLoopingSound ) return qfalse;
	if( !s->Respatialize ) return qfalse;
	if( !s->UpdateEntityPosition ) return qfalse;
	if( !s->Update ) return qfalse;
	if( !s->DisableSounds ) return qfalse;
	if( !s->BeginRegistration ) return qfalse;
	if( !s->RegisterSound ) return qfalse;
	if( !s->ClearSoundBuffer ) return qfalse;
	if( !s->SoundInfo ) return qfalse;
	if( !s->SoundList ) return qfalse;

	return qtrue;
}


/*
=================
S_StartSound
=================
*/
void S_StartSound( vec3_t origin, int entnum, int entchannel, sfxHandle_t sfx )
{
	if( si.StartSound ) {
		si.StartSound( origin, entnum, entchannel, sfx );
	}
}


int S_SoundDuration( sfxHandle_t sfx ) {
	return si.SoundDuration ? si.SoundDuration( sfx ) : 0;
}

qboolean S_CaptureEffectTail( qboolean fallback ) {
	return si.CaptureEffectTail ? si.CaptureEffectTail() : fallback;
}

/*
=================
S_StartLocalSound
=================
*/
void S_StartLocalSound( sfxHandle_t sfx, int channelNum )
{
	if( si.StartLocalSound ) {
		si.StartLocalSound( sfx, channelNum );
	}
}


/*
=================
S_StartBackgroundTrack
=================
*/
void S_StartBackgroundTrack( const char *intro, const char *loop )
{
	if( s_ovaIntroPlaying && (!intro || !*intro) ) return;
	if( si.StartBackgroundTrack ) {
		si.StartBackgroundTrack( intro, loop );
	}
}


/*
=================
S_StopBackgroundTrack
=================
*/
void S_StopBackgroundTrack( void )
{
	/* UI reloads must not cut the one-shot title short. */
	if( !s_ovaIntroPlaying && si.StopBackgroundTrack ) {
		si.StopBackgroundTrack( );
	}
}


/* A validated join or local map ends the menu session, including a direct
 * launch before the UI could start its music. Leave normal map audio alone. */
void S_EndMenuIntro( void )
{
	if ( Cvar_VariableIntegerValue( "ova_startupIntroState" ) < 2 )
		Cvar_Set( "ova_startupIntroState", "2" );
	if ( s_ovaIntroPlaying && si.StopBackgroundTrack ) {
		si.StopBackgroundTrack();
		Com_DPrintf( "OVA_INTRO_MUSIC stopped for game\n" );
	}
}


/*
=================
S_RawSamples
=================
*/
void S_RawSamples (int samples, int rate, int width, int channels,
		   const byte *data, float volume)
{
	if( si.RawSamples ) {
		si.RawSamples( samples, rate, width, channels, data, volume );
	}
}


/*
=================
S_StopAllSounds
=================
*/
void S_StopAllSounds( void )
{
	if( si.StopAllSounds ) {
		si.StopAllSounds();
	}
}


/*
=================
S_ClearLoopingSounds
=================
*/
void S_ClearLoopingSounds( qboolean killall )
{
	if( si.ClearLoopingSounds ) {
		si.ClearLoopingSounds( killall );
	}
}


/*
=================
S_AddLoopingSound
=================
*/
void S_AddLoopingSound( int entityNum, const vec3_t origin,
		const vec3_t velocity, sfxHandle_t sfx )
{
	if( si.AddLoopingSound ) {
		si.AddLoopingSound( entityNum, origin, velocity, sfx );
	}
}


/*
=================
S_AddRealLoopingSound
=================
*/
void S_AddRealLoopingSound( int entityNum, const vec3_t origin,
		const vec3_t velocity, sfxHandle_t sfx )
{
	if( si.AddRealLoopingSound ) {
		si.AddRealLoopingSound( entityNum, origin, velocity, sfx );
	}
}


/*
=================
S_StopLoopingSound
=================
*/
void S_StopLoopingSound( int entityNum )
{
	if( si.StopLoopingSound ) {
		si.StopLoopingSound( entityNum );
	}
}


/*
=================
S_Respatialize
=================
*/
void S_Respatialize( int entityNum, const vec3_t origin,
		vec3_t axis[3], int inwater )
{
	if( si.Respatialize ) {
		si.Respatialize( entityNum, origin, axis, inwater );
	}
}


/*
=================
S_UpdateEntityPosition
=================
*/
void S_UpdateEntityPosition( int entityNum, const vec3_t origin )
{
	if( si.UpdateEntityPosition ) {
		si.UpdateEntityPosition( entityNum, origin );
	}
}


/*
=================
S_Update
=================
*/
void S_Update( int msec )
{
#ifdef USE_OPENAL
	const qboolean muted = (!gw_active && s_muteWhenUnfocused->integer) ||
		(gw_minimized && s_muteWhenMinimized->integer);
	if ( s_muted->integer != muted ) {
		Cvar_Set( "s_muted", muted ? "1" : "0" );
	}
#endif
	if ( si.Update ) {
		si.Update( msec );
	}
}


/*
=================
S_DisableSounds
=================
*/
void S_DisableSounds( void )
{
	if( si.DisableSounds ) {
		si.DisableSounds();
	}
}


/*
=================
S_BeginRegistration
=================
*/
void S_BeginRegistration( void )
{
	if ( si.BeginRegistration ) {
		si.BeginRegistration();
	}
}


/*
=================
S_RegisterSound
=================
*/
sfxHandle_t	S_RegisterSound( const char *sample, qboolean compressed )
{
	if ( !sample || !*sample ) {
		Com_Printf( "NULL sound\n" );
		return 0;
	}

	if( si.RegisterSound ) {
		return si.RegisterSound( sample, compressed );
	} else {
		return 0;
	}
}


/*
=================
S_ClearSoundBuffer
=================
*/
void S_ClearSoundBuffer( void )
{
	if( si.ClearSoundBuffer ) {
		si.ClearSoundBuffer();
	}
}


/*
=================
S_SoundInfo
=================
*/
static void S_SoundInfo( void )
{
	if( si.SoundInfo ) {
		si.SoundInfo();
	}
}


/*
=================
S_SoundList
=================
*/
static void S_SoundList( void )
{
	if( si.SoundList ) {
		si.SoundList();
	}
}

//=============================================================================

/*
=================
S_Play_f
=================
*/
static void S_Play_f( void ) {
	int 		i;
	int			c;
	sfxHandle_t	h;

	if( !si.RegisterSound || !si.StartLocalSound ) {
		return;
	}

	c = Cmd_Argc();

	if( c < 2 ) {
		Com_Printf ("Usage: play <sound filename> [sound filename] [sound filename] ...\n");
		return;
	}

	for( i = 1; i < c; i++ ) {
		h = si.RegisterSound( Cmd_Argv(i), qfalse );

		if( h ) {
			si.StartLocalSound( h, CHAN_LOCAL_SOUND );
		}
	}
}


/*
=================
S_Music_f
=================
*/
static void S_Music_f( void ) {
	int		c;

	if( !si.StartBackgroundTrack ) {
		return;
	}

	c = Cmd_Argc();

	if ( c == 2 ) {
		si.StartBackgroundTrack( Cmd_Argv(1), NULL );
	} else if ( c == 3 ) {
		si.StartBackgroundTrack( Cmd_Argv(1), Cmd_Argv(2) );
	} else {
		Com_Printf ("Usage: music <musicfile> [loopfile]\n");
		return;
	}

}


/*
=================
S_StopMusic_f
=================
*/
static void S_StopMusic_f( void )
{
	if ( !si.StopBackgroundTrack )
		return;

	si.StopBackgroundTrack();
}


//=============================================================================

/*
=================
S_Init
=================
*/
static qboolean s_captureMixer;

qboolean S_SetCaptureMixer( qboolean active ) {
	qboolean changed = s_captureMixer != active;
	s_captureMixer = active;
	return changed;
}

void S_Init( void )
{
	cvar_t		*cv;
	qboolean	started = qfalse;

	Com_Printf( "------ Initializing Sound ------\n" );

	s_volume = Cvar_Get( "s_volume", "0.8", CVAR_ARCHIVE );
	Cvar_CheckRange( s_volume, "0", "1", CV_FLOAT );
	Cvar_SetDescription( s_volume, "Sets the gameplay effects volume." );
	Cvar_Get( "ova_startupIntroState", "0", CVAR_TEMP );
	s_introVolume = Cvar_Get( "s_introVolume", "0.20", CVAR_ARCHIVE );
	Cvar_CheckRange( s_introVolume, "0", "1", CV_FLOAT );
	Cvar_SetDescription( s_introVolume, "Volume of the once-per-launch title theme." );
	s_musicVolume = Cvar_Get( "s_musicVolume", "0.05", CVAR_ARCHIVE );
	Cvar_CheckRange( s_musicVolume, "0", "1", CV_FLOAT );
	Cvar_SetDescription( s_musicVolume, "Sets volume for in-game music only." );
	s_doppler = Cvar_Get( "s_doppler", "1", CVAR_ARCHIVE_ND );
	Cvar_CheckRange( s_doppler, "0", "1", CV_INTEGER );
	Cvar_SetDescription( s_doppler, "Enables doppler effect on moving projectiles." );
	s_muteWhenUnfocused = Cvar_Get( "s_muteWhenUnfocused", "0", CVAR_ARCHIVE );
	Cvar_CheckRange( s_muteWhenUnfocused, "0", "1", CV_INTEGER );
	Cvar_SetDescription( s_muteWhenUnfocused, "Mutes all audio while game window is unfocused." );
	s_muteWhenMinimized = Cvar_Get( "s_muteWhenMinimized", "0", CVAR_ARCHIVE );
	Cvar_CheckRange( s_muteWhenMinimized, "0", "1", CV_INTEGER );
	Cvar_SetDescription( s_muteWhenMinimized, "Mutes all audio while game is minimized." );

	s_masterVolume = Cvar_Get( "s_masterVolume", "0.65", CVAR_ARCHIVE );
	Cvar_CheckRange( s_masterVolume, "0", "1", CV_FLOAT );
	s_mixVolume[MIX_EFFECTS] = s_volume;
	s_mixVolume[MIX_FEEDBACK] = Cvar_Get( "s_hitKillVolume", s_volume->string, CVAR_ARCHIVE );
	s_mixVolume[MIX_ANNOUNCER] = Cvar_Get( "s_announcerVolume", s_volume->string, CVAR_ARCHIVE );
	Cvar_CheckRange( s_mixVolume[MIX_FEEDBACK], "0", "1", CV_FLOAT );
	Cvar_CheckRange( s_mixVolume[MIX_ANNOUNCER], "0", "1", CV_FLOAT );
#ifdef USE_OPENAL
	s_muted = Cvar_Get( "s_muted", "0", CVAR_ROM );
	Cvar_Get( "s_backend", "", CVAR_ROM );
	Cvar_Set( "s_backend", "" );
#endif
	Cvar_Get( "s_ovaAudioActive", "0", CVAR_ROM );
	Cvar_Get( "s_ovaAudioDevice", "", CVAR_ROM | CVAR_TEMP );
	Cvar_Get( "s_ovaAudioBackend", "", CVAR_ROM | CVAR_TEMP );
	Cvar_Get( "s_ovaAudioCustom", "0", CVAR_ROM | CVAR_TEMP );
	Cvar_Get( "s_ovaAudioMode", "0", CVAR_ROM | CVAR_TEMP );
	Cvar_Get( "s_ovaAudioModeSelectable", "0", CVAR_ROM | CVAR_TEMP );
	Cvar_Get( "s_ovaAudioRate", "0", CVAR_ROM | CVAR_TEMP );
	Cvar_Get( "s_ovaAudioPeriod", "0", CVAR_ROM | CVAR_TEMP );
	Cvar_Get( "s_ovaAudioBuffer", "0", CVAR_ROM | CVAR_TEMP );
	Cvar_Get( "s_ovaAudioFallback", "0", CVAR_ROM | CVAR_TEMP );
	Cvar_Get( "s_ovaAudioLatency", "-1", CVAR_ROM | CVAR_TEMP );
	S_ClearOutputReport();
	Cvar_Get( "s_ovaIntroCueState", "0", CVAR_ROM | CVAR_TEMP );
	cv = Cvar_Get( "s_initsound", "1", 0 );
	Cvar_SetDescription( cv, "Whether or not to startup the sound system." );
	// Keep the console interface usable with an inactive backend. Menu and
	// game commands can still stop music or query sound while it is disabled.
	Cmd_AddCommand( "play", S_Play_f );
	Cmd_AddCommand( "music", S_Music_f );
	Cmd_AddCommand( "stopmusic", S_StopMusic_f );
	Cmd_AddCommand( "s_list", S_SoundList );
	Cmd_AddCommand( "s_stop", S_StopAllSounds );
	Cmd_AddCommand( "s_info", S_SoundInfo );
	if ( !cv->integer ) {
		Com_Printf( "Sound disabled.\n" );
	} else {
		S_CodecInit();

#ifdef USE_OPENAL
		cv = Cvar_Get( "s_useOpenAL", "1", CVAR_ARCHIVE | CVAR_LATCH );
		if ( cv->integer && !s_captureMixer ) {
			started = S_AL_Init( &si );
			if ( !started )
				Com_Printf( "OpenAL audio is unavailable. Trying the software audio mixer.\n" );
		}
		Cvar_Set( "s_backend", started ? "OpenAL" : "" );
#endif
		if ( !started ) {
			started = S_Base_Init( &si );
			if ( started ) {
				Cvar_Set( "s_ovaAudioDevice", "System default" );
				if ( dma.driver && !Cvar_VariableString( "s_ovaAudioBackend" )[0] )
					Cvar_Set( "s_ovaAudioBackend", dma.driver );
				Cvar_SetIntegerValue( "s_ovaAudioRate", dma.speed );
#ifdef USE_OPENAL
				Cvar_Set( "s_backend", "base" );
#endif
			}
		}

		if ( started ) {
			if( !S_ValidSoundInterface( &si ) ) {
				Com_Error( ERR_FATAL, "Sound interface invalid" );
			}

			S_SoundInfo();
			Com_Printf( "Sound initialization successful.\n" );
		} else {
			Com_Printf( "No audio output could be opened. You can keep playing and retry audio in Settings.\n" );
		}
	}

#ifdef USE_OPENAL
	if ( Q_stricmp( Cvar_VariableString( "s_backend" ), "OpenAL" ) ) {
		/* Enumeration and context setup can publish capabilities before failing.
		 * Clear their reports when the software mixer or no audio is active. */
		Cvar_Set( "s_alAvailableDevices", "" );
		Cvar_Set( "s_alHrtfSupported", "0" );
		Cvar_Set( "s_alHrtfActive", "0" );
		Cvar_Set( "s_ovaEFXSupported", "0" );
		Cvar_Set( "s_ovaEFXActive", "0" );
	}
#endif
	Cvar_Set( "s_ovaAudioActive", started ? "1" : "0" );
	Com_Printf( "--------------------------------\n");
}


/*
=================
S_ClearOutputReport
=================
*/
void S_ClearOutputReport( void )
{
	Cvar_Set( "s_ovaAudioActive", "0" );
	Cvar_Set( "s_ovaAudioDevice", "" );
	Cvar_Set( "s_ovaAudioBackend", "" );
	Cvar_Set( "s_ovaAudioCustom", "0" );
	Cvar_Set( "s_ovaAudioMode", "0" );
	Cvar_Set( "s_ovaAudioModeSelectable", "0" );
	Cvar_Set( "s_ovaAudioRate", "0" );
	Cvar_Set( "s_ovaAudioPeriod", "0" );
	Cvar_Set( "s_ovaAudioBuffer", "0" );
	Cvar_Set( "s_ovaAudioFallback", "0" );
	Cvar_Set( "s_ovaAudioLatency", "-1" );
}

void S_Shutdown( void )
{
	S_ClearOutputReport();
	if ( si.StopAllSounds ) {
		si.StopAllSounds();
	}

	if ( si.Shutdown ) {
		si.Shutdown();
	}

	Com_Memset( &si, 0, sizeof( soundInterface_t ) );

	Cmd_RemoveCommand( "play" );
	Cmd_RemoveCommand( "music");
	Cmd_RemoveCommand( "stopmusic");
	Cmd_RemoveCommand( "s_list" );
	Cmd_RemoveCommand( "s_stop" );
	Cmd_RemoveCommand( "s_info" );

	S_CodecShutdown();

	cls.soundStarted = qfalse;
}
