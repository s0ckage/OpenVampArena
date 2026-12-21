/* Only known local provider paths are registered. Server packets carry a numeric ID. */
#include "ova_beta090_funsound_bank.h"
static sfxHandle_t ovaFunSounds[OVA_MINO_COUNT];
static int ovaFunPlayedAt=-1;

void OVA_RegisterFunSounds(void) {
    char mode[8];
    int i;
    ovaFunPlayedAt=-1;
    memset(ovaFunSounds,0,sizeof(ovaFunSounds));
    trap_Cvar_VariableStringBuffer("ova_assetMode",mode,sizeof(mode));
    if(Q_stricmp(mode,"ql"))return;
    for(i=0;i<OVA_MINO_COUNT;i++) {
        fileHandle_t file=0;
        int size=trap_FS_FOpenFile(ovaMinoClips[i].path,&file,FS_READ);
        if(!file)continue;
        trap_FS_FCloseFile(file);
        if(size>0)ovaFunSounds[i]=trap_S_RegisterSound(ovaMinoClips[i].path,qfalse);
    }
}
void OVA_ResetFunSounds(void) {ovaFunPlayedAt=-1;}
static void OVA_ListLocalFunSounds(void) {
    char names[768];
    int i,count=0;
    names[0]=0;
    for(i=0;i<OVA_MINO_COUNT;i++)if(ovaFunSounds[i]) {
        if(count++)Q_strcat(names,sizeof(names),", ");
        Q_strcat(names,sizeof(names),ovaMinoClips[i].label);
    }
    CG_PrintfChat(qfalse,"Funsounds (%i): %s\n",count,count?names:"None available.");
}
static void OVA_PlayFunSound(void) {
    const char *arg;
    char enabled[8];
    int clip=0;
    if(trap_Argc()!=2)return;
    arg=CG_Argv(1);
    if(!*arg)return;
    while(*arg) {
        if(*arg<'0' || *arg>'9')return;
        clip=clip*10+(*arg++-'0');
        if(clip>=OVA_MINO_COUNT)return;
    }
    if(!ovaFunSounds[clip])return;
    if(ovaFunPlayedAt>=0 && cg.time>=ovaFunPlayedAt && cg.time-ovaFunPlayedAt<3500)return;
    trap_Cvar_VariableStringBuffer("cg_ovaFunSounds",enabled,sizeof(enabled));
    if(!atoi(enabled))return;
    ovaFunPlayedAt=cg.time;
    trap_S_StartLocalSound(ovaFunSounds[clip],CHAN_LOCAL_SOUND);
    if(cg_debugEvents.integer)CG_Printf("OVA_FUN_PLAY clip=%i time=%i\n",clip,cg.time);
}
