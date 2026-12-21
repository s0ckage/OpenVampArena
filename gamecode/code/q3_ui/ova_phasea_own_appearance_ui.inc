/* Called only from UI initialization/actions. Existing archived own CVARs are
 * authoritative; only the small derived own-only value becomes userinfo. */
void UI_OVAPublishOwnAppearance(void) {
    static const char *names[]={"cg_playerHeadColor","cg_playerTorsoColor","cg_playerLegsColor"};
    char values[3][64],token[OVA_APPEARANCE_TOKEN],current[64];const char *parts[3];int i;
    trap_Cvar_Register(NULL,"ova_selfAppearance","1:-:-:-",CVAR_USERINFO);
    for(i=0;i<3;i++){trap_Cvar_VariableStringBuffer(names[i],values[i],sizeof(values[i]));parts[i]=values[i];}
    OVA_WriteOwnAppearance((int)Com_Clamp(1,5,trap_Cvar_VariableValue("cg_playerVisualMode")),parts,token,sizeof(token));
    trap_Cvar_VariableStringBuffer("ova_selfAppearance",current,sizeof(current));
    if(strcmp(current,token))trap_Cvar_Set("ova_selfAppearance",token);
}
