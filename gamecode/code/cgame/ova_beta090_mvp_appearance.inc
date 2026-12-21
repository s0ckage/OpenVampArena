/* Existing MVP exception cache: selected own model/style/part colors only.
 * Reuse native model registration on configstring changes, never in draw. */
#include "../qcommon/ova_rx097_character_profile.h"
#define OVA_MVP_EVENTS_TYPES_ONLY
#include "ova_rx096_mvp_events.h"
#undef OVA_MVP_EVENTS_TYPES_ONLY
static clientInfo_t ovaMvpAppearance[MAX_CLIENTS];
static int ovaMvpLayout[MAX_CLIENTS];
static char ovaMvpAppearanceKey[MAX_CLIENTS][MAX_QPATH*2+32];
static byte ovaMvpPartColors[MAX_CLIENTS][MCIDX_NUM][4];
void CG_OVAMvpAppearanceReset(void) {
    memset(ovaMvpLayout,0,sizeof(ovaMvpLayout));
    memset(ovaMvpAppearance,0,sizeof(ovaMvpAppearance));memset(ovaMvpAppearanceKey,0,sizeof(ovaMvpAppearanceKey));
    memset(ovaMvpPartColors,0,sizeof(ovaMvpPartColors));
}
static qboolean OVA_MvpAppearanceName(char *model,char *skin,qboolean head) {
    char *slash=strchr(model,'/');
    if(slash){*slash++=0;Q_strncpyz(skin,slash,MAX_QPATH);}else Q_strncpyz(skin,"default",MAX_QPATH);
    return OVA_PortraitPart(model+(head && model[0]=='*'?1:0)) && OVA_PortraitPart(skin);
}
static void OVA_UpdateMvpAppearance(int id,const clientInfo_t *fresh,const char *info) {
    char body[MAX_QPATH],head[MAX_QPATH],skin[MAX_QPATH],headSkin[MAX_QPATH],key[MAX_QPATH*2+32],mode[16];
    clientInfo_t chosen;ovaOwnAppearance_t own;int part,channel,oldLayout;char oldModel[MAX_QPATH];vec3_t base;
    if(id<0 || id>=MAX_CLIENTS)return;
    if(!info || !*info){memset(&ovaMvpAppearance[id],0,sizeof(clientInfo_t));ovaMvpAppearanceKey[id][0]=0;memset(ovaMvpPartColors[id],0,sizeof(ovaMvpPartColors[id]));return;}
    oldLayout=ovaMvpLayout[id];Q_strncpyz(oldModel,ovaMvpAppearance[id].modelName,sizeof(oldModel));
    memset(&own,0,sizeof(own));own.style=1;
    OVA_ReadOwnAppearance(Info_ValueForKey(info,"ov"),&own);
    Q_strncpyz(body,Info_ValueForKey(info,"model"),sizeof(body));
    Q_strncpyz(head,Info_ValueForKey(info,"hmodel"),sizeof(head));if(!head[0])Q_strncpyz(head,body,sizeof(head));
    if(!OVA_MvpAppearanceName(body,skin,qfalse) || !OVA_MvpAppearanceName(head,headSkin,qtrue)) {
        Q_strncpyz(body,DEFAULT_MODEL,sizeof(body));Q_strncpyz(head,DEFAULT_MODEL,sizeof(head));
        Q_strncpyz(skin,"default",sizeof(skin));Q_strncpyz(headSkin,"default",sizeof(headSkin));
    }
    trap_Cvar_VariableStringBuffer("ova_assetMode",mode,sizeof(mode));
    OVA097_ResolveCharacterProfile(body,skin,head,headSkin,OVA097_QLProfile(mode));
    Com_sprintf(key,sizeof(key),"%i|%s/%s|%s/%s|%i|%i",OVA097_QLProfile(mode),body,skin,head,headSkin,fresh->team,own.style);
    chosen=*fresh;chosen.ovaPlayerStyle=own.style;
    chosen.ovaSelectedTaunt=atoi(Info_ValueForKey(info,"ot"));
    if(chosen.ovaSelectedTaunt<0 || chosen.ovaSelectedTaunt>OVA_TAUNT_COUNT)chosen.ovaSelectedTaunt=0;
    if(!strcmp(key,ovaMvpAppearanceKey[id]) && ovaMvpAppearance[id].infoValid) {
        clientInfo_t *cached=&ovaMvpAppearance[id];
        CG_CopyClientInfoModel(cached,&chosen);
        Q_strncpyz(body,cached->modelName,sizeof(body));Q_strncpyz(skin,cached->skinName,sizeof(skin));
        Q_strncpyz(head,cached->headModelName,sizeof(head));Q_strncpyz(headSkin,cached->headSkinName,sizeof(headSkin));
    }
    /* A combat load can retain the requested modelName while its handles
     * belong to an OA fallback. Names alone cannot qualify those handles.
     * Load the selected MVP appearance once on cache miss; never while
     * drawing, and never inherit an unqualified combat placeholder. */
    else {
        if(!CG_RegisterClientModelname(&chosen,body,skin,head,headSkin,"")) {
            Q_strncpyz(skin,"default",sizeof(skin));Q_strncpyz(headSkin,"default",sizeof(headSkin));
            if(!CG_RegisterClientModelname(&chosen,body,skin,head,headSkin,"")) {
                Q_strncpyz(body,DEFAULT_MODEL,sizeof(body));Q_strncpyz(head,DEFAULT_MODEL,sizeof(head));
                if(!CG_RegisterClientModelname(&chosen,body,skin,head,headSkin,"")) {
                    ovaMvpAppearance[id].infoValid=qfalse;return;
                }
            }
        }
        /* Register the selected model voice here as well. Model registration
         * alone does not replace a forced combat model's cached sounds. */
        {int sound;for(sound=0;sound<MAX_CUSTOM_SOUNDS && cg_customSoundNames[sound];sound++)
            chosen.sounds[sound]=OVA_RegisterPlayerSound(body,cg_customSoundNames[sound]+1);}
    }
    chosen.ovaPlayerStyle=own.style;
    chosen.ovaQLWeaponProvider=OVA_ExplicitQLCharacter(body);
    Q_strncpyz(chosen.modelName,body,sizeof(chosen.modelName));Q_strncpyz(chosen.skinName,skin,sizeof(chosen.skinName));
    Q_strncpyz(chosen.headModelName,head,sizeof(chosen.headModelName));Q_strncpyz(chosen.headSkinName,headSkin,sizeof(chosen.headSkinName));
    CG_ColorFromString(Info_ValueForKey(info,"c2"),base);
    for(part=0;part<MCIDX_NUM;part++) {
        for(channel=0;channel<3;channel++)ovaMvpPartColors[id][part][channel]=(byte)(255*base[channel]);
        ovaMvpPartColors[id][part][3]=255;
    }
    /* Packet order is head,torso,legs, independent of RatMod MCIDX ordering. */
    if(own.parts&1)memcpy(ovaMvpPartColors[id][MCIDX_HEAD],own.rgba[0],4);
    if(own.parts&2)memcpy(ovaMvpPartColors[id][MCIDX_TORSO],own.rgba[1],4);
    if(own.parts&4)memcpy(ovaMvpPartColors[id][MCIDX_LEGS],own.rgba[2],4);
    chosen.infoValid=qtrue;chosen.deferred=qfalse;ovaMvpAppearance[id]=chosen;ovaMvpLayout[id]=OVA_MvpLayoutSignature(chosen.animations);
    Q_strncpyz(ovaMvpAppearanceKey[id],key,sizeof(ovaMvpAppearanceKey[id]));
    if(oldLayout!=ovaMvpLayout[id] || Q_stricmp(oldModel,chosen.modelName))CG_OVAMvpPoseAppearanceChanged(id);
}
int CG_OVAMvpLayoutSignature(int id){return id>=0 && id<MAX_CLIENTS && ovaMvpAppearance[id].infoValid?ovaMvpLayout[id]:0;}
sfxHandle_t CG_OVAMvpCustomSound(int id,const char *name){
    clientInfo_t *ci;int i;if(id<0 || id>=MAX_CLIENTS)return 0;ci=&ovaMvpAppearance[id];
    if(!ci->infoValid || ci->deferred)return 0;
    for(i=0;i<MAX_CUSTOM_SOUNDS && cg_customSoundNames[i];i++)if(!strcmp(name,cg_customSoundNames[i]))return ci->sounds[i];return 0;
}
clientInfo_t *CG_OVAMvpAppearance(int id) {
    if(id<0 || id>=MAX_CLIENTS || !cgs.clientinfo[id].infoValid)return NULL;
    return ovaMvpAppearance[id].infoValid?&ovaMvpAppearance[id]:NULL;
}
void CG_OVAMvpPartColor(int id,int part,byte *out) {
    memset(out,255,4);
    if(id>=0 && id<MAX_CLIENTS && part>=0 && part<MCIDX_NUM && ovaMvpAppearance[id].infoValid)
        memcpy(out,ovaMvpPartColors[id][part],4);
}
