/* SPDX-License-Identifier: GPL-2.0-or-later */

/* Steam stores Windows registry paths in UTF-16 and library metadata in UTF-8.
 * Keep the local provider's filesystem paths in UTF-8 inside the engine. */
static qboolean Sys_QLWideToUTF8( const wchar_t *wide, char *path, size_t size ) {
	return WideCharToMultiByte( CP_UTF8, 0, wide, -1, path, (int)size, NULL, NULL ) != 0;
}

qboolean Sys_QLExplicitPath( const char *local, char *path, size_t size ) {
	wchar_t wide[MAX_OSPATH];
	return MultiByteToWideChar( CP_ACP, 0, local, -1, wide, ARRAY_LEN( wide ) ) &&
		Sys_QLWideToUTF8( wide, path, size );
}

qboolean Sys_QLConfiguredPath( const char *name, char *path, size_t size ) {
	const char *local = Cvar_VariableString( name );
	wchar_t wideName[32], **argv;
	int argc, i;
	qboolean converted = qfalse;

	if ( !*local ) return qfalse;
	/* WinMain provides an ANSI copy. Recover the original spelling of a
	 * startup path even if it contains characters outside that code page. */
	if ( MultiByteToWideChar( CP_ACP, 0, name, -1, wideName, ARRAY_LEN( wideName ) ) &&
		(argv = CommandLineToArgvW( GetCommandLineW(), &argc )) != NULL ) {
		for ( i = argc - 3; i > 0; --i ) {
			if ( !_wcsicmp( argv[i], L"+set" ) && !_wcsicmp( argv[i + 1], wideName ) ) {
				converted = Sys_QLWideToUTF8( argv[i + 2], path, size );
				break;
			}
		}
		LocalFree( argv );
	}
	return converted || Sys_QLExplicitPath( local, path, size );
}

FILE *Sys_QLFileOpen( const char *path ) {
	wchar_t wide[MAX_OSPATH];
	if ( !MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, ARRAY_LEN( wide ) ) )
		return NULL;
	return _wfopen( wide, L"rb" );
}

static qboolean Sys_QLSelectionFile( wchar_t *path, size_t size ) {
	static const wchar_t folder[] = L"\\OpenVampArena";
	static const wchar_t leaf[] = L"\\quake-live-installation.path";
	DWORD length = GetEnvironmentVariableW( L"APPDATA", path, (DWORD)size );

	if ( !length || length + ARRAY_LEN( folder ) + ARRAY_LEN( leaf ) >= size ) return qfalse;
	memcpy( path + length, folder, sizeof( folder ) );
	length += ARRAY_LEN( folder ) - 1;
	memcpy( path + length, leaf, sizeof( leaf ) );
	return qtrue;
}

qboolean Sys_QLReadSelection( char *path, size_t size ) {
	wchar_t filename[MAX_PATH], decoded[MAX_OSPATH];
	FILE *file;
	size_t length;

	if ( !Sys_QLSelectionFile( filename, ARRAY_LEN( filename ) ) ) return qfalse;
	file = _wfopen( filename, L"rb" );
	if ( !file ) return qfalse;
	length = fread( path, 1, size - 1, file );
	if ( !length || fgetc( file ) != EOF || ferror( file ) || memchr( path, '\0', length ) ) {
		fclose( file );
		return qfalse;
	}
	fclose( file );
	path[length] = '\0';
	return MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, decoded, ARRAY_LEN( decoded ) ) != 0;
}

qboolean Sys_QLSaveSelection( const char *path ) {
	wchar_t filename[MAX_PATH], temporary[MAX_PATH + 24], *separator;
	FILE *file;
	size_t length = strlen( path );
	qboolean written;

	if ( !Sys_QLSelectionFile( filename, ARRAY_LEN( filename ) ) ) return qfalse;
	separator = wcsrchr( filename, L'\\' );
	*separator = L'\0';
	if ( !CreateDirectoryW( filename, NULL ) && GetLastError() != ERROR_ALREADY_EXISTS ) return qfalse;
	*separator = L'\\';
	if ( _snwprintf( temporary, ARRAY_LEN( temporary ), L"%ls.%lu.tmp", filename, GetCurrentProcessId() ) < 0 )
		return qfalse;
	file = _wfopen( temporary, L"wb" );
	if ( !file ) return qfalse;
	written = fwrite( path, 1, length, file ) == length;
	if ( fclose( file ) ) written = qfalse;
	if ( written && MoveFileExW( temporary, filename, MOVEFILE_REPLACE_EXISTING ) ) return qtrue;
	DeleteFileW( temporary );
	return qfalse;
}

int Sys_QLBrowseFolder( char *path, size_t size ) {
	BROWSEINFOW browse = { 0 };
	wchar_t selected[MAX_PATH];
	LPITEMIDLIST item;
	HRESULT com = CoInitializeEx( NULL, COINIT_APARTMENTTHREADED );
	int result = 0;

	if ( FAILED( com ) && com != RPC_E_CHANGED_MODE ) return -1;
	browse.hwndOwner = g_wv.hWnd;
	browse.lpszTitle = L"Choose the base game installation folder containing baseq3.";
	browse.ulFlags = BIF_RETURNONLYFSDIRS | (SUCCEEDED( com ) ? BIF_USENEWUI : 0);
	item = SHBrowseForFolderW( &browse );
	if ( item ) {
		result = SHGetPathFromIDListW( item, selected ) &&
			Sys_QLWideToUTF8( selected, path, size ) ? 1 : -1;
		CoTaskMemFree( item );
	}
	if ( SUCCEEDED( com ) ) CoUninitialize();
	return result;
}

static qboolean Sys_QLRegistryPath( HKEY hive, const wchar_t *keyName, const wchar_t *name, REGSAM view,
		char *path, size_t size ) {
	HKEY key;
	wchar_t value[MAX_OSPATH], expanded[MAX_OSPATH];
	DWORD bytes = sizeof( value ), type;
	LONG status;

	if ( RegOpenKeyExW( hive, keyName, 0, KEY_QUERY_VALUE | view, &key ) != ERROR_SUCCESS )
		return qfalse;
	status = RegQueryValueExW( key, name, NULL, &type, (LPBYTE)value, &bytes );
	RegCloseKey( key );
	if ( status != ERROR_SUCCESS || ( type != REG_SZ && type != REG_EXPAND_SZ ) ||
		bytes < sizeof( *value ) || bytes > sizeof( value ) || bytes % sizeof( *value ) ||
		value[bytes / sizeof( *value ) - 1] || !value[0] )
		return qfalse;
	if ( type == REG_EXPAND_SZ ) {
		DWORD length = ExpandEnvironmentStringsW( value, expanded, ARRAY_LEN( expanded ) );
		if ( !length || length > ARRAY_LEN( expanded ) ) return qfalse;
		return Sys_QLWideToUTF8( expanded, path, size );
	}
	return Sys_QLWideToUTF8( value, path, size );
}

#include "../qcommon/ova_steam_ql.inc"

qboolean Sys_QuakeLivePath( char *path, size_t size ) {
	static const wchar_t steam[] = L"Software\\Valve\\Steam";
	static const wchar_t app[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 282440";
	static const REGSAM views[] = { KEY_WOW64_32KEY, KEY_WOW64_64KEY };
	char root[MAX_OSPATH];
	const char *override = Cvar_VariableString( "fs_qlSteamRoot" );
	int i;

	if ( *override ) {
		return Sys_QLConfiguredPath( "fs_qlSteamRoot", root, sizeof( root ) ) &&
			Sys_QLFromSteamRoot( root, path, size );
	}
	/* Validate the archive before accepting Registry data left by a moved install. */
	for ( i = 0; i < ARRAY_LEN( views ); ++i ) {
		if ( Sys_QLRegistryPath( HKEY_LOCAL_MACHINE, app, L"InstallLocation", views[i], path, size ) &&
			Sys_QLPathReadable( path ) ) return qtrue;
	}
	if ( Sys_QLRegistryPath( HKEY_CURRENT_USER, steam, L"SteamPath", 0, root, sizeof( root ) ) &&
		Sys_QLFromSteamRoot( root, path, size ) ) return qtrue;
	for ( i = 0; i < ARRAY_LEN( views ); ++i ) {
		if ( Sys_QLRegistryPath( HKEY_LOCAL_MACHINE, steam, L"InstallPath", views[i], root, sizeof( root ) ) &&
			Sys_QLFromSteamRoot( root, path, size ) ) return qtrue;
	}
	if ( Sys_QLRegistryPath( HKEY_CURRENT_USER, steam, L"InstallPath", 0, root, sizeof( root ) ) &&
		Sys_QLFromSteamRoot( root, path, size ) ) return qtrue;
	{
		static const wchar_t *const variables[] = { L"ProgramFiles(x86)", L"ProgramFiles" };
		wchar_t directory[MAX_OSPATH];
		for ( i = 0; i < ARRAY_LEN( variables ); ++i ) {
			DWORD length = GetEnvironmentVariableW( variables[i], directory, ARRAY_LEN( directory ) );
			if ( length && length + ARRAY_LEN( L"/Steam" ) <= ARRAY_LEN( directory ) ) {
				memcpy( directory + length, L"/Steam", sizeof( L"/Steam" ) );
				if ( Sys_QLWideToUTF8( directory, root, sizeof( root ) ) &&
					Sys_QLFromSteamRoot( root, path, size ) ) return qtrue;
			}
		}
	}
	return qfalse;
}
