/* OpenVampArena audio options, GPL-2.0-or-later. Existing Q3 UI widgets. */
#include "ui_local.h"
#define OVA_AUDIO_DEVICES 32
#include "ova_beta092_feedback_preview.inc"
static struct {
    menuframework_s menu;
    menutext_s banner,nav[4],back,apply,sections[2];
    int page;
    menuslider_s master,effects,hitKill,announcer,music,intro,gain;
    menuradiobutton_s ambient,chatBeep,teamChatBeep;
    menulist_s output,outputMode,hitsounds,killsounds,hrtf,efx,doppler;
    int initialOutputMode,initialHrtf,initialEfx,initialDoppler;
    char deviceText[OVA_AUDIO_DEVICES][256];
    const char *deviceNames[OVA_AUDIO_DEVICES+1];
    int deviceCount,initialDevice;
    qboolean outputPending, openAL, outputModeSelectable;
} ovaSound;
#include "ova_beta092_audio_layout.inc"
static qboolean OVA_SoundOutputChanged(void) {
    return ovaSound.openAL && (ovaSound.output.curvalue!=ovaSound.initialDevice ||
        (ovaSound.outputModeSelectable && ovaSound.outputMode.curvalue!=ovaSound.initialOutputMode) ||
        ovaSound.hrtf.curvalue!=ovaSound.initialHrtf || ovaSound.efx.curvalue!=ovaSound.initialEfx);
}
static void OVA_SoundPending(void) {
    const qboolean changed=OVA_SoundOutputChanged() || ovaSound.doppler.curvalue!=ovaSound.initialDoppler;
    ovaSound.apply.string="ACCEPT";
    UI_OVASetAccept(&ovaSound.apply.generic,changed && !ovaSound.outputPending);
    UI_OVAMenuLayout(&ovaSound.menu);
}
static void OVA_SoundEvent(void *ptr,int event) {
    int id=((menucommon_s*)ptr)->id;
    if(event!=QM_ACTIVATED)return;
    if(id==10){UI_PopMenu();UI_GraphicsOptionsMenu();}
    else if(id==11){UI_PopMenu();UI_DisplayOptionsMenu();}
    else if(id==13){UI_PopMenu();UI_NetworkOptionsMenu();}
    else if(id==20)trap_Cvar_SetValue("s_masterVolume",ovaSound.master.curvalue/20);
    else if(id==21)trap_Cvar_SetValue("s_volume",ovaSound.effects.curvalue/20);
    else if(id==38)trap_Cvar_SetValue("s_hitKillVolume",ovaSound.hitKill.curvalue/20);
    else if(id==39)trap_Cvar_SetValue("s_announcerVolume",ovaSound.announcer.curvalue/20);
    else if(id==43)trap_Cvar_SetValue("s_introVolume",ovaSound.intro.curvalue/20);
    else if(id==22)trap_Cvar_SetValue("s_musicvolume",ovaSound.music.curvalue/20);
    else if(id==40)trap_Cvar_SetValue("s_alGain",ovaSound.gain.curvalue/20);
    else if(id==23 || id==32 || id==34 || id==41 || id==42)OVA_SoundPending();
    else if(id==35)trap_Cvar_SetValue("s_ambient",ovaSound.ambient.curvalue);
    else if(id==36)trap_Cvar_SetValue("cg_chatBeep",ovaSound.chatBeep.curvalue);
    else if(id==37)trap_Cvar_SetValue("cg_teamChatBeep",ovaSound.teamChatBeep.curvalue);
    else if(id==26) {
        trap_Cvar_SetValue("cg_hitsound",ovaSound.hitsounds.curvalue>=4?3:ovaSound.hitsounds.curvalue);
        /* An explicit menu choice selects the global mode. A later weapon
         * config remains free to override cg_hitBeep when its weapon activates. */
        trap_Cvar_SetValue("cg_hitBeep",ovaSound.hitsounds.curvalue==6?1:ovaSound.hitsounds.curvalue>=4?ovaSound.hitsounds.curvalue-2:-1);
        OVA_PreviewFeedback(qfalse,ovaSound.hitsounds.curvalue);
    }
    else if(id==27) {
        trap_Cvar_SetValue("cg_killBeep",ovaSound.killsounds.curvalue);
        OVA_PreviewFeedback(qtrue,ovaSound.killsounds.curvalue);
    }
    else if(id==30 || id==31){OVA_SoundCatalogPage(id-30);OVA_SoundPending();}
    else if(id==24)UI_PopMenu();
    else if(id==25 && !ovaSound.outputPending) {
        int selected=ovaSound.output.curvalue;
        if(selected<0 || selected>=ovaSound.deviceCount)return;
        if(ovaSound.doppler.curvalue!=ovaSound.initialDoppler) {
            trap_Cvar_SetValue("s_doppler",ovaSound.doppler.curvalue);
            ovaSound.initialDoppler=ovaSound.doppler.curvalue;
        }
        if(!OVA_SoundOutputChanged()) {
            OVA_SoundPending();
            return;
        }
        trap_Cvar_Set("s_ovaOutputHrtfRequest", ovaSound.hrtf.curvalue != ovaSound.initialHrtf ?
            (ovaSound.hrtf.curvalue ? "1" : "0") : "");
        trap_Cvar_Set("s_ovaOutputEfxRequest", ovaSound.efx.curvalue != ovaSound.initialEfx ?
            (ovaSound.efx.curvalue ? "1" : "0") : "");
        trap_Cvar_Set("s_ovaOutputRequest",selected?ovaSound.deviceText[selected]:"");
        trap_Cvar_Set("s_ovaOutputModeRequest",
            ovaSound.outputModeSelectable && ovaSound.outputMode.curvalue!=ovaSound.initialOutputMode ?
                va("%d",ovaSound.outputMode.curvalue) : "");
        trap_Cvar_Set("s_ovaOutputStatus","0");
        ovaSound.outputPending=qtrue;OVA_SoundPending();
        trap_Cmd_ExecuteText(EXEC_APPEND,"snd_ova_output\n");
    }
}
static void OVA_SoundText(menutext_s *item,const char *label,int id,int x,int y) {
    item->generic.type=MTYPE_PTEXT;item->generic.flags=QMF_PULSEIFFOCUS;
    item->generic.id=id;item->generic.x=x;item->generic.y=y;item->generic.callback=OVA_SoundEvent;
    item->string=(char*)label;item->style=UI_CENTER|UI_SMALLFONT;item->color=color_white;
    Menu_AddItem(&ovaSound.menu,item);
}
static void OVA_SoundSlider(menuslider_s *item,const char *label,int id,int y,const char *cvar) {
    item->generic.type=MTYPE_SLIDER;item->generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    item->generic.name=label;item->generic.id=id;item->generic.x=340;item->generic.y=y;
    item->generic.callback=OVA_SoundEvent;item->minvalue=0;item->maxvalue=id==40?40:20;
    item->curvalue=Com_Clamp(0,item->maxvalue,trap_Cvar_VariableValue(cvar)*20);
    Menu_AddItem(&ovaSound.menu,item);
}
static void OVA095_SoundToggle(menuradiobutton_s *item,const char *name,int id,const char *cvar) {
    item->generic.type=MTYPE_RADIOBUTTON;item->generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    item->generic.name=name;item->generic.id=id;item->generic.callback=OVA_SoundEvent;
    item->curvalue=trap_Cvar_VariableValue(cvar)!=0;Menu_AddItem(&ovaSound.menu,item);
}

void UI_SoundOptionsMenu_Cache(void) {}
static void OVA095_SoundOutputComplete(int status) {
    if(!status)return;
    ovaSound.outputPending=qfalse;
    if(status>0) {
        ovaSound.initialDevice=ovaSound.output.curvalue;
        ovaSound.initialOutputMode=ovaSound.outputMode.curvalue;
        ovaSound.initialHrtf=ovaSound.hrtf.curvalue;
        ovaSound.initialEfx=ovaSound.efx.curvalue;
    }
    OVA_SoundPending();
}

static const ovaSettingHelp_t audioHelp[]={
        {20,"Set the volume of the entire game.","s_masterVolume","0 to 1"},
        {21,"Set the volume of gameplay sounds.","s_volume","0 to 1"},
        {43,"Adjust the startup theme independently of in-game music.","s_introVolume","0 to 1"},
        {22,"Set the volume of in-game music.","s_musicvolume","0 to 1"},
        {38,"Set the volume of hit and kill feedback.","s_hitKillVolume","0 to 1"},
        {39,"Set the volume of the announcer.","s_announcerVolume","0 to 1"},
        {40,"Set the output gain.","s_alGain","0 to 2"},
        {35,"Play ambient sounds from the map.","s_ambient",NULL},
        {36,"Play a sound for chat messages.","cg_chatBeep",NULL},
        {37,"Play a sound for team chat messages.","cg_teamChatBeep",NULL},
        {26,"Choose the tone played when you deal damage.","cg_hitsound / cg_hitBeep","0 to 3 / -1 to 3"},
        {27,"Choose the tone played after a kill.","cg_killBeep",NULL},
        {23,"Choose the output device.","s_alDevice","Default / detected devices"},
        {42,"Shared mixes with other apps. Exclusive requests this device.","s_alOutputMode","0 / 1"},
        {32,"Use headphone spatial audio.","s_alHrtf","0 or 1"},
        {41,"Use room reflections and environmental audio.","s_alEFX","0 or 1"},
        {34,"Change the pitch of sounds moving past you.","s_doppler",NULL}
    };
static void OVA_SoundDraw(void) {

    char backend[32],part[67],activeDevice[256];const char *device;int at=0,line=0,length;
    const int outputStatus=(int)trap_Cvar_VariableValue("s_ovaOutputStatus");
    const qboolean exclusive=trap_Cvar_VariableValue("s_ovaAudioMode")!=0;
    const int rate=(int)trap_Cvar_VariableValue("s_ovaAudioRate");
    const int period=(int)trap_Cvar_VariableValue("s_ovaAudioPeriod");
    const int buffer=(int)trap_Cvar_VariableValue("s_ovaAudioBuffer");
    const float latency=trap_Cvar_VariableValue("s_ovaAudioLatency");
    if(ovaSound.outputPending)OVA095_SoundOutputComplete((int)trap_Cvar_VariableValue("s_ovaOutputStatus"));
    Menu_Draw(&ovaSound.menu);
    UI_OVADrawResets(&ovaSound.menu);
    OVA_SoundCatalogFooter();
    UI_OVAMenuSettingHelp(&ovaSound.menu,audioHelp,(int)(sizeof(audioHelp)/sizeof(audioHelp[0])));
    if(!ovaSound.page) return;
    trap_Cvar_VariableStringBuffer("s_ovaAudioDevice",activeDevice,sizeof(activeDevice));
    device=ovaSound.output.curvalue!=ovaSound.initialDevice?ovaSound.deviceNames[ovaSound.output.curvalue]:activeDevice;
    length=strlen(device);
    /* Entire supported255-byte name fits four66-byte lines. Word wrapping
     * may not silently lose a suffix or cover the backend status below. */
    while(at<length && line<4) {
        int remaining=length-at,n=remaining<66?remaining:66,word=n;
        while(n>0 && (device[at+n]&0xc0)==0x80)n--;
        if(at+n<length) {
            while(word>0 && device[at+word]!=' ')word--;
            if(word>32 && length-at-word<=66*(3-line))n=word;
        }
        memcpy(part,device+at,n);part[n]=0;
        UI_DrawSmallText(OVA_UI_CONTENT_LEFT+10,310+line*14,part,color_white);
        at+=n;while(device[at]==' ')at++;line++;
    }
    at=368;
    if(!trap_Cvar_VariableValue("s_ovaAudioActive")) {
        UI_DrawSmallText(OVA_UI_CONTENT_LEFT+10,at,"No active audio output.",color_white);
        return;
    }
    trap_Cvar_VariableStringBuffer("s_ovaAudioBackend",backend,sizeof(backend));
    if(!backend[0])trap_Cvar_VariableStringBuffer("s_backend",backend,sizeof(backend));
    if(!backend[0])Q_strncpyz(backend,"Disabled",sizeof(backend));
    UI_DrawSmallText(OVA_UI_CONTENT_LEFT+10,at,ovaSound.openAL && !Q_stricmp(backend,"wasapi")?
        (exclusive?"WASAPI Exclusive":"WASAPI Shared") : backend,color_white);
    if(rate>0){
        const char *format=buffer>0?va("%d Hz / %d period / %d buffer",rate,period,buffer):
            period>0?va("%d Hz / %d frames per callback",rate,period):va("%d Hz",rate);
        UI_DrawSmallText(OVA_UI_CONTENT_LEFT+200,at,format,color_white);
    }
    UI_DrawSmallText(OVA_UI_CONTENT_LEFT+10,at+12,va("HRTF: %s",trap_Cvar_VariableValue("s_alHrtfActive")?"ON":trap_Cvar_VariableValue("s_alHrtf")?"ON unavailable":trap_Cvar_VariableValue("s_alHrtfSupported")?"OFF":"Unavailable"),color_white);
    UI_DrawSmallText(OVA_UI_CONTENT_LEFT+280,at+12,va("EFX: %s",trap_Cvar_VariableValue("s_ovaEFXActive")?"Active":ovaSound.initialEfx?"Unavailable":"OFF"),color_white);
    UI_DrawSmallText(OVA_UI_CONTENT_LEFT+10,at+24,
        outputStatus<0?"Output change failed. Check the device and output mode.":
        ovaSound.outputModeSelectable && ovaSound.initialOutputMode==1 && !exclusive ?
            "Exclusive unavailable. WASAPI Shared is active." :
        trap_Cvar_VariableValue("s_ovaAudioFallback")?"Audio is using a fallback device or settings.":
        outputStatus==2?"Audio output recovered. See console for details.":
        "Accept applies pending changes.",color_white);
    if(latency>=0)
        UI_DrawSmallText(OVA_UI_CONTENT_LEFT+384,at+12,va("Latency %.1f ms",latency),color_white);
}

void UI_SoundOptionsMenu(void) {
    char devices[8192],current[256],backend[32],*cursor,*end;
    int i;
    static const char *nav[]={"GRAPHICS","DISPLAY","SOUND","NETWORK"};
    static const char *hitNames[]={"Off","OVA damage tones","Single tone","Quake Live","QL Ascending","QL Descending","QL Single",NULL};
    static const char *killNames[]={"Off","1","2","3","4","5","6",NULL};
    static const char *outputModeNames[]={"Shared","Exclusive",NULL};
    static const char *hrtfNames[]={"OFF","ON",NULL};
    /* Same defaults as CGAME; registration retains saved user values. */
    trap_Cvar_Register(NULL,"cg_hitsound","3",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"cg_killBeep","1",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"s_alGain","0.25",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"s_alHrtf","1",CVAR_ARCHIVE);
    trap_Cvar_Register(NULL,"s_alEFX","1",CVAR_ARCHIVE);
    memset(&ovaSound,0,sizeof(ovaSound));
    trap_Cvar_VariableStringBuffer("s_backend",backend,sizeof(backend));
    ovaSound.openAL = !Q_stricmp(backend,"OpenAL");
    ovaSound.outputModeSelectable = ovaSound.openAL && trap_Cvar_VariableValue("s_ovaAudioModeSelectable")!=0;
    trap_Cvar_Set("s_ovaOutputStatus","0");
    ovaSound.menu.wrapAround=qtrue;ovaSound.menu.fullscreen=qtrue;
    ovaSound.menu.draw=OVA_SoundDraw;
    OVA_SoundText(&ovaSound.banner,"SOUND",0,320,22);ovaSound.banner.generic.flags=QMF_INACTIVE;
    for(i=0;i<4;i++)OVA_SoundText(&ovaSound.nav[i],nav[i],10+i,110+i*140,85);
    ovaSound.nav[2].generic.flags=QMF_INACTIVE;
    OVA_SoundSlider(&ovaSound.master,"Master Volume:",20,OVA_UI_ROW_Y,"s_masterVolume");
    OVA_SoundSlider(&ovaSound.effects,"Effects Volume:",21,OVA_UI_ROW_Y+OVA_UI_ROW_STEP,"s_volume");
    OVA_SoundSlider(&ovaSound.hitKill,"Hit/Kill Volume:",38,OVA_UI_ROW_Y,"s_hitKillVolume");
    OVA_SoundSlider(&ovaSound.announcer,"Announcer Volume:",39,OVA_UI_ROW_Y,"s_announcerVolume");
    OVA_SoundSlider(&ovaSound.intro,"Intro Volume:",43,OVA_UI_ROW_Y,"s_introVolume");
    OVA_SoundSlider(&ovaSound.music,"Music Volume:",22,OVA_UI_ROW_Y+2*OVA_UI_ROW_STEP,"s_musicvolume");
    OVA095_SoundToggle(&ovaSound.ambient,"Map ambience:",35,"s_ambient");
    OVA095_SoundToggle(&ovaSound.chatBeep,"Chat beep:",36,"cg_chatBeep");
    OVA095_SoundToggle(&ovaSound.teamChatBeep,"Team chat beep:",37,"cg_teamChatBeep");
    Q_strncpyz(ovaSound.deviceText[0],"Default",sizeof(ovaSound.deviceText[0]));
    ovaSound.deviceNames[0]=ovaSound.deviceText[0];ovaSound.deviceCount=1;
    trap_Cvar_VariableStringBuffer("s_alAvailableDevices",devices,sizeof(devices));
    trap_Cvar_VariableStringBuffer("s_alDevice",current,sizeof(current));
    cursor=devices;
    while(*cursor && ovaSound.deviceCount<OVA_AUDIO_DEVICES) {
        int index=ovaSound.deviceCount;
        end=strchr(cursor,'\n');if(end)*end=0;
        if(*cursor && strlen(cursor)<sizeof(ovaSound.deviceText[index])) {
            Q_strncpyz(ovaSound.deviceText[index],cursor,sizeof(ovaSound.deviceText[index]));
            ovaSound.deviceNames[index]=ovaSound.deviceText[index];
            if(!Q_stricmp(current,cursor))ovaSound.initialDevice=index;
            ovaSound.deviceCount++;
        }
        if(!end)break;cursor=end+1;
    }
    ovaSound.output.generic.type=MTYPE_SPINCONTROL;
    ovaSound.output.generic.name="Output Device:";
    ovaSound.output.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    if(ovaSound.deviceCount==1)ovaSound.output.generic.flags|=QMF_GRAYED;
    ovaSound.output.generic.id=23;ovaSound.output.generic.x=240;ovaSound.output.generic.y=OVA_UI_ROW_Y+5*OVA_UI_ROW_STEP;
    ovaSound.output.generic.callback=OVA_SoundEvent;ovaSound.output.itemnames=ovaSound.deviceNames;
    ovaSound.output.curvalue=ovaSound.initialDevice;Menu_AddItem(&ovaSound.menu,&ovaSound.output);
    if (ovaSound.outputModeSelectable) {
        ovaSound.initialOutputMode = trap_Cvar_VariableValue("s_alOutputMode")==1 ? 1 : 0;
        ovaSound.outputMode.generic.type = MTYPE_SPINCONTROL;
        ovaSound.outputMode.generic.name = "WASAPI Mode:";
        ovaSound.outputMode.generic.flags = QMF_PULSEIFFOCUS | QMF_SMALLFONT;
        ovaSound.outputMode.generic.id = 42;
        ovaSound.outputMode.generic.x = 340;
        ovaSound.outputMode.generic.callback = OVA_SoundEvent;
        ovaSound.outputMode.itemnames = outputModeNames;
        ovaSound.outputMode.curvalue = ovaSound.initialOutputMode;
        Menu_AddItem(&ovaSound.menu,&ovaSound.outputMode);
    }
    ovaSound.initialHrtf=(int)Com_Clamp(0,1,trap_Cvar_VariableValue("s_alHrtf"));
    ovaSound.hrtf.generic.type=MTYPE_SPINCONTROL;
    ovaSound.hrtf.generic.name="HRTF:";
    ovaSound.hrtf.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    if(!trap_Cvar_VariableValue("s_alHrtfSupported"))ovaSound.hrtf.generic.flags|=QMF_GRAYED;
    ovaSound.hrtf.generic.id=32;
    ovaSound.hrtf.generic.x=340;
    ovaSound.hrtf.generic.callback=OVA_SoundEvent;
    ovaSound.hrtf.itemnames=hrtfNames;
    ovaSound.hrtf.curvalue=ovaSound.initialHrtf;
    Menu_AddItem(&ovaSound.menu,&ovaSound.hrtf);
    ovaSound.initialEfx=(int)Com_Clamp(0,1,trap_Cvar_VariableValue("s_alEFX"));
    ovaSound.efx.generic.type=MTYPE_SPINCONTROL;
    ovaSound.efx.generic.name="EFX:";
    ovaSound.efx.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    if(!trap_Cvar_VariableValue("s_ovaEFXSupported"))ovaSound.efx.generic.flags|=QMF_GRAYED;
    ovaSound.efx.generic.id=41;ovaSound.efx.generic.x=340;
    ovaSound.efx.generic.callback=OVA_SoundEvent;ovaSound.efx.itemnames=hrtfNames;
    ovaSound.efx.curvalue=ovaSound.initialEfx;
    Menu_AddItem(&ovaSound.menu,&ovaSound.efx);
    ovaSound.initialDoppler=(int)Com_Clamp(0,1,trap_Cvar_VariableValue("s_doppler"));
    ovaSound.doppler.generic.type=MTYPE_SPINCONTROL;
    ovaSound.doppler.generic.name="ROCKET DOPPLER:";
    ovaSound.doppler.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    ovaSound.doppler.generic.id=34;ovaSound.doppler.generic.x=340;
    ovaSound.doppler.generic.callback=OVA_SoundEvent;ovaSound.doppler.itemnames=hrtfNames;
    ovaSound.doppler.curvalue=ovaSound.initialDoppler;Menu_AddItem(&ovaSound.menu,&ovaSound.doppler);
    OVA_SoundSlider(&ovaSound.gain,"OpenAL Gain:",40,OVA_UI_ROW_Y,"s_alGain");
    ovaSound.hitsounds.generic.type=MTYPE_SPINCONTROL;
    ovaSound.hitsounds.generic.name="Hit Sounds:";
    ovaSound.hitsounds.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    ovaSound.hitsounds.generic.id=26;ovaSound.hitsounds.generic.x=340;ovaSound.hitsounds.generic.y=OVA_UI_ROW_Y+3*OVA_UI_ROW_STEP;
    ovaSound.hitsounds.generic.callback=OVA_SoundEvent;ovaSound.hitsounds.itemnames=hitNames;
    ovaSound.hitsounds.curvalue=Com_Clamp(0,3,trap_Cvar_VariableValue("cg_hitsound"));
    if(trap_Cvar_VariableValue("cg_hitBeep")>=2)ovaSound.hitsounds.curvalue=2+(int)Com_Clamp(2,3,trap_Cvar_VariableValue("cg_hitBeep"));
    if(trap_Cvar_VariableValue("cg_hitBeep")==1)ovaSound.hitsounds.curvalue=6;
    if(trap_Cvar_VariableValue("cg_hitBeep")==0)ovaSound.hitsounds.curvalue=0;
    Menu_AddItem(&ovaSound.menu,&ovaSound.hitsounds);
    ovaSound.killsounds.generic.type=MTYPE_SPINCONTROL;
    ovaSound.killsounds.generic.name="Kill Sounds:";
    ovaSound.killsounds.generic.flags=QMF_PULSEIFFOCUS|QMF_SMALLFONT;
    ovaSound.killsounds.generic.id=27;ovaSound.killsounds.generic.x=340;ovaSound.killsounds.generic.y=OVA_UI_ROW_Y+4*OVA_UI_ROW_STEP;
    ovaSound.killsounds.generic.callback=OVA_SoundEvent;ovaSound.killsounds.itemnames=killNames;
    ovaSound.killsounds.curvalue=Com_Clamp(0,6,trap_Cvar_VariableValue("cg_killBeep"));
    Menu_AddItem(&ovaSound.menu,&ovaSound.killsounds);
    OVA_SoundText(&ovaSound.back,"BACK",24,260,440);
    OVA_SoundText(&ovaSound.apply,"APPLY",25,380,440);
    for(i=0;i<2;i++) {
        UI_OVAInitSectionTab(&ovaSound.sections[i],i,2,i?"DEVICE":"MIX",OVA_SoundEvent,30+i);
        Menu_AddItem(&ovaSound.menu,&ovaSound.sections[i]);
    }
    UI_OVAReadDefaults(&ovaSound.menu,audioHelp,sizeof(audioHelp)/sizeof(audioHelp[0]),20);
    UI_OVARowDefault(&ovaSound.hitsounds.generic,3);
    OVA_SoundCatalogPage((int)Com_Clamp(0,1,trap_Cvar_VariableValue("ui_ovaAudioSection")));ovaSound.menu.key=OVA_SoundCatalogKey;
    OVA_SoundPending();UI_PushMenu(&ovaSound.menu);
    Menu_SetCursorToItem(&ovaSound.menu,&ovaSound.master);
}
