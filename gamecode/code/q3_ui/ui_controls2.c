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
/*
=======================================================================

CONTROLS MENU

=======================================================================
*/


#include "ui_local.h"
#include "ova_beta091_weapon_config_ui.inc"

#define ART_BACK0			"menu/art_blueish/back_0"
#define ART_BACK1			"menu/art_blueish/back_1"
#define ART_FRAMEL			"menu/art_blueish/frame2_l"
#define ART_FRAMER			"menu/art_blueish/frame1_r"


typedef struct {
	char	*command;
	char	*label;
	int		id;
	int		anim;
	int		defaultbind1;
	int		defaultbind2;
	int		bind1;
	int		bind2;
} bind_t;

typedef struct
{
	char*	name;
	float	defaultvalue;
	float	value;	
} configcvar_t;

#define SAVE_NOOP		0
#define SAVE_YES		1
#define SAVE_NO			2
#define SAVE_CANCEL		3

// control sections
#define C_MOVEMENT		0
#define C_LOOKING		1
#define C_WEAPONS		2
#define C_MISC			3
#define C_MAX			4

#define ID_MOVEMENT		100
#define ID_LOOKING		101
#define ID_WEAPONS		102
#define ID_MISC			103
#define ID_DEFAULTS		104
#define ID_BACK			105
#define ID_SAVEANDEXIT	106
#define ID_EXIT			107
#define ID_KEYBOARD_LAYOUT 108

// bindable actions
#define ID_SHOWSCORES	0
#define ID_USEITEM		1	
#define ID_SPEED		2	
#define ID_FORWARD		3	
#define ID_BACKPEDAL	4
#define ID_MOVELEFT		5
#define ID_MOVERIGHT	6
#define ID_MOVEUP		7	
#define ID_MOVEDOWN		8
#define ID_LEFT			9	
#define ID_RIGHT		10	
#define ID_STRAFE		11	
#define ID_LOOKUP		12	
#define ID_LOOKDOWN		13
#define ID_MOUSELOOK	14
#define ID_CENTERVIEW	15
#define ID_ZOOMVIEW		16
#define ID_WEAPON1		17	
#define ID_WEAPON2		18	
#define ID_WEAPON3		19	
#define ID_WEAPON4		20	
#define ID_WEAPON5		21	
#define ID_WEAPON6		22	
#define ID_WEAPON7		23	
#define ID_WEAPON8		24	
#define ID_WEAPON9		25
#define ID_WEAPON10		26
#define ID_WEAPON11		27 //Nailgun
#define ID_WEAPON12		28 //ProxMines
#define ID_WEAPON13		29 //Chaingun
#define ID_ATTACK		30
#define ID_WEAPPREV		31
#define ID_WEAPNEXT		32
#define ID_GESTURE		33
#define ID_CHAT			34
#define ID_CHAT2		35
#define ID_CHAT3		36
#define ID_CHAT4		37
#define ID_VOIP_TALK		38
#define ID_PING 39
#define ID_PINGWARN 40
#define ID_READY 41
#define ID_DROP 42
#define ID_ADMINCONSOLE 43
#define ID_OFFENSIVE_TAUNT 44

// all others
#define ID_FREELOOK	80
#define ID_INVERTMOUSE	81
#define ID_ALWAYSRUN	82
#define ID_AUTOSWITCH	83
#define ID_AUTOEMPTY 190
#define ID_MOUSESPEED	84
#define ID_JOYENABLE	85
#define ID_JOYTHRESHOLD	86
#define ID_SMOOTHMOUSE	87
#define ID_VOIP_TEAMONLY 88
#define ID_ZOOMFOV 89
#define ID_ZOOMTOGGLE 90



#define ANIM_IDLE		0
#define ANIM_RUN		1
#define ANIM_WALK		2
#define ANIM_BACK		3
#define ANIM_JUMP		4
#define ANIM_CROUCH		5
#define ANIM_STEPLEFT	6
#define ANIM_STEPRIGHT	7
#define ANIM_TURNLEFT	8
#define ANIM_TURNRIGHT	9
#define ANIM_LOOKUP		10
#define ANIM_LOOKDOWN	11
#define ANIM_WEAPON1	12
#define ANIM_WEAPON2	13
#define ANIM_WEAPON3	14
#define ANIM_WEAPON4	15
#define ANIM_WEAPON5	16
#define ANIM_WEAPON6	17
#define ANIM_WEAPON7	18
#define ANIM_WEAPON8	19
#define ANIM_WEAPON9	20
#define ANIM_WEAPON10	21
#define ANIM_ATTACK		22
#define ANIM_GESTURE	23
#define ANIM_DIE		24
#define ANIM_CHAT		25

//New in Beta 23
#define ANIM_WEAPON11	26 //Nailgun
#define ANIM_WEAPON12	27 //ProxMines
#define ANIM_WEAPON13	28 //Chaingun

typedef struct
{
	menuframework_s		menu;

	menutext_s			banner;
	menubitmap_s		framel;
	menubitmap_s		framer;
	menubitmap_s		player;

	menutext_s			movement;
	menutext_s			looking;
	menutext_s			weapons;
	menutext_s			misc;

	menuaction_s		walkforward;
	menuaction_s		backpedal;
	menuaction_s		stepleft;
	menuaction_s		stepright;
	menuaction_s		moveup;
	menuaction_s		movedown;
	menuaction_s		turnleft;
	menuaction_s		turnright;
	menuaction_s		sidestep;
	menuaction_s		run;
	menuaction_s		machinegun;
	menuaction_s		chainsaw;
	menuaction_s		shotgun;
	menuaction_s		grenadelauncher;
	menuaction_s		rocketlauncher;
	menuaction_s		lightning;
	menuaction_s		railgun;
	menuaction_s		plasma;
	menuaction_s		bfg;
        menuaction_s		grapple;
        //New in Beta 23
        menuaction_s		nailgun;
        menuaction_s		proxmine;
        menuaction_s		chaingun;
        //New in 23 end
	menuaction_s		attack;
	menuaction_s		prevweapon;
	menuaction_s		nextweapon;
	menuaction_s		drop;
	menuaction_s		lookup;
	menuaction_s		lookdown;
	menuaction_s		mouselook;
	menuradiobutton_s	freelook;
	menuaction_s		centerview;
	menuaction_s		zoomview;
    menuslider_s zoomfov;
    menuradiobutton_s zoomtoggle;
	menuaction_s		gesture;
	menuaction_s		offensiveTaunt;
	menuradiobutton_s	invertmouse;
	menuslider_s		sensitivity;
	menuradiobutton_s	smoothmouse;
	menuradiobutton_s	alwaysrun;
	menuaction_s		showscores;
	menulist_s              autoswitch;
    menuradiobutton_s autoempty;
	menuaction_s		useitem;
	playerInfo_t		playerinfo;
	qboolean			changesmade;
	menuaction_s		chat;
	menuaction_s		chat2;
	menuaction_s		chat3;
	menuaction_s		chat4;
	menuaction_s		ping;
	menuaction_s		ping_warn;
        menuaction_s		voip_talk;
        menuradiobutton_s	voip_teamonly;
	menuaction_s		ready;
	menuaction_s		adminConsole;
	menuradiobutton_s	joyenable;
	menuslider_s		joythreshold;
	int					section;
	qboolean			waitingforkey;
	char				playerModel[64];
	vec3_t				playerViewangles;
	vec3_t				playerMoveangles;
	int					playerLegs;
	int					playerTorso;
	int					playerWeapon;
	qboolean			playerChat;
    menutext_s back,apply,weaponConfig;
	menutext_s			name;
} controls_t; 	

static controls_t s_controls;

/* RX_CONTROLS_MOUSE_BEGIN: staged values of the existing engine CVars. */
static menufield_s ovaControlsMouse[7];
static char ovaControlsMouseOriginal[7][MAX_CVAR_VALUE_STRING];
static float ovaControlsInitialSensitivity;
static menulist_s ovaControlsStyle;
static const char *ovaControlsStyles[]={"QL curve (0)","Legacy curve (1)",NULL};
static void OVA_ControlsStyleEvent(void *ptr,int event) {
    if(event!=QM_ACTIVATED)return;
    Com_sprintf(ovaControlsMouse[4].field.buffer,sizeof(ovaControlsMouse[4].field.buffer),"%d",ovaControlsStyle.curvalue);
    s_controls.changesmade=qtrue;
}
static void OVA_ControlsMouseDependencies(void) {
    int i;float accel=atof(ovaControlsMouse[0].field.buffer);
    if(s_controls.waitingforkey)return;
    for(i=1;i<4;i++) {
        ovaControlsMouse[i].generic.flags&=~QMF_GRAYED;
        if(accel==0 || (ovaControlsStyle.curvalue==1 && i!=2))ovaControlsMouse[i].generic.flags|=QMF_GRAYED;
    }
    ovaControlsStyle.generic.flags&=~QMF_GRAYED;
    if(accel==0)ovaControlsStyle.generic.flags|=QMF_GRAYED;
}
static const char *ovaControlsMouseNames[7]={"cl_mouseAccel","cl_mouseAccelPower","cl_mouseAccelOffset","cl_mouseSensCap","cl_mouseAccelStyle","cg_zoomSensitivity","m_cpi"};
static const char *ovaControlsMouseLabels[7]={"Acceleration","Accel Power","Accel Offset","Sensitivity Cap","Accel Style (0/1)","Zoom sensitivity scale","Mouse CPI (0 = off)"};
static qboolean OVA_ControlsMouseNumber(const char *s,int field) {
    int i=0,digits=0,exponent=0;float value;
    if(s[i]=='-' || s[i]=='+')i++;
    while(s[i]>='0' && s[i]<='9'){i++;digits++;}
    if(s[i]=='.'){i++;while(s[i]>='0' && s[i]<='9'){i++;digits++;}}
    if(!digits)return qfalse;
    if(s[i]=='e' || s[i]=='E') {
        i++;if(s[i]=='-' || s[i]=='+')i++;
        while(s[i]>='0' && s[i]<='9'){i++;exponent++;}
        if(!exponent)return qfalse;
    }
    if(s[i])return qfalse;value=atof(s);
    if(field==0)return value>=-1000 && value<=1000;
    if(field==6)return value>=0 && value<=100000;
    if(field==1)return value>=1 && value<=10;
    if(field==2)return value>=-50000 && value<=50000;
    if(field==4)return value==0 || value==1;
    if(field==5)return value>=0.001f && value<=100.0f;
    return value>=0 && value<=50000;
}
static qboolean OVA_ControlsMouseValid(void) {
    int i;static char error[96];static const char *lines[4];
    for(i=0;i<7;i++)if(strcmp(ovaControlsMouseOriginal[i],ovaControlsMouse[i].field.buffer) &&
        !OVA_ControlsMouseNumber(ovaControlsMouse[i].field.buffer,i)) {
        Com_sprintf(error,sizeof(error),"Check %s",ovaControlsMouseLabels[i]);
        lines[0]=error;lines[1]="Accel: +/-1000, cap: 0..50000, power: 1..10";
        lines[2]="Offset: -50000..50000, style: 0 or 1";lines[3]=NULL;
        UI_Message(lines);return qfalse;
    }
    return qtrue;
}
static void OVA_ControlsMouseApply(void) {
    int i;
    for(i=0;i<7;i++)if(strcmp(ovaControlsMouseOriginal[i],ovaControlsMouse[i].field.buffer)) {
        trap_Cvar_Set(ovaControlsMouseNames[i],ovaControlsMouse[i].field.buffer);
        Q_strncpyz(ovaControlsMouseOriginal[i],ovaControlsMouse[i].field.buffer,MAX_CVAR_VALUE_STRING);
    }
    /* Unrelated binding saves must retain the exact imported sensitivity string. */
    if(s_controls.sensitivity.curvalue!=ovaControlsInitialSensitivity) {
        trap_Cvar_SetValue("sensitivity",s_controls.sensitivity.curvalue);
        ovaControlsInitialSensitivity=s_controls.sensitivity.curvalue;
    }
}
static void OVA_ControlsMouseDraw(void *ptr) {
    menufield_s *f=ptr;int length=strlen(f->field.buffer),prestep=0,visible,style=UI_SMALLFONT;
    qboolean focus=Menu_ItemAtCursor(f->generic.parent)==f;
    float *color=(f->generic.flags&QMF_GRAYED)?text_color_disabled:color_white;
    vec4_t fill={.075f,.075f,.085f,1};
    if(focus){fill[0]=.20f;fill[1]=.07f;fill[2]=.09f;style|=UI_PULSE;}
    UI_OVADrawRowPlate(&f->generic);
    UI_DrawOptionLabel(OVA_UI_CONTENT_LEFT+10,f->generic.y,f->generic.name,UI_LEFT|UI_SMALLFONT,color);
    if(length+1>f->field.widthInChars) {
        if(f->field.scroll+f->field.widthInChars>length+1)f->field.scroll=length+1-f->field.widthInChars;
        prestep=f->field.scroll;
    }
    visible=length-prestep;if(visible>f->field.widthInChars)visible=f->field.widthInChars;
    MField_Draw(&f->field,OVA_UI_RIGHT-38-visible*SMALLCHAR_WIDTH,f->generic.y,style,color);
}
/* RX_CONTROLS_MOUSE_END */


static const char *autoswitch_items[] = {
	"NEVER",
	"ALWAYS",
	"NEW",
	"BETTER",
        "NEW&BETTER",
	NULL
};

// OLD
//static vec4_t controls_binding_color  = {1.00f, 0.43f, 0.00f, 1.00f}; // bk: Win32 C4305

// New!
static vec4_t controls_binding_color  = {0.58f, 0.70f, 0.81f, 1.00f};

static bind_t g_bindings[] = 
{
	{"+scores",		"show scores",		ID_SHOWSCORES,	ANIM_IDLE,		K_TAB,			-1,		-1, -1},
	{"+button2",		"use item",		ID_USEITEM,		ANIM_IDLE,		K_ENTER,		-1,		-1, -1},
	{"+speed", 		"run / walk",		ID_SPEED,		ANIM_RUN,		K_SHIFT,		-1,		-1,	-1},
	{"+forward", 		"walk forward",		ID_FORWARD,		ANIM_WALK,		K_UPARROW,		-1,		-1, -1},
	{"+back", 		"backpedal",		ID_BACKPEDAL,	ANIM_BACK,		K_DOWNARROW,	-1,		-1, -1},
	{"+moveleft", 		"step left",		ID_MOVELEFT,	ANIM_STEPLEFT,	',',			-1,		-1, -1},
	{"+moveright", 		"step right",		ID_MOVERIGHT,	ANIM_STEPRIGHT,	'.',			-1,		-1, -1},
	{"+moveup",		"up / jump",		ID_MOVEUP,		ANIM_JUMP,		K_SPACE,		-1,		-1, -1},
	{"+movedown",		"down / crouch",	ID_MOVEDOWN,	ANIM_CROUCH,	'c',			-1,		-1, -1},
	{"+left", 		"turn left",		ID_LEFT,		ANIM_TURNLEFT,	K_LEFTARROW,	-1,		-1, -1},
	{"+right", 		"turn right",		ID_RIGHT,		ANIM_TURNRIGHT,	K_RIGHTARROW,	-1,		-1, -1},
	{"+strafe", 		"sidestep / turn",	ID_STRAFE,		ANIM_IDLE,		K_ALT,			-1,		-1, -1},
	{"+lookup", 		"look up",		ID_LOOKUP,		ANIM_LOOKUP,	K_PGDN,			-1,		-1, -1},
	{"+lookdown", 		"look down",		ID_LOOKDOWN,	ANIM_LOOKDOWN,	K_DEL,			-1,		-1, -1},
	{"+mlook", 		"mouse look",		ID_MOUSELOOK,	ANIM_IDLE,		'/',			-1,		-1, -1},
	{"centerview", 		"center view",		ID_CENTERVIEW,	ANIM_IDLE,		K_END,			-1,		-1, -1},
	{"+zoom", 		"zoom view",		ID_ZOOMVIEW,	ANIM_IDLE,	-1,	-1,	-1, -1},
	{"weapon 1",		"gauntlet",		ID_WEAPON1,	ANIM_WEAPON1,	'1',	-1,	-1, -1},
	{"weapon 2",		"machinegun",		ID_WEAPON2,	ANIM_WEAPON2,	'2',	-1,	-1, -1},
	{"weapon 3",		"shotgun",		ID_WEAPON3,	ANIM_WEAPON3,	'3',	-1,	-1, -1},
	{"weapon 4",		"grenade launcher",	ID_WEAPON4,	ANIM_WEAPON4,	'4',	-1,	-1, -1},
	{"weapon 5",		"rocket launcher",	ID_WEAPON5,	ANIM_WEAPON5,	'5',	-1,	-1, -1},
	{"weapon 6",		"lightning",		ID_WEAPON6,	ANIM_WEAPON6,	'6',	-1,	-1, -1},
	{"weapon 7",		"railgun",		ID_WEAPON7,	ANIM_WEAPON7,	'7',	-1,	-1, -1},
	{"weapon 8",		"plasma gun",		ID_WEAPON8,	ANIM_WEAPON8,	'8',	-1,	-1, -1},
	{"weapon 9",		"BFG",			ID_WEAPON9,	ANIM_WEAPON9,	'9',	-1,	-1, -1},
        {"weapon 10",		"Grapple",		ID_WEAPON10,	ANIM_WEAPON10,	-1,	-1,	-1, -1},
        {"weapon 11",		"nailgun",		ID_WEAPON11,	ANIM_WEAPON11,	-1,	-1,	-1, -1},
        {"weapon 12",		"mine Launcher",	ID_WEAPON12,	ANIM_WEAPON12,	-1,	-1,	-1, -1},
        {"weapon 13",		"chaingun",		ID_WEAPON13,	ANIM_WEAPON13,	-1,	-1,	-1, -1},
	{"+attack", 		"attack",		ID_ATTACK,	ANIM_ATTACK,	K_CTRL,			-1,		-1, -1},
	{"weapprev",		"prev weapon",		ID_WEAPPREV,	ANIM_IDLE,		'[',			-1,		-1, -1},
	{"weapnext", 		"next weapon",		ID_WEAPNEXT,	ANIM_IDLE,		']',			-1,		-1, -1},
	{"+button3", 		"Taunt 1",			ID_GESTURE,		ANIM_GESTURE,	K_MOUSE3,		-1,		-1, -1},
	{"messagemode", 	"chat",				ID_CHAT,		ANIM_CHAT,		't',			-1,		-1, -1},
	{"messagemode2", 	"chat - team",		ID_CHAT2,		ANIM_CHAT,		-1,				-1,		-1, -1},
	{"messagemode3", 	"chat - target",	ID_CHAT3,		ANIM_CHAT,		-1,				-1,		-1, -1},
	{"messagemode4", 	"chat - attacker",	ID_CHAT4,		ANIM_CHAT,		-1,				-1,		-1, -1},
        {"+voiprecord", 	"voice chat",           ID_VOIP_TALK,		ANIM_CHAT,		'q',				-1,		-1, -1},
	{"+ping", 		"ping location",	ID_PING,		ANIM_CHAT,		'v',				-1,		-1, -1},
        {"+pingWarn", 		"warn about location",  ID_PINGWARN,		ANIM_CHAT,		'b',				-1,		-1, -1},
        {"ready", 		"ready",            	ID_READY,		ANIM_IDLE,		K_F3,				-1,		-1, -1},
	{"drop", 		"drop powerup/weapon",		ID_DROP,	ANIM_IDLE,		'n',			-1,		-1, -1},
    {"+adminconsole", "admin panel", ID_ADMINCONSOLE, ANIM_IDLE, 'm', -1, -1, -1},
    {"taunt2", "Taunt 2", ID_OFFENSIVE_TAUNT, ANIM_IDLE, -1, -1, -1, -1},
	{(char*)NULL,		(char*)NULL,		0,				0,				-1,				-1,		-1,	-1},
};

static configcvar_t g_configcvars[] =
{
	{"cl_run",			0,					0},
	{"m_pitch",			0,					0},
	{"cg_autoswitch",	0,					0},
    {"cg_autoSwitchEmpty",0,0},
	{"sensitivity",		0,					0},
    {"cg_zoomfov",0,0},{"cg_zoomToggle",0,0},{"cg_zoomSensitivity",0,0},
    {"m_cpi",0,0},{"cl_mouseAccel",0,0},{"cl_mouseAccelPower",0,0},{"cl_mouseAccelOffset",0,0},{"cl_mouseSensCap",0,0},{"cl_mouseAccelStyle",0,0},
	{"in_joystick",		0,					0},
	{"joy_threshold",	0,					0},
	{"m_filter",		0,					0},
	{"cl_freelook",		0,					0},
        {"cg_voipTeamOnly",	0,					0},
	{NULL,				0,					0}
};

static menulist_s keyboardLayout;
static const char *keyboardLayoutNames[] = {
#define OVA_KBD_LABEL(id, label) label,
    OVA_KEYBOARD_LAYOUTS(OVA_KBD_LABEL)
#undef OVA_KBD_LABEL
    NULL
};

static void Controls_KeyboardLayoutHelp(void *unused) {
    UI_OVADrawSettingHelp(unused,"Auto follows your system keyboard. Choose a layout to override it.","in_keyboardLayout","0 = Auto");
}

static menucommon_s *g_movement_controls[] =
{
    (menucommon_s *)&keyboardLayout,
	(menucommon_s *)&s_controls.alwaysrun,     
	(menucommon_s *)&s_controls.run,            
	(menucommon_s *)&s_controls.walkforward,
	(menucommon_s *)&s_controls.backpedal,
	(menucommon_s *)&s_controls.stepleft,      
	(menucommon_s *)&s_controls.stepright,     
	(menucommon_s *)&s_controls.moveup,        
	(menucommon_s *)&s_controls.movedown,      
	(menucommon_s *)&s_controls.turnleft,      
	(menucommon_s *)&s_controls.turnright,     
	(menucommon_s *)&s_controls.sidestep,
	NULL
};

static menucommon_s *g_weapons_controls[] = {
	(menucommon_s *)&s_controls.attack,           
	(menucommon_s *)&s_controls.nextweapon,
	(menucommon_s *)&s_controls.prevweapon,
	(menucommon_s *)&s_controls.drop,
	(menucommon_s *)&s_controls.autoswitch,
    (menucommon_s *)&s_controls.autoempty,
	(menucommon_s *)&s_controls.chainsaw,         
	(menucommon_s *)&s_controls.machinegun,
	(menucommon_s *)&s_controls.shotgun,          
	(menucommon_s *)&s_controls.grenadelauncher,
	(menucommon_s *)&s_controls.rocketlauncher,   
	(menucommon_s *)&s_controls.lightning,   
	(menucommon_s *)&s_controls.railgun,          
	(menucommon_s *)&s_controls.plasma,           
	NULL,
};

static menucommon_s *g_looking_controls[] = {
	(menucommon_s *)&s_controls.sensitivity,
    (menucommon_s *)&ovaControlsMouse[0],
    (menucommon_s *)&ovaControlsMouse[1],
    (menucommon_s *)&ovaControlsMouse[2],
    (menucommon_s *)&ovaControlsMouse[3],
    (menucommon_s *)&ovaControlsStyle,
    (menucommon_s *)&ovaControlsMouse[5],
    (menucommon_s *)&ovaControlsMouse[6],

	(menucommon_s *)&s_controls.smoothmouse,
	(menucommon_s *)&s_controls.invertmouse,
	(menucommon_s *)&s_controls.lookup,
	(menucommon_s *)&s_controls.lookdown,
	(menucommon_s *)&s_controls.mouselook,
	(menucommon_s *)&s_controls.centerview,
	(menucommon_s *)&s_controls.zoomview,
    (menucommon_s *)&s_controls.zoomtoggle,
    (menucommon_s *)&s_controls.zoomfov,
	NULL,
};

static menucommon_s *g_misc_controls[] = {
	(menucommon_s *)&s_controls.showscores, 
	(menucommon_s *)&s_controls.useitem,
	(menucommon_s *)&s_controls.gesture,
	(menucommon_s *)&s_controls.offensiveTaunt,
	(menucommon_s *)&s_controls.chat,
	(menucommon_s *)&s_controls.chat2,
	(menucommon_s *)&s_controls.chat3,
	(menucommon_s *)&s_controls.chat4,
        (menucommon_s *)&s_controls.voip_talk,
        (menucommon_s *)&s_controls.voip_teamonly,
	(menucommon_s *)&s_controls.ping,
	(menucommon_s *)&s_controls.ping_warn,
	(menucommon_s *)&s_controls.ready,
	(menucommon_s *)&s_controls.adminConsole,
	NULL,
};

static menucommon_s **g_controls[] = {
	g_movement_controls,
	g_looking_controls,
	g_weapons_controls,
	g_misc_controls,
};

/*
=================
Controls_InitCvars
=================
*/
static void Controls_InitCvars( void )
{
	int				i;
	configcvar_t*	cvarptr;
    char original[MAX_CVAR_VALUE_STRING];

	cvarptr = g_configcvars;
	for (i=0; ;i++,cvarptr++)
	{
		if (!cvarptr->name)
			break;

		// get current value
        trap_Cvar_VariableStringBuffer(cvarptr->name,original,sizeof(original));
		cvarptr->value = trap_Cvar_VariableValue( cvarptr->name );

		// get default value
		trap_Cvar_Reset( cvarptr->name );
		cvarptr->defaultvalue = trap_Cvar_VariableValue( cvarptr->name );

		// restore current value
        trap_Cvar_Set(cvarptr->name,original);
	}
}

/*
=================
Controls_GetCvarDefault
=================
*/
static float Controls_GetCvarDefault( char* name )
{
	configcvar_t*	cvarptr;
	int				i;

	cvarptr = g_configcvars;
	for (i=0; ;i++,cvarptr++)
	{
		if (!cvarptr->name)
			return (0);

		if (!strcmp(cvarptr->name,name))
			break;
	}

	return (cvarptr->defaultvalue);
}

/*
=================
Controls_GetCvarValue
=================
*/
static float Controls_GetCvarValue( char* name )
{
	configcvar_t*	cvarptr;
	int				i;

	cvarptr = g_configcvars;
	for (i=0; ;i++,cvarptr++)
	{
		if (!cvarptr->name)
			return (0);

		if (!strcmp(cvarptr->name,name))
			break;
	}

	return (cvarptr->value);
}


/*
=================
Controls_UpdateModel
=================
*/
static void Controls_UpdateModel( int anim ) {
	VectorClear( s_controls.playerViewangles );
	VectorClear( s_controls.playerMoveangles );
	s_controls.playerViewangles[YAW] = 180 - 30;
	s_controls.playerMoveangles[YAW] = s_controls.playerViewangles[YAW];
	s_controls.playerLegs		     = LEGS_IDLE;
	s_controls.playerTorso			 = TORSO_STAND;
	s_controls.playerWeapon			 = -1;
	s_controls.playerChat			 = qfalse;

	switch( anim ) {
	case ANIM_RUN:	
		s_controls.playerLegs = LEGS_RUN;
		break;

	case ANIM_WALK:	
		s_controls.playerLegs = LEGS_WALK;
		break;

	case ANIM_BACK:	
		s_controls.playerLegs = LEGS_BACK;
		break;

	case ANIM_JUMP:	
		s_controls.playerLegs = LEGS_JUMP;
		break;

	case ANIM_CROUCH:	
		s_controls.playerLegs = LEGS_IDLECR;
		break;

	case ANIM_TURNLEFT:
		s_controls.playerViewangles[YAW] += 90;
		break;

	case ANIM_TURNRIGHT:
		s_controls.playerViewangles[YAW] -= 90;
		break;

	case ANIM_STEPLEFT:
		s_controls.playerLegs = LEGS_WALK;
		s_controls.playerMoveangles[YAW] = s_controls.playerViewangles[YAW] + 90;
		break;

	case ANIM_STEPRIGHT:
		s_controls.playerLegs = LEGS_WALK;
		s_controls.playerMoveangles[YAW] = s_controls.playerViewangles[YAW] - 90;
		break;

	case ANIM_LOOKUP:
		s_controls.playerViewangles[PITCH] = -45;
		break;

	case ANIM_LOOKDOWN:
		s_controls.playerViewangles[PITCH] = 45;
		break;

	case ANIM_WEAPON1:
		s_controls.playerWeapon = WP_GAUNTLET;
		break;

	case ANIM_WEAPON2:
		s_controls.playerWeapon = WP_MACHINEGUN;
		break;

	case ANIM_WEAPON3:
		s_controls.playerWeapon = WP_SHOTGUN;
		break;

	case ANIM_WEAPON4:
		s_controls.playerWeapon = WP_GRENADE_LAUNCHER;
		break;

	case ANIM_WEAPON5:
		s_controls.playerWeapon = WP_ROCKET_LAUNCHER;
		break;

	case ANIM_WEAPON6:
		s_controls.playerWeapon = WP_LIGHTNING;
		break;

	case ANIM_WEAPON7:
		s_controls.playerWeapon = WP_RAILGUN;
		break;

	case ANIM_WEAPON8:
		s_controls.playerWeapon = WP_PLASMAGUN;
		break;

	case ANIM_WEAPON9:
		s_controls.playerWeapon = WP_BFG;
		break;

	case ANIM_WEAPON10:
		s_controls.playerWeapon = WP_GRAPPLING_HOOK;
		break;
                
        case ANIM_WEAPON11:
		s_controls.playerWeapon = WP_NAILGUN;
		break;
              
        case ANIM_WEAPON12:
		s_controls.playerWeapon = WP_PROX_LAUNCHER;
		break;
                
        case ANIM_WEAPON13:
		s_controls.playerWeapon = WP_CHAINGUN;
		break;

	case ANIM_ATTACK:
		s_controls.playerTorso = TORSO_ATTACK;
		break;

	case ANIM_GESTURE:
		s_controls.playerTorso = TORSO_GESTURE;
		break;

	case ANIM_DIE:
		s_controls.playerLegs = BOTH_DEATH1;
		s_controls.playerTorso = BOTH_DEATH1;
		s_controls.playerWeapon = WP_NONE;
		break;

	case ANIM_CHAT:
		s_controls.playerChat = qtrue;
		break;

	default:
		break;
	}

	UI_PlayerInfo_SetInfo( &s_controls.playerinfo, s_controls.playerLegs, s_controls.playerTorso, s_controls.playerViewangles, s_controls.playerMoveangles, s_controls.playerWeapon, s_controls.playerChat );
}


/*
=================
Controls_Update
=================
*/
static qboolean OVA095_ControlsDirty(void);
#include "ova_beta092_controls_layout.inc"
/* Compare staged controls with the last successful commit, including reverts. */
static float ova095ControlValues[11];
static int ova095ControlBindings[sizeof(g_bindings)/sizeof(g_bindings[0])][2];
static char ova095ControlFields[7][MAX_CVAR_VALUE_STRING];
static void OVA095_ControlsValues(float *v) {
    v[0]=s_controls.invertmouse.curvalue;v[1]=s_controls.smoothmouse.curvalue;
    v[2]=s_controls.alwaysrun.curvalue;v[3]=s_controls.autoswitch.curvalue;
    v[4]=s_controls.autoempty.curvalue;v[5]=s_controls.sensitivity.curvalue;
    v[6]=s_controls.zoomfov.curvalue;v[7]=s_controls.zoomtoggle.curvalue;
    v[8]=s_controls.voip_teamonly.curvalue;v[9]=ovaControlsStyle.curvalue;
    v[10]=keyboardLayout.curvalue;
}
static void OVA095_ControlsSnapshot(void) {
    int i;OVA095_ControlsValues(ova095ControlValues);
    for(i=0;g_bindings[i].label;i++) {
        ova095ControlBindings[i][0]=g_bindings[i].bind1;
        ova095ControlBindings[i][1]=g_bindings[i].bind2;
    }
    for(i=0;i<7;i++)Q_strncpyz(ova095ControlFields[i],ovaControlsMouse[i].field.buffer,MAX_CVAR_VALUE_STRING);
}
static qboolean OVA095_ControlsDirty(void) {
    float v[11];int i;OVA095_ControlsValues(v);
    for(i=0;i<sizeof(v)/sizeof(v[0]);i++)if(v[i]!=ova095ControlValues[i])return qtrue;
    for(i=0;g_bindings[i].label;i++)if(g_bindings[i].bind1!=ova095ControlBindings[i][0] || g_bindings[i].bind2!=ova095ControlBindings[i][1])return qtrue;
    for(i=0;i<7;i++)if(strcmp(ova095ControlFields[i],ovaControlsMouse[i].field.buffer))return qtrue;
    return qfalse;
}

static void Controls_Update( void ) {
	int		i;
	int		j;
	int		y;
	menucommon_s	**controls;
	menucommon_s	*control;
    int options=0,actions=0,optionStep=OVA_UI_ROW_STEP,actionStep=18;

	// disable all controls in all groups
	for( i = 0; i < C_MAX; i++ ) {
		controls = g_controls[i];
		// bk001204 - parentheses
		for( j = 0;  (control = controls[j]) ; j++ ) {
			control->flags |= (QMF_HIDDEN|QMF_INACTIVE);
		}
	}

	controls = g_controls[s_controls.section];

	// enable controls in active group (and count number of items for vertical centering)
	// bk001204 - parentheses
	for( j = 0;  (control = controls[j]) ; j++ ) {
		control->flags &= ~(QMF_GRAYED|QMF_HIDDEN|QMF_INACTIVE);
	}

    OVA_ControlsArrange(controls);
 
	if( s_controls.waitingforkey ) {
		// disable everybody
		for( i = 0; i < s_controls.menu.nitems; i++ ) {
			((menucommon_s*)(s_controls.menu.items[i]))->flags |= QMF_GRAYED;
		}

		// enable action item
		((menucommon_s*)(s_controls.menu.items[s_controls.menu.cursor]))->flags &= ~QMF_GRAYED;

		// don't gray out player's name
		s_controls.name.generic.flags &= ~QMF_GRAYED;

		return;
	}

	// enable everybody
	for( i = 0; i < s_controls.menu.nitems; i++ ) {
		((menucommon_s*)(s_controls.menu.items[i]))->flags &= ~QMF_GRAYED;
	}

    s_controls.changesmade=OVA095_ControlsDirty();
    s_controls.apply.string="ACCEPT";
    UI_OVASetAccept(&s_controls.apply.generic,s_controls.changesmade);
	// makes sure flags are right on the group selection controls
	s_controls.looking.generic.flags  &= ~(QMF_GRAYED|QMF_HIGHLIGHT|QMF_HIGHLIGHT_IF_FOCUS);
	s_controls.movement.generic.flags &= ~(QMF_GRAYED|QMF_HIGHLIGHT|QMF_HIGHLIGHT_IF_FOCUS);
	s_controls.weapons.generic.flags  &= ~(QMF_GRAYED|QMF_HIGHLIGHT|QMF_HIGHLIGHT_IF_FOCUS);
	s_controls.misc.generic.flags     &= ~(QMF_GRAYED|QMF_HIGHLIGHT|QMF_HIGHLIGHT_IF_FOCUS);

	s_controls.looking.generic.flags  |= QMF_PULSEIFFOCUS;
	s_controls.movement.generic.flags |= QMF_PULSEIFFOCUS;
	s_controls.weapons.generic.flags  |= QMF_PULSEIFFOCUS;
	s_controls.misc.generic.flags     |= QMF_PULSEIFFOCUS;

	// set buttons
	switch( s_controls.section ) {
	case C_MOVEMENT:
		s_controls.movement.generic.flags &= ~QMF_PULSEIFFOCUS;
		s_controls.movement.generic.flags |= (QMF_HIGHLIGHT|QMF_HIGHLIGHT_IF_FOCUS);
		break;
	
	case C_LOOKING:
		s_controls.looking.generic.flags &= ~QMF_PULSEIFFOCUS;
		s_controls.looking.generic.flags |= (QMF_HIGHLIGHT|QMF_HIGHLIGHT_IF_FOCUS);
		break;
	
	case C_WEAPONS:
		s_controls.weapons.generic.flags &= ~QMF_PULSEIFFOCUS;
		s_controls.weapons.generic.flags |= (QMF_HIGHLIGHT|QMF_HIGHLIGHT_IF_FOCUS);
		break;		

	case C_MISC:
		s_controls.misc.generic.flags &= ~QMF_PULSEIFFOCUS;
		s_controls.misc.generic.flags |= (QMF_HIGHLIGHT|QMF_HIGHLIGHT_IF_FOCUS);
		break;
	}
}


/*
=================
Controls_DrawKeyBinding
=================
*/
static void Controls_DrawKeyBinding( void *self ) {
    menuaction_s *a=self;
    char first[32],second[32];
    int y=a->generic.y,b1=g_bindings[a->generic.id].bind1,b2=g_bindings[a->generic.id].bind2;
    qboolean focus=Menu_ItemAtCursor(a->generic.parent)==a;
    float *color=(a->generic.flags&QMF_GRAYED)?text_color_disabled:focus?text_color_highlight:color_white;
    vec4_t fill={.078f,.078f,.086f,1},cell={.149f,.149f,.161f,1},active={.298f,.0275f,.0824f,1};
    Q_strncpyz(first,"-",sizeof(first));Q_strncpyz(second,"-",sizeof(second));
    if(b1>=0)trap_Key_KeynumToStringBuf(b1,first,sizeof(first));
    if(b2>=0)trap_Key_KeynumToStringBuf(b2,second,sizeof(second));
    Q_strupr(first);Q_strupr(second);
    UI_OVADrawRowPlate(&a->generic);
    UI_FillRect(321,y,128,16,focus?active:cell);
    UI_FillRect(455,y,126,16,focus?active:cell);
    UI_DrawOptionLabel(OVA_UI_CONTENT_LEFT+10,y,g_bindings[a->generic.id].label,UI_LEFT|UI_SMALLFONT,color);
    /* Full API key names fit independent160-unit columns using the original
     * proportional atlas. The existing draw path supplies its normal fallback. */
    if(!UI_OVADisplayString(385,y+.8f,first,color,12.8f,120,1))
        UI_DrawString(385,y,first,UI_CENTER|UI_SMALLFONT,color);
    if(!UI_OVADisplayString(518,y+.8f,second,color,12.8f,118,1))
        UI_DrawString(518,y,second,UI_CENTER|UI_SMALLFONT,color);
    if(focus && s_controls.waitingforkey)
        UI_DrawSmallText(OVA_UI_CONTENT_LEFT+10,154,"Press key; ESC to cancel",colorWhite);
}

/*
=================
Controls_StatusBar
=================
*/
static void Controls_StatusBar( void *self ) {
    menucommon_s *item=self;char first[32],second[32],text[80];int a,b;
    if(s_controls.waitingforkey)return;
    if(item && item->type==MTYPE_ACTION) {
        a=g_bindings[item->id].bind1;b=g_bindings[item->id].bind2;
        Q_strncpyz(first,"Unbound",sizeof(first));second[0]=0;
        if(a>=0)trap_Key_KeynumToStringBuf(a,first,sizeof(first));
        if(b>=0)trap_Key_KeynumToStringBuf(b,second,sizeof(second));
        Com_sprintf(text,sizeof(text),"Keys: %s%s%s",first,second[0]?" or ":"",second);
        UI_OVADrawSettingHelp(item,text,g_bindings[item->id].command,"key binding");
    }
}


/*
=================
Controls_DrawPlayer
=================
*/
static void Controls_DrawPlayer( void *self ) {
	menubitmap_s	*b;
	char			buf[MAX_QPATH];

	trap_Cvar_VariableStringBuffer( "model", buf, sizeof( buf ) );
	if ( strcmp( buf, s_controls.playerModel ) != 0 ) {
		UI_PlayerInfo_SetModel( &s_controls.playerinfo, buf );
		strcpy( s_controls.playerModel, buf );
		Controls_UpdateModel( ANIM_IDLE );
	}

	b = (menubitmap_s*) self;
	UI_DrawPlayerArrows( b->generic.x, b->generic.y, b->width, b->height, &s_controls.playerinfo );
	UI_DrawPlayer( b->generic.x, b->generic.y, b->width, b->height, &s_controls.playerinfo, uis.realtime/2 );
}


/*
=================
Controls_GetKeyAssignment
=================
*/
static void Controls_GetKeyAssignment (char *command, int *twokeys)
{
	int		count;
	int		j;
	char	b[256];

	twokeys[0] = twokeys[1] = -1;
	count = 0;

	for ( j = 0; j < 256; j++ )
	{
		trap_Key_GetBindingBuf( j, b, 256 );
		if ( *b == 0 ) {
			continue;
		}
		if ( !Q_stricmp( b, command ) ) {
			twokeys[count] = j;
			count++;
			if (count == 2)
				break;
		}
	}
}

/*
=================
Controls_GetConfig
=================
*/
static void Controls_GetConfig( void )
{
	int		i;
	int		twokeys[2];
	bind_t*	bindptr;

	// put the bindings into a local store
	bindptr = g_bindings;

	// iterate each command, get its numeric binding
	for (i=0; ;i++,bindptr++)
	{
		if (!bindptr->label)
			break;

		Controls_GetKeyAssignment(bindptr->command, twokeys);

		bindptr->bind1 = twokeys[0];
		bindptr->bind2 = twokeys[1];
	}

	s_controls.invertmouse.curvalue  = Controls_GetCvarValue( "m_pitch" ) < 0;
	s_controls.smoothmouse.curvalue  = UI_ClampCvar( 0, 1, Controls_GetCvarValue( "m_filter" ) );
	s_controls.alwaysrun.curvalue    = UI_ClampCvar( 0, 1, Controls_GetCvarValue( "cl_run" ) );
	s_controls.autoswitch.curvalue   = UI_ClampCvar( 0, 4, Controls_GetCvarValue( "cg_autoswitch" ) );
    s_controls.autoempty.curvalue=Controls_GetCvarValue("cg_autoSwitchEmpty")!=0;
	s_controls.sensitivity.curvalue  = Controls_GetCvarValue("sensitivity");
    ovaControlsInitialSensitivity=s_controls.sensitivity.curvalue;
    if(s_controls.sensitivity.curvalue>s_controls.sensitivity.maxvalue)s_controls.sensitivity.maxvalue=s_controls.sensitivity.curvalue;
    s_controls.zoomfov.curvalue=Controls_GetCvarValue("cg_zoomfov");
    s_controls.zoomtoggle.curvalue=Controls_GetCvarValue("cg_zoomToggle")!=0;
	s_controls.joyenable.curvalue    = UI_ClampCvar( 0, 1, Controls_GetCvarValue( "in_joystick" ) );
	s_controls.joythreshold.curvalue = UI_ClampCvar( 0.05f, 0.75f, Controls_GetCvarValue( "joy_threshold" ) );
	s_controls.freelook.curvalue     = UI_ClampCvar( 0, 1, Controls_GetCvarValue( "cl_freelook" ) );
        s_controls.voip_teamonly.curvalue= UI_ClampCvar( 0, 1, Controls_GetCvarValue( "cg_voipTeamOnly" ) );
}

/*
=================
Controls_SetConfig
=================
*/
static int ovaInitialBindings[sizeof(g_bindings)/sizeof(g_bindings[0])][2];
static void OVA_ControlsCaptureBindings(void) {
    int i;for(i=0;g_bindings[i].label;i++) {
        ovaInitialBindings[i][0]=g_bindings[i].bind1;
        ovaInitialBindings[i][1]=g_bindings[i].bind2;
    }
}
static void OVA_ControlsCommitBindings(void) {
    int i,j;char current[256];
    /* Clear removed keys first, so swapping keys between actions works.
     * Never erase an unrelated binding changed externally while this menu is open. */
    for(i=0;g_bindings[i].label;i++) {
        bind_t *b=&g_bindings[i];
        if(b->bind1==ovaInitialBindings[i][0] && b->bind2==ovaInitialBindings[i][1])continue;
        for(j=0;j<2;j++) {
            int key=ovaInitialBindings[i][j];
            if(key<0 || key==b->bind1 || key==b->bind2)continue;
            trap_Key_GetBindingBuf(key,current,sizeof(current));
            if(!Q_stricmp(current,b->command))trap_Key_SetBinding(key,"");
        }
    }
    for(i=0;g_bindings[i].label;i++) {
        bind_t *b=&g_bindings[i];
        if(b->bind1==ovaInitialBindings[i][0] && b->bind2==ovaInitialBindings[i][1])continue;
        if(b->bind1>=0)trap_Key_SetBinding(b->bind1,b->command);
        if(b->bind2>=0)trap_Key_SetBinding(b->bind2,b->command);
    }
    OVA_ControlsCaptureBindings();
}
static void Controls_SetConfig(void);
static void OVA_ControlsDiscard(qboolean keep) {
    if(keep){Controls_SetConfig();if(s_controls.changesmade)return;}
    UI_PopMenu();
}
static void OVA_ControlsBack(void) {
    if(s_controls.changesmade)UI_ConfirmMenu("Keep changes?",0,OVA_ControlsDiscard);
    else UI_PopMenu();
}

static void Controls_SetConfig( void )
{
    qboolean layoutChanged = keyboardLayout.curvalue != (int)trap_Cvar_VariableValue("in_keyboardLayout");
    if(!OVA_ControlsMouseValid())return;
    OVA_ControlsCommitBindings();
    OVA_ControlsMouseApply();
    if (layoutChanged)
        trap_Cvar_SetValue("in_keyboardLayout", keyboardLayout.curvalue);

	if ( s_controls.invertmouse.curvalue )
		trap_Cvar_SetValue( "m_pitch", -fabs( trap_Cvar_VariableValue( "m_pitch" ) ) );
	else
		trap_Cvar_SetValue( "m_pitch", fabs( trap_Cvar_VariableValue( "m_pitch" ) ) );

	trap_Cvar_SetValue( "m_filter", s_controls.smoothmouse.curvalue );
	trap_Cvar_SetValue( "cl_run", s_controls.alwaysrun.curvalue );
	trap_Cvar_SetValue( "cg_autoswitch", s_controls.autoswitch.curvalue );
    trap_Cvar_SetValue("cg_autoSwitchEmpty",s_controls.autoempty.curvalue);
    trap_Cvar_SetValue("cg_zoomfov",s_controls.zoomfov.curvalue);
    trap_Cvar_SetValue("cg_zoomToggle",s_controls.zoomtoggle.curvalue);
    /* Hidden joystick configuration remains untouched. */
        trap_Cvar_SetValue( "cg_voipTeamOnly", s_controls.voip_teamonly.curvalue);
    if (layoutChanged)
        trap_Cmd_ExecuteText(EXEC_APPEND, "writeconfig q3config.cfg\n");
    s_controls.changesmade=qfalse;
    /* All visible controls use live CVars; avoid an unnecessary input reset. */
}

/*
=================
Controls_SetDefaults
=================
*/
static void Controls_SetDefaults( void )
{
	int	i;
	bind_t*	bindptr;

	// set the bindings from the local store
	bindptr = g_bindings;

	// iterate each command, set its default binding
	for (i=0; ;i++,bindptr++)
	{
		if (!bindptr->label)
			break;

		bindptr->bind1 = bindptr->defaultbind1;
		bindptr->bind2 = bindptr->defaultbind2;
	}

	s_controls.invertmouse.curvalue  = Controls_GetCvarDefault( "m_pitch" ) < 0;
	s_controls.smoothmouse.curvalue  = Controls_GetCvarDefault( "m_filter" );
	s_controls.alwaysrun.curvalue    = Controls_GetCvarDefault( "cl_run" );
	s_controls.autoswitch.curvalue   = Controls_GetCvarDefault( "cg_autoswitch" );
    s_controls.autoempty.curvalue=Controls_GetCvarDefault("cg_autoSwitchEmpty")!=0;
	s_controls.sensitivity.curvalue  = Controls_GetCvarDefault( "sensitivity" );
    for(i=0;i<7;i++)Com_sprintf(ovaControlsMouse[i].field.buffer,sizeof(ovaControlsMouse[i].field.buffer),"%g",Controls_GetCvarDefault((char*)ovaControlsMouseNames[i]));
    ovaControlsStyle.curvalue=atoi(ovaControlsMouse[4].field.buffer)!=0;
    s_controls.zoomfov.curvalue=Controls_GetCvarDefault("cg_zoomfov");
    s_controls.zoomtoggle.curvalue=Controls_GetCvarDefault("cg_zoomToggle")!=0;
	s_controls.joyenable.curvalue    = Controls_GetCvarDefault( "in_joystick" );
	s_controls.joythreshold.curvalue = Controls_GetCvarDefault( "joy_threshold" );
	s_controls.freelook.curvalue     = Controls_GetCvarDefault( "cl_freelook" );
        s_controls.voip_teamonly.curvalue= Controls_GetCvarDefault( "cg_voipTeamOnly");
}

/*
=================
Controls_MenuKey
=================
*/
/* OVA_PHASEA_BIND_CONFLICT_BEGIN */
static sfxHandle_t Controls_MenuKey(int key);
static int ovaBindConflictKey,ovaBindConflictId,ovaBindConflictCursor,ovaBindConflictScroll;
static qboolean ovaBindConflictPending,ovaBindConflictApproved;
static char ovaBindConflictBackend[MAX_STRING_CHARS];
static void OVA_ControlsBindDecision(qboolean result) {
    char current[MAX_STRING_CHARS];menucommon_s *item;
    if(!ovaBindConflictPending)return;ovaBindConflictPending=qfalse;
    if(uis.activemenu!=&s_controls.menu)return;
    s_controls.waitingforkey=qfalse;
    if(!result){Controls_Update();return;}
    if(s_controls.menu.cursor!=ovaBindConflictCursor || s_controls.menu.cursor<0 ||
       s_controls.menu.cursor>=s_controls.menu.nitems){Controls_Update();return;}
    item=s_controls.menu.items[s_controls.menu.cursor];
    if(!item || item->id!=ovaBindConflictId){Controls_Update();return;}
    trap_Key_GetBindingBuf(ovaBindConflictKey,current,sizeof(current));
    if(strcmp(current,ovaBindConflictBackend)) {
        static const char *message[]={"The binding changed while this dialog was open.","Select the key again; no binding was changed.",NULL};
        Controls_Update();UI_Message(message);return;
    }
    ovaBindConflictApproved=qtrue;s_controls.waitingforkey=qtrue;
    Controls_MenuKey(ovaBindConflictKey);
    s_controls.menu.scrollOffset=ovaBindConflictScroll;
    UI_OVAScrollEnsure(&s_controls.menu);
}
static qboolean OVA_ControlsBindConflict(int key) {
    bind_t *target=NULL;const char *owner=NULL;int i,id,known=0;
    char keyName[64],backend[MAX_STRING_CHARS],detail[2*MAX_STRING_CHARS];
    if(ovaBindConflictApproved){ovaBindConflictApproved=qfalse;return qfalse;}
    if(key<0 || key>=MAX_KEYS)return qtrue;
    if(s_controls.menu.cursor<0 || s_controls.menu.cursor>=s_controls.menu.nitems ||
       !s_controls.menu.items[s_controls.menu.cursor])return qtrue;
    id=((menucommon_s*)s_controls.menu.items[s_controls.menu.cursor])->id;
    for(i=0;g_bindings[i].label;i++)if(g_bindings[i].id==id){target=&g_bindings[i];break;}
    if(!target)return qtrue;
    trap_Key_GetBindingBuf(key,backend,sizeof(backend));
    for(i=0;g_bindings[i].label;i++) {
        bind_t *binding=&g_bindings[i];
        if(!Q_stricmp(backend,binding->command))known=1;
        if(binding->id!=id && (binding->bind1==key || binding->bind2==key))owner=binding->label;
    }
    /* Known keys released in local staging are free even before Apply writes
     * the transaction. Unlisted custom commands remain protected as well. */
    if(!owner && backend[0] && !known)owner=backend;
    if(!owner)return qfalse;
    trap_Key_KeynumToStringBuf(key,keyName,sizeof(keyName));
    Com_sprintf(detail,sizeof(detail),"KEY: %s\nFROM: %s\nTO: %s",keyName,owner,target->label);
    ovaBindConflictKey=key;ovaBindConflictId=id;ovaBindConflictCursor=s_controls.menu.cursor;
    Q_strncpyz(ovaBindConflictBackend,backend,sizeof(ovaBindConflictBackend));ovaBindConflictPending=qtrue;
    ovaBindConflictScroll=s_controls.menu.scrollOffset;
    s_controls.waitingforkey=qfalse;
    UI_ConfirmMenu_Style2("REPLACE KEY BINDING?",detail,qtrue,UI_CENTER,s_controls.menu.draw,OVA_ControlsBindDecision);
    return qtrue;
}
/* OVA_PHASEA_BIND_CONFLICT_END */

static sfxHandle_t Controls_MenuKey( int key )
{
	int			id;
	int			i;
	qboolean	found;
	bind_t*		bindptr;
    found = qfalse;
    if(!s_controls.waitingforkey && UI_OVAResetKey(&s_controls.menu,key)) {
        s_controls.changesmade=qtrue;
        return menu_move_sound;
    }
    /* Text editing uses the existing menu field handler, never key binding capture. */
    if(!s_controls.waitingforkey && s_controls.menu.cursor>=0 && s_controls.menu.cursor<s_controls.menu.nitems &&
       key!=K_ESCAPE && key!=K_MOUSE4 && key!=K_PGUP && key!=K_PGDN) {
        menucommon_s *focus=s_controls.menu.items[s_controls.menu.cursor];
        if(focus && focus->type==MTYPE_FIELD) {
            char before[MAX_CVAR_VALUE_STRING];sfxHandle_t sound;
            Q_strncpyz(before,((menufield_s*)focus)->field.buffer,sizeof(before));
            sound=Menu_DefaultKey(&s_controls.menu,key);
            if(strcmp(before,((menufield_s*)focus)->field.buffer))s_controls.changesmade=qtrue;
            return sound;
        }
    }
    /* No preview hit region in Controls. */
    if(!s_controls.waitingforkey && OVA_ControlsPageKey(key))return menu_move_sound;
    /* Captured binding keys bypass navigation; arrows remain valid bindings. */
    if(!s_controls.waitingforkey && UI_OVASettingsNavigate(&s_controls.menu,key))return menu_move_sound;

    if (!s_controls.waitingforkey)
	{
		switch (key)
		{
			case K_BACKSPACE:
			case K_DEL:
			case K_KP_DEL:
				key = -1;
				break;
		
			case K_MOUSE4:
			case K_ESCAPE:
                OVA_ControlsBack();return menu_out_sound;

			default:
				goto ignorekey;
		}
	}
	else
	{
		if (key & K_CHAR_FLAG)
			goto ignorekey;

		switch (key)
		{
			case K_ESCAPE:
				s_controls.waitingforkey = qfalse;
				Controls_Update();
				return (menu_out_sound);
	
			case '`':
				goto ignorekey;
		}
	}

    if(s_controls.waitingforkey && key!=-1 && OVA_ControlsBindConflict(key))return menu_null_sound;
	s_controls.changesmade = qtrue;
	
	if (key != -1)
	{
		// remove from any other bind
		bindptr = g_bindings;
		for (i=0; ;i++,bindptr++)
		{
			if (!bindptr->label)	
				break;

			if (bindptr->bind2 == key)
				bindptr->bind2 = -1;

			if (bindptr->bind1 == key)
			{
				bindptr->bind1 = bindptr->bind2;	
				bindptr->bind2 = -1;
			}
		}
	}

	// assign key to local store
	id      = ((menucommon_s*)(s_controls.menu.items[s_controls.menu.cursor]))->id;
	bindptr = g_bindings;
	for (i=0; ;i++,bindptr++)
	{
		if (!bindptr->label)	
			break;
		
		if (bindptr->id == id)
		{
			found = qtrue;
			if (key == -1)
			{
				if( bindptr->bind1 != -1 ) {

					bindptr->bind1 = -1;
				}
				if( bindptr->bind2 != -1 ) {

					bindptr->bind2 = -1;
				}
			}
			else if (bindptr->bind1 == -1) {
				bindptr->bind1 = key;
			}
			else if (bindptr->bind1 != key && bindptr->bind2 == -1) {
				bindptr->bind2 = key;
			}
			else
			{


				bindptr->bind1 = key;
				bindptr->bind2 = -1;
			}						
			break;
		}
	}				
		
	s_controls.waitingforkey = qfalse;

	if (found)
	{	
		Controls_Update();
		return (menu_out_sound);
	}

ignorekey:
	return Menu_DefaultKey( &s_controls.menu, key );
}

/*
=================
Controls_ResetDefaults_Action
=================
*/
static void Controls_ResetDefaults_Action( qboolean result ) {
	if( !result ) {
		return;
	}

	s_controls.changesmade = qtrue;
	Controls_SetDefaults();
	Controls_Update();
}

/*
=================
Controls_ResetDefaults_Draw
=================
*/
static void Controls_ResetDefaults_Draw( void ) {
	UI_DrawString( 170, 242, "WARNING: This will reset all", UI_SMALLFONT, text_color_normal );
	UI_DrawString( 170, 258, "controls to their default values.", UI_SMALLFONT, text_color_normal );
}

/*
=================
Controls_MenuEvent
=================
*/
static void Controls_MenuEvent( void* ptr, int event )
{
	switch (((menucommon_s*)ptr)->id)
	{
		case ID_MOVEMENT:
			if (event == QM_ACTIVATED)
			{
				s_controls.section = C_MOVEMENT; 
				Controls_Update();
			}
			break;

		case ID_LOOKING:
			if (event == QM_ACTIVATED)
			{
				s_controls.section = C_LOOKING; 
				Controls_Update();
			}
			break;

		case ID_WEAPONS:
			if (event == QM_ACTIVATED)
			{
				s_controls.section = C_WEAPONS; 
				Controls_Update();
			}
			break;

		case ID_MISC:
			if (event == QM_ACTIVATED)
			{
				s_controls.section = C_MISC; 
				Controls_Update();
			}
			break;

		case ID_DEFAULTS:
			if (event == QM_ACTIVATED)
			{
				UI_ConfirmMenu( "SET TO DEFAULTS?", Controls_ResetDefaults_Draw, Controls_ResetDefaults_Action );
			}
			break;

		case ID_BACK:
			if (event == QM_ACTIVATED)
			{
                OVA_ControlsBack();
			}
			break;

		case ID_SAVEANDEXIT:
			if (event == QM_ACTIVATED)
			{
                if(OVA095_ControlsDirty() && OVA_ControlsMouseValid()){Controls_SetConfig();OVA095_ControlsSnapshot();Controls_Update();}
			}
			break;

		case ID_EXIT:
			if (event == QM_ACTIVATED)
			{
				UI_PopMenu();
			}
			break;

		case ID_FREELOOK:
		case ID_MOUSESPEED:
        case ID_KEYBOARD_LAYOUT:
        case ID_ZOOMFOV:
        case ID_ZOOMTOGGLE:
		case ID_INVERTMOUSE:
		case ID_SMOOTHMOUSE:
		case ID_ALWAYSRUN:
		case ID_AUTOSWITCH:
        case ID_AUTOEMPTY:
                case ID_VOIP_TEAMONLY:
		case ID_JOYENABLE:
		case ID_JOYTHRESHOLD:
			if (event == QM_ACTIVATED)
			{
				s_controls.changesmade = qtrue;
                Controls_Update();
			}
			break;		
	}
}

/*
=================
Controls_ActionEvent
=================
*/
static void Controls_ActionEvent( void* ptr, int event )
{
	if (event == QM_LOSTFOCUS)
	{
		Controls_UpdateModel( ANIM_IDLE );
	}
	else if (event == QM_GOTFOCUS)
	{
		Controls_UpdateModel( g_bindings[((menucommon_s*)ptr)->id].anim );
	}
	else if ((event == QM_ACTIVATED) && !s_controls.waitingforkey)
	{
		s_controls.waitingforkey = 1;
		Controls_Update();
	}
}

/*
=================
Controls_InitModel
=================
*/
static void Controls_InitModel( void )
{
	memset( &s_controls.playerinfo, 0, sizeof(playerInfo_t) );

	UI_PlayerInfo_SetModel( &s_controls.playerinfo, UI_Cvar_VariableString( "model" ) );

	Controls_UpdateModel( ANIM_IDLE );
}

/*
=================
Controls_InitWeapons
=================
*/
static void Controls_InitWeapons( void ) {
	gitem_t *	item;

	for ( item = bg_itemlist + 1 ; item->classname ; item++ ) {
		if ( item->giType != IT_WEAPON ) {
			continue;
		}
		trap_R_RegisterModel( item->world_model[0] );
	}
}

/*
=================
Controls_MenuInit
=================
*/
static void OVA_OpenWeaponConfigs(void *ptr,int event) {
    if(event==QM_ACTIVATED)UI_WeaponConfigMenu();
}

static void Controls_MenuInit( void )
{
	static char playername[OVA_NAME_PLAIN_CAPACITY];

	// zero set all our globals
	memset( &s_controls, 0 ,sizeof(controls_t) );

	Controls_Cache();

    /* Continuous group viewport starts with the zeroed menu state. */
    s_controls.menu.draw=OVA_ControlsDraw;
	s_controls.menu.key        = Controls_MenuKey;
	s_controls.menu.wrapAround = qtrue;
	s_controls.menu.fullscreen = qtrue;

	s_controls.banner.generic.type	= MTYPE_BTEXT;
	s_controls.banner.generic.flags	= QMF_CENTER_JUSTIFY;
	s_controls.banner.generic.x		= 320;
	s_controls.banner.generic.y		= 16;
	s_controls.banner.string		= "CONTROLS";
	s_controls.banner.color			= color_white;
	s_controls.banner.style			= UI_CENTER;

	s_controls.framel.generic.type  = MTYPE_BITMAP;
	s_controls.framel.generic.name  = ART_FRAMEL;
	s_controls.framel.generic.flags = QMF_LEFT_JUSTIFY|QMF_INACTIVE|QMF_HIDDEN;
	s_controls.framel.generic.x     = 0;
	s_controls.framel.generic.y     = 78;
	s_controls.framel.width  	    = 256;
	s_controls.framel.height  	    = 329;

	s_controls.framer.generic.type  = MTYPE_BITMAP;
	s_controls.framer.generic.name  = ART_FRAMER;
	s_controls.framer.generic.flags = QMF_LEFT_JUSTIFY|QMF_INACTIVE|QMF_HIDDEN;
	s_controls.framer.generic.x     = 376;
	s_controls.framer.generic.y     = 76;
	s_controls.framer.width  	    = 256;
	s_controls.framer.height  	    = 334;

	s_controls.looking.generic.type     = MTYPE_PTEXT;
	s_controls.looking.generic.flags    = QMF_RIGHT_JUSTIFY|QMF_PULSEIFFOCUS;
	s_controls.looking.generic.id	    = ID_LOOKING;
	s_controls.looking.generic.callback	= Controls_MenuEvent;
	s_controls.looking.generic.x=OVA_UI_CONTENT_LEFT+12;
    s_controls.looking.generic.y=100;
	s_controls.looking.string			= "LOOK";
	s_controls.looking.style=UI_LEFT;
	s_controls.looking.color			= color_red;

	s_controls.movement.generic.type     = MTYPE_PTEXT;
	s_controls.movement.generic.flags    = QMF_RIGHT_JUSTIFY|QMF_PULSEIFFOCUS;
	s_controls.movement.generic.id	     = ID_MOVEMENT;
	s_controls.movement.generic.callback = Controls_MenuEvent;
	s_controls.movement.generic.x=OVA_UI_CONTENT_LEFT+112;
    s_controls.movement.generic.y=100;
	s_controls.movement.string			= "MOVE";
	s_controls.movement.style=UI_LEFT;
	s_controls.movement.color			= color_red;

	s_controls.weapons.generic.type	    = MTYPE_PTEXT;
	s_controls.weapons.generic.flags    = QMF_RIGHT_JUSTIFY|QMF_PULSEIFFOCUS;
	s_controls.weapons.generic.id	    = ID_WEAPONS;
	s_controls.weapons.generic.callback	= Controls_MenuEvent;
	s_controls.weapons.generic.x=OVA_UI_CONTENT_LEFT+212;
    s_controls.weapons.generic.y=100;
	s_controls.weapons.string			= "SHOOT";
	s_controls.weapons.style=UI_LEFT;
	s_controls.weapons.color			= color_red;

	s_controls.misc.generic.type	 = MTYPE_PTEXT;
	s_controls.misc.generic.flags    = QMF_RIGHT_JUSTIFY|QMF_PULSEIFFOCUS;
	s_controls.misc.generic.id	     = ID_MISC;
	s_controls.misc.generic.callback = Controls_MenuEvent;
	s_controls.misc.generic.x=OVA_UI_CONTENT_LEFT+312;
    s_controls.misc.generic.y=100;
	s_controls.misc.string			= "MISC";
	s_controls.misc.style=UI_LEFT;
	s_controls.misc.color			= color_red;

    s_controls.back.generic.type=MTYPE_PTEXT;
    s_controls.back.generic.flags=QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
    s_controls.back.generic.id=ID_BACK;
    s_controls.back.generic.callback=Controls_MenuEvent;
    s_controls.back.generic.x=320;s_controls.back.generic.y=440;
    s_controls.back.string="BACK";s_controls.back.style=UI_CENTER;
    s_controls.back.color=color_white;
    s_controls.apply=s_controls.back;
    s_controls.apply.generic.id=ID_SAVEANDEXIT;
    s_controls.apply.generic.x=380;
    s_controls.apply.string="APPLY";

	s_controls.player.generic.type      = MTYPE_BITMAP;
	s_controls.player.generic.flags     = QMF_INACTIVE;
	s_controls.player.generic.ownerdraw = Controls_DrawPlayer;
	s_controls.player.generic.x=432;
    s_controls.player.generic.y=196;
    s_controls.player.width=176;
    s_controls.player.height=196;

	s_controls.walkforward.generic.type	     = MTYPE_ACTION;
	s_controls.walkforward.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.walkforward.generic.callback  = Controls_ActionEvent;
	s_controls.walkforward.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.walkforward.generic.id 	     = ID_FORWARD;

	s_controls.backpedal.generic.type	   = MTYPE_ACTION;
	s_controls.backpedal.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.backpedal.generic.callback  = Controls_ActionEvent;
	s_controls.backpedal.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.backpedal.generic.id 	   = ID_BACKPEDAL;

	s_controls.stepleft.generic.type	  = MTYPE_ACTION;
	s_controls.stepleft.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.stepleft.generic.callback  = Controls_ActionEvent;
	s_controls.stepleft.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.stepleft.generic.id 		  = ID_MOVELEFT;

	s_controls.stepright.generic.type	   = MTYPE_ACTION;
	s_controls.stepright.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.stepright.generic.callback  = Controls_ActionEvent;
	s_controls.stepright.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.stepright.generic.id        = ID_MOVERIGHT;

	s_controls.moveup.generic.type	    = MTYPE_ACTION;
	s_controls.moveup.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.moveup.generic.callback  = Controls_ActionEvent;
	s_controls.moveup.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.moveup.generic.id        = ID_MOVEUP;

	s_controls.movedown.generic.type	  = MTYPE_ACTION;
	s_controls.movedown.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.movedown.generic.callback  = Controls_ActionEvent;
	s_controls.movedown.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.movedown.generic.id        = ID_MOVEDOWN;

	s_controls.turnleft.generic.type	  = MTYPE_ACTION;
	s_controls.turnleft.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.turnleft.generic.callback  = Controls_ActionEvent;
	s_controls.turnleft.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.turnleft.generic.id        = ID_LEFT;

	s_controls.turnright.generic.type	   = MTYPE_ACTION;
	s_controls.turnright.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.turnright.generic.callback  = Controls_ActionEvent;
	s_controls.turnright.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.turnright.generic.id        = ID_RIGHT;

	s_controls.sidestep.generic.type	  = MTYPE_ACTION;
	s_controls.sidestep.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.sidestep.generic.callback  = Controls_ActionEvent;
	s_controls.sidestep.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.sidestep.generic.id        = ID_STRAFE;

	s_controls.run.generic.type	     = MTYPE_ACTION;
	s_controls.run.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.run.generic.callback  = Controls_ActionEvent;
	s_controls.run.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.run.generic.id        = ID_SPEED;

	s_controls.chainsaw.generic.type	  = MTYPE_ACTION;
	s_controls.chainsaw.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.chainsaw.generic.callback  = Controls_ActionEvent;
	s_controls.chainsaw.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.chainsaw.generic.id        = ID_WEAPON1;

	s_controls.machinegun.generic.type	    = MTYPE_ACTION;
	s_controls.machinegun.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.machinegun.generic.callback  = Controls_ActionEvent;
	s_controls.machinegun.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.machinegun.generic.id        = ID_WEAPON2;

	s_controls.shotgun.generic.type	     = MTYPE_ACTION;
	s_controls.shotgun.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.shotgun.generic.callback  = Controls_ActionEvent;
	s_controls.shotgun.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.shotgun.generic.id        = ID_WEAPON3;

	s_controls.grenadelauncher.generic.type	     = MTYPE_ACTION;
	s_controls.grenadelauncher.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.grenadelauncher.generic.callback  = Controls_ActionEvent;
	s_controls.grenadelauncher.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.grenadelauncher.generic.id        = ID_WEAPON4;

	s_controls.rocketlauncher.generic.type	    = MTYPE_ACTION;
	s_controls.rocketlauncher.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.rocketlauncher.generic.callback  = Controls_ActionEvent;
	s_controls.rocketlauncher.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.rocketlauncher.generic.id        = ID_WEAPON5;

	s_controls.lightning.generic.type	   = MTYPE_ACTION;
	s_controls.lightning.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.lightning.generic.callback  = Controls_ActionEvent;
	s_controls.lightning.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.lightning.generic.id        = ID_WEAPON6;

	s_controls.railgun.generic.type	     = MTYPE_ACTION;
	s_controls.railgun.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.railgun.generic.callback  = Controls_ActionEvent;
	s_controls.railgun.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.railgun.generic.id        = ID_WEAPON7;

	s_controls.plasma.generic.type	    = MTYPE_ACTION;
	s_controls.plasma.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.plasma.generic.callback  = Controls_ActionEvent;
	s_controls.plasma.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.plasma.generic.id        = ID_WEAPON8;

	s_controls.bfg.generic.type	     = MTYPE_ACTION;
	s_controls.bfg.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.bfg.generic.callback  = Controls_ActionEvent;
	s_controls.bfg.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.bfg.generic.id        = ID_WEAPON9;

        s_controls.grapple.generic.type	     = MTYPE_ACTION;
	s_controls.grapple.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.grapple.generic.callback  = Controls_ActionEvent;
	s_controls.grapple.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.grapple.generic.id        = ID_WEAPON10;
        
        s_controls.nailgun.generic.type	     = MTYPE_ACTION;
	s_controls.nailgun.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.nailgun.generic.callback  = Controls_ActionEvent;
	s_controls.nailgun.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.nailgun.generic.id        = ID_WEAPON11;
        
        s_controls.proxmine.generic.type	     = MTYPE_ACTION;
	s_controls.proxmine.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.proxmine.generic.callback  = Controls_ActionEvent;
	s_controls.proxmine.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.proxmine.generic.id        = ID_WEAPON12;
        
        s_controls.chaingun.generic.type	     = MTYPE_ACTION;
	s_controls.chaingun.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.chaingun.generic.callback  = Controls_ActionEvent;
	s_controls.chaingun.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.chaingun.generic.id        = ID_WEAPON13;

	s_controls.attack.generic.type	    = MTYPE_ACTION;
	s_controls.attack.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.attack.generic.callback  = Controls_ActionEvent;
	s_controls.attack.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.attack.generic.id        = ID_ATTACK;

	s_controls.prevweapon.generic.type	    = MTYPE_ACTION;
	s_controls.prevweapon.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.prevweapon.generic.callback  = Controls_ActionEvent;
	s_controls.prevweapon.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.prevweapon.generic.id        = ID_WEAPPREV;

	s_controls.nextweapon.generic.type	    = MTYPE_ACTION;
	s_controls.nextweapon.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.nextweapon.generic.callback  = Controls_ActionEvent;
	s_controls.nextweapon.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.nextweapon.generic.id        = ID_WEAPNEXT;

	s_controls.drop.generic.type	    = MTYPE_ACTION;
	s_controls.drop.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.drop.generic.callback  = Controls_ActionEvent;
	s_controls.drop.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.drop.generic.id        = ID_DROP;

	s_controls.lookup.generic.type	    = MTYPE_ACTION;
	s_controls.lookup.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.lookup.generic.callback  = Controls_ActionEvent;
	s_controls.lookup.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.lookup.generic.id        = ID_LOOKUP;

	s_controls.lookdown.generic.type	  = MTYPE_ACTION;
	s_controls.lookdown.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.lookdown.generic.callback  = Controls_ActionEvent;
	s_controls.lookdown.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.lookdown.generic.id        = ID_LOOKDOWN;

	s_controls.mouselook.generic.type	   = MTYPE_ACTION;
	s_controls.mouselook.generic.flags     = QMF_LEFT_JUSTIFY|QMF_HIGHLIGHT_IF_FOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.mouselook.generic.callback  = Controls_ActionEvent;
	s_controls.mouselook.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.mouselook.generic.id        = ID_MOUSELOOK;

	s_controls.freelook.generic.type		= MTYPE_RADIOBUTTON;
	s_controls.freelook.generic.flags		= QMF_SMALLFONT;
	s_controls.freelook.generic.x			= SCREEN_WIDTH/2;
	s_controls.freelook.generic.name		= "free look";
	s_controls.freelook.generic.id			= ID_FREELOOK;
	s_controls.freelook.generic.callback	= Controls_MenuEvent;
	s_controls.freelook.generic.statusbar	= Controls_StatusBar;

	s_controls.centerview.generic.type	    = MTYPE_ACTION;
	s_controls.centerview.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.centerview.generic.callback  = Controls_ActionEvent;
	s_controls.centerview.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.centerview.generic.id        = ID_CENTERVIEW;

	s_controls.zoomview.generic.type	  = MTYPE_ACTION;
	s_controls.zoomview.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.zoomview.generic.callback  = Controls_ActionEvent;
	s_controls.zoomview.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.zoomview.generic.id        = ID_ZOOMVIEW;

	s_controls.useitem.generic.type	     = MTYPE_ACTION;
	s_controls.useitem.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.useitem.generic.callback  = Controls_ActionEvent;
	s_controls.useitem.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.useitem.generic.id        = ID_USEITEM;

	s_controls.showscores.generic.type	    = MTYPE_ACTION;
	s_controls.showscores.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.showscores.generic.callback  = Controls_ActionEvent;
	s_controls.showscores.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.showscores.generic.id        = ID_SHOWSCORES;

	s_controls.invertmouse.generic.type      = MTYPE_RADIOBUTTON;
	s_controls.invertmouse.generic.flags	 = QMF_SMALLFONT;
	s_controls.invertmouse.generic.x	     = SCREEN_WIDTH/2;
	s_controls.invertmouse.generic.name	     = "invert mouse";
	s_controls.invertmouse.generic.id        = ID_INVERTMOUSE;
	s_controls.invertmouse.generic.callback  = Controls_MenuEvent;
	s_controls.invertmouse.generic.statusbar = Controls_StatusBar;

	s_controls.smoothmouse.generic.type      = MTYPE_RADIOBUTTON;
	s_controls.smoothmouse.generic.flags	 = QMF_SMALLFONT;
	s_controls.smoothmouse.generic.x	     = SCREEN_WIDTH/2;
	s_controls.smoothmouse.generic.name	     = "smooth mouse";
	s_controls.smoothmouse.generic.id        = ID_SMOOTHMOUSE;
	s_controls.smoothmouse.generic.callback  = Controls_MenuEvent;
	s_controls.smoothmouse.generic.statusbar = Controls_StatusBar;

	s_controls.alwaysrun.generic.type      = MTYPE_RADIOBUTTON;
	s_controls.alwaysrun.generic.flags	   = QMF_SMALLFONT;
	s_controls.alwaysrun.generic.x	       = SCREEN_WIDTH/2;
	s_controls.alwaysrun.generic.name	   = "always run";
	s_controls.alwaysrun.generic.id        = ID_ALWAYSRUN;
	s_controls.alwaysrun.generic.callback  = Controls_MenuEvent;
	s_controls.alwaysrun.generic.statusbar = Controls_StatusBar;

	s_controls.autoswitch.generic.type      = MTYPE_SPINCONTROL;
	s_controls.autoswitch.generic.flags	    = QMF_SMALLFONT;
	s_controls.autoswitch.generic.x	        = SCREEN_WIDTH/2;
	s_controls.autoswitch.generic.name	    = "autoswitch weapons";
	s_controls.autoswitch.generic.id        = ID_AUTOSWITCH;
	s_controls.autoswitch.generic.callback  = Controls_MenuEvent;
	s_controls.autoswitch.generic.statusbar = Controls_StatusBar;
        s_controls.autoswitch.itemnames = autoswitch_items;

	s_controls.sensitivity.generic.type	     = MTYPE_SLIDER;
	s_controls.sensitivity.generic.x		 = SCREEN_WIDTH/2;
	s_controls.sensitivity.generic.flags	 = QMF_SMALLFONT;
	s_controls.sensitivity.generic.name	     = "Mouse Sensitivity";
	s_controls.sensitivity.generic.id 	     = ID_MOUSESPEED;
	s_controls.sensitivity.generic.callback  = Controls_MenuEvent;
	s_controls.sensitivity.minvalue		     = 0.01f;
	s_controls.sensitivity.maxvalue		     = 30;
	s_controls.sensitivity.generic.statusbar = Controls_StatusBar;

	s_controls.gesture.generic.type	     = MTYPE_ACTION;
	s_controls.gesture.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.gesture.generic.callback  = Controls_ActionEvent;
	s_controls.gesture.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.gesture.generic.id        = ID_GESTURE;
    s_controls.offensiveTaunt = s_controls.gesture;
    s_controls.offensiveTaunt.generic.id = ID_OFFENSIVE_TAUNT;

	s_controls.chat.generic.type	  = MTYPE_ACTION;
	s_controls.chat.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.chat.generic.callback  = Controls_ActionEvent;
	s_controls.chat.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.chat.generic.id        = ID_CHAT;

	s_controls.chat2.generic.type	   = MTYPE_ACTION;
	s_controls.chat2.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.chat2.generic.callback  = Controls_ActionEvent;
	s_controls.chat2.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.chat2.generic.id        = ID_CHAT2;

	s_controls.chat3.generic.type	   = MTYPE_ACTION;
	s_controls.chat3.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.chat3.generic.callback  = Controls_ActionEvent;
	s_controls.chat3.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.chat3.generic.id        = ID_CHAT3;

	s_controls.chat4.generic.type	   = MTYPE_ACTION;
	s_controls.chat4.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.chat4.generic.callback  = Controls_ActionEvent;
	s_controls.chat4.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.chat4.generic.id        = ID_CHAT4;
        
        s_controls.voip_talk.generic.type	   = MTYPE_ACTION;
	s_controls.voip_talk.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.voip_talk.generic.callback  = Controls_ActionEvent;
	s_controls.voip_talk.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.voip_talk.generic.id        = ID_VOIP_TALK;

        s_controls.voip_teamonly.generic.type      = MTYPE_RADIOBUTTON;
	s_controls.voip_teamonly.generic.flags	    = QMF_SMALLFONT;
	s_controls.voip_teamonly.generic.x	        = SCREEN_WIDTH/2;
	s_controls.voip_teamonly.generic.name	    = "teamonly voicechat";
	s_controls.voip_teamonly.generic.id        = ID_VOIP_TEAMONLY;
	s_controls.voip_teamonly.generic.callback  = Controls_MenuEvent;
	s_controls.voip_teamonly.generic.statusbar = Controls_StatusBar;

	s_controls.ping.generic.type	   = MTYPE_ACTION;
	s_controls.ping.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.ping.generic.callback  = Controls_ActionEvent;
	s_controls.ping.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.ping.generic.id        = ID_PING;

	s_controls.ping_warn.generic.type	   = MTYPE_ACTION;
	s_controls.ping_warn.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.ping_warn.generic.callback  = Controls_ActionEvent;
	s_controls.ping_warn.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.ping_warn.generic.id        = ID_PINGWARN;

	s_controls.ready.generic.type	   = MTYPE_ACTION;
	s_controls.ready.generic.flags     = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS|QMF_GRAYED|QMF_HIDDEN;
	s_controls.ready.generic.callback  = Controls_ActionEvent;
	s_controls.ready.generic.ownerdraw = Controls_DrawKeyBinding;
	s_controls.ready.generic.id        = ID_READY;
    s_controls.adminConsole.generic.type = MTYPE_ACTION;
    s_controls.adminConsole.generic.flags = QMF_LEFT_JUSTIFY | QMF_PULSEIFFOCUS | QMF_GRAYED | QMF_HIDDEN;
    s_controls.adminConsole.generic.callback = Controls_ActionEvent;
    s_controls.adminConsole.generic.ownerdraw = Controls_DrawKeyBinding;
    s_controls.adminConsole.generic.id = ID_ADMINCONSOLE;

	s_controls.joyenable.generic.type      = MTYPE_RADIOBUTTON;
	s_controls.joyenable.generic.flags	   = QMF_SMALLFONT;
	s_controls.joyenable.generic.x	       = SCREEN_WIDTH/2;
	s_controls.joyenable.generic.name	   = "joystick";
	s_controls.joyenable.generic.id        = ID_JOYENABLE;
	s_controls.joyenable.generic.callback  = Controls_MenuEvent;
	s_controls.joyenable.generic.statusbar = Controls_StatusBar;

	s_controls.joythreshold.generic.type	  = MTYPE_SLIDER;
	s_controls.joythreshold.generic.x		  = SCREEN_WIDTH/2;
	s_controls.joythreshold.generic.flags	  = QMF_SMALLFONT;
	s_controls.joythreshold.generic.name	  = "joystick threshold";
	s_controls.joythreshold.generic.id 	      = ID_JOYTHRESHOLD;
	s_controls.joythreshold.generic.callback  = Controls_MenuEvent;
	s_controls.joythreshold.minvalue		  = 0.05f;
	s_controls.joythreshold.maxvalue		  = 0.75f;
	s_controls.joythreshold.generic.statusbar = Controls_StatusBar;

	s_controls.name.generic.type	= MTYPE_PTEXT;
	s_controls.name.generic.flags	= QMF_CENTER_JUSTIFY|QMF_INACTIVE;
	s_controls.name.generic.x		= 320;
	s_controls.name.generic.y		= 440;
	s_controls.name.string			= playername;
	s_controls.name.style			= UI_CENTER;
	s_controls.name.color			= text_color_normal;

	Menu_AddItem( &s_controls.menu, &s_controls.banner );
    /* Common panel replaces both frames; keep seven category slots in the existing64-item menu. */
    /* Controls has no player preview. */

    UI_OVAInitSectionTab(&s_controls.looking,0,5,"LOOK",Controls_MenuEvent,ID_LOOKING);
    UI_OVAInitSectionTab(&s_controls.movement,1,5,"MOVE",Controls_MenuEvent,ID_MOVEMENT);
    UI_OVAInitSectionTab(&s_controls.weapons,2,5,"SHOOT",Controls_MenuEvent,ID_WEAPONS);
    UI_OVAInitSectionTab(&s_controls.misc,3,5,"MISC",Controls_MenuEvent,ID_MISC);
	Menu_AddItem( &s_controls.menu, &s_controls.looking );
	Menu_AddItem( &s_controls.menu, &s_controls.movement );
	Menu_AddItem( &s_controls.menu, &s_controls.weapons );
	Menu_AddItem( &s_controls.menu, &s_controls.misc );
    UI_OVAInitSectionTab(&s_controls.weaponConfig,4,5,"WEAPON CFG",OVA_OpenWeaponConfigs,1191);
    Menu_AddItem(&s_controls.menu,&s_controls.weaponConfig);

	Menu_AddItem( &s_controls.menu, &s_controls.sensitivity );
	Menu_AddItem( &s_controls.menu, &s_controls.smoothmouse );
	Menu_AddItem( &s_controls.menu, &s_controls.invertmouse );
	Menu_AddItem( &s_controls.menu, &s_controls.lookup );
	Menu_AddItem( &s_controls.menu, &s_controls.lookdown );
	Menu_AddItem( &s_controls.menu, &s_controls.mouselook );
    {
        int mouseIndex;menufield_s *field;
        trap_Cvar_Register(NULL,"cg_zoomSensitivity","1",CVAR_ARCHIVE);
        for(mouseIndex=0;mouseIndex<7;mouseIndex++) {
            field=&ovaControlsMouse[mouseIndex];memset(field,0,sizeof(*field));
            field->generic.type=MTYPE_FIELD;field->generic.flags=QMF_SMALLFONT;
            field->generic.name=ovaControlsMouseLabels[mouseIndex];field->generic.x=OVA_UI_ARROW_LEFT;
            field->generic.ownerdraw=OVA_ControlsMouseDraw;
            field->field.widthInChars=12;field->field.maxchars=MAX_CVAR_VALUE_STRING-1;
            if(mouseIndex!=4)Menu_AddItem(&s_controls.menu,field);
            trap_Cvar_VariableStringBuffer(ovaControlsMouseNames[mouseIndex],field->field.buffer,sizeof(field->field.buffer));
            Q_strncpyz(ovaControlsMouseOriginal[mouseIndex],field->field.buffer,MAX_CVAR_VALUE_STRING);
        }
    }
    memset(&ovaControlsStyle,0,sizeof(ovaControlsStyle));
    ovaControlsStyle.generic.type=MTYPE_SPINCONTROL;ovaControlsStyle.generic.flags=QMF_SMALLFONT;
    ovaControlsStyle.generic.name="Accel Style:";ovaControlsStyle.generic.callback=OVA_ControlsStyleEvent;
    ovaControlsStyle.itemnames=ovaControlsStyles;
    ovaControlsStyle.curvalue=atoi(ovaControlsMouse[4].field.buffer)!=0;
    Menu_AddItem(&s_controls.menu,&ovaControlsStyle);
	Menu_AddItem( &s_controls.menu, &s_controls.centerview );
    s_controls.zoomfov.generic.type=MTYPE_SLIDER;s_controls.zoomfov.generic.id=ID_ZOOMFOV;
    s_controls.zoomfov.generic.name="Zoom FOV:";s_controls.zoomfov.generic.flags=QMF_SMALLFONT;
    s_controls.zoomfov.generic.x=SCREEN_WIDTH/2;s_controls.zoomfov.generic.callback=Controls_MenuEvent;
    s_controls.zoomfov.minvalue=1;s_controls.zoomfov.maxvalue=140;
    s_controls.zoomtoggle.generic.type=MTYPE_RADIOBUTTON;s_controls.zoomtoggle.generic.id=ID_ZOOMTOGGLE;
    s_controls.zoomtoggle.generic.name="Toggle Zoom:";s_controls.zoomtoggle.generic.flags=QMF_SMALLFONT;
    s_controls.zoomtoggle.generic.x=SCREEN_WIDTH/2;s_controls.zoomtoggle.generic.callback=Controls_MenuEvent;
	Menu_AddItem( &s_controls.menu, &s_controls.zoomview );
    Menu_AddItem(&s_controls.menu,&s_controls.zoomtoggle);Menu_AddItem(&s_controls.menu,&s_controls.zoomfov);

    memset(&keyboardLayout, 0, sizeof(keyboardLayout));
    keyboardLayout.generic.type = MTYPE_SPINCONTROL;
    keyboardLayout.generic.id = ID_KEYBOARD_LAYOUT;
    keyboardLayout.generic.name = "Keyboard Layout:";
    keyboardLayout.generic.flags = QMF_SMALLFONT;
    keyboardLayout.generic.x = OVA_UI_ARROW_LEFT;
    keyboardLayout.generic.callback = Controls_MenuEvent;
    keyboardLayout.generic.statusbar = Controls_KeyboardLayoutHelp;
    keyboardLayout.itemnames = keyboardLayoutNames;
    keyboardLayout.curvalue = (int)UI_ClampCvar(0, OVA_KBD_COUNT - 1, trap_Cvar_VariableValue("in_keyboardLayout"));
    Menu_AddItem(&s_controls.menu, &keyboardLayout);

	Menu_AddItem( &s_controls.menu, &s_controls.alwaysrun );
	Menu_AddItem( &s_controls.menu, &s_controls.run );
	Menu_AddItem( &s_controls.menu, &s_controls.walkforward );
	Menu_AddItem( &s_controls.menu, &s_controls.backpedal );
	Menu_AddItem( &s_controls.menu, &s_controls.stepleft );
	Menu_AddItem( &s_controls.menu, &s_controls.stepright );
	Menu_AddItem( &s_controls.menu, &s_controls.moveup );
	Menu_AddItem( &s_controls.menu, &s_controls.movedown );
	Menu_AddItem( &s_controls.menu, &s_controls.turnleft );
	Menu_AddItem( &s_controls.menu, &s_controls.turnright );
	Menu_AddItem( &s_controls.menu, &s_controls.sidestep );

	Menu_AddItem( &s_controls.menu, &s_controls.attack );
	Menu_AddItem( &s_controls.menu, &s_controls.nextweapon );
	Menu_AddItem( &s_controls.menu, &s_controls.prevweapon );
	Menu_AddItem( &s_controls.menu, &s_controls.drop );
	Menu_AddItem( &s_controls.menu, &s_controls.autoswitch );
    s_controls.autoempty.generic.type=MTYPE_RADIOBUTTON;
    s_controls.autoempty.generic.id=ID_AUTOEMPTY;s_controls.autoempty.generic.name="Switch on Empty:";
    s_controls.autoempty.generic.flags=QMF_SMALLFONT;s_controls.autoempty.generic.x=SCREEN_WIDTH/2;
    s_controls.autoempty.generic.callback=Controls_MenuEvent;
    Menu_AddItem(&s_controls.menu,&s_controls.autoempty);
	Menu_AddItem( &s_controls.menu, &s_controls.chainsaw );
	Menu_AddItem( &s_controls.menu, &s_controls.machinegun );
	Menu_AddItem( &s_controls.menu, &s_controls.shotgun );
	Menu_AddItem( &s_controls.menu, &s_controls.grenadelauncher );
	Menu_AddItem( &s_controls.menu, &s_controls.rocketlauncher );
	Menu_AddItem( &s_controls.menu, &s_controls.lightning );
	Menu_AddItem( &s_controls.menu, &s_controls.railgun );
	Menu_AddItem( &s_controls.menu, &s_controls.plasma );
	Menu_AddItem( &s_controls.menu, &s_controls.bfg );

	Menu_AddItem( &s_controls.menu, &s_controls.showscores );
	Menu_AddItem( &s_controls.menu, &s_controls.useitem );
    Menu_AddItem(&s_controls.menu, &s_controls.gesture);
    Menu_AddItem(&s_controls.menu, &s_controls.offensiveTaunt);
	Menu_AddItem( &s_controls.menu, &s_controls.chat );
	Menu_AddItem( &s_controls.menu, &s_controls.chat2 );
	Menu_AddItem( &s_controls.menu, &s_controls.chat3 );
	Menu_AddItem( &s_controls.menu, &s_controls.chat4 );
        Menu_AddItem( &s_controls.menu, &s_controls.voip_talk );
        Menu_AddItem( &s_controls.menu, &s_controls.voip_teamonly );
	Menu_AddItem( &s_controls.menu, &s_controls.ping );
	Menu_AddItem( &s_controls.menu, &s_controls.ping_warn );
	Menu_AddItem( &s_controls.menu, &s_controls.ready );
	Menu_AddItem( &s_controls.menu, &s_controls.adminConsole );

	Menu_AddItem( &s_controls.menu, &s_controls.back );
    Menu_AddItem(&s_controls.menu,&s_controls.apply);

	{char encoded[OVA_NAME_RAW_CAPACITY];
        trap_Cvar_VariableStringBuffer("name",encoded,sizeof(encoded));
        OVA_TextPlain(s_controls.name.string,OVA_NAME_PLAIN_CAPACITY,encoded);
    }

	// initialize the configurable cvars
	Controls_InitCvars();

	// initialize the current config
	Controls_GetConfig();
    UI_OVAReadDefaults(&s_controls.menu,inputHelp,sizeof(inputHelp)/sizeof(inputHelp[0]),1);
    OVA_ControlsCaptureBindings();
    OVA095_ControlsSnapshot();

	// intialize the model
    /* No model registration is needed for binding editing. */

	// intialize the weapons
	Controls_InitWeapons ();

	// initial default section
	s_controls.section = C_LOOKING;

	// update the ui
	Controls_Update();
}


/*
=================
Controls_Cache
=================
*/
void Controls_Cache( void ) {
	trap_R_RegisterShaderNoMip( ART_BACK0 );
	trap_R_RegisterShaderNoMip( ART_BACK1 );
	trap_R_RegisterShaderNoMip( ART_FRAMEL );
	trap_R_RegisterShaderNoMip( ART_FRAMER );
}


/*
=================
UI_ControlsMenu
=================
*/
void UI_ControlsMenu( void ) {
	Controls_MenuInit();
	UI_PushMenu( &s_controls.menu );
}

void UI_ControlsSelectSection(int index) {
    static const int sections[]={C_LOOKING,C_MOVEMENT,C_WEAPONS,C_MISC};
    menucommon_s *tabs[4];
    if(index<0 || index>3)return;
    if(uis.activemenu!=&s_controls.menu)UI_ControlsMenu();
    tabs[0]=&s_controls.looking.generic;tabs[1]=&s_controls.movement.generic;
    tabs[2]=&s_controls.weapons.generic;tabs[3]=&s_controls.misc.generic;
    s_controls.section=sections[index];Controls_Update();Menu_SetCursorToItem(&s_controls.menu,tabs[index]);
}
