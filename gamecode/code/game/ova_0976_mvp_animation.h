#ifndef OVA_0976_MVP_ANIMATION_H
#define OVA_0976_MVP_ANIMATION_H
/* Optional cosmetic animation IDs. One existing companion packet, no extra
 * command.208 ASCII bytes fit the engine's255-byte argument limit. */
#define OVA_MVP_ANIMATION_TEXT 208
typedef struct ovaMvpAnimations_s {unsigned char index[200];qboolean valid;} ovaMvpAnimations_t;
/* Advanced torso samples carry elapsed time in 5 ms units. Stock
 * samples still store a native MD3 frame and retain their legacy encoding. */
#define OVA_MVP_TAUNT_PHASE_STEP 5
#define OVA_MvpTauntDuration(anim) ((anim) == TORSO_OVA_DANCE ? OVA_TAUNT_DANCE_DURATION : ((anim) == TORSO_OVA_OFFENSIVE ? OVA_OFFENSIVE_MAX_MSEC : OVA_TAUNT_COOLDOWN))
#define OVA_MvpTauntId(ids,sample) ((ids) && (ids)->valid && OVA_TAUNT_IS_ANIM((ids)->index[2*(sample)+1]) ? (ids)->index[2*(sample)+1] : 0)
#ifndef OVA_MVP_POSE_TYPES_ONLY
static qboolean OVA_MvpAnimationAllowed(int index,qboolean lower){
    if (!lower && index >= TORSO_OVA_OFFENSIVE && index < MAX_TOTALANIMATIONS) return qtrue;
    return index>=0 && index<MAX_ANIMATIONS && (lower?
        (index<=BOTH_DEAD3 || (index>=LEGS_WALKCR && index<=LEGS_TURN)):
        (index<=TORSO_STAND2 || (index>=TORSO_GETFLAG && index<=TORSO_NEGATIVE)));
}
static qboolean OVA_MvpAnimationsEncode(char out[OVA_MVP_ANIMATION_TEXT+1],const ovaMvpAnimations_t *ids){
    static const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";unsigned int hash=2166136261u;int i;
    if(!ids || !ids->valid)return qfalse;
    for(i=0;i<200;i++){
        if(!OVA_MvpAnimationAllowed(ids->index[i],!(i&1)))return qfalse;
        out[8+i]=ids->index[i] >= TORSO_OVA_OFFENSIVE ?
            'a' + ids->index[i] - TORSO_OVA_OFFENSIVE : alphabet[ids->index[i]];
        hash^=(unsigned char)out[8+i];hash*=16777619u;
    }
    Com_sprintf(out,9,"%08x",hash&0x7fffffffu); /* restores the first payload byte below */
    out[8]=alphabet[ids->index[0]];out[OVA_MVP_ANIMATION_TEXT]=0;return qtrue;
}
static qboolean OVA_MvpAnimationsDecode(ovaMvpAnimations_t *out,const char *text){
    ovaMvpAnimations_t ids;unsigned int hash=2166136261u,expected=0;int i,d;unsigned char c;
    if(!out || !text || strlen(text)!=OVA_MVP_ANIMATION_TEXT)return qfalse;
    for(i=0;i<8;i++){
        c=text[i];d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;
        if(d<0)return qfalse;expected=(expected<<4)|(unsigned int)d;
    }
    for(i=0;i<200;i++){
        c=text[8+i];d=c>='A'&&c<='Z'?c-'A':c>='2'&&c<='7'?c-'2'+26:
            c>='a'&&c<'a'+OVA_TAUNT_COUNT?TORSO_OVA_OFFENSIVE+c-'a':-1;
        if(!OVA_MvpAnimationAllowed(d,!(i&1)))return qfalse;
        ids.index[i]=(unsigned char)d;hash^=c;hash*=16777619u;
    }
    if((hash&0x7fffffffu)!=expected)return qfalse;
    ids.valid=qtrue;*out=ids;return qtrue;
}
#endif
#endif
