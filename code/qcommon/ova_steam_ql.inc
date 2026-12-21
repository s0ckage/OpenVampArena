/* SPDX-License-Identifier: GPL-2.0-or-later */

typedef enum { QL_VDF_END, QL_VDF_TEXT, QL_VDF_OPEN, QL_VDF_CLOSE, QL_VDF_INVALID } qlVdfToken_t;

static qlVdfToken_t Sys_QLVdfToken( const char **input, char *word, size_t size ) {
	const char *p = *input;
	qboolean quoted;
	size_t length = 0;

	for (;;) {
		while ( *p && (unsigned char)*p <= ' ' ) ++p;
		if ( p[0] != '/' || p[1] != '/' ) break;
		while ( *p && *p != '\n' ) ++p;
	}
	*input = p;
	if ( !*p ) return QL_VDF_END;
	if ( *p == '{' || *p == '}' ) {
		*input = p + 1;
		return *p == '{' ? QL_VDF_OPEN : QL_VDF_CLOSE;
	}
	quoted = *p == '"';
	if ( quoted ) ++p;
	while ( *p ) {
		char c = *p;
		if ( quoted ) {
			if ( c == '"' ) break;
			if ( c == '\\' && ( p[1] == '\\' || p[1] == '"' ) ) c = *++p;
		} else if ( (unsigned char)c <= ' ' || c == '}' || c == '{' || c == '"' ) break;
		if ( length + 1 < size ) word[length] = c;
		++length;
		++p;
	}
	if ( quoted && *p != '"' ) return QL_VDF_INVALID;
	*input = quoted ? p + 1 : p;
	word[length < size ? length : 0] = '\0';
	return QL_VDF_TEXT;
}

static char *Sys_QLReadVdf( const char *root, const char *leaf ) {
	char path[MAX_OSPATH];
	char *data = NULL;
	long length;
	FILE *file;

	if ( Com_sprintf( path, sizeof( path ), "%s/steamapps/%s", root, leaf ) >= sizeof( path ) ) return NULL;
	file = Sys_QLFileOpen( path );
	if ( !file ) return NULL;
	if ( !fseek( file, 0, SEEK_END ) && (length = ftell( file )) > 0 && length <= 2 * 1024 * 1024 &&
		!fseek( file, 0, SEEK_SET ) ) {
		data = malloc( (size_t)length + 1 );
		if ( data ) {
			if ( fread( data, 1, length, file ) == (size_t)length ) data[length] = '\0';
			else {
				free( data );
				data = NULL;
			}
		}
	}
	fclose( file );
	return data;
}

static qboolean Sys_QLAbsolutePath( const char *path ) {
#ifdef _WIN32
	return strlen( path ) >= 3 && Q_isalpha( path[0] ) && path[1] == ':' && strchr( "/\\", path[2] );
#else
	return path[0] == '/';
#endif
}

static qboolean Sys_QLPathReadable( const char *root ) {
	char archive[MAX_OSPATH];

	if ( !Sys_QLAbsolutePath( root ) ||
		Q_stristr( root, "/steamapps/workshop/" ) || Q_stristr( root, "\\steamapps\\workshop\\" ) ||
		Com_sprintf( archive, sizeof( archive ), "%s/baseq3/pak00.pk3", root ) >= sizeof( archive ) )
		return qfalse;
	return FS_QLStockArchiveReadable( archive );
}

static const char *Sys_QLVdfStart( const char *data ) {
	if ( !strncmp( data, "\xef\xbb\xbf", 3 ) ) return data + 3;
	return data;
}

static qboolean Sys_QLFromManifest( const char *root, char *path, size_t size ) {
	char key[MAX_OSPATH], value[MAX_OSPATH], directory[MAX_OSPATH] = "";
	char *manifest = Sys_QLReadVdf( root, "appmanifest_282440.acf" );
	const char *input;
	qboolean found = qfalse, app = qfalse;

	if ( !manifest ) return qfalse;
	input = Sys_QLVdfStart( manifest );
	if ( Sys_QLVdfToken( &input, key, sizeof( key ) ) == QL_VDF_TEXT && !Q_stricmp( key, "AppState" ) &&
		Sys_QLVdfToken( &input, value, sizeof( value ) ) == QL_VDF_OPEN ) {
		int depth = 1;
		qlVdfToken_t token;
		while ( depth && (token = Sys_QLVdfToken( &input, key, sizeof( key ) )) == QL_VDF_TEXT ) {
			token = Sys_QLVdfToken( &input, value, sizeof( value ) );
			if ( token == QL_VDF_OPEN ) {
				do {
					token = Sys_QLVdfToken( &input, value, sizeof( value ) );
					if ( token == QL_VDF_OPEN ) ++depth;
					if ( token == QL_VDF_CLOSE ) --depth;
				} while ( depth && token != QL_VDF_END && token != QL_VDF_INVALID );
				depth = token == QL_VDF_CLOSE ? 1 : 0;
			} else if ( token != QL_VDF_TEXT ) break;
			else if ( !Q_stricmp( key, "appid" ) ) app = !strcmp( value, "282440" );
			else if ( !Q_stricmp( key, "installdir" ) ) Q_strncpyz( directory, value, sizeof( directory ) );
		}
		if ( app && directory[0] && strcmp( directory, "." ) && strcmp( directory, ".." ) &&
			!strpbrk( directory, "/\\:" ) &&
			Com_sprintf( path, size, "%s/steamapps/common/%s", root, directory ) < (int)size )
			found = Sys_QLPathReadable( path );
	}
	free( manifest );
	return found;
}

static qboolean Sys_QLFromSteamRoot( const char *root, char *path, size_t size ) {
	char key[MAX_OSPATH], value[MAX_OSPATH];
	char *libraries;
	const char *input;
	int depth = 0;
	qboolean found = qfalse;

	if ( Sys_QLFromManifest( root, path, size ) ) return qtrue;
	libraries = Sys_QLReadVdf( root, "libraryfolders.vdf" );
	if ( !libraries ) return qfalse;
	input = Sys_QLVdfStart( libraries );
	if ( Sys_QLVdfToken( &input, key, sizeof( key ) ) == QL_VDF_TEXT && !Q_stricmp( key, "libraryfolders" ) &&
		Sys_QLVdfToken( &input, value, sizeof( value ) ) == QL_VDF_OPEN ) depth = 1;
	while ( depth && !found ) {
		qlVdfToken_t token = Sys_QLVdfToken( &input, key, sizeof( key ) );
		if ( token == QL_VDF_CLOSE ) {
			--depth;
			continue;
		}
		if ( token != QL_VDF_TEXT ) break;
		token = Sys_QLVdfToken( &input, value, sizeof( value ) );
		if ( token == QL_VDF_OPEN ) ++depth;
		else if ( token != QL_VDF_TEXT ) break;
		else if ( (depth == 2 && !Q_stricmp( key, "path" )) ||
			(depth == 1 && *key && strspn( key, "0123456789" ) == strlen( key )) ) {
			if ( Sys_QLAbsolutePath( value ) )
				found = Sys_QLFromManifest( value, path, size );
		}
	}
	free( libraries );
	return found;
}

#ifdef _WIN32
/* Manual selection must stay on the chosen drive. Do not silently follow
 * a different library from libraryfolders.vdf when resolving a volume. */
static qboolean Sys_QLResolveSelection(const char *folder, char *out, size_t size) {
    static const char *const libraries[] = {
        "", "SteamLibrary", "Steam", "Program Files (x86)/Steam", "Program Files/Steam"
    };
    static const char *const locations[] = {
        "steamapps/common/Quake Live", "common/Quake Live", "Quake Live", "QuakeLive"
    };
    char root[MAX_OSPATH], library[MAX_OSPATH], candidate[MAX_OSPATH];
    char *p;
    size_t i, j, len;
    if (!folder || !out || !size || !Sys_QLAbsolutePath(folder) ||
        strlen(folder) >= sizeof(root) || strpbrk(folder, "\";\r\n")) return qfalse;
    Q_strncpyz(root, folder, sizeof(root));
    for (p = root; *p; ++p) if (*p == '\\') *p = '/';
    if (Q_stristr(root, "/steamapps/workshop/") || strstr(root, "/../")) return qfalse;
    len = strlen(root);
    while (len > 3 && root[len-1] == '/') root[--len] = 0;
    if (len > 7 && !Q_stricmp(root+len-7, "/baseq3")) root[len-=7] = 0;
    if (len < size && Sys_QLPathReadable(root)) {
        Q_strncpyz(out, root, size);
        return qtrue;
    }
    if (len == 3) root[--len] = 0;
    for (i = 0; i < sizeof(libraries)/sizeof(libraries[0]); ++i) {
        if (len + 1 + strlen(libraries[i]) >= sizeof(library)) continue;
        Com_sprintf(library, sizeof(library), "%s%s%s", root, i ? "/" : "", libraries[i]);
        if (Sys_QLFromManifest(library, candidate, sizeof(candidate)) && strlen(candidate) < size) {
            Q_strncpyz(out, candidate, size);
            return qtrue;
        }
        for (j = 0; j < (i ? 1 : sizeof(locations)/sizeof(locations[0])); ++j) {
            if (strlen(library) + 1 + strlen(locations[j]) >= sizeof(candidate)) continue;
            Com_sprintf(candidate, sizeof(candidate), "%s/%s", library, locations[j]);
            if (strlen(candidate) < size && Sys_QLPathReadable(candidate)) {
                Q_strncpyz(out, candidate, size);
                return qtrue;
            }
        }
    }
    return qfalse;
}
#endif
