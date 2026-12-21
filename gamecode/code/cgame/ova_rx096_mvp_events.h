#include "../qcommon/ova_0975_round_timing.h"
#ifndef OVA_RX096_MVP_EVENTS_H
#define OVA_RX096_MVP_EVENTS_H
/* Cosmetic six-event timeline, five seconds. 100x32bits plus100 four-bit weapon selections
 * entries ->600 safe characters. No paths, commands, stats or gameplay state. */
#define OVA_MVP_EVENT_FRAMES 100
#define OVA_MVP_EVENT_BYTES 450
#define OVA_MVP_EVENT_TEXT 600
#define OVA_MVP_EVENT_FIRE 0
#define OVA_MVP_EVENT_JUMP 1
#define OVA_MVP_EVENT_TAUNT 2
#define OVA_MVP_EVENT_STEP 3
#define OVA_MVP_EVENT_SWITCH 4
#define OVA_MVP_EVENT_USE 5
typedef struct ovaMvpEvents_s { unsigned char bytes[OVA_MVP_EVENT_BYTES]; } ovaMvpEvents_t;
unsigned int OVA_MvpEventWord(const ovaMvpEvents_t *clip,int frame);
int OVA_MvpEventSwitchWeapon(const ovaMvpEvents_t *clip,int frame);
int OVA_MvpEventWeaponAt(const ovaMvpEvents_t *clip,int elapsed,int initial);
void OVA_MvpEventHeld(ovaMvpEvents_t *clip,int elapsed,qboolean held);
int OVA_MvpEventTime(const ovaMvpEvents_t *clip,int frame,int event);
qboolean OVA_MvpEventPut(ovaMvpEvents_t *clip,int elapsed,int event,int weapon,int item);
int OVA_MvpEventDigit(unsigned char c);
int OVA_MvpEventsChecksum(const char *text);
int OVA_MvpEventLatest(const ovaMvpEvents_t *clip,int elapsed,int event);
qboolean OVA_MvpEventFiringAt(const ovaMvpEvents_t *clip,int elapsed,int weapon);
float OVA_MvpBarrelAt(const ovaMvpEvents_t *clip,int elapsed,int initialWeapon,int weapon);
void OVA_MvpEventsEncode(char out[601],const ovaMvpEvents_t *clip);
qboolean OVA_MvpEventsDecode(ovaMvpEvents_t *clip,const char *text);
int OVA_MvpLayoutSignature(const animation_t *animations);
#ifndef OVA_MVP_EVENTS_TYPES_ONLY

unsigned int OVA_MvpEventWord(const ovaMvpEvents_t *clip,int frame) {
    const unsigned char *b=clip->bytes+frame*4;
    return b[0]|((unsigned int)b[1]<<8)|((unsigned int)b[2]<<16)|((unsigned int)b[3]<<24);
}
int OVA_MvpEventSwitchWeapon(const ovaMvpEvents_t *clip,int frame) {
    if(!clip || frame<0 || frame>=100)return 0;
    return (clip->bytes[400+frame/2]>>((frame&1)*4))&15;
}
int OVA_MvpEventWeaponAt(const ovaMvpEvents_t *clip,int elapsed,int initial) {
    int frame=elapsed/50;if(frame<0)frame=0;else if(frame>99)frame=99;
    for(;frame>=0;frame--){unsigned int word=OVA_MvpEventWord(clip,frame);int phase=(word>>16)&15;
        if(phase && frame*50+(phase-1)*5<=elapsed)return OVA_MvpEventSwitchWeapon(clip,frame);}
    return initial;
}
void OVA_MvpEventHeld(ovaMvpEvents_t *clip,int elapsed,qboolean held) {
    unsigned char *value;if(elapsed<0 || elapsed>=OVA_MVP_RECORD_MS)return;
    value=&clip->bytes[(elapsed/50)*4+3];*value=(*value&~4)|(held?4:0);
}
int OVA_MvpEventTime(const ovaMvpEvents_t *clip,int frame,int event) {
    unsigned int word;int phase;
    if(!clip || frame<0 || frame>=100 || event<0 || event>=6)return -1;
    word=OVA_MvpEventWord(clip,frame);phase=(word>>(event*4))&15;
    return phase?frame*50+(phase-1)*5:-1;
}
qboolean OVA_MvpEventPut(ovaMvpEvents_t *clip,int elapsed,int event,int weapon,int item) {
    unsigned int word;int frame,phase,i;
    if(elapsed<0 || elapsed>=OVA_MVP_RECORD_MS || event<0 || event>=6 || weapon<0 || weapon>=WP_NUM_WEAPONS || item<0 || item>2)return qfalse;
    frame=elapsed/50;phase=1+(elapsed%50)/5;word=OVA_MvpEventWord(clip,frame);
    if((word>>(event*4))&15)return qfalse;
    if((event==OVA_MVP_EVENT_FIRE || event==OVA_MVP_EVENT_SWITCH) && (weapon<1 || weapon>WP_PLASMAGUN))return qfalse;
    word|=(unsigned int)phase<<(event*4);
    if(event==OVA_MVP_EVENT_FIRE)word|=(unsigned int)weapon<<28;
    if(event==OVA_MVP_EVENT_USE)word|=(unsigned int)item<<24;
    if(event==OVA_MVP_EVENT_SWITCH){int at=400+frame/2,shift=(frame&1)*4;clip->bytes[at]=(clip->bytes[at]&~(15<<shift))|(weapon<<shift);}
    for(i=0;i<4;i++)clip->bytes[frame*4+i]=(unsigned char)(word>>(8*i));return qtrue;
}
int OVA_MvpEventDigit(unsigned char c) {
    if(c>='A'&&c<='Z')return c-'A';if(c>='a'&&c<='z')return c-'a'+26;
    if(c>='0'&&c<='9')return c-'0'+52;return c=='-'?62:c=='_'?63:-1;
}
int OVA_MvpEventsChecksum(const char *text) {
    unsigned int hash=2166136261u;int i;
    for(i=0;i<600;i++){hash^=(unsigned char)text[i];hash*=16777619u;}return hash&0x7fffffffu;
}
int OVA_MvpEventLatest(const ovaMvpEvents_t *clip,int elapsed,int event) {
    int frame=elapsed/50;if(frame>99)frame=99;
    for(;frame>=0;frame--){int at=OVA_MvpEventTime(clip,frame,event);if(at>=0 && at<=elapsed)return at;}return -1;
}
qboolean OVA_MvpEventFiringAt(const ovaMvpEvents_t *clip,int elapsed,int weapon) {
    int at,sw;if(!clip || elapsed<0 || elapsed>=OVA_MVP_RECORD_MS || !(OVA_MvpEventWord(clip,elapsed/50)&(1u<<26)))return qfalse;
    at=OVA_MvpEventLatest(clip,elapsed,OVA_MVP_EVENT_FIRE);sw=OVA_MvpEventLatest(clip,elapsed,OVA_MVP_EVENT_SWITCH);
    return at>=0 && at>=sw && (int)(OVA_MvpEventWord(clip,at/50)>>28)==weapon;
}
/* Original UI spin/coast response, evaluated from the saved clock in both VMs.
 * Presentation only: no change to live first-person/world weapon animation. */
float OVA_MvpBarrelAt(const ovaMvpEvents_t *clip,int elapsed,int initialWeapon,int weapon) {
    int frame,pass,at=0,baseTime=-1000;float angle=-450,delta,speed;qboolean spinning=qfalse;
    if(elapsed<0)return 0;if(elapsed>4999)elapsed=4999;
    for(frame=0;frame<=elapsed/50;frame++)for(pass=0;pass<2;pass++){
        qboolean active;at=pass?OVA_MvpEventTime(clip,frame,OVA_MVP_EVENT_FIRE):frame*50;
        if(at<0 || at>elapsed)continue;
        active=OVA_MvpEventWeaponAt(clip,at,initialWeapon)==weapon && OVA_MvpEventFiringAt(clip,at,weapon);
        if(active!=spinning){delta=at-baseTime;if(spinning)angle+=delta*.9f;else{if(delta>1000)delta=1000;speed=.5f*(.9f+(1000-delta)/1000);angle+=delta*speed;}baseTime=at;spinning=active;}
    }
    delta=elapsed-baseTime;if(spinning)return angle+delta*.9f;
    if(delta>1000)delta=1000;speed=.5f*(.9f+(1000-delta)/1000);return angle+delta*speed;
}
void OVA_MvpEventsEncode(char out[601],const ovaMvpEvents_t *clip) {
    static const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";int i,j=0;
    for(i=0;i<450;i+=3){unsigned int n=((unsigned int)clip->bytes[i]<<16)|((unsigned int)clip->bytes[i+1]<<8)|clip->bytes[i+2];
        out[j++]=alphabet[(n>>18)&63];out[j++]=alphabet[(n>>12)&63];out[j++]=alphabet[(n>>6)&63];out[j++]=alphabet[n&63];}out[j]=0;
}
qboolean OVA_MvpEventsDecode(ovaMvpEvents_t *clip,const char *text) {
    int i,j=0,a,b,c,d;
    if(strlen(text)!=600)return qfalse;
    for(i=0;i<600;i+=4){a=OVA_MvpEventDigit(text[i]);b=OVA_MvpEventDigit(text[i+1]);c=OVA_MvpEventDigit(text[i+2]);d=OVA_MvpEventDigit(text[i+3]);
        if(a<0||b<0||c<0||d<0)return qfalse;
        clip->bytes[j++]=(unsigned char)((a<<2)|(b>>4));clip->bytes[j++]=(unsigned char)((b<<4)|(c>>2));clip->bytes[j++]=(unsigned char)((c<<6)|d);}
    for(i=0;i<100;i++){unsigned int word=OVA_MvpEventWord(clip,i);int e,weapon=word>>28,item=(word>>24)&3,selected=OVA_MvpEventSwitchWeapon(clip,i);
        if(word&(1u<<27))return qfalse;
        if(((word>>16)&15)?(selected<1 || selected>WP_PLASMAGUN):selected!=0)return qfalse;
        for(e=0;e<6;e++)if(((word>>(e*4))&15)>10)return qfalse;
        if((word&15)?(weapon<1 || weapon>WP_PLASMAGUN):weapon!=0)return qfalse;
        if(((word>>20)&15)?item>2:item!=0)return qfalse;}
    return qtrue;
}
/* Semantic native frame layout, not platform-dependent struct bytes. */
int OVA_MvpLayoutSignature(const animation_t *animations) {
    unsigned int hash=2166136261u;int i,j,k;
    for(i=0;i<MAX_ANIMATIONS;i++){
        const animation_t *a=&animations[i];int fields[3];fields[0]=a->firstFrame;fields[1]=a->numFrames;fields[2]=a->reversed;
        for(j=0;j<3;j++)for(k=0;k<4;k++){hash^=((unsigned int)fields[j]>>(k*8))&255;hash*=16777619u;}
    }return hash&0x7fffffffu;
}
#endif /* one implementation per VM; draw code imports declarations only */
#endif
