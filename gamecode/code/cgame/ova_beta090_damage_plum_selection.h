/* Existing damage-plum preference, parsed only when its CVAR/userinfo changes.
 * Weapon IDs and abbreviations match the existing in-game weapon summary.
 * Legacy numeric preferences remain readable; no extra event/network stream. */
#define OVA_DAMAGE_PLUM_DEFAULT "GG MG SG GL RL LG RG PG BFG GH NG PM CG"
static int OVA_DamagePlumMask(const char *value) {
    static const char *names[]={"","GG","MG","SG","GL","RL","LG","RG","PG","BFG","GH","NG","PM","CG"};
    char text[128];int n=0,i,mask=0,all=(1<<WP_NUM_WEAPONS)-1;
    if(!value)return 0;
    while(value[n] && n<(int)sizeof(text)-1){text[n]=value[n];n++;}
    if(value[n])return 0;
    text[n]=0;
    while(n && text[n-1]<=' ')text[--n]=0;
    value=text;while(*value && *value<=' ')value++;
    if(!strcmp(value,"1") || !Q_stricmp(value,"all"))return all;
    if(!strcmp(value,"2"))return all&~((1<<WP_MACHINEGUN)|(1<<WP_LIGHTNING)|(1<<WP_CHAINGUN));
    if(!*value || !strcmp(value,"0"))return 0;
    while(*value) {
        int len,found=0;
        if(*value<=' ' || *value==','){value++;continue;}
        /* BFG is the existing three-letter exception. BF is also accepted. */
        if(!Q_stricmpn(value,"BFG",3)){mask|=1<<WP_BFG;value+=3;continue;}
        if(!Q_stricmpn(value,"BF",2)){mask|=1<<WP_BFG;value+=2;continue;}
        for(i=1;i<WP_NUM_WEAPONS;i++) {
            len=strlen(names[i]);
            if(!Q_stricmpn(value,names[i],len)){mask|=1<<i;value+=len;found=1;break;}
        }
        if(!found)return 0;
    }
    return mask;
}
