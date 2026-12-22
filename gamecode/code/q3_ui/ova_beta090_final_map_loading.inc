/* Shared connection UI / CGAME presentation. The two VMs keep independent
 * state and use their existing original-atlas text draw paths. */
#define OVA_FinalUIFit OVA_FinalMapFit
#include "ova_beta090_final_ui_geometry.h"
#ifdef OVA_FINAL_CGAME
#define OVA_CONFIG cgs.glconfig
#define OVA_WHITE cgs.media.whiteShader
int CG_OVAFontAdvance(int code);
#define OVA_LOAD_ADVANCE CG_OVAFontAdvance
static void OVA_LoadText(float x,float y,const char *text,float cap,float width,float *color) {
    float px=640*x/OVA_CONFIG.vidWidth,py=480*y/OVA_CONFIG.vidHeight;
    float h=480*cap/OVA_CONFIG.vidHeight;
    float cell=MIN(CG_HeightToWidth(h*.66f),640*width/OVA_CONFIG.vidWidth/MAX(1,CG_UnicodeStrlen(text)));
    CG_DrawNotice(px,py-h*.15f,text,color,qfalse,qtrue,cell,h*1.3f,0);
}
#else
#define OVA_CONFIG uis.glconfig
#define OVA_WHITE uis.whiteShader
int UI_OVAFontAdvance(int code);
#define OVA_LOAD_ADVANCE UI_OVAFontAdvance
static void OVA_LoadText(float x,float y,const char *text,float cap,float width,float *color) {
    float px=x/uis.xscale,py=y/uis.yscale,h=cap/uis.yscale;
    /* UI_AdjustFrom640 includes the existing widescreen bias. */
    px-=uis.bias/uis.xscale;
    if(!UI_OVADisplayString(px,py,text,color,h,width/uis.xscale,0)) {
        /* The fixed-cell small-font style expands text when the proportional
         * atlas declines small cap heights. Keep compact status lines small. */
        if (h < 11)
            UI_DrawSmallText(px,py,text,color);
        else
            UI_DrawString(px,py,text,UI_SMALLFONT,color);
    }
}
#endif
static const char *OVA_LoadMode(const char *info,const char *systemInfo) {
    int type=atoi(Info_ValueForKey(info,"g_gametype"));
    if(!*Info_ValueForKey(info,"g_gametype"))return "";
    switch(type) {
    case GT_ELIMINATION:
        if(!Q_stricmp(Info_ValueForKey(info,"ova_ruleProfile"),"CLASSIC"))
            return "CLASSIC ELIMINATION";
        if(!Q_stricmp(Info_ValueForKey(info,"ova_ruleProfile"),"VAMP"))
            return "VAMP ELIMINATION";
        if(!Q_stricmp(Info_ValueForKey(systemInfo,"g_gameplayProfile"),"QL_VANILLA"))
            return "CLASSIC ELIMINATION";
        return "VAMP ELIMINATION";
    case GT_RACE:return "RACE ARENA";
    case GT_FFA:return "FREE FOR ALL";
    case GT_TOURNAMENT:return "TOURNAMENT";
    case GT_SINGLE_PLAYER:return "SINGLE PLAYER";
    case GT_TEAM:return "TEAM DEATHMATCH";
    case GT_CTF:return "CAPTURE THE FLAG";
    case GT_1FCTF:return "ONE FLAG CTF";
    case GT_OBELISK:return "OVERLOAD";
    case GT_HARVESTER:return "HARVESTER";
    case GT_CTF_ELIMINATION:return "CTF ELIMINATION";
    case GT_LMS:return "LAST MAN STANDING";
    case GT_DOUBLE_D:return "DOUBLE DOMINATION";
    case GT_DOMINATION:return "DOMINATION";
    case GT_TREASURE_HUNTER:return "TREASURE HUNTER";
#ifdef WITH_MULTITOURNAMENT
    case GT_MULTITOURNAMENT:return "MULTITOURNAMENT";
#endif
    default:return "MAP LOADING";
    }
}
/* Full legal map basename (MAX_QPATH) without ellipsis. Measure with the same
 * original atlas. Multibyte units stay intact; summing their byte-cell costs
 * is conservative for this font, and cannot split a UTF8 continuation byte. */
static void OVA_LoadMapName(float x,float y,const char *name,float cap,float width,float *color) {
    char line[MAX_QPATH];const unsigned char *s=(const unsigned char *)name;
    int used=0,bytes,i;float advance=0,cost;
    if(!*s)return; /* No placeholder connection label while awaiting map metadata. */
    while(*s) {
        bytes=1;while(s[bytes] && (s[bytes]&192)==128)bytes++;
        cost=0;
        for(i=0;i<bytes;i++)cost+=OVA_LOAD_ADVANCE(s[i])*cap/700.0f;
        if(used && advance+cost>width) {
            line[used]=0;OVA_LoadText(x,y,line,cap,width,color);
            y+=cap*(46.0f/36);used=0;advance=0;
        }
        if(used+bytes>=sizeof(line))break; /* info map basenames are bounded */
        for(i=0;i<bytes;i++)line[used++]=*s++;
        advance+=cost;
    }
    line[used]=0;
    if(used)OVA_LoadText(x,y,line,cap,width,color);
}
/* Independent VM handles share the renderer's existing material cache. This
 * screen is only drawn while connecting/loading, never in a combat frame. */
static qhandle_t ovaMapLoadingLogo;
static qboolean ovaMapLoadingLogoPrepared;
static void OVA_DrawFinalMapLoading(const char *info,const char *systemInfo) {
    float rect[4],x,y,w,h,cap,mapWidth;char map[MAX_QPATH];
    vec4_t black={0,0,0,1},ink={.957f,.957f,.949f,1},muted={.714f,.714f,.737f,1};
    OVA_FinalUIFit(OVA_CONFIG.vidWidth,OVA_CONFIG.vidHeight,rect);
    trap_R_SetColor(black);
    trap_R_DrawStretchPic(0,0,OVA_CONFIG.vidWidth,OVA_CONFIG.vidHeight,0,0,0,0,OVA_WHITE);
    trap_R_SetColor(NULL);
    /* The former background contained the wordmark. Keep only the existing
     * identity image; no terrain/background texture is restored. */
    if(!ovaMapLoadingLogoPrepared) {
        ovaMapLoadingLogo=trap_R_RegisterShaderNoMip("gfx/openvamparena/ui/final/header-logo");
        ovaMapLoadingLogoPrepared=qtrue; /* Missing asset is not retried per draw. */
    }
    if(ovaMapLoadingLogo) {
        w=rect[2]*.674f;h=w*(318.0f/2098.0f);
        trap_R_DrawStretchPic(rect[0]+(rect[2]-w)*.5f,rect[1]+rect[3]*.21f,
            w,h,0,0,1,1,ovaMapLoadingLogo);
    }
    x=rect[0]+rect[2]*(170.0f/2048);w=rect[2]*(1707.0f/2048);
    OVA_LoadText(x,rect[1]+rect[3]*(878.0f/1152),OVA_LoadMode(info,systemInfo),
        rect[3]*(42.0f/1152),w,ink);
    Q_strncpyz(map,Info_ValueForKey(info,"mapname"),sizeof(map));
    cap=rect[3]*(36.0f/1152);mapWidth=rect[2]*(1450.0f/2048);
    y=rect[1]+rect[3]*((strlen(map)>36?930.0f:945.0f)/1152);
    OVA_LoadMapName(x,y,map,cap,mapWidth,muted);
}

#ifdef OVA_FINAL_CGAME
#define OVA_LOAD_BAR_SCOPE static
#define OVA_LOAD_BAR_NAME OVA_DrawLoadBar
#include "ova_load_bar.inc"
#else
#define OVA_DrawLoadBar UI_OVADrawLoadBar
#endif

static void OVA_DrawLoadStatus(const char *text, float progress) {
    float rect[4], x, y, w, h;
    vec4_t ink = {.957f,.957f,.949f,1};

    OVA_FinalUIFit(OVA_CONFIG.vidWidth, OVA_CONFIG.vidHeight, rect);
    x = rect[0] + rect[2] * (170.0f / 2048);
    w = rect[2] * (1707.0f / 2048);
    if (text) {
        OVA_LoadText(x, rect[1] + rect[3] * (780.0f / 1152),
                     text, rect[3] * (36.0f / 1152), w, ink);
    }

    y = rect[1] + rect[3] * (1021.0f / 1152);
    h = rect[3] * (11.0f / 1152);
    OVA_DrawLoadBar(x, y, w, h, progress, OVA_WHITE);
}
#ifndef OVA_FINAL_CGAME
static void OVA_DrawDownloadText(const char *status, const char *detail) {
    float rect[4], x, width;
    vec4_t ink = {.957f,.957f,.949f,1}, muted = {.714f,.714f,.737f,1};

    OVA_FinalUIFit(OVA_CONFIG.vidWidth, OVA_CONFIG.vidHeight, rect);
    x = rect[0] + rect[2] * (170.0f / 2048);
    width = rect[2] * (1707.0f / 2048);

    /* Keep transfer text together below the bar and clear of long map names. */
    OVA_LoadText(x, rect[1] + rect[3] * (1055.0f / 1152),
                 status, rect[3] * (29.0f / 1152), width, ink);
    OVA_LoadText(x, rect[1] + rect[3] * (1101.0f / 1152),
                 detail, rect[3] * (23.0f / 1152), width, muted);
}
#endif
#undef OVA_CONFIG
#undef OVA_WHITE
#undef OVA_LOAD_ADVANCE
#ifndef OVA_FINAL_CGAME
#undef OVA_DrawLoadBar
#endif
#undef OVA_FinalUIFit
