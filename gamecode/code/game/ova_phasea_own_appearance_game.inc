/* Append only validated own display metadata to the existing player
 * configstring. No Team/Enemy preference is read, sent or applied here. */
static void OVA_AppendOwnAppearance(char *info,const char *userinfo) {
    ovaOwnAppearance_t chosen;char colors[3][8],token[OVA_APPEARANCE_TOKEN];const char *parts[3];int i;
    if(!OVA_ReadOwnAppearance(Info_ValueForKey(userinfo,"ova_selfAppearance"),&chosen))memset(&chosen,0,sizeof(chosen));
    for(i=0;i<3;i++) {
        colors[i][0]=0;
        if(chosen.parts&(1<<i))Com_sprintf(colors[i],sizeof(colors[i]),"#%02X%02X%02X",chosen.rgba[i][0],chosen.rgba[i][1],chosen.rgba[i][2]);
        parts[i]=colors[i];
    }
    OVA_WriteOwnAppearance(chosen.style,parts,token,sizeof(token));
    /* Existing GAME player strings may start with n rather than a slash.
     * Append as the adjacent bot-identity fields do; prepending via the generic
     * setter would join the token to that first key. Preserve all prior fields. */
    Info_RemoveKey(info,"ov");
    if(strlen(info)+strlen(token)+4>=MAX_INFO_STRING)return;
    Q_strcat(info,MAX_INFO_STRING,"\\ov\\");Q_strcat(info,MAX_INFO_STRING,token);
}
