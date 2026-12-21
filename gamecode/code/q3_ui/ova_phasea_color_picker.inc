/* Shared editor for existing archived color CVARs. All edits stay local until
 * APPLY; no model reload, renderer restart or network command is issued here. */
static struct {
    menuframework_s menu;
    menutext_s title,tabs[3],presets[OVA_PALETTE_COUNT],back,apply,inherit;
    menufield_s channels[3],hex;
    menuslider_s hsv[3];
    menuslider_s *drag;
    char cvar[64],titleText[64],originalToken[8],observed[4][MAX_EDIT_LINE];
    vec3_t rgb;
    int mode,allowInherit,inherited,valid,touched,initialValid;
    void (*applied)(void);
} ovaColorEditor;
#define OVA_COLOR_LABEL(label,name,effect,legacy,h,s) label,
static const char *ovaColorLabels[]={OVA_PALETTE_ROWS(OVA_COLOR_LABEL)};
#undef OVA_COLOR_LABEL
static void OVA_ColorEditorBounds(menucommon_s *item,int x,int y,int width,int height) {
    item->x=x;item->y=y;item->left=x;item->right=x+width;item->top=y;item->bottom=y+height;
    item->flags|=QMF_NODEFAULTINIT;
}
static void OVA_ColorEditorFields(qboolean updateHsv) {
    int i;
    OVA_ColorToHex(ovaColorEditor.rgb,ovaColorEditor.hex.field.buffer,sizeof(ovaColorEditor.hex.field.buffer));
    if(ovaColorEditor.hex.field.cursor>strlen(ovaColorEditor.hex.field.buffer))ovaColorEditor.hex.field.cursor=strlen(ovaColorEditor.hex.field.buffer);
    Q_strncpyz(ovaColorEditor.observed[3],ovaColorEditor.hex.field.buffer,MAX_EDIT_LINE);
    for(i=0;i<3;i++) {
        Com_sprintf(ovaColorEditor.channels[i].field.buffer,MAX_EDIT_LINE,"%i",(int)(255*ovaColorEditor.rgb[i]+.5f));
        if(ovaColorEditor.channels[i].field.cursor>strlen(ovaColorEditor.channels[i].field.buffer))ovaColorEditor.channels[i].field.cursor=strlen(ovaColorEditor.channels[i].field.buffer);
        Q_strncpyz(ovaColorEditor.observed[i],ovaColorEditor.channels[i].field.buffer,MAX_EDIT_LINE);
    }
    /* RGB cannot encode hue at zero saturation, or hue/saturation at zero value. */
    if(updateHsv) {
        float h,s,v;
        Q_RGB2HSV(ovaColorEditor.rgb,&h,&s,&v);
        ovaColorEditor.hsv[0].curvalue=h;
        ovaColorEditor.hsv[1].curvalue=100*s;
        ovaColorEditor.hsv[2].curvalue=100*v;
    }
    ovaColorEditor.valid=1;
}
static void OVA_ColorEditorRead(void) {
    int i,dirty=-1,n;vec3_t rgb;float number[3];
    if(strcmp(ovaColorEditor.observed[3],ovaColorEditor.hex.field.buffer))dirty=3;
    else for(i=0;i<3;i++)if(strcmp(ovaColorEditor.observed[i],ovaColorEditor.channels[i].field.buffer))dirty=i;
    if(dirty<0)return;
    if(dirty==3) {
        if(!OVA_ExplicitRGB(ovaColorEditor.hex.field.buffer,rgb)){ovaColorEditor.valid=0;return;}
    }else for(i=0;i<3;i++) {
        n=OVA_ColorNumbers(ovaColorEditor.channels[i].field.buffer,number);
        if(n!=1 || !(number[0]>=0 && number[0]<=255)){ovaColorEditor.valid=0;return;}
        rgb[i]=number[0]/255.0f;
    }
    VectorCopy(rgb,ovaColorEditor.rgb);ovaColorEditor.inherited=0;ovaColorEditor.touched=1;OVA_ColorEditorFields(qtrue);
}
static void OVA_ColorEditorPage(int mode) {
    int i;if(mode<0 || mode>2)return;ovaColorEditor.mode=mode;
    ovaColorEditor.drag=NULL;
    for(i=0;i<OVA_PALETTE_COUNT;i++) {
        if(mode==0)ovaColorEditor.presets[i].generic.flags&=~(QMF_HIDDEN|QMF_INACTIVE);
        else ovaColorEditor.presets[i].generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    }
    for(i=0;i<3;i++) {
        ovaColorEditor.channels[i].generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
        ovaColorEditor.hsv[i].generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
        if(mode==1)ovaColorEditor.channels[i].generic.flags&=~(QMF_HIDDEN|QMF_INACTIVE);
        if(mode==2)ovaColorEditor.hsv[i].generic.flags&=~(QMF_HIDDEN|QMF_INACTIVE);
    }
}
static void OVA_ColorEditorEvent(void *ptr,int event) {
    menucommon_s *item=ptr;vec3_t rgb;char token[8],current[64];int i;
    void (*applied)(void);
    if(event!=QM_ACTIVATED || (item->flags&(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED)))return;
    if(item->id==1){UI_PopMenu();return;}
    if(item->id==2) {
        OVA_ColorEditorRead();if(!ovaColorEditor.valid)return;
        OVA_ColorToHex(ovaColorEditor.rgb,token,sizeof(token));
        if(ovaColorEditor.allowInherit && ovaColorEditor.inherited)token[0]=0;
        trap_Cvar_VariableStringBuffer(ovaColorEditor.cvar,current,sizeof(current));
        if(ovaColorEditor.touched && (!ovaColorEditor.initialValid || strcmp(token,ovaColorEditor.originalToken)) && strcmp(current,token))trap_Cvar_Set(ovaColorEditor.cvar,token);
        applied=ovaColorEditor.applied;UI_PopMenu();if(applied)applied();return;
    }
    if(item->id==3 && ovaColorEditor.allowInherit){OVA_ColorEditorFields(qtrue);ovaColorEditor.inherited=1;ovaColorEditor.touched=1;return;}
    if(item->id>=10 && item->id<13){OVA_ColorEditorRead();OVA_ColorEditorPage(item->id-10);return;}
    if(item->id>=100 && item->id<100+OVA_PALETTE_COUNT) {
        OVA_PaletteRGB(item->id-100,ovaColorEditor.rgb);ovaColorEditor.inherited=0;ovaColorEditor.touched=1;OVA_ColorEditorFields(qtrue);return;
    }
    if(item->id>=300 && item->id<303) {
        Q_HSV2RGB(ovaColorEditor.hsv[0].curvalue,ovaColorEditor.hsv[1].curvalue/100,ovaColorEditor.hsv[2].curvalue/100,rgb);
        VectorCopy(rgb,ovaColorEditor.rgb);ovaColorEditor.inherited=0;ovaColorEditor.touched=1;OVA_ColorEditorFields(qfalse);
    }
}
static void OVA_ColorEditorButton(void *ptr) {
    menutext_s *text=ptr;menucommon_s *item=&text->generic;
    vec4_t plate={.075f,.075f,.085f,1},ink={.92f,.92f,.94f,1},rgb;
    if(item->id>=10 && item->id<13 && item->id-10==ovaColorEditor.mode){plate[0]=.298f;plate[1]=.0275f;plate[2]=.0824f;}
    if(item->id==3 && ovaColorEditor.inherited){plate[0]=.298f;plate[1]=.0275f;plate[2]=.0824f;}
    if(Menu_ItemAtCursor(item->parent)==item){plate[0]+=.065f;plate[1]+=.065f;plate[2]+=.065f;}
    UI_FillRect(item->left,item->top,item->right-item->left,item->bottom-item->top,plate);
    if(item->id>=100 && item->id<100+OVA_PALETTE_COUNT) {
        OVA_PaletteRGB(item->id-100,rgb);rgb[3]=1;
        UI_FillRect(item->left+4,item->top+4,12,item->bottom-item->top-8,rgb);
        UI_OVADisplayString(item->left+22,item->top+6,text->string,ink,11,item->right-item->left-26,0);
    }else UI_OVADisplayString((item->left+item->right)*.5f,item->top+6,text->string,ink,12,item->right-item->left-12,1);
}
static void OVA_ColorEditorSlider(void *ptr) {
    menuslider_s *slider=ptr;menucommon_s *item=&slider->generic;
    vec4_t plate={.075f,.075f,.085f,1},track={.22f,.22f,.24f,1},knob={.6f,.08f,.17f,1};float fraction;
    fraction=(slider->curvalue-slider->minvalue)/(slider->maxvalue-slider->minvalue);
    UI_FillRect(item->left,item->top,item->right-item->left,item->bottom-item->top,plate);
    UI_OVADisplayString(61,item->top+11,item->name,color_white,12,125,0);
    UI_FillRect(200,item->top+17,300,3,track);UI_FillRect(197+fraction*300,item->top+9,6,19,knob);
    UI_OVADisplayString(575,item->top+11,va("%.1f",slider->curvalue),color_white,12,65,2);
}
static sfxHandle_t OVA_ColorEditorSliderSet(menuslider_s *slider, float value) {
    value=Com_Clamp(slider->minvalue,slider->maxvalue,value);
    if(value==slider->curvalue)return menu_null_sound;
    slider->curvalue=value;
    OVA_ColorEditorEvent(slider,QM_ACTIVATED);
    return menu_move_sound;
}
static sfxHandle_t OVA_ColorEditorSliderPointer(menuslider_s *slider) {
    return OVA_ColorEditorSliderSet(slider,
        slider->minvalue+(uis.cursorx-200)*(slider->maxvalue-slider->minvalue)/300);
}
static sfxHandle_t OVA_ColorEditorKey(int key) {
    menucommon_s *item=Menu_ItemAtCursor(&ovaColorEditor.menu);
    if(key==K_MOUSE1) ovaColorEditor.drag=NULL;
    if(item && item->type==MTYPE_SLIDER) {
        menuslider_s *slider=(menuslider_s *)item;
        if(key==K_LEFTARROW || key==K_KP_LEFTARROW) return OVA_ColorEditorSliderSet(slider,slider->curvalue-1);
        if(key==K_RIGHTARROW || key==K_KP_RIGHTARROW) return OVA_ColorEditorSliderSet(slider,slider->curvalue+1);
        if(key==K_MOUSE1) {
            if(!(item->flags&QMF_HASMOUSEFOCUS) || uis.cursorx<195 || uis.cursorx>505)
                return menu_null_sound;
            ovaColorEditor.drag=slider;
            return OVA_ColorEditorSliderPointer(slider);
        }
    }
    if(item && item->type==MTYPE_FIELD && (key==K_ENTER || key==K_KP_ENTER)) {OVA_ColorEditorRead();return ovaColorEditor.valid?menu_move_sound:menu_null_sound;}
    return Menu_DefaultKey(&ovaColorEditor.menu,key);
}
static void OVA_ColorEditorDraw(void) {
    vec4_t rgb={0,0,0,1};
    OVA_ColorEditorRead();
    if(ovaColorEditor.drag) {
        if(!trap_Key_IsDown(K_MOUSE1)) ovaColorEditor.drag=NULL;
        else OVA_ColorEditorSliderPointer(ovaColorEditor.drag);
    }
    Menu_Draw(&ovaColorEditor.menu);
    VectorCopy(ovaColorEditor.rgb,rgb);UI_FillRect(153,320,96,30,rgb);
    UI_OVADisplayString(61,329,"PREVIEW",color_white,12,85,0);
    if(!ovaColorEditor.valid)UI_OVADisplayString(575,369,"INVALID COLOR",color_white,11,270,2);
}
static void OVA_ColorEditorText(menutext_s *text,int id,const char *label,int x,int y,int width,int height) {
    text->generic.type=MTYPE_PTEXT;text->generic.id=id;text->generic.callback=OVA_ColorEditorEvent;
    text->generic.ownerdraw=OVA_ColorEditorButton;text->string=(char*)label;text->color=color_white;text->style=UI_SMALLFONT;
    Menu_AddItem(&ovaColorEditor.menu,text);OVA_ColorEditorBounds(&text->generic,x,y,width,height);
}
static void OVA_OpenColorEditor(const char *cvar,const char *title,qboolean inherit,const char *initial,void (*applied)(void)) {
    static const char *tabs[]={"PRESETS","RGB","HSV"},*rgbLabels[]={"RED","GREEN","BLUE"},*hsvLabels[]={"HUE","SATURATION","VALUE"};
    int i;char current[64];
    memset(&ovaColorEditor,0,sizeof(ovaColorEditor));Q_strncpyz(ovaColorEditor.cvar,cvar,sizeof(ovaColorEditor.cvar));
    Q_strncpyz(ovaColorEditor.titleText,title,sizeof(ovaColorEditor.titleText));ovaColorEditor.applied=applied;ovaColorEditor.allowInherit=inherit;
    ovaColorEditor.menu.fullscreen=qtrue;ovaColorEditor.menu.wrapAround=qtrue;ovaColorEditor.menu.draw=OVA_ColorEditorDraw;ovaColorEditor.menu.key=OVA_ColorEditorKey;
    ovaColorEditor.title.generic.type=MTYPE_BTEXT;ovaColorEditor.title.generic.x=320;ovaColorEditor.title.generic.y=24;
    ovaColorEditor.title.string=ovaColorEditor.titleText;ovaColorEditor.title.style=UI_CENTER;ovaColorEditor.title.color=color_white;
    Menu_AddItem(&ovaColorEditor.menu,&ovaColorEditor.title);
    for(i=0;i<3;i++)OVA_ColorEditorText(&ovaColorEditor.tabs[i],10+i,tabs[i],53+i*180,96,174,26);
    for(i=0;i<OVA_PALETTE_COUNT;i++)OVA_ColorEditorText(&ovaColorEditor.presets[i],100+i,ovaColorLabels[i],53+(i%4)*135,140+(i/4)*27,129,25);
    for(i=0;i<3;i++) {
        menufield_s *field=&ovaColorEditor.channels[i];menuslider_s *slider=&ovaColorEditor.hsv[i];
        field->generic.type=MTYPE_FIELD;field->generic.name=rgbLabels[i];field->generic.id=200+i;
        field->generic.x=340;field->generic.y=160+i*58;field->field.widthInChars=6;field->field.maxchars=6;
        Menu_AddItem(&ovaColorEditor.menu,field);OVA_ColorEditorBounds(&field->generic,340,160+i*58,100,24);
        slider->generic.type=MTYPE_SLIDER;slider->generic.id=300+i;slider->generic.name=hsvLabels[i];
        slider->generic.callback=OVA_ColorEditorEvent;slider->generic.ownerdraw=OVA_ColorEditorSlider;
        slider->minvalue=0;slider->maxvalue=i?100:360;Menu_AddItem(&ovaColorEditor.menu,slider);
        OVA_ColorEditorBounds(&slider->generic,53,150+i*58,534,38);
    }
    ovaColorEditor.hex.generic.type=MTYPE_FIELD;ovaColorEditor.hex.generic.id=400;ovaColorEditor.hex.generic.name="HEX";
    ovaColorEditor.hex.generic.x=400;ovaColorEditor.hex.generic.y=328;ovaColorEditor.hex.field.widthInChars=8;ovaColorEditor.hex.field.maxchars=7;
    Menu_AddItem(&ovaColorEditor.menu,&ovaColorEditor.hex);OVA_ColorEditorBounds(&ovaColorEditor.hex.generic,400,328,120,24);
    OVA_ColorEditorText(&ovaColorEditor.inherit,3,"INHERIT BASE COLOR",53,362,220,27);
    if(!inherit)ovaColorEditor.inherit.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    OVA_ColorEditorText(&ovaColorEditor.back,1,"BACK",53,432,110,32);OVA_ColorEditorText(&ovaColorEditor.apply,2,"APPLY",477,432,110,32);
    trap_Cvar_VariableStringBuffer(cvar,current,sizeof(current));ovaColorEditor.inherited=inherit && !current[0];
    if(initial)Q_strncpyz(current,initial,sizeof(current));
    ovaColorEditor.initialValid=OVA_ColorFromToken(current,qtrue,ovaColorEditor.rgb);
    if(!ovaColorEditor.initialValid)VectorSet(ovaColorEditor.rgb,1,1,1);
    if(ovaColorEditor.inherited)ovaColorEditor.initialValid=1;
    OVA_ColorEditorFields(qtrue);OVA_ColorToHex(ovaColorEditor.rgb,ovaColorEditor.originalToken,sizeof(ovaColorEditor.originalToken));
    if(ovaColorEditor.inherited)ovaColorEditor.originalToken[0]=0;
    OVA_ColorEditorPage(0);UI_PushMenu(&ovaColorEditor.menu);
}
