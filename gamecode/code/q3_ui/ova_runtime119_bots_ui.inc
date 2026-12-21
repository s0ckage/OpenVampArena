/* One-page bounded selectors share the same canonical bot list as gamecode. */
#include "ui_local.h"
#include "ova_beta092_bot_admin.h"
qboolean UI_OVABotsAllowed(void) {
    return trap_Cvar_VariableValue("sv_running") && trap_Cvar_VariableValue("bot_enable");
}
qboolean UI_OVASafeBotName(const char *name) {
    int i;
    if(!name || !name[0] || strlen(name)>31)return qfalse;
    for(i=0;name[i];i++)if(!((name[i]>='a' && name[i]<='z') ||
       (name[i]>='A' && name[i]<='Z') || (name[i]>='0' && name[i]<='9') ||
       name[i]=='_' || name[i]=='-' || name[i]=='.'))return qfalse;
    return qtrue;
}
void UI_OVABotCommand(const char *command) {
    if (UI_OVABotsAllowed()) {
        trap_Cmd_ExecuteText(EXEC_APPEND, command);
    }
}
/* Leave twelve units between columns, including focus/pulse padding. Copy
 * labels: caller buffers and long fallback names must not spill into a neighbour. */
void UI_OVAFitLabel(char *out,int capacity,const char *name,float width) {
    int length;
    if(capacity<4)return;
    Q_strncpyz(out,name?name:"",capacity);
    length=strlen(out);
    if((!name || strlen(name)<capacity) && UI_ProportionalStringWidth(out)*UI_ProportionalSizeScale(UI_SMALLFONT)<=width)return;
    if(length>capacity-4)length=capacity-4;
    do {
        out[length]='.';out[length+1]='.';out[length+2]='.';out[length+3]=0;
        if(UI_ProportionalStringWidth(out)*UI_ProportionalSizeScale(UI_SMALLFONT)<=width)return;
    } while(length-- > 0);
    out[0]=0;
}
/* Existing bot/character callers supply at most31 name bytes. One full-width
 * column keeps even the widest original-font names intact at4:3; bounded pages
 * replace the old four narrow columns and their destructive ellipsis. */
#define OVA_PICK_ROWS 10
static struct {
    menuframework_s menu;
    menutext_s title,items[26],back,previous,next;
    char labels[26][64];
    int count,page,grid;
    void (*chosen)(int);
} ovaPicker;
/* Same selector/callback and original atlas; characters fit on one page.
 * Bot names retain the existing full-width pages for arbitrary server names. */
static void OVA_PickerGridDraw(void *ptr) {
    menutext_s *item=ptr;menucommon_s *g=&item->generic;
    vec4_t normal={.078f,.078f,.086f,1},focus={.298f,.0275f,.0824f,1};
    float width=g->right-g->left-16;
    UI_FillRect(g->left,g->top,g->right-g->left,g->bottom-g->top,
        Menu_ItemAtCursor(g->parent)==item?focus:normal);
    UI_OVADrawSizedLabel(g->left+8,g->top+6,item->string,width,13,color_white);
}
static void OVA_PickerPage(int page) {
    int i,pages=(ovaPicker.count+OVA_PICK_ROWS-1)/OVA_PICK_ROWS;
    if(pages<1 || ovaPicker.grid)pages=1;
    if(page<0)page=0;if(page>=pages)page=pages-1;
    ovaPicker.page=page;
    for(i=0;i<ovaPicker.count;i++) {
        menucommon_s *item=&ovaPicker.items[i].generic;
        if(ovaPicker.grid || i/OVA_PICK_ROWS==page)item->flags&=~(QMF_HIDDEN|QMF_INACTIVE);
        else item->flags|=QMF_HIDDEN|QMF_INACTIVE;
    }
    ovaPicker.previous.generic.flags&=~(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED);
    ovaPicker.next.generic.flags&=~(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED);
    if(pages==1) {
        ovaPicker.previous.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
        ovaPicker.next.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    } else {
        if(page==0)ovaPicker.previous.generic.flags|=QMF_GRAYED;
        if(page==pages-1)ovaPicker.next.generic.flags|=QMF_GRAYED;
    }
    UI_OVAMenuLayout(&ovaPicker.menu);
    Menu_SetCursor(&ovaPicker.menu,ovaPicker.count?page*OVA_PICK_ROWS+1:ovaPicker.back.generic.menuPosition);
}
static void OVA_PickerPageEvent(void *ptr,int event) {
    menucommon_s *item=ptr;
    if(event!=QM_ACTIVATED || (item->flags&(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED)))return;
    OVA_PickerPage(ovaPicker.page+(item==&ovaPicker.previous.generic?-1:1));
}
static sfxHandle_t OVA_PickerKey(int key) {
    if(ovaPicker.grid) {
        menucommon_s *item=Menu_ItemAtCursor(&ovaPicker.menu);
        int id=item?item->id:-1,target=id,rows=9;
        if(id>=0 && id<ovaPicker.count) {
            if(key==K_LEFTARROW)target=id-rows;
            else if(key==K_RIGHTARROW)target=id+rows;
            else if(key==K_UPARROW)target=id-1;
            else if(key==K_DOWNARROW)target=id+1;
            else if(key==K_HOME || key==K_PGUP)target=0;
            else if(key==K_END || key==K_PGDN)target=ovaPicker.count-1;
            else return Menu_DefaultKey(&ovaPicker.menu,key);
            if(target>=0 && target<ovaPicker.count)Menu_SetCursor(&ovaPicker.menu,ovaPicker.items[target].generic.menuPosition);
            return menu_null_sound;
        }
        return Menu_DefaultKey(&ovaPicker.menu,key);
    }
    if(key==K_LEFTARROW || key==K_RIGHTARROW || key==K_PGUP || key==K_PGDN) {
        OVA_PickerPage(ovaPicker.page+(key==K_LEFTARROW || key==K_PGUP?-1:1));
        return menu_null_sound;
    }
    return Menu_DefaultKey(&ovaPicker.menu,key);
}
static void OVA_PickerDraw(void) {
    int pages=(ovaPicker.count+OVA_PICK_ROWS-1)/OVA_PICK_ROWS;
    Menu_Draw(&ovaPicker.menu);
    if(!ovaPicker.count)UI_DrawString(320,210,"NO CHOICES AVAILABLE",UI_CENTER|UI_SMALLFONT,color_white);
    if(!ovaPicker.grid && pages>1)UI_DrawString(320,OVA_UI_ACTION_Y,va("%i / %i",ovaPicker.page+1,pages),UI_CENTER|UI_SMALLFONT,color_white);
}
static void OVA_Pick(void *ptr,int event) {
    menucommon_s *item=ptr;
    int id=item->id;
    void (*chosen)(int);
    if(event!=QM_ACTIVATED || (item->flags&(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED)))return;
    if(id!=99 && (id<0 || id>=ovaPicker.count))return;
    chosen=ovaPicker.chosen;
    UI_PopMenu();if(id!=99 && chosen)chosen(id);
}
void UI_OVAListPicker(const char *title,const char **names,int count,void (*chosen)(int)) {
    int i;
    menutext_s *arrow;
    memset(&ovaPicker,0,sizeof(ovaPicker));
    if(count<0)count=0;if(count>26)count=26;
    ovaPicker.count=count;ovaPicker.chosen=chosen;
    ovaPicker.grid=title && !Q_stricmp(title,"SELECT CHARACTER");
    ovaPicker.menu.fullscreen=qtrue;ovaPicker.menu.wrapAround=qtrue;
    ovaPicker.menu.key=OVA_PickerKey;ovaPicker.menu.draw=OVA_PickerDraw;
    ovaPicker.title.generic.type=MTYPE_BTEXT;ovaPicker.title.generic.x=320;ovaPicker.title.generic.y=24;
    ovaPicker.title.string=(char *)title;ovaPicker.title.style=UI_CENTER;ovaPicker.title.color=color_white;
    Menu_AddItem(&ovaPicker.menu,&ovaPicker.title);
    for(i=0;i<count;i++) {
        menutext_s *item=&ovaPicker.items[i];
        item->generic.type=MTYPE_PTEXT;item->generic.x=OVA_UI_LEFT+8;item->generic.y=106+(i%OVA_PICK_ROWS)*28;
        item->generic.id=i;item->generic.callback=OVA_Pick;
        item->generic.flags=QMF_PULSEIFFOCUS|QMF_LEFT_JUSTIFY;
        Q_strncpyz(ovaPicker.labels[i],names[i]?names[i]:"",sizeof(ovaPicker.labels[i]));
        item->string=ovaPicker.labels[i];item->style=UI_LEFT|UI_SMALLFONT;item->color=color_white;
        if(ovaPicker.grid) {
            int width=(OVA_UI_RIGHT-OVA_UI_LEFT-24)/3;
            item->generic.flags|=QMF_NODEFAULTINIT;
            item->generic.ownerdraw=OVA_PickerGridDraw;
            item->generic.x=OVA_UI_LEFT+(i/9)*(width+12);
            item->generic.y=118+(i%9)*30;
            item->generic.left=item->generic.x;item->generic.right=item->generic.x+width;
            item->generic.top=item->generic.y;item->generic.bottom=item->generic.y+26;
        }
        Menu_AddItem(&ovaPicker.menu,item);
    }
    ovaPicker.back.generic.type=MTYPE_PTEXT;ovaPicker.back.generic.x=320;ovaPicker.back.generic.y=432;
    ovaPicker.back.generic.id=99;ovaPicker.back.generic.callback=OVA_Pick;
    ovaPicker.back.string="BACK";ovaPicker.back.style=UI_CENTER|UI_SMALLFONT;ovaPicker.back.color=color_white;
    Menu_AddItem(&ovaPicker.menu,&ovaPicker.back);
    for(i=0;i<2;i++) {
        arrow=i?&ovaPicker.next:&ovaPicker.previous;
        arrow->generic.type=MTYPE_PTEXT;arrow->generic.x=320+(i?72:-72);arrow->generic.y=430;
        arrow->generic.id=100+i;arrow->generic.callback=OVA_PickerPageEvent;
        arrow->generic.flags=QMF_PULSEIFFOCUS|QMF_CENTER_JUSTIFY;
        arrow->string=i?">":"<";arrow->style=UI_CENTER|UI_SMALLFONT;arrow->color=color_white;
        Menu_AddItem(&ovaPicker.menu,arrow);
    }
    OVA_PickerPage(0);UI_PushMenu(&ovaPicker.menu);
}
static char ovaBotNames[26][32];
static const char *ovaBotLabels[27];
void UI_OVABotPicker(void (*chosen)(int)) {
    int i,count;
    count=UI_GetNumBots(); if(count>26)count=26;
    memset(ovaBotLabels,0,sizeof(ovaBotLabels));
    for(i=0;i<count;i++) { Q_strncpyz(ovaBotNames[i],Info_ValueForKey(UI_GetBotInfoByNumber(i),"name"),32); ovaBotLabels[i]=ovaBotNames[i]; }
    UI_OVAListPicker("SELECT BOT",ovaBotLabels,count,chosen);
}
static struct {menuframework_s menu; menutext_s title,choose,add,back; menulist_s skill,team; char name[32],label[64];qboolean requested;} ovaAdd;
static const char *skills[]={"1 - Easy","2","3 - Normal","4","5 - Hard",NULL};
static const char *teams[]={"RED","BLUE","AUTO",NULL};
static void OVA_BotChosen(int index) {
    Q_strncpyz(ovaAdd.name,Info_ValueForKey(UI_GetBotInfoByNumber(index),"name"),32);
    Com_sprintf(ovaAdd.label,sizeof(ovaAdd.label),"BOT: %s",ovaAdd.name);
    /* The label changes after selection: update its real mouse hit bounds. */
    ovaAdd.choose.generic.left=320-UI_OVATextWidth(ovaAdd.label,UI_SMALLFONT)/2-8;
    ovaAdd.choose.generic.right=640-ovaAdd.choose.generic.left;
}
static void OVA_AddBotEvent(void *ptr,int event) {
    int id;
    if(event!=QM_ACTIVATED)return;
    id=((menucommon_s*)ptr)->id;
    if(id==0) UI_OVABotPicker(OVA_BotChosen);
    else if(id==1 && UI_OVABotsAllowed() && UI_OVASafeBotName(ovaAdd.name) &&
            ovaAdd.skill.curvalue>=0 && ovaAdd.skill.curvalue<5 && ovaAdd.team.curvalue>=0 && ovaAdd.team.curvalue<3) {
        UI_OVABotCommand(va("addbot %s %i %s 0\n",ovaAdd.name,ovaAdd.skill.curvalue+1,ovaAdd.team.curvalue==2?"auto":ovaAdd.team.curvalue==1?"blue":"red"));
        ovaAdd.requested=qtrue;
        /* Keep selection and focus for another request; server confirms admission. */
    } else if(id==2) UI_PopMenu();
}
static void OVA_DrawAddBots(void) {
    const char *message;
    ovaAdd.add.generic.flags&=~QMF_GRAYED;
    if(!UI_OVABotsAllowed() || !UI_OVASafeBotName(ovaAdd.name))ovaAdd.add.generic.flags|=QMF_GRAYED;
    UI_OVAInGameMenuBackground(&ovaAdd.menu);Menu_Draw(&ovaAdd.menu);
    if(!trap_Cvar_VariableValue("sv_running"))message="ONLY THE LOCAL HOST CAN ADD BOTS";
    else if(trap_Cvar_VariableValue("sv_running") && !trap_Cvar_VariableValue("bot_enable"))message="BOTS DISABLED: ENABLE BOTS WHEN STARTING THE SERVER";
    else if(!UI_GetNumBots())message="BOT DATA NOT AVAILABLE";
    else if(!UI_OVASafeBotName(ovaAdd.name))message="INVALID BOT IDENTIFIER";
    else if(ovaAdd.requested)message="REQUEST SENT - SERVER RESULT IN CONSOLE";
    else message="SERVER RULES APPLY; ACTIVE-ROUND ADMISSION MAY WAIT";
    UI_OVADrawSizedLabel(69,376,message,502,13,color_white);
}
void UI_AddBots_Cache(void) {}
void UI_AddBotsMenu(void) {
    menutext_s *item;
    int i;

    memset(&ovaAdd,0,sizeof(ovaAdd)); ovaAdd.menu.draw=OVA_DrawAddBots; ovaAdd.menu.fullscreen=qfalse; ovaAdd.menu.wrapAround=qtrue;
    ovaAdd.title.generic.type=MTYPE_BTEXT; ovaAdd.title.generic.x=320; ovaAdd.title.generic.y=24;
    ovaAdd.title.string="ADD BOT"; ovaAdd.title.style=UI_CENTER; ovaAdd.title.color=color_white;
    Menu_AddItem(&ovaAdd.menu,&ovaAdd.title);
    if(UI_GetNumBots())OVA_BotChosen(0);
    for(i=0;i<3;i++) {
        item=i==0?&ovaAdd.choose:i==1?&ovaAdd.add:&ovaAdd.back;
        item->generic.type=MTYPE_PTEXT; item->generic.x=320; item->generic.y=i==0?140:430;
        item->generic.id=i; item->generic.callback=OVA_AddBotEvent; item->generic.flags=QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS;
        item->string=i==0?ovaAdd.label:i==1?"ADD BOT":"BACK"; item->style=UI_CENTER|UI_SMALLFONT; item->color=color_white;
        if(i==1 && (!UI_GetNumBots() || !UI_OVABotsAllowed()))item->generic.flags|=QMF_GRAYED;
        Menu_AddItem(&ovaAdd.menu,item);
    }
    ovaAdd.skill.generic.type=MTYPE_SPINCONTROL; ovaAdd.skill.generic.name="Skill"; ovaAdd.skill.generic.x=290; ovaAdd.skill.generic.y=194;
    ovaAdd.skill.generic.flags=QMF_OVA_CHOICE_BAR;
    ovaAdd.skill.itemnames=skills; ovaAdd.skill.curvalue=2; Menu_AddItem(&ovaAdd.menu,&ovaAdd.skill);
    ovaAdd.team.generic.type=MTYPE_SPINCONTROL; ovaAdd.team.generic.name="Team"; ovaAdd.team.generic.x=290; ovaAdd.team.generic.y=224;
    ovaAdd.team.itemnames=teams; ovaAdd.team.curvalue=2; Menu_AddItem(&ovaAdd.menu,&ovaAdd.team);
    /* Apply the existing full-page geometry once, then keep snapshots live.
     * The visual background is drawn explicitly; no fullscreen frame elapses. */
    ovaAdd.menu.fullscreen=qtrue;UI_PushMenu(&ovaAdd.menu);ovaAdd.menu.fullscreen=qfalse;
}
