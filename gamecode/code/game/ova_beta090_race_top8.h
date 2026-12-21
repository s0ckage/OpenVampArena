#include "../qcommon/ova_name_limits.h"
/* Bounded map/course/rules leaderboard. GAME decodes display rows.
 * The archive worker owns merging and encoding. */
#define OVA_TOP8_COUNT 8
#define OVA_TOP8_LEGACY_BYTES (8+64+OVA_TOP8_COUNT*132+64)
#define OVA_TOP8_BYTES (8+64+OVA_TOP8_COUNT*136+64)
typedef struct {int time;char player[65],name[OVA_NAME_PERSIST_CAPACITY];} ovaRaceTop_t;
static int OVA_Top8Before(const ovaRaceTop_t *a,const ovaRaceTop_t *b) {
    return !b->time || a->time<b->time ||
        (a->time==b->time && strcmp(a->player,b->player)<0);
}
#ifndef Q3_VM
static inline int OVA_Top8Update(ovaRaceTop_t *top,const char *player,const char *name,int time) {
    ovaRaceTop_t row;int i,j,old=-1;
    if(time<1 || time>86400000 || strlen(player)!=64)return 0;
    for(i=0;i<8;i++)if(top[i].time && !strcmp(top[i].player,player))old=i;
    if(old>=0 && top[old].time<=time)return 0;
    if(old>=0) {for(i=old;i<7;i++)top[i]=top[i+1];memset(&top[7],0,sizeof(top[7]));}
    memset(&row,0,sizeof(row));row.time=time;
    memcpy(row.player,player,64);memcpy(row.name,name,strlen(name)+1);
    for(i=0;i<8;i++)if(OVA_Top8Before(&row,&top[i])) {
        for (j = OVA_TOP8_COUNT - 1; j > i; j--)
            top[j] = top[j - 1];
        top[i] = row;
        return 1;
    }
    return 0;
}
static inline void OVA_Top8Encode(byte *bytes,const char *key,const ovaRaceTop_t *top) {
    int i;ovaRuleSha_t sha;char digest[65];
    memset(bytes,0,OVA_TOP8_BYTES);memcpy(bytes,"OVATOP82",8);memcpy(bytes+8,key,64);
    for(i=0;i<8;i++) {
        byte *p=bytes+72+136*i;unsigned int t=top[i].time;
        p[0]=t>>24;p[1]=t>>16;p[2]=t>>8;p[3]=t;
        if(t){memcpy(p+4,top[i].player,64);memcpy(p+68,top[i].name,OVA_NAME_PERSIST_CAPACITY);}
    }
    OVA_ShaInit(&sha);OVA_ShaWrite(&sha,bytes,OVA_TOP8_BYTES-64);OVA_ShaFinish(&sha,digest);
    memcpy(bytes+OVA_TOP8_BYTES-64,digest,64);
}
#endif
static int OVA_Top8DecodeLegacy(const byte *bytes,int size,const char *key,ovaRaceTop_t *top) {
    int i,j,empty=0;ovaRuleSha_t sha;char digest[65];ovaRaceTop_t parsed[8];
    if(size!=OVA_TOP8_LEGACY_BYTES || !OVA_RecordEqual(bytes,"OVATOP81",8) || !OVA_RecordEqual(bytes+8,key,64))return 0;
    OVA_ShaInit(&sha);OVA_ShaWrite(&sha,bytes,size-64);OVA_ShaFinish(&sha,digest);
    if(!OVA_RecordEqual(bytes+size-64,digest,64))return 0;
    memset(parsed,0,sizeof(parsed));
    for(i=0;i<8;i++) {
        const byte *p=bytes+72+132*i;
        unsigned int t=((unsigned int)p[0]<<24)|((unsigned int)p[1]<<16)|((unsigned int)p[2]<<8)|p[3];
        if(t>86400000u)return 0;
        if(!t){empty=1;for(j=4;j<132;j++)if(p[j])return 0;continue;}
        if(empty || p[131])return 0;
        for(j=0;j<64;j++)if(!((p[4+j]>='0' && p[4+j]<='9') || (p[4+j]>='a' && p[4+j]<='f')))return 0;
        parsed[i].time=t;memcpy(parsed[i].player,p+4,64);memcpy(parsed[i].name,p+68,64);
        for(j=0;j<i;j++)if(!strcmp(parsed[j].player,parsed[i].player))return 0;
        if(i && OVA_Top8Before(&parsed[i],&parsed[i-1]))return 0;
    }
    memcpy(top,parsed,sizeof(parsed));return 1;
}

static int OVA_Top8DecodeCurrent(const byte *bytes,int size,const char *key,ovaRaceTop_t *top) {
    int i,j,empty=0;ovaRuleSha_t sha;char digest[65];ovaRaceTop_t parsed[8];
    if(size!=OVA_TOP8_BYTES || !OVA_RecordEqual(bytes,"OVATOP82",8) || !OVA_RecordEqual(bytes+8,key,64))return 0;
    OVA_ShaInit(&sha);OVA_ShaWrite(&sha,bytes,size-64);OVA_ShaFinish(&sha,digest);
    if(!OVA_RecordEqual(bytes+size-64,digest,64))return 0;
    memset(parsed,0,sizeof(parsed));
    for(i=0;i<8;i++) {
        const byte *p=bytes+72+136*i;
        unsigned int t=((unsigned int)p[0]<<24)|((unsigned int)p[1]<<16)|((unsigned int)p[2]<<8)|p[3];
        if(t>86400000u)return 0;
        if(!t){empty=1;for(j=4;j<136;j++)if(p[j])return 0;continue;}
        if(empty || p[132] || p[133] || p[134] || p[135])return 0;
        for(j=0;j<64;j++)if(!((p[4+j]>='0' && p[4+j]<='9') || (p[4+j]>='a' && p[4+j]<='f')))return 0;
        parsed[i].time=t;memcpy(parsed[i].player,p+4,64);memcpy(parsed[i].name,p+68,OVA_NAME_PERSIST_CAPACITY);
        for(j=0;j<i;j++)if(!strcmp(parsed[j].player,parsed[i].player))return 0;
        if(i && OVA_Top8Before(&parsed[i],&parsed[i-1]))return 0;
    }
    memcpy(top,parsed,sizeof(parsed));return 1;
}

static int OVA_Top8Decode(const byte *bytes,int size,const char *key,ovaRaceTop_t *top) {
    /* Verify the original checksum/order/identity before accepting old labels.
     * Existing files remain readable; only confirmed finishes write v2. */
    if(size==OVA_TOP8_LEGACY_BYTES)return OVA_Top8DecodeLegacy(bytes,size,key,top);
    return OVA_Top8DecodeCurrent(bytes,size,key,top);
}
