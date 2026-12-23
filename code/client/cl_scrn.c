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
// cl_scrn.c -- master for refresh, status bar, console, chat, notify, etc

#include "client.h"
#include "../../gamecode/code/q3_ui/ova_beta090_font_atlas.h"

#define trap_FS_FOpenFile FS_FOpenFileByMode
#define trap_FS_Read FS_Read
#define trap_FS_FCloseFile FS_FCloseFile
#include "../../gamecode/code/cgame/ova_rx097_unicode_atlas.h"
#undef trap_FS_FOpenFile
#undef trap_FS_Read
#undef trap_FS_FCloseFile

#include "../../gamecode/code/cgame/ova_sans.h"
static qhandle_t scrSans;
static qhandle_t scrUnicodePages[OVA097_UNICODE_PAGE_COUNT];

void SCR_RegisterUnicodeFont( void ) {
	int page;
	scrSans = re.RegisterShaderNoMip( OVA_SANS_ATLAS );
	OVA097_LoadVMSupplement();
	for ( page = 0; page < OVA097_UNICODE_PAGE_COUNT; ++page )
		scrUnicodePages[page] = re.RegisterShaderNoMip( ova097UnicodePageNames[page] );
}

static qboolean SCR_DrawUnicodeChar( float x, float y, float w, float h, unsigned int scalar ) {
	const ova097UnicodeGlyph_t *g = OVA097_UnicodeGlyph( scalar );
	const qhandle_t shader = scrUnicodePages[g->page];
	if ( !shader ) return qfalse;
	if ( scalar != 0xa0 && g->h ) {
		OVA097_GlyphCell( g, w, h, &x, &y, &w, &h );
		re.DrawStretchPic( x, y, w, h,
			g->x / OVA097_UNICODE_ATLAS_WIDTH, g->y / OVA097_UNICODE_ATLAS_HEIGHT,
			(g->x + g->w) / OVA097_UNICODE_ATLAS_WIDTH, (g->y + g->h) / OVA097_UNICODE_ATLAS_HEIGHT,
			shader );
	}
	return qtrue;
}

static qboolean	scr_initialized;		// ready to draw

cvar_t		*cl_timegraph;
static cvar_t		*cl_debuggraph;
static cvar_t		*cl_graphheight;
static cvar_t		*cl_graphscale;
static cvar_t		*cl_graphshift;

/*
================
SCR_DrawNamedPic

Coordinates are 640*480 virtual values
=================
*/
void SCR_DrawNamedPic( float x, float y, float width, float height, const char *picname ) {
	qhandle_t	hShader;

	assert( width != 0 );

	hShader = re.RegisterShader( picname );
	SCR_AdjustFrom640( &x, &y, &width, &height );
	re.DrawStretchPic( x, y, width, height, 0, 0, 1, 1, hShader );
}


/*
================
SCR_AdjustFrom640

Adjusted for resolution and screen aspect ratio
================
*/
void SCR_AdjustFrom640( float *x, float *y, float *w, float *h ) {
	float	xscale;
	float	yscale;

#if 0
		// adjust for wide screens
		if ( cls.glconfig.vidWidth * 480 > cls.glconfig.vidHeight * 640 ) {
			*x += 0.5 * ( cls.glconfig.vidWidth - ( cls.glconfig.vidHeight * 640 / 480 ) );
		}
#endif

	// scale for screen sizes
	xscale = cls.glconfig.vidWidth / 640.0;
	yscale = cls.glconfig.vidHeight / 480.0;
	if ( x ) {
		*x *= xscale;
	}
	if ( y ) {
		*y *= yscale;
	}
	if ( w ) {
		*w *= xscale;
	}
	if ( h ) {
		*h *= yscale;
	}
}

/*
================
SCR_FillRect

Coordinates are 640*480 virtual values
=================
*/
void SCR_FillRect( float x, float y, float width, float height, const float *color ) {
	re.SetColor( color );

	SCR_AdjustFrom640( &x, &y, &width, &height );
	re.DrawStretchPic( x, y, width, height, 0, 0, 0, 0, cls.whiteShader );

	re.SetColor( NULL );
}


/*
================
SCR_DrawPic

Coordinates are 640*480 virtual values
=================
*/
void SCR_DrawPic( float x, float y, float width, float height, qhandle_t hShader ) {
	SCR_AdjustFrom640( &x, &y, &width, &height );
	re.DrawStretchPic( x, y, width, height, 0, 0, 1, 1, hShader );
}


/*
** SCR_DrawChar
** chars are drawn at 640*480 virtual screen size
*/
static void SCR_DrawChar( int x, int y, float size, int ch ) {
	int row, col;
	float frow, fcol;
	float	ax, ay, aw, ah;

	if ( ch < 0 ) ch = (byte)ch;

	if ( ch == ' ' ) {
		return;
	}

	if ( y < -size ) {
		return;
	}

	ax = x;
	ay = y;
	aw = size;
	ah = size;
	SCR_AdjustFrom640( &ax, &ay, &aw, &ah );
	if ( ch >= 128 ) {
		if ( SCR_DrawUnicodeChar( ax, ay, aw, ah, ch ) ) return;
		ch = '?';
	}

	row = ch>>4;
	col = ch&15;

	frow = row*0.0625;
	fcol = col*0.0625;
	size = 0.0625;

	re.DrawStretchPic( ax, ay, aw, ah,
					   fcol, frow, 
					   fcol + size, frow + size, 
					   cls.charSetShader );
}


/*
** SCR_DrawSmallChar
** small chars are drawn at native screen resolution
*/
/* The existing Unicode atlas includes ASCII. Keep the same baseline and
 * advance for history, command editing and international player names. */
float SCR_SansAdvance(int code) {
    return scrSans ? OVA_SansWidth(code)*2*smallchar_width : smallchar_width;
}

void SCR_DrawTextCell(float x, int y, float advance, int ch) {
    float uv[4], ay=y, h=smallchar_height;
    if (ch == ' ' || ch == 160) return;
    if (scrSans && OVA_SansQuad(ch,&x,&ay,&advance,&h,uv)) {
        re.DrawStretchPic(x,ay,advance,h,uv[0],uv[1],uv[2],uv[3],scrSans);
    } else SCR_DrawSmallChar((int)(x+.5f),y,ch);
}

void SCR_DrawSmallChar( int x, int y, int ch ) {
	int row, col;
	float frow, fcol;
	float size;

	if ( ch < 0 ) ch = (byte)ch;

	if ( ch == ' ' ) {
		return;
	}

    if ( y < -smallchar_height ) return;
    if ( scrSans ) {
        float uv[4], ax=x, ay=y, aw=smallchar_width, ah=smallchar_height;
        if ( OVA_SansQuad( ch, &ax, &ay, &aw, &ah, uv ) ) {
            re.DrawStretchPic( ax, ay, aw, ah,
                               uv[0], uv[1], uv[2], uv[3], scrSans );
            return;
        }
    }
    if ( ch >= 33 && SCR_DrawUnicodeChar( x, y, smallchar_width, smallchar_height, ch ) ) return;
    if ( ch >= 128 ) ch = '?';

	row = ch>>4;
	col = ch&15;

	frow = row*0.0625;
	fcol = col*0.0625;
	size = 0.0625;

	re.DrawStretchPic( x, y, smallchar_width, smallchar_height,
					   fcol, frow, 
					   fcol + size, frow + size, 
					   cls.charSetShader );
}


/*
** SCR_DrawSmallString
** small string are drawn at native screen resolution
*/
void SCR_DrawSmallString( int x, int y, const char *s, int len ) {
    int i;
    for(i=0;i<len;i++,x+=smallchar_width)SCR_DrawSmallChar(x,y,(unsigned char)s[i]);
}


/*
==================
SCR_DrawBigString[Color]

Draws a multi-colored string with a drop shadow, optionally forcing
to a fixed color.

Coordinates are at 640 by 480 virtual resolution
==================
*/
void SCR_DrawStringExt( int x, int y, float size, const char *string, const float *setColor, qboolean forceColor,
		qboolean noColorEscape ) {
	vec4_t		color;
	const char	*s;
	int			xx;

	// draw the drop shadow
	color[0] = color[1] = color[2] = 0.0;
	color[3] = setColor[3];
	re.SetColor( color );
	s = string;
	xx = x;
	while ( *s ) {
		if ( !noColorEscape && Q_IsColorString( s ) ) {
			s += 2;
			continue;
		}
		SCR_DrawChar( xx+2, y+2, size, Q_DecodeUTF8( &s ) );
		xx += size;
	}


	// draw the colored text
	s = string;
	xx = x;
	re.SetColor( setColor );
	while ( *s ) {
		if ( Q_IsColorString( s ) ) {
			if ( !forceColor ) {
				Com_Memcpy( color, g_color_table[ ColorIndexFromChar( *(s+1) ) ], sizeof( color ) );
				color[3] = setColor[3];
				re.SetColor( color );
			}
			if ( !noColorEscape ) {
				s += 2;
				continue;
			}
		}
		SCR_DrawChar( xx, y, size, Q_DecodeUTF8( &s ) );
		xx += size;
	}
	re.SetColor( NULL );
}


/* Replay labels share the console's proportional atlas. Keep geometry in
 * 640-space until the final glyph quad so the native strike is selected. */
static float SCR_LabelAdvance( int ch ) {
    return scrSans ? 10.0f * OVA_SansWidth(ch) : 6.0f;
}

void SCR_DrawLabelBox( float x, float y, float width, qboolean centered,
                       const char *text, const float *color ) {
    const char *s = text;
    float total = 0, scale;
    while ( *s ) total += SCR_LabelAdvance(Q_DecodeUTF8(&s));
    if ( total <= 0 || width <= 0 ) return;
    scale = MIN(1.0f, width / total);
    if ( centered ) x += (width - total * scale) * .5f;
    re.SetColor(color);
    while ( *text ) {
        int ch = Q_DecodeUTF8(&text);
        float advance = scale * SCR_LabelAdvance(ch);
        float ax = x, ay = y + 1, aw = advance, ah = 10, uv[4];
        SCR_AdjustFrom640(&ax,&ay,&aw,&ah);
        if ( scrSans && OVA_SansQuad(ch,&ax,&ay,&aw,&ah,uv) )
            re.DrawStretchPic(ax,ay,aw,ah,uv[0],uv[1],uv[2],uv[3],scrSans);
        else if ( !scrSans ) SCR_DrawChar(x,y,advance,ch);
        x += advance;
    }
    re.SetColor(NULL);
}

void SCR_DrawLabel( int x, int y, const char *text, const float *color ) {
    SCR_DrawLabelBox(x, y, 640 - 2 * x, qfalse, text, color);
}

/*
==================
SCR_DrawBigString
==================
*/
void SCR_DrawBigString( int x, int y, const char *s, float alpha, qboolean noColorEscape ) {
	float	color[4];

	color[0] = color[1] = color[2] = 1.0;
	color[3] = alpha;
	SCR_DrawStringExt( x, y, BIGCHAR_WIDTH, s, color, qfalse, noColorEscape );
}


/*
==================
SCR_DrawSmallString[Color]

Draws a multi-colored string with a drop shadow, optionally forcing
to a fixed color.
==================
*/
void SCR_DrawSmallStringExt( int x, int y, const char *string, const float *setColor, qboolean forceColor,
		qboolean noColorEscape ) {
	vec4_t		color;
	const char	*s;
	int			xx;

	// draw the colored text
	s = string;
	xx = x;
	re.SetColor( setColor );
	while ( *s ) {
		if ( Q_IsColorString( s ) ) {
			if ( !forceColor ) {
				Com_Memcpy( color, g_color_table[ ColorIndexFromChar( *(s+1) ) ], sizeof( color ) );
				color[3] = setColor[3];
				re.SetColor( color );
			}
			if ( !noColorEscape ) {
				s += 2;
				continue;
			}
		}
		SCR_DrawSmallChar( xx, y, Q_DecodeUTF8( &s ) );
		xx += smallchar_width;
	}
	re.SetColor( NULL );
}


/*
** SCR_Strlen -- skips color escape codes
*/
static int SCR_Strlen( const char *str ) {
	const char *s = str;
	int count = 0;

	while ( *s ) {
		if ( Q_IsColorString( s ) ) {
			s += 2;
		} else {
			count++;
			s++;
		}
	}

	return count;
}


/*
** SCR_GetBigStringWidth
*/ 
int SCR_GetBigStringWidth( const char *str ) {
	return SCR_Strlen( str ) * BIGCHAR_WIDTH;
}


//===============================================================================

#ifdef USE_VOIP
/*
=================
SCR_DrawVoipMeter
=================
*/
static void SCR_DrawVoipMeter( void ) {
	char	buffer[16];
	char	string[256];
	int limit, i;

	if (!cl_voipShowMeter->integer)
		return;  // player doesn't want to show meter at all.
	else if (!cl_voipSend->integer)
		return;  // not recording at the moment.
	else if (clc.state != CA_ACTIVE)
		return;  // not connected to a server.
	else if (!clc.voipEnabled)
		return;  // server doesn't support VoIP.
	else if (clc.demoplaying)
		return;  // playing back a demo.
	else if (!cl_voip->integer)
		return;  // client has VoIP support disabled.

	limit = (int) (clc.voipPower * 10.0f);
	if (limit > 10)
		limit = 10;

	for (i = 0; i < limit; i++)
		buffer[i] = '*';
	while (i < 10)
		buffer[i++] = ' ';
	buffer[i] = '\0';

	sprintf( string, "VoIP: [%s]", buffer );
	SCR_DrawStringExt( 320 - strlen( string ) * 4, 10, 8, string, g_color_table[ ColorIndex( COLOR_WHITE ) ], qtrue, qfalse );
}
#endif


/*
===============================================================================

DEBUG GRAPH

===============================================================================
*/

static	int			current;
static	float		values[1024];

/*
==============
SCR_DebugGraph
==============
*/
void SCR_DebugGraph( float value )
{
	values[current] = value;
	current = (current + 1) % ARRAY_LEN(values);
}


/*
==============
SCR_DrawDebugGraph
==============
*/
static void SCR_DrawDebugGraph( void )
{
	int		a, x, y, w, i, h;
	float	v;

	//
	// draw the graph
	//
	w = cls.glconfig.vidWidth;
	x = 0;
	y = cls.glconfig.vidHeight;
	re.SetColor( g_color_table[ ColorIndex( COLOR_BLACK ) ] );
	re.DrawStretchPic(x, y - cl_graphheight->integer, 
		w, cl_graphheight->integer, 0, 0, 0, 0, cls.whiteShader );
	re.SetColor( NULL );

	for (a=0 ; a<w ; a++)
	{
		i = (ARRAY_LEN(values)+current-1-(a % ARRAY_LEN(values))) % ARRAY_LEN(values);
		v = values[i];
		v = v * cl_graphscale->integer + cl_graphshift->integer;
		
		if (v < 0)
			v += cl_graphheight->integer * (1+(int)(-v / cl_graphheight->integer));
		h = (int)v % cl_graphheight->integer;
		re.DrawStretchPic( x+w-1-a, y - h, 1, h, 0, 0, 0, 0, cls.whiteShader );
	}
}

//=============================================================================

/*
==================
SCR_Init
==================
*/
void SCR_Init( void ) {
	cl_timegraph = Cvar_Get ("timegraph", "0", CVAR_CHEAT);
	cl_debuggraph = Cvar_Get ("debuggraph", "0", CVAR_CHEAT);
	cl_graphheight = Cvar_Get ("graphheight", "32", CVAR_CHEAT);
	cl_graphscale = Cvar_Get ("graphscale", "1", CVAR_CHEAT);
	cl_graphshift = Cvar_Get ("graphshift", "0", CVAR_CHEAT);

	scr_initialized = qtrue;
}


/*
==================
SCR_Done
==================
*/
void SCR_Done( void ) {
	scr_initialized = qfalse;
}


//=======================================================

/*
==================
SCR_DrawScreenField

This will be called twice if rendering in stereo mode
==================
*/
static void SCR_DrawScreenField( stereoFrame_t stereoFrame ) {
	qboolean uiFullscreen;
	const qboolean liveReplay = CL_LiveReplayPlaying();
	const qboolean cleanReplay = (CL_ReplayActive() || liveReplay) && CL_VideoRecording() && !CL_ReplayCapturePaused();

	CL_ReplayUpdateCapture( cleanReplay );
	re.BeginFrame( stereoFrame );

	uiFullscreen = !cleanReplay && !liveReplay && uivm && VM_Call( uivm, 0, UI_IS_FULLSCREEN );
	if ( uiFullscreen ) CL_CGameBackgroundSnapshots();

	// wide aspect ratio screens need to have the sides cleared
	// unless they are displaying game renderings
	if ( uiFullscreen || cls.state < CA_LOADING ) {
		if ( cls.glconfig.vidWidth * 480 > cls.glconfig.vidHeight * 640 ) {
			// draw vertical bars on sides for legacy mods
			const int w = (cls.glconfig.vidWidth - ((cls.glconfig.vidHeight * 640) / 480)) /2;
			re.SetColor( g_color_table[ ColorIndex( COLOR_BLACK ) ] );
			re.DrawStretchPic( 0, 0, w, cls.glconfig.vidHeight, 0, 0, 0, 0, cls.whiteShader );
			re.DrawStretchPic( cls.glconfig.vidWidth - w, 0, w, cls.glconfig.vidHeight, 0, 0, 0, 0, cls.whiteShader );
			re.SetColor( NULL );
		}
	}

	// if the menu is going to cover the entire screen, we
	// don't need to render anything under it
	if ( uivm && !uiFullscreen ) {
		switch( cls.state ) {
		default:
			Com_Error( ERR_FATAL, "SCR_DrawScreenField: bad cls.state" );
			break;
		case CA_CINEMATIC:
			SCR_DrawCinematic();
			break;
		case CA_DISCONNECTED:
			// force menu up
			S_StopAllSounds();
			VM_Call( uivm, 1, UI_SET_ACTIVE_MENU, UIMENU_MAIN );
			break;
		case CA_CONNECTING:
		case CA_CHALLENGING:
		case CA_CONNECTED:
			// connecting clients will only show the connection dialog
			// refresh to update the time
			VM_Call( uivm, 1, UI_REFRESH, cls.realtime );
			VM_Call( uivm, 1, UI_DRAW_CONNECT_SCREEN, qfalse );
			break;
		case CA_LOADING:
		case CA_PRIMED:
			// draw the game information screen and loading progress
			if ( cgvm ) {
				CL_CGameRendering( stereoFrame );
			}
			// also draw the connection information, so it doesn't
			// flash away too briefly on local or lan games
			// refresh to update the time
			VM_Call( uivm, 1, UI_REFRESH, cls.realtime );
			VM_Call( uivm, 1, UI_DRAW_CONNECT_SCREEN, qtrue );
			break;
		case CA_ACTIVE:
			// always supply STEREO_CENTER as vieworg offset is now done by the engine.
			CL_CGameRendering( stereoFrame );
			if ( !cleanReplay ) CL_LiveReplayTitle();
#ifdef USE_VOIP
			if ( !cleanReplay && !liveReplay ) SCR_DrawVoipMeter();
#endif
			break;
		}
	}

	// Only the game view belongs in a replay recording.
	if ( cleanReplay ) return;

	// the menu draws next
	if ( uivm && ((Key_GetCatcher() & KEYCATCH_UI) ||
	     (cls.state == CA_DISCONNECTED && Cvar_VariableIntegerValue("cl_ovaFirstRunWindow"))) ) {
		VM_Call( uivm, 1, UI_REFRESH, cls.realtime );
	}

	if ( CL_ReplayActive() || (clc.demoplaying && clc.demofile) ) CL_ReplayDraw();
	else CL_DrawHighlightDialog();

	// console draws next
	Con_DrawConsole ();

	// debug graph can be drawn on top of anything
	if ( cl_debuggraph->integer || cl_timegraph->integer || cl_debugMove->integer ) {
		SCR_DrawDebugGraph ();
	}
}


/*
==================
SCR_UpdateScreen

This is called every frame, and can also be called explicitly to flush
text to the screen.
==================
*/
void SCR_UpdateScreen( void ) {
	static int recursive;
	static int framecount;
	static int next_frametime;

	if ( !scr_initialized )
		return; // not initialized yet

	if ( framecount == cls.framecount ) {
		int ms = Sys_Milliseconds();
		if ( next_frametime && ms - next_frametime < 0 ) {
			re.ThrottleBackend();
		} else {
			next_frametime = ms + 16; // limit to 60 FPS
		}
	} else {
		next_frametime = 0;
		framecount = cls.framecount;
	}

	if ( ++recursive > 2 ) {
		Com_Error( ERR_FATAL, "SCR_UpdateScreen: recursively called" );
	}
	recursive = 1;

	// If there is no VM, there are also no rendering commands issued. Stop the renderer in
	// that case.
	if ( uivm )
	{
		// XXX
		int in_anaglyphMode = Cvar_VariableIntegerValue("r_anaglyphMode");
		// if running in stereo, we need to draw the frame twice
		if ( cls.glconfig.stereoEnabled || in_anaglyphMode) {
			SCR_DrawScreenField( STEREO_LEFT );
			SCR_DrawScreenField( STEREO_RIGHT );
		} else {
			SCR_DrawScreenField( STEREO_CENTER );
		}

		if ( CL_ReplayActive() && CL_ReplayCaptureOverlay() && re.BeginCaptureOverlay() )
			CL_ReplayDraw();

		if ( com_speeds->integer ) {
			re.EndFrame( &time_frontend, &time_backend );
		} else {
			re.EndFrame( NULL, NULL );
		}
		CL_VideoFramePresented();
	}

	recursive = 0;
}
