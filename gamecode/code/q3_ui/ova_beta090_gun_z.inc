/* Shared by UI and CGAME, after vmMain. NewZ=OldZ+2; physical Z=NewZ-2.
 * Run before defaults are registered so a fresh profile is not migrated twice. */
static void OVA_MigrateGunZ(void) {
    char revision[32],old[64],value[64];float z;
    trap_Cvar_Register(NULL,"ova_gunZRevision","0",CVAR_ARCHIVE);
    trap_Cvar_VariableStringBuffer("ova_gunZRevision",revision,sizeof(revision));
    if(atoi(revision)>=1)return;
    trap_Cvar_VariableStringBuffer("cg_gunZ",old,sizeof(old));
    z=old[0]?(float)atof(old)+2.0f:0.0f;
    z=Com_Clamp(-8,3,z);
    trap_Cvar_Register(NULL,"cg_gunZ","0",CVAR_ARCHIVE);
    Com_sprintf(value,sizeof(value),"%g",z);
    trap_Cvar_Set("cg_gunZ",value);
    trap_Cvar_Set("ova_gunZRevision","1");
}
