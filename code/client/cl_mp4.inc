/* SPDX-License-Identifier: GPL-2.0-or-later */
/* FFmpeg runs as a separate process. The capture path only sends AVI packets
 * and uses a fixed set of options. No shell, linked codec or bundled binary. */
#ifndef _WIN32
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;
#endif

#define MP4_WRITE_TIMEOUT 5000
#define MP4_FINISH_TIMEOUT 30000
#define MP4_MIB (UINT64_C(1024) * 1024)
#define MP4_DISK_RESERVE (256 * MP4_MIB)
#define MP4_RESOURCE_INTERVAL 1000
#define MP4_PROGRESS_INTERVAL 4000

static struct {
#ifdef _WIN32
	HANDLE input, process, event;
#else
	int input;
	pid_t process;
#endif
	qboolean failed;
	const char *stopMessage;
	unsigned resourcesCheckedAt;
	unsigned progressAt;
	int progressFrames;
	qboolean slowReported;
	uint64_t estimateBytesPerSecond;
	char directory[MAX_OSPATH * 2];
	char destination[MAX_OSPATH * 2];
	char temporary[MAX_OSPATH * 2];
	char log[MAX_OSPATH * 2];
	char nonce[17];
} mp4;

/* Report space available to this process, including user quotas. On FAT the
 * remaining room in a single file can be smaller than the volume free space. */
static qboolean MP4_OutputSpace( uint64_t *available, uint64_t *fileRoom ) {
	*fileRoom = UINT64_MAX;
#ifdef _WIN32
	wchar_t path[ARRAY_LEN(mp4.directory)], volume[ARRAY_LEN(mp4.directory)], type[32];
	ULARGE_INTEGER bytes;
	DWORD flags;

	if ( !MultiByteToWideChar( CP_ACP, 0, mp4.directory, -1, path, ARRAY_LEN(path) ) ||
		!GetDiskFreeSpaceExW( path, &bytes, NULL, NULL ) )
		return qfalse;
	*available = bytes.QuadPart;
	if ( GetVolumePathNameW( path, volume, ARRAY_LEN(volume) ) &&
		GetVolumeInformationW( volume, NULL, 0, NULL, NULL, &flags, type, ARRAY_LEN(type) ) ) {
		if ( flags & FILE_READ_ONLY_VOLUME ) return qfalse;
		if ( !wcscmp( type, L"FAT" ) || !wcscmp( type, L"FAT32" ) ) {
			wchar_t output[ARRAY_LEN(mp4.temporary)];
			WIN32_FILE_ATTRIBUTE_DATA info;
			if ( MultiByteToWideChar( CP_ACP, 0, mp4.temporary, -1, output, ARRAY_LEN(output) ) &&
				GetFileAttributesExW( output, GetFileExInfoStandard, &info ) )
				*fileRoom = info.nFileSizeHigh ? 0 : UINT32_MAX - info.nFileSizeLow;
			else
				*fileRoom = UINT32_MAX;
		}
	}
#else
	struct statvfs volume;
	if ( statvfs( mp4.directory, &volume ) || (volume.f_flag & ST_RDONLY) || !volume.f_frsize )
		return qfalse;
	*available = volume.f_bavail > UINT64_MAX / volume.f_frsize ?
		UINT64_MAX : (uint64_t)volume.f_bavail * volume.f_frsize;
#endif
	return qtrue;
}

static qboolean MP4_CheckWritable( void ) {
#ifdef _WIN32
	wchar_t path[ARRAY_LEN(mp4.temporary)];
	HANDLE handle;
	if ( !MultiByteToWideChar( CP_ACP, 0, mp4.temporary, -1, path, ARRAY_LEN(path) ) ) return qfalse;
	handle = CreateFileW( path, GENERIC_WRITE, 0, NULL, CREATE_NEW,
		FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL );
	if ( !WIN32_HANDLE_VALID( handle ) ) return qfalse;
	return CloseHandle( handle ) != 0;
#else
	int handle = open( mp4.temporary, O_WRONLY | O_CREAT | O_EXCL, 0600 );
	if ( handle < 0 ) return qfalse;
	close( handle );
	return unlink( mp4.temporary ) == 0;
#endif
}

static uint64_t MP4_AvailablePhysicalMemory( void ) {
#ifdef _WIN32
	MEMORYSTATUSEX memory = { sizeof(memory) };
	return GlobalMemoryStatusEx( &memory ) ? memory.ullAvailPhys : 0;
#elif defined(_SC_AVPHYS_PAGES)
	const long pages = sysconf( _SC_AVPHYS_PAGES );
	const long pageBytes = sysconf( _SC_PAGESIZE );
	return pages >= 0 && pageBytes > 0 ? MAX( (uint64_t)pages * pageBytes, 1u ) : 0;
#else
	return 0;
#endif
}

static qboolean MP4_Preflight( int height ) {
	const int fps = cl_aviFrameRate->integer;
	const int outputHeight = height ? height & ~1 : cls.captureHeight & ~1;
	const uint64_t outputWidth = height ?
		2 * (((uint64_t)cls.captureWidth * outputHeight + cls.captureHeight) / (2 * cls.captureHeight)) :
		(uint64_t)(cls.captureWidth & ~1);
	const uint64_t pixelsPerSecond = outputWidth * outputHeight * fps;
	const double seconds = CL_ReplayCaptureSecondsLeft();
	uint64_t available, fileRoom, usable, runway;
	uint64_t memory;
	char message[128];

	if ( outputWidth < 2 || outputHeight < 2 || outputWidth > 8192 ||
		outputHeight > 2160 || outputWidth * outputHeight > 4096u * 2160u ||
		pixelsPerSecond > UINT64_C(1000000000) ||
		(uint64_t)cls.captureWidth * cls.captureHeight * fps > UINT64_C(1000000000) ) {
		CL_ReplayCaptureFeedback( "Recording is too large. Reduce recording resolution or frame rate." );
		Com_Printf( "MP4 capture exceeds the supported workload limit. Reduce recording resolution or frame rate.\n" );
		return qfalse;
	}
	memory = MP4_AvailablePhysicalMemory();
	if ( memory && memory < 128 * MP4_MIB + 24 * outputWidth * outputHeight +
		8 * (uint64_t)cls.captureWidth * cls.captureHeight ) {
		CL_ReplayCaptureFeedback( "Not enough available memory for this recording. Try a lower resolution." );
		Com_Printf( "MP4 recording needs more working memory. Close other applications or lower the recording resolution.\n" );
		return qfalse;
	}
	if ( re.VideoCaptureMemoryAvailable && !re.VideoCaptureMemoryAvailable( qtrue ) ) {
		CL_ReplayCaptureFeedback( "Graphics memory is low. Lower the game render resolution or close other applications." );
		Com_Printf( "MP4 needs graphics memory for frame capture. Lower the game render resolution or close other applications.\n" );
		return qfalse;
	}
	if ( !MP4_OutputSpace( &available, &fileRoom ) || !MP4_CheckWritable() ) {
		CL_ReplayCaptureFeedback( "Cannot use the videos folder. Check that the drive is writable." );
		Com_Printf( "Cannot check available MP4 space or write to %s. Check the drive and folder permissions.\n", mp4.directory );
		return qfalse;
	}

	/* An estimate for variable bitrate. Keep a separate reserve and recheck
	 * the actual volume throughout capture. Never treat the estimate as a cap. */
	mp4.estimateBytesPerSecond = MAX( MP4_MIB, pixelsPerSecond / 120u ) + 24000;
	runway = MAX( 32 * MP4_MIB, 4 * mp4.estimateBytesPerSecond );
	usable = MIN( available > MP4_DISK_RESERVE ? available - MP4_DISK_RESERVE : 0, fileRoom );
	Com_Printf( "MP4 space: %.0f MiB available, %.0f MiB kept free, about %.1f MiB/s estimated.\n",
		available / (double)MP4_MIB, MP4_DISK_RESERVE / (double)MP4_MIB,
		mp4.estimateBytesPerSecond / (double)MP4_MIB );
	if ( seconds > 0.0 )
		Com_Printf( "MP4 estimated recording size: about %.0f MiB for %.0f seconds.\n",
			seconds * mp4.estimateBytesPerSecond / MP4_MIB, seconds );
	else
		Com_Printf( "MP4 estimated recording time available: about %.0f minutes.\n",
			usable / (60.0 * mp4.estimateBytesPerSecond) );
	if ( usable < runway || (seconds > 0.0 && seconds * mp4.estimateBytesPerSecond > usable - runway) ) {
		Com_sprintf( message, sizeof(message), "Not enough disk space for this recording. About %.0f MiB usable. Try a shorter clip.", usable / (double)MP4_MIB );
		CL_ReplayCaptureFeedback( message );
		Com_Printf( "%s You can also free space or lower the recording resolution or frame rate.\n", message );
		return qfalse;
	}
	mp4.resourcesCheckedAt = (unsigned)Sys_Milliseconds();
	mp4.stopMessage = NULL;
	return qtrue;
}

static qboolean MP4_MustStopForResources( void ) {
	const unsigned now = (unsigned)Sys_Milliseconds();
	const uint64_t runway = MAX( 32 * MP4_MIB, 4 * mp4.estimateBytesPerSecond );
	uint64_t available, fileRoom;

	if ( now - mp4.resourcesCheckedAt < MP4_RESOURCE_INTERVAL ) return qfalse;
	mp4.resourcesCheckedAt = now;
	if ( !MP4_OutputSpace( &available, &fileRoom ) ||
			available < MP4_DISK_RESERVE + runway || fileRoom < runway ) {
		mp4.stopMessage = "Recording stopped at the disk limit. MP4 saved in the videos folder.";
		Com_Printf( "MP4 reached the disk reserve or file size limit, or free space became unavailable. Closing the recording now.\n" );
	} else if ( re.VideoCaptureMemoryAvailable && !re.VideoCaptureMemoryAvailable( qfalse ) ) {
		mp4.stopMessage = "Recording stopped because graphics memory is low. MP4 saved in the videos folder.";
		Com_Printf( "Graphics memory became low during MP4 recording. Saving the recording now. Lower the game render resolution before trying again.\n" );
	}
	return mp4.stopMessage != NULL;
}

static void MP4_ReportProgress( int frames, int targetRate ) {
	const unsigned now = (unsigned)Sys_Milliseconds();
	const unsigned elapsed = now - mp4.progressAt;
	const int written = frames - mp4.progressFrames;
	double rate, remaining;

	if ( CL_ReplayCapturePaused() ) {
		mp4.progressAt = now;
		mp4.progressFrames = frames;
		return;
	}
	if ( targetRate <= 0 || elapsed < MP4_PROGRESS_INTERVAL ) return;
	mp4.progressAt = now;
	mp4.progressFrames = frames;
	if ( written <= 0 ) return;
	rate = written * 1000.0 / elapsed;
	remaining = CL_ReplayCaptureSecondsLeft();
	Com_DPrintf( "MP4 capture progress: %.1f of %i frames/s, %i video frames delivered.\n",
		rate, targetRate, frames );
	if ( !mp4.slowReported && rate < targetRate * 0.8 ) {
		char message[128];
		mp4.slowReported = qtrue;
		if ( remaining > 0 ) {
			Com_sprintf( message, sizeof(message),
				"Recording is slower than real time. About %.0f s remaining at this rate.",
				remaining * targetRate / rate );
		} else {
			Q_strncpyz( message, "Recording is slower than real time. Try a lower resolution or frame rate.", sizeof(message) );
		}
		CL_ReplayCaptureFeedback( message );
		Com_Printf( "%s\n", message );
	}
}

#ifdef _WIN32
static qboolean MP4_FindWindowsEncoder( const char *encoder, wchar_t *executable, DWORD capacity ) {
	DWORD result;
	if ( *encoder ) {
		if ( !MultiByteToWideChar( CP_ACP, 0, encoder, -1, executable, capacity ) )
			return qfalse;
	} else {
		DWORD size;
		wchar_t *path;
		size = GetEnvironmentVariableW( L"PATH", NULL, 0 );
		result = 0;
		if ( size && size <= 32768 ) {
			path = malloc( size * sizeof(*path) );
			if ( !path ) return qfalse;
			result = GetEnvironmentVariableW( L"PATH", path, size );
			if ( result && result < size )
				result = SearchPathW( path, L"ffmpeg.exe", NULL, capacity, executable, NULL );
			else
				result = 0;
			free( path );
		}
		if ( !result || result >= capacity ) {
			static const wchar_t portable[] = L"tools\\ffmpeg.exe";
			wchar_t *name;
			DWORD attributes;
			result = GetModuleFileNameW( NULL, executable, capacity );
			if ( !result || result >= capacity ) return qfalse;
			name = wcsrchr( executable, L'\\' );
			if ( !name || (size_t)(name + 1 - executable) + ARRAY_LEN(portable) > capacity )
				return qfalse;
			memcpy( name + 1, portable, sizeof(portable) );
			attributes = GetFileAttributesW( executable );
			if ( attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) ) {
				char packaged[MAX_OSPATH];
				const char *root = Sys_DefaultPackagePath();
				const int written = Com_sprintf( packaged, sizeof(packaged), "%s\\tools\\ffmpeg.exe", root );
				if ( written < 0 || (size_t)written >= sizeof(packaged) ||
				     !MultiByteToWideChar( CP_ACP, 0, packaged, -1, executable, capacity ) )
					return qfalse;
				attributes = GetFileAttributesW( executable );
				if ( attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) )
					return qfalse;
			}
		}
	}
	return qtrue;
}

static qboolean MP4_ProbeWindowsEncoder( const wchar_t *executable, const char *filter, const char *video ) {
	char command[1024];
	wchar_t options[1024];
	STARTUPINFOW startup = { sizeof(startup) };
	PROCESS_INFORMATION process = { 0 };
	DWORD status = 1;

	Com_sprintf( command, sizeof(command),
		"ffmpeg -nostdin -v quiet -xerror -f lavfi -i color=c=black:s=%ix%i:r=%i "
		"-f lavfi -i anullsrc=r=48000:cl=stereo -vf %s -frames:v 1 -t 0.1 "
		"%s -pix_fmt yuv420p -c:a aac -f null -",
		MAX(2, cls.captureWidth & ~1), MAX(2, cls.captureHeight & ~1), cl_aviFrameRate->integer,
		filter, video );
	if ( !MultiByteToWideChar( CP_ACP, 0, command, -1, options, ARRAY_LEN(options) ) ||
		!CreateProcessW( executable, options, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &startup, &process ) )
		return qfalse;
	CloseHandle( process.hThread );
	if ( WaitForSingleObject( process.hProcess, 1500 ) == WAIT_OBJECT_0 )
		GetExitCodeProcess( process.hProcess, &status );
	else
		TerminateProcess( process.hProcess, 1 );
	CloseHandle( process.hProcess );
	return status == 0;
}

static const char *MP4_SelectWindowsVideo( const wchar_t *executable, const char *filter, const char *quality,
	char *video, size_t size ) {
	if ( Cvar_VariableIntegerValue( "cl_mp4Hardware" ) ) {
		const int qp = 12 + atoi( quality );
		Com_sprintf( video, size, "-c:v h264_amf -rc cqp -qp_i %i -qp_p %i", qp, qp );
		if ( MP4_ProbeWindowsEncoder( executable, filter, video ) ) return "H.264 (AMD AMF)";
		Com_sprintf( video, size, "-c:v h264_nvenc -rc constqp -qp %i", qp );
		if ( MP4_ProbeWindowsEncoder( executable, filter, video ) ) return "H.264 (NVIDIA NVENC)";
	}
	Com_sprintf( video, size, "-c:v mpeg4 -q:v %s", quality );
	return MP4_ProbeWindowsEncoder( executable, filter, video ) ? "MPEG-4 (software)" : NULL;
}

static qboolean Capture_CreateWindowsPipe( const wchar_t *name, HANDLE *input, HANDLE *event, HANDLE *reader ) {
	SECURITY_ATTRIBUTES inherit = { sizeof(inherit), NULL, TRUE };
	HANDLE writer = CreateNamedPipeW( name, PIPE_ACCESS_OUTBOUND | FILE_FLAG_OVERLAPPED |
		FILE_FLAG_FIRST_PIPE_INSTANCE, PIPE_TYPE_BYTE | PIPE_REJECT_REMOTE_CLIENTS, 1, 65536, 0, 0, NULL );
	HANDLE ready, client;
	if ( !WIN32_HANDLE_VALID( writer ) ) return qfalse;
	ready = CreateEventW( NULL, TRUE, FALSE, NULL );
	client = ready ? CreateFileW( name, GENERIC_READ, 0, &inherit, OPEN_EXISTING, 0, NULL ) : INVALID_HANDLE_VALUE;
	if ( !WIN32_HANDLE_VALID( client ) ) {
		if ( ready ) CloseHandle( ready );
		CloseHandle( writer );
		return qfalse;
	}
	*input = writer;
	*event = ready;
	*reader = client;
	return qtrue;
}

static qboolean Capture_LaunchWindowsEncoder( const wchar_t *executable, wchar_t *options,
	HANDLE reader, HANDLE log, PROCESS_INFORMATION *process ) {
	typedef BOOL (WINAPI *InitializeAttributes)( LPPROC_THREAD_ATTRIBUTE_LIST, DWORD, DWORD, PSIZE_T );
	typedef BOOL (WINAPI *UpdateAttributes)( LPPROC_THREAD_ATTRIBUTE_LIST, DWORD, DWORD_PTR, PVOID,
		SIZE_T, PVOID, PSIZE_T );
	typedef void (WINAPI *DeleteAttributes)( LPPROC_THREAD_ATTRIBUTE_LIST );
	HMODULE kernel = GetModuleHandleW( L"kernel32.dll" );
	InitializeAttributes initialize = (InitializeAttributes)GetProcAddress( kernel, "InitializeProcThreadAttributeList" );
	UpdateAttributes update = (UpdateAttributes)GetProcAddress( kernel, "UpdateProcThreadAttribute" );
	DeleteAttributes destroy = (DeleteAttributes)GetProcAddress( kernel, "DeleteProcThreadAttributeList" );
	STARTUPINFOEXW startup = { 0 };
	HANDLE handles[] = { reader, log };
	SIZE_T bytes = 0;
	LPPROC_THREAD_ATTRIBUTE_LIST attributes;
	qboolean started = qfalse;

	startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
	startup.StartupInfo.hStdInput = reader;
	startup.StartupInfo.hStdOutput = log;
	startup.StartupInfo.hStdError = log;
	if ( !initialize || !update || !destroy ) {
		startup.StartupInfo.cb = sizeof(startup.StartupInfo);
		return CreateProcessW( executable, options, NULL, NULL, TRUE, CREATE_NO_WINDOW,
			NULL, NULL, &startup.StartupInfo, process ) != 0;
	}

	/* The encoder needs the pipe reader and its own log. */
	initialize( NULL, 1, 0, &bytes );
	attributes = bytes ? malloc( bytes ) : NULL;
	if ( attributes && initialize( attributes, 1, 0, &bytes ) ) {
		if ( update( attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
			handles, sizeof(handles), NULL, NULL ) ) {
			startup.StartupInfo.cb = sizeof(startup);
			startup.lpAttributeList = attributes;
			started = CreateProcessW( executable, options, NULL, NULL, TRUE,
				CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT,
				NULL, NULL, &startup.StartupInfo, process ) != 0;
		}
		destroy( attributes );
	}
	free( attributes );
	return started;
}

static qboolean MP4_StartProcess( const char *encoder, const char *filter, const char *quality ) {
	wchar_t executable[32768], options[4096], pipeName[128];
	wchar_t logPath[ARRAY_LEN(mp4.log)], pipeNonce[ARRAY_LEN(mp4.nonce)];
	char command[4096], video[128];
	const char *encoderName;
	HANDLE reader = INVALID_HANDLE_VALUE, log = INVALID_HANDLE_VALUE;
	SECURITY_ATTRIBUTES inherit = { sizeof(inherit), NULL, TRUE };
	PROCESS_INFORMATION process = { 0 };
	qboolean started = qfalse;

	if ( !MP4_FindWindowsEncoder( encoder, executable, ARRAY_LEN(executable) ) ) return qfalse;
	encoderName = MP4_SelectWindowsVideo( executable, filter, quality, video, sizeof(video) );
	if ( !encoderName ) {
		Com_Printf( "No MP4 encoder accepted this configuration. Check FFmpeg or lower the resolution or frame rate.\n" );
		return qfalse;
	}
	/* The executable is passed separately. Windows filesystem paths cannot
	 * contain double quotes, and the options only contain checked integers. */
	Com_sprintf( command, sizeof(command),
		"ffmpeg -nostdin -hide_banner -loglevel warning -xerror -n -f avi -i pipe:0 -map 0:v:0 -map 0:a:0 -vf %s %s -pix_fmt yuv420p -c:a aac -b:a 192k -movflags +faststart -f mp4 \"%s\"",
		filter, video, mp4.temporary );
	if ( !MultiByteToWideChar( CP_ACP, 0, command, -1, options, ARRAY_LEN(options) ) ||
		!MultiByteToWideChar( CP_ACP, 0, mp4.log, -1, logPath, ARRAY_LEN(logPath) ) ||
		!MultiByteToWideChar( CP_ACP, 0, mp4.nonce, -1, pipeNonce, ARRAY_LEN(pipeNonce) ) )
		return qfalse;

	swprintf( pipeName, ARRAY_LEN(pipeName), L"\\\\.\\pipe\\OVA-MP4-%lu-%ls",
		(unsigned long)GetCurrentProcessId(), pipeNonce );
	if ( !Capture_CreateWindowsPipe( pipeName, &mp4.input, &mp4.event, &reader ) ) return qfalse;
	log = CreateFileW( logPath, GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL );
	if ( WIN32_HANDLE_VALID( log ) )
		started = Capture_LaunchWindowsEncoder( executable, options, reader, log, &process );
	CloseHandle( reader );
	if ( WIN32_HANDLE_VALID( log ) ) CloseHandle( log );
	if ( started ) {
		mp4.process = process.hProcess;
		Cvar_Set( "cl_mp4EncoderActive", encoderName );
		if ( Cvar_VariableIntegerValue( "cl_mp4Hardware" ) && !Q_stricmp( encoderName, "MPEG-4 (software)" ) )
			Com_Printf( "Hardware video encoding is unavailable. Using software encoding at the selected resolution and frame rate.\n" );
		Com_Printf( "MP4 video encoder: %s\n", encoderName );
		CloseHandle( process.hThread );
	} else {
		if ( mp4.event ) CloseHandle( mp4.event );
		CloseHandle( mp4.input );
		mp4.input = NULL;
		mp4.event = NULL;
	}
	return started;
}

static qboolean Capture_WriteWindowsPipe( HANDLE input, HANDLE event, const void *data, unsigned size ) {
	OVERLAPPED operation = { 0 };
	DWORD written = 0;
	qboolean complete;
	if ( !size ) return qtrue;
	operation.hEvent = event;
	ResetEvent( event );
	complete = WriteFile( input, data, size, &written, &operation ) != 0;
	if ( !complete && GetLastError() == ERROR_IO_PENDING ) {
		if ( WaitForSingleObject( event, MP4_WRITE_TIMEOUT ) != WAIT_OBJECT_0 ) {
			CancelIo( input );
			GetOverlappedResult( input, &operation, &written, TRUE );
			return qfalse;
		}
		complete = GetOverlappedResult( input, &operation, &written, FALSE ) != 0;
	}
	return complete && written == size;
}

static qboolean Capture_JoinWindowsEncoder( HANDLE input, HANDLE process, HANDLE event, qboolean commit ) {
	DWORD status = 1;
	CloseHandle( input );
	if ( !commit || WaitForSingleObject( process, MP4_FINISH_TIMEOUT ) != WAIT_OBJECT_0 ) {
		TerminateProcess( process, 1 );
		WaitForSingleObject( process, MP4_WRITE_TIMEOUT );
	} else {
		GetExitCodeProcess( process, &status );
	}
	CloseHandle( process );
	CloseHandle( event );
	return status == 0;
}

static qboolean MP4_Write( const void *data, unsigned size ) {
	return Capture_WriteWindowsPipe( mp4.input, mp4.event, data, size );
}

static qboolean MP4_Join( qboolean commit ) {
	return Capture_JoinWindowsEncoder( mp4.input, mp4.process, mp4.event, commit );
}

static qboolean MP4_Publish( void ) {
	wchar_t source[ARRAY_LEN(mp4.temporary)], target[ARRAY_LEN(mp4.destination)];
	return MultiByteToWideChar( CP_ACP, 0, mp4.temporary, -1, source, ARRAY_LEN(source) ) &&
		MultiByteToWideChar( CP_ACP, 0, mp4.destination, -1, target, ARRAY_LEN(target) ) &&
		MoveFileW( source, target );
}
#else
static int MP4_SpawnUnix( pid_t *process, const char *encoder, const char **args,
	const posix_spawn_file_actions_t *actions ) {
	int result = posix_spawnp( process, args[0], actions, NULL, (char *const *)args, environ );
	if ( !*encoder && (result == ENOENT || result == EACCES) ) {
		/* play.sh starts the executable from bin/ but puts tools/ at the
		 * game base. Also accept the traditional beside-executable layout. */
		const char *locations[] = { Cvar_VariableString( "fs_basepath" ), Sys_DefaultAppPath() };
		const char *program = args[0];
		char portable[MAX_OSPATH];
		size_t i;

		for ( i = 0; i < ARRAY_LEN(locations) && (result == ENOENT || result == EACCES); ++i ) {
			int length;
			if ( *locations[i] != '/' || (i && !strcmp(locations[i], locations[0])) )
				continue;
			length = Com_sprintf( portable, sizeof(portable), "%s/tools/ffmpeg", locations[i] );
			if ( length < 0 || (size_t)length >= sizeof(portable) )
				continue;
			args[0] = portable;
			result = posix_spawn( process, portable, actions, NULL, (char *const *)args, environ );
			args[0] = program;
			if ( !result && process == &mp4.process )
				Com_Printf( "MP4 portable FFmpeg: %s\n", portable );
		}
	}
	return result;
}

static qboolean MP4_WaitUnix( pid_t process, unsigned timeout ) {
	const unsigned start = Sys_Milliseconds();
	const struct timespec interval = { 0, 10000000 };
	int status;
	while ( (unsigned)Sys_Milliseconds() - start < timeout ) {
		pid_t child = waitpid( process, &status, WNOHANG );
		if ( child > 0 ) return WIFEXITED(status) && !WEXITSTATUS(status);
		if ( child < 0 && errno != EINTR ) return qfalse;
		nanosleep( &interval, NULL );
	}
	kill( process, SIGKILL );
	while ( waitpid( process, &status, 0 ) < 0 && errno == EINTR ) {}
	return qfalse;
}

#ifdef __linux__
static qboolean MP4_FindVaapiDevice( char *device, size_t size ) {
	struct stat info;
	int i;

	if ( !Cvar_VariableIntegerValue( "cl_mp4Hardware" ) || access( "/dev/dri", X_OK ) )
		return qfalse;
	for ( i = 128; i < 192; ++i ) {
		Com_sprintf( device, size, "/dev/dri/renderD%i", i );
		if ( !stat( device, &info ) && S_ISCHR(info.st_mode) && !access( device, R_OK | W_OK ) )
			return qtrue;
	}
	return qfalse;
}
#endif

static qboolean MP4_ProbeUnix( const char *encoder, const char *program, const char *device,
	const char *filter, const char *quality ) {
	char source[64];
	const char *prefix[] = { program, "-nostdin", "-v", "error", "-xerror" };
	const char *capture[] = { "-f", "lavfi", "-i", source, "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo",
		"-vf", filter, "-frames:v", "1", "-t", "0.1", "-c:v", device ? "h264_vaapi" : "mpeg4",
		device ? "-qp" : "-q:v", quality, "-c:a", "aac", "-f", "null", "-", NULL };
	const char *args[ARRAY_LEN(prefix) + 2 + ARRAY_LEN(capture)];
	size_t argc = ARRAY_LEN(prefix);
	posix_spawn_file_actions_t actions;
	pid_t process;
	int result;

	Com_sprintf( source, sizeof(source), "color=c=black:s=%ix%i:r=%i",
		MAX(2, cls.captureWidth & ~1), MAX(2, cls.captureHeight & ~1), cl_aviFrameRate->integer );
	Com_Memcpy( args, prefix, sizeof(prefix) );
	if ( device ) {
		args[argc++] = "-vaapi_device";
		args[argc++] = device;
	}
	Com_Memcpy( args + argc, capture, sizeof(capture) );
	if ( posix_spawn_file_actions_init( &actions ) ) return qfalse;
	result = posix_spawn_file_actions_addopen( &actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0 );
	if ( !result ) result = posix_spawn_file_actions_adddup2( &actions, STDOUT_FILENO, STDERR_FILENO );
	if ( !result ) result = MP4_SpawnUnix( &process, encoder, args, &actions );
	posix_spawn_file_actions_destroy( &actions );
	return !result && MP4_WaitUnix( process, 1500 );
}

static qboolean MP4_StartProcess( const char *encoder, const char *filter, const char *quality ) {
	const char *program = *encoder ? encoder : "ffmpeg";
	const char *args[] = { program, "-nostdin", "-hide_banner", "-loglevel", "warning", "-xerror", "-n",
		"-f", "avi", "-i", "pipe:0", "-map", "0:v:0", "-map", "0:a:0", "-vf", filter,
		"-c:v", "mpeg4", "-q:v", quality, "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k",
		"-movflags", "+faststart", "-f", "mp4", mp4.temporary, NULL };
	int channel[2], log, result;
	posix_spawn_file_actions_t actions;
#ifdef __linux__
	char device[32], uploaded[128], qp[8];
	const char *hardwareArgs[] = { program, "-nostdin", "-hide_banner", "-loglevel", "warning", "-xerror", "-n",
		"-vaapi_device", device, "-f", "avi", "-i", "pipe:0", "-map", "0:v:0", "-map", "0:a:0", "-vf", uploaded,
		"-c:v", "h264_vaapi", "-qp", qp, "-c:a", "aac", "-b:a", "192k",
		"-movflags", "+faststart", "-f", "mp4", mp4.temporary, NULL };
	qboolean vaapi = qfalse;

	if ( MP4_FindVaapiDevice( device, sizeof(device) ) ) {
		Com_sprintf( uploaded, sizeof(uploaded), "%s,format=nv12,hwupload", filter );
		Com_sprintf( qp, sizeof(qp), "%i", 12 + atoi(quality) );
		vaapi = MP4_ProbeUnix( encoder, program, device, uploaded, qp );
	}
	if ( !vaapi )
#endif
	if ( !MP4_ProbeUnix( encoder, program, NULL, filter, quality ) ) {
		Com_Printf( "No MP4 encoder accepted this configuration. Check FFmpeg or lower the resolution or frame rate.\n" );
		return qfalse;
	}

	if ( socketpair( AF_UNIX, SOCK_STREAM, 0, channel ) ) return qfalse;
	log = open( mp4.log, O_WRONLY | O_CREAT | O_EXCL, 0600 );
	if ( log == -1 ) {
		close( channel[0] );
		close( channel[1] );
		return qfalse;
	}
	result = posix_spawn_file_actions_init( &actions );
	if ( !result ) {
		result = posix_spawn_file_actions_adddup2( &actions, channel[1], STDIN_FILENO );
		if ( !result ) result = posix_spawn_file_actions_adddup2( &actions, log, STDOUT_FILENO );
		if ( !result ) result = posix_spawn_file_actions_adddup2( &actions, log, STDERR_FILENO );
		if ( !result && channel[0] > STDERR_FILENO ) result = posix_spawn_file_actions_addclose( &actions, channel[0] );
		if ( !result && channel[1] > STDERR_FILENO ) result = posix_spawn_file_actions_addclose( &actions, channel[1] );
		if ( !result && log > STDERR_FILENO ) result = posix_spawn_file_actions_addclose( &actions, log );
		if ( !result ) {
#ifdef __linux__
			if ( vaapi ) {
				result = MP4_SpawnUnix( &mp4.process, encoder, hardwareArgs, &actions );
				if ( result ) vaapi = qfalse;
			}
			if ( !vaapi )
#endif
				result = MP4_SpawnUnix( &mp4.process, encoder, args, &actions );
		}
		posix_spawn_file_actions_destroy( &actions );
	}
	close( log );
	close( channel[1] );
	if ( result ) {
		close( channel[0] );
		return qfalse;
	}
	mp4.input = channel[0];
	fcntl( mp4.input, F_SETFD, FD_CLOEXEC );
#ifdef __linux__
	Cvar_Set( "cl_mp4EncoderActive", vaapi ? "H.264 (VA-API)" : "MPEG-4 (software)" );
#else
	Cvar_Set( "cl_mp4EncoderActive", "MPEG-4 (software)" );
#endif
	if ( Cvar_VariableIntegerValue( "cl_mp4Hardware" ) &&
		!Q_stricmp( Cvar_VariableString( "cl_mp4EncoderActive" ), "MPEG-4 (software)" ) )
		Com_Printf( "Hardware video encoding is unavailable. Using software encoding at the selected resolution and frame rate.\n" );
	Com_Printf( "MP4 video encoder: %s\n", Cvar_VariableString( "cl_mp4EncoderActive" ) );
#ifdef SO_NOSIGPIPE
	{
		int on = 1;
		setsockopt( mp4.input, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on) );
	}
#endif
	return qtrue;
}

static qboolean MP4_Write( const void *data, unsigned size ) {
	const byte *cursor = data;
	const unsigned start = Sys_Milliseconds();
	while ( size ) {
		struct pollfd writable = { mp4.input, POLLOUT, 0 };
		unsigned elapsed = (unsigned)Sys_Milliseconds() - start;
		ssize_t written;
		int flags = MSG_DONTWAIT;
		if ( elapsed >= MP4_WRITE_TIMEOUT ) return qfalse;
		if ( poll( &writable, 1, MP4_WRITE_TIMEOUT - elapsed ) < 1 ) {
			if ( errno == EINTR ) continue;
			return qfalse;
		}
#ifdef MSG_NOSIGNAL
		flags |= MSG_NOSIGNAL;
#endif
		written = send( mp4.input, cursor, size, flags );
		if ( written < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) ) continue;
		if ( written <= 0 ) return qfalse;
		cursor += written;
		size -= written;
	}
	return qtrue;
}

static qboolean MP4_Join( qboolean commit ) {
	close( mp4.input );
	return MP4_WaitUnix( mp4.process, commit ? MP4_FINISH_TIMEOUT : 0 );
}

static qboolean MP4_Publish( void ) {
	if ( link( mp4.temporary, mp4.destination ) ) return qfalse;
	remove( mp4.temporary );
	return qtrue;
}
#endif

static qboolean MP4_Start( const char *name ) {
	const char *encoder = Cvar_VariableString( "cl_mp4Encoder" );
	int height = Cvar_VariableIntegerValue( "cl_mp4Height" );
	char filter[96], quality[8], *separator;
	byte random[8];
	unsigned i;
	static const char digits[] = "0123456789abcdef";

	if ( !Sys_RandomBytes( random, sizeof(random) ) ) return qfalse;
	for ( i = 0; i < sizeof(random); ++i ) {
		mp4.nonce[2*i] = digits[random[i] >> 4];
		mp4.nonce[2*i + 1] = digits[random[i] & 15];
	}
	mp4.nonce[16] = '\0';
	Q_strncpyz( mp4.destination, FS_BuildOSPath( FS_GetHomePath(), FS_GetCurrentGameDir(), name ), sizeof(mp4.destination) );
	if ( strlen(mp4.destination) + sizeof(".0000000000000000.encoder.log") > sizeof(mp4.log) ||
		FS_CreatePath( mp4.destination ) ) {
		CL_ReplayCaptureFeedback( "Cannot write to the videos directory." );
		Com_Printf( "MP4 output path is unavailable. Check write access to the videos directory.\n" );
		return qfalse;
	}
	Com_sprintf( mp4.temporary, sizeof(mp4.temporary), "%s.%s.partial", mp4.destination, mp4.nonce );
	Com_sprintf( mp4.log, sizeof(mp4.log), "%s.%s.encoder.log", mp4.destination, mp4.nonce );
	Q_strncpyz( mp4.directory, mp4.destination, sizeof(mp4.directory) );
	separator = strrchr( mp4.directory, PATH_SEP );
	if ( !separator ) return qfalse;
	*separator = '\0';
	if ( !MP4_Preflight( height ) ) return qfalse;

	if ( height ) {
		Com_sprintf( filter, sizeof(filter), "scale=-2:%i,setsar=1", MAX(2, height & ~1) );
	} else {
		Q_strncpyz( filter, "scale=trunc(iw/2)*2:trunc(ih/2)*2,setsar=1", sizeof(filter) );
	}
	Com_sprintf( quality, sizeof(quality), "%i", Cvar_VariableIntegerValue( "cl_mp4Quality" ) );
	mp4.failed = qfalse;
	if ( !MP4_StartProcess( encoder, filter, quality ) ) {
		CL_ReplayCaptureFeedback( "Could not start FFmpeg. See console for setup." );
		Com_Printf( "Cannot start the MP4 encoder. Install FFmpeg in PATH or set cl_mp4Encoder to its executable. Check %s if present.\n", mp4.log );
#ifdef _WIN32
		Com_Printf( "A portable FFmpeg can also be placed in tools/ffmpeg.exe beside OpenVampArena.\n" );
#else
		Com_Printf( "A portable FFmpeg can also be placed in tools/ffmpeg at the Linux client package root.\n" );
#endif
		return qfalse;
	}
	mp4.progressAt = (unsigned)Sys_Milliseconds();
	mp4.progressFrames = 0;
	mp4.slowReported = qfalse;
	return qtrue;
}

static qboolean MP4_Finish( qboolean commit ) {
	Cvar_Set( "cl_mp4EncoderActive", "" );
	if ( MP4_Join( commit ) && commit && MP4_Publish() ) {
		remove( mp4.log );
		CL_ReplayCaptureFeedback( mp4.stopMessage ? mp4.stopMessage : "MP4 recording saved in the videos folder." );
		Com_Printf( "Saved MP4 recording: %s\n", mp4.destination );
		return qtrue;
	}
	remove( mp4.temporary );
	CL_ReplayCaptureFeedback( "MP4 could not be saved. See console for details." );
	Com_Printf( "MP4 recording could not be saved. Check the encoder, free space, write permissions and whether the destination already exists. Encoder log: %s\n", mp4.log );
	return qfalse;
}
