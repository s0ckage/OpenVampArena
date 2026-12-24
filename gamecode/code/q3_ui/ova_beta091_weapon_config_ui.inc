/* Existing per-weapon CFG runtime; this menu only stages archived strings. */
#include "ova_beta091_weapon_config.h"
static const char *ovaConfigLabels[OVA_WEAPON_CONFIG_COUNT+1]={
    "ALL WEAPONS","GAUNTLET","MACHINEGUN","SHOTGUN","GRENADE LAUNCHER",
    "ROCKET LAUNCHER","LIGHTNING GUN","RAILGUN","PLASMA GUN","BFG",
    "GRAPPLE","NAILGUN","PROX LAUNCHER","CHAINGUN",NULL
};
static struct {
    menuframework_s menu;
    menutext_s title,back,accept,sections[5];
    menufield_s config[OVA_WEAPON_CONFIG_COUNT];
    char original[OVA_WEAPON_CONFIG_COUNT][MAX_CVAR_VALUE_STRING];
} ovaWeaponMenu;
static qboolean OVA095_ConfigDirty(void) {
    int i;for(i=0;i<OVA_WEAPON_CONFIG_COUNT;i++)if(strcmp(ovaWeaponMenu.original[i],ovaWeaponMenu.config[i].field.buffer))return qtrue;
    return qfalse;
}
static int ova095ConfigDestination;
static void OVA_ConfigEvent(void *ptr,int event);
static void OVA095_ConfigLeave(qboolean keep) {
    if(keep)OVA_ConfigEvent(&ovaWeaponMenu.accept,QM_ACTIVATED);
    UI_PopMenu();
    if(ova095ConfigDestination>=0)UI_ControlsSelectSection(ova095ConfigDestination);
}
static void OVA095_ConfigSection(void *ptr,int event) {
    int id=((menucommon_s*)ptr)->id;
    if(event!=QM_ACTIVATED || id<40 || id>43)return;
    ova095ConfigDestination=id-40;
    if(OVA095_ConfigDirty())UI_ConfirmMenu("Keep changes?",0,OVA095_ConfigLeave);
    else OVA095_ConfigLeave(qtrue);
}

static sfxHandle_t OVA_ConfigKey(int key) {
    if(key==K_ESCAPE || key==K_MOUSE2 || key==K_MOUSE4) {
        OVA_ConfigEvent(&ovaWeaponMenu.back,QM_ACTIVATED);return menu_null_sound;
    }
    return Menu_DefaultKey(&ovaWeaponMenu.menu,key);
}
static void OVA_ConfigEvent(void *ptr,int event) {
    int i,id=((menucommon_s*)ptr)->id;if(event!=QM_ACTIVATED)return;
    if(id==10){
        ova095ConfigDestination=-1;
        if(OVA095_ConfigDirty())UI_ConfirmMenu("Keep changes?",0,OVA095_ConfigLeave);
        else UI_PopMenu();
        return;
    }
    if(id==11)for(i=0;i<OVA_WEAPON_CONFIG_COUNT;i++) {
        if(strcmp(ovaWeaponMenu.original[i],ovaWeaponMenu.config[i].field.buffer)) {
            trap_Cvar_Set(ovaWeaponConfigNames[i],ovaWeaponMenu.config[i].field.buffer);
            Q_strncpyz(ovaWeaponMenu.original[i],ovaWeaponMenu.config[i].field.buffer,MAX_CVAR_VALUE_STRING);
        }
    }
}
static void OVA_ConfigFieldDraw(void *ptr) {
    UI_OVAFieldDraw((menufield_s*)ptr,qfalse);
}
static void OVA_ConfigDraw(void) {
    UI_OVASetAccept(&ovaWeaponMenu.accept.generic,OVA095_ConfigDirty());
    Menu_Draw(&ovaWeaponMenu.menu);
}
void UI_WeaponConfigMenu(void) {
    int i;menufield_s *f;
    memset(&ovaWeaponMenu,0,sizeof(ovaWeaponMenu));
    ovaWeaponMenu.menu.fullscreen=qtrue;ovaWeaponMenu.menu.key=OVA_ConfigKey;ovaWeaponMenu.menu.wrapAround=qtrue;
    ovaWeaponMenu.menu.draw=OVA_ConfigDraw;
    ovaWeaponMenu.title.generic.type=MTYPE_BTEXT;ovaWeaponMenu.title.generic.flags=QMF_INACTIVE;
    ovaWeaponMenu.title.generic.x=320;ovaWeaponMenu.title.generic.y=16;
    ovaWeaponMenu.title.string="WEAPON CONFIG";ovaWeaponMenu.title.style=UI_CENTER;
    ovaWeaponMenu.title.color=color_white;Menu_AddItem(&ovaWeaponMenu.menu,&ovaWeaponMenu.title);
    {static const char *names[]={"LOOK","MOVE","SHOOT","MISC","WEAPON CFG"};
     for(i=0;i<5;i++){UI_OVAInitSectionTab(&ovaWeaponMenu.sections[i],i,5,names[i],OVA095_ConfigSection,40+i);
      if(i==4)ovaWeaponMenu.sections[i].generic.flags|=QMF_HIGHLIGHT;
      Menu_AddItem(&ovaWeaponMenu.menu,&ovaWeaponMenu.sections[i]);}}
    for(i=0;i<OVA_WEAPON_CONFIG_COUNT;i++) {
        trap_Cvar_Register(NULL,ovaWeaponConfigNames[i],"",CVAR_ARCHIVE);
        f=&ovaWeaponMenu.config[i];f->generic.type=MTYPE_FIELD;f->generic.flags=QMF_SMALLFONT;
        f->generic.name=ovaConfigLabels[i];
        f->generic.x=232;f->generic.y=120+i*18;f->generic.ownerdraw=OVA_ConfigFieldDraw;
        f->field.widthInChars=42;f->field.maxchars=MAX_CVAR_VALUE_STRING-1;
        if(i<=WP_PLASMAGUN)Menu_AddItem(&ovaWeaponMenu.menu,f);
        /* Production MenuField_Init clears buffers: read only afterwards. */
        trap_Cvar_VariableStringBuffer(ovaWeaponConfigNames[i],f->field.buffer,sizeof(f->field.buffer));
        Q_strncpyz(ovaWeaponMenu.original[i],f->field.buffer,MAX_CVAR_VALUE_STRING);
        f->generic.left=61;f->generic.right=579;
        f->generic.top=f->generic.y-1;f->generic.bottom=f->generic.y+16;
    }
    ovaWeaponMenu.back.generic.type=MTYPE_PTEXT;ovaWeaponMenu.back.generic.flags=QMF_PULSEIFFOCUS;
    ovaWeaponMenu.back.generic.x=80;ovaWeaponMenu.back.generic.y=430;
    ovaWeaponMenu.back.generic.id=10;ovaWeaponMenu.back.generic.callback=OVA_ConfigEvent;
    ovaWeaponMenu.back.string="BACK";ovaWeaponMenu.back.style=UI_CENTER|UI_SMALLFONT;ovaWeaponMenu.back.color=color_white;
    ovaWeaponMenu.accept=ovaWeaponMenu.back;ovaWeaponMenu.accept.generic.id=11;
    ovaWeaponMenu.accept.generic.x=550;ovaWeaponMenu.accept.string="ACCEPT";
    Menu_AddItem(&ovaWeaponMenu.menu,&ovaWeaponMenu.back);Menu_AddItem(&ovaWeaponMenu.menu,&ovaWeaponMenu.accept);
    {
        menucommon_s *rows[OVA_WEAPON_CONFIG_COUNT];
        for(i=0;i<=WP_PLASMAGUN;i++)rows[i]=&ovaWeaponMenu.config[i].generic;
        UI_OVAScrollConfigure(&ovaWeaponMenu.menu,rows,WP_PLASMAGUN+1,174,395,OVA_DENSE_STEP);
    }
    UI_PushMenu(&ovaWeaponMenu.menu);
}
