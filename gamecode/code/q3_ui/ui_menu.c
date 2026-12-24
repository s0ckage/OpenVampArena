/* OpenVampArena runtime.12 main menu */
#include "ui_local.h"

#define ID_PLAY       100
#define ID_SETTINGS   101
#define ID_QUIT       102
#define ID_RESUME     103
#define ID_PLAYER     104
#define ID_CONTROLS   105
#define ID_REPLAYS    106
#define ID_CLASSIC    107
#define ID_RACE       108
#define OVA_MENU_X    320
#define OVA_MENU_STEP 28
extern void UI_OVAConceptBackground(qboolean main);

typedef struct {
    menuframework_s menu;
    menutext_s play;
    menutext_s resume;
    menutext_s settings;
    menutext_s player;
    menutext_s controls;
    menutext_s classic,race;
    menutext_s replays;
    menutext_s quit;
    qhandle_t startImage;
    sfxHandle_t introShotgun;
} ovaMainMenu_t;
static ovaMainMenu_t s_ovaMain;
qboolean OVA_IsRootMenu(menuframework_s *menu) { return menu == &s_ovaMain.menu; }
/* The last ink row of the 1440px title is 63px below its centre.
 * Grow from that baseline, independently of the actor and debris. */
#define INTRO_TYPE_SCALE (.68f*OVA_INTRO_SCALE)
#define INTRO_TYPE_HEIGHT ((.036f+(.68f-.59f)*(63.0f/1440.0f))*OVA_INTRO_SCALE)
#define INTRO_FOOT (.1255f*OVA_INTRO_SCALE)
#define OVA_TITLE_HOLD_END_MS 2410
#define OVA_TITLE_FADEOUT_END_MS 2920
#define OVA_MENU_REVEAL_END_MS 3450
static int ovaIntroStart = -1;
static qboolean ovaIntroDone = qfalse;
static qboolean ovaIntroShotPlayed = qfalse;
/* Existing cue:42990 frames at44100Hz (974.83ms), including reload. */
static qboolean ovaMenuMusicStarted = qfalse;
static menucommon_s *ovaPendingClick = NULL;

static void OVA_DrawBrandBackground( qhandle_t shader ) {
    float screenAspect, imageAspect = (shader == s_ovaMain.startImage) ? (16.0f / 9.0f) : (3344.0f / 1882.0f);
    float s0=0.0f,s1=1.0f,t0=0.0f,t1=1.0f,visible;
    if(!shader || uis.glconfig.vidWidth<=0 || uis.glconfig.vidHeight<=0) return;
    screenAspect=(float)uis.glconfig.vidWidth/(float)uis.glconfig.vidHeight;
    if(screenAspect>imageAspect){ visible=imageAspect/screenAspect; t0=(1.0f-visible)*0.5f; t1=1.0f-t0; }
    else if(screenAspect<imageAspect){ visible=screenAspect/imageAspect; s0=(1.0f-visible)*0.5f; s1=1.0f-s0; }
    trap_R_SetColor(NULL);
    if(shader == s_ovaMain.startImage){
        float width=(float)uis.glconfig.vidWidth;
        float height=width/imageAspect;
        vec4_t pureBlack={0,0,0,1};
        if(height > uis.glconfig.vidHeight){ height=(float)uis.glconfig.vidHeight; width=height*imageAspect; }
        trap_R_SetColor(pureBlack);
        trap_R_DrawStretchPic(0,0,uis.glconfig.vidWidth,uis.glconfig.vidHeight,0,0,0,0,uis.whiteShader);
        trap_R_SetColor(NULL);
        trap_R_DrawStretchPic((uis.glconfig.vidWidth-width*INTRO_TYPE_SCALE)*.5f,
            uis.glconfig.vidHeight*.5f+height*(INTRO_FOOT-INTRO_TYPE_HEIGHT-INTRO_TYPE_SCALE*.5f),
            width*INTRO_TYPE_SCALE,height*INTRO_TYPE_SCALE,0,0,1,1,shader);
    } else {
        trap_R_DrawStretchPic(0,0,uis.glconfig.vidWidth,uis.glconfig.vidHeight,s0,t0,s1,t1,shader);
    }
}
static void OVA_DrawBrandBackgroundAlpha( qhandle_t shader, float alpha ) {
    float screenAspect, imageAspect = (shader == s_ovaMain.startImage) ? (16.0f / 9.0f) : (3344.0f / 1882.0f);
    float s0=0.0f,s1=1.0f,t0=0.0f,t1=1.0f,visible;
    vec4_t color={1.0f,1.0f,1.0f,1.0f};
    if(!shader || uis.glconfig.vidWidth<=0 || uis.glconfig.vidHeight<=0) return;
    if(alpha<0.0f) alpha=0.0f;
    if(alpha>1.0f) alpha=1.0f;
    color[3]=alpha;
    if(shader == s_ovaMain.startImage){
        float width=(float)uis.glconfig.vidWidth;
        float height=width/imageAspect;
        vec4_t pureBlack={0.0f,0.0f,0.0f,1.0f};
        if(height > uis.glconfig.vidHeight){ height=(float)uis.glconfig.vidHeight; width=height*imageAspect; }
        /* OPENVAMPARENA_RUNTIME109_INTRO_BORDER: outside the uncropped title image
         * remains true black for the entire fade; only the image itself changes alpha. */
        trap_R_SetColor(pureBlack);
        trap_R_DrawStretchPic(0,0,uis.glconfig.vidWidth,uis.glconfig.vidHeight,0,0,0,0,uis.whiteShader);
        trap_R_SetColor(color);
        trap_R_DrawStretchPic(((float)uis.glconfig.vidWidth-width)*0.5f,((float)uis.glconfig.vidHeight-height)*0.5f,width,height,0,0,1,1,shader);
        trap_R_SetColor(NULL);
        return;
    }
    screenAspect=(float)uis.glconfig.vidWidth/(float)uis.glconfig.vidHeight;
    if(screenAspect>imageAspect){ visible=imageAspect/screenAspect; t0=(1.0f-visible)*0.5f; t1=1.0f-t0; }
    else if(screenAspect<imageAspect){ visible=screenAspect/imageAspect; s0=(1.0f-visible)*0.5f; s1=1.0f-s0; }
    trap_R_SetColor(color);
    trap_R_DrawStretchPic(0,0,uis.glconfig.vidWidth,uis.glconfig.vidHeight,s0,t0,s1,t1,shader);
    trap_R_SetColor(NULL);
}
static void OVA_DrawBlackBackground(void){
    vec4_t pureBlack={0.0f,0.0f,0.0f,1.0f};
    trap_R_SetColor(pureBlack);
    trap_R_DrawStretchPic(0,0,uis.glconfig.vidWidth,uis.glconfig.vidHeight,0,0,0,0,uis.whiteShader);
    trap_R_SetColor(NULL);
}
static void OVA_DrawBlackOverlay(float alpha){
    vec4_t c={0.0f,0.0f,0.0f,1.0f};
    if(alpha<0.0f) alpha=0.0f;
    if(alpha>1.0f) alpha=1.0f;
    c[3]=alpha;
    trap_R_SetColor(c);
    trap_R_DrawStretchPic(0,0,uis.glconfig.vidWidth,uis.glconfig.vidHeight,0,0,0,0,uis.whiteShader);
    trap_R_SetColor(NULL);
}
#include "ova_rx09212_intro_state.inc"
static void OVA_StartMenuMusicOnce(void){
    static const char track[] = "sound/openvamparena/MainMenuIntro.ogg";
    if(ovaMenuMusicStarted || trap_Cvar_VariableValue("ova_startupIntroState")>=2.0f) return;
    /* Escape can skip during the launcher handoff.
     * State lives in the engine across UI reloads, never in the profile. */
    if(trap_FS_FOpenFile(track,NULL,FS_READ)<=0) {
        ovaMenuMusicStarted=qtrue;
        Com_Printf("WARNING: missing intro music %s\n",track);
        return;
    }
    ovaMenuMusicStarted=qtrue;
    trap_Cvar_Set("ova_startupIntroState","2");
    trap_S_StartBackgroundTrack(track, track);
    if(trap_Cvar_VariableValue("developer"))
        Com_Printf("OVA_INTRO_MUSIC time=%d gain=%.3f\n",uis.realtime,trap_Cvar_VariableValue("s_introVolume"));
}
#include "ova_title_scene.inc"
static void OVA_MainMenu_Draw(void){
    int postAudio;
    float phase;
    if (trap_Cvar_VariableValue("cl_ovaFirstRunWindow")) {
        OVA_DrawBlackBackground();
        UI_OVADrawStartupHeader();
        return;
    }
    trap_Cvar_Set("ova_titleMenuActive","1");
    if(ovaIntroStart<0){
        OVA_DrawBlackBackground();
        IntroPrepare();
        ovaIntroStart=uis.realtime;
        /* Log readiness immediately; startup wait/quit queues must not starve it. */
        Com_Printf("OVA_MENU_READY\nOVA_INTRO_FIRST_DRAW\n");
        return;
    }
    /* A launcher or another application may retain focus. Never leave
     * the first black frame covering the menu indefinitely. */
    if(!ovaIntroDone && introClock==0 && uis.realtime-ovaIntroStart>=6000 &&
       !OVA_StartupIntroFocused()) {
        ovaIntroDone=qtrue;
        trap_Cvar_Set("ova_titleIntroDone","1");
        trap_Cvar_Set("ova_startupIntroState","2");
        Com_Printf("OVA_INTRO_FOCUS_TIMEOUT\n");
    }
    if(!ovaIntroDone) {
        int delta=uis.realtime-introPrevious;
        introPrevious=uis.realtime;
        /* A visible client must not stay black just because a launcher
         * retained keyboard focus. The mixer still owns mute policy. */
        if(delta>0 && (OVA_StartupIntroFocused() ||
            (uis.realtime-ovaIntroStart>=1200 && !trap_Cvar_VariableValue("com_minimized"))))
            introClock+=delta<66?delta:66;
        OVA_DrawBlackBackground();
        if(introClock<introHit) {
            IntroRunner();
            return;
        }
        if(!ovaIntroShotPlayed) {
            ovaIntroShotPlayed=qtrue;
            trap_Cvar_Set("ova_startupIntroState","1");
            if(s_ovaMain.introShotgun && trap_Cvar_VariableValue("s_ovaAudioActive"))
                trap_S_StartLocalSound(s_ovaMain.introShotgun,CHAN_AUTO);
        }
        postAudio=introClock-introHit;
        OVA_StartMenuMusicOnce();
        if(postAudio<OVA_TITLE_FADEOUT_END_MS) {
            OVA_DrawBrandBackground(s_ovaMain.startImage);
            IntroImpact(postAudio);
            if(postAudio>OVA_TITLE_HOLD_END_MS)
                OVA_DrawBlackOverlay((float)(postAudio-OVA_TITLE_HOLD_END_MS)/
                    (OVA_TITLE_FADEOUT_END_MS-OVA_TITLE_HOLD_END_MS));
            return;
        }
        if(postAudio<OVA_MENU_REVEAL_END_MS){
            phase=(float)(postAudio-OVA_TITLE_FADEOUT_END_MS)/(OVA_MENU_REVEAL_END_MS-OVA_TITLE_FADEOUT_END_MS);
            UI_OVAConceptBackground(qtrue);
            Menu_Draw(&s_ovaMain.menu);
            OVA_DrawBlackOverlay(1.0f-phase);
            return;
        }

        ovaIntroDone=qtrue;
        /* Keep current user music volume after the intro. */
        trap_Cmd_ExecuteText(EXEC_APPEND,"echo OVA_INTRO_COMPLETE\n");
        trap_Cvar_Set("ova_titleIntroDone","1");
    }

    UI_OVAConceptBackground(qtrue);
    Menu_Draw(&s_ovaMain.menu);
}
static void OVA_MainQuitConfirm(qboolean result) {
    if(result)trap_Cmd_ExecuteText(EXEC_APPEND,"quit\n");
}
static void OVA_MainMenu_Event(void *ptr,int event){
    if(event!=QM_ACTIVATED) return;
    switch(((menucommon_s*)ptr)->id){
    case ID_PLAY:
        trap_Cvar_Set("ova_titleMenuActive","0");
        UI_ModeServersMenu(0);
        break;
    case ID_CLASSIC: trap_Cvar_Set("ova_titleMenuActive","0"); UI_ModeServersMenu(1); break;
    case ID_RACE: trap_Cvar_Set("ova_titleMenuActive","0"); UI_ModeServersMenu(2); break;
    case ID_PLAYER: UI_OVANameMenu(); break;
    case ID_CONTROLS: trap_Cvar_Set("ova_titleMenuActive","0"); UI_ControlsMenu(); break;
    case ID_SETTINGS: trap_Cvar_Set("ova_titleMenuActive","0"); UI_SetupMenu(); break;
    case ID_REPLAYS: trap_Cvar_Set("ova_titleMenuActive","0"); UI_DemosMenu(); break;
    case ID_RESUME:
        trap_Cvar_Set("ova_returnToTitle","0");
        if(UI_OVAInGameRoot() && uis.menusp>1)UI_PopMenu();
        else UI_InGameMenu();
        break;
    case ID_QUIT: UI_ConfirmMenu("EXIT GAME?",0,OVA_MainQuitConfirm); break;
    }
}
void MainMenu_Cache(void){
    s_ovaMain.introShotgun=trap_S_RegisterSound("sound/openvamparena/intro_shotgun.wav",qfalse);
    s_ovaMain.startImage=trap_R_RegisterShaderNoMip("gfx/openvamparena/start");
    if(!s_ovaMain.startImage) s_ovaMain.startImage=trap_R_RegisterShaderNoMip("gfx/openvamparena/start.png");
    /* runtime.84: do not register every arena levelshot here.  Doing so made
     * local map startup several times slower and touched invalid provider
     * previews before the requested map was actually loaded. */
}
qboolean UI_OVAMainPoint(menucommon_s *m,float x,float y) {
    float phase,inset=(m->right-m->left)*.05f;
    if(x<m->left || x>m->right || y<m->top || y>m->bottom || m->bottom<=m->top)return qfalse;
    phase=(y-m->top)/(m->bottom-m->top);
    return x>=m->left+inset*(1-phase) && x<=m->right-inset*phase;
}
static void OVA_MainMenu_ItemDraw(void *self){
    menutext_s *item = self;
    const menucommon_s *button = &item->generic;
    const vec4_t focus = {.36f, .043f, .10f, 1};
    vec4_t text = {.957f, .957f, .949f, 1};
    const qboolean active = Menu_ItemAtCursor(button->parent) == item;

    if(active)UI_OVADrawButtonPlate(button->left, button->top, button->right - button->left,
        button->bottom - button->top, focus);
    if (!UI_OVADisplayString(button->x, button->y, item->string, text, 16, 200, 1))
        UI_DrawString(button->x, button->y, item->string, UI_CENTER | UI_SMALLFONT, text);
}
static menucommon_s *OVA_MainMenu_MouseHit(void){
    int i;
    for(i=0;i<s_ovaMain.menu.nitems;i++){
        menucommon_s *m=(menucommon_s*)s_ovaMain.menu.items[i];
        if(UI_OVAMainPoint(m,uis.cursorx,uis.cursory))return m;
    }
    return NULL;
}
static sfxHandle_t OVA_MainMenu_Key(int key){
    menucommon_s *item;
    int next;
    if (trap_Cvar_VariableValue("cl_ovaFirstRunWindow")) return menu_null_sound;
    if(!ovaIntroDone){
        if(key==K_ESCAPE || (introClock>0 && (key==K_ENTER || key==K_KP_ENTER || key==K_MOUSE1))){
            ovaIntroDone=qtrue;
            OVA_StartMenuMusicOnce();
            trap_Cvar_Set("ova_titleIntroDone","1");
        }
        return menu_null_sound;
    }
    switch(key){
    case K_UPARROW:
    case K_KP_UPARROW:
        next=s_ovaMain.menu.cursor-1; if(next<0)next=s_ovaMain.menu.nitems-1;
        Menu_SetCursor(&s_ovaMain.menu,next); return menu_move_sound;
    case K_DOWNARROW:
    case K_KP_DOWNARROW:
        next=s_ovaMain.menu.cursor+1; if(next>=s_ovaMain.menu.nitems)next=0;
        Menu_SetCursor(&s_ovaMain.menu,next); return menu_move_sound;
    case K_ENTER:
    case K_KP_ENTER:
        item=(menucommon_s*)Menu_ItemAtCursor(&s_ovaMain.menu);
        return item?Menu_ActivateItem(&s_ovaMain.menu,item):menu_null_sound;
    case K_MOUSE1:
        item=OVA_MainMenu_MouseHit();
        if(!item)return menu_null_sound;
        Menu_SetCursorToItem(&s_ovaMain.menu,item);
        ovaPendingClick=NULL;
        return Menu_ActivateItem(&s_ovaMain.menu,item);
    case K_ESCAPE:
    case K_MOUSE4:
    case K_MOUSE2:
        if(UI_OVAInGameRoot() && uis.menusp>1) {
            OVA_MainMenu_Event(&s_ovaMain.resume,QM_ACTIVATED);
            return menu_out_sound;
        }
        /* Standalone title has no parent menu. */
        return menu_null_sound;
    default:
        return Menu_DefaultKey(&s_ovaMain.menu,key);
    }
}
static void OVA_InitMenuText(menutext_s *item,int id,int y,char *label){
    item->generic.type=MTYPE_PTEXT;
    item->generic.flags=QMF_CENTER_JUSTIFY|QMF_NODEFAULTINIT;
    item->generic.x=OVA_MENU_X;
    item->generic.y=y;
    item->generic.left=OVA_MENU_X-110;
    item->generic.right=OVA_MENU_X+110;
    item->generic.top=y-6;
    item->generic.bottom=y+20;
    item->generic.id=id;
    item->generic.callback=OVA_MainMenu_Event;
    item->generic.ownerdraw=OVA_MainMenu_ItemDraw;
    item->string=label;
    item->color=color_white;
    item->style=UI_CENTER|UI_DROPSHADOW;
}
/* Reuse GAME's name validation, including its UTF-8 and userinfo limits. */
#include "../game/ova_rx097_utf8.h"
#include "ova_name_editor.inc"

typedef enum {
    OVA_ASSET_WAIT_NONE,
    OVA_ASSET_WAIT_OA,
    OVA_ASSET_WAIT_QL,
    OVA_ASSET_WAIT_PICKER,
    OVA_ASSET_WAIT_FOLDER
} ovaAssetWait_t;

static struct {
    menuframework_s menu;
    menutext_s oa, ql, browse;
    ovaAssetWait_t pending;
    qboolean submitted;
} s_ovaAssetSetup;

static void OVA_SetupBackground(void) {
    OVA_DrawBlackBackground();
    UI_OVADrawAssetHeader();
}

static void OVA_SetupButtonDraw(void *ptr) {
    menutext_s *item = ptr;
    menucommon_s *button = &item->generic;
    const vec4_t idle = { .15f, .155f, .18f, 1 };
    const vec4_t focus = { .47f, .045f, .12f, 1 };
    const qboolean grayed = (button->flags & QMF_GRAYED) != 0;

    UI_OVADrawButtonPlate(button->left, button->top, button->right - button->left,
        button->bottom - button->top,
        !grayed && Menu_ItemAtCursor(button->parent) == ptr ? focus : idle);
    UI_OVADrawSetupText(button->x, button->y, item->string, OVA_SETUP_ACTION_FONT,
        button->right - button->left - 16, qtrue, grayed);
}

static void OVA_SetupButton(menutext_s *item, int id, int x, int y, char *label,
    void (*callback)(void *, int)) {
    OVA_InitMenuText(item, id, y, label);
    item->generic.x = x;
    item->generic.left = x - 110;
    item->generic.right = x + 110;
    item->generic.callback = callback;
    item->generic.ownerdraw = OVA_SetupButtonDraw;
}

static struct {
    menuframework_s menu;
    menufield_s path;
} s_ovaAssetFolder;

static sfxHandle_t OVA_AssetFolderKey(int key) {
    if (key == K_ENTER || key == K_KP_ENTER) {
        trap_Cvar_Set("ui_ovaQLFolder", s_ovaAssetFolder.path.field.buffer);
        s_ovaAssetSetup.pending = OVA_ASSET_WAIT_FOLDER;
        UI_PopMenu();
        return menu_move_sound;
    }
    return Menu_DefaultKey(&s_ovaAssetFolder.menu, key);
}

static void OVA_AssetFolderDraw(void) {
    OVA_SetupBackground();
    UI_OVADrawSetupPanel(72, 147, 496, 140);
    UI_OVADrawSetupText(320, 171, "QUAKE LIVE FOLDER", 20, 448, qtrue, qfalse);
    UI_FillRect(78, 203, 484, 32, color_black);
    UI_OVADrawSetupText(320, 248, "Enter to select     Esc to cancel", 12, 440, qtrue, qtrue);
    Menu_Draw(&s_ovaAssetFolder.menu);
}

static void OVA_AssetFolderMenu(void) {
    menufield_s *path = &s_ovaAssetFolder.path;
    memset(&s_ovaAssetFolder, 0, sizeof(s_ovaAssetFolder));
    s_ovaAssetFolder.menu.fullscreen = qtrue;
    s_ovaAssetFolder.menu.key = OVA_AssetFolderKey;
    s_ovaAssetFolder.menu.draw = OVA_AssetFolderDraw;
    path->generic.type = MTYPE_FIELD;
    path->generic.flags = QMF_SMALLFONT;
    path->generic.x = 80;
    path->generic.y = 211;
    path->field.widthInChars = 60;
    path->field.maxchars = sizeof(path->field.buffer) - 1;
    Menu_AddItem(&s_ovaAssetFolder.menu, path);
    trap_Cvar_VariableStringBuffer("ui_ovaQLFolder", path->field.buffer, sizeof(path->field.buffer));
    path->field.cursor = strlen(path->field.buffer);
    UI_PushMenu(&s_ovaAssetFolder.menu);
}

static void OVA_AssetSetupEvent(void *ptr, int event) {
    menucommon_s *item = (menucommon_s *)ptr;
    uiClientState_t state;
    static const char *lines[] = { "Disconnect from the current match to change the asset source.", NULL };
    if (event != QM_ACTIVATED || s_ovaAssetSetup.pending) return;
    trap_GetClientState(&state);
    if (state.connState != CA_DISCONNECTED) {
        UI_Message(lines);
        return;
    }
    if (item->id == 1 && !trap_Cvar_VariableValue("cl_qlInstallAvailable")) return;
    if (item->id == 2) {
        if (!trap_Cvar_VariableValue("cl_qlCanSelect")) return;
        if (trap_Cvar_VariableValue("cl_qlCanBrowse"))
            s_ovaAssetSetup.pending = OVA_ASSET_WAIT_PICKER;
        else OVA_AssetFolderMenu();
    }
    else s_ovaAssetSetup.pending = item->id ? OVA_ASSET_WAIT_QL : OVA_ASSET_WAIT_OA;
}

static qboolean OVA_AssetPreparationActive(void) {
    const char *state = UI_Cvar_VariableString("cl_qlPreparation");
    return !Q_stricmp(state, "starting") || !Q_stricmp(state, "checking") || !Q_stricmp(state, "working");
}

static sfxHandle_t OVA_AssetSetupKey(int key) {
    if (s_ovaAssetSetup.pending || OVA_AssetPreparationActive()) return menu_null_sound;
    if (key == K_ESCAPE) {
        if (trap_Cvar_VariableValue("cl_qlSetupPending")) return menu_null_sound;
        UI_PopMenu();
        return menu_out_sound;
    }
    if (key == K_LEFTARROW || key == K_KP_LEFTARROW) key = K_UPARROW;
    if (key == K_RIGHTARROW || key == K_KP_RIGHTARROW) key = K_DOWNARROW;
    if (key == K_MOUSE1) UI_MouseEvent(0, 0);
    return Menu_DefaultKey(&s_ovaAssetSetup.menu, key);
}

static void OVA_AssetButtonDraw(void *ptr) {
    menutext_s *text = ptr;
    menucommon_s *item = &text->generic;
    const vec4_t idle = { .13f, .135f, .16f, 1 };
    const vec4_t active = { .47f, .045f, .12f, 1 };
    const vec4_t inactive = { .095f, .10f, .12f, 1 };
    const qboolean unavailable = (item->flags & QMF_GRAYED) != 0;
    const qboolean focus = Menu_ItemAtCursor(item->parent) == ptr;
    const float width = item->right - item->left;
    const char *caption;

    UI_OVADrawButtonPlate(item->left, item->top, width, item->bottom - item->top,
        unavailable ? inactive : focus ? active : idle);
    if (item->id == 2) {
        UI_OVADrawSetupText(item->x, item->y, text->string, OVA_SETUP_ACTION_FONT, width - 16, qtrue, unavailable);
        return;
    }
    caption = item->id == 0 ? "Included with OVA" :
        unavailable ? "Installation not found" : "Use your Quake Live install";
    UI_OVADrawSetupText(item->x, item->y, text->string, OVA_SETUP_ACTION_FONT, width - 18, qtrue, unavailable);
    UI_OVADrawSetupText(item->x, item->y + 20, caption, 11, width - 18, qtrue, qtrue);
}

static void OVA_AssetSetupDraw(void) {
    static const char *const commands[] = {
        NULL, "ova_assetProvider oa\n", "ova_assetProvider ql\n", "ova_browseQLFolder\n", "ova_applyQLFolder\n"
    };
    static const char *const status[] = {
        NULL, "Starting OpenArena...", NULL, "Opening Quake Live folder chooser...", "Checking Quake Live folder..."
    };
    char error[128], config[MAX_OSPATH + 32];
    if (s_ovaAssetSetup.submitted && trap_Cvar_VariableValue("ui_ovaAssetActionDone")) {
        s_ovaAssetSetup.pending = OVA_ASSET_WAIT_NONE;
        s_ovaAssetSetup.submitted = qfalse;
    }
    OVA_SetupBackground();
    if (s_ovaAssetSetup.pending) {
        const ovaAssetWait_t pending = s_ovaAssetSetup.pending;
        if (pending == OVA_ASSET_WAIT_QL) UI_DrawQLPreparation("starting");
        else {
            UI_OVADrawSetupPanel(91, 187, 458, 94);
            UI_OVADrawSetupText(320, 224, status[pending], 19, 400, qtrue, qfalse);
        }
        /* Present the status before filesystem checks or a native modal dialog. */
        if (!s_ovaAssetSetup.submitted) {
            s_ovaAssetSetup.submitted = qtrue;
            trap_Cvar_Set("ui_ovaAssetActionDone", "0");
            trap_Cmd_ExecuteText(EXEC_APPEND, commands[pending]);
            trap_Cmd_ExecuteText(EXEC_APPEND, "set ui_ovaAssetActionDone 1\n");
        }
        return;
    }
    if (OVA_AssetPreparationActive()) {
        UI_DrawQLPreparation(UI_Cvar_VariableString("cl_qlPreparation"));
        return;
    }
    if (trap_Cvar_VariableValue("cl_qlCanSelect") && trap_Cvar_VariableValue("cl_qlInstallAvailable"))
        s_ovaAssetSetup.ql.generic.flags &= ~QMF_GRAYED;
    else {
        s_ovaAssetSetup.ql.generic.flags |= QMF_GRAYED;
        if (Menu_ItemAtCursor(&s_ovaAssetSetup.menu) == &s_ovaAssetSetup.ql)
            Menu_SetCursor(&s_ovaAssetSetup.menu, 0);
    }
    UI_OVADrawSetupPanel(54, 143, 532, 178);
    UI_OVADrawSetupText(320, 156, "CHOOSE GAME ASSETS", 23, 480, qtrue, qfalse);
    Menu_Draw(&s_ovaAssetSetup.menu);
    if (trap_Cvar_VariableValue("cl_qlCanSelect"))
        UI_OVADrawSetupText(320, 297, "Select your local Quake Live installation.", 11, 450, qtrue, qtrue);
    trap_Cvar_VariableStringBuffer("cl_ovaConfigLocation", config, sizeof(config));
    if (config[0]) {
        UI_OVADrawSetupPanel(54, 331, 532, 67);
        UI_OVADrawSetupText(72, 343, "GAME CONFIG", 12, 496, qfalse, qfalse);
        UI_OVADrawSetupPath(72, 366, config, 496, qfalse);
    }
    trap_Cvar_VariableStringBuffer("cl_qlSetupError", error, sizeof(error));
    if (error[0])
        UI_DrawProportionalString_AutoWrapped(320, 420, 520, 17, error, UI_CENTER | UI_SMALLFONT, color_white);
}

void UI_OVAAssetSetupMenu(void) {
    trap_Cmd_ExecuteText(EXEC_APPEND, "ova_refreshAssetDiscovery\n");
    memset(&s_ovaAssetSetup, 0, sizeof(s_ovaAssetSetup));
    s_ovaAssetSetup.menu.fullscreen = qtrue;
    s_ovaAssetSetup.menu.wrapAround = qtrue;
    s_ovaAssetSetup.menu.draw = OVA_AssetSetupDraw;
    s_ovaAssetSetup.menu.key = OVA_AssetSetupKey;
    OVA_SetupButton(&s_ovaAssetSetup.oa, 0, 195, 202, "OPENARENA", OVA_AssetSetupEvent);
    OVA_SetupButton(&s_ovaAssetSetup.ql, 1, 445, 202, "QUAKE LIVE", OVA_AssetSetupEvent);
    s_ovaAssetSetup.oa.generic.ownerdraw = OVA_AssetButtonDraw;
    s_ovaAssetSetup.ql.generic.ownerdraw = OVA_AssetButtonDraw;
    s_ovaAssetSetup.oa.generic.bottom = 252;
    s_ovaAssetSetup.ql.generic.bottom = 252;
    if (!trap_Cvar_VariableValue("cl_qlCanSelect") || !trap_Cvar_VariableValue("cl_qlInstallAvailable"))
        s_ovaAssetSetup.ql.generic.flags |= QMF_GRAYED;
    Menu_AddItem(&s_ovaAssetSetup.menu, &s_ovaAssetSetup.oa);
    Menu_AddItem(&s_ovaAssetSetup.menu, &s_ovaAssetSetup.ql);
    if (trap_Cvar_VariableValue("cl_qlCanSelect")) {
        OVA_SetupButton(&s_ovaAssetSetup.browse, 2, 320, 268, "LOCATE QUAKE LIVE FOLDER", OVA_AssetSetupEvent);
        s_ovaAssetSetup.browse.generic.left = 220;
        s_ovaAssetSetup.browse.generic.right = 420;
        s_ovaAssetSetup.browse.generic.ownerdraw = OVA_AssetButtonDraw;
        Menu_AddItem(&s_ovaAssetSetup.menu, &s_ovaAssetSetup.browse);
    }
    UI_PushMenu(&s_ovaAssetSetup.menu);
    if (!(s_ovaAssetSetup.ql.generic.flags & QMF_GRAYED) &&
        !Q_stricmp(UI_Cvar_VariableString("ova_assetMode"), "ql"))
        Menu_SetCursor(&s_ovaAssetSetup.menu, 1);
}

#include "ova_runtime119_connect.inc"
static void OVA_ImportConfigDecision(qboolean accept) {
    const char *lines[2];
    trap_Cmd_ExecuteText(EXEC_NOW,accept?"ova_importConfig accept\n":"ova_importConfig skip\n");
    lines[0]=UI_Cvar_VariableString("cl_ovaImportError");
    lines[1]=NULL;
    if (*UI_Cvar_VariableString("cl_ovaImportAvailable")) return;
    UI_PopMenu();
    if(*lines[0])UI_Message(lines);
    else if(!trap_Cvar_VariableValue("ova_namePromptDone"))UI_OVANameMenu();
}

static struct {
    menuframework_s menu;
    menutext_s yes, no;
} s_ovaImportSetup;

static void OVA_ImportSetupEvent(void *ptr, int event) {
    menucommon_s *item = ptr;
    if (event != QM_ACTIVATED) return;
    OVA_ImportConfigDecision(item->id == 1);
}

static sfxHandle_t OVA_ImportSetupKey(int key) {
    if (key == K_ESCAPE) {
        OVA_ImportSetupEvent(&s_ovaImportSetup.no, QM_ACTIVATED);
        return menu_out_sound;
    }
    if (key == K_LEFTARROW || key == K_RIGHTARROW || key == K_KP_LEFTARROW || key == K_KP_RIGHTARROW)
        key = K_TAB;
    return Menu_DefaultKey(&s_ovaImportSetup.menu, key);
}

static void OVA_ImportSetupDraw(void) {
    char provider[32], source[64], destination[256];

    trap_Cvar_VariableStringBuffer("cl_ovaImportAvailable", provider, sizeof(provider));
    trap_Cvar_VariableStringBuffer("cl_ovaImportSource", source, sizeof(source));
    trap_Cvar_VariableStringBuffer("cl_ovaConfigPath", destination, sizeof(destination));
    OVA_SetupBackground();
    UI_OVADrawSetupPanel(38, 133, 564, 288);
    UI_OVADrawSetupText(320, 150, "IMPORT YOUR SETTINGS?", 26, 524, qtrue, qfalse);
    UI_OVADrawSetupText(320, 188, va("%s / %s", provider, source), 15, 524, qtrue, qtrue);
    UI_OVADrawSetupText(320, 224, "Copies compatible binds, mouse, view, crosshair,", 16, 524, qtrue, qfalse);
    UI_OVADrawSetupText(320, 247, "model, graphics and audio settings.", 16, 524, qtrue, qfalse);
    UI_OVADrawSetupText(320, 278, "Copy scripts and aliases manually.", 14, 524, qtrue, qtrue);
    UI_OVADrawSetupText(320, 318, "DESTINATION", 14, 524, qtrue, qfalse);
    UI_OVADrawSetupPath(320, 340, destination, 524, qtrue);
    Menu_Draw(&s_ovaImportSetup.menu);
}

void UI_OVAImportConfigMenu(void) {
    static char error[160];
    static const char *lines[2];
    trap_Cvar_VariableStringBuffer("cl_ovaImportError",error,sizeof(error));
    if(error[0]){lines[0]=error;lines[1]=NULL;UI_Message(lines);return;}
    if(!*UI_Cvar_VariableString("cl_ovaImportAvailable"))return;
    memset(&s_ovaImportSetup, 0, sizeof(s_ovaImportSetup));
    s_ovaImportSetup.menu.fullscreen = qtrue;
    s_ovaImportSetup.menu.wrapAround = qtrue;
    s_ovaImportSetup.menu.draw = OVA_ImportSetupDraw;
    s_ovaImportSetup.menu.key = OVA_ImportSetupKey;
    OVA_SetupButton(&s_ovaImportSetup.yes, 1, 195, 380, "IMPORT", OVA_ImportSetupEvent);
    OVA_SetupButton(&s_ovaImportSetup.no, 0, 445, 380, "SKIP", OVA_ImportSetupEvent);
    Menu_AddItem(&s_ovaImportSetup.menu, &s_ovaImportSetup.yes);
    Menu_AddItem(&s_ovaImportSetup.menu, &s_ovaImportSetup.no);
    UI_PushMenu(&s_ovaImportSetup.menu);
    Menu_SetCursor(&s_ovaImportSetup.menu, 1);
}

void UI_MainMenu(void){
    int y=OVA_TITLE_FIRST_ROW_Y;
    uiClientState_t client;
    qboolean playing;
    trap_GetClientState(&client);
    playing=client.connState==CA_ACTIVE;
    OVA_StartupIntroRestore(playing);
    if(OVA_ShowConnectionError())return;
    if (!playing && trap_Cvar_VariableValue("ova_returnToTitle") < 0.5f) trap_Cvar_Set("sv_killserver","1");
    if(trap_Cvar_VariableValue("ova_titleIntroDone")>0.5f) ovaIntroDone=qtrue;
    /* UI_MainMenu can run before the first visible menu frame. */
    if(!ovaIntroDone){ ovaIntroStart=-1; }
    memset(&s_ovaMain,0,sizeof(s_ovaMain));
    s_ovaMain.menu.fullscreen=qtrue;
    s_ovaMain.menu.wrapAround=qtrue;
    s_ovaMain.menu.showlogo=qfalse;
    s_ovaMain.menu.draw=OVA_MainMenu_Draw;
    s_ovaMain.menu.key=OVA_MainMenu_Key;
    if(!playing)MainMenu_Cache();
    if (playing) {
        OVA_InitMenuText(&s_ovaMain.resume,ID_RESUME,y,"RESUME GAME"); y+=OVA_MENU_STEP;
        Menu_AddItem(&s_ovaMain.menu,&s_ovaMain.resume);
    }
    OVA_InitMenuText(&s_ovaMain.play,ID_PLAY,y,"VAMP ARENA"); y+=OVA_MENU_STEP;
    OVA_InitMenuText(&s_ovaMain.classic,ID_CLASSIC,y,"CLASSIC ARENA"); y+=OVA_MENU_STEP;
    OVA_InitMenuText(&s_ovaMain.race,ID_RACE,y,"RACE"); y+=OVA_MENU_STEP;
    OVA_InitMenuText(&s_ovaMain.settings,ID_SETTINGS,y,"SETTINGS"); y+=OVA_MENU_STEP;
    OVA_InitMenuText(&s_ovaMain.player,ID_PLAYER,y,"PLAYER NAME"); y+=OVA_MENU_STEP;
    OVA_InitMenuText(&s_ovaMain.replays,ID_REPLAYS,y,"REPLAYS"); y+=OVA_MENU_STEP;
    OVA_InitMenuText(&s_ovaMain.quit,ID_QUIT,y,"QUIT");
    Menu_AddItem(&s_ovaMain.menu,&s_ovaMain.play);

    Menu_AddItem(&s_ovaMain.menu,&s_ovaMain.classic);
    Menu_AddItem(&s_ovaMain.menu,&s_ovaMain.race);
    Menu_AddItem(&s_ovaMain.menu,&s_ovaMain.settings);
    Menu_AddItem(&s_ovaMain.menu,&s_ovaMain.player);
    Menu_AddItem(&s_ovaMain.menu,&s_ovaMain.replays);
    Menu_AddItem(&s_ovaMain.menu,&s_ovaMain.quit);
    if(!playing || !UI_OVAInGameRoot())uis.menusp=0;
    UI_PushMenu(&s_ovaMain.menu);
    m_entersound=qfalse; /* No activation sound while the title intro is running. */
    ovaPendingClick=NULL;
    Menu_SetCursor(&s_ovaMain.menu,0);
    if(!playing) {
        trap_Cvar_Register(NULL,"ova_namePromptDone","0",CVAR_ARCHIVE);
        OVA_NameReadHandoff();
        if(trap_Cvar_VariableValue("cl_qlSetupPending") > 0.5f) {
            UI_OVAAssetSetupMenu();
        } else if(*UI_Cvar_VariableString("cl_ovaImportAvailable")) {
            UI_OVAImportConfigMenu();
        } else if(!trap_Cvar_VariableValue("ova_namePromptDone"))UI_OVANameMenu();
    }
}
