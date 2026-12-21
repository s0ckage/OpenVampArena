#include "ova_runtime119_race_course.h"
#include "ova_runtime119_race_entities.h"
#define OVA_RACE_ENTITY_LIMIT (1024*1024)
#define OVA_RACE_SCAN_CHUNK (32*1024)
#define OVA_RACE_SCAN_BUDGET (128*1024)
static char ovaRaceEntityText[OVA_RACE_ENTITY_LIMIT+1];
static char ovaRaceScanDiscard[OVA_RACE_SCAN_CHUNK];
/* -1 queued, 0/1 completed; packed-map fingerprints avoid BSP decompression. */
static struct {char map[MAX_QPATH];int supported,persistent,checksum;} ovaRaceMapCache[MAX_ARENAS];
static int ovaRaceMapCacheCount,ovaRaceScanIndex;
#include "ova_beta090_race_cache_ui.inc"
static fileHandle_t ovaRaceScanFile;
static int ovaRaceScanSkip,ovaRaceScanBytes,ovaRaceScanRead,ovaRaceScanVersion;
void UI_OVARaceScanCancel(void) {
    if(ovaRaceScanFile)trap_FS_FCloseFile(ovaRaceScanFile);
    ovaRaceScanFile=0;
}
void UI_OVARaceScanReset(void) {
    UI_OVARaceScanCancel();ovaRaceMapCacheCount=ovaRaceScanIndex=0;
}
int UI_OVARaceScanPending(void) {int i,n=0;for(i=ovaRaceScanIndex;i<ovaRaceMapCacheCount;i++)if(ovaRaceMapCache[i].supported<0)n++;return n;}
qboolean UI_OVARaceMapSupported(const char *map) {
    int i;
    if(!map || !*map || strlen(map)+10>=MAX_QPATH || strstr(map,".."))return qfalse;
    for(i=0;map[i];i++)if(!((map[i]>='a'&&map[i]<='z')||(map[i]>='A'&&map[i]<='Z')||
        (map[i]>='0'&&map[i]<='9')||map[i]=='_'||map[i]=='-'||map[i]=='/'||map[i]=='.'))return qfalse;
    for(i=0;i<ovaRaceMapCacheCount;i++)if(!Q_stricmp(map,ovaRaceMapCache[i].map))return ovaRaceMapCache[i].supported==1;
    if(ovaRaceMapCacheCount<MAX_ARENAS) {
        memset(&ovaRaceMapCache[ovaRaceMapCacheCount],0,sizeof(ovaRaceMapCache[0]));
        Q_strncpyz(ovaRaceMapCache[ovaRaceMapCacheCount].map,map,MAX_QPATH);
        Q_strlwr(ovaRaceMapCache[ovaRaceMapCacheCount].map);
        ovaRaceMapCache[ovaRaceMapCacheCount].supported=-1;
        OVA_RaceCacheLoad(ovaRaceMapCacheCount);
        i=ovaRaceMapCacheCount++;return ovaRaceMapCache[i].supported==1;
    }
    return qfalse;
}
/* ZIP FS_Seek returns an offset (not stdio zero) and decompresses everything
 * before it synchronously. Use unique file handles and bounded sequential reads. */
qboolean UI_OVARaceScanStep(void) {
    int header[36],len,offset,bytes,n,budget=OVA_RACE_SCAN_BUDGET;
    int started=trap_Milliseconds(),capability;
    char path[MAX_QPATH];
    while(ovaRaceScanIndex<ovaRaceMapCacheCount && ovaRaceMapCache[ovaRaceScanIndex].supported>=0)ovaRaceScanIndex++;
    if(ovaRaceScanIndex>=ovaRaceMapCacheCount)return qfalse;
    if(!ovaRaceScanFile) {
        Com_sprintf(path,sizeof(path),"maps/%s.bsp",ovaRaceMapCache[ovaRaceScanIndex].map);
        len=trap_FS_FOpenFile(path,&ovaRaceScanFile,FS_READ);
        if(!ovaRaceScanFile || len<sizeof(header))goto rejected;
        trap_FS_Read(header,sizeof(header),ovaRaceScanFile);budget-=sizeof(header);
        ovaRaceScanVersion=LittleLong(header[1]);offset=LittleLong(header[2]);bytes=LittleLong(header[3]);
        if(LittleLong(header[0])!=0x50534249 || (ovaRaceScanVersion!=46&&ovaRaceScanVersion!=47) ||
           offset<sizeof(header)||bytes<=0||bytes>OVA_RACE_ENTITY_LIMIT||offset>len||bytes>len-offset)goto rejected;
        ovaRaceScanSkip=offset-sizeof(header);ovaRaceScanBytes=bytes;ovaRaceScanRead=0;
    }
    while(budget>0) {
        n=ovaRaceScanSkip?ovaRaceScanSkip:ovaRaceScanBytes-ovaRaceScanRead;
        if(n>OVA_RACE_SCAN_CHUNK)n=OVA_RACE_SCAN_CHUNK;
        if(n>budget)n=budget;
        if(ovaRaceScanSkip) {
            trap_FS_Read(ovaRaceScanDiscard,n,ovaRaceScanFile);ovaRaceScanSkip-=n;
        } else {
            trap_FS_Read(ovaRaceEntityText+ovaRaceScanRead,n,ovaRaceScanFile);ovaRaceScanRead+=n;
        }
        budget-=n;
        if(!ovaRaceScanSkip&&ovaRaceScanRead==ovaRaceScanBytes) {
            ovaRaceEntityText[ovaRaceScanBytes]=0;
            capability=OVA_RaceEntityCapability(ovaRaceEntityText);
            ovaRaceMapCache[ovaRaceScanIndex].supported=capability==1;
            trap_Print(va("OVA Race map capability: %s BSP%i %s\n",ovaRaceMapCache[ovaRaceScanIndex].map,
                ovaRaceScanVersion,capability==1?"supported race course":capability<0?
                "unsupported legacy DeFRaG timer entities":"no supported Race course"));
            OVA_RaceCacheSave(ovaRaceScanIndex);
            UI_OVARaceScanCancel();ovaRaceScanIndex++;return qtrue;
        }
        if(trap_Milliseconds()-started>=2)break;
    }
    return qfalse;
rejected:
    UI_OVARaceScanCancel();ovaRaceMapCache[ovaRaceScanIndex].supported=0;
    OVA_RaceCacheSave(ovaRaceScanIndex);ovaRaceScanIndex++;return qtrue;
}
