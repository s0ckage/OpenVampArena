#ifndef OVA_RX097_ENGINE_UTF8_H
#define OVA_RX097_ENGINE_UTF8_H
static int OVA097_Utf8Continuation(unsigned char c){return (c&0xC0)==0x80;}
static unsigned int OVA097_Utf8Decode(const char **cursor){
    const unsigned char *s=(const unsigned char*)*cursor;unsigned int cp;int n,i;
    if(!*s)return 0;
    if(*s<0x80){*cursor=(const char*)(s+1);return *s;}
    if(*s>=0xC2&&*s<=0xDF){cp=*s&0x1F;n=2;}
    else if(*s>=0xE0&&*s<=0xEF){cp=*s&0x0F;n=3;}
    else if(*s>=0xF0&&*s<=0xF4){cp=*s&7;n=4;}
    else{*cursor=(const char*)(s+1);return 0xFFFD;}
    for(i=1;i<n;i++)if(!s[i]||!OVA097_Utf8Continuation(s[i])){*cursor=(const char*)(s+1);return 0xFFFD;}
    if((n==3&&s[0]==0xE0&&s[1]<0xA0)||(n==3&&s[0]==0xED&&s[1]>=0xA0)||
       (n==4&&s[0]==0xF0&&s[1]<0x90)||(n==4&&s[0]==0xF4&&s[1]>=0x90)){
        *cursor=(const char*)(s+1);return 0xFFFD;
    }
    for(i=1;i<n;i++)cp=(cp<<6)|(s[i]&0x3F);
    *cursor=(const char*)(s+n);return cp;
}
#ifndef OVA_UTF8_DECODER_ONLY
static int OVA097_Utf8Encode(unsigned int cp,char out[4]){
    if(cp<0x80){out[0]=(char)cp;return 1;}
    if(cp<0x800){out[0]=(char)(0xC0|(cp>>6));out[1]=(char)(0x80|(cp&0x3F));return 2;}
    if(cp>=0xD800&&cp<=0xDFFF)return 0;
    if(cp<0x10000){out[0]=(char)(0xE0|(cp>>12));out[1]=(char)(0x80|((cp>>6)&0x3F));out[2]=(char)(0x80|(cp&0x3F));return 3;}
    if(cp<=0x10FFFF){out[0]=(char)(0xF0|(cp>>18));out[1]=(char)(0x80|((cp>>12)&0x3F));out[2]=(char)(0x80|((cp>>6)&0x3F));out[3]=(char)(0x80|(cp&0x3F));return 4;}
    return 0;
}
static int OVA097_Utf8Next(const char *s,int pos,int len){
    if(pos>=len)return len;pos++;while(pos<len&&OVA097_Utf8Continuation((unsigned char)s[pos]))pos++;return pos;
}
static int OVA097_Utf8Prev(const char *s,int pos){
    if(pos<=0)return 0;pos--;while(pos>0&&OVA097_Utf8Continuation((unsigned char)s[pos]))pos--;return pos;
}
static int OVA097_Utf8Count(const char *s,int begin,int end){
    int count=0,pos=begin;while(pos<end){pos=OVA097_Utf8Next(s,pos,end);count++;}return count;
}
#endif /* OVA_UTF8_DECODER_ONLY */
#endif
