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
#ifndef __UI_LOCAL_H__
#define __UI_LOCAL_H__

/* Shared virtual640x480 menu grid; model/map content may span both columns. */
#define OVA_UI_LEFT 53
#define OVA_UI_RIGHT 587
#define OVA_UI_HEADER_Y 43
#define OVA_UI_HEADER_HEIGHT 36
#define OVA_UI_HEADER_TEXT_Y 55
#define OVA_UI_NAV_WIDTH 84
#define OVA_UI_NAV_STEP 90
#define OVA_UI_CONTENT_LEFT 53
#define OVA_UI_ROW_Y 128
#define OVA_UI_ROW_HEIGHT 22
#define OVA_MIN(a,b) ((a)<(b)?(a):(b))
#define OVA_MAX(a,b) ((a)>(b)?(a):(b))
#define OVA_DENSE_STEP 17
#define OVA_DENSE(item) ((item)->parent && (item)->parent->scrollStep == OVA_DENSE_STEP)
#define OVA_SPLIT(item) ((item)->parent && (item)->parent->scrollSplit)
#define OVA_RESET_X(item) (OVA_SPLIT(item) ? (item)->right-143 : 343)
#define OVA_RESET_W(item) (OVA_SPLIT(item) ? 27 : 51)
#define OVA_UI_ROW_STEP 26
#define OVA_UI_ARROW_LEFT 420
#define OVA_UI_ARROW_RIGHT 556
#define OVA_UI_VALUE_CENTER 492
#define OVA_UI_VALUE_CHARS 15
#define OVA_UI_ACTION_Y 428
#define OVA_UI_ACTION_HEIGHT 26
#define OVA_UI_ACTION_WIDTH 77
#define OVA_SETUP_ACTION_FONT 13
#define OVA_INGAME_PANEL_TOP 104
#define OVA_TITLE_FIRST_ROW_Y 233
#define OVA_UI_GAP 8
#define UI_OVA_FIXED_CELLS 0x40000000
float UI_OVATextWidth(const char *text,int style);
#define OVA_UI_PLAYER_STEP 182
#define OVA_UI_PLAYER_WIDTH 170
void UI_OVAActiveProvider(char *mode, int size);
#define OVA_UI_PLAYER_ROW_Y 254
#define OVA_UI_PLAYER_ROW_STEP 16
#define OVA_UI_PLAYER_ROW_HEIGHT 16


#define BASEOA

#include "../qcommon/q_shared.h"
#include "../qcommon/ova_name_style.h"
#include "../renderer/tr_types.h"
//NOTE: include the ui_public.h from the new UI
#include "../ui/ui_public.h" // bk001205 - yes, do have to use this
//redefine to old API version
#undef UI_API_VERSION
#define UI_API_VERSION	4
#include "../client/keycodes.h"
#include "../game/bg_public.h"
#include "../ui/ui_shared.h"

typedef void (*voidfunc_f)(void);








extern vmCvar_t	ui_elimination_capturelimit;
extern vmCvar_t	ui_elimination_timelimit;





extern vmCvar_t	ui_arenasFile;
extern vmCvar_t	ui_botsFile;


extern vmCvar_t	ui_browserMaster;
extern vmCvar_t	ui_browserGameType;
extern vmCvar_t	ui_browserSortKey;
extern vmCvar_t	ui_browserShowFull;
extern vmCvar_t	ui_browserShowEmpty;

extern vmCvar_t	ui_brassTime;
extern vmCvar_t	ui_drawCrosshair;
extern vmCvar_t	ui_drawCrosshairNames;
extern vmCvar_t	ui_marks;

extern vmCvar_t	ui_server1;
extern vmCvar_t	ui_server2;
extern vmCvar_t	ui_server3;
extern vmCvar_t	ui_server4;
extern vmCvar_t	ui_server5;
extern vmCvar_t	ui_server6;
extern vmCvar_t	ui_server7;
extern vmCvar_t	ui_server8;
extern vmCvar_t	ui_server9;
extern vmCvar_t	ui_server10;
extern vmCvar_t	ui_server11;
extern vmCvar_t	ui_server12;
extern vmCvar_t	ui_server13;
extern vmCvar_t	ui_server14;
extern vmCvar_t	ui_server15;
extern vmCvar_t	ui_server16;
extern vmCvar_t	ui_server17;
extern vmCvar_t	ui_server18;
extern vmCvar_t	ui_server19;
extern vmCvar_t	ui_server20;
extern vmCvar_t	ui_server21;
extern vmCvar_t	ui_server22;
extern vmCvar_t	ui_server23;
extern vmCvar_t	ui_server24;
extern vmCvar_t	ui_server25;
extern vmCvar_t	ui_server26;
extern vmCvar_t	ui_server27;
extern vmCvar_t	ui_server28;
extern vmCvar_t	ui_server29;
extern vmCvar_t	ui_server30;
extern vmCvar_t	ui_server31;
extern vmCvar_t	ui_server32;

extern vmCvar_t	ui_mapvote_filter;
extern vmCvar_t	ui_mapvote_sort;

extern vmCvar_t	ui_mappage_pagenum;
extern vmCvar_t ui_mappage_page0;
extern vmCvar_t ui_mappage_page1;
extern vmCvar_t ui_mappage_page2;
extern vmCvar_t ui_mappage_page3;
extern vmCvar_t ui_mappage_page4;
extern vmCvar_t ui_mappage_page5;
extern vmCvar_t ui_mappage_page6;
extern vmCvar_t ui_mappage_page7;
extern vmCvar_t ui_mappage_page8;

extern vmCvar_t	ui_nextmapvote_remaining;
extern vmCvar_t	ui_nextmapvote_maps;
extern vmCvar_t	ui_nextmapvote_votes;

//extern vmCvar_t	ui_cdkey;
//extern vmCvar_t	ui_cdkeychecked;
extern vmCvar_t ui_setupchecked;

//new in beta 23:
extern vmCvar_t ui_browserOnlyHumans;

//
// ui_qmenu.c
//

#define RCOLUMN_OFFSET			( BIGCHAR_WIDTH )
#define LCOLUMN_OFFSET			(-BIGCHAR_WIDTH )

#define SLIDER_RANGE			10
#define	MAX_EDIT_LINE			256

#define MAX_MENUDEPTH			8
#ifndef MAX_MENUITEMS
#define MAX_MENUITEMS			128
#endif

#define MTYPE_NULL				0
#define MTYPE_SLIDER			1	
#define MTYPE_ACTION			2
#define MTYPE_SPINCONTROL		3
#define MTYPE_FIELD				4
#define MTYPE_RADIOBUTTON		5
#define MTYPE_BITMAP			6	
#define MTYPE_TEXT				7
#define MTYPE_SCROLLLIST		8
#define MTYPE_PTEXT				9
#define MTYPE_BTEXT				10

#define QMF_BLINK				(unsigned int)0x00000001
#define QMF_SMALLFONT			(unsigned int)0x00000002
#define QMF_LEFT_JUSTIFY		(unsigned int)0x00000004
#define QMF_CENTER_JUSTIFY		(unsigned int)0x00000008
#define QMF_RIGHT_JUSTIFY		(unsigned int)0x00000010
#define QMF_NUMBERSONLY			(unsigned int)0x00000020	// edit field is only numbers
#define QMF_HIGHLIGHT			(unsigned int)0x00000040
#define QMF_HIGHLIGHT_IF_FOCUS	(unsigned int)0x00000080	// steady focus
#define QMF_PULSEIFFOCUS		(unsigned int)0x00000100	// pulse if focus
#define QMF_HASMOUSEFOCUS		(unsigned int)0x00000200
#define QMF_NOONOFFTEXT			(unsigned int)0x00000400
#define QMF_MOUSEONLY			(unsigned int)0x00000800	// only mouse input allowed
#define QMF_HIDDEN				(unsigned int)0x00001000	// skips drawing
#define QMF_GRAYED				(unsigned int)0x00002000	// grays and disables
#define QMF_INACTIVE			(unsigned int)0x00004000	// disables any input
#define QMF_NODEFAULTINIT		(unsigned int)0x00008000	// skip default initialization
#define QMF_OWNERDRAW			(unsigned int)0x00010000
#define QMF_PULSE				(unsigned int)0x00020000
#define QMF_LOWERCASE			(unsigned int)0x00040000	// edit field is all lower case
#define QMF_UPPERCASE			(unsigned int)0x00080000	// edit field is all upper case
#define QMF_SILENT				(unsigned int)0x00100000
#define QMF_OVA_PERCENT_BAR (unsigned int)0x00200000
#define QMF_OVA_CHOICE_BAR (unsigned int)0x00400000
#define QMF_OVA_FPS_BAR (unsigned int)0x00800000

#define OVA_FPS_SLIDER_MAX 1001 /* The final detent stores com_maxfps 0. */

// callback notifications
#define QM_GOTFOCUS				1
#define QM_LOSTFOCUS			2
#define QM_ACTIVATED			3

typedef struct _tag_menuframework
{
	int	cursor;
	int cursor_prev;

	int	nitems;
	void *items[MAX_MENUITEMS];

	void (*draw) (void);
	sfxHandle_t (*key) (int key);

	qboolean	wrapAround;
	qboolean	fullscreen;
	qboolean	showlogo;
    qboolean ovaDialog; /* Modal owns its panel, layout and cached text. */
    qboolean scrollEnabled,scrollDragging,scrollCapture;
    int settingsCategory,scrollSplit,scrollCount,scrollOffset,scrollTop,scrollBottom,scrollStep,scrollRight;
    int scrollDragOffset;
    float scrollDragY;
    void *scrollRows[MAX_MENUITEMS];
} menuframework_s;

typedef struct
{
	int type;
	const char *name;
	int	id;
	int x, y;
	int left;
	int	top;
	int	right;
	int	bottom;
	menuframework_s *parent;
	int menuPosition,scrollIndex;
	unsigned flags;

	void (*callback)( void *self, int event );
	void (*statusbar)( void *self );
	void (*ownerdraw)( void *self );
	float resetValue;
	qboolean resetKnown;
    const char *actionLabel;
} menucommon_s;

typedef struct {
	int		cursor;
	int		scroll;
	int		widthInChars;
	char	buffer[MAX_EDIT_LINE];
	int		maxchars;
} mfield_t;

typedef struct
{
	menucommon_s	generic;
	mfield_t		field;
} menufield_s;

typedef struct 
{
	menucommon_s generic;

	float minvalue;
	float maxvalue;
	float curvalue;

	float range;
} menuslider_s;

typedef struct
{
	menucommon_s generic;

	int	oldvalue;
	int curvalue;
	int	numitems;
	int	top;
		
	const char **itemnames;
	unsigned int disabledItems;

	int width;
	int height;
	int	columns;
	int	seperation;
} menulist_s;

typedef struct
{
	menucommon_s generic;
} menuaction_s;

typedef struct
{
	menucommon_s generic;
	int curvalue;
} menuradiobutton_s;

typedef struct
{
	menucommon_s	generic;
	char*			focuspic;	
	char*			errorpic;
	qhandle_t		shader;
	qhandle_t		focusshader;
	int				width;
	int				height;
	float*			focuscolor;
} menubitmap_s;

typedef struct
{
	menucommon_s	generic;
	char*			string;
	int				style;
	float*			color;
} menutext_s;

#define MAX_MAPNAME_LENGTH 32
//#define MAPPAGE_NUM 10
#define MAPPAGE_NUM 30

// XXX: must be the same as NMV_MAX_MAPSPERPAGE
#define NEXTMAPVOTE_MAP_NUM 6

typedef struct {
	int pagenumber;
	char mapname[MAPPAGE_NUM][MAX_MAPNAME_LENGTH];
} t_mappage;

extern t_mappage mappage;

extern void			Menu_Cache( void );
extern void			Menu_Focus( menucommon_s *m );
void UI_OVAScissor(qboolean enabled,float x,float y,float w,float h);
void UI_OVAScrollConfigure(menuframework_s *menu,menucommon_s **rows,int count,int top,int bottom,int step);
void UI_OVAScrollLayout(menuframework_s *menu);
void UI_OVAScrollEnsure(menuframework_s *menu);
void UI_OVAScrollDraw(menuframework_s *menu);
void UI_OVAScrollClip(menucommon_s *item);
qboolean UI_OVAScrollIsRow(menucommon_s *item);
qboolean UI_OVAScrollVisible(menucommon_s *item);
qboolean UI_OVAScrollHit(menucommon_s *item);
qboolean UI_OVAScrollMouse(menuframework_s *menu);
qboolean UI_OVAScrollKey(menuframework_s *menu,int key,qboolean down);
extern void			Menu_AddItem( menuframework_s *menu, void *item );
extern void			Menu_AdjustCursor( menuframework_s *menu, int dir );
extern void			Menu_Draw( menuframework_s *menu );
extern void			*Menu_ItemAtCursor( menuframework_s *m );
extern sfxHandle_t	Menu_ActivateItem( menuframework_s *s, menucommon_s* item );
extern void			Menu_SetCursor( menuframework_s *s, int cursor );
extern void			Menu_SetCursorToItem( menuframework_s *m, void* ptr );
extern sfxHandle_t	Menu_DefaultKey( menuframework_s *s, int key );
extern void			Bitmap_Init( menubitmap_s *b );
extern void			Bitmap_Draw( menubitmap_s *b );
extern void			ScrollList_Draw( menulist_s *l );
extern sfxHandle_t	ScrollList_Key( menulist_s *l, int key );
extern sfxHandle_t	menu_in_sound;
extern sfxHandle_t	menu_move_sound;
extern sfxHandle_t	menu_out_sound;
extern sfxHandle_t	menu_buzz_sound;
extern sfxHandle_t	menu_null_sound;
extern sfxHandle_t	weaponChangeSound;
extern sfxHandle_t	talkSound;
extern vec4_t		menu_text_color;
extern vec4_t		menu_grayed_color;
extern vec4_t		menu_dark_color;
extern vec4_t		menu_highlight_color;
extern vec4_t		menu_red_color;
extern vec4_t		menu_black_color;
extern vec4_t		menu_dim_color;
extern vec4_t		color_black;
extern vec4_t		color_white;
extern vec4_t		color_yellow;
extern vec4_t		color_blue;
extern vec4_t		color_orange;
extern vec4_t		color_red;
extern vec4_t		color_dim;
extern vec4_t		name_color;
extern vec4_t		list_color;
extern vec4_t		listbar_color;
extern vec4_t		text_color_disabled; 
extern vec4_t		text_color_normal;
extern vec4_t		text_color_highlight;

extern char	*ui_medalNames[];
extern char	*ui_medalPicNames[];
extern char	*ui_medalSounds[];

//
// ui_mfield.c
//
extern void			MField_Clear( mfield_t *edit );
extern void			MField_KeyDownEvent( mfield_t *edit, int key );
extern void			MField_CharEvent( mfield_t *edit, int ch );
extern void			MField_Draw( mfield_t *edit, int x, int y, int style, vec4_t color );
extern void			MenuField_Init( menufield_s* m );
extern void			MenuField_Draw( menufield_s *f );
extern sfxHandle_t	MenuField_Key( menufield_s* m, int* key );

//
// ui_menu.c
//
extern void MainMenu_Cache( void );
extern void UI_MainMenu(void);
void UI_OVAImportConfigMenu(void);
void UI_OVADrawStartupHeader(void);
void UI_OVADrawAssetHeader(void);
void UI_OVADrawSetupPanel(float x, float y, float w, float h);
void UI_OVADrawSetupPath(float x, float y, const char *path, float width, qboolean centered);
void UI_OVADrawSetupText(float x, float y, const char *text, float size, float width,
    qboolean centered, qboolean muted);
void UI_OVADrawTitleLogo(void);
int UI_OVATitleLogoHalfWidth(void);
qboolean UI_OVAIsPauseMenu(const menuframework_s *menu);
extern void UI_RegisterCvars( void );
extern void UI_UpdateCvars( void );
extern void UI_SetDefaultCvar(const char* cvar, const char* value);

//
// ui_credits.c
//

//
// ui_ingame.c
//
extern void UI_InGameMenu(void);
qboolean UI_OVAInGameRoot(void);
void UI_OVANameMenu(void);
qboolean UI_OVANameUnicode(int scalar);
qboolean UI_OVASansCell(float x,float y,float w,float h,int ch);
qhandle_t UI_OVANameFont(void);
void UI_OVADrawNameLine(qhandle_t atlas,const char *text,float x,float y,float width,float cw,float ch,qboolean center,qboolean animated);
void UI_OVACommunicationMenu(void);
/* No statistics menu API. */

//
// ui_trackconsent.c
//

//
// ui_confirm.c
//
extern void ConfirmMenu_Cache( void );
extern void UI_ConfirmMenu( const char *question, void (*draw)( void ), void (*action)( qboolean result ) );
extern void UI_ConfirmMenu_Style( const char *question, int style, void (*draw)( void ), void (*action)( qboolean result ) );
void UI_ConfirmMenu_Style2( const char *questionLine1, const char *questionLine2, qboolean bgshade,
	       	int style, void (*draw)( void ), void (*action)( qboolean result ) );
extern void UI_Message( const char **lines );

//
// ui_setup.c
//
extern void UI_SetupMenu_Cache( void );
extern void UI_SetupMenu(void);
void UI_WeaponAssetsMenu(void);

//
// ui_team.c
//
extern void UI_TeamMainMenu( void );
extern void TeamMain_Cache( void );

//
// ui_connect.c
//
extern void UI_DrawConnectScreen( qboolean overlay );

//
// ui_controls2.c
//
extern void UI_ControlsMenu( void );
void UI_WeaponConfigMenu(void);
extern void Controls_Cache( void );

//
// ui_demo2.c
//
extern void UI_DemosMenu( void );
extern void Demos_Cache( void );

//
// ui_challenges.c
//

//
// ui_cinematics.c
//

//
// ui_mods.c
//

//
// ui_cdkey.c
//

//
// ui_playermodel.c
//
extern void UI_PlayerModelMenu( void );
extern void PlayerModel_Cache( void );

//
// ui_playersettings.c
//
extern void UI_PlayerSettingsMenu( void );
void UI_OVAPublishOwnAppearance(void);
extern qboolean PlayerSettings_Cache( void );

//
// ui_preferences.c
//
extern void UI_PreferencesMenu( void );
extern void UI_OVAAssetSetupMenu( void );
extern void UI_DrawQLPreparation( const char *state );
void UI_OVADrawLoadBar(float x, float y, float w, float h, float progress, qhandle_t shader);
void UI_OVAPreferencesPage(int page);
void UI_OVAAssetUnavailable(void);
extern void Preferences_Cache( void );

//
// ui_specifyleague.c
//

//
// ui_specifyserver.c
//
extern void UI_SpecifyServerMenu( void );
extern void SpecifyServer_Cache( void );

//
// ui_servers2.c
//
#define MAX_FAVORITESERVERS 32

extern void UI_ArenaServersMenu( void );
void UI_ModeServersMenu(int mode);
extern void ArenaServers_Cache( void );

//
// ui_startserver.c
//
extern void UI_StartServerMenu( qboolean multiplayer );
extern void StartServer_Cache( void );
extern void ServerOptions_Cache( void );
extern void UI_BotSelectMenu( char *bot );
void UI_OVAListPicker(const char *title,const char **names,int count,void (*chosen)(int));
void UI_OVAFitLabel(char *out,int capacity,const char *name,float width);
qboolean UI_OVABotsAllowed(void);
void UI_OVABotPicker(void (*chosen)(int));
extern void UI_BotSelectMenu_Cache( void );

//
// ui_serverinfo.c
//
extern void UI_ServerInfoMenu( void );
extern void ServerInfo_Cache( void );

//
// ui_video.c
//
extern void UI_GraphicsOptionsMenu( void );
void UI_OVAGraphicsSection(int section);
extern void GraphicsOptions_Cache( void );
extern void DriverInfo_Cache( void );

//
// ui_votemenu.c
//
extern void UI_VoteMenuMenu( void );

//
// ui_votemenu_fraglimit.c
//
extern void UI_VoteFraglimitMenu( void );

//
// ui_votemenu_timelimit.c
//
extern void UI_VoteTimelimitMenu( void );

//
// ui_votemenu_gametype.c
//

//
// ui_votemenu_kick.c
//
extern void UI_VoteKickMenu( void );
void UI_VoteMovePlayerMenu(void);

//
// ui_votemenu_map.c
//
extern void UI_VoteMapMenu( void );
extern void UI_VoteMapMenuInternal( void );

//
// ui_votemenu_nextmap.c
//
extern void UI_VoteNextMapMenu( void );
extern void UI_VoteNextMapMenu_Close( void );

//
// ui_password.c
//
extern void SpecifyPassword_Cache( void );
extern void UI_SpecifyPasswordMenu( char* string, char *name );

//
// ui_firstconnect.c
//

//
// ui_votemenu_custom.c

extern void UI_VoteCustomMenu( void );

//
// ui_players.c
//

//FIXME ripped from cg_local.h
typedef struct {
	int			oldFrame;
	int			oldFrameTime;		// time when ->oldFrame was exactly on

	int			frame;
	int			frameAnimationNumber;	// owner of frame during animation transitions
	int			frameTime;			// time when ->frame will be exactly on

	float		backlerp;

	float		yawAngle;
	qboolean	yawing;
	float		pitchAngle;
	qboolean	pitching;

	int			animationNumber;	// may include ANIM_TOGGLEBIT
	animation_t	*animation;
	int			animationTime;		// time when the first frame of the animation will be exact
} lerpFrame_t;

typedef struct {
	// model info
	qhandle_t		legsModel;
	qhandle_t		legsSkin;
	lerpFrame_t		legs;

	qhandle_t		torsoModel;
	qhandle_t		torsoSkin;
	lerpFrame_t		torso;

	qhandle_t		headModel;
	qhandle_t		headSkin;

	animation_t		animations[MAX_TOTALANIMATIONS];
    qhandle_t ovaTauntTorsoModel, ovaTauntLowerModel;
    qboolean ovaIntegratedTauntModel;
    int ovaTauntGauntletOffset, ovaTauntAnim, ovaTauntStart;
    int ovaLowerTauntStart;
    qboolean ovaLowerTauntInterrupted;

	qhandle_t		weaponModel;
	qhandle_t		barrelModel;
	qhandle_t		flashModel;
	vec3_t			flashDlightColor;
	byte ovaPreviewRGBA[4];
    byte ovaPreviewWeaponRGBA[4];
    byte ovaPreviewPartRGBA[3][4];
    qhandle_t ovaPreviewMaterial;
    int ovaOutline[2][2]; /* body / weapon, width / outer edge */
    byte ovaOutlineRGB[2][3];
    int ovaPreviewStyle;
    vec3_t ovaPreviewMin,ovaPreviewMax;
    qboolean ovaPreviewFramed,ovaPreviewDragging,ovaPreviewMouseDown,ovaPreviewIdleOnly;
    float ovaPreviewYaw,ovaPreviewMouseX;
    char ovaPreviewFootstep[8];
	int				muzzleFlashTime;

	// currently in use drawing parms
	vec3_t			viewAngles;
	vec3_t			moveAngles;
	weapon_t		currentWeapon;
	int				legsAnim;
	int				torsoAnim;

	// animation vars
	weapon_t		weapon;
	weapon_t		lastWeapon;
	weapon_t		pendingWeapon;
	int				weaponTimer;
	int				pendingLegsAnim;
	int				torsoAnimationTimer;

	int				pendingTorsoAnim;
	int				legsAnimationTimer;

	qboolean		chat;
	qboolean		newModel;

	qboolean		barrelSpinning;
	float			barrelAngle;
	int				barrelTime;

	int				realWeapon;
} playerInfo_t;
void trap_OVA_PreviewLoop(int sound);
int trap_OVA_PlayerStat(int index);
qboolean trap_OVA_IntegratedTauntTag(orientation_t *,qhandle_t,int,int,float,unsigned,unsigned);
qboolean trap_OVA_AdminPasswordProof(const char *password, int length, const char *nonce, char *proof);
void UI_InitIntegratedTaunts(void);
qboolean UI_OVAMvpRecording(const playerInfo_t *pi);
qboolean UI_OVAMvpRecordPreview(const playerInfo_t *pi);
qboolean UI_OVAMvpRecordKey(int key,int down);
qboolean UI_OVAMvpRecordMouse(int dx,int dy);
float UI_OVACursorPixelX(void);
float UI_OVAMvpBarrelAngle(const playerInfo_t *pi);
void UI_OVAMvpEndPreview(void);
void UI_OVAMvpPrimeWeapons(void);
int UI_OVAMvpRecordToken(void);
void UI_OVAMvpFire(playerInfo_t *pi);
void UI_OVAMvpExactWeapon(playerInfo_t *pi,int weapon);
void UI_StartTauntPreview(playerInfo_t *pi, int choice);
int UI_TauntPreviewAnim(const playerInfo_t *pi);
void UI_ApplyTauntPreview(const playerInfo_t *pi, refEntity_t *torso, int anim, int elapsed, int weapon);
qboolean UI_OVAMvpPlayback(playerInfo_t *pi,refEntity_t *legs,refEntity_t *torso,refEntity_t *head,float *jump,qboolean *lowerAllowed,int *renderTaunt,int *tauntPhase);
void UI_OVAMvpCapture(const playerInfo_t *pi,int legs,int torso,vec3_t legsAxis[3],
                     vec3_t torsoAxis[3],vec3_t headAxis[3],float jump);

qboolean UI_OVAPreviewClick(float x,float y,float w,float h,int key);
void UI_PlayerInfo_FitIdlePreview(playerInfo_t *pi);
void UI_DrawPlayerArrows(float x,float y,float w,float h,const playerInfo_t *pi);
void UI_DrawIntroPlayer(playerInfo_t *pi,float offset,int ms);
void UI_DrawPlayer( float x, float y, float w, float h, playerInfo_t *pi, int time );
void UI_PlayerInfo_SetModel( playerInfo_t *pi, const char *model );
qboolean UI_ParseAnimationFile(const char *filename,animation_t *animations,char *footsteps,int footstepSize);
void UI_PlayerInfo_SetModelForStyle(playerInfo_t *pi,const char *model,int style,qboolean fitAllPoses);
void UI_PlayerInfo_SetInfo( playerInfo_t *pi, int legsAnim, int torsoAnim, vec3_t viewAngles, vec3_t moveAngles, weapon_t weaponNum, qboolean chat );
qboolean UI_RegisterClientModelname( playerInfo_t *pi, const char *modelSkinName );

//
// ui_atoms.c
//
typedef struct {
	int					frametime;
	int					realtime;
	int					cursorx;
	int					cursory;
	int					menusp;
	menuframework_s*	activemenu;
	menuframework_s*	stack[MAX_MENUDEPTH];
	glconfig_t			glconfig;
	qboolean			debug;
	qhandle_t			whiteShader;
	qhandle_t			menuBackShader;
	qhandle_t			menuBackNoLogoShader;
	qhandle_t			charset;
	qhandle_t			charsetProp;
	qhandle_t			charsetPropGlow;
	qhandle_t			charsetPropB;
	qhandle_t			cursor;
	qhandle_t			rb_on;
	qhandle_t			rb_off;
	float				xscale;
	float				yscale;
	float				bias;
	qboolean			demoversion;
	qboolean			firstdraw;
} uiStatic_t;

extern void			UI_Init( void );
extern void			UI_Shutdown( void );
extern void			UI_KeyEvent( int key, int down );
qboolean UI_OVASliderNumberKey(int key,qboolean down);
extern void			UI_MouseEvent( int dx, int dy );
extern void			UI_Refresh( int realtime );
extern qboolean		UI_ConsoleCommand( int realTime );
extern float		UI_ClampCvar( float min, float max, float value );
extern void			UI_DrawNamedPic( float x, float y, float width, float height, const char *picname );
#define OVA_MAP_ROWS 3
#define OVA_MAP_COLS 6
#define OVA_CARD_WIDTH 86
#define OVA_CARD_HEIGHT 78
#define OVA_CARD_X(i) (53+((i)%OVA_MAP_COLS)*89)
#define OVA_CARD_Y(i) (128+((i)/OVA_MAP_COLS)*81)
qboolean UI_MapGridCanPrefetch(void);
void UI_DrawMapGrid(menuframework_s *menu);
qhandle_t UI_MapPreview(const char *path);
qboolean UI_CanVoteRandomMap(int reason);
void UI_DrawMapCardState(float x, float y, float width, float height, const menucommon_s *item, qboolean selected);
void UI_DrawGeneratorCard(float x,float y,float width,float height,const char *label);
int UI_MapPreviewNeighbor(int top,int visible,int total,int *step);
extern void			UI_DrawHandlePic( float x, float y, float w, float h, qhandle_t hShader );
extern void			UI_FillRect( float x, float y, float width, float height, const float *color );
extern void			UI_DrawRect( float x, float y, float width, float height, const float *color );
extern void			UI_UpdateScreen( void );
extern void			UI_SetColor( const float *rgba );
extern void			UI_LerpColor(vec4_t a, vec4_t b, vec4_t c, float t);
extern void			UI_DrawBannerString( int x, int y, const char* str, int style, vec4_t color );
extern float		UI_ProportionalSizeScale( int style );
extern void			UI_DrawProportionalString( int x, int y, const char* str, int style, vec4_t color );
void UI_OVADrawMapLabel(int x,int y,const char *name,float width,vec4_t color);
void UI_OVADrawSizedLabel(int x,int y,const char *name,float width,float height,vec4_t color);
float UI_OVASizedLabelWidth(const char *text,float height);
extern void			UI_DrawProportionalString_AutoWrapped( int x, int ystart, int xmax, int ystep, const char* str, int style, vec4_t color );
extern int			UI_ProportionalStringWidth( const char* str );
extern void			UI_DrawString( int x, int y, const char* str, int style, vec4_t color );
extern void UI_DrawSmallText(int x,int y,const char *text,vec4_t color);
typedef struct {
	int id;
	const char *description, *cvar, *range;
} ovaSettingHelp_t;
void UI_OVARowDefault(menucommon_s *item,float value);
void UI_OVAReadDefaults(menuframework_s *menu,const ovaSettingHelp_t *help,int count,float sliderScale);
qboolean UI_OVAResetKey(menuframework_s *menu,int key);
void UI_OVADrawResets(menuframework_s *menu);
void UI_OVADrawSettingHelp(const menucommon_s *item,const char *description,const char *cvar,const char *range);
void UI_OVAMenuSettingHelp(menuframework_s *menu,const ovaSettingHelp_t *items,int count);
float UI_OVAOptionArrowX(menucommon_s *item,int direction);
void UI_OVASectionDraw(void *ptr);
void UI_OVASetAccept(menucommon_s *item,qboolean pending);
void UI_OVADrawRowPlate(menucommon_s *item);
void UI_ControlsSelectSection(int index);
void UI_OVAInitSectionTab(menutext_s *item,int index,int count,const char *label,void (*callback)(void*,int),int id);
qboolean UI_OVAAdjusterHit(float x,float y);
void UI_OVADrawAdjuster(float x,float y,int direction,qboolean enabled,float *color);
qboolean UI_OVADisplayString(float x,float y,const char *text,const float *color,float height,float maxWidth,int align);
extern void			UI_DrawChar( int x, int y, int ch, int style, vec4_t color );
extern qboolean 	UI_CursorInRect (int x, int y, int width, int height);
extern void			UI_AdjustFrom640( float *x, float *y, float *w, float *h );
extern void			UI_DrawTextBox (int x, int y, int width, int lines);
extern qboolean		UI_IsFullscreen( void );
extern void			UI_SetActiveMenu( uiMenuCommand_t menu );
extern void			UI_PushMenu ( menuframework_s *menu );
extern int 			UI_PushedMenus (void);
extern void			UI_PopMenu (void);
extern void			UI_ForceMenuOff (void);
extern char			*UI_Argv( int arg );
extern char			*UI_Cvar_VariableString( const char *var_name );
extern int 			UI_Cvar_VariableInteger( const char *var_name );
extern void 			UI_SendClientCommand( const char *command );
extern void			UI_Refresh( int time );
extern void			UI_StartDemoLoop( void );
extern qboolean		m_entersound;
extern uiStatic_t	uis;

//
// ui_spLevel.c
//

//
// ui_spArena.c
//

//
// ui_spPostgame.c
//

//
//

//
// ui_syscalls.c
//
void			trap_Print( const char *string );
void			trap_Error( const char *string )  __attribute__((noreturn));
int				trap_Milliseconds( void );
void			trap_Cvar_Register( vmCvar_t *vmCvar, const char *varName, const char *defaultValue, int flags );
void			trap_Cvar_Update( vmCvar_t *vmCvar );
void			trap_Cvar_Set( const char *var_name, const char *value );
float			trap_Cvar_VariableValue( const char *var_name );
void			trap_Cvar_VariableStringBuffer( const char *var_name, char *buffer, int bufsize );
void			trap_Cvar_SetValue( const char *var_name, float value );
void			trap_Cvar_Reset( const char *name );
void			trap_Cvar_Create( const char *var_name, const char *var_value, int flags );
void			trap_Cvar_InfoStringBuffer( int bit, char *buffer, int bufsize );
int				trap_Argc( void );
void			trap_Argv( int n, char *buffer, int bufferLength );
void			trap_Cmd_ExecuteText( int exec_when, const char *text );	// don't use EXEC_NOW!
int				trap_FS_FOpenFile( const char *qpath, fileHandle_t *f, fsMode_t mode );
void			trap_FS_Read( void *buffer, int len, fileHandle_t f );
void			trap_FS_Write( const void *buffer, int len, fileHandle_t f );
void			trap_FS_FCloseFile( fileHandle_t f );
int				trap_FS_GetFileList(  const char *path, const char *extension, char *listbuf, int bufsize );
int				trap_FS_Seek( fileHandle_t f, long offset, int origin ); // fsOrigin_t
qhandle_t		trap_R_RegisterModel( const char *name );
qhandle_t		trap_R_RegisterSkin( const char *name );
qhandle_t		trap_R_RegisterShaderNoMip( const char *name );
void			trap_R_ClearScene( void );
void			trap_R_AddRefEntityToScene( const refEntity_t *re );
void			trap_R_AddPolyToScene( qhandle_t hShader , int numVerts, const polyVert_t *verts );
void			trap_R_AddLightToScene( const vec3_t org, float intensity, float r, float g, float b );
void			trap_R_RenderScene( const refdef_t *fd );
void			trap_R_SetColor( const float *rgba );
void			trap_R_DrawStretchPic( float x, float y, float w, float h, float s1, float t1, float s2, float t2, qhandle_t hShader );
void			trap_UpdateScreen( void );
int				trap_CM_LerpTag( orientation_t *tag, clipHandle_t mod, int startFrame, int endFrame, float frac, const char *tagName );
void			trap_S_StartLocalSound( sfxHandle_t sfx, int channelNum );
/* Existing shared UI syscall -64; no ABI extension. */
void trap_S_StartBackgroundTrack( const char *intro, const char *loop );
sfxHandle_t	trap_S_RegisterSound( const char *sample, qboolean compressed );
void			trap_Key_KeynumToStringBuf( int keynum, char *buf, int buflen );
void			trap_Key_GetBindingBuf( int keynum, char *buf, int buflen );
void			trap_Key_SetBinding( int keynum, const char *binding );
qboolean		trap_Key_IsDown( int keynum );
qboolean		trap_Key_GetOverstrikeMode( void );
void			trap_Key_SetOverstrikeMode( qboolean state );
void			trap_Key_ClearStates( void );
int				trap_Key_GetCatcher( void );
void			trap_Key_SetCatcher( int catcher );
void			trap_GetClipboardData( char *buf, int bufsize );
void			trap_GetClientState( uiClientState_t *state );
void			trap_GetGlconfig( glconfig_t *glconfig );
int				trap_GetConfigString( int index, char* buff, int buffsize );
int				trap_LAN_GetServerCount( int source );
void			trap_LAN_GetServerAddressString( int source, int n, char *buf, int buflen );
void			trap_LAN_GetServerInfo( int source, int n, char *buf, int buflen );
int				trap_LAN_GetPingQueueCount( void );
int				trap_LAN_ServerStatus( const char *serverAddress, char *serverStatus, int maxLen );
void			trap_LAN_ClearPing( int n );
void			trap_LAN_GetPing( int n, char *buf, int buflen, int *pingtime );
void			trap_LAN_GetPingInfo( int n, char *buf, int buflen );
int				trap_MemoryRemaining( void );
void			trap_GetCDKey( char *buf, int buflen );
void			trap_SetCDKey( char *buf );

qboolean               trap_VerifyCDKey( const char *key, const char *chksum); // bk001208 - RC4

void			trap_SetPbClStatus( int status );

//
// ui_addbots.c
//
void UI_AddBots_Cache( void );
void UI_AddBotsMenu( void );
void UI_OpenAdminPanel(void);
void UI_AdminPanelAccess(void);
void UI_AdminPanelPassword(void);
void UI_AdminPanelSetting(void);
qboolean UI_AdminPanelActive(void);
qboolean UI_ReadMapPage(void);
qboolean UI_AdminMapPage(void);
void UI_AdminBanPage(void);
void UI_AdminPanelKey(int key, int down);
void UI_DrawAdminPanel(void);

//
// ui_removebots.c
//
void UI_RemoveBots_Cache( void );
void UI_RemoveBotsMenu( void );

//
// ui_teamorders.c
//
extern void UI_TeamOrdersMenu( void );
extern void UI_TeamOrdersMenu_f( void );
extern void UI_TeamOrdersMenu_Cache( void );

//
// ui_loadconfig.c
//

//
// ui_saveconfig.c
//

//
// ui_display.c
//
void UI_DisplayOptionsMenu_Cache( void );
void UI_DisplayOptionsMenu( void );

//
// ui_sound.c
//
void UI_SoundOptionsMenu_Cache( void );
void UI_SoundOptionsMenu( void );

//
// ui_network.c
//
void UI_NetworkOptionsMenu_Cache( void );
void UI_NetworkOptionsMenu( void );

//
// ui_gameinfo.c
//
typedef enum {
	AWARD_ACCURACY,
	AWARD_IMPRESSIVE,
	AWARD_EXCELLENT,
	AWARD_GAUNTLET,
	AWARD_FRAGS,
	AWARD_PERFECT
} awardType_t;

const char *UI_GetArenaInfoByNumber( int num );
const char *UI_GetArenaInfoByMap( const char *map );
int UI_GetNumArenas( void );

char *UI_GetBotInfoByNumber( int num );
char *UI_GetBotInfoByName( const char *name );
int UI_GetNumBots( void );



void UI_OVADisplayOptionsMenu(void);
void UI_OVAMenuLayout(menuframework_s *menu);
void UI_OVAConceptBackground(qboolean main);
void UI_OVAOverlayHeader(const char *title);
void UI_OVAHeaderTitle(const char *title);
qboolean UI_OVASettingsNavigate(menuframework_s *menu,int key);
void UI_OVAMenuPanel(menuframework_s *menu);
void UI_OVADrawMapGenerationStatus(int y);
qboolean UI_OVAMenuButton(menucommon_s *item);
void UI_OVADrawButtonPlate(float x, float y, float w, float h, const float *color);
void UI_MenuOptionText(const char *text,char *out,int size);
void UI_DrawOptionLabel(int x,int y,const char *text,int style,vec4_t color);
void UI_OVAFieldDraw(menufield_s *field,qboolean password);
void UI_OVAInGameMenuBackground(menuframework_s *menu);
qboolean trap_OVA_GetEngineValue(char *value, int size, const char *key);
int trap_OVA_RaceCacheKey(const char *,int *);
int trap_OVA_RaceCacheRead(const char *,void *,int);
int trap_OVA_RaceCacheWrite(const char *,const void *,int);
void UI_InitGameinfo( void );

#endif

/* Same screen-space scale for the actor, title and impact plate. */
#define OVA_INTRO_SCALE 1.085f
