/* OpenVampArena: bounded bright-player selector with one lazy 3D preview.
 * Never precache the roster; only register a newly selected model. */
#include "ui_local.h"
#include "../qcommon/ova_rx097_character_profile.h"
void UI_OVAResolveCharacterProfile(char *model,char *skin) {
    char mode[16],head[MAX_QPATH],headSkin[MAX_QPATH];
    UI_OVAActiveProvider(mode,sizeof(mode));
    Q_strncpyz(head,model,sizeof(head));Q_strncpyz(headSkin,skin,sizeof(headSkin));
    OVA097_ResolveCharacterProfile(model,skin,head,headSkin,OVA097_QLProfile(mode));
}
#define OVA_COLOR_IMPLEMENTATION
#define OVA_APPEARANCE_IMPLEMENTATION
#include "../qcommon/ova_runtime119_player_palette.h"
#include "../qcommon/ova_phasea_own_appearance.h"
#include "ova_phasea_own_appearance_ui.inc"

enum { OVA_PLAYER_ROWS = sizeof(ovaOAPlayers) / sizeof(ovaOAPlayers[0]) + sizeof(ovaPlayerRoster) / sizeof(ovaPlayerRoster[0]) };

static struct {
    menuframework_s menu;
    menutext_s banner,back,record;
    menulist_s outlines[18];
    menutext_s outlinePage;
    qboolean showingOutlines;
    qboolean restartTaunt;
    menulist_s body[9];
    menutext_s name;
    char caption[OVA_NAME_RAW_CAPACITY];
    char ownSelection[MAX_CVAR_VALUE_STRING];
    qhandle_t captionFont;
    int selectedModel[3];
    sfxHandle_t taunt[OVA_PLAYER_ROWS];
    menulist_s choice[9],style[3];
    const char *labels[OVA_PLAYER_ROWS + 1];
    char display[OVA_PLAYER_ROWS][64], model[OVA_PLAYER_ROWS][32];
    char skin[3][MAX_QPATH];
    int count;
    const char *skinOptions[3][31];
    int textureCount[3];
} ovaPlayers;
static struct {
    char skinModel[3][MAX_QPATH];
    int skinCount[3];
    char skinFiles[3][26][MAX_QPATH];
    playerInfo_t preview[3];
    char previewModel[3][MAX_QPATH];
    int previewStyle[3];
} ovaLoaded;
/* An inventory belongs to the current search paths and provider generation. */
static int ovaRosterReady[OVA_PLAYER_ROWS];
static int ovaNextRosterSlot;
static const char *ovaStyleCvars[]={"cg_playerVisualMode","cg_teamVisualMode","cg_enemyVisualMode"};
#define OVA_PALETTE_LABEL(label,name,effect,legacy,h,s) label,
#define OVA_PALETTE_NAME(label,name,effect,legacy,h,s) name,
#define OVA_PALETTE_EFFECT(label,name,effect,legacy,h,s) effect,
static const char *ovaColors[]={OVA_PALETTE_ROWS(OVA_PALETTE_LABEL) NULL};
static const char *ovaColorValues[]={OVA_PALETTE_ROWS(OVA_PALETTE_NAME)};
static const char *ovaEffectValues[]={OVA_PALETTE_ROWS(OVA_PALETTE_EFFECT)};

#include "ova_beta090_player_body_colors.inc"

static qboolean OVA_PlayerFile(const char *path) {
    return trap_FS_FOpenFile(path, NULL, FS_READ) > 0;
}
static qboolean OVA_PlayerComplete(const char *model) {
    static const char *files[] = { "lower.md3", "upper.md3", "head.md3", "animation.cfg",
        "lower_default.skin", "upper_default.skin", "head_default.skin" };
    int i;
    for (i=0; i<7; i++) if (!OVA_PlayerFile(va("%s%s/%s", OVA_CharacterRoot(model), OVA_CharacterStem(model), files[i]))) return qfalse;
    return qtrue;
}
static void OVA_PlayerAdd(const char *name, qboolean ql) {
    char model[32];
    int index;
    Com_sprintf(model, sizeof(model), "%s%s", ql ? "ql-" : "", name);
    index = ovaNextRosterSlot++;
    if (index >= OVA_PLAYER_ROWS) return;
    if (!ovaRosterReady[index]) {
        if (OVA_PlayerComplete(model)) ovaRosterReady[index] = 1;
        else {
            /* The QL provider can mount after this UI VM first opens the roster. */
            if (!ql) ovaRosterReady[index] = -1;
            return;
        }
    } else if (ovaRosterReady[index] < 0) return;
    index = ovaPlayers.count++;
    Q_strncpyz(ovaPlayers.model[index], model, sizeof(ovaPlayers.model[index]));
    Q_strncpyz(ovaPlayers.display[index], !ql && !Q_stricmp(name, "sarge") ? "Grism" : name,
        sizeof(ovaPlayers.display[index]));
    ovaPlayers.labels[index] = ovaPlayers.display[index];
}

#include "ova_phasea_color_picker.inc"
static const char *ovaPlayerColorCvars[]={"model","color2","cg_forceTeamModel","cg_teamColor","cg_forceEnemyModel","cg_enemyColor","color1","cg_teamWeaponColor","cg_enemyWeaponColor"};
/* A deliberate base selection clears only this group's part overrides.
 * All writes occur in one UI callback before any preview or userinfo publish. */
enum { OVA_OUTLINE_FIRST=25, OVA_OUTLINE_COUNT=18, OVA_OUTLINE_PAGE=43 };
static const char *ovaOutlineCvars[]={
    "cg_ownOutline","cg_ownOutlineColor","cg_ownOutlineEdge",
    "cg_ownWeaponOutline","cg_ownWeaponOutlineColor","cg_ownWeaponOutlineEdge",
    "cg_teamOutline","cg_teamOutlineColor","cg_teamOutlineEdge",
    "cg_teamWeaponOutline","cg_teamWeaponOutlineColor","cg_teamWeaponOutlineEdge",
    "cg_enemyOutline","cg_enemyOutlineColor","cg_enemyOutlineEdge",
    "cg_brightWeaponsOutline","cg_brightWeaponsOutlineColor","cg_brightWeaponsOutlineEdge"
};
static int ovaPlayerColorEditingId=-1;
static qboolean OVA_IsOutlineTint(int id) {
    int index=id-OVA_OUTLINE_FIRST;
    return index>=0 && index<OVA_OUTLINE_COUNT && index%3==1;
}
static void OVA_OutlinePage(qboolean show) {
    int i;
    ovaPlayers.showingOutlines=show;
    ovaPlayers.outlinePage.string=show?"MODELS AND COLORS":"PLAYER AND WEAPON OUTLINES";
    for(i=0;i<ovaPlayers.menu.nitems;i++) {
        menucommon_s *cell=ovaPlayers.menu.items[i];
        if(cell->type!=MTYPE_SPINCONTROL)continue;
        if((cell->id>=OVA_OUTLINE_FIRST && cell->id<OVA_OUTLINE_FIRST+OVA_OUTLINE_COUNT)==show)
            cell->flags&=~(QMF_HIDDEN|QMF_INACTIVE);
        else cell->flags|=QMF_HIDDEN|QMF_INACTIVE;
    }
}
static void OVA_PlayerResetParts(int group) {
    int part;char token[64];
    if(group<0 || group>2)return;
    for(part=0;part<3;part++) {
        trap_Cvar_VariableStringBuffer(ovaBodyCvars[group][part],token,sizeof(token));
        if(token[0])trap_Cvar_Set(ovaBodyCvars[group][part],"");
    }
}
static void OVA_PlayerColorsApplied(void) {
    int id,index;char token[64];
    if(OVA_IsOutlineTint(ovaPlayerColorEditingId)) {
        id=ovaPlayerColorEditingId-OVA_OUTLINE_FIRST;
        trap_Cvar_VariableStringBuffer(ovaOutlineCvars[id],token,sizeof(token));
        index=OVA_PaletteIndex(token,qfalse);
        ovaPlayers.outlines[id].curvalue=index>=0?index:0;
        return;
    }
    if(ovaColorEditor.touched && (ovaPlayerColorEditingId==1 || ovaPlayerColorEditingId==3 || ovaPlayerColorEditingId==5))
        OVA_PlayerResetParts((ovaPlayerColorEditingId-1)/2);
    for(id=1;id<9;id++)if(id!=2 && id!=4) {
        trap_Cvar_VariableStringBuffer(ovaPlayerColorCvars[id],token,sizeof(token));
        index=OVA_PaletteIndex(token,id==1 || id==6);
        ovaPlayers.choice[id].curvalue=id>=7?index+1:index>=0?index:0;
    }
    OVA_RefreshBodyChoices();UI_OVAPublishOwnAppearance();
}
static qboolean OVA_PlayerOpenColor(int id) {
    int group,part,index;char initial[8];const char *value=NULL,*cvar,*title; qboolean inherit;
    if(OVA_IsOutlineTint(id)) {
        ovaPlayerColorEditingId=id;
        OVA_OpenColorEditor(ovaOutlineCvars[id-OVA_OUTLINE_FIRST],"OUTLINE COLOR",qfalse,NULL,OVA_PlayerColorsApplied);
        return qtrue;
    }
    if(id>=100 && id<109) {
        group=(id-100)/3;part=(id-100)%3;cvar=ovaBodyCvars[group][part];title="BODY COLOR";inherit=qtrue;
        index=OVA_BodyIndex(group,part);
        if(index>=0){vec3_t rgb;OVA_PaletteRGB(index,rgb);OVA_ColorToHex(rgb,initial,sizeof(initial));value=initial;}
    }else if(id==1 || id==3 || id==5 || (id>=6 && id<=8)) {
        cvar=ovaPlayerColorCvars[id];title=id>=6?"WEAPON COLOR":"BASE COLOR";inherit=id>=7;
    }else return qfalse;
    ovaPlayerColorEditingId=id;
    OVA_OpenColorEditor(cvar,title,inherit,value,OVA_PlayerColorsApplied);return qtrue;
}
static void OVA_MvpRecordStart(void);

static void OVA_PlayerNameCaption(void *ptr) {
    menucommon_s *item=ptr;
    vec4_t bar={.149f,.149f,.161f,1};
    UI_FillRect(item->left,item->top,item->right-item->left,item->bottom-item->top,bar);
    UI_OVADrawNameLine(ovaPlayers.captionFont,ovaPlayers.caption,item->left+8,item->top+4,
                       item->right-item->left-16,9,16,qtrue,qtrue);
}
static void OVA_PlayerTaunt(int group,int selected) {
    char path[MAX_QPATH];fileHandle_t f;
    const char *exts[]={"wav","ogg"};
    int i;
    if(selected<0 || selected>=ovaPlayers.count || selected==ovaPlayers.selectedModel[group])return;
    ovaPlayers.selectedModel[group]=selected;
    if(!ovaPlayers.taunt[selected]) {
        ovaPlayers.taunt[selected]=-1;
        for(i=0;i<2;i++) {
            Com_sprintf(path,sizeof(path),"%ssound/player/%s/taunt.%s",
                        OVA_ExplicitQLCharacter(ovaPlayers.model[selected]) ? "ova/ql/" : "",
                        OVA_CharacterStem(ovaPlayers.model[selected]),exts[i]);
            trap_FS_FOpenFile(path,&f,FS_READ);
            if(!f)continue;
            trap_FS_FCloseFile(f);
            ovaPlayers.taunt[selected]=trap_S_RegisterSound(path,qfalse);
            break;
        }
    }
    if(ovaPlayers.taunt[selected]>0)trap_S_StartLocalSound(ovaPlayers.taunt[selected],CHAN_MENU_PREVIEW);
}
static void OVA_SetPlayerSkin(int group, const char *skin) {
    Q_strncpyz(ovaPlayers.skin[group], skin, sizeof(ovaPlayers.skin[group]));
}

static void OVA_SavePlayerSelection(int group) {
    char value[MAX_QPATH];
    Com_sprintf(value, sizeof(value), "%s/%s", ovaPlayers.model[ovaPlayers.choice[group*2].curvalue],
        ovaPlayers.skin[group]);
    if (group == 0) {
        trap_Cvar_Set("model", value);
        trap_Cvar_Set("headmodel", value);
        trap_Cvar_Set("team_model", value);
        trap_Cvar_Set("team_headmodel", value);
        trap_Cvar_Set("cg_forceModel", "0");
        UI_OVAPublishOwnAppearance();
    } else {
        trap_Cvar_Set(group == 1 ? "cg_forceTeamModel" : "cg_forceEnemyModel", value);
        trap_Cvar_Set(group == 1 ? "cg_teamModel" : "cg_enemyModel", value);
    }
}

static int OVA_SkinOrder(const char *name) {
    static const char *order[]={"default","red","blue","sport","sport_red","sport_blue","bright"};
    int i;
    for(i=0;i<(int)(sizeof(order)/sizeof(order[0]));i++) if(!Q_stricmp(name,order[i]))return i;
    return (int)(sizeof(order)/sizeof(order[0]));
}
static int OVA_SkinNameCompare(const void *a,const void *b) {
    int order=OVA_SkinOrder(a)-OVA_SkinOrder(b);
    return order ? order : Q_stricmp(a,b);
}

static int OVA_PlayerVisualStyle(int group) {
    const int offset=ovaPlayers.style[group].curvalue-ovaPlayers.textureCount[group];
    return offset<0 ? 1 : offset==0 ? 2 : offset+3;
}

static void OVA_PlayerSkins(int group) {
    static const char *effects[]={"Fullbright","Dark 2-tone","Bright 2-tone"};
    menulist_s *selector=&ovaPlayers.style[group];
    const char *model=ovaPlayers.model[ovaPlayers.choice[2*group].curvalue], *file;
    char dir[MAX_QPATH],list[4096];
    int files,i,count=0,current=-1,renderStyle;
    if (!ovaPlayers.count) return;
    if (Q_stricmp(model,ovaLoaded.skinModel[group])) {
        Com_sprintf(dir,sizeof(dir),"%s%s",OVA_CharacterRoot(model),OVA_CharacterStem(model));
        files=trap_FS_GetFileList(dir,"skin",list,sizeof(list));
        for(i=0,file=list;i<files && count<26;++i,file+=strlen(file)+1) {
            char skin[MAX_QPATH];
            int length=strlen(file);
            if (length<=11 || length-10>sizeof(skin) || Q_stricmpn(file,"lower_",6) || Q_stricmp(file+length-5,".skin")) continue;
            Q_strncpyz(skin,file+6,length-10);
            if (!OVA_CharacterPart(skin) || !OVA_PlayerFile(va("%s/upper_%s.skin",dir,skin)) ||
                !OVA_PlayerFile(va("%s/head_%s.skin",dir,skin))) continue;
            Q_strncpyz(ovaLoaded.skinFiles[group][count++],skin,MAX_QPATH);
        }
        if (!count) Q_strncpyz(ovaLoaded.skinFiles[group][count++],"default",MAX_QPATH);
        qsort(ovaLoaded.skinFiles[group],count,MAX_QPATH,OVA_SkinNameCompare);
        Q_strncpyz(ovaLoaded.skinModel[group],model,sizeof(ovaLoaded.skinModel[group]));
        ovaLoaded.skinCount[group]=count;
    } else {
        count=ovaLoaded.skinCount[group];
    }
    for (i=0;i<count;++i) {
        const char *skin=ovaLoaded.skinFiles[group][i];
        ovaPlayers.skinOptions[group][i]=skin;
        if(!Q_stricmp(skin,ovaPlayers.skin[group]))current=i;
    }
    if(current<0) {
        current=0;
        for(i=0;i<count;++i) if(!Q_stricmp(ovaLoaded.skinFiles[group][i],"default")){current=i;break;}
        OVA_SetPlayerSkin(group,ovaLoaded.skinFiles[group][current]);
    }
    for(i=0;i<3;++i)ovaPlayers.skinOptions[group][count+i]=effects[i];
    ovaPlayers.skinOptions[group][count+3]=NULL;
    ovaPlayers.textureCount[group]=count;
    selector->itemnames=ovaPlayers.skinOptions[group];
    selector->numitems=count+3;
    renderStyle=(int)Com_Clamp(1,5,trap_Cvar_VariableValue(ovaStyleCvars[group]));
    /* Legacy fullbright + contour used mode 3. The enemy hull now owns the contour. */
    if(renderStyle==3) {
        renderStyle=2;
        trap_Cvar_SetValue(ovaStyleCvars[group],2);
    }
    selector->curvalue=renderStyle==1?current:count+(renderStyle==2?0:renderStyle-3);
}

static void OVA_PlayerEvent(void *ptr, int event) {
    menucommon_s *item;
    int id, selected;
    if (event != QM_ACTIVATED) return;
    item=(menucommon_s *)ptr; id=item->id;
    if(id==OVA_OUTLINE_PAGE){OVA_OutlinePage(!ovaPlayers.showingOutlines);return;}
    if(id>=OVA_OUTLINE_FIRST && id<OVA_OUTLINE_FIRST+OVA_OUTLINE_COUNT) {
        int index=id-OVA_OUTLINE_FIRST;
        if (index%3==2 && !ovaPlayers.outlines[index-2].curvalue) {
            ovaPlayers.outlines[index].curvalue=trap_Cvar_VariableValue(ovaOutlineCvars[index])!=0;
            return;
        }
        selected=ovaPlayers.outlines[index].curvalue;
        if(index%3==1)trap_Cvar_Set(ovaOutlineCvars[index],ovaColorValues[selected]);
        else trap_Cvar_SetValue(ovaOutlineCvars[index],selected);
        return;
    }
    if(id==24){OVA_MvpRecordStart();return;}
    if (id == 20) { UI_PopMenu(); return; }
    if(id>=21 && id<=23){
        int group=id-21;
        int choice=ovaPlayers.style[group].curvalue;
        if (choice<ovaPlayers.textureCount[group]) OVA_SetPlayerSkin(group,ovaLoaded.skinFiles[group][choice]);
        trap_Cvar_SetValue(ovaStyleCvars[group],OVA_PlayerVisualStyle(group));
        OVA_SavePlayerSelection(group);return;
    }
    if (id < 0 || id > 8 || !ovaPlayers.count) return;
    selected=ovaPlayers.choice[id].curvalue;
    if (id == 0 || id == 2 || id == 4) {
        if (selected != ovaPlayers.selectedModel[id/2]) {
            OVA_PlayerTaunt(id/2,selected);
            /* Keep an explicitly chosen skin if the next model has it. */
            OVA_PlayerSkins(id/2);
        }
        OVA_SavePlayerSelection(id/2);
    } else if (id>=7) {
        trap_Cvar_Set(id==7?"cg_teamWeaponColor":"cg_enemyWeaponColor",selected?ovaColorValues[selected-1]:"");
    } else if (id==1 || id==6) {
        trap_Cvar_Set(id==1 ? "color2" : "color1",ovaEffectValues[selected]);
        if(id==1){trap_Cvar_Set("cg_playerHeadColor","");trap_Cvar_Set("cg_playerTorsoColor","");trap_Cvar_Set("cg_playerLegsColor","");}
    } else {
        trap_Cvar_Set(id==3 ? "cg_teamColor" : "cg_enemyColor",ovaColorValues[selected]);
        trap_Cvar_Set(id==3 ? "cg_teamHeadColor" : "cg_enemyHeadColor","");
        trap_Cvar_Set(id==3 ? "cg_teamUpperColor" : "cg_enemyUpperColor","");
        trap_Cvar_Set(id==3 ? "cg_teamLowerColor" : "cg_enemyLowerColor","");
        /* Explicit local Team/Enemy selections are independent preferences. */
    }
    OVA_RefreshBodyChoices();UI_OVAPublishOwnAppearance();
}
/* These cells share the existing compact three-column row geometry. */
static int OVA_PlayerChoiceDirection(menucommon_s *item) {
    int y=item->y;
    if(UI_OVAAdjusterHit(item->left+72,y))return 1;
    if(UI_OVAAdjusterHit(item->right-12,y))return -1;
    return 0;
}
/* The roster is built by OVA_PlayerAdd for the currently mounted providers.
 * Never rebuild it or probe the filesystem while drawing a tile. */
static struct {
    menuframework_s menu;
    int group,cols,size,x,y,selection;
    qhandle_t icons[OVA_PLAYER_ROWS];
} portraits;

static int OVA_PortraitAtCursor(void) {
    int x=uis.cursorx-portraits.x,y=uis.cursory-portraits.y;
    int col,row,id;
    if(x<0 || y<0)return -1;
    col=x/portraits.size;
    row=y/(portraits.size+13);
    id=row*portraits.cols+col;
    return col<portraits.cols && id<ovaPlayers.count?id:-1;
}

static void OVA_DrawPortraits(void) {
    static const char *titles[]={"MY MODEL","TEAM MODEL","ENEMY MODEL"};
    vec4_t panel={.08f,.09f,.12f,1},tile={.16f,.18f,.21f,1},focus={.42f,.05f,.12f,1};
    int i,size=portraits.size,hover=OVA_PortraitAtCursor();
    UI_FillRect(8,12,624,456,panel);
    UI_DrawString(320,21,titles[portraits.group],UI_CENTER|UI_SMALLFONT,color_white);
    for(i=0;i<ovaPlayers.count;i++) {
        int x=portraits.x+(i%portraits.cols)*size;
        int y=portraits.y+(i/portraits.cols)*(size+13);
        const char *name=ovaPlayers.model[i];
        UI_FillRect(x+1,y+1,size-2,size+11,(i==portraits.selection||i==hover)?focus:tile);
        if(portraits.icons[i])UI_DrawHandlePic(x+3,y+3,size-6,size-6,portraits.icons[i]);
        if(!UI_OVADisplayString(x+size/2,y+size,name,color_white,10,size-4,1))
            UI_OVADrawSizedLabel(x+2,y+size,name,size-4,10,color_white);
    }
}

static sfxHandle_t OVA_PortraitKey(int key) {
    int i=portraits.selection;
    menulist_s *choice=&ovaPlayers.choice[portraits.group*2];
    switch(key) {
    case K_MOUSE2:case K_ESCAPE:UI_PopMenu();return menu_null_sound;
    case K_LEFTARROW:i--;break;
    case K_RIGHTARROW:i++;break;
    case K_UPARROW:i-=portraits.cols;break;
    case K_DOWNARROW:i+=portraits.cols;break;
    case K_MOUSE1:case K_ENTER:case K_KP_ENTER:
        if(key==K_MOUSE1)i=OVA_PortraitAtCursor();
        UI_PopMenu();
        if(i>=0 && i<ovaPlayers.count) {
            choice->curvalue=i;
            OVA_PlayerEvent(choice,QM_ACTIVATED);
        }
        return menu_null_sound;
    default:return menu_null_sound;
    }
    portraits.selection=(i+ovaPlayers.count)%ovaPlayers.count;
    return menu_move_sound;
}

static void OVA_ChoosePortrait(int group) {
    int n=ovaPlayers.count,i,rows;
    if(n<=0)return;
    memset(&portraits,0,sizeof(portraits));
    portraits.group=group;
    portraits.selection=ovaPlayers.choice[2*group].curvalue;
    for(i=1;i<=n;i++) {
        int side=600/i,limit=405/((n+i-1)/i)-13;
        if(side>limit)side=limit;
        if(side>106)side=106;
        if(side>portraits.size){portraits.size=side;portraits.cols=i;}
    }
    rows=(n+portraits.cols-1)/portraits.cols;
    portraits.x=(640-portraits.cols*portraits.size)/2;
    portraits.y=46+(405-rows*(portraits.size+13))/2;
    for(i=0;i<n;i++) {
        const char *model=ovaPlayers.model[i];
        const char *folder=OVA_CharacterRoot(model),*name=OVA_CharacterStem(model);
        portraits.icons[i]=trap_R_RegisterShaderNoMip(va("%s%s/icon_default",folder,name));
        if(!portraits.icons[i])portraits.icons[i]=trap_R_RegisterShaderNoMip(va("%s%s/icon_blue",folder,name));
    }
    portraits.menu.fullscreen=qtrue;
    portraits.menu.draw=OVA_DrawPortraits;
    portraits.menu.key=OVA_PortraitKey;
    UI_PushMenu(&portraits.menu);
}

static sfxHandle_t OVA_PlayerKey(int key) {
    menucommon_s *item;int group;
    for(group=0;group<3;group++)if(UI_OVAPreviewClick(OVA_UI_LEFT+5+OVA_UI_PLAYER_STEP*group,156,160,94,key))return menu_null_sound;
    item=Menu_ItemAtCursor(&ovaPlayers.menu);
    if(item && item->type==MTYPE_SPINCONTROL) {
        menulist_s *choice=(menulist_s*)item;
        if(item->flags&(QMF_GRAYED|QMF_INACTIVE|QMF_HIDDEN))return menu_null_sound;
        if(key==K_MOUSE1 || key==K_MOUSE2) {
            int y=item->y;float x=item->left+86;
            int direction=key==K_MOUSE2?-1:OVA_PlayerChoiceDirection(item);
            if(!(item->flags&QMF_HASMOUSEFOCUS))return menu_null_sound;
            if(key==K_MOUSE1 && !direction && (item->id==0||item->id==2||item->id==4)) {
                OVA_ChoosePortrait(item->id/2);return menu_move_sound;
            }
            /* Only the swatch opens the mouse color editor; row/value cycles presets. */
            if(key==K_MOUSE1 && uis.cursorx>=x && uis.cursorx<x+13 && uis.cursory>=y && uis.cursory<y+13 && OVA_PlayerOpenColor(item->id))return menu_move_sound;
            if(!direction)direction=1;
            if(choice->numitems<=0)return menu_null_sound;
            choice->curvalue=(choice->curvalue+direction+choice->numitems)%choice->numitems;
            if(item->callback)item->callback(item,QM_ACTIVATED);
            return menu_move_sound;
        }
        if((key==K_ENTER || key==K_KP_ENTER) && (item->id==0||item->id==2||item->id==4)) {
            OVA_ChoosePortrait(item->id/2);return menu_move_sound;
        }
        /* Keep a keyboard-accessible color editor without changing mouse semantics. */
        if((key==K_ENTER || key==K_KP_ENTER) && OVA_PlayerOpenColor(item->id))return menu_move_sound;
    }
    return Menu_DefaultKey(&ovaPlayers.menu,key);
}
/* Normal menu text is semantic. Precise values remain in the separate
 * editor and existing archived CVARs, never copied into these labels. */
static qboolean OVA_PlayerColorLabel(int id,vec4_t swatch,char *label,int size) {
    char token[64],base[64];int group,part,index,i,channel;vec3_t rgb,reference;
    qboolean own=qfalse,inherited=qfalse;
    if(OVA_IsOutlineTint(id)) {
        trap_Cvar_VariableStringBuffer(ovaOutlineCvars[id-OVA_OUTLINE_FIRST],token,sizeof(token));
        if(!OVA_ColorFromToken(token,qfalse,rgb))VectorClear(rgb);
    }else if(id>=100 && id<109) {
        group=(id-100)/3;part=(id-100)%3;own=group==0;
        trap_Cvar_VariableStringBuffer(ovaBodyCvars[group][part],token,sizeof(token));
        index=OVA_BodyIndex(group,part);
        if(index>=0)OVA_PaletteRGB(index,rgb);
        else if(!token[0])inherited=qtrue;
        else if(!OVA_ColorFromToken(token,own,rgb))inherited=qtrue;
    }else if(id==1 || id==3 || id==5 || (id>=6 && id<=8)) {
        group=id>=6?id-6:(id-1)/2;own=group==0;
        trap_Cvar_VariableStringBuffer(ovaPlayerColorCvars[id],token,sizeof(token));
        inherited=!token[0];
        if(!inherited && !OVA_ColorFromToken(token,own,rgb))inherited=qtrue;
        if(inherited && id>=7) {
            trap_Cvar_VariableStringBuffer(ovaBodyCvars[group][1],base,sizeof(base));
            index=OVA_BodyIndex(group,1);
            if(index>=0)OVA_PaletteRGB(index,rgb);
            else if(base[0] && OVA_ColorFromToken(base,own,rgb))index=0;
            else index=-1;
            if(index>=0){Q_strncpyz(label,"BASE",size);goto done;}
        }
    }else return qfalse;
    if(inherited) {
        trap_Cvar_VariableStringBuffer(ovaPlayerColorCvars[group*2+1],base,sizeof(base));
        if(!OVA_ColorFromToken(base,own,rgb))OVA_PaletteRGB(group==2?1:0,rgb);
        Q_strncpyz(label,"BASE",size);
    }else {
        Q_strncpyz(label,"CUSTOM",size);
        for(i=0;i<OVA_PALETTE_COUNT;i++) {
            OVA_PaletteRGB(i,reference);
            for(channel=0;channel<3;channel++)if((int)(rgb[channel]*255+.5f)!=(int)(reference[channel]*255+.5f))break;
            if(channel==3){Q_strncpyz(label,ovaColors[i],size);break;}
        }
    }
done:
    for(channel=0;channel<3;channel++)swatch[channel]=rgb[channel];swatch[3]=1;
    return qtrue;
}

static void OVA_PlayerChoiceDraw(void *ptr) {
    menulist_s *s=ptr;const char *value;char label[64],valueLabel[32];float *color=text_color_normal;
    vec4_t swatch,edge={.02f,.02f,.02f,1};qboolean colorChoice;
    vec4_t plate={.078f,.078f,.086f,1};int id=s->generic.id,y=s->generic.y;
    qboolean enabled=!(s->generic.flags&(QMF_GRAYED|QMF_INACTIVE));
    if(s->generic.flags&QMF_GRAYED)color=text_color_disabled;
    else if(Menu_ItemAtCursor(s->generic.parent)==s){color=text_color_highlight;plate[0]=plate[1]=.15f;plate[2]=.16f;}
    if(s->curvalue<0 || s->curvalue>=s->numitems)return;
    if(id==0 || id==2 || id==4)value=ovaPlayers.display[s->curvalue];
    else value=s->itemnames[s->curvalue];
    if (id>=OVA_OUTLINE_FIRST && id<OVA_OUTLINE_FIRST+OVA_OUTLINE_COUNT &&
        (id-OVA_OUTLINE_FIRST)%3==2 && !ovaPlayers.outlines[id-OVA_OUTLINE_FIRST-2].curvalue) {
        value="OFF";enabled=qfalse;color=text_color_disabled;
    }
    colorChoice=OVA_PlayerColorLabel(id,swatch,valueLabel,sizeof(valueLabel));
    if(colorChoice)value=valueLabel;
    UI_MenuOptionText(s->generic.name,label,sizeof(label));
    UI_FillRect(s->generic.left,s->generic.top,s->generic.right-s->generic.left,s->generic.bottom-s->generic.top,plate);
    UI_OVADrawSizedLabel(s->generic.left+6,y+1,label,62,11,color);
    UI_OVADrawAdjuster(s->generic.left+72,y,1,enabled,color);
    if(colorChoice) {
        float x=s->generic.left+86;
        UI_FillRect(x,y,13,13,edge);UI_FillRect(x+1,y+1,11,11,swatch);
    }
    {
        /* Keep long skin names and localized labels inside the value column.
         * The fixed atlas uses five-unit cells, not six. */
        int width=colorChoice?48:66, right=s->generic.right-20;
        if(!UI_OVADisplayString(right,y+1,value,color,11,width,2)) {
            int cells=5*Q_PrintStrlen(value);
            if(cells<=width)UI_DrawSmallText(right-cells,y+2,value,color);
            else UI_OVADrawSizedLabel(right-width,y+1,value,width,10,color);
        }
    }
    UI_OVADrawAdjuster(s->generic.right-12,y,-1,enabled,color);
}
static void OVA_PlayerChoiceBounds(menulist_s *s) {
    s->generic.flags|=QMF_NODEFAULTINIT; /* Initialized once, keep authored column bounds during shared layout. */
    s->generic.left=s->generic.x;s->generic.right=s->generic.x+OVA_UI_PLAYER_WIDTH;
    s->generic.top=s->generic.y-2;s->generic.bottom=s->generic.top+OVA_UI_PLAYER_ROW_HEIGHT;
}

static void OVA_RefreshOwnPlayerSelection(void) {
    char model[MAX_QPATH], skin[MAX_QPATH], value[MAX_CVAR_VALUE_STRING], *slash;
    int i;

    trap_Cvar_VariableStringBuffer("model",value,sizeof(value));
    if (!strcmp(value,ovaPlayers.ownSelection)) return;
    Q_strncpyz(ovaPlayers.ownSelection,value,sizeof(ovaPlayers.ownSelection));
    Q_strncpyz(model,value,sizeof(model));
    slash = strchr(model,'/');
    if (slash) *slash++ = 0;
    Q_strncpyz(skin,slash ? slash : "default",sizeof(skin));
    UI_OVAResolveCharacterProfile(model,skin);
    for (i=0;i<ovaPlayers.count;i++) {
        if (Q_stricmp(model,ovaPlayers.model[i])) continue;
        ovaPlayers.choice[0].curvalue=i;
        OVA_SetPlayerSkin(0,skin);
        OVA_PlayerSkins(0);
        return;
    }
}

static void OVA_PreviewOutlineSettings(playerInfo_t *preview,int group) {
    int weapon,level,i,c;
    vec3_t rgb;
    char token[64];
    memset(preview->ovaOutline,0,sizeof(preview->ovaOutline));
    for(weapon=0;weapon<2;weapon++) {
        i=group*6+weapon*3;
        level=(int)Com_Clamp(0,3,trap_Cvar_VariableValue(ovaOutlineCvars[i]));
        if(!level)continue;
        trap_Cvar_VariableStringBuffer(ovaOutlineCvars[i+1],token,sizeof(token));
        if(!OVA_ColorFromToken(token,qfalse,rgb))VectorClear(rgb);
        for(c=0;c<3;c++)preview->ovaOutlineRGB[weapon][c]=(byte)(255*rgb[c]+.5f);
        preview->ovaOutline[weapon][0]=level;
        preview->ovaOutline[weapon][1]=(trap_Cvar_VariableValue(ovaOutlineCvars[i+2])!=0);
    }
}

static void OVA_PreparePlayerPreview(int group,qboolean draw) {
    int slot,selected,style,channel;char model[MAX_QPATH],token[64];vec3_t angles={0,150,0},rgb;
    if(!ovaPlayers.count)return;
    if(group==0) OVA_RefreshOwnPlayerSelection();
    {
        playerInfo_t *preview=&ovaLoaded.preview[group];
        slot=group*2;selected=ovaPlayers.choice[slot].curvalue;
        if(selected<0 || selected>=ovaPlayers.count)return;
        Com_sprintf(model,sizeof(model),"%s/%s",ovaPlayers.model[selected],ovaPlayers.skin[group]);
        style=OVA_PlayerVisualStyle(group);
        if(Q_stricmp(model,ovaLoaded.previewModel[group]) || style!=ovaLoaded.previewStyle[group]) {
            float retainedYaw=preview->ovaPreviewYaw;
            qboolean replayTaunt = group == 0 && UI_TauntPreviewAnim(preview) != 0;
            UI_PlayerInfo_SetModelForStyle(preview,model,style,qfalse);
            UI_PlayerInfo_SetInfo(preview,LEGS_IDLE,TORSO_STAND,angles,angles,WP_RAILGUN,qfalse);
            UI_PlayerInfo_FitIdlePreview(preview);
            preview->ovaPreviewYaw=retainedYaw;
            if (replayTaunt) ovaPlayers.restartTaunt = qtrue;
            ovaLoaded.previewStyle[group]=style;
            Q_strncpyz(ovaLoaded.previewModel[group],model,sizeof(ovaLoaded.previewModel[group]));
        }
        if (!draw) return;
        OVA_PreviewOutlineSettings(preview,group);
        trap_Cvar_VariableStringBuffer(ovaPlayerColorCvars[slot+1],token,sizeof(token));
        if(!OVA_ColorFromToken(token,group?qfalse:qtrue,rgb))OVA_PaletteRGB(ovaPlayers.choice[slot+1].curvalue,rgb);
        for(channel=0;channel<3;channel++)preview->ovaPreviewRGBA[channel]=(byte)(255*rgb[channel]);
        preview->ovaPreviewRGBA[3]=255;
        OVA_BodyPreviewColors(group,preview);
        /* Reuse the existing rail material's entity tint, matching owner effects.
         * Empty team/enemy overrides retain the current torso inheritance. */
        selected=ovaPlayers.choice[6+group].curvalue-(group?1:0);
        trap_Cvar_VariableStringBuffer(ovaPlayerColorCvars[6+group],token,sizeof(token));
        if(group && !token[0] && selected<0)memcpy(preview->ovaPreviewWeaponRGBA,preview->ovaPreviewPartRGBA[1],4);
        else {
            if(!OVA_ColorFromToken(token,group?qfalse:qtrue,rgb))OVA_PaletteRGB(selected,rgb);
            for(channel=0;channel<3;channel++)preview->ovaPreviewWeaponRGBA[channel]=(byte)(255*rgb[channel]);
            preview->ovaPreviewWeaponRGBA[3]=255;
        }
        if (!Q_stricmp(ovaPlayers.skin[group], "bright")) {
            OVA_LimitBrightSkinTint(preview->ovaPreviewRGBA);
            for (channel = 0; channel < 3; ++channel)
                OVA_LimitBrightSkinTint(preview->ovaPreviewPartRGBA[channel]);
        }
        if (group == 0 && ovaPlayers.restartTaunt) {
            UI_StartTauntPreview(preview, 0);
            ovaPlayers.restartTaunt = qfalse;
        }
        UI_DrawPlayer(OVA_UI_LEFT+5+OVA_UI_PLAYER_STEP*group,156,160,94,preview,uis.realtime);
    }
}
#include "ova_beta090_mvp_record_ui.inc"
static void OVA_PlayerDraw(void) {
    static const char *groups[]={"","TEAM","ENEMY"};
    vec4_t bar={.149f,.149f,.161f,1};int group;
    const menucommon_s *item;
    static const ovaSettingHelp_t help[]={
        {0,"Choose your player model.","model","installed models"},
        {1,"Choose your model's base color.","color2","palette"},
        {2,"Choose the model used for teammates.","cg_teamModel","installed models"},
        {3,"Choose the base color for teammates.","cg_teamColor","palette or custom RGB"},
        {4,"Choose the model used for opponents.","cg_enemyModel","installed models"},
        {5,"Choose the base color for opponents.","cg_enemyColor","palette or custom RGB"},
        {6,"Choose your rail effect color.","color1","palette"},
        {7,"Choose your team's weapon tint.","cg_teamWeaponColor","inherit or RGB"},
        {8,"Choose opposing weapon tint.","cg_enemyWeaponColor","inherit or RGB"},
        {21,"Choose your model's skin.","cg_playerVisualMode","skin / fullbright / two-tone"},
        {22,"Choose the skin used for teammates.","cg_teamVisualMode","skin / fullbright / two-tone"},
        {23,"Choose the skin used for opponents.","cg_enemyVisualMode","skin / fullbright / two-tone"},
        {24,"Record a celebration for the round MVP screen.",NULL,NULL},
        {OVA_OUTLINE_PAGE,"Switch between model colors and outline settings for all three groups.",NULL,NULL}
    };
    vec4_t backdrop={.205f,.215f,.23f,1};
    Menu_Draw(&ovaPlayers.menu);
    for(group=0;group<3;group++)UI_FillRect(OVA_UI_LEFT+group*OVA_UI_PLAYER_STEP,156,OVA_UI_PLAYER_WIDTH,94,backdrop);
    /* Submit the three views together before the next 2D draw triggers bloom. */
    for(group=0;group<3;group++) OVA_PreparePlayerPreview(group,qtrue);
    for(group=0;group<3;group++) {
        int left=OVA_UI_LEFT+OVA_UI_PLAYER_STEP*group;
        UI_DrawPlayerArrows(left+5,156,160,94,&ovaLoaded.preview[group]);
        if(group) {
            float width=UI_OVASizedLabelWidth(groups[group],14);
            UI_FillRect(left,130,OVA_UI_PLAYER_WIDTH,24,bar);
            UI_OVADrawSizedLabel(left+(OVA_UI_PLAYER_WIDTH-width)/2,135,groups[group],OVA_UI_PLAYER_WIDTH-16,14,color_white);
        }
        /* Group identity is already in the equal-height header. */
    }
    item=Menu_ItemAtCursor(&ovaPlayers.menu);
    if(item && item->id>=OVA_OUTLINE_FIRST && item->id<OVA_OUTLINE_FIRST+OVA_OUTLINE_COUNT) {
        int index=item->id-OVA_OUTLINE_FIRST;
        const char *caption=index%3==0?"Choose the outline width.":index%3==1?"Select the color swatch to edit RGB.":"Add a dark outer edge when this outline is on.";
        UI_OVADrawSettingHelp(item,caption,ovaOutlineCvars[index],index%3==0?"off / thin / medium / thick":index%3==1?"palette / RGB":"off / on");
    } else if(item && item->id>=100 && item->id<109)
        UI_OVADrawSettingHelp(item,"Choose a color for this part of the model.",ovaBodyCvars[(item->id-100)/3][(item->id-100)%3],"inherit / palette / RGB");
    else UI_OVAMenuSettingHelp(&ovaPlayers.menu,help,(int)(sizeof(help)/sizeof(help[0])));
    if(!ovaPlayers.count)UI_DrawString(320,200,"No complete local player model found",UI_CENTER|UI_SMALLFONT,color_white);
}
static void OVA_BuildPlayerSettings(void) {
    static const char *titles[]={"Model:","Color:","Model:","Color:","Model:","Color:","Weapon:","Weapon:","Weapon:"};
    static const int rows[]={OVA_UI_PLAYER_ROW_Y,OVA_UI_PLAYER_ROW_Y+2*OVA_UI_PLAYER_ROW_STEP,OVA_UI_PLAYER_ROW_Y,OVA_UI_PLAYER_ROW_Y+2*OVA_UI_PLAYER_ROW_STEP,OVA_UI_PLAYER_ROW_Y,OVA_UI_PLAYER_ROW_Y+2*OVA_UI_PLAYER_ROW_STEP,OVA_UI_PLAYER_ROW_Y+6*OVA_UI_PLAYER_ROW_STEP,OVA_UI_PLAYER_ROW_Y+6*OVA_UI_PLAYER_ROW_STEP,OVA_UI_PLAYER_ROW_Y+6*OVA_UI_PLAYER_ROW_STEP};
    static const int order[]={0,21,1,6,2,22,3,7,4,23,5,8};
    static const char *cvars[]={"model","color2","cg_forceTeamModel","cg_teamColor","cg_forceEnemyModel","cg_enemyColor","color1","cg_teamWeaponColor","cg_enemyWeaponColor"};
    char mode[16], value[64], *slash;
    int i,j,id;
    memset(&ovaPlayers,0,sizeof(ovaPlayers));
    ovaNextRosterSlot=0;
    UI_OVAActiveProvider(mode,sizeof(mode));
    for (i = 0; i < sizeof(ovaOAPlayers) / sizeof(ovaOAPlayers[0]); ++i) OVA_PlayerAdd(ovaOAPlayers[i], qfalse);
    if (OVA097_QLProfile(mode)) {
        int firstQL = ovaPlayers.count;
        for (i = 0; i < sizeof(ovaPlayerRoster) / sizeof(ovaPlayerRoster[0]); ++i) OVA_PlayerAdd(ovaPlayerRoster[i], qtrue);
        if (trap_Cvar_VariableValue("developer"))
            Com_Printf("OVA CHARACTER menu: %d OpenArena, %d Quake Live\n", firstQL, ovaPlayers.count - firstQL);
    }
    trap_Cvar_Register(NULL,"cg_forceTeamModel","sarge/bright",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_forceEnemyModel","smarine/bright",CVAR_ARCHIVE);
    ovaPlayers.menu.fullscreen=qtrue; ovaPlayers.menu.wrapAround=qtrue;
    ovaPlayers.menu.draw=OVA_PlayerDraw; ovaPlayers.menu.key=OVA_PlayerKey;
    ovaPlayers.banner.generic.type=MTYPE_BTEXT; ovaPlayers.banner.generic.x=320; ovaPlayers.banner.generic.y=24;
    ovaPlayers.banner.string="PLAYER SETTINGS"; ovaPlayers.banner.style=UI_CENTER; ovaPlayers.banner.color=color_white;
    Menu_AddItem(&ovaPlayers.menu,&ovaPlayers.banner);
    ovaPlayers.name.generic.type=MTYPE_PTEXT;
    ovaPlayers.name.generic.flags=QMF_NODEFAULTINIT|QMF_INACTIVE;
    ovaPlayers.name.generic.ownerdraw=OVA_PlayerNameCaption;
    ovaPlayers.name.generic.flags|=QMF_OWNERDRAW;
    ovaPlayers.name.generic.left=OVA_UI_LEFT;ovaPlayers.name.generic.right=OVA_UI_LEFT+OVA_UI_PLAYER_WIDTH;
    ovaPlayers.name.generic.top=130;ovaPlayers.name.generic.bottom=154;
    ovaPlayers.name.generic.x=OVA_UI_LEFT+OVA_UI_PLAYER_WIDTH/2;ovaPlayers.name.generic.y=134;
    trap_Cvar_VariableStringBuffer("name",ovaPlayers.caption,sizeof(ovaPlayers.caption));
    ovaPlayers.captionFont=UI_OVANameFont();
    ovaPlayers.name.string=ovaPlayers.caption;
    Menu_AddItem(&ovaPlayers.menu,&ovaPlayers.name);
    for(i=0;i<9;i++) {
        ovaPlayers.choice[i].generic.type=MTYPE_SPINCONTROL;
        ovaPlayers.choice[i].generic.name=titles[i]; ovaPlayers.choice[i].generic.id=i;
        ovaPlayers.choice[i].generic.x=OVA_UI_LEFT+OVA_UI_PLAYER_STEP*(i>=6?i-6:i/2);
        ovaPlayers.choice[i].generic.ownerdraw=OVA_PlayerChoiceDraw;
        ovaPlayers.choice[i].generic.flags|=QMF_SMALLFONT|QMF_OWNERDRAW; ovaPlayers.choice[i].generic.y=rows[i];
        ovaPlayers.choice[i].generic.callback=OVA_PlayerEvent;
        ovaPlayers.choice[i].itemnames=(i==0||i==2||i==4) ? ovaPlayers.labels : i>=7 ? ovaBodyOptions : ovaColors;
        if(!ovaPlayers.count) ovaPlayers.choice[i].generic.flags|=QMF_GRAYED;
        if(i>=7)trap_Cvar_Register(NULL,cvars[i],"",CVAR_ARCHIVE);
        trap_Cvar_VariableStringBuffer(cvars[i],value,sizeof(value));
        if(i==0||i==2||i==4) {
            char skin[MAX_QPATH];
            /* CGAME renders these selectors. Prefer console changes over the UI alias. */
            if(i==2 || i==4) {
                char effective[MAX_QPATH];
                trap_Cvar_VariableStringBuffer(i==2?"cg_teamModel":"cg_enemyModel",effective,sizeof(effective));
                if(effective[0]) Q_strncpyz(value,effective,sizeof(value));
            }
            slash=strchr(value,'/');
            if (slash) *slash++=0;
            Q_strncpyz(skin, slash ? slash : "default", sizeof(skin));
            OVA_ResolveCharacterPart(value, skin, OVA097_QLProfile(mode));
            for(j=0;j<ovaPlayers.count;j++) if(!Q_stricmp(value,ovaPlayers.model[j]))break;
            if (j < ovaPlayers.count) ovaPlayers.choice[i].curvalue=j;
            else if (ovaPlayers.count) Q_strncpyz(skin, "default", sizeof(skin));
            OVA_SetPlayerSkin(i/2, skin);
        } else {
            j=OVA_PaletteIndex(value,i==1 || i==6);
            if(i>=7)ovaPlayers.choice[i].curvalue=j+1;
            else if(j>=0)ovaPlayers.choice[i].curvalue=j;
        }

    }
    {
        static const int styleRows[]={OVA_UI_PLAYER_ROW_Y+OVA_UI_PLAYER_ROW_STEP,OVA_UI_PLAYER_ROW_Y+OVA_UI_PLAYER_ROW_STEP,OVA_UI_PLAYER_ROW_Y+OVA_UI_PLAYER_ROW_STEP};
        for(i=0;i<3;i++) {
            menulist_s *style=&ovaPlayers.style[i];
            trap_Cvar_Register(NULL,ovaStyleCvars[i],"1",CVAR_ARCHIVE);
            style->generic.type=MTYPE_SPINCONTROL;style->generic.id=21+i;
            style->generic.name="Skin:";style->generic.x=OVA_UI_LEFT+OVA_UI_PLAYER_STEP*i;style->generic.y=styleRows[i];
            style->generic.flags=QMF_SMALLFONT|QMF_OWNERDRAW;style->generic.callback=OVA_PlayerEvent;
            style->generic.ownerdraw=OVA_PlayerChoiceDraw;
            OVA_PlayerSkins(i);
            if(!ovaPlayers.count)style->generic.flags|=QMF_GRAYED;
        }
    }
    for(i=0;i<sizeof(order)/sizeof(order[0]);i++) {
        id=order[i];
        if(id>=21) {
            Menu_AddItem(&ovaPlayers.menu,&ovaPlayers.style[id-21]);
            OVA_PlayerChoiceBounds(&ovaPlayers.style[id-21]);
        } else {
            Menu_AddItem(&ovaPlayers.menu,&ovaPlayers.choice[id]);
            OVA_PlayerChoiceBounds(&ovaPlayers.choice[id]);
        }
    }
    OVA_AddBodyControls();
    ovaPlayers.record.generic.type=MTYPE_PTEXT;ovaPlayers.record.generic.x=120;ovaPlayers.record.generic.y=432;
    ovaPlayers.record.generic.id=24;ovaPlayers.record.generic.callback=OVA_PlayerEvent;
    ovaPlayers.record.string="MVP SHOWCASE";ovaPlayers.record.style=UI_CENTER|UI_SMALLFONT;ovaPlayers.record.color=color_white;
    Menu_AddItem(&ovaPlayers.menu,&ovaPlayers.record);
    {
        static const char *labels[]={"Player outline:","Color:","Dark edge:","Weapon outline:","Color:","Dark edge:"};
        static const char *levels[]={"OFF","THIN","MEDIUM","THICK",NULL};
        static const char *toggle[]={"OFF","ON",NULL};
        for(i=0;i<OVA_OUTLINE_COUNT;i++) {
            menulist_s *control=&ovaPlayers.outlines[i];
            int col=i%3;
            trap_Cvar_Register(NULL,ovaOutlineCvars[i],i%6==1?"#000000":i%6==4?"#ffffff":"0",CVAR_ARCHIVE);
            control->generic.type=MTYPE_SPINCONTROL;
            control->generic.id=OVA_OUTLINE_FIRST+i;
            control->generic.name=labels[i%6];
            control->generic.x=OVA_UI_LEFT+OVA_UI_PLAYER_STEP*(i/6);
            control->generic.y=OVA_UI_PLAYER_ROW_Y+(i%6+(i%6>=3))*OVA_UI_PLAYER_ROW_STEP;
            control->generic.flags=QMF_SMALLFONT|QMF_OWNERDRAW;
            control->generic.callback=OVA_PlayerEvent;
            control->generic.ownerdraw=OVA_PlayerChoiceDraw;
            control->itemnames=col==0?levels:col==1?ovaColors:toggle;
            if(col==1){
                trap_Cvar_VariableStringBuffer(ovaOutlineCvars[i],value,sizeof(value));
                j=OVA_PaletteIndex(value,qfalse);
                control->curvalue=j>=0?j:0;
            }else control->curvalue=(int)Com_Clamp(0,col==0?3:1,trap_Cvar_VariableValue(ovaOutlineCvars[i]));
            Menu_AddItem(&ovaPlayers.menu,control);
            OVA_PlayerChoiceBounds(control);
        }
    }
    ovaPlayers.outlinePage.generic.type=MTYPE_PTEXT;
    ovaPlayers.outlinePage.generic.x=320;
    ovaPlayers.outlinePage.generic.y=372;
    ovaPlayers.outlinePage.generic.id=OVA_OUTLINE_PAGE;
    ovaPlayers.outlinePage.generic.callback=OVA_PlayerEvent;
    ovaPlayers.outlinePage.string="PLAYER AND WEAPON OUTLINES";
    ovaPlayers.outlinePage.generic.flags=QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
    ovaPlayers.outlinePage.style=UI_CENTER|UI_SMALLFONT;
    ovaPlayers.outlinePage.color=color_white;
    Menu_AddItem(&ovaPlayers.menu,&ovaPlayers.outlinePage);
    OVA_OutlinePage(qfalse);
    ovaPlayers.back.generic.type=MTYPE_PTEXT; ovaPlayers.back.generic.x=320; ovaPlayers.back.generic.y=450;
    ovaPlayers.back.generic.id=20; ovaPlayers.back.generic.callback=OVA_PlayerEvent;
    ovaPlayers.back.string="BACK"; ovaPlayers.back.style=UI_CENTER; ovaPlayers.back.color=color_white;
    Menu_AddItem(&ovaPlayers.menu,&ovaPlayers.back);
    for(i=0;i<3;i++)ovaPlayers.selectedModel[i]=ovaPlayers.choice[2*i].curvalue;
    OVA_PlayerSortOptions();
}
qboolean PlayerSettings_Cache(void) {
    int group;
    qboolean outlines=ovaPlayers.showingOutlines;
    int cursor = uis.activemenu == &ovaPlayers.menu ? ovaPlayers.menu.cursor : -1;
    if (uis.activemenu == &ovaMvpRecord.menu) return qfalse;
    memset(ovaRosterReady,0,sizeof(ovaRosterReady));
    memset(&ovaLoaded,0,sizeof(ovaLoaded));
    OVA_BuildPlayerSettings();
    if (cursor>=0 && outlines) OVA_OutlinePage(qtrue);
    if (cursor >= 0 && cursor < ovaPlayers.menu.nitems) Menu_SetCursor(&ovaPlayers.menu, cursor);
    for(group=0;group<3;group++) OVA_PreparePlayerPreview(group,qfalse);
    return qtrue;
}
void UI_PlayerSettingsMenu(void) {
    OVA_BuildPlayerSettings();
    UI_PushMenu(&ovaPlayers.menu);
}
