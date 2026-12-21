#include "../game/ova_rx097_utf8.h"

static void OVA097_IdentityCommand(void) {
    const char *encoded;char kind[8],value[OVA_NAME_RAW_CAPACITY];qboolean clan;
    if(trap_Argc()!=3)return;
    Q_strncpyz(kind,CG_Argv(1),sizeof(kind));encoded=CG_Argv(2);clan=!strcmp(kind,"clan");
    if(!clan && strcmp(kind,"name"))return;
    if(!OVA097_HexDecode(encoded,value,sizeof(value)))return;
    if(!OVA097_Utf8Field(value,clan?24:OVA_NAME_RAW_CAPACITY-1,clan?6:OVA_NAME_VISIBLE_LIMIT,clan))return;
    trap_Cvar_Set(clan?"clan":"name",value);
}
