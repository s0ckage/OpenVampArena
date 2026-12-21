/* Strict session-number parsing shared by tell and personal mute aliases.
 * Reject text/negative/overflow/extra arguments rather than silently target0. */
int OVA975_ClientNum(const char *text,int limit){
    int n=0,digit;
    if(!text || !*text || limit<1)return -1;
    while(*text){
        if(*text<'0' || *text>'9')return -1;
        digit=*text++-'0';
        if(n>(limit-1)/10 || (n==(limit-1)/10 && digit>(limit-1)%10))return -1;
        n=n*10+digit;if(n>=limit)return -1;
    }
    return n;
}
/* One wall-clock backend for chat !time and the historic admin-console route. */
void OVA975_FormatServerTime(char *out,int capacity){
    unsigned int utc=(unsigned int)trap_RealTime(NULL);
    Com_sprintf(out,capacity,"Server time: %02u:%02u UTC",(utc/3600u)%24u,(utc/60u)%60u);
}
static void OVA975_ServerTime(gentity_t *ent){
    char text[48];OVA975_FormatServerTime(text,sizeof(text));
    trap_SendServerCommand(ent-g_entities,va("printChat \"%s\n\"",text));
}
