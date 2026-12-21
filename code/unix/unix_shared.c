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
#define _GNU_SOURCE
#include <sched.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>
#include <stdio.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <pwd.h>
#include <dlfcn.h>
#include <libgen.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>

#include "../qcommon/q_shared.h"
#include "../qcommon/qcommon.h"

//=============================================================================

/*
================
Sys_Milliseconds
================
*/
/* base time in seconds, that's our origin
   timeval:tv_sec is an int: 
   assuming this wraps every 0x7fffffff - ~68 years since the Epoch (1970) - we're safe till 2038
   using unsigned long data type to work right with Sys_XTimeToSysTime */
unsigned long sys_timeBase = 0;
/* current time in ms, using sys_timeBase as origin
   NOTE: sys_timeBase*1000 + curtime -> ms since the Epoch
     0x7fffffff ms - ~24 days
   although timeval:tv_usec is an int, I'm not sure whether it is actually used as an unsigned int
     (which would affect the wrap period) */
int Sys_Milliseconds( void )
{
	struct timeval tp;
	int curtime;

	gettimeofday( &tp, NULL );
	
	if ( !sys_timeBase )
	{
		sys_timeBase = tp.tv_sec;
		return tp.tv_usec/1000;
	}

	curtime = (tp.tv_sec - sys_timeBase) * 1000 + tp.tv_usec / 1000;
	
	return curtime;
}


char *strlwr( char *s ) {
  if ( s==NULL ) { // bk001204 - paranoia
    assert(0);
    return s;
  }
  while (*s) {
    *s = tolower(*s);
    s++;
  }
  return s; // bk001204 - duh
}


/*
==================
Sys_RandomBytes
==================
*/
qboolean Sys_RandomBytes( byte *string, int len )
{
	FILE *fp;

	fp = fopen( "/dev/urandom", "r" );
	if( !fp )
		return qfalse;

	setvbuf( fp, NULL, _IONBF, 0 ); // don't buffer reads from /dev/urandom

	if ( fread( string, sizeof( byte ), len, fp ) != len ) {
		fclose( fp );
		return qfalse;
	}

	fclose( fp );
	return qtrue;
}


//============================================


static int Sys_ListExtFiles( const char *directory, const char *subdir, const char *extension, const char *filter, char **list, int maxfiles, int subdirs )
{
	char		search[MAX_OSPATH * 2 + MAX_QPATH + 1];
	char		filename[MAX_OSPATH * 2];
	int		nfiles;
	struct dirent	*d;
	DIR		*fdir;
	int		extLen;
	struct stat st;
	qboolean	hasPatterns;
	const char	*x;
	qboolean	dironly;

	if ( extension[0] == '/' && extension[1] == 0 ) {
		extension = "";
		dironly = qtrue;
	} else {
		dironly = qfalse;
	}

	extLen = (int)strlen( extension );
	hasPatterns = Com_HasPatterns( extension ); // contains either '?' or '*'
	if ( hasPatterns && extension[0] == '.' && extension[1] != '\0' ) {
		extension++;
	}

	nfiles = 0;

	if ( *subdir != '\0' ) {
		Com_sprintf( search, sizeof( search ), "%s/%s", directory, subdir );
	} else {
		Com_sprintf( search, sizeof( search ), "%s", directory );
	}

	if ((fdir = opendir(search)) == NULL) {
		return nfiles;
	}

	// search
	while ((d = readdir(fdir)) != NULL) {
		if ( search[0] != '\0' ) {
			Com_sprintf( filename, sizeof( filename ), "%s/%s", search, d->d_name );
		} else {
			Q_strncpyz( filename, d->d_name, sizeof( filename ) );
		}
		if (stat(filename, &st) == -1) {
			continue;
		}
		if (st.st_mode & S_IFDIR) {
			// handle recursion
			if ( subdirs > 0 ) {
				if ( !Q_streq( d->d_name, "." ) && !Q_streq( d->d_name, ".." ) ) {
					char subdir2[MAX_OSPATH * 2 + MAX_QPATH + 1];
					if ( *subdir != '\0' ) {
						Com_sprintf( subdir2, sizeof( subdir2 ), "%s/%s", subdir, d->d_name );
					} else {
						Q_strncpyz( subdir2, d->d_name, sizeof( subdir2 ) );
					}
					if ( nfiles >= maxfiles ) {
						break;
					}
					nfiles += Sys_ListExtFiles( directory, subdir2, extension, filter, list + nfiles, maxfiles - nfiles, subdirs - 1);
				}
			}
			if ( !dironly ) {
				continue;
			}
		} else {
			if ( dironly ) {
				continue;
			}
		}
		if ( *subdir != '\0' ) {
			Com_sprintf( filename, sizeof( filename ), "%s/%s", subdir, d->d_name );
		} else {
			Q_strncpyz( filename, d->d_name, sizeof( filename ) );
		}
		if ( filter != NULL && *filter != '\0' ) {
			if ( !Com_FilterPath( filter, filename ) ) {
				continue;
			}
		} else if ( *extension != '\0' ) {
			if ( hasPatterns ) {
				x = strrchr( d->d_name, '.' );
				if ( x == NULL || !Com_FilterExt( extension, x + 1 ) ) {
					continue;
				}
			} else {
				// check for exact extension
				const int length = strlen( d->d_name );
				if ( length < extLen || Q_stricmp( d->d_name + length - extLen, extension ) ) {
					continue;
				}
			}
		}
		if ( nfiles >= maxfiles ) {
			break;
		}
		list[ nfiles++ ] = FS_CopyString( filename );
	}

	closedir( fdir );

	return nfiles;
}


char** Sys_ListFiles( const char *directory, const char *extension, const char *filter, int *numfiles, int subdirs )
{
	char**	listCopy;
	char*	list[MAX_FOUND_FILES];
	int	i, nfiles;

	if ( extension == NULL ) {
		extension = "";
	}

	nfiles = Sys_ListExtFiles( directory, "", extension, filter, list, ARRAY_LEN( list ), subdirs );

	// copy list from stack, reserve extra space for NULL
	listCopy = Z_Malloc( (nfiles + 1) * sizeof( listCopy[0] ) );
	for ( i = 0; i < nfiles; i++ ) {
		listCopy[i] = list[i];
	}
	listCopy[i] = NULL;


	if ( nfiles > 1 ) {
		Com_SortList( listCopy, nfiles - 1 );
		if ( nfiles > 2 ) {
			if ( Q_streq( listCopy[0], "." ) && Q_streq( listCopy[1], ".." ) ) {
				// emulate old strgtr() function sort behavior for special entries
				char* dot1 = listCopy[0];
				char* dot2 = listCopy[1];
				for ( i = 0; i < nfiles - 2; i++ ) {
					listCopy[i] = listCopy[i + 2];
				}
				listCopy[nfiles - 2] = dot1;
				listCopy[nfiles - 1] = dot2;
			}
		}
	}

	*numfiles = nfiles;
	return listCopy;
}


/*
=================
Sys_FreeFileList
=================
*/
void Sys_FreeFileList( char **list ) {
	int		i;

	if ( !list ) {
		return;
	}

	for ( i = 0 ; list[i] ; i++ ) {
		Z_Free( list[i] );
	}

	Z_Free( list );
}


/*
=============
Sys_GetFileStats
=============
*/
qboolean Sys_GetFileStats( const char *filename, fileOffset_t *size, fileTime_t *mtime, fileTime_t *ctime ) {
	struct stat s;

	if ( stat( filename, &s ) == 0 ) {
		*size = (fileOffset_t)s.st_size;
		*mtime = (fileTime_t)s.st_mtime;
		*ctime = (fileTime_t)s.st_ctime;
		return qtrue;
	} else {
		*size = 0;
		*mtime = *ctime = 0;
		return qfalse;
	}
}


/*
=================
Sys_Mkdir
=================
*/
qboolean Sys_Mkdir( const char *path )
{

	if ( mkdir( path, 0750 ) == 0 ) {
		return qtrue;
	} else {
		if ( errno == EEXIST ) {
			return qtrue;
		} else {
			return qfalse;
		}
	}
}


/*
=================
Sys_FOpen
=================
*/
FILE *Sys_FOpen( const char *ospath, const char *mode )
{
	struct stat buf;

	// check if path exists and it is not a directory
	if ( stat( ospath, &buf ) == 0 && S_ISDIR( buf.st_mode ) )
		return NULL;

	return fopen( ospath, mode );
}


/*
==============
Sys_ResetReadOnlyAttribute
==============
*/
qboolean Sys_ResetReadOnlyAttribute( const char *ospath )
{
	return qfalse;
}


/*
=================
Sys_Pwd
=================
*/
const char *Sys_Pwd( void ) 
{
	static char pwd[ MAX_OSPATH ];

	if ( pwd[0] )
		return pwd;

	// more reliable, linux-specific
	if ( readlink( "/proc/self/exe", pwd, sizeof( pwd ) - 1 ) != -1 )
	{
		pwd[ sizeof( pwd ) - 1 ] = '\0';
		dirname( pwd );
		return pwd;
	}

	if ( !getcwd( pwd, sizeof( pwd ) ) )
	{
		pwd[0] = '\0';
	}

	return pwd;
}


/*
=================
Sys_DefaultHomePath
=================
*/
const char *Sys_DefaultHomePath( void )
{
	// Used to determine where to store user-specific files
	static char homePath[ MAX_OSPATH ];

	const char *p;

	if ( *homePath )
		return homePath;
            
	if ( (p = getenv("HOME")) != NULL ) 
	{
		Q_strncpyz( homePath, p, sizeof( homePath ) );
#ifdef MACOS_X
		Q_strcat( homePath, sizeof(homePath), "/Library/Application Support/" PRODUCT_NAME );
#else
		Q_strcat( homePath, sizeof( homePath ), "/.openvamparena" );
#endif
		if ( mkdir( homePath, 0750 ) ) 
		{
			if ( errno != EEXIST ) 
				Sys_Error( "Unable to create directory \"%s\", error is %s(%d)\n", 
					homePath, strerror( errno ), errno );
		}
		return homePath;
	}
	return ""; // assume current dir
}


/*
 ================
Sys_SteamPath
================
*/
const char *Sys_SteamPath( void )
{
	static char steamPath[ MAX_OSPATH ];
	// Disabled since Steam doesn't let you install Quake 3 on Mac/Linux
#if 0
	const char *p;

	if( ( p = getenv( "HOME" ) ) != NULL )
	{
#ifdef MACOS_X
		char *steamPathEnd = "/Library/Application Support/Steam/SteamApps/common/" STEAMPATH_NAME;
#else
		char *steamPathEnd = "/.steam/steam/SteamApps/common/" STEAMPATH_NAME;
#endif
		Com_sprintf(steamPath, sizeof(steamPath), "%s%s", p, steamPathEnd);
	}
#endif
	return steamPath;
}


#ifndef DEDICATED
static pid_t qlPreparationPid;

qboolean Sys_QLCachePath( char *path, size_t size ) {
	const char *root = getenv( "XDG_CACHE_HOME" );
	const char *prefix = "";
	int length;

	if ( !root || root[0] != '/' ) {
		root = getenv( "HOME" );
		prefix = "/.cache";
	}
	if ( !root || root[0] != '/' || size <= 24 ) return qfalse;
	length = Com_sprintf( path, size, "%s%s/openvamparena/quake-live", root, prefix );
	return length > 0 && (size_t)length < size - 24;
}

static pid_t localMapPid;

qboolean Sys_StartLocalMapGeneration( const char *script, const char *game, const char *id ) {
	char *args[] = { "/usr/bin/python3", "-I", "-B", (char *)script, "--game", (char *)game,
		"--once", (char *)id, NULL };
	posix_spawnattr_t attributes;
	int result;

	if ( localMapPid || posix_spawnattr_init( &attributes ) )
		return qfalse;
	result = posix_spawnattr_setflags( &attributes, POSIX_SPAWN_SETPGROUP );
	if ( !result ) result = posix_spawnattr_setpgroup( &attributes, 0 );
	if ( !result ) result = posix_spawn( &localMapPid, args[0], NULL, &attributes, args, environ );
	posix_spawnattr_destroy( &attributes );
	if ( result ) localMapPid = 0;
	return !result;
}

int Sys_PollLocalMapGeneration( void ) {
	int status;
	pid_t result;

	if ( !localMapPid ) return -1;
	result = waitpid( localMapPid, &status, WNOHANG );
	if ( !result || ( result < 0 && errno == EINTR ) ) return 0;
	localMapPid = 0;
	return result > 0 && WIFEXITED( status ) && !WEXITSTATUS( status ) ? 1 : -1;
}

void Sys_StopLocalMapGeneration( void ) {
	if ( !localMapPid ) return;
	kill( -localMapPid, SIGKILL );
	while ( waitpid( localMapPid, NULL, 0 ) < 0 && errno == EINTR ) {}
	localMapPid = 0;
}

qboolean Sys_StartQLPreparation( const char *script, const char *installation, const char *cache, const char *job, qboolean verifyOnly, qboolean createHQ, qboolean mapsOnly ) {
	const char *python = Cvar_VariableString( "fs_qlPython" );
	const char *home = Cvar_VariableString( "fs_homepath" );
	char legacyMapDirectory[MAX_OSPATH];
	char *args[12] = { NULL, "-I", "-B", (char *)script, (char *)installation, (char *)cache, (char *)job };
	int next = 7;
	posix_spawn_file_actions_t actions;
	posix_spawnattr_t attributes;
	int result;

	if ( !*python ) python = "/usr/bin/python3";
	if ( python[0] != '/' || qlPreparationPid ) return qfalse;
	args[0] = (char *)python;
	if ( mapsOnly ) args[next++] = "--maps-only";
	else if ( !createHQ ) args[next++] = "--base-only";
	if ( verifyOnly ) args[next++] = "--verify-only";
	if ( home[0] != '/' ||
	     Com_sprintf( legacyMapDirectory, sizeof(legacyMapDirectory), "%s/%s", home, OVA_BASEGAME ) >= sizeof(legacyMapDirectory) ) {
		Com_Printf( "OVA: Steam map migration requires an absolute profile path.\n" );
		return qfalse;
	}
	args[next++] = "--legacy-map-directory";
	args[next++] = legacyMapDirectory;
	args[next] = NULL;
	if ( posix_spawn_file_actions_init( &actions ) ) return qfalse;
	if ( posix_spawnattr_init( &attributes ) ) {
		posix_spawn_file_actions_destroy( &actions );
		return qfalse;
	}

	result = posix_spawnattr_setflags( &attributes, POSIX_SPAWN_SETPGROUP );
	if ( !result ) result = posix_spawnattr_setpgroup( &attributes, 0 );
	if ( !result ) result = posix_spawn_file_actions_addopen( &actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0 );
	if ( !result ) result = posix_spawn_file_actions_addopen( &actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0 );
	if ( !result ) {
		result = posix_spawn( &qlPreparationPid, python, &actions, &attributes, args, environ );
		if ( result == ENOENT && !*Cvar_VariableString( "fs_qlPython" ) ) {
			args[0] = "python3";
			result = posix_spawnp( &qlPreparationPid, args[0], &actions, &attributes, args, environ );
		}
	}
	posix_spawn_file_actions_destroy( &actions );
	posix_spawnattr_destroy( &attributes );
	if ( result ) {
		qlPreparationPid = 0;
		Com_Printf( "OVA: could not start Steam asset preparation: %s\n", strerror( result ) );
	}
	return !result;
}

int Sys_PollQLPreparation( void ) {
	int status;
	pid_t result;

	if ( !qlPreparationPid ) return -1;
	result = waitpid( qlPreparationPid, &status, WNOHANG );
	if ( !result || ( result < 0 && errno == EINTR ) ) return 0;
	qlPreparationPid = 0;
	if ( result <= 0 || !WIFEXITED( status ) ) {
		Com_Printf( "OVA: Steam asset preparation did not exit normally.\n" );
		return QL_PREP_FAILED;
	}
	if ( WEXITSTATUS( status ) && WEXITSTATUS( status ) != 3 && WEXITSTATUS( status ) != 4 )
		Com_Printf( "OVA: Steam asset preparation exited with status %d.\n", WEXITSTATUS( status ) );
	if ( WEXITSTATUS( status ) == 4 ) return QL_PREP_BASE_READY;
	if ( WEXITSTATUS( status ) == 3 ) return QL_PREP_NEEDS_SETUP;
	return WEXITSTATUS( status ) ? QL_PREP_FAILED : QL_PREP_READY;
}

void Sys_StopQLPreparation( void ) {
	if ( qlPreparationPid ) {
		kill( -qlPreparationPid, SIGKILL );
		while ( waitpid( qlPreparationPid, NULL, 0 ) < 0 && errno == EINTR ) {}
		qlPreparationPid = 0;
	}
}

#include "../qcommon/ova_steam_ql.inc"

static qboolean Sys_QLSelectionFile( char *path, size_t size ) {
	const char *home = getenv( "HOME" );
	return home && *home == '/' &&
		Com_sprintf( path, size, "%s/.openvamparena/quake-live-installation.path", home ) < size;
}

qboolean Sys_QLReadSelection( char *path, size_t size ) {
	char filename[MAX_OSPATH];
	FILE *file;
	size_t length;
	qboolean valid;

	if ( !Sys_QLSelectionFile( filename, sizeof( filename ) ) ) return qfalse;
	file = Sys_QLFileOpen( filename );
	if ( !file ) return qfalse;
	length = fread( path, 1, size - 1, file );
	valid = length && fgetc( file ) == EOF && !ferror( file ) && !memchr( path, '\0', length );
	fclose( file );
	path[length] = '\0';
	return valid;
}

qboolean Sys_QLSaveSelection( const char *path ) {
	char filename[MAX_OSPATH], temporary[MAX_OSPATH + 16], *separator;
	int fd;
	FILE *file;
	size_t length = strlen( path );
	qboolean valid;

	if ( !Sys_QLSelectionFile( filename, sizeof( filename ) ) ) return qfalse;
	separator = strrchr( filename, '/' );
	*separator = '\0';
	if ( mkdir( filename, 0700 ) && errno != EEXIST ) return qfalse;
	*separator = '/';
	if ( Com_sprintf( temporary, sizeof( temporary ), "%s.XXXXXX", filename ) >= sizeof( temporary ) ) return qfalse;
	fd = mkstemp( temporary );
	if ( fd < 0 ) return qfalse;
	file = fdopen( fd, "wb" );
	if ( !file ) {
		close( fd );
		unlink( temporary );
		return qfalse;
	}
	valid = fwrite( path, 1, length, file ) == length;
	if ( fclose( file ) ) valid = qfalse;
	if ( valid && !rename( temporary, filename ) ) return qtrue;
	unlink( temporary );
	return qfalse;
}

qboolean Sys_QuakeLivePath( char *path, size_t size ) {
	static const char *libraries[] = { ".local/share/Steam", ".steam/steam",
		".steam/root", ".var/app/com.valvesoftware.Steam/.local/share/Steam" };
	const char *override = Cvar_VariableString( "fs_qlSteamRoot" );
	const char *data = getenv( "XDG_DATA_HOME" );
	const char *home = getenv( "HOME" );
	char root[MAX_OSPATH];
	int i;

	if ( *override ) return Sys_QLAbsolutePath( override ) && Sys_QLFromSteamRoot( override, path, size );
	if ( data && *data == '/' && Com_sprintf( root, sizeof( root ), "%s/Steam", data ) < sizeof( root ) &&
		Sys_QLFromSteamRoot( root, path, size ) ) return qtrue;
	if ( !home || *home != '/' ) return qfalse;
	for ( i = 0; i < ARRAY_LEN( libraries ); ++i ) {
		if ( Com_sprintf( root, sizeof( root ), "%s/%s", home, libraries[i] ) < sizeof( root ) &&
			Sys_QLFromSteamRoot( root, path, size ) ) return qtrue;
	}
	return qfalse;
}
#endif

/*
=================
Sys_ShowConsole
=================
*/
void Sys_ShowConsole( int visLevel, qboolean quitOnClose )
{
	// not implemented
}


/*
========================================================================

LOAD/UNLOAD DLL

========================================================================
*/


static int dll_err_count = 0;


/*
=================
Sys_LoadLibrary
=================
*/
void *Sys_LoadLibrary( const char *name )
{
	const char *ext;
	void *handle;

	if ( FS_AllowedExtension( name, qfalse, &ext ) )
	{
		Com_Error( ERR_FATAL, "Sys_LoadLibrary: Unable to load library with '%s' extension", ext );
	}

	handle = dlopen( name, RTLD_NOW );
	return handle;
}


/*
=================
Sys_UnloadLibrary
=================
*/
void Sys_UnloadLibrary( void *handle )
{
	if ( handle != NULL )
		dlclose( handle );
}


/*
=================
Sys_LoadFunction
=================
*/
void *Sys_LoadFunction( void *handle, const char *name )
{
	const char *error;
	char buf[1024];
	void *symbol;
	size_t nlen;

	if ( handle == NULL || name == NULL || *name == '\0' ) 
	{
		dll_err_count++;
		return NULL;
	}

	dlerror(); /* clear old error state */
	symbol = dlsym( handle, name );
	error = dlerror();
	if ( error != NULL )
	{
		nlen = strlen( name ) + 1;
		if ( nlen >= sizeof( buf ) )
			return NULL;
		buf[0] = '_';
		strcpy( buf+1, name );
		dlerror(); /* clear old error state */
		symbol = dlsym( handle, buf );
	}

	if ( !symbol )
		dll_err_count++;

	return symbol;
}


/*
=================
Sys_LoadFunctionErrors
=================
*/
int Sys_LoadFunctionErrors( void )
{
	int result = dll_err_count;
	dll_err_count = 0;
	return result;
}


#ifdef USE_AFFINITY_MASK
/*
=================
Sys_GetAffinityMask
=================
*/
uint64_t Sys_GetAffinityMask( void )
{
	cpu_set_t cpu_set;

	if ( sched_getaffinity( getpid(), sizeof( cpu_set ), &cpu_set ) == 0 ) {
		uint64_t mask = 0;
		int cpu;
		for ( cpu = 0; cpu < sizeof( mask ) * 8; cpu++ ) {
			if ( CPU_ISSET( cpu, &cpu_set ) ) {
				mask |= (1ULL << cpu);
			}
		}
		return mask;
	} else {
		return 0;
	}
}


/*
=================
Sys_SetAffinityMask
=================
*/
qboolean Sys_SetAffinityMask( const uint64_t mask )
{
	cpu_set_t cpu_set;
	int cpu;

	CPU_ZERO( &cpu_set );
	for ( cpu = 0; cpu < sizeof( mask ) * 8; cpu++ ) {
		if ( mask & (1ULL << cpu) ) {
			CPU_SET( cpu, &cpu_set );
		}
	}

	if ( sched_setaffinity( getpid(), sizeof( cpu_set ), &cpu_set ) == 0 ) {
		return qtrue;
	} else {
		return qfalse;
	}
}
#endif // USE_AFFINITY_MASK
