/* Client-info event only: preserve the player's chosen head independently of
 * forced combat models. HUD drawing never registers assets or scans files. */
#include "ova_runtime119_portrait_mesh.inc"
#include "../qcommon/ova_rx097_character_profile.h"
static qboolean OVA_PortraitPart(const char *s) {
    if(!s || !*s)return qfalse;
    while(*s){if(!((*s>='a'&&*s<='z')||(*s>='A'&&*s<='Z')||(*s>='0'&&*s<='9')||*s=='_'||*s=='-'))return qfalse;s++;}
    return qtrue;
}
static void OVA_UpdatePlayerPortrait(clientInfo_t *fresh,const clientInfo_t *old,const char *info) {
    char selected[MAX_QPATH],head[MAX_QPATH],skin[MAX_QPATH],path[MAX_QPATH*3],modelPath[MAX_QPATH*3],key[MAX_QPATH*2],mode[16];
    char *slash;const char *name;vec3_t mins,maxs;qboolean forced;
    Q_strncpyz(selected,Info_ValueForKey(info,"hmodel"),sizeof(selected));
    if(!selected[0])Q_strncpyz(selected,Info_ValueForKey(info,"model"),sizeof(selected));
    fresh->ovaPortraitUsedFallback=qfalse;
    trap_Cvar_VariableStringBuffer("ova_assetMode",mode,sizeof(mode));
    Q_strncpyz(head,selected,sizeof(head));slash=strchr(head,'/');
    if(slash){*slash++=0;Q_strncpyz(skin,slash,sizeof(skin));}else Q_strncpyz(skin,"default",sizeof(skin));
    name=head[0]=='*'?head+1:head;
    if(!OVA_PortraitPart(name)||!OVA_PortraitPart(skin))return;
    OVA_ResolveCharacterPart(head,skin,OVA097_QLProfile(mode));
    Com_sprintf(key,sizeof(key),"%i:%i:%s/%s",OVA097_QLProfile(mode),fresh->team,head,skin);
    if(old->ovaPortraitModel && old->ovaPortraitSkin && !strcmp(key,old->ovaPortraitKey) &&
       (!old->ovaPortraitUsedFallback ||
        (fresh->headModel==old->headModel && fresh->headSkin==old->headSkin &&
         !strcmp(fresh->ovaResolvedHeadPath,old->ovaResolvedHeadPath)))) {
        Q_strncpyz(fresh->ovaPortraitKey,key,sizeof(fresh->ovaPortraitKey));
        fresh->ovaPortraitModel=old->ovaPortraitModel;fresh->ovaPortraitSkin=old->ovaPortraitSkin;
        fresh->ovaArenaPortraitSkin=old->ovaArenaPortraitSkin;
        VectorCopy(old->ovaPortraitOrigin,fresh->ovaPortraitOrigin);
        fresh->ovaPortraitOwnZ=old->ovaPortraitOwnZ;fresh->ovaPortraitOwnMesh=old->ovaPortraitOwnMesh;
        fresh->ovaPortraitUsedFallback=old->ovaPortraitUsedFallback;return;
    }
    Q_strncpyz(fresh->ovaPortraitKey,key,sizeof(fresh->ovaPortraitKey));
    /* The logical /bright selection is a combat tint mask, not a portrait.
     * Keep explicit authored skin choices; use the native textured head for
     * generated bright/full styles, without a team/enemy color override. */
    if(!Q_stricmp(skin,"bright") || !Q_stricmp(skin,"full"))Q_strncpyz(skin,"default",sizeof(skin));
    name=head[0]=='*'?head+1:head;
    if(!OVA_PortraitPart(name)||!OVA_PortraitPart(skin))return;
    if(head[0]=='*')Com_sprintf(path,sizeof(path),"models/players/heads/%s/%s.md3",name,name);
    else Com_sprintf(path,sizeof(path),"%s%s/head.md3",OVA_CharacterRoot(head),OVA_CharacterStem(name));
    fresh->ovaPortraitModel=trap_R_RegisterModel(path);
    if(!fresh->ovaPortraitModel && head[0]!='*') {
        Com_sprintf(path,sizeof(path),"models/players/heads/%s/%s.md3",name,name);
        fresh->ovaPortraitModel=trap_R_RegisterModel(path);
    }
    if(!fresh->ovaPortraitModel)goto resolvedFallback;
    Q_strncpyz(modelPath,path,sizeof(modelPath));
    /* Select original chosen skin rather than forced relation colors. */
    forced=fresh->forcedModel;fresh->forcedModel=qtrue;
    if(CG_FindClientHeadFile(path,sizeof(path),fresh,"",head,"default","head","skin"))
        fresh->ovaArenaPortraitSkin=trap_R_RegisterSkin(path);
    fresh->ovaPortraitSkin=fresh->ovaArenaPortraitSkin;
    if(Q_stricmp(skin,"default") && CG_FindClientHeadFile(path,sizeof(path),fresh,"",head,skin,"head","skin"))
        fresh->ovaPortraitSkin=trap_R_RegisterSkin(path);
    fresh->forcedModel=forced;
    if(!fresh->ovaPortraitSkin){fresh->ovaPortraitModel=0;goto resolvedFallback;}
portraitBounds:
    trap_R_ModelBounds(fresh->ovaPortraitModel,mins,maxs);
    fresh->ovaPortraitOrigin[0]=.7f*(maxs[2]-mins[2])/.268f;
    fresh->ovaPortraitOrigin[1]=.5f*(mins[1]+maxs[1]);
    fresh->ovaPortraitOrigin[2]=-.5f*(mins[2]+maxs[2]);
    fresh->ovaPortraitOwnZ=fresh->ovaPortraitOrigin[2];
    fresh->ovaPortraitOwnMesh=OVA_PortraitMeshBaseline(modelPath,fresh->ovaPortraitOrigin[0],&fresh->ovaPortraitOwnZ);
    if(cg_debugEvents.integer)CG_Printf("OVA PORTRAIT MESH %s valid=%i distance=%.3f baseline=%.3f\n",modelPath,fresh->ovaPortraitOwnMesh,fresh->ovaPortraitOrigin[0],fresh->ovaPortraitOwnZ);
    return;
resolvedFallback:
    /* A valid selected name may be absent from this provider (e.g. sarge in
     * OA). Reuse the already resolved client head; do not invent a model or
     * scan/register alternate assets every HUD frame. Malformed names above
     * still fail closed. */
    if(!fresh->headModel)return;
    Q_strncpyz(modelPath,fresh->ovaResolvedHeadPath,sizeof(modelPath));
    /* Missing selections use the resolved mesh, but its combat fullbright
     * material is not a portrait texture. Resolve the original default skin
     * once for that exact fallback model. Never scan other model folders. */
    if(Q_stricmpn(modelPath,"models/players/",15))return;
    Q_strncpyz(head,modelPath+15,sizeof(head));slash=strrchr(head,'/');
    if(!slash)return;*slash=0;
    if(!Q_stricmpn(head,"heads/",6)) {
        Q_strncpyz(skin,head+6,sizeof(skin));
        if(!OVA_PortraitPart(skin))return;
        Com_sprintf(head,sizeof(head),"*%s",skin);
    }else if(!OVA_PortraitPart(head))return;
    forced=fresh->forcedModel;fresh->forcedModel=qtrue;
    if(CG_FindClientHeadFile(path,sizeof(path),fresh,"",head,"default","head","skin"))
        fresh->ovaPortraitSkin=trap_R_RegisterSkin(path);
    fresh->forcedModel=forced;
    if(!fresh->ovaPortraitSkin)return;
    fresh->ovaPortraitModel=fresh->headModel;
    fresh->ovaArenaPortraitSkin=fresh->ovaPortraitSkin;
    fresh->ovaPortraitUsedFallback=qtrue;
    goto portraitBounds;
}
