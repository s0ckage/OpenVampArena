/* Preview the same registered feedback clips as CGAME, only on an explicit
 * selection. No sound on hover, opening the page, or selecting Off. */
static sfxHandle_t ovaFeedbackPreview[2][12];
static qboolean ovaFeedbackPreviewLoaded[2][12];
static sfxHandle_t OVA_UITryFeedback(const char *logical) {
    char path[MAX_QPATH];int length;
    Q_strncpyz(path,logical,sizeof(path));
    if(trap_FS_FOpenFile(path,NULL,FS_READ)<=0) {
        length=strlen(path);
        if(length<4 || Q_stricmp(path+length-4,".wav"))return 0;
        Q_strncpyz(path+length-4,".ogg",sizeof(path)-(length-4));
        if(trap_FS_FOpenFile(path,NULL,FS_READ)<=0)return 0;
    }
    return trap_S_RegisterSound(path,qfalse);
}
static void OVA_PreviewFeedback(qboolean kill,int selection) {
    static const char *portable[]={"hit_old","hit0","hit1","hit2","hit3","hit4"};
    char mode[16],path[MAX_QPATH];int provider,slot;
    sfxHandle_t sound;
    if(selection<=0 || selection>6)return;
    UI_OVAActiveProvider(mode,sizeof(mode));
    provider=!Q_stricmp(mode,"ql");slot=kill?5+selection:selection==6?0:selection;
    if(!ovaFeedbackPreviewLoaded[provider][slot]) {
        sound=0;
        if(provider && (kill || selection>=3)) {
            if(kill)Com_sprintf(path,sizeof(path),"ova/ql/sound/feedback/impact%d.wav",selection);
            else Q_strncpyz(path,selection==6?"ova/ql/sound/feedback/hit.wav":selection==4?"ova/ql/sound/feedback/hit0.wav":selection==5?"ova/ql/sound/feedback/hit3.wav":"ova/ql/sound/feedback/hit1.wav",sizeof(path));
            sound=OVA_UITryFeedback(path);
        }
        if(!sound) {
            Com_sprintf(path,sizeof(path),"sound/feedback/%s.wav",
                kill?portable[selection-1]:selection==4?"hit3":selection==5?"hit0":(selection==2||selection==6)?"hit_old":"hit2");
            sound=OVA_UITryFeedback(path);
        }
        ovaFeedbackPreview[provider][slot]=sound;
        ovaFeedbackPreviewLoaded[provider][slot]=qtrue;
    }
    sound=ovaFeedbackPreview[provider][slot];
    if(sound)trap_S_StartLocalSound(sound,CHAN_LOCAL_SOUND);
}
