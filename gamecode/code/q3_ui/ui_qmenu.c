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
	UI_QMENU.C

	Quake's menu framework system.
**********************************************************************/
#include "ui_local.h"
#include "ova_menu_style.inc"
#include "ova_beta090_menu_common.inc"

sfxHandle_t menu_in_sound;
sfxHandle_t menu_move_sound;
sfxHandle_t menu_out_sound;
sfxHandle_t menu_buzz_sound;
sfxHandle_t menu_null_sound;
sfxHandle_t weaponChangeSound;

static qhandle_t	sliderBar;
static qhandle_t	sliderButton_0;
static qhandle_t	sliderButton_1;

// Original colors
/*
vec4_t menu_text_color	    = {1.0f, 1.0f, 1.0f, 1.0f};
vec4_t menu_dim_color       = {0.0f, 0.0f, 0.0f, 0.75f};
vec4_t color_black	    = {0.00f, 0.00f, 0.00f, 1.00f};
vec4_t color_white	    = {1.00f, 1.00f, 1.00f, 1.00f};
vec4_t color_yellow	    = {1.00f, 1.00f, 0.00f, 1.00f};
vec4_t color_blue	    = {0.00f, 0.00f, 1.00f, 1.00f};
vec4_t color_lightOrange    = {1.00f, 0.68f, 0.00f, 1.00f };
vec4_t color_orange	    = {1.00f, 0.43f, 0.00f, 1.00f};
vec4_t color_red	    = {1.00f, 0.00f, 0.00f, 1.00f};
vec4_t color_dim	    = {0.00f, 0.00f, 0.00f, 0.25f};

  vec4_t pulse_color          = {1.00f, 1.00f, 1.00f, 1.00f};
vec4_t text_color_disabled  = {0.50f, 0.50f, 0.50f, 1.00f};	// light gray
vec4_t text_color_normal    = {1.00f, 0.43f, 0.00f, 1.00f};	// light orange
vec4_t text_color_highlight = {1.00f, 1.00f, 0.00f, 1.00f};	// bright yellow
vec4_t listbar_color        = {1.00f, 0.43f, 0.00f, 0.30f};	// transluscent orange
vec4_t text_color_status    = {1.00f, 1.00f, 1.00f, 1.00f};	// bright white

*/
// NEW AND IMPLOVED colors
vec4_t menu_text_color	    = {1.0f, 1.0f, 1.0f, 1.0f};
vec4_t menu_dim_color       = {0.0f, 0.0f, 0.0f, 0.75f};
vec4_t color_black	    = {0.00f, 0.00f, 0.00f, 1.00f};
vec4_t color_white	    = {1.00f, 1.00f, 1.00f, 1.00f};
vec4_t color_yellow	    = {1.00f, 1.00f, 0.00f, 1.00f};
vec4_t color_blue	    = {0.00f, 0.00f, 1.00f, 1.00f};
vec4_t color_lightOrange    = {0.30f, 0.45f, 0.58f, 1.00f };
vec4_t color_orange	    = {0.30f, 0.45f, 0.58f, 1.00f};
vec4_t color_red	    = {0.55f, 0.65f, 0.73f, 1.00f};
vec4_t color_dim	    = {0.00f, 0.00f, 0.00f, 0.25f};

// current color scheme
vec4_t pulse_color          = {1.00f, 1.00f, 1.00f, 1.00f};
vec4_t text_color_disabled  = {.506f, .506f, .533f, 1.00f};	// light gray
vec4_t text_color_normal    = {.957f, .957f, .949f, 1.00f};	// light orange
vec4_t text_color_highlight = {1.00f, 1.00f, 1.00f, 1.00f};	// bright yellow
vec4_t listbar_color        = {0.13f, 0.26f, 0.38f, 0.30f};	// transluscent orange
vec4_t text_color_status    = {1.00f, 1.00f, 1.00f, 1.00f};	// bright white

// action widget
static void	Action_Init( menuaction_s *a );
static void	Action_Draw( menuaction_s *a );

// radio button widget
static void	RadioButton_Init( menuradiobutton_s *rb );
static void	RadioButton_Draw( menuradiobutton_s *rb );
static sfxHandle_t RadioButton_Key( menuradiobutton_s *rb, int key );

// slider widget
static void Slider_Init( menuslider_s *s );
static sfxHandle_t Slider_Key( menuslider_s *s, int key );
static void	Slider_Draw( menuslider_s *s );

// spin control widget
static void	SpinControl_Init( menulist_s *s );
static void	SpinControl_Draw( menulist_s *s );
static sfxHandle_t SpinControl_Key( menulist_s *l, int key );

// text widget
static void Text_Init( menutext_s *b );
static void Text_Draw( menutext_s *b );

// scrolllist widget
static void	ScrollList_Init( menulist_s *l );
sfxHandle_t ScrollList_Key( menulist_s *l, int key );

// proportional text widget
static void PText_Init( menutext_s *b );
static void PText_Draw( menutext_s *b );

// proportional banner text widget
static void BText_Init( menutext_s *b );
static void BText_Draw( menutext_s *b );

/*
=================
Text_Init
=================
*/
static void Text_Init( menutext_s *t )
{
	t->generic.flags |= QMF_INACTIVE;
}

/*
=================
Text_Draw
=================
*/
static void Text_Draw( menutext_s *t )
{
	int		x;
	int		y;
	char	buff[512];	
	float*	color;

	x = t->generic.x;
	y = t->generic.y;

	buff[0] = '\0';

	// possible label
	if (t->generic.name)
		strcpy(buff,t->generic.name);

	// possible value
	if (t->string)
		strcat(buff,t->string);
		
	if (t->generic.flags & QMF_GRAYED)
		color = text_color_disabled;
	else
		color = t->color;

	UI_DrawString( x, y, buff, t->style, color );
}

/*
=================
BText_Init
=================
*/
static void BText_Init( menutext_s *t )
{
	t->generic.flags |= QMF_INACTIVE;
}

/*
=================
BText_Draw
=================
*/
static void BText_Draw( menutext_s *t )
{
	int		x;
	int		y;
	float*	color;

	x = t->generic.x;
	y = t->generic.y;

	if (t->generic.flags & QMF_GRAYED)
		color = text_color_disabled;
	else
		color = t->color;

	UI_DrawBannerString( x, y, t->string, t->style, color );
}

/*
=================
PText_Init
=================
*/
static void PText_Init( menutext_s *t )
{
	int	x;
	int	y;
	int	w;
	int	h;
	float	sizeScale;

	sizeScale = UI_ProportionalSizeScale( t->style );

	x = t->generic.x;
	y = t->generic.y;
	w = UI_ProportionalStringWidth( t->string ) * sizeScale;
	h =	PROP_HEIGHT * sizeScale;

	if( (t->style & UI_FORMATMASK) == UI_RIGHT ) {
		x -= w;
	}
	else if( (t->style & UI_FORMATMASK) == UI_CENTER ) {
		x -= w / 2;
	}

	t->generic.left   = x - PROP_GAP_WIDTH * sizeScale;
	t->generic.right  = x + w + PROP_GAP_WIDTH * sizeScale;
	t->generic.top    = y;
	t->generic.bottom = y + h;
}

/*
=================
PText_Draw
=================
*/
static void PText_Draw( menutext_s *t )
{
	int		x;
	int		y;
	float *	color;
	int		style;

    if(UI_OVAMenuButton(&t->generic))return;
	x = t->generic.x;
	y = t->generic.y;

	if (t->generic.flags & QMF_GRAYED)
		color = text_color_disabled;
	else
		color = t->color;

	style = t->style;
	if( t->generic.flags & QMF_PULSEIFFOCUS ) {
		if( Menu_ItemAtCursor( t->generic.parent ) == t ) {
			style |= UI_PULSE;
		}
		else {
			style |= UI_INVERSE;
		}
	}

    /* Keep BACK/APPLY legible over the bright floor of the secondary backdrop. */
    if(t->string && (!strcmp(t->string,"BACK") || !strcmp(t->string,"APPLY"))) {
        vec4_t plate={0,0,0,0.65f};
        float scale=UI_ProportionalSizeScale(style);
        float width=UI_ProportionalStringWidth(t->string)*scale;
        float left=x;
        if((style&UI_FORMATMASK)==UI_CENTER)left-=width/2;
        else if((style&UI_FORMATMASK)==UI_RIGHT)left-=width;
        UI_FillRect(left-8,y-2,width+16,PROP_HEIGHT*scale+4,plate);
    }
	UI_DrawProportionalString( x, y, t->string, style, color );
}

/*
=================
Bitmap_Init
=================
*/
void Bitmap_Init( menubitmap_s *b )
{
	int	x;
	int	y;
	int	w;
	int	h;

	x = b->generic.x;
	y = b->generic.y;
	w = b->width;
	h =	b->height;
	if( w < 0 ) {
		w = -w;
	}
	if( h < 0 ) {
		h = -h;
	}

	if (b->generic.flags & QMF_RIGHT_JUSTIFY)
	{
		x = x - w;
	}
	else if (b->generic.flags & QMF_CENTER_JUSTIFY)
	{
		x = x - w/2;
	}

	b->generic.left   = x;
	b->generic.right  = x + w;
	b->generic.top    = y;
	b->generic.bottom = y + h;

	b->shader      = 0;
	b->focusshader = 0;
}

/*
=================
Bitmap_Draw
=================
*/
void Bitmap_Draw( menubitmap_s *b )
{
	float	x;
	float	y;
	float	w;
	float	h;
	vec4_t	tempcolor;
	float*	color;

    if(UI_OVAMenuButton(&b->generic))return;
	x = b->generic.x;
	y = b->generic.y;
	w = b->width;
	h =	b->height;

	if (b->generic.flags & QMF_RIGHT_JUSTIFY)
	{
		x = x - w;
	}
	else if (b->generic.flags & QMF_CENTER_JUSTIFY)
	{
		x = x - w/2;
	}

	// used to refresh shader
	if (b->generic.name && !b->shader)
	{
		b->shader = trap_R_RegisterShaderNoMip( b->generic.name );
		if (!b->shader && b->errorpic)
			b->shader = trap_R_RegisterShaderNoMip( b->errorpic );
	}

	if (b->focuspic && !b->focusshader)
		b->focusshader = trap_R_RegisterShaderNoMip( b->focuspic );

	if (b->generic.flags & QMF_GRAYED)
	{
		if (b->shader)
		{
			trap_R_SetColor( colorMdGrey );
			UI_DrawHandlePic( x, y, w, h, b->shader );
			trap_R_SetColor( NULL );
		}
	}
	else
	{
		if (b->shader)
			UI_DrawHandlePic( x, y, w, h, b->shader );

		// bk001204 - parentheses
		if (  ( (b->generic.flags & QMF_PULSE) 
			|| (b->generic.flags & QMF_PULSEIFFOCUS) )
		      && (Menu_ItemAtCursor( b->generic.parent ) == b))
		{	
			if (b->focuscolor)			
			{
				tempcolor[0] = b->focuscolor[0];
				tempcolor[1] = b->focuscolor[1];
				tempcolor[2] = b->focuscolor[2];
				color        = tempcolor;	
			}
			else
				color = pulse_color;
			color[3] = 0.5+0.5*sin(uis.realtime/PULSE_DIVISOR);

			trap_R_SetColor( color );
			UI_DrawHandlePic( x, y, w, h, b->focusshader );
			trap_R_SetColor( NULL );
		}
		else if ((b->generic.flags & QMF_HIGHLIGHT) || ((b->generic.flags & QMF_HIGHLIGHT_IF_FOCUS) && (Menu_ItemAtCursor( b->generic.parent ) == b)))
		{	
			if (b->focuscolor)
			{
				trap_R_SetColor( b->focuscolor );
				UI_DrawHandlePic( x, y, w, h, b->focusshader );
				trap_R_SetColor( NULL );
			}
			else
				UI_DrawHandlePic( x, y, w, h, b->focusshader );
		}
	}
}

/*
=================
Action_Init
=================
*/
static void Action_Init( menuaction_s *a )
{
	int	len;

	// calculate bounds
	if (a->generic.name)
		len = strlen(a->generic.name);
	else
		len = 0;

	// left justify text
	a->generic.left   = a->generic.x; 
	a->generic.right  = a->generic.x + len*BIGCHAR_WIDTH;
	a->generic.top    = a->generic.y;
	a->generic.bottom = a->generic.y + BIGCHAR_HEIGHT;
}

/*
=================
Action_Draw
=================
*/
static void Action_Draw( menuaction_s *a )
{
	int		x, y;
	int		style;
	float*	color;

	style = 0;
	color = menu_text_color;
	if ( a->generic.flags & QMF_GRAYED )
	{
		color = text_color_disabled;
	}
	else if (( a->generic.flags & QMF_PULSEIFFOCUS ) && ( a->generic.parent->cursor == a->generic.menuPosition ))
	{
		color = text_color_highlight;
		style = UI_PULSE;
	}
	else if (( a->generic.flags & QMF_HIGHLIGHT_IF_FOCUS ) && ( a->generic.parent->cursor == a->generic.menuPosition ))
	{
		color = text_color_highlight;
	}
	else if ( a->generic.flags & QMF_BLINK )
	{
		style = UI_BLINK;
		color = text_color_highlight;
	}

	x = a->generic.x;
	y = a->generic.y;

	UI_DrawOptionLabel( x, y, a->generic.name, UI_LEFT|style, color );

	if ( a->generic.parent->cursor == a->generic.menuPosition )
	{
		// draw cursor
		UI_DrawChar( x - BIGCHAR_WIDTH, y, 13, UI_LEFT|UI_BLINK, color);
	}
}

/*
=================
RadioButton_Init
=================
*/
static void RadioButton_Init( menuradiobutton_s *rb )
{
	int	len;

	// calculate bounds
	if (rb->generic.name)
		len = strlen(rb->generic.name);
	else
		len = 0;

	rb->generic.left   = rb->generic.x - (len+1)*SMALLCHAR_WIDTH;
	rb->generic.right  = rb->generic.x + 6*SMALLCHAR_WIDTH;
	rb->generic.top    = rb->generic.y;
	rb->generic.bottom = rb->generic.y + SMALLCHAR_HEIGHT;
}

/*
=================
RadioButton_Key
=================
*/
static sfxHandle_t RadioButton_Key( menuradiobutton_s *rb, int key )
{
	switch (key)
	{
		case K_MOUSE1:
			if (!(rb->generic.flags & QMF_HASMOUSEFOCUS))
				break;

		case K_JOY1:
		case K_JOY2:
		case K_JOY3:
		case K_JOY4:
		case K_KP_ENTER:
		case K_ENTER:
		case K_LEFTARROW:
		case K_RIGHTARROW:
			rb->curvalue = !rb->curvalue;
			if ( rb->generic.callback )
				rb->generic.callback( rb, QM_ACTIVATED );

			return menu_move_sound ? menu_move_sound : -1;
	}

	// key not handled
	return 0;
}

/*
=================
RadioButton_Draw
=================
*/
static void RadioButton_Draw( menuradiobutton_s *rb )
{
	int	x;
	int y;
	float *color;
	int	style;
	qboolean focus;

	x = rb->generic.x;
	y = rb->generic.y;

	focus = (rb->generic.parent->cursor == rb->generic.menuPosition);

	if ( rb->generic.flags & QMF_GRAYED )
	{
		color = text_color_disabled;
		style = UI_LEFT|UI_SMALLFONT;
	}
	else if ( focus )
	{
		color = text_color_highlight;
		style = UI_LEFT|UI_PULSE|UI_SMALLFONT;
	}
	else
	{
		color = text_color_normal;
		style = UI_LEFT|UI_SMALLFONT;
	}

	if ( focus )
	{
		// draw cursor
		UI_FillRect( rb->generic.left, rb->generic.top, rb->generic.right-rb->generic.left+1, rb->generic.bottom-rb->generic.top+1, listbar_color ); 
		UI_DrawChar( x, y, 13, UI_CENTER|UI_BLINK|UI_SMALLFONT, color);
	}

	if ( rb->generic.name )
		UI_DrawOptionLabel( x - SMALLCHAR_WIDTH, y, rb->generic.name, UI_RIGHT|UI_SMALLFONT, color );

	if ( !rb->curvalue )
	{
		UI_DrawHandlePic( x + SMALLCHAR_WIDTH, y + 2, 16, 16, uis.rb_off);
		UI_DrawString( x + SMALLCHAR_WIDTH + 16, y, "off", style, color );
	}
	else
	{
		UI_DrawHandlePic( x + SMALLCHAR_WIDTH, y + 2, 16, 16, uis.rb_on );
		UI_DrawString( x + SMALLCHAR_WIDTH + 16, y, "on", style, color );
	}
}

/*
=================
Slider_Init
=================
*/
static void Slider_Init( menuslider_s *s )
{
	int len;

	// calculate bounds
	if (s->generic.name)
		len = strlen(s->generic.name);
	else
		len = 0;

	s->generic.left   = s->generic.x - (len+1)*SMALLCHAR_WIDTH; 
	s->generic.right  = s->generic.x + (SLIDER_RANGE+2+1)*SMALLCHAR_WIDTH;
	s->generic.top    = s->generic.y;
	s->generic.bottom = s->generic.y + SMALLCHAR_HEIGHT;
}

/*
=================
Slider_Key
=================
*/
static menucommon_s *ovaSliderDrag;

void UI_OVACancelSliderDrag(void) {
    ovaSliderDrag = NULL;
}

static float OVA_SliderStep(const menuslider_s *slider) {
    return slider->minvalue != floor(slider->minvalue) ||
        slider->maxvalue != floor(slider->maxvalue) ? .01f : 1.0f;
}

static sfxHandle_t OVA_SetSliderValue(menuslider_s *slider, float value) {
    value = Com_Clamp(slider->minvalue, slider->maxvalue, value);
    if (value == slider->curvalue) return menu_null_sound;
    slider->curvalue = value;
    if (slider->generic.callback) slider->generic.callback(slider, QM_ACTIVATED);
    return menu_move_sound ? menu_move_sound : menu_null_sound;
}

static sfxHandle_t OVA_SliderAt(menucommon_s *item, qboolean begin) {
    const float offset = uis.cursorx - OVA_SliderTrackLeft(item);
    const float width = OVA_SLIDER_TRACK_WIDTH;
    const float fraction = Com_Clamp(0, 1, offset / width);
    if (begin) {
        // The handle extends two pixels beyond the track at either endpoint.
        if (offset < -2 || offset > width + 2) return menu_null_sound;
        ovaSliderDrag = item;
    }
    if (item->type == MTYPE_SLIDER) {
        menuslider_s *slider = (menuslider_s *)item;
        const float step = OVA_SliderStep(slider);
        const float span = slider->maxvalue - slider->minvalue;
        const float value = fraction == 1 ? slider->maxvalue :
            slider->minvalue + floor(fraction * span / step + .5f) * step;
        return OVA_SetSliderValue(slider, value);
    } else {
        menulist_s *choice = (menulist_s *)item;
        const int next = (int)floor(fraction * (choice->numitems - 1) + .5f);
        if (next < 0 || next >= choice->numitems || next == choice->curvalue ||
            (next < 32 && (choice->disabledItems & (1u << next)))) return menu_null_sound;
        choice->curvalue = next;
        if (item->callback) item->callback(choice, QM_ACTIVATED);
        return menu_move_sound ? menu_move_sound : menu_null_sound;
    }
}

qboolean UI_OVASliderDrag(void) {
    menucommon_s *item = ovaSliderDrag;
    if (!item) return qfalse;
    if (!uis.activemenu || item->parent != uis.activemenu ||
        Menu_ItemAtCursor(uis.activemenu) != item ||
        (item->flags & (QMF_HIDDEN | QMF_INACTIVE | QMF_GRAYED)) ||
        !UI_OVAScrollVisible(item) || !trap_Key_IsDown(K_MOUSE1) ||
        !(trap_Key_GetCatcher() & KEYCATCH_UI)) {
        UI_OVACancelSliderDrag();
        return qfalse;
    }
    OVA_SliderAt(item, qfalse);
    return qtrue;
}

static sfxHandle_t Slider_Key(menuslider_s *slider, int key) {
    if (key == K_MOUSE1) return OVA_SliderAt(&slider->generic, qtrue);
    if (slider->generic.flags & QMF_OVA_FPS_BAR) {
        if (key == K_HOME || key == K_KP_HOME) return OVA_SetSliderValue(slider, slider->minvalue);
        if (key == K_END || key == K_KP_END) return OVA_SetSliderValue(slider, slider->maxvalue);
    }
    if (key == K_LEFTARROW || key == K_KP_LEFTARROW || key == K_RIGHTARROW || key == K_KP_RIGHTARROW) {
        const int direction = (key == K_LEFTARROW || key == K_KP_LEFTARROW) ? -1 : 1;
        const float value = slider->curvalue + direction * OVA_SliderStep(slider);
        return OVA_SetSliderValue(slider, floor(value * 10000 + .5f) / 10000);
    }
    if (key == K_ENTER || key == K_KP_ENTER || key == K_MOUSE2) return menu_null_sound;
    return 0;
}

static struct {
    menuframework_s menu;
    menufield_s field;
    menucommon_s *target;
    qboolean invalid, replace;
} sliderNumber;

static qboolean OVA_ReadSliderNumber(const char *text,float *number,qboolean label) {
    const char *start=text;
    qboolean digit=qfalse, decimal=qfalse;
    if (label && !Q_stricmp(text,"Off")) {*number=0;return qtrue;}
    if (*text=='-' || *text=='+') ++text;
    for (;*text;++text) {
        if (*text>='0' && *text<='9') digit=qtrue;
        else if (*text=='.' && !decimal) decimal=qtrue;
        else if (label && (text[0]=='x' || text[0]=='X' || text[0]=='%') && !text[1]) break;
        else return qfalse;
    }
    if (!digit) return qfalse;
    *number=atof(start);
    return qtrue;
}

static qboolean OVA_ApplySliderNumber(menucommon_s *target,float value) {
    if (target->type==MTYPE_SLIDER) {
        menuslider_s *slider=(menuslider_s *)target;
        const float step=OVA_SliderStep(slider);
        const char *suffix;
        float offset;
        const float unit=OVA_SliderUnits(slider,&offset,&suffix);
        if ((target->flags & QMF_OVA_FPS_BAR) && value==0)
            value=slider->maxvalue;
        else
            value=value/unit-offset;
        if (value<slider->minvalue-.0001f || value>slider->maxvalue+.0001f) return qfalse;
        value=slider->minvalue+floor((value-slider->minvalue)/step+.5f)*step;
        UI_PopMenu();
        OVA_SetSliderValue(slider,value);
        return qtrue;
    } else {
        menulist_s *choice=(menulist_s *)target;
        int i;
        for (i=0;i<choice->numitems;i++) {
            float option;
            if ((i<32 && (choice->disabledItems&(1u<<i))) ||
                !OVA_ReadSliderNumber(choice->itemnames[i],&option,qtrue) ||
                fabs(value-option)>.0001f) continue;
            UI_PopMenu();
            if (choice->curvalue!=i) {
                choice->curvalue=i;
                if (target->callback) target->callback(choice,QM_ACTIVATED);
            }
            return qtrue;
        }
        return qfalse;
    }
}

static void OVA_DrawSliderNumber(void) {
    const vec4_t shade={0,0,0,.58f},panel={.10f,.10f,.13f,1};
    UI_FillRect(0,0,640,480,shade);
    UI_FillRect(144,150,352,170,panel);
    UI_DrawString(320,169,sliderNumber.target->name?sliderNumber.target->name:"Set value",UI_CENTER|UI_SMALLFONT,color_white);
    Menu_Draw(&sliderNumber.menu);
    UI_DrawString(320,259,sliderNumber.invalid?"Choose a supported value within the range.":"Enter to apply. Esc to cancel.",
                  UI_CENTER|UI_SMALLFONT,sliderNumber.invalid?color_red:color_white);
}

static sfxHandle_t OVA_SliderNumberInput(int key) {
    if (key==K_ENTER || key==K_KP_ENTER) {
        float value;
        if (OVA_ReadSliderNumber(sliderNumber.field.field.buffer,&value,qfalse) &&
            OVA_ApplySliderNumber(sliderNumber.target,value))return menu_move_sound;
        sliderNumber.invalid=qtrue;
        return menu_buzz_sound;
    }
    if (key & K_CHAR_FLAG) {
        const int character=key&~K_CHAR_FLAG;
        if ((character>='0' && character<='9') || character=='.' || character==',' || character=='-') {
            if (sliderNumber.replace) {
                sliderNumber.field.field.buffer[0]=0;
                sliderNumber.field.field.cursor=sliderNumber.field.field.scroll=0;
                sliderNumber.replace=qfalse;
            }
            sliderNumber.invalid=qfalse;
            if (character==',') key=K_CHAR_FLAG|'.';
        } else if (character>=32) return menu_null_sound;
    } else if (key!=K_MOUSE1)sliderNumber.replace=qfalse;
    return Menu_DefaultKey(&sliderNumber.menu,key);
}

qboolean UI_OVASliderNumberKey(int key,qboolean down) {
    menucommon_s *item;
    int character=0;
    if (!down || !uis.activemenu || uis.activemenu==&sliderNumber.menu) return qfalse;
    item=Menu_ItemAtCursor(uis.activemenu);
    if (!item || (item->flags&(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED)) ||
        (item->type!=MTYPE_SLIDER && !OVA_IsOptionSlider(item)) ||
        !UI_OVAScrollVisible(item)) return qfalse;
    if (key & K_CHAR_FLAG) {
        character=key&~K_CHAR_FLAG;
        if ((character<'0' || character>'9') && character!='.' && character!=',' && character!='-')
            return qfalse;
    } else if (key==K_MOUSE1) {
        if (!(item->flags&QMF_HASMOUSEFOCUS) || uis.cursorx < OVA_SliderTrackLeft(item)+OVA_SLIDER_TRACK_WIDTH+4 ||
            uis.cursorx > item->right || uis.cursory < item->top || uis.cursory > item->bottom)
            return qfalse;
    } else if (key!=K_ENTER && key!=K_KP_ENTER) return qfalse;

    memset(&sliderNumber,0,sizeof(sliderNumber));
    sliderNumber.target=item;
    sliderNumber.menu.ovaDialog=qtrue;
    sliderNumber.menu.draw=OVA_DrawSliderNumber;
    sliderNumber.menu.key=OVA_SliderNumberInput;
    sliderNumber.field.generic.type=MTYPE_FIELD;
    sliderNumber.field.generic.flags=QMF_SMALLFONT;
    sliderNumber.field.generic.x=260;
    sliderNumber.field.generic.y=217;
    sliderNumber.field.field.widthInChars=16;
    sliderNumber.field.field.maxchars=15;
    Menu_AddItem(&sliderNumber.menu,&sliderNumber.field);
    if (item->type==MTYPE_SLIDER) {
        const menuslider_s *slider=(const menuslider_s *)item;
        const char *suffix;
        float offset;
        const float unit=OVA_SliderUnits(slider,&offset,&suffix);
        const float displayed=((item->flags&QMF_OVA_FPS_BAR) && slider->curvalue==slider->maxvalue)?
            0:(slider->curvalue+offset)*unit;
        Com_sprintf(sliderNumber.field.field.buffer,sizeof(sliderNumber.field.field.buffer),"%.6g",displayed);
    } else {
        const menulist_s *choice=(const menulist_s *)item;
        float value;
        if (OVA_ReadSliderNumber(choice->itemnames[choice->curvalue],&value,qtrue))
            Com_sprintf(sliderNumber.field.field.buffer,sizeof(sliderNumber.field.field.buffer),"%.6g",value);
    }
    sliderNumber.field.field.cursor=strlen(sliderNumber.field.field.buffer);
    sliderNumber.replace=qtrue;
    UI_PushMenu(&sliderNumber.menu);
    if (character) OVA_SliderNumberInput(key);
    return qtrue;
}

static void Slider_Draw(menuslider_s *s) {
    float *color=(s->generic.flags&QMF_GRAYED)?text_color_disabled:text_color_normal;
    UI_DrawOptionLabel(s->generic.x-SMALLCHAR_WIDTH,s->generic.y,s->generic.name,UI_RIGHT|UI_SMALLFONT,color);
    OVA_MenuSliderValue(s,color);
}

/*
=================
SpinControl_Init
=================
*/
static qboolean OVA_NumericChoices(const menulist_s *choice) {
    int i, numeric = 0;
    for (i = 0; i < choice->numitems; ++i) {
        const char *label = choice->itemnames[i];
        if (!Q_stricmp(label, "Off") || !Q_stricmp(label, "Default") ||
            !Q_stricmp(label, "Unlimited")) continue;
        if (*label == '-' || *label == '+') ++label;
        if (*label < '0' || *label > '9') return qfalse;
        for (; *label; ++label) {
            if ((*label < '0' || *label > '9') && *label != '.' && *label != '%')
                return qfalse;
        }
        ++numeric;
    }
    return numeric >= 2;
}

static void SpinControl_Init( menulist_s *s ) {
	int	len;
	int	l;
	const char* str;

	if (s->generic.name)
		len = strlen(s->generic.name) * SMALLCHAR_WIDTH;
	else
		len = 0;

	s->generic.left	= s->generic.x - SMALLCHAR_WIDTH - len;

	len = s->numitems = 0;
	while ( (str = s->itemnames[s->numitems]) != 0 )
	{
		l = strlen(str);
		if (l > len)
			len = l;

		s->numitems++;
	}		

	s->generic.top	  =	s->generic.y;
	s->generic.right  =	s->generic.x + (len+1)*SMALLCHAR_WIDTH;
	s->generic.bottom =	s->generic.y + SMALLCHAR_HEIGHT;
    if (OVA_NumericChoices(s)) s->generic.flags |= QMF_OVA_CHOICE_BAR;
}

/*
=================
SpinControl_Key
=================
*/
static sfxHandle_t SpinControl_Step( menulist_s *s, int direction, qboolean wrap )
{
	int next = s->curvalue;
	int visited;
	for ( visited = 0; visited < s->numitems; ++visited ) {
		next += direction;
		if ( next < 0 || next >= s->numitems ) {
			if ( !wrap ) break;
			next = direction > 0 ? 0 : s->numitems - 1;
		}
		if ( next < 32 && (s->disabledItems & (1u << next)) ) continue;
		if ( next == s->curvalue ) break;
		s->curvalue = next;
		if ( s->generic.callback ) s->generic.callback( s, QM_ACTIVATED );
		return menu_move_sound ? menu_move_sound : -1;
	}
	return menu_buzz_sound ? menu_buzz_sound : -1;
}

static sfxHandle_t SpinControl_Key( menulist_s *s, int key )
{
    if (OVA_IsOptionSlider(&s->generic)) {
        if (key == K_MOUSE1) return OVA_SliderAt(&s->generic, qtrue);
        if (key == K_ENTER || key == K_KP_ENTER) return menu_null_sound;
    }
	switch ( key ) {
		case K_ENTER:
		case K_KP_ENTER:
		case K_MOUSE1:
			return SpinControl_Step( s, 1, qtrue );
		case K_KP_LEFTARROW:
        case K_LEFTARROW:
			return SpinControl_Step( s, -1, qfalse );
		case K_KP_RIGHTARROW:
        case K_RIGHTARROW:
			return SpinControl_Step( s, 1, qfalse );
	}
	return 0;
}

/*
=================
SpinControl_Draw
=================
*/
static void SpinControl_Draw( menulist_s *s )
{
	float *color;
	int	x,y;
	int	style;
	qboolean focus;

	x = s->generic.x;
	y =	s->generic.y;

	style = UI_SMALLFONT;
	focus = (s->generic.parent->cursor == s->generic.menuPosition);

	if ( s->generic.flags & QMF_GRAYED )
		color = text_color_disabled;
	else if ( focus )
	{
		color = text_color_highlight;
		style |= UI_PULSE;
	}
	else if ( s->generic.flags & QMF_BLINK )
	{
		color = text_color_highlight;
		style |= UI_BLINK;
	}
	else
		color = text_color_normal;

	if ( focus )
	{
		// draw cursor
		UI_FillRect( s->generic.left, s->generic.top, s->generic.right-s->generic.left+1, s->generic.bottom-s->generic.top+1, listbar_color ); 
		UI_DrawChar( x, y, 13, UI_CENTER|UI_BLINK|UI_SMALLFONT, color);
	}

	UI_DrawOptionLabel( x - SMALLCHAR_WIDTH, y, s->generic.name, style|UI_RIGHT, color );
	UI_DrawString( x + SMALLCHAR_WIDTH, y, s->itemnames[s->curvalue], style|UI_LEFT, color );
}

/*
=================
ScrollList_Init
=================
*/
static void ScrollList_Init( menulist_s *l )
{
	int		w;

	l->oldvalue = 0;
	l->curvalue = 0;
	l->top      = 0;

	if( !l->columns ) {
		l->columns = 1;
		l->seperation = 0;
	}
	else if( !l->seperation ) {
		l->seperation = 3;
	}

	w = ( (l->width + l->seperation) * l->columns - l->seperation) * SMALLCHAR_WIDTH;

	l->generic.left   =	l->generic.x;
	l->generic.top    = l->generic.y;	
	l->generic.right  =	l->generic.x + w;
	l->generic.bottom =	l->generic.y + l->height * SMALLCHAR_HEIGHT;

	if( l->generic.flags & QMF_CENTER_JUSTIFY ) {
		l->generic.left -= w / 2;
		l->generic.right -= w / 2;
	}
}

/*
=================
ScrollList_Key
=================
*/
sfxHandle_t ScrollList_Key( menulist_s *l, int key )
{
	int	x;
	int	y;
	int	w;
	int	i;
	int	j;	
	int	c;
	int	cursorx;
	int	cursory;
	int	column;
	int	index;

	switch (key)
	{
		case K_MOUSE1:
			if (l->generic.flags & QMF_HASMOUSEFOCUS)
			{
				// check scroll region
				x = l->generic.x;
				y = l->generic.y;
				w = ( (l->width + l->seperation) * l->columns - l->seperation) * SMALLCHAR_WIDTH;
				if( l->generic.flags & QMF_CENTER_JUSTIFY ) {
					x -= w / 2;
				}
				if (UI_CursorInRect( x, y, w, l->height*SMALLCHAR_HEIGHT ))
				{
					cursorx = (uis.cursorx - x)/SMALLCHAR_WIDTH;
					column = cursorx / (l->width + l->seperation);
					cursory = (uis.cursory - y)/SMALLCHAR_HEIGHT;
					index = column * l->height + cursory;
					if (l->top + index < l->numitems)
					{
						l->oldvalue = l->curvalue;
						l->curvalue = l->top + index;

						if (l->oldvalue != l->curvalue && l->generic.callback)
						{
							l->generic.callback( l, QM_GOTFOCUS );
							return (menu_move_sound);
						}
					}
				}
			
				// absorbed, silent sound effect
				return (menu_null_sound);
			}
			break;

		case K_HOME:
			l->oldvalue = l->curvalue;
			l->curvalue = 0;
			l->top      = 0;

			if (l->oldvalue != l->curvalue && l->generic.callback)
			{
				l->generic.callback( l, QM_GOTFOCUS );
				return (menu_move_sound);
			}
			return (menu_buzz_sound);

		case K_END:
			l->oldvalue = l->curvalue;
			l->curvalue = l->numitems-1;
			if( l->columns > 1 ) {
				c = (l->curvalue / l->height + 1) * l->height;
				l->top = c - (l->columns * l->height);
			}
			else {
				l->top = l->curvalue - (l->height - 1);
			}
			if (l->top < 0)
				l->top = 0;			

			if (l->oldvalue != l->curvalue && l->generic.callback)
			{
				l->generic.callback( l, QM_GOTFOCUS );
				return (menu_move_sound);
			}
			return (menu_buzz_sound);

		case K_PGUP:
			if( l->columns > 1 ) {
				return menu_null_sound;
			}

			if (l->curvalue > 0)
			{
				l->oldvalue = l->curvalue;
				l->curvalue -= l->height-1;
				if (l->curvalue < 0)
					l->curvalue = 0;
				l->top = l->curvalue;
				if (l->top < 0)
					l->top = 0;

				if (l->generic.callback)
					l->generic.callback( l, QM_GOTFOCUS );

				return (menu_move_sound);
			}
			return (menu_buzz_sound);

		case K_PGDN:
			if( l->columns > 1 ) {
				return menu_null_sound;
			}

			if (l->curvalue < l->numitems-1)
			{
				l->oldvalue = l->curvalue;
				l->curvalue += l->height-1;
				if (l->curvalue > l->numitems-1)
					l->curvalue = l->numitems-1;
				l->top = l->curvalue - (l->height-1);
				if (l->top < 0)
					l->top = 0;

				if (l->generic.callback)
					l->generic.callback( l, QM_GOTFOCUS );

				return (menu_move_sound);
			}
			return (menu_buzz_sound);

		case K_UPARROW:
			if( l->curvalue == 0 ) {
				return menu_buzz_sound;
			}

			l->oldvalue = l->curvalue;
			l->curvalue--;

			if( l->curvalue < l->top ) {
				if( l->columns == 1 ) {
					l->top--;
				}
				else {
					l->top -= l->height;
				}
			}

			if( l->generic.callback ) {
				l->generic.callback( l, QM_GOTFOCUS );
			}

			return (menu_move_sound);

		case K_DOWNARROW:
			if( l->curvalue == l->numitems - 1 ) {
				return menu_buzz_sound;
			}

			l->oldvalue = l->curvalue;
			l->curvalue++;

			if( l->curvalue >= l->top + l->columns * l->height ) {
				if( l->columns == 1 ) {
					l->top++;
				}
				else {
					l->top += l->height;
				}
			}

			if( l->generic.callback ) {
				l->generic.callback( l, QM_GOTFOCUS );
			}

			return menu_move_sound;

		case K_LEFTARROW:
			if( l->columns == 1 ) {
				return menu_null_sound;
			}

			if( l->curvalue < l->height ) {
				return menu_buzz_sound;
			}

			l->oldvalue = l->curvalue;
			l->curvalue -= l->height;

			if( l->curvalue < l->top ) {
				l->top -= l->height;
			}

			if( l->generic.callback ) {
				l->generic.callback( l, QM_GOTFOCUS );
			}

			return menu_move_sound;

		case K_RIGHTARROW:
			if( l->columns == 1 ) {
				return menu_null_sound;
			}

			c = l->curvalue + l->height;

			if( c >= l->numitems ) {
				return menu_buzz_sound;
			}

			l->oldvalue = l->curvalue;
			l->curvalue = c;

			if( l->curvalue > l->top + l->columns * l->height - 1 ) {
				l->top += l->height;
			}

			if( l->generic.callback ) {
				l->generic.callback( l, QM_GOTFOCUS );
			}

			return menu_move_sound;
	}

	// cycle look for ascii key inside list items
	if ( !Q_isprint( key ) )
		return (0);

	// force to lower for case insensitive compare
	if ( Q_isupper( key ) )
	{
		key -= 'A' - 'a';
	}

	// iterate list items
	for (i=1; i<=l->numitems; i++)
	{
		j = (l->curvalue + i) % l->numitems;
		c = l->itemnames[j][0];
		if ( Q_isupper( c ) )
		{
			c -= 'A' - 'a';
		}

		if (c == key)
		{
			// set current item, mimic windows listbox scroll behavior
			if (j < l->top)
			{
				// behind top most item, set this as new top
				l->top = j;
			}
			else if (j > l->top+l->height-1)
			{
				// past end of list box, do page down
				l->top = (j+1) - l->height;
			}
			
			if (l->curvalue != j)
			{
				l->oldvalue = l->curvalue;
				l->curvalue = j;
				if (l->generic.callback)
					l->generic.callback( l, QM_GOTFOCUS );
				return ( menu_move_sound );			
			}

			return (menu_buzz_sound);
		}
	}

	return (menu_buzz_sound);
}

/*
=================
ScrollList_Draw
=================
*/
void ScrollList_Draw( menulist_s *l )
{
	int			x;
	int			u;
	int			y;
	int			i;
	int			base;
	int			column;
	float*		color;
	qboolean	hasfocus;
	int			style;

	hasfocus = (l->generic.parent->cursor == l->generic.menuPosition);

	x =	l->generic.x;
	for( column = 0; column < l->columns; column++ ) {
		y =	l->generic.y;
		base = l->top + column * l->height;
		for( i = base; i < base + l->height; i++) {
			if (i >= l->numitems)
				break;

			if (i == l->curvalue)
			{
				u = x - 2;
				if( l->generic.flags & QMF_CENTER_JUSTIFY ) {
					u -= (l->width * SMALLCHAR_WIDTH) / 2 + 1;
				}

				UI_FillRect(u,y,l->width*SMALLCHAR_WIDTH,SMALLCHAR_HEIGHT+2,listbar_color);
				color = text_color_highlight;

				if (hasfocus)
					style = UI_PULSE|UI_LEFT|UI_SMALLFONT;
				else
					style = UI_LEFT|UI_SMALLFONT;
			}
			else
			{
				color = text_color_normal;
				style = UI_LEFT|UI_SMALLFONT;
			}
			if( l->generic.flags & QMF_CENTER_JUSTIFY ) {
				style |= UI_CENTER;
			}

			UI_DrawString(
				x,
				y,
				l->itemnames[i],
				style,
				color);

			y += SMALLCHAR_HEIGHT;
		}
		x += (l->width + l->seperation) * SMALLCHAR_WIDTH;
	}
}

/*
=================
Menu_AddItem
=================
*/
void Menu_AddItem( menuframework_s *menu, void *item )
{
	menucommon_s	*itemptr;
    if(OVA_LegacyMenuFrame((menucommon_s*)item))return;

	if (menu->nitems >= MAX_MENUITEMS)
		trap_Error ("Menu_AddItem: excessive items");

	menu->items[menu->nitems] = item;
	((menucommon_s*)menu->items[menu->nitems])->parent        = menu;
	((menucommon_s*)menu->items[menu->nitems])->menuPosition  = menu->nitems;
	((menucommon_s*)menu->items[menu->nitems])->flags        &= ~QMF_HASMOUSEFOCUS;

	// perform any item specific initializations
	itemptr = (menucommon_s*)item;
	if (!(itemptr->flags & QMF_NODEFAULTINIT))
	{
		switch (itemptr->type)
		{
			case MTYPE_ACTION:
				Action_Init((menuaction_s*)item);
				break;

			case MTYPE_FIELD:
				MenuField_Init((menufield_s*)item);
				break;

			case MTYPE_SPINCONTROL:
				SpinControl_Init((menulist_s*)item);
				break;

			case MTYPE_RADIOBUTTON:
				RadioButton_Init((menuradiobutton_s*)item);
				break;

			case MTYPE_SLIDER:
				Slider_Init((menuslider_s*)item);
				break;

			case MTYPE_BITMAP:
				Bitmap_Init((menubitmap_s*)item);
				break;

			case MTYPE_TEXT:
				Text_Init((menutext_s*)item);
				break;

			case MTYPE_SCROLLLIST:
				ScrollList_Init((menulist_s*)item);
				break;

			case MTYPE_PTEXT:
				PText_Init((menutext_s*)item);
				break;

			case MTYPE_BTEXT:
				BText_Init((menutext_s*)item);
				break;

			default:
				trap_Error( va("Menu_Init: unknown type %d", itemptr->type) );
		}
	}

	menu->nitems++;
}

/*
=================
Menu_CursorMoved
=================
*/
void Menu_CursorMoved( menuframework_s *m )
{
	void (*callback)( void *self, int notification );
	
    UI_OVAScrollEnsure(m);
	if (m->cursor_prev == m->cursor)
		return;

	if (m->cursor_prev >= 0 && m->cursor_prev < m->nitems)
	{
		callback = ((menucommon_s*)(m->items[m->cursor_prev]))->callback;
		if (callback)
			callback(m->items[m->cursor_prev],QM_LOSTFOCUS);
	}
	
	if (m->cursor >= 0 && m->cursor < m->nitems)
	{
		callback = ((menucommon_s*)(m->items[m->cursor]))->callback;
		if (callback)
			callback(m->items[m->cursor],QM_GOTFOCUS);
	}
}

/*
=================
Menu_SetCursor
=================
*/
void Menu_SetCursor( menuframework_s *m, int cursor )
{
	if (((menucommon_s*)(m->items[cursor]))->flags & (QMF_GRAYED|QMF_INACTIVE))
	{
		// cursor can't go there
		return;
	}

	m->cursor_prev = m->cursor;
	m->cursor      = cursor;

	Menu_CursorMoved( m );
}

/*
=================
Menu_SetCursorToItem
=================
*/
void Menu_SetCursorToItem( menuframework_s *m, void* ptr )
{
	int	i;

	for (i=0; i<m->nitems; i++)
	{
		if (m->items[i] == ptr)
		{
			Menu_SetCursor( m, i );
			return;
		}
	}
}

/*
** Menu_AdjustCursor
**
** This function takes the given menu, the direction, and attempts
** to adjust the menu's cursor so that it's at the next available
** slot.
*/
void Menu_AdjustCursor( menuframework_s *m, int dir ) {
	menucommon_s	*item = NULL;
	qboolean		wrapped = qfalse;

wrap:
	while ( m->cursor >= 0 && m->cursor < m->nitems ) {
		item = ( menucommon_s * ) m->items[m->cursor];
		if (( item->flags & (QMF_GRAYED|QMF_MOUSEONLY|QMF_INACTIVE) ) ) {
			m->cursor += dir;
		}
		else {
			break;
		}
	}

	if ( dir == 1 ) {
		if ( m->cursor >= m->nitems ) {
			if ( m->wrapAround ) {
				if ( wrapped ) {
					m->cursor = m->cursor_prev;
					return;
				}
				m->cursor = 0;
				wrapped = qtrue;
				goto wrap;
			}
			m->cursor = m->cursor_prev;
		}
	}
	else {
		if ( m->cursor < 0 ) {
			if ( m->wrapAround ) {
				if ( wrapped ) {
					m->cursor = m->cursor_prev;
					return;
				}
				m->cursor = m->nitems - 1;
				wrapped = qtrue;
				goto wrap;
			}
			m->cursor = m->cursor_prev;
		}
	}
}

/*
=================
Menu_Draw
=================
*/
/* OPENVAMPARENA_RUNTIME62_SECONDARY_BACKGROUND */
static qhandle_t ovaSecondaryBackground;
extern qboolean OVA_IsRootMenu(menuframework_s *menu);
void OVA_DrawSecondaryBackground( menuframework_s *menu ) {
    if(!menu || menu->ovaDialog || OVA_IsRootMenu(menu) || !menu->fullscreen)return;
    UI_OVAConceptBackground(qfalse);
}
void Menu_Draw( menuframework_s *menu )
{
	int				i;
	menucommon_s	*itemptr;
	/* Background is drawn once by UI_Refresh before custom menu content. */

	// draw menu
	for (i=0; i<menu->nitems; i++)
	{
		itemptr = (menucommon_s*)menu->items[i];

		if ((itemptr->flags & QMF_HIDDEN) || !UI_OVAScrollVisible(itemptr))
			continue;

        UI_OVAScrollClip(itemptr);
		if (!itemptr->ownerdraw && (OVA_ConceptOption(itemptr) || OVA_ConceptText(itemptr)))continue;
		if (itemptr->ownerdraw)
		{
			// total subclassing, owner draws everything
			itemptr->ownerdraw( itemptr );
		}	
		else 
		{
			switch (itemptr->type)
			{	
				case MTYPE_RADIOBUTTON:
					RadioButton_Draw( (menuradiobutton_s*)itemptr );
					break;

				case MTYPE_FIELD:
					MenuField_Draw( (menufield_s*)itemptr );
					break;
		
				case MTYPE_SLIDER:
					Slider_Draw( (menuslider_s*)itemptr );
					break;
 
				case MTYPE_SPINCONTROL:
					SpinControl_Draw( (menulist_s*)itemptr );
					break;
		
				case MTYPE_ACTION:
					Action_Draw( (menuaction_s*)itemptr );
					break;
		
				case MTYPE_BITMAP:
					Bitmap_Draw( (menubitmap_s*)itemptr );
					break;

				case MTYPE_TEXT:
					Text_Draw( (menutext_s*)itemptr );
					break;

				case MTYPE_SCROLLLIST:
					ScrollList_Draw( (menulist_s*)itemptr );
					break;
				
				case MTYPE_PTEXT:
					PText_Draw( (menutext_s*)itemptr );
					break;

				case MTYPE_BTEXT:
					BText_Draw( (menutext_s*)itemptr );
					break;

				default:
					trap_Error( va("Menu_Draw: unknown type %d", itemptr->type) );
			}
		}
#ifndef NDEBUG
		if( uis.debug ) {
			int	x;
			int	y;
			int	w;
			int	h;

			if( !( itemptr->flags & QMF_INACTIVE ) ) {
				x = itemptr->left;
				y = itemptr->top;
				w = itemptr->right - itemptr->left + 1;
				h =	itemptr->bottom - itemptr->top + 1;

				if (itemptr->flags & QMF_HASMOUSEFOCUS) {
					UI_DrawRect(x, y, w, h, colorYellow );
				}
				else {
					UI_DrawRect(x, y, w, h, colorWhite );
				}
			}
		}
#endif
	}

    UI_OVAScissor(qfalse,0,0,0,0);
    UI_OVAScrollDraw(menu);
	itemptr = Menu_ItemAtCursor( menu );
	if ( itemptr && itemptr->statusbar)
		itemptr->statusbar( ( void * ) itemptr );
}

/*
=================
Menu_ItemAtCursor
=================
*/
void *Menu_ItemAtCursor( menuframework_s *m )
{
	if ( m->cursor < 0 || m->cursor >= m->nitems )
		return NULL;

	return m->items[m->cursor];
}

/*
=================
Menu_ActivateItem
=================
*/
sfxHandle_t Menu_ActivateItem( menuframework_s *s, menucommon_s* item ) {
    const char *action=OVA_MenuAction(item);
    if(action && !Q_stricmp(action,"BACK") && OVA_ConfirmSettingsLeave(s,-1))return menu_null_sound;
	if ( item->callback ) {
		item->callback( item, QM_ACTIVATED );
		if( !( item->flags & QMF_SILENT ) ) {
			return menu_move_sound;
		}
	}

	return 0;
}

/*
=================
Menu_DefaultKey
=================
*/
sfxHandle_t Menu_DefaultKey( menuframework_s *m, int key )
{
	sfxHandle_t        sound = 0;
    menucommon_s    *item;
    static menucommon_s *ovaClickedItem;
    static menuframework_s *ovaClickedMenu;
    static int ovaClickedAt;
	int				cursor_prev;

    qboolean reverseEnter=OVA_SettingsCategory(m)<0 && (key==K_ENTER || key==K_KP_ENTER) && trap_Key_IsDown(K_SHIFT);
    if(UI_OVAScrollKey(m,key,qtrue))return menu_move_sound;
    if(m && OVA_SettingsKey(m,key))return menu_move_sound;
    item=m && m->nitems?Menu_ItemAtCursor(m):NULL;
    if(item && item->type!=MTYPE_FIELD) {
        /* Two-column settings and explicit page/list handlers own arrows.
         * Elsewhere arrows neither activate actions (including Quit/binds)
         * nor unexpectedly pop a complete menu. Text fields keep their keys. */
        if(item->type!=MTYPE_SCROLLLIST && item->type!=MTYPE_SPINCONTROL &&
           item->type!=MTYPE_RADIOBUTTON && !OVA_IsOptionSlider(item) &&
           (key==K_LEFTARROW || key==K_RIGHTARROW))return menu_null_sound;
        if(reverseEnter && (item->type==MTYPE_SLIDER || item->type==MTYPE_SPINCONTROL || item->type==MTYPE_RADIOBUTTON))key=K_MOUSE2;
    }

	// menu system keys
	switch ( key )
	{
        case K_MOUSE4:
        case K_ESCAPE:
            if(OVA_ConfirmSettingsLeave(m,-1))return menu_null_sound;
            UI_PopMenu();
			return menu_out_sound;
	}

	if (!m || !m->nitems)
		return 0;

	// route key stimulus to widget
	item = Menu_ItemAtCursor( m );
    if(item && OVA_SettingsCategory(m)>=0 &&
       (item->type==MTYPE_SLIDER || item->type==MTYPE_SPINCONTROL || item->type==MTYPE_RADIOBUTTON) &&
       key!=K_MOUSE1 && key!=K_MOUSE2 && key!=K_TAB &&
       !((item->type==MTYPE_SPINCONTROL || item->type==MTYPE_RADIOBUTTON) &&
          (key==K_ENTER || key==K_KP_ENTER || key==K_LEFTARROW || key==K_RIGHTARROW ||
           key==K_KP_LEFTARROW || key==K_KP_RIGHTARROW)) &&
       !((item->flags & QMF_OVA_FPS_BAR) &&
         (key == K_HOME || key == K_KP_HOME || key == K_END || key == K_KP_END)) &&
       !(OVA_IsOptionSlider(item) &&
          (key == K_LEFTARROW || key == K_RIGHTARROW || key == K_KP_LEFTARROW || key == K_KP_RIGHTARROW)))return menu_null_sound;
	if (item && !(item->flags & (QMF_GRAYED|QMF_INACTIVE))
        && (!(item->flags & QMF_MOUSEONLY) || key == K_MOUSE1 || key == K_MOUSE2 || key == K_MOUSE3)
        && ((key != K_MOUSE1 && key != K_MOUSE2) || reverseEnter || (item->flags & QMF_HASMOUSEFOCUS)))
	{
        if(key==K_MOUSE2) {
            if((item->type==MTYPE_SPINCONTROL || item->type==MTYPE_SLIDER || item->type==MTYPE_RADIOBUTTON) &&
               OVA_OptionButtonDirection(item))return -1;
            if(item->type==MTYPE_SPINCONTROL) {
                menulist_s *s=(menulist_s*)item;
                if (OVA_IsOptionSlider(item)) return menu_null_sound;
                return SpinControl_Step(s, -1, qtrue);
            }
            if(item->type==MTYPE_SLIDER)return Slider_Key((menuslider_s*)item,K_MOUSE2);
            if(item->type==MTYPE_RADIOBUTTON)key=K_ENTER;
            else return -1;
        }
		switch (item->type)
		{
            case MTYPE_SPINCONTROL:
                if(key==K_MOUSE1) {
                    if(OVA_OptionButtonDirection(item)<0) {
                        menulist_s *choice=(menulist_s*)item;
                        return SpinControl_Step(choice, -1, qtrue);
                    }
                }
                sound = SpinControl_Key( (menulist_s*)item, key );
				break;

			case MTYPE_RADIOBUTTON:
				sound = RadioButton_Key( (menuradiobutton_s*)item, key );
				break;

			case MTYPE_SLIDER:
				sound = Slider_Key( (menuslider_s*)item, key );
				break;

			case MTYPE_SCROLLLIST:
				sound = ScrollList_Key( (menulist_s*)item, key );
				break;

			case MTYPE_FIELD:
				sound = MenuField_Key( (menufield_s*)item, &key );
				if (((menufield_s*)item)->generic.callback) {
					((menufield_s*)item)->generic.callback(item, QM_ACTIVATED);
				}
				break;
		}

		if (sound) {
			// key was handled
			return sound;		
		}
	}

	// default handling
	switch ( key )
	{
#ifndef NDEBUG
		case K_F11:
			uis.debug ^= 1;
			break;

		case K_F12:
			trap_Cmd_ExecuteText(EXEC_APPEND, "screenshot\n");
			break;
#endif
		case K_UPARROW:
			cursor_prev    = m->cursor;
			m->cursor_prev = m->cursor;
			m->cursor--;
			Menu_AdjustCursor( m, -1 );
			if ( cursor_prev != m->cursor ) {
				Menu_CursorMoved( m );
				sound = menu_move_sound;
			}
			break;

		case K_TAB:
		case K_DOWNARROW:
			cursor_prev    = m->cursor;
			m->cursor_prev = m->cursor;
			m->cursor++;
			Menu_AdjustCursor( m, 1 );
			if ( cursor_prev != m->cursor ) {
				Menu_CursorMoved( m );
				sound = menu_move_sound;
			}
			break;

		case K_MOUSE1:
        case K_MOUSE3:
            if (item && (item->flags & QMF_HASMOUSEFOCUS) && !(item->flags & (QMF_GRAYED|QMF_INACTIVE))) {
                return Menu_ActivateItem(m,item);
            }
			break;

		case K_JOY1:
		case K_JOY2:
		case K_JOY3:
		case K_JOY4:
		case K_AUX1:
		case K_AUX2:
		case K_AUX3:
		case K_AUX4:
		case K_AUX5:
		case K_AUX6:
		case K_AUX7:
		case K_AUX8:
		case K_AUX9:
		case K_AUX10:
		case K_AUX11:
		case K_AUX12:
		case K_AUX13:
		case K_AUX14:
		case K_AUX15:
		case K_AUX16:
		case K_KP_ENTER:
		case K_ENTER:
			if (item)
				if (!(item->flags & (QMF_MOUSEONLY|QMF_GRAYED|QMF_INACTIVE)))
					return (Menu_ActivateItem( m, item ));
			break;
	}

	return sound;
}

/*
=================
Menu_Cache
=================
*/
void Menu_Cache( void )
{
	OVA_CacheHeader();
	uis.charset = trap_R_RegisterShaderNoMip( "gfx/openvamparena/ui/ova_display" ); /* OPENVAMPARENA_RUNTIME28_HIRES_UI_FONT */
	uis.charsetProp = uis.charset;
	uis.charsetPropGlow = uis.charset;
	uis.charsetPropB = uis.charset;
	uis.cursor = trap_R_RegisterShaderNoMip( "gfx/openvamparena/ui/cursor" ); /* OPENVAMPARENA_RUNTIME24_OA_MENU_ASSETS */
	uis.rb_on           = trap_R_RegisterShaderNoMip( "menu/art/switch_on" );
	uis.rb_off          = trap_R_RegisterShaderNoMip( "menu/art/switch_off" );

	uis.whiteShader = trap_R_RegisterShaderNoMip( "white" );
	//if ( uis.glconfig.hardwareType == GLHW_RAGEPRO ) {
	//	// the blend effect turns to shit with the normal 
	//	uis.menuBackShader	= trap_R_RegisterShaderNoMip( "menubackRagePro" );
	//} else {
	//	uis.menuBackShader	= trap_R_RegisterShaderNoMip( "menuback_blueish" );
	//}
	//uis.menuBackNoLogoShader = trap_R_RegisterShaderNoMip( "menubacknologo_blueish" );

	uis.menuBackShader	= trap_R_RegisterShaderNoMip( "menuback_ratmod" );
	uis.menuBackNoLogoShader = trap_R_RegisterShaderNoMip( "menubacknologo_ratmod" );
	
	menu_in_sound = trap_S_RegisterSound( "sound/openvamparena/ui/menu1.wav", qfalse );
	menu_move_sound = trap_S_RegisterSound( "sound/openvamparena/ui/menu2.wav", qfalse );
	menu_out_sound = trap_S_RegisterSound( "sound/openvamparena/ui/menu3.wav", qfalse );
	menu_buzz_sound = trap_S_RegisterSound( "sound/openvamparena/ui/menu4.wav", qfalse );
	weaponChangeSound = trap_S_RegisterSound( "sound/openvamparena/ui/weapon_change.wav", qfalse );

	// need a nonzero sound, make an empty sound for this
	menu_null_sound = -1;

	sliderBar = trap_R_RegisterShaderNoMip( "menu/art/slider2" );
	sliderButton_0 = trap_R_RegisterShaderNoMip( "menu/art/sliderbutt_0" );
	sliderButton_1 = trap_R_RegisterShaderNoMip( "menu/art/sliderbutt_1" );
}
#include "ova_rx09212_menu_scroll.inc"
	

/* Per-row defaults use the same plate, placement and Delete shortcut as
 * Display/Graphics. Cache defaults on menu creation, never on every frame. */

void UI_OVARowDefault(menucommon_s *item,float value) {
    if(item->type==MTYPE_SLIDER) {
        menuslider_s *s=(menuslider_s *)item;
        value=Com_Clamp(s->minvalue,s->maxvalue,value);
    } else if(item->type==MTYPE_RADIOBUTTON) value=value!=0;
    else if(item->type==MTYPE_SPINCONTROL) {
        menulist_s *list=(menulist_s *)item;
        if(value<0 || value>=list->numitems)return;
    } else return;
    item->resetValue=value;
    item->resetKnown=qtrue;
}

void UI_OVAReadDefaults(menuframework_s *menu,const ovaSettingHelp_t *help,int count,float sliderScale) {
    char value[128];
    int i,j;
    trap_Cvar_VariableStringBuffer("//trap_GetValue",value,sizeof(value));
    if(atoi(value)!=700)return;
    for(i=0;i<menu->nitems;i++) {
        menucommon_s *item=menu->items[i];
        if(!item || !item->callback || (item->type!=MTYPE_SLIDER &&
           item->type!=MTYPE_SPINCONTROL && item->type!=MTYPE_RADIOBUTTON))continue;
        for(j=0;j<count;j++)if(help[j].id==item->id && help[j].cvar) {
            const char *name=help[j].cvar;
            float v;
            if(!trap_OVA_GetEngineValue(value,sizeof(value),va("ova.cvar.default.%s",name)))break;
            v=atof(value);
            if(!Q_stricmp(name,"m_pitch"))v=v<0;
            else if(!Q_stricmp(name,"cl_allowDownload"))v=atoi(value)&1;
            else if(!Q_stricmp(name,"cg_damagePlums"))v=value[0] && strcmp(value,"0");
            else if(!Q_stricmp(name,"s_alDevice"))v=0;
            else if(item->type==MTYPE_SLIDER)v*=sliderScale;
            UI_OVARowDefault(item,v);
            break;
        }
    }
}

static qboolean OVA_RowResetVisible(menucommon_s *item) {
    float current;
    if(!item || !item->resetKnown || (item->flags&(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED)) ||
       !UI_OVAScrollVisible(item))return qfalse;
    if(item->type==MTYPE_SLIDER)current=((menuslider_s *)item)->curvalue;
    else if(item->type==MTYPE_RADIOBUTTON)current=((menuradiobutton_s *)item)->curvalue;
    else if(item->type==MTYPE_SPINCONTROL)current=((menulist_s *)item)->curvalue;
    else return qfalse;
    return fabs(current-item->resetValue)>.005f;
}

static qboolean OVA_RowResetHover(menucommon_s *item) {
    return uis.cursorx>=OVA_RESET_X(item) && uis.cursorx<OVA_RESET_X(item)+OVA_RESET_W(item) &&
        uis.cursory>=item->top && uis.cursory<item->bottom;
}

qboolean UI_OVAResetKey(menuframework_s *menu,int key) {
    int i;
    if(key!=K_DEL && key!=K_MOUSE1)return qfalse;
    for(i=0;i<menu->nitems;i++) {
        menucommon_s *item=menu->items[i];
        if(!OVA_RowResetVisible(item) || (key==K_DEL ? i!=menu->cursor : !OVA_RowResetHover(item)))continue;
        if(item->type==MTYPE_SLIDER)((menuslider_s *)item)->curvalue=item->resetValue;
        else if(item->type==MTYPE_RADIOBUTTON)((menuradiobutton_s *)item)->curvalue=(int)item->resetValue;
        else ((menulist_s *)item)->curvalue=(int)item->resetValue;
        if(item->callback)item->callback(item,QM_ACTIVATED);
        return qtrue;
    }
    return qfalse;
}

void UI_OVADrawResets(menuframework_s *menu) {
    const vec4_t idle={.105f,.11f,.135f,1}, focus={.36f,.043f,.10f,1};
    int i;
    for(i=0;i<menu->nitems;i++) {
        menucommon_s *item=menu->items[i];
        if(!OVA_RowResetVisible(item))continue;
        UI_OVADrawButtonPlate(OVA_RESET_X(item),item->top+1,OVA_RESET_W(item),item->bottom-item->top-2,
            OVA_RowResetHover(item)?focus:idle);
        if(OVA_DENSE(item))
            UI_OVADrawSizedLabel(OVA_RESET_X(item)+OVA_RESET_W(item)/2-11,item->y+3,"RESET",22,8,color_white);
        else UI_DrawString(OVA_RESET_X(item)+OVA_RESET_W(item)/2,item->y,"RESET",UI_CENTER|UI_SMALLFONT,color_white);
    }
}
