/* HUD presentation settings. Existing visibility cvars are still evaluated by
 * their draw functions. Profile data is decoded only on init or explicit load. */
#include "cg_local.h"
#include "../client/keycodes.h"

#define HUD_PROFILES 4
/* The first 16 slots retain their original IDs. v2 had a retired score slot. */
#define HUD_LEGACY_COUNT OVA_HUD_CROSSHAIR
#define HUD_EDITABLE_COUNT OVA_HUD_COUNT
#define HUD_LEGACY_RECORD_SIZE 9
#define HUD_RECORD_SIZE 15
#define HUD_WIRE_SIZE (2 + HUD_RECORD_SIZE * HUD_LEGACY_COUNT + 1)
#define HUD_DEFAULT_RGB 0xffffff
#define HUD_MAX_OPACITY 7
#define HUD_VISIBLE_BIT 8
#define HUD_PREVIEW_X 128
#define HUD_PREVIEW_Y 77
#define HUD_PREVIEW_SCALE .60f
#define HUD_PREVIEW_MAP "maps/ova_hud_preview.bsp"

enum {
    HUD_FIELD_NONE, HUD_FIELD_X, HUD_FIELD_Y, HUD_FIELD_SIZE, HUD_FIELD_OPACITY,
    HUD_FIELD_TINT, HUD_FIELD_LOW, HUD_FIELD_MEDIUM, HUD_FIELD_LOW_COLOR,
    HUD_FIELD_MEDIUM_COLOR, HUD_FIELD_HIGH_COLOR
};

static const struct {
    const char *name;
    int x, y, width, height;
    qboolean centered;
} hudElements[HUD_EDITABLE_COUNT] = {
    { "Health", 398, 458, 72, 42, qtrue },
    { "Ammo", 250, 459, 59, 37, qtrue },
    { "Portrait", 320, 453, 45, 45, qfalse },
    { "Vs", 320, 19, 25, 16, qtrue },
    { "Round timer", 320, 44, 56, 15, qtrue },
    { "Team scores", 320, 15, 120, 16, qtrue },
    { "Race times", 320, 30, 146, 42, qtrue },
    { "Speedometer", 320, 311, 100, 27, qtrue },
    { "FPS", 601, 13, 72, 24, qfalse },
    { "Netgraph", 614, 450, 48, 48, qfalse },
    { "Flag carrier", 320, 46, 88, 75, qfalse },
    { "Killfeed", 104, 30, 188, 46, qfalse },
    { "Chat", 156, 390, 302, 74, qfalse },
    { "Spectator name", 320, 124, 194, 20, qfalse },
    { "Voting", 136, 109, 248, 50, qfalse },
    { "Round notices", 320, 87, 178, 34, qtrue },
    { "Crosshair", 320, 240, 40, 40, qtrue },
    { "Reload and empty", 320, 305, 104, 62, qtrue },
    { "Target name", 320, 286, 152, 22, qtrue },
    { "Awards", 320, 102, 146, 38, qtrue },
    { "Accuracy window", 553, 240, 154, 180, qfalse },
    { "Incoming damage", 16, 240, 32, 126, qfalse },
    { "Armor", 474, 458, 72, 42, qtrue },
    { "Alive left", 283, 19, 46, 26, qtrue },
    { "Alive right", 357, 19, 46, 26, qtrue },
    { "Damage popup", 375, 427, 46, 20, qtrue },
    { "Heal popup", 425, 427, 46, 20, qtrue },
};

typedef struct {
    int dx, dy, percent, rgb, opacity, align;
    qboolean visible;
} hudPlacement_t;

/* Saved and draft offsets are viewport independent. Only hudView is clipped. */
static hudPlacement_t hudLayout[OVA_HUD_COUNT], hudDraft[OVA_HUD_COUNT], hudView[OVA_HUD_COUNT];
static hudPlacement_t hudOtherDraft[OVA_HUD_COUNT];
static int hudLegacySlot, hudSelection, hudPreset[2];
static qboolean hudCanMeasure;
static vec4_t hudSampleBounds[OVA_HUD_COUNT];
static qboolean hudEditing, hudDragging, hudTransform, hudTintActive;
static qboolean hudPreviewDrawing, hudRacePage, hudPreviewRoom;
static int hudField;
static vec4_t hudTint;
static char hudColorText[7];
typedef struct { int rgb[3], low, medium; qboolean enabled; } hudHealth_t;
static const hudHealth_t hudHealthDefault={{0xff3434,0xffdf42,0x71ed76},20,50,qfalse};
static hudHealth_t hudHealth, hudHealthDraft, hudOtherHealth;
static int hudHealthBand = -1;
static vmCvar_t hudEditOnStart;

void trap_R_SetColorRaw(const float *rgba);
qboolean trap_OVA_GetEngineValue(char *value, int valueSize, const char *key);

void trap_R_SetColor(const float *rgba) {
    vec4_t tinted;
    int i;
    if (!hudTintActive) {
        trap_R_SetColorRaw(rgba);
        return;
    }
    for (i = 0; i < 4; i++) tinted[i] = (rgba ? rgba[i] : 1.0f) * hudTint[i];
    trap_R_SetColorRaw(tinted);
}
static float hudCursorX, hudCursorY, hudDragX, hudDragY;

static void Hud_Default(hudPlacement_t *layout) {
    int i;
    for (i = 0; i < OVA_HUD_COUNT; i++) {
        layout[i].dx = layout[i].dy = 0;
        layout[i].percent = 100;
        layout[i].align = 0;
        layout[i].rgb = HUD_DEFAULT_RGB;
        layout[i].opacity = HUD_MAX_OPACITY;
        layout[i].visible = qtrue;
    }
}

static const char *Hud_ProfileCvar(int slot) {
    static const char *const names[HUD_PROFILES] = {
        "cg_hudLayout1", "cg_hudLayout2", "cg_hudLayout3", "cg_hudLayout4"
    };
    return names[slot];
}

static const char *Hud_ExtraCvar(int slot) { return va("cg_hudExtra%d",slot+1); }
static const char *Hud_HealthCvar(int slot) { return va("cg_hudHealth%d",slot+1); }
static const char *Hud_ModeCvar(qboolean race, const char *part) {
    return va("cg_hud%s%s", race ? "Race" : "Match", part);
}

static int Hud_HexRead(const char *str, int digits) {
    int value = 0, i;
    for (i = 0; i < digits; i++) {
        int c = str[i], digit;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return -1;
        value = 16 * value + digit;
    }
    return value;
}

static void Hud_HexWrite(char *out, int value, int digits) {
    static const char alphabet[] = "0123456789abcdef";
    while (digits > 0) {
        out[--digits] = alphabet[value & 15];
        value >>= 4;
    }
}

static qboolean Hud_Decode(const char *text, hudPlacement_t *layout, int capacity, qboolean extras) {
    hudPlacement_t parsed[HUD_LEGACY_COUNT+1];
    int i, count, recordSize;
    qboolean legacy;
    if (text[0] != 'v' || text[1] < '1' || text[1] > '4' || (extras && text[1]<'3')) return qfalse;
    legacy = text[1]<'3';
    count = text[1]=='2' ? capacity+1 : capacity;
    recordSize = legacy ? HUD_LEGACY_RECORD_SIZE : HUD_RECORD_SIZE;
    if (strlen(text) != 2 + recordSize * count) return qfalse;
    memcpy(parsed,layout,capacity*sizeof(*layout));
    memset(parsed+capacity,0,sizeof(*parsed));
    {
    const qboolean aligned = text[1]=='4';
    text += 2;
    for (i = 0; i < count; i++, text += recordSize) {
        int x = Hud_HexRead(text, 3), y = Hud_HexRead(text + 3, 3);
        int percent = Hud_HexRead(text + 6, 2), flags = Hud_HexRead(text + 8, 1);
        if (aligned) {
            if (x<0)return qfalse;
            if(y<0)return qfalse;
            parsed[i].align=(x>>11)|((y>>10)<<1);
            x&=2047;
            y&=1023;
            if(parsed[i].align>3)return qfalse;
        }
        if (x < 0 || x > 1280 || y < 0 || y > 960 || percent < 50 || percent > 200 ||
            flags < 0 || (legacy && flags > 1)) return qfalse;
        parsed[i].dx = x - 640;
        parsed[i].dy = y - 480;
        parsed[i].percent = percent;
        parsed[i].visible = legacy ? flags != 0 : (flags & HUD_VISIBLE_BIT) != 0;
        if (!legacy) {
            parsed[i].opacity = flags & HUD_MAX_OPACITY;
            parsed[i].rgb = Hud_HexRead(text + 9, 6);
            if (parsed[i].rgb < 0) return qfalse;
        }
    }
    }
    memcpy(layout, parsed, capacity*sizeof(*layout));
    return qtrue;
}

static void Hud_ProjectLayout(const hudPlacement_t *layout);

static void Hud_Load(qboolean race, hudPlacement_t *layout, hudHealth_t *health) {
    char text[MAX_CVAR_VALUE_STRING];
    int low,medium,rgb[3],i;
    qboolean legacy;
    Hud_Default(layout);
    *health=hudHealthDefault;
    trap_Cvar_VariableStringBuffer(Hud_ModeCvar(race, "Layout"), text, sizeof(text));
    legacy = !*text;
    if (legacy) trap_Cvar_VariableStringBuffer(Hud_ProfileCvar(hudLegacySlot), text, sizeof(text));
    if (*text && !Hud_Decode(text,layout,HUD_LEGACY_COUNT,qfalse))
        CG_Printf("HUD layout has invalid settings. Using default.\n");
    layout[OVA_HUD_ARMOR] = layout[OVA_HUD_HEALTH];
    trap_Cvar_VariableStringBuffer(legacy ? Hud_ExtraCvar(hudLegacySlot) : Hud_ModeCvar(race, "Extra"),text,sizeof(text));
    /* Older layouts positioned both popups with Health. Only inherit the
     * initial placement. The appended records override this independently. */
    for (i=OVA_HUD_HP_LOSS; i<=OVA_HUD_HP_GAIN; ++i) {
        layout[i].dx=layout[OVA_HUD_HEALTH].dx;
        layout[i].dy=layout[OVA_HUD_HEALTH].dy;
        layout[i].visible=layout[OVA_HUD_HEALTH].visible;
        layout[i].opacity=layout[OVA_HUD_HEALTH].opacity;
        layout[i].percent=layout[OVA_HUD_HEALTH].percent;
    }
    /* v4 extra records are append-only. Keep both separately placed
     * team counters when migrating the earlier nine-record block. */
    if (!*text || (!Hud_Decode(text,layout+HUD_LEGACY_COUNT,HUD_EDITABLE_COUNT-HUD_LEGACY_COUNT,qtrue) &&
                   !Hud_Decode(text,layout+HUD_LEGACY_COUNT,OVA_HUD_HP_LOSS-HUD_LEGACY_COUNT,qtrue))) {
        if (*text && !Hud_Decode(text,layout+HUD_LEGACY_COUNT,OVA_HUD_ALIVE_RED-HUD_LEGACY_COUNT,qtrue))
            Hud_Decode(text,layout+HUD_LEGACY_COUNT,OVA_HUD_ARMOR-HUD_LEGACY_COUNT,qtrue);
        layout[OVA_HUD_ALIVE_RED]=layout[OVA_HUD_ALIVE];
        layout[OVA_HUD_ALIVE_BLUE]=layout[OVA_HUD_ALIVE];
    }
    trap_Cvar_VariableStringBuffer(legacy ? Hud_HealthCvar(hudLegacySlot) : Hud_ModeCvar(race, "Health"),text,sizeof(text));
    if (strlen(text)!=23 || (text[0]!='0' && text[0]!='1')) return;
    low=Hud_HexRead(text+1,2);medium=Hud_HexRead(text+3,2);
    if (low<0 || medium<=low || medium>199) return;
    for (i=0;i<3;++i) {
        rgb[i]=Hud_HexRead(text+5+i*6,6);
        if (rgb[i]<0) return;
    }
    health->low=low;health->medium=medium;health->enabled=text[0]=='1';
    memcpy(health->rgb,rgb,sizeof(rgb));
}

static void Hud_SavePart(const char *cvar,const hudPlacement_t *layout,int start,int count) {
    char text[HUD_WIRE_SIZE], *record = text + 2;
    int i;
    text[0] = 'v';
    text[1] = '4';
    for (i = start; i < start+count; i++, record += HUD_RECORD_SIZE) {
        const hudPlacement_t *placement = &layout[i];
        Hud_HexWrite(record, (placement->dx + 640) | ((placement->align & 1) << 11), 3);
        Hud_HexWrite(record + 3, (placement->dy + 480) | ((placement->align >> 1) << 10), 3);
        Hud_HexWrite(record + 6, placement->percent, 2);
        Hud_HexWrite(record + 8, placement->opacity | (placement->visible ? HUD_VISIBLE_BIT : 0), 1);
        Hud_HexWrite(record + 9, placement->rgb, 6);
    }
    *record = '\0';
    trap_Cvar_Set(cvar,text);
}

static void Hud_SaveMode(qboolean race, const hudPlacement_t *layout, const hudHealth_t *health) {
    char value[24];
    Hud_SavePart(Hud_ModeCvar(race, "Layout"),layout,0,HUD_LEGACY_COUNT);
    Hud_SavePart(Hud_ModeCvar(race, "Extra"),layout,HUD_LEGACY_COUNT,HUD_EDITABLE_COUNT-HUD_LEGACY_COUNT);
    Com_sprintf(value,sizeof(value),"%d%02x%02x%06x%06x%06x",health->enabled,
        health->low,health->medium,health->rgb[0],health->rgb[1],health->rgb[2]);
    trap_Cvar_Set(Hud_ModeCvar(race, "Health"), value);
}

static void Hud_SaveChangedMode(qboolean race, const hudPlacement_t *layout, const hudHealth_t *health) {
    hudPlacement_t saved[HUD_EDITABLE_COUNT];
    hudHealth_t savedHealth;
    int i;
    char source[MAX_CVAR_VALUE_STRING];
    /* Migrate both pages on the first explicit save of a shared legacy
     * profile. Otherwise the untouched mode follows future profile changes. */
    trap_Cvar_VariableStringBuffer(Hud_ModeCvar(race,"Layout"),source,sizeof(source));
    if (!source[0]) {
        trap_Cvar_VariableStringBuffer(Hud_ProfileCvar(hudLegacySlot),source,sizeof(source));
        Hud_Default(saved);
        if (source[0] && Hud_Decode(source,saved,HUD_LEGACY_COUNT,qfalse)) {
            Hud_SaveMode(race,layout,health);
            return;
        }
    }
    Hud_Load(race, saved, &savedHealth);
    for (i = 0; i < HUD_EDITABLE_COUNT; i++) {
        const hudPlacement_t *a = &saved[i], *b = &layout[i];
        if (a->dx != b->dx || a->dy != b->dy || a->percent != b->percent || a->rgb != b->rgb ||
            a->opacity != b->opacity || a->align != b->align || a->visible != b->visible) break;
    }
    if (i != HUD_EDITABLE_COUNT || savedHealth.enabled != health->enabled ||
        savedHealth.low != health->low || savedHealth.medium != health->medium ||
        savedHealth.rgb[0] != health->rgb[0] || savedHealth.rgb[1] != health->rgb[1] ||
        savedHealth.rgb[2] != health->rgb[2]) Hud_SaveMode(race, layout, health);
}

#include "hud_live.inc"
static int livePage;
static qboolean hudGroup,hudSnap=qtrue;
static const int hudStats[]={OVA_HUD_HEALTH,OVA_HUD_ARMOR,OVA_HUD_AMMO,OVA_HUD_PORTRAIT};
static int hudOrder[4]={0,1,2,3},hudEditOrder[4];
static int Hud_StatSlot(int item){
    int i;
    for(i=0;i<4;i++)if(hudStats[hudEditOrder[i]]==item)return i;
    return -1;
}
int CG_HudStatAt(int i){return hudStats[hudOrder[i]];}
static void Hud_LoadOrder(void){
    char value[16];int i,bits=0;
    trap_Cvar_Register(NULL,"cg_hudStatOrder","0123",CVAR_ARCHIVE);
    trap_Cvar_VariableStringBuffer("cg_hudStatOrder",value,sizeof(value));
    if(strlen(value)!=4)return;
    for(i=0;i<4;i++){
        if(value[i]<'0'||value[i]>'3')return;
        bits|=1<<(value[i]-'0');
    }
    if(bits==15)for(i=0;i<4;i++)hudOrder[i]=value[i]-'0';
}
static void Hud_Layer(int delta){
    int i=Hud_StatSlot(hudSelection),j=i+delta,tmp;
    if(i<0||j<0||j>3)return;
    tmp=hudEditOrder[i];hudEditOrder[i]=hudEditOrder[j];hudEditOrder[j]=tmp;
}
static void Hud_Save(void) {
    Live_Snapshot();
    memcpy(hudOrder,hudEditOrder,sizeof(hudOrder));
    trap_Cvar_Set("cg_hudStatOrder",va("%d%d%d%d",hudOrder[0],hudOrder[1],hudOrder[2],hudOrder[3]));
    Hud_SaveChangedMode(hudRacePage, hudDraft, &hudHealthDraft);
    Hud_SaveChangedMode(!hudRacePage, hudOtherDraft, &hudOtherHealth);
    Hud_Load(cgs.gametype == GT_RACE,hudLayout,&hudHealth);
    trap_SendConsoleCommand("writeconfig q3config.cfg\n");
}

/* Only the VM sees the film overlay. Reload the live layout when the
 * preview ends, without changing the editor slot or writing any cvars. */
void CG_HudFilmLayout(void) {
    Hud_LoadOrder();
    Hud_Load(cgs.gametype == GT_RACE,hudLayout,&hudHealth);
    Hud_ProjectLayout(hudLayout);
}

void CG_HudInit(void) {
    char slot[16];
    int i;
    Hud_LoadOrder();
    trap_Cvar_Register(NULL, "cg_hudProfile", "1", CVAR_ARCHIVE);
    for (i = 0; i < HUD_PROFILES; i++) {
        trap_Cvar_Register(NULL,Hud_ProfileCvar(i),"",CVAR_ARCHIVE);
        trap_Cvar_Register(NULL,Hud_ExtraCvar(i),"",CVAR_ARCHIVE);
        trap_Cvar_Register(NULL,Hud_HealthCvar(i),"",CVAR_ARCHIVE);
    }
    trap_Cvar_Register(&hudEditOnStart,"cg_hudEditOnStart","0",CVAR_TEMP);
    trap_Cvar_VariableStringBuffer("cg_hudProfile", slot, sizeof(slot));
    hudLegacySlot = (int)Com_Clamp(1, HUD_PROFILES, atoi(slot)) - 1;
    for (i = 0; i < 2; i++) {
        trap_Cvar_Register(NULL,Hud_ModeCvar(i,"Layout"),"",CVAR_ARCHIVE);
        trap_Cvar_Register(NULL,Hud_ModeCvar(i,"Extra"),"",CVAR_ARCHIVE);
        trap_Cvar_Register(NULL,Hud_ModeCvar(i,"Health"),"",CVAR_ARCHIVE);
    }
    hudCanMeasure = trap_OVA_GetEngineValue(slot,sizeof(slot),"ova.cgame.hudBounds");
    memset(hudSampleBounds,0,sizeof(hudSampleBounds));
    Hud_Load(cgs.gametype == GT_RACE,hudLayout,&hudHealth);
    Hud_ProjectLayout(hudLayout);
    hudEditing = hudDragging = hudTransform = hudTintActive = qfalse;
    hudPreviewDrawing = qfalse;
    hudField = HUD_FIELD_NONE;
    hudPreviewRoom = qfalse;
}

static void Hud_RGB(int rgb, vec4_t color) {
    color[0]=((rgb>>16)&255)/255.0f;
    color[1]=((rgb>>8)&255)/255.0f;
    color[2]=(rgb&255)/255.0f;
}

void CG_HudHealthColor(int health, vec4_t color) {
    const hudHealth_t *settings=hudEditing ? &hudHealthDraft : &hudHealth;
    if (settings->enabled)
        Hud_RGB(settings->rgb[health<=settings->low ? 0 : health<=settings->medium ? 1 : 2],color);
}

static float Hud_AspectWidth(int element) {
    float aspect = cgs.screenYScale > 0 ? cgs.screenXScale / cgs.screenYScale : 1;
    return hudElements[element].centered && aspect > 4.0f / 3.0f ? (4.0f / 3.0f) / aspect : 1.0f;
}

static void Hud_Origin(int element, float *x, float *y) {
    *x = 320 + (hudElements[element].x - 320) * Hud_AspectWidth(element);
    *y = hudElements[element].y;
    if (element == OVA_HUD_FPS && cg_drawFPS.integer == 3) {
        *x = 601;
        *y = 463;
    }
    if (element == OVA_HUD_TARGET_NAME) *y = cg_crosshairNamesY.integer + 5;
    if (element == OVA_HUD_ACCURACY) *x = 640 - 85.5f * Hud_AspectWidth(OVA_HUD_HEALTH);
}

float CG_HudElementOpacity(int element) {
    return (30 + hudView[element].opacity * 10) / 100.0f;
}

/* Map-scoped hints only. Never serialize them into the player's profile. */
static hudPlacement_t hudServer[OVA_HUD_COUNT];
void CG_HudDefaults(int element,int dx,int dy,int percent){
    if((unsigned)element>=HUD_EDITABLE_COUNT)return;
    hudServer[element].dx=dx;hudServer[element].dy=dy;hudServer[element].percent=percent;
}
static const hudPlacement_t *Hud_Effective(int element,hudPlacement_t *copy){
    const hudPlacement_t *p=&hudView[element],*hint=&hudServer[element];
    if(!hint->percent || p->dx || p->dy || p->percent!=100 || hudEditing)return p;
    *copy=*p;
    copy->dx=hint->dx;copy->dy=hint->dy;copy->percent=hint->percent;
    return copy;
}
static float chatRight=636;
float CG_HudChatRight(void){return chatRight;}

qboolean CG_HudBegin(int element) {
    const hudPlacement_t *placement;
    hudPlacement_t effective;
    if ((unsigned)element >= HUD_EDITABLE_COUNT) return qfalse;
    placement = Hud_Effective(element,&effective);
    if (!placement->visible && !hudPreviewDrawing) return qfalse;
    if (element != OVA_HUD_PORTRAIT &&
        (placement->rgb != HUD_DEFAULT_RGB || placement->opacity != HUD_MAX_OPACITY)) {
        Hud_RGB(placement->rgb,hudTint);
        hudTint[3] = CG_HudElementOpacity(element);
        hudTintActive = qtrue;
        trap_R_SetColor(NULL);
    }
    if (hudPreviewDrawing && element==OVA_HUD_CROSSHAIR) {
        trap_OVA_HudTransform(HUD_PREVIEW_SCALE, HUD_PREVIEW_X * cgs.screenXScale, HUD_PREVIEW_Y * cgs.screenYScale);
        hudTransform=qtrue;
        return qtrue;
    }
    if (hudPreviewDrawing || placement->dx || placement->dy || placement->percent != 100) {
        float x, y, scale = placement->percent / 100.0f;
        float offsetX, offsetY;
        Hud_Origin(element, &x, &y);
        offsetX = placement->dx + x * (1 - scale);
        offsetY = placement->dy + y * (1 - scale);
        if(element==OVA_HUD_CHAT){
            offsetX=Com_Clamp(2-4*scale,MAX(2-4*scale,640-240*scale),offsetX);
            offsetY=Com_Clamp(2-245*scale,478-432*scale,offsetY);
            chatRight=MIN(636,(638-offsetX)/scale);
        }
        if (hudPreviewDrawing) {
            offsetX = HUD_PREVIEW_X + offsetX * HUD_PREVIEW_SCALE;
            offsetY = HUD_PREVIEW_Y + offsetY * HUD_PREVIEW_SCALE;
            scale *= HUD_PREVIEW_SCALE;
        }
        trap_OVA_HudTransform(scale, offsetX * cgs.screenXScale, offsetY * cgs.screenYScale);
        hudTransform = qtrue;
    }
    return qtrue;
}

int CG_HudTextAlignment(int element) {
    const hudPlacement_t *layout=hudEditing ? hudDraft : hudLayout;
    return layout[element].align;
}

void CG_HudClearTint(void) {
    if (hudTintActive) {
        hudTintActive = qfalse;
        trap_R_SetColorRaw(NULL);
    }
}

void CG_HudEnd(void) {
    chatRight=636;
    CG_HudClearTint();
    if (hudTransform) {
        trap_OVA_HudTransform(0, 0, 0);
        hudTransform = qfalse;
    }
}

static void Hud_Footprint(int element, const hudPlacement_t *placement,
                          float *x, float *y, float *w, float *h) {
    float scale = placement->percent / 100.0f;
    Hud_Origin(element, x, y);
    *w = hudElements[element].width * Hud_AspectWidth(element) * scale;
    *h = hudElements[element].height * scale;
    if (element == OVA_HUD_ACCURACY) *w *= Hud_AspectWidth(OVA_HUD_HEALTH);
}

static void Hud_Bounds(int element, float *x, float *y, float *w, float *h) {
    const hudPlacement_t *placement = &hudView[element];
    Hud_Footprint(element, placement, x, y, w, h);
    *x += placement->dx - *w * .5f;
    *y += placement->dy - *h * .5f;
}

static void Hud_ConstrainPlacement(int element, hudPlacement_t *placement) {
    float x, y;
    if (!placement->dx && !placement->dy && placement->percent == 100)
        return;
    Hud_Origin(element, &x, &y);
    /* Keep the anchor reachable even if the sample contains padding or the
     * configured size is larger than the viewport. */
    placement->dx = (int)Com_Clamp(ceil(-x), floor(640 - x), placement->dx);
    placement->dy = (int)Com_Clamp(ceil(-y), floor(480 - y), placement->dy);
}

static void Hud_ProjectLayout(const hudPlacement_t *layout) {
    int element;
    hudDragging = qfalse;
    memcpy(hudView, layout, sizeof(hudView));
    for (element = 0; element < HUD_EDITABLE_COUNT; element++)
        Hud_ConstrainPlacement(element, &hudView[element]);
}

static void Hud_MoveDraft(int x, int y) {
    hudPlacement_t *view = &hudView[hudSelection];
    hudPlacement_t *placement = &hudDraft[hudSelection];
    const int previousX = view->dx, previousY = view->dy;

    if(hudDragging && hudSnap){
        x=4*(int)floor(x*.25f+.5f);
        y=4*(int)floor(y*.25f+.5f);
    }
    view->dx = x;
    view->dy = y;
    Hud_ConstrainPlacement(hudSelection, view);
    if(hudGroup && hudDragging && Hud_StatSlot(hudSelection)>=0){
        int j;
        for(j=0;j<4;j++){
            int id=hudStats[j];
            if(id==hudSelection)continue;
            hudView[id].dx+=view->dx-previousX;
            hudView[id].dy+=view->dy-previousY;
            Hud_ConstrainPlacement(id,&hudView[id]);
            hudDraft[id]=hudView[id];
        }
    }
    if (x != previousX && view->dx != previousX) placement->dx = view->dx;
    if (y != previousY && view->dy != previousY) placement->dy = view->dy;
}

void CG_HudStop(void) {
    if (!hudEditing) return;
    Live_Cancel();hudEditing = hudDragging = qfalse;
    hudField = HUD_FIELD_NONE;
    Hud_ProjectLayout(hudLayout);
    trap_Key_SetCatcher(trap_Key_GetCatcher() & ~KEYCATCH_CGAME);
    if (hudPreviewRoom) trap_SendConsoleCommand("disconnect\nui_ova_preferences 0\n");
}

void CG_HudEdit_f(void) {
    int catchers = trap_Key_GetCatcher();
    if (hudEditing) {
        CG_HudStop();
        return;
    }
    if (!cg.snap || cg.demoPlayback || cg.snap->ps.pm_type == PM_INTERMISSION ||
        (catchers & (KEYCATCH_UI | KEYCATCH_MESSAGE | KEYCATCH_CGAME))) {
        CG_Printf("Open the HUD editor during a live game.\n");
        return;
    }
    hudHealthBand=-1;
    memcpy(hudEditOrder,hudOrder,sizeof(hudOrder));
    Live_Snapshot();livePage=0;hudEditing = qtrue;
    hudDragging = qfalse;
    hudPreviewRoom = !Q_stricmp(cgs.mapname, HUD_PREVIEW_MAP) && cgs.localServer;
    hudRacePage = !hudPreviewRoom && cgs.gametype == GT_RACE;
    Hud_Load(hudRacePage,hudDraft,&hudHealthDraft);
    Hud_Load(!hudRacePage,hudOtherDraft,&hudOtherHealth);
    hudPreset[0] = hudPreset[1] = 0;
    Hud_ProjectLayout(hudDraft);
    hudSelection = OVA_HUD_HEALTH;
    hudCursorX = 320;
    hudCursorY = 390;
    trap_Key_SetCatcher(catchers | KEYCATCH_CGAME);
}

qboolean CG_HudEditorActive(void) {
    if (hudEditOnStart.integer && !hudEditing && !cg.levelShot &&
        cgs.localServer && cg.snap && !trap_Key_GetCatcher()) {
        hudEditOnStart.integer = 0;
        trap_Cvar_Set("cg_hudEditOnStart", "0");
        CG_HudEdit_f();
    }
    if (hudEditing && cg.snap->ps.pm_type == PM_INTERMISSION)
        CG_HudStop();
    return hudEditing && !cg.levelShot;
}

static void Hud_Preset(void) {
    int i;
    int *preset = &hudPreset[hudRacePage];
    *preset = (*preset + 1) % 3;
    Hud_Default(hudDraft);
    if (*preset == 1) {
        for (i = 0; i < OVA_HUD_COUNT; i++) hudDraft[i].percent = 80;
    } else if (*preset == 2) {
        hudDraft[OVA_HUD_PORTRAIT].visible = qfalse;
        hudDraft[OVA_HUD_FPS].visible = qfalse;
        hudDraft[OVA_HUD_NETGRAPH].visible = qfalse;
        hudDraft[OVA_HUD_RADAR].visible = qfalse;
        hudDraft[OVA_HUD_KILLFEED].visible = qfalse;
    }
    Hud_ProjectLayout(hudDraft);
}

static qboolean Hud_FieldIsColor(int field) {
    return field == HUD_FIELD_TINT || field >= HUD_FIELD_LOW_COLOR;
}

static void Hud_CommitField(void) {
    hudPlacement_t *placement = &hudDraft[hudSelection];
    const hudPlacement_t *view = &hudView[hudSelection];
    const int value = atoi(hudColorText);
    if (hudField == HUD_FIELD_NONE || !hudColorText[0] ||
        (hudColorText[0] == '-' && !hudColorText[1])) return;
    if (Hud_FieldIsColor(hudField)) {
        int rgb;
        if (strlen(hudColorText) != 6) return;
        rgb = Hud_HexRead(hudColorText, 6);
        if (hudField == HUD_FIELD_TINT) placement->rgb = rgb;
        else hudHealthDraft.rgb[hudField - HUD_FIELD_LOW_COLOR] = rgb;
    } else {
        switch (hudField) {
        case HUD_FIELD_X: Hud_MoveDraft(value, view->dy); break;
        case HUD_FIELD_Y: Hud_MoveDraft(view->dx, value); break;
        case HUD_FIELD_SIZE: placement->percent = (int)Com_Clamp(50, 200, value); break;
        case HUD_FIELD_OPACITY: placement->opacity = (int)Com_Clamp(0, 7, (value - 25) / 10); break;
        case HUD_FIELD_LOW: hudHealthDraft.low = (int)Com_Clamp(0, hudHealthDraft.medium - 1, value); break;
        case HUD_FIELD_MEDIUM: hudHealthDraft.medium = (int)Com_Clamp(hudHealthDraft.low + 1, 199, value); break;
        }
    }
    hudView[hudSelection] = *placement;
    Hud_ConstrainPlacement(hudSelection, &hudView[hudSelection]);
}

static void Hud_OpenField(int field) {
    hudField = field;
    hudDragging = qfalse;
    hudColorText[0] = '\0';
}

static void Hud_FieldKey(int key) {
    size_t len = strlen(hudColorText);
    const qboolean rgb = Hud_FieldIsColor(hudField);
    if (key == K_ENTER || key == K_KP_ENTER || key == K_TAB) {
        Hud_CommitField();
        hudField = HUD_FIELD_NONE;
    } else if (key == K_BACKSPACE) {
        if (len) hudColorText[len - 1] = '\0';
    } else if (len < (rgb ? 6 : 5) &&
        ((key >= '0' && key <= '9') || (rgb && key >= 'a' && key <= 'f') ||
         (!rgb && !len && key == '-' && (hudField == HUD_FIELD_X || hudField == HUD_FIELD_Y)))) {
        hudColorText[len] = key;
        hudColorText[len + 1] = '\0';
    }
}

static qboolean Hud_Available(int element) {
    switch (element) {
    case OVA_HUD_RACE: return hudRacePage;
    case OVA_HUD_DAMAGE: return qfalse;
    case OVA_HUD_HP_LOSS: case OVA_HUD_HP_GAIN: return !hudRacePage;
    case OVA_HUD_ALIVE: case OVA_HUD_ALIVE_RED: case OVA_HUD_ALIVE_BLUE: case OVA_HUD_TIMER: case OVA_HUD_SCORES:
    case OVA_HUD_KILLFEED: case OVA_HUD_ACCURACY: case OVA_HUD_REWARD:
        return !hudRacePage;
    case OVA_HUD_RADAR:
        return !hudRacePage && cg_radar.integer == 1 && (cgs.ratFlags & RAT_FLAGINDICATOR) &&
            (cgs.gametype == GT_CTF || cgs.gametype == GT_CTF_ELIMINATION || cgs.gametype == GT_1FCTF);
    default: return qtrue;
    }
}

static int Hud_ElementAt(int row) {
    if (row == 0) return OVA_HUD_HEALTH;
    if (row == 1) return OVA_HUD_ARMOR;
    if(row>OVA_HUD_ARMOR)return row;
    return row - 1;
}

static void Hud_SelectPage(qboolean race) {
    hudPlacement_t previous[OVA_HUD_COUNT];
    hudHealth_t previousHealth;
    if (race == hudRacePage) return;
    memcpy(previous,hudDraft,sizeof(previous));
    memcpy(hudDraft,hudOtherDraft,sizeof(hudDraft));
    memcpy(hudOtherDraft,previous,sizeof(hudOtherDraft));
    previousHealth=hudHealthDraft;
    hudHealthDraft=hudOtherHealth;
    hudOtherHealth=previousHealth;
    hudRacePage=race;
    hudHealthBand=-1;
    if (!Hud_Available(hudSelection)) hudSelection=race ? OVA_HUD_RACE : OVA_HUD_HEALTH;
    Hud_ProjectLayout(hudDraft);
}

static void Hud_Menu(qboolean draw);

static void Hud_PreviewBounds(int element, float *x, float *y, float *w, float *h) {
    const float *sample = hudSampleBounds[element];
    const hudPlacement_t *placement = &hudView[element];
    if (sample[2] > sample[0] && sample[3] > sample[1]) {
        const float scale = placement->percent / 100.0f;
        float originX, originY;
        Hud_Origin(element, &originX, &originY);
        *x = originX + (sample[0] - originX) * scale + placement->dx;
        *y = originY + (sample[1] - originY) * scale + placement->dy;
        *w = (sample[2] - sample[0]) * scale;
        *h = (sample[3] - sample[1]) * scale;
    } else {
        Hud_Bounds(element, x, y, w, h);
    }
    *x = HUD_PREVIEW_X + *x * HUD_PREVIEW_SCALE;
    *y = HUD_PREVIEW_Y + *y * HUD_PREVIEW_SCALE;
    *w *= HUD_PREVIEW_SCALE;
    *h *= HUD_PREVIEW_SCALE;
}

static qboolean Hud_SampleVisible(int element, float *x, float *y, float *w, float *h) {
    if (element == OVA_HUD_CROSSHAIR) {
        *w = *h = 24;
        *x = HUD_PREVIEW_X + 320 * HUD_PREVIEW_SCALE - 12;
        *y = HUD_PREVIEW_Y + 240 * HUD_PREVIEW_SCALE - 12;
        return qtrue;
    }
    if (!Hud_Available(element) || !hudView[element].visible) return qfalse;
    Hud_PreviewBounds(element, x, y, w, h);
    return qtrue;
}

void CG_HudKey(int key, qboolean down) {
    hudPlacement_t *placement;
    const hudPlacement_t *view;
    int i, step;
    if (!hudEditing) return;
    if (!down) {
        if (key == K_MOUSE1) hudDragging = qfalse;
        return;
    }
    if (hudField != HUD_FIELD_NONE && key != K_MOUSE1 && key != K_ESCAPE) {
        Hud_FieldKey(key);
        return;
    }
    placement = &hudDraft[hudSelection];
    view = &hudView[hudSelection];
    step = trap_Key_IsDown(K_SHIFT) ? 8 : 1;
    switch (key) {
    case K_TAB:
        hudDragging = qfalse;
        i = hudSelection == OVA_HUD_ARMOR ? 1 : hudSelection == OVA_HUD_HEALTH ? 0 : hudSelection>OVA_HUD_ARMOR?hudSelection:hudSelection+1;
        do {
            i = (i + (step == 8 ? HUD_EDITABLE_COUNT - 1 : 1)) % HUD_EDITABLE_COUNT;
            hudSelection = Hud_ElementAt(i);
        } while (!Hud_Available(hudSelection));
        return;
    case K_LEFTARROW: Hud_MoveDraft(view->dx - step, view->dy); return;
    case K_RIGHTARROW: Hud_MoveDraft(view->dx + step, view->dy); return;
    case K_UPARROW: Hud_MoveDraft(view->dx, view->dy - step); return;
    case K_DOWNARROW: Hud_MoveDraft(view->dx, view->dy + step); return;
    case K_MWHEELUP: case K_KP_PLUS: case '=': case '+':
        placement->percent = MIN(200, placement->percent + 5); break;
    case K_MWHEELDOWN: case K_KP_MINUS: case '-':
        placement->percent = MAX(50, placement->percent - 5); break;
    case 'v': placement->visible = !placement->visible; break;
    case K_DEL:
        if (hudSelection==OVA_HUD_CROSSHAIR || (livePage==2 || livePage==4)) return;
        placement->visible = qfalse;
        break;
    case 'h':
        if (hudSelection==OVA_HUD_HEALTH) hudHealthDraft.enabled=!hudHealthDraft.enabled;
        return;
    case 't':
        if (hudSelection==OVA_HUD_HEALTH) hudHealthBand=(hudHealthBand+2)%4-1;
        return;
    case '[': case ']':
        if (hudSelection==OVA_HUD_HEALTH && hudHealthBand==0)
            hudHealthDraft.low=(int)Com_Clamp(0,hudHealthDraft.medium-1,hudHealthDraft.low+(key==']'?step:-step));
        if (hudSelection==OVA_HUD_HEALTH && hudHealthBand==1)
            hudHealthDraft.medium=(int)Com_Clamp(hudHealthDraft.low+1,199,hudHealthDraft.medium+(key==']'?step:-step));
        return;
    case K_BACKSPACE:
        memset(placement, 0, sizeof(*placement));
        placement->percent = 100;
        placement->visible = qtrue;
        placement->rgb = HUD_DEFAULT_RGB;
        placement->opacity = HUD_MAX_OPACITY;
        break;
    case 'c':
        if (hudSelection != OVA_HUD_PORTRAIT)
            Hud_OpenField(hudSelection == OVA_HUD_HEALTH && hudHealthBand >= 0 ?
                HUD_FIELD_LOW_COLOR + hudHealthBand : HUD_FIELD_TINT);
        return;
    case 'o':
        if (hudSelection != OVA_HUD_PORTRAIT)
            placement->opacity = (placement->opacity + (step == 8 ? 1 : 7)) % 8;
        break;
    case 'p': Hud_Preset(); return;
    case 'r': Hud_Default(hudDraft); hudHealthDraft=hudHealthDefault; Hud_ProjectLayout(hudDraft); hudPreset[hudRacePage] = 0; return;
    case K_ENTER: case K_KP_ENTER: Hud_Save(); CG_HudStop(); return;
    case K_ESCAPE: CG_HudStop(); return;
    case K_MOUSE1:
        Hud_CommitField();
        hudField = HUD_FIELD_NONE;
        if (hudCursorX < HUD_PREVIEW_X || hudCursorX >= HUD_PREVIEW_X + 640 * HUD_PREVIEW_SCALE ||
            hudCursorY < HUD_PREVIEW_Y || hudCursorY >= HUD_PREVIEW_Y + 480 * HUD_PREVIEW_SCALE) {
            Hud_Menu(qfalse);
            return;
        }
        /* Do not drag a notice or a target label behind the reticle. */
        if (fabs(hudCursorX-HUD_PREVIEW_X-320*HUD_PREVIEW_SCALE)<10 &&
            fabs(hudCursorY-HUD_PREVIEW_Y-240*HUD_PREVIEW_SCALE)<10) {
            hudSelection=OVA_HUD_CROSSHAIR;
            livePage=2;
            hudDragging=qfalse;
            return;
        }
        /* Prefer the selected element where two footprints intersect. */
        for (i = 0; i < HUD_EDITABLE_COUNT; i++) {
            int index = (hudSelection + i) % HUD_EDITABLE_COUNT;
            float x, y, w, h;
            if (!Hud_SampleVisible(index, &x, &y, &w, &h)) continue;
            if (hudCursorX < x || hudCursorX > x + w || hudCursorY < y || hudCursorY > y + h) continue;
            hudSelection = index;
            if (index == OVA_HUD_CROSSHAIR) {
                livePage = 2;
                hudDragging = qfalse;
                return;
            }
            livePage = 0;
            hudDragX = hudView[index].dx - hudCursorX / HUD_PREVIEW_SCALE;
            hudDragY = hudView[index].dy - hudCursorY / HUD_PREVIEW_SCALE;
            hudDragging = qtrue;
            break;
        }
        return;
    default: return;
    }
    hudView[hudSelection] = *placement;
    Hud_ConstrainPlacement(hudSelection, &hudView[hudSelection]);
}

void CG_HudMouse(int dx, int dy) {
    if (!hudEditing || cgs.screenXScale <= 0 || cgs.screenYScale <= 0) return;
    hudCursorX = Com_Clamp(0, 640, hudCursorX + dx / cgs.screenXScale);
    hudCursorY = Com_Clamp(0, 480, hudCursorY + dy / cgs.screenYScale);
    if (hudDragging) {
        const hudPlacement_t *view = &hudView[hudSelection];
        Hud_MoveDraft(dx ? (int)(hudDragX + hudCursorX / HUD_PREVIEW_SCALE) : view->dx,
                      dy ? (int)(hudDragY + hudCursorY / HUD_PREVIEW_SCALE) : view->dy);
    }
}

static const vec4_t hudBackdrop = {.050f, .057f, .071f, 1};
static const vec4_t hudPanel = {.105f, .122f, .148f, 1};
static const vec4_t hudButton = {.160f, .181f, .211f, 1};
static const vec4_t hudHover = {.235f, .259f, .296f, 1};
static const vec4_t hudSelected = {.55f, .085f, .145f, 1};
static const vec4_t hudText = {.94f, .95f, .97f, 1};
static const vec4_t hudMuted = {.78f, .84f, .90f, 1};
static const vec4_t hudBorder = {.60f, .70f, .78f, .58f};
static const vec4_t hudAccent = {1, .71f, .35f, 1};

#define OVA_BUTTON_PLATE_SCOPE static
#define OVA_BUTTON_PLATE Hud_DrawButtonPlate
#define OVA_BUTTON_ADJUST CG_AdjustFrom640
#define OVA_BUTTON_FILL CG_FillRect
#include "../qcommon/ova_button_plate.inc"

static void Hud_Label(float x, float y, float width, float height, const char *text,
                      const float *color) {
    // Allow for ascenders, descenders and field gutters on every aspect ratio.
    float size=height>=16 ? 14 : height*.91f;
    y+=(height-size)*.40f;
    height=size;
    if (!CG_OVADisplayControlLabel(x, y, text, color, height, width))
        CG_DrawStringExtFloat(x, y, text, color, qtrue, qfalse, height * .48f, height, 0);
}

static qboolean Hud_Button(qboolean draw, float x, float y, float w, float h,
                          const char *label, qboolean selected, qboolean action) {
    const qboolean hover = hudCursorX >= x && hudCursorX < x + w &&
                           hudCursorY >= y && hudCursorY < y + h;
    const float *fill = selected ? hudSelected : hover ? hudHover : hudButton;
    if (!draw) return hover;
    if (action)
        Hud_DrawButtonPlate(x, y, w, h, fill);
    else
        CG_FillRect(x, y, w, h, fill);
    Hud_Label(x + 5, y + (h - 11) * .5f, w - 9, 11, label, hudText);
    return qfalse;
}

static void Hud_Field(qboolean draw, int field, float x, float y, float w,
                      const char *label, int value) {
    char text[16];
    qboolean rgb = Hud_FieldIsColor(field);
    if (draw) Hud_Label(x, y, w, 9, label, hudMuted);
    if (hudField == field)
        Com_sprintf(text, sizeof(text), "%s%s_", rgb ? "#" : "", hudColorText);
    else if (rgb)
        Com_sprintf(text, sizeof(text), "#%06x", value);
    else
        Com_sprintf(text, sizeof(text), "%d", value);
    if (Hud_Button(draw, x, y + 10, w, 17, text, hudField == field, qfalse)) Hud_OpenField(field);
    if (draw && rgb && hudField != field) {
        vec4_t swatch;
        Hud_RGB(value, swatch);
        swatch[3] = 1;
        CG_FillRect(x + w - 14, y + 14, 9, 9, swatch);
    }
}

static void Hud_Menu(qboolean draw) {
    const hudPlacement_t *placement = &hudView[hudSelection];
    int i, y = 83;
    if (draw) {
        /* Draw the opaque panels after the HUD so oversized samples stay in the viewport. */
        CG_FillRect(0, 0, 640, HUD_PREVIEW_Y, hudBackdrop);
        CG_FillRect(0, HUD_PREVIEW_Y, HUD_PREVIEW_X, 480 - HUD_PREVIEW_Y, hudBackdrop);
        CG_FillRect(512, HUD_PREVIEW_Y, 128, 480 - HUD_PREVIEW_Y, hudBackdrop);
        CG_FillRect(128, 365, 384, 115, hudBackdrop);
        CG_FillRect(9, 61, 110, 333, hudPanel);
        CG_FillRect(521, 61, 110, 333, hudPanel);
        CG_FillRect(9, 401, 622, 68, hudPanel);
        Hud_Label(10, 12, 230, 19, "HUD EDITOR", hudText);
        Hud_Label(10, 66, 103, 12, "ELEMENTS", hudText);
        Hud_Label(525, 66, 101, 12, "ELEMENT SETTINGS", hudText);
        Hud_Label(130, 376, 172, 11, "Drag to move. Wheel to resize.", hudMuted);
        Hud_Label(18, 410, 123, 11, hudRacePage ? "RACE LAYOUT" : "VAMP / CLASSIC LAYOUT", hudText);
    }
    if (Hud_Button(draw, 128, 50, 110, 21, "VAMP / CLASSIC", !hudRacePage, qtrue)) {
        Hud_SelectPage(qfalse);
        return;
    }
    if (Hud_Button(draw, 242, 50, 61, 21, "RACE", hudRacePage, qtrue)) {
        Hud_SelectPage(qtrue);
        return;
    }
    if(Hud_Button(draw,308,50,61,21,"LAYOUT",!livePage,qtrue)){livePage=0;return;}
    if(Hud_Button(draw,373,50,63,21,"GAME HUD",livePage==1,qtrue)){livePage=1;return;}
    if(Hud_Button(draw,440,50,72,21,"CROSSHAIR",(livePage==2 || livePage==4),qtrue)){livePage=2;return;}
    for (i = 0; i < OVA_HUD_COUNT; ++i) {
        const int element = Hud_ElementAt(i);
        if (!Hud_Available(element)) continue;
        if (Hud_Button(draw, 12, y, 104, 12, hudElements[element].name, element == hudSelection, qfalse)) {
            hudSelection = element;
            livePage = element == OVA_HUD_CROSSHAIR ? 2 : 0;
            return;
        }
        y += 12;
    }

    if(livePage==2 || livePage==4){
        float v[A_COUNT];
        int own=Live_ReadAim(v);
        y=83;
        if(Hud_Button(draw,523,y,13,16,"-",qfalse,qfalse))Live_ChangeAim(AIM_PICK,-1);
        if(Hud_Button(draw,537,y,78,16,aimSlots[liveWeapon],own,qfalse))Live_ChangeAim(AIM_PICK,1);
        if(Hud_Button(draw,616,y,13,16,"+",qfalse,qfalse))Live_ChangeAim(AIM_PICK,1);
        y+=18;
        if(Hud_Button(draw,523,y,106,16,livePage==2?"Fill / outline colors":"Shape and opacity",qfalse,qfalse))livePage=livePage==2?4:2;
        y+=18;
        for(i=0;i<A_COUNT;i++)if(Live_AimVisible(i,livePage==4,v)){
            if(Hud_Button(draw,523,y,13,16,"-",qfalse,qfalse))Live_ChangeAim(i,-1);
            if(Hud_Button(draw,537,y,78,16,Live_AimText(i,v),qfalse,qfalse))Live_ChangeAim(i,1);
            if(Hud_Button(draw,616,y,13,16,"+",qfalse,qfalse))Live_ChangeAim(i,1);
            y+=17;
        }
        if(liveWeapon && Hud_Button(draw,523,y,106,16,own?"Use global":"Using global",qfalse,qfalse))Live_ChangeAim(AIM_INHERIT,1);
    }else if(livePage){
        y=82;
        for(i=0;i<LIVE_COUNT;i++)if(liveOptions[i].page==livePage){
            if(Hud_Button(draw,523,y,13,16,"-",qfalse,qfalse))Live_Adjust(i,-1);
            if(Hud_Button(draw,537,y,78,16,Live_Text(i),qfalse,qfalse))Live_Adjust(i,1);
            if(Hud_Button(draw,616,y,13,16,"+",qfalse,qfalse))Live_Adjust(i,1);
            y+=18;
        }
    }else{
    Hud_Field(draw, HUD_FIELD_X, 525, 87, 48, "X OFFSET", placement->dx);
    Hud_Field(draw, HUD_FIELD_Y, 578, 87, 48, "Y OFFSET", placement->dy);
    Hud_Field(draw, HUD_FIELD_SIZE, 525, 121, 48, "SIZE %", placement->percent);
    if (hudSelection != OVA_HUD_PORTRAIT) {
        Hud_Field(draw, HUD_FIELD_OPACITY, 578, 121, 48, "ALPHA %", 30 + 10 * placement->opacity);
        Hud_Field(draw, HUD_FIELD_TINT, 525, 155, 101, "TINT HEX", placement->rgb);
    } else if (draw) {
        Hud_Label(525, 155, 101, 9, "USES MODEL SKIN", hudMuted);
    }
    if (hudSelection==OVA_HUD_HEALTH || hudSelection==OVA_HUD_ARMOR || hudSelection==OVA_HUD_AMMO) {
        static const char *const alignments[]={"DEFAULT","LEFT","CENTER","RIGHT"};
        if (Hud_Button(draw,578,188,48,17,alignments[placement->align],qfalse,qtrue)) {
            hudDraft[hudSelection].align=(placement->align+1)%4;
            Hud_ProjectLayout(hudDraft);
        }
        if (Hud_Button(draw,525,188,48,17,placement->visible?"VISIBLE":"HIDDEN",qfalse,qtrue))
            CG_HudKey('v',qtrue);
    } else if (Hud_Button(draw,525,188,101,17,placement->visible?"VISIBLE  ON":"VISIBLE  OFF",qfalse,qtrue)) {
        CG_HudKey('v',qtrue);
    }
    if (hudSelection == OVA_HUD_HEALTH) {
        if (Hud_Button(draw, 525, 216, 101, 17, hudHealthDraft.enabled ? "HP COLORS  ON" : "HP COLORS  OFF",
                       hudHealthDraft.enabled, qtrue))
            CG_HudKey('h', qtrue);
        Hud_Field(draw, HUD_FIELD_LOW, 525, 239, 48, "LOW MAX", hudHealthDraft.low);
        Hud_Field(draw, HUD_FIELD_MEDIUM, 578, 239, 48, "MID MAX", hudHealthDraft.medium);
        Hud_Field(draw, HUD_FIELD_LOW_COLOR, 525, 272, 101, "LOW HP COLOR", hudHealthDraft.rgb[0]);
        Hud_Field(draw, HUD_FIELD_MEDIUM_COLOR, 525, 305, 101, "MID HP COLOR", hudHealthDraft.rgb[1]);
        Hud_Field(draw, HUD_FIELD_HIGH_COLOR, 525, 338, 101, "HIGH HP COLOR", hudHealthDraft.rgb[2]);
    }
    if (Hud_Button(draw, 525, 373, 101, 17, "RESET ELEMENT", qfalse, qtrue))
        CG_HudKey(K_BACKSPACE, qtrue);
    }
    if(Hud_Button(draw,361,407,55,18,"SNAP",hudSnap,qtrue))hudSnap=!hudSnap;
    if(Hud_StatSlot(hudSelection)>=0){
        if(Hud_Button(draw,422,407,73,18,"DRAG STATS",hudGroup,qtrue))hudGroup=!hudGroup;
        if(Hud_Button(draw,501,407,55,18,"BACK",qfalse,qtrue))Hud_Layer(-1);
        if(Hud_Button(draw,562,407,60,18,"FORWARD",qfalse,qtrue))Hud_Layer(1);
    }
    if(Hud_Button(draw,306,374,92,16,"CENTER X",qfalse,qtrue)){
        float x,y; Hud_Origin(hudSelection,&x,&y);
        Hud_MoveDraft((int)(320-x),placement->dy);
    }
    if(Hud_Button(draw,402,374,92,16,"CENTER Y",qfalse,qtrue)){
        float x,y; Hud_Origin(hudSelection,&x,&y);
        Hud_MoveDraft(placement->dx,(int)(240-y));
    }
    if (Hud_Button(draw, 150, 407, 100, 18, hudPreset[hudRacePage] == 1 ? "PRESET: COMPACT" :
                   hudPreset[hudRacePage] == 2 ? "PRESET: MINIMAL" : "PRESET: DEFAULT", qfalse, qtrue)) Hud_Preset();
    if (Hud_Button(draw, 256, 407, 98, 18, "RESET LAYOUT", qfalse, qtrue)) CG_HudKey('r', qtrue);
    if (Hud_Button(draw, 470, 438, 70, 22, "CANCEL", qfalse, qtrue)) CG_HudStop();
    if (Hud_Button(draw, 546, 438, 76, 22, "SAVE & EXIT", qtrue, qtrue)) {
        Hud_Save();
        CG_HudStop();
    }
    if (draw)
        Hud_Label(18, 444, 444, 11, "Tab selects   |   Arrow keys move   |   Enter applies a field or saves", hudMuted);
}

static void Hud_DrawArena(void) {
    refdef_t preview = cg.refdef;
    float x = HUD_PREVIEW_X, y = HUD_PREVIEW_Y, w = 640 * HUD_PREVIEW_SCALE, h = 480 * HUD_PREVIEW_SCALE;

    CG_FillRect(x, y, w, h, hudPanel);
    CG_AdjustFrom640(&x, &y, &w, &h);
    preview.x = (int)x; preview.y = (int)y;
    preview.width = (int)w; preview.height = (int)h;
    if (hudPreviewRoom) {
        const vec3_t angles = {5, 0, 0};
        VectorSet(preview.vieworg, -410, 0, 89);
        AnglesToAxis(angles, preview.viewaxis);
        preview.fov_x = 78;
        preview.fov_y = 2 * atan2(tan(preview.fov_x * M_PI / 360) * h, w) * 180 / M_PI;
        preview.rdflags = 0;
        trap_R_ClearScene();
    }
    trap_R_RenderScene(&preview);
}

static void Hud_DrawSample(int element) {
    float x, y, w, h;
    int health = 100;
    qboolean measured = qfalse;
    float *bounds = hudSampleBounds[element];
    const qboolean selected = element == hudSelection;
    if (!Hud_SampleVisible(element, &x, &y, &w, &h)) return;
    if (selected && hudHealthDraft.enabled) {
        if (hudField == HUD_FIELD_LOW || hudField == HUD_FIELD_LOW_COLOR) health = hudHealthDraft.low;
        if (hudField == HUD_FIELD_MEDIUM || hudField == HUD_FIELD_MEDIUM_COLOR) health = hudHealthDraft.medium;
        if (hudField == HUD_FIELD_HIGH_COLOR) health = MAX(125, hudHealthDraft.medium + 1);
    }
    hudPreviewDrawing = qtrue;
    if (hudCanMeasure) trap_OVA_HudBounds(NULL);
    if (CG_HudBegin(element)) {
        CG_DrawHudSample(element, health);
        if (hudCanMeasure) measured = trap_OVA_HudBounds(bounds);
        CG_HudEnd();
    }
    hudPreviewDrawing = qfalse;
    if (element == OVA_HUD_CROSSHAIR) {
        if (selected) CG_DrawRect(x, y, w, h, 1, hudAccent);
        return;
    }
    if (hudCanMeasure) {
        if (!measured) {
            memset(bounds,0,sizeof(hudSampleBounds[element]));
            return;
        }
        bounds[0] /= cgs.screenXScale;
        bounds[1] /= cgs.screenYScale;
        bounds[2] /= cgs.screenXScale;
        bounds[3] /= cgs.screenYScale;
        Hud_PreviewBounds(element, &x, &y, &w, &h);
    }
    if (selected || element != OVA_HUD_SCORES)
        CG_DrawRect(x, y, w, h, selected ? 1.5f : .7f, selected ? hudAccent : hudBorder);
}

void CG_HudEditorDraw(void) {
    int i;
    if (!hudEditing || cg.levelShot) return;
    Hud_DrawArena();
    for (i = 0; i < HUD_EDITABLE_COUNT; i++)
        if(Hud_StatSlot(i)<0)Hud_DrawSample(i);
    for(i=0;i<4;i++)Hud_DrawSample(hudStats[hudEditOrder[i]]);
    Hud_Menu(qtrue);
    CG_DrawRect(HUD_PREVIEW_X, HUD_PREVIEW_Y, 640 * HUD_PREVIEW_SCALE, 480 * HUD_PREVIEW_SCALE, 1, hudBorder);
    if (!(trap_Key_GetCatcher() & (KEYCATCH_UI | KEYCATCH_CONSOLE))) {
        CG_FillRect(hudCursorX - 4, hudCursorY, 9, 1, hudAccent);
        CG_FillRect(hudCursorX, hudCursorY - 4, 1, 9, hudAccent);
    }
}
