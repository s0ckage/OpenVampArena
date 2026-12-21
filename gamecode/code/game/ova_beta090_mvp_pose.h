#ifndef OVA_BETA090_MVP_POSE_H
#define OVA_BETA090_MVP_POSE_H
/* Cosmetic recording only: 100 actual rendered poses at50ms for five seconds.
 * A clip is900 bytes /1200 safe text characters, transferred in two bounded
 * reliable parts at recording/join/MVP boundaries, never as live per-frame data.
 * No movement simulation, sound, statistic, account or arbitrary path payload. */
#include "ova_0976_mvp_animation.h"
#define OVA_MVP_POSE_FRAMES 100
#define OVA_MVP_POSE_STEP 50
#define OVA_MVP_POSE_BYTES 9
#define OVA_MVP_POSE_TEXT 1200
#define OVA_MVP_POSE_PART 600
#define OVA_MVP_POSE_FILE "ova_mvp_pose.cfg"
#define OVA_MVP_POSE_SLOTS 3
/* Fixed local data paths only; slot0 preserves the original saved recording. */
#ifndef OVA_MVP_POSE_TYPES_ONLY
static const char *OVA_MvpPoseFile(int slot){
    if(slot==0)return OVA_MVP_POSE_FILE;
    if(slot==1)return "ova_mvp_pose_2.cfg";
    if(slot==2)return "ova_mvp_pose_3.cfg";
    return NULL;
}
#endif
typedef struct {
    int legsFrame,torsoFrame,legsYaw,torsoYaw,torsoPitch,headYaw,headPitch,jump,weapon;
} ovaMvpPoseFrame_t;
typedef struct ovaMvpPose_s {
    unsigned char frames[OVA_MVP_POSE_FRAMES][OVA_MVP_POSE_BYTES];
} ovaMvpPose_t;
void OVA_MvpPoseUnpack(ovaMvpPoseFrame_t *p,const unsigned char in[OVA_MVP_POSE_BYTES]);
qboolean OVA_MvpDanceLowerAllowed(const ovaMvpPose_t *pose,const ovaMvpAnimations_t *ids,
    const animation_t *idle,int elapsed);
#ifndef OVA_MVP_POSE_TYPES_ONLY
static void OVA_MvpPoseBits(unsigned char *out,int at,int count,unsigned int value) {
    int i;
    for(i=0;i<count;i++)if(value&(1u<<i))out[(at+i)/8]|=(unsigned char)(1u<<((at+i)%8));
}
static int OVA_MvpPoseReadBits(const unsigned char *in,int at,int count) {
    int i;unsigned int value=0;
    for(i=0;i<count;i++)if(in[(at+i)/8]&(1u<<((at+i)%8)))value|=1u<<i;
    return value;
}
/* At most 100 existing in-memory samples. Once recorded locomotion/jump
 * interrupts a Dance, do not resume its cosmetic legs midway through that
 * same gesture. Deterministic seeking needs no persistent playback state,
 * allocation, extra network bits or filesystem access. */
qboolean OVA_MvpDanceLowerAllowed(const ovaMvpPose_t *pose,const ovaMvpAnimations_t *ids,
    const animation_t *idle,int elapsed) {
    int sample,i,end,frame;
    if(!pose || !ids || !ids->valid || !idle || idle->firstFrame<0 ||
       idle->numFrames<=0 || idle->numFrames>1024-idle->firstFrame ||
       elapsed<0 || elapsed>=OVA_MVP_POSE_FRAMES*OVA_MVP_POSE_STEP)return qfalse;
    sample=elapsed/OVA_MVP_POSE_STEP;
    if(OVA_MvpTauntId(ids,sample)!=TORSO_OVA_DANCE)return qfalse;
    end=sample+1<OVA_MVP_POSE_FRAMES?sample+1:sample;
    for(i=end;i>=0;i--) {
        if(i<=sample && OVA_MvpTauntId(ids,i)!=TORSO_OVA_DANCE)break;
        frame=OVA_MvpPoseReadBits(pose->frames[i],0,10);
        if(ids->index[2*i]!=LEGS_IDLE || frame<idle->firstFrame ||
           frame>=idle->firstFrame+idle->numFrames ||
           OVA_MvpPoseReadBits(pose->frames[i],60,7))return qfalse;
    }
    return qtrue;
}
static void OVA_MvpPosePack(unsigned char out[OVA_MVP_POSE_BYTES],const ovaMvpPoseFrame_t *p) {
    memset(out,0,OVA_MVP_POSE_BYTES);
    OVA_MvpPoseBits(out,0,10,p->legsFrame);OVA_MvpPoseBits(out,10,10,p->torsoFrame);
    OVA_MvpPoseBits(out,20,8,p->legsYaw);OVA_MvpPoseBits(out,28,8,p->torsoYaw);
    OVA_MvpPoseBits(out,36,8,p->torsoPitch);OVA_MvpPoseBits(out,44,8,p->headYaw);
    OVA_MvpPoseBits(out,52,8,p->headPitch);OVA_MvpPoseBits(out,60,7,p->jump);
    OVA_MvpPoseBits(out,67,4,p->weapon);
}
void OVA_MvpPoseUnpack(ovaMvpPoseFrame_t *p,const unsigned char in[OVA_MVP_POSE_BYTES]) {
    p->legsFrame=OVA_MvpPoseReadBits(in,0,10);p->torsoFrame=OVA_MvpPoseReadBits(in,10,10);
    p->legsYaw=OVA_MvpPoseReadBits(in,20,8);p->torsoYaw=OVA_MvpPoseReadBits(in,28,8);
    p->torsoPitch=OVA_MvpPoseReadBits(in,36,8);p->headYaw=OVA_MvpPoseReadBits(in,44,8);
    p->headPitch=OVA_MvpPoseReadBits(in,52,8);p->jump=OVA_MvpPoseReadBits(in,60,7);
    p->weapon=OVA_MvpPoseReadBits(in,67,4);
}
static const char ovaMvpPoseAlphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
static void OVA_MvpPoseEncode(char out[OVA_MVP_POSE_TEXT+1],const ovaMvpPose_t *pose) {
    const unsigned char *bytes=(const unsigned char *)pose->frames;int i,j=0;
    for(i=0;i<OVA_MVP_POSE_FRAMES*OVA_MVP_POSE_BYTES;i+=3) {
        unsigned int n=((unsigned int)bytes[i]<<16)|((unsigned int)bytes[i+1]<<8)|bytes[i+2];
        out[j++]=ovaMvpPoseAlphabet[(n>>18)&63];out[j++]=ovaMvpPoseAlphabet[(n>>12)&63];
        out[j++]=ovaMvpPoseAlphabet[(n>>6)&63];out[j++]=ovaMvpPoseAlphabet[n&63];
    }
    out[j]=0;
}
static int OVA_MvpPoseDigit(unsigned char c) {
    if(c>='A' && c<='Z')return c-'A';if(c>='a' && c<='z')return c-'a'+26;
    if(c>='0' && c<='9')return c-'0'+52;if(c=='-')return 62;if(c=='_')return 63;return -1;
}
static int OVA_MvpPoseChecksum(const char *text) {
    unsigned int hash=2166136261u;int i;
    for(i=0;i<OVA_MVP_POSE_TEXT;i++){hash^=(unsigned char)text[i];hash*=16777619u;}
    return (int)(hash&0x7fffffffu);
}
static qboolean OVA_MvpPoseDecode(ovaMvpPose_t *pose,const char *text) {
    unsigned char *bytes=(unsigned char *)pose->frames;int i,j=0,a,b,c,d;
    if(strlen(text)!=OVA_MVP_POSE_TEXT)return qfalse;
    for(i=0;i<OVA_MVP_POSE_TEXT;i+=4) {
        a=OVA_MvpPoseDigit(text[i]);b=OVA_MvpPoseDigit(text[i+1]);c=OVA_MvpPoseDigit(text[i+2]);d=OVA_MvpPoseDigit(text[i+3]);
        if(a<0 || b<0 || c<0 || d<0)return qfalse;
        bytes[j++]=(unsigned char)((a<<2)|(b>>4));bytes[j++]=(unsigned char)((b<<4)|(c>>2));bytes[j++]=(unsigned char)((c<<6)|d);
    }
    for(i=0;i<OVA_MVP_POSE_FRAMES;i++) {
        ovaMvpPoseFrame_t p;OVA_MvpPoseUnpack(&p,pose->frames[i]);
        if(p.weapon>=WP_NUM_WEAPONS || p.jump>64 || (pose->frames[i][8]&128))return qfalse;
    }
    return qtrue;
}
static qboolean OVA_MvpPoseModel(const char *name) {
    int n=0;unsigned char c;
    if(!name || !*name)return qfalse;
    while((c=*name++)!=0) {
        if(++n>=MAX_QPATH || !((c>='a'&&c<='z') || (c>='A'&&c<='Z') ||
            (c>='0'&&c<='9') || c=='_' || c=='-'))return qfalse;
    }
    return qtrue;
}
static qboolean OVA_MvpPoseInteger(const char *text,int *out) {
    unsigned int n=0,d;if(!text || !*text)return qfalse;
    while(*text){if(*text<'0' || *text>'9')return qfalse;d=*text++-'0';
        if(n>(2147483647u-d)/10u)return qfalse;n=n*10u+d;}
    *out=(int)n;return qtrue;
}
typedef struct {
    int epoch,owner,checksum,mask;
    char model[MAX_QPATH],text[OVA_MVP_POSE_TEXT+1];
} ovaMvpPoseTransfer_t;
/* Only bounded safe text reaches staging. A completed pair is exposed by the
 * caller after this codec validates every frame and its checksum. */
static qboolean OVA_MvpPoseStage(ovaMvpPoseTransfer_t *stage,int epoch,int owner,int checksum,
                                const char *model,int part,const char *text,ovaMvpPose_t *decoded) {
    int i;
    if(part<0 || part>1 || !OVA_MvpPoseModel(model) || strlen(text)!=OVA_MVP_POSE_PART)return qfalse;
    for(i=0;i<OVA_MVP_POSE_PART;i++)if(OVA_MvpPoseDigit(text[i])<0)return qfalse;
    if(stage->epoch!=epoch || stage->owner!=owner || stage->checksum!=checksum || strcmp(stage->model,model)) {
        memset(stage,0,sizeof(*stage));stage->epoch=epoch;stage->owner=owner;stage->checksum=checksum;
        Q_strncpyz(stage->model,model,sizeof(stage->model));
    }
    if(stage->mask&(1<<part))return qfalse;
    memcpy(stage->text+part*OVA_MVP_POSE_PART,text,OVA_MVP_POSE_PART);stage->mask|=1<<part;
    return stage->mask==3 && OVA_MvpPoseChecksum(stage->text)==checksum && OVA_MvpPoseDecode(decoded,stage->text);
}
#endif /* one codec implementation per VM; renderer imports types/unpack only */
#endif
