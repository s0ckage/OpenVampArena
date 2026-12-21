/* UI-lifetime cache, invalidated with the VM on renderer/provider restart.
 * Page callbacks only request handles. Registration is bounded to one requested
 * thumbnail after menu drawing, so one page never decodes eight HD images. */
static struct {
    char path[MAX_QPATH+16];qhandle_t shader;int requested, remoteAt;qboolean ready, remote;
} ovaMapPreviews[MAX_ARENAS];
static int ovaMapPreviewCount,ovaMapPreviewNext,ovaMapUnknown,ovaMapPending;
static qboolean ovaMapUnknownPrepared;
static qboolean ovaMapPreviewOnline;
qhandle_t UI_MapPreview(const char *path) {
    int i;
    uiClientState_t client;
    qboolean online;
    trap_GetClientState(&client);
    online=client.connState==CA_ACTIVE;
    if (online!=ovaMapPreviewOnline) {
        ovaMapPreviewOnline=online;
        ovaMapPreviewCount=ovaMapPreviewNext=ovaMapPending=0;
    }
    for(i=0;i<ovaMapPreviewCount;i++)if(!Q_stricmp(ovaMapPreviews[i].path,path)) {
        ovaMapPreviews[i].requested=uis.realtime;
        return ovaMapPreviews[i].shader;
    }
    i=ovaMapPreviewNext;
    if(ovaMapPreviewCount==MAX_ARENAS && !ovaMapPreviews[i].ready)ovaMapPending--;
    Q_strncpyz(ovaMapPreviews[i].path,path,sizeof(ovaMapPreviews[i].path));
    ovaMapPreviews[i].shader=ovaMapUnknown;ovaMapPreviews[i].requested=uis.realtime;
    ovaMapPreviews[i].ready=qfalse;ovaMapPreviews[i].remote=qfalse;ovaMapPreviews[i].remoteAt=-6000;ovaMapPending++;
    if(ovaMapPreviewCount<MAX_ARENAS)ovaMapPreviewCount++;
    ovaMapPreviewNext=(i+1)%MAX_ARENAS;
    return ovaMapUnknown;
}
static qboolean UI_RequestMapPreview(const char *path) {
    const char *leaf, *p;
    uiClientState_t client;
    if (Q_stricmpn(path,"levelshots/",11)) return qfalse;
    leaf=path+11;
    if (!*leaf || strlen(leaf)>=32) return qfalse;
    for (p=leaf;*p;p++)
        if (!((*p>='a' && *p<='z') || (*p>='A' && *p<='Z') ||
              (*p>='0' && *p<='9') || *p=='_' || *p=='-' || *p=='+')) return qfalse;
    trap_GetClientState(&client);
    if (client.connState != CA_ACTIVE) return qfalse;
    trap_Cmd_ExecuteText(EXEC_APPEND,va("ova_votepreview %s\n",leaf));
    return qtrue;
}

static void UI_MapPreviewFromServer(void) {
    int i, queried = 0;
    char ready[MAX_STRING_CHARS], base[MAX_QPATH];
    for (i=0;i<ovaMapPreviewCount;i++) {
        char token[36], image[MAX_QPATH];
        const char *leaf, *match;
        if (!ovaMapPreviews[i].remote || uis.realtime-ovaMapPreviews[i].requested>=250) continue;
        if (!queried) {
            ready[0]=' ';
            trap_Cvar_VariableStringBuffer("cl_ovaVotePreviewReady",ready+1,sizeof(ready)-1);
            trap_Cvar_VariableStringBuffer("cl_ovaVotePreviewBase",base,sizeof(base));
            queried=1;
        }
        leaf=ovaMapPreviews[i].path+11;
        Com_sprintf(token,sizeof(token)," %s ",leaf);Q_strlwr(token);
        if (!Q_stricmpn(base,"levelshots/ova-net/",sizeof("levelshots/ova-net/")-1)) {
            match=strstr(ready,token);
            if (match) {
                Com_sprintf(image,sizeof(image),"%s%s.jpg",base,leaf);
                Q_strlwr(image);
                ovaMapPreviews[i].shader=trap_R_RegisterShaderNoMip(image);
                if (!ovaMapPreviews[i].shader) ovaMapPreviews[i].shader=ovaMapUnknown;
                ovaMapPreviews[i].remote=qfalse;
                return;
            }
        }
        if (uis.realtime-ovaMapPreviews[i].remoteAt>=4000) {
            ovaMapPreviews[i].remoteAt=uis.realtime;
            if (!UI_RequestMapPreview(ovaMapPreviews[i].path)) ovaMapPreviews[i].remote=qfalse;
            return;
        }
    }
}

static void UI_MapPreviewPump(void) {
    int i,best=-1;char compact[MAX_QPATH+16];qhandle_t shader=0;
    UI_MapPreviewFromServer();
    if(!ovaMapPending)return;
    for(i=0;i<ovaMapPreviewCount;i++)if(!ovaMapPreviews[i].ready &&
        uis.realtime-ovaMapPreviews[i].requested<250 &&
        (best<0 || ovaMapPreviews[i].requested>ovaMapPreviews[best].requested))best=i;
    if(best<0)return; /* No I/O for invisible, abandoned pages. */
    if(!Q_stricmpn(ovaMapPreviews[best].path,"levelshots/",11)) {
        Com_sprintf(compact,sizeof(compact),"levelshots/ova/%s",ovaMapPreviews[best].path+11);
        shader=trap_R_RegisterShaderNoMip(compact);
    }
    if(!shader)shader=trap_R_RegisterShaderNoMip(ovaMapPreviews[best].path);
    if (!shader) {
        ovaMapPreviews[best].remote=UI_RequestMapPreview(ovaMapPreviews[best].path);
        ovaMapPreviews[best].remoteAt=uis.realtime;
    }
    ovaMapPreviews[best].shader=shader?shader:ovaMapUnknown;
    ovaMapPreviews[best].ready=qtrue;ovaMapPending--;
}
static void UI_MapPrecache(void) {
    if(!ovaMapUnknownPrepared) {
        ovaMapUnknown=trap_R_RegisterShaderNoMip("menu/art/unknownmap");
        ovaMapUnknownPrepared=qtrue;
    }
}
void UI_DrawGeneratorCard(float x,float y,float width,float height,const char *label) {
    UI_FillRect(x+2,y+2,width-4,height-4,color_black);
    UI_OVADisplayString(x+width*.5f,y+height*.15f,"?",color_white,34,width-8,1);
    {
        float textWidth=UI_OVASizedLabelWidth(label,10);
        if(textWidth>width-8)textWidth=width-8;
        UI_OVADrawSizedLabel((int)(x+(width-textWidth)*.5f),(int)(y+height*.72f),label,textWidth,10,color_white);
    }
}

int UI_MapPreviewNeighbor(int top,int visible,int total,int *step) {
    int candidate;
    if (*step>=4) return -1;
    while (*step<4) {
        int offset=(*step)++;
        candidate=offset&1 ? top-1-offset/2 : top+visible+offset/2;
        if(candidate>=0 && candidate<total)return candidate;
    }
    return -1;
}
