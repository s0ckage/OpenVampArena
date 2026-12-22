/* Client console aliases. Bodies use the ordinary command buffer so that
 * exec, vstr, wait and button releases retain their normal ordering. */
#define MAX_ALIASES 256
#define MAX_ALIAS_DEPTH 16

typedef struct {
	char name[64];
	char body[MAX_CMD_LINE - 80]; // leave room for a quoted archive line
} cmdAlias_t;

typedef struct {
	char name[64];
	char key[12], time[12];
	int remaining;
} aliasFrame_t;

static cmdAlias_t aliases[MAX_ALIASES];
static int aliasCount;
static aliasFrame_t aliasStack[MAX_ALIAS_DEPTH];
static int aliasDepth, aliasExpansions;

static void Cmd_ResetAliasStack( void ) {
	aliasDepth = 0;
}

static cmdAlias_t *Cmd_FindAlias( const char *name ) {
	int i;
	for ( i = 0; i < aliasCount; ++i ) {
		if ( !Q_stricmp( aliases[i].name, name ) )
			return &aliases[i];
	}
	return NULL;
}

static void Cmd_PrintAlias( const cmdAlias_t *alias ) {
	Com_Printf( "alias %s \"%s\"\n", alias->name, alias->body );
}

static void Cmd_Alias_f( void ) {
	const char *name = Cmd_Argv( 1 );
	const char *body;
	cmdAlias_t *alias;
	int i;

	if ( Cmd_Argc() == 1 ) {
		for ( i = 0; i < aliasCount; ++i )
			Cmd_PrintAlias( &aliases[i] );
		Com_Printf( "%d aliases\n", aliasCount );
		return;
	}

	alias = Cmd_FindAlias( name );
	if ( Cmd_Argc() == 2 ) {
		if ( alias ) Cmd_PrintAlias( alias );
		else Com_Printf( "Unknown alias %s\n", name );
		return;
	}

	body = Cmd_ArgsFrom( 2 );
	// Only names and bodies that can round-trip as one quoted CFG line.
	if ( !*name || strlen( name ) >= sizeof( alias->name ) ||
	     name[strspn( name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_+-." )] ||
	     strlen( body ) >= sizeof( alias->body ) || strpbrk( body, "\"\r\n" ) ) {
		Com_Printf( "Invalid alias name or body\n" );
		return;
	}
	if ( Cmd_FindCommand( name ) || Cvar_FindVar( name ) ) {
		Com_Printf( "Alias conflicts with existing command or variable %s\n", name );
		return;
	}
	if ( !alias ) {
		if ( aliasCount >= MAX_ALIASES ) {
			Com_Printf( "No free alias slots\n" );
			return;
		}
		alias = &aliases[aliasCount++];
		Q_strncpyz( alias->name, name, sizeof( alias->name ) );
	} else if ( !strcmp( alias->body, body ) ) {
		return;
	}
	Q_strncpyz( alias->body, body, sizeof( alias->body ) );
	cvar_modifiedFlags |= CVAR_ARCHIVE;
}

// The OVA startup profile is declarative. Read only local alias definitions
// and binds to those aliases. Leave other autoexec commands to explicit exec.
void Cmd_LoadAliasLines( char *text ) {
	char *next;
	int pass;
	for ( pass = 0; pass < 2; ++pass ) {
		char *line = text;
		while ( line && *line ) {
			next = strchr( line, '\n' );
			if ( next ) *next = '\0';
			if ( strlen( line ) < MAX_CMD_LINE ) {
				Cmd_TokenizeString( line );
				if ( !pass && Cmd_Argc() >= 3 && !Q_stricmp( Cmd_Argv( 0 ), "alias" ) )
					Cmd_Alias_f();
				if ( pass && Cmd_Argc() == 3 && !Q_stricmp( Cmd_Argv( 0 ), "bind" ) &&
				     Cmd_FindAlias( Cmd_Argv( 2 ) ) )
					Cmd_ExecuteString( line );
			}
			if ( next ) *next++ = '\n';
			line = next;
		}
	}
}

static void Cmd_Unalias_f( void ) {
	cmdAlias_t *alias;
	if ( Cmd_Argc() != 2 ) {
		Com_Printf( "Usage: unalias <name>\n" );
		return;
	}
	alias = Cmd_FindAlias( Cmd_Argv( 1 ) );
	if ( alias ) {
		--aliasCount;
		*alias = aliases[aliasCount];
		cvar_modifiedFlags |= CVAR_ARCHIVE;
	}
}

static void Cmd_UnaliasAll_f( void ) {
	if ( aliasCount ) {
		aliasCount = 0;
		cvar_modifiedFlags |= CVAR_ARCHIVE;
	}
}

void Cmd_WriteAliases( fileHandle_t f ) {
	int i;
	FS_Printf( f, "unaliasall" Q_NEWLINE );
	for ( i = 0; i < aliasCount; ++i )
		FS_Printf( f, "alias %s \"%s\"" Q_NEWLINE, aliases[i].name, aliases[i].body );
}

// Track byte ranges, not execution frames. A wait may split an expansion
// over many frames. Appended key events stay outside the expansion.
static void Cmd_AliasInserted( int pos, int bytes ) {
	int i;
	for ( i = 0; i < aliasDepth; ++i ) {
		if ( pos <= aliasStack[i].remaining )
			aliasStack[i].remaining += bytes;
	}
}

static qboolean Cmd_RunAlias( void ) {
	const cmdAlias_t *alias = Cmd_FindAlias( Cmd_Argv( 0 ) );
	aliasFrame_t *frame;
	int i, bytes;
	if ( !alias ) return qfalse;
	if ( !alias->body[0] ) return qtrue;
	for ( i = 0; i < aliasDepth; ++i ) {
		if ( !Q_stricmp( aliasStack[i].name, alias->name ) ) {
			Com_Printf( "Recursive alias stopped: %s\n", alias->name );
			return qtrue;
		}
	}
	if ( !aliasDepth ) aliasExpansions = 0;
	bytes = (int)strlen( alias->body ) + 1;
	if ( aliasDepth >= MAX_ALIAS_DEPTH || ++aliasExpansions > MAX_ALIASES ||
	     bytes > cmd_text.maxsize - cmd_text.cursize ) {
		Com_Printf( "Alias expansion limit: %s\n", alias->name );
		return qtrue;
	}

	frame = &aliasStack[aliasDepth];
	Q_strncpyz( frame->name, alias->name, sizeof( frame->name ) );
	frame->remaining = bytes;
	frame->key[0] = '\0';
	if ( (alias->name[0] == '+' || alias->name[0] == '-') && Cmd_Argc() == 3 ) {
		Cmd_ArgvBuffer( 1, frame->key, sizeof( frame->key ) );
		Cmd_ArgvBuffer( 2, frame->time, sizeof( frame->time ) );
	} else if ( aliasDepth ) {
		Q_strncpyz( frame->key, frame[-1].key, sizeof( frame->key ) );
		Q_strncpyz( frame->time, frame[-1].time, sizeof( frame->time ) );
	}
	Cbuf_InsertText( alias->body );
	++aliasDepth;
	return qtrue;
}

static void Cmd_ExecuteBuffered( const char *line, int bytes ) {
	int i;
	for ( i = 0; i < aliasDepth; ++i ) {
		aliasStack[i].remaining -= bytes;
		if ( aliasStack[i].remaining < 0 ) aliasStack[i].remaining = 0;
	}
	// Keep the last instruction inside its parent during dispatch. Otherwise
	// a tail call back into the same alias would evade the recursion guard.
	Cmd_Dispatch( line, qtrue );
	while ( aliasDepth && !aliasStack[aliasDepth - 1].remaining )
		--aliasDepth;
}
