/* OpenVampArena, GPL-2.0-or-later. Extend the preferred selector in place.
 * Three independent body colors are inline beside each persistent preview.
 * Empty body values inherit the existing base color; no model reload on tint. */
static const char *ovaBodyCvars[3][3]={
    {"cg_playerHeadColor","cg_playerTorsoColor","cg_playerLegsColor"},
    {"cg_teamHeadColor","cg_teamUpperColor","cg_teamLowerColor"},
    {"cg_enemyHeadColor","cg_enemyUpperColor","cg_enemyLowerColor"}
};
static const char *ovaBodyAliasIds[8]={"0","10","3","5","4","6","12","7"};

static int OVA_BodyIndex(int group,int part) {
    char value[64];int i,index;
    trap_Cvar_VariableStringBuffer(ovaBodyCvars[group][part],value,sizeof(value));
    if(!value[0])return -1;
    if(group)for(i=0;i<8;i++)if(!strcmp(value,ovaBodyAliasIds[i]))return i;
    index=OVA_PaletteIndex(value,qfalse);
    return index;
}
static void OVA_BodyPreviewColors(int group,playerInfo_t *preview) {
    static const char *baseCvars[]={"color2","cg_teamColor","cg_enemyColor"};
    int part,index,channel;vec3_t rgb;char token[64];
    for(part=0;part<3;part++) {
        trap_Cvar_VariableStringBuffer(ovaBodyCvars[group][part],token,sizeof(token));
        if(!OVA_ColorFromToken(token,group?qfalse:qtrue,rgb)) {
            index=OVA_BodyIndex(group,part);
            if(index>=0)OVA_PaletteRGB(index,rgb);
            else {
                trap_Cvar_VariableStringBuffer(baseCvars[group],token,sizeof(token));
                if(!OVA_ColorFromToken(token,group?qfalse:qtrue,rgb))OVA_PaletteRGB(ovaPlayers.choice[group*2+1].curvalue,rgb);
            }
        }
        for(channel=0;channel<3;channel++)preview->ovaPreviewPartRGBA[part][channel]=(byte)(255*rgb[channel]);
        preview->ovaPreviewPartRGBA[part][3]=255;
    }
}
static void OVA_PlayerChoiceDraw(void *ptr);
static void OVA_PlayerChoiceBounds(menulist_s *choice);
#define OVA_BODY_COLOR_LABEL(label,name,effect,legacy,h,s) label,
static const char *ovaBodyOptions[]={"Base color",OVA_PALETTE_ROWS(OVA_BODY_COLOR_LABEL) NULL};
#undef OVA_BODY_COLOR_LABEL
static void OVA_RefreshBodyChoices(void) {
    int group,part;
    for(group=0;group<3;group++)for(part=0;part<3;part++)
        ovaPlayers.body[group*3+part].curvalue=OVA_BodyIndex(group,part)+1;
}
static void OVA_BodyEvent(void *ptr,int event) {
    menucommon_s *item=ptr;int index,group,part,value;
    if(event!=QM_ACTIVATED)return;
    index=item->id-100;if(index<0 || index>=9)return;
    group=index/3;part=index%3;value=ovaPlayers.body[index].curvalue-1;
    trap_Cvar_Set(ovaBodyCvars[group][part],value<0?"":
        (group && value<8)?ovaBodyAliasIds[value]:ovaColorValues[value]);
    if(!group)UI_OVAPublishOwnAppearance();
}
static void OVA_AddBodyControls(void) {
    static const char *labels[]={"Head:","Torso:","Legs:"};
    int group,part;
    for(group=0;group<3;group++)for(part=0;part<3;part++) {
        menulist_s *choice=&ovaPlayers.body[group*3+part];
        trap_Cvar_Register(NULL,ovaBodyCvars[group][part],"",CVAR_ARCHIVE);
        choice->generic.type=MTYPE_SPINCONTROL;choice->generic.id=100+group*3+part;
        choice->generic.name=labels[part];choice->generic.x=OVA_UI_LEFT+OVA_UI_PLAYER_STEP*group;
        choice->generic.y=OVA_UI_PLAYER_ROW_Y+(3+part)*OVA_UI_PLAYER_ROW_STEP;
        choice->generic.flags=QMF_SMALLFONT|QMF_OWNERDRAW;
        choice->generic.callback=OVA_BodyEvent;choice->generic.ownerdraw=OVA_PlayerChoiceDraw;
        choice->itemnames=ovaBodyOptions;choice->curvalue=OVA_BodyIndex(group,part)+1;
        Menu_AddItem(&ovaPlayers.menu,choice);OVA_PlayerChoiceBounds(choice);
    }
}
static void OVA_PlayerSortOptions(void) {
    int i,j;menucommon_s *item,*before;
    for(i=1;i<ovaPlayers.menu.nitems;i++) {
        item=ovaPlayers.menu.items[i];j=i;
        while(j>0) {
            before=ovaPlayers.menu.items[j-1];
            if(before->y<item->y || (before->y==item->y && before->x<=item->x))break;
            ovaPlayers.menu.items[j]=before;j--;
        }
        ovaPlayers.menu.items[j]=item;
    }
    for(i=0;i<ovaPlayers.menu.nitems;i++)((menucommon_s*)ovaPlayers.menu.items[i])->menuPosition=i;
}
