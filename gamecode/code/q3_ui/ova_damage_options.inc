/* Uses the existing archived weapon-mask CVAR and existing HUD widgets. */
static const char *ovaDamageNames[]={"Damage: Gauntlet","Damage: Machinegun","Damage: Shotgun","Damage: Grenade launcher","Damage: Rocket launcher","Damage: Lightning gun","Damage: Railgun","Damage: Plasma gun"};
static const char *ovaDamageCodes[]={"GG","MG","SG","GL","RL","LG","RG","PG","BFG","GH","NG","PM","CG"};
static void Preferences_Event(void *ptr,int notification);

enum { ID_HEALTH_FEEDBACK = 2110, HEALTH_FEEDBACK_CONTROLS = 6, ID_HEALTH_FEEDBACK_END = 2122 };

static const struct {
    const char *suffix, *fallback;
    int min, max, units;
} ovaHealthFeedbackSliders[] = {
    {"Size", "20", 8, 40, 1},
    {"Alpha", "1", 0, 100, 100},
    {"Duration", "700", 150, 2000, 1},
    {"Travel", "42", 0, 120, 1},
};

#define OVA_DAMAGE_COLOR_LABEL(label,name,effect,legacy,h,s) label,
static const char *ovaHealthFeedbackColors[] = {
    "Current", "Default", OVA_PALETTE_ROWS(OVA_DAMAGE_COLOR_LABEL) NULL
};
static const char *ovaHealthFeedbackModes[] = {"Off", "Classic", "Arc", NULL};
#undef OVA_DAMAGE_COLOR_LABEL

static const struct {
    const char *cvar, *defaultColor;
    const char *labels[HEALTH_FEEDBACK_CONTROLS];
} ovaHealthFeedback[] = {
    {"cg_receivedDamage", "#ff3030", {"Received damage numbers", "Received damage color",
        "Received damage size", "Received damage opacity", "Received damage duration (ms)", "Received damage travel"}},
    {"cg_vampHeal", "#54ff65", {"Vamp healing numbers", "Vamp healing color",
        "Vamp healing size", "Vamp healing opacity", "Vamp healing duration (ms)", "Vamp healing travel"}}
};

static void OVA_InitHealthFeedbackGroup(int group) {
    const int id = ID_HEALTH_FEEDBACK + group * HEALTH_FEEDBACK_CONTROLS;
    const char *prefix = ovaHealthFeedback[group].cvar;
    menulist_s *toggle = &s_preferences.healthFeedback[group];
    menulist_s *color = &s_preferences.healthFeedbackColor[group];
    char current[64];
    int i;

    trap_Cvar_Register(NULL,prefix,"2",CVAR_ARCHIVE);
    toggle->generic.type=MTYPE_SPINCONTROL;
    toggle->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    toggle->generic.name=ovaHealthFeedback[group].labels[0];
    toggle->generic.id=id;
    toggle->generic.x=360;
    toggle->generic.y=350;
    toggle->generic.callback=Preferences_Event;
    toggle->itemnames=ovaHealthFeedbackModes;
    toggle->curvalue=(int)Com_Clamp(0,2,trap_Cvar_VariableValue(prefix));
    Menu_AddItem(&s_preferences.menu,toggle);

    trap_Cvar_Register(NULL,va("%sColor",prefix),ovaHealthFeedback[group].defaultColor,CVAR_ARCHIVE);
    trap_Cvar_VariableStringBuffer(va("%sColor",prefix),current,sizeof(current));
    color->generic.type=MTYPE_SPINCONTROL;
    color->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    color->generic.name=ovaHealthFeedback[group].labels[1];
    color->generic.id=id+1;
    color->generic.x=360;
    color->generic.y=350;
    color->generic.callback=Preferences_Event;
    color->itemnames=ovaHealthFeedbackColors;
    i=OVA_PaletteIndex(current,qfalse);
    color->curvalue=!Q_stricmp(current,ovaHealthFeedback[group].defaultColor) ? 1 : i>=0 ? i+2 : 0;
    Menu_AddItem(&s_preferences.menu,color);

    for (i=0;i<sizeof(ovaHealthFeedbackSliders)/sizeof(ovaHealthFeedbackSliders[0]);i++) {
        menuslider_s *item=&s_preferences.healthFeedbackSliders[group][i];
        const char *cvar=va("%s%s",prefix,ovaHealthFeedbackSliders[i].suffix);
        float value;
        trap_Cvar_Register(NULL,cvar,ovaHealthFeedbackSliders[i].fallback,CVAR_ARCHIVE);
        item->generic.type=MTYPE_SLIDER;
        item->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
        item->generic.name=ovaHealthFeedback[group].labels[2+i];
        item->generic.id=id+2+i;
        item->generic.x=360;
        item->generic.y=350;
        item->generic.callback=Preferences_Event;
        item->minvalue=ovaHealthFeedbackSliders[i].min;
        item->maxvalue=ovaHealthFeedbackSliders[i].max;
        value=trap_Cvar_VariableValue(cvar)*ovaHealthFeedbackSliders[i].units;
        item->curvalue=Com_Clamp(item->minvalue,item->maxvalue,value);
        Menu_AddItem(&s_preferences.menu,item);
    }
}
static void OVA_InitHealthFeedbackOptions(void) {
    int group;
    for (group=0;group<sizeof(ovaHealthFeedback)/sizeof(ovaHealthFeedback[0]);group++) OVA_InitHealthFeedbackGroup(group);
}
static void OVA_SyncDamageOptions(void) {
    char text[128];int i,mask;
    trap_Cvar_VariableStringBuffer("cg_damagePlums",text,sizeof(text));mask=OVA_DamagePlumMask(text);
    s_preferences.damageNumbers.curvalue=mask!=0;
    for(i=0;i<8;i++)s_preferences.damageWeapon[i].curvalue=(mask&(1<<(i+1)))!=0;
}
static qboolean OVA_DamageOptionEvent(void *ptr,int event) {
    int i,id=((menucommon_s*)ptr)->id,mask;char text[128];
    if(event!=QM_ACTIVATED)return qfalse;
    if(id>=ID_HEALTH_FEEDBACK && id<ID_HEALTH_FEEDBACK_END) {
        const int group=(id-ID_HEALTH_FEEDBACK)/HEALTH_FEEDBACK_CONTROLS;
        const int control=(id-ID_HEALTH_FEEDBACK)%HEALTH_FEEDBACK_CONTROLS;
        const char *prefix=ovaHealthFeedback[group].cvar;
        if(control==0) trap_Cvar_SetValue(prefix,s_preferences.healthFeedback[group].curvalue);
        else if(control==1) {
            const int choice=s_preferences.healthFeedbackColor[group].curvalue;
            if(choice==1)trap_Cvar_Set(va("%sColor",prefix),ovaHealthFeedback[group].defaultColor);
            else if(choice>1 && choice<OVA_PALETTE_COUNT+2)
                trap_Cvar_Set(va("%sColor",prefix),ovaPlayerPalette[choice-2].name);
        } else {
            i=control-2;
            trap_Cvar_SetValue(va("%s%s",prefix,ovaHealthFeedbackSliders[i].suffix),
                s_preferences.healthFeedbackSliders[group][i].curvalue/ovaHealthFeedbackSliders[i].units);
        }
        return qtrue;
    }
    if(id==2108){trap_Cvar_SetValue("cg_damagePlumColors",s_preferences.damageColors.curvalue);return qtrue;}
    if(id<2100 || id>=2108)return qfalse;
    trap_Cvar_VariableStringBuffer("cg_damagePlums",text,sizeof(text));mask=OVA_DamagePlumMask(text);
    if(s_preferences.damageWeapon[id-2100].curvalue)mask|=1<<(id-2099);else mask&=~(1<<(id-2099));
    text[0]=0;
    for(i=0;i<13;i++)if(mask&(1<<(i+1))){if(text[0])Q_strcat(text,sizeof(text)," ");Q_strcat(text,sizeof(text),ovaDamageCodes[i]);}
    trap_Cvar_Set("cg_damagePlums",text[0]?text:"0");OVA_SyncDamageOptions();return qtrue;
}
static void OVA_InitDamageOptions(void) {
    static const char *colors[]={"WHITE","WEAPON COLORS","DAMAGE AMOUNT",NULL};int i;
    for(i=0;i<8;i++) {
        menuradiobutton_s *item=&s_preferences.damageWeapon[i];
        item->generic.type=MTYPE_RADIOBUTTON;item->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
        item->generic.name=ovaDamageNames[i];
        item->generic.id=2100+i;item->generic.x=360;item->generic.y=350;
        item->generic.callback=Preferences_Event;Menu_AddItem(&s_preferences.menu,item);
    }
    s_preferences.damageColors.generic.type=MTYPE_SPINCONTROL;
    s_preferences.damageColors.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    s_preferences.damageColors.generic.name="Damage number colors:";
    s_preferences.damageColors.generic.id=2108;s_preferences.damageColors.generic.x=360;s_preferences.damageColors.generic.y=350;
    s_preferences.damageColors.generic.callback=Preferences_Event;s_preferences.damageColors.itemnames=colors;
    trap_Cvar_Register(NULL,"cg_damagePlumColors","0",CVAR_ARCHIVE);
    s_preferences.damageColors.curvalue=(int)Com_Clamp(0,2,trap_Cvar_VariableValue("cg_damagePlumColors"));
    Menu_AddItem(&s_preferences.menu,&s_preferences.damageColors);OVA_SyncDamageOptions();
}
