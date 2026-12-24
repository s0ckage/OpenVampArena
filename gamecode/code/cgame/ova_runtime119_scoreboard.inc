/* Cached server statistics; native score/ping ordering and queue are retained. */
#include "../game/ova_rx097_country.h"
qhandle_t OVA097_CountryFlag(const clientInfo_t *ci) {
    static qhandle_t flags[26*26];static qboolean attempted[26*26];
    char code[3]="XX",path[MAX_QPATH];int index;
    if(ci && OVA097_CountrySupported(ci->ovaCountry)){
        code[0]=(char)toupper((unsigned char)ci->ovaCountry[0]);code[1]=(char)toupper((unsigned char)ci->ovaCountry[1]);
    }
    index=(code[0]-'A')*26+code[1]-'A';
    if(!attempted[index]){
        attempted[index]=qtrue;Com_sprintf(path,sizeof(path),"gfx/openvamparena/flags/%c%c",tolower((unsigned char)code[0]),tolower((unsigned char)code[1]));
        flags[index]=trap_R_RegisterShaderNoMip(path);
    }
    return flags[index];
}
/* Two cached server-authorized round MVPs. No live-stat fallback, sorting,
 * score requests, projection or heap allocation during the fixed six seconds. */
static void OVA_DrawFrozenRoundMvp(void) {
    int slot;
    for(slot=0;slot<2;slot++)if(cgs.ovaMvpTeamNames[slot][0] && cgs.ovaMvpTeamValues[slot][1]) {
        OVA_DrawMvpCard(cgs.ovaMvpClients[slot],cgs.ovaMvpTeamNames[slot],&cgs.ovaMvpDisplay[slot],
            cgs.ovaMvpTeamValues[slot],cgs.ovaMvpEnd-OVA_ROUND_MVP_MS,"ROUND MVP");
        OVA_DrawRoundMvpWeapons(slot);
        return;
    }
}
/* Original OVA atlas, live values and ordinary draw traps. No mockup texture,
 * new event, CVAR write, sorting or altered scoreboard input semantics. */
static void OVA_ScoreText(float x,float y,const char *text,const float *ink,
    float height,float width,int align) {
    float scale=OVA_HudWidthScale(),cell;
    int count=CG_DrawStrlen(text);
    if (!count) return;
    /* Color-coded/unsupported glyphs keep the existing same-atlas cell path.
     * Full names survive; color escapes do not consume visible width. */
    cell=height*.5f;
    if(count>0 && cell*count>width)cell=width/count;
    if(align==1)x-=cell*count*.5f;else if(align==2)x-=cell*count;
    CG_DrawNotice(OVA_HudX(x),y-height*.12f,text,ink,qfalse,qtrue,cell*scale,height*1.18f,0);
}
#include "ova_rx097_score_row.inc"
#include "ova_0974_score_footer.inc"
typedef struct {
    int score,ping,valid,kills,deaths,damage,shots,hits,mvps;
} ovaScoreRowValues_t;
typedef struct {
    ovaScoreRowValues_t values;
    qboolean initialized;
    char score[16], kd[32], damage[16], accuracy[16], mvp[16], ping[16];
} ovaScoreRowText_t;

/* Scores and round statistics arrive independently. Cache by the displayed
 * values so slot reuse, missing statistics and demo seeks need no extra hooks. */
static const ovaScoreRowText_t *OVA_ScoreRowText(const score_t *score) {
    static ovaScoreRowText_t rows[MAX_CLIENTS];
    ovaScoreRowText_t *row=&rows[score->client];
    const int *stats=cgs.ovaScoreStats[score->client];
    int valid=cgs.ovaScoreStatsValid[score->client]!=0;
    ovaScoreRowValues_t values;
    values.score=score->score;
    values.ping=score->ping;
    values.valid=valid;
    values.kills=valid?stats[1]:0;
    values.deaths=valid?stats[2]:0;
    values.damage=valid?stats[3]:0;
    values.shots=valid?stats[7]:0;
    values.hits=valid?stats[8]:0;
    values.mvps=valid?stats[9]:-1;
    if(row->initialized && row->values.score==values.score && row->values.ping==values.ping &&
       row->values.valid==values.valid && row->values.kills==values.kills &&
       row->values.deaths==values.deaths && row->values.damage==values.damage &&
       row->values.shots==values.shots && row->values.hits==values.hits &&
       row->values.mvps==values.mvps) return row;
    row->values=values;
    row->initialized=qtrue;
    Com_sprintf(row->score,sizeof(row->score),"%i",values.score);
    Com_sprintf(row->ping,sizeof(row->ping),"%i",values.ping);
    Q_strncpyz(row->kd,"-",sizeof(row->kd));
    Q_strncpyz(row->damage,"-",sizeof(row->damage));
    Q_strncpyz(row->accuracy,"-",sizeof(row->accuracy));
    Q_strncpyz(row->mvp,"-",sizeof(row->mvp));
    if(valid) {
        Com_sprintf(row->kd,sizeof(row->kd),"%i/%i",values.kills,values.deaths);
        Com_sprintf(row->damage,sizeof(row->damage),"%i",values.damage);
        if(values.shots>0)
            Com_sprintf(row->accuracy,sizeof(row->accuracy),"%i%%",(int)(100.0*values.hits/values.shots));
        if(values.mvps>=0) Com_sprintf(row->mvp,sizeof(row->mvp),"%i",values.mvps);
    }
    return row;
}
/* Position is reconstructed from the server epoch, including after a seek.
 * The cue starts with the same visible transition and is never caught up late. */
static float OVA_PanelEntrance( int start ) {
    const float remaining = 1.0f - MAX( 0.0f, MIN( 1.0f, (float)(cg.time - start) / 280.0f ) );
    return 1.0f - remaining * remaining * remaining;
}

static void OVA_PanelEnterCue( int start, ovaPanelPhase_t phase ) {
    const sfxHandle_t sound = phase == OVA_PANEL_RANK ? cgs.media.ovaPresentationRankSound :
        cgs.media.ovaPresentationSlideSound;
    if ( !OVA_ENABLED(OVA_MOD_CUES) || !sound || start <= 0 || cg.time < start || cg.time - start > 120 || cg.ovaPanelCueStamp[phase] == start )
        return;
    cg.ovaPanelCueStamp[phase] = start;
    trap_S_StartLocalSound( sound, CHAN_LOCAL_SOUND );
    if ( cg_debugEvents.integer )
        CG_Printf( "OVA_PANEL_CUE phase=%i epoch=%i frameTime=%i sound=%i\n", phase, start, cg.time, sound );
}

static void OVA_PanelHeader( const char *title, int start, ovaPanelPhase_t phase ) {
    static qhandle_t logo;vec4_t wine={.298f,.0275f,.0824f,1};
    float height=30,width=height*(2098.0f/318)*CG_HeightToWidth(1);
    float available=OVA_HudX(192)-OVA_HudX(16)-12*OVA_HudWidthScale();
    const float shift = ( phase == OVA_PANEL_RANK ? -16.0f : 28.0f ) * ( 1.0f - OVA_PanelEntrance( start ) );
    OVA_PanelEnterCue( start, phase );
    if(width>available){height*=available/width;width=available;}
    if(!logo)logo=trap_R_RegisterShaderNoMip("gfx/openvamparena/ui/final/header-logo");
    trap_R_SetColor(NULL);
    if ( phase != OVA_PANEL_RANK ) {
        /* Owner reference: centred content, large original wordmark and the
         * earlier full-height wine bar. Never restore the old logo bitmap. */
        height=36;width=height*(2098.0f/318)*CG_HeightToWidth(1);
        available=(236-53-6)*OVA_HudWidthScale();
        if(width>available){height*=available/width;width=available;}
        OVA_HudRect(236 + shift,42,351,36,wine);
        if(logo)CG_DrawPic(OVA_HudX(53),60-height*.5f,width,height,logo);
        OVA_ScoreText(574 + shift,53,title,ovaWhite,15,220,2);
        return;
    }
    if(logo) {
        /* Preserve the original pixel aspect; 4:3 has less room than16:9.
         * Fit only this logo, centred on the same header axis. */
        CG_DrawPic(OVA_HudX(16),42-height*.5f,width,height,logo);
    }
    /* Same visible alpha bounds as the menu header (3..315 of318). */
    OVA_HudRect(192 + shift,42-height*.5f+height*3/318,432,height*312/318,wine);
    OVA_ScoreText(614 + shift,35,title,ovaWhite,15,220,2);
}
static void OVA_ScoreHeaderText(void) {
    char map[MAX_QPATH],text[64];int seconds;
    const char *rule=Info_ValueForKey(CG_ConfigString(CS_SERVERINFO),"ova_ruleProfile"),*mode="ELIMINATION";
    vec4_t muted={.714f,.714f,.737f,1};

    if(cgs.gametype==GT_RACE)mode="RACE ARENA";
    else if(cgs.gametype==GT_CTF_ELIMINATION)mode="CTF ELIMINATION";
    else if(!Q_stricmp(rule,"VAMP"))mode="VAMP ELIMINATION";
    else if(!Q_stricmp(rule,"CLASSIC"))mode="CLASSIC ELIMINATION";
    {
        static qhandle_t logo;
        vec4_t wine={.298f,.0275f,.0824f,1};
        float width=MIN(170*OVA_HudWidthScale(),28*(2098.0f/318)*CG_HeightToWidth(1));
        float height=width/(2098.0f/318)/CG_HeightToWidth(1);
        if(!logo)logo=trap_R_RegisterShaderNoMip("gfx/openvamparena/ui/final/header-logo");
        trap_R_SetColor(NULL);
        if(logo)CG_DrawPic(OVA_HudX(16),42-height*.5f,width,height,logo);
        OVA_HudRect(190,28,434,28,wine);
        OVA_ScoreText(606,35,cgs.gametype==GT_RACE?"RACE":"SCOREBOARD",ovaWhite,14,205,2);
    }
    OVA_ScoreText(24,77,mode,ovaWhite,11,210,0);
    Q_strncpyz(map,cgs.mapname,sizeof(map));
    if(!Q_strncmp(map,"maps/",5))memmove(map,map+5,strlen(map+5)+1);
    if(strlen(map)>4 && !Q_stricmp(map+strlen(map)-4,".bsp"))map[strlen(map)-4]=0;
    OVA_ScoreText(320,77,map,muted,11,230,1);
    if(cgs.gametype==GT_RACE) {
        const char *movement=!cgs.ovaMovement.valid?"SERVER":!cgs.ovaMovement.official?"CUSTOM":cgs.ovaMovement.classic?"CLASSIC":"VAMP";
        Com_sprintf(text,sizeof(text),"MOVEMENT: %s",movement);
        OVA_ScoreText(616,77,text,muted,11,178,2);
    } else {
        seconds=MAX(0,(cg.time-cgs.levelStartTime)/1000);
        Com_sprintf(text,sizeof(text),"%i:%02i",seconds/60,seconds%60);
        OVA_ScoreText(616,75,text,ovaWhite,14,72,2);
    }
}
static void OVA_ScoreHeaderBackground(void) {
    const vec4_t plate = {.012f,.012f,.016f,.88f};
    OVA_HudRect(16,70,608,25,plate);
}
static void OVA_ScoreHeader(void) {
    OVA_ScoreHeaderBackground();
    OVA_ScoreHeaderText();
}
#define OVA_SCORE_TEAM_ROWS 8
typedef struct {
    const score_t *score;
    int x, y;
} ovaScoreboardRow_t;

qboolean OVA_DrawScoreboard(void) {
    int team,order,row,i,x,y,score,localTeam,best;
    const float nameCell = 13 * .46f;
    const int nameLimit = (int)(78 / nameCell);
    int rowCount = 0;
    ovaScoreboardRow_t rows[2 * OVA_SCORE_TEAM_ROWS];
    const score_t *sp;
    const clientInfo_t *ci;
    qboolean roundMvp,effects;const float *rowColor;
    char text[128];
    vec4_t readyInk={.2f,1,.2f,1};
    vec4_t stripe[2]={{.078f,.078f,.086f,.88f},{.098f,.098f,.110f,.88f}};
    vec4_t selected={.20f,.13f,.16f,.94f},teamBar={.38f,.12f,.18f,.90f};
    const vec4_t muted={.714f,.714f,.737f,1};
    vec4_t heading={.16f,.16f,.172f,.94f},dead={.60f,.60f,.63f,1};
    roundMvp=CG_OVARoundMvpActive();
    if(!roundMvp && !cg.showScores && cg.predictedPlayerState.pm_type!=PM_INTERMISSION)return qfalse;
    /* Accepted frozen MVP presentation and its six-second lifecycle unchanged. */
    if(roundMvp && !cg.showScores && OL_Draw(OL_ROUND,cgs.ovaMvpEnd-OVA_ROUND_MVP_MS))return qtrue;
    if(roundMvp) {
        {vec4_t background={0,0,0,.72f};CG_FillRect(0,0,SCREEN_WIDTH,SCREEN_HEIGHT,background);}if(!cg.showScores){OVA_DrawFrozenRoundMvp();return qtrue;}
    }
    if(cg.scoresRequestTime+1000<cg.time){cg.scoresRequestTime=cg.time;trap_SendClientCommand("score");}
    if(!olBoardTime)olBoardTime=cg.time;
    if(OL_Draw(cg.showScores?OL_BOARD:OL_FINAL,olBoardTime))return qtrue;
    effects=!olOriginal || OL_NameEffects();
    {
        float scale=olOriginal?MIN(olOriginal->w/640.f,olOriginal->h/400.f):.90f;
        float center=olOriginal?olOriginal->x+olOriginal->w*.5f:320;
        float top=olOriginal?olOriginal->y:6;
        /* Keep space for the independent accuracy window, even at 4:3. */
        if(cg.showAcc){scale=MIN(scale,.72f);center=234;}
        trap_OVA_HudTransform(scale,(center-320*scale)*cgs.screenXScale,top*cgs.screenYScale);
    }
    OVA_ScoreHeaderBackground();
    localTeam=cg.clientNum>=0 && cg.clientNum<MAX_CLIENTS?cgs.clientinfo[cg.clientNum].team:TEAM_SPECTATOR;
    for(order=0;order<2;order++) {
        team=order?TEAM_RED:TEAM_BLUE;x=order?328:16;
        if(olOriginal){Vector4Copy(olOriginal->palette[order],teamBar);}
        else {teamBar[0]=order?.30f:.13f;teamBar[1]=order?.03f:.19f;teamBar[2]=order?.08f:.27f;teamBar[3]=1;}
        OVA_HudRect(x,108,296,27,teamBar);
        /* Separate columns, a single baseline for both labels and every player. */
        OVA_HudRect(x,141,296,24,heading);
        row=0;
        for(i=0;i<cg.numScores && i<MAX_CLIENTS;i++) {
            sp = &cg.scores[i];
            if (sp->team != team || sp->client < 0 || sp->client >= MAX_CLIENTS ||
                !cgs.clientinfo[sp->client].infoValid) continue;
            y = 173 + row * 21;
            OVA_HudRect(x,y,296,19,sp->client==cg.clientNum?selected:stripe[row&1]);
            if (sp->client == cg.clientNum) OVA_HudRect(x,y,1,19,ovaWhite);
            rows[rowCount].score = sp;
            rows[rowCount].x = x;
            rows[rowCount++].y = y;
            if (++row == OVA_SCORE_TEAM_ROWS) break;
        }
    }

    /* Panel backgrounds cover disjoint rows. Submit them together before
     * the labels so the white shader stays in a single batch. */
    OVA_DrawScoreFooterBackground(heading);
    for (i = 0; i < rowCount; ++i) {
        ci = &cgs.clientinfo[rows[i].score->client];
        rowColor = ci->isDead ? dead : ovaWhite;
        if(effects)CG_DrawPreparedNameBackgrounds(OVA_HudX(rows[i].x + 42), rows[i].y + 4,
            &ci->ovaPreparedScoreName, rowColor[3], nameCell * OVA_HudWidthScale(), 13, nameLimit);
    }
    OVA_ScoreHeaderText();
    for (order = 0; order < 2; ++order) {
        team = order ? TEAM_RED : TEAM_BLUE;
        x = order ? 328 : 16;
        OVA_ScoreText(order?x+288:x+8,115,order?"RED TEAM":"BLUE TEAM",ovaWhite,14,170,order?2:0);
        if(team==localTeam)OVA_ScoreText(x+148,118,"YOU",muted,11,28,1);
        score=order?ovaHudRedScore:ovaHudBlueScore;
        if(cg.time-ovaHudStateTime>2000)score=cg.teamScores[order?0:1];
        Com_sprintf(text,sizeof(text),"%i",score);
        OVA_ScoreText(order?x+10:x+286,109,text,ovaWhite,24,78,order?0:2);
    }
    for (order = 0; order < 2; ++order) {
        x = order ? 328 : 16;
        /* Uniform fixed-cell column labels; no independent font fitting. */
        OVA097_RowText(x+42,147,"PLAYER",muted,10,78,qfalse);
        if(ovaPolicy.board & OVA_BOARD_SCORE)OVA097_RowText(x+142,147,"SCORE",muted,10,26,qtrue);
        if(ovaPolicy.board & OVA_BOARD_KD)OVA097_RowText(x+174,147,"K/D",muted,10,26,qtrue);
        if(ovaPolicy.board & OVA_BOARD_DAMAGE)OVA097_RowText(x+210,147,"DMG",muted,10,30,qtrue);
        if(ovaPolicy.board & OVA_BOARD_WEAPON)OVA097_RowText(x+248,147,"WEAP",muted,10,32,qtrue);
        if(ovaPolicy.board & OVA_BOARD_MVP)OVA097_RowText(x+268,147,"MVP",muted,10,14,qtrue);
        if(ovaPolicy.board & OVA_BOARD_PING)OVA097_RowText(x+292,147,"PING",muted,10,20,qtrue);
    }

    /* Row pictures and text occupy disjoint columns. Draw them in groups
     * so the renderer can keep consecutive atlas glyphs in one batch. */
    for (i = 0; i < rowCount; ++i) {
        sp = rows[i].score;
        ci = &cgs.clientinfo[sp->client];
        x = rows[i].x;
        y = rows[i].y;
        if (ci->ovaCountryFlag && ci->ovaCountry[0] && Q_stricmp(ci->ovaCountry,"XX"))
            CG_DrawPic(OVA_HudX(x+3),y+7,12*OVA_HudWidthScale(),8,ci->ovaCountryFlag);
        if ((ovaPolicy.board & OVA_BOARD_WEAPON) && cgs.ovaScoreStatsValid[sp->client]) {
            best = cgs.ovaScoreStats[sp->client][6];
            if (best > 0 && best < WP_NUM_WEAPONS && cg_weapons[best].weaponIcon) {
                trap_R_SetColor(ci->isDead ? dead : ovaWhite);
                CG_DrawPic(OVA_HudX(x+216),y+5,CG_HeightToWidth(12),12,cg_weapons[best].weaponIcon);
                trap_R_SetColor(NULL);
            }
        }
    }
    for (i = 0; i < rowCount; ++i) {
        const ovaScoreRowText_t *columns;
        sp = rows[i].score;
        ci = &cgs.clientinfo[sp->client];
        x = rows[i].x;
        y = rows[i].y;
        rowColor = ci->isDead ? dead : ovaWhite;
        if (cg.warmup < 0 && cgs.startWhenReady && sp->client < 32 &&
            ((unsigned int)cg.readyMask & (1u << sp->client)))
            OVA097_RowText(x+34,y+4,"R",readyInk,13,6,qfalse);
        if(effects)CG_DrawPreparedNameGlyphs(OVA_HudX(x + 42), y + 4, &ci->ovaPreparedScoreName,
            rowColor, nameCell * OVA_HudWidthScale(), 13, nameLimit);
        else CG_DrawStaticName(OVA_HudX(x + 42), y + 4, &ci->ovaPreparedScoreName,
            rowColor, nameCell * OVA_HudWidthScale(), 13, nameLimit);
        columns = OVA_ScoreRowText(sp);
        if(ovaPolicy.board & OVA_BOARD_SCORE)OVA097_RowText(x+142,y+4,columns->score,rowColor,13,22,qtrue);
        if(ovaPolicy.board & OVA_BOARD_KD)OVA097_RowText(x+174,y+4,columns->kd,rowColor,13,26,qtrue);
        if(ovaPolicy.board & OVA_BOARD_DAMAGE)OVA097_RowText(x+210,y+4,columns->damage,rowColor,13,30,qtrue);
        if(ovaPolicy.board & OVA_BOARD_WEAPON)OVA097_RowText(x+248,y+4,columns->accuracy,rowColor,13,18,qtrue);
        if(ovaPolicy.board & OVA_BOARD_MVP)OVA097_RowText(x+268,y+4,columns->mvp,rowColor,13,14,qtrue);
        if(ovaPolicy.board & OVA_BOARD_PING)OVA097_RowText(x+292,y+4,columns->ping,rowColor,13,18,qtrue);
    }
    OVA_DrawScoreFooterText(muted);
    OVA975_DrawScoreClock(muted);

    /* The portrait cells are disjoint from the text and each other. Keep
     * their 3D scenes together so row artwork can stay in 2D batches. */
    for (i = 0; i < rowCount; ++i) {
        OVA_DrawPlayerPortrait(OVA_HudX(rows[i].x + 17), rows[i].y + 3,
            16 * OVA_HudWidthScale(), 16, rows[i].score->client, qtrue);
    }
    trap_OVA_HudTransform(0, 0, 0);
    return qtrue;
}
