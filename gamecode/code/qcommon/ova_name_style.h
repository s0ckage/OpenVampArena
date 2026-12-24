#ifndef OVA_NAME_STYLE_H
#define OVA_NAME_STYLE_H
#define OVA_NAME_BOUNDARY 30 /* Internal chat segment boundary. Rejected in names and chat input. */
#define OVA_TEXT_STATIC (~0u)
#define OVA_NO_INK 0xffffffffu
#define OVA_PALETTE_INK 0x1000000u
typedef struct {
    unsigned int face, shade, background, nextBackground;
    int pulse, pending, flash;
} ovaNameInk_t;
int OVA_NameToken(const char *s, unsigned int *rgb);
void OVA_NameReset(ovaNameInk_t *ink);
void OVA_NameControl(ovaNameInk_t *ink,char code,unsigned int rgb);
float OVA_NameOpacity(int pulse,unsigned int time);
/* Canonical text traversal. Raw bytes, rendered cells and protocol capacity are
 * separate. Both OSP half-cycles are measured; hidden spans occupy no cell.
 * Input polling/scancode traversal is deliberately outside this text parser. */
#include "ova_name_limits.h"
typedef struct {unsigned int scalar,face,shade,background;int pulse;} ovaTextGlyph_t;
typedef struct {const char *cursor;ovaNameInk_t ink;unsigned int phase;} ovaTextCursor_t;
unsigned int OVA_TextScalar(const char **cursor);
int OVA_TextEncode(unsigned int scalar,char out[4]);
int OVA_TextSpan(const char *text);
void OVA_TextBegin(ovaTextCursor_t *cursor,const char *text,unsigned int phase);
int OVA_TextNext(ovaTextCursor_t *cursor,ovaTextGlyph_t *glyph);
int OVA_TextVisible(const char *text);
int OVA_TextStaticVisible(const char *text);
int OVA_TextValidate(const char *text,int rawLimit,int visibleLimit,int allowEmpty);
void OVA_TextPlain(char *out,int capacity,const char *text);
int OVA_TextPrepare(const char *text,ovaTextGlyph_t *first,ovaTextGlyph_t *second,int capacity,int counts[2]);
void OVA_TextInk(unsigned int value,const float *base,float alpha,float *color);
int OVA_TextClip(char *out,int capacity,const char *text,int limit,int plain);
#ifdef OVA_NAME_STYLE_IMPLEMENTATION
/* The same token boundaries are used for validation, drawing and clipping.
 * Original OSP consumes a malformed RGB introducer; strict identity validation
 * rejects it. No lookahead beyond the terminator. */
int OVA_NameToken(const char *s, unsigned int *rgb) {
    unsigned int value = 0;
    int i, digit;
    if (*s != '^') return 0;
    switch (s[1]) {
    case '0': case '1': case '2': case '3': case '4':
    case '5': case '6': case '7': case '8': case '9':
    case 'B': case 'b': case 'F': case 'f': case 'N': case 'n': case 'Z':
        return 2;
    case 'X': case 'x': case '#': case 'Y': case 'y':
        for (i = 2; i < 8; ++i) {
            int c = (unsigned char)s[i];
            if (c >= '0' && c <= '9') digit = c - '0';
            else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
            else {if(rgb)*rgb=OVA_NO_INK;return s[1]=='x' || s[1]=='X' ? 2 : 0;}
            value = (value << 4) | digit;
        }
        if (rgb) *rgb = value;
        return 8;
    default:
        return 0;
    }
}

void OVA_NameReset(ovaNameInk_t *ink) {
    ink->face = ink->shade = ink->background = ink->nextBackground = OVA_NO_INK;
    ink->pulse = ink->pending = ink->flash = 0;
}
void OVA_NameControl(ovaNameInk_t *ink, char code, unsigned int rgb) {
    if (code == 'x' || code == 'X') {
        if(rgb!=OVA_NO_INK){ink->shade=rgb;ink->pending=1;}
    }
    else if (code == '#') {
        ink->face = rgb;
        ink->pending = 0;
    } else if (code == 'Y') {
        ink->background = rgb;
        ink->nextBackground = OVA_NO_INK;
    } else if (code == 'y') {
        ink->nextBackground = rgb;
    } else if (code == 'Z') {
        ink->background = ink->nextBackground = OVA_NO_INK;
    } else if (code == 'N') {
        ink->pulse = ink->flash = 0;
        ink->background = ink->nextBackground = OVA_NO_INK;
        if(ink->pending)ink->face=ink->shade;
        ink->pending=0;
    } else if (code >= '0' && code <= '9') {
        ink->face=OVA_PALETTE_INK | (code-'0');ink->pending=0;
    } else if (code == 'n') {
        /* Lowercase n is consumed by OSP but is not uppercase N's reset. */
    } else if (code == 'F' || code == 'f') {
        ink->flash = code;
    } else {
        if ((code == 'B' || code == 'b') && ink->pending){
            ink->face=ink->shade;ink->pending=0;
        }
        ink->pulse = code;
    }
}
float OVA_NameOpacity(int pulse, unsigned int time) {
    unsigned int phase;
    if (!pulse) return 1.0f;
    if (pulse == 'F') return !(time & 512);
    if (pulse == 'f') return !!(time & 512);
    phase = time & 2047;
    if (phase > 1024) phase = 2047 - phase;
    return pulse == 'B' ? 0.3f + phase / 1463.0f : phase / 1024.0f;
}

static int OVA_NameHidden(const ovaNameInk_t *ink, unsigned int phase) {
    return phase != OVA_TEXT_STATIC &&
        ((ink->flash == 'F' && (phase & 512)) || (ink->flash == 'f' && !(phase & 512)));
}

unsigned int OVA_TextScalar(const char **cursor) {
    const unsigned char *s=(const unsigned char*)*cursor;unsigned int cp;int n,i;
    if(!s || !*s)return 0;
    if(*s<128){*cursor=(const char*)(s+1);return *s;}
    if(*s>=0xc2 && *s<=0xdf){cp=*s&31;n=2;}
    else if(*s>=0xe0 && *s<=0xef){cp=*s&15;n=3;}
    else if(*s>=0xf0 && *s<=0xf4){cp=*s&7;n=4;}
    else {*cursor=(const char*)(s+1);return 0xfffd;}
    for(i=1;i<n;i++)if(!s[i] || (s[i]&0xc0)!=0x80){*cursor=(const char*)(s+1);return 0xfffd;}
    if((n==3 && s[0]==0xe0 && s[1]<0xa0) || (n==3 && s[0]==0xed && s[1]>=0xa0) ||
       (n==4 && s[0]==0xf0 && s[1]<0x90) || (n==4 && s[0]==0xf4 && s[1]>=0x90)){
        *cursor=(const char*)(s+1);return 0xfffd;
    }
    for(i=1;i<n;i++)cp=(cp<<6)|(s[i]&63);
    *cursor=(const char*)(s+n);return cp;
}
int OVA_TextEncode(unsigned int cp,char out[4]) {
    if(cp<128){out[0]=(char)cp;return 1;}
    if(cp<0x800){out[0]=(char)(0xc0|(cp>>6));out[1]=(char)(0x80|(cp&63));return 2;}
    if(cp>=0xd800 && cp<=0xdfff)return 0;
    if(cp<0x10000){out[0]=(char)(0xe0|(cp>>12));out[1]=(char)(0x80|((cp>>6)&63));out[2]=(char)(0x80|(cp&63));return 3;}
    if(cp<=0x10ffff){out[0]=(char)(0xf0|(cp>>18));out[1]=(char)(0x80|((cp>>12)&63));out[2]=(char)(0x80|((cp>>6)&63));out[3]=(char)(0x80|(cp&63));return 4;}
    return 0;
}
int OVA_TextSpan(const char *text) {
    const char *next=text;int n=OVA_NameToken(text,0);
    if(n)return n;OVA_TextScalar(&next);return (int)(next-text);
}
void OVA_TextBegin(ovaTextCursor_t *cursor,const char *text,unsigned int phase) {
    cursor->cursor=text?text:"";cursor->phase=phase;OVA_NameReset(&cursor->ink);
}
int OVA_TextNext(ovaTextCursor_t *cursor,ovaTextGlyph_t *glyph) {
    while(*cursor->cursor){
        unsigned int rgb=0,cp;
        int token;
        if (*cursor->cursor == OVA_NAME_BOUNDARY) {
            OVA_NameReset(&cursor->ink);
            ++cursor->cursor;
            continue;
        }
        token=OVA_NameToken(cursor->cursor,&rgb);
        if(token){
            char code=cursor->cursor[1];
            int hidden=OVA_NameHidden(&cursor->ink,cursor->phase);
            /* Original OSP skips hidden spans, including their color/pulse
             * changes, until an F/f/N branch boundary. */
            if(!hidden || code=='F' || code=='f' || code=='N')OVA_NameControl(&cursor->ink,code,rgb);
            cursor->cursor+=token;continue;
        }
        cp=OVA_TextScalar(&cursor->cursor);
        if(cp<32 || (cp>=127 && cp<=159))continue;
        if(OVA_NameHidden(&cursor->ink,cursor->phase))continue;
        glyph->scalar = cp;
        glyph->face = cursor->ink.face;
        glyph->shade = cursor->ink.shade;
        glyph->pulse = cursor->phase == OVA_TEXT_STATIC ? 0 : cursor->ink.pulse;
        glyph->background = cursor->ink.nextBackground == OVA_NO_INK ?
            cursor->ink.background : cursor->ink.nextBackground;
        cursor->ink.nextBackground = OVA_NO_INK;
        return 1;
    }
    return 0;
}
int OVA_TextPrepare(const char *text,ovaTextGlyph_t *first,ovaTextGlyph_t *second,int capacity,int counts[2]) {
    int phase,n;ovaTextCursor_t cursor;ovaTextGlyph_t glyph,*dest;
    for(phase=0;phase<2;phase++){
        OVA_TextBegin(&cursor,text,phase?512:0);dest=phase?second:first;n=0;
        while(OVA_TextNext(&cursor,&glyph)){if(dest && n<capacity)dest[n]=glyph;n++;}
        counts[phase]=n;
    }
    return counts[0]>counts[1]?counts[0]:counts[1];
}
int OVA_TextVisible(const char *text) {int counts[2];return OVA_TextPrepare(text,0,0,0,counts);}
int OVA_TextStaticVisible(const char *text) {
    ovaTextCursor_t cursor;
    ovaTextGlyph_t glyph;
    int count = 0;
    OVA_TextBegin(&cursor, text, OVA_TEXT_STATIC);
    while (OVA_TextNext(&cursor, &glyph)) count++;
    return count;
}
int OVA_TextValidate(const char *text,int rawLimit,int visibleLimit,int allowEmpty) {
    const char *p=text,*start;unsigned int cp;int bytes,token;
    if(!text || rawLimit<0 || visibleLimit<0)return 0;
    for(bytes=0;bytes<=rawLimit && text[bytes];bytes++);
    if(bytes>rawLimit || (!bytes && !allowEmpty))return 0;
    if(bytes && (text[0]==' ' || text[0]=='\t' || text[bytes-1]==' ' || text[bytes-1]=='\t'))return 0;
    while(*p){
        if(*p=='^'){
            token=OVA_NameToken(p,0);
            if(!token || ((p[1]=='X'||p[1]=='x') && token!=8))return 0;
            p+=token;continue;
        }
        start=p;cp=OVA_TextScalar(&p);
        if((cp==0xfffd && p-start==1) || cp<32 || (cp>=127 && cp<=159) || cp=='"' || cp==';' || cp=='\\' ||
           cp==0x200b || cp==0x200c || cp==0x200d || cp==0x2028 || cp==0x2029 || cp==0x202d || cp==0x202e ||
           (cp>=0x2066 && cp<=0x2069) || cp==0xfeff)return 0;
    }
    bytes=OVA_TextVisible(text);return bytes<=visibleLimit && (allowEmpty || bytes>0);
}
void OVA_TextPlain(char *out,int capacity,const char *text) {
    ovaTextCursor_t cursor;ovaTextGlyph_t glyph;int used=0,n,i;char encoded[4];
    if(!out || capacity<=0)return;
    OVA_TextBegin(&cursor,text,OVA_TEXT_STATIC);
    while(OVA_TextNext(&cursor,&glyph)){
        unsigned int cp=glyph.scalar;
        if(cp=='^')continue;
        if(cp=='"' || cp=='\\' || cp==';' || cp==0xfffd)cp='_';
        n=OVA_TextEncode(cp,encoded);if(used+n>=capacity)break;
        for(i=0;i<n;i++)out[used++]=encoded[i];
    }
    out[used]=0;
}
void OVA_TextInk(unsigned int value,const float *base,float alpha,float *color) {
    int i;
    if(value==OVA_NO_INK)for(i=0;i<3;i++)color[i]=base[i];
    else if(value&OVA_PALETTE_INK){
        unsigned int index=value&15;
        for(i=0;i<3;i++)color[i]=index==9?.5f:g_color_table[index<9?index:7][i];
    }else{color[0]=((value>>16)&255)/255.f;color[1]=((value>>8)&255)/255.f;color[2]=(value&255)/255.f;}
    color[3]=alpha;
}

/* Compatibility output for consumers requiring an encoded string. Hot player
 * rows draw prepared glyphs directly and never round-trip through this API. */
int OVA_TextClip(char *out,int capacity,const char *text,int limit,int plain) {
    int total=plain?OVA_TextStaticVisible(text):OVA_TextVisible(text),used=0,keep,n,visible=0,counts[2]={0,0},phase,token,stop=0;
    const char *next;unsigned int rgb;ovaTextCursor_t cursor[2];ovaTextGlyph_t glyph;
    if(capacity<=0)return 0;out[0]=0;if(limit<=0 || !total)return 0;
    keep=total>limit?(limit>3?limit-3:0):total;
    if(plain){
        char bytes[4];
        OVA_TextBegin(&cursor[0],text,OVA_TEXT_STATIC);
        while(visible<keep && OVA_TextNext(&cursor[0],&glyph)){
            if(glyph.scalar=='^')continue;
            if(glyph.scalar=='"' || glyph.scalar=='\\' || glyph.scalar==';')glyph.scalar='_';
            n=OVA_TextEncode(glyph.scalar,bytes);if(used+n>=capacity){stop=1;break;}
            memcpy(out+used,bytes,n);used+=n;visible++;
        }
    }else{
        OVA_TextBegin(&cursor[0],text,0);OVA_TextBegin(&cursor[1],text,512);
        while(*text){
            rgb=0;token=OVA_NameToken(text,&rgb);next=text;
            if(token)next+=token;else OVA_TextScalar(&next);
            n=(int)(next-text);
            if(!token){
                for(phase=0;phase<2;phase++){
                    int hidden=OVA_NameHidden(&cursor[phase].ink,phase*512u);
                    if(!hidden && counts[phase]>=keep)stop=1;
                }
                if(stop)break;
            }
            if(used+n>=capacity-(total>limit?7:0)){stop=1;break;}
            memcpy(out+used,text,n);used+=n;
            for(phase=0;phase<2;phase++){
                int hidden=OVA_NameHidden(&cursor[phase].ink,phase*512u);
                if(token){if(!hidden || text[1]=='F' || text[1]=='f' || text[1]=='N')OVA_NameControl(&cursor[phase].ink,text[1],rgb);}
                else if(!hidden)counts[phase]++;
            }
            text=next;
        }
        visible=counts[0]>counts[1]?counts[0]:counts[1];
    }
    if(total>limit || stop){
        if(!plain && used+4<capacity){memcpy(out+used,"^N^7",4);used+=4;}
        for(n=0;n<3 && visible<limit && used+1<capacity;n++,visible++)out[used++]='.';
    }
    out[used]=0;return OVA_TextVisible(out);
}
/* One complete flash phase gives a stable label and includes shared text once.
 * Render controls can expand a formatted string, so copy the visible scalars
 * directly to keep long Unicode names intact. */
void OVA_PlainPlayerName(char *out, int capacity, const char *name) {
    ovaTextCursor_t cursor;
    ovaTextGlyph_t glyph;
    int count[2], used = 0;

    if (capacity <= 0) return;
    OVA_TextPrepare(name, NULL, NULL, 0, count);
    OVA_TextBegin(&cursor, name, count[1] > count[0] ? 512u : 0u);
    while (OVA_TextNext(&cursor, &glyph)) {
        char bytes[4];
        unsigned int scalar = glyph.scalar;
        int length;
        if (scalar == '^') continue;
        if (scalar == '"' || scalar == '\\' || scalar == ';' || scalar == 0xfffd)
            scalar = '_';
        length = OVA_TextEncode(scalar, bytes);
        if (used + length >= capacity) break;
        memcpy(out + used, bytes, length);
        used += length;
    }
    out[used] = 0;
}
#endif
#endif
