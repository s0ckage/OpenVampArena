/* Exact QL exclusion tokens; no substring match such as "trace". */
static int OVA_RaceExcludedModes(const char *modes) {
    char copy[MAX_TOKEN_CHARS],*cursor,*token;
    Q_strncpyz(copy,modes,sizeof(copy));cursor=copy;
    while(*(token=COM_Parse(&cursor)))if(!Q_stricmp(token,"race"))return 1;
    return 0;
}
/* Conservative legacy subset: directly linked timer brush triggers, one course.
 * This is a capability check, not a claim of DeFRaG movement/inventory parity.
 * Filter entities the same way as non-team Race in G_SpawnGEntityFromSpawnVars.
 */
typedef struct {
    char name[MAX_QPATH],target[MAX_QPATH];
    int kind,flags,brush;float wait,random;
} ovaRaceScanTimer_t;
static ovaRaceScanTimer_t ovaRaceScanTimers[128],ovaRaceScanTriggers[128];
static int OVA_RaceLegacyCapability(char *text) {
    int count=0,triggers=0,starts=0,finishes=0,spawn=0,unsupported=0,i,j,found;
    int excluded,kind,flags,brush;float wait,random;
    char *token,key[MAX_TOKEN_CHARS],classname[MAX_QPATH],name[MAX_QPATH],target[MAX_QPATH];
    ovaRaceScanTimer_t *item;
    for(;;) {
        token=COM_Parse(&text);if(!*token)break;if(strcmp(token,"{"))return -1;
        excluded=flags=brush=0;wait=.5f;random=0;
        classname[0]=name[0]=target[0]=0;
        for(;;) {
            token=COM_Parse(&text);if(!*token)return -1;if(!strcmp(token,"}"))break;
            Q_strncpyz(key,token,sizeof(key));token=COM_Parse(&text);if(!*token)return -1;
            if(!strcmp(key,"classname") || !strcmp(key,"targetname") || !strcmp(key,"target")) {
                if(strlen(token)>=MAX_QPATH)return -1;
                Q_strncpyz(!strcmp(key,"classname")?classname:(!strcmp(key,"targetname")?name:target),token,MAX_QPATH);
            } else if(!strcmp(key,"notfree") || !strcmp(key,"notq3a"))excluded|=atoi(token)!=0;
            else if(!strcmp(key,"gametype"))excluded|=strstr(token,"race")==NULL;
            else if(!strcmp(key,"!gametype"))excluded|=strstr(token,"race")!=NULL;
            else if(!strcmp(key,"not_gametype"))excluded|=OVA_RaceExcludedModes(token);
            else if(!strcmp(key,"spawnflags"))flags=atoi(token);
            else if(!strcmp(key,"model"))brush=token[0]=='*' && atoi(token+1)>0;
            else if(!strcmp(key,"wait"))wait=atof(token);
            else if(!strcmp(key,"random"))random=atof(token);
        }
        if(excluded)continue;
        if(!strcmp(classname,"info_player_deathmatch"))spawn=1;
        if(!strcmp(classname,"race_point") || !strcmp(classname,"target_init") ||
           !strcmp(classname,"target_push") || !strcmp(classname,"target_speed") ||
           !strcmp(classname,"target_fragsFilter") || !strcmp(classname,"trigger_push_velocity"))unsupported=1;
        kind=!strcmp(classname,"target_startTimer")?1:(!strcmp(classname,"target_stopTimer")?3:(!strcmp(classname,"target_checkpoint")?2:0));
        if(kind) {
            if(count>=128 || !name[0] || flags)return -1;
            item=&ovaRaceScanTimers[count++];item->kind=kind;
            starts+=kind==1;finishes+=kind==3;
        } else if(!strcmp(classname,"trigger_multiple")) {
            if(triggers>=128)return -1;
            item=&ovaRaceScanTriggers[triggers++];item->kind=0;
        } else continue;
        Q_strncpyz(item->name,name,MAX_QPATH);Q_strncpyz(item->target,target,MAX_QPATH);
        item->flags=flags;item->brush=brush;item->wait=wait;item->random=random;
    }
    if(unsupported || !spawn || starts!=1 || finishes!=1)return -1;
    for(i=0;i<count;i++) {
        found=0;
        for(j=0;j<i;j++)if(!Q_stricmp(ovaRaceScanTimers[i].name,ovaRaceScanTimers[j].name))return -1;
        for(j=0;j<triggers;j++)if(!Q_stricmp(ovaRaceScanTimers[i].name,ovaRaceScanTriggers[j].target)) {
            item=&ovaRaceScanTriggers[j];
            if(!item->brush || item->flags || item->random!=0 ||
               (item->wait!=-1 && !(item->wait>=.001f && item->wait<=3600.0f)))return -1;
            found=1;
        }
        if(!found)return -1;
    }
    return 1;
}
/* Capability check on entity text only. Shared graph rules; no map whitelist.
 * Workspace is static because QVM stack space is deliberately small. */
static ovaRacePoint_t ovaRaceScanPoints[OVA_RACE_MAX_POINTS];
static char ovaRaceScanNames[OVA_RACE_MAX_POINTS][MAX_QPATH];
static char ovaRaceScanTargets[OVA_RACE_MAX_POINTS][MAX_QPATH];
static ovaRaceCourse_t ovaRaceScanCourse;
/* bg_lib sscanf fills floats but returns zero in the shipped QVM libc.
 * Parse coordinates without depending on that return value or native libc.
 * COM_Parse owns its token buffer, so consume each number before the next call. */
static qboolean OVA_RaceParseOrigin(char *text,vec3_t origin) {
    int axis,sign,digits,exponent,expSign;char *p;double value,fraction;
    for(axis=0;axis<3;axis++) {
        p=COM_Parse(&text);sign=1;digits=0;value=0;fraction=0.1;
        if(*p=='-' || *p=='+'){if(*p=='-')sign=-1;p++;}
        while(*p>='0' && *p<='9'){value=value*10+(*p++-'0');digits++;}
        if(*p=='.') {
            p++;
            while(*p>='0' && *p<='9'){value+=(*p++-'0')*fraction;fraction*=0.1;digits++;}
        }
        if(!digits)return qfalse;
        if(*p=='e' || *p=='E') {
            p++;expSign=1;exponent=0;digits=0;
            if(*p=='-' || *p=='+'){if(*p=='-')expSign=-1;p++;}
            while(*p>='0' && *p<='9') {
                exponent=exponent*10+(*p++-'0');digits++;
                if(exponent>38)return qfalse;
            }
            if(!digits)return qfalse;
            while(exponent-->0)value*=expSign>0?10.0:0.1;
        }
        if(*p || !(value>=0 && value<=3.4e38))return qfalse;
        origin[axis]=(float)(sign*value);
    }
    return !*COM_Parse(&text);
}
static int OVA_RaceEntityCapability(char *text) {
    int count=0,race,legacy=0,excluded;char *original=text,*token,key[MAX_TOKEN_CHARS];
    char name[MAX_QPATH],target[MAX_QPATH],origin[MAX_TOKEN_CHARS];
    memset(ovaRaceScanPoints,0,sizeof(ovaRaceScanPoints));
    for(;;) {
        token=COM_Parse(&text);if(!*token)break;if(strcmp(token,"{"))return 0;
        race=excluded=0;name[0]=target[0]=origin[0]=0;
        for(;;) {
            token=COM_Parse(&text);if(!*token)return 0;if(!strcmp(token,"}"))break;
            Q_strncpyz(key,token,sizeof(key));token=COM_Parse(&text);if(!*token)return 0;
            if(!strcmp(key,"classname")) {
                race=!strcmp(token,"race_point");
                if(!strcmp(token,"target_startTimer")||!strcmp(token,"target_stopTimer"))legacy=1;
            } else if(!strcmp(key,"targetname")){if(strlen(token)>=MAX_QPATH)return 0;Q_strncpyz(name,token,sizeof(name));}
            else if(!strcmp(key,"target")){if(strlen(token)>=MAX_QPATH)return 0;Q_strncpyz(target,token,sizeof(target));}
            else if(!strcmp(key,"origin"))Q_strncpyz(origin,token,sizeof(origin));
            else if(!strcmp(key,"notfree") || !strcmp(key,"notq3a"))excluded|=atoi(token)!=0;
            else if(!strcmp(key,"gametype"))excluded|=strstr(token,"race")==NULL;
            else if(!strcmp(key,"!gametype"))excluded|=strstr(token,"race")!=NULL;
            else if(!strcmp(key,"not_gametype"))excluded|=OVA_RaceExcludedModes(token);
        }
        if(!race || excluded)continue;
        if(count>=OVA_RACE_MAX_POINTS)return 0;
        Q_strncpyz(ovaRaceScanNames[count],name,MAX_QPATH);Q_strncpyz(ovaRaceScanTargets[count],target,MAX_QPATH);
        ovaRaceScanPoints[count].name=ovaRaceScanNames[count];ovaRaceScanPoints[count].target=ovaRaceScanTargets[count];
        if(!OVA_RaceParseOrigin(origin,ovaRaceScanPoints[count].origin))return 0;
        count++;
    }
    if(!count)return legacy?OVA_RaceLegacyCapability(original):0;
    /* QL conversions retain legacy targets: authored point graphs take priority. */
    return OVA_RaceValidate(ovaRaceScanPoints,count,&ovaRaceScanCourse)?1:0;
}
