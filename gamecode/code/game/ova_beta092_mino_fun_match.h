/* Fixed trusted Mino rules; bounded linear scans, no runtime regex, allocation,
 * filesystem access, console execution or user-supplied patterns. Only the matcher folds input and removes recognized name tokens. */
static int OVA_MinoNonWord(unsigned char c) {
    return c && c<128 && !((c>='a'&&c<='z') || (c>='0'&&c<='9') || c=='_');
}
static int OVA_MinoPattern(const char *text,const char *pattern,int prefix) {
    const char *p=pattern,*s=text;
    while(*p && *p!='|') {
        if(*p=='~') {if(OVA_MinoNonWord((unsigned char)*s))s++;p++;continue;}
        if(*s!=*p)return 0;
        s++;
        if(p[1]=='+') {while(*s==*p)s++;p+=2;}else p++;
    }
    return prefix || !*s || (*s=='\n' && !s[1]);
}
static int OVA_MinoCurrency(const char *text) {
    const unsigned char *s=(const unsigned char*)text;
    int n;
    while(*s) {
        n=(*s=='$')?1:(!Q_stricmpn((const char*)s,"\342\202\254",3)?3:
            !Q_stricmpn((const char*)s,"\302\243",2)?2:0);
        if(n && s[n]>='0' && s[n]<='9')return 1;
        s++;
    }
    return 0;
}
static int OVA_MinoMatch(const char *text) {
    unsigned int first,letters=0;int currency=0;
    char lower[MAX_RAT_SAY_TEXT];const char *p;int i,n;
    for(n=0;*text && n<(int)sizeof(lower)-1;) {
        int token=(*text=='^')?OVA_NameToken(text,NULL):0;
        if(token)text+=token;
        else {
            char c=*text++;
            if(c>='A' && c<='Z')c+='a'-'A';
            lower[n++]=c;
            if(c>='a' && c<='z')letters|=1u<<(c-'a');
            else if(c=='$' || (unsigned char)c==0xc2 || (unsigned char)c==0xe2)currency=1;
        }
    }
    lower[n]=0;
    first=(lower[0]>='a' && lower[0]<='z')?1u<<(lower[0]-'a'):0;
    for(i=0;i<OVA_MINO_COUNT;i++) {
        if(ovaMinoRules[i].kind<2 && !(first&ovaMinoRules[i].initials))continue;
        p=ovaMinoRules[i].pattern;
        if(ovaMinoRules[i].kind==3) {if(currency && OVA_MinoCurrency(lower))return i;continue;}
        if(ovaMinoRules[i].kind==2) {if((letters&ovaMinoRules[i].initials) && strstr(lower,p))return i;continue;}
        for(;;) {
            if(OVA_MinoPattern(lower,p,ovaMinoRules[i].kind==1))return i;
            p=strchr(p,'|');if(!p)break;p++;
        }
    }
    return -1;
}
