/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_AWARD_WIRE_H
#define OVA_AWARD_WIRE_H

#define OVA_AWARD_COUNTER_MAX 1000000000
#define OVA_AWARD_LEGACY_COUNT 48
#define OVA_AWARD_HEADER_BYTES 16
#define OVA_AWARD_WIRE_BYTES (OVA_AWARD_HEADER_BYTES+8*OVA_STAT_COUNT+OVA_AWARD_STORE_NAME_BYTES+64)
#define OVA_AWARD_BANK_DELTA 2

static unsigned int OVA_AwardWord(const byte *p) {
    return ((unsigned int)p[0]<<24)|((unsigned int)p[1]<<16)|((unsigned int)p[2]<<8)|p[3];
}

static void OVA_AwardPutWord(byte *p, unsigned int value) {
    p[0]=(byte)(value>>24);p[1]=(byte)(value>>16);p[2]=(byte)(value>>8);p[3]=(byte)value;
}

static unsigned int OVA_AwardCounterMerge(unsigned int current,unsigned int incoming,int maximum) {
    return maximum ? MAX(current,incoming) : current+MIN(incoming,OVA_AWARD_COUNTER_MAX-current);
}

/* Check the original seal before expanding old names or absent counters.
 * The caller receives the current field layout without changing any file. */
static qboolean OVA_AwardNormalize(byte *wire,int length) {
    char hash[65],name[MAX_NAME_LENGTH];
    ovaRuleSha_t sha;
    unsigned int count;
    int i;
    if(length<OVA_AWARD_HEADER_BYTES+64 || length>OVA_AWARD_WIRE_BYTES)return qfalse;
    count=OVA_AwardWord(wire+12);
    if(OVA_AwardWord(wire)!=OVA_AWARD_STORE_MAGIC || !OVA_AwardWord(wire+4) ||
       OVA_AwardWord(wire+4)>0x7fffffffu || OVA_AwardWord(wire+8)>0x7fffffffu ||
       (count!=OVA_STAT_COUNT && count!=OVA_AWARD_LEGACY_COUNT))return qfalse;
    if(length!=OVA_AWARD_WIRE_BYTES || count!=OVA_STAT_COUNT) {
        if(length!=OVA_AWARD_HEADER_BYTES+8*(int)count+MAX_NAME_LENGTH+64)return qfalse;
    }
    OVA_ShaInit(&sha);OVA_ShaWrite(&sha,wire,length-64);OVA_ShaFinish(&sha,hash);
    for(i=0;i<64;i++)if((byte)hash[i]!=wire[length-64+i])return qfalse;
    for(i=0;i<2*(int)count;i++)if(OVA_AwardWord(wire+16+4*i)>OVA_AWARD_COUNTER_MAX)return qfalse;
    if(length!=OVA_AWARD_WIRE_BYTES) {
        memcpy(name,wire+16+8*count,sizeof(name));
        memmove(wire+16+4*OVA_STAT_COUNT,wire+16+4*count,4*count);
        memset(wire+16+4*count,0,4*(OVA_STAT_COUNT-count));
        memset(wire+16+4*(OVA_STAT_COUNT+count),0,
               OVA_AWARD_WIRE_BYTES-16-4*(OVA_STAT_COUNT+count));
        memcpy(wire+16+8*OVA_STAT_COUNT,name,sizeof(name));
        OVA_AwardPutWord(wire+12,OVA_STAT_COUNT);
    }
    return qtrue;
}
#endif
