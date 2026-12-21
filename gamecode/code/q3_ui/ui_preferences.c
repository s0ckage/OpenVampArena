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

GAME OPTIONS MENU

=======================================================================
*/


#include "ui_local.h"
#include "../../../code/qcommon/ova_download_flags.h"
#include "ova_phasea_crosshair_scale.h"
#include "ova_beta090_damage_plum_selection.h"
#include "../cgame/ova_runtime119_live_gore_settings.h"


#define ART_FRAMEL				"menu/art_blueish/frame2_l"
#define ART_FRAMER				"menu/art_blueish/frame1_r"
#define ART_BACK0				"menu/art_blueish/back_0"
#define ART_BACK1				"menu/art_blueish/back_1"

#define PREFERENCES_X_POS		360

#define ID_CROSSHAIR			127
#define ID_SIMPLEITEMS			128
#define ID_LAGOMETER 129
#define ID_FPS_DISPLAY 166
#define ID_LATENCY_STATS 2391
#define ID_WALLSPARKDENSITY 167
#define ID_GIBQUANTITY 168
#define ID_EFFECTOPACITY 169
#define ID_EJECTINGBRASS		130
#define ID_WALLMARKS			131
#define ID_DYNAMICLIGHTS		132
#define ID_IDENTIFYTARGET		133
#define ID_SYNCEVERYFRAME		134
#define ID_FORCEMODEL			135
#define ID_DRAWTEAMOVERLAY		136
#define ID_ALLOWDOWNLOAD			137
#define ID_PACKET_DUP 2330
#define ID_BACK					138
#define ID_PREFERENCESACCEPT 2000
#define ID_PREFERENCESPAGE 147
#define ID_PREFERENCESPREVIOUS 149
#define ID_TEAMPOI 148
#define ID_MAPAMBIENCE 150
#define ID_DAMAGENUMBERS 151
#define ID_WEAPONDISPLAY 152
#define ID_GUNX 153
#define ID_GUNY 154
#define ID_GUNZ 155
#define ID_WETBLOOD 2332
#define ID_WEAPONBLOOD 2331
#define ID_BLOODDECALS 156
#define ID_PLAYERSHADOWS 157
#define ID_HUDHEAD 158
#define ID_SCOREHEAD 159
#define ID_AUTODEMO 160
#define ID_ENDSHOT 161
#define ID_REPLAYDOWNLOAD 2351
#define ID_RACEGHOST 2352
#define ID_MUZZLEFLASH 162
#define ID_GIBSTYLE 163
#define ID_HUDAWARDS 164
#define ID_PLAYERAWARDS 165
#define PREFERENCES_PAGE_ROWS 9
#define ID_PREFERENCESSECTION 2010
//Elimination
#define ID_WEAPONBAR                    139
#define ID_COLORRED             141
#define ID_COLORGREEN           142
#define ID_COLORBLUE            143
#define ID_CROSSHAIRHEALTH      144
#define ID_CHATBEEP             145
#define ID_TEAMCHATBEEP         146
#define ID_CONSOLE_CHAT         2320
#define ID_HUD_EDITOR           2321
#define ID_WEAPON_ASSETS_MENU   2322
#define ID_HIT_COLOR            2324
#define ID_HIT_DURATION         2325
#define ID_INCOMING_DAMAGE     2326
#define ID_GIBBING             2327
#define ID_HIT_BLOOD           2328
#define ID_BLOOD_PARTICLES      2329

#undef NUM_CROSSHAIRS
#define NUM_CROSSHAIRS 65 /* 095 visible choices; internal asset IDs stay stable. */


static const char *packetDupChoices[] = { "0", "1", "2", "3", "4", "5", NULL };

typedef struct {
	menuframework_s		menu;

	menutext_s			banner;
	menubitmap_s		framel;
	menubitmap_s		framer;

	menulist_s			crosshair;
        menuradiobutton_s	crosshairHealth;

        //Crosshair colors:
        menulist_s              crosshairColorRed;
        menuslider_s            crosshairColorGreen;
        menuslider_s            crosshairColorBlue;
        menulist_s              hitColor;
        menuslider_s            hitDuration;

	menuradiobutton_s	simpleitems;
        menuradiobutton_s	alwaysweaponbar;
	menuradiobutton_s	brass;
	menuradiobutton_s	wallmarks;
	menuradiobutton_s	dynamiclights;
    menulist_s identifytarget,lagometer,fpsDisplay,latencyStats,incomingDamage;
	menuradiobutton_s	synceveryframe;
	menuradiobutton_s	forcemodel;
	menulist_s			drawteamoverlay;
    menulist_s packetDup;
	menuradiobutton_s	allowdownload;
	menuradiobutton_s	consoleChat;
        menuradiobutton_s       chatbeep;
        menuradiobutton_s       teamchatbeep;
    menutext_s back,pageButton,previousButton,accept,hudEditor,weaponAssets,sections[4];
    qboolean assetUnavailable;
    menuradiobutton_s teamPOI,mapAmbience,damageNumbers,damageWeapon[8];
    menulist_s damageColors, healthFeedbackColor[2];
    menulist_s healthFeedback[2];
    menuslider_s healthFeedbackSliders[2][4];
    menulist_s weaponDisplay,playerShadows,headAnimation[2],gibStyle;
    menuradiobutton_s gibbing,hitBlood,bloodDecals,weaponBlood,bloodMaterials,endShot,muzzleFlash,awards[2];
    menuradiobutton_s autoRecording,replayDownload,raceGhost;
    menuslider_s gunPosition[3];
    menulist_s cosmeticDensity[2];
    menuslider_s effectOpacity[4];
    menuslider_s bloodParticles;
    int page,firstControl,controlCount;
    int crosshairOptions[NUM_CROSSHAIRS];

	qhandle_t			crosshairShader[NUM_CROSSHAIRS];
    qboolean crosshairRegistered[NUM_CROSSHAIRS];
    qhandle_t crosshairOutlineShader[NUM_CROSSHAIRS];
} preferences_t;

static preferences_t s_preferences;
#include "../qcommon/ova_runtime119_player_palette.h"
#include "ova_damage_options.inc"
static const char *ovaEffectOpacityCvars[]={"cg_explosionOpacity","cg_railOpacity","cg_plasmaOpacity","cg_lightningOpacity"};
#define OVA_BLOOD_PARTICLE_CVAR(id,name,value,lo,hi) static const char *const bloodParticleCvar = #name; \
    static const char *const bloodParticleDefault = #value; enum { BLOOD_PARTICLE_MIN = lo, BLOOD_PARTICLE_MAX = hi };
OVA_GORE_BLOOD_PARTICLE_SETTING(OVA_BLOOD_PARTICLE_CVAR)
#undef OVA_BLOOD_PARTICLE_CVAR
static const char *ovaHeadLabelModes[]={"Off","Visible","Crosshair Only",NULL};
static const char *ovaLagometerModes[]={"Off","Graph","Graph + Ping",NULL};
static const char *ovaStatsModes[]={"Off","On",NULL};
static const char *ovaFPSDisplayModes[]={"Off","Top Right","Lagometer","Bottom Right",NULL};
static const char *ovaHeadAnimationNames[]={"Static","Animated",NULL};
static const char *ovaPlayerShadowNames[]={"Off","Blob","Stencil","Projected",NULL};
static const char *ovaPlayerShadowLimitedNames[]={"Off","Blob (server)",NULL};
static const char *ovaPlayerShadowGl2Names[]={"Off","Blob","Stencil n/a","Projected",NULL};

static const char *ovaWeaponDisplayNames[]={"Hidden","Animated","Static","Transparent Static",NULL};

#define OVA_CrosshairPaletteRGB OVA_PaletteRGB
#define OVA_CH_LABEL(label,name,effect,legacy,h,s) label,
static const char *ovaCrosshairColors[]={OVA_PALETTE_ROWS(OVA_CH_LABEL) NULL};
static const char *ovaHitColors[]={"Off",OVA_PALETTE_ROWS(OVA_CH_LABEL) NULL};
#undef OVA_CH_LABEL
static const char *teamoverlay_names[] =
{
	"off",
	"upper right",
	"lower right",
	"lower left",
	"Below scores",
	NULL
};

/* Menu numbering is independent of archived CGAME/script IDs. */
static int OVA095_CrosshairAsset(int index) {return index<=0?66:(int)Com_Clamp(1,64,index);}

static qhandle_t Preferences_RegisterCrosshair(int index) {
    if (!s_preferences.crosshairRegistered[index]) {
        int asset = OVA095_CrosshairAsset(index);
        s_preferences.crosshairShader[index] = trap_R_RegisterShaderNoMip(va("gfx/2d/crosshairs/crosshair%d", asset));
        if (s_preferences.crosshairShader[index]) {
            s_preferences.crosshairOutlineShader[index] = trap_R_RegisterShaderNoMip(va("gfx/2d/crosshairs/crosshair%d_outline", asset));
        }
        s_preferences.crosshairRegistered[index] = qtrue;
    }
    return s_preferences.crosshairShader[index];
}
static int OVA095_CrosshairMenu(int asset) {
    if(asset==66 || asset<=0)return 0;
    return asset==65?1:(int)Com_Clamp(1,64,asset);
}

static void Preferences_SetMenuItems( void ) {
    s_preferences.teamPOI.curvalue=trap_Cvar_VariableValue("cg_friendHudMarker")!=0;
    {
        const int current=OVA095_CrosshairMenu((int)trap_Cvar_VariableValue("cg_drawCrosshair"));
        int i;
        for(i=0;i<s_preferences.crosshair.numitems;i++) {
            if(s_preferences.crosshairOptions[i]==current) {
                s_preferences.crosshair.curvalue=i;
                break;
            }
        }
    }
        s_preferences.crosshairHealth.curvalue          = trap_Cvar_VariableValue( "cg_crosshairHealth") != 0;
        {int i;float best=100,dist;vec3_t rgb,chosen;
         chosen[0]=trap_Cvar_VariableValue("cg_crosshairColorRed");
         chosen[1]=trap_Cvar_VariableValue("cg_crosshairColorGreen");
         chosen[2]=trap_Cvar_VariableValue("cg_crosshairColorBlue");
         for(i=0;i<8;i++){OVA_CrosshairPaletteRGB(i,rgb);dist=(rgb[0]-chosen[0])*(rgb[0]-chosen[0])+(rgb[1]-chosen[1])*(rgb[1]-chosen[1])+(rgb[2]-chosen[2])*(rgb[2]-chosen[2]);
          if(dist<best){best=dist;s_preferences.crosshairColorRed.curvalue=i;}}
        }
        s_preferences.crosshairColorGreen.curvalue=Com_Clamp(8,128,trap_Cvar_VariableValue("cg_crosshairSize"));
        s_preferences.crosshairColorBlue.curvalue=100*Com_Clamp(0,1,trap_Cvar_VariableValue("cg_crosshairAlpha"));
        if (trap_Cvar_VariableValue("cg_crosshairHit")) {
            int i, best = 0;
            float bestDistance = 4.0f;
            vec3_t current = { 1, 0, 0 };
            char token[64];
            trap_Cvar_VariableStringBuffer("cg_crosshairHitColor", token, sizeof(token));
            OVA_ColorFromToken(token, qfalse, current);
            for (i = 0; i < OVA_PALETTE_COUNT; ++i) {
                vec3_t rgb, difference;
                float distance;
                OVA_PaletteRGB(i, rgb);
                VectorSubtract(rgb, current, difference);
                distance = DotProduct(difference, difference);
                if (distance < bestDistance) {
                    bestDistance = distance;
                    best = i;
                }
            }
            s_preferences.hitColor.curvalue = best + 1;
        }
        s_preferences.hitDuration.curvalue = (int)Com_Clamp(
            0, OVA_CROSSHAIR_HIT_MAX_MS, trap_Cvar_VariableValue("cg_crosshairHitTime"));

	s_preferences.simpleitems.curvalue		= trap_Cvar_VariableValue( "cg_simpleItems" ) != 0;
        s_preferences.alwaysweaponbar.curvalue		= trap_Cvar_VariableValue( "cg_alwaysWeaponBar" ) != 0;
	s_preferences.brass.curvalue			= trap_Cvar_VariableValue( "cg_brassTime" ) != 0;
	s_preferences.wallmarks.curvalue		= trap_Cvar_VariableValue( "cg_marks" ) != 0;
    s_preferences.identifytarget.curvalue=(int)Com_Clamp(0,2,trap_Cvar_VariableValue("cg_drawCrosshairNames"));
    s_preferences.lagometer.curvalue=(int)Com_Clamp(0,2,trap_Cvar_VariableValue("cg_lagometer"));
    s_preferences.latencyStats.curvalue=trap_Cvar_VariableValue("r_latencyStats")>0;
    s_preferences.fpsDisplay.curvalue=(int)Com_Clamp(0,3,trap_Cvar_VariableValue("cg_drawFPS"));
    s_preferences.incomingDamage.curvalue=(int)Com_Clamp(0,3,trap_Cvar_VariableValue("cg_hudDamageIndicator"));
	s_preferences.dynamiclights.curvalue	= trap_Cvar_VariableValue( "r_dynamiclight" ) != 0;
	s_preferences.synceveryframe.curvalue	= trap_Cvar_VariableValue( "r_finish" ) != 0;
	s_preferences.forcemodel.curvalue		= trap_Cvar_VariableValue( "cg_forcemodel" ) != 0;
	s_preferences.drawteamoverlay.curvalue	= Com_Clamp( 0, 4, trap_Cvar_VariableValue( "cg_drawTeamOverlay" ) );
    s_preferences.packetDup.curvalue = Com_Clamp(0, 5, trap_Cvar_VariableValue("cl_packetdup"));
	s_preferences.allowdownload.curvalue	= ((int)trap_Cvar_VariableValue( "cl_allowDownload" ) & DLF_ENABLE) != 0;
	s_preferences.consoleChat.curvalue = trap_Cvar_VariableValue( "con_chat" ) != 0;
        s_preferences.chatbeep.curvalue         = trap_Cvar_VariableValue( "cg_chatBeep" ) != 0;
        s_preferences.teamchatbeep.curvalue     = trap_Cvar_VariableValue( "cg_teamChatBeep" ) != 0;
}



/* Keep the original control order, values and immediate callbacks. Only the
 * visible window changes; inactive health-color sliders remain inactive. */
static int Preferences_ControlCategory(menucommon_s *item) {
    if((item->id>=2100 && item->id<=2108) ||
       (item->id>=ID_HEALTH_FEEDBACK && item->id<ID_HEALTH_FEEDBACK_END))return 1;
    switch(item->id) {
    case ID_CROSSHAIR:case ID_COLORRED:case ID_COLORGREEN:case ID_COLORBLUE:
    case ID_HIT_COLOR:case ID_HIT_DURATION:return 0;
    case ID_IDENTIFYTARGET:case ID_LAGOMETER:case ID_FPS_DISPLAY:case ID_LATENCY_STATS:case ID_INCOMING_DAMAGE:return 1;
    case ID_SIMPLEITEMS:case ID_WEAPONBAR:case ID_FORCEMODEL:case ID_DRAWTEAMOVERLAY:
    case ID_TEAMPOI:case ID_DAMAGENUMBERS:case ID_HUDHEAD:case ID_SCOREHEAD:case ID_HUDAWARDS:case ID_PLAYERAWARDS:return 1;
    case ID_WALLMARKS:case ID_EJECTINGBRASS:case ID_DYNAMICLIGHTS:
    case ID_EFFECTOPACITY:case ID_EFFECTOPACITY+1:case ID_EFFECTOPACITY+2:case ID_EFFECTOPACITY+3:
    case ID_WALLSPARKDENSITY:case ID_GIBQUANTITY:case ID_BLOOD_PARTICLES:
    case ID_WETBLOOD:case ID_WEAPONBLOOD:case ID_BLOODDECALS:case ID_PLAYERSHADOWS:case ID_MUZZLEFLASH:case ID_GIBSTYLE:case ID_GIBBING:case ID_HIT_BLOOD:return 2;
    case ID_MAPAMBIENCE:case ID_TEAMCHATBEEP:case ID_CHATBEEP:return 4;
    default:return 3;
    }
}
/* page remains an internal category index for existing console entry points. */
static int Preferences_GroupFirstPage(int group) {return group;}
static int Preferences_PageCount(void) {return 4;}
static int Preferences_ActiveGroup(void) {return (int)Com_Clamp(0,3,s_preferences.page);}
static void Preferences_DrawCrosshairPreview(void);
static void Preferences_UpdatePage(void) {
    menucommon_s *rows[MAX_MENUITEMS];int i,count=0,group=Preferences_ActiveGroup();
    for(i=0;i<s_preferences.controlCount;i++) {
        menucommon_s *item=s_preferences.menu.items[i+s_preferences.firstControl];
        item->flags&=~(QMF_HIDDEN|QMF_INACTIVE|QMF_HASMOUSEFOCUS);
        item->flags|=QMF_NODEFAULTINIT;
        item->left=group?OVA_UI_CONTENT_LEFT:227;item->right=OVA_UI_RIGHT;
        item->x=item->type==MTYPE_ACTION ? item->left+4 : (int)UI_OVAOptionArrowX(item,-1);
        if(Preferences_ControlCategory(item)!=group)item->flags|=QMF_HIDDEN|QMF_INACTIVE;
        else rows[count++]=item;
    }
    for(i=0;i<4;i++) {
        s_preferences.sections[i].generic.flags&=~QMF_HIGHLIGHT;
        if(i==group)s_preferences.sections[i].generic.flags|=QMF_HIGHLIGHT;
    }
    s_preferences.previousButton.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    s_preferences.pageButton.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    {
        uiClientState_t state;
        trap_GetClientState(&state);
        s_preferences.hudEditor.generic.flags &= ~(QMF_HIDDEN | QMF_INACTIVE | QMF_GRAYED);
        if (state.connState!=CA_ACTIVE && state.connState!=CA_DISCONNECTED)
            s_preferences.hudEditor.generic.flags |= QMF_GRAYED;
    }
    UI_OVAScrollConfigure(&s_preferences.menu,rows,count,174,394,24);
}
void UI_OVAAssetUnavailable(void) {
    s_preferences.assetUnavailable = qtrue;
}

static void Preferences_MenuDraw(void) {
    Menu_Draw(&s_preferences.menu);
    if(Preferences_ActiveGroup()==0)Preferences_DrawCrosshairPreview();
    {
        static const ovaSettingHelp_t help[]={
            {ID_CROSSHAIR,"Select a crosshair. The menu number can differ from the asset ID.","cg_drawCrosshair","asset ID"},
            {ID_COLORRED,"Choose the crosshair color.","cg_crosshairColorRed / Green / Blue","each 0 to 1"},
            {ID_COLORGREEN,"Set the crosshair size.","cg_crosshairSize",NULL},
            {ID_COLORBLUE,"Set the crosshair opacity.","cg_crosshairAlpha","0 to 1"},
            {ID_HIT_COLOR,"Flash the crosshair when you hit an opponent.","cg_crosshairHit / cg_crosshairHitColor","Off / palette"},
            {ID_HIT_DURATION,"Set how long the hit flash stays visible.","cg_crosshairHitTime","milliseconds"},
            {ID_SIMPLEITEMS,"Show pickups as icons.","cg_simpleItems",NULL},
            {ID_IDENTIFYTARGET,"Show the names above players.","cg_drawCrosshairNames",NULL},
            {ID_LAGOMETER,"Show the connection and packet timing graph.","cg_lagometer",NULL},
            {ID_LATENCY_STATS,"Show Vulkan driver latency when available.","r_latencyStats",NULL},
            {ID_FPS_DISPLAY,"Show frame rate on screen.","cg_drawFPS",NULL},
            {ID_INCOMING_DAMAGE,"Show where incoming hits came from.","cg_hudDamageIndicator",NULL},
            {ID_TEAMPOI,"Show a HUD marker for teammates.","cg_friendHudMarker",NULL},
            {ID_DAMAGENUMBERS,"Show hit damage for the enabled weapons.","cg_damagePlums","0 / weapon list"},
            {ID_WEAPONBAR,"Keep the weapon bar visible.","cg_alwaysWeaponBar",NULL},
            {ID_DRAWTEAMOVERLAY,"Show teammates' status and position.","cg_drawTeamOverlay",NULL},
            {ID_HUDHEAD,"Animate the portrait on the HUD.","cg_hudHeadAnimation",NULL},
            {ID_SCOREHEAD,"Animate portraits on the scoreboard.","cg_scoreboardHeadAnimation",NULL},
            {ID_HUDAWARDS,"Show your medals on the HUD.","cg_drawRewards",NULL},
            {ID_PLAYERAWARDS,"Show medals above players.","cg_drawPlayerAwards",NULL},
            {ID_WALLMARKS,"Show impact marks on walls and floors.","cg_marks",NULL},
            {ID_DYNAMICLIGHTS,"Let moving lights illuminate nearby surfaces.","r_dynamiclight",NULL},
            {ID_EJECTINGBRASS,"Show ejected shell casings.","cg_brassTime","0 / duration in ms"},
            {ID_MUZZLEFLASH,"Show the flash when a weapon fires.","cg_muzzleFlash",NULL},
            {ID_WETBLOOD,"Add relief and wet highlights to splashes in Vulkan.","cg_bloodMaterials",NULL},
            {ID_WEAPONBLOOD,"Show blood on blades and nearby weapons.","cg_weaponBlood",NULL},
            {ID_BLOODDECALS,"Show blood stains on surfaces.","cg_bloodDecals",NULL},
            {ID_HIT_BLOOD,"Show blood effects when players take damage.","cg_hitBlood",NULL},
            {ID_GIBBING,"Show gibs when a player is gibbed.","cg_gibs",NULL},
            {ID_GIBSTYLE,"Choose the gib appearance.","cg_gibStyle",NULL},
            {ID_WALLSPARKDENSITY,"Set the number of sparks at wall impacts.","cg_wallSparkDensity",NULL},
            {ID_GIBQUANTITY,"Set the amount of gibs.","cg_gibQuantity",NULL},
            {ID_PLAYERSHADOWS,"Choose how player shadows are drawn.","cg_shadows",NULL},
            {ID_MAPAMBIENCE,"Play ambient sounds from the map.","s_ambient",NULL},
            {ID_ALLOWDOWNLOAD,"Allow required server assets to download.","cl_allowDownload","flags"},
            {ID_PACKET_DUP,"Include earlier movement commands to recover from packet loss.","cl_packetdup","0 to 5"},
            {ID_CONSOLE_CHAT,"Show chat in the game console.","con_chat",NULL},
            {ID_WEAPONDISPLAY,"Choose how the first-person weapon is drawn.","cg_drawGun","0 to 3"},
            {ID_GUNX,"Move the view weapon forward or back.","cg_gunX",NULL},
            {ID_GUNY,"Move the view weapon sideways.","cg_gunY",NULL},
            {ID_GUNZ,"Move the view weapon up or down.","cg_gunZ",NULL},
            {ID_AUTODEMO,"Record your view on this computer.","cl_autoRecordDemo",NULL},
            {ID_REPLAYDOWNLOAD,"Save a finished replay from a supporting server.","cl_replayAutoDownload",NULL},
            {ID_RACEGHOST,"Show your best run as a ghost during Race.","cg_raceGhost",NULL},
            {ID_ENDSHOT,"Save a screenshot of the final scoreboard.","cl_autoEndScoreboardShot",NULL}
        };
        const menucommon_s *item=Menu_ItemAtCursor(&s_preferences.menu);
        int i;
        for(i=0;i<4;i++)if(item==&s_preferences.effectOpacity[i].generic) {
            UI_OVADrawSettingHelp(item,"Set how visible this effect is.",ovaEffectOpacityCvars[i],NULL);
            return;
        }
        if(item==&s_preferences.bloodParticles.generic) {
            UI_OVADrawSettingHelp(item,"Set how much blood spray hits produce.",bloodParticleCvar,NULL);
            return;
        }
        for(i=0;i<8;i++)if(item==&s_preferences.damageWeapon[i].generic) {
            UI_OVADrawSettingHelp(item,"Show hit damage for this weapon.","cg_damagePlums","Off / On");
            return;
        }
        UI_OVAMenuSettingHelp(&s_preferences.menu,help,(int)(sizeof(help)/sizeof(help[0])));
    }
}

/* GL2's existing RB_ShadowFinish is not implemented. Keep a legacy saved2
 * visibly unavailable, never rewrite it merely on open; selection skips it. */
static qboolean Preferences_StencilAvailable(void) {
    char renderer[32];
    trap_Cvar_VariableStringBuffer("cl_rendererActive",renderer,sizeof(renderer));
    return uis.glconfig.stencilBits>0 && Q_stricmp(renderer,"opengl2")!=0;
}
static void Preferences_Event( void* ptr, int notification ) {
	if( notification != QM_ACTIVATED ) {
		return;
	}

    if(((menucommon_s*)ptr)->id>=ID_PREFERENCESSECTION && ((menucommon_s*)ptr)->id<ID_PREFERENCESSECTION+4) {
        s_preferences.page=Preferences_GroupFirstPage(((menucommon_s*)ptr)->id-ID_PREFERENCESSECTION);
        Preferences_UpdatePage();return;
    }
    if(OVA_DamageOptionEvent(ptr,notification))return;
    switch( ((menucommon_s*)ptr)->id ) {
    case ID_HUD_EDITOR: {
        uiClientState_t state;
        trap_GetClientState(&state);
        if (state.connState==CA_ACTIVE) {
            UI_ForceMenuOff();
            trap_Cmd_ExecuteText(EXEC_APPEND,"hudedit\n");
        } else if (state.connState==CA_DISCONNECTED) {
            trap_Cvar_Register(NULL,"cg_hudEditOnStart","0",CVAR_TEMP);
            trap_Cvar_Set("cg_hudEditOnStart","1");
            UI_ForceMenuOff();
            trap_Cmd_ExecuteText(EXEC_APPEND,"map ova_hud_preview\n");
        }
        break;
    }
    case ID_PREFERENCESACCEPT:
        UI_OVAAssetSetupMenu();
        break;
    case ID_WEAPON_ASSETS_MENU:
        UI_WeaponAssetsMenu();
        break;
    case ID_WEAPONDISPLAY:
        trap_Cvar_SetValue("cg_drawGun",s_preferences.weaponDisplay.curvalue);break;
    case ID_GUNX:case ID_GUNY:case ID_GUNZ:
        {int axis=((menucommon_s*)ptr)->id-ID_GUNX;
         trap_Cvar_SetValue(axis==0?"cg_gunX":axis==1?"cg_gunY":"cg_gunZ",s_preferences.gunPosition[axis].curvalue);}
        break;
    case ID_DAMAGENUMBERS:
        trap_Cvar_Set("cg_damagePlums",s_preferences.damageNumbers.curvalue?"GG MG SG GL RL LG RG PG":"0");OVA_SyncDamageOptions();return;
    case ID_AUTODEMO:
        trap_Cvar_SetValue("cg_autorecord",0);
        trap_Cvar_SetValue("cl_autoRecordDemo",s_preferences.autoRecording.curvalue!=0);
        break;
    case ID_REPLAYDOWNLOAD:
        trap_Cvar_SetValue("cl_replayAutoDownload",s_preferences.replayDownload.curvalue!=0);
        break;
    case ID_RACEGHOST:
        trap_Cvar_SetValue("cg_raceGhost",s_preferences.raceGhost.curvalue!=0);
        break;
    case ID_ENDSHOT:
        trap_Cvar_SetValue("cl_autoEndScoreboardShot",s_preferences.endShot.curvalue!=0);
        break;
    case ID_HUDAWARDS:case ID_PLAYERAWARDS:
        {int role=((menucommon_s*)ptr)->id-ID_HUDAWARDS;trap_Cvar_SetValue(role?"cg_drawPlayerAwards":"cg_drawRewards",s_preferences.awards[role].curvalue!=0);}break;
    case ID_HUDHEAD:case ID_SCOREHEAD:
        {int role=((menucommon_s*)ptr)->id-ID_HUDHEAD;
         trap_Cvar_SetValue(role?"cg_scoreboardHeadAnimation":"cg_hudHeadAnimation",s_preferences.headAnimation[role].curvalue);}
        break;
    case ID_WALLSPARKDENSITY:case ID_GIBQUANTITY:
        {int kind=((menucommon_s*)ptr)->id-ID_WALLSPARKDENSITY;
         trap_Cvar_SetValue(kind?"cg_gibQuantity":"cg_wallSparkDensity",s_preferences.cosmeticDensity[kind].curvalue);}break;
    case ID_EFFECTOPACITY:case ID_EFFECTOPACITY+1:case ID_EFFECTOPACITY+2:case ID_EFFECTOPACITY+3:
        {int kind=((menucommon_s*)ptr)->id-ID_EFFECTOPACITY;
         trap_Cvar_SetValue(ovaEffectOpacityCvars[kind],s_preferences.effectOpacity[kind].curvalue);}break;
    case ID_HIT_BLOOD:
        trap_Cvar_SetValue("cg_hitBlood",s_preferences.hitBlood.curvalue!=0);break;
    case ID_BLOOD_PARTICLES:
        trap_Cvar_SetValue(bloodParticleCvar, (int)s_preferences.bloodParticles.curvalue);
        break;
    case ID_GIBBING:
        trap_Cvar_SetValue("cg_gibs",s_preferences.gibbing.curvalue!=0);break;
    case ID_GIBSTYLE:
        trap_Cvar_SetValue("cg_gibStyle",s_preferences.gibStyle.curvalue);break;
    case ID_WETBLOOD:trap_Cvar_SetValue("cg_bloodMaterials",s_preferences.bloodMaterials.curvalue!=0);break;
    case ID_WEAPONBLOOD:trap_Cvar_SetValue("cg_weaponBlood",s_preferences.weaponBlood.curvalue!=0);break;
    case ID_BLOODDECALS:
        trap_Cvar_SetValue("cg_bloodDecals",s_preferences.bloodDecals.curvalue!=0);break;
    case ID_PLAYERSHADOWS:
        if(s_preferences.playerShadows.curvalue==2 && !Preferences_StencilAvailable()) {
            int previous=(int)trap_Cvar_VariableValue("cg_shadows");
            s_preferences.playerShadows.curvalue=previous>2?1:3;
        }
        trap_Cvar_SetValue("cg_shadows",s_preferences.playerShadows.curvalue);break;
    case ID_MAPAMBIENCE:
        trap_Cvar_SetValue("s_ambient",s_preferences.mapAmbience.curvalue!=0);break;
    case ID_TEAMPOI:
        trap_Cvar_SetValue("cg_friendHudMarker",s_preferences.teamPOI.curvalue);break;
    case ID_PREFERENCESPREVIOUS:
        if(s_preferences.page>Preferences_GroupFirstPage(Preferences_ActiveGroup()))s_preferences.page--;
        Preferences_UpdatePage();break;
    case ID_PREFERENCESPAGE:
        if(s_preferences.page+1<Preferences_GroupFirstPage(Preferences_ActiveGroup()+1))s_preferences.page++;
        Preferences_UpdatePage();
        break;
	case ID_CROSSHAIR: {
		const int choice=s_preferences.crosshairOptions[s_preferences.crosshair.curvalue];
		trap_Cvar_SetValue("cg_drawCrosshair",OVA095_CrosshairAsset(choice));
		break;
	}

        case ID_COLORRED:
            {vec3_t rgb;OVA_CrosshairPaletteRGB(s_preferences.crosshairColorRed.curvalue,rgb);
             trap_Cvar_SetValue("cg_crosshairColorRed",rgb[0]);
             trap_Cvar_SetValue("cg_crosshairColorGreen",rgb[1]);
             trap_Cvar_SetValue("cg_crosshairColorBlue",rgb[2]);
             trap_Cvar_SetValue("cg_crosshairHealth",0);}
            break;
        case ID_MUZZLEFLASH:
            trap_Cvar_SetValue("cg_muzzleFlash",s_preferences.muzzleFlash.curvalue!=0);break;
        case ID_COLORGREEN:
            trap_Cvar_SetValue("cg_crosshairSize",s_preferences.crosshairColorGreen.curvalue);break;
        case ID_COLORBLUE:
            trap_Cvar_SetValue("cg_crosshairAlpha",s_preferences.crosshairColorBlue.curvalue/100.0f);break;
        case ID_HIT_COLOR:
            if (s_preferences.hitColor.curvalue) {
                char token[8];
                vec3_t rgb;
                OVA_PaletteRGB(s_preferences.hitColor.curvalue - 1, rgb);
                OVA_ColorToHex(rgb, token, sizeof(token));
                trap_Cvar_Set("cg_crosshairHitColor", token);
                trap_Cvar_SetValue("cg_crosshairHitStyle", 0);
            }
            trap_Cvar_SetValue("cg_crosshairHit", s_preferences.hitColor.curvalue != 0);
            break;
        case ID_HIT_DURATION:
            trap_Cvar_SetValue("cg_crosshairHitTime", s_preferences.hitDuration.curvalue);
            break;

	case ID_SIMPLEITEMS:
		trap_Cvar_SetValue( "cg_simpleItems", s_preferences.simpleitems.curvalue );
		break;
                
        case ID_WEAPONBAR:
		trap_Cvar_SetValue( "cg_alwaysWeaponBar", s_preferences.alwaysweaponbar.curvalue );
		break;

    case ID_LAGOMETER:
        trap_Cvar_SetValue("cg_lagometer",s_preferences.lagometer.curvalue);
        break;
    case ID_LATENCY_STATS:
        trap_Cvar_SetValue("r_latencyStats",s_preferences.latencyStats.curvalue);
        break;
    case ID_FPS_DISPLAY:
        trap_Cvar_SetValue("cg_drawFPS",s_preferences.fpsDisplay.curvalue);
        break;
    case ID_INCOMING_DAMAGE:
        trap_Cvar_SetValue("cg_hudDamageIndicator",s_preferences.incomingDamage.curvalue);
        break;

	case ID_EJECTINGBRASS:
		if ( s_preferences.brass.curvalue )
			trap_Cvar_Reset( "cg_brassTime" );
		else
			trap_Cvar_SetValue( "cg_brassTime", 0 );
		break;

	case ID_WALLMARKS:
		trap_Cvar_SetValue( "cg_marks", s_preferences.wallmarks.curvalue );
		break;

	case ID_DYNAMICLIGHTS:
		trap_Cvar_SetValue( "r_dynamiclight", s_preferences.dynamiclights.curvalue );
		break;		

	case ID_IDENTIFYTARGET:
		trap_Cvar_SetValue( "cg_drawCrosshairNames", s_preferences.identifytarget.curvalue );
		break;

	case ID_SYNCEVERYFRAME:
		trap_Cvar_SetValue( "r_finish", s_preferences.synceveryframe.curvalue );
		break;

	case ID_FORCEMODEL:
		trap_Cvar_SetValue( "cg_forcemodel", s_preferences.forcemodel.curvalue );
		break;

	case ID_DRAWTEAMOVERLAY:
		trap_Cvar_SetValue( "cg_drawTeamOverlay", s_preferences.drawteamoverlay.curvalue );
		break;

    case ID_PACKET_DUP:
        trap_Cvar_SetValue("cl_packetdup", s_preferences.packetDup.curvalue);
        break;

	case ID_ALLOWDOWNLOAD: {
		int flags = (int)trap_Cvar_VariableValue( "cl_allowDownload" ) & ~DLF_ENABLE;
		if ( s_preferences.allowdownload.curvalue ) flags |= DLF_ENABLE;
		trap_Cvar_SetValue( "cl_allowDownload", flags );
		break;
	}

               
                
	case ID_CONSOLE_CHAT:
		trap_Cvar_SetValue( "con_chat", s_preferences.consoleChat.curvalue );
		break;

        case ID_CHATBEEP:
                trap_Cvar_SetValue( "cg_chatBeep", s_preferences.chatbeep.curvalue );
                break;
                
        case ID_TEAMCHATBEEP:
                trap_Cvar_SetValue( "cg_teamChatBeep", s_preferences.teamchatbeep.curvalue );
                break;

	case ID_BACK:
		UI_PopMenu();
		break;
	}
}


/*
=================
Preferences_DrawCrosshairPreview
=================
*/
static void Preferences_DrawCrosshairPreview(void) {
        const int choice=s_preferences.crosshairOptions[s_preferences.crosshair.curvalue];
        vec4_t color4;
        if(!s_preferences.crosshair.numitems)return;
        OVA_CrosshairPaletteRGB(s_preferences.crosshairColorRed.curvalue,color4);
        color4[3]=s_preferences.crosshairColorBlue.curvalue/100.0f;
        /* Use a simulated hit only while editing hit feedback. */
        if(s_preferences.hitColor.curvalue && s_preferences.hitDuration.curvalue>0 &&
           (Menu_ItemAtCursor(&s_preferences.menu)==&s_preferences.hitColor ||
            Menu_ItemAtCursor(&s_preferences.menu)==&s_preferences.hitDuration)) {
            int duration=(int)s_preferences.hitDuration.curvalue;
            if(uis.realtime%(duration+800)<duration)
                OVA_PaletteRGB(s_preferences.hitColor.curvalue-1,color4);
        }
        {
            vec4_t panel={.063f,.063f,.071f,1};
            UI_FillRect(OVA_UI_CONTENT_LEFT,174,161,216,panel);
            UI_DrawString(133,184,"PREVIEW",UI_CENTER|UI_SMALLFONT,text_color_disabled);
            UI_DrawString(133,370,va("%d / %d%%",(int)s_preferences.crosshairColorGreen.curvalue,
                (int)s_preferences.crosshairColorBlue.curvalue),UI_CENTER|UI_SMALLFONT,text_color_normal);
        }
        trap_R_SetColor(color4);
    {
        float size=s_preferences.crosshairColorGreen.curvalue*uis.glconfig.vidHeight/480.0f*OVA_CrosshairDrawScale(OVA095_CrosshairAsset(choice));
        float px=133*uis.xscale+uis.bias,py=285*uis.yscale;
        if(s_preferences.crosshairOutlineShader[choice] && trap_Cvar_VariableValue("cg_crosshairOutline")){
            vec4_t edge;
            edge[0]=trap_Cvar_VariableValue("cg_crosshairEdgeRed");
            edge[1]=trap_Cvar_VariableValue("cg_crosshairEdgeGreen");
            edge[2]=trap_Cvar_VariableValue("cg_crosshairEdgeBlue");
            edge[3]=trap_Cvar_VariableValue("cg_crosshairOutlineAlpha");
            trap_R_SetColor(edge);
            trap_R_DrawStretchPic(px-size*.5f,py-size*.5f,size,size,0,0,1,1,s_preferences.crosshairOutlineShader[choice]);
            trap_R_SetColor(color4);
        }
        trap_R_DrawStretchPic(px-size*.5f,py-size*.5f,size,size,0,0,1,1,s_preferences.crosshairShader[choice]);
    }

    trap_R_SetColor(NULL);
}


static sfxHandle_t Preferences_MenuKey(int key) {
    return Menu_DefaultKey(&s_preferences.menu,key);
}

static qboolean Preferences_ServerShadowLimit(void) {
    uiClientState_t state;char info[MAX_INFO_STRING];
    trap_GetClientState(&state);
    if(state.connState!=CA_ACTIVE)return qfalse;
    trap_GetConfigString(CS_SERVERINFO,info,sizeof(info));
    if(atoi(Info_ValueForKey(info,"g_gametype"))==GT_SINGLE_PLAYER)return qfalse;
    return (atoi(Info_ValueForKey(info,"videoflags"))&VF_LOCK_CVARS_BASIC)!=0;
}
static void Preferences_MenuInit( void ) {
	int				i, count=0, y;
	static char crosshairLabels[NUM_CROSSHAIRS][4];
	static const char *crosshairNames[NUM_CROSSHAIRS + 1];
    qboolean shadowLimited=Preferences_ServerShadowLimit();
        
        UI_SetDefaultCvar("cg_crosshairHealth","0");
        UI_SetDefaultCvar("cg_crosshairOutline","1");
        UI_SetDefaultCvar("cg_crosshairOutlineAlpha","0.8");
        UI_SetDefaultCvar("cg_crosshairAlpha","1");
        UI_SetDefaultCvar("cg_crosshairColorRed","1");
        UI_SetDefaultCvar("cg_crosshairColorBlue","1");
        UI_SetDefaultCvar("cg_crosshairColorGreen","1");
        
	memset( &s_preferences, 0 ,sizeof(preferences_t) );

	Preferences_Cache();

	s_preferences.menu.wrapAround = qtrue;
	s_preferences.menu.fullscreen = qtrue;
    s_preferences.menu.draw=Preferences_MenuDraw;
    s_preferences.menu.key=Preferences_MenuKey;

	s_preferences.banner.generic.type  = MTYPE_BTEXT;
	s_preferences.banner.generic.x	   = 320;
	s_preferences.banner.generic.y	   = 16;
	s_preferences.banner.string		   = "GAME OPTIONS";
	s_preferences.banner.color         = color_white;
	s_preferences.banner.style         = UI_CENTER;

	s_preferences.framel.generic.type  = MTYPE_BITMAP;
	s_preferences.framel.generic.name  = ART_FRAMEL;
	s_preferences.framel.generic.flags = QMF_INACTIVE;
	s_preferences.framel.generic.x	   = 0;
	s_preferences.framel.generic.y	   = 78;
	s_preferences.framel.width  	   = 256;
	s_preferences.framel.height  	   = 329;

	s_preferences.framer.generic.type  = MTYPE_BITMAP;
	s_preferences.framer.generic.name  = ART_FRAMER;
	s_preferences.framer.generic.flags = QMF_INACTIVE;
	s_preferences.framer.generic.x	   = 376;
	s_preferences.framer.generic.y	   = 76;
	s_preferences.framer.width  	   = 256;
	s_preferences.framer.height  	   = 334;

	for(i=0;i<NUM_CROSSHAIRS;i++) {
	    if(!Preferences_RegisterCrosshair(i))continue;
	    Com_sprintf(crosshairLabels[i],sizeof(crosshairLabels[i]),"%d",i+1);
	    s_preferences.crosshairOptions[count]=i;
	    crosshairNames[count++]=crosshairLabels[i];
	}
	crosshairNames[count]=NULL;
	y = 82;
	s_preferences.crosshair.generic.type		= MTYPE_SPINCONTROL;
	s_preferences.crosshair.generic.flags		= QMF_PULSEIFFOCUS|QMF_SMALLFONT|QMF_NODEFAULTINIT|QMF_OVA_CHOICE_BAR;
	if(!count)s_preferences.crosshair.generic.flags|=QMF_GRAYED;
	s_preferences.crosshair.itemnames		= crosshairNames;
	s_preferences.crosshair.numitems		= count;
	s_preferences.crosshair.generic.x			= PREFERENCES_X_POS;
	s_preferences.crosshair.generic.y			= y;
	s_preferences.crosshair.generic.name		= "Crosshair:";
	s_preferences.crosshair.generic.callback	= Preferences_Event;
	s_preferences.crosshair.generic.id			= ID_CROSSHAIR;
	s_preferences.crosshair.generic.top			= y - 4;
	s_preferences.crosshair.generic.bottom		= y + 20;
	s_preferences.crosshair.generic.left		= PREFERENCES_X_POS - ( ( strlen(s_preferences.crosshair.generic.name) + 1 ) * SMALLCHAR_WIDTH );
	s_preferences.crosshair.generic.right		= PREFERENCES_X_POS + 48;

        y += BIGCHAR_HEIGHT+2;
	s_preferences.crosshairHealth.generic.type        = MTYPE_RADIOBUTTON;
	s_preferences.crosshairHealth.generic.name	      = "Crosshair shows health:";
	s_preferences.crosshairHealth.generic.flags	      = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_preferences.crosshairHealth.generic.callback    = Preferences_Event;
	s_preferences.crosshairHealth.generic.id          = ID_CROSSHAIRHEALTH;
	s_preferences.crosshairHealth.generic.x	          = PREFERENCES_X_POS;
	s_preferences.crosshairHealth.generic.y	          = y;

        y += BIGCHAR_HEIGHT;
        s_preferences.crosshairColorRed.generic.type=MTYPE_SPINCONTROL;
        s_preferences.crosshairColorRed.generic.name="Crosshair color:";
        s_preferences.crosshairColorRed.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
        s_preferences.crosshairColorRed.generic.callback=Preferences_Event;
        s_preferences.crosshairColorRed.generic.id=ID_COLORRED;
        s_preferences.crosshairColorRed.generic.x=PREFERENCES_X_POS;
        s_preferences.crosshairColorRed.generic.y=y;
        s_preferences.crosshairColorRed.itemnames=ovaCrosshairColors;
        y+=BIGCHAR_HEIGHT+2;
        s_preferences.crosshairColorGreen.generic.type=MTYPE_SLIDER;
        s_preferences.crosshairColorGreen.generic.name="Crosshair size:";
        s_preferences.crosshairColorGreen.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
        s_preferences.crosshairColorGreen.generic.callback=Preferences_Event;
        s_preferences.crosshairColorGreen.generic.id=ID_COLORGREEN;
        s_preferences.crosshairColorGreen.generic.x=PREFERENCES_X_POS;
        s_preferences.crosshairColorGreen.generic.y=y;
        s_preferences.crosshairColorGreen.minvalue=8;s_preferences.crosshairColorGreen.maxvalue=128;
        y+=BIGCHAR_HEIGHT+2;
        s_preferences.crosshairColorBlue.generic.type=MTYPE_SLIDER;
        s_preferences.crosshairColorBlue.generic.name="Opacity:";
        s_preferences.crosshairColorBlue.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
        s_preferences.crosshairColorBlue.generic.callback=Preferences_Event;
        s_preferences.crosshairColorBlue.generic.id=ID_COLORBLUE;
        s_preferences.crosshairColorBlue.generic.x=PREFERENCES_X_POS;
        s_preferences.crosshairColorBlue.generic.y=y;
        s_preferences.crosshairColorBlue.minvalue=0;s_preferences.crosshairColorBlue.maxvalue=100;

        s_preferences.hitColor.generic.type = MTYPE_SPINCONTROL;
        s_preferences.hitColor.generic.name = "Hit Color:";
        s_preferences.hitColor.generic.flags = QMF_PULSEIFFOCUS | QMF_SMALLFONT;
        s_preferences.hitColor.generic.callback = Preferences_Event;
        s_preferences.hitColor.generic.id = ID_HIT_COLOR;
        s_preferences.hitColor.itemnames = ovaHitColors;

        s_preferences.hitDuration.generic.type = MTYPE_SLIDER;
        s_preferences.hitDuration.generic.name = "Hit Color Duration (ms):";
        s_preferences.hitDuration.generic.flags = QMF_PULSEIFFOCUS | QMF_SMALLFONT;
        s_preferences.hitDuration.generic.callback = Preferences_Event;
        s_preferences.hitDuration.generic.id = ID_HIT_DURATION;
        s_preferences.hitDuration.maxvalue = OVA_CROSSHAIR_HIT_MAX_MS;

	y += BIGCHAR_HEIGHT+2+4;
	s_preferences.simpleitems.generic.type        = MTYPE_RADIOBUTTON;
	s_preferences.simpleitems.generic.name	      = "Simple Items:";
	s_preferences.simpleitems.generic.flags	      = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_preferences.simpleitems.generic.callback    = Preferences_Event;
	s_preferences.simpleitems.generic.id          = ID_SIMPLEITEMS;
	s_preferences.simpleitems.generic.x	          = PREFERENCES_X_POS;
	s_preferences.simpleitems.generic.y	          = y;
        
        //Elimination
        y += BIGCHAR_HEIGHT;
	s_preferences.alwaysweaponbar.generic.type        = MTYPE_RADIOBUTTON;
	s_preferences.alwaysweaponbar.generic.name	      = "Always Show Weapon Bar:";
	s_preferences.alwaysweaponbar.generic.flags	      = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_preferences.alwaysweaponbar.generic.callback    = Preferences_Event;
	s_preferences.alwaysweaponbar.generic.id          = ID_WEAPONBAR;
	s_preferences.alwaysweaponbar.generic.x	          = PREFERENCES_X_POS;
	s_preferences.alwaysweaponbar.generic.y	          = y;

	y += BIGCHAR_HEIGHT;
	s_preferences.wallmarks.generic.type          = MTYPE_RADIOBUTTON;
	s_preferences.wallmarks.generic.name	      = "Impact Decals:";
	s_preferences.wallmarks.generic.flags	      = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_preferences.wallmarks.generic.callback      = Preferences_Event;
	s_preferences.wallmarks.generic.id            = ID_WALLMARKS;
	s_preferences.wallmarks.generic.x	          = PREFERENCES_X_POS;
	s_preferences.wallmarks.generic.y	          = y;

	y += BIGCHAR_HEIGHT+2;
	s_preferences.brass.generic.type              = MTYPE_RADIOBUTTON;
	s_preferences.brass.generic.name	          = "Ejecting Brass:";
	s_preferences.brass.generic.flags	          = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_preferences.brass.generic.callback          = Preferences_Event;
	s_preferences.brass.generic.id                = ID_EJECTINGBRASS;
	s_preferences.brass.generic.x	              = PREFERENCES_X_POS;
	s_preferences.brass.generic.y	              = y;

	y += BIGCHAR_HEIGHT+2;
	s_preferences.dynamiclights.generic.type      = MTYPE_RADIOBUTTON;
	s_preferences.dynamiclights.generic.name	  = "Dynamic Lights:";
	s_preferences.dynamiclights.generic.flags     = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_preferences.dynamiclights.generic.callback  = Preferences_Event;
	s_preferences.dynamiclights.generic.id        = ID_DYNAMICLIGHTS;
	s_preferences.dynamiclights.generic.x	      = PREFERENCES_X_POS;
	s_preferences.dynamiclights.generic.y	      = y;

	y += BIGCHAR_HEIGHT+2;
    {
        static const char *damageModes[]={"OFF","DIRECTIONAL","CENTER","BLOOD BLEND",NULL};
        menulist_s *items[]={&s_preferences.identifytarget,&s_preferences.lagometer,&s_preferences.fpsDisplay,&s_preferences.latencyStats,&s_preferences.incomingDamage};
        const char *labels[]={"Names Above Players:","Lagometer:","FPS Display:","Latency Stats:","Incoming Damage:"};
        const char **modes[]={ovaHeadLabelModes,ovaLagometerModes,ovaFPSDisplayModes,ovaStatsModes,damageModes};
        int ids[]={ID_IDENTIFYTARGET,ID_LAGOMETER,ID_FPS_DISPLAY,ID_LATENCY_STATS,ID_INCOMING_DAMAGE};
        int i;
        for(i=0;i<sizeof(items)/sizeof(items[0]);i++) {
            items[i]->generic.type=MTYPE_SPINCONTROL;
            items[i]->generic.name=labels[i];
            items[i]->generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
            items[i]->generic.callback=Preferences_Event;
            items[i]->generic.id=ids[i];
            items[i]->generic.x=PREFERENCES_X_POS;
            items[i]->generic.y=y;
            items[i]->itemnames=modes[i];
        }
    }

	y += BIGCHAR_HEIGHT+2;
	s_preferences.synceveryframe.generic.type     = MTYPE_RADIOBUTTON;
	s_preferences.synceveryframe.generic.name	  = "Sync Every Frame:";
	s_preferences.synceveryframe.generic.flags	  = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_preferences.synceveryframe.generic.callback = Preferences_Event;
	s_preferences.synceveryframe.generic.id       = ID_SYNCEVERYFRAME;
	s_preferences.synceveryframe.generic.x	      = PREFERENCES_X_POS;
	s_preferences.synceveryframe.generic.y	      = y;

	y += BIGCHAR_HEIGHT+2;
	s_preferences.forcemodel.generic.type     = MTYPE_RADIOBUTTON;
	s_preferences.forcemodel.generic.name	  = "Force Player Models:";
	s_preferences.forcemodel.generic.flags	  = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_preferences.forcemodel.generic.callback = Preferences_Event;
	s_preferences.forcemodel.generic.id       = ID_FORCEMODEL;
	s_preferences.forcemodel.generic.x	      = PREFERENCES_X_POS;
	s_preferences.forcemodel.generic.y	      = y;

	y += BIGCHAR_HEIGHT+2;
	s_preferences.drawteamoverlay.generic.type     = MTYPE_SPINCONTROL;
	s_preferences.drawteamoverlay.generic.name	   = "Draw Team Overlay:";
	s_preferences.drawteamoverlay.generic.flags	   = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_preferences.drawteamoverlay.generic.callback = Preferences_Event;
	s_preferences.drawteamoverlay.generic.id       = ID_DRAWTEAMOVERLAY;
	s_preferences.drawteamoverlay.generic.x	       = PREFERENCES_X_POS;
	s_preferences.drawteamoverlay.generic.y	       = y;
	s_preferences.drawteamoverlay.itemnames			= teamoverlay_names;

        
	y += BIGCHAR_HEIGHT+2;
    s_preferences.packetDup.generic.type = MTYPE_SPINCONTROL;
    s_preferences.packetDup.generic.name = "Network command backup:";
    s_preferences.packetDup.generic.flags = QMF_SMALLFONT | QMF_PULSEIFFOCUS;
    s_preferences.packetDup.generic.callback = Preferences_Event;
    s_preferences.packetDup.generic.id = ID_PACKET_DUP;
    s_preferences.packetDup.generic.x = PREFERENCES_X_POS;
    s_preferences.packetDup.generic.y = y;
    s_preferences.packetDup.itemnames = packetDupChoices;

	s_preferences.allowdownload.generic.type     = MTYPE_RADIOBUTTON;
	s_preferences.allowdownload.generic.name	   = "Automatic Downloading:";
	s_preferences.allowdownload.generic.flags	   = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_preferences.allowdownload.generic.callback = Preferences_Event;
	s_preferences.allowdownload.generic.id       = ID_ALLOWDOWNLOAD;
	s_preferences.allowdownload.generic.x	       = PREFERENCES_X_POS;
	s_preferences.allowdownload.generic.y	       = y;

        
        y += BIGCHAR_HEIGHT+2;
	s_preferences.chatbeep.generic.type     = MTYPE_RADIOBUTTON;
	s_preferences.chatbeep.generic.name	   = "Beep on chat:";
	s_preferences.chatbeep.generic.flags	   = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_preferences.chatbeep.generic.callback = Preferences_Event;
	s_preferences.chatbeep.generic.id       = ID_CHATBEEP;
	s_preferences.chatbeep.generic.x	       = PREFERENCES_X_POS;
	s_preferences.chatbeep.generic.y	       = y;
        
        y += BIGCHAR_HEIGHT+2;
	s_preferences.teamchatbeep.generic.type     = MTYPE_RADIOBUTTON;
	s_preferences.teamchatbeep.generic.name	   = "Beep on team chat:";
	s_preferences.teamchatbeep.generic.flags	   = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_preferences.teamchatbeep.generic.callback = Preferences_Event;
	s_preferences.teamchatbeep.generic.id       = ID_TEAMCHATBEEP;
	s_preferences.teamchatbeep.generic.x	       = PREFERENCES_X_POS;
	s_preferences.teamchatbeep.generic.y	       = y;

	s_preferences.consoleChat.generic.type = MTYPE_RADIOBUTTON;
	s_preferences.consoleChat.generic.name = "Console Chat:";
	s_preferences.consoleChat.generic.flags = QMF_PULSEIFFOCUS | QMF_SMALLFONT;
	s_preferences.consoleChat.generic.callback = Preferences_Event;
	s_preferences.consoleChat.generic.id = ID_CONSOLE_CHAT;

	y += BIGCHAR_HEIGHT+2;
    s_preferences.back.generic.type=MTYPE_PTEXT;
    s_preferences.back.generic.flags=QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
    s_preferences.back.generic.id=ID_BACK;
    s_preferences.back.generic.callback=Preferences_Event;
    s_preferences.back.generic.x=320;s_preferences.back.generic.y=440;
    s_preferences.back.string="BACK";s_preferences.back.style=UI_CENTER;
    s_preferences.back.color=color_white;

	Menu_AddItem( &s_preferences.menu, &s_preferences.banner );
	Menu_AddItem( &s_preferences.menu, &s_preferences.framel );
	Menu_AddItem( &s_preferences.menu, &s_preferences.framer );

    s_preferences.firstControl=s_preferences.menu.nitems;
	Menu_AddItem( &s_preferences.menu, &s_preferences.crosshair );
        /* Fixed palette owns menu color selection. */
        Menu_AddItem( &s_preferences.menu, &s_preferences.crosshairColorRed );
        Menu_AddItem( &s_preferences.menu, &s_preferences.crosshairColorGreen );
        Menu_AddItem( &s_preferences.menu, &s_preferences.crosshairColorBlue );
        Menu_AddItem( &s_preferences.menu, &s_preferences.hitColor );
        Menu_AddItem( &s_preferences.menu, &s_preferences.hitDuration );
	Menu_AddItem( &s_preferences.menu, &s_preferences.simpleitems );
    /* Superseded by OVA HUD/player group preferences; legacy CVAR/reader retained. */
	Menu_AddItem( &s_preferences.menu, &s_preferences.wallmarks );
	Menu_AddItem( &s_preferences.menu, &s_preferences.brass );
	Menu_AddItem( &s_preferences.menu, &s_preferences.dynamiclights );
	Menu_AddItem( &s_preferences.menu, &s_preferences.identifytarget );
	Menu_AddItem( &s_preferences.menu, &s_preferences.lagometer );
	Menu_AddItem( &s_preferences.menu, &s_preferences.fpsDisplay );
	Menu_AddItem( &s_preferences.menu, &s_preferences.latencyStats );
	Menu_AddItem( &s_preferences.menu, &s_preferences.incomingDamage );
    /* r_finish is a blocking GL diagnostic, not a normal Competitive option. Existing CVAR/callback retained. */
    /* Superseded by OVA HUD/player group preferences; legacy CVAR/reader retained. */
    /* Owner: team overlay reader retained for later code removal; no menu row. */

	Menu_AddItem( &s_preferences.menu, &s_preferences.allowdownload );
    Menu_AddItem(&s_preferences.menu, &s_preferences.packetDup);
	Menu_AddItem( &s_preferences.menu, &s_preferences.consoleChat );
        Menu_AddItem( &s_preferences.menu, &s_preferences.teamchatbeep );
        Menu_AddItem( &s_preferences.menu, &s_preferences.chatbeep );

    s_preferences.teamPOI.generic.type=MTYPE_RADIOBUTTON;
    s_preferences.teamPOI.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    s_preferences.teamPOI.generic.name="Teammate POI:";
    s_preferences.teamPOI.generic.x=360;s_preferences.teamPOI.generic.y=350;
    s_preferences.teamPOI.generic.id=ID_TEAMPOI;
    s_preferences.teamPOI.generic.callback=Preferences_Event;
    Menu_AddItem(&s_preferences.menu,&s_preferences.teamPOI);
    s_preferences.mapAmbience.generic.type=MTYPE_RADIOBUTTON;
    s_preferences.mapAmbience.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    s_preferences.mapAmbience.generic.name="Map Ambience:";
    s_preferences.mapAmbience.generic.id=ID_MAPAMBIENCE;
    s_preferences.mapAmbience.generic.x=360;s_preferences.mapAmbience.generic.y=350;
    s_preferences.mapAmbience.generic.callback=Preferences_Event;
    s_preferences.mapAmbience.curvalue=trap_Cvar_VariableValue("s_ambient")!=0;
    Menu_AddItem(&s_preferences.menu,&s_preferences.mapAmbience);
    s_preferences.damageNumbers.generic.type=MTYPE_RADIOBUTTON;
    s_preferences.damageNumbers.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    s_preferences.damageNumbers.generic.name="Damage Numbers:";
    s_preferences.damageNumbers.generic.id=ID_DAMAGENUMBERS;
    s_preferences.damageNumbers.generic.x=360;s_preferences.damageNumbers.generic.y=350;
    s_preferences.damageNumbers.generic.callback=Preferences_Event;
    {char selection[128];trap_Cvar_VariableStringBuffer("cg_damagePlums",selection,sizeof(selection));
     s_preferences.damageNumbers.curvalue=OVA_DamagePlumMask(selection)!=0;}
    Menu_AddItem(&s_preferences.menu,&s_preferences.damageNumbers);
    OVA_InitDamageOptions();
    OVA_InitHealthFeedbackOptions();
    s_preferences.weaponDisplay.generic.type=MTYPE_SPINCONTROL;
    s_preferences.weaponDisplay.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    s_preferences.weaponDisplay.generic.name="Weapon Display:";
    s_preferences.weaponDisplay.generic.id=ID_WEAPONDISPLAY;
    s_preferences.weaponDisplay.generic.callback=Preferences_Event;
    s_preferences.weaponDisplay.generic.x=360;s_preferences.weaponDisplay.generic.y=350;
    s_preferences.weaponDisplay.curvalue=Com_Clamp(0,3,trap_Cvar_VariableValue("cg_drawGun"));
    s_preferences.weaponDisplay.itemnames=ovaWeaponDisplayNames;
    Menu_AddItem(&s_preferences.menu,&s_preferences.weaponDisplay);
    {
        int axis;
        for(axis=0;axis<3;axis++) {
            menuslider_s *item=&s_preferences.gunPosition[axis];
            item->generic.type=MTYPE_SLIDER;item->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
            item->generic.name=axis==0?"Weapon X:":axis==1?"Weapon Y:":"Weapon Z:";
            item->generic.id=ID_GUNX+axis;item->generic.callback=Preferences_Event;
            item->generic.x=360;item->generic.y=350;
            item->minvalue=axis==2?-8:-15;item->maxvalue=axis==2?3:15;
            item->curvalue=Com_Clamp(item->minvalue,item->maxvalue,trap_Cvar_VariableValue(axis==0?"cg_gunX":axis==1?"cg_gunY":"cg_gunZ"));
            Menu_AddItem(&s_preferences.menu,item);
        }
    }
    s_preferences.gibbing.generic.type=MTYPE_RADIOBUTTON;
    s_preferences.gibbing.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    s_preferences.gibbing.generic.name="Gibbing:";
    s_preferences.gibbing.generic.id=ID_GIBBING;
    s_preferences.gibbing.generic.callback=Preferences_Event;
    trap_Cvar_Register(NULL,"cg_gibs","1",CVAR_ARCHIVE);
    s_preferences.gibbing.curvalue=trap_Cvar_VariableValue("cg_gibs")!=0;
    Menu_AddItem(&s_preferences.menu,&s_preferences.gibbing);
    {
        static const char *gibStyles[]={"NORMAL","TWO-TONE",NULL};
        s_preferences.gibStyle.generic.type=MTYPE_SPINCONTROL;
        s_preferences.gibStyle.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
        s_preferences.gibStyle.generic.name="Gib Style:";s_preferences.gibStyle.generic.id=ID_GIBSTYLE;
        s_preferences.gibStyle.generic.callback=Preferences_Event;
        s_preferences.gibStyle.generic.x=360;s_preferences.gibStyle.generic.y=350;
        s_preferences.gibStyle.itemnames=gibStyles;
        trap_Cvar_Register(NULL,"cg_gibStyle","1",CVAR_ARCHIVE);
        s_preferences.gibStyle.curvalue=trap_Cvar_VariableValue("cg_gibStyle")==1;
        Menu_AddItem(&s_preferences.menu,&s_preferences.gibStyle);
    }
    {
        static const char *levels[]={"Low","Medium","High",NULL};int kind;
        for(kind=0;kind<2;kind++) {
            menulist_s *item=&s_preferences.cosmeticDensity[kind];
            const char *cvar=kind?"cg_gibQuantity":"cg_wallSparkDensity";
            trap_Cvar_Register(NULL,cvar,"2",CVAR_ARCHIVE);
            item->generic.type=MTYPE_SPINCONTROL;item->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
            item->generic.name=kind?"Gib Amount:":"Spark Amount:";
            item->generic.id=ID_WALLSPARKDENSITY+kind;item->generic.callback=Preferences_Event;
            item->generic.x=360;item->generic.y=350;item->itemnames=levels;
            item->curvalue=Com_Clamp(0,2,trap_Cvar_VariableValue(cvar));
            Menu_AddItem(&s_preferences.menu,item);
        }
    }
    {
        static const char *labels[]={"Rocket / Grenade Opacity:","Rail Beam Opacity:","Plasma Ball Opacity:","Lightning Beam Opacity:"};int kind;
        for(kind=0;kind<4;kind++) {
            menuslider_s *item=&s_preferences.effectOpacity[kind];
            trap_Cvar_Register(NULL,ovaEffectOpacityCvars[kind],"50",CVAR_ARCHIVE);
            item->generic.type=MTYPE_SLIDER;item->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
            item->generic.name=labels[kind];item->generic.id=ID_EFFECTOPACITY+kind;
            item->generic.callback=Preferences_Event;item->generic.x=360;item->generic.y=350;
            item->minvalue=0;item->maxvalue=100;
            item->curvalue=Com_Clamp(0,100,trap_Cvar_VariableValue(ovaEffectOpacityCvars[kind]));
            Menu_AddItem(&s_preferences.menu,item);
        }
    }
    s_preferences.hitBlood.generic.type=MTYPE_RADIOBUTTON;
    s_preferences.hitBlood.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    s_preferences.hitBlood.generic.name="Hit Blood:";
    s_preferences.hitBlood.generic.id=ID_HIT_BLOOD;
    s_preferences.hitBlood.generic.callback=Preferences_Event;
    trap_Cvar_Register(NULL,"cg_hitBlood","1",CVAR_ARCHIVE);
    s_preferences.hitBlood.curvalue=trap_Cvar_VariableValue("cg_hitBlood")!=0;
    Menu_AddItem(&s_preferences.menu,&s_preferences.hitBlood);
    s_preferences.bloodParticles.generic.type = MTYPE_SLIDER;
    s_preferences.bloodParticles.generic.flags = QMF_SMALLFONT | QMF_PULSEIFFOCUS;
    s_preferences.bloodParticles.generic.name = "Blood Particles:";
    s_preferences.bloodParticles.generic.id = ID_BLOOD_PARTICLES;
    s_preferences.bloodParticles.generic.callback = Preferences_Event;
    s_preferences.bloodParticles.minvalue = BLOOD_PARTICLE_MIN;
    s_preferences.bloodParticles.maxvalue = BLOOD_PARTICLE_MAX;
    trap_Cvar_Register(NULL, bloodParticleCvar, bloodParticleDefault, CVAR_ARCHIVE);
    s_preferences.bloodParticles.curvalue = Com_Clamp(BLOOD_PARTICLE_MIN, BLOOD_PARTICLE_MAX,
                                                       trap_Cvar_VariableValue(bloodParticleCvar));
    Menu_AddItem(&s_preferences.menu, &s_preferences.bloodParticles);
    s_preferences.bloodDecals.generic.type=MTYPE_RADIOBUTTON;
    s_preferences.bloodDecals.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    s_preferences.bloodDecals.generic.name="Blood Decals:";
    s_preferences.bloodDecals.generic.id=ID_BLOODDECALS;
    s_preferences.bloodDecals.generic.callback=Preferences_Event;
    s_preferences.bloodDecals.generic.x=360;s_preferences.bloodDecals.generic.y=350;
    s_preferences.bloodDecals.curvalue=trap_Cvar_VariableValue("cg_bloodDecals")!=0;
    Menu_AddItem(&s_preferences.menu,&s_preferences.bloodDecals);
    s_preferences.bloodMaterials.generic.type=MTYPE_RADIOBUTTON;
    s_preferences.bloodMaterials.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    s_preferences.bloodMaterials.generic.name="Wet Blood:";
    s_preferences.bloodMaterials.generic.id=ID_WETBLOOD;
    s_preferences.bloodMaterials.generic.callback=Preferences_Event;
    s_preferences.bloodMaterials.generic.x=360;s_preferences.bloodMaterials.generic.y=350;
    s_preferences.bloodMaterials.curvalue=trap_Cvar_VariableValue("cg_bloodMaterials")!=0;
    Menu_AddItem(&s_preferences.menu,&s_preferences.bloodMaterials);
    s_preferences.weaponBlood.generic.type=MTYPE_RADIOBUTTON;
    s_preferences.weaponBlood.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    s_preferences.weaponBlood.generic.name="Weapon Blood:";
    s_preferences.weaponBlood.generic.id=ID_WEAPONBLOOD;
    s_preferences.weaponBlood.generic.callback=Preferences_Event;
    s_preferences.weaponBlood.generic.x=360;s_preferences.weaponBlood.generic.y=350;
    s_preferences.weaponBlood.curvalue=trap_Cvar_VariableValue("cg_weaponBlood")!=0;
    Menu_AddItem(&s_preferences.menu,&s_preferences.weaponBlood);
    s_preferences.muzzleFlash.generic.type=MTYPE_RADIOBUTTON;
    s_preferences.muzzleFlash.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    s_preferences.muzzleFlash.generic.name="Muzzle Flash:";
    s_preferences.muzzleFlash.generic.id=ID_MUZZLEFLASH;
    s_preferences.muzzleFlash.generic.callback=Preferences_Event;
    s_preferences.muzzleFlash.generic.x=360;s_preferences.muzzleFlash.generic.y=350;
    s_preferences.muzzleFlash.curvalue=trap_Cvar_VariableValue("cg_muzzleFlash")!=0;
    Menu_AddItem(&s_preferences.menu,&s_preferences.muzzleFlash);
    s_preferences.playerShadows.generic.type=MTYPE_SPINCONTROL;
    s_preferences.playerShadows.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    s_preferences.playerShadows.generic.name="Player Shadows:";
    s_preferences.playerShadows.generic.id=ID_PLAYERSHADOWS;
    s_preferences.playerShadows.generic.callback=Preferences_Event;
    s_preferences.playerShadows.generic.x=360;s_preferences.playerShadows.generic.y=350;
    s_preferences.playerShadows.itemnames=shadowLimited?ovaPlayerShadowLimitedNames:Preferences_StencilAvailable()?ovaPlayerShadowNames:ovaPlayerShadowGl2Names;
    s_preferences.playerShadows.curvalue=Com_Clamp(0,shadowLimited?1:3,trap_Cvar_VariableValue("cg_shadows"));
    Menu_AddItem(&s_preferences.menu,&s_preferences.playerShadows);
    {
        int role;for(role=0;role<2;role++) {
            menulist_s *item=&s_preferences.headAnimation[role];
            item->generic.type=MTYPE_SPINCONTROL;item->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
            item->generic.name=role?"Scoreboard Heads:":"HUD Head:";
            item->generic.id=ID_HUDHEAD+role;item->generic.callback=Preferences_Event;
            item->generic.x=360;item->generic.y=350;item->itemnames=ovaHeadAnimationNames;
            item->curvalue=trap_Cvar_VariableValue(role?"cg_scoreboardHeadAnimation":"cg_hudHeadAnimation")!=0;
            Menu_AddItem(&s_preferences.menu,item);
        }
    }
    {
        menuradiobutton_s *record=&s_preferences.autoRecording;
        menuradiobutton_s *replay=&s_preferences.replayDownload;
        menuradiobutton_s *ghost=&s_preferences.raceGhost;
        menuradiobutton_s *shot=&s_preferences.endShot;
        record->generic.type=MTYPE_RADIOBUTTON;
        record->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
        record->generic.name="Record Local Demo:";
        record->generic.id=ID_AUTODEMO;record->generic.callback=Preferences_Event;
        record->generic.x=360;record->generic.y=350;
        record->curvalue=trap_Cvar_VariableValue("cl_autoRecordDemo") || trap_Cvar_VariableValue("cg_autorecord");
        Menu_AddItem(&s_preferences.menu,record);
        replay->generic=record->generic;
        replay->generic.name="Download Match Replay:";
        replay->generic.id=ID_REPLAYDOWNLOAD;
        replay->curvalue=trap_Cvar_VariableValue("cl_replayAutoDownload")!=0;
        Menu_AddItem(&s_preferences.menu,replay);
        trap_Cvar_Register(NULL,"cg_raceGhost","1",CVAR_ARCHIVE);
        ghost->generic=record->generic;
        ghost->generic.name="Race Record Ghost:";
        ghost->generic.id=ID_RACEGHOST;
        ghost->curvalue=trap_Cvar_VariableValue("cg_raceGhost")!=0;
        Menu_AddItem(&s_preferences.menu,ghost);
        shot->generic.type=MTYPE_RADIOBUTTON;
        shot->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
        shot->generic.name="Match Screenshot:";
        shot->generic.id=ID_ENDSHOT;shot->generic.callback=Preferences_Event;
        shot->generic.x=360;shot->generic.y=350;
        shot->curvalue=trap_Cvar_VariableValue("cl_autoEndScoreboardShot")!=0;
        Menu_AddItem(&s_preferences.menu,shot);
    }
    {int role;for(role=0;role<2;role++) {
        menuradiobutton_s *item=&s_preferences.awards[role];
        item->generic.type=MTYPE_RADIOBUTTON;item->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
        item->generic.name=role?"Awards Above Players:":"Awards on HUD:";
        item->generic.id=ID_HUDAWARDS+role;item->generic.callback=Preferences_Event;
        item->generic.x=360;item->generic.y=350;
        item->curvalue=trap_Cvar_VariableValue(role?"cg_drawPlayerAwards":"cg_drawRewards")!=0;
        Menu_AddItem(&s_preferences.menu,item);
    }}
    s_preferences.controlCount=s_preferences.menu.nitems-s_preferences.firstControl;
    {
        static const char *names[]={"CROSSHAIR","HUD","EFFECTS","GENERAL"};int section;
        for(section=0;section<4;section++) {
            UI_OVAInitSectionTab(&s_preferences.sections[section],section,4,names[section],Preferences_Event,ID_PREFERENCESSECTION+section);
            Menu_AddItem(&s_preferences.menu,&s_preferences.sections[section]);
        }
    }
    s_preferences.pageButton.generic.type=MTYPE_PTEXT;
    s_preferences.pageButton.generic.flags=QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
    s_preferences.pageButton.generic.id=ID_PREFERENCESPAGE;
    s_preferences.pageButton.generic.callback=Preferences_Event;
    s_preferences.pageButton.generic.x=392;s_preferences.pageButton.generic.y=400;
    s_preferences.pageButton.string=">";s_preferences.pageButton.style=UI_CENTER|UI_SMALLFONT;
    s_preferences.pageButton.color=color_white;
    s_preferences.previousButton=s_preferences.pageButton;
    s_preferences.previousButton.generic.x=248;
    s_preferences.previousButton.generic.id=ID_PREFERENCESPREVIOUS;
    s_preferences.previousButton.string="<";
    Menu_AddItem(&s_preferences.menu,&s_preferences.previousButton);
    Menu_AddItem(&s_preferences.menu,&s_preferences.pageButton);
	Menu_AddItem( &s_preferences.menu, &s_preferences.back );
    s_preferences.accept.generic.type=MTYPE_PTEXT;
    s_preferences.accept.generic.flags=QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
    s_preferences.accept.generic.id=ID_PREFERENCESACCEPT;
    s_preferences.accept.generic.callback=Preferences_Event;
    s_preferences.accept.generic.x=540;s_preferences.accept.generic.y=442;
    s_preferences.accept.string="GAME ASSETS";s_preferences.accept.style=UI_CENTER|UI_SMALLFONT;
    s_preferences.accept.color=color_white;
    Menu_AddItem(&s_preferences.menu,&s_preferences.accept);
    s_preferences.hudEditor = s_preferences.accept;
    s_preferences.hudEditor.generic.id = ID_HUD_EDITOR;
    s_preferences.hudEditor.generic.flags = QMF_CENTER_JUSTIFY | QMF_PULSEIFFOCUS;
    s_preferences.hudEditor.generic.x = 108;
    s_preferences.hudEditor.string = "HUD EDITOR";
    Menu_AddItem(&s_preferences.menu, &s_preferences.hudEditor);
    s_preferences.weaponAssets = s_preferences.accept;
    s_preferences.weaponAssets.generic.id = ID_WEAPON_ASSETS_MENU;
    s_preferences.weaponAssets.string = "WEAPON ASSETS";
    Menu_AddItem(&s_preferences.menu, &s_preferences.weaponAssets);

	Preferences_SetMenuItems();
    Preferences_UpdatePage();
}


/*
===============
Preferences_Cache
===============
*/
void Preferences_Cache( void ) {
	trap_R_RegisterShaderNoMip( ART_FRAMEL );
	trap_R_RegisterShaderNoMip( ART_FRAMER );
	trap_R_RegisterShaderNoMip( ART_BACK0 );
	trap_R_RegisterShaderNoMip( ART_BACK1 );
}


/*
===============
UI_PreferencesMenu
===============
*/
void UI_OVAPreferencesPage(int page) {
    Preferences_MenuInit();
    s_preferences.page=Com_Clamp(0,Preferences_PageCount()-1,page);
    Preferences_UpdatePage();
    UI_PushMenu(&s_preferences.menu);
}
void UI_PreferencesMenu( void ) {UI_OVAPreferencesPage(0);}
