#include "../qcommon/ova_name_style.h"
/* getstatus runs only while the pointer rests on a visible row. */
static struct {
    char address[MAX_ADDRESSLENGTH],names[MAX_CLIENTS][OVA_NAME_PLAIN_CAPACITY];
    int team[MAX_CLIENTS],count,entered,nextPoll,updated,page;
    qboolean ready,requested;
} ovaHover;
static void OVA_HoverClear(void) {
    if(ovaHover.requested)trap_LAN_ServerStatus(va("roster@%s",ovaHover.address),NULL,0);
    memset(&ovaHover,0,sizeof(ovaHover));
}
static void OVA_HoverParse(char *response) {
    char *rows,*start,*end,*tail;
    int idx=0;
    rows=strstr(response,"\\\\");
    ovaHover.count=0;
    if(!rows)return;
    *rows=0;rows+=2;
    while(*rows && idx<MAX_CLIENTS) {
        tail=strchr(rows,'\\');if(tail)*tail=0;
        start=strchr(rows,'"');end=rows+strlen(rows);while(end>rows && end[-1]!='"')end--;if(end>rows)end--;
        if(start && end>start){
            char clean[OVA_NAME_PLAIN_CAPACITY];int team=4;
            if(end[1]==' ' && end[2]>='0' && end[2]<='3' && !end[3])team=end[2]-'0';
            *end=0;OVA_PlainPlayerName(clean,sizeof(clean),start+1);
            Q_strncpyz(ovaHover.names[ovaHover.count],clean,sizeof(ovaHover.names[0]));
            ovaHover.team[ovaHover.count++]=team;
        }
        idx++;if(!tail)break;rows=tail+1;
    }
}
static void OVA_BrowserHover(menulist_s *list) {
    static const char *teams[]={"FFA","RED","BLUE","SPEC","PLAYER"};
    static char response[8192];
    int i,index,shown=0,group,slot,now=uis.realtime;
    float left,top,width=276,height;
    servernode_t *server=NULL;
    vec4_t panel={.065f,.065f,.075f,1},stripe={.49f,.025f,.10f,1};
    if(uis.cursorx>=OVA_UI_LEFT && uis.cursorx<OVA_UI_RIGHT-12 && uis.cursory>=list->generic.y && uis.cursory<list->generic.bottom) {
        index=list->top+(uis.cursory-list->generic.y)/OVA_BROWSER_ROW_HEIGHT;
        if(index>=0 && index<list->numitems)server=g_arenaservers.table[index].servernode;
    }
    if(!server) {if(ovaHover.address[0])OVA_HoverClear();return;}
    if(Q_stricmp(server->adrstr,ovaHover.address)) {
        OVA_HoverClear();Q_strncpyz(ovaHover.address,server->adrstr,sizeof(ovaHover.address));ovaHover.entered=now;
    }
    if(now-ovaHover.entered<180)return;
    if(ovaHover.ready && now-ovaHover.updated>=10000) {
        trap_LAN_ServerStatus(va("roster@%s",ovaHover.address),NULL,0);ovaHover.ready=qfalse;ovaHover.entered=now-180;
    }
    if(!ovaHover.ready && now-ovaHover.entered<3000 && now>=ovaHover.nextPoll){
        ovaHover.nextPoll=now+125;ovaHover.requested=qtrue;
        if(trap_LAN_ServerStatus(va("roster@%s",ovaHover.address),response,sizeof(response))) {
            OVA_HoverParse(response);ovaHover.ready=qtrue;ovaHover.updated=now;
            if(ovaHover.page*12>=ovaHover.count)ovaHover.page=0;
        }
    }
    height=52+(ovaHover.ready && ovaHover.count?(ovaHover.count<12?ovaHover.count:12)*12:14)+(ovaHover.count>12?14:0);
    left=uis.cursorx<320?Com_Clamp(OVA_UI_LEFT,OVA_UI_RIGHT-width,uis.cursorx+12):Com_Clamp(OVA_UI_LEFT,OVA_UI_RIGHT-width,uis.cursorx-width-12);
    top=Com_Clamp(102,409-height,uis.cursory-10);
    UI_FillRect(left,top,width,height,panel);UI_FillRect(left,top,width,19,stripe);
    OVA_BrowserText(left+8,top+3,server->hostname,12,width-16,color_white);
    OVA_BrowserText(left+8,top+23,va("%s   %d / %d players   %d ms",server->mapname,server->numclients,server->maxclients,server->pingtime),11,width-16,color_white);
    if(!ovaHover.ready || !ovaHover.count) {
        OVA_BrowserText(left+8,top+43,ovaHover.ready?"No players online":now-ovaHover.entered>=3000?"Player list unavailable":"Loading players...",11,width-16,color_white);
        return;
    }
    slot=0;
    for(group=0;group<=4;group++)for(i=0;i<ovaHover.count;i++){
        if(ovaHover.team[i]!=group)continue;
        if(slot++<ovaHover.page*12 || shown==12)continue;
        OVA_BrowserText(left+8,top+43+shown*12,teams[group],10,52,text_color_normal);
        UI_OVADrawNameLine(UI_OVANameFont(),ovaHover.names[i],left+64,top+43+shown*12,width-72,7,11,qfalse,qfalse);shown++;
    }
    if(ovaHover.count>12)OVA_BrowserText(left+8,top+height-15,va("Page %d / %d   Left / Right",ovaHover.page+1,(ovaHover.count+11)/12),10,width-16,text_color_normal);
}
