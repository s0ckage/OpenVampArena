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
#include "client.h"

/*

key up events are sent even if in console mode

*/

field_t		g_consoleField;
field_t		chatField;
qboolean	chat_team;

int			chat_playerNum;

static void Field_CharEvent( field_t *edit, int ch );

/*
=============================================================================

EDIT FIELDS

=============================================================================
*/


/*
===================
Field_Draw

Handles horizontal scrolling and cursor blinking
x, y, and width are in pixels
===================
*/
static int Field_VisibleCells( const char *text, const char *end, qboolean plain ) {
	int cells = 0;
	while ( text < end ) {
		if ( !plain && text + 1 < end && Q_IsColorString( text ) ) {
			text += 2;
		} else {
			Q_DecodeUTF8( &text );
			++cells;
		}
	}
	return cells;
}

static void Field_VariableSizeDraw( field_t *edit, int x, int y, int width, int size,
		qboolean showCursor, qboolean noColorEscape ) {
	const char *text = edit->buffer;
	const char *cursor = text + edit->cursor;
	const char *start = text, *end;
	char visible[MAX_EDIT_LINE];
	int cells = Field_VisibleCells( text, cursor, noColorEscape );
	int color = COLOR_WHITE;
	const int limit = MAX( 1, edit->widthInChars - 1 );

	// Keep scrolling and the blinking caret on Unicode character boundaries.
	while ( start < cursor && cells >= limit ) {
		if ( !noColorEscape && start + 1 < cursor && Q_IsColorString( start ) ) {
			color = start[1];
			start += 2;
		} else {
			Q_DecodeUTF8( &start );
			--cells;
		}
	}
	edit->scroll = start - text;

	for ( end = start, cells = 0; *end && cells < limit; ) {
		if ( !noColorEscape && Q_IsColorString( end ) ) {
			end += 2;
		} else {
			Q_DecodeUTF8( &end );
			++cells;
		}
	}
	memcpy( visible, start, end - start );
	visible[end - start] = '\0';

	if ( size == smallchar_width ) {
		SCR_DrawSmallStringExt( x, y, visible, g_color_table[ColorIndexFromChar( color )], qfalse, noColorEscape );
		if ( *end ) SCR_DrawSmallChar( x + limit * size, y, '>' );
		if ( showCursor && !(cls.realtime & 256) )
			SCR_DrawSmallChar( x + Field_VisibleCells( start, cursor, noColorEscape ) * size,
				y, key_overstrikeMode ? 11 : 10 );
	} else {
		SCR_DrawStringExt( x, y, size, visible, g_color_table[ColorIndexFromChar( color )], qfalse, noColorEscape );
		if ( *end ) SCR_DrawBigString( x + limit * size, y, ">", 1.0f, qtrue );
		if ( showCursor && !(cls.realtime & 256) ) {
			char caret[2] = { key_overstrikeMode ? 11 : 10, 0 };
			SCR_DrawBigString( x + Field_VisibleCells( start, cursor, noColorEscape ) * size,
				y, caret, 1.0f, qtrue );
		}
	}
}


void Field_Draw( field_t *edit, int x, int y, int width, qboolean showCursor, qboolean noColorEscape )
{
	Field_VariableSizeDraw( edit, x, y, width, smallchar_width, showCursor, noColorEscape );
}


void Field_BigDraw( field_t *edit, int x, int y, int width, qboolean showCursor, qboolean noColorEscape )
{
	Field_VariableSizeDraw( edit, x, y, width, bigchar_width, showCursor, noColorEscape );
}


/*
================
Field_Paste
================
*/
static void Field_Paste( field_t *edit ) {
	char	*cbd;
	const char *cursor;

	cbd = Sys_GetClipboardData();

	if ( !cbd ) {
		return;
	}

	// send as if typed, so insert / overstrike works properly
	for ( cursor = cbd; *cursor; ) {
		const unsigned int scalar = Q_DecodeUTF8( &cursor );
		if ( scalar < ' ' || scalar == 127 ) break;
		Field_CharEvent( edit, scalar );
	}

	Z_Free( cbd );
}


/*
=================
Field_NextWord
=================
*/
static void Field_SeekWord( field_t *edit, int direction )
{
	if ( direction > 0 ) {
		while ( edit->buffer[ edit->cursor ] == ' ' )
			edit->cursor++;
		while ( edit->buffer[ edit->cursor ] != '\0' && edit->buffer[ edit->cursor ] != ' ' )
			edit->cursor++;
		while ( edit->buffer[ edit->cursor ] == ' ' )
			edit->cursor++;
	} else {
		while ( edit->cursor > 0 && edit->buffer[ edit->cursor-1 ] == ' ' )
			edit->cursor--;
		while ( edit->cursor > 0 && edit->buffer[ edit->cursor-1 ] != ' ' )
			edit->cursor--;
		if ( edit->cursor == 0 && ( edit->buffer[ 0 ] == '/' || edit->buffer[ 0 ] == '\\' ) )
			edit->cursor++;
	}
}


/*
=================
Field_KeyDownEvent

Performs the basic line editing functions for the console,
in-game talk, and menu fields

Key events are used for non-printable characters, others are gotten from char events.
=================
*/
static int Field_NextChar(const char *s, int pos) {
	if (s[pos]) {
		++pos;
		while (((unsigned char)s[pos] & 0xc0) == 0x80) ++pos;
	}
	return pos;
}

static int Field_PrevChar(const char *s, int pos) {
	if (pos > 0) {
		--pos;
		while (pos > 0 && ((unsigned char)s[pos] & 0xc0) == 0x80) --pos;
	}
	return pos;
}
static void Field_KeyDownEvent( field_t *edit, int key ) {
	int		len;

	// shift-insert is paste
	if ( ( ( key == K_INS ) || ( key == K_KP_INS ) ) && keys[K_SHIFT].down ) {
		Field_Paste( edit );
		return;
	}

	len = strlen( edit->buffer );

	switch ( key ) {
		case K_DEL:
			if ( edit->cursor < len ) {
				int next = Field_NextChar(edit->buffer, edit->cursor);
				memmove(edit->buffer + edit->cursor, edit->buffer + next, len - next + 1);
			}
			break;

		case K_RIGHTARROW:
			if ( edit->cursor < len ) {
				if ( keys[ K_CTRL ].down ) {
					Field_SeekWord( edit, 1 );
				} else {
					edit->cursor = Field_NextChar(edit->buffer, edit->cursor);
				}
			}
			break;

		case K_LEFTARROW:
			if ( edit->cursor > 0 ) {
				if ( keys[ K_CTRL ].down ) {
					Field_SeekWord( edit, -1 );
				} else {
					edit->cursor = Field_PrevChar(edit->buffer, edit->cursor);
				}
			}
			break;

		case K_HOME:
			edit->cursor = 0;
			break;

		case K_END:
			edit->cursor = len;
			break;

		case K_INS:
			key_overstrikeMode = !key_overstrikeMode;
			break;

		default:
			break;
	}

	// Change scroll if cursor is no longer visible
	if ( edit->cursor < edit->scroll ) {
		edit->scroll = edit->cursor;
	} else if ( edit->cursor >= edit->scroll + edit->widthInChars && edit->cursor <= len ) {
		edit->scroll = edit->cursor - edit->widthInChars + 1;
	}
}


/*
==================
Field_CharEvent
==================
*/
static void Field_CharEvent( field_t *edit, int ch ) {
	int		len;

	if ( ch == 'v' - 'a' + 1 ) {	// ctrl-v is paste
		Field_Paste( edit );
		return;
	}

	if ( ch == 'c' - 'a' + 1 ) {	// ctrl-c clears the field
		Field_Clear( edit );
		return;
	}

	len = strlen( edit->buffer );

	if ( ch == 'h' - 'a' + 1 )	{	// ctrl-h is backspace
		if ( edit->cursor > 0 ) {
			int prev = Field_PrevChar(edit->buffer, edit->cursor);
			memmove(edit->buffer + prev, edit->buffer + edit->cursor, len - edit->cursor + 1);
			edit->cursor = prev;
			if ( edit->cursor < edit->scroll )
			{
				edit->scroll--;
			}
		}
		return;
	}

	if ( ch == 'a' - 'a' + 1 ) {	// ctrl-a is home
		edit->cursor = 0;
		edit->scroll = 0;
		return;
	}

	if ( ch == 'e' - 'a' + 1 ) {	// ctrl-e is end
		edit->cursor = len;
		edit->scroll = edit->cursor - edit->widthInChars;
		return;
	}

	//
	// ignore any other non printable chars
	//
	if ( ch < ' ' ) {
		return;
	}

	{
		char bytes[4];
		const int n = Q_EncodeUTF8( ch, bytes );
		int end;
		if ( !n ) return;
		end = key_overstrikeMode ? Field_NextChar(edit->buffer, edit->cursor) : edit->cursor;
		if (len - (end - edit->cursor) + n > MAX_EDIT_LINE - 2) return;
		memmove(edit->buffer + edit->cursor + n, edit->buffer + end, len - end + 1);
		memcpy(edit->buffer + edit->cursor, bytes, n);
		edit->cursor += n;
	}
	if ( edit->cursor >= edit->widthInChars ) {
		edit->scroll++;
	}

	if ( edit->cursor == len + 1) {
		edit->buffer[edit->cursor] = '\0';
	}
}


/*
=============================================================================

CONSOLE LINE EDITING

==============================================================================
*/

/*
====================
Console_Key

Handles history and console scrollback
====================
*/
static void Console_Key( int key ) {
	qboolean commandPrompt = Con_UsesCommandPrompt();

	// ctrl-L clears screen
	if ( key == 'l' && keys[K_CTRL].down ) {
		Cbuf_AddText( "clear\n" );
		return;
	}

	// enter finishes the line
	if ( key == K_ENTER || key == K_KP_ENTER ) {
		const char *text;
		qboolean explicitCommand;

		// if not in the game explicitly prepend a slash if needed
		if ( !commandPrompt && cls.state != CA_ACTIVE
			&& g_consoleField.buffer[0] != '\0'
			&& g_consoleField.buffer[0] != '\\'
			&& g_consoleField.buffer[0] != '/' ) {
			char	temp[MAX_EDIT_LINE-1];

			Q_strncpyz( temp, g_consoleField.buffer, sizeof( temp ) );
			Com_sprintf( g_consoleField.buffer, sizeof( g_consoleField.buffer ), "\\%s", temp );
			g_consoleField.cursor++;
		}

		text = g_consoleField.buffer;
		explicitCommand = *text == '/' || *text == '\\';
		if ( explicitCommand ) {
			text++;
		}
		if ( commandPrompt && !text[strspn( text, " \t" )] ) {
			return;
		}

		if ( commandPrompt ) {
			Com_Printf( "]/%s\n", text );
		} else {
			Com_Printf( "]%s\n", g_consoleField.buffer );
			if ( !*text && !explicitCommand ) {
				return;	// empty classic input scrolls the console without adding to history
			}
			if ( !explicitCommand ) {
				Cbuf_AddText( "cmd say " );
			}
		}
		Cbuf_AddText( text );
		Cbuf_AddText( "\n" );

		// copy line to history buffer
		Con_SaveField( &g_consoleField );

		Field_Clear( &g_consoleField );
		g_consoleField.widthInChars = g_console_field_width;

		if ( cls.state == CA_DISCONNECTED ) {
			SCR_UpdateScreen ();	// force an update, because the command
		}							// may take some time
		return;
	}

	// command completion

	if (key == K_TAB) {
		Field_AutoComplete( &g_consoleField, commandPrompt );
		return;
	}

	// command history (ctrl-p ctrl-n for unix style)

	if ( (key == K_MWHEELUP && keys[K_SHIFT].down) || ( key == K_UPARROW ) || ( key == K_KP_UPARROW ) ||
		 ( ( tolower(key) == 'p' ) && keys[K_CTRL].down ) ) {
		Con_HistoryGetPrev( &g_consoleField );
		g_consoleField.widthInChars = g_console_field_width;
		return;
	}

	if ( (key == K_MWHEELDOWN && keys[K_SHIFT].down) || ( key == K_DOWNARROW ) || ( key == K_KP_DOWNARROW ) ||
		 ( ( tolower(key) == 'n' ) && keys[K_CTRL].down ) ) {
		Con_HistoryGetNext( &g_consoleField );
		g_consoleField.widthInChars = g_console_field_width;
		return;
	}

	// console scrolling
	if ( key == K_PGUP || key == K_MWHEELUP ) {
		if ( keys[K_CTRL].down ) {	// hold <ctrl> to accelerate scrolling
			Con_PageUp( 0 );		// by one visible page
		} else {
			Con_PageUp( 1 );
		}
		return;
	}

	if ( key == K_PGDN || key == K_MWHEELDOWN ) {
		if ( keys[K_CTRL].down ) {	// hold <ctrl> to accelerate scrolling
			Con_PageDown( 0 );		// by one visible page
		} else {
			Con_PageDown( 1 );
		}
		return;
	}

	// ctrl-home = top of console
	if ( key == K_HOME && keys[K_CTRL].down ) {
		Con_Top();
		return;
	}

	// ctrl-end = bottom of console
	if ( key == K_END && keys[K_CTRL].down ) {
		Con_Bottom();
		return;
	}

	// pass to the normal editline routine
	Field_KeyDownEvent( &g_consoleField, key );
}

//============================================================================


/*
================
Message_Key

In game talk message
================
*/
static qboolean chatTabPending;
static unsigned chatTabStart;

void Key_UpdateChatChannel( void ) {
	if ( chatTabPending && (unsigned)Sys_Milliseconds() - chatTabStart >= 2000u ) {
		chatTabPending = qfalse;
		if ( Key_GetCatcher() == KEYCATCH_MESSAGE && chat_playerNum == -1 )
			chat_team = !chat_team;
	}
}

static void Message_Key( int key ) {

	char	buffer[MAX_STRING_CHARS];

	if ( key == K_TAB ) {
		if ( keys[key].repeats == 1 && chat_playerNum == -1 && Key_GetCatcher() == KEYCATCH_MESSAGE ) {
			chatTabStart = (unsigned)Sys_Milliseconds();
			chatTabPending = qtrue;
		}
		return;
	}

	if (key == K_ESCAPE) {
		Key_SetCatcher( Key_GetCatcher( ) & ~KEYCATCH_MESSAGE );
		Field_Clear( &chatField );
		return;
	}

	if ( key == K_ENTER || key == K_KP_ENTER )
	{
		if ( chatField.buffer[0] && cls.state == CA_ACTIVE ) {
			if (chat_playerNum != -1 )

				Com_sprintf( buffer, sizeof( buffer ), "tell %i \"%s\"\n", chat_playerNum, chatField.buffer );

			else if (chat_team)

				Com_sprintf( buffer, sizeof( buffer ), "say_team \"%s\"\n", chatField.buffer );
			else
				Com_sprintf( buffer, sizeof( buffer ), "say \"%s\"\n", chatField.buffer );

			CL_AddReliableCommand( buffer, qfalse );
		}
		Key_SetCatcher( Key_GetCatcher( ) & ~KEYCATCH_MESSAGE );
		Field_Clear( &chatField );
		return;
	}

	Field_KeyDownEvent( &chatField, key );
}

//============================================================================


/*
===================
CL_KeyDownEvent

Called by CL_KeyEvent to handle a keypress
===================
*/
static void CL_KeyDownEvent( int key, unsigned time )
{
	keys[key].down = qtrue;
	keys[key].repeats++;

	if ( keys[key].repeats == 1 ) {
		keys[key].bound = qfalse;
		anykeydown++;
	}

	if ( Key_GetCatcher() & KEYCATCH_ADMIN ) {
		if ( uivm ) VM_Call( uivm, 2, UI_KEY_EVENT, key, qtrue );
		return;
	}

#ifndef _WIN32
	if ( keys[K_ALT].down && key == K_ENTER )
	{
		Cvar_SetValue( "r_fullscreen", !Cvar_VariableIntegerValue( "r_fullscreen" ) );
		Cbuf_ExecuteText( EXEC_APPEND, "vid_restart\n" );
		return;
	}
#endif

	// console key is hardcoded, so the user can never unbind it
	if ( key == K_CONSOLE || ( keys[K_SHIFT].down && key == K_ESCAPE ) ) {
		Con_ToggleConsole_f();
		Key_ClearStates();
		return;
	}

	// hardcoded screenshot key
	if ( key == K_PRINT ) {
		if ( keys[K_SHIFT].down ) {
			Cbuf_ExecuteText( EXEC_APPEND, "screenshotBMP\n" );
		} else {
			Cbuf_ExecuteText( EXEC_APPEND, "screenshotBMP clipboard\n" );
		}
		return;
	}

	// keys can still be used for bound actions
	if ( ( key < 128 || key == K_MOUSE1 ) && cls.state == CA_CINEMATIC && Key_GetCatcher() == 0 ) {
		if ( Cvar_VariableIntegerValue( "com_cameraMode" ) == 0 ) {
			Cvar_Set ("nextdemo","");
			key = K_ESCAPE;
		}
	}

	if ( CL_ReplayKey( key, keys[key].repeats > 1 ) ) return;

	// escape is always handled special
	if ( key == K_ESCAPE ) {
		// One physical press traverses at most one level.
		if ( keys[key].repeats > 1 ) return;
		if ( Key_GetCatcher() & KEYCATCH_CONSOLE ) {
			// escape always closes console
			Con_ToggleConsole_f();
			Key_ClearStates();
			return;
		}

		if ( Key_GetCatcher( ) & KEYCATCH_MESSAGE ) {
			// clear message mode
			Message_Key( key );
			return;
		}

		// escape always gets out of CGAME stuff
		if (Key_GetCatcher( ) & KEYCATCH_CGAME) {
			Key_SetCatcher( Key_GetCatcher( ) & ~KEYCATCH_CGAME );
			VM_Call( cgvm, 1, CG_EVENT_HANDLING, CGAME_EVENT_NONE );
			return;
		}

		if ( !( Key_GetCatcher( ) & KEYCATCH_UI ) ) {
			if ( cls.state == CA_ACTIVE && !clc.demoplaying ) {
				if ( !uivm ) return;
				VM_Call( uivm, 1, UI_SET_ACTIVE_MENU, UIMENU_INGAME );
			}
			else if ( !clc.demoplaying && (cls.state == CA_LOADING || cls.state == CA_PRIMED ||
		          (cls.state == CA_CONNECTED && cls.startCgame)) ) {
				// During vid_restart the VM can be absent until the next snapshot.
				// Never turn a queued back key into an implicit disconnect.
				return;
			}
			else if ( cls.state != CA_DISCONNECTED ) {
#if 0
				CL_Disconnect_f();
				S_StopAllSounds();
#else
				Cmd_Clear();
				Cvar_Set( "com_errorMessage", "" );
				if ( cls.state == CA_CINEMATIC ) {
					SCR_StopCinematic();
				} else if ( !CL_Disconnect( qfalse ) ) { // restart client if not done already
					CL_FlushMemory();
				}
#endif
				VM_Call( uivm, 1, UI_SET_ACTIVE_MENU, UIMENU_MAIN );
			}
			return;
		}

		VM_Call( uivm, 2, UI_KEY_EVENT, key, qtrue );
		return;
	}

	// distribute the key down event to the appropriate handler
	if ( Key_GetCatcher( ) & KEYCATCH_CONSOLE ) {
		Console_Key( key );
	} else if ( Key_GetCatcher( ) & KEYCATCH_UI ) {
		if ( uivm ) {
			VM_Call( uivm, 2, UI_KEY_EVENT, key, qtrue );
		}
	} else if ( Key_GetCatcher( ) & KEYCATCH_CGAME ) {
		if ( cgvm ) {
			VM_Call( cgvm, 2, CG_KEY_EVENT, key, qtrue );
		}
	} else if ( Key_GetCatcher( ) & KEYCATCH_MESSAGE ) {
		Message_Key( key );
	} else if ( cls.state == CA_DISCONNECTED ) {
		Console_Key( key );
	} else {
		// send the bound action
		Key_ParseBinding( key, qtrue, time );
	}
}


/*
===================
CL_KeyUpEvent

Called by CL_KeyEvent to handle a keyrelease
===================
*/
static void CL_KeyUpEvent( int key, unsigned time )
{
	const qboolean bound = keys[key].bound;
	const qboolean wasDown = keys[key].down;

	if ( key == K_TAB ) {
		Key_UpdateChatChannel();
		chatTabPending = qfalse;
	}

	keys[key].repeats = 0;
	keys[key].down = qfalse;
	keys[key].bound = qfalse;

	if ( wasDown && anykeydown > 0 ) {
		--anykeydown;
	}

	if ( Key_GetCatcher() & KEYCATCH_ADMIN ) {
		if ( uivm ) VM_Call( uivm, 2, UI_KEY_EVENT, key, qfalse );
		return;
	}

	// don't process key-up events for the console key
	if ( key == K_CONSOLE || ( key == K_ESCAPE && keys[K_SHIFT].down ) ) {
		return;
	}

	// hardcoded screenshot key
	if ( key == K_PRINT ) {
		return;
	}

	//
	// key up events only perform actions if the game key binding is
	// a button command (leading + sign).  These will be processed even in
	// console mode and menu mode, to keep the character from continuing
	// an action started before a mode switch.
	//
	if ( cls.state != CA_DISCONNECTED ) {
		if ( bound || ( Key_GetCatcher() & KEYCATCH_CGAME ) ) {
			Key_ParseBinding( key, qfalse, time );
		}
	}

	if ( Key_GetCatcher() & KEYCATCH_UI ) {
		if ( uivm ) {
			VM_Call( uivm, 2, UI_KEY_EVENT, key, qfalse );
		}
	} else if ( Key_GetCatcher() & KEYCATCH_CGAME ) {
		if ( cgvm ) {
			VM_Call( cgvm, 2, CG_KEY_EVENT, key, qfalse );
		}
	}
}


/*
===================
CL_KeyEvent

Called by the system for both key up and key down events
===================
*/
/* Route physical buttons only for the local spectator. A followed
 * snapshot contains the target's team, and a dead teammate can have
 * PMF_FOLLOW as well. Never send a team-changing command for that case. */
static unsigned specMouseHeld;
static qboolean CL_SpectatorMouse(int key, qboolean down) {
    const char *info, *team;
    unsigned bit;
    if (key != K_MOUSE1 && key != K_MOUSE2) return qfalse;
    bit = key == K_MOUSE1 ? 1u : 2u;
    if (specMouseHeld & bit) {
        if (!down) specMouseHeld &= ~bit;
        return qtrue;
    }
    if (!down || keys[key].down || Key_GetCatcher() || cls.state != CA_ACTIVE ||
        clc.demoplaying || !cl.snap.valid || (unsigned)clc.clientNum >= MAX_CLIENTS)
        return qfalse;
    if (cl.snap.ps.pm_type != PM_SPECTATOR && !(cl.snap.ps.pm_flags & PMF_FOLLOW))
        return qfalse;
    info = cl.gameState.stringData + cl.gameState.stringOffsets[CS_PLAYERS + clc.clientNum];
    team = Info_ValueForKey(info, "t");
    if (!team || !team[0] || team[1] || team[0] != '0' + TEAM_SPECTATOR)
        return qfalse;
    specMouseHeld |= bit;
    CL_AddReliableCommand(key == K_MOUSE1 ? "follownext" : "followprev", qfalse);
    return qtrue;
}

void CL_KeyEvent( int key, qboolean down, unsigned time )
{
	if ( CL_SpectatorMouse( key, down ) ) return;
	if ( down )
		CL_KeyDownEvent( key, time );
	else
		CL_KeyUpEvent( key, time );
}


/*
===================
CL_CharEvent

Normal keyboard characters, already shifted / capslocked / etc
===================
*/
void CL_CharEvent( int key )
{
	const int uiKey = key & K_CHAR_FLAG ? key | OVA_UI_CHAR_BIT10 : key | K_CHAR_FLAG;
	// delete is not a printable character and is
	// otherwise handled by Field_KeyDownEvent
	if ( key == 127 )
		return;

	if ( Key_GetCatcher() & KEYCATCH_ADMIN ) {
		if ( uivm )
			VM_Call( uivm, 2, UI_KEY_EVENT, uiKey, qtrue );
		return;
	}

	// distribute the key down event to the appropriate handler
	if ( Key_GetCatcher( ) & KEYCATCH_CONSOLE )
	{
		Field_CharEvent( &g_consoleField, key );
	}
	else if ( Key_GetCatcher( ) & KEYCATCH_UI )
	{
		VM_Call( uivm, 2, UI_KEY_EVENT, uiKey, qtrue );
	}
	else if ( Key_GetCatcher( ) & KEYCATCH_MESSAGE )
	{
		Field_CharEvent( &chatField, key );
	}
	else if ( cls.state == CA_DISCONNECTED )
	{
		Field_CharEvent( &g_consoleField, key );
	}
}


/*
===================
Key_ClearStates
===================
*/
void Key_ClearStatesAt( unsigned time )
{
	int		i;

	chatTabPending = qfalse;
	specMouseHeld = 0;
	anykeydown = 0;
	CL_ClearJumpPressAt(time);

	for ( i = 0 ; i < MAX_KEYS ; i++ )
	{
		if ( keys[i].down )
			CL_KeyEvent( i, qfalse, time );

		keys[i].down = qfalse;
		keys[i].repeats = 0;
	}
}


void Key_ClearStates( void )
{
	Key_ClearStatesAt( 0 );
}


static int keyCatchers = 0;

/*
====================
Key_GetCatcher
====================
*/
int Key_GetCatcher( void )
{
	return keyCatchers;
}


/*
====================
Key_SetCatcher
====================
*/
void Key_SetCatcher( int catcher )
{
	// If the catcher state is changing, clear all key states.
	if ( catcher != keyCatchers ) {
		Key_ClearStates();
#ifdef _WIN32
		WIN_ResetChatKeys();
#endif
	}

	keyCatchers = catcher;
}
