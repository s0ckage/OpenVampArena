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
/**********************************************************************
	UI_ATOMS.C

	User interface building blocks and support functions.
**********************************************************************/
#include "ui_local.h"
#include "ova_rx0972_map_preview.inc"
#include "ova_rx09212_ui_scissor.inc"
#define OVA_PHASEA_CHOICE_IMPLEMENTATION
#include "ova_phasea_choice_menu.h"
#undef OVA_PHASEA_CHOICE_IMPLEMENTATION
#include "ova_beta090_font_atlas.h"
#include "../cgame/ova_sans.h"
static qhandle_t ovaUISans;

/* Both fixed edit fields and labels use the same cells. The original atlas
 * remains available for symbols outside the text repertoire. */
qboolean UI_OVASansCell(float x,float y,float w,float h,int ch) {
    float uv[4];
    if (!ovaUISans || !OVA_SansQuad(ch,&x,&y,&w,&h,uv)) return qfalse;
    trap_R_DrawStretchPic(x,y,w,h,uv[0],uv[1],uv[2],uv[3],ovaUISans);
    return qtrue;
}
static int OVA_LabelAdvance(int ch,int cap) {
    return ovaUISans ? (int)(OVA_SansWidth(ch)*1.30f*cap+.5f) : OVA_FontAdvance(ch,cap);
}
#define OVA_UI_TEXT_CELLS_IMPLEMENTATION
#include "ova_phasea_ui_text_cells.h"
static void OVA_DrawFontCell(float x,float y,float w,float h,int ch,qhandle_t shader) {
    const ovaDisplayGlyph_t *g;
    if (UI_OVASansCell(x,y,w,h,ch)) return;
    g=OVA_FontCell(ch,&x,&y,&w,&h);
    if(!g)return;
    trap_R_DrawStretchPic(x,y,w,h,g->x/OVA_DISPLAY_ATLAS_WIDTH,g->y/OVA_DISPLAY_ATLAS_HEIGHT,
        (g->x+g->w)/OVA_DISPLAY_ATLAS_WIDTH,(g->y+g->h)/OVA_DISPLAY_ATLAS_HEIGHT,shader);
}

void UI_OVARaceScanCancel(void);

uiStatic_t		uis;
qboolean		m_entersound;		// after a frame, so caching won't disrupt the sound

void QDECL Com_Error( int level, const char *error, ... ) {
	va_list		argptr;
	char		text[1024];

	va_start (argptr, error);
	Q_vsnprintf (text, sizeof(text), error, argptr);
	va_end (argptr);

	trap_Error( va("%s", text) );
}

void QDECL Com_Printf( const char *msg, ... ) {
	va_list		argptr;
	char		text[1024];

	va_start (argptr, msg);
	Q_vsnprintf (text, sizeof(text), msg, argptr);
	va_end (argptr);

	trap_Print( va("%s", text) );
}

/*
=================
UI_ClampCvar
=================
*/
float UI_ClampCvar( float min, float max, float value )
{
	if ( value < min ) return min;
	if ( value > max ) return max;
	return value;
}

/*
=================
UI_StartDemoLoop
=================
*/
void UI_StartDemoLoop( void ) {
	trap_Cmd_ExecuteText( EXEC_APPEND, "d1\n" );
}

/*
=================
UI_PushMenu
=================
*/
void UI_PushMenu( menuframework_s *menu )
{
	int				i;
	menucommon_s*	item;

    UI_OVAMenuLayout(menu);
	// avoid stacking menus invoked by hotkeys
	for (i=0 ; i<uis.menusp ; i++)
	{
		if (uis.stack[i] == menu)
		{
			uis.menusp = i;
			break;
		}
	}

	if (i == uis.menusp)
	{
		if (uis.menusp >= MAX_MENUDEPTH)
			trap_Error("UI_PushMenu: menu stack overflow");

		uis.stack[uis.menusp++] = menu;
	}

	uis.activemenu = menu;

	// default cursor position
	menu->cursor      = 0;
	menu->cursor_prev = 0;

	m_entersound = qtrue;

	trap_Key_SetCatcher( KEYCATCH_UI | (UI_AdminPanelActive() ? KEYCATCH_ADMIN : 0) );

	// force first available item to have focus
	for (i=0; i<menu->nitems; i++)
	{
		item = (menucommon_s *)menu->items[i];
		if (!(item->flags & (QMF_GRAYED|QMF_MOUSEONLY|QMF_INACTIVE)))
		{
			menu->cursor_prev = -1;
			Menu_SetCursor( menu, i );
			break;
		}
	}

	uis.firstdraw = qtrue;
}

/*
=================
UI_PushedMenus
=================
*/
int UI_PushedMenus (void)
{
	return uis.menusp;
}

/*
=================
UI_PopMenu
=================
*/
void UI_PopMenu (void)
{
    UI_OVARaceScanCancel();
	trap_S_StartLocalSound( menu_out_sound, CHAN_LOCAL_SOUND );

	uis.menusp--;

	if (uis.menusp < 0)
		trap_Error ("UI_PopMenu: menu stack underflow");

	if (uis.menusp) {
		uis.activemenu = uis.stack[uis.menusp-1];
		uis.firstdraw = qtrue;
	}
	else {
		UI_ForceMenuOff ();
	}
}

void UI_ForceMenuOff (void)
{
    UI_OVARaceScanCancel();
	uis.menusp     = 0;
	uis.activemenu = NULL;

	trap_Key_SetCatcher( trap_Key_GetCatcher() & ~(KEYCATCH_UI | KEYCATCH_ADMIN) );
	trap_Key_ClearStates();
	trap_Cvar_Set( "cl_paused", "0" );
}

/*
=================
UI_LerpColor
=================
*/
void UI_LerpColor(vec4_t a, vec4_t b, vec4_t c, float t)
{
	int i;

	// lerp and clamp each component
	for (i=0; i<4; i++)
	{
		c[i] = a[i] + t*(b[i]-a[i]);
		if (c[i] < 0)
			c[i] = 0;
		else if (c[i] > 1.0)
			c[i] = 1.0;
	}
}

/*
=================
UI_DrawProportionalString2
=================
*/
/* Label measurement and drawing share a single advance. */
#define OVA_DISPLAY_NAME UI_OVADisplayString
#define OVA_DISPLAY_ADJUST UI_AdjustFrom640
#define OVA_DISPLAY_XSCALE (uis.yscale/uis.xscale)
#define OVA_DISPLAY_SHADOW .5f
#include "ova_beta090_display_text.inc"
/* Loading labels use the same spacing as in-game menus. */
int UI_OVAFontAdvance(int code) {return OVA_LabelAdvance(code,700);}

/* Both proportional maps are paired in ova_beta090_font_metrics.h. */

#define PROPB_GAP_WIDTH		4
#define PROPB_SPACE_WIDTH	12
#define PROPB_HEIGHT		36

// bk001205 - code below duplicated in cgame/cg_drawtools.c
// bk001205 - FIXME: does this belong in ui_shared.c?
/*
=================
UI_DrawBannerString
=================
*/
static void UI_DrawBannerString2(int x,int y,const char *str,vec4_t color) {
    const unsigned char *s=(const unsigned char *)str;float ax=x*uis.xscale+uis.bias,ay=y*uis.yscale;int ch,w;
    trap_R_SetColor(color);
    while(*s){ch=*s++;w=ch==' '?PROPB_SPACE_WIDTH:OVA_LabelAdvance(ch,PROPB_HEIGHT);
        OVA_DrawFontCell(ax,ay,w*uis.xscale,PROPB_HEIGHT*uis.yscale,ch,uis.charset);
        ax+=(w+PROPB_GAP_WIDTH)*uis.xscale;}
    trap_R_SetColor(NULL);
}

void UI_DrawBannerString( int x, int y, const char* str, int style, vec4_t color ) {
	const char *	s;
	int				ch;
	int				width;
	vec4_t			drawcolor;

	// find the width of the drawn text
	s = str;
	width = 0;
	while ( *s ) {
		ch = *s;
		if ( ch == ' ' ) {
			width += PROPB_SPACE_WIDTH;
		}
		else if ( ch >= 'A' && ch <= 'Z' ) {
			width += OVA_LabelAdvance(ch,PROPB_HEIGHT) + PROPB_GAP_WIDTH;
		}
		s++;
	}
	width -= PROPB_GAP_WIDTH;

	switch( style & UI_FORMATMASK ) {
		case UI_CENTER:
			x -= width / 2;
			break;

		case UI_RIGHT:
			x -= width;
			break;

		case UI_LEFT:
		default:
			break;
	}

	if ( style & UI_DROPSHADOW ) {
		drawcolor[0] = drawcolor[1] = drawcolor[2] = 0;
		drawcolor[3] = Com_Clamp(0.0f,0.5f,color[3]*(2.0f/3.0f));
		UI_DrawBannerString2( x+1, y+1, str, drawcolor );
	}

	UI_DrawBannerString2( x, y, str, color );
}


int UI_ProportionalStringWidth(const char *str) {
    const unsigned char *s=(const unsigned char*)str;int ch,width=0;
    if(!s)return 0;
    while(*s) {
        if(Q_IsColorString((const char*)s)){s+=2;continue;}
        ch=OVA_UINextTextCode(&s);
        width+=(ch==32?PROP_SPACE_WIDTH:OVA_LabelAdvance(ch,PROP_HEIGHT))+PROP_GAP_WIDTH;
    }
    return width?width-PROP_GAP_WIDTH:0;
}
static void UI_DrawProportionalString2(int x,int y,const char *str,vec4_t color,float sizeScale,qhandle_t charset) {
    const unsigned char *s=(const unsigned char *)str;float ax=x*uis.xscale+uis.bias,ay=y*uis.yscale;int ch,w;
    vec4_t ink;
    trap_R_SetColor(color);
    while(*s){
        if(Q_IsColorString((const char *)s)){memcpy(ink,g_color_table[ColorIndex(s[1])],sizeof(ink));ink[3]=color[3];trap_R_SetColor(ink);s+=2;continue;}
        ch=OVA_UINextTextCode(&s);w=ch==32?PROP_SPACE_WIDTH:OVA_LabelAdvance(ch,PROP_HEIGHT);
        OVA_DrawFontCell(ax,ay,w*uis.xscale*sizeScale,PROP_HEIGHT*uis.yscale*sizeScale,ch,charset);
        ax+=(w+PROP_GAP_WIDTH)*uis.xscale*sizeScale;
    }
    trap_R_SetColor(NULL);
}

/*
=================
UI_ProportionalSizeScale
=================
*/
float UI_ProportionalSizeScale( int style ) {
	if(  style & UI_SMALLFONT ) {
		return PROP_SMALL_SIZE_SCALE;
	}

	return 1.00;
}


/*
=================
UI_DrawProportionalString
=================
*/
/* Full map names use the same existing glyph renderer, uniformly scaled. */
/* Existing original glyph renderer at an explicit uniform list height. */
float UI_OVASizedLabelWidth(const char *text,float height) {
    const unsigned char *s=(const unsigned char*)text;int code;
    if(!s)return 0;
    while(*s){
        if(Q_IsColorString((const char*)s))return UI_ProportionalStringWidth(text)*height/PROP_HEIGHT;
        code=OVA_DisplayCode(&s);
        if(code<0 || (code!=32 && code!=160 && !OVA_FontGlyph(code)))return UI_ProportionalStringWidth(text)*height/PROP_HEIGHT;
    }
    return UI_OVATextWidth(text,UI_SMALLFONT)*height/(SMALLCHAR_HEIGHT*.80f);
}
void UI_OVADrawSizedLabel(int x,int y,const char *name,float width,float height,vec4_t color) {
    int pixels;float scale;
    if(UI_OVADisplayString(x,y,name,color,height,width,0))return;
    pixels=UI_ProportionalStringWidth(name);scale=height/PROP_HEIGHT;
    if(pixels>0 && pixels*scale>width)scale=width/pixels;
    UI_DrawProportionalString2(x,y,name,color,scale,uis.charsetProp);
}
void UI_OVADrawMapLabel(int x,int y,const char *name,float width,vec4_t color) {
    int pixels=UI_ProportionalStringWidth(name);
    float scale=.55f;
    if(pixels>0 && pixels*scale>width)scale=width/pixels;
    UI_DrawProportionalString2(x,y,name,color,scale,uis.charsetProp);
}
void UI_DrawProportionalString( int x, int y, const char* str, int style, vec4_t color ) {
	vec4_t	drawcolor;
	int		width;
	float	sizeScale;

	sizeScale = UI_ProportionalSizeScale( style );

	switch( style & UI_FORMATMASK ) {
		case UI_CENTER:
			width = UI_ProportionalStringWidth( str ) * sizeScale;
			x -= width / 2;
			break;

		case UI_RIGHT:
			width = UI_ProportionalStringWidth( str ) * sizeScale;
			x -= width;
			break;

		case UI_LEFT:
		default:
			break;
	}

	if ( style & UI_DROPSHADOW ) {
		drawcolor[0] = drawcolor[1] = drawcolor[2] = 0;
		drawcolor[3] = Com_Clamp(0.0f,0.5f,color[3]*(2.0f/3.0f));
		UI_DrawProportionalString2( x+1, y+1, str, drawcolor, sizeScale, uis.charsetProp );
	}

	if ( style & UI_INVERSE ) {
		drawcolor[0] = color[0] * 0.7;
		drawcolor[1] = color[1] * 0.7;
		drawcolor[2] = color[2] * 0.7;
		drawcolor[3] = color[3];
		UI_DrawProportionalString2( x, y, str, drawcolor, sizeScale, uis.charsetProp );
		return;
	}

	if ( style & UI_PULSE ) {
        /* One atlas/pass: legacy glow glyphs do not match OVA glyph shapes. */
        float pulse = 0.85f + 0.15f * sin(uis.realtime / PULSE_DIVISOR);
        drawcolor[0] = color[0] * pulse;
        drawcolor[1] = color[1] * pulse;
        drawcolor[2] = color[2] * pulse;
        drawcolor[3] = color[3];
        UI_DrawProportionalString2(x,y,str,drawcolor,sizeScale,uis.charsetProp);
        return;
	}

	UI_DrawProportionalString2( x, y, str, color, sizeScale, uis.charsetProp );
}

/*
=================
UI_DrawProportionalString_Wrapped
=================
*/
void UI_DrawProportionalString_AutoWrapped( int x, int y, int xmax, int ystep, const char* str, int style, vec4_t color ) {
	int width;
	char *s1,*s2,*s3;
	char c_bcp;
	char buf[1024];
	float   sizeScale;

	if (!str || str[0]=='\0')
		return;
	
	sizeScale = UI_ProportionalSizeScale( style );
	
	Q_strncpyz(buf, str, sizeof(buf));
	s1 = s2 = s3 = buf;

	while (1) {
		do {
			s3++;
		} while (*s3!=' ' && *s3!='\0');
		c_bcp = *s3;
		*s3 = '\0';
		width = UI_ProportionalStringWidth(s1) * sizeScale;
		*s3 = c_bcp;
		if (width > xmax) {
			if (s1==s2)
			{
				// fuck, don't have a clean cut, we'll overflow
				s2 = s3;
			}
			*s2 = '\0';
			UI_DrawProportionalString(x, y, s1, style, color);
			y += ystep;
			if (c_bcp == '\0')
      {
        // that was the last word
        // we could start a new loop, but that wouldn't be much use
        // even if the word is too long, we would overflow it (see above)
        // so just print it now if needed
        s2++;
        if (*s2 != '\0') // if we are printing an overflowing line we have s2 == s3
          UI_DrawProportionalString(x, y, s2, style, color);
				break; 
      }
			s2++;
			s1 = s2;
			s3 = s2;
		}
		else
		{
			s2 = s3;
			if (c_bcp == '\0') // we reached the end
			{
				UI_DrawProportionalString(x, y, s1, style, color);
				break;
			}
		}
	}
}

/*
=================
UI_DrawString2
=================
*/
static void UI_DrawString2(float x,float y,const char *str,vec4_t color,int charw,int charh) {
    ovaTextCursor_t cursor;ovaTextGlyph_t glyph;vec4_t ink;
    float ax=x*uis.xscale+uis.bias,ay=y*uis.yscale,aw=charw*uis.xscale,ah=charh*uis.yscale;
    if(y < -charh)return;OVA_TextBegin(&cursor,str,OVA_TEXT_STATIC);
    while(OVA_TextNext(&cursor,&glyph)){
        if(glyph.scalar!=' '){
            if(glyph.shade!=OVA_NO_INK){OVA_TextInk(glyph.shade,color,color[3],ink);trap_R_SetColor(ink);OVA_DrawFontCell(ax+uis.xscale,ay+uis.yscale,aw,ah,glyph.scalar,uis.charset);}
            OVA_TextInk(glyph.face,color,color[3],ink);trap_R_SetColor(ink);OVA_DrawFontCell(ax,ay,aw,ah,glyph.scalar,uis.charset);
        }ax+=aw;
    }trap_R_SetColor(NULL);
}

/*
=================
UI_DrawString
=================
*/
float UI_OVATextWidth(const char *text,int style) {
    const unsigned char *s=(const unsigned char *)text;
    const ovaDisplayGlyph_t *g;
    float advance=0,ratio=uis.xscale>0?uis.yscale/uis.xscale:1.0f;
    int code,height=(style&UI_SMALLFONT)?SMALLCHAR_HEIGHT:(style&UI_GIANTFONT)?GIANTCHAR_HEIGHT:BIGCHAR_HEIGHT;
    int cell=(style&UI_SMALLFONT)?SMALLCHAR_WIDTH:(style&UI_GIANTFONT)?GIANTCHAR_WIDTH:BIGCHAR_WIDTH;
    if(!text)return 0;
    if(style&UI_OVA_FIXED_CELLS)return OVA_UIVisibleCells(text)*cell;
    while(*s) {
        /* Colored/unsupported text follows the existing fixed-atlas fallback;
         * measure that same fallback, excluding the color control bytes. */
        if(Q_IsColorString((const char *)s))return OVA_UIVisibleCells(text)*cell;
        code=OVA_DisplayCode(&s);if(code<0)return OVA_UIVisibleCells(text)*cell;
        g=(code==32 || code==160)?NULL:OVA_FontGlyph(code);
        if(!g && code!=32 && code!=160)return OVA_UIVisibleCells(text)*cell;
        advance+=OVA_LabelAdvance(code,700);
    }
    return advance*(height*.80f/700.0f)*ratio;
}

void UI_DrawString( int x, int y, const char* str, int style, vec4_t color )
{
	int		len;
	int		charw;
	int		charh;
	vec4_t	newcolor;
	vec4_t	lowlight;
	float	*drawcolor;
	vec4_t	dropcolor;

	if( !str ) {
		return;
	}

	/* Existing font path, one restrained shadow; no duplicate shadow pass. */
    style |= UI_DROPSHADOW;
	if ((style & UI_BLINK) && ((uis.realtime/BLINK_DIVISOR) & 1))
		return;

	if (style & UI_SMALLFONT)
	{
		charw =	SMALLCHAR_WIDTH;
		charh =	SMALLCHAR_HEIGHT;
	}
	else if (style & UI_GIANTFONT)
	{
		charw =	GIANTCHAR_WIDTH;
		charh =	GIANTCHAR_HEIGHT;
	}
	else
	{
		charw =	BIGCHAR_WIDTH;
		charh =	BIGCHAR_HEIGHT;
	}

	if (style & UI_PULSE)
	{
		lowlight[0] = 0.8*color[0]; 
		lowlight[1] = 0.8*color[1];
		lowlight[2] = 0.8*color[2];
		lowlight[3] = 0.8*color[3];
		UI_LerpColor(color,lowlight,newcolor,0.5+0.5*sin(uis.realtime/PULSE_DIVISOR));
		drawcolor = newcolor;
	}	
	else
		drawcolor = color;

    /* Edit fields keep
     * fixed cells so cursor movement, scrolling and selection stay unchanged. */
    if(!(style&UI_OVA_FIXED_CELLS) && UI_OVADisplayString(x,y+.8f,str,drawcolor,
        charh*.80f,0,(style&UI_RIGHT)?2:(style&UI_CENTER)?1:0))return;

	switch (style & UI_FORMATMASK)
	{
		case UI_CENTER:
			// center justify at x
			len = OVA_UIVisibleCells(str);
			x   = x - len*charw/2;
			break;

		case UI_RIGHT:
			// right justify at x
			len = OVA_UIVisibleCells(str);
			x   = x - len*charw;
			break;

		default:
			// left justify at x
			break;
	}

	if ( style & UI_DROPSHADOW )
	{
		dropcolor[0] = dropcolor[1] = dropcolor[2] = 0;
		dropcolor[3] = Com_Clamp(0.0f,0.5f,drawcolor[3]*(2.0f/3.0f));
		UI_DrawString2(x+.5f,y+.5f,str,dropcolor,charw,charh);
	}

	UI_DrawString2(x,y,str,drawcolor,charw,charh);
}
/* Technical notes share the standard atlas and use a smaller cell than labels. */
void UI_DrawSmallText(int x,int y,const char *text,vec4_t color) {
    if (!UI_OVADisplayString(x,y,text,color,8,0,0))
        UI_DrawString2(x,y,text,color,5,10);
}

/*
=================
UI_DrawChar
=================
*/
void UI_DrawChar( int x, int y, int ch, int style, vec4_t color )
{
	char	buff[2];

	buff[0] = ch;
	buff[1] = '\0';

	UI_DrawString( x, y, buff, style|UI_OVA_FIXED_CELLS, color );
}

qboolean UI_IsFullscreen( void ) {
	if ( uis.activemenu && ( trap_Key_GetCatcher() & KEYCATCH_UI ) ) {
		return uis.activemenu->fullscreen;
	}

	return qfalse;
}

static void NeedCDAction( qboolean result ) {
	if ( !result ) {
		trap_Cmd_ExecuteText( EXEC_APPEND, "quit\n" );
	}
}

static void NeedCDKeyAction( qboolean result ) {
	if ( !result ) {
		trap_Cmd_ExecuteText( EXEC_APPEND, "quit\n" );
	}
}

void UI_SetActiveMenu( uiMenuCommand_t menu ) {
    if (menu == UIMENU_OVA_ADMIN) {
        UI_OpenAdminPanel();
        return;
    }
	// this should be the ONLY way the menu system is brought up
	if(menu!=UIMENU_INGAME)Menu_Cache();

	switch ( menu ) {
	case UIMENU_NONE:
		UI_ForceMenuOff();
		return;
	case UIMENU_MAIN:
		UI_MainMenu();
		return;
	case UIMENU_NEED_CD:
		UI_ConfirmMenu( "Insert the CD", 0, NeedCDAction );
		return;
	case UIMENU_BAD_CD_KEY:
		UI_ConfirmMenu( "Bad CD Key", 0, NeedCDKeyAction );
		return;
	case UIMENU_INGAME:
		trap_Cvar_Set( "cl_paused", "1" );
		UI_InGameMenu();
		return;
		
	// bk001204
	case UIMENU_TEAM:
	case UIMENU_POSTGAME:
	default:
#ifndef NDEBUG
	  Com_Printf("UI_SetActiveMenu: bad enum %d\n", menu );
#endif
	  break;
	}
}

/*
=================
UI_KeyEvent
=================
*/
void UI_OVACancelSliderDrag(void);
qboolean UI_OVASliderDrag(void);
static qboolean UI_FirstRunLoadingState(const char *state) {
    return trap_Cvar_VariableValue("ova_namePromptDone") &&
        !trap_Cvar_VariableValue("cl_qlSetupPending") &&
        !*UI_Cvar_VariableString("cl_ovaImportAvailable") &&
        (!Q_stricmp(state,"starting") || !Q_stricmp(state,"checking") || !Q_stricmp(state,"working") || !Q_stricmp(state,"activating"));
}

static qboolean UI_FirstRunLoading(void) {
    return UI_FirstRunLoadingState(UI_Cvar_VariableString("cl_qlPreparation"));
}

void UI_KeyEvent( int key, int down ) {
	sfxHandle_t		s;

    if (key == K_MOUSE1) UI_OVACancelSliderDrag();
    if (UI_FirstRunLoading()) return;
	if (UI_AdminPanelActive()) {
        UI_AdminPanelKey(key, down);
        return;
    }

	if (!uis.activemenu) {
		return;
	}

	if (key & K_CHAR_FLAG) {
        int scalar = key & ~(OVA_UI_CHAR_BIT10 | K_CHAR_FLAG);
        if (key & OVA_UI_CHAR_BIT10) scalar |= K_CHAR_FLAG;
        key &= ~OVA_UI_CHAR_BIT10;
        if (down && scalar >= 128 && UI_OVANameUnicode(scalar)) return;
    }
    if (UI_OVAMvpRecordKey(key,down)) return;
    if (UI_OVASliderNumberKey(key,down)) return;
    if(UI_OVAScrollKey(uis.activemenu,key,down))return;
	if (!down) {
		return;
	}

	if (uis.activemenu->key)
		s = uis.activemenu->key( key );
	else
		s = Menu_DefaultKey( uis.activemenu, key );

	if ((s > 0) && (s != menu_null_sound))
		trap_S_StartLocalSound( s, CHAN_LOCAL_SOUND );
}

/*
=================
UI_MouseEvent
=================
*/
extern qboolean UI_OVAMainPoint(menucommon_s *m,float x,float y);
extern qboolean UI_OVACategoryPoint(menucommon_s *m,float x,float y);
extern qboolean OVA_IsRootMenu(menuframework_s *menu);
/* Keep the existing preview drag in physical delta units, including subcells. */
static float ovaMenuRemainderX;
static int ovaMenuMouseX;
float UI_OVACursorPixelX(void) {
    float remainder=ovaMenuMouseX==uis.cursorx?ovaMenuRemainderX:0.0f;
    return (uis.cursorx+remainder)*(uis.xscale>0?uis.xscale:1.0f)+uis.bias;
}

void UI_MouseEvent( int dx, int dy )
{
	int				i;
	menucommon_s*	m;

    if (UI_AdminPanelActive()) return;

	if (!uis.activemenu)
		return;

	if(UI_OVAMvpRecordMouse(dx,dy))return;
	/* SDL deltas must not acquire the canvas' resolution-dependent scale.
	 * Keep integer widget coordinates and retain fractional small movements. */
	{
		static menuframework_s *previousMenu;
		static float previousScaleX,previousScaleY,remainderY;
		static int previousX,previousY;
		float sx=uis.xscale>0?uis.xscale:1.0f,sy=uis.yscale>0?uis.yscale:1.0f;
		float x,y,left=-uis.bias/sx,right=SCREEN_WIDTH+uis.bias/sx;
		if(previousMenu!=uis.activemenu || previousScaleX!=sx || previousScaleY!=sy ||
		   previousX!=uis.cursorx || previousY!=uis.cursory)ovaMenuRemainderX=remainderY=0;
		x=uis.cursorx+(float)dx/sx+ovaMenuRemainderX;
		y=uis.cursory+(float)dy/sy+remainderY;
		if(x<left){uis.cursorx=(int)left;ovaMenuRemainderX=0;}
		else if(x>right){uis.cursorx=(int)right;ovaMenuRemainderX=0;}
		else {uis.cursorx=(int)x;ovaMenuRemainderX=x-uis.cursorx;}
		if(y<0){uis.cursory=0;remainderY=0;}
		else if(y>SCREEN_HEIGHT){uis.cursory=SCREEN_HEIGHT;remainderY=0;}
		else {uis.cursory=(int)y;remainderY=y-uis.cursory;}
		previousMenu=uis.activemenu;previousScaleX=sx;previousScaleY=sy;
		previousX=uis.cursorx;previousY=uis.cursory;ovaMenuMouseX=uis.cursorx;
	}

	if (OVA_IsRootMenu(uis.activemenu) &&
		trap_Cvar_VariableValue("ova_titleMenuActive") > 0.5f &&
		trap_Cvar_VariableValue("ova_titleIntroDone") < 0.5f) return;
    if(UI_OVASliderDrag())return;
    if(UI_OVAScrollMouse(uis.activemenu))return;
	// region test the active menu items
	for (i=0; i<uis.activemenu->nitems; i++)
	{
		m = (menucommon_s*)uis.activemenu->items[i];

		if ((m->flags & (QMF_GRAYED|QMF_INACTIVE|QMF_HIDDEN)) || !UI_OVAScrollHit(m))
			continue;

		if ((uis.cursorx < m->left) ||
			(uis.cursorx > m->right) ||
			(uis.cursory < m->top) ||
			(uis.cursory > m->bottom))
		{
			// cursor out of item bounds
			continue;
		}

		if(OVA_IsRootMenu(uis.activemenu) && !UI_OVAMainPoint(m,uis.cursorx,uis.cursory))continue;
        if(!UI_OVACategoryPoint(m,uis.cursorx,uis.cursory))continue;
		// set focus to item at cursor
		if (uis.activemenu->cursor != i)
		{
			Menu_SetCursor( uis.activemenu, i );
			((menucommon_s*)(uis.activemenu->items[uis.activemenu->cursor_prev]))->flags &= ~QMF_HASMOUSEFOCUS;

			if ( !(((menucommon_s*)(uis.activemenu->items[uis.activemenu->cursor]))->flags & QMF_SILENT ) ) {
				trap_S_StartLocalSound( menu_move_sound, CHAN_LOCAL_SOUND );
			}
		}

		((menucommon_s*)(uis.activemenu->items[uis.activemenu->cursor]))->flags |= QMF_HASMOUSEFOCUS;
		return;
	}  

	if (uis.activemenu->nitems > 0) {
		// out of any region
		((menucommon_s*)(uis.activemenu->items[uis.activemenu->cursor]))->flags &= ~QMF_HASMOUSEFOCUS;
	}
}

char *UI_Argv( int arg ) {
	static char	buffer[MAX_STRING_CHARS];

	trap_Argv( arg, buffer, sizeof( buffer ) );

	return buffer;
}

int UI_Argc( void ) {
	return trap_Argc();

}


char *UI_Cvar_VariableString( const char *var_name ) {
	static char	buffer[MAX_STRING_CHARS];

	trap_Cvar_VariableStringBuffer( var_name, buffer, sizeof( buffer ) );

	return buffer;
}

int UI_Cvar_VariableInteger( const char *var_name ) {
	return atoi(UI_Cvar_VariableString(var_name));
}

/*
 * Sends a client command to the server via cgame
 */
void UI_SendClientCommand( const char *command ) {
	trap_Cvar_Set("cg_ui_clientCommand", command);
	trap_Cmd_ExecuteText( EXEC_APPEND, "cg_ui_SendCLientCommand\n");
}


/*
=================
UI_Cache
=================
*/
static void OVA_SystemMenuParent(void) {
    uiClientState_t state;
    if(uis.menusp>0)return;
    trap_GetClientState(&state);
    /* A renderer restart recreates the UI VM. Restore a safe parent first;
     * connected clients must never enter the disconnected main-menu path. */
    UI_SetActiveMenu(state.connState>=CA_CONNECTED && state.connState<=CA_ACTIVE ? UIMENU_INGAME : UIMENU_MAIN);
    UI_SetupMenu();
}

void UI_Cache_f( void ) {
	MainMenu_Cache();
	ConfirmMenu_Cache();
	PlayerModel_Cache();
	PlayerSettings_Cache();
	Controls_Cache();
	Demos_Cache();
	Preferences_Cache();
	ServerInfo_Cache();
	SpecifyServer_Cache();
	ArenaServers_Cache();
	StartServer_Cache();
	ServerOptions_Cache();
	DriverInfo_Cache();
	GraphicsOptions_Cache();
	UI_DisplayOptionsMenu_Cache();
	UI_SoundOptionsMenu_Cache();
	UI_NetworkOptionsMenu_Cache();
	TeamMain_Cache();
	UI_AddBots_Cache();
	UI_RemoveBots_Cache();
	UI_SetupMenu_Cache();
	UI_BotSelectMenu_Cache();

}


/*
=================
UI_ConsoleCommand
=================
*/
static void UI_KeepDisplaySettings(qboolean keep) {
    trap_Cmd_ExecuteText(EXEC_APPEND,keep ? "ova_displayTrial keep\n" : "ova_displayTrial revert\n");
}

static void UI_OVAPageDown(void) {
    menuframework_s *menu = uis.activemenu;

    if (menu && !UI_OVAScrollKey(menu, K_PGDN, qtrue) && menu->key) {
        menu->key(K_PGDN);
    }
}

qboolean UI_ConsoleCommand( int realTime ) {
	char	*cmd;

	uis.frametime = realTime - uis.realtime;
	uis.realtime = realTime;

	cmd = UI_Argv( 0 );
    /* Read-only layout diagnostics; no callbacks, values or focus changes. */
    if(!Q_stricmp(cmd,"ui_ova_inspect")) {
        int i;if(!uis.activemenu)return qtrue;
        for(i=0;i<uis.activemenu->nitems;i++) {
            menucommon_s *item=uis.activemenu->items[i];
            const char *name=(item->type==MTYPE_PTEXT || item->type==MTYPE_BTEXT)?((menutext_s*)item)->string:item->name;
            Com_Printf("OVA_UI_ITEM i=%i type=%i flags=%x x=%i y=%i l=%i r=%i top=%i bot=%i owner=%i name=%s\n",i,item->type,item->flags,item->x,item->y,item->left,item->right,item->top,item->bottom,item->ownerdraw!=NULL,name?name:"");
        }
        return qtrue;
    }
    /* Same host picker as the browser action; useful for direct UI diagnostics. */
    if(!Q_stricmp(cmd,"ui_ova_host")) {
        const char *mode=UI_Argv(1);
        trap_Cvar_Set("ui_ovaHostProfile",!Q_stricmp(mode,"race")?"RACE":
            !Q_stricmp(mode,"classic")?"QL_VANILLA":!Q_stricmp(mode,"vamp")?"OVA_COMPETITIVE":"");
        Menu_Cache();UI_StartServerMenu(qtrue);return qtrue;
    }
    if(!Q_stricmp(cmd,"ui_ova_communication")){Menu_Cache();UI_OVACommunicationMenu();return qtrue;}
    if(!Q_stricmp(cmd,"ui_ova_controls")){Menu_Cache();UI_ControlsMenu();if(atoi(UI_Argv(1))>0 && uis.activemenu && uis.activemenu->key)uis.activemenu->key(K_PGDN);return qtrue;}
    if(!Q_stricmp(cmd,"ui_ova_weaponconfig")){Menu_Cache();UI_WeaponConfigMenu();return qtrue;}
    if(!Q_stricmp(cmd,"ui_ova_weaponassets")){Menu_Cache();UI_WeaponAssetsMenu();return qtrue;}
    if(!Q_stricmp(cmd,"ui_ova_import")){UI_OVAImportConfigMenu();return qtrue;}
    if(!Q_stricmp(cmd,"ui_ova_import_result")) {
        static char result[160];static const char *lines[2];
        trap_Cvar_VariableStringBuffer("cl_ovaImportResult",result,sizeof(result));
        if(result[0]){lines[0]=result;lines[1]=NULL;UI_Message(lines);}return qtrue;
    }
    /* No ui_ova_awards console entry. */
    if (!Q_stricmp(cmd, "ui_ova_preferences")) {
        int page = atoi(UI_Argv(1));
        qboolean assetUnavailable = !Q_stricmp(UI_Argv(2), "asset_unavailable");
        Menu_Cache();
        UI_OVAPreferencesPage(page);
        if (assetUnavailable) UI_OVAAssetUnavailable();
        return qtrue;
    }
    if(!Q_stricmp(cmd,"ui_ova_serverinfo")) {int page=(int)Com_Clamp(0,128,atoi(UI_Argv(1)));Menu_Cache();UI_ServerInfoMenu();while(page-- && uis.activemenu && uis.activemenu->key)uis.activemenu->key(K_RIGHTARROW);return qtrue;}
    if(!Q_stricmp(cmd,"ui_ova_removebots")){Menu_Cache();UI_RemoveBotsMenu();return qtrue;}
    if(!Q_stricmp(cmd,"ui_ova_browser")){Menu_Cache();if(trap_Argc()>1)UI_ModeServersMenu(atoi(UI_Argv(1)));else UI_ArenaServersMenu();return qtrue;}
    if(!Q_stricmp(cmd,"ui_ova_resetfailed")) {
        static const char *lines[]={"Settings were NOT reset.","Could not save the settings backup.","Check free space and profile write permissions.",NULL};
        UI_Message(lines);return qtrue;
    }
    if(!Q_stricmp(cmd,"ui_ova_displayConfirm")) {
        UI_ConfirmMenu_Style2("Keep these display settings?", "Reverts in 15 seconds", qtrue, UI_CENTER, NULL, UI_KeepDisplaySettings);
        return qtrue;
    }
    if (!Q_stricmp(cmd, "ui_ova_display")) {
        Menu_Cache();
        OVA_SystemMenuParent();
        UI_DisplayOptionsMenu();
        if (atoi(UI_Argv(1)) > 0) UI_OVAPageDown();
        return qtrue;
    }
    if (!Q_stricmp(cmd, "ui_ova_graphics")) {
        int section = atoi(UI_Argv(1));
        Menu_Cache();
        OVA_SystemMenuParent();
        if(trap_Argc()>1)UI_OVAGraphicsSection(section);
        else UI_GraphicsOptionsMenu();
        return qtrue;
    }
    if(!Q_stricmp(cmd,"ui_ova_sound")) {int section=(int)Com_Clamp(0,2,atoi(UI_Argv(1))),i;Menu_Cache();OVA_SystemMenuParent();UI_SoundOptionsMenu();if(section==2 && uis.activemenu){menuframework_s *menu=uis.activemenu;for(i=0;i<menu->nitems;i++){menucommon_s *item=menu->items[i];if(item->id==28 && item->callback){item->callback(item,QM_ACTIVATED);break;}}} if((section==1 || (section==2 && atoi(UI_Argv(2))>0)) && uis.activemenu && uis.activemenu->key)uis.activemenu->key(K_PGDN);return qtrue;}
	if (!Q_stricmp(cmd,"ui_ova_playername")) { UI_OVANameMenu(); return qtrue; }
	if (!Q_stricmp(cmd,"ui_ova_players")) { UI_PlayerSettingsMenu(); return qtrue; }

	// ensure minimum menu data is available
	Menu_Cache();



	if ( Q_stricmp (cmd, "ui_cache") == 0 ) {
		UI_Cache_f();
		return qtrue;
	}


	if ( Q_stricmp (cmd, "ui_teamOrders") == 0 ) {
		UI_TeamOrdersMenu_f();
		return qtrue;
	}




        //if ( Q_stricmp (cmd, "ui_mappage") == 0 ) {
	//	int i;
	//	mappage.pagenumber = atoi(UI_Argv( 1 ));
	//	for (i = 0; i < MAPPAGE_NUM; ++i) {
	//		Q_strncpyz(mappage.mapname[i],UI_Argv(i+2),MAX_MAPNAME_LENGTH);
	//	}

        //        UI_VoteMapMenuInternal();
	//	return qtrue;
	//}
	
        if (!Q_stricmp(cmd, "ui_ova_admin_password")) {
                UI_AdminPanelPassword();
                return qtrue;
        }
        if (!Q_stricmp(cmd, "ui_ova_admin_access")) {
                UI_AdminPanelAccess();
                return qtrue;
        }

        if (!Q_stricmp(cmd, "ui_ova_admin_setting")) {
                UI_AdminPanelSetting();
                return qtrue;
        }

        if (!Q_stricmp(cmd, "ui_ova_admin_bans")) {
                UI_AdminBanPage();
                return qtrue;
        }

        if ( Q_stricmp (cmd, "ui_mappage_update") == 0 ) {
                if (!UI_AdminMapPage()) UI_VoteMapMenuInternal();
		return qtrue;
	}

        if ( Q_stricmp (cmd, "ui_votemapmenu") == 0 ) {
		UI_VoteMapMenu();
		return qtrue;
	}
        if ( Q_stricmp (cmd, "ui_nextmapvote") == 0 ) {
		UI_VoteNextMapMenu();
		return qtrue;
	}



	return qfalse;
}

/*
=================
UI_Shutdown
=================
*/
void UI_Shutdown( void ) {
    UI_OVARaceScanCancel();
}

/*
=================
UI_Init
=================
*/
static void OVA_UICanvasScales(float width,float height,float *xs,float *ys,float *bias) {
    float contentWidth=height*(16.0f/9.0f);
    if(width<contentWidth)contentWidth=width;
    *xs=contentWidth/640.0f;*ys=height/480.0f;*bias=(width-contentWidth)*.5f;
}

void UI_Init( void ) {
	UI_RegisterCvars();
    UI_InitIntegratedTaunts();

	UI_InitGameinfo();

	// cache redundant calulations
	trap_GetGlconfig( &uis.glconfig );

    /* One 16:9 content frame; 4:3 uses the existing narrower logical layout.
     * Both the rendered widgets and UI cursor share these scale/bias values.
     * Ultrawide adds background space instead of widening text/tables. */
    OVA_UICanvasScales(uis.glconfig.vidWidth,uis.glconfig.vidHeight,
        &uis.xscale,&uis.yscale,&uis.bias);

	// Warm compact local previews before any interactive menu draw.
	UI_MapPrecache();
	ovaUISans=trap_R_RegisterShaderNoMip(OVA_SANS_ATLAS);
	UI_OVANameFont();
	// initialize the menu system
	Menu_Cache();
	ovaDisplayShader=uis.charset;
	ovaDisplayShaderAttempted=qtrue;
	/* A connecting client needs the common atlas, not the offline browser,
     * player roster and bot lists. Submenus retain their own cache hooks. */
    {
        uiClientState_t state;
        trap_GetClientState(&state);
        if(state.connState==CA_DISCONNECTED)UI_Cache_f();
    }

	uis.activemenu = NULL;
	uis.menusp     = 0;
}

/*
================
UI_AdjustFrom640

Adjusted for resolution and screen aspect ratio
================
*/
void UI_AdjustFrom640( float *x, float *y, float *w, float *h ) {
	// expect valid pointers
	*x = *x * uis.xscale + uis.bias;
	*y *= uis.yscale;
	*w *= uis.xscale;
	*h *= uis.yscale;
}

void UI_DrawNamedPic( float x, float y, float width, float height, const char *picname ) {
	qhandle_t	hShader;

	hShader = trap_R_RegisterShaderNoMip( picname );
	UI_AdjustFrom640( &x, &y, &width, &height );
	trap_R_DrawStretchPic( x, y, width, height, 0, 0, 1, 1, hShader );
}

void UI_DrawHandlePic( float x, float y, float w, float h, qhandle_t hShader ) {
	float	s0;
	float	s1;
	float	t0;
	float	t1;

	if( w < 0 ) {	// flip about vertical
		w  = -w;
		s0 = 1;
		s1 = 0;
	}
	else {
		s0 = 0;
		s1 = 1;
	}

	if( h < 0 ) {	// flip about horizontal
		h  = -h;
		t0 = 1;
		t1 = 0;
	}
	else {
		t0 = 0;
		t1 = 1;
	}
	
	UI_AdjustFrom640( &x, &y, &w, &h );
	trap_R_DrawStretchPic( x, y, w, h, s0, t0, s1, t1, hShader );
}

/*
================
UI_FillRect

Coordinates are 640*480 virtual values
=================
*/
void UI_FillRect( float x, float y, float width, float height, const float *color ) {
	trap_R_SetColor( color );

	UI_AdjustFrom640( &x, &y, &width, &height );
	trap_R_DrawStretchPic( x, y, width, height, 0, 0, 0, 0, uis.whiteShader );

	trap_R_SetColor( NULL );
}

void UI_DrawMapCardState(float x, float y, float width, float height,
                         const menucommon_s *item, qboolean selected) {
    const vec4_t selection = { .96f, .35f, .48f, 1 };
    const vec4_t hover = { .72f, .68f, .70f, 1 };
    if (selected) {
        UI_DrawRect(x, y, width, height, selection);
        UI_DrawRect(x+1, y+1, width-2, height-2, selection);
    }
    if (item->flags & QMF_HASMOUSEFOCUS) {
        UI_DrawRect(x+3, y+3, width-6, height-6, hover);
    } else if (Menu_ItemAtCursor(item->parent) == item) {
        UI_FillRect(x+3, y+3, 14, 2, color_white);
        UI_FillRect(x+3, y+3, 2, 14, color_white);
    }
}

/*
================
UI_DrawRect

Coordinates are 640*480 virtual values
=================
*/
void UI_DrawRect( float x, float y, float width, float height, const float *color ) {
	trap_R_SetColor( color );

	UI_AdjustFrom640( &x, &y, &width, &height );

	trap_R_DrawStretchPic( x, y, width, 1, 0, 0, 0, 0, uis.whiteShader );
	trap_R_DrawStretchPic( x, y, 1, height, 0, 0, 0, 0, uis.whiteShader );
	trap_R_DrawStretchPic( x, y + height - 1, width, 1, 0, 0, 0, 0, uis.whiteShader );
	trap_R_DrawStretchPic( x + width - 1, y, 1, height, 0, 0, 0, 0, uis.whiteShader );

	trap_R_SetColor( NULL );
}

void UI_SetColor( const float *rgba ) {
	trap_R_SetColor( rgba );
}

void UI_UpdateScreen( void ) {
	trap_UpdateScreen();
}

/*
=================
UI_Refresh
=================
*/
extern void OVA_DrawSecondaryBackground(menuframework_s *menu);

static void UI_DrawStartupLogo(float width, float top) {
    static qhandle_t logo;
    const float height = width * (318.0f / 2098.0f) * (uis.xscale / uis.yscale);
    if (!logo) logo = trap_R_RegisterShaderNoMip("gfx/openvamparena/ui/final/header-logo");
    trap_R_SetColor(NULL);
    UI_DrawHandlePic(320 - width * .5f, top, width, height, logo);
}

void UI_OVADrawStartupHeader(void) {
    UI_DrawStartupLogo(200, 7);
}

void UI_OVADrawAssetHeader(void) {
    UI_DrawStartupLogo(324, 48);
}

void UI_OVADrawSetupPanel(float x, float y, float w, float h) {
    const vec4_t surface = { .07f, .075f, .09f, 1 };
    const vec4_t border = { .18f, .18f, .22f, 1 };
    const vec4_t accent = { .54f, .025f, .09f, 1 };

    UI_FillRect(x, y, w, h, surface);
    UI_DrawRect(x, y, w, h, border);
    UI_FillRect(x + 1, y + 1, w - 2, 2, accent);
}

void UI_OVADrawSetupText(float x, float y, const char *text, float size, float width,
    qboolean centered, qboolean muted) {
    vec4_t soft = { .71f, .73f, .77f, 1 };
    float *ink = muted ? soft : color_white;
    if (!UI_OVADisplayString(x, y, text, ink, size, width, centered ? 1 : 0)) {
        char fallback[96];
        const int limit = (int)Com_Clamp(1, sizeof(fallback) - 1, width / SMALLCHAR_WIDTH);
        Q_strncpyz(fallback, text, limit + 1);
        UI_DrawString(x, y, fallback, UI_SMALLFONT | (centered ? UI_CENTER : UI_LEFT), ink);
    }
}

static float UI_OVASetupPathWidth(const char *path) {
    const unsigned char *p = (const unsigned char *)path;
    float width = 0;

    while (*p) {
        int code = OVA_DisplayCode(&p);
        if (code < 0 || (code != 32 && code != 160 && !OVA_FontGlyph(code)))
            return strlen(path) * SMALLCHAR_WIDTH;
        width += OVA_LabelAdvance(code, 700);
    }
    return width * (11.0f / 700) * OVA_DISPLAY_XSCALE;
}

void UI_OVADrawSetupPath(float x, float y, const char *path, float width, qboolean centered) {
    char displayed[MAX_OSPATH + 32];
    const char *end = path + strlen(path), *prefix, *suffix, *filename;

    if (!*path) return;

    if (UI_OVASetupPathWidth(path) <= width - 2) {
        UI_OVADrawSetupText(x, y, path, 11, width, centered, qtrue);
        return;
    }

    filename = end;
    while (filename > path && filename[-1] != '/' && filename[-1] != '\\') --filename;
    prefix = suffix = path + (end - path) / 2;
    while (prefix > path && ((unsigned char)*prefix & 0xc0) == 0x80) --prefix;
    suffix = prefix;
    do {
        if (prefix > path && (prefix - path >= end - suffix || suffix >= filename)) {
            do { --prefix; } while (prefix > path && ((unsigned char)*prefix & 0xc0) == 0x80);
        } else if (suffix < end) {
            do { ++suffix; } while (suffix < end && ((unsigned char)*suffix & 0xc0) == 0x80);
        }
        memcpy(displayed, path, prefix - path);
        memcpy(displayed + (prefix - path), "...", 3);
        Q_strncpyz(displayed + (prefix - path) + 3, suffix, sizeof(displayed) - (prefix - path) - 3);
    } while (UI_OVASetupPathWidth(displayed) > width - 2 && (prefix > path || suffix < end));
    UI_OVADrawSetupText(x, y, displayed, 11, width, centered, qtrue);
}

#define OVA_LOAD_BAR_SCOPE
#define OVA_LOAD_BAR_NAME UI_OVADrawLoadBar
#include "ova_load_bar.inc"

/* The worker reports completed work. No timer estimates progress. */
void UI_DrawQLPreparation( const char *state ) {
    float x = 124, y = 430, w = 392, h = 480 * (11.0f / 1152);
    const float side = uis.bias / uis.xscale;
    const qboolean starting = !Q_stricmp(state, "starting");
    const qboolean ready = !Q_stricmp(state, "ready");
    const int phase = starting ? 0 : (int)trap_Cvar_VariableValue("cl_qlStage");
    const int done = (int)trap_Cvar_VariableValue("cl_qlDone");
    const int total = (int)trap_Cvar_VariableValue("cl_qlTotal");
    const int percent = ready ? 100 : !starting && total > 0 ? (int)Com_Clamp(0, 99, 100 * done / total) : 0;
    const char *label;

    if (ready) label = "Quake Live assets ready";
    else if (!Q_stricmp(state, "activating")) label = "Activating Quake Live assets";
    else if (!Q_stricmp(state, "checking")) label = "Checking cached assets";
    else if (phase == 3) label = "Preparing enhanced player models";
    else if (phase == 4) label = "Preparing taunt animations";
    else if (phase == 5) label = "Validating local assets";
    else if (phase == 9) label = "Baking Quake Live weapon materials";
    else if (phase >= 6) label = "Saving prepared assets";
    else label = "Checking Quake Live files and maps";

    UI_FillRect(-side, 0, 640 + 2 * side, 480, color_black);
    UI_DrawStartupLogo(290, 7);
    UI_OVADrawSetupText(320, 335, label, 13, 392, qtrue, qfalse);
    UI_AdjustFrom640(&x, &y, &w, &h);
    UI_OVADrawLoadBar(x, y, w, h, percent / 100.0f, uis.whiteShader);
    UI_OVADrawSetupText(320, 442, va("%d%%", percent), 11, 392, qtrue, qfalse);
}

void UI_Refresh( int realtime )
{
    static qboolean rosterPrepared;
    char preparation[24];
	uis.frametime = realtime - uis.realtime;
	uis.realtime  = realtime;

    trap_Cvar_VariableStringBuffer("cl_qlPreparation", preparation, sizeof(preparation));
    if (Q_stricmp(preparation, "ready")) rosterPrepared = qfalse;
    if (UI_FirstRunLoadingState(preparation)) {
		UI_OVAScissor(qfalse,0,0,0,0);
		UI_DrawQLPreparation(preparation);
		return;
	}

    if (!rosterPrepared && uis.activemenu && OVA_IsRootMenu(uis.activemenu) &&
        !Q_stricmp(preparation, "ready") && (trap_Key_GetCatcher() & KEYCATCH_UI)) {
        rosterPrepared = PlayerSettings_Cache();
    }
	if ( !( trap_Key_GetCatcher() & KEYCATCH_UI ) ) {
		return;
	}

    UI_MapPreviewBegin();
    if (UI_AdminPanelActive()) {
        UI_DrawAdminPanel();
        return;
    }

	UI_UpdateCvars();

	UI_OVAScissor(qfalse,0,0,0,0);
	UI_SetColor(NULL);

	if ( uis.activemenu )
	{
		OVA_DrawSecondaryBackground(uis.activemenu);

        UI_OVAMenuLayout(uis.activemenu);
        UI_OVAScrollLayout(uis.activemenu);
        UI_OVAMenuPanel(uis.activemenu);
		if (uis.activemenu->draw)
			uis.activemenu->draw();
		else
			Menu_Draw( uis.activemenu );

		if( uis.firstdraw ) {
			UI_MouseEvent( 0, 0 );
			uis.firstdraw = qfalse;
		}
	}

	UI_OVAScissor(qfalse,0,0,0,0);
	


	// Hide the cursor during the intro only on the title screen.
	if (OVA_IsRootMenu(uis.activemenu) &&
		trap_Cvar_VariableValue("ova_titleMenuActive") > 0.5f &&
		trap_Cvar_VariableValue("ova_titleIntroDone") < 0.5f) return;
	UI_SetColor( NULL );
	UI_DrawHandlePic( uis.cursorx-13, uis.cursory-12.5f, 32, 32, uis.cursor);

#ifndef NDEBUG
	if (uis.debug)
	{
		// cursor coordinates
		UI_DrawString( 0, 0, va("(%d,%d)",uis.cursorx,uis.cursory), UI_LEFT|UI_SMALLFONT, colorRed );
	}
#endif

	// delay playing the enter sound until after the
	// menu has been drawn, to avoid delay while
	// caching images
	if (m_entersound)
	{
		trap_S_StartLocalSound( menu_in_sound, CHAN_LOCAL_SOUND );
		m_entersound = qfalse;
	}
}

void UI_DrawTextBox (int x, int y, int width, int lines)
{
	UI_FillRect( x + BIGCHAR_WIDTH/2, y + BIGCHAR_HEIGHT/2, ( width + 1 ) * BIGCHAR_WIDTH, ( lines + 1 ) * BIGCHAR_HEIGHT, colorBlack );
	UI_DrawRect( x + BIGCHAR_WIDTH/2, y + BIGCHAR_HEIGHT/2, ( width + 1 ) * BIGCHAR_WIDTH, ( lines + 1 ) * BIGCHAR_HEIGHT, colorWhite );
}

qboolean UI_CursorInRect (int x, int y, int width, int height)
{
	if (uis.cursorx < x ||
		uis.cursory < y ||
		uis.cursorx > x+width ||
		uis.cursory > y+height)
		return qfalse;

	return qtrue;
}
