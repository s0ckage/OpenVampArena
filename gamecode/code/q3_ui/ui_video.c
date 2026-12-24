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
#include "../../../code/qcommon/ova_low_latency.h"

void GraphicsOptions_MenuInit( void );

/*
=======================================================================

DRIVER INFORMATION MENU

=======================================================================
*/


#define DRIVERINFO_FRAMEL	"menu/art_blueish/frame2_l"
#define DRIVERINFO_FRAMER	"menu/art_blueish/frame1_r"
#define DRIVERINFO_BACK0	"menu/art_blueish/back_0"
#define DRIVERINFO_BACK1	"menu/art_blueish/back_1"

static char* driverinfo_artlist[] = 
{
	DRIVERINFO_FRAMEL,
	DRIVERINFO_FRAMER,
	DRIVERINFO_BACK0,
	DRIVERINFO_BACK1,
	NULL,
};

#define ID_DRIVERINFOBACK	100

/* Fixed-width rows cover every bounded glconfig field, including 8192-byte
 * extensions. Build once on entry; the existing list handles navigation. */
#define DRIVERINFO_COLUMNS 60
#define DRIVERINFO_MAXLINES 256
typedef struct
{
    menuframework_s menu;
    menutext_s banner,back;
    menubitmap_s framel,framer;
    menulist_s details;
    char lines[DRIVERINFO_MAXLINES][DRIVERINFO_COLUMNS+1];
    const char *strings[DRIVERINFO_MAXLINES];
    int numstrings;
} driverinfo_t;

static driverinfo_t	s_driverinfo;

/*
=================
DriverInfo_Event
=================
*/
static void DriverInfo_Event( void* ptr, int event )
{
	if (event != QM_ACTIVATED)
		return;

	switch (((menucommon_s*)ptr)->id)
	{
		case ID_DRIVERINFOBACK:
			UI_PopMenu();
			break;
	}
}

/*
=================
DriverInfo_MenuDraw
=================
*/
/* Do not strlen driver metadata: even a missing terminator must stay inside
 * its glconfig array. Hard wrapping retains every printable input byte. */
static void DriverInfo_AddText(const char *text,int capacity)
{
    int length;
    char *line;
    do {
        if(s_driverinfo.numstrings>=DRIVERINFO_MAXLINES)return;
        line=s_driverinfo.lines[s_driverinfo.numstrings];
        s_driverinfo.strings[s_driverinfo.numstrings++]=line;
        length=0;
        while(length<DRIVERINFO_COLUMNS && capacity>0 && *text) {
            unsigned char c=(unsigned char)*text++;
            line[length++]=(c<32 || c==127)?' ':(char)c;
            capacity--;
        }
        line[length]='\0';
    } while(capacity>0 && *text);
}

static void DriverInfo_MenuDraw(void)
{
    int end=s_driverinfo.details.top+s_driverinfo.details.height;
    if(end>s_driverinfo.numstrings)end=s_driverinfo.numstrings;
    Menu_Draw(&s_driverinfo.menu);
    UI_DrawString(320,392,va("%d-%d / %d",s_driverinfo.details.top+1,end,
        s_driverinfo.numstrings),UI_CENTER|UI_SMALLFONT,text_color_normal);
}

/*
=================
DriverInfo_Cache
=================
*/
void DriverInfo_Cache( void )
{
	int	i;

	// touch all our pics
	for (i=0; ;i++)
	{
		if (!driverinfo_artlist[i])
			break;
		trap_R_RegisterShaderNoMip(driverinfo_artlist[i]);
	}
}

/*
=================
UI_DriverInfo_Menu
=================
*/
static void UI_DriverInfo_Menu( void )
{
    char pixelFormat[96];

	// zero set all our globals
	memset( &s_driverinfo, 0 ,sizeof(driverinfo_t) );

	DriverInfo_Cache();

	s_driverinfo.menu.fullscreen = qtrue;
    s_driverinfo.menu.wrapAround = qtrue;
	s_driverinfo.menu.draw       = DriverInfo_MenuDraw;

	s_driverinfo.banner.generic.type  = MTYPE_BTEXT;
	s_driverinfo.banner.generic.x	  = 320;
	s_driverinfo.banner.generic.y	  = 16;
	s_driverinfo.banner.string		  = "DRIVER INFO";
	s_driverinfo.banner.color	      = color_white;
	s_driverinfo.banner.style	      = UI_CENTER;

	s_driverinfo.framel.generic.type  = MTYPE_BITMAP;
	s_driverinfo.framel.generic.name  = DRIVERINFO_FRAMEL;
	s_driverinfo.framel.generic.flags = QMF_INACTIVE;
	s_driverinfo.framel.generic.x	  = 0;
	s_driverinfo.framel.generic.y	  = 78;
	s_driverinfo.framel.width  	      = 256;
	s_driverinfo.framel.height  	  = 329;

	s_driverinfo.framer.generic.type  = MTYPE_BITMAP;
	s_driverinfo.framer.generic.name  = DRIVERINFO_FRAMER;
	s_driverinfo.framer.generic.flags = QMF_INACTIVE;
	s_driverinfo.framer.generic.x	  = 376;
	s_driverinfo.framer.generic.y	  = 76;
	s_driverinfo.framer.width  	      = 256;
	s_driverinfo.framer.height  	  = 334;

    s_driverinfo.back.generic.type=MTYPE_PTEXT;
    s_driverinfo.back.generic.flags=QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
    s_driverinfo.back.generic.callback=DriverInfo_Event;
    s_driverinfo.back.generic.id=ID_DRIVERINFOBACK;
    s_driverinfo.back.generic.x=320;s_driverinfo.back.generic.y=440;
    s_driverinfo.back.string="BACK";s_driverinfo.back.style=UI_CENTER;
    s_driverinfo.back.color=color_white;

    DriverInfo_AddText("VENDOR",sizeof("VENDOR"));
    DriverInfo_AddText(uis.glconfig.vendor_string,sizeof(uis.glconfig.vendor_string));
    DriverInfo_AddText("VERSION",sizeof("VERSION"));
    DriverInfo_AddText(uis.glconfig.version_string,sizeof(uis.glconfig.version_string));
    DriverInfo_AddText("RENDERER",sizeof("RENDERER"));
    DriverInfo_AddText(uis.glconfig.renderer_string,sizeof(uis.glconfig.renderer_string));
    DriverInfo_AddText("PIXEL FORMAT",sizeof("PIXEL FORMAT"));
    Com_sprintf(pixelFormat,sizeof(pixelFormat),"color(%d-bits) Z(%d-bits) stencil(%d-bits)",
        uis.glconfig.colorBits,uis.glconfig.depthBits,uis.glconfig.stencilBits);
    DriverInfo_AddText(pixelFormat,sizeof(pixelFormat));
    DriverInfo_AddText("EXTENSIONS",sizeof("EXTENSIONS"));
    DriverInfo_AddText(uis.glconfig.extensions_string,sizeof(uis.glconfig.extensions_string));

    s_driverinfo.details.generic.type=MTYPE_SCROLLLIST;
    s_driverinfo.details.generic.x=80;s_driverinfo.details.generic.y=80;
    s_driverinfo.details.width=DRIVERINFO_COLUMNS;
    s_driverinfo.details.height=18;
    s_driverinfo.details.itemnames=s_driverinfo.strings;
    s_driverinfo.details.numitems=s_driverinfo.numstrings;

	Menu_AddItem( &s_driverinfo.menu, &s_driverinfo.banner );
	Menu_AddItem( &s_driverinfo.menu, &s_driverinfo.framel );
	Menu_AddItem( &s_driverinfo.menu, &s_driverinfo.framer );
    Menu_AddItem(&s_driverinfo.menu,&s_driverinfo.details);
	Menu_AddItem( &s_driverinfo.menu, &s_driverinfo.back );

	UI_PushMenu( &s_driverinfo.menu );
}

/*
=======================================================================

GRAPHICS OPTIONS MENU

=======================================================================
*/

#define GRAPHICSOPTIONS_FRAMEL	"menu/art_blueish/frame2_l"
#define GRAPHICSOPTIONS_FRAMER	"menu/art_blueish/frame1_r"
#define GRAPHICSOPTIONS_BACK0	"menu/art_blueish/back_0"
#define GRAPHICSOPTIONS_BACK1	"menu/art_blueish/back_1"
#define GRAPHICSOPTIONS_ACCEPT0	"menu/art_blueish/accept_0"
#define GRAPHICSOPTIONS_ACCEPT1	"menu/art_blueish/accept_1"

#define ID_BACK2		101
#define ID_FULLSCREEN	102
#define ID_MODE			104
#define ID_DRIVERINFO	105
#define ID_GRAPHICS		106
#define ID_DISPLAY		107
#define ID_SOUND		108
#define ID_NETWORK		109
#define ID_RATIO                110
#define ID_REFRESH              111
#define ID_CONHEIGHT 152
#define ID_CONOPACITY 153
#define ID_CONSCALE 154

typedef struct {
	menuframework_s	menu;

	menutext_s		banner;
	menubitmap_s	framel;
	menubitmap_s	framer;

	menutext_s		graphics;
	menutext_s		display;
	menutext_s		sound;
	menutext_s		network;

        menulist_s              ratio;
	menulist_s		mode;
    menulist_s refresh;
	menulist_s		driver;
    menulist_s aa,ssao,greyscale,arenaDisplays,arenaHighlights,lowLatency,trail;
    menuslider_s fps;
    menulist_s frameWait, processPriority;
    menutext_s latencyStatus;
	menuslider_s	tq;
	menulist_s  	fs;
	menulist_s  	lighting;
        menulist_s  	flares;
        menulist_s  	bloom;
	menulist_s  	allow_extensions;
	menulist_s  	texturebits;
	menuslider_s geometry;
    menuslider_s brightness,screensize,fov,consoleHeight,consoleOpacity,consoleScale;
    menuslider_s trailOpacity;
	menulist_s  	filter;
        menulist_s  	aniso;
	menutext_s		driverinfo;

    menutext_s apply;
    menutext_s back;
} graphicsoptions_t;

typedef struct
{
	int mode;
	qboolean fullscreen;
	int tq;
	int lighting;
        qboolean flares;
        qboolean bloom;
	int texturebits;
	int geometry;
	int filter;
        int aniso;
	int driver;
	qboolean extensions;
} InitialVideoOptions_s;

static InitialVideoOptions_s	s_ivo;
static graphicsoptions_t		s_graphicsoptions;
static qboolean ovaDisplayPage;
static qboolean ovaPrioritySupported;

static float ovaInitialBrightness,ovaInitialScreenSize,ovaInitialFOV;
/* Existing renderer CVars; no duplicate persistent settings. */
static const int ovaAAValues[]={0,2,4,8};
static const char *ovaAANames[]={"Off","2x","4x","8x","16x",NULL,NULL};
static const char *ovaAnisoNames[]={"Off","2x","4x","6x","8x","16x",NULL,NULL};
static char ovaCustomAA[24],ovaCustomAniso[24];
static const char *ovaSSAONames[]={"Off","On",NULL};
static const char *ovaSSAOUnavailable[]={"VULKAN / OPENGL 2",NULL};
static const char *ovaFrameWaitNames[] = { "Hybrid", "Active", "Passive", NULL };
static const char *ovaPriorityNames[] = { "Normal", "Above normal", "High", NULL };
static int ovaInitialFPS,ovaInitialAA,ovaInitialSSAO,ovaInitialFrameWait,ovaInitialPriority;
static int ovaInitialGreyscale, ovaInitialArenaDisplays, ovaInitialArenaHighlights, ovaInitialLowLatency;
enum { OVA_TRAIL_OFF, OVA_TRAIL_SMOKE, OVA_TRAIL_THIN, OVA_TRAIL_FIRE };
static int ovaInitialTrail;
static const char *const ovaTrailOpacityCvars[] = { "cg_ovaThinTrailOpacity", "cg_ovaFireTrailOpacity" };
static const char *const ovaTrailOpacityDefaults[] = { "65", "75" };
static float ovaTrailOpacity[2], ovaInitialTrailOpacity[2];
static const char *ovaMissileTrailNames[] = {"Off", "Smoke", "Thin smoke", "Fire", NULL};

static int OVA_TrailOpacityIndex(void) {
    const int style=s_graphicsoptions.trail.curvalue;
    return style>=OVA_TRAIL_THIN && style<=OVA_TRAIL_FIRE ? style-OVA_TRAIL_THIN : -1;
}

static void OVA_UpdateTrailOpacity(void) {
    const int index=OVA_TrailOpacityIndex();
    menucommon_s *item=&s_graphicsoptions.trailOpacity.generic;
    if(index<0) {
        item->flags|=QMF_GRAYED;
        s_graphicsoptions.trailOpacity.curvalue=0;
    } else {
        item->flags&=~QMF_GRAYED;
        s_graphicsoptions.trailOpacity.curvalue=ovaTrailOpacity[index];
    }
}

static const char *OVA_AntialiasingStatus(void) {
    int active;
    if (Menu_ItemAtCursor(&s_graphicsoptions.menu) != &s_graphicsoptions.aa ||
        s_graphicsoptions.aa.curvalue != ovaInitialAA)
        return NULL;
    active = (int)trap_Cvar_VariableValue("r_ovaMSAAActive");
    if (trap_Cvar_VariableValue("r_vkMSAADepthResolveUnavailable"))
        return "MSAA OFF. YOUR VULKAN DRIVER CANNOT COMBINE IT WITH THESE EFFECTS.";
    if (active > 1)
        return va("ACTIVE ANTI-ALIASING %iX. AVAILABLE LEVELS DEPEND ON YOUR GPU.", active);
    return "ACTIVE ANTI-ALIASING OFF.";
}
static const char *ovaLowLatencyNames[OVA_LATENCY_COUNT+1] = {
    "Off", "Auto", "Native OVA", "NVIDIA Reflex", "AMD Anti-Lag 2", NULL
};
static const char *const ovaActiveLatency[OVA_LATENCY_COUNT] = {
    "Disabled", "Initializing", "Native OVA active", "NVIDIA Reflex active", "AMD Anti-Lag 2 active"
};
static void OVA_LowLatencyStatusDraw(void *ptr) {
    const menucommon_s *item=ptr;
    const int active=Com_Clamp(0, OVA_LATENCY_COUNT-1, trap_Cvar_VariableValue("r_lowLatencyActive"));

    UI_OVADrawSizedLabel(item->left+5,item->y+2,"Active mode",100,10,text_color_disabled);
    UI_OVADisplayString(item->right-5,item->y+2,ovaActiveLatency[active],text_color_normal,10,145,2);
}

static const char *OVA_LowLatencyReason(void) {
    char renderer[16];
    const int caps=(int)trap_Cvar_VariableValue("r_lowLatencyCapabilities") & OVA_LATENCY_VENDOR_MASK;
    const int failed=(int)trap_Cvar_VariableValue("r_lowLatencyFailed");

    if (Menu_ItemAtCursor(&s_graphicsoptions.menu) != &s_graphicsoptions.lowLatency.generic) return NULL;
    trap_Cvar_VariableStringBuffer("cl_rendererActive", renderer, sizeof(renderer));
    if (Q_stricmp(renderer, "vulkan")) return "REFLEX AND ANTI-LAG 2 REQUIRE VULKAN";
    if (failed) return "VENDOR INITIALIZATION FAILED. NATIVE OVA IS AVAILABLE.";
    if (!caps) return "GPU OR DRIVER LACKS THE REQUIRED VULKAN FEATURES";
    return NULL;
}
static const char *ovaArenaDisplayNames[] = {"Static", "Live", NULL};
static const char *ovaGreyscaleNames[]={"Off","World 25%","World 50%","World 75%","World 100%",
    "Frame 25%","Frame 50%","Frame 75%","Frame 100%",NULL};
static qboolean ovaSSAOAvailable;
static const char *ovaSSAOCvar = "r_ssao";
#include "ova_beta092_video_layout.inc"
static void OVA_GraphicsExtraInit(void) {
    int i,samples,fps;char renderer[32];qboolean gl2,vulkan;
    trap_Cvar_VariableStringBuffer("cl_rendererActive",renderer,sizeof(renderer));
    gl2=!Q_stricmp(renderer,"opengl2");
    vulkan=!Q_stricmp(renderer,"vulkan");
    ovaSSAOAvailable=gl2 || vulkan;
    ovaSSAOCvar=vulkan?"r_vkSSAO":"r_ssao";
    samples=(int)trap_Cvar_VariableValue("r_ext_multisample");
    /* GL2 HDR renders offscreen: SDL/window samples do not antialias that image. */
    if(gl2 && (trap_Cvar_VariableValue("r_hdr")!=0 ||
        trap_Cvar_VariableValue("r_ext_framebuffer_multisample")>=2))
        samples=(int)trap_Cvar_VariableValue("r_ext_framebuffer_multisample");
    ovaAANames[sizeof(ovaAAValues)/sizeof(ovaAAValues[0])]=NULL;
    for(i=0;i<(sizeof(ovaAAValues)/sizeof(ovaAAValues[0])) && ovaAAValues[i]!=samples;i++);
    if(i==(sizeof(ovaAAValues)/sizeof(ovaAAValues[0]))) {
        Com_sprintf(ovaCustomAA,sizeof(ovaCustomAA),"Custom (%ix)",samples);
        ovaAANames[i]=ovaCustomAA;
    }
    s_graphicsoptions.aa.curvalue=i;
    s_graphicsoptions.ssao.curvalue=ovaSSAOAvailable && trap_Cvar_VariableValue(ovaSSAOCvar)!=0;
    fps=(int)trap_Cvar_VariableValue("com_maxfps");
    {
        ovaInitialLowLatency=Com_Clamp(0,OVA_LATENCY_COUNT-1,trap_Cvar_VariableValue("r_lowLatency"));
        s_graphicsoptions.lowLatency.curvalue=ovaInitialLowLatency;
    }
    s_graphicsoptions.fps.curvalue=fps ? Com_Clamp(30, 1000, fps) : OVA_FPS_SLIDER_MAX;
    ovaInitialAA=s_graphicsoptions.aa.curvalue;
    ovaInitialSSAO=s_graphicsoptions.ssao.curvalue;
    ovaInitialFPS=s_graphicsoptions.fps.curvalue;
    ovaPrioritySupported=trap_Cvar_VariableValue("com_prioritySupported")!=0;
    s_graphicsoptions.frameWait.curvalue=ovaInitialFrameWait=Com_Clamp(0,2,trap_Cvar_VariableValue("com_busyWait"));
    s_graphicsoptions.processPriority.curvalue=ovaInitialPriority=Com_Clamp(0,2,trap_Cvar_VariableValue("com_priority"));
    {
        const int frame=Com_Clamp(0,4,trap_Cvar_VariableValue("r_greyscale")*4+.5f);
        const int world=Com_Clamp(0,4,trap_Cvar_VariableValue("r_mapGreyScale")*4+.5f);
        ovaInitialGreyscale=frame ? frame+4 : world;
        s_graphicsoptions.greyscale.curvalue=ovaInitialGreyscale;
        s_graphicsoptions.arenaDisplays.curvalue=ovaInitialArenaDisplays=trap_Cvar_VariableValue("cg_ovaArenaDisplays")!=0;
        s_graphicsoptions.arenaHighlights.curvalue=ovaInitialArenaHighlights=trap_Cvar_VariableValue("cl_ovaArenaReplaySupported") && trap_Cvar_VariableValue("cg_ovaArenaHighlights")!=0;
        s_graphicsoptions.trail.curvalue=ovaInitialTrail=Com_Clamp(OVA_TRAIL_OFF,OVA_TRAIL_FIRE,
            trap_Cvar_VariableValue("cg_ovaMissileTrail"));
        for(i=0;i<2;i++) {
            trap_Cvar_Register(NULL,ovaTrailOpacityCvars[i],ovaTrailOpacityDefaults[i],CVAR_ARCHIVE);
            ovaTrailOpacity[i]=ovaInitialTrailOpacity[i]=Com_Clamp(0,100,trap_Cvar_VariableValue(ovaTrailOpacityCvars[i]));
        }
        OVA_UpdateTrailOpacity();
    }
}
static qboolean OVA_GraphicsExtraChanged(void) {
    return s_graphicsoptions.greyscale.curvalue!=ovaInitialGreyscale ||
        s_graphicsoptions.arenaDisplays.curvalue!=ovaInitialArenaDisplays ||
        s_graphicsoptions.arenaHighlights.curvalue!=ovaInitialArenaHighlights ||
        s_graphicsoptions.trail.curvalue!=ovaInitialTrail ||
        ovaTrailOpacity[0]!=ovaInitialTrailOpacity[0] ||
        ovaTrailOpacity[1]!=ovaInitialTrailOpacity[1] ||
        s_graphicsoptions.lowLatency.curvalue!=ovaInitialLowLatency ||
        s_graphicsoptions.aa.curvalue!=ovaInitialAA ||
        (s_graphicsoptions.ssao.curvalue!=ovaInitialSSAO) ||
        s_graphicsoptions.frameWait.curvalue!=ovaInitialFrameWait ||
        (ovaPrioritySupported && s_graphicsoptions.processPriority.curvalue!=ovaInitialPriority) ||
        s_graphicsoptions.fps.curvalue!=ovaInitialFPS;
}
static void OVA_GraphicsExtraApply(void) {
    int aa=s_graphicsoptions.aa.curvalue,fps=s_graphicsoptions.fps.curvalue;
    if (s_graphicsoptions.frameWait.curvalue!=ovaInitialFrameWait)
        trap_Cvar_SetValue("com_busyWait",s_graphicsoptions.frameWait.curvalue);
    if (ovaPrioritySupported && s_graphicsoptions.processPriority.curvalue!=ovaInitialPriority)
        trap_Cvar_SetValue("com_priority",s_graphicsoptions.processPriority.curvalue);
    if (s_graphicsoptions.lowLatency.curvalue!=ovaInitialLowLatency)
        trap_Cvar_SetValue("r_lowLatency",s_graphicsoptions.lowLatency.curvalue);
    if (s_graphicsoptions.arenaDisplays.curvalue!=ovaInitialArenaDisplays)
        trap_Cvar_SetValue("cg_ovaArenaDisplays",s_graphicsoptions.arenaDisplays.curvalue);
    if (s_graphicsoptions.arenaHighlights.curvalue!=ovaInitialArenaHighlights)
        trap_Cvar_SetValue("cg_ovaArenaHighlights",s_graphicsoptions.arenaHighlights.curvalue);
    if (s_graphicsoptions.trail.curvalue!=ovaInitialTrail)
        trap_Cvar_SetValue("cg_ovaMissileTrail",s_graphicsoptions.trail.curvalue);
    if (ovaTrailOpacity[0]!=ovaInitialTrailOpacity[0])
        trap_Cvar_SetValue(ovaTrailOpacityCvars[0],ovaTrailOpacity[0]);
    if (ovaTrailOpacity[1]!=ovaInitialTrailOpacity[1])
        trap_Cvar_SetValue(ovaTrailOpacityCvars[1],ovaTrailOpacity[1]);
    if(aa>=0 && aa<(int)(sizeof(ovaAAValues)/sizeof(ovaAAValues[0])) && aa!=ovaInitialAA) {
        trap_Cvar_SetValue("r_ext_multisample",ovaAAValues[aa]);
        trap_Cvar_SetValue("r_ext_framebuffer_multisample",ovaAAValues[aa]);
    }
    if(s_graphicsoptions.ssao.curvalue!=ovaInitialSSAO &&
       (!(s_graphicsoptions.ssao.generic.flags&QMF_GRAYED) || !s_graphicsoptions.ssao.curvalue))
        trap_Cvar_SetValue(ovaSSAOCvar,s_graphicsoptions.ssao.curvalue!=0);
    if (fps != ovaInitialFPS) trap_Cvar_SetValue("com_maxfps", fps == OVA_FPS_SLIDER_MAX ? 0 : fps);
}


static const char *builtinResolutions[ ] =
{
	"320x240",
	"400x300",
	"512x384",
	"640x480",
	"800x600",
	"960x720",
	"1024x768",
	"1152x864",
	"1280x1024",
	"1600x1200",
	"2048x1536",
	"856x480",
	NULL
};

static const char *knownRatios[ ][2] =
{
        { "1.25:1", "5:4"   },
        { "1.33:1", "4:3"   },
        { "1.50:1", "3:2"   },
        { "1.56:1", "14:9"  },
        { "1.60:1", "16:10" },
        { "1.67:1", "5:3"   },
        { "1.78:1", "16:9"  },
        { NULL    , NULL    }
};

#define MAX_RESOLUTIONS 64

static const char* ratios[ MAX_RESOLUTIONS ];
static char ratioBuf[ MAX_RESOLUTIONS ][ 8 ];
static int ratioToRes[ MAX_RESOLUTIONS ];
static int resToRatio[ MAX_RESOLUTIONS ];

static const char* detectedResolutions[ MAX_RESOLUTIONS ];

static const char** resolutions = builtinResolutions;
static qboolean resolutionsDetected = qfalse;
#include "ova_runtime119_display.inc"

/*
=================
GraphicsOptions_GetAspectRatios
=================
*/
static void GraphicsOptions_GetAspectRatios(void) {
    int i,r,count=0;char str[8];
    memset(ratioBuf,0,sizeof(ratioBuf));memset(ratios,0,sizeof(ratios));
    for(r=0;r<ovaResCount;r++) {
        Com_sprintf(str,sizeof(str),"%.2f:1",(float)ovaResWidth[r]/(float)ovaResHeight[r]);
        for(i=0;knownRatios[i][0];i++)if(!Q_stricmp(str,knownRatios[i][0])) {
            Q_strncpyz(str,knownRatios[i][1],sizeof(str));break;
        }
        for(i=0;i<count;i++)if(!Q_stricmp(str,ratioBuf[i]))break;
        if(i==count) {
            Q_strncpyz(ratioBuf[i],str,sizeof(ratioBuf[i]));ratios[i]=ratioBuf[i];ratioToRes[i]=r;count++;
        }
        resToRatio[r]=i;
    }
    ratios[count]=NULL;
}

/*
=================
GraphicsOptions_GetInitialVideo
=================
*/
static void GraphicsOptions_GetInitialVideo( void )
{
    OVA_GraphicsExtraInit();
	s_ivo.driver      = s_graphicsoptions.driver.curvalue;
	s_ivo.mode        = s_graphicsoptions.mode.curvalue;
    ovaInitialRefresh=OVA_DisplaySelectedHz();
	s_ivo.fullscreen  = s_graphicsoptions.fs.curvalue;
	s_ivo.extensions  = s_graphicsoptions.allow_extensions.curvalue;
	s_ivo.tq          = s_graphicsoptions.tq.curvalue;
	s_ivo.lighting    = s_graphicsoptions.lighting.curvalue;
        s_ivo.flares      = s_graphicsoptions.flares.curvalue;
        s_ivo.bloom      = s_graphicsoptions.bloom.curvalue;
	s_ivo.geometry    = s_graphicsoptions.geometry.curvalue;
	s_ivo.filter      = s_graphicsoptions.filter.curvalue;
        s_ivo.aniso      = s_graphicsoptions.aniso.curvalue;
	s_ivo.texturebits = s_graphicsoptions.texturebits.curvalue;
}

/*
=================
GraphicsOptions_GetResolutions
=================
*/
static void GraphicsOptions_GetResolutions(void) {
    int w,h,hz,i;char buf[MAX_STRING_CHARS],*p,*token;
    memset(detectedResolutions,0,sizeof(detectedResolutions));ovaResCount=1;
    trap_Cvar_VariableStringBuffer("r_desktopMode",buf,sizeof(buf));
    if(!OVA_DisplayParse(buf,&w,&h,&hz)) {w=uis.glconfig.vidWidth;h=uis.glconfig.vidHeight;hz=uis.glconfig.displayFrequency;}
    if(w<=0 || h<=0) {w=640;h=480;}
    ovaDesktopWidth=w;ovaDesktopHeight=h;ovaDesktopHz=hz;
    ovaResWidth[0]=w;ovaResHeight[0]=h;
    Com_sprintf(ovaResNames[0],sizeof(ovaResNames[0]),"%ix%i Desktop",w,h);detectedResolutions[0]=ovaResNames[0];
    /* Reserve the active mode first, even when the advertised list is full. */
    ovaActiveResolution=OVA_DisplayAddResolution(uis.glconfig.vidWidth,uis.glconfig.vidHeight);
    trap_Cvar_VariableStringBuffer("r_availableModes",buf,sizeof(buf));p=buf;
    while(*(token=COM_Parse(&p)))if(OVA_DisplayParse(token,&w,&h,&hz))OVA_DisplayAddResolution(w,h);
    if(ovaResCount<=2)for(i=0;builtinResolutions[i];i++) {
        if(OVA_DisplayParse(builtinResolutions[i],&w,&h,&hz))OVA_DisplayAddResolution(w,h);
    }
    detectedResolutions[ovaResCount]=NULL;resolutions=detectedResolutions;resolutionsDetected=qtrue;
}

/*
=================
GraphicsOptions_UpdateMenuItems
=================
*/
static qboolean OVA_DisplayBrightnessNeedsFbo( void ) {
    char renderer[16];

    if ( trap_Cvar_VariableValue( "r_fbo" ) ) {
        return qfalse;
    }
    trap_Cvar_VariableStringBuffer( "cl_rendererActive", renderer, sizeof(renderer) );
    if ( Q_stricmp( renderer, "vulkan" ) ) {
        return qfalse;
    }
    // In direct mode the renderer only applies live gamma through a hardware ramp.
    return !uis.glconfig.deviceSupportsGamma ||
        (!s_graphicsoptions.fs.curvalue && trap_Cvar_VariableValue( "r_overBrightBits" ) >= 0);
}

static void GraphicsOptions_UpdateMenuItems(void) {
    qboolean changed;
    if(ovaDisplayPage) {
        changed=s_ivo.mode!=s_graphicsoptions.mode.curvalue || s_ivo.fullscreen!=s_graphicsoptions.fs.curvalue ||
            ovaInitialRefresh!=OVA_DisplaySelectedHz() || ovaInitialBrightness!=s_graphicsoptions.brightness.curvalue ||
            ovaInitialScreenSize!=s_graphicsoptions.screensize.curvalue || ovaInitialFOV!=s_graphicsoptions.fov.curvalue;
        s_graphicsoptions.brightness.generic.name = OVA_DisplayBrightnessNeedsFbo() ?
            "Brightness (enables FBO):" : "Brightness:";
        if(!s_graphicsoptions.fs.curvalue)s_graphicsoptions.refresh.generic.flags|=QMF_GRAYED;
        else s_graphicsoptions.refresh.generic.flags&=~QMF_GRAYED;
    } else {
        const int caps=(int)trap_Cvar_VariableValue("r_lowLatencyCapabilities");
        s_graphicsoptions.lowLatency.disabledItems=OVA_LATENCY_VENDOR_MASK & ~caps;
        OVA_EffectsAvailability();
        ovaSSAOAvailable=ovaEffectsGL2 || ovaEffectsVulkan;
        changed=ovaPreset.curvalue!=ovaInitialPreset || OVA_RendererChanged() || OVA_EffectsChanged() || OVA_GraphicsExtraChanged() || s_ivo.tq!=s_graphicsoptions.tq.curvalue ||
            s_ivo.lighting!=s_graphicsoptions.lighting.curvalue || s_ivo.flares!=s_graphicsoptions.flares.curvalue ||
            s_ivo.texturebits!=s_graphicsoptions.texturebits.curvalue || s_ivo.geometry!=s_graphicsoptions.geometry.curvalue ||
            s_ivo.filter!=s_graphicsoptions.filter.curvalue || s_ivo.aniso!=s_graphicsoptions.aniso.curvalue;
    }
    s_graphicsoptions.apply.generic.flags&=~(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED);
    s_graphicsoptions.apply.string="ACCEPT";
    UI_OVASetAccept(&s_graphicsoptions.apply.generic,changed);
}	

/*
=================
GraphicsOptions_ApplyChanges
=================
*/
static void GraphicsOptions_ApplyChanges(void *unused,int notification) {
    qboolean restart=qfalse;
    qboolean displayTrial=qfalse;
    int mode;
    if(notification!=QM_ACTIVATED)return;
    if(s_graphicsoptions.apply.generic.flags&(QMF_INACTIVE|QMF_GRAYED))return;
    if(ovaDisplayPage) {
        displayTrial=s_ivo.mode!=s_graphicsoptions.mode.curvalue ||
            s_ivo.fullscreen!=s_graphicsoptions.fs.curvalue || ovaInitialRefresh!=OVA_DisplaySelectedHz();
        if(displayTrial && (s_graphicsoptions.mode.curvalue<0 || s_graphicsoptions.mode.curvalue>=ovaResCount))return;
        if(displayTrial)trap_Cmd_ExecuteText(EXEC_NOW,"ova_displayTrial begin");
        if(s_ivo.mode!=s_graphicsoptions.mode.curvalue) {
            mode=s_graphicsoptions.mode.curvalue;
            if(mode<0 || mode>=ovaResCount)return;
            trap_Cvar_SetValue("r_mode",mode==0?-2:-1);
            if(mode) {
                trap_Cvar_SetValue("r_customwidth",ovaResWidth[mode]);
                trap_Cvar_SetValue("r_customheight",ovaResHeight[mode]);
            }
            restart=qtrue;
        }
        if(s_ivo.fullscreen!=s_graphicsoptions.fs.curvalue) {trap_Cvar_SetValue("r_fullscreen",s_graphicsoptions.fs.curvalue);restart=qtrue;}
        if(ovaInitialRefresh!=OVA_DisplaySelectedHz()) {trap_Cvar_SetValue("r_displayRefresh",OVA_DisplaySelectedHz());restart=qtrue;}
        if ( ovaInitialBrightness != s_graphicsoptions.brightness.curvalue ||
            (s_ivo.fullscreen != s_graphicsoptions.fs.curvalue && ovaInitialBrightness != 10.0f) ) {
            if ( OVA_DisplayBrightnessNeedsFbo() ) {
                // Apply the fullscreen gamma pass before registering any textures.
                trap_Cvar_Set( "r_fbo", "1" );
                restart = qtrue;
            }
            if ( ovaInitialBrightness != s_graphicsoptions.brightness.curvalue ) {
                trap_Cvar_SetValue( "r_gamma", s_graphicsoptions.brightness.curvalue / 10.0f );
            }
        }
        if(ovaInitialScreenSize!=s_graphicsoptions.screensize.curvalue)trap_Cvar_SetValue("cg_viewsize",s_graphicsoptions.screensize.curvalue*10.0f);
        if(ovaInitialFOV!=s_graphicsoptions.fov.curvalue)trap_Cvar_SetValue("cg_fov",s_graphicsoptions.fov.curvalue);
    } else {
        if(OVA_RendererApply())restart=qtrue;
        if(s_ivo.tq!=s_graphicsoptions.tq.curvalue) {trap_Cvar_SetValue("r_picmip",s_graphicsoptions.tq.curvalue);restart=qtrue;}
        if(s_ivo.texturebits!=s_graphicsoptions.texturebits.curvalue) {trap_Cvar_SetValue("r_texturebits",s_graphicsoptions.texturebits.curvalue==0?0:s_graphicsoptions.texturebits.curvalue==1?16:32);restart=qtrue;}
        if(s_ivo.lighting!=s_graphicsoptions.lighting.curvalue) {
            trap_Cvar_SetValue("r_vertexLight",s_graphicsoptions.lighting.curvalue);
            trap_Cvar_SetValue("cg_autovertex",s_graphicsoptions.lighting.curvalue);restart=qtrue;
        }
        if (s_ivo.flares != s_graphicsoptions.flares.curvalue) {
            trap_Cvar_SetValue("r_flares", s_graphicsoptions.flares.curvalue);
            if (ovaEffectsVulkan || ovaRenderer.curvalue == 0) {
                restart = qtrue;
            }
        }
        if (s_ivo.geometry != s_graphicsoptions.geometry.curvalue) {
            if (s_ivo.geometry == -3 || s_graphicsoptions.geometry.curvalue == -3 ||
                (s_ivo.geometry <= -2) != (s_graphicsoptions.geometry.curvalue <= -2)) {
                restart = qtrue;
            }
            trap_Cvar_SetValue("r_lodbias", s_graphicsoptions.geometry.curvalue);
        }
        if(s_ivo.filter!=s_graphicsoptions.filter.curvalue)trap_Cvar_Set("r_textureMode",s_graphicsoptions.filter.curvalue?"GL_LINEAR_MIPMAP_LINEAR":"GL_LINEAR_MIPMAP_NEAREST");
        if(s_ivo.aniso!=s_graphicsoptions.aniso.curvalue) {
            const int aniso=s_graphicsoptions.aniso.curvalue;
            trap_Cvar_SetValue("r_ext_texture_filter_anisotropic",aniso!=0);
            if(aniso)trap_Cvar_SetValue("r_ext_max_anisotropy",aniso==5?16:aniso*2);
            restart=qtrue;
        }
        if(s_graphicsoptions.aa.curvalue!=ovaInitialAA || (ovaSSAOAvailable && s_graphicsoptions.ssao.curvalue!=ovaInitialSSAO))restart=qtrue;
        if(s_graphicsoptions.greyscale.curvalue!=ovaInitialGreyscale) {
            const int value=s_graphicsoptions.greyscale.curvalue;
            trap_Cvar_SetValue("r_mapGreyScale",value<=4 ? value*.25f : 0);
            trap_Cvar_SetValue("r_greyscale",value>4 ? (value-4)*.25f : 0);
            restart=qtrue;
        }
        /* The Reflex swapchain is also needed when going from Off/Native to Auto. */
        if ((int)trap_Cvar_VariableValue("r_lowLatencyCapabilities") & (1<<OVA_LATENCY_REFLEX)) {
            const int mode=s_graphicsoptions.lowLatency.curvalue;
            if ((mode==OVA_LATENCY_AUTO || mode==OVA_LATENCY_REFLEX) !=
                (ovaInitialLowLatency==OVA_LATENCY_AUTO || ovaInitialLowLatency==OVA_LATENCY_REFLEX))
                restart=qtrue;
        }
        OVA_GraphicsExtraApply();
        if(OVA_EffectsApply())restart=qtrue;
        if(ovaPreset.curvalue!=ovaInitialPreset || (OVA_RendererChanged() && ovaPresetIds[ovaPreset.curvalue]!=0)){
            trap_Cmd_ExecuteText(EXEC_NOW,va("gfxProfile %d",ovaPresetIds[ovaPreset.curvalue]));
            ovaInitialPreset=ovaPreset.curvalue;
            restart=qtrue;
        }
    }
    if(displayTrial)trap_Cmd_ExecuteText(EXEC_APPEND,"ova_displayTrial apply\n");
    else if(restart)trap_Cmd_ExecuteText(EXEC_APPEND,ovaDisplayPage?"vid_restart\nui_ova_display\n":"vid_restart ova_apply\nui_ova_graphics\n");
    else {
        GraphicsOptions_GetInitialVideo();
        ovaInitialBrightness=s_graphicsoptions.brightness.curvalue;
        ovaInitialScreenSize=s_graphicsoptions.screensize.curvalue;
        ovaInitialFOV=s_graphicsoptions.fov.curvalue;
        GraphicsOptions_UpdateMenuItems();
    }
}

/*
=================
GraphicsOptions_Event
=================
*/
enum { ID_OVA_TRAIL = 681, ID_OVA_TRAIL_OPACITY };

static void GraphicsOptions_Event( void* ptr, int event ) {

	if( event != QM_ACTIVATED ) {
	 	return;
	}

	switch( ((menucommon_s*)ptr)->id ) {
        case ID_RATIO:
            s_graphicsoptions.mode.curvalue = ratioToRes[ s_graphicsoptions.ratio.curvalue ];
            // fall through to apply mode constraints
	case ID_MODE:
        s_graphicsoptions.ratio.curvalue=resToRatio[s_graphicsoptions.mode.curvalue];
        OVA_DisplayRefresh(OVA_DisplaySelectedHz());break;

	case ID_BACK2:
		UI_PopMenu();
		break;

	case ID_GRAPHICS:
        if(ovaDisplayPage){UI_PopMenu();UI_GraphicsOptionsMenu();}
		break;

	case ID_DISPLAY:
        if(!ovaDisplayPage){UI_PopMenu();UI_DisplayOptionsMenu();}
		break;

	case ID_SOUND:
		UI_PopMenu();
		UI_SoundOptionsMenu();
		break;

    case ID_OVA_TRAIL:
        OVA_UpdateTrailOpacity();
        break;
    case ID_OVA_TRAIL_OPACITY: {
        const int index=OVA_TrailOpacityIndex();
        if(index>=0)ovaTrailOpacity[index]=s_graphicsoptions.trailOpacity.curvalue;
        break;
    }
    case ID_CONHEIGHT:
        trap_Cvar_SetValue("con_height",s_graphicsoptions.consoleHeight.curvalue/100.0f);break;
    case ID_CONSCALE:
        trap_Cvar_SetValue("con_scale",s_graphicsoptions.consoleScale.curvalue/8.0f);break;
    case ID_CONOPACITY:
        trap_Cvar_SetValue("con_opacity",s_graphicsoptions.consoleOpacity.curvalue/100.0f);break;
	case ID_NETWORK:
		UI_PopMenu();
		UI_NetworkOptionsMenu();
		break;
	}
}


/*
================
GraphicsOptions_TQEvent
================
*/
static void GraphicsOptions_TQEvent( void *ptr, int event ) {
	if( event != QM_ACTIVATED ) {
	 	return;
	}
	s_graphicsoptions.tq.curvalue = (int)(s_graphicsoptions.tq.curvalue + 0.5);
}


/*
================
GraphicsOptions_MenuDraw
================
*/
/* Reset reads the engine's registered default, then changes the same staged
 * control that receives normal row input. Renderer-specific CVars stay local. */
static qboolean OVA_VideoDefault(const char *cvar, char *value, int size) {
    return trap_OVA_GetEngineValue(value,size,va("ova.cvar.default.%s",cvar));
}

typedef struct {
    qboolean known;
    float value;
} ovaVideoDefault_t;

static ovaVideoDefault_t ovaVideoDefaults[MAX_MENUITEMS];

static qboolean OVA_ResolveVideoDefault(menucommon_s *item, float *out) {
    static const struct { menucommon_s *item; const char *cvar; float factor; } rows[] = {
#define ROW(field, name, factor) { &s_graphicsoptions.field.generic, name, factor }
        ROW(tq,"r_picmip",1), ROW(geometry,"r_lodbias",1),
        ROW(lighting,"r_vertexLight",1), ROW(texturebits,"r_texturebits",1.0f/16),
        ROW(flares,"r_flares",1), ROW(fps,"com_maxfps",1),
        ROW(frameWait,"com_busyWait",1), ROW(processPriority,"com_priority",1),
        ROW(lowLatency,"r_lowLatency",1), ROW(arenaDisplays,"cg_ovaArenaDisplays",1),
        ROW(trail,"cg_ovaMissileTrail",1),
        ROW(brightness,"r_gamma",10), ROW(screensize,"cg_viewsize",.1f), ROW(fov,"cg_fov",1),
        ROW(fs,"r_fullscreen",1), ROW(consoleHeight,"con_height",100), ROW(consoleOpacity,"con_opacity",100), ROW(consoleScale,"con_scale",8)
#undef ROW
    };
    char value[64], alternate[64];
    int i;

    for(i=0;i<(int)(sizeof(rows)/sizeof(rows[0]));i++) {
        if(item!=rows[i].item)continue;
        if(!OVA_VideoDefault(rows[i].cvar,value,sizeof(value)))return qfalse;
        *out=atof(value)*rows[i].factor;
        if(item==&s_graphicsoptions.fps.generic && *out==0)*out=OVA_FPS_SLIDER_MAX;
        return qtrue;
    }
    if(!ovaDisplayPage) {
        for(i=0;i<OVA_EFFECT_COUNT;i++) if(item==OVA_EffectItem(i)) {
            const ovaEffectOption_t *option=&ovaEffectOptions[i];
            if(!OVA_EffectSupported(i) || !OVA_VideoDefault(option->cvar,value,sizeof(value)))return qfalse;
            *out=(int)Com_Clamp(0,option->max-option->min,atof(value)/option->step-option->min+.5f);
            return qtrue;
        }
    }
    if(item==&ovaRenderer.generic && !ovaDisplayPage && OVA_VideoDefault("cl_renderer",value,sizeof(value))) {
        *out=OVA_RendererIndex(value);
    } else if(item==&s_graphicsoptions.ratio.generic) {
        *out=resToRatio[0];
    } else if(item==&s_graphicsoptions.mode.generic || item==&s_graphicsoptions.refresh.generic) {
        *out=0; /* Desktop resolution and refresh are detected by the renderer. */
    } else if(item==&s_graphicsoptions.filter.generic && OVA_VideoDefault("r_textureMode",value,sizeof(value))) {
        *out=Q_stricmp(value,"GL_LINEAR_MIPMAP_NEAREST")!=0;
    } else if(item==&s_graphicsoptions.aniso.generic &&
              OVA_VideoDefault("r_ext_texture_filter_anisotropic",value,sizeof(value)) &&
              OVA_VideoDefault("r_ext_max_anisotropy",alternate,sizeof(alternate))) {
        *out=atoi(value)?(atoi(alternate)==16?5:(int)Com_Clamp(0,4,atof(alternate)/2)):0;
    } else if(item==&s_graphicsoptions.aa.generic &&
              OVA_VideoDefault(ovaEffectsGL2?"r_ext_framebuffer_multisample":"r_ext_multisample",value,sizeof(value))) {
        for(i=0;i<(int)(sizeof(ovaAAValues)/sizeof(ovaAAValues[0]));i++) if(ovaAAValues[i]==atoi(value)) {
            *out=i;
            return qtrue;
        }
        return qfalse;
    } else if(item==&s_graphicsoptions.ssao.generic && ovaSSAOAvailable &&
              OVA_VideoDefault(ovaSSAOCvar,value,sizeof(value))) {
        *out=atoi(value)!=0;
    } else if(item==&s_graphicsoptions.greyscale.generic &&
              OVA_VideoDefault("r_greyscale",value,sizeof(value)) &&
              OVA_VideoDefault("r_mapGreyScale",alternate,sizeof(alternate))) {
        const int frame=Com_Clamp(0,4,atof(value)*4+.5f);
        *out=frame?frame+4:(int)Com_Clamp(0,4,atof(alternate)*4+.5f);
    } else return qfalse;
    return qtrue;
}

static void OVA_InitVideoDefaults(void) {
    char trapNumber[8];
    menuframework_s *menu=&s_graphicsoptions.menu;
    int i;
    memset(ovaVideoDefaults,0,sizeof(ovaVideoDefaults));
    trap_Cvar_VariableStringBuffer("//trap_GetValue",trapNumber,sizeof(trapNumber));
    if(atoi(trapNumber)!=700)return;
    for(i=0;i<menu->nitems;i++) {
        menucommon_s *item=menu->items[i];
        ovaVideoDefault_t *baseline=&ovaVideoDefaults[i];
        if(item==&s_graphicsoptions.trailOpacity.generic)continue;
        baseline->known=OVA_ResolveVideoDefault(item,&baseline->value);
        if(baseline->known && item->type==MTYPE_SLIDER) {
            const menuslider_s *slider=(const menuslider_s *)item;
            baseline->value=Com_Clamp(slider->minvalue,slider->maxvalue,baseline->value);
        }
    }
}

static qboolean OVA_ChangedVideoRow(menucommon_s *item, float *baseline) {
    const ovaVideoDefault_t *entry;
    float current;
    if(!item || item->menuPosition<0 || item->menuPosition>=MAX_MENUITEMS ||
       (item->flags & (QMF_INACTIVE | QMF_HIDDEN | QMF_GRAYED)) || !UI_OVAScrollVisible(item))return qfalse;
    if(item==&s_graphicsoptions.trailOpacity.generic) {
        const int index=OVA_TrailOpacityIndex();
        if(index<0)return qfalse;
        *baseline=atof(ovaTrailOpacityDefaults[index]);
    } else {
        entry=&ovaVideoDefaults[item->menuPosition];
        if(!entry->known)return qfalse;
        *baseline=entry->value;
    }
    if(item==&s_graphicsoptions.mode.generic) {
        const int mode=s_graphicsoptions.mode.curvalue;
        if(mode>=0 && mode<ovaResCount &&
           ovaResWidth[mode]==ovaDesktopWidth && ovaResHeight[mode]==ovaDesktopHeight)return qfalse;
    }
    if(item==&s_graphicsoptions.refresh.generic && OVA_DisplaySelectedHz()==ovaDesktopHz)return qfalse;
    current=item->type==MTYPE_SLIDER?((menuslider_s *)item)->curvalue:((menulist_s *)item)->curvalue;
    return fabs(current-*baseline)>.005f;
}

static qboolean OVA_ResetVideoRow(menucommon_s *item) {
    float baseline;
    if(!OVA_ChangedVideoRow(item,&baseline))return qfalse;
    if(item->type==MTYPE_SLIDER)((menuslider_s *)item)->curvalue=baseline;
    else ((menulist_s *)item)->curvalue=(int)baseline;
    if(item->callback)item->callback(item,QM_ACTIVATED);
    return qtrue;
}

static sfxHandle_t OVA_VideoKey(int key) {
    menuframework_s *menu=&s_graphicsoptions.menu;
    if(key==K_DEL)
        return OVA_ResetVideoRow(Menu_ItemAtCursor(menu))?menu_move_sound:menu_buzz_sound;
    if(key==K_MOUSE1) {
        int i;
        for(i=0;i<menu->nitems;i++) {
            menucommon_s *item=menu->items[i];
            if(uis.cursorx>=OVA_RESET_X(item) && uis.cursorx<OVA_RESET_X(item)+OVA_RESET_W(item) &&
               uis.cursory>=item->top && uis.cursory<item->bottom && OVA_ResetVideoRow(item))
                return menu_move_sound;
        }
    }
    return Menu_DefaultKey(menu,key);
}

static void OVA_DrawVideoResets(void) {
    const vec4_t idle={.105f,.11f,.135f,1}, focus={.36f,.043f,.10f,1};
    const menuframework_s *menu=&s_graphicsoptions.menu;
    int i;
    for(i=0;i<menu->nitems;i++) {
        menucommon_s *item=menu->items[i];
        float baseline;
        if(OVA_ChangedVideoRow(item,&baseline)) {
            const qboolean hover=uis.cursorx>=OVA_RESET_X(item) && uis.cursorx<OVA_RESET_X(item)+OVA_RESET_W(item) &&
                uis.cursory>=item->top && uis.cursory<item->bottom;
            UI_OVADrawButtonPlate(OVA_RESET_X(item),item->top+1,OVA_RESET_W(item),item->bottom-item->top-2,hover?focus:idle);
            if(OVA_DENSE(item))
            UI_OVADrawSizedLabel(OVA_RESET_X(item)+OVA_RESET_W(item)/2-11,item->y+3,"RESET",22,8,color_white);
        else UI_DrawString(OVA_RESET_X(item)+OVA_RESET_W(item)/2,item->y,"RESET",UI_CENTER|UI_SMALLFONT,color_white);
        }
    }
}

static void OVA_OptionRestart(menucommon_s *item,qboolean changed) {
    (void)item;if(changed)ovaVideoRestartPending=qtrue;
}
void GraphicsOptions_MenuDraw(void) {
    ovaVideoRestartPending=qfalse;
    GraphicsOptions_UpdateMenuItems();
    Menu_Draw(&s_graphicsoptions.menu);
    if(ovaDisplayPage) {
        OVA_OptionRestart(&s_graphicsoptions.mode.generic,s_ivo.mode!=s_graphicsoptions.mode.curvalue);
        OVA_OptionRestart(&s_graphicsoptions.fs.generic,s_ivo.fullscreen!=s_graphicsoptions.fs.curvalue);
        OVA_OptionRestart(&s_graphicsoptions.refresh.generic,ovaInitialRefresh!=OVA_DisplaySelectedHz());
    } else {
        OVA_OptionRestart(&s_graphicsoptions.geometry.generic,
            s_ivo.geometry != s_graphicsoptions.geometry.curvalue &&
            (s_ivo.geometry == -3 || s_graphicsoptions.geometry.curvalue == -3 ||
             (s_ivo.geometry <= -2) != (s_graphicsoptions.geometry.curvalue <= -2)));
        OVA_OptionRestart(&s_graphicsoptions.flares.generic,
            ovaRenderer.curvalue == 0 && s_ivo.flares != s_graphicsoptions.flares.curvalue);
        OVA_OptionRestart(&s_graphicsoptions.tq.generic,s_ivo.tq!=s_graphicsoptions.tq.curvalue);
        OVA_OptionRestart(&s_graphicsoptions.lighting.generic,s_ivo.lighting!=s_graphicsoptions.lighting.curvalue);
        OVA_OptionRestart(&s_graphicsoptions.texturebits.generic,s_ivo.texturebits!=s_graphicsoptions.texturebits.curvalue);
        OVA_OptionRestart(&s_graphicsoptions.aniso.generic,s_ivo.aniso!=s_graphicsoptions.aniso.curvalue);
        OVA_OptionRestart(&s_graphicsoptions.aa.generic,ovaInitialAA!=s_graphicsoptions.aa.curvalue);
        OVA_OptionRestart(&s_graphicsoptions.ssao.generic,ovaSSAOAvailable && ovaInitialSSAO!=s_graphicsoptions.ssao.curvalue);
    }
    OVA_VideoCatalogFooter();
    OVA_DrawVideoResets();
}

/*
=================
GraphicsOptions_SetMenuItems
=================
*/
static void GraphicsOptions_SetMenuItems( void )
{
    int i,active=0;
    for(i=1;i<ovaResCount;i++)if(ovaResWidth[i]==uis.glconfig.vidWidth && ovaResHeight[i]==uis.glconfig.vidHeight) {active=i;break;}
    if((int)trap_Cvar_VariableValue("r_mode")==-2 && uis.glconfig.vidWidth==ovaDesktopWidth && uis.glconfig.vidHeight==ovaDesktopHeight)active=0;
    s_graphicsoptions.mode.curvalue=active;
    s_graphicsoptions.ratio.curvalue=resToRatio[active];
    OVA_DisplayRefresh(trap_Cvar_VariableValue("r_fullscreen")?(int)trap_Cvar_VariableValue("r_displayRefresh"):0);
	s_graphicsoptions.fs.curvalue = trap_Cvar_VariableValue("r_fullscreen");
	s_graphicsoptions.allow_extensions.curvalue = trap_Cvar_VariableValue("r_allowExtensions");
        s_graphicsoptions.flares.curvalue = trap_Cvar_VariableValue("r_flares");
        s_graphicsoptions.bloom.curvalue = 0;
    ovaAnisoNames[6]=NULL;
    if(trap_Cvar_VariableValue("r_ext_texture_filter_anisotropic")) {
        const float samples=trap_Cvar_VariableValue("r_ext_max_anisotropy");
        i=(int)Com_Clamp(0,4,samples/2);
        if(samples==16)i=5;
        else if(i==0 || samples!=i*2) {
            i=6;
            Com_sprintf(ovaCustomAniso,sizeof(ovaCustomAniso),"Custom (%.1fx)",samples);
            ovaAnisoNames[i]=ovaCustomAniso;
        }
        s_graphicsoptions.aniso.curvalue=i;
    }
    s_graphicsoptions.tq.curvalue=Com_Clamp(0,16,trap_Cvar_VariableValue("r_picmip"));

	s_graphicsoptions.lighting.curvalue = trap_Cvar_VariableValue( "r_vertexLight" ) != 0;
	switch ( ( int ) trap_Cvar_VariableValue( "r_texturebits" ) )
	{
	default:
	case 0:
		s_graphicsoptions.texturebits.curvalue = 0;
		break;
	case 16:
		s_graphicsoptions.texturebits.curvalue = 1;
		break;
	case 32:
		s_graphicsoptions.texturebits.curvalue = 2;
		break;
	}

	if ( !Q_stricmp( UI_Cvar_VariableString( "r_textureMode" ), "GL_LINEAR_MIPMAP_NEAREST" ) )
	{
		s_graphicsoptions.filter.curvalue = 0;
	}
	else
	{
		s_graphicsoptions.filter.curvalue = 1;
	}

    s_graphicsoptions.geometry.curvalue=Com_Clamp(-3,2,trap_Cvar_VariableValue("r_lodbias"));
}

/*
================
GraphicsOptions_MenuInit
================
*/
void GraphicsOptions_MenuInit( void )
{
	static const char *s_driver_names[] =
	{
		"Default",
		"Voodoo",
		NULL
	};

	static const char *tq_names[] =
	{
		"Default",
		"16 bit",
		"32 bit",
		NULL
	};

	static const char *lighting_names[] =
	{
		"Lightmap",
		"Vertex Light",
		NULL
	};


	static const char *filter_names[] =
	{
		"Bilinear",
		"Trilinear",
		NULL
	};
        
	static const char *quality_names[] =
	{
		"Low",
		"Medium",
		"High",
		NULL
	};
	static const char *enabled_names[] =
	{
		"Off",
		"On",
		NULL
	};

	int y;

	// zero set all our globals
	memset( &s_graphicsoptions, 0 ,sizeof(graphicsoptions_t) );


        GraphicsOptions_GetResolutions();
        GraphicsOptions_GetAspectRatios();

	GraphicsOptions_Cache();

	s_graphicsoptions.menu.wrapAround = qtrue;
	s_graphicsoptions.menu.fullscreen = qtrue;
	s_graphicsoptions.menu.draw       = GraphicsOptions_MenuDraw;

	s_graphicsoptions.banner.generic.type  = MTYPE_BTEXT;
	s_graphicsoptions.banner.generic.x	   = 320;
	s_graphicsoptions.banner.generic.y	   = 16;
	s_graphicsoptions.banner.string  	   = "SYSTEM SETUP";
	s_graphicsoptions.banner.color         = color_white;
	s_graphicsoptions.banner.style         = UI_CENTER;

	s_graphicsoptions.framel.generic.type  = MTYPE_BITMAP;
	s_graphicsoptions.framel.generic.name  = GRAPHICSOPTIONS_FRAMEL;
	s_graphicsoptions.framel.generic.flags = QMF_INACTIVE;
	s_graphicsoptions.framel.generic.x	   = 0;
	s_graphicsoptions.framel.generic.y	   = 78;
	s_graphicsoptions.framel.width  	   = 256;
	s_graphicsoptions.framel.height  	   = 329;

	s_graphicsoptions.framer.generic.type  = MTYPE_BITMAP;
	s_graphicsoptions.framer.generic.name  = GRAPHICSOPTIONS_FRAMER;
	s_graphicsoptions.framer.generic.flags = QMF_INACTIVE;
	s_graphicsoptions.framer.generic.x	   = 376;
	s_graphicsoptions.framer.generic.y	   = 76;
	s_graphicsoptions.framer.width  	   = 256;
	s_graphicsoptions.framer.height  	   = 334;

	s_graphicsoptions.graphics.generic.type		= MTYPE_PTEXT;
	s_graphicsoptions.graphics.generic.flags	= QMF_RIGHT_JUSTIFY;
	s_graphicsoptions.graphics.generic.id		= ID_GRAPHICS;
	s_graphicsoptions.graphics.generic.callback	= GraphicsOptions_Event;
	s_graphicsoptions.graphics.generic.x		= 216;
	s_graphicsoptions.graphics.generic.y		= 240 - 2 * PROP_HEIGHT;
	s_graphicsoptions.graphics.string			= "GRAPHICS";
	s_graphicsoptions.graphics.style			= UI_RIGHT;
	s_graphicsoptions.graphics.color			= color_red;

	s_graphicsoptions.display.generic.type		= MTYPE_PTEXT;
	s_graphicsoptions.display.generic.flags		= QMF_RIGHT_JUSTIFY|QMF_PULSEIFFOCUS;
	s_graphicsoptions.display.generic.id		= ID_DISPLAY;
	s_graphicsoptions.display.generic.callback	= GraphicsOptions_Event;
	s_graphicsoptions.display.generic.x			= 216;
	s_graphicsoptions.display.generic.y			= 240 - PROP_HEIGHT;
	s_graphicsoptions.display.string			= "DISPLAY";
	s_graphicsoptions.display.style				= UI_RIGHT;
	s_graphicsoptions.display.color				= color_red;

	s_graphicsoptions.sound.generic.type		= MTYPE_PTEXT;
	s_graphicsoptions.sound.generic.flags		= QMF_RIGHT_JUSTIFY|QMF_PULSEIFFOCUS;
	s_graphicsoptions.sound.generic.id			= ID_SOUND;
	s_graphicsoptions.sound.generic.callback	= GraphicsOptions_Event;
	s_graphicsoptions.sound.generic.x			= 216;
	s_graphicsoptions.sound.generic.y			= 240;
	s_graphicsoptions.sound.string				= "SOUND";
	s_graphicsoptions.sound.style				= UI_RIGHT;
	s_graphicsoptions.sound.color				= color_red;

	s_graphicsoptions.network.generic.type		= MTYPE_PTEXT;
	s_graphicsoptions.network.generic.flags		= QMF_RIGHT_JUSTIFY|QMF_PULSEIFFOCUS;
	s_graphicsoptions.network.generic.id		= ID_NETWORK;
	s_graphicsoptions.network.generic.callback	= GraphicsOptions_Event;
	s_graphicsoptions.network.generic.x			= 216;
	s_graphicsoptions.network.generic.y			= 240 + PROP_HEIGHT;
	s_graphicsoptions.network.string			= "NETWORK";
	s_graphicsoptions.network.style				= UI_RIGHT;
	s_graphicsoptions.network.color				= color_red;

	y = 54;
	s_graphicsoptions.driver.generic.type  = MTYPE_SPINCONTROL;
	s_graphicsoptions.driver.generic.name  = "GL Driver:";
	s_graphicsoptions.driver.generic.flags = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_graphicsoptions.driver.generic.x     = 400;
	s_graphicsoptions.driver.generic.y     = y;
	s_graphicsoptions.driver.itemnames     = s_driver_names;
	s_graphicsoptions.driver.curvalue      = (uis.glconfig.driverType == GLDRV_VOODOO);
	y += 18;

	// references/modifies "r_allowExtensions"
	s_graphicsoptions.allow_extensions.generic.type     = MTYPE_SPINCONTROL;
	s_graphicsoptions.allow_extensions.generic.name	    = "GL Extensions:";
	s_graphicsoptions.allow_extensions.generic.flags	= QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_graphicsoptions.allow_extensions.generic.x	    = 400;
	s_graphicsoptions.allow_extensions.generic.y	    = y;
	s_graphicsoptions.allow_extensions.itemnames        = enabled_names;
	y += 18;

        s_graphicsoptions.ratio.generic.type     = MTYPE_SPINCONTROL;
        s_graphicsoptions.ratio.generic.name     = "Aspect Ratio:";
        s_graphicsoptions.ratio.generic.flags    = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
        s_graphicsoptions.ratio.generic.x        = 400;
        s_graphicsoptions.ratio.generic.y        = y;
        s_graphicsoptions.ratio.itemnames        = ratios;
        s_graphicsoptions.ratio.generic.callback = GraphicsOptions_Event;
        s_graphicsoptions.ratio.generic.id       = ID_RATIO;
        y += 18;


	// references/modifies "r_mode"
	s_graphicsoptions.mode.generic.type     = MTYPE_SPINCONTROL;
	s_graphicsoptions.mode.generic.name     = "Resolution:";
	s_graphicsoptions.mode.generic.flags    = QMF_PULSEIFFOCUS|QMF_SMALLFONT|QMF_OVA_CHOICE_BAR;
	s_graphicsoptions.mode.generic.x        = 400;
	s_graphicsoptions.mode.generic.y        = y;
	s_graphicsoptions.mode.itemnames        = resolutions;
	s_graphicsoptions.mode.generic.callback = GraphicsOptions_Event;
	s_graphicsoptions.mode.generic.id       = ID_MODE;
	y += 18;

    s_graphicsoptions.refresh.generic.type=MTYPE_SPINCONTROL;
    s_graphicsoptions.refresh.generic.name="Refresh Rate:";
    s_graphicsoptions.refresh.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT|QMF_OVA_CHOICE_BAR;
    s_graphicsoptions.refresh.generic.x=400;s_graphicsoptions.refresh.generic.y=y;
    s_graphicsoptions.refresh.generic.id=ID_REFRESH;
    s_graphicsoptions.refresh.generic.callback=GraphicsOptions_Event;
    s_graphicsoptions.refresh.itemnames=ovaRefreshNames;y+=18;

	// references/modifies "r_fullscreen"
	s_graphicsoptions.fs.generic.type     = MTYPE_SPINCONTROL;
	s_graphicsoptions.fs.generic.name	  = "Fullscreen:";
	s_graphicsoptions.fs.generic.flags	  = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_graphicsoptions.fs.generic.x	      = 400;
	s_graphicsoptions.fs.generic.y	      = y;
	s_graphicsoptions.fs.itemnames	      = enabled_names;
	y += 18;

	// references/modifies "r_vertexLight"
	s_graphicsoptions.lighting.generic.type  = MTYPE_SPINCONTROL;
	s_graphicsoptions.lighting.generic.name	 = "Lighting:";
	s_graphicsoptions.lighting.generic.flags = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_graphicsoptions.lighting.generic.x	 = 400;
	s_graphicsoptions.lighting.generic.y	 = y;
	s_graphicsoptions.lighting.itemnames     = lighting_names;
	y += 18;
        
        // references/modifies "r_flares"
	s_graphicsoptions.flares.generic.type     = MTYPE_SPINCONTROL;
	s_graphicsoptions.flares.generic.name	  = "Lens Flares:";
	s_graphicsoptions.flares.generic.flags	  = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_graphicsoptions.flares.generic.x	      = 400;
	s_graphicsoptions.flares.generic.y	      = y;
	s_graphicsoptions.flares.itemnames	      = enabled_names;
	y += 18;
        
        // references/modifies "r_bloom"
	s_graphicsoptions.bloom.generic.type     = MTYPE_SPINCONTROL;
	s_graphicsoptions.bloom.generic.name	  = "Bloom:";
	s_graphicsoptions.bloom.generic.flags	  = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_graphicsoptions.bloom.generic.x	      = 400;
	s_graphicsoptions.bloom.generic.y	      = y;
    { static const char *unavailable[]={"Unavailable",NULL};
      s_graphicsoptions.bloom.itemnames=unavailable;
      s_graphicsoptions.bloom.generic.flags|=QMF_GRAYED; }
	y += 18;

	// references/modifies "r_lodBias" & "subdivisions"
	s_graphicsoptions.geometry.generic.type  = MTYPE_SLIDER;
	s_graphicsoptions.geometry.generic.name	 = "Model detail:";
	s_graphicsoptions.geometry.generic.flags = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_graphicsoptions.geometry.generic.x	 = 400;
	s_graphicsoptions.geometry.generic.y	 = y;
    s_graphicsoptions.geometry.minvalue=-3;s_graphicsoptions.geometry.maxvalue=2;
	y += 18;

	// references/modifies "r_picmip"
	s_graphicsoptions.tq.generic.type	= MTYPE_SLIDER;
	s_graphicsoptions.tq.generic.name	= "Picmip:";
	s_graphicsoptions.tq.generic.flags	= QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_graphicsoptions.tq.generic.x		= 400;
	s_graphicsoptions.tq.generic.y		= y;
	s_graphicsoptions.tq.minvalue       = 0;
	s_graphicsoptions.tq.maxvalue       = 16;
	s_graphicsoptions.tq.generic.callback = GraphicsOptions_TQEvent;
	y += 18;

	// references/modifies "r_textureBits"
	s_graphicsoptions.texturebits.generic.type  = MTYPE_SPINCONTROL;
	s_graphicsoptions.texturebits.generic.name	= "Texture depth:";
	s_graphicsoptions.texturebits.generic.flags	= QMF_PULSEIFFOCUS|QMF_SMALLFONT|QMF_OVA_CHOICE_BAR;
	s_graphicsoptions.texturebits.generic.x	    = 400;
	s_graphicsoptions.texturebits.generic.y	    = y;
	s_graphicsoptions.texturebits.itemnames     = tq_names;
	y += 18;

	// references/modifies "r_textureMode"
	s_graphicsoptions.filter.generic.type   = MTYPE_SPINCONTROL;
	s_graphicsoptions.filter.generic.name	= "Texture Filter:";
	s_graphicsoptions.filter.generic.flags	= QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_graphicsoptions.filter.generic.x	    = 400;
	s_graphicsoptions.filter.generic.y	    = y;
	s_graphicsoptions.filter.itemnames      = filter_names;
	y += 18;
        
        s_graphicsoptions.aniso.generic.type   = MTYPE_SPINCONTROL;
	s_graphicsoptions.aniso.generic.name	= "Anisotropy:";
	s_graphicsoptions.aniso.generic.flags	= QMF_PULSEIFFOCUS|QMF_SMALLFONT|QMF_OVA_CHOICE_BAR;
	s_graphicsoptions.aniso.generic.x	    = 400;
	s_graphicsoptions.aniso.generic.y	    = y;
	s_graphicsoptions.aniso.itemnames      = ovaAnisoNames;
	y += 36;

	s_graphicsoptions.driverinfo.generic.type     = MTYPE_PTEXT;
	s_graphicsoptions.driverinfo.generic.flags    = QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
	s_graphicsoptions.driverinfo.generic.callback = GraphicsOptions_Event;
	s_graphicsoptions.driverinfo.generic.id       = ID_DRIVERINFO;
	s_graphicsoptions.driverinfo.generic.x        = 320;
	s_graphicsoptions.driverinfo.generic.y        = 388;
	s_graphicsoptions.driverinfo.string           = "Driver Info";
	s_graphicsoptions.driverinfo.style            = UI_CENTER|UI_SMALLFONT;
	s_graphicsoptions.driverinfo.color            = color_red;
	y += 18;

    s_graphicsoptions.back.generic.type=MTYPE_PTEXT;
    s_graphicsoptions.back.generic.flags=QMF_PULSEIFFOCUS;
    s_graphicsoptions.back.generic.callback=GraphicsOptions_Event;
    s_graphicsoptions.back.generic.id=ID_BACK2;
    s_graphicsoptions.back.generic.x=320;s_graphicsoptions.back.generic.y=446;
    s_graphicsoptions.back.string="BACK";s_graphicsoptions.back.style=UI_CENTER;
    s_graphicsoptions.back.color=color_white;

    s_graphicsoptions.apply.generic.type=MTYPE_PTEXT;
    s_graphicsoptions.apply.generic.flags=QMF_PULSEIFFOCUS|QMF_HIDDEN|QMF_INACTIVE;
    s_graphicsoptions.apply.generic.callback=GraphicsOptions_ApplyChanges;
    s_graphicsoptions.apply.generic.x=320;s_graphicsoptions.apply.generic.y=416;
    s_graphicsoptions.apply.string="APPLY";s_graphicsoptions.apply.style=UI_CENTER;
    s_graphicsoptions.apply.color=color_white;

	GraphicsOptions_SetMenuItems();
	GraphicsOptions_GetInitialVideo();
    s_graphicsoptions.aa.generic.type=MTYPE_SPINCONTROL;
    s_graphicsoptions.aa.generic.name="AA:";
    s_graphicsoptions.aa.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT|QMF_OVA_CHOICE_BAR;
    s_graphicsoptions.aa.generic.x=400;s_graphicsoptions.aa.generic.y=324;
    s_graphicsoptions.aa.itemnames=ovaAANames;

    s_graphicsoptions.ssao.generic.type=MTYPE_SPINCONTROL;
    s_graphicsoptions.ssao.generic.name="SSAO:";
    s_graphicsoptions.ssao.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    s_graphicsoptions.ssao.generic.x=400;s_graphicsoptions.ssao.generic.y=342;
    s_graphicsoptions.ssao.itemnames=ovaSSAOAvailable ? ovaSSAONames : ovaSSAOUnavailable;

    s_graphicsoptions.fps.generic.type=MTYPE_SLIDER;
    s_graphicsoptions.fps.generic.name="FPS limit:";
    s_graphicsoptions.fps.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT|QMF_OVA_FPS_BAR;
    s_graphicsoptions.fps.generic.x=400;s_graphicsoptions.fps.generic.y=360;
    s_graphicsoptions.fps.minvalue=30;
    s_graphicsoptions.fps.maxvalue=OVA_FPS_SLIDER_MAX;
    s_graphicsoptions.frameWait.generic.type=MTYPE_SPINCONTROL;
    s_graphicsoptions.frameWait.generic.name="Frame wait:";
    s_graphicsoptions.frameWait.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    s_graphicsoptions.frameWait.itemnames=ovaFrameWaitNames;
    s_graphicsoptions.processPriority.generic.type=MTYPE_SPINCONTROL;
    s_graphicsoptions.processPriority.generic.name="Process priority:";
    s_graphicsoptions.processPriority.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    s_graphicsoptions.processPriority.itemnames=ovaPriorityNames;
    s_graphicsoptions.greyscale.generic.type=MTYPE_SPINCONTROL;
    s_graphicsoptions.greyscale.generic.name="Greyscale:";
    s_graphicsoptions.greyscale.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    s_graphicsoptions.greyscale.itemnames=ovaGreyscaleNames;
    s_graphicsoptions.arenaDisplays.generic.type=MTYPE_SPINCONTROL;
    s_graphicsoptions.arenaDisplays.generic.name="Arena displays:";
    s_graphicsoptions.arenaDisplays.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    s_graphicsoptions.arenaDisplays.itemnames=ovaArenaDisplayNames;
    {
        static const char *unavailable[] = { "Unavailable", NULL };
        const qboolean available = trap_Cvar_VariableValue("cl_ovaArenaReplaySupported") != 0;
        s_graphicsoptions.arenaHighlights.generic.type = MTYPE_SPINCONTROL;
        s_graphicsoptions.arenaHighlights.generic.name = "Arena highlight replays:";
        s_graphicsoptions.arenaHighlights.generic.flags = QMF_PULSEIFFOCUS | QMF_SMALLFONT;
        s_graphicsoptions.arenaHighlights.itemnames = available ? enabled_names : unavailable;
        if ( !available ) s_graphicsoptions.arenaHighlights.generic.flags |= QMF_GRAYED | QMF_INACTIVE;
    }
    s_graphicsoptions.trail.generic.type=MTYPE_SPINCONTROL;
    s_graphicsoptions.trail.generic.name="Trail:";
    s_graphicsoptions.trail.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    s_graphicsoptions.trail.generic.callback=GraphicsOptions_Event;
    s_graphicsoptions.trail.generic.id=ID_OVA_TRAIL;
    s_graphicsoptions.trail.itemnames=ovaMissileTrailNames;
    s_graphicsoptions.trailOpacity.generic.type=MTYPE_SLIDER;
    s_graphicsoptions.trailOpacity.generic.name="Opacity %:";
    s_graphicsoptions.trailOpacity.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    s_graphicsoptions.trailOpacity.generic.callback=GraphicsOptions_Event;
    s_graphicsoptions.trailOpacity.generic.id=ID_OVA_TRAIL_OPACITY;
    s_graphicsoptions.trailOpacity.minvalue=0;
    s_graphicsoptions.trailOpacity.maxvalue=100;
    OVA_UpdateTrailOpacity();
    s_graphicsoptions.lowLatency.generic.type=MTYPE_SPINCONTROL;
    s_graphicsoptions.lowLatency.generic.name="Low Latency:";
    s_graphicsoptions.lowLatency.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    s_graphicsoptions.lowLatency.itemnames=ovaLowLatencyNames;
    s_graphicsoptions.latencyStatus.generic.type=MTYPE_PTEXT;
    s_graphicsoptions.latencyStatus.generic.flags=QMF_GRAYED|QMF_NODEFAULTINIT;
    s_graphicsoptions.latencyStatus.generic.ownerdraw=OVA_LowLatencyStatusDraw;
    if(!ovaSSAOAvailable)s_graphicsoptions.ssao.generic.flags|=QMF_GRAYED;


	Menu_AddItem( &s_graphicsoptions.menu, ( void * ) &s_graphicsoptions.banner );
    {
        menucommon_s *items[MAX_MENUITEMS];int count=0,i,y=OVA_UI_ROW_Y;
        Menu_AddItem(&s_graphicsoptions.menu,&s_graphicsoptions.graphics);
        Menu_AddItem(&s_graphicsoptions.menu,&s_graphicsoptions.display);
        Menu_AddItem(&s_graphicsoptions.menu,&s_graphicsoptions.sound);
        Menu_AddItem(&s_graphicsoptions.menu,&s_graphicsoptions.network);
        s_graphicsoptions.banner.string=ovaDisplayPage?"DISPLAY":"GRAPHICS";
        s_graphicsoptions.graphics.generic.flags=QMF_RIGHT_JUSTIFY|QMF_SMALLFONT|(ovaDisplayPage?QMF_PULSEIFFOCUS:0);
        s_graphicsoptions.display.generic.flags=QMF_RIGHT_JUSTIFY|QMF_SMALLFONT|(ovaDisplayPage?0:QMF_PULSEIFFOCUS);
        if(ovaDisplayPage) {
            menuslider_s *sliders[3];
            /* Renderer is beside Graphics Effects, not duplicated in Display. */
            sliders[0]=&s_graphicsoptions.brightness;sliders[1]=&s_graphicsoptions.screensize;sliders[2]=&s_graphicsoptions.fov;
            for(i=0;i<3;i++) {sliders[i]->generic.type=MTYPE_SLIDER;sliders[i]->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;}
            sliders[0]->generic.name="Brightness:";sliders[0]->minvalue=5;sliders[0]->maxvalue=20;
            sliders[0]->curvalue=trap_Cvar_VariableValue("r_gamma")*10;
            sliders[1]->generic.name="Screen Size:";sliders[1]->minvalue=3;sliders[1]->maxvalue=10;
            sliders[1]->curvalue=trap_Cvar_VariableValue("cg_viewsize")/10;
            sliders[2]->generic.name="FOV:";sliders[2]->minvalue=60;sliders[2]->maxvalue=140;
            sliders[2]->curvalue=trap_Cvar_VariableValue("cg_fov");
            ovaInitialBrightness=sliders[0]->curvalue;ovaInitialScreenSize=sliders[1]->curvalue;ovaInitialFOV=sliders[2]->curvalue;
            items[count++]=&s_graphicsoptions.ratio.generic;items[count++]=&s_graphicsoptions.mode.generic;
            items[count++]=&s_graphicsoptions.refresh.generic;items[count++]=&s_graphicsoptions.fs.generic;
            for(i=0;i<3;i++)items[count++]=&sliders[i]->generic;
            sliders[0]=&s_graphicsoptions.consoleHeight;sliders[1]=&s_graphicsoptions.consoleOpacity;
            sliders[2]=&s_graphicsoptions.consoleScale;
            for(i=0;i<3;i++) {
                sliders[i]->generic.type=MTYPE_SLIDER;sliders[i]->generic.id=ID_CONHEIGHT+i;
                sliders[i]->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
                sliders[i]->generic.callback=GraphicsOptions_Event;
                sliders[i]->minvalue=i?0:10;sliders[i]->maxvalue=100;
                sliders[i]->curvalue=Com_Clamp(sliders[i]->minvalue,100,100*trap_Cvar_VariableValue(i?"con_opacity":"con_height"));
                sliders[i]->generic.name=i?"Console Opacity:":"Console Height:";
                if(i==2) {
                    sliders[i]->generic.name="Console Scale:";
                    sliders[i]->minvalue=9;sliders[i]->maxvalue=64;
                    sliders[i]->curvalue=Com_Clamp(9,64,8*trap_Cvar_VariableValue("con_scale"));
                }
                items[count++]=&sliders[i]->generic;
            }
        } else {
            OVA_RendererSelectorInit();
            items[count++]=&s_graphicsoptions.tq.generic;items[count++]=&s_graphicsoptions.geometry.generic;
            items[count++]=&s_graphicsoptions.lighting.generic;items[count++]=&s_graphicsoptions.texturebits.generic;
            items[count++]=&s_graphicsoptions.filter.generic;items[count++]=&s_graphicsoptions.aniso.generic;
            items[count++]=&s_graphicsoptions.flares.generic;items[count++]=&s_graphicsoptions.aa.generic;
            items[count++]=&s_graphicsoptions.ssao.generic;items[count++]=&s_graphicsoptions.greyscale.generic;
            items[count++]=&s_graphicsoptions.fps.generic;
            items[count++]=&s_graphicsoptions.frameWait.generic;
            if (ovaPrioritySupported) items[count++]=&s_graphicsoptions.processPriority.generic;
            items[count++]=&s_graphicsoptions.lowLatency.generic;
            items[count++]=&s_graphicsoptions.latencyStatus.generic;
            items[count++]=&s_graphicsoptions.arenaDisplays.generic;
            items[count++]=&s_graphicsoptions.arenaHighlights.generic;
            items[count++]=&s_graphicsoptions.trail.generic;
            items[count++]=&s_graphicsoptions.trailOpacity.generic;
        }
        for(i=0;i<count;i++) {items[i]->x=380;items[i]->y=y;y+=OVA_UI_ROW_STEP;Menu_AddItem(&s_graphicsoptions.menu,items[i]);}
    }

    OVA_VideoCatalogInit();
	Menu_AddItem( &s_graphicsoptions.menu, ( void * ) &s_graphicsoptions.apply );
	Menu_AddItem( &s_graphicsoptions.menu, ( void * ) &s_graphicsoptions.back );
    OVA_InitVideoDefaults();


	if ( uis.glconfig.driverType == GLDRV_ICD &&
		 uis.glconfig.hardwareType == GLHW_3DFX_2D3D )
	{
		s_graphicsoptions.driver.generic.flags |= QMF_HIDDEN|QMF_INACTIVE;
	}
}


/*
=================
GraphicsOptions_Cache
=================
*/
void GraphicsOptions_Cache( void ) {
	trap_R_RegisterShaderNoMip( GRAPHICSOPTIONS_FRAMEL );
	trap_R_RegisterShaderNoMip( GRAPHICSOPTIONS_FRAMER );
	trap_R_RegisterShaderNoMip( GRAPHICSOPTIONS_BACK0 );
	trap_R_RegisterShaderNoMip( GRAPHICSOPTIONS_BACK1 );
	trap_R_RegisterShaderNoMip( GRAPHICSOPTIONS_ACCEPT0 );
	trap_R_RegisterShaderNoMip( GRAPHICSOPTIONS_ACCEPT1 );
}


/*
=================
UI_GraphicsOptionsMenu
=================
*/
void UI_GraphicsOptionsMenu(void) {
    ovaDisplayPage=qfalse;GraphicsOptions_MenuInit();UI_PushMenu(&s_graphicsoptions.menu);
    Menu_SetCursorToItem(&s_graphicsoptions.menu,&ovaGraphicsTabs[ovaGraphicsSection]);
}
void UI_OVAGraphicsSection(int section) {
    ovaGraphicsSection=(int)Com_Clamp(0,OVA_GRAPHICS_SECTIONS-1,section);
    UI_GraphicsOptionsMenu();
}
void UI_OVADisplayOptionsMenu(void) {
    ovaDisplayPage=qtrue;GraphicsOptions_MenuInit();UI_PushMenu(&s_graphicsoptions.menu);
    Menu_SetCursorToItem(&s_graphicsoptions.menu,&s_graphicsoptions.mode);
}
