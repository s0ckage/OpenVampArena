/* Revision changes invalidate old decisions when course interpretation changes.
 * Small, atomic per-map records; failed/corrupt writes fall back to the bounded
 * BSP reader. No VFS decompression for an unchanged packed map on later starts. */
#define OVA_RACE_CACHE_BYTES 20
static int OVA_RaceCacheMagic(const byte *bytes) {
    static const char magic[]="OVARC004";int i;
    for(i=0;i<8;i++)if(bytes[i]!=(byte)magic[i])return 0;return 1;
}
static unsigned int OVA_RaceCacheDigest(const byte *bytes,const char *map) {
    unsigned int h=2166136261u;int i;
    for(i=0;i<16;i++){h^=bytes[i];h*=16777619u;}
    for(i=0;map[i];i++){h^=(unsigned char)map[i];h*=16777619u;}
    return h;
}
static void OVA_RaceCacheWord(byte *p,unsigned int v) {p[0]=v>>24;p[1]=v>>16;p[2]=v>>8;p[3]=v;}
static unsigned int OVA_RaceCacheValue(const byte *p) {
    return ((unsigned int)p[0]<<24)|((unsigned int)p[1]<<16)|((unsigned int)p[2]<<8)|p[3];
}
static void OVA_RaceCachePath(char *path,int size,const char *map) {
    Com_sprintf(path,size,"race-cache/%s.rec",map);
}
static void OVA_RaceCacheLoad(int index) {
    char path[128],bsp[MAX_QPATH];byte bytes[OVA_RACE_CACHE_BYTES];int checksum,n;
    if(trap_Cvar_VariableValue("ova_raceCacheApi")!=1)return;
    Com_sprintf(bsp,sizeof(bsp),"maps/%s.bsp",ovaRaceMapCache[index].map);
    if(!trap_OVA_RaceCacheKey(bsp,&checksum))return;
    ovaRaceMapCache[index].persistent=1;ovaRaceMapCache[index].checksum=checksum;
    OVA_RaceCachePath(path,sizeof(path),ovaRaceMapCache[index].map);
    n=trap_OVA_RaceCacheRead(path,bytes,sizeof(bytes));
    if(n!=sizeof(bytes) || !OVA_RaceCacheMagic(bytes) ||
       OVA_RaceCacheValue(bytes+8)!=(unsigned int)checksum ||
       OVA_RaceCacheValue(bytes+12)>1 ||
       OVA_RaceCacheValue(bytes+16)!=OVA_RaceCacheDigest(bytes,ovaRaceMapCache[index].map))return;
    ovaRaceMapCache[index].supported=OVA_RaceCacheValue(bytes+12);
}
static void OVA_RaceCacheSave(int index) {
    char path[128];byte bytes[OVA_RACE_CACHE_BYTES];
    if(!ovaRaceMapCache[index].persistent)return;
    memcpy(bytes,"OVARC004",8);
    OVA_RaceCacheWord(bytes+8,ovaRaceMapCache[index].checksum);
    OVA_RaceCacheWord(bytes+12,ovaRaceMapCache[index].supported);
    OVA_RaceCacheWord(bytes+16,OVA_RaceCacheDigest(bytes,ovaRaceMapCache[index].map));
    OVA_RaceCachePath(path,sizeof(path),ovaRaceMapCache[index].map);
    if(!trap_OVA_RaceCacheWrite(path,bytes,sizeof(bytes)))
        trap_Print("OVA Race capability cache not writable; using session cache.\n");
}
