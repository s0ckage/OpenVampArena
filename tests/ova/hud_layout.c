#include <assert.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "cg_local.h"
#include "../client/keycodes.h"

cg_t cg;
cgs_t cgs;
vmCvar_t cg_drawFPS, cg_crosshairNamesY, cg_radar;

static struct { char name[MAX_QPATH], value[MAX_CVAR_VALUE_STRING]; } cvars[512];
static int numCvars, catcher, saves, invalid;
static float scale, left, top;

static char *CvarValue(const char *name) {
    int index;
    for (index = 0; index < numCvars; ++index) {
        if (!strcmp(name, cvars[index].name)) return cvars[index].value;
    }
    assert(numCvars < sizeof(cvars) / sizeof(cvars[0]));
    strcpy(cvars[index].name, name);
    ++numCvars;
    return cvars[index].value;
}

void trap_Cvar_Register(vmCvar_t *cvar, const char *name, const char *value, int flags) {
    char *entry = CvarValue(name);
    (void)cvar;
    (void)flags;
    if (!*entry) strcpy(entry, value);
}
void trap_Cvar_Set(const char *name, const char *value) { strcpy(CvarValue(name), value); }
void trap_Cvar_VariableStringBuffer(const char *name, char *value, int size) {
    snprintf(value, size, "%s", CvarValue(name));
}
void trap_SendConsoleCommand(const char *command) {
    assert(!strcmp(command, "writeconfig q3config.cfg\n"));
    ++saves;
}
int trap_Key_GetCatcher(void) { return catcher; }
void trap_Key_SetCatcher(int value) { catcher = value; }
qboolean trap_Key_IsDown(int key) { (void)key; return qfalse; }
qboolean trap_OVA_GetEngineValue(char *value, int size, const char *key) {
    (void)value; (void)size; (void)key;
    return qfalse;
}
void trap_OVA_HudTransform(float s, float x, float y) { scale = s; left = x; top = y; }
void trap_R_SetColorRaw(const float *color) { (void)color; }
float Com_Clamp(float low, float high, float v) { return v < low ? low : v > high ? high : v; }
void QDECL CG_Printf(const char *text, ...) {
    if (strstr(text, "invalid settings")) ++invalid;
}
int Q_stricmp(const char *a, const char *b) {
    while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
        ++a;
        ++b;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}
void QDECL Com_sprintf(char *text, int count, const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(text, count, format, args);
    va_end(args);
}
char *QDECL va(char *format, ...) {
    static char text[256];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    return text;
}

static void SetLegacyLayout(int version) {
    const char *normal = version == 3 ? "2801e064fffffff" : "2801e0641";
    const char *health = version == 3 ? "2941dc64fffffff" : "2941dc641";
    const int count = OVA_HUD_CROSSHAIR + (version == 2);
    char *layout = CvarValue("cg_hudLayout1");
    int i;
    sprintf(layout, "v%d%s", version, health);
    for (i = 1; i < count; ++i) strcat(layout, normal);
    trap_Cvar_Set("cg_hudHealth1", "11432ff3434ffdf4271ed76");
}

static void CheckHealth(int x, int y) {
    assert(CG_HudBegin(OVA_HUD_HEALTH));
    assert(scale == 1.0f && left == x * cgs.screenXScale && top == y * cgs.screenYScale);
    CG_HudEnd();
    assert(scale == 0.0f);
}

static void CheckMigration(int version) {
    vec4_t color = {1, 1, 1, 1};
    memset(cvars, 0, sizeof(cvars));
    numCvars = 0;
    SetLegacyLayout(version);
    cgs.gametype = GT_ELIMINATION;
    CG_HudInit();
    CheckHealth(20, -4);
    CG_HudHealthColor(15, color);
    assert(color[0] == 1.0f && color[1] < .21f && color[2] < .21f);

    CG_HudEdit_f();
    assert(catcher == KEYCATCH_CGAME);
    CG_HudKey(K_RIGHTARROW, qtrue);
    CG_HudKey(K_ENTER, qtrue);
    assert(!catcher);
    assert(!strncmp(CvarValue("cg_hudMatchLayout"), "v42951dc64f", 11));
    assert(!strncmp(CvarValue("cg_hudRaceLayout"), "v42941dc64f", 11));
    assert(!strncmp(CvarValue("cg_hudMatchExtra"), "v4", 2));
    assert(!strncmp(CvarValue("cg_hudRaceExtra"), "v4", 2));
    assert(!strcmp(CvarValue("cg_hudMatchHealth"), "11432ff3434ffdf4271ed76"));

    CG_HudInit();
    CheckHealth(21, -4);
    cgs.gametype = GT_RACE;
    CG_HudInit();
    CheckHealth(20, -4);
    CG_HudEdit_f();
    CG_HudKey('r', qtrue);
    CG_HudKey(K_ESCAPE, qtrue);
    CheckHealth(20, -4);
}

static void ReadHealthPlacement(float placement[3]) {
    assert(CG_HudBegin(OVA_HUD_HEALTH));
    placement[0] = scale;
    placement[1] = left;
    placement[2] = top;
    CG_HudEnd();
}

static void CheckDragCancellation(void) {
    const int changes[] = {'r', 'p', K_TAB};
    size_t index;
    cgs.screenXScale = 3.0f;
    cgs.screenYScale = 2.25f;
    for (index = 0; index < sizeof(changes) / sizeof(changes[0]); ++index) {
        float before[3], after[3];
        CG_HudEdit_f();
        CG_HudKey('r', qtrue);
        CG_HudMouse(141, -86);
        CG_HudKey(K_MOUSE1, qtrue);
        CG_HudMouse(18, 0);
        ReadHealthPlacement(before);
        assert(before[0] == 1.0f && before[1] > 0);

        CG_HudKey(changes[index], qtrue);
        ReadHealthPlacement(before);
        CG_HudMouse(21, -6);
        ReadHealthPlacement(after);
        assert(!memcmp(before, after, sizeof(before)));
        CG_HudKey(K_MOUSE1, qfalse);
        CG_HudKey(K_ESCAPE, qtrue);
    }
}

int main(void) {
    static snapshot_t active;
    int version;
    char *saved;
    cg.snap = &active;
    cgs.screenXScale = 3.0f;
    cgs.screenYScale = 2.25f;
    for (version = 1; version <= 3; ++version) CheckMigration(version);

    saved = CvarValue("cg_hudMatchLayout");
    memcpy(saved + 2, "5003c0", 6);
    cgs.gametype = GT_ELIMINATION;
    cgs.screenXScale = 4.0f;
    CG_HudInit();
    assert(CG_HudBegin(OVA_HUD_HEALTH));
    assert(left >= 0 && left / cgs.screenXScale < 640 && top / cgs.screenYScale < 480);
    CG_HudEnd();
    CG_HudEdit_f();
    CG_HudKey(K_ENTER, qtrue);
    assert(!strncmp(saved + 2, "5003c0", 6));
    CheckDragCancellation();
    assert(invalid == 0 && saves == 4);
    puts("Verified HUD v1/v2/v3, independent v4 mode layouts and viewport clipping");
    return 0;
}
