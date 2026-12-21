#ifndef OVA_CLIENT_IDENTITY_H
#define OVA_CLIENT_IDENTITY_H
/* Connection-instance identity, carried by the existing player configstring.
 * Names, list positions and slot numbers alone are not connection identities.
 * GPL-2.0-or-later. No human credentials, persistent IDs or new events. */
#if defined(Q3_VM) && !defined(OVA_CLIENT_IDENTITY_IMPLEMENTATION)
qboolean OVA_BotUnsigned(const char **text, unsigned int *out);
qboolean OVA_ParseBotGeneration(const char *text, unsigned int *out);
qboolean OVA_ParseBotSerial(const char *text, unsigned int *out);
qboolean OVA_ParseBotIdentity(const char *text, unsigned int *epoch, unsigned int *serial);
#else
#ifdef Q3_VM
#define OVA_CLIENT_IDENTITY_API
#else
#define OVA_CLIENT_IDENTITY_API static
#endif

OVA_CLIENT_IDENTITY_API qboolean OVA_BotUnsigned(const char **text,unsigned int *out) {
    const char *p=*text;unsigned int value=0,digit;int count=0;
    while(*p>='0' && *p<='9') {
        digit=(unsigned int)(*p-'0');
        if(++count>10 || value>((~0u)-digit)/10u)return qfalse;
        value=value*10u+digit;p++;
    }
    if(!count)return qfalse;
    *text=p;*out=value;return qtrue;
}
/* Existing SYSTEMINFO sv_serverid is signed decimal; commands carry its u32
 * representation. Read the client's replicated generation, never a local cvar. */
OVA_CLIENT_IDENTITY_API qboolean OVA_ParseBotGeneration(const char *text,unsigned int *out) {
    const char *p=text;unsigned int value; qboolean negative;
    if(!p)return qfalse;
    negative=*p=='-';if(negative)p++;
    if(!OVA_BotUnsigned(&p,&value) || *p ||
       value>(negative?2147483648u:2147483647u))return qfalse;
    *out=negative?0u-value:value;return qtrue;
}
OVA_CLIENT_IDENTITY_API qboolean OVA_ParseBotSerial(const char *text,unsigned int *out) {
    const char *p=text;unsigned int value;
    if(!p || !OVA_BotUnsigned(&p,&value) || *p || !value)return qfalse;
    *out=value;return qtrue;
}
OVA_CLIENT_IDENTITY_API qboolean OVA_ParseBotIdentity(const char *text,unsigned int *epoch,unsigned int *serial) {
    const char *p=text;unsigned int first,second;
    if(!p || !OVA_BotUnsigned(&p,&first) || *p++!=':' ||
       !OVA_BotUnsigned(&p,&second) || *p || !second)return qfalse;
    *epoch=first;*serial=second;return qtrue;
}

#undef OVA_CLIENT_IDENTITY_API
#endif
#endif
