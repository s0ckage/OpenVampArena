/* Map-load-only provider policy. The local provider builder emits these tags
 * alongside source-owned BSPs. Untagged bundled/free maps use the OA base. */
static void OVA_ValidateMapProvider(void) {
    char map[MAX_QPATH],path[MAX_QPATH],mode[16],tag[4];
    fileHandle_t file;
    int length,requiresQl=0;
    trap_Cvar_VariableStringBuffer("ova_assetMode",mode,sizeof(mode));
    if(mode[0] && Q_stricmp(mode,"oa") && Q_stricmp(mode,"ql"))
        G_Error("Select OpenArena or Quake Live in Game Assets.");
    trap_Cvar_VariableStringBuffer("mapname",map,sizeof(map));
    Com_sprintf(path,sizeof(path),"ova_provider_maps/%s.tag",map);
    length=trap_FS_FOpenFile(path,&file,FS_READ);
    tag[0]=0;
    if(length>=0){
        if(length>0 && length<(int)sizeof(tag)){
            trap_FS_Read(tag,length,file);tag[length]=0;
        }
        trap_FS_FCloseFile(file);
        if(!Q_stricmp(tag,"ql")){
            if(Q_stricmp(mode,"ql") && !trap_Cvar_VariableIntegerValue("ova_qlWorldReady")) G_Error("This map requires locally prepared Quake Live assets.");
            requiresQl=1;
        }else if(Q_stricmp(tag,"oa")) G_Error("Unsupported map provider tag.");
    }
    trap_Cvar_Register(NULL,"ova_requiredAssets","oa",CVAR_SERVERINFO|CVAR_ROM);
    trap_Cvar_Set("ova_requiredAssets",requiresQl?"ql":"oa");
    if(requiresQl){
        char policy[8];
        trap_Cvar_VariableStringBuffer("sv_ovaAssetPolicy",policy,sizeof(policy));
        if(Q_stricmp(policy,"ql")) trap_Cvar_Set("sv_allowDownload","0");
        trap_Cvar_Set("sv_pure","1");
    }
}
