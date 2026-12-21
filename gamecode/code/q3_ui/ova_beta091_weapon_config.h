/* Shared cvar identity: empty values never apply a preset. */
#define OVA_WEAPON_CONFIG_COUNT 14
static const char *ovaWeaponConfigNames[OVA_WEAPON_CONFIG_COUNT]={
    "cg_weaponConfig","cg_weaponConfig_g","cg_weaponConfig_mg",
    "cg_weaponConfig_sg","cg_weaponConfig_gl","cg_weaponConfig_rl",
    "cg_weaponConfig_lg","cg_weaponConfig_rg","cg_weaponConfig_pg",
    "cg_weaponConfig_bfg","cg_weaponConfig_gh","cg_weaponConfig_ng",
    "cg_weaponConfig_pl","cg_weaponConfig_cg"
};
/* A bare game-relative CFG is shorthand for exec. All other values remain
 * ordinary user-authored console scripts. No server-supplied value is used. */
static qboolean OVA_WeaponConfigPath(const char *text) {
    int i,n=strlen(text);
    if(n<5 || Q_stricmp(text+n-4,".cfg") || text[0]=='/' ||
       text[0]=='\\' || strstr(text,".."))return qfalse;
    for(i=0;i<n;i++) {
        char c=text[i];
        if(!((c>='a' && c<='z') || (c>='A' && c<='Z') ||
             (c>='0' && c<='9') || c=='_' || c=='-' || c=='.' || c=='/'))return qfalse;
    }
    return qtrue;
}
