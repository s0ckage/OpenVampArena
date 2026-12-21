#include "../qcommon/ova_name_style.h"
#ifndef OVA_RX097_UTF8_H
#define OVA_RX097_UTF8_H

#ifdef OVA097_UTF8_DECLARATIONS_ONLY
int OVA097_Utf8Field(const char *value,int maxBytes,int maxVisible,int allowEmpty);
int OVA097_Utf8ChatCopy(char *out,int outSize,const char *value);
void OVA097_HexEncode(const char *value,char *out,int outSize);
int OVA097_HexDecode(const char *hex,char *out,int outSize);
#else

/* Protocol-safe UTF-8 validation for identity fields.  Limits are bytes on
 * the wire plus Unicode scalar values for the requested visible limit. */
int OVA097_Utf8Field(const char *value,int maxBytes,int maxVisible,int allowEmpty) {
    return OVA_TextValidate(value,maxBytes,maxVisible,allowEmpty);
}

/* Copies only complete, strictly valid UTF-8 scalar values.  The byte limit is
 * the real destination/wire limit, never a character count.  A straight ASCII
 * quote cannot be represented inside the legacy quoted server command, so it
 * is normalized to U+201D (RIGHT DOUBLE QUOTATION MARK). */
int OVA097_Utf8ChatCopy(char *out,int outSize,const char *value) {
    const char *p=value,*start;int used=0,bytes;unsigned int cp;
    if(!out || outSize<1 || !value)return 0;
    while(*p) {
        start=p;cp=OVA_TextScalar(&p);
        if((cp==0xfffd && p-start==1) || cp<0x20 || cp==0x7f ||
           (cp>=0x80&&cp<=0x9f) || cp==0x200b || cp==0x200c || cp==0x200d ||
           cp==0x2028 || cp==0x2029 || cp==0x202d || cp==0x202e ||
           (cp>=0x2066&&cp<=0x2069) || cp==0xfeff){out[0]=0;return 0;}
        if(cp=='"') {
            if(used+3>=outSize)break;
            out[used++]=(char)0xe2;out[used++]=(char)0x80;out[used++]=(char)0x9d;
            continue;
        }
        bytes=(int)(p-start);if(used+bytes>=outSize)break;
        memcpy(out+used,start,bytes);used+=bytes;
    }
    out[used]=0;return 1;
}

void OVA097_HexEncode(const char *value,char *out,int outSize) {
    static const char digits[]="0123456789abcdef";int i,n=(int)strlen(value);
    if(outSize<1)return;if(n*2+1>outSize){out[0]=0;return;}
    for(i=0;i<n;i++){unsigned char c=(unsigned char)value[i];out[i*2]=digits[c>>4];out[i*2+1]=digits[c&15];}
    out[n*2]=0;
}

int OVA097_HexDecode(const char *hex,char *out,int outSize) {
    int i,n,hi,lo;if(!hex || !out || outSize<1)return 0;n=(int)strlen(hex);
    if(!strcmp(hex,"-")){out[0]=0;return 1;}
    if(!n || (n&1) || n/2>=outSize)return 0;
    for(i=0;i<n;i+=2) {
        hi=hex[i]>='0'&&hex[i]<='9'?hex[i]-'0':hex[i]>='a'&&hex[i]<='f'?hex[i]-'a'+10:-1;
        lo=hex[i+1]>='0'&&hex[i+1]<='9'?hex[i+1]-'0':hex[i+1]>='a'&&hex[i+1]<='f'?hex[i+1]-'a'+10:-1;
        if(hi<0 || lo<0)return 0;out[i/2]=(char)((hi<<4)|lo);
    }
    out[n/2]=0;return 1;
}

#endif /* OVA097_UTF8_DECLARATIONS_ONLY */

#endif
