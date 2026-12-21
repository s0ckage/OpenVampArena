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

/* The native folder picker uses the Windows 7 shell interfaces. */
#if !defined(DEDICATED) && (!defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0601)
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include "../qcommon/q_shared.h"
#include "../qcommon/qcommon.h"
#include "win_local.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <direct.h>
#include <io.h>
#include <conio.h>
#include <intrin.h>
#ifndef DEDICATED
#include <shlobj.h>
#endif

/*
================
Sys_Milliseconds
================
*/
#ifndef DEDICATED
static qboolean sys_qpcClock;
static int64_t sys_clockOriginUs;

// Called once at startup before input and worker threads. Keep the same
// origin for key durations, events and the client clock throughout the run.
void Sys_UseQpcClock( int64_t nowUs )
{
	sys_clockOriginUs = nowUs - (int64_t)Sys_Milliseconds() * 1000;
	sys_qpcClock = qtrue;
}

int Sys_ClockPhaseUs( int64_t nowUs )
{
	return sys_qpcClock ? (int)((nowUs - sys_clockOriginUs) % 1000) : -1;
}
#endif

int Sys_Milliseconds( void )
{
	static qboolean	initialized = qfalse;
	static DWORD sys_timeBase;
	int	sys_curtime;
#ifndef DEDICATED
	if ( sys_qpcClock )
		return (int)(uint32_t)((Sys_Microseconds() - sys_clockOriginUs) / 1000);
#endif

	if ( !initialized ) {
		sys_timeBase = timeGetTime();
		initialized = qtrue;
	}

	sys_curtime = timeGetTime() - sys_timeBase;

	return sys_curtime;
}


/*
================
Sys_RandomBytes
================
*/
qboolean Sys_RandomBytes( byte *string, int len )
{
	HCRYPTPROV  prov;

	if( !CryptAcquireContext( &prov, NULL, NULL,
		PROV_RSA_FULL, CRYPT_VERIFYCONTEXT ) )  {

		return qfalse;
	}

	if( !CryptGenRandom( prov, len, (BYTE *)string ) )  {
		CryptReleaseContext( prov, 0 );
		return qfalse;
	}
	CryptReleaseContext( prov, 0 );
	return qtrue;
}


#ifdef UNICODE
LPWSTR AtoW( const char *s ) 
{
	static WCHAR buffer[MAXPRINTMSG*2];
	MultiByteToWideChar( CP_ACP, 0, s, strlen( s ) + 1, (LPWSTR) buffer, ARRAYSIZE( buffer ) );
	return buffer;
}

const char *WtoA( const LPWSTR s ) 
{
	static char buffer[MAXPRINTMSG*2];
	WideCharToMultiByte( CP_ACP, 0, s, -1, buffer, ARRAYSIZE( buffer ), NULL, NULL );
	return buffer;
}
#endif


/*
================
Sys_DefaultHomePath
================
*/
const char *Sys_DefaultHomePath( void ) 
{
	static char path[MAX_OSPATH];
	const char directory[] = "\\" PRODUCT_NAME;
	const DWORD capacity = sizeof( path ) - sizeof( directory ) + 1;
	DWORD length;

	length = GetEnvironmentVariableA( "APPDATA", path, capacity );
	if ( !length || length >= capacity ) {
		return NULL;
	}

	memcpy( path + length, directory, sizeof( directory ) );
	return path;
}


/*
================
Sys_SteamPath
================
*/
const char *Sys_SteamPath( void )
{
	static TCHAR steamPath[ MAX_OSPATH ]; // will be converted from TCHAR to ANSI

#if defined(STEAMPATH_NAME) || defined(STEAMPATH_APPID)
	HKEY steamRegKey;
	DWORD pathLen = MAX_OSPATH;
	qboolean finishPath = qfalse;
#endif

#ifdef STEAMPATH_APPID
	// Assuming Steam is a 32-bit app
	if ( !steamPath[0] && RegOpenKeyEx(HKEY_LOCAL_MACHINE, AtoW("SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App " STEAMPATH_APPID), 0, KEY_QUERY_VALUE | KEY_WOW64_32KEY, &steamRegKey ) == ERROR_SUCCESS ) 
	{
		pathLen = sizeof( steamPath );
		if ( RegQueryValueEx( steamRegKey, AtoW("InstallLocation"), NULL, NULL, (LPBYTE)steamPath, &pathLen ) != ERROR_SUCCESS )
			steamPath[ 0 ] = '\0';

		RegCloseKey( steamRegKey );
	}

#ifdef STEAMPATH_NAME
	if ( !steamPath[0] && RegOpenKeyEx(HKEY_CURRENT_USER, AtoW("Software\\Valve\\Steam"), 0, KEY_QUERY_VALUE, &steamRegKey ) == ERROR_SUCCESS )
	{
		pathLen = sizeof( steamPath );
		if ( RegQueryValueEx( steamRegKey, AtoW("SteamPath"), NULL, NULL, (LPBYTE)steamPath, &pathLen ) != ERROR_SUCCESS ) {
			pathLen = sizeof( steamPath );
			if ( RegQueryValueEx( steamRegKey, AtoW("InstallPath"), NULL, NULL, (LPBYTE)steamPath, &pathLen ) != ERROR_SUCCESS )
				steamPath[ 0 ] = '\0';
		}

		if ( steamPath[ 0 ] )
			finishPath = qtrue;

		RegCloseKey( steamRegKey );
	}
#endif

	if ( steamPath[ 0 ] )
	{
		if ( pathLen == sizeof( steamPath ) )
			pathLen--;

		*( ((char*)steamPath) + pathLen )  = '\0';
#ifdef UNICODE
		strcpy( (char*)steamPath, WtoA( steamPath ) );
#endif
		if ( finishPath )
			Q_strcat( (char*)steamPath, MAX_OSPATH, "\\SteamApps\\common\\" STEAMPATH_NAME );
	}
#endif

	return (const char*)steamPath;
}


#ifndef DEDICATED
static HANDLE qlPreparationProcess;
static HANDLE qlPreparationJob;

/* Quote an absolute filesystem argument for the Windows CRT parser. Paths
 * cannot contain double quotes. A trailing separator needs doubling. */
static qboolean Sys_QLAppendArgument( char *line, size_t size, const char *path ) {
	size_t length = strlen( path ), trailing = 0, used = strlen( line );

	if ( !length || strchr( path, '"' ) ) return qfalse;
	while ( trailing < length && path[length - trailing - 1] == '\\' ) trailing++;
	if ( used + length + trailing + 4 > size ) return qfalse;
	line[used++] = ' ';
	line[used++] = '"';
	memcpy( line + used, path, length );
	used += length;
	memset( line + used, '\\', trailing );
	line[used + trailing] = '"';
	line[used + trailing + 1] = '\0';
	return qtrue;
}

static HANDLE localMapProcess;
static HANDLE localMapJob;

qboolean Sys_StartLocalMapGeneration( const char *script, const char *game, const char *id ) {
	char python[MAX_OSPATH], line[5 * MAX_OSPATH] = "";
	STARTUPINFOA startup = { 0 };
	PROCESS_INFORMATION process;
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = { 0 };
	HANDLE job;

	if ( localMapProcess ||
		Com_sprintf( python, sizeof( python ), "%s\\runtime\\python\\python.exe", Sys_DefaultPackagePath() ) >= sizeof( python ) )
		return qfalse;
	if ( !Sys_QLAppendArgument( line, sizeof( line ), python ) )
		return qfalse;
	memmove( line, line + 1, strlen( line ) );
	Q_strcat( line, sizeof( line ), " -I -B" );
	if ( !Sys_QLAppendArgument( line, sizeof( line ), script ) ||
		!Sys_QLAppendArgument( line, sizeof( line ), "--game" ) ||
		!Sys_QLAppendArgument( line, sizeof( line ), game ) ||
		!Sys_QLAppendArgument( line, sizeof( line ), "--once" ) ||
		!Sys_QLAppendArgument( line, sizeof( line ), id ) )
		return qfalse;

	job = CreateJobObjectA( NULL, NULL );
	if ( !job )
		return qfalse;
	limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	startup.cb = sizeof( startup );
	if ( !SetInformationJobObject( job, JobObjectExtendedLimitInformation, &limits, sizeof( limits ) ) ||
		!CreateProcessA( python, line, NULL, NULL, FALSE,
			CREATE_NO_WINDOW | CREATE_SUSPENDED | BELOW_NORMAL_PRIORITY_CLASS,
			NULL, NULL, &startup, &process ) ) {
		CloseHandle( job );
		return qfalse;
	}
	if ( !AssignProcessToJobObject( job, process.hProcess ) || ResumeThread( process.hThread ) == (DWORD)-1 ) {
		TerminateProcess( process.hProcess, 1 );
		CloseHandle( process.hThread );
		CloseHandle( process.hProcess );
		CloseHandle( job );
		return qfalse;
	}
	CloseHandle( process.hThread );
	localMapJob = job;
	localMapProcess = process.hProcess;
	return qtrue;
}

int Sys_PollLocalMapGeneration( void ) {
	DWORD exitCode = 1;
	DWORD state;

	if ( !localMapProcess ) return -1;
	state = WaitForSingleObject( localMapProcess, 0 );
	if ( state == WAIT_TIMEOUT ) return 0;
	if ( state == WAIT_OBJECT_0 )
		GetExitCodeProcess( localMapProcess, &exitCode );
	CloseHandle( localMapJob );
	CloseHandle( localMapProcess );
	localMapJob = localMapProcess = NULL;
	return exitCode ? -1 : 1;
}

void Sys_StopLocalMapGeneration( void ) {
	if ( !localMapProcess ) return;
	CloseHandle( localMapJob );
	WaitForSingleObject( localMapProcess, INFINITE );
	CloseHandle( localMapProcess );
	localMapJob = localMapProcess = NULL;
}

#include "win_ova_ql.inc"

qboolean Sys_QLCachePath( char *path, size_t size ) {
	static const wchar_t suffix[] = L"\\OpenVampArena\\Cache\\QuakeLive";
	wchar_t wide[MAX_OSPATH];
	DWORD length = GetEnvironmentVariableW( L"APPDATA", wide, ARRAY_LEN( wide ) );

	if ( length < 3 || length >= ARRAY_LEN( wide ) - ARRAY_LEN( suffix ) || wide[1] != L':' ||
		( wide[2] != L'\\' && wide[2] != L'/' ) ) return qfalse;
	memcpy( wide + length, suffix, sizeof( suffix ) );
	return Sys_QLWideToUTF8( wide, path, size ) && strlen( path ) + 24 < size;
}

qboolean Sys_StartQLPreparation( const char *script, const char *installation, const char *cache, const char *job, qboolean verifyOnly, qboolean createHQ, qboolean mapsOnly ) {
	const char *python = Cvar_VariableString( "fs_qlPython" );
	char packaged[MAX_OSPATH], pythonUTF8[MAX_OSPATH], scriptUTF8[MAX_OSPATH], line[10 * MAX_OSPATH];
	wchar_t executable[MAX_OSPATH], command[10 * MAX_OSPATH];
	STARTUPINFOW startup = { 0 };
	PROCESS_INFORMATION process;
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = { 0 };
	HANDLE processJob;

	if ( qlPreparationProcess ) return qfalse;

	if ( !*python ) {
		if ( Com_sprintf( packaged, sizeof( packaged ), "%s\\runtime\\python\\python.exe", Sys_DefaultPackagePath() ) >= sizeof( packaged ) )
			return qfalse;
		python = packaged;
	}
	if ( strlen( python ) < 3 || !Q_isalpha( python[0] ) || python[1] != ':' ||
		( python[2] != '\\' && python[2] != '/' ) ||
		!MultiByteToWideChar( CP_ACP, 0, python, -1, executable, ARRAY_LEN( executable ) ) ||
		!Sys_QLWideToUTF8( executable, pythonUTF8, sizeof( pythonUTF8 ) ) ||
		!Sys_QLExplicitPath( script, scriptUTF8, sizeof( scriptUTF8 ) ) ) return qfalse;
	line[0] = '\0';
	if ( !Sys_QLAppendArgument( line, sizeof( line ), pythonUTF8 ) ) return qfalse;
	memmove( line, line + 1, strlen( line ) );
	Q_strcat( line, sizeof( line ), " -I -B" );
	if ( !Sys_QLAppendArgument( line, sizeof( line ), scriptUTF8 ) ||
		!Sys_QLAppendArgument( line, sizeof( line ), installation ) ||
		!Sys_QLAppendArgument( line, sizeof( line ), cache ) ||
		!Sys_QLAppendArgument( line, sizeof( line ), job ) ||
		( !createHQ && !Sys_QLAppendArgument( line, sizeof( line ), "--base-only" ) ) ||
		( verifyOnly && !Sys_QLAppendArgument( line, sizeof( line ), "--verify-only" ) ) ||
		( mapsOnly && !Sys_QLAppendArgument( line, sizeof( line ), "--maps-only" ) ) ||
		!MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, line, -1, command, ARRAY_LEN( command ) ) ) return qfalse;

	processJob = CreateJobObjectW( NULL, NULL );
	if ( !processJob ) return qfalse;
	limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	startup.cb = sizeof( startup );
	if ( !SetInformationJobObject( processJob, JobObjectExtendedLimitInformation, &limits, sizeof( limits ) ) ||
	     !CreateProcessW( executable, command, NULL, NULL, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED | BELOW_NORMAL_PRIORITY_CLASS,
		NULL, NULL, &startup, &process ) ) {
		Com_Printf( "OVA: Steam asset preparation process failed to start (Windows error %lu).\n", GetLastError() );
		CloseHandle( processJob );
		return qfalse;
	}
	if ( !AssignProcessToJobObject( processJob, process.hProcess ) || ResumeThread( process.hThread ) == (DWORD)-1 ) {
		Com_Printf( "OVA: Steam asset preparation could not start its job (Windows error %lu).\n", GetLastError() );
		TerminateProcess( process.hProcess, 1 );
		CloseHandle( process.hThread );
		CloseHandle( process.hProcess );
		CloseHandle( processJob );
		return qfalse;
	}
	CloseHandle( process.hThread );
	qlPreparationJob = processJob;
	qlPreparationProcess = process.hProcess;
	return qtrue;
}

int Sys_PollQLPreparation( void ) {
	DWORD exitCode, state;

	if ( !qlPreparationProcess ) return -1;
	state = WaitForSingleObject( qlPreparationProcess, 0 );
	if ( state == WAIT_TIMEOUT ) return 0;
	if ( state != WAIT_OBJECT_0 || !GetExitCodeProcess( qlPreparationProcess, &exitCode ) ) exitCode = 1;
	CloseHandle( qlPreparationJob );
	CloseHandle( qlPreparationProcess );
	qlPreparationJob = qlPreparationProcess = NULL;
	if ( exitCode == 4 ) return QL_PREP_BASE_READY;
	if ( exitCode == 3 ) return QL_PREP_NEEDS_SETUP;
	return exitCode ? QL_PREP_FAILED : QL_PREP_READY;
}

void Sys_StopQLPreparation( void ) {
	if ( qlPreparationProcess ) {
		CloseHandle( qlPreparationJob );
		WaitForSingleObject( qlPreparationProcess, INFINITE );
		CloseHandle( qlPreparationProcess );
		qlPreparationJob = qlPreparationProcess = NULL;
	}
}

qboolean Sys_SteamClientRoot( char *path, size_t size ) {
	wchar_t value[MAX_OSPATH];
	HKEY key;
	DWORD bytes = sizeof(value), type;
	LONG result;
	if (RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",0,KEY_QUERY_VALUE,&key) != ERROR_SUCCESS)
		return qfalse;
	result = RegQueryValueExW(key,L"SteamPath",NULL,&type,(BYTE *)value,&bytes);
	RegCloseKey(key);
	if (result != ERROR_SUCCESS || type != REG_SZ || bytes < sizeof(*value) ||
		bytes > sizeof(value) || bytes % sizeof(*value) || value[bytes/sizeof(*value)-1] != L'\0')
		return qfalse;
	return WideCharToMultiByte(CP_ACP,0,value,-1,path,(int)size,NULL,NULL) != 0;
}

#endif

/*
================
Sys_SetAffinityMask
================
*/
#ifdef USE_AFFINITY_MASK
static HANDLE hCurrentProcess = 0;

uint64_t Sys_GetAffinityMask( void )
{
	DWORD_PTR dwProcessAffinityMask;
	DWORD_PTR dwSystemAffinityMask;

	if ( hCurrentProcess == 0 )	{
		hCurrentProcess = GetCurrentProcess();
	}

	if ( GetProcessAffinityMask( hCurrentProcess, &dwProcessAffinityMask, &dwSystemAffinityMask ) )	{
		return (uint64_t)dwProcessAffinityMask;
	}

	return 0;
}


qboolean Sys_SetAffinityMask( const uint64_t mask )
{
	DWORD_PTR dwProcessAffinityMask = (DWORD_PTR)mask;

	if ( hCurrentProcess == 0 ) {
		hCurrentProcess = GetCurrentProcess();
	}

	if ( SetProcessAffinityMask( hCurrentProcess, dwProcessAffinityMask ) )	{
		//Sleep( 0 );
		return qtrue;
	}

	return qfalse;
}
#endif // USE_AFFINITY_MASK
