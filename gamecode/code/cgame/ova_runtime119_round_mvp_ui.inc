/* Cached text only: no sorting/stat recomputation in the render path. */
static void OVA_MvpLine(int y,const char *text,int width,int height,const float *color) {
    char clipped[80];int i=0,limit=MIN(79,600/width);
    while(text[i] && i<limit){unsigned char c=text[i];clipped[i]=(c<32 || c==127)?' ':c;i++;}clipped[i]=0;
    CG_DrawStringExt(320-CG_DrawStrlen(clipped)*width/2,y,clipped,color,qtrue,qtrue,width,height,0);
}
/* Round MVP now uses the exact TAB scoreboard. Keep the existing flawless
 * notice outside that table and the preparation text. */
static void OVA_DrawRoundDrawNotice(void) {
    if(cgs.gametype==GT_ELIMINATION && cg.time<cgs.ovaRoundDrawEnd)
        OVA_MvpLine(14,"ROUND DRAW",14,20,colorWhite);
}
static void OVA_DrawRoundMvp(void) {
    vec4_t gold={1.0f,0.82f,0.3f,1.0f},white={1,1,1,1};
    if(cgs.gametype==GT_ELIMINATION && !cg.showScores) {
        if(cg.time<cgs.ovaRoundCountdownEnd) {
            int seconds=(cgs.ovaRoundCountdownEnd-cg.time+999)/1000;
            /* Alive counters occupy y6..32; keep aiming center clear. */
            if (seconds > 0 && seconds <= 3 && seconds == cgs.ovaRoundNumberCue) {
                OVA_MvpLine(42,"ROUND BEGINS IN...",10,15,white);
                OVA_MvpLine(62,va("%i",seconds),20,28,white);
            }
            return;
        }
        if(cg.time<cgs.ovaRoundFightEnd) {OVA_MvpLine(62,"FIGHT",20,28,white);return;}
    }
    if(cgs.gametype!=GT_ELIMINATION || cg.showScores ||
       (cg.time<cgs.ovaMvpEnd && cgs.ovaMvpCount))return;
    if(cg.time<cgs.ovaFlawlessEnd) {
        OVA_MvpLine(285,"FLAWLESS VICTORY",18,26,gold);
        OVA_MvpLine(313,cgs.ovaFlawlessTeam==TEAM_RED?"RED WINS 8:0":"BLUE WINS 8:0",9,15,white);
    }
}
/* Same restrained text presentation as existing round notices. Data is frozen
 * before drawing; numeric match tokens map rows, never recomputing Rank. */
static void OVA_DrawTopSnapshot(int phase,int start) {
    struct ovaTopClient_s *s=&cgs.ovaTop;int row,j;char text[96];
    vec4_t muted={.714f,.714f,.737f,1},changed={.88f,.72f,.57f,1};
    vec4_t stripe[2]={{.078f,.078f,.086f,.88f},{.098f,.098f,.11f,.88f}};
    const float fraction = OVA_PanelEntrance( start );
    OVA_PanelHeader( phase ? "SERVER TOP 10" : "SERVER TOP 10 - BEFORE", start, OVA_PANEL_RANK );
    if(!s->complete[phase]){OVA_ScoreText(320,180,"RANK STORE UNAVAILABLE",muted,14,568,1);return;}
    if(!s->counts[phase]){OVA_ScoreText(320,180,"NO COMMITTED RATINGS IN THIS RULE POOL",muted,14,568,1);return;}
    for (row = 0; row < s->counts[phase]; ++row) {
        float x = row < 5 ? 16 + 8 * ( 1 - fraction ) : 328 - 8 * ( 1 - fraction );
        int y = 96 + (row % 5) * 25;
        const float *ink = ovaWhite;
        int delta = 0;
        j = 10;
        if (phase && s->complete[0]) {
            for (j = 0; j < s->counts[0]; ++j)
                if (s->ids[0][j] == s->ids[phase][row]) break;
            if (j < s->counts[0]) {
                delta = s->ratings[phase][row] - s->ratings[0][j];
                if (delta || j != row) ink = changed;
            } else {
                ink = changed;
            }
        }
        OVA_HudRect(x, y, 296, 24, stripe[row & 1]);
        if ( ink == changed && fraction > 0 ) OVA_HudRect( x + 6, y + 22, 284 * fraction, 1, changed );
        Com_sprintf(text, sizeof(text), "%i", row + 1);
        OVA_ScoreText(x + 6, y + 2, text, ink, 11, 24, 0);
        if (s->display[phase][row].width){
            if(OL_NameEffects())CG_DrawPreparedName(OVA_HudX(x+32),y+1,&s->display[phase][row],ovaWhite,
                                5.5f*OVA_HudWidthScale(),11,26);
            else CG_DrawStaticName(OVA_HudX(x+32),y+1,&s->display[phase][row],ovaWhite,
                                5.5f*OVA_HudWidthScale(),11,26);
        }
        else
            OVA_ScoreWrapName(x + 32, y, s->names[phase][row], 146, 146, ovaWhite, 2);
        if (!OVA_ENABLED(OVA_MOD_ELO_UI)) continue;
        Com_sprintf(text, sizeof(text), "%i", s->ratings[phase][row]);
        OVA_ScoreText(x + 290, y + 1, text, ink, 11, 75, 2);
        if (phase && s->complete[0]) {
            if (j < s->counts[0]) {
                Com_sprintf(text, sizeof(text), "%+i", delta);
                OVA_ScoreText(x + 180, y + 13, text, ink, 11, 40, 0);
                Com_sprintf(text, sizeof(text), "#%i -> #%i", j + 1, row + 1);
            } else Q_strncpyz(text, "NEW", sizeof(text));
            OVA_ScoreText(x + 290, y + 13, text, ink, 11, 70, 2);
        }
    }
}


#include "../../../code/qcommon/ova_replay.h"

/* Keep the server snapshot on the left while the local export panel
 * owns the right side. Never redraw scores between podium clips. */
static void OVA_DrawFilmRank(void) {
    struct ovaTopClient_s *s=&cgs.ovaTop;
    int row;
    vec4_t dark={.05f,.08f,.12f,.95f};
    char label[80];
    OVA_HudRect(16,56,390,401,dark);
    OVA_ScoreText(36,72,"SERVER RANK",ovaWhite,16,336,0);
    if (!s->complete[1] || !s->counts[1]) {
        OVA_ScoreText(36,115,"NO SERVER RATINGS",ovaWhite,12,330,0);
        return;
    }
    for (row=0;row<s->counts[1] && row<10;row++) {
        int y=111+row*28;
        Com_sprintf(label,sizeof(label),"%02i",row+1);
        OVA_ScoreText(36,y,label,ovaWhite,12,32,0);
        OVA_ScoreText(79,y,s->names[1][row],ovaWhite,12,218,0);
        if (!OVA_ENABLED(OVA_MOD_ELO_UI)) continue;
        Com_sprintf(label,sizeof(label),"%i",s->ratings[1][row]);
        OVA_ScoreText(380,y,label,ovaWhite,12,72,2);
    }
    if (OVA_ENABLED(OVA_MOD_ELO_UI) && cgs.ovaRankCardReady && cgs.ovaRankCard[0]==s->epoch && cgs.ovaRankCard[5]) {
        Com_sprintf(label,sizeof(label),"YOUR RATING   %i  (%+i)",cgs.ovaRankCard[2],cgs.ovaRankCard[2]-cgs.ovaRankCard[1]);
        OVA_ScoreText(36,413,label,ovaWhite,13,338,0);
    }
}

static qboolean OVA_DrawRankEnd(void) {
    vec4_t panel={0,0,0,.72f};int elapsed;char text[128];
    const int epoch = OVA_PresentationEpoch();
    if (OVA_ENABLED(OVA_MOD_HIGHLIGHT) && !cg.replayPlayback && trap_OVA_GetEngineValue(text,sizeof(text),"ova.cgame.liveReplayReviewTime")) {
        int phase=atoi(text);
        if (phase==OVA_REVIEW_SCORE) return qfalse;
        if (phase==OVA_REVIEW_DONE) return qtrue;
        if (phase==OVA_REVIEW_SELECT) { if (OVA_RANKED_MS) OVA_DrawFilmRank(); return qtrue; }
        if (phase==OVA_REVIEW_PLAYING) return qtrue;
    }
    if(!CG_OVAMatchPresentationActive()) {
        if(!cg.replayPlayback && epoch && cg.time>=epoch && cg.time-epoch<OVA_MATCH_INTRO_MS && !cg.showScores)
            return qtrue;
        return qfalse;
    }
    /* Use the frozen server epoch for both panels and late joins. */
    if(!cgs.ovaRankSequenceStart)cgs.ovaRankSequenceStart=epoch+OVA_MATCH_INTRO_MS;
    if(cg.time<cgs.ovaRankSequenceStart)return qfalse;
    elapsed=cg.time-cgs.ovaRankSequenceStart;if(elapsed>=OVA_MATCH_PANELS_MS)return qfalse;
    if(elapsed<OVA_MATCH_MVP_MS && cgs.ovaMatchMvpStart==epoch &&
       OL_Draw(OL_MATCH,cgs.ovaRankSequenceStart))return qtrue;
    if(elapsed>=OVA_MATCH_MVP_MS && cgs.ovaTop.complete[1] && cgs.ovaTop.counts[1] &&
       OL_Draw(OL_RANK,cgs.ovaRankSequenceStart+OVA_MATCH_MVP_MS))return qtrue;
    CG_FillRect(0,0,SCREEN_WIDTH,SCREEN_HEIGHT,panel);
    if(elapsed<OVA_MATCH_MVP_MS) {
        if(cgs.ovaMatchMvpStart==epoch) {
            int id=cgs.ovaMatchMvpWeaponsEpoch==cgs.ovaMatchMvpStart?cgs.ovaMatchMvpClient:MAX_CLIENTS;
            OVA_DrawMvpCard(id,cgs.ovaMatchMvpName,&cgs.ovaMatchMvpDisplay,cgs.ovaMatchMvpValues,cgs.ovaRankSequenceStart,"MATCH MVP");
            OVA_DrawMvpWeaponRow();
        } else {
            OVA_ScoreText(320,174,cgs.scores1==cgs.scores2?"DRAW":
                (cgs.scores1>cgs.scores2?"RED TEAM WINS":"BLUE TEAM WINS"),ovaWhite,25,540,1);
            Com_sprintf(text,sizeof(text),"BLUE   %i     -     %i   RED",cgs.scores2,cgs.scores1);
            OVA_ScoreText(320,222,text,ovaWhite,18,540,1);
        }
    } else {
        OVA_DrawTopSnapshot( 1, cgs.ovaRankSequenceStart + OVA_MATCH_MVP_MS );
        if(cgs.ovaRankCardReady && cgs.ovaRankCard[0]==cgs.ovaTop.epoch) {
            const int *v=cgs.ovaRankCard;
            if (OVA_ENABLED(OVA_MOD_ELO_UI)) {
                if(v[5])Com_sprintf(text,sizeof(text),"YOUR RATING: %i -> %i (%+i)",v[1],v[2],v[2]-v[1]);
                else Q_strncpyz(text,"YOUR RATING NOT UPDATED",sizeof(text));
                OVA_ScoreText(24,72,text,ovaWhite,11,290,0);
            }
            if(v[3] && v[4]){Com_sprintf(text,sizeof(text),"YOUR RANK: #%i -> #%i",v[3],v[4]);OVA_ScoreText(616,72,text,ovaWhite,11,290,2);}
        }
    }
    cg.scoreBoardShowing=qfalse;return qtrue;
}
