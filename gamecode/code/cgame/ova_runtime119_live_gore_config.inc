/* Register once; update existing handles without filesystem scans or Cvar writes. */
float ovaGoreSettings[OVA_GS_COUNT_SETTINGS];
static vmCvar_t ovaGoreCvars[OVA_GS_COUNT_SETTINGS];
typedef struct {const char *name,*value;float fallback,lo,hi;} ovaGoreSetting_t;
#define OVA_SETTING_ROW(id,name,value,lo,hi) {#name,#value,value,lo,hi},
static const ovaGoreSetting_t ovaGoreDefinitions[]={OVA_GORE_SETTINGS(OVA_SETTING_ROW)};
#undef OVA_SETTING_ROW
static void OVA_UpdateGoreSettings(void) {
    int i;float v;const ovaGoreSetting_t *s;
    for(i=0;i<OVA_GS_COUNT_SETTINGS;i++) {
        s=&ovaGoreDefinitions[i];trap_Cvar_Update(&ovaGoreCvars[i]);v=ovaGoreCvars[i].value;
        /* NaN and infinities cannot escape into trajectories or loop bounds. */
        if(!(v>=-1e20f && v<=1e20f))v=s->fallback;
        ovaGoreSettings[i]=MAX(s->lo,MIN(s->hi,v));
    }
    /* Older profiles archived this complete set even when untouched.
     * Run them at the new defaults without rewriting the shared profile. */
    if(OVA_GS(EXTRA_KB)==100 && OVA_GS(STOP)==-.25f &&
       OVA_GS(RANDOM_EXTRA)==100 && OVA_GS(VERTICAL_EXTRA)==50 &&
       OVA_GS(INHERIT)==1 && OVA_GS(LINEAR_KB)==1 && OVA_GS(KNOCKBACK)==1) {
        OVA_GS(EXTRA_KB)=0;OVA_GS(STOP)=0;
        OVA_GS(RANDOM_EXTRA)=150;OVA_GS(VERTICAL_EXTRA)=70;
    }
    if(OVA_GS(RANDOM_EXTRA)==150 && OVA_GS(VERTICAL_EXTRA)==70 &&
       OVA_GS(RANDOM_KB)==.5f && fabs(OVA_GS(VERTICAL_KB)-.2f)<.00001f) {
        OVA_GS(RANDOM_EXTRA)=75;OVA_GS(VERTICAL_EXTRA)=0;
        OVA_GS(RANDOM_KB)=.3f;OVA_GS(VERTICAL_KB)=0;
    }
}
static void OVA_RegisterGoreSettings(void) {
    int i;
    for(i=0;i<OVA_GS_COUNT_SETTINGS;i++)trap_Cvar_Register(&ovaGoreCvars[i],
        ovaGoreDefinitions[i].name,ovaGoreDefinitions[i].value,CVAR_ARCHIVE);
    OVA_UpdateGoreSettings();
}
