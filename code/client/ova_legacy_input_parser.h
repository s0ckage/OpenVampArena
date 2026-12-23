/* Pure data parser for the native controls importer. Never execute source CFGs.
 * No locale/keyboard remapping: literal Y and Z retain their exact identity. */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int OVA_InputEqual(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a++) != tolower((unsigned char)*b++)) return 0;
    }
    return !*a && !*b;
}
static int OVA_InputNEqual(const char *a,const char *b,size_t count) {
    while(count--)if(tolower((unsigned char)*a++)!=tolower((unsigned char)*b++))return 0;
    return 1;
}
static const char *OVA_InputSpace(const char *p) {
    while (*p==' ' || *p=='\t' || *p=='\r') ++p;
    return p;
}
static const char *OVA_InputToken(const char *p, char *out, size_t cap) {
    size_t n=0; int quoted;
    p=OVA_InputSpace(p); quoted=*p=='"'; if(quoted)++p;
    while (*p && (quoted ? *p!='"' : *p!=' ' && *p!='\t' && *p!='\r')) {
        if (*p=='"' || n+1>=cap) return NULL;
        out[n++]=*p++;
    }
    if (quoted) {if(*p!='"')return NULL; ++p;}
    out[n]=0; return n ? p : NULL;
}
static int OVA_InputEnd(const char *p) {
    p=OVA_InputSpace(p);return !*p || (p[0]=='/' && p[1]=='/');
}
static int OVA_InputKey(const char *key) {
    static const char *names[]={"SEMICOLON","TAB","ENTER","ESCAPE","SPACE","BACKSPACE",
        "UPARROW","DOWNARROW","LEFTARROW","RIGHTARROW","ALT","CTRL","SHIFT","COMMAND",
        "CAPSLOCK","INS","DEL","PGDN","PGUP","HOME","END","PAUSE","MWHEELUP","MWHEELDOWN",
        "KP_HOME","KP_UPARROW","KP_PGUP","KP_LEFTARROW","KP_5","KP_RIGHTARROW","KP_END",
        "KP_DOWNARROW","KP_PGDN","KP_ENTER","KP_INS","KP_DEL","KP_SLASH","KP_MINUS",
        "KP_PLUS","KP_NUMLOCK","KP_STAR","KP_EQUALS"};
    size_t i;char candidate[32];
    if(strlen(key)==1 && (isalnum((unsigned char)*key) || strchr("`~!@#$%^&*()_=+,.<>/?[]{}:-",*key)))return 1;
    for(i=0;i<sizeof(names)/sizeof(names[0]);i++)if(OVA_InputEqual(key,names[i]))return 1;
    for(i=1;i<=15;i++){snprintf(candidate,sizeof(candidate),"F%u",(unsigned)i);if(OVA_InputEqual(key,candidate))return 1;}
    for(i=1;i<=5;i++){snprintf(candidate,sizeof(candidate),"MOUSE%u",(unsigned)i);if(OVA_InputEqual(key,candidate))return 1;}
    for(i=0;i<=95;i++){snprintf(candidate,sizeof(candidate),"WORLD_%u",(unsigned)i);if(OVA_InputEqual(key,candidate))return 1;}
    return 0;
}
static int OVA_InputAction(const char *action) {
    static const char *names[]={"+attack","+back","+forward","+left","+right","+moveleft",
        "+moveright","+moveup","+movedown","+speed","+strafe","+lookdown","+lookup","+mlook",
        "+zoom","+scores","+acc","messagemode","messagemode2","messagemode3","messagemode4",
        "weapnext","weapprev","centerview","toggleconsole","togglemenu","ready"};
    size_t i;char candidate[32];
    for(i=0;i<sizeof(names)/sizeof(names[0]);i++)if(OVA_InputEqual(action,names[i]))return 1;
    for(i=0;i<=9;i++){snprintf(candidate,sizeof(candidate),"+button%u",(unsigned)i);if(OVA_InputEqual(action,candidate))return 1;}
    for(i=1;i<=13;i++){snprintf(candidate,sizeof(candidate),"weapon %u",(unsigned)i);if(OVA_InputEqual(action,candidate))return 1;}
    if(OVA_InputEqual(action,"kill") || OVA_InputEqual(action,"pause") ||
       OVA_InputEqual(action,"vote yes") || OVA_InputEqual(action,"vote no"))return 1;
    if(strlen(action)>=7 && OVA_InputNEqual(action,"follow ",7)) {
        char *tail;long slot=strtol(action+7,&tail,10);
        return tail && !*tail && slot>=0 && slot<=63;
    }
    /* Chat text is stored as a bind and is not executed by the importer.  The
     * global semicolon/backslash/control checks above still prevent a second
     * console command from being smuggled into the stored action. */
    if((strlen(action)>=4 && OVA_InputNEqual(action,"say ",4)) ||
       (strlen(action)>=9 && OVA_InputNEqual(action,"say_team ",9))) {
        const char *text=strchr(action,' ');
        return text && text[1] && strlen(text+1)<=192;
    }
    return 0;
}
static int OVA_InputUtf8(const char *value,size_t maxBytes,size_t maxVisible) {
    const unsigned char *p=(const unsigned char *)value;size_t bytes=strlen(value),visible=0;
    unsigned int cp,min;int need,i;
    if(!bytes || bytes>maxBytes)return 0;
    while(*p) {
        if(*p<0x80){cp=*p++;need=0;min=0;}
        else if((*p&0xe0)==0xc0){cp=*p++&0x1f;need=1;min=0x80;}
        else if((*p&0xf0)==0xe0){cp=*p++&0x0f;need=2;min=0x800;}
        else if((*p&0xf8)==0xf0){cp=*p++&7;need=3;min=0x10000;}
        else return 0;
        for(i=0;i<need;i++){if((p[i]&0xc0)!=0x80)return 0;cp=(cp<<6)|(p[i]&0x3f);}p+=need;
        if(cp<min || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff) ||
           cp<0x20 || cp==0x7f || (cp>=0x80 && cp<=0x9f) ||
           cp==0x2028 || cp==0x2029 || cp==0x202e || cp==0x202d ||
           cp==0x2066 || cp==0x2067 || cp==0x2068 || cp==0x2069)return 0;
        ++visible;if(visible>maxVisible)return 0;
    }
    return 1;
}
static int OVA_InputNumber(const char *value, double *number) {
    const char *p=value;int digits=0;
    if(strlen(value)>32)return 0;
    if(*p=='+' || *p=='-')++p;
    while(*p>='0' && *p<='9'){++p;++digits;}
    if(*p=='.'){++p;while(*p>='0' && *p<='9'){++p;++digits;}}
    if(!digits || *p)return 0;
    *number=strtod(value,NULL);return isfinite(*number);
}
static int OVA_FilterInputLine(const char *line,char *out,size_t cap,
                               const char aliases[][64],size_t aliasCount) {
    static const struct {const char *name;double low,high;int discrete;} values[]={
        {"m_pitch",-1,1,0},{"m_yaw",-1,1,0},{"m_filter",0,1,1},
        {"cl_run",0,1,1},{"cl_freelook",0,1,1},{"cg_viewsize",30,100,1},
        {"s_volume",0,1,0},{"s_musicvolume",0,1,0},{"sensitivity",.001,1000,0},{"m_cpi",0,100000,0},{"cl_mouseAccel",-1000,1000,0},
        {"cl_mouseAccelStyle",0,1,1},{"cl_mouseAccelPower",1,10,0},
        {"cl_mouseAccelOffset",-50000,50000,0},{"cl_mouseSensCap",0,50000,0},
        {"cg_fov",1,160,0},{"cg_zoomFov",1,160,0},{"cg_zoomToggle",0,1,1},
        {"cg_zoomSensitivity",.001,100,0},
        {"cl_packetdup",0,5,1},{"r_picmip",0,16,1},
        {"r_gamma",0.5,3,0},
        {"r_mapGreyScale",0,1,0},
        {"r_overBrightBits",0,3,1},
        {"r_mapOverBrightBits",0,3,1},
        {"r_contrast",0.1,2,0},
        {"r_lodbias",-3,3,1},
        {"r_neatWeapons",0,1,1},
        {"r_enablePostProcess",0,1,1},
        {"r_enableColorCorrect",0,1,1},
        {"r_enableBloom",0,1,1},
        {"r_bloomSceneIntensity",0,2,0},
        {"r_bloomBrightThreshold",0,2,0},
        {"r_flares",0,1,1},
        {"r_vkDepthOfField",0,1,1},
        {"r_depthOfFieldStrength",0,100,1},
        {"r_dofFocusDistance",0,4095,1},
        {"r_dofTransitionDistance",0,4095,1},
        {"r_vkSSAO",0,1,1},
        {"r_vkScreenSpaceReflections",0,1,1},
        {"r_screenSpaceReflectionStrength",0,100,1},{"r_ssaoStrength",0,100,1},
        {"r_cinemaStrength",0,100,1},{"r_colorGrade",0,4,1},
        {"r_vkMotionBlur",0,1,1},{"r_motionBlurStrength",0,100,1},
        {"r_dofFocalLength",24,100,1},{"r_dofFStop",1.4,16,0},
        {"r_bloom",0,1,1},{"r_bloom_threshold",0,2,0},{"r_bloom_intensity",0,2,0},
        {"r_screenSpaceReflections",0,1,1},{"r_ssao",0,1,1},{"r_depthOfField",0,1,1},
        {"cg_drawGun",0,3,1},{"cg_gunX",-15,15,0},{"cg_gunY",-15,15,0},{"cg_gunZ",-8,3,0},
        {"cg_bobGun",0,1,1},{"cg_drawFPS",0,1,1},{"cg_lagometer",0,2,1},
        {"cg_drawTeamOverlay",0,4,1},{"cg_drawAmmoWarning",0,2,1},
        {"cg_drawAttacker",0,1,1},{"cg_drawRewards",0,1,1},{"cg_drawTimer",0,1,1},
        {"cg_simpleItems",0,1,1},{"cg_trueLightning",0,1,0},{"cg_lightningStyle",0,5,1},
        {"cg_drawSpeed",0,1,1},{"cg_speedometer",0,1,1},{"cg_scorePlums",0,1,1},
        {"cg_autoswitch",0,1,1},{"cg_crosshairScale",.01,16,0},
        {"cg_crosshairColorRed",0,1,0},{"cg_crosshairColorGreen",0,1,0},{"cg_crosshairColorBlue",0,1,0},
        {"cg_crosshairDot",0,1,1},{"cg_crosshairOutline",0,1,1},{"cg_crosshairGap",0,32,0},
        {"cg_crosshairThickness",0,16,0},{"cg_crosshairLength",0,64,0},{"cg_crosshairDotSize",0,32,0},
        {"cg_crosshairDotAlpha",0,1,0},{"cg_crosshairOutlineAlpha",0,1,0},
        {"cg_drawCrosshairNames",0,1,1},{"cg_zoomAnim",0,1,1},{"cg_zoomAnimScale",0,8,0},
        {"cg_brassTime",0,10000,1},{"cg_railTrailTime",0,10000,1}
    };
    char command[64],key[64],value[256],first[64];const char *p,*end;
    size_t i,n;double number;int written;
    if (!out || !cap)
        return 0;
    out[0] = 0;
    n=strlen(line);if(n>512)return 0;
    for(i=0;i<n;i++)if(line[i]==';' || line[i]=='\\' ||
        ((unsigned char)line[i]<32 && line[i]!='\t' && line[i]!='\r'))return 0;
    p=OVA_InputToken(line,command,sizeof(command));if(!p)return 0;
    if(OVA_InputEqual(command,"bind")) {
        p=OVA_InputToken(p,key,sizeof(key));if(!p || !OVA_InputKey(key))return 0;
        p=OVA_InputSpace(p);
        if(*p=='"') {end=OVA_InputToken(p,value,sizeof(value));if(!end || !OVA_InputEnd(end))return 0;}
        else {
            end=strstr(p,"//");if(!end)end=p+strlen(p);
            while(end>p && (end[-1]==' ' || end[-1]=='\t' || end[-1]=='\r'))--end;
            if(end==p || (size_t)(end-p)>=sizeof(value))return 0;
            memcpy(value,p,end-p);value[end-p]=0;
        }
        if(!OVA_InputToken(value,first,sizeof(first)))return 0;
        for(i=0;i<aliasCount;i++)if(OVA_InputEqual(first,aliases[i]))return 0;
        if(OVA_InputEqual(value,"+chat"))strcpy(value,"messagemode");
        if(OVA_InputEqual(value,"readyup"))strcpy(value,"ready");
        if(!OVA_InputAction(value))return 0;
        written=snprintf(out,cap,"bind \"%s\" \"%s\"",key,value);
    } else {
        if(OVA_InputEqual(command,"set") || OVA_InputEqual(command,"seta") || OVA_InputEqual(command,"setu")) {
            p=OVA_InputToken(p,key,sizeof(key));if(!p)return 0;
        } else strcpy(key,command);
        p=OVA_InputToken(p,value,sizeof(value));
        if(!p || !OVA_InputEnd(p))return 0;
        if(OVA_InputEqual(key,"name") || OVA_InputEqual(key,"clan") || OVA_InputEqual(key,"country")) {
            if(OVA_InputEqual(key,"name")) {
                if(!OVA_InputUtf8(value,31,24))return 0;
            } else if(OVA_InputEqual(key,"clan")) {
                if(!OVA_InputUtf8(value,24,6))return 0;
            } else {
                if(strlen(value)!=2 || !isalpha((unsigned char)value[0]) || !isalpha((unsigned char)value[1]))return 0;
                value[0]=(char)toupper((unsigned char)value[0]);value[1]=(char)toupper((unsigned char)value[1]);
            }
            written=snprintf(out,cap,"seta %s \"%s\"",OVA_InputEqual(key,"country")?"country":key,value);
            if(written<0 || (size_t)written>=cap){out[0]=0;return 0;}
            return 1;
        }
        if(!OVA_InputNumber(value,&number))return 0;
        if(OVA_InputEqual(key,"fov"))strcpy(key,"cg_fov");
        if(OVA_InputEqual(key,"cg_drawLagometer"))strcpy(key,"cg_lagometer");
        if(OVA_InputEqual(key,"cl_packetDuplication"))strcpy(key,"cl_packetdup");
        if(OVA_InputEqual(key,"cg_zoomModeSensitivity"))strcpy(key,"cg_zoomSensitivity");
        if (OVA_InputEqual(key,"cg_bob") && number>=0 && number<=1) {
            /* This renderer has a binary weapon bob control. */
            strcpy(key,"cg_bobGun");
            number = number > 0;
        }
        if (OVA_InputEqual(key,"cg_crosshairSize")) {
            strcpy(key,"cg_crosshairScale");
            number /= 24.0; /* ioq3 virtual pixels relative to the stock 24px reticle */
            snprintf(value,sizeof(value),"%.7g",number);
        }
        if (OVA_InputEqual(key,"cg_drawSpeed")) {strcpy(key,"cg_speedometer"); number=number>0;}
        if (OVA_InputEqual(key,"cg_zoomToggleMode")) strcpy(key,"cg_zoomToggle");
        if (OVA_InputEqual(key,"cg_lowAmmoWarning")) strcpy(key,"cg_drawAmmoWarning");
        for(i=0;i<sizeof(values)/sizeof(values[0]);i++)if(OVA_InputEqual(key,values[i].name))break;
        if(i==sizeof(values)/sizeof(values[0]) || number<values[i].low || number>values[i].high ||
           (values[i].discrete && number!=floor(number)))return 0;
        if (values[i].discrete) snprintf(value,sizeof(value),"%d",(int)number);
        written=snprintf(out,cap,"seta %s \"%s\"",values[i].name,value);
    }
    if(written<0 || (size_t)written>=cap){out[0]=0;return 0;}
    return 1;
}
