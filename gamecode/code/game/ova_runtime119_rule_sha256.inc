/* SHA-256 for stable rule metadata. Original implementation of the public
 * FIPS180-4 algorithm; fixed storage, unsigned32 arithmetic, no external library. */
#define OVA_SHA_ROR(x,n) (((x)>>(n))|((x)<<(32-(n))))
typedef struct {
    unsigned int h[8],bytes;
    byte block[64];
    int used;
} ovaRuleSha_t;
typedef char ovaRuleUnsignedMustBe32[sizeof(unsigned int)==4?1:-1];
static const unsigned int ovaShaK[64]={
 0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
 0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
 0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
 0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
 0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
 0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
 0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
 0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
};
static void OVA_ShaBlock(ovaRuleSha_t *s) {
    unsigned int w[64],a,b,c,d,e,f,g,h,t1,t2,x,y;
    int i;
    for(i=0;i<16;i++)w[i]=((unsigned int)s->block[4*i]<<24)|
        ((unsigned int)s->block[4*i+1]<<16)|((unsigned int)s->block[4*i+2]<<8)|s->block[4*i+3];
    for(i=16;i<64;i++) {
        x=w[i-15];y=w[i-2];
        w[i]=w[i-16]+(OVA_SHA_ROR(x,7)^OVA_SHA_ROR(x,18)^(x>>3))+w[i-7]+
            (OVA_SHA_ROR(y,17)^OVA_SHA_ROR(y,19)^(y>>10));
    }
    a=s->h[0];b=s->h[1];c=s->h[2];d=s->h[3];e=s->h[4];f=s->h[5];g=s->h[6];h=s->h[7];
    for(i=0;i<64;i++) {
        t1=h+(OVA_SHA_ROR(e,6)^OVA_SHA_ROR(e,11)^OVA_SHA_ROR(e,25))+
            ((e&f)^((~e)&g))+ovaShaK[i]+w[i];
        t2=(OVA_SHA_ROR(a,2)^OVA_SHA_ROR(a,13)^OVA_SHA_ROR(a,22))+
            ((a&b)^(a&c)^(b&c));
        h=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;
    }
    s->h[0]+=a;s->h[1]+=b;s->h[2]+=c;s->h[3]+=d;
    s->h[4]+=e;s->h[5]+=f;s->h[6]+=g;s->h[7]+=h;
}
static void OVA_ShaInit(ovaRuleSha_t *s) {
    static const unsigned int initial[8]={0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,
        0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u};
    memset(s,0,sizeof(*s));memcpy(s->h,initial,sizeof(initial));
}
static void OVA_ShaWrite(ovaRuleSha_t *s,const void *data,int count) {
    const byte *p=(const byte *)data;
    while(count-->0) {
        s->block[s->used++]=*p++;s->bytes++;
        if(s->used==64){OVA_ShaBlock(s);s->used=0;}
    }
}
static void OVA_ShaWord(ovaRuleSha_t *s,unsigned int value) {
    byte bytes[4];
    bytes[0]=(byte)(value>>24);bytes[1]=(byte)(value>>16);
    bytes[2]=(byte)(value>>8);bytes[3]=(byte)value;OVA_ShaWrite(s,bytes,4);
}
static void OVA_ShaString(ovaRuleSha_t *s,const char *value) {
    int length=(int)strlen(value);
    OVA_ShaWord(s,(unsigned int)length);OVA_ShaWrite(s,value,length);
}
static void OVA_ShaFinish(ovaRuleSha_t *s,char out[65]) {
    unsigned int bits=s->bytes*8, highBits=s->bytes>>29;
    int i,n;
    byte mark=0x80,zero=0;
    static const char hex[]="0123456789abcdef";
    OVA_ShaWrite(s,&mark,1);
    while(s->used!=56)OVA_ShaWrite(s,&zero,1);
    OVA_ShaWord(s,highBits);OVA_ShaWord(s,bits);
    for(i=0;i<8;i++)for(n=0;n<8;n++)out[i*8+n]=hex[(s->h[i]>>(28-n*4))&15];
    out[64]=0;
}
