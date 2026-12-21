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
//
#include "ui_local.h"
#define OVA097_Utf8Continuation MField_Utf8Continuation
#define OVA097_Utf8Decode MField_Utf8Decode
#define OVA097_Utf8Encode MField_Utf8Encode
#define OVA097_Utf8Next MField_Utf8Next
#define OVA097_Utf8Prev MField_Utf8Prev
#define OVA097_Utf8Count MField_Utf8Count
#include "ova_name_utf8.h"
#include "ova_menu_field.inc"

/*
===================
MField_Draw

Handles horizontal scrolling and cursor blinking
x, y, are in pixels
===================
*/
void MField_Draw( mfield_t *edit, int x, int y, int style, vec4_t color ) {
	int		len;
	int		charw;
	int		drawLen;
	int		prestep;
	int		cursorChar;
	char	str[MAX_STRING_CHARS];

	drawLen = edit->widthInChars;
	len     = strlen( edit->buffer ) + 1;

	// guarantee that cursor will be visible
	if ( len <= drawLen ) {
		prestep = 0;
	} else {
		if ( edit->scroll + drawLen > len ) {
			edit->scroll = len - drawLen;
			if ( edit->scroll < 0 ) {
				edit->scroll = 0;
			}
		}
		prestep = edit->scroll;
	}

	if ( prestep + drawLen > len ) {
		drawLen = len - prestep;
	}

	// extract <drawLen> characters from the field at <prestep>
	if ( drawLen >= MAX_STRING_CHARS ) {
		trap_Error( "drawLen >= MAX_STRING_CHARS" );
	}
	memcpy( str, edit->buffer + prestep, drawLen );
	str[ drawLen ] = 0;

	UI_DrawString( x, y, str, style|UI_OVA_FIXED_CELLS, color );

	// draw the cursor
	if (!(style & UI_PULSE)) {
		return;
	}

	if ( trap_Key_GetOverstrikeMode() ) {
		cursorChar = 11;
	} else {
		cursorChar = 10;
	}

	style &= ~UI_PULSE;
	style |= UI_BLINK;

	if (style & UI_SMALLFONT)
	{
		charw =	SMALLCHAR_WIDTH;
	}
	else if (style & UI_GIANTFONT)
	{
		charw =	GIANTCHAR_WIDTH;
	}
	else
	{
		charw =	BIGCHAR_WIDTH;
	}

	if (style & UI_CENTER)
	{
		len = strlen(str);
		x = x - len*charw/2;
	}
	else if (style & UI_RIGHT)
	{
		len = strlen(str);
		x = x - len*charw;
	}
	
    {
        static const mfield_t *cachedField;
        static char cachedText[MAX_STRING_CHARS];
        static int cachedStyle,cachedLength=-1;
        static float cachedWidth;
        int length=edit->cursor-prestep;char saved;
        if(length<0)length=0;if(length>drawLen)length=drawLen;
        if(cachedField!=edit || cachedStyle!=style || cachedLength!=length ||
            strcmp(cachedText,str)) {
            Q_strncpyz(cachedText,str,sizeof(cachedText));saved=str[length];str[length]=0;
            cachedWidth=UI_OVATextWidth(str,style|UI_OVA_FIXED_CELLS);str[length]=saved;
            cachedField=edit;cachedStyle=style;cachedLength=length;
        }
        UI_DrawChar(x+cachedWidth,y,cursorChar,style&~(UI_CENTER|UI_RIGHT),color);
    }
}

/*
================
MField_Paste
================
*/
static void MField_UpdateScroll(mfield_t *edit) {
    if (edit->scroll>edit->cursor) edit->scroll=edit->cursor;
    if (edit->widthInChars<=0) return;
    while (OVA097_Utf8Count(edit->buffer,edit->scroll,edit->cursor)>=edit->widthInChars)
        edit->scroll=OVA097_Utf8Next(edit->buffer,edit->scroll,edit->cursor);
}

static void MField_InsertScalar(mfield_t *edit,unsigned int scalar) {
    char bytes[4];
    int limit=sizeof(edit->buffer)-1, len=strlen(edit->buffer), next=edit->cursor;
    int count;
    if (scalar<32 || (scalar>=127 && scalar<160)) return;
    count=OVA097_Utf8Encode(scalar,bytes);
    if (!count) return;
    if (edit->maxchars>0 && edit->maxchars<limit) limit=edit->maxchars;
    if (trap_Key_GetOverstrikeMode())
        next=OVA097_Utf8Next(edit->buffer,edit->cursor,len);
    if (len-(next-edit->cursor)+count>limit) return;
    memmove(edit->buffer+edit->cursor+count,edit->buffer+next,len-next+1);
    memcpy(edit->buffer+edit->cursor,bytes,count);
    edit->cursor+=count;
    MField_UpdateScroll(edit);
}

void MField_Paste(mfield_t *edit) {
    char pasteBuffer[MAX_EDIT_LINE];
    const char *cursor=pasteBuffer;
    trap_GetClipboardData(pasteBuffer,sizeof(pasteBuffer));
    while (*cursor) {
        const char *start=cursor;
        unsigned int scalar=OVA097_Utf8Decode(&cursor);
        if (scalar!=0xfffd || cursor-start!=1)
            MField_InsertScalar(edit,scalar);
    }
}

void MField_KeyDownEvent(mfield_t *edit,int key) {
    int len=strlen(edit->buffer), next;
    qboolean ctrl=trap_Key_IsDown(K_CTRL) && !trap_Key_IsDown(K_ALT);
    if ((key==K_INS || key==K_KP_INS) && trap_Key_IsDown(K_SHIFT)) {
        MField_Paste(edit);
        return;
    }
    if (key==K_DEL || key==K_KP_DEL) {
        next=OVA097_Utf8Next(edit->buffer,edit->cursor,len);
        memmove(edit->buffer+edit->cursor,edit->buffer+next,len-next+1);
    } else if (key==K_RIGHTARROW || key==K_KP_RIGHTARROW) {
        edit->cursor=OVA097_Utf8Next(edit->buffer,edit->cursor,len);
    } else if (key==K_LEFTARROW || key==K_KP_LEFTARROW) {
        edit->cursor=OVA097_Utf8Prev(edit->buffer,edit->cursor);
    } else if (key==K_HOME || key==K_KP_HOME || (tolower(key)=='a' && ctrl)) {
        edit->cursor=edit->scroll=0;
    } else if (key==K_END || key==K_KP_END || (tolower(key)=='e' && ctrl)) {
        edit->cursor=len;
    } else if (key==K_INS) {
        trap_Key_SetOverstrikeMode(!trap_Key_GetOverstrikeMode());
    }
    MField_UpdateScroll(edit);
}

void MField_CharEvent(mfield_t *edit,int ch) {
    int previous;
    switch (ch) {
    case 'v'-'a'+1:
        MField_Paste(edit);
        return;
    case 'c'-'a'+1:
        MField_Clear(edit);
        return;
    case 'h'-'a'+1:
        previous=OVA097_Utf8Prev(edit->buffer,edit->cursor);
        memmove(edit->buffer+previous,edit->buffer+edit->cursor,strlen(edit->buffer+edit->cursor)+1);
        edit->cursor=previous;
        break;
    case 'a'-'a'+1:
        edit->cursor=edit->scroll=0;
        break;
    case 'e'-'a'+1:
        edit->cursor=strlen(edit->buffer);
        break;
    default:
        MField_InsertScalar(edit,ch);
        return;
    }
    MField_UpdateScroll(edit);
}

/*
==================
MField_Clear
==================
*/
void MField_Clear( mfield_t *edit ) {
	edit->buffer[0] = 0;
	edit->cursor = 0;
	edit->scroll = 0;
}

/*
==================
MenuField_Init
==================
*/
void MenuField_Init( menufield_s* m ) {
	int	l;
	int	w;
	int	h;

	MField_Clear( &m->field );

	if (m->generic.flags & QMF_SMALLFONT)
	{
		w = SMALLCHAR_WIDTH;
		h = SMALLCHAR_HEIGHT;
	}
	else
	{
		w = BIGCHAR_WIDTH;
		h = BIGCHAR_HEIGHT;
	}	

	if (m->generic.name) {
		l = (strlen( m->generic.name )+1) * w;		
	}
	else {
		l = 0;
	}

	m->generic.left   = m->generic.x - l;
	m->generic.top    = m->generic.y;
	m->generic.right  = m->generic.x + w + m->field.widthInChars*w;
	m->generic.bottom = m->generic.y + h;
}

/*
==================
MenuField_Draw
==================
*/
void MenuField_Draw( menufield_s *f )
{
	int		x;
	int		y;
	int		w;
	int		style;
	qboolean focus;
	float	*color;

	x =	f->generic.x;
	y =	f->generic.y;

	if (f->generic.flags & QMF_SMALLFONT)
	{
		w = SMALLCHAR_WIDTH;
		style = UI_SMALLFONT;
	}
	else
	{
		w = BIGCHAR_WIDTH;
		style = UI_BIGFONT;
	}	

	if (Menu_ItemAtCursor( f->generic.parent ) == f) {
		focus = qtrue;
		style |= UI_PULSE;
	}
	else {
		focus = qfalse;
	}

	if (f->generic.flags & QMF_GRAYED)
		color = text_color_disabled;
	else if (focus)
		color = text_color_highlight;
	else
		color = text_color_normal;

	if ( focus )
	{
		// draw cursor
		UI_FillRect( f->generic.left, f->generic.top, f->generic.right-f->generic.left+1, f->generic.bottom-f->generic.top+1, listbar_color ); 
		UI_DrawChar( x, y, 13, UI_CENTER|UI_BLINK|style, color);
	}

	if ( f->generic.name ) {
		UI_DrawOptionLabel( x - w, y, f->generic.name, style|UI_RIGHT, color );
	}

	MField_Draw( &f->field, x + w, y, style, color );
}

/*
==================
MenuField_Key
==================
*/
sfxHandle_t MenuField_Key( menufield_s* m, int* key )
{
	int keycode;

	keycode = *key;

	switch ( keycode )
	{
		case K_KP_ENTER:
		case K_ENTER:
		case K_JOY1:
		case K_JOY2:
		case K_JOY3:
		case K_JOY4:
			// have enter go to next cursor point
			*key = K_TAB;
			break;

		case K_TAB:
		case K_DOWNARROW:
		case K_UPARROW:
			break;

		default:
			if ( keycode & K_CHAR_FLAG )
			{
				keycode &= ~K_CHAR_FLAG;

				if ((m->generic.flags & QMF_UPPERCASE) && Q_islower( keycode ))
					keycode -= 'a' - 'A';
				else if ((m->generic.flags & QMF_LOWERCASE) && Q_isupper( keycode ))
					keycode -= 'A' - 'a';
				else if ((m->generic.flags & QMF_NUMBERSONLY) && Q_isalpha( keycode ))
					return (menu_buzz_sound);

				MField_CharEvent( &m->field, keycode);
			}
			else
				MField_KeyDownEvent( &m->field, keycode );
			break;
	}

	return (0);
}


