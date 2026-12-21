/* Validated data-only v1 through v4 reader. Original files are never executed or rewritten. */
static qboolean OVA_MvpRecordingParseAnimations(char *file,char model[MAX_QPATH],char **poses,char **events,int *poseChecksum,int *eventChecksum,int *layout,ovaMvpAnimations_t *animations,char *skin) {
    char *header=file,*line,*token,*ids;int version;ovaMvpPose_t verify;ovaMvpEvents_t verifyEvents;
    memset(animations,0,sizeof(*animations));if(skin)skin[0]=0;line=strchr(file,'\n');if(!line)return qfalse;*line++=0;
    token=COM_Parse(&header);version=!strcmp(token,"OVA_MVP_POSE_1")?1:!strcmp(token,"OVA_MVP_POSE_2")?2:!strcmp(token,"OVA_MVP_POSE_3")?3:!strcmp(token,"OVA_MVP_POSE_4")?4:0;
    if(!version)return qfalse;token=COM_Parse(&header);if(!OVA_MvpPoseModel(token))return qfalse;Q_strncpyz(model,token,MAX_QPATH);
    if(version==4) {
        token=COM_Parse(&header);
        if(!OVA_MvpPoseModel(token))return qfalse;
        if(skin)Q_strncpyz(skin,token,MAX_QPATH);
    }
    if(!OVA_MvpPoseInteger(COM_Parse(&header),poseChecksum))return qfalse;
    *eventChecksum=0;*layout=0;if(version>=2 && (!OVA_MvpPoseInteger(COM_Parse(&header),eventChecksum) || !OVA_MvpPoseInteger(COM_Parse(&header),layout)))return qfalse;
    if(*COM_Parse(&header))return qfalse;
    *poses=line;line=strchr(line,'\n');if(!line)return qfalse;*line++=0;
    if(strlen(*poses)!=OVA_MVP_POSE_TEXT || OVA_MvpPoseChecksum(*poses)!=*poseChecksum || !OVA_MvpPoseDecode(&verify,*poses))return qfalse;
    *events=NULL;if(version==1)return !*line;
    *events=line;line=strchr(line,'\n');if(!line)return qfalse;*line++=0;
    if(strlen(*events)!=600 || OVA_MvpEventsChecksum(*events)!=*eventChecksum || !OVA_MvpEventsDecode(&verifyEvents,*events))return qfalse;
    if(version==2)return !*line;
    ids=line;line=strchr(line,'\n');if(!line)return qfalse;*line++=0;
    return !*line && OVA_MvpAnimationsDecode(animations,ids);
}
static qboolean OVA_MvpRecordingParse(char *file,char model[MAX_QPATH],char **poses,char **events,int *poseChecksum,int *eventChecksum,int *layout){
    ovaMvpAnimations_t ignored;return OVA_MvpRecordingParseAnimations(file,model,poses,events,poseChecksum,eventChecksum,layout,&ignored,NULL);
}
