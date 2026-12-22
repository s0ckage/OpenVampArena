/* Shared by first launch, main menu, pause menu and Player Settings. */
#include "../cgame/ova_rx097_unicode_atlas.h"
#include "ova_name_utf8.h"
enum { NAME_SAVE, NAME_BACK, NAME_CLEAR, NAME_RGB, NAME_SHADOW, NAME_BACKGROUND, NAME_BG_CLEAR, NAME_PALETTE, NAME_EFFECT=NAME_PALETTE+10 };
static struct {
    menuframework_s menu;
    menufield_s field, hex;
    menutext_s buttons[NAME_EFFECT+5];
    qhandle_t atlas;
    const char *error;
    int selection; /* raw atomic boundary; -1 means no selection */
    int viewStart;
    char countText[40],countName[OVA_NAME_RAW_CAPACITY];
    int textTarget; /* keyboard focus survives mouse hover over style buttons */
} ovaNameMenu;

static const char *nameEffects[]={"STEADY","SOFT PULSE","FULL PULSE","FLASH A","FLASH B"};
static const char *nameCodes[]={"^N","^B","^b","^F","^f"};
static const char *namePalette[]={"0","1","2","3","4","5","6","7","8","9"};

/* The cursor is a wire-byte offset. Never insert inside a scalar or a control. */
static int OVA_NameSpan(const char *text) {return OVA_TextSpan(text);}
static int OVA_NameBoundary(const char *text,int target) {
    int at=0,next;if(target<0)return 0;
    while(text[at] && at<target){next=at+OVA_NameSpan(text+at);if(next>target)break;at=next;}
    return at;
}
static void OVA_NameDeleteSelection(void) {
    mfield_t *f=&ovaNameMenu.field.field;int a=ovaNameMenu.selection,b=f->cursor,tmp;
    if(a>=0 && a!=b){if(a>b){tmp=a;a=b;b=tmp;}memmove(f->buffer+a,f->buffer+b,strlen(f->buffer+b)+1);f->cursor=a;}
    ovaNameMenu.selection=-1;
}
static void OVA_NameInsert(const char *code) {
    mfield_t *f=&ovaNameMenu.field.field;char copy[OVA_NAME_RAW_CAPACITY];
    int a=OVA_NameBoundary(f->buffer,f->cursor),b=a,tmp,n=strlen(code),len=strlen(f->buffer);
    if(ovaNameMenu.selection>=0){b=OVA_NameBoundary(f->buffer,ovaNameMenu.selection);if(a>b){tmp=a;a=b;b=tmp;}}
    if(len-(b-a)+n>=sizeof(copy)){ovaNameMenu.error="Raw name limit reached. Clear unused style codes.";return;}
    memcpy(copy,f->buffer,a);memcpy(copy+a,code,n);strcpy(copy+a+n,f->buffer+b);
    Q_strncpyz(f->buffer,copy,sizeof(f->buffer));f->cursor=a+n;ovaNameMenu.selection=-1;
    ovaNameMenu.error=NULL;ovaNameMenu.textTarget=0;
    Menu_SetCursorToItem(&ovaNameMenu.menu,&ovaNameMenu.field);
}
qboolean UI_OVANameUnicode(int scalar) {
    char text[5];int n;
    if(uis.activemenu!=&ovaNameMenu.menu || ovaNameMenu.textTarget!=0)return qfalse;
    n=OVA_TextEncode(scalar,text);if(n){text[n]=0;OVA_NameInsert(text);}return qtrue;
}
static qboolean OVA_NameEditKey(int key) {
    mfield_t *f=&ovaNameMenu.field.field;char text[MAX_EDIT_LINE];
    int len=strlen(f->buffer),pos=f->cursor,prev=0,next=0,shift=trap_Key_IsDown(K_SHIFT);
    if(pos<0)pos=0;if(pos>len)pos=len;
    while(next<pos){prev=next;next+=OVA_NameSpan(f->buffer+next);}if(next>pos)pos=prev;
    next=pos<len?pos+OVA_NameSpan(f->buffer+pos):len;f->cursor=pos;
    if(key==(K_CHAR_FLAG|1)){ovaNameMenu.selection=0;f->cursor=len;return qtrue;}
    if(key==K_HOME || key==K_KP_HOME || key==K_END || key==K_KP_END || key==K_LEFTARROW || key==K_RIGHTARROW){
        if(shift && ovaNameMenu.selection<0)ovaNameMenu.selection=pos;
        if(!shift)ovaNameMenu.selection=-1;
        f->cursor=(key==K_HOME || key==K_KP_HOME)?0:(key==K_END || key==K_KP_END)?len:key==K_LEFTARROW?prev:next;
    }else if(key==(K_CHAR_FLAG|8) || key==K_DEL){
        if(ovaNameMenu.selection>=0 && ovaNameMenu.selection!=pos)OVA_NameDeleteSelection();
        else if(key==K_DEL)memmove(f->buffer+pos,f->buffer+next,len-next+1);
        else {memmove(f->buffer+prev,f->buffer+pos,len-pos+1);f->cursor=prev;}
        ovaNameMenu.selection=-1;
    }else if(key==(K_CHAR_FLAG|22) || ((key==K_INS || key==K_KP_INS) && shift)){
        trap_GetClipboardData(text,sizeof(text));OVA_NameInsert(text);
    }else if((key&K_CHAR_FLAG) && (key&~K_CHAR_FLAG)>=32 && (key&~K_CHAR_FLAG)<127){
        text[0]=key&~K_CHAR_FLAG;text[1]=0;OVA_NameInsert(text);
    }else return qfalse;
    return qtrue;
}
static void OVA_NameClose(qboolean saved) {
    if (!saved && trap_Cvar_VariableValue("cl_ovaFirstRunWindow") &&
        !trap_Cvar_VariableValue("ova_namePromptDone")) return;
    if(trap_Cvar_VariableValue("ui_ovaSetupOnly")) {
        fileHandle_t f;
        trap_FS_FOpenFile("ova_name_result.dat",&f,FS_WRITE);
        if(!f){ovaNameMenu.error="Unable to save the startup name.";return;}
        if(saved)trap_FS_Write(ovaNameMenu.field.field.buffer,strlen(ovaNameMenu.field.field.buffer),f);
        trap_FS_FCloseFile(f);
        trap_Cmd_ExecuteText(EXEC_APPEND,"quit\n");
        return;
    }
    UI_PopMenu();
}
static void OVA_NameReadHandoff(void) {
    char hex[2*OVA_NAME_RAW_CAPACITY+1],name[OVA_NAME_RAW_CAPACITY];
    trap_Cvar_VariableStringBuffer("ui_ovaNameHex",hex,sizeof(hex));
    if(!hex[0])return;
    trap_Cvar_Set("ui_ovaNameHex","");
    if(!OVA097_HexDecode(hex,name,sizeof(name)) || !OVA097_Utf8Field(name,OVA_NAME_RAW_CAPACITY-1,OVA_NAME_VISIBLE_LIMIT,0))return;
    trap_Cvar_Set("name",name);
    if(!trap_Cvar_VariableValue("ui_ovaSetupOnly"))trap_Cvar_Set("ova_namePromptDone","1");
}
static void OVA_NameAction(void *ptr,int event) {
    int id,n; char code[12], *dest;
    const char *src;
    if(event!=QM_ACTIVATED) return;
    id=((menucommon_s*)ptr)->id;
    ovaNameMenu.error=NULL;
    if(id==NAME_BACK) {OVA_NameClose(qfalse);return;}
    if(id==NAME_SAVE) {
        if(!OVA097_Utf8Field(ovaNameMenu.field.field.buffer,OVA_NAME_RAW_CAPACITY-1,OVA_NAME_VISIBLE_LIMIT,0)) {
            ovaNameMenu.error="Check the name, formatting and length.";
            return;
        }
        trap_Cvar_Set("name",ovaNameMenu.field.field.buffer);
        trap_Cvar_Set("ova_namePromptDone","1");
        OVA_NameClose(qtrue);
        return;
    }
    if(id==NAME_CLEAR) {
        OVA_TextPlain(ovaNameMenu.field.field.buffer,sizeof(ovaNameMenu.field.field.buffer),ovaNameMenu.field.field.buffer);
        ovaNameMenu.selection=-1;
        ovaNameMenu.field.field.cursor=0;
        ovaNameMenu.textTarget=0;
    Menu_SetCursorToItem(&ovaNameMenu.menu,&ovaNameMenu.field);
        return;
    }
    if(id==NAME_BG_CLEAR) {
        Q_strncpyz(code,"^Z",sizeof(code));
    } else if(id==NAME_RGB || id==NAME_SHADOW || id==NAME_BACKGROUND) {
        const char component=id==NAME_RGB?'#':id==NAME_SHADOW?'x':'Y';
        Com_sprintf(code,sizeof(code),"^%c%s",component,ovaNameMenu.hex.field.buffer);
        if(strlen(ovaNameMenu.hex.field.buffer)!=6 || OVA_NameToken(code,NULL)!=8) {
            ovaNameMenu.error="Enter six hexadecimal digits for RGB.";
            return;
        }
    } else if(id>=NAME_EFFECT) Q_strncpyz(code,nameCodes[id-NAME_EFFECT],sizeof(code));
    else Com_sprintf(code,sizeof(code),"^%d",id-NAME_PALETTE);
    OVA_NameInsert(code);
}
static sfxHandle_t OVA_NameKey(int key) {
    void *focused=ovaNameMenu.menu.items[ovaNameMenu.menu.cursor];
    if(key==K_MOUSE1) {
        if(focused==&ovaNameMenu.field)ovaNameMenu.textTarget=0;
        else if(focused==&ovaNameMenu.hex)ovaNameMenu.textTarget=1;
    }
    if(key==K_TAB) {
        sfxHandle_t sound=Menu_DefaultKey(&ovaNameMenu.menu,key);
        focused=ovaNameMenu.menu.items[ovaNameMenu.menu.cursor];
        ovaNameMenu.textTarget=focused==&ovaNameMenu.field?0:focused==&ovaNameMenu.hex?1:-1;
        return sound;
    }
    if(ovaNameMenu.textTarget==0 && OVA_NameEditKey(key)) {
        Menu_SetCursorToItem(&ovaNameMenu.menu,&ovaNameMenu.field);return menu_null_sound;
    }
    if(ovaNameMenu.textTarget==1 && ((key&K_CHAR_FLAG) || key==K_LEFTARROW || key==K_RIGHTARROW ||
        key==K_HOME || key==K_END || key==K_DEL || key==K_INS))Menu_SetCursorToItem(&ovaNameMenu.menu,&ovaNameMenu.hex);
    if(key==K_ENTER || key==K_KP_ENTER) {
        void *item=ovaNameMenu.menu.items[ovaNameMenu.menu.cursor];
        if(item==&ovaNameMenu.field || item==&ovaNameMenu.hex) {
            OVA_NameAction(&ovaNameMenu.buttons[item==&ovaNameMenu.field?NAME_SAVE:NAME_RGB],QM_ACTIVATED);
            return menu_null_sound;
        }
    }
    if(key==K_ESCAPE || key==K_MOUSE2 || key==K_MOUSE4) {
        OVA_NameClose(qfalse);return menu_out_sound;
    }
    return Menu_DefaultKey(&ovaNameMenu.menu,key);
}
static qhandle_t ovaUINamePages[OVA097_UNICODE_PAGE_COUNT];
qhandle_t UI_OVANameFont(void) {
    if (!ovaUINamePages[0]) {
        OVA097_LoadVMSupplement();
        ovaUINamePages[0] = trap_R_RegisterShaderNoMip(ova097UnicodePageNames[0]);
    }
    return ovaUINamePages[0];
}
typedef struct {ovaTextGlyph_t ink;const ova097UnicodeGlyph_t *glyph;} ovaUINameGlyph_t;
typedef struct {char text[OVA_NAME_RAW_CAPACITY+32];int counts[2],width;qboolean animated;ovaUINameGlyph_t cells[2][OVA_NAME_VISIBLE_LIMIT];} ovaUINameRun_t;
static ovaUINameRun_t ovaUINameRuns[8];static unsigned int ovaUINameSlot;
static void OVA_UINameCell(qhandle_t atlas,const ova097UnicodeGlyph_t *g,float x,float y,float cw,float ch,const float *color){
    float w,h;
    if(!g || !g->h || !color[3])return;
    if (g->code<256) {
        float ax=x,ay=y,aw=cw,ah=ch;
        UI_AdjustFrom640(&ax,&ay,&aw,&ah);
        trap_R_SetColor(color);
        if (UI_OVASansCell(ax,ay,aw,ah,g->code)) return;
    }
    if(g->page) {
        if(!ovaUINamePages[g->page])
            ovaUINamePages[g->page]=trap_R_RegisterShaderNoMip(ova097UnicodePageNames[g->page]);
        atlas=ovaUINamePages[g->page];
    }
    if(!atlas)return;
    OVA097_GlyphCell(g,cw,ch,&x,&y,&w,&h);UI_AdjustFrom640(&x,&y,&w,&h);
    trap_R_SetColor(color);trap_R_DrawStretchPic(x,y,w,h,g->x/OVA097_UNICODE_ATLAS_WIDTH,g->y/OVA097_UNICODE_ATLAS_HEIGHT,
        (g->x+g->w)/OVA097_UNICODE_ATLAS_WIDTH,(g->y+g->h)/OVA097_UNICODE_ATLAS_HEIGHT,atlas);
}
void UI_OVADrawNameLine(qhandle_t atlas,const char *s,float x,float y,float width,float cw,float ch,qboolean center,qboolean animated) {
    ovaUINameRun_t *run=NULL;ovaTextCursor_t cursor;ovaTextGlyph_t ink;vec4_t color;
    int i,p,phase=animated && (uis.realtime&512);
    for(i=0;i<8;i++)if(ovaUINameRuns[i].animated==animated && !strcmp(ovaUINameRuns[i].text,s)){run=&ovaUINameRuns[i];break;}
    if(!run){run=&ovaUINameRuns[(ovaUINameSlot++)&7];memset(run,0,sizeof(*run));Q_strncpyz(run->text,s,sizeof(run->text));run->animated=animated;
        for(p=0;p<(animated?2:1);p++){OVA_TextBegin(&cursor,s,animated?(p?512u:0u):OVA_TEXT_STATIC);while(run->counts[p]<OVA_NAME_VISIBLE_LIMIT && OVA_TextNext(&cursor,&ink)){
            ovaUINameGlyph_t *cell=&run->cells[p][run->counts[p]++];cell->ink=ink;cell->glyph=OVA097_UnicodeGlyph(ink.scalar);}
            if(run->counts[p]>run->width)run->width=run->counts[p];}
    }
    if(run->width && run->width*cw>width)cw=width/run->width;
    if(center)x+=(width-run->width*cw)*.5f;
    for(i=0;i<run->counts[phase] && (i+1)*cw<=width+.01f;i++){
        ovaUINameGlyph_t *cell=&run->cells[phase][i];float alpha=OVA_NameOpacity(cell->ink.pulse,uis.realtime);
        if (cell->ink.background != OVA_NO_INK) {
            OVA_TextInk(cell->ink.background, color_white, 1, color);
            UI_FillRect(x+i*cw,y,cw,ch,color);
        }
        if(cell->ink.scalar==' ')continue;
        if(cell->ink.shade!=OVA_NO_INK){OVA_TextInk(cell->ink.shade,color_white,alpha,color);OVA_UINameCell(atlas,cell->glyph,x+i*cw+1,y+1,cw,ch,color);}
        OVA_TextInk(cell->ink.face,color_white,alpha,color);OVA_UINameCell(atlas,cell->glyph,x+i*cw,y,cw,ch,color);
    }trap_R_SetColor(NULL);
}
static void OVA_NameDraw(void) {
    vec4_t panel={.10f,.10f,.11f,.96f}, accent={.54f,.025f,.09f,1};
    int i;
    UI_FillRect(-640,0,1920,480,colorBlack);
    if (trap_Cvar_VariableValue("cl_ovaFirstRunWindow")) UI_OVADrawStartupHeader();
    UI_FillRect(OVA_UI_LEFT,OVA_UI_HEADER_Y,OVA_UI_RIGHT-OVA_UI_LEFT,OVA_UI_HEADER_HEIGHT,accent);
    UI_DrawString(OVA_UI_RIGHT-12,OVA_UI_HEADER_TEXT_Y,"PLAYER NAME",UI_RIGHT|UI_SMALLFONT,color_white);
    UI_FillRect(OVA_UI_LEFT,91,OVA_UI_RIGHT-OVA_UI_LEFT,83,panel);
    UI_DrawString(OVA_UI_LEFT+12,100,"NAME",UI_SMALLFONT,color_white);
    UI_DrawString(OVA_UI_LEFT+12,188,"COLORS",UI_SMALLFONT,color_white);
    UI_DrawString(OVA_UI_LEFT+12,253,"RGB #",UI_SMALLFONT,color_white);
    UI_DrawString(OVA_UI_LEFT+12,294,"EFFECT",UI_SMALLFONT,color_white);
    for(i=0;i<NAME_EFFECT+5;i++) {
        menucommon_s *button = &ovaNameMenu.buttons[i].generic;
        if (i == NAME_BACK || i == NAME_SAVE) {
            const vec4_t idle = { .15f, .155f, .18f, 1 };
            const vec4_t focus = { .47f, .045f, .12f, 1 };
            UI_OVADrawButtonPlate(button->left, button->top, button->right - button->left,
                button->bottom - button->top,
                Menu_ItemAtCursor(&ovaNameMenu.menu) == button ? focus : idle);
        } else UI_OVADrawRowPlate(button);
    }
    for(i=0;i<10;i++) {
        menucommon_s *swatch=&ovaNameMenu.buttons[NAME_PALETTE+i].generic;
        UI_FillRect(swatch->left+3,swatch->bottom-4,swatch->right-swatch->left-6,3,i==9?colorMdGrey:g_color_table[i]);
    }
    if(strcmp(ovaNameMenu.countName,ovaNameMenu.field.field.buffer)){
        Q_strncpyz(ovaNameMenu.countName,ovaNameMenu.field.field.buffer,sizeof(ovaNameMenu.countName));
        Com_sprintf(ovaNameMenu.countText,sizeof(ovaNameMenu.countText),"VISIBLE: %d / %d",OVA_TextVisible(ovaNameMenu.countName),OVA_NAME_VISIBLE_LIMIT);
    }
    UI_DrawString(OVA_UI_RIGHT-12,100,ovaNameMenu.countText,UI_RIGHT|UI_SMALLFONT,color_white);
    Menu_Draw(&ovaNameMenu.menu);
    UI_OVADrawNameLine(ovaNameMenu.atlas,ovaNameMenu.field.field.buffer,OVA_UI_LEFT+12,147,510,14,24,qfalse,qtrue);
    if(ovaNameMenu.error) UI_DrawString(OVA_UI_LEFT+12,394,ovaNameMenu.error,UI_SMALLFONT,color_white);
}
static void OVA_NameButtonLabel(void *ptr) {
    menutext_s *button = (menutext_s *)ptr;
    int style = UI_CENTER | UI_SMALLFONT | UI_OVA_FIXED_CELLS;
    if (Menu_ItemAtCursor(&ovaNameMenu.menu) == ptr) style |= UI_PULSE;
    UI_DrawString(button->generic.x, button->generic.y, button->string, style, button->color);
}
static void OVA_NameButton(int id,const char *label,int x,int y,int width) {
    menutext_s *b=&ovaNameMenu.buttons[id];
    b->generic.type=MTYPE_PTEXT;
    b->generic.flags=QMF_CENTER_JUSTIFY|QMF_PULSEIFFOCUS|QMF_NODEFAULTINIT;
    b->generic.id=id;b->generic.callback=OVA_NameAction;
    b->generic.ownerdraw=OVA_NameButtonLabel;
    b->generic.x=x+width/2;b->generic.y=y+5;
    b->generic.left=x;b->generic.right=x+width;b->generic.top=y;b->generic.bottom=y+25;
    b->string=(char*)label;b->style=UI_CENTER|UI_SMALLFONT;b->color=color_white;
    Menu_AddItem(&ovaNameMenu.menu,b);
}
/* Literal input cells intentionally show the encoded style being edited. Preview
 * below is formatted. Both use the same atlas and exact scalar boundaries. */
static void OVA_NameFieldDraw(void *ptr) {
    menufield_s *field=(menufield_s*)ptr;int saved=ovaNameMenu.menu.cursor;
    qboolean active=ovaNameMenu.textTarget==0;
    if(field==&ovaNameMenu.field){
        const char *text=field->field.buffer,*p;int pos=0,caret=0,cell=0,begin=0,a=ovaNameMenu.selection,b=field->field.cursor;
        float x=field->generic.x+SMALLCHAR_WIDTH,y=field->generic.y;vec4_t selected={.54f,.025f,.09f,.8f};
        while(pos<field->field.cursor){p=text+pos;OVA_TextScalar(&p);pos=p-text;caret++;}
        if(caret<ovaNameMenu.viewStart)ovaNameMenu.viewStart=caret;
        if(caret>ovaNameMenu.viewStart+47)ovaNameMenu.viewStart=caret-47;
        p=text;while(*p && begin<ovaNameMenu.viewStart){OVA_TextScalar(&p);begin++;}
        if(a>b){pos=a;a=b;b=pos;}
        while(*p && cell<48){const char *start=p;unsigned int cp=OVA_TextScalar(&p);
            if(a>=0 && start-text>=a && start-text<b)UI_FillRect(x+cell*8,y,8,16,selected);
            if(cp!=' ')OVA_UINameCell(ovaNameMenu.atlas,OVA097_UnicodeGlyph(cp),x+cell*8,y,8,16,color_white);cell++;
        }
        if(active && !(uis.realtime&512))UI_FillRect(x+(caret-ovaNameMenu.viewStart)*8,y,1,16,color_white);
        trap_R_SetColor(NULL);return;
    }
    ovaNameMenu.menu.cursor=ovaNameMenu.textTarget==1?field->generic.menuPosition:-1;
    MenuField_Draw(field);ovaNameMenu.menu.cursor=saved;
}
static void OVA_NameField(menufield_s *f,int x,int y,int length) {
    f->generic.type=MTYPE_FIELD;f->generic.flags=QMF_SMALLFONT;f->generic.ownerdraw=OVA_NameFieldDraw;
    f->generic.x=x;f->generic.y=y;
    f->field.maxchars=length;f->field.widthInChars=length>47?48:length+1;
    Menu_AddItem(&ovaNameMenu.menu,f);
}
void UI_OVANameMenu(void) {
    int i;
    if(uis.activemenu==&ovaNameMenu.menu) return;
    memset(&ovaNameMenu,0,sizeof(ovaNameMenu));
    ovaNameMenu.menu.draw=OVA_NameDraw;ovaNameMenu.menu.key=OVA_NameKey;
    ovaNameMenu.menu.wrapAround=qtrue;ovaNameMenu.menu.fullscreen=qtrue;ovaNameMenu.menu.ovaDialog=qtrue;
    ovaNameMenu.atlas=UI_OVANameFont();
    OVA_NameField(&ovaNameMenu.field,OVA_UI_LEFT+12,124,OVA_NAME_RAW_CAPACITY-1);
    trap_Cvar_VariableStringBuffer("name",ovaNameMenu.field.field.buffer,OVA_NAME_RAW_CAPACITY);
    ovaNameMenu.field.field.cursor=strlen(ovaNameMenu.field.field.buffer);
    for(i=0;i<10;i++) {
        OVA_NameButton(NAME_PALETTE+i,namePalette[i],OVA_UI_LEFT+54*i,213,48);
        if(i>0 && i<9) ovaNameMenu.buttons[NAME_PALETTE+i].color=g_color_table[i];
    }
    OVA_NameField(&ovaNameMenu.hex,OVA_UI_LEFT+80,253,6);
    Q_strncpyz(ovaNameMenu.hex.field.buffer,"FFFFFF",sizeof(ovaNameMenu.hex.field.buffer));
    OVA_NameButton(NAME_RGB,"TEXT",OVA_UI_LEFT+140,247,48);
    OVA_NameButton(NAME_SHADOW,"SHADOW",OVA_UI_LEFT+192,247,60);
    OVA_NameButton(NAME_BACKGROUND,"BACKGROUND",OVA_UI_LEFT+256,247,88);
    OVA_NameButton(NAME_BG_CLEAR,"CLEAR BG",OVA_UI_LEFT+348,247,78);
    OVA_NameButton(NAME_CLEAR,"CLEAR STYLE",OVA_UI_LEFT+430,247,104);
    for(i=0;i<5;i++) OVA_NameButton(NAME_EFFECT+i,nameEffects[i],OVA_UI_LEFT+108*i,317,101);
    OVA_NameButton(NAME_BACK,"BACK",OVA_UI_LEFT,OVA_UI_ACTION_Y,OVA_UI_ACTION_WIDTH);
    OVA_NameButton(NAME_SAVE,trap_Cvar_VariableValue("ova_namePromptDone")?"SAVE":"DONE",OVA_UI_RIGHT-OVA_UI_ACTION_WIDTH,OVA_UI_ACTION_Y,OVA_UI_ACTION_WIDTH);
    trap_Cvar_Set("ova_titleMenuActive","0");
    UI_PushMenu(&ovaNameMenu.menu);
    ovaNameMenu.textTarget=0;ovaNameMenu.selection=-1;
    Com_sprintf(ovaNameMenu.countText,sizeof(ovaNameMenu.countText),"VISIBLE: 0 / %d",OVA_NAME_VISIBLE_LIMIT);
    Menu_SetCursorToItem(&ovaNameMenu.menu,&ovaNameMenu.field);
}
