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
#include "ova_beta090_damage_plum_selection.h"
#include "../cgame/ova_runtime119_live_gore_settings.h"


#define ART_FRAMEL				"menu/art_blueish/frame2_l"
#define ART_FRAMER				"menu/art_blueish/frame1_r"
#define ART_BACK0				"menu/art_blueish/back_0"
#define ART_BACK1				"menu/art_blueish/back_1"

#define PREFERENCES_X_POS		360

#define ID_SIMPLEITEMS			128
#define ID_LAGOMETER 129
#define ID_FPS_DISPLAY 166
#define ID_LATENCY_STATS 2391
#define ID_WALLSPARKDENSITY 167
#define ID_GIBQUANTITY 168
#define ID_EFFECTCONTROL 169
#define EFFECT_CONTROL_COUNT 13
#define ID_WEAPON_EFFECTS 2393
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
#define ID_PREFERENCESPAGE 147
#define ID_PREFERENCESPREVIOUS 149
#define ID_TEAMPOI 148
#define ID_TEAMPOI_SIZE 2392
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
#define ID_LIVEHIGHLIGHTS 2353
#define ID_MUZZLEFLASH 162
#define ID_GIBSTYLE 163
#define ID_HUDAWARDS 164
#define ID_PLAYERAWARDS 165
#define PREFERENCES_PAGE_ROWS 9
#define ID_PREFERENCESSECTION 2010
//Elimination
#define ID_WEAPONBAR                    139
#define ID_CHATBEEP             145
#define ID_TEAMCHATBEEP         146
#define ID_CONSOLE_CHAT         2320
#define ID_HUD_EDITOR           2321
#define ID_WEAPON_ASSETS_MENU   2322
#define ID_INCOMING_DAMAGE     2326
#define ID_GIBBING             2327
#define ID_HIT_BLOOD           2328
#define ID_BLOOD_PARTICLES      2329



static const char *poiSizeChoices[] = { "11 px", "17 px", "22 px", "28 px", "33 px", NULL };
static const char *packetDupChoices[] = { "0", "1", "2", "3", "4", "5", NULL };

typedef struct {
	menuframework_s		menu;

	menutext_s			banner;
	menubitmap_s		framel;
	menubitmap_s		framer;


	menuradiobutton_s	simpleitems;
        menuradiobutton_s	alwaysweaponbar;
	menuradiobutton_s	brass;
	menuradiobutton_s	wallmarks;
	menulist_s	dynamiclights;
    menulist_s identifytarget,lagometer,fpsDisplay,latencyStats,incomingDamage;
	menuradiobutton_s	synceveryframe;
	menuradiobutton_s	forcemodel;
	menulist_s			drawteamoverlay;
    menulist_s packetDup,teamPoiSize;
	menuradiobutton_s	allowdownload;
	menuradiobutton_s	consoleChat;
        menuradiobutton_s       chatbeep;
        menuradiobutton_s       teamchatbeep;
    menutext_s back,pageButton,previousButton,hudEditor,weaponAssets,sections[4];
    qboolean assetUnavailable;
    menuradiobutton_s teamPOI,mapAmbience,damageNumbers,damageWeapon[8];
    menulist_s damageColors, healthFeedbackColor[2];
    menulist_s healthFeedback[2];
    menuslider_s healthFeedbackSliders[2][4];
    menulist_s weaponDisplay,playerShadows,headAnimation[2],gibStyle;
    menuradiobutton_s gibbing,hitBlood,bloodDecals,weaponBlood,bloodMaterials,endShot,muzzleFlash,awards[2];
    menuradiobutton_s autoRecording,replayDownload,liveHighlights,raceGhost;
    menuslider_s gunPosition[3];
    menulist_s cosmeticDensity[2];
    menulist_s weaponEffects;
    menuslider_s effectControl[EFFECT_CONTROL_COUNT];
    menuslider_s bloodParticles;
    int page,firstControl,controlCount;

} preferences_t;

static preferences_t s_preferences;
#include "../qcommon/ova_runtime119_player_palette.h"
#include "ova_damage_options.inc"
static const struct {const char *cvar,*label,*initial;} effectControls[EFFECT_CONTROL_COUNT]={
    {"cg_explosionSize","Explosion size (%)","100"}, {"cg_explosionOpacity","Explosion opacity","50"},
    {"cg_rocketFlameSize","Rocket flame size (%)","100"}, {"cg_rocketFlameOpacity","Rocket flame opacity","50"},
    {"cg_railSize","Rail beam size (%)","50"}, {"cg_railOpacity","Rail beam opacity","50"},
    {"cg_plasmaSize","Plasma ball size (%)","50"}, {"cg_plasmaOpacity","Plasma ball opacity","50"},
    {"cg_lightningSize","Lightning size (%)","50"}, {"cg_lightningOpacity","Lightning opacity","50"},
    {"cg_decalSize","Wall decal size (%)","50"}, {"cg_decalOpacity","Wall decal opacity","100"},
    {"cg_weaponLight","Projectile / flash (%)","70"}
};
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

static const char *teamoverlay_names[] =
{
	"off",
	"upper right",
	"lower right",
	"lower left",
	"Below scores",
	NULL
};

static void Preferences_SetMenuItems( void ) {
    s_preferences.teamPoiSize.curvalue=(int)Com_Clamp(0,4,trap_Cvar_VariableValue("cg_friendHudMarkerSize")*2-1.5f);
    s_preferences.teamPOI.curvalue=trap_Cvar_VariableValue("cg_friendHudMarker")!=0;
	s_preferences.simpleitems.curvalue		= trap_Cvar_VariableValue( "cg_simpleItems" ) != 0;
        s_preferences.alwaysweaponbar.curvalue		= trap_Cvar_VariableValue( "cg_alwaysWeaponBar" ) != 0;
	s_preferences.brass.curvalue			= trap_Cvar_VariableValue( "cg_brassTime" ) != 0;
	s_preferences.wallmarks.curvalue		= trap_Cvar_VariableValue( "cg_marks" ) != 0;
    s_preferences.identifytarget.curvalue=(int)Com_Clamp(0,2,trap_Cvar_VariableValue("cg_drawCrosshairNames"));
    s_preferences.lagometer.curvalue=(int)Com_Clamp(0,2,trap_Cvar_VariableValue("cg_lagometer"));
    s_preferences.latencyStats.curvalue=trap_Cvar_VariableValue("r_latencyStats")>0;
    s_preferences.fpsDisplay.curvalue=(int)Com_Clamp(0,3,trap_Cvar_VariableValue("cg_drawFPS"));
    s_preferences.incomingDamage.curvalue=(int)Com_Clamp(0,3,trap_Cvar_VariableValue("cg_hudDamageIndicator"));
	s_preferences.dynamiclights.curvalue	= Com_Clamp(0,2,trap_Cvar_VariableValue( "r_dynamiclight" ));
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
#define AIM_EDITOR
#define AIM_ARCHIVE CVAR_ARCHIVE
#define AIM_WHITE uis.whiteShader
#include "../qcommon/reticle.h"
#include "../qcommon/aim_draw.h"

#define AIM_CTRL 3600
#define AIM_SAVE 3700
#define AIM_CLEAR 3701
typedef struct { int id;const char *title; } aimRow;
static const aimRow aimRows[]={
    {A_Draw,"Enabled"}, {A_Pattern,"Local PNG"}, {A_Scale,"Pixel scale"},
    {A_Thickness,"Thickness"}, {A_Length,"Length"}, {A_Gap,"Gap"}, {A_T,"T shape"},
    {A_Dot,"Center dot"}, {A_DotSize,"Dot size"}, {A_DotAlpha,"Dot opacity (%)"},
    {A_Red,"Fill red"},{A_Green,"Fill green"},{A_Blue,"Fill blue"},{A_InnerAlpha,"Fill opacity (%)"},
    {A_Outline,"Outline"},{A_OutlineThickness,"Outline width"},{A_OutlineAlpha,"Outline opacity (%)"},
    {A_EdgeRed,"Outline red"},{A_EdgeGreen,"Outline green"},{A_EdgeBlue,"Outline blue"}
};
static const char *aimSwitch[]={"Off","On",NULL};
static const char *aimWeapons[]={"Global","Gauntlet","Machine Gun","Shotgun","Grenade Launcher","Rocket Launcher","Lightning Gun","Railgun","Plasma Gun","BFG","Grapple","Nailgun","Proximity Launcher","Chaingun",NULL};
static menuslider_s aimSliders[A_COUNT];
static menulist_s aimChoices[A_COUNT+2];
static menuaction_s aimCommit[2];
static float aimEdit[A_COUNT];
static int aimOwn;
static void Preferences_ReadAim(void) {
    int i;
    aimOwn=Aim_Weapon(aimChoices[A_COUNT].curvalue,aimEdit);
    for(i=0;i<A_COUNT;i++){
        if(!aimOwn)aimEdit[i]=Aim_Value(i);
        if(aimRules[i].hi==1 && aimRules[i].factor==1)aimChoices[i].curvalue=(int)aimEdit[i];
        else aimSliders[i].curvalue=aimEdit[i]*aimRules[i].factor;
    }
}

static int Preferences_ControlCategory(menucommon_s *item) {
    if(item->id>=AIM_CTRL && item->id<=AIM_CLEAR){
        int id=item->id-AIM_CTRL;
        if(id<A_COUNT && aimEdit[A_Pattern] && (id==A_T || id==A_Thickness ||
            id==A_Length || id==A_Gap || id==A_OutlineThickness ||
            (id>=A_Dot && id<=A_DotAlpha)))return 4;
        return 0;
    }
    if((item->id>=2100 && item->id<=2108) ||
       (item->id>=ID_HEALTH_FEEDBACK && item->id<ID_HEALTH_FEEDBACK_END))return 1;
    switch(item->id) {
    case ID_IDENTIFYTARGET:case ID_LAGOMETER:case ID_FPS_DISPLAY:case ID_LATENCY_STATS:case ID_INCOMING_DAMAGE:return 1;
    case ID_SIMPLEITEMS:case ID_WEAPONBAR:case ID_FORCEMODEL:case ID_DRAWTEAMOVERLAY:
    case ID_TEAMPOI:case ID_TEAMPOI_SIZE:case ID_DAMAGENUMBERS:case ID_HUDHEAD:case ID_SCOREHEAD:case ID_HUDAWARDS:case ID_PLAYERAWARDS:return 1;
    case ID_WEAPON_EFFECTS:case ID_WALLMARKS:case ID_EJECTINGBRASS:case ID_DYNAMICLIGHTS:
    case ID_EFFECTCONTROL:case ID_EFFECTCONTROL+1:case ID_EFFECTCONTROL+2:case ID_EFFECTCONTROL+3:
    case ID_EFFECTCONTROL+4:case ID_EFFECTCONTROL+5:case ID_EFFECTCONTROL+6:case ID_EFFECTCONTROL+7:case ID_EFFECTCONTROL+8:case ID_EFFECTCONTROL+9:case ID_EFFECTCONTROL+10:case ID_EFFECTCONTROL+11:case ID_EFFECTCONTROL+12:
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
        else if(item->id==AIM_SAVE-1) {
            int n;
            for(n=count;n>0;n--)rows[n]=rows[n-1];
            rows[0]=item;count++;
        } else if((item->id==AIM_SAVE || item->id==AIM_CLEAR) && !aimChoices[A_COUNT].curvalue) {
            item->flags|=QMF_HIDDEN|QMF_INACTIVE;
        } else rows[count++]=item;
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
    s_preferences.menu.scrollSplit=group && count>7?(count+1)/2:0;
    if(group==3)for(i=1;i<count;i++)
        if(rows[i]->id==ID_GUNZ){s_preferences.menu.scrollSplit=i+1<count?i+1:0;break;}
    UI_OVAScrollConfigure(&s_preferences.menu,rows,count,174,395,OVA_DENSE_STEP);
}
void UI_OVAAssetUnavailable(void) {
    s_preferences.assetUnavailable = qtrue;
}

static const ovaSettingHelp_t gameHelp[]={
            {2108,"Choose damage number colors.","cg_damagePlumColors",NULL},
            {ID_FORCEMODEL,"Use your model for everyone.","cg_forcemodel",NULL},
            {ID_SIMPLEITEMS,"Show pickups as icons.","cg_simpleItems",NULL},
            {ID_IDENTIFYTARGET,"Show the names above players.","cg_drawCrosshairNames",NULL},
            {ID_LAGOMETER,"Show the connection and packet timing graph.","cg_lagometer",NULL},
            {ID_LATENCY_STATS,"Show Vulkan driver latency when available.","r_latencyStats",NULL},
            {ID_FPS_DISPLAY,"Show frame rate on screen.","cg_drawFPS",NULL},
            {ID_INCOMING_DAMAGE,"Show where incoming hits came from.","cg_hudDamageIndicator",NULL},
            {ID_TEAMPOI_SIZE,"Height of the teammate V in screen pixels.","cg_friendHudMarkerSize","1 to 3"},
            {ID_TEAMPOI,"Show a HUD marker for teammates.","cg_friendHudMarker",NULL},
            {ID_DAMAGENUMBERS,"Show hit damage for the enabled weapons.","cg_damagePlums","0 / weapon list"},
            {ID_WEAPONBAR,"Keep the weapon bar visible.","cg_alwaysWeaponBar",NULL},
            {ID_DRAWTEAMOVERLAY,"Show teammates' status and position.","cg_drawTeamOverlay",NULL},
            {ID_HUDHEAD,"Animate the portrait on the HUD.","cg_hudHeadAnimation",NULL},
            {ID_SCOREHEAD,"Animate portraits on the scoreboard.","cg_scoreboardHeadAnimation",NULL},
            {ID_HUDAWARDS,"Show your medals on the HUD.","cg_drawRewards",NULL},
            {ID_PLAYERAWARDS,"Show medals above players.","cg_drawPlayerAwards",NULL},
            {ID_WALLMARKS,"Show impact marks on walls and floors.","cg_marks",NULL},
            {ID_DYNAMICLIGHTS,"Light nearby surfaces with weapon fire.","r_dynamiclight","0 off, 1 classic, 2 modern"},
            {ID_EJECTINGBRASS,"Show ejected shell casings.","cg_brassTime","0 / duration in ms"},
            {ID_WEAPON_EFFECTS,"Modern uses Vulkan depth effects. Other render paths stay classic.","r_weaponEffects","0 or 1"},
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
            {ID_LIVEHIGHLIGHTS,"Watch up to three highlights after the match.","cl_ovaLiveHighlights",NULL},
            {ID_REPLAYDOWNLOAD,"Save a finished replay from a supporting server.","cl_replayAutoDownload",NULL},
            {ID_RACEGHOST,"Show your best run as a ghost during Race.","cg_raceGhost",NULL},
            {ID_ENDSHOT,"Save a screenshot of the final scoreboard.","cl_autoEndScoreboardShot",NULL}
        };
static void Preferences_MenuDraw(void) {
    Menu_Draw(&s_preferences.menu);
    UI_OVADrawResets(&s_preferences.menu);
    if(Preferences_ActiveGroup()==0)Preferences_DrawCrosshairPreview();
    {

        const menucommon_s *item=Menu_ItemAtCursor(&s_preferences.menu);
        int i;
        if(item && item->id>=AIM_CTRL && item->id<AIM_CTRL+A_COUNT){
            UI_OVADrawSettingHelp(item,aimChoices[A_COUNT].curvalue?"Changes apply to this weapon only.":"Global applies to weapons without an override.",aimRules[item->id-AIM_CTRL].key,NULL);
            return;
        }
        for(i=0;i<EFFECT_CONTROL_COUNT;i++)if(item==&s_preferences.effectControl[i].generic) {
            UI_OVADrawSettingHelp(item,i==EFFECT_CONTROL_COUNT-1?"Brightness of projectile lights and muzzle flashes with dynamic lights on.":
                (i%2?"Zero hides the effect. Decals keep their normal lifetime.":"50 is normal size. Zero hides the effect."),effectControls[i].cvar,NULL);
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
        UI_OVAMenuSettingHelp(&s_preferences.menu,gameHelp,(int)(sizeof(gameHelp)/sizeof(gameHelp[0])));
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
    int id=((menucommon_s*)ptr)->id;
	if( notification != QM_ACTIVATED ) {
		return;
	}

    if(id>=AIM_SAVE-1 && id<=AIM_CLEAR){
        int w=aimChoices[A_COUNT].curvalue;
        if(w && id!=AIM_SAVE-1)Aim_Assign(w,id==AIM_CLEAR);
        Preferences_ReadAim();
        Preferences_UpdatePage();
        return;
    }
    if(id>=AIM_CTRL && id<AIM_CTRL+A_COUNT){
        int w=aimChoices[A_COUNT].curvalue, k=id-AIM_CTRL;
        int enabled=k>=A_EdgeRed?A_Outline:A_Draw;
        float value=((menucommon_s*)ptr)->type==MTYPE_SLIDER?aimSliders[k].curvalue/aimRules[k].factor:aimChoices[k].curvalue;
        aimEdit[k]=Aim_Limit(k,value);
        if(k>=A_Red)aimEdit[enabled]=1;
        if(w){
            char packed[AIM_BYTES];
            if(!aimOwn)Aim_Assign(w,0);
            Aim_Pack(aimEdit,packed);
            trap_Cvar_Set(va("cg_aimProfile%d",w),packed);
        }else{
            trap_Cvar_SetValue(aimRules[k].key,aimEdit[k]);
            if(k>=A_Red)trap_Cvar_SetValue(aimRules[enabled].key,1);
        }
        Preferences_ReadAim();
        if(k==A_Pattern)Preferences_UpdatePage();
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
        trap_Cmd_ExecuteText(EXEC_APPEND,s_preferences.replayDownload.curvalue?
            "set cl_replayAutoDownload 1\n":"set cl_replayAutoDownload 0\n");
        break;
    case ID_LIVEHIGHLIGHTS:
        trap_Cmd_ExecuteText(EXEC_APPEND,s_preferences.liveHighlights.curvalue?
            "set cl_ovaLiveHighlights 1\n":"set cl_ovaLiveHighlights 0\n");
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
    case ID_EFFECTCONTROL:case ID_EFFECTCONTROL+1:case ID_EFFECTCONTROL+2:case ID_EFFECTCONTROL+3:
    case ID_EFFECTCONTROL+4:case ID_EFFECTCONTROL+5:case ID_EFFECTCONTROL+6:case ID_EFFECTCONTROL+7:case ID_EFFECTCONTROL+8:case ID_EFFECTCONTROL+9:case ID_EFFECTCONTROL+10:case ID_EFFECTCONTROL+11:case ID_EFFECTCONTROL+12:
        {int kind=((menucommon_s*)ptr)->id-ID_EFFECTCONTROL;
         trap_Cvar_SetValue(effectControls[kind].cvar,s_preferences.effectControl[kind].curvalue);}break;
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
    case ID_TEAMPOI_SIZE:
        trap_Cvar_SetValue("cg_friendHudMarkerSize",1+.5f*s_preferences.teamPoiSize.curvalue);break;
    case ID_TEAMPOI:
        trap_Cvar_SetValue("cg_friendHudMarker",s_preferences.teamPOI.curvalue);break;
    case ID_PREFERENCESPREVIOUS:
        if(s_preferences.page>Preferences_GroupFirstPage(Preferences_ActiveGroup()))s_preferences.page--;
        Preferences_UpdatePage();break;
    case ID_PREFERENCESPAGE:
        if(s_preferences.page+1<Preferences_GroupFirstPage(Preferences_ActiveGroup()+1))s_preferences.page++;
        Preferences_UpdatePage();
        break;
        case ID_WEAPON_EFFECTS:
        trap_Cvar_SetValue("r_weaponEffects",s_preferences.weaponEffects.curvalue);break;
    case ID_MUZZLEFLASH:
            trap_Cvar_SetValue("cg_muzzleFlash",s_preferences.muzzleFlash.curvalue!=0);break;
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
        vec4_t color4;
        color4[0]=aimEdit[A_Red];color4[1]=aimEdit[A_Green];color4[2]=aimEdit[A_Blue];
        color4[3]=1;
        {
            vec4_t panel={.24f,.27f,.31f,1};
            UI_FillRect(OVA_UI_CONTENT_LEFT,174,161,216,panel);
            UI_DrawString(133,184,"PREVIEW",UI_CENTER|UI_SMALLFONT,text_color_disabled);
            UI_DrawString(133,210,aimWeapons[aimChoices[A_COUNT].curvalue],UI_CENTER|UI_SMALLFONT,text_color_normal);
            UI_DrawString(133,342,aimOwn?"Weapon override":aimChoices[A_COUNT].curvalue?"Uses global":"Default for all",UI_CENTER|UI_SMALLFONT,text_color_normal);
            UI_DrawString(133,370,"PIXELS 1:1",UI_CENTER|UI_SMALLFONT,text_color_normal);
        }
        trap_R_SetColor(color4);
    {
        float px=133*uis.xscale+uis.bias,py=285*uis.yscale;
        float v[A_COUNT];
        int i;
        for(i=0;i<A_COUNT;i++)v[i]=aimEdit[i];
        Aim_Draw(v,aimOwn,px,py,1,color4);
    }
    trap_R_SetColor(NULL);
}

static sfxHandle_t Preferences_MenuKey(int key) {
    if(UI_OVAResetKey(&s_preferences.menu,key))return menu_move_sound;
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
    int i,y;
    qboolean shadowLimited=Preferences_ServerShadowLimit();
        
        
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
	{
        static const char *modes[]={"OFF","CLASSIC","MODERN",NULL};
        s_preferences.dynamiclights.itemnames=modes;
    }
    s_preferences.dynamiclights.generic.type      = MTYPE_SPINCONTROL;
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
    memset(aimChoices,0,sizeof(aimChoices));
    memset(aimSliders,0,sizeof(aimSliders));
    for(i=0;i<(int)(sizeof(aimRows)/sizeof(aimRows[0]))+1;i++){
        int action=i>=(int)(sizeof(aimRows)/sizeof(aimRows[0]));
        int id=action?A_COUNT+i-(int)(sizeof(aimRows)/sizeof(aimRows[0])):aimRows[i].id;
        const aimRule *r=action?NULL:&aimRules[id];
        int pick=action || (r->hi==1 && r->factor==1);
        menucommon_s *item=pick?&aimChoices[id].generic:&aimSliders[id].generic;
        if(!action)UI_SetDefaultCvar(r->key,r->initial);
        item->type=pick?MTYPE_SPINCONTROL:MTYPE_SLIDER;
        item->name=action?"Edit crosshair for":aimRows[i].title;
        item->flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
        item->callback=Preferences_Event;
        item->id=action?AIM_SAVE-1:AIM_CTRL+id;
        item->x=PREFERENCES_X_POS;item->y=188;
        if(pick){
            aimChoices[id].itemnames=action?aimWeapons:aimSwitch;
            aimChoices[id].curvalue=action?0:(int)Aim_Value(id);
        }else{
            aimSliders[id].minvalue=r->lo*r->factor;aimSliders[id].maxvalue=r->hi*r->factor;
            aimSliders[id].curvalue=Aim_Value(id)*r->factor;
        }
        Menu_AddItem(&s_preferences.menu,item);
    }
    Preferences_ReadAim();
    memset(aimCommit,0,sizeof(aimCommit));
    for(i=0;i<2;i++){
        menucommon_s *item=&aimCommit[i].generic;
        item->type=MTYPE_ACTION;item->flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
        item->name=i?"Remove override and use global":"Copy global to this weapon";
        item->callback=Preferences_Event;item->id=AIM_SAVE+i;
        Menu_AddItem(&s_preferences.menu,item);
    }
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
    s_preferences.teamPoiSize.generic.type=MTYPE_SPINCONTROL;
    s_preferences.teamPoiSize.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    s_preferences.teamPoiSize.generic.name="Teammate POI size:";
    s_preferences.teamPoiSize.generic.id=ID_TEAMPOI_SIZE;
    s_preferences.teamPoiSize.generic.callback=Preferences_Event;
    s_preferences.teamPoiSize.itemnames=poiSizeChoices;
    Menu_AddItem(&s_preferences.menu,&s_preferences.teamPoiSize);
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
        trap_Cvar_Register(NULL,"cg_gibStyle","0",CVAR_ARCHIVE);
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
        int kind;
        static const char *styles[]={"Classic","Modern",NULL};
        menulist_s *style=&s_preferences.weaponEffects;
        trap_Cvar_Register(NULL,"r_weaponEffects","0",CVAR_ARCHIVE);
        style->generic.type=MTYPE_SPINCONTROL;style->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
        style->generic.name="Weapon effects:";style->generic.id=ID_WEAPON_EFFECTS;
        style->generic.callback=Preferences_Event;style->generic.x=360;style->generic.y=350;
        style->itemnames=styles;style->curvalue=Com_Clamp(0,1,trap_Cvar_VariableValue("r_weaponEffects"));
        Menu_AddItem(&s_preferences.menu,style);
        for(kind=0;kind<EFFECT_CONTROL_COUNT;kind++) {
            menuslider_s *item=&s_preferences.effectControl[kind];
            trap_Cvar_Register(NULL,effectControls[kind].cvar,effectControls[kind].initial,CVAR_ARCHIVE);
            item->generic.type=MTYPE_SLIDER;item->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
            item->generic.name=effectControls[kind].label;item->generic.id=ID_EFFECTCONTROL+kind;
            item->generic.callback=Preferences_Event;item->generic.x=360;item->generic.y=350;
            item->minvalue=0;item->maxvalue=100;
            item->curvalue=Com_Clamp(0,100,trap_Cvar_VariableValue(effectControls[kind].cvar));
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
        menuradiobutton_s *clips=&s_preferences.liveHighlights;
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
        clips->generic=record->generic;
        clips->generic.name="Match Highlights:";
        clips->generic.id=ID_LIVEHIGHLIGHTS;
        clips->curvalue=trap_Cvar_VariableValue("cl_ovaLiveHighlights")!=0;
        Menu_AddItem(&s_preferences.menu,clips);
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
    s_preferences.hudEditor.generic.type=MTYPE_PTEXT;
    s_preferences.hudEditor.generic.callback=Preferences_Event;
    s_preferences.hudEditor.generic.y=442;
    s_preferences.hudEditor.style=UI_CENTER|UI_SMALLFONT;
    s_preferences.hudEditor.color=color_white;
    s_preferences.hudEditor.generic.id = ID_HUD_EDITOR;
    s_preferences.hudEditor.generic.flags = QMF_CENTER_JUSTIFY | QMF_PULSEIFFOCUS;
    s_preferences.hudEditor.generic.x = 108;
    s_preferences.hudEditor.string = "HUD EDITOR";
    Menu_AddItem(&s_preferences.menu, &s_preferences.hudEditor);
    s_preferences.weaponAssets = s_preferences.hudEditor;
    s_preferences.weaponAssets.generic.x = 540;
    s_preferences.weaponAssets.generic.id = ID_WEAPON_ASSETS_MENU;
    s_preferences.weaponAssets.string = "WEAPON ASSETS";
    Menu_AddItem(&s_preferences.menu, &s_preferences.weaponAssets);

    Preferences_SetMenuItems();
    UI_OVAReadDefaults(&s_preferences.menu,gameHelp,sizeof(gameHelp)/sizeof(gameHelp[0]),1);
    {
        int k,j;
        UI_OVARowDefault(&s_preferences.weaponEffects.generic,0);
        for(k=0;k<EFFECT_CONTROL_COUNT;k++)
            UI_OVARowDefault(&s_preferences.effectControl[k].generic,atof(effectControls[k].initial));
        UI_OVARowDefault(&s_preferences.bloodParticles.generic,atof(bloodParticleDefault));
        for(k=0;k<A_COUNT;k++) {
            const float v=atof(aimRules[k].initial)*aimRules[k].factor;
            if(aimRules[k].hi==1 && aimRules[k].factor==1)UI_OVARowDefault(&aimChoices[k].generic,v);
            else UI_OVARowDefault(&aimSliders[k].generic,v);
        }
        for(k=0;k<2;k++) {
            UI_OVARowDefault(&s_preferences.healthFeedback[k].generic,2);
            UI_OVARowDefault(&s_preferences.healthFeedbackColor[k].generic,1);
            for(j=0;j<HEALTH_FEEDBACK_CONTROLS-2;j++)
                UI_OVARowDefault(&s_preferences.healthFeedbackSliders[k][j].generic,
                    atof(ovaHealthFeedbackSliders[j].fallback)*ovaHealthFeedbackSliders[j].units);
        }
        for(k=0;k<8;k++)UI_OVARowDefault(&s_preferences.damageWeapon[k].generic,1);
    }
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
