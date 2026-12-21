#ifndef OVA_PREROUND_VALUES_H
#define OVA_PREROUND_VALUES_H
/* One shared parser for server authorization and the UI. Units are seconds;
 * the authoritative round clock converts once to milliseconds. */
#define OVA_PREROUND_MIN_SECONDS 4
#define OVA_PREROUND_MAX_SECONDS 10
#define OVA_PREROUND_MAX_VALUES 7
#define OVA_PREROUND_LIST_SIZE 128
#ifdef OVA_PREROUND_LIMITS_ONLY
static int OVA_ClampCountdownMillis(float seconds) {
    if(!(seconds>=OVA_PREROUND_MIN_SECONDS))return OVA_PREROUND_MIN_SECONDS*1000;
    if(seconds>OVA_PREROUND_MAX_SECONDS)return OVA_PREROUND_MAX_SECONDS*1000;
    return (int)(seconds*1000.0f+0.5f);
}
static int OVA_ClampCountdownSeconds(int seconds) {
    if(seconds<OVA_PREROUND_MIN_SECONDS)return OVA_PREROUND_MIN_SECONDS;
    if(seconds>OVA_PREROUND_MAX_SECONDS)return OVA_PREROUND_MAX_SECONDS;
    return seconds;
}
#else
static qboolean OVA_ParseCountdownSeconds(const char *text,int *seconds) {
    int n=0;
    if(!text || !*text || strlen(text)>2)return qfalse;
    while(*text) {
        if(*text<'0' || *text>'9')return qfalse;
        n=n*10+*text++-'0';
    }
    if(n<OVA_PREROUND_MIN_SECONDS || n>OVA_PREROUND_MAX_SECONDS)return qfalse;
    *seconds=n;return qtrue;
}
static int OVA_ParsePreRoundValues(const char *text,int values[OVA_PREROUND_MAX_VALUES]) {
    const char *p=text;
    int count=0,n,i,length;
    char token[3];
    if(!p || !*p || strlen(p)>=OVA_PREROUND_LIST_SIZE)return 0;
    while(*p) {
        while(*p==' ' || *p=='\t')p++;
        if(!*p)break;
        length=0;
        while(*p && *p!=' ' && *p!='\t') {
            if(length>=2)return 0;
            token[length++]=*p++;
        }
        token[length]=0;
        if(!OVA_ParseCountdownSeconds(token,&n))return 0;
        for(i=0;i<count;i++)if(values[i]==n)break;
        if(i<count)continue;
        if(count>=OVA_PREROUND_MAX_VALUES)return 0;
        values[count++]=n;
    }
    return count;
}
#endif /* limits-only clock versus ballot parser, one QVM TU each */
#endif
