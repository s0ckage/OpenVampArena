/* Concept 11/12 presentation on the existing Q3 menu widgets. GPL-2.0-or-later.
 * No gameplay, video Cvars, input buffering or per-frame asset I/O. */
extern qboolean OVA_IsRootMenu(menuframework_s *menu);
static const char *ovaCategoryNames[]={"GAME","DISPLAY","GRAPHICS","AUDIO","CONTROLS","PLAYER"};
static menutext_s ovaCategoryItems[6][6];
static qhandle_t ovaFinalMain,ovaHeaderLogo,ovaHeaderBar;
#include "ova_beta090_final_ui_geometry.h"
#include "ova_beta090_final_menu_build.inc"

static int OVA_SettingsCategory(menuframework_s *menu) {
    int i,j;
    if(!menu || OVA_IsRootMenu(menu))return -1;
    if(menu->settingsCategory)return menu->settingsCategory-1;
    for(i=0;i<menu->nitems;i++) {
        menucommon_s *item=menu->items[i];
        const char *title;
        if(item->type!=MTYPE_BTEXT && !(item->type==MTYPE_PTEXT && (item->flags&QMF_INACTIVE) && item->y<60))continue;
        title=((menutext_s*)item)->string;
        if(!title)continue;
        if(!Q_stricmp(title,"GAME OPTIONS"))return 0;
        if(!Q_stricmp(title,"PLAYER SETTINGS"))return 5;
        if(!Q_stricmp(title,"SOUND"))return 3;
        if(!Q_stricmp(title,"WEAPON CONFIG"))return 4;
        for(j=0;j<6;j++)if(!Q_stricmp(title,ovaCategoryNames[j]))return j;
    }
    return -1;
}
static void OVA_ConceptHeading(void *ptr) {
    menutext_s *item=ptr;
    int category=OVA_SettingsCategory(item->generic.parent);
    /* Titles have their own right-aligned header slot, clear of both the
     * original logo and browser/scan controls below y60. */
    UI_DrawString(OVA_UI_RIGHT-12,OVA_UI_HEADER_TEXT_Y,category>=0?(category==5?"PLAYER SETTINGS":"SETTINGS"):item->string,UI_SMALLFONT|UI_RIGHT,color_white);
}
#define OVA_BUTTON_PLATE_SCOPE static
#define OVA_BUTTON_PLATE OVA_TitleSelection
#define OVA_BUTTON_ADJUST UI_AdjustFrom640
#define OVA_BUTTON_FILL UI_FillRect
#include "../qcommon/ova_button_plate.inc"
void UI_OVADrawButtonPlate(float x,float y,float w,float h,const float *color) {
    if(OVA_IsRootMenu(uis.activemenu))OVA_TitleSelection(x,y,w,h,color);
    else UI_FillRect(x,y,w,h,color);
}
static void OVA_CacheHeader(void) {
    if(!ovaHeaderLogo)ovaHeaderLogo=trap_R_RegisterShaderNoMip("gfx/openvamparena/ui/final/header-logo");
    if(!ovaHeaderBar)ovaHeaderBar=trap_R_RegisterShaderNoMip("gfx/openvamparena/ui/final/header-bar");
}
static void OVA_ConceptHeader(void) {
    vec4_t wine={OVA_HEADER_WINE_R,OVA_HEADER_WINE_G,OVA_HEADER_WINE_B,1};
    float x,y,w,h;
    if(UI_OVAInGameRoot() && (!uis.activemenu || !uis.activemenu->fullscreen))return;
    /* Independent high-resolution logo and analytically antialiased bar;
     * neither the low-resolution selection mask nor the baked terrain logo. */
    OVA_CacheHeader();
    h=OVA_UI_HEADER_HEIGHT;
    w=h*(2098.0f/318.0f)*(uis.yscale/uis.xscale);
    /* Anchor to the measured A edge at this Y, then keep a five-unit gap.
     * The cap is square in physical pixels, independent of bar width/aspect. */
    x=OVA_UI_LEFT+(h*(OVA_HEADER_EDGE_INTERCEPT+OVA_HEADER_INK_TOP*OVA_HEADER_EDGE_SLOPE)/318.0f)*(uis.yscale/uis.xscale)+5;
    y=OVA_UI_HEADER_Y+h*OVA_HEADER_INK_TOP/318.0f;
    /* Right mask removes32of1024width at its lower corner. Extend the
     * complete bar by32/31 so that LOWER corner meets the actual row edge. */
    {float bw=(OVA_UI_RIGHT-x)*(32.0f/31.0f),bh=h*(OVA_HEADER_INK_BOTTOM-OVA_HEADER_INK_TOP)/318.0f,cap;
     UI_AdjustFrom640(&x,&y,&bw,&bh);cap=bh;
     trap_R_SetColor(wine);
     trap_R_DrawStretchPic(x,y,cap,bh,0,0,.125f,1,ovaHeaderBar);
     trap_R_DrawStretchPic(x+cap,y,bw*.75f-cap,bh,0,0,1,1,uis.whiteShader);
     /* Preserve the existing right-quarter geometry/coverage exactly. */
     trap_R_DrawStretchPic(x+bw*.75f,y,bw*.25f,bh,.75f,0,1,1,ovaHeaderBar);}
    x=OVA_UI_LEFT;y=OVA_UI_HEADER_Y;
    UI_AdjustFrom640(&x,&y,&w,&h);
    trap_R_SetColor(NULL);
    trap_R_DrawStretchPic(x,y,w,h,0,0,1,1,ovaHeaderLogo);
}
static float OVA_TitleLogoWidth(const float rect[4]) {
    return rect[2]*.674f;
}
int UI_OVATitleLogoHalfWidth(void) {
    float rect[4];
    OVA_FinalUIFit(uis.glconfig.vidWidth,uis.glconfig.vidHeight,rect);
    return (int)(.5f*OVA_TitleLogoWidth(rect)/uis.xscale);
}
void UI_OVADrawTitleLogo(void) {
    float rect[4],w,h,y;
    if (!ovaHeaderLogo) ovaHeaderLogo=trap_R_RegisterShaderNoMip("gfx/openvamparena/ui/final/header-logo");
    OVA_FinalUIFit(uis.glconfig.vidWidth,uis.glconfig.vidHeight,rect);
    w=OVA_TitleLogoWidth(rect);
    h=w*(318.0f/2098.0f);
    /* At 16:9 the logo ends before y=198. Both button stacks start below y=226. */
    y=(OVA_INGAME_PANEL_TOP+6)*uis.yscale;
    trap_R_SetColor(NULL);
    trap_R_DrawStretchPic(rect[0]+(rect[2]-w)*.5f,y,w,h,0,0,1,1,ovaHeaderLogo);
}
void UI_OVAConceptBackground(qboolean main) {
    qboolean ingame=UI_OVAInGameRoot();
    /* Fullscreen UI replaces the game draw. Give every such frame its own
     * background, including the first frame after a settings video restart. */
    if(ingame && (!uis.activemenu || !uis.activemenu->fullscreen))return;
    trap_R_SetColor(colorBlack);
    trap_R_DrawStretchPic(0,0,uis.glconfig.vidWidth,uis.glconfig.vidHeight,0,0,0,0,uis.whiteShader);
    trap_R_SetColor(NULL);
    if(main) {
        UI_OVADrawTitleLogo();
        OVA_FinalBuildLabel();return;
    }
    OVA_ConceptHeader();
}
void UI_OVAHeaderTitle(const char *title) {
    float width=UI_OVASizedLabelWidth(title,13);if(width>260)width=260;
    if(width>0)UI_OVADrawSizedLabel(OVA_UI_RIGHT-12-width,OVA_UI_HEADER_TEXT_Y,title,width,13,color_white);
}
void UI_OVAOverlayHeader(const char *title) {
    OVA_ConceptHeader();UI_OVAHeaderTitle(title);
}
static void OVA_CategoryDraw(void *ptr) {
    menutext_s *item=ptr;
    vec4_t secondary={.71f,.71f,.74f,1};
    qboolean active=item->generic.id==OVA_SettingsCategory(item->generic.parent);
    UI_DrawString((item->generic.left+item->generic.right)/2,item->generic.y,item->string,UI_CENTER|UI_SMALLFONT,
        active || Menu_ItemAtCursor(item->generic.parent)==item?color_white:secondary);
}
static int ovaPendingCategory=-1;
static menucommon_s *ovaPendingApply;
static void OVA_ChangeCategory(int category) {
    UI_PopMenu();
    switch(category) {
    case 0:UI_PreferencesMenu();break;
    case 1:UI_DisplayOptionsMenu();break;
    case 2:UI_GraphicsOptionsMenu();break;
    case 3:UI_SoundOptionsMenu();break;
    case 4:UI_ControlsMenu();break;
    case 5:UI_PlayerSettingsMenu();break;
    }
}
static void OVA_DiscardSettings(qboolean result) {
    int category=ovaPendingCategory;
    menucommon_s *apply=ovaPendingApply;
    ovaPendingCategory=-1;
    ovaPendingApply=NULL;
    if(!apply || apply->parent!=uis.activemenu)return;
    if(result && apply->callback) {
        apply->callback(apply,QM_ACTIVATED);
        if(uis.activemenu!=apply->parent)return; /* Validation dialog or restart. */
    }
    OVA_ChangeCategory(category);
}
static qboolean OVA_ConfirmSettingsLeave(menuframework_s *menu,int category) {
    int i;
    if(OVA_SettingsCategory(menu)<0)return qfalse;
    for(i=0;i<menu->nitems;i++) {
        menucommon_s *item=menu->items[i];
        const char *action=OVA_MenuAction(item);
        if(action && (!Q_stricmp(action,"APPLY") || !Q_stricmp(action,"ACCEPT")) && !(item->flags&(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED))) {
            ovaPendingCategory=category;
            ovaPendingApply=item;
            UI_ConfirmMenu("Keep changes?",0,OVA_DiscardSettings);
            return qtrue;
        }
    }
    return qfalse;
}
static void OVA_CategoryEvent(void *ptr,int event) {
    menucommon_s *item=ptr;
    int category=item->id;
    if(event!=QM_ACTIVATED || category==OVA_SettingsCategory(item->parent))return;
    if(!OVA_ConfirmSettingsLeave(item->parent,category))OVA_ChangeCategory(category);
}
qboolean UI_OVACategoryPoint(menucommon_s *item,float x,float y) {
    if(item->callback!=OVA_CategoryEvent)return qtrue;
    if(y<item->top || y>item->bottom || item->bottom<=item->top)return qfalse;
    return x>=item->left && x<=item->right;
}
static qboolean OVA_SettingsFocusCategory(menuframework_s *menu,int category) {
    int i;
    for(i=0;i<menu->nitems;i++) {
        menucommon_s *item=menu->items[i];
        if(item->callback==OVA_CategoryEvent && item->id==category) {
            Menu_SetCursor(menu,i);return qtrue;
        }
    }
    return qfalse;
}
static qboolean OVA_SettingsKey(menuframework_s *menu,int key) {
    menucommon_s *item;
    int category=OVA_SettingsCategory(menu);
    if(category<0 || !menu->nitems)return qfalse;
    item=Menu_ItemAtCursor(menu);
    if(!item)return qfalse;
    if(item->callback==OVA_CategoryEvent && (key==K_LEFTARROW || key==K_RIGHTARROW))
        return OVA_SettingsFocusCategory(menu,(item->id+(key==K_LEFTARROW?5:1))%6);
    if(!menu->scrollEnabled && (key==K_UPARROW || key==K_DOWNARROW))
        return OVA_SettingsFocusCategory(menu,(category+(key==K_UPARROW?5:1))%6);
    return qfalse;
}
qboolean UI_OVASettingsNavigate(menuframework_s *menu,int key) {
    return OVA_SettingsKey(menu,key);
}
static void OVA_ConceptLayout(menuframework_s *menu) {
    int category=OVA_SettingsCategory(menu),i,j,dx,minY=480,rowOffset;
    qboolean attached=qfalse;
    if(category<0)return;
    menu->settingsCategory=category+1;
    for(i=0;i<menu->nitems;i++) {
        menucommon_s *item=menu->items[i];
        if((item->type==MTYPE_SLIDER || item->type==MTYPE_SPINCONTROL || item->type==MTYPE_RADIOBUTTON) &&
            item->y>=60 && item->y<minY)minY=item->y;
    }
    /* Scroll viewports already own row Y coordinates. Never accumulate a
     * content-dependent offset on pinned widgets such as the renderer. */
    rowOffset=!menu->scrollEnabled && minY<OVA_UI_ROW_Y?OVA_UI_ROW_Y-minY:0;
    for(i=0;i<menu->nitems;i++) {
        menucommon_s *item=menu->items[i];
        if(item->callback==OVA_CategoryEvent){attached=qtrue;continue;}
        if(item->type==MTYPE_PTEXT && (item->flags&QMF_INACTIVE) && item->y<60)item->ownerdraw=OVA_ConceptHeading;
        if(item->type==MTYPE_PTEXT && item->y>=60 && item->y<395) {
            const char *name=((menutext_s*)item)->string;
            if(name && (!Q_stricmp(name,"GRAPHICS") || !Q_stricmp(name,"DISPLAY") || !Q_stricmp(name,"SOUND") || !Q_stricmp(name,"NETWORK")))
                item->flags|=QMF_HIDDEN|QMF_INACTIVE;
        }
        if(item->type==MTYPE_SLIDER || item->type==MTYPE_SPINCONTROL || item->type==MTYPE_RADIOBUTTON) {
            if(item->flags&QMF_NODEFAULTINIT)continue;
            item->y+=rowOffset;
            dx=OVA_UI_ARROW_LEFT-item->x;item->x+=dx;item->left+=dx;item->right+=dx;
            item->left=OVA_UI_CONTENT_LEFT;item->right=OVA_UI_RIGHT;
            item->top=item->y-3;item->bottom=item->top+OVA_UI_ROW_HEIGHT;
        }
    }
    if(!attached && menu->nitems+6<=MAX_MENUITEMS) {
        for(j=0;j<6;j++) {
            menutext_s *item=&ovaCategoryItems[category][j];
            memset(item,0,sizeof(*item));
            item->generic.type=MTYPE_PTEXT;item->generic.flags=QMF_NODEFAULTINIT;
            item->generic.id=j;item->generic.x=OVA_UI_LEFT+j*OVA_UI_NAV_STEP+OVA_UI_NAV_WIDTH/2;item->generic.y=103;
            item->generic.left=OVA_UI_LEFT+j*OVA_UI_NAV_STEP;item->generic.right=item->generic.left+OVA_UI_NAV_WIDTH;
            item->generic.top=98;item->generic.bottom=122;
            item->generic.callback=OVA_CategoryEvent;item->generic.ownerdraw=OVA_CategoryDraw;
            item->string=(char*)ovaCategoryNames[j];item->color=color_white;item->style=UI_SMALLFONT;
            Menu_AddItem(menu,item);
        }
    }
}
/* Draw the white-shader decorations together before any font glyphs. This
 * preserves the appearance without alternating line/font batches per row. */
static void OVA_ConceptDecorations(menuframework_s *menu) {
    vec4_t focus={.16f,.075f,.10f,1},active={.298f,.0275f,.0824f,1};
    vec4_t fill={.078f,.078f,.086f,1},alternate={.098f,.098f,.11f,1},nav={.094f,.094f,.106f,1},marker={.65f,.025f,.14f,1};
    int category=OVA_SettingsCategory(menu),i;
    vec4_t rule={.212f,.212f,.227f,1};
    if(menu->fullscreen)UI_FillRect(OVA_UI_LEFT,411,OVA_UI_RIGHT-OVA_UI_LEFT,.5f,rule);
    for(i=0;i<menu->nitems;i++) {
        menucommon_s *item=menu->items[i];
        if((item->flags&QMF_HIDDEN) || !UI_OVAScrollVisible(item))continue;
        UI_OVAScrollClip(item);
        if(item->callback==OVA_CategoryEvent) {
            const float width = item->right - item->left;
            UI_OVADrawButtonPlate(item->left, item->top, width, item->bottom - item->top,
                item->id == category ? active : Menu_ItemAtCursor(menu) == item ? focus : nav);
            if (item->id == category)
                UI_FillRect(item->left, item->bottom - 1, width, 1, marker);
        } else if(!(item->flags&QMF_INACTIVE) && !item->ownerdraw &&
                  !(item->y==OVA_UI_ACTION_Y && OVA_MenuAction(item))) {
            float left=item->left,top=item->top,width=item->right-left,height=item->bottom-top;
            if(category>=0 && (item->type==MTYPE_SPINCONTROL || item->type==MTYPE_RADIOBUTTON || item->type==MTYPE_SLIDER)) {
                left=item->left;top=item->top;width=item->right-left;height=item->bottom-top;
            }
            if(item->type==MTYPE_SCROLLLIST){top-=20;height+=20;}
            if(width>0 && height>0 && (item->type==MTYPE_SPINCONTROL || item->type==MTYPE_RADIOBUTTON ||
                item->type==MTYPE_SLIDER || item->type==MTYPE_FIELD || item->type==MTYPE_SCROLLLIST ||
                item->type==MTYPE_PTEXT || item->type==MTYPE_ACTION))
                UI_FillRect(left,top,width,height,Menu_ItemAtCursor(menu)==item?focus:(OVA_VisibleRowIndex(item)&1)?alternate:fill);
        }
    }
    UI_OVAScissor(qfalse,0,0,0,0);
}
static qboolean OVA_ConceptOption(menucommon_s *item) {
    vec4_t focus={.53f,.53f,.53f,1};
    float *color=(item->flags&QMF_GRAYED)?text_color_disabled:text_color_normal;
    char value[128],label[128];
    int i;
    int category=OVA_SettingsCategory(item->parent);
    qboolean settings=category>=0 || OVA_UniformOption(item);
    if(item->type!=MTYPE_SPINCONTROL && item->type!=MTYPE_RADIOBUTTON && item->type!=MTYPE_SLIDER)return qfalse;
    if(item->parent->scrollRight && item->type==MTYPE_SPINCONTROL) {
        menulist_s *choice=(menulist_s *)item;
        const char *source=choice->itemnames[choice->curvalue];
        float edge=UI_OVAOptionArrowX(item,1)-7;
        float column=(edge-item->left-17)*.5f;
        UI_OVADrawSizedLabel(item->left+7,item->y+1,item->name,column,12,color);
        if(!UI_OVADisplayString(edge,item->y+1,source,color,12,column,2))
            UI_OVADrawSizedLabel(edge-Com_Clamp(0,column,UI_OVASizedLabelWidth(source,12)),
                                  item->y+1,source,column,12,color);
        UI_OVADrawAdjuster(UI_OVAOptionArrowX(item,1),item->y,1,qtrue,color);
        UI_OVADrawAdjuster(UI_OVAOptionArrowX(item,-1),item->y,-1,qtrue,color);
        return qtrue;
    }
    if(!settings && Menu_ItemAtCursor(item->parent)==item)
        UI_FillRect(item->left,item->y-3,item->right-item->left,24,focus);
    if(OVA_DENSE(item)) {
        UI_MenuOptionText(item->name,label,sizeof(label));
        UI_OVADrawSizedLabel(item->left+5,item->y+2,label,OVA_RESET_X(item)-item->left-8,10,color);
    }
    else UI_DrawOptionLabel(settings?item->left+10:item->x-SMALLCHAR_WIDTH,item->y,item->name,
        (settings?UI_LEFT:UI_RIGHT)|UI_SMALLFONT,color);
    if(item->type==MTYPE_SLIDER) {
        menuslider_s *s=(menuslider_s*)item;
        OVA_MenuSliderValue(s,color);
    } else {
        if(item->type==MTYPE_RADIOBUTTON)Q_strncpyz(value,((menuradiobutton_s*)item)->curvalue?"On":"Off",sizeof(value));
        else {
            menulist_s *s=(menulist_s*)item;
            if (s->curvalue >= 0 && s->curvalue < 32 && (s->disabledItems & (1u << s->curvalue)))
                color=text_color_disabled;
            Q_strncpyz(value,s->curvalue>=0 && s->curvalue<s->numitems?s->itemnames[s->curvalue]:"",sizeof(value));
        }
        if (OVA_IsOptionSlider(item)) {
            const menulist_s *choice = (menulist_s *)item;
            const float fraction = choice->numitems > 1 ? (float)choice->curvalue / (choice->numitems - 1) : 0;
            OVA_DrawSliderTrack(item, fraction, value, color);
            return qtrue;
        }
        /* Device names can be very long; keep the full value internally. */
        if(settings && !OVA_DENSE(item)) {
            float room=item->right-38-(item->left+10+UI_OVATextWidth(item->name,UI_SMALLFONT)+16);
            int length=strlen(value);qboolean clipped=qfalse;
            if(room<64)room=64;
            while(length>0 && UI_OVATextWidth(value,UI_SMALLFONT)>room) {
                length--;while(length>0 && (value[length]&0xc0)==0x80)length--;
                value[length]=0;clipped=qtrue;
            }
            if(clipped && length>=3) {
                for(i=0;i<3;i++){length--;while(length>0 && (value[length]&0xc0)==0x80)length--;}
                value[length]=0;Q_strcat(value,sizeof(value),"...");
            }
        }else if(!settings && strlen(value)>OVA_UI_VALUE_CHARS){int limit=OVA_UI_VALUE_CHARS;for(i=limit-3;i<limit;i++)value[i]='.';value[limit]=0;}
        if(settings)UI_OVADrawAdjuster(UI_OVAOptionArrowX(item,-1),item->y,-1,!(item->flags&(QMF_GRAYED|QMF_INACTIVE)),color);
        if(OVA_DENSE(item)) {
            float room=OVA_SPLIT(item)?105:item->right-OVA_RESET_X(item)-95;
            UI_OVADrawSizedLabel(item->right-34-OVA_MIN(room,UI_OVASizedLabelWidth(value,10)),item->y+2,value,room,10,color);
        } else UI_DrawString(settings?item->right-38:item->x+8,item->y,value,(settings?UI_RIGHT:UI_LEFT)|UI_SMALLFONT,color);
        if(settings)UI_OVADrawAdjuster(UI_OVAOptionArrowX(item,1),item->y,1,!(item->flags&(QMF_GRAYED|QMF_INACTIVE)),color);
    }
    return qtrue;
}
static qboolean OVA_ConceptText(menucommon_s *generic) {
    menutext_s *item=(menutext_s*)generic;
    vec4_t fill={.53f,.53f,.53f,1};
    int x=generic->x,style,width;
    if(generic->type!=MTYPE_PTEXT || !item->string)return qfalse;
    if(UI_OVAMenuButton(generic))return qtrue;
    style=(item->style&(UI_CENTER|UI_RIGHT))|UI_SMALLFONT;
    width=Q_PrintStrlen(item->string)*SMALLCHAR_WIDTH;
    if(style&UI_CENTER)x-=width/2;
    else if(style&UI_RIGHT)x-=width;
    if(!(generic->flags&QMF_INACTIVE) &&
       (Menu_ItemAtCursor(generic->parent)==generic || (generic->flags&QMF_HIGHLIGHT)))
        UI_FillRect(generic->left,generic->top,generic->right-generic->left,generic->bottom-generic->top,fill);
    UI_DrawString(generic->x,generic->y,item->string,style,
        generic->flags&QMF_GRAYED?text_color_disabled:color_white);
    return qtrue;
}
