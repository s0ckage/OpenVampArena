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
//
/* Existing reachable Server Info. Dynamic data, original font, bounded pages.
 * No new server query, personal config reset, invented field or network event. */
#include "ui_local.h"
#include "ova_phasea_ui_text_cells.h"
#define OVA_INFO_ROWS 11
#define OVA_INFO_LABEL_WIDTH 162
#define OVA_INFO_VALUE_X 232
typedef struct {int key,keyBytes,value,valueBytes,field;char keyColor,valueColor;} ovaInfoLine_t;
static struct {
    menuframework_s menu;menutext_s title,back,add,previous,next;
    char raw[MAX_INFO_STRING],info[MAX_INFO_STRING],address[128],message[96];
    ovaInfoLine_t lines[MAX_INFO_STRING];int count,page,lastScan;
} ovaInfo;

void Favorites_Add( void )
{
	char	adrstr[128];
	char	serverbuff[128];
	int		i;
	int		best;

	trap_Cvar_VariableStringBuffer( "cl_currentServerAddress", serverbuff, sizeof(serverbuff) );
	if (!serverbuff[0])
		return;

	best = 0;
	for (i=0; i<MAX_FAVORITESERVERS; i++)
	{
		trap_Cvar_VariableStringBuffer( va("server%d",i+1), adrstr, sizeof(adrstr) );
		if (!Q_stricmp(serverbuff,adrstr))
		{
			// already in list
			return;
		}

		// use first empty or non-numeric available slot
		if ((adrstr[0]  < '0' || adrstr[0] > '9' ) && !best)
			best = i+1;
	}

	if (best)
		trap_Cvar_Set( va("server%d",best), serverbuff);
}


static int OVA_InfoChunk(char **cursor,float width,char *color) {
    char text[MAX_INFO_STRING+2];int used=0,n,i,prefix=0;char *p=*cursor;
    if(*color){text[0]='^';text[1]=*color;prefix=2;}
    while(*p) {
        if(Q_IsColorString(p))n=2;
        else {const unsigned char *next=(const unsigned char*)p;OVA_UINextTextCode(&next);n=next-(const unsigned char*)p;}
        if(prefix+used+n>=sizeof(text))break;
        for(i=0;i<n;i++)text[prefix+used+i]=p[i];text[prefix+used+n]=0;
        if(used && UI_OVATextWidth(text,UI_SMALLFONT)>width)break;
        if(Q_IsColorString(p))*color=p[1];
        used+=n;p+=n;
    }
    *cursor=p;return used;
}
static void OVA_InfoBuild(void) {
    char *cursor=ovaInfo.info,*key,*value,*k,*v;char keyColor,valueColor;int field;
    ovaInfo.count=0;if(*cursor=='\\')cursor++;
    while(*cursor && ovaInfo.count<MAX_INFO_STRING) {
        key=cursor;while(*cursor && *cursor!='\\')cursor++;
        if(*cursor)*cursor++=0;value=cursor;
        while(*cursor && *cursor!='\\')cursor++;
        if(*cursor)*cursor++=0;
        if(!*key)break; /* Same malformed empty-key boundary as Info_NextPair. */
        k=key;v=value;keyColor=valueColor=0;field=ovaInfo.count;
        do {
            ovaInfoLine_t *line=&ovaInfo.lines[ovaInfo.count++];
            line->key=k-ovaInfo.info;line->value=v-ovaInfo.info;line->field=field;
            line->keyColor=keyColor;line->valueColor=valueColor;
            line->keyBytes=OVA_InfoChunk(&k,OVA_INFO_LABEL_WIDTH,&keyColor);
            line->valueBytes=OVA_InfoChunk(&v,OVA_UI_RIGHT-OVA_INFO_VALUE_X,&valueColor);
        } while((*k || *v) && ovaInfo.count<MAX_INFO_STRING);
    }
}
static void OVA_InfoRefresh(qboolean force) {
    char info[MAX_INFO_STRING];int pages;
    if(!force && (unsigned int)uis.realtime-(unsigned int)ovaInfo.lastScan<500u)return;
    ovaInfo.lastScan=uis.realtime;
    trap_GetConfigString(CS_SERVERINFO,info,sizeof(info));info[sizeof(info)-1]=0;
    if(force || strcmp(info,ovaInfo.raw)) {
        Q_strncpyz(ovaInfo.raw,info,sizeof(ovaInfo.raw));Q_strncpyz(ovaInfo.info,info,sizeof(ovaInfo.info));OVA_InfoBuild();
    }
    trap_Cvar_VariableStringBuffer("cl_currentServerAddress",ovaInfo.address,sizeof(ovaInfo.address));
    pages=ovaInfo.count?(ovaInfo.count+OVA_INFO_ROWS-1)/OVA_INFO_ROWS:1;
    if(ovaInfo.page>=pages)ovaInfo.page=pages-1;if(ovaInfo.page<0)ovaInfo.page=0;
    ovaInfo.previous.generic.flags&=~(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED);
    ovaInfo.next.generic.flags&=~(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED);
    if(pages==1){ovaInfo.previous.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;ovaInfo.next.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;}
    else {if(!ovaInfo.page)ovaInfo.previous.generic.flags|=QMF_GRAYED;if(ovaInfo.page==pages-1)ovaInfo.next.generic.flags|=QMF_GRAYED;}
    ovaInfo.add.generic.flags&=~QMF_GRAYED;
    if(trap_Cvar_VariableValue("sv_running") || !ovaInfo.address[0])ovaInfo.add.generic.flags|=QMF_GRAYED;
    if(ovaInfo.menu.nitems) {
        menucommon_s *item=Menu_ItemAtCursor(&ovaInfo.menu);
        if(item && (item->flags&(QMF_HIDDEN|QMF_INACTIVE)))Menu_SetCursorToItem(&ovaInfo.menu,&ovaInfo.back);
    }
}
static void OVA_InfoPage(void *ptr,int event) {
    menucommon_s *item=ptr;
    if(event!=QM_ACTIVATED || (item->flags&(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED)))return;
    ovaInfo.page+=ptr==&ovaInfo.previous?-1:1;OVA_InfoRefresh(qtrue);
}
static void OVA_InfoBack(void *ptr,int event){if(event==QM_ACTIVATED)UI_PopMenu();}
static void OVA_InfoFavorite(void *ptr,int event) {
    char address[128];
    if(event!=QM_ACTIVATED || trap_Cvar_VariableValue("sv_running"))return;
    trap_Cvar_VariableStringBuffer("cl_currentServerAddress",address,sizeof(address));if(!address[0])return;
    if(Q_stricmp(address,ovaInfo.address)) {
        OVA_InfoRefresh(qtrue);Q_strncpyz(ovaInfo.message,"SERVER CHANGED - CHECK INFORMATION FIRST",sizeof(ovaInfo.message));return;
    }
    Favorites_Add();UI_PopMenu();
}
static sfxHandle_t OVA_InfoKey(int key) {
    if(key==K_LEFTARROW || key==K_KP_LEFTARROW || key==K_PGUP || key==K_MWHEELUP){OVA_InfoPage(&ovaInfo.previous,QM_ACTIVATED);return menu_null_sound;}
    if(key==K_RIGHTARROW || key==K_KP_RIGHTARROW || key==K_PGDN || key==K_MWHEELDOWN){OVA_InfoPage(&ovaInfo.next,QM_ACTIVATED);return menu_null_sound;}
    return Menu_DefaultKey(&ovaInfo.menu,key);
}
static void OVA_InfoText(int x,int y,int offset,int bytes,char color,vec4_t ink) {
    char text[MAX_INFO_STRING+2];int start=0;
    if(!bytes)return;
    if(color){text[start++]='^';text[start++]=color;}
    memcpy(text+start,ovaInfo.info+offset,bytes);text[start+bytes]=0;
    UI_DrawString(x,y,text,UI_SMALLFONT|UI_LEFT,ink);
}
static void OVA_InfoDraw(void) {
    int i,index,pages;vec4_t label={.78f,.78f,.80f,1},plate={.055f,.055f,.063f,1};
    OVA_InfoRefresh(qfalse);UI_OVAConceptBackground(qfalse);Menu_Draw(&ovaInfo.menu);
    UI_DrawString(OVA_UI_LEFT+8,94,"SETTING",UI_SMALLFONT,label);UI_DrawString(OVA_INFO_VALUE_X,94,"VALUE",UI_SMALLFONT,label);
    for(i=0;i<OVA_INFO_ROWS;i++) {
        ovaInfoLine_t *line,*labelLine;int y=116+i*22;index=ovaInfo.page*OVA_INFO_ROWS+i;if(index>=ovaInfo.count)break;
        line=&ovaInfo.lines[index];labelLine=line;
        /* Keep a continued value identifiable at the start of each page.
         * This is display context; cached source bytes are never duplicated. */
        if(i==0 && !line->keyBytes && line->valueBytes)labelLine=&ovaInfo.lines[line->field];
        if(!(index&1))UI_FillRect(OVA_UI_LEFT,y-3,OVA_UI_RIGHT-OVA_UI_LEFT,22,plate);
        OVA_InfoText(OVA_UI_LEFT+8,y,labelLine->key,labelLine->keyBytes,labelLine->keyColor,label);
        OVA_InfoText(OVA_INFO_VALUE_X,y,line->value,line->valueBytes,line->valueColor,color_white);
    }
    if(!ovaInfo.count)UI_DrawString(320,234,"NO SERVER INFORMATION",UI_CENTER|UI_SMALLFONT,color_white);
    if(ovaInfo.message[0])UI_DrawString(320,376,ovaInfo.message,UI_CENTER|UI_SMALLFONT,color_white);
    pages=ovaInfo.count?(ovaInfo.count+OVA_INFO_ROWS-1)/OVA_INFO_ROWS:1;
    if(pages>1)UI_DrawString(320,OVA_UI_ACTION_Y,va("%i / %i",ovaInfo.page+1,pages),UI_CENTER|UI_SMALLFONT,color_white);
}
void ServerInfo_Cache(void){}
void UI_ServerInfoMenu(void) {
    int i;menutext_s *item;memset(&ovaInfo,0,sizeof(ovaInfo));
    /* Preserve live CGame/configstring processing; opacity is only presentation. */
    ovaInfo.menu.fullscreen=qfalse;ovaInfo.menu.wrapAround=qtrue;ovaInfo.menu.draw=OVA_InfoDraw;ovaInfo.menu.key=OVA_InfoKey;
    ovaInfo.title.generic.type=MTYPE_BTEXT;ovaInfo.title.generic.x=320;ovaInfo.title.generic.y=24;
    ovaInfo.title.string="SERVER INFO";ovaInfo.title.style=UI_CENTER;ovaInfo.title.color=color_white;Menu_AddItem(&ovaInfo.menu,&ovaInfo.title);
    for(i=0;i<4;i++) {
        item=i==0?&ovaInfo.back:i==1?&ovaInfo.add:i==2?&ovaInfo.previous:&ovaInfo.next;
        item->generic.type=MTYPE_PTEXT;item->generic.flags=QMF_PULSEIFFOCUS;item->generic.x=320;item->generic.y=OVA_UI_ACTION_Y;
        item->generic.callback=i==0?OVA_InfoBack:i==1?OVA_InfoFavorite:OVA_InfoPage;
        item->string=i==0?"BACK":i==1?"ADD TO FAVORITES":i==2?"<":">";item->style=UI_CENTER|UI_SMALLFONT;item->color=color_white;Menu_AddItem(&ovaInfo.menu,item);
    }
    OVA_InfoRefresh(qtrue);UI_PushMenu(&ovaInfo.menu);
}
