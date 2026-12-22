#include "ova_beta091_weapon_config.h"
static vmCvar_t ovaWeaponConfigs[OVA_WEAPON_CONFIG_COUNT];
static int ovaScoped;
static int ovaConfigWeapon=-1,ovaConfigSpawn=-1;
static int ovaConfigModification=-1,ovaConfigCommonModification=-1;
void CG_OVARegisterWeaponConfigs(void) {
    int i;
    for(i=0;i<OVA_WEAPON_CONFIG_COUNT;i++)
        trap_Cvar_Register(&ovaWeaponConfigs[i],ovaWeaponConfigNames[i],"",CVAR_ARCHIVE);
    ovaScoped=0;
    ovaConfigWeapon=ovaConfigSpawn=ovaConfigModification=ovaConfigCommonModification=-1;
}
static void OVA_ExecuteWeaponConfig(const char *value) {
    char command[MAX_CVAR_VALUE_STRING+16];
    if(!value[0])return;
    if(OVA_WeaponConfigPath(value))Com_sprintf(command,sizeof(command),"exec \"%s\"\n",value);
    else Com_sprintf(command,sizeof(command),"%s\n",value);
    trap_SendConsoleCommand(command);
}
void CG_OVAApplyWeaponConfig(void) {
    playerState_t *ps=&cg.predictedPlayerState;
    int weapon=ps->weapon,spawn=ps->persistant[PERS_SPAWN_COUNT];
    if(cg.demoPlayback || ps->clientNum!=cg.clientNum ||
       (ps->pm_flags&PMF_FOLLOW) || ps->pm_type==PM_SPECTATOR ||
       ps->pm_type==PM_INTERMISSION || ps->stats[STAT_HEALTH]<=0) {
        if(ovaScoped)trap_SendConsoleCommand("wpScopeBegin\nwpScopeEnd\n");
        ovaScoped=0;
        ovaConfigWeapon=-1;return;
    }
    if(weapon<=WP_NONE || weapon>=OVA_WEAPON_CONFIG_COUNT)return;
    trap_Cvar_Update(&ovaWeaponConfigs[0]);
    trap_Cvar_Update(&ovaWeaponConfigs[weapon]);
    if(weapon==ovaConfigWeapon && spawn==ovaConfigSpawn &&
       ovaConfigModification==ovaWeaponConfigs[weapon].modificationCount &&
       ovaConfigCommonModification==ovaWeaponConfigs[0].modificationCount)return;
    ovaConfigWeapon=weapon;ovaConfigSpawn=spawn;
    ovaConfigModification=ovaWeaponConfigs[weapon].modificationCount;
    ovaConfigCommonModification=ovaWeaponConfigs[0].modificationCount;
    /* Queue common first, weapon-specific last. No per-frame command spam. */
    if(!ovaScoped && !ovaWeaponConfigs[0].string[0] && !ovaWeaponConfigs[weapon].string[0])return;
    ovaScoped=ovaWeaponConfigs[0].string[0] || ovaWeaponConfigs[weapon].string[0];
    trap_SendConsoleCommand("wpScopeBegin\n");
    OVA_ExecuteWeaponConfig(ovaWeaponConfigs[0].string);
    OVA_ExecuteWeaponConfig(ovaWeaponConfigs[weapon].string);
    trap_SendConsoleCommand("wpScopeEnd\n");
}
