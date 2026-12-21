/* Bounded monitor facts, not a parallel settings system. Slot zero follows
 * the desktop; explicit modes include the actual active custom/window size. */
static char ovaResNames[MAX_RESOLUTIONS][32];
static int ovaResWidth[MAX_RESOLUTIONS],ovaResHeight[MAX_RESOLUTIONS],ovaResCount,ovaActiveResolution;
static int ovaDesktopWidth,ovaDesktopHeight,ovaDesktopHz;
#define OVA_MAX_REFRESH 64
static const char *ovaRefreshNames[OVA_MAX_REFRESH];
static char ovaRefreshText[OVA_MAX_REFRESH][32];
static int ovaRefreshHz[OVA_MAX_REFRESH],ovaRefreshCount,ovaInitialRefresh;

static qboolean OVA_DisplayParse(const char *s,int *w,int *h,int *hz) {
    const char *x,*at;
    *w=*h=*hz=0;
    if(!s || !(x=strchr(s,'x')))return qfalse;
    *w=atoi(s);*h=atoi(x+1);at=strchr(x,'@');if(at)*hz=atoi(at+1);
    return *w>0 && *h>0 && *w<=32768 && *h<=32768;
}
static int OVA_DisplayAddResolution(int w,int h) {
    int i;
    if(w<=0 || h<=0)return 0;
    for(i=1;i<ovaResCount;i++)if(ovaResWidth[i]==w && ovaResHeight[i]==h)return i;
    if(ovaResCount>=MAX_RESOLUTIONS-1)return 0;
    i=ovaResCount++;ovaResWidth[i]=w;ovaResHeight[i]=h;
    Com_sprintf(ovaResNames[i],sizeof(ovaResNames[i]),"%ix%i",w,h);
    detectedResolutions[i]=ovaResNames[i];detectedResolutions[ovaResCount]=NULL;
    return i;
}
static void OVA_DisplayRefresh(int selected) {
    int i,j,w,h,hz,len=0,res=s_graphicsoptions.mode.curvalue;
    char buf[4096],*p,*token;
    if(res<0 || res>=ovaResCount)res=0;
    ovaRefreshCount=1;ovaRefreshHz[0]=0;
    Com_sprintf(ovaRefreshText[0],sizeof(ovaRefreshText[0]),"Desktop (%i Hz)",ovaDesktopHz);
    if(ovaDesktopHz<=0)Q_strncpyz(ovaRefreshText[0],"Desktop",sizeof(ovaRefreshText[0]));
    trap_Cvar_VariableStringBuffer("r_availableDisplayModes",buf,sizeof(buf));p=buf;
    while(*(token=COM_Parse(&p))) {
        if(!OVA_DisplayParse(token,&w,&h,&hz) || w!=ovaResWidth[res] || h!=ovaResHeight[res] || hz<=0)continue;
        for(i=1;i<ovaRefreshCount;i++)if(ovaRefreshHz[i]==hz)break;
        if(i<ovaRefreshCount || ovaRefreshCount>=OVA_MAX_REFRESH-1)continue;
        /* Insertion sort, bounded and without allocations. */
        for(i=ovaRefreshCount;i>1 && ovaRefreshHz[i-1]>hz;i--)ovaRefreshHz[i]=ovaRefreshHz[i-1];
        ovaRefreshHz[i]=hz;ovaRefreshCount++;
    }
    s_graphicsoptions.refresh.curvalue=0;
    for(j=0;j<ovaRefreshCount;j++) {
        if(j)Com_sprintf(ovaRefreshText[j],sizeof(ovaRefreshText[j]),"%i Hz",ovaRefreshHz[j]);
        ovaRefreshNames[j]=ovaRefreshText[j];
        if((int)strlen(ovaRefreshText[j])>len)len=strlen(ovaRefreshText[j]);
        if(ovaRefreshHz[j]==selected)s_graphicsoptions.refresh.curvalue=j;
    }
    ovaRefreshNames[ovaRefreshCount]=NULL;
    s_graphicsoptions.refresh.itemnames=ovaRefreshNames;
    s_graphicsoptions.refresh.numitems=ovaRefreshCount;
    s_graphicsoptions.refresh.generic.right=s_graphicsoptions.refresh.generic.x+(len+1)*SMALLCHAR_WIDTH;
}
static int OVA_DisplaySelectedHz(void) {
    int n=s_graphicsoptions.refresh.curvalue;
    return n>=0 && n<ovaRefreshCount?ovaRefreshHz[n]:0;
}
