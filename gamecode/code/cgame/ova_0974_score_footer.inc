/* Authoritative clientinfo/queue changes invalidate this one prepared footer.
 * Sorting, concatenation, UTF-8 and glyph preparation never run per HUD frame. */
static void OVA_DrawScoreFooterText(const float *labelInk) {
    static unsigned int revision;
    static qboolean prepared;
    if(!prepared || revision!=cgs.ovaScoreFooterRevision) {
        int ordered[MAX_CLIENTS],count=0,id,i,j,key,previous;
        char label[16];
        for(id=0;id<MAX_CLIENTS;id++) {
            const clientInfo_t *ci=&cgs.clientinfo[id];
            if(!ci->infoValid || ci->team!=TEAM_SPECTATOR)continue;
            key=cgs.ovaQueuePositions[id];if(key<1 || key>MAX_CLIENTS)key=MAX_CLIENTS+1;
            j=count;
            while(j>0) {
                previous=cgs.ovaQueuePositions[ordered[j-1]];
                if(previous<1 || previous>MAX_CLIENTS)previous=MAX_CLIENTS+1;
                if(previous<=key)break;
                ordered[j]=ordered[j-1];j--;
            }
            ordered[j]=id;count++;
        }
        CG_PrepareScoreFooter(count?"":"None");
        for(i=0;i<count;i++) {
            id=ordered[i];key=cgs.ovaQueuePositions[id];
            if(key>0 && key<=MAX_CLIENTS)Com_sprintf(label,sizeof(label),"%s(%i) ",i?", ":"",key);
            else Com_sprintf(label,sizeof(label),"%s(S) ",i?", ":"");
            CG_AppendScoreFooter(label);
            CG_AppendScoreFooter(cgs.clientinfo[id].name);
        }
        revision=cgs.ovaScoreFooterRevision;prepared=qtrue;
    }
    OVA_ScoreText(24,353,"QUEUE / SPECTATORS",labelInk,11,360,0);
    CG_DrawScoreFooter(OVA_HudX(24),372,592*OVA_HudWidthScale(),OVA_HudWidthScale(),ovaWhite,cg.time);
}

static void OVA_DrawScoreFooterBackground(const float *background) {
    OVA_HudRect(16,350,608,40,background);
}

static void OVA_DrawScoreFooter(const float *background,const float *labelInk) {
    OVA_DrawScoreFooterBackground(background);
    OVA_DrawScoreFooterText(labelInk);
}
