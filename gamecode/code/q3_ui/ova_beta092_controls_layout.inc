/* Existing binding groups remain categories. Each group's controls form one
 * viewport; scrolling never commits, reloads or clears bindings. */
static int ovaControlsBindingHeader;
static void Controls_Update(void);
static void OVA_ControlsArrange(menucommon_s **controls) {
    menucommon_s *rows[MAX_MENUITEMS];int i,j,count=0,options=0;
    for(i=0;i<2;i++)for(j=0;controls[j];j++) {
        menucommon_s *control=controls[j];qboolean action=control->type==MTYPE_ACTION;
        if(action!=(i!=0))continue;
        if(!action)options++;
        control->x=OVA_UI_ARROW_LEFT;
        control->left=OVA_UI_CONTENT_LEFT;control->right=OVA_UI_RIGHT;
        rows[count++]=control;
    }
    ovaControlsBindingHeader=options?0:155;
    s_controls.menu.scrollCapture=s_controls.waitingforkey;
    UI_OVAScrollConfigure(&s_controls.menu,rows,count,174,395,OVA_DENSE_STEP);
}
/* Existing Controls_MenuKey calls this before its binding capture. Capture
 * must retain every key, including wheel and arrows, as valid bindings. */
static qboolean OVA_ControlsPageKey(int key) {
    if(s_controls.waitingforkey)return qfalse;
    return UI_OVAScrollKey(&s_controls.menu,key,qtrue);
}
static const ovaSettingHelp_t inputHelp[]={
        {ID_MOUSESPEED,"Set how far the view moves with the mouse.","sensitivity",NULL},
        {ID_FREELOOK,"Use the mouse to look vertically.","cl_freelook",NULL},
        {ID_INVERTMOUSE,"Reverse vertical mouse movement.","m_pitch","negative / positive"},
        {ID_SMOOTHMOUSE,"Average recent mouse input.","m_filter",NULL},
        {ID_ALWAYSRUN,"Run by default when moving.","cl_run",NULL},
        {ID_AUTOSWITCH,"Choose when a pickup changes weapons.","cg_autoswitch",NULL},
        {ID_AUTOEMPTY,"Switch weapons when ammo runs out.","cg_autoSwitchEmpty",NULL},
        {ID_VOIP_TEAMONLY,"Send voice chat only to your team.","cg_voipTeamOnly",NULL},
        {ID_JOYENABLE,"Accept controller input.","in_joystick",NULL},
        {ID_JOYTHRESHOLD,"Ignore small controller stick movements.","joy_threshold",NULL},
        {ID_ZOOMFOV,"Set the field of view when zoomed in.","cg_zoomfov",NULL},
        {ID_ZOOMTOGGLE,"Toggle zoom with a press or hold the key.","cg_zoomToggle",NULL}
    };
static void OVA_ControlsDraw(void) {
    vec4_t secondary={.71f,.71f,.74f,1};

    static const char *const mouseHelp[]={
        "Turn faster as the mouse moves faster.","Change the shape of mouse acceleration.",
        "Set the mouse speed offset for acceleration.","Limit the accelerated sensitivity.",
        "Choose the mouse acceleration curve.","Scale mouse sensitivity while zoomed."
    };
    static const char *const mouseRange[]={"0 to 50000","1 to 10","-50000 to 50000","0 to 50000","0 or 1","0.001 to 100"};
    const menucommon_s *item;
    int i;
    OVA_ControlsMouseDependencies();
    s_controls.changesmade=OVA095_ControlsDirty();
    UI_OVASetAccept(&s_controls.apply.generic,s_controls.changesmade && !s_controls.waitingforkey);
    Menu_Draw(&s_controls.menu);
    if(!s_controls.waitingforkey)UI_OVADrawResets(&s_controls.menu);
    item=Menu_ItemAtCursor(&s_controls.menu);
    if(!s_controls.waitingforkey) {
        UI_OVAMenuSettingHelp(&s_controls.menu,inputHelp,(int)(sizeof(inputHelp)/sizeof(inputHelp[0])));
        for(i=0;i<6;i++)if(item==&ovaControlsMouse[i].generic || (i==4 && item==&ovaControlsStyle.generic))
            UI_OVADrawSettingHelp(item,mouseHelp[i],ovaControlsMouseNames[i],mouseRange[i]);
    }
    if(ovaControlsBindingHeader) {
        UI_DrawString(OVA_UI_LEFT+8,ovaControlsBindingHeader,"ACTION",UI_SMALLFONT,secondary);
        UI_DrawString(385,ovaControlsBindingHeader,"PRIMARY",UI_CENTER|UI_SMALLFONT,secondary);
        UI_DrawString(518,ovaControlsBindingHeader,"SECONDARY",UI_CENTER|UI_SMALLFONT,secondary);
    }
}
