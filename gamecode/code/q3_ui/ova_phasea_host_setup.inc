/* Phase A host setup: existing widgets, values and start callbacks.
 * No CVAR writes, menu pop/push, map start, font/asset replacement or new mode.
 * Sixteen existing-type slots; eight rows per named team page. */
#include "ova_phasea_ui_text_cells.h"
#define OVA_HOST_ROWS 8
static struct {
    menutext_s tabs[2],pages[2];
    int ready,category,page;
} ovaHost;

static void OVA_HostBounds(menucommon_s *item,int x,int y,int width,int height) {
    item->x=x;item->y=y;item->left=x;item->right=x+width;
    item->top=y;item->bottom=y+height;
}
static void OVA_HostHide(menucommon_s *item,qboolean hide) {
    if(hide)item->flags|=QMF_HIDDEN|QMF_INACTIVE;
    else item->flags&=~(QMF_HIDDEN|QMF_INACTIVE);
}
static void OVA_HostText(int x,int y,const char *text,float width,vec4_t ink) {
    UI_OVADrawSizedLabel(x,y,text,width,11,ink);
}
static void OVA_HostButtonDraw(void *ptr) {
    menutext_s *text=ptr;menucommon_s *item=&text->generic;
    vec4_t plate={.095f,.095f,.105f,1},ink={.75f,.75f,.77f,1};
    qboolean selected=item->id<1002?item->id-1000==ovaHost.category:item->id-1002==ovaHost.page;
    if(selected){plate[0]=.298f;plate[1]=.0275f;plate[2]=.0824f;ink[0]=ink[1]=ink[2]=1;}
    if(Menu_ItemAtCursor(item->parent)==item){plate[0]+=.07f;plate[1]+=.07f;plate[2]+=.07f;}
    if(item->flags&QMF_GRAYED)ink[3]=.4f;
    UI_FillRect(item->left,item->top,item->right-item->left,item->bottom-item->top,plate);
    UI_OVADisplayString((item->left+item->right)*.5f,item->top+5,text->string,ink,12,item->right-item->left-12,1);
}
static void OVA_HostEvent(void *ptr,int event) {
    menucommon_s *item=ptr;
    if(event!=QM_ACTIVATED)return;
    if(item->id==1000 || item->id==1001)ovaHost.category=item->id-1000;
    else if(item->id==1002)ovaHost.page=0;
    else if(item->id==1003)ovaHost.page=1;
    ServerOptions_SetPlayerItems();
}
static void OVA_HostCellDraw(void *ptr) {
    menucommon_s *item=ptr;const char *value;vec4_t ink={.9f,.9f,.9f,1};
    if(item==&s_serveroptions.player0.generic)value=s_serveroptions.player0.string;
    else{menulist_s *list=ptr;value=list->itemnames[list->curvalue];}
    if(value && !Q_stricmp(value,"red")){ink[0]=.85f;ink[1]=.45f;ink[2]=.5f;}
    if(value && !Q_stricmp(value,"blue")){ink[0]=.45f;ink[1]=.7f;ink[2]=.9f;}
    if(item->flags&QMF_GRAYED)ink[3]=.4f;
    if(Menu_ItemAtCursor(item->parent)==item){vec4_t plate={.23f,.045f,.075f,.9f};UI_FillRect(item->left,item->top,item->right-item->left,item->bottom-item->top,plate);}
    OVA_HostText(item->left+3,item->top+5,value,item->right-item->left-6,ink);
}
/* Cache each existing host-slot caption on value/width changes only. Bot
 * resource keys in the backing start-command buffers remain byte-identical. */
static void OVA_HostNameDraw(void *ptr) {
    static struct {char raw[OVA_NAME_PLAIN_CAPACITY],lines[4][OVA_NAME_PLAIN_CAPACITY];float width,aspect;int count;} captions[PLAYER_SLOTS];
    menutext_s *item=ptr;int slot=item-s_serveroptions.playerName,row,n,used;
    const char *p;char plain[OVA_NAME_PLAIN_CAPACITY],candidate[OVA_NAME_PLAIN_CAPACITY];
    float width=item->generic.right-item->generic.left-6,aspect=uis.xscale?uis.yscale/uis.xscale:1;vec4_t ink={.95f,.95f,.95f,1};
    if(!item->string || slot<0 || slot>=PLAYER_SLOTS)return;
    if(Menu_ItemAtCursor(item->generic.parent)==item){vec4_t plate={.23f,.045f,.075f,.9f};UI_FillRect(item->generic.left,item->generic.top,item->generic.right-item->generic.left,item->generic.bottom-item->generic.top,plate);}
    if(!captions[slot].count || captions[slot].width!=width || captions[slot].aspect!=aspect || strcmp(captions[slot].raw,item->string)){
        Q_strncpyz(captions[slot].raw,item->string,sizeof(captions[slot].raw));captions[slot].width=width;captions[slot].aspect=aspect;
        OVA_TextPlain(plain,sizeof(plain),item->string);p=plain;row=0;used=0;captions[slot].lines[0][0]=0;
        while(*p && row<4){
            n=OVA_TextSpan(p);Q_strncpyz(candidate,captions[slot].lines[row],sizeof(candidate));
            memcpy(candidate+used,p,n);candidate[used+n]=0;
            if(used && UI_OVASizedLabelWidth(candidate,11)>width){
                if(++row==4)break;used=0;captions[slot].lines[row][0]=0;continue;
            }
            memcpy(captions[slot].lines[row]+used,p,n);used+=n;captions[slot].lines[row][used]=0;p+=n;
        }
        captions[slot].count=row<4?row+1:4;
    }
    for(row=0;row<captions[slot].count;row++)OVA_HostText(item->generic.left+3,item->generic.top+row*12,captions[slot].lines[row],width,ink);
}
static void OVA_HostRuleDraw(void *ptr) {
    menucommon_s *item=ptr;const char *label=item->name,*value=NULL;
    vec4_t ink={.94f,.94f,.94f,1},plate={.07f,.07f,.078f,1};
    if(Menu_ItemAtCursor(item->parent)==item){plate[0]=.18f;plate[1]=.055f;plate[2]=.08f;}
    UI_FillRect(53,item->top,534,item->bottom-item->top,plate);
    if(label)UI_DrawString(61,item->y,label,UI_SMALLFONT,ink);
    if(item->type==MTYPE_FIELD){item->name=NULL;MenuField_Draw(ptr);item->name=label;return;}
    if(item->type==MTYPE_SPINCONTROL){menulist_s *list=ptr;value=list->itemnames[list->curvalue];}
    else if(item->type==MTYPE_RADIOBUTTON)value=((menuradiobutton_s*)ptr)->curvalue?"ON":"OFF";
    if(value)UI_OVADisplayString(348,item->top+8,value,ink,12,227,0);
}
static qboolean OVA_HostRuleItem(menucommon_s *item) {
    return item==&s_serveroptions.botSkill.generic || item==&s_serveroptions.fraglimit.generic ||
        item==&s_serveroptions.flaglimit.generic || item==&s_serveroptions.timelimit.generic ||
        item==&s_serveroptions.friendlyfire.generic || item==&s_serveroptions.lan.generic ||
        item==&s_serveroptions.hostname.generic || item==&s_serveroptions.lmsMode.generic ||
        item==&s_serveroptions.oneway.generic;
}
static void OVA_HostApply(void) {
    int n,y,row=0;qboolean visible;
    if(!ovaHost.ready)return;
    for(n=0;n<PLAYER_SLOTS;n++){
        y=168+(n%OVA_HOST_ROWS)*28;visible=!ovaHost.category && n/OVA_HOST_ROWS==ovaHost.page;
        OVA_HostBounds(&s_serveroptions.playerType[n].generic,327,y+2,56,24);
        OVA_HostHide(&s_serveroptions.playerType[n].generic,!visible);
        s_serveroptions.playerType[n].generic.ownerdraw=OVA_HostCellDraw;
        OVA_HostBounds(&s_serveroptions.playerName[n].generic,57,y,260,27);
        s_serveroptions.playerName[n].generic.ownerdraw=OVA_HostNameDraw;
        if(!visible)s_serveroptions.playerName[n].generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
        if(n==0)s_serveroptions.playerName[n].generic.flags|=QMF_INACTIVE;
        OVA_HostBounds(&s_serveroptions.playerTeam[n].generic,389,y+2,58,24);
        s_serveroptions.playerTeam[n].generic.ownerdraw=OVA_HostCellDraw;
        if(!visible)s_serveroptions.playerTeam[n].generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
        if(n==0)OVA_HostHide(&s_serveroptions.playerTeam[n].generic,!visible);
    }
    OVA_HostBounds(&s_serveroptions.player0.generic,327,170,56,24);
    OVA_HostHide(&s_serveroptions.player0.generic,ovaHost.category || ovaHost.page);s_serveroptions.player0.generic.flags|=QMF_INACTIVE;s_serveroptions.player0.generic.ownerdraw=OVA_HostCellDraw;
    s_serveroptions.mappic.generic.x=463;s_serveroptions.mappic.generic.y=139;s_serveroptions.mappic.width=124;s_serveroptions.mappic.height=93;
    OVA_HostHide(&s_serveroptions.mappic.generic,ovaHost.category);s_serveroptions.mappic.generic.flags|=QMF_INACTIVE;
    s_serveroptions.picframe.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    for(n=0;n<s_serveroptions.menu.nitems;n++){
        menucommon_s *item=s_serveroptions.menu.items[n];if(!OVA_HostRuleItem(item))continue;
        OVA_HostHide(item,!ovaHost.category);item->ownerdraw=OVA_HostRuleDraw;
        item->y=180+row*38;item->x=340;
        item->left=53;item->right=587;item->top=item->y-8;item->bottom=item->top+34;row++;
    }
    for(n=0;n<2;n++){OVA_HostHide(&ovaHost.pages[n].generic,ovaHost.category);ovaHost.pages[n].generic.flags&=~QMF_GRAYED;}
    /* Both team tabs remain actionable; selection uses the shared accent. */

}
static void OVA_HostDraw(void) {
    int n,start=ovaHost.page*OVA_HOST_ROWS;vec4_t plate={.065f,.065f,.073f,1},heading={.14f,.14f,.15f,1};char value[96];
    if(!ovaHost.category){
        UI_FillRect(53,139,394,23,heading);OVA_HostText(60,144,"PLAYER",257,colorWhite);OVA_HostText(330,144,"TYPE",52,colorWhite);OVA_HostText(392,144,"TEAM",52,colorWhite);
        for(n=0;n<OVA_HOST_ROWS && start+n<PLAYER_SLOTS;n++){
            int slot=start+n,y=168+n*28;UI_FillRect(53,y,394,27,plate);
            if(slot && s_serveroptions.playerType[slot].curvalue!=1)OVA_HostText(60,y+9,s_serveroptions.playerType[slot].curvalue==2?"Closed":"Open",256,colorWhite);
        }
        /* Named team navigation replaces the ambiguous numeric page count. */
        Com_sprintf(value,sizeof(value),"Round limit: %s",s_serveroptions.flaglimit.field.buffer);OVA_HostText(463,278,value,124,colorWhite);
        Com_sprintf(value,sizeof(value),"Match min: %s",s_serveroptions.timelimit.field.buffer);OVA_HostText(463,300,value,124,colorWhite);
        Com_sprintf(value,sizeof(value),"Bot skill: %s",s_serveroptions.botSkill.itemnames[s_serveroptions.botSkill.curvalue]);OVA_HostText(463,322,value,124,colorWhite);
    }else{
        char profile[32];trap_Cvar_VariableStringBuffer("ui_ovaHostProfile",profile,sizeof(profile));
        UI_FillRect(53,132,534,28,plate);OVA_HostText(61,140,"MODE",120,colorWhite);
        UI_OVADisplayString(575,140,!Q_stricmp(profile,"QL_VANILLA")?"CLASSIC ELIMINATION":"VAMP ELIMINATION",colorWhite,12,350,2);
    }
    Menu_Draw(&s_serveroptions.menu);
}
static void OVA_HostBuild(void) {
    int n;memset(&ovaHost,0,sizeof(ovaHost));
    for(n=0;n<4;n++){
        menutext_s *text=n<2?&ovaHost.tabs[n]:&ovaHost.pages[n-2];
        text->generic.type=MTYPE_PTEXT;text->generic.id=1000+n;text->generic.flags=QMF_SMALLFONT;
        text->generic.callback=OVA_HostEvent;text->generic.ownerdraw=OVA_HostButtonDraw;text->color=color_white;text->style=UI_SMALLFONT;
        text->string=n==0?"ROSTER":n==1?"RULES":n==2?"BLUE TEAM":"RED TEAM";
        Menu_AddItem(&s_serveroptions.menu,text);
        if(n<2)OVA_HostBounds(&text->generic,n?322:53,96,265,25);
        else OVA_HostBounds(&text->generic,n==2?53:253,398,194,23);
    }
    s_serveroptions.menu.draw=OVA_HostDraw;s_serveroptions.hostname.field.widthInChars=26;
    ovaHost.ready=1;ServerOptions_SetPlayerItems();
}
