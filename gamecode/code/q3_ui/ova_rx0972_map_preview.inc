/* One bounded, local-only cache per renderer VM. A card resolves on first
 * use. Preload one compact thumbnail per menu frame, never during play. */
#define OVA_SHOT_BUCKETS (2*MAX_ARENAS)
static struct {
    char path[MAX_QPATH+16];
    qhandle_t shader;
} ovaShots[OVA_SHOT_BUCKETS];
static int ovaShotLoads;
static qboolean ovaGridDrawing;
static qboolean ovaShotOnline;
static qhandle_t ovaMapUnknown;

static void UI_MapPrecache(void) {
    if (!ovaMapUnknown) ovaMapUnknown=trap_R_RegisterShaderNoMip("menu/art/unknownmap");
}

qhandle_t UI_MapPreview(const char *path) {
    unsigned key=0;
    const char *p;
    int i;
    char compact[MAX_QPATH+16];
    qhandle_t shot;
    if (!path || Q_stricmpn(path,"levelshots/",11) || !path[11] ||
        strlen(path)>=sizeof(ovaShots[0].path)-4) return ovaMapUnknown;
    for(p=path+11;*p;p++) {
        if (*p=='/' || *p=='\\' || *p==':' || (*p=='.' && p[1]=='.')) return ovaMapUnknown;
        key=(key*33u+(unsigned)(*p|32))&(OVA_SHOT_BUCKETS-1);
    }
    for(i=0;i<OVA_SHOT_BUCKETS;i++) {
        if(!ovaShots[key].path[0])break;
        if(!Q_stricmp(ovaShots[key].path,path)) {
            if(ovaShots[key].shader)return ovaShots[key].shader;
            break;
        }
        key=(key+1)&(OVA_SHOT_BUCKETS-1);
    }
    /* Always serve cached cards. Defer cold loads beyond the frame budget. */
    if(ovaGridDrawing && ovaShotLoads>=1)return 0;
    ovaShotLoads++;
    Com_sprintf(compact,sizeof(compact),"levelshots/ova/%s",path+11);
    shot=trap_R_RegisterShaderNoMip(compact);
    if(!shot) {
        Com_sprintf(compact,sizeof(compact),"levelshots/preview/%s",path+11);
        shot=trap_R_RegisterShaderNoMip(compact);
    }
    if(!shot)shot=trap_R_RegisterShaderNoMip(path);
    if(!shot && !Q_stricmp(path+11,"bug67_slick"))shot=trap_R_RegisterShaderNoMip("levelshots/ova/bug67");
    Q_strncpyz(ovaShots[key].path,path,sizeof(ovaShots[key].path));
    ovaShots[key].shader=shot ? shot : ovaMapUnknown;
    return ovaShots[key].shader;
}

qboolean UI_MapGridCanPrefetch(void) {return !ovaShotLoads && !ovaShotOnline;}
void UI_DrawMapGrid(menuframework_s *menu) {
    ovaGridDrawing=qtrue;
    Menu_Draw(menu);
    ovaGridDrawing=qfalse;
}
/* Demand-driven. Only active grids request neighbours, never other menus. */
static void UI_MapPreviewBegin(void) {
    uiClientState_t state;
    int i;
    ovaShotLoads=0;
    trap_GetClientState(&state);
    if(ovaShotOnline==(state.connState==CA_ACTIVE))return;
    ovaShotOnline=state.connState==CA_ACTIVE;
    for(i=0;i<OVA_SHOT_BUCKETS;i++)
        if(ovaShots[i].shader==ovaMapUnknown)ovaShots[i].shader=0;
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
