/* Shared skin and footer placement for the existing Q3 UI widgets. */
static void OVA_ConceptLayout(menuframework_s *menu);
static int OVA_SettingsCategory(menuframework_s *menu);
static void OVA_ConceptHeading(void *ptr);
static void OVA_ConceptDecorations(menuframework_s *menu);
extern qboolean OVA_IsRootMenu(menuframework_s *menu);
static qboolean OVA_UniformOption(menucommon_s *item) {
    return item && item->name && !item->ownerdraw && !(item->flags&QMF_NODEFAULTINIT) &&
        (item->type==MTYPE_SLIDER || item->type==MTYPE_SPINCONTROL || item->type==MTYPE_RADIOBUTTON);
}
static const char *OVA_MenuAction(menucommon_s *item) {
    const char *name;
    if(item->actionLabel)return item->actionLabel;
    if(item->type==MTYPE_PTEXT) {
        name=((menutext_s*)item)->string;
        if(name && (!Q_stricmp(name,"<") || !Q_stricmp(name,">")))return NULL;
        if(name && !Q_stricmp(name,"ACCEPT"))return "APPLY";
        if(name && (!Q_stricmp(name,"BACK") || !Q_stricmp(name,"FIGHT") || !Q_stricmp(name,"APPLY") ||
            !Q_stricmp(name,"LEAVE ARENA") || !Q_stricmp(name,"REMOVE BOT") || !Q_stricmp(name,"ADD BOT") || !Q_stricmp(name,"AUTHENTICATE") || !Q_stricmp(name,"ADD TO FAVORITES") || (item->callback && item->y>=395 && item->parent && item->parent->fullscreen && !OVA_IsRootMenu(item->parent))))return name;
    } else if(item->type==MTYPE_BITMAP && item->name) {
        name=item->name;
        if(strstr(name,"/back_"))return "BACK";
        if(strstr(name,"/accept_"))return "APPLY";
        if(strstr(name,"/fight_"))return "FIGHT";
        if(strstr(name,"/next_"))return "NEXT";
    }
    return NULL;
}
void UI_OVAMenuLayout(menuframework_s *menu) {
    int i,next=OVA_UI_LEFT,primary=-1,primaryWidth=0;
    if(!menu || menu->ovaDialog || OVA_IsRootMenu(menu) || UI_OVAIsPauseMenu(menu))return;
    OVA_ConceptLayout(menu);
    /* Preserve hidden action slots so Apply visibility cannot move Back.
     * The existing primary action owns the right; secondary actions use the
     * remaining row after Back. Layout never activates callbacks. */
    for(i=0;i<menu->nitems;i++) {
        menucommon_s *item=menu->items[i];
        const char *action=UI_OVAScrollIsRow(item)?NULL:OVA_MenuAction(item);
        if(OVA_UniformOption(item)) {
            item->x=OVA_UI_ARROW_LEFT;item->left=OVA_UI_CONTENT_LEFT;item->right=OVA_UI_RIGHT;
            item->top=item->y-3;item->bottom=item->top+OVA_UI_ROW_HEIGHT;
        }
        if(!action || item->y<395)continue;
        if(!Q_stricmp(action,"BACK"))next=OVA_UI_LEFT+OVA_UI_ACTION_WIDTH+OVA_UI_GAP;
        else if(primary<0 || !Q_stricmp(action,"APPLY") || !Q_stricmp(action,"ACCEPT") ||
                !Q_stricmp(action,"CONNECT") || !Q_stricmp(action,"FIGHT") ||
                (OVA_SettingsCategory(menu)==5 && !Q_stricmp(action,"RESET SETTINGS")))primary=i;
    }
    if(primary>=0) {
        primaryWidth=(int)UI_OVATextWidth(OVA_MenuAction(menu->items[primary]),UI_SMALLFONT)+24;
        if(primaryWidth<OVA_UI_ACTION_WIDTH)primaryWidth=OVA_UI_ACTION_WIDTH;
    }
    for(i=0;i<menu->nitems;i++) {
        menucommon_s *item=menu->items[i];
        const char *action=UI_OVAScrollIsRow(item)?NULL:OVA_MenuAction(item);
        if(item->type==MTYPE_BTEXT) {
            item->x=320;item->y=16;
            ((menutext_s*)item)->style=UI_CENTER;
            item->ownerdraw=OVA_ConceptHeading;
        }
        if(item->type==MTYPE_PTEXT && !item->ownerdraw && !(item->flags&QMF_HIDDEN)) {
            menutext_s *text=(menutext_s*)item;
            int width=text->string?(int)UI_OVATextWidth(text->string,UI_SMALLFONT):0;
            int left=item->x;
            if(text->style&UI_CENTER)left-=width/2;
            else if(text->style&UI_RIGHT)left-=width;
            item->left=left-8;item->right=left+width+8;
            item->top=item->y-4;item->bottom=item->y+20;
        }
        if(item->type==MTYPE_PTEXT && ((menutext_s*)item)->string &&
            (!Q_stricmp(((menutext_s*)item)->string,"<") || !Q_stricmp(((menutext_s*)item)->string,">"))) {
            item->x=320+(!Q_stricmp(((menutext_s*)item)->string,"<")?-72:72);
            item->y=OVA_UI_ACTION_Y;item->left=item->x-20;item->right=item->x+20;
            item->top=OVA_UI_ACTION_Y-6;item->bottom=item->top+OVA_UI_ACTION_HEIGHT;
            ((menutext_s*)item)->style=UI_CENTER|UI_SMALLFONT;
            continue;
        }
        if(!action || (item->y<395 && Q_stricmp(action,"BACK")))continue;
        /* Hidden/disabled actions retain their slot. Back is independent of
         * content height, label length and pending Apply visibility. */
        {
            int width=(int)UI_OVATextWidth(action,UI_SMALLFONT)+24;
            if(width<OVA_UI_ACTION_WIDTH)width=OVA_UI_ACTION_WIDTH;
            if(!Q_stricmp(action,"BACK")) {
                width=OVA_UI_ACTION_WIDTH;item->left=OVA_UI_LEFT;
            } else if(i==primary) {
                width=primaryWidth;item->left=OVA_UI_RIGHT-width;
            } else {item->left=next;next+=width+OVA_UI_GAP;}
            item->right=item->left+width;item->x=(item->left+item->right)/2;
        }
        item->y=OVA_UI_ACTION_Y;
        item->top=OVA_UI_ACTION_Y-6;item->bottom=item->top+OVA_UI_ACTION_HEIGHT;
        if(item->type==MTYPE_PTEXT) {
            menutext_s *text=(menutext_s*)item;
            text->style=UI_CENTER|UI_SMALLFONT;
            item->flags&=~(QMF_LEFT_JUSTIFY|QMF_RIGHT_JUSTIFY);
        }
    }
}
void UI_OVAMenuPanel(menuframework_s *menu) {
    vec4_t plate={0,0,0,.87f},border={.4f,.4f,.4f,.28f};
    int i;
    if(!menu || menu->ovaDialog || OVA_IsRootMenu(menu))return;
    /* The first ESC menu stays a compact overlay over live gameplay. */
    if(!menu->fullscreen)for(i=0;i<menu->nitems;i++) {
        menucommon_s *item=menu->items[i];
        if(item->type==MTYPE_PTEXT && ((menutext_s*)item)->string &&
           !Q_stricmp(((menutext_s*)item)->string,"RESUME GAME")) {
            plate[3]=.87f;
            UI_FillRect(40,72,560,388,plate);
            OVA_ConceptDecorations(menu);
            return;
        }
    }
    /* Draw before custom previews so the plate never covers their models. */
    if(!menu->fullscreen)UI_FillRect(20,60,600,364,plate);
    OVA_ConceptDecorations(menu);
}
qboolean UI_OVAMenuButton(menucommon_s *item) {
    const char *action=OVA_MenuAction(item);
    vec4_t plate={.298f,.0275f,.0824f,1};
    vec4_t text={.9f,.92f,.94f,1};
    qboolean focus;
    if(!action || item->y!=OVA_UI_ACTION_Y)return qfalse;
    focus=item->parent && Menu_ItemAtCursor(item->parent)==item;
    if(!Q_stricmp(action,"BACK") || !Q_stricmp(action,"MVP TAUNT")){plate[0]=.149f;plate[1]=.149f;plate[2]=.161f;}
    if(focus){plate[0]+=.13f;plate[1]+=.13f;plate[2]+=.13f;}
    if(item->flags&QMF_GRAYED){text[3]=.45f;plate[0]=.12f;plate[1]=.12f;plate[2]=.135f;}
    UI_OVADrawButtonPlate(item->left,item->top,item->right-item->left,item->bottom-item->top,plate);
    UI_DrawString(item->x,item->y,action,UI_CENTER|UI_SMALLFONT,text);
    return qtrue;
}
qboolean UI_OVAAdjusterHit(float x,float y) {
    return uis.cursorx>=x && uis.cursorx<x+SMALLCHAR_WIDTH &&
        uis.cursory>=y && uis.cursory<y+SMALLCHAR_HEIGHT;
}
void UI_OVADrawAdjuster(float x,float y,int direction,qboolean enabled,float *color) {
    vec4_t hover={.65f,.025f,.04f,1};
    UI_DrawString(x,y,direction>0?"+":"-",UI_SMALLFONT,
        enabled && UI_OVAAdjusterHit(x,y)?hover:color);
}
static qboolean OVA_IsOptionSlider(const menucommon_s *item) {
    return !item->ownerdraw && (item->type == MTYPE_SLIDER ||
        (item->type == MTYPE_SPINCONTROL && (item->flags & QMF_OVA_CHOICE_BAR)));
}

static int OVA_OptionButtonDirection(menucommon_s *item) {
    if (OVA_IsOptionSlider(item) ||
        (OVA_SettingsCategory(item->parent) < 0 && !OVA_UniformOption(item))) return 0;
    if (UI_OVAAdjusterHit(UI_OVAOptionArrowX(item, -1), item->y)) return -1;
    if (UI_OVAAdjusterHit(UI_OVAOptionArrowX(item, 1), item->y)) return 1;
    return 0;
}

static float OVA_SliderTrackLeft(const menucommon_s *item) {
    /* Reserve space for desktop dimensions and refresh rate, including
     * the handle margin. Hit testing shares these coordinates. */
    if (item->name && (!Q_stricmp(item->name,"Resolution:") ||
        !Q_stricmp(item->name,"Refresh rate:"))) return item->right - 222;
    return item->right - (OVA_SPLIT(item)?112:184);
}

#define OVA_SLIDER_TRACK_WIDTH (OVA_SPLIT(item)?54.0f:92.0f)

static void OVA_DrawSliderTrack(const menucommon_s *item, float fraction,
                                const char *value, float *color) {
    const float x = OVA_SliderTrackLeft(item);
    const float width = OVA_SLIDER_TRACK_WIDTH;
    const vec4_t trough = {.22f, .22f, .24f, 1};
    vec4_t fill = {.58f, .10f, .19f, 1};
    fraction = Com_Clamp(0, 1, fraction);
    if (item->flags & QMF_GRAYED) fill[3] = .45f;
    UI_FillRect(x, item->y + 5, width, 4, trough);
    UI_FillRect(x, item->y + 5, width * fraction, 4, fill);
    UI_FillRect(x + width * fraction - 2, item->y + 2, 4, 10, color);
    if(OVA_DENSE(item)) {
        float room=OVA_SPLIT(item)?50:80;
        UI_OVADrawSizedLabel(item->right-5-OVA_MIN(room,UI_OVASizedLabelWidth(value,10)),item->y+2,value,room,10,color);
    } else UI_DrawString(item->right - 10, item->y, value, UI_RIGHT | UI_SMALLFONT, color);
}

static float OVA_SliderUnits(const menuslider_s *s,float *offset,const char **suffix) {
    const char *name=s->generic.name?s->generic.name:"";
    *offset=0;
    *suffix="";
    if (s->generic.flags & QMF_OVA_PERCENT_BAR) {
        *offset=-s->minvalue;
        *suffix="%";
        return s->maxvalue>s->minvalue?100.0f/(s->maxvalue-s->minvalue):1;
    }
    if (strstr(name,"Volume") || strstr(name,"volume")) {*suffix="%";return s->maxvalue==20?5:10;}
    if (strstr(name,"(%)") || strstr(name,"Opacity") || strstr(name,"opacity") || strstr(name,"Console Height"))*suffix="%";
    if (strstr(name,"Screen Size") || strstr(name,"Screen size")) {*suffix="%";return 10;}
    if (!Q_stricmp(name,"Console Scale:"))return .125f;
    if (strstr(name,"Brightness") || strstr(name,"brightness"))return .1f;
    return 1;
}

static void OVA_MenuSliderValue(menuslider_s *s,float *color) {
    char text[32];
    const char *name=s->generic.name?s->generic.name:"";
    const char *suffix;
    float offset;
    const float unit=OVA_SliderUnits(s,&offset,&suffix);
    const float value=(s->curvalue+offset)*unit;
    const float span = s->maxvalue - s->minvalue;
    const float fraction = span > 0 ? (s->curvalue - s->minvalue) / span : 0;
    if ((s->generic.flags & QMF_OVA_FPS_BAR) && s->curvalue == OVA_FPS_SLIDER_MAX)
        Q_strncpyz(text,"Unlimited",sizeof(text));
    else if (unit==.125f) Com_sprintf(text,sizeof(text),"%.3f",value);
    else if (!(s->generic.flags & QMF_OVA_PERCENT_BAR) && (unit<1 || s->minvalue!=floor(s->minvalue)))
        Com_sprintf(text,sizeof(text),"%.2f%s",value,suffix);
    else
        Com_sprintf(text,sizeof(text),"%.0f%s",value,suffix);
    OVA_DrawSliderTrack(&s->generic,fraction,text,color);
}

float UI_OVAOptionArrowX(menucommon_s *item,int direction) {
    if(item && item->right>item->left)return item->right-(direction>0?24:9);
    return direction>0?OVA_UI_ARROW_LEFT:OVA_UI_ARROW_RIGHT;
}
void UI_OVASectionDraw(void *ptr) {
    menutext_s *item=ptr;
    vec4_t normal={.094f,.094f,.106f,1},active={.298f,.0275f,.0824f,1},hover={.54f,.094f,.192f,1};
    vec4_t secondary={.71f,.71f,.74f,1},marker={.65f,.025f,.14f,1};
    qboolean selected=(item->generic.flags&QMF_HIGHLIGHT)!=0;
    qboolean focus=Menu_ItemAtCursor(item->generic.parent)==item;
    UI_FillRect(item->generic.left,item->generic.top,item->generic.right-item->generic.left,
        item->generic.bottom-item->generic.top,selected?active:focus?hover:normal);
    if(selected)UI_FillRect(item->generic.left,item->generic.bottom-1,item->generic.right-item->generic.left,1,marker);
    UI_DrawString(item->generic.x,item->generic.y,item->string,UI_CENTER|UI_SMALLFONT,
        item->generic.flags&QMF_GRAYED?text_color_disabled:selected || focus?color_white:secondary);
}
void UI_OVAInitSectionTab(menutext_s *item,int index,int count,const char *label,void (*callback)(void*,int),int id) {
    int width=(OVA_UI_RIGHT-OVA_UI_LEFT-(count-1)*6)/count;
    memset(item,0,sizeof(*item));
    item->generic.type=MTYPE_PTEXT;item->generic.flags=QMF_NODEFAULTINIT|QMF_PULSEIFFOCUS;
    item->generic.id=id;item->generic.callback=callback;item->generic.ownerdraw=UI_OVASectionDraw;
    item->generic.left=OVA_UI_LEFT+index*(width+6);item->generic.right=item->generic.left+width;
    item->generic.top=130;item->generic.bottom=154;item->generic.y=134;
    item->generic.x=(item->generic.left+item->generic.right)/2;
    item->string=(char*)label;item->style=UI_CENTER|UI_SMALLFONT;item->color=color_white;
}

void UI_OVADrawSettingHelp(const menucommon_s *item,const char *description,const char *cvar,const char *range) {
    vec4_t muted={.76f,.76f,.80f,1.0f};
    char metadata[96],autoRange[32],line[192];
    const int width=OVA_UI_RIGHT-OVA_UI_CONTENT_LEFT;
    if(!item || !description || item->flags&QMF_HIDDEN)return;
    if(!range && item->type==MTYPE_SLIDER) {
        const menuslider_s *slider=(const menuslider_s *)item;
        Com_sprintf(autoRange,sizeof(autoRange),"%g to %g",slider->minvalue,slider->maxvalue);
        range=autoRange;
    } else if(!range && item->type==MTYPE_RADIOBUTTON) {
        range="0 or 1";
    } else if(!range && item->type==MTYPE_SPINCONTROL) {
        const menulist_s *option=(const menulist_s *)item;
        Com_sprintf(autoRange,sizeof(autoRange),"0 to %d",option->numitems>0?option->numitems-1:0);
        range=autoRange;
    }
    /* Keep the help band separate from the scroll viewport and footer buttons. */
    if(!cvar) Q_strncpyz(line,description,sizeof(line));
    else {
        if(range)Com_sprintf(metadata,sizeof(metadata),"(%s, %s)",cvar,range);
        else Com_sprintf(metadata,sizeof(metadata),"(%s)",cvar);
        Com_sprintf(line,sizeof(line),"%s %s",description,metadata);
    }
    if(Q_PrintStrlen(line)*5<=width)UI_DrawSmallText(OVA_UI_CONTENT_LEFT,399,line,muted);
    else UI_OVADrawSizedLabel(OVA_UI_CONTENT_LEFT,399,line,width,10,muted);
}

void UI_OVAMenuSettingHelp(menuframework_s *menu,const ovaSettingHelp_t *items,int count) {
    const menucommon_s *item=Menu_ItemAtCursor(menu);
    int i;
    if(!item)return;
    for(i=0;i<count;i++)if(item->id==items[i].id) {
        UI_OVADrawSettingHelp(item,items[i].description,items[i].cvar,items[i].range);
        return;
    }
}

void UI_OVASetAccept(menucommon_s *item,qboolean pending) {
    item->flags&=~(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED);
    if(!pending)item->flags|=QMF_INACTIVE|QMF_GRAYED;
}
static int OVA_VisibleRowIndex(menucommon_s *item) {
    menuframework_s *menu=item?item->parent:NULL;int i,index=0;
    if(!menu)return 0;
    if(UI_OVAScrollIsRow(item))return item->scrollIndex;
    for(i=0;i<menu->nitems;i++) {
        menucommon_s *row=menu->items[i];
        if(row==item)return index;
        if(!(row->flags&QMF_HIDDEN) && row->y>=160 && row->y<400 &&
           (row->type==MTYPE_SPINCONTROL || row->type==MTYPE_SLIDER || row->type==MTYPE_RADIOBUTTON || row->type==MTYPE_FIELD || row->type==MTYPE_ACTION))index++;
    }
    return 0;
}
void UI_OVADrawRowPlate(menucommon_s *item) {
    vec4_t fill={.078f,.078f,.086f,1},alternate={.098f,.098f,.11f,1},focus={.16f,.075f,.10f,1};
    qboolean selected=item->parent && Menu_ItemAtCursor(item->parent)==item;
    UI_FillRect(item->left,item->top,item->right-item->left,item->bottom-item->top,
        selected?focus:(OVA_VisibleRowIndex(item)&1)?alternate:fill);
}

#include "ova_beta090_concept_menu.inc"

/* Keep the live connection/snapshots while drawing the ordinary submenu skin.
 * Draw row plates after the background, without changing fullscreen/pause. */
void UI_OVAInGameMenuBackground(menuframework_s *menu) {
    UI_OVAConceptBackground(qfalse);
    OVA_ConceptDecorations(menu);
}
