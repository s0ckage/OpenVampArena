/* Fixed big-endian payload; strict length/version/key/checksum validation.
 * No scanf conversion counts (QVM bg_lib does not implement them). */
#define OVA_RECORD_ROUTES 128
#define OVA_RECORD_BYTES (8+64+64+OVA_RECORD_ROUTES*4+64)
static int OVA_RecordEqual(const void *a,const void *b,int n) {
    const byte *x=(const byte *)a,*y=(const byte *)b;int i;
    for (i = 0; i < n; i++) {
        if (x[i] != y[i])
            return 0;
    }
    return 1;
}
#ifndef Q3_VM
static inline void OVA_RecordEncode(byte *out,const char *key,const char *player,const int *times) {
    int i;ovaRuleSha_t sha;
    memcpy(out,"OVARACE1",8);memcpy(out+8,key,64);memcpy(out+72,player,64);
    for(i=0;i<OVA_RECORD_ROUTES;i++) {
        unsigned int t=times[i];byte *p=out+136+i*4;
        p[0]=t>>24;p[1]=t>>16;p[2]=t>>8;p[3]=t;
    }
    OVA_ShaInit(&sha);OVA_ShaWrite(&sha,out,OVA_RECORD_BYTES-64);
    {char hash[65];OVA_ShaFinish(&sha,hash);memcpy(out+OVA_RECORD_BYTES-64,hash,64);}
}
#endif
static int OVA_RecordDecode(const byte *in,int size,const char *key,const char *player,int *times) {
    int i;char hash[65];ovaRuleSha_t sha;
    if(size!=OVA_RECORD_BYTES || !OVA_RecordEqual(in,"OVARACE1",8) ||
        !OVA_RecordEqual(in+8,key,64) || !OVA_RecordEqual(in+72,player,64))return 0;
    OVA_ShaInit(&sha);OVA_ShaWrite(&sha,in,size-64);OVA_ShaFinish(&sha,hash);
    if(!OVA_RecordEqual(hash,in+size-64,64))return 0;
    for(i=0;i<OVA_RECORD_ROUTES;i++) {
        const byte *p=in+136+i*4;
        unsigned int t=((unsigned int)p[0]<<24)|((unsigned int)p[1]<<16)|((unsigned int)p[2]<<8)|p[3];
        if(t>86400000u)return 0;
    }
    for(i=0;i<OVA_RECORD_ROUTES;i++) {
        const byte *p=in+136+i*4;
        times[i]=((unsigned int)p[0]<<24)|((unsigned int)p[1]<<16)|((unsigned int)p[2]<<8)|p[3];
    }
    return 1;
}
