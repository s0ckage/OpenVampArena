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
// cg_drawtools.c -- helper functions called by cg_draw, cg_scoreboard, cg_info, etc
#include "cg_local.h"
#include "ova_beta090_font_atlas.h"
#include "ova_rx097_unicode.inc"
#include "ova_0974_score_ribbon.inc"

float CG_ArenaDisplayAdvance( int ch ) {
    return OVA_SansWidth(ch) + .026f;
}

qboolean CG_ArenaDisplayGlyph( int ch, float *x, float *y, float *w, float *h, vec4_t uv ) {
    int index = OVA_SansIndex(ch);
    float side = *h * (64.0f/55.0f);
    if ( !index ) return qfalse;
    if ( index<0 ) index=OVA_SansIndex('?');
    /* Square texels in board space, independent of the advance. Do not
     * round world vertices to screen pixels as the camera moves. */
    *x+=(*w-side)*.5f;
    *y+=(*h-side)*.5f;
    *w=*h=side;
    uv[0]=(index & 15)/16.0f;
    uv[1]=(index >> 4)/8.0f;
    uv[2]=uv[0]+1.0f/16;
    uv[3]=uv[1]+1.0f/8;
    return qtrue;
}

static void OVA_DrawFontCell(float x,float y,float w,float h,int ch,qhandle_t shader) {
    const ovaDisplayGlyph_t *g=OVA_FontCell(ch,&x,&y,&w,&h);
    if(!g)return;
    trap_R_DrawStretchPic(x,y,w,h,g->x/OVA_DISPLAY_ATLAS_WIDTH,g->y/OVA_DISPLAY_ATLAS_HEIGHT,
        (g->x+g->w)/OVA_DISPLAY_ATLAS_WIDTH,(g->y+g->h)/OVA_DISPLAY_ATLAS_HEIGHT,shader);
}


/*
================
CG_AdjustFrom640

Adjusted for resolution and screen aspect ratio
================
*/
void CG_AdjustFrom640( float *x, float *y, float *w, float *h ) {
#if 0
	// adjust for wide screens
	if ( cgs.glconfig.vidWidth * 480 > cgs.glconfig.vidHeight * 640 ) {
		*x += 0.5 * ( cgs.glconfig.vidWidth - ( cgs.glconfig.vidHeight * 640 / 480 ) );
	}
#endif
	// scale for screen sizes
	*x *= cgs.screenXScale;
	*y *= cgs.screenYScale;
	*w *= cgs.screenXScale;
	*h *= cgs.screenYScale;
}

/*
 * Converts a height referring to the virtual 640x480 screen to a width,
 * preserving the aspect ratio on the real screen
 */
float CG_HeightToWidth(float h) {
	return (h*cgs.screenYScale)/cgs.screenXScale;
}

/*
================
CG_FillRect

Coordinates are 640*480 virtual values
=================
*/
void CG_FillRect( float x, float y, float width, float height, const float *color ) {
	trap_R_SetColor( color );

	CG_AdjustFrom640( &x, &y, &width, &height );
	trap_R_DrawStretchPic( x, y, width, height, 0, 0, 0, 0, cgs.media.whiteShader );

	trap_R_SetColor( NULL );
}

/*
================
CG_DrawSides

Coords are virtual 640x480
================
*/
void CG_DrawSides(float x, float y, float w, float h, float size) {
	CG_AdjustFrom640( &x, &y, &w, &h );
	size *= cgs.screenXScale;
	trap_R_DrawStretchPic( x, y, size, h, 0, 0, 0, 0, cgs.media.whiteShader );
	trap_R_DrawStretchPic( x + w - size, y, size, h, 0, 0, 0, 0, cgs.media.whiteShader );
}

void CG_DrawTopBottom(float x, float y, float w, float h, float size) {
	CG_AdjustFrom640( &x, &y, &w, &h );
	size *= cgs.screenYScale;
	trap_R_DrawStretchPic( x, y, w, size, 0, 0, 0, 0, cgs.media.whiteShader );
	trap_R_DrawStretchPic( x, y + h - size, w, size, 0, 0, 0, 0, cgs.media.whiteShader );
}
/*
================
UI_DrawRect

Coordinates are 640*480 virtual values
=================
*/
void CG_DrawRect( float x, float y, float width, float height, float size, const float *color ) {
	trap_R_SetColor( color );

  CG_DrawTopBottom(x, y, width, height, size);
  CG_DrawSides(x, y, width, height, size);

	trap_R_SetColor( NULL );
}

/*
 * For widescreen compatibility
 * Draws the side lines the same size as the top/bottom lines on any screen
 */
void CG_DrawRectAspect( float x, float y, float width, float height, float size, const float *color ) {
	float sidesize = CG_HeightToWidth(size);
	trap_R_SetColor( color );

	if (sidesize > width) {
		sidesize = width;
	}

	CG_DrawTopBottom(x, y, width, height, size);
	CG_DrawSides(x, y, width, height, sidesize);

	trap_R_SetColor( NULL );
}

void CG_DrawCornersSides(float x, float y, float w, float h, float cornerlength, float size) {
	CG_AdjustFrom640( &x, &y, &w, &h );
	size *= cgs.screenXScale;
	cornerlength *= cgs.screenYScale;
	trap_R_DrawStretchPic( x, y, size, cornerlength, 0, 0, 0, 0, cgs.media.whiteShader );
	trap_R_DrawStretchPic( x + w - size, y, size, cornerlength, 0, 0, 0, 0, cgs.media.whiteShader );

	trap_R_DrawStretchPic( x, y+h-cornerlength, size, cornerlength, 0, 0, 0, 0, cgs.media.whiteShader );
	trap_R_DrawStretchPic( x + w - size, y+h-cornerlength, size, cornerlength, 0, 0, 0, 0, cgs.media.whiteShader );
}

void CG_DrawCornersTopBottom(float x, float y, float w, float h, float cornerlength, float size) {
	CG_AdjustFrom640( &x, &y, &w, &h );
	size *= cgs.screenYScale;
	cornerlength *= cgs.screenXScale;
	trap_R_DrawStretchPic( x, y, cornerlength, size, 0, 0, 0, 0, cgs.media.whiteShader );
	trap_R_DrawStretchPic( x, y + h - size, cornerlength, size, 0, 0, 0, 0, cgs.media.whiteShader );

	trap_R_DrawStretchPic( x+w-cornerlength, y, cornerlength, size, 0, 0, 0, 0, cgs.media.whiteShader );
	trap_R_DrawStretchPic( x+w-cornerlength, y + h - size, cornerlength, size, 0, 0, 0, 0, cgs.media.whiteShader );
}

void CG_DrawCorners( float x, float y, float width, float height, float cornerlength, float thickness, const float *color ) {
	float sidethickness = CG_HeightToWidth(thickness);
	trap_R_SetColor( color );

	if (sidethickness > width) {
		sidethickness = width;
	}

	CG_DrawCornersTopBottom(x, y, width, height, cornerlength, thickness);
	CG_DrawCornersSides(x, y, width, height, cornerlength, sidethickness);

	trap_R_SetColor( NULL );
}



/*
================
CG_DrawPic

Coordinates are 640*480 virtual values
=================
*/
void CG_DrawPic( float x, float y, float width, float height, qhandle_t hShader ) {
	CG_AdjustFrom640( &x, &y, &width, &height );
	trap_R_DrawStretchPic( x, y, width, height, 0, 0, 1, 1, hShader );
}

/*
 * Preserves aspect ratio on the real screen (not the 640x480 virtual screen)
 */
float CG_DrawPicSquareByHeight( float x, float y, float height, qhandle_t hShader ) {
	float width = CG_HeightToWidth(height);
	CG_AdjustFrom640( &x, &y, &width, &height );
	trap_R_DrawStretchPic( x, y, width, height, 0, 0, 1, 1, hShader );
	return width;
}

qhandle_t CG_SelectFont(float width,float height) { return cgs.media.charsetShader; }

/*
===============
CG_DrawCharFloat

Coordinates and size in 640*480 virtual screen size
===============
*/
void CG_DrawCharFloat(float x,float y,float width,float height,int ch) {
    float ax=x,ay=y,aw=width,ah=height;
    CG_AdjustFrom640(&ax,&ay,&aw,&ah);
    OVA_DrawFontCell(ax,ay,aw,ah,ch&255,cgs.media.charsetShader);
}


/*
===============
CG_DrawChar

Coordinates and size in 640*480 virtual screen size
===============
*/
void CG_DrawChar(int x,int y,int width,int height,int ch) {
    float ax=x,ay=y,aw=width,ah=height;
    CG_AdjustFrom640(&ax,&ay,&aw,&ah);
    OVA_DrawFontCell(ax,ay,aw,ah,ch&255,cgs.media.charsetShader);
}

#define OVA_DISPLAY_NAME CG_OVADisplayString
#define OVA_DISPLAY_ADJUST CG_AdjustFrom640
#define OVA_DISPLAY_XSCALE CG_HeightToWidth(1.0f)
#define OVA_DISPLAY_SHADOW (height/28.0f)
#define OVA_DISPLAY_PASS_NAME CG_OVADisplayPass
#include "ova_beta090_display_text.inc"
qboolean CG_OVADisplayControlLabel(float x, float y, const char *text, const float *color,
                                   float height, float maxWidth) {
    const char *p;
    float span = 0, advance;
    if (!ovaTextSans || !text || height <= 0 || maxWidth <= 0) return qfalse;
    /* Match the settings menu. Editor controls only contain plain text. */
    for (p = text; *p; ) span += OVA_SansWidth(OVA097_CGDecode(&p));
    if (span <= 0) return qtrue;
    advance = CG_HeightToWidth(height);
    if (advance * span > maxWidth) {
        height *= maxWidth / (advance * span);
        advance = maxWidth / span;
    }
    trap_R_SetColor(color);
    for (p = text; *p; ) {
        unsigned int code = OVA097_CGDecode(&p);
        float width = advance * OVA_SansWidth(code);
        OVA097_CGUnicodeChar(x, y, width, height, code);
        x += width;
    }
    trap_R_SetColor(NULL);
    return qtrue;
}
/* Fixed advance at a 700-unit cap height, matching the connection menu. */
int CG_OVAFontAdvance(int code) {return (int)(OVA_SansWidth(code)*910+.5f);}
#undef OVA_DISPLAY_PASS_NAME
/* Measure the exact existing atlas advances; UTF-8 and Q3 colors consume the
 * same glyphs as the existing renderer. No new font, loader or asset cache. */
float CG_OVADisplayTextWidth(const char *text,float height) {
    const unsigned char *s=(const unsigned char*)text;
    float width=0;int code,count=0;
    if(!text || height<=0)return 0;
    while(*s) {
        const ovaDisplayGlyph_t *glyph;
        if(Q_IsColorString((const char*)s)){s+=2;continue;}
        if(count++==256)return -1;
        code=OVA_DisplayCode(&s);if(code<0)return -1;
        glyph=(code==32 || code==160)?NULL:OVA_FontGlyph(code);
        if(!glyph && code!=32 && code!=160)return -1;
        width+=glyph?glyph->advance:300;
    }
    return width*(height/700.0f)*CG_HeightToWidth(1);
}
qboolean CG_OVADisplayColorString(float x,float y,const char *text,const float *color,
    float height,float maxWidth,int align) {
    const char *cursor,*start;char run[MAX_STRING_CHARS];
    vec4_t ink;float width,pen;int pass,length;
    if(!text || !*text || height<11)return qfalse;
    /* Preserve the unchanged plain-text call and its exact geometry. */
    if(!strchr(text,'^'))return CG_OVADisplayString(x,y,text,color,height,maxWidth,align);
    width=CG_OVADisplayTextWidth(text,height);if(width<0)return qfalse;
    if(maxWidth>0 && width>maxWidth){height*=maxWidth/width;if(height<11)return qfalse;width=maxWidth;}
    if(align==1)x-=width*.5f;else if(align==2)x-=width;
    /* Entire shadow first, then all ink. Each run uses the same original
     * render loop in single-pass mode; no shadow over adjacent colored ink. */
    for(pass=0;pass<2;pass++) {
        memcpy(ink,color,sizeof(ink));cursor=text;pen=x;
        while(*cursor) {
            if(Q_IsColorString(cursor)) {
                memcpy(ink,g_color_table[ColorIndex(cursor[1])],sizeof(ink));
                ink[3]=color[3];cursor+=2;continue;
            }
            start=cursor;
            while(*cursor && !Q_IsColorString(cursor))cursor++;
            length=(int)(cursor-start);if(length>=(int)sizeof(run))return qfalse;
            memcpy(run,start,length);run[length]=0;
            if(!CG_OVADisplayPass(pen,y,run,ink,height,0,0,pass,11))return qfalse;
            pen+=CG_OVADisplayTextWidth(run,height);
        }
    }
    return qtrue;
}

/* Static HUD labels use the same glyph metrics as CG_OVADisplayPass. Prepare
 * geometry only when text or resolution changes. */
void CG_PrepareHudGlyphRun(ovaHudGlyphRun_t *run, const char *text, float x, float y, float height, qboolean shadow) {
    const float scale = height / 700.0f, aspect = CG_HeightToWidth(1.0f);
    const float scaleX = scale * aspect, rasterScale = 1000.0f / OVA_DISPLAY_RASTER_SIZE;
    const float shadowOffset = height / 28.0f;
    const char *ch;

    run->count = 0;
    run->shadow = shadow;
    for (ch = text; *ch && run->count < (int)(sizeof(run->quads) / sizeof(run->quads[0])); ++ch) {
        const ovaDisplayGlyph_t *g = OVA_FontGlyph((unsigned char)*ch);
        float *q;
        if (!g) {
            x += 300 * scaleX;
            continue;
        }
        q = run->quads[run->count++];
        q[0] = x + g->left * scaleX;
        q[1] = y + height + g->top * scale;
        q[2] = g->w * rasterScale * scaleX;
        q[3] = g->h * rasterScale * scale;
        CG_AdjustFrom640(&q[0], &q[1], &q[2], &q[3]);
        q[4] = g->x / OVA_DISPLAY_ATLAS_WIDTH;
        q[5] = g->y / OVA_DISPLAY_ATLAS_HEIGHT;
        q[6] = (g->x + g->w) / OVA_DISPLAY_ATLAS_WIDTH;
        q[7] = (g->y + g->h) / OVA_DISPLAY_ATLAS_HEIGHT;
        x += g->advance * scaleX;
    }
    run->shadowX = shadowOffset * aspect * cgs.screenXScale;
    run->shadowY = shadowOffset * cgs.screenYScale;
}

static void CG_SubmitHudGlyphRun(const ovaHudGlyphRun_t *run, const float *color) {
    int i;
    if (run->shadow) {
        vec4_t ink = {0, 0, 0, 0};
        ink[3] = Com_Clamp(0.0f, .5f, color[3] * (2.0f / 3.0f));
        trap_R_SetColor(ink);
        for (i = 0; i < run->count; ++i) {
            const float *q = run->quads[i];
            trap_R_DrawStretchPic(q[0] + run->shadowX, q[1] + run->shadowY, q[2], q[3], q[4], q[5], q[6], q[7], ovaDisplayShader);
        }
    }
    trap_R_SetColor(color);
    for (i = 0; i < run->count; ++i) {
        const float *q = run->quads[i];
        trap_R_DrawStretchPic(q[0], q[1], q[2], q[3], q[4], q[5], q[6], q[7], ovaDisplayShader);
    }
}

static qboolean CG_HudDisplayAvailable(void) {
    if (!ovaDisplayShaderAttempted) {
        ovaDisplayShaderAttempted = qtrue;
        ovaDisplayShader = trap_R_RegisterShaderNoMip("gfx/openvamparena/ui/ova_display");
    }
    return ovaDisplayShader != 0;
}

void CG_DrawPreparedHudGlyphRun(const ovaHudGlyphRun_t *run, const float *color) {
    if (!CG_HudDisplayAvailable())
        return;
    CG_SubmitHudGlyphRun(run, color);
    trap_R_SetColor(NULL);
}

static void CG_PrepareHudRoundScore(ovaHudGlyphRun_t *run, int value, float x, qboolean rightAligned) {
    char text[12];
    float left, right;
    Com_sprintf(text, sizeof(text), "%i", value);
    if (rightAligned) {
        CG_OVADisplayInkBounds(text, 11, &left, &right);
        x -= right;
    }
    CG_PrepareHudGlyphRun(run, text, x, 9, 11, qfalse);
}

void CG_DrawHudRoundScores(float redX, float blueX, int red, int blue,
                           const float *redColor, const float *blueColor) {
    static ovaHudGlyphRun_t runs[2];
    static int cachedRed, cachedBlue;
    static float cachedXScale, cachedYScale;
    qboolean rescale = cachedXScale != cgs.screenXScale || cachedYScale != cgs.screenYScale;

    if (!CG_HudDisplayAvailable())
        return;
    if (rescale || !runs[0].count || cachedRed != red) {
        cachedRed = red;
        CG_PrepareHudRoundScore(&runs[0], red, redX, qtrue);
    }
    if (rescale || !runs[1].count || cachedBlue != blue) {
        cachedBlue = blue;
        CG_PrepareHudRoundScore(&runs[1], blue, blueX, qfalse);
    }
    cachedXScale = cgs.screenXScale;
    cachedYScale = cgs.screenYScale;
    CG_SubmitHudGlyphRun(&runs[0], redColor);
    CG_SubmitHudGlyphRun(&runs[1], blueColor);
    trap_R_SetColor(NULL);
}

void CG_OVADisplayInkBounds(const char *text,float height,float *left,float *right) {
    float pen=0,scale=height/700.0f*CG_HeightToWidth(1.0f);int first=1;
    *left=*right=0;
    for(;*text;text++) {
        const ovaDisplayGlyph_t *g=OVA_FontGlyph((unsigned char)*text);
        if(g) {
            float l=pen+g->left*scale,r=l+g->w*(1000.0f/OVA_DISPLAY_RASTER_SIZE)*scale;
            if(first || l<*left)*left=l;
            if(first || r>*right)*right=r;
            first=0;pen+=g->advance*scale;
        } else pen+=300*scale;
    }
}
float CG_OVADisplayInkMid(int code,float height) {
    const ovaDisplayGlyph_t *g=OVA_FontGlyph(code);
    return g?height+(g->top+g->h*(500.0f/OVA_DISPLAY_RASTER_SIZE))*(height/700.0f):height*.5f;
}

#define FONTSHADOW_OFFSETFACTOR (1.0/28.0)

/*
==================
CG_DrawStringExtFloat

Draws a multi-colored string with a drop shadow, optionally forcing
to a fixed color.

Coordinates are at 640 by 480 virtual resolution
==================
*/
void CG_DrawStringExtFloat( float x, float y, const char *string, const float *setColor, 
		qboolean forceColor, qboolean shadow, float charWidth, float charHeight, int maxChars ) {
    CG_DrawUnicodeStringExtFloat(x,y,string,setColor,forceColor,shadow,charWidth,charHeight,maxChars);
}


/*
==================
CG_DrawStringExt

Draws a multi-colored string with a drop shadow, optionally forcing
to a fixed color.

Coordinates are at 640 by 480 virtual resolution
==================
*/
void CG_DrawStringExt( int x, int y, const char *string, const float *setColor, 
		qboolean forceColor, qboolean shadow, int charWidth, int charHeight, int maxChars ) {
    CG_DrawUnicodeStringExtFloat(x,y,string,setColor,forceColor,shadow,charWidth,charHeight,maxChars);
}

void CG_DrawScoreString( int x, int y, const char *s, float alpha, int maxchars ) {
	float   color[4];

	color[0] = color[1] = color[2] = 1.0;
	color[3] = alpha;
	CG_DrawStringExt( x, y, s, color, qfalse, qtrue, SCORECHAR_WIDTH, SCORECHAR_HEIGHT, maxchars );
}

void CG_DrawScoreStringColor( int x, int y, const char *s, vec4_t color ) {
	CG_DrawStringExt( x, y, s, color, qtrue, qtrue, SCORECHAR_WIDTH, SCORECHAR_HEIGHT, 0 );
}

void CG_DrawSmallScoreString( int x, int y, const char *s, float alpha ) {
	float   color[4];

	color[0] = color[1] = color[2] = 1.0;
	color[3] = alpha;
	CG_DrawStringExt( x, y, s, color, qfalse, qtrue, SCORESMALLCHAR_WIDTH, SCORESMALLCHAR_HEIGHT, 0 );
}

void CG_DrawSmallScoreStringColor( int x, int y, const char *s, vec4_t color ) {
	CG_DrawStringExt( x, y, s, color, qtrue, qtrue, SCORESMALLCHAR_WIDTH, SCORESMALLCHAR_HEIGHT, 0 );
}

void CG_DrawTinyScoreString( int x, int y, const char *s, float alpha ) {
	float   color[4];

	color[0] = color[1] = color[2] = 1.0;
	color[3] = alpha;
	CG_DrawStringExt( x, y, s, color, qfalse, qtrue, SCORETINYCHAR_WIDTH, SCORETINYCHAR_HEIGHT, 0 );
}

void CG_DrawTinyScoreStringColor( int x, int y, const char *s, vec4_t color ) {
	CG_DrawStringExt( x, y, s, color, qtrue, qtrue, SCORETINYCHAR_WIDTH, SCORETINYCHAR_HEIGHT, 0 );
}

void CG_DrawMediumString( int x, int y, const char *s, float alpha ) {
	float	color[4];

	color[0] = color[1] = color[2] = 1.0;
	color[3] = alpha;
	CG_DrawStringExt( x, y, s, color, qfalse, qtrue, MEDIUMCHAR_WIDTH, MEDIUMCHAR_HEIGHT, 0 );
}

void CG_DrawBigString( int x, int y, const char *s, float alpha ) {
	float	color[4];

	color[0] = color[1] = color[2] = 1.0;
	color[3] = alpha;
	CG_DrawStringExt( x, y, s, color, qfalse, qtrue, BIGCHAR_WIDTH, BIGCHAR_HEIGHT, 0 );
}

void CG_DrawBigStringAspect( int x, int y, const char *s, float alpha ) {
	float	color[4];

	color[0] = color[1] = color[2] = 1.0;
	color[3] = alpha;
	CG_DrawStringExt( x, y, s, color, qfalse, qtrue, CG_HeightToWidth(BIGCHAR_WIDTH), BIGCHAR_HEIGHT, 0 );
}

void CG_DrawBigStringColor( int x, int y, const char *s, vec4_t color ) {
	CG_DrawStringExt( x, y, s, color, qtrue, qtrue, BIGCHAR_WIDTH, BIGCHAR_HEIGHT, 0 );
}

void CG_DrawSmallString( int x, int y, const char *s, float alpha ) {
	float	color[4];

	color[0] = color[1] = color[2] = 1.0;
	color[3] = alpha;
	CG_DrawStringExt( x, y, s, color, qfalse, qfalse, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
}

void CG_DrawSmallStringColor( int x, int y, const char *s, vec4_t color ) {
	CG_DrawStringExt( x, y, s, color, qtrue, qfalse, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
}

void CG_DrawStringFloat( float x, float y, const char *string, float alpha, float charWidth, float charHeight) {
	float	color[4];

	color[0] = color[1] = color[2] = 1.0;
	color[3] = alpha;
	CG_DrawStringExt( x, y, string, color, qfalse, qfalse, charWidth, charHeight, 0 );
}

/*
=================
CG_DrawStrlen

Returns character count, skiping color escape codes
=================
*/
int CG_DrawStrlen(const char *str) { return CG_UnicodeStrlen(str); }
/*
=============
CG_TileClearBox

This repeats a 64*64 tile graphic to fill the screen around a sized down
refresh window.
=============
*/
static void CG_TileClearBox( int x, int y, int w, int h, qhandle_t hShader ) {
	float	s1, t1, s2, t2;

	s1 = x/64.0;
	t1 = y/64.0;
	s2 = (x+w)/64.0;
	t2 = (y+h)/64.0;
	trap_R_DrawStretchPic( x, y, w, h, s1, t1, s2, t2, hShader );
}



/*
==============
CG_TileClear

Clear around a sized down screen
==============
*/
void CG_TileClear( void ) {
	int		top, bottom, left, right;
	int		w, h;

	w = cgs.glconfig.vidWidth;
	h = cgs.glconfig.vidHeight;

	if ( cg.refdef.x == 0 && cg.refdef.y == 0 && 
		cg.refdef.width == w && cg.refdef.height == h ) {
		return;		// full screen rendering
	}

	top = cg.refdef.y;
	bottom = top + cg.refdef.height-1;
	left = cg.refdef.x;
	right = left + cg.refdef.width-1;

	// clear above view screen
	CG_TileClearBox( 0, 0, w, top, cgs.media.backTileShader );

	// clear below view screen
	CG_TileClearBox( 0, bottom, w, h - bottom, cgs.media.backTileShader );

	// clear left of view screen
	CG_TileClearBox( 0, top, left, bottom - top + 1, cgs.media.backTileShader );

	// clear right of view screen
	CG_TileClearBox( right, top, w - right, bottom - top + 1, cgs.media.backTileShader );
}



/*
================
CG_FadeColor
================
*/
float *CG_FadeColor( int startMsec, int totalMsec ) {
	static vec4_t		color;
	int			t;

	if ( startMsec == 0 ) {
		return NULL;
	}

	t = cg.time - startMsec;

	if ( t >= totalMsec ) {
		return NULL;
	}

	// fade out
	if ( totalMsec - t < FADE_TIME ) {
		color[3] = ( totalMsec - t ) * 1.0/FADE_TIME;
	} else {
		color[3] = 1.0;
	}
	color[0] = color[1] = color[2] = 1;

	return color;
}

/*
================
CG_FadeScale
================
*/
float CG_FadeScale( int startMsec, int totalMsec ) {
	int			t;

	if ( startMsec == 0 ) {
		return 0.0;
	}

	t = cg.time - startMsec;

	if ( t >= totalMsec ) {
		return 0.0;
	}

	// scale out
	if ( totalMsec - t < FADE_TIME ) {
		return ( totalMsec - t ) * 1.0/FADE_TIME;
	} 
	return 1.0;
}



/*
================
CG_TeamColor
================
*/
float *CG_TeamColor( int team ) {
	static vec4_t	red = {1, 0.2f, 0.2f, 1};
	static vec4_t	blue = {0.2f, 0.2f, 1, 1};
	static vec4_t	other = {1, 1, 1, 1};
	static vec4_t	spectator = {0.7f, 0.7f, 0.7f, 1};

	switch ( team ) {
	case TEAM_RED:
		return red;
	case TEAM_BLUE:
		return blue;
	case TEAM_SPECTATOR:
		return spectator;
	default:
		return other;
	}
}



/*
=================
CG_GetColorForHealth
=================
*/
void CG_GetColorForHealth( int health, int armor, vec4_t hcolor ) {
	// calculate the total points of damage that can
	// be sustained at the current health / armor level
	if ( health <= 0 ) {
		VectorClear( hcolor );	// black
		hcolor[3] = 1;
		return;
	}

	health = CG_GetTotalHitPoints(health, armor);

	// set the color based on health
	hcolor[0] = 1.0;
	hcolor[3] = 1.0;
	if ( health >= 100 ) {
		hcolor[2] = 1.0;
	} else if ( health < 66 ) {
		hcolor[2] = 0;
	} else {
		hcolor[2] = ( health - 66 ) / 33.0;
	}

	if ( health > 60 ) {
		hcolor[1] = 1.0;
	} else if ( health < 30 ) {
		hcolor[1] = 0;
	} else {
		hcolor[1] = ( health - 30 ) / 30.0;
	}
}

/*
=================
CG_ColorForHealth
=================
*/
void CG_ColorForHealth( vec4_t hcolor ) {

	CG_GetColorForHealth( cg.snap->ps.stats[STAT_HEALTH], 
		cg.snap->ps.stats[STAT_ARMOR], hcolor );
}

/*
=================
CG_GetColorForHealth2
=================
*/
void CG_GetColorForHealth2( int health, int armor, vec4_t hcolor ) {
	// calculate the total points of damage that can
	// be sustained at the current health / armor level
	if ( health <= 0 ) {
		VectorClear( hcolor );	// black
		hcolor[3] = 1;
		return;
	}

	health = CG_GetTotalHitPoints(health, armor);

	// set the color based on health
	hcolor[0] = 1.0;
	hcolor[3] = 1.0;

	if (health > 100) {
		// direct rocket hit survivable = white
		hcolor[1] = hcolor[2] = 1.0;
	} else if (health > 80) {
		// rail hit survivable = yellow
		hcolor[1] = 1.0;
		hcolor[2] = 0.0;
	} else if (health > 50) {
		// rail deadly = orange;
		hcolor[1] = 0.4;
		hcolor[2] = 0.0;
	} else {
		// below 50 = red
		hcolor[1] = 0.0;
		hcolor[2] = 0.0;
	}
}

/*
=================
CG_ColorForHealth2
=================
*/
void CG_ColorForHealth2( vec4_t hcolor ) {

	CG_GetColorForHealth2( cg.snap->ps.stats[STAT_HEALTH], 
		cg.snap->ps.stats[STAT_ARMOR], hcolor );
}




// bk001205 - code below duplicated in q3_ui/ui-atoms.c
// bk001205 - FIXME: does this belong in ui_shared.c?
/*
=================
UI_DrawProportionalString2
=================
*/
/* Proportional advances come from the same OVA atlas as fixed text. */

/* Both proportional maps are paired in ova_beta090_font_metrics.h. */

#define PROPB_GAP_WIDTH		4
#define PROPB_SPACE_WIDTH	12
#define PROPB_HEIGHT		36

/*
=================
UI_DrawBannerString
=================
*/
static void UI_DrawBannerString2(int x,int y,const char *str,vec4_t color) {
    const unsigned char *s=(const unsigned char *)str;float ax=x*cgs.screenXScale+cgs.screenXBias,ay=y*cgs.screenYScale;int ch,w;
    trap_R_SetColor(color);
    while(*s){ch=*s++;w=ch==' '?PROPB_SPACE_WIDTH:OVA_FontAdvance(ch,PROPB_HEIGHT);
        OVA_DrawFontCell(ax,ay,w*cgs.screenXScale,PROPB_HEIGHT*cgs.screenYScale,ch,cgs.media.charsetShader);
        ax+=(w+PROPB_GAP_WIDTH)*cgs.screenXScale;}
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
			width += OVA_FontAdvance(ch,PROPB_HEIGHT) + PROPB_GAP_WIDTH;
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


int UI_ProportionalStringWidth( const char* str ) {
	const char *	s;
	int				ch;
	int				charWidth;
	int				width;

	s = str;
	width = 0;
	while ( *s ) {
		ch = *s & 127;
		charWidth = ch==32?PROP_SPACE_WIDTH:OVA_FontAdvance(ch,PROP_HEIGHT);
		if ( charWidth != -1 ) {
			width += charWidth;
			width += PROP_GAP_WIDTH;
		}
		s++;
	}

	width -= PROP_GAP_WIDTH;
	return width;
}

static void UI_DrawProportionalString2(int x,int y,const char *str,vec4_t color,float sizeScale,qhandle_t charset) {
    const unsigned char *s=(const unsigned char *)str;float ax=x*cgs.screenXScale+cgs.screenXBias,ay=y*cgs.screenYScale;int ch,w;
    vec4_t ink;
    trap_R_SetColor(color);
    while(*s){
        if(Q_IsColorString((const char *)s)){memcpy(ink,g_color_table[ColorIndex(s[1])],sizeof(ink));ink[3]=color[3];trap_R_SetColor(ink);s+=2;continue;}
        ch=*s++;w=ch==32?PROP_SPACE_WIDTH:OVA_FontAdvance(ch,PROP_HEIGHT);
        OVA_DrawFontCell(ax,ay,w*cgs.screenXScale*sizeScale,PROP_HEIGHT*cgs.screenYScale*sizeScale,ch,charset);
        ax+=(w+PROP_GAP_WIDTH)*cgs.screenXScale*sizeScale;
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
		return 0.5;
	}

	return 1.00;
}


/*
=================
UI_DrawProportionalString
=================
*/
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
		UI_DrawProportionalString2( x+1, y+1, str, drawcolor, sizeScale, cgs.media.charsetProp );
	}

	if ( style & UI_INVERSE ) {
		drawcolor[0] = color[0] * 0.8;
		drawcolor[1] = color[1] * 0.8;
		drawcolor[2] = color[2] * 0.8;
		drawcolor[3] = color[3];
		UI_DrawProportionalString2( x, y, str, drawcolor, sizeScale, cgs.media.charsetProp );
		return;
	}

	if ( style & UI_PULSE ) {
		drawcolor[0] = color[0] * 0.8;
		drawcolor[1] = color[1] * 0.8;
		drawcolor[2] = color[2] * 0.8;
		drawcolor[3] = color[3];
		UI_DrawProportionalString2( x, y, str, color, sizeScale, cgs.media.charsetProp );

		drawcolor[0] = color[0];
		drawcolor[1] = color[1];
		drawcolor[2] = color[2];
		drawcolor[3] = 0.5 + 0.5 * sin( cg.time / PULSE_DIVISOR );
		UI_DrawProportionalString2( x, y, str, drawcolor, sizeScale, cgs.media.charsetPropGlow );
		return;
	}

	UI_DrawProportionalString2( x, y, str, color, sizeScale, cgs.media.charsetProp );
}
