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
/* .12 bounded local replay browser. Existing UI framework/native decoder. */
#include "ui_local.h"
/* Page rows are UI widgets. The catalogue is independent of the menu limit. */
#define REPLAY_ROWS 80
#define REPLAY_FILES 4096
#define REPLAY_BYTES (REPLAY_FILES * MAX_QPATH + 1)
#define REPLAY_BACK 10
#define REPLAY_REFRESH 11
#define REPLAY_SORT 12
#define REPLAY_DOWNLOAD 13
#define REPLAY_DOWNLOAD_START 14
#define REPLAY_DOWNLOAD_CANCEL 15
#define REPLAY_PREVIOUS 16
#define REPLAY_NEXT 17
#define REPLAY_FIRST 100
typedef struct {
    menuframework_s menu;
    menutext_s title,back,refresh,sort,download,previous,next,row[REPLAY_ROWS];
    char names[REPLAY_FILES][MAX_QPATH],labels[REPLAY_ROWS][MAX_QPATH];
    char buffer[REPLAY_BYTES],pending[MAX_QPATH];
    int count,skipped,page,installModification;
    qboolean descending,truncated;
} ovaReplays_t;
static ovaReplays_t ovaReplays;
static vmCvar_t replayLatestMatch, replayInstallSerial;


static qboolean OVA_ServerReplay(const char *name) {
    int length=strlen(name), suffix=sizeof(".ovareplay")-1;
    return length>suffix && !Q_stricmp(name+length-suffix,".ovareplay");
}

/* Restrict a single filename before passing it to either decoder. */
static qboolean OVA_ReplayNameSafe(const char *name) {
    int i,n;qboolean server;if(!name)return qfalse;n=strlen(name);
    if(n<7 || n>=MAX_QPATH || name[0]=='.' || strstr(name,".."))return qfalse;
    server=OVA_ServerReplay(name);
    if(server) {
        if(n>=MAX_QPATH-(sizeof("replays/")-1))return qfalse;
        n-=sizeof(".ovareplay")-1;
    }
    for(i=0;i<n;i++) {
        unsigned char c=name[i];
        if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||
             c=='_'||c=='-'||(!server && (c=='.'||c==' '||c=='('||c==')'))))return qfalse;
    }
    if(server)return qtrue;
    return !Q_stricmp(name+n-6,".dm_71") || !Q_stricmp(name+n-6,".dm_68") ||
           !Q_stricmp(name+n-6,".dm_67") || !Q_stricmp(name+n-6,".dm_66");
}
static int OVA_ReplayCompare(const void *a,const void *b) {
    int c=Q_stricmp((const char *)a,(const char *)b);
    return c ? c : strcmp((const char *)a,(const char *)b);
}
static int OVA_ReplayPages(void) {
    return (ovaReplays.count + REPLAY_ROWS - 1) / REPLAY_ROWS;
}
static const char *OVA_ReplayAt(int row) {
    const int index=ovaReplays.page*REPLAY_ROWS+row;
    if(row<0 || row>=REPLAY_ROWS || index>=ovaReplays.count)return NULL;
    return ovaReplays.names[ovaReplays.descending ? ovaReplays.count-1-index : index];
}
static void OVA_ReplayStart(qboolean yes) {
    if(!yes || !OVA_ReplayNameSafe(ovaReplays.pending))return;
    UI_ForceMenuOff();
    if(OVA_ServerReplay(ovaReplays.pending))
        trap_Cmd_ExecuteText(EXEC_APPEND,va("replay \"%s\"\n",ovaReplays.pending));
    else trap_Cmd_ExecuteText(EXEC_APPEND,va("disconnect\ndemo \"%s\"\n",ovaReplays.pending));
}
static void OVA_ReplayRefresh(qboolean preserveSelection);
static void OVA_ReplayBuildPage(void);
static void OVA_ReplayEvent(void *ptr,int event) {
    int id=((menucommon_s *)ptr)->id;uiClientState_t state;
    const char *name;
    if(event!=QM_ACTIVATED)return;
    if(id==REPLAY_BACK){UI_PopMenu();return;}
    if(id==REPLAY_REFRESH){OVA_ReplayRefresh(qfalse);return;}
    if(id==REPLAY_DOWNLOAD){trap_Cmd_ExecuteText(EXEC_APPEND,"replayDownload last\n");return;}
    if(id==REPLAY_SORT){
        ovaReplays.descending=!ovaReplays.descending;
        ovaReplays.page=0;
        OVA_ReplayBuildPage();
        return;
    }
    if(id==REPLAY_PREVIOUS || id==REPLAY_NEXT){
        const int next=ovaReplays.page+(id==REPLAY_NEXT?1:-1);
        if(next>=0 && next<OVA_ReplayPages()){
            ovaReplays.page=next;
            OVA_ReplayBuildPage();
        }
        return;
    }
    name=OVA_ReplayAt(id-REPLAY_FIRST);
    if(!OVA_ReplayNameSafe(name))return;
    Q_strncpyz(ovaReplays.pending,name,sizeof(ovaReplays.pending));
    trap_GetClientState(&state);
    if(state.connState>=CA_CONNECTED)
        UI_ConfirmMenu("Leave the current session and play this replay?",0,OVA_ReplayStart);
    else OVA_ReplayStart(qtrue);
}
static void OVA_ReplayText(menutext_s *t,int id,int x,int y,char *label) {
    t->generic.type=MTYPE_PTEXT;t->generic.flags=QMF_NODEFAULTINIT;
    t->generic.id=id;t->generic.x=x;t->generic.y=y;
    t->generic.left=OVA_UI_LEFT;t->generic.right=OVA_UI_RIGHT;
    t->generic.top=y-3;t->generic.bottom=y+23;t->generic.callback=OVA_ReplayEvent;
    t->string=label;t->style=UI_LEFT|UI_SMALLFONT;t->color=color_white;
}
static void OVA_ReplayDraw(void) {
    trap_Cvar_Update(&replayInstallSerial);
    if (ovaReplays.installModification != replayInstallSerial.modificationCount) {
        OVA_ReplayRefresh(qtrue);
    }
    trap_Cvar_Update(&replayLatestMatch);
    Menu_Draw(&ovaReplays.menu);
    if (replayLatestMatch.string[0]) {
        UI_DrawString(320,92,va("Latest match: %s",replayLatestMatch.string),
                      UI_CENTER|UI_SMALLFONT,color_white);
    } else {
        UI_DrawString(320,92,"Select a local replay to watch",UI_CENTER|UI_SMALLFONT,text_color_disabled);
    }
    {
        char status[128];
        trap_Cvar_VariableStringBuffer("cl_replayDownloadStatus",status,sizeof(status));
        if(status[0])UI_OVADisplayString(320,400,status,color_white,10,360,1);
    }
    if(!ovaReplays.count)UI_DrawString(320,180,"No compatible local replays found",UI_CENTER|UI_SMALLFONT,color_white);
    if(OVA_ReplayPages()>1)UI_DrawString(320,394,va("%d / %d",ovaReplays.page+1,OVA_ReplayPages()),UI_CENTER|UI_SMALLFONT,color_white);
    if(ovaReplays.truncated)UI_DrawString(320,450,va("Catalogue limit reached - %d files listed",ovaReplays.count),UI_CENTER|UI_SMALLFONT,text_color_disabled);
    else if(ovaReplays.skipped)UI_DrawString(320,450,"Unsupported names were omitted",UI_CENTER|UI_SMALLFONT,text_color_disabled);
}
static void OVA_ReplayRefresh(qboolean preserveSelection) {
    const char *extensions[]={".ovareplay","dm_71","dm_68","dm_67","dm_66"};
    menucommon_s *focused = preserveSelection && ovaReplays.count ? Menu_ItemAtCursor(&ovaReplays.menu) : NULL;
    char selected[MAX_QPATH] = "";
    int selectedId = focused ? focused->id : -1;
    int e,i,n,length,remaining,unique=0;
    char *p;

    if (selectedId >= REPLAY_FIRST) {
        const char *name = OVA_ReplayAt(selectedId - REPLAY_FIRST);
        if (name) Q_strncpyz(selected, name, sizeof(selected));
        selectedId = -1;
    }
    trap_Cvar_Update(&replayInstallSerial);
    ovaReplays.installModification = replayInstallSerial.modificationCount;
    ovaReplays.count=ovaReplays.skipped=0;
    if (!preserveSelection) ovaReplays.page=0;
    ovaReplays.truncated=qfalse;
    for(e=0;e<sizeof(extensions)/sizeof(extensions[0]);e++) {
        memset(ovaReplays.buffer,0,sizeof(ovaReplays.buffer));
        n=trap_FS_GetFileList(e==0?"replays":"demos",extensions[e],ovaReplays.buffer,sizeof(ovaReplays.buffer));
        p=ovaReplays.buffer;remaining=sizeof(ovaReplays.buffer);
        for(i=0;i<n && remaining>0;i++) {
            for(length=0;length<remaining && p[length];length++);
            if(length==remaining){ovaReplays.truncated=qtrue;break;}
            if(Q_stricmp(p,"demo088-test1.dm_71")){
                if(OVA_ReplayNameSafe(p)){
                    if(ovaReplays.count<REPLAY_FILES)Q_strncpyz(ovaReplays.names[ovaReplays.count++],p,MAX_QPATH);
                    else ovaReplays.truncated=qtrue;
                } else ovaReplays.skipped++;
            }
            p+=length+1;remaining-=length+1;
        }
        if(remaining<MAX_QPATH)ovaReplays.truncated=qtrue;
    }
    qsort(ovaReplays.names,ovaReplays.count,MAX_QPATH,OVA_ReplayCompare);
    for(i=0;i<ovaReplays.count;i++){
        if(unique && !Q_stricmp(ovaReplays.names[i],ovaReplays.names[unique-1]))continue;
        if(unique!=i)Q_strncpyz(ovaReplays.names[unique],ovaReplays.names[i],MAX_QPATH);
        unique++;
    }
    ovaReplays.count=unique;
    if (ovaReplays.page >= OVA_ReplayPages()) {
        ovaReplays.page = unique ? OVA_ReplayPages() - 1 : 0;
    }
    if (selected[0]) {
        for (i = 0; i < unique; ++i) {
            if (!Q_stricmp(selected, ovaReplays.names[i])) {
                const int index = ovaReplays.descending ? unique - 1 - i : i;
                ovaReplays.page = index / REPLAY_ROWS;
                selectedId = REPLAY_FIRST + index % REPLAY_ROWS;
                break;
            }
        }
    }
    OVA_ReplayBuildPage();
    for (i = 0; selectedId >= 0 && i < ovaReplays.menu.nitems; ++i) {
        if (((menucommon_s *)ovaReplays.menu.items[i])->id == selectedId) {
            Menu_SetCursor(&ovaReplays.menu, i);
            break;
        }
    }
}
static void OVA_ReplayBuildPage(void) {
    menucommon_s *rows[REPLAY_ROWS];
    const int remaining=ovaReplays.count-ovaReplays.page*REPLAY_ROWS;
    const int length=remaining<REPLAY_ROWS?remaining:REPLAY_ROWS;
    int i;
    ovaReplays.menu.nitems=0;
    ovaReplays.menu.scrollOffset=0;
    ovaReplays.menu.scrollDragging=qfalse;
    OVA_ReplayText(&ovaReplays.title,0,320,16,"REPLAYS");
    ovaReplays.title.generic.type=MTYPE_BTEXT;ovaReplays.title.generic.flags|=QMF_INACTIVE;
    ovaReplays.title.style=UI_CENTER;Menu_AddItem(&ovaReplays.menu,&ovaReplays.title);
    for(i=0;i<length;i++) {
        Q_strncpyz(ovaReplays.labels[i],OVA_ReplayAt(i),MAX_QPATH);
        if(strlen(ovaReplays.labels[i])>55)Q_strncpyz(ovaReplays.labels[i]+52,"...",MAX_QPATH-52);
        OVA_ReplayText(&ovaReplays.row[i],REPLAY_FIRST+i,OVA_UI_LEFT+8,142+26*i,ovaReplays.labels[i]);
        Menu_AddItem(&ovaReplays.menu,&ovaReplays.row[i]);rows[i]=&ovaReplays.row[i].generic;
    }
    OVA_ReplayText(&ovaReplays.back,REPLAY_BACK,OVA_UI_LEFT,424,"BACK");
    OVA_ReplayText(&ovaReplays.refresh,REPLAY_REFRESH,OVA_UI_LEFT+8,110,"REFRESH");
    OVA_ReplayText(&ovaReplays.sort,REPLAY_SORT,OVA_UI_RIGHT-96,110,ovaReplays.descending?"NAME Z-A":"NAME A-Z");
    ovaReplays.back.generic.right=OVA_UI_LEFT+80;
    ovaReplays.refresh.generic.left=ovaReplays.refresh.generic.x;
    ovaReplays.refresh.generic.right=ovaReplays.refresh.generic.x+96;
    ovaReplays.sort.generic.left=ovaReplays.sort.generic.x;
    OVA_ReplayText(&ovaReplays.download,REPLAY_DOWNLOAD,OVA_UI_RIGHT-148,424,"RETRY LAST MATCH");
    ovaReplays.download.generic.left=ovaReplays.download.generic.x;
    if (!trap_Cvar_VariableValue("cl_replayDownloadSupported"))
        ovaReplays.download.generic.flags |= QMF_HIDDEN | QMF_INACTIVE;
    Menu_AddItem(&ovaReplays.menu,&ovaReplays.back);
    Menu_AddItem(&ovaReplays.menu,&ovaReplays.refresh);
    Menu_AddItem(&ovaReplays.menu,&ovaReplays.sort);
    Menu_AddItem(&ovaReplays.menu,&ovaReplays.download);
    if(ovaReplays.page>0){
        OVA_ReplayText(&ovaReplays.previous,REPLAY_PREVIOUS,OVA_UI_LEFT+8,393,"PREVIOUS");
        ovaReplays.previous.generic.right=OVA_UI_LEFT+110;
        Menu_AddItem(&ovaReplays.menu,&ovaReplays.previous);
    }
    if(ovaReplays.page+1<OVA_ReplayPages()){
        OVA_ReplayText(&ovaReplays.next,REPLAY_NEXT,OVA_UI_RIGHT-68,393,"NEXT");
        ovaReplays.next.generic.left=OVA_UI_RIGHT-68;
        Menu_AddItem(&ovaReplays.menu,&ovaReplays.next);
    }
    UI_OVAScrollConfigure(&ovaReplays.menu,rows,length,142,378,26);
    Menu_SetCursor(&ovaReplays.menu,1);
}
void Demos_Cache(void) {}
void UI_DemosMenu(void) {
    memset(&ovaReplays,0,sizeof(ovaReplays));
    ovaReplays.menu.fullscreen=qtrue;ovaReplays.menu.wrapAround=qtrue;ovaReplays.menu.draw=OVA_ReplayDraw;
    trap_Cvar_Register(&replayLatestMatch,"cl_replayLatestMatch","",CVAR_ROM);
    trap_Cvar_Register(&replayInstallSerial,"cl_replayInstallSerial","0",CVAR_ROM);
    OVA_ReplayRefresh(qfalse);UI_PushMenu(&ovaReplays.menu);
}
