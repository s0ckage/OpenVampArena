/* Common presentation rules for the existing menu widgets. No Cvar/data edits. */
static qboolean OVA_LegacyMenuFrame(const menucommon_s *item) {
    const char *name=item->name;
    if(item->type!=MTYPE_BITMAP || !(item->flags&QMF_INACTIVE) || !name)return qfalse;
    return !Q_stricmp(name,"menu/art_blueish/frame1_l") ||
           !Q_stricmp(name,"menu/art_blueish/frame1_r") ||
           !Q_stricmp(name,"menu/art_blueish/frame2_l");
}
void UI_MenuOptionText(const char *text,char *out,int size) {
    static const char *terms[]={"OpenAL","HRTF","FPS","FOV","GL","UI","HUD","IP","LAN","RGB","RGBA","AA","SSAO","SSR","HDR","DOF","PBR","FBO","MSAA","FXAA","VSync","CPU","GPU","Hz","MHz","VRR","SDL","3D",NULL};
    int i=0,start,j,length,first=1;
    if(size<=0)return;
    Q_strncpyz(out,text?text:"",size);
    while(out[i]) {
        if(!((out[i]>='A'&&out[i]<='Z')||(out[i]>='a'&&out[i]<='z')||(out[i]>='0'&&out[i]<='9'))){i++;continue;}
        start=i;
        while((out[i]>='A'&&out[i]<='Z')||(out[i]>='a'&&out[i]<='z')||(out[i]>='0'&&out[i]<='9')) {
            if(out[i]>='A'&&out[i]<='Z')out[i]+='a'-'A';
            i++;
        }
        length=i-start;
        for(j=0;terms[j];j++)if((int)strlen(terms[j])==length && !Q_stricmpn(out+start,terms[j],length))break;
        if(terms[j])memcpy(out+start,terms[j],length);
        else if(first && out[start]>='a'&&out[start]<='z')out[start]-='a'-'A';
        first=0;
    }
}
void UI_DrawOptionLabel(int x,int y,const char *text,int style,vec4_t color) {
    char label[128];
    UI_MenuOptionText(text,label,sizeof(label));
    UI_DrawString(x,y,label,style,color);
}
