#ifndef OVA_RX097_CGAME_UTF8_H
#define OVA_RX097_CGAME_UTF8_H
static int OVA097_CGScalarBytes(const char *text) {
    const unsigned char *s=(const unsigned char *)text;int n,i;
    if(*s<0x80)return 1;
    if(*s>=0xc2&&*s<=0xdf)n=2;
    else if(*s>=0xe0&&*s<=0xef)n=3;
    else if(*s>=0xf0&&*s<=0xf4)n=4;
    else return 1;
    for(i=1;i<n;i++)if(!s[i]||(s[i]&0xc0)!=0x80)return 1;
    if((n==3&&s[0]==0xe0&&s[1]<0xa0)||(n==3&&s[0]==0xed&&s[1]>=0xa0)||
       (n==4&&s[0]==0xf0&&s[1]<0x90)||(n==4&&s[0]==0xf4&&s[1]>=0x90))return 1;
    return n;
}
static void OVA097_CGStripColors(char *out,int outSize,const char *text) {
    int bytes,used=0;
    if(!out||outSize<1)return;if(!text){out[0]=0;return;}
    while(*text){
        int token=OVA_NameToken(text,NULL);if(token){text+=token;continue;}
        bytes=OVA097_CGScalarBytes(text);
        if((unsigned char)*text<32||(unsigned char)*text==127){text+=bytes;continue;}
        if(used+bytes>=outSize)break;memcpy(out+used,text,bytes);used+=bytes;text+=bytes;
    }
    out[used]=0;
}
#endif
