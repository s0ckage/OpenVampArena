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
/*
=======================================================================

REMOVE BOTS MENU

=======================================================================
*/


#include "ui_local.h"
#include "ova_beta092_bot_admin.h"

/* Existing reachable Remove Bot menu; dynamic original-font widgets.
 * GPL-2.0-or-later. No name/row based kick, profile write or new network event. */
#include "../game/ova_client_identity.h"
#define OVA_REMOVE_ROWS 7
#define OVA_REMOVE_RETRY_MS 1500u
#define OVA_REMOVE_MAX_SENDS 3
typedef struct {
    int slot;unsigned int epoch,serial;
    char name[OVA_NAME_PLAIN_CAPACITY],first[OVA_NAME_PLAIN_CAPACITY],second[OVA_NAME_PLAIN_CAPACITY];
} ovaRemoveBot_t;
static struct {
    menuframework_s menu;menutext_s title,rows[OVA_REMOVE_ROWS],back,remove,previous,next;
    ovaRemoveBot_t bots[MAX_CLIENTS],binding[OVA_REMOVE_ROWS];
    int count,page,lastScan,selectedSlot,pendingSentAt,pendingSends;
    unsigned int selectedEpoch,selectedSerial;qboolean pending;
    char message[64],selectedServer[MAX_STRING_CHARS];
} ovaRemove;
static qboolean OVA_RemoveBotsAllowed(void) {
    return UI_OVABotsAllowed();
}
static qboolean OVA_RemoveBotSame(const ovaRemoveBot_t *bot) {
    return bot->slot==ovaRemove.selectedSlot && bot->epoch==ovaRemove.selectedEpoch &&
        bot->serial==ovaRemove.selectedSerial;
}
static void OVA_RemoveBotClearSelection(void) {
    ovaRemove.selectedSlot=-1;ovaRemove.selectedEpoch=ovaRemove.selectedSerial=0;
    ovaRemove.pending=qfalse;ovaRemove.pendingSends=0;ovaRemove.pendingSentAt=0;
    ovaRemove.selectedServer[0]=0;
}
static void OVA_RemoveBotName(ovaRemoveBot_t *bot) {
    int length,cut;float width=OVA_UI_RIGHT-OVA_UI_LEFT-104;
    Q_strncpyz(bot->first,bot->name,sizeof(bot->first));bot->second[0]=0;
    length=strlen(bot->first);cut=length;
    while(cut>0 && UI_OVATextWidth(bot->first,UI_SMALLFONT)>width){
        const char *cursor=bot->first;int previous=0;
        while(*cursor){previous=cursor-bot->first;cursor+=OVA_TextSpan(cursor);}
        cut=previous;bot->first[cut]=0;
    }
    if(cut<length)Q_strncpyz(bot->second,bot->name+cut,sizeof(bot->second));
}
static qboolean OVA_RemoveBotGeneration(unsigned int *epoch) {
    char system[BIG_INFO_STRING];
    trap_GetConfigString(CS_SYSTEMINFO,system,sizeof(system));
    return OVA_ParseBotGeneration(Info_ValueForKey(system,"sv_serverid"),epoch);
}
static qboolean OVA_RemoveBotLiveIdentity(int slot,unsigned int *epoch,unsigned int *serial) {
    char info[MAX_INFO_STRING];
    if(!OVA_RemoveBotGeneration(epoch))return qfalse;
    trap_GetConfigString(CS_PLAYERS+slot,info,sizeof(info));
    return atoi(Info_ValueForKey(info,"skill"))>0 &&
        OVA_ParseBotSerial(Info_ValueForKey(info,"bi"),serial);
}
static void OVA_RemoveBotsRefresh(qboolean force) {
    char info[MAX_INFO_STRING];int limit,slot,i,index,pages,found=-1;
    unsigned int epoch=0;qboolean generation=OVA_RemoveBotGeneration(&epoch);
    if(!OVA_RemoveBotsAllowed())OVA_RemoveBotClearSelection();
    if(ovaRemove.pending) {
        uiClientState_t state;trap_GetClientState(&state);
        if(uis.activemenu!=&ovaRemove.menu || !generation ||
           epoch!=ovaRemove.selectedEpoch || strcmp(state.servername,ovaRemove.selectedServer)) {
            OVA_RemoveBotClearSelection();
            Q_strncpyz(ovaRemove.message,"SERVER STATE CHANGED - SELECT AGAIN",sizeof(ovaRemove.message));
        }
    }
    if(!force && (unsigned int)uis.realtime-(unsigned int)ovaRemove.lastScan<250u)return;
    ovaRemove.lastScan=uis.realtime;ovaRemove.count=0;
    trap_GetConfigString(CS_SERVERINFO,info,sizeof(info));limit=atoi(Info_ValueForKey(info,"sv_maxclients"));
    if(limit<0)limit=0;if(limit>MAX_CLIENTS)limit=MAX_CLIENTS;
    for(slot=0;slot<limit;slot++) {
        ovaRemoveBot_t *bot;
        trap_GetConfigString(CS_PLAYERS+slot,info,sizeof(info));
        if(!info[0] || atoi(Info_ValueForKey(info,"skill"))<=0)continue;
        bot=&ovaRemove.bots[ovaRemove.count++];memset(bot,0,sizeof(*bot));bot->slot=slot;
        if(generation && OVA_ParseBotSerial(Info_ValueForKey(info,"bi"),&bot->serial))bot->epoch=epoch;
        OVA_TextPlain(bot->name,sizeof(bot->name),Info_ValueForKey(info,"n"));
        OVA_RemoveBotName(bot);
        if(OVA_RemoveBotSame(bot))found=ovaRemove.count-1;
    }
    if(ovaRemove.selectedSlot>=0 && found<0) {
        const char *message=ovaRemove.pending?"BOT INSTANCE IS NO LONGER PRESENT":"BOT LIST CHANGED - SELECT AGAIN";
        OVA_RemoveBotClearSelection();Q_strncpyz(ovaRemove.message,message,sizeof(ovaRemove.message));
    }
    /* RCON is an unacknowledged UDP request and may be rate-limited/lost.
     * Recheck the same live instance before each bounded immediate resend.
     * Logout, close, generation/server change or slot reuse cancels retries. */
    if(ovaRemove.pending && found>=0 &&
       (unsigned int)uis.realtime-(unsigned int)ovaRemove.pendingSentAt>=OVA_REMOVE_RETRY_MS) {
        if(ovaRemove.pendingSends>=OVA_REMOVE_MAX_SENDS) {
            ovaRemove.pending=qfalse;
            Q_strncpyz(ovaRemove.message,"NO REMOVAL CONFIRMED - RETRY",sizeof(ovaRemove.message));
        } else {
            ovaRemove.pendingSentAt=uis.realtime;ovaRemove.pendingSends++;
            UI_OVABotCommand(va("ova_removebot %i %u:%u\n",ovaRemove.selectedSlot,
                ovaRemove.selectedEpoch,ovaRemove.selectedSerial));
            Q_strncpyz(ovaRemove.message,"RETRYING REMOVAL",sizeof(ovaRemove.message));
        }
    }
    pages=(ovaRemove.count+OVA_REMOVE_ROWS-1)/OVA_REMOVE_ROWS;if(pages<1)pages=1;
    if(ovaRemove.page>=pages)ovaRemove.page=pages-1;if(ovaRemove.page<0)ovaRemove.page=0;
    if(found>=0)ovaRemove.page=found/OVA_REMOVE_ROWS;
    for(i=0;i<OVA_REMOVE_ROWS;i++) {
        menucommon_s *item=&ovaRemove.rows[i].generic;index=ovaRemove.page*OVA_REMOVE_ROWS+i;
        item->left=OVA_UI_LEFT;item->right=OVA_UI_RIGHT;item->top=item->y-5;item->bottom=item->y+28;
        item->flags&=~(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED);
        if(index<ovaRemove.count) {
            ovaRemove.binding[i]=ovaRemove.bots[index];
            if(ovaRemove.pending)item->flags|=QMF_GRAYED;
        }
        else {memset(&ovaRemove.binding[i],0,sizeof(ovaRemove.binding[i]));ovaRemove.binding[i].slot=-1;item->flags|=QMF_HIDDEN|QMF_INACTIVE;}
    }
    ovaRemove.previous.generic.flags&=~(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED);
    ovaRemove.next.generic.flags&=~(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED);
    if(pages==1) {
        ovaRemove.previous.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
        ovaRemove.next.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    } else {
        if(!ovaRemove.page)ovaRemove.previous.generic.flags|=QMF_GRAYED;
        if(ovaRemove.page==pages-1)ovaRemove.next.generic.flags|=QMF_GRAYED;
    }
    ovaRemove.remove.generic.flags&=~QMF_GRAYED;
    if(!OVA_RemoveBotsAllowed() || ovaRemove.pending || ovaRemove.selectedSlot<0 || !ovaRemove.selectedSerial)
        ovaRemove.remove.generic.flags|=QMF_GRAYED;
    if(ovaRemove.menu.nitems) {
        menucommon_s *cursor=Menu_ItemAtCursor(&ovaRemove.menu);
        if(cursor && (cursor->flags&(QMF_HIDDEN|QMF_INACTIVE)))Menu_SetCursorToItem(&ovaRemove.menu,&ovaRemove.back);
    }
}
static void OVA_RemoveBotRowEvent(void *ptr,int event) {
    int row=((menucommon_s*)ptr)->id;ovaRemoveBot_t selected;unsigned int epoch=0,serial=0;
    uiClientState_t state;
    if(event!=QM_ACTIVATED || row<0 || row>=OVA_REMOVE_ROWS ||
       (((menucommon_s*)ptr)->flags&(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED)))return;
    /* Capture the displayed binding BEFORE any roster refresh can shift rows. */
    selected=ovaRemove.binding[row];if(selected.slot<0)return;
    if(!OVA_RemoveBotLiveIdentity(selected.slot,&epoch,&serial) ||
       epoch!=selected.epoch || serial!=selected.serial) {
        OVA_RemoveBotClearSelection();Q_strncpyz(ovaRemove.message,"BOT LIST CHANGED - SELECT AGAIN",sizeof(ovaRemove.message));
    } else {
        ovaRemove.selectedSlot=selected.slot;ovaRemove.selectedEpoch=epoch;ovaRemove.selectedSerial=serial;
        trap_GetClientState(&state);Q_strncpyz(ovaRemove.selectedServer,state.servername,sizeof(ovaRemove.selectedServer));
        ovaRemove.message[0]=0;
    }
    OVA_RemoveBotsRefresh(qtrue);
}
static void OVA_RemoveBotEvent(void *ptr,int event) {
    unsigned int epoch=0,serial=0;int slot=ovaRemove.selectedSlot;
    uiClientState_t state;
    if(event!=QM_ACTIVATED || !OVA_RemoveBotsAllowed() || ovaRemove.pending || slot<0 || !ovaRemove.selectedSerial)return;
    trap_GetClientState(&state);
    if(strcmp(state.servername,ovaRemove.selectedServer) || !OVA_RemoveBotLiveIdentity(slot,&epoch,&serial) ||
       epoch!=ovaRemove.selectedEpoch || serial!=ovaRemove.selectedSerial) {
        OVA_RemoveBotClearSelection();Q_strncpyz(ovaRemove.message,"BOT LIST CHANGED - SELECT AGAIN",sizeof(ovaRemove.message));
        OVA_RemoveBotsRefresh(qtrue);return;
    }
    /* Only numeric identities reach the console. The server checks again when
     * this queued command executes; a later bot/human slot reuse is harmless. */
    if(!trap_Cvar_VariableValue("sv_running")) {
        ovaRemove.pending=qtrue;ovaRemove.pendingSends=1;ovaRemove.pendingSentAt=uis.realtime;
    }
    UI_OVABotCommand(va("ova_removebot %i %u:%u\n",slot,epoch,serial));
    if(!ovaRemove.pending)OVA_RemoveBotClearSelection();
    Q_strncpyz(ovaRemove.message,"REMOVAL REQUESTED",sizeof(ovaRemove.message));
    OVA_RemoveBotsRefresh(qtrue);
}
static void OVA_RemoveBotBack(void *ptr,int event) {if(event==QM_ACTIVATED){OVA_RemoveBotClearSelection();UI_PopMenu();}}
static void OVA_RemoveBotPage(void *ptr,int event) {
    menucommon_s *item=ptr;
    if(event!=QM_ACTIVATED || (item->flags&(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED)))return;
    OVA_RemoveBotClearSelection();ovaRemove.message[0]=0;
    ovaRemove.page+=ptr==&ovaRemove.previous?-1:1;OVA_RemoveBotsRefresh(qtrue);
}
static void OVA_RemoveBotRowDraw(void *ptr) {
    menutext_s *item=ptr;ovaRemoveBot_t *bot=&ovaRemove.binding[item->generic.id];
    qboolean selected=OVA_RemoveBotSame(bot),focus=Menu_ItemAtCursor(&ovaRemove.menu)==ptr;
    vec4_t normal={.055f,.055f,.063f,1},hover={.12f,.12f,.13f,1},wine={.298f,.0275f,.0824f,1};
    float y=item->generic.y;
    UI_FillRect(OVA_UI_LEFT,y-5,OVA_UI_RIGHT-OVA_UI_LEFT,33,selected?wine:focus?hover:normal);
    UI_DrawString(OVA_UI_LEFT+10,y+(bot->second[0]?-3:5),bot->first,UI_LEFT|UI_SMALLFONT,color_white);
    if(bot->second[0])UI_DrawString(OVA_UI_LEFT+10,y+13,bot->second,UI_LEFT|UI_SMALLFONT,color_white);
    UI_DrawString(OVA_UI_RIGHT-10,y+5,va("#%i",bot->slot),UI_RIGHT|UI_SMALLFONT,color_white);
}
static void OVA_RemoveBotsDraw(void) {
    const char *message;int pages;
    OVA_RemoveBotsRefresh(qfalse);
    /* Opaque design is presentation, not UI_IS_FULLSCREEN: that engine flag
     * skips CGame and would freeze the live player configstrings. */
    UI_OVAConceptBackground(qfalse);Menu_Draw(&ovaRemove.menu);
    if(!trap_Cvar_VariableValue("sv_running"))message="ONLY THE LOCAL HOST CAN REMOVE BOTS";
    else if(trap_Cvar_VariableValue("sv_running") && !trap_Cvar_VariableValue("bot_enable"))message="BOTS DISABLED";
    else if(!ovaRemove.count)message="NO BOTS ON THIS SERVER";
    else if(ovaRemove.message[0])message=ovaRemove.message;
    else if(ovaRemove.selectedSlot<0)message="SELECT THE BOT INSTANCE TO REMOVE";
    else message="ONLY THE SELECTED BOT INSTANCE WILL BE REMOVED";
    UI_DrawString(320,376,message,UI_CENTER|UI_SMALLFONT,color_white);
    pages=(ovaRemove.count+OVA_REMOVE_ROWS-1)/OVA_REMOVE_ROWS;
    if(pages>1)UI_DrawString(320,OVA_UI_ACTION_Y,va("%i / %i",ovaRemove.page+1,pages),UI_CENTER|UI_SMALLFONT,color_white);
}
void UI_RemoveBots_Cache(void) {}
void UI_RemoveBotsMenu(void) {
    int i;menutext_s *item;
    memset(&ovaRemove,0,sizeof(ovaRemove));OVA_RemoveBotClearSelection();
    ovaRemove.menu.fullscreen=qfalse; /* Keep CGame/snapshots live, as in the original ingame menu. */ovaRemove.menu.wrapAround=qtrue;ovaRemove.menu.draw=OVA_RemoveBotsDraw;
    ovaRemove.title.generic.type=MTYPE_BTEXT;ovaRemove.title.generic.x=320;ovaRemove.title.generic.y=24;
    ovaRemove.title.string="REMOVE BOTS";ovaRemove.title.style=UI_CENTER;ovaRemove.title.color=color_white;
    Menu_AddItem(&ovaRemove.menu,&ovaRemove.title);
    for(i=0;i<OVA_REMOVE_ROWS;i++) {
        item=&ovaRemove.rows[i];item->generic.type=MTYPE_PTEXT;item->generic.id=i;
        item->generic.x=OVA_UI_LEFT+10;item->generic.y=116+i*34;item->generic.flags=QMF_PULSEIFFOCUS;
        item->generic.left=OVA_UI_LEFT;item->generic.right=OVA_UI_RIGHT;item->generic.top=item->generic.y-5;item->generic.bottom=item->generic.y+28;
        item->generic.callback=OVA_RemoveBotRowEvent;item->generic.ownerdraw=OVA_RemoveBotRowDraw;
        item->string=ovaRemove.binding[i].first;item->style=UI_LEFT|UI_SMALLFONT;item->color=color_white;Menu_AddItem(&ovaRemove.menu,item);
    }
    for(i=0;i<4;i++) {
        item=i==0?&ovaRemove.back:i==1?&ovaRemove.remove:i==2?&ovaRemove.previous:&ovaRemove.next;
        item->generic.type=MTYPE_PTEXT;item->generic.flags=QMF_PULSEIFFOCUS;item->generic.x=320;item->generic.y=OVA_UI_ACTION_Y;
        item->generic.callback=i==0?OVA_RemoveBotBack:i==1?OVA_RemoveBotEvent:OVA_RemoveBotPage;
        item->string=i==0?"BACK":i==1?"REMOVE BOT":i==2?"<":">";item->style=UI_CENTER|UI_SMALLFONT;item->color=color_white;Menu_AddItem(&ovaRemove.menu,item);
    }
    OVA_RemoveBotsRefresh(qtrue);UI_PushMenu(&ovaRemove.menu);
}
