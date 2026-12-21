/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

/* OVA Phase A: dynamic dialogs on the existing menu stack. GPL-2.0-or-later.
 * Original id Software confirmation API and callbacks are retained. */
#include "ui_local.h"
#define ID_CONFIRM_NO 10
#define ID_CONFIRM_YES 11
#define OVA_DIALOG_ROWS 6
#define OVA_DIALOG_MAX_LINES 256
#define OVA_DIALOG_LINE_BYTES 192
typedef struct {
    menuframework_s menu;
    menutext_s no,yes;
    char title[64],lines[OVA_DIALOG_MAX_LINES][OVA_DIALOG_LINE_BYTES];
    int count,page,rows;
    qboolean finished, keepChanges, backdrop;
    void (*draw)(void);
    void (*action)(qboolean result);
} confirmMenu_t;
static confirmMenu_t s_confirm;
static qhandle_t ovaDialogSlab,ovaDialogHeader;

/* Cache text once at opening. Long unbroken names split instead of spilling
 * outside the panel. Color escape formatting is omitted in dialog prose;
 * visible characters and runtime values are retained. No per-frame wrapping. */
static void OVA_ConfirmAppend(const char *text) {
    char line[OVA_DIALOG_LINE_BYTES];int used=0,lastSpace=-1,n;
    if(!text || !*text)return;
    while(*text && s_confirm.count<OVA_DIALOG_MAX_LINES) {
        if(Q_IsColorString(text)){text+=2;continue;}
        if(*text=='\r'){text++;continue;}
        if(*text=='\n') {
            line[used]=0;Q_strncpyz(s_confirm.lines[s_confirm.count++],line,OVA_DIALOG_LINE_BYTES);
            used=0;lastSpace=-1;text++;continue;
        }
        line[used]=*text;line[used+1]=0;
        if(used && (used>=OVA_DIALOG_LINE_BYTES-2 || UI_OVATextWidth(line,UI_SMALLFONT)>292)) {
            if(lastSpace>=0) {
                line[lastSpace]=0;
                Q_strncpyz(s_confirm.lines[s_confirm.count++],line,OVA_DIALOG_LINE_BYTES);
                n=used-lastSpace-1;memmove(line,line+lastSpace+1,n);used=n;
            } else {
                line[used]=0;Q_strncpyz(s_confirm.lines[s_confirm.count++],line,OVA_DIALOG_LINE_BYTES);used=0;
            }
            lastSpace=-1;for(n=0;n<used;n++)if(line[n]==' ')lastSpace=n;
            continue; /* Retry the current visible byte on the new line. */
        }
        if(*text==' ')lastSpace=used;
        used++;text++;
    }
    if(used && s_confirm.count<OVA_DIALOG_MAX_LINES) {
        line[used]=0;Q_strncpyz(s_confirm.lines[s_confirm.count++],line,OVA_DIALOG_LINE_BYTES);
    }
}
static void ConfirmMenu_Finish(qboolean result) {
    void (*action)(qboolean);
    if(s_confirm.finished)return;
    s_confirm.finished=qtrue;action=s_confirm.action;
    UI_PopMenu();
    if(action)action(result);
}
static void ConfirmMenu_Event(void *ptr,int event) {
    int id=((menucommon_s*)ptr)->id;
    if(event!=QM_ACTIVATED || (id!=ID_CONFIRM_NO && id!=ID_CONFIRM_YES))return;
    ConfirmMenu_Finish(id==ID_CONFIRM_YES);
}
static sfxHandle_t ConfirmMenu_Key(int key) {
    int pages=s_confirm.count?1+(s_confirm.count-1)/s_confirm.rows:1;
    switch(key) {
    case K_PGUP: case K_MWHEELUP:
        if(s_confirm.page>0)s_confirm.page--;return menu_null_sound;
    case K_PGDN: case K_MWHEELDOWN:
        if(s_confirm.page+1<pages)s_confirm.page++;return menu_null_sound;
    case K_ESCAPE: case K_MOUSE2: case K_MOUSE4:
        if(s_confirm.keepChanges){s_confirm.finished=qtrue;UI_PopMenu();return menu_null_sound;}
        ConfirmMenu_Finish(qfalse);return menu_null_sound;
    case 'n': case 'N':
        ConfirmMenu_Finish(qfalse);return menu_null_sound;
    case 'y': case 'Y':
        ConfirmMenu_Finish(qtrue);return menu_null_sound;
    case K_KP_LEFTARROW: case K_LEFTARROW: case K_KP_RIGHTARROW: case K_RIGHTARROW:
        key=K_TAB;break;
    }
    return Menu_DefaultKey(&s_confirm.menu,key);
}
static void OVA_ConfirmSlab(float x,float y,float w,float h,const float *color,qboolean header) {
    if(header) {
        if(UI_OVAInGameRoot()){UI_FillRect(x,y,w,h,color);return;}
        if(!ovaDialogHeader)ovaDialogHeader=trap_R_RegisterShaderNoMip("gfx/openvamparena/ui/final/header-bar");
    }
    UI_AdjustFrom640(&x,&y,&w,&h);trap_R_SetColor(color);
    trap_R_DrawStretchPic(x,y,w,h,header?0:.5f,0,1,1,header?ovaDialogHeader:ovaDialogSlab);trap_R_SetColor(NULL);
}
static void OVA_ConfirmButton(void *ptr) {
    menutext_s *item=ptr;menucommon_s *g=&item->generic;
    vec4_t back={.149f,.149f,.161f,1},primary={.298f,.0275f,.0824f,1},hover={.54f,.094f,.192f,1};
    const float *color=g->id==ID_CONFIRM_NO?back:primary;
    if(Menu_ItemAtCursor(g->parent)==ptr)color=hover;
    UI_OVADrawButtonPlate(g->left,g->top,g->right-g->left,g->bottom-g->top,color);
    UI_DrawString(g->x,g->y,item->string,UI_SMALLFONT|UI_CENTER,color_white);
}
static void ConfirmMenu_Draw(void) {
    vec4_t panel={.063f,.063f,.071f,1},wine={.298f,.0275f,.0824f,1};
    char page[48];int i,index,pages=s_confirm.count?1+(s_confirm.count-1)/s_confirm.rows:1;
    UI_OVAConceptBackground(qfalse);
    if(s_confirm.backdrop) {
        s_confirm.draw();
        UI_OVAScissor(qfalse,0,0,0,0);
        {const vec4_t shade={0,0,0,.64f};UI_FillRect(0,0,640,480,shade);}
    } else {
        UI_DrawString(OVA_UI_RIGHT-12,OVA_UI_HEADER_TEXT_Y,"OPENVAMPARENA",UI_RIGHT|UI_SMALLFONT,color_white);
    }
    UI_FillRect(160,143,320,187,panel);OVA_ConfirmSlab(160,143,320,28,wine,qtrue);
    UI_DrawString(170,152,s_confirm.title,UI_SMALLFONT,color_white);
    for(i=0;i<s_confirm.rows;i++) {
        index=s_confirm.page*s_confirm.rows+i;if(index>=s_confirm.count)break;
        UI_DrawString(170,194+i*16,s_confirm.lines[index],UI_SMALLFONT,color_white);
    }
    if(s_confirm.draw && !s_confirm.backdrop)s_confirm.draw();
    Menu_Draw(&s_confirm.menu);
    if(pages>1) {
        Com_sprintf(page,sizeof(page),"PGUP/PGDN %i/%i",s_confirm.page+1,pages);
        UI_DrawString(320,316,page,UI_SMALLFONT|UI_CENTER,text_color_normal);
    }
}
void ConfirmMenu_Cache(void) {
    if(!ovaDialogSlab)ovaDialogSlab=trap_R_RegisterShaderNoMip("gfx/openvamparena/ui/final/selection");

}
static void OVA_ConfirmInitButton(menutext_s *button,int id,const char *label,int left,int right) {
    button->generic.type=MTYPE_PTEXT;button->generic.id=id;
    button->generic.flags=QMF_NODEFAULTINIT|QMF_PULSEIFFOCUS;
    button->generic.callback=ConfirmMenu_Event;button->generic.ownerdraw=OVA_ConfirmButton;
    if(id==ID_CONFIRM_YES) {
        int needed=(int)UI_OVATextWidth(label,UI_SMALLFONT)+24;
        if(needed>right-left)left=right-needed;
    }
    button->generic.left=left;button->generic.right=right;
    button->generic.top=290;button->generic.bottom=316;
    button->generic.x=(left+right)/2;button->generic.y=296;
    button->string=(char*)label;button->color=color_white;button->style=UI_SMALLFONT|UI_CENTER;
    Menu_AddItem(&s_confirm.menu,button);
}
static const char *OVA_ConfirmIdentity(const char *question) {
    const char *action="CONFIRM",*title="CONFIRM";
    if(question && (strstr(question,"EXIT GAME") || strstr(question,"QUIT"))){title="QUIT OPENVAMPARENA";action="QUIT";}
    else if(question && strstr(question,"DISCONNECT")){title="DISCONNECT";action="DISCONNECT";}
    else if(question && strstr(question,"DEFAULTS")){title="RESET SETTINGS";action="RESET";}
    else if(question && strstr(question,"KEY BINDING")){title="KEY BINDING CONFLICT";action="REPLACE";}
    else if(question && !Q_stricmp(question,"Keep changes?")){s_confirm.keepChanges=qtrue;title="SETTINGS";action="Yes";}
    else if(question && strstr(question,"DISCARD")){title="UNAPPLIED CHANGES";action="DISCARD";}
    else if(question && strstr(question,"RESTART")){title="RESTART ARENA";action="RESTART";}
    Q_strncpyz(s_confirm.title,title,sizeof(s_confirm.title));return action;
}
void UI_ConfirmMenu_Style2(const char *question1,const char *question2,qboolean bgshade,
                         int style,void (*draw)(void),void (*action)(qboolean)) {
    uiClientState_t state;const char *label;
    memset(&s_confirm,0,sizeof(s_confirm));ConfirmMenu_Cache();
    s_confirm.menu.ovaDialog=qtrue;s_confirm.menu.draw=ConfirmMenu_Draw;
    s_confirm.menu.key=ConfirmMenu_Key;s_confirm.menu.wrapAround=qtrue;
    s_confirm.action=action;s_confirm.draw=draw;s_confirm.backdrop=bgshade && draw;
    s_confirm.rows=draw && !s_confirm.backdrop?3:OVA_DIALOG_ROWS;
    label=OVA_ConfirmIdentity(question1);OVA_ConfirmAppend(question1);OVA_ConfirmAppend(question2);
    trap_GetClientState(&state);
    s_confirm.menu.fullscreen=s_confirm.backdrop && uis.activemenu?
        uis.activemenu->fullscreen:state.connState<CA_CONNECTED;
    OVA_ConfirmInitButton(&s_confirm.no,ID_CONFIRM_NO,s_confirm.keepChanges?"No":"BACK",171,251);
    OVA_ConfirmInitButton(&s_confirm.yes,ID_CONFIRM_YES,label,373,469);
    UI_PushMenu(&s_confirm.menu);Menu_SetCursorToItem(&s_confirm.menu,&s_confirm.no);
}
void UI_ConfirmMenu_Style(const char *question,int style,void (*draw)(void),void (*action)(qboolean)) {
    UI_ConfirmMenu_Style2(question,"",qfalse,style,draw,action);
}
void UI_ConfirmMenu(const char *question,void (*draw)(void),void (*action)(qboolean)) {
    UI_ConfirmMenu_Style(question,UI_CENTER|UI_INVERSE,draw,action);
}
void UI_Message(const char **lines) {
    int i;uiClientState_t state;
    memset(&s_confirm,0,sizeof(s_confirm));ConfirmMenu_Cache();
    s_confirm.menu.ovaDialog=qtrue;s_confirm.menu.draw=ConfirmMenu_Draw;
    s_confirm.menu.key=ConfirmMenu_Key;s_confirm.menu.wrapAround=qtrue;s_confirm.rows=OVA_DIALOG_ROWS;
    Q_strncpyz(s_confirm.title,"INFORMATION",sizeof(s_confirm.title));
    if(lines)for(i=0;lines[i] && s_confirm.count<OVA_DIALOG_MAX_LINES;i++)OVA_ConfirmAppend(lines[i]);
    trap_GetClientState(&state);s_confirm.menu.fullscreen=state.connState<CA_CONNECTED;
    OVA_ConfirmInitButton(&s_confirm.yes,ID_CONFIRM_YES,"OK",373,469);
    UI_PushMenu(&s_confirm.menu);Menu_SetCursorToItem(&s_confirm.menu,&s_confirm.yes);
}
