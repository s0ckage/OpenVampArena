/* SPDX-License-Identifier: GPL-2.0-or-later
 * One cached presentation per slot. No resource names, commands, filesystem
 * calls, gameplay state mutation or allocations in the drawing path. */
#include "../qcommon/ova_layout.h"
typedef struct {
    olView_t view;
    int start,valid,skip,count,sequence,subject;
    unsigned int roster;
    struct { char text[96]; int width; const ovaPreparedName_t *name; } cell[OL_CELLS];
} olCache_t;
static olCache_t olViews[OL_COUNT];
static int olMask,olLast=-1,olBoardTime,olAccTime,olMessageTime,olBalanceTime;
static char olBalance[96],olClipPlain[OVA_NAME_PLAIN_CAPACITY];
static ovaPreparedName_t olClipName;
static int olClipEpoch;
static const olView_t *olChat;
typedef char olSlotsAgree[(OL_COUNT==OVA_LAYOUT_SLOTS)?1:-1];
static const olView_t *olOriginal;
static int OL_NameEffects(void){return olOriginal && olOriginal->effects;}
static void OL_ApplyLive(void){
    static const int heights[]={235,265,255};
    static const vec4_t inks[]={{1,.6f,.67f,1},{.6f,.73f,.87f,1},{.8f,.8f,.8f,1},{1,1,1,1},{.87f,.87f,.87f,1}};
    static const vec4_t defaults[]={{1,.47f,.53f,.85f},{.53f,.73f,1,.85f},{1,1,1,.75f}};
    static const int ids[]={OVA_HUD_SCORES,OVA_HUD_TIMER,OVA_HUD_ALIVE,OVA_HUD_ALIVE_RED,OVA_HUD_ALIVE_BLUE,OVA_HUD_RACE,OVA_HUD_ACCURACY,OVA_HUD_CHAT};
    int i;
    const olView_t *a=&olViews[OL_ARENA].view;
    const vec4_t *live=(olMask&(1<<OL_LIVE))?(const vec4_t *)olViews[OL_LIVE].view.palette:defaults;
    olChat=(olMask&(1<<OL_CHAT))?&olViews[OL_CHAT].view:NULL;
    for(i=0;i<8;i++){
        const int *p=i==7?olViews[OL_CHAT].view.placement[0]:olViews[OL_LIVE].view.placement[i];
        if(olMask&(1<<(i==7?OL_CHAT:OL_LIVE)))CG_HudDefaults(ids[i],p[0],p[1],p[2]);
        else CG_HudDefaults(ids[i],0,0,0);
    }
    Vector4Copy(live[0],ovaHudRed);Vector4Copy(live[1],ovaHudBlue);Vector4Copy(live[2],ovaHudWhite);
    if(olMask&(1<<OL_ARENA))
        CG_ArenaPolicy(a->enabled,a->refresh,a->cycle,a->manual,a->portrait,a->pages,
            a->highlights && OVA_ENABLED(OVA_MOD_HIGHLIGHT),a->heights,a->palette);
    else CG_ArenaPolicy(1,500,0,1,1,15,OVA_ENABLED(OVA_MOD_HIGHLIGHT),heights,inks);
}

void CG_LayoutReset(void) {
    int i;
    olClipEpoch=ovaHudStateTime=ovaHudTimerPhase=0;
    olBoardTime=olAccTime=olBalanceTime=olMessageTime=ovaRoundStatsTime=0;
    olLast=-1;
    for(i=0;i<OL_COUNT;i++)olViews[i].valid=olViews[i].skip=0;
}
void CG_LayoutRead(int index) {
    int i,total=0;
    if(index<0){olMask=0;CG_LayoutReset();}
    for(i=0;i<OL_COUNT;i++){
        const char *wire=CG_ConfigString(CS_OVA_LAYOUTS+i);
        if(*wire)total+=strlen(wire)+1;
        if(index>=0 && index!=CS_OVA_LAYOUTS+i)continue;
        olViews[i].valid=olViews[i].skip=0;
        olViews[i].view.count=0;
        if(OL_Parse(&olViews[i].view,wire)){
            int ev=olViews[i].view.event;
            if((i>=OL_ARENA || ev>=OL_ARENA) && ev!=i)olViews[i].view.count=0;
            else olMask|=1<<ev;
        }
    }
    if(total>OL_TOTAL)olMask=0;
    if(index>=0 && total<=OL_TOTAL){
        olMask=0;
        for(i=0;i<OL_COUNT;i++)if(olViews[i].view.count)olMask|=1<<olViews[i].view.event;
    }
    OL_ApplyLive();
}
void CG_LayoutSkip(void){
    if(olLast>=0 && olViews[olLast].view.skip)olViews[olLast].skip=1;
}
static int OL_Allowed(const olView_t *v);
qboolean CG_LayoutBalance(const char *msg){
    int i;
    if(!(olMask&(1<<OL_BALANCE)) || !OVA_ENABLED(OVA_MOD_BALANCE_UI))return qfalse;
    for(i=0;i<OL_COUNT;i++){
        const olView_t *v=&olViews[i].view;
        if(v->count && v->event==OL_BALANCE && OL_Allowed(v))break;
    }
    if(i==OL_COUNT)return qfalse;
    Q_strncpyz(olBalance,msg,sizeof(olBalance));
    for(i=0;olBalance[i];i++)if((unsigned char)olBalance[i]<32)olBalance[i]=' ';
    olBalanceTime=cg.time;
    return qtrue;
}
static int OL_Allowed(const olView_t *v){
    int team;
    if(!cg.snap || !cg_draw2D.integer || cg.replayHideHUD || cg.levelShot ||
       cg.clientNum<0 || cg.clientNum>=MAX_CLIENTS)return 0;
    team=cgs.clientinfo[cg.clientNum].team;
    if((v->state==1 && !cg.warmup) ||
       (v->state==2 && (cg.warmup || cg.snap->ps.pm_type==PM_INTERMISSION)) ||
       (v->state==3 && cg.snap->ps.pm_type!=PM_INTERMISSION))return 0;
    switch(v->audience){
    case 0:return 1;
    case 1:return team!=TEAM_SPECTATOR;
    case 2:return team==TEAM_SPECTATOR;
    case 3:return team==TEAM_RED;
    case 4:return team==TEAM_BLUE;
    default:return cg.clientNum==v->audience-5;
    }
}
static int OL_Key(int row,int sort){
    const score_t *s=&cg.scores[row];
    int id=s->client;
    if(sort==1 && (ovaPolicy.board&OVA_BOARD_SCORE))return s->score;
    if(sort==4 && (ovaPolicy.board&OVA_BOARD_PING))return s->ping;
    if(!cgs.ovaScoreStatsValid[id])return 0;
    if(sort==2 && (ovaPolicy.board&OVA_BOARD_DAMAGE))return cgs.ovaScoreStats[id][3];
    if(sort==3 && (ovaPolicy.board&OVA_BOARD_KD))return cgs.ovaScoreStats[id][1];
    return 0;
}
static int OL_Rows(const olView_t *v,int *order){
    int i,j,n=0,id,key;
    if(v->event==OL_BOARD || v->event==OL_FINAL){
        for(i=0;i<cg.numScores && i<MAX_CLIENTS;i++){
            id=cg.scores[i].client;
            if(id<0 || id>=MAX_CLIENTS || !cgs.clientinfo[id].infoValid ||
               cgs.clientinfo[id].team==TEAM_SPECTATOR)continue;
            key=OL_Key(i,v->sort);
            for(j=n;j>0 && v->sort;j--){
                int other=OL_Key(order[j-1],v->sort);
                if(v->sort==4?other<=key:other>=key)break;
                order[j]=order[j-1];
            }
            order[j]=i;n++;
        }
    }else if(v->event==OL_SUMMARY){
        for(i=0;i<MAX_CLIENTS;i++)if(ovaRoundStats[i].valid && cgs.clientinfo[i].infoValid)order[n++]=i;
    }else if(v->event==OL_ROUND){
        for(i=0;i<2;i++)if(cgs.ovaMvpTeamNames[i][0])order[n++]=i;
    }else{
        n=1;
        if(v->event==OL_ACC)n=WP_NUM_WEAPONS-1;
        if(v->event==OL_RANK)n=MIN(10,cgs.ovaTop.counts[1]);
        if(v->event==OL_RACE || v->event==OL_RECORD)n=MIN(8,MAX(cg.ovaRaceTopCount,cg.ovaRacePlayerCount));
        n=MIN(n,MAX_CLIENTS);
        for(i=0;i<n;i++)order[i]=i;
    }
    return MIN(v->rows,n);
}
static const char *OL_Text(int ev,const olNode_t *e,int r){
    int f=e->field,id,i;
    if(f==OL_TITLE)return e->literal;
    if((ev==OL_POTM || ev==OL_SERIES) && f==OL_NAME)return olClipPlain;
    if(f==OL_RED)return va("%i",cgs.scores1);
    if(f==OL_BLUE)return va("%i",cgs.scores2);
    if(f==OL_ROUNDNO)return va("%i",ev==OL_ROUND?cgs.ovaMvpRound:ovaHudRoundNumber);
    if(f==OL_NOTICE && ev==OL_BALANCE)return olBalance;
    if(f==OL_SELF)return cgs.clientinfo[cg.clientNum].ovaPlainName;
    if(ev==OL_ROUND || ev==OL_MATCH){
        const int *m=ev==OL_MATCH?cgs.ovaMatchMvpValues:cgs.ovaMvpTeamValues[r];
        if(f==OL_NAME)return ev==OL_MATCH?cgs.ovaMatchMvpName:cgs.ovaMvpTeamNames[r];
        if(f==OL_TEAM && ev==OL_ROUND)return r?"BLUE":"RED";
        if(f==OL_KILLS)return va("%i",m[0]);
        if(f==OL_DAMAGE)return va("%i",m[1]);
        if(f==OL_MVPS && ev==OL_MATCH)return va("%i",m[8]);
    }
    if(ev==OL_RANK && OVA_ENABLED(OVA_MOD_RANK_UI)){
        if(f==OL_NAME)return cgs.ovaTop.names[1][r];
        if(f==OL_PLACE)return va("#%i",r+1);
        if(f==OL_ELO && OVA_ENABLED(OVA_MOD_ELO_UI))return va("%i",cgs.ovaTop.ratings[1][r]);
        if(f==OL_CHANGE || (f==OL_DELTA && OVA_ENABLED(OVA_MOD_ELO_UI))){
            for(i=0;i<cgs.ovaTop.counts[0] && i<10;i++)if(cgs.ovaTop.ids[0][i]==cgs.ovaTop.ids[1][r])
                return va("%+i",f==OL_CHANGE?i-r:cgs.ovaTop.ratings[1][r]-cgs.ovaTop.ratings[0][i]);
            return "NEW";
        }
    }
    if(ev==OL_ACC){
        if(f==OL_WEAPON)return OVA_WeaponShortName(r+1);
        if(f>=OL_CURRENT && f<=OL_OVERALL && (ovaPolicy.accuracy&(1<<(f-OL_CURRENT))))
            return cg.ovaAccuracyValid && cg.ovaAccuracySubject==CG_AccuracySubject()?
                cg.ovaAccuracyText[r][f-OL_CURRENT]:"-";
    }
    if(ev==OL_RACE || ev==OL_RECORD){
        if(f==OL_PLACE && r<cg.ovaRaceTopCount)return va("#%i",r+1);
        if(f==OL_NAME && r<cg.ovaRaceTopCount)return cg.ovaRaceTopNames[r];
        if(f==OL_RACER && r<cg.ovaRacePlayerCount){
            id=cg.ovaRacePlayers[r];
            if(id>=0 && id<MAX_CLIENTS && cgs.clientinfo[id].infoValid)return cgs.clientinfo[id].ovaPlainName;
        }
        if((f==OL_TIME && r<cg.ovaRaceTopCount) || (f==OL_BEST && r<cg.ovaRacePlayerCount)){
            static char clockText[32];
            OVA_RaceScoreTime(clockText,sizeof(clockText),f==OL_TIME?cg.ovaRaceTopTime[r]:cg.ovaRacePlayerBest[r]);
            return clockText;
        }
    }
    if(ev==OL_SUMMARY && OVA_ENABLED(OVA_MOD_STATS_UI)){
        if(f==OL_NAME)return cgs.clientinfo[r].ovaPlainName;
        if(f==OL_DAMAGE)return va("%i",ovaRoundStats[r].damage);
        if(f==OL_PERCENT)return va("%i%%",ovaRoundStats[r].accuracy);
    }
    if(ev==OL_BOARD || ev==OL_FINAL){
        const score_t *s=&cg.scores[r];
        const int *stats=cgs.ovaScoreStats[s->client];
        id=s->client;
        if(f==OL_NAME)return cgs.clientinfo[id].ovaPlainName;
        if(f==OL_TEAM)return cgs.clientinfo[id].team==TEAM_RED?"RED":"BLUE";
        if(f==OL_SCORE && (ovaPolicy.board&OVA_BOARD_SCORE))return va("%i",s->score);
        if(f==OL_PING && (ovaPolicy.board&OVA_BOARD_PING))return va("%i",s->ping);
        if(!cgs.ovaScoreStatsValid[id])return "";
        if(f==OL_PLACE && OVA_ENABLED(OVA_MOD_RANK_UI) && stats[0])return va("#%i",stats[0]);
        if(f==OL_DAMAGE && (ovaPolicy.board&OVA_BOARD_DAMAGE))return va("%i",stats[3]);
        if(f==OL_MVPS && (ovaPolicy.board&OVA_BOARD_MVP) && stats[9]>=0)return va("%i",stats[9]);
        if((f==OL_KILLS || f==OL_DEATHS) && (ovaPolicy.board&OVA_BOARD_KD))return va("%i",stats[f==OL_KILLS?1:2]);
        if(f==OL_PERCENT && (ovaPolicy.board&OVA_BOARD_WEAPON))return va("%i%%",s->accuracy);
    }
    return "";
}
/* Never identify players by display text. Preserve the frozen identity for
 * awards, use a validated client slot for live rows and plain historical data. */
static const ovaPreparedName_t *OL_Name(int ev,int field,int row){
    int id=-1;
    if(field==OL_SELF)id=cg.clientNum;
    else if(field==OL_RACER && (ev==OL_RACE || ev==OL_RECORD) && row<cg.ovaRacePlayerCount)id=cg.ovaRacePlayers[row];
    else if(field==OL_NAME){
        if(ev==OL_POTM || ev==OL_SERIES)return &olClipName;
        if(ev==OL_RANK && cgs.ovaTop.display[1][row].counts[OVA_NAME_STATIC_SLOT])return &cgs.ovaTop.display[1][row];
        if(ev==OL_ROUND)return &cgs.ovaMvpDisplay[row];
        if(ev==OL_MATCH)return &cgs.ovaMatchMvpDisplay;
        if(ev==OL_SUMMARY)id=row;
        if(ev==OL_BOARD || ev==OL_FINAL)return &cgs.clientinfo[cg.scores[row].client].ovaPreparedScoreName;
    }
    if(id>=0 && id<MAX_CLIENTS && cgs.clientinfo[id].infoValid)return &cgs.clientinfo[id].ovaPreparedName;
    return NULL;
}
static void OL_Prepare(olCache_t *c,int start,int subject){
    int i,j,k=0,order[MAX_CLIENTS];
    const olView_t *v=&c->view;
    if((v->event==OL_POTM || v->event==OL_SERIES) && olClipEpoch!=start){
        char raw[OVA_NAME_RAW_CAPACITY];
        raw[0]=olClipPlain[0]=0;memset(&olClipName,0,sizeof(olClipName));
        if(trap_OVA_GetEngineValue(raw,sizeof(raw),"ova.cgame.liveReplayPlayer")){
            OVA_PlainPlayerName(olClipPlain,sizeof(olClipPlain),raw);
            CG_PrepareName(&olClipName,raw);
        }
        olClipEpoch=start;
    }
    c->count=OL_Rows(v,order);
    for(i=0;i<v->count;i++){
        const olNode_t *e=&v->node[i];
        if(e->field<OL_TITLE)continue;
        for(j=0;j<(e->field>=OL_NAME?c->count:1);j++,k++){
            const char *s=OL_Text(v->event,e,e->field>=OL_NAME?order[j]:0);
            Q_strncpyz(c->cell[k].text,s,sizeof(c->cell[k].text));
            c->cell[k].name=v->effects && *s?OL_Name(v->event,e->field,e->field>=OL_NAME?order[j]:0):NULL;
            c->cell[k].width=c->cell[k].name?c->cell[k].name->width:CG_DrawStrlen(c->cell[k].text);
        }
    }
    c->start=start;c->sequence=cgs.serverCommandSequence;c->roster=cgs.ovaScoreFooterRevision;
    c->subject=subject;c->valid=1;
}
static void OL_Paint(olCache_t *c,int elapsed){
    const olView_t *v=&c->view;
    int i,j,k=0;
    float a=1,fx=1,fy=1,x,y,px,py,w,h,cell;
    vec4_t color;
    int panelHeight=v->h;
    /* Collapse unused table rows while retaining footer and cell clearance. */
    if(v->event==OL_SUMMARY && c->count<v->rows){
        panelHeight-=(v->rows-c->count)*v->step;
        for(i=0;i<v->count;i++){
            const olNode_t *node=&v->node[i];
            if(node->field==OL_BOX && !node->y && node->h==v->h)continue;
            panelHeight=MAX(panelHeight,node->y+node->h+
                (node->field>=OL_NAME && c->count?(c->count-1)*v->step:0));
        }
    }
    if(v->inMs && elapsed<v->inMs)a=(float)elapsed/v->inMs;
    if(v->duration && v->outMs && elapsed>v->duration-v->outMs)a=(float)(v->duration-elapsed)/v->outMs;
    if(a<=0)return;
    if(cgs.glconfig.vidWidth>0 && cgs.glconfig.vidHeight>0){
        fx=(4.0f*cgs.glconfig.vidHeight)/(3.0f*cgs.glconfig.vidWidth);
        if(fx>1){fy=1/fx;fx=1;}
    }
    x=320+(v->x-320)*fx;y=240+(v->y-240+v->slide*(1-a))*fy;
    if(v->bg[3]){Vector4Copy(v->bg,color);color[3]*=a;CG_FillRect(x,y,v->w*fx,panelHeight*fy,color);}
    if(v->edge[3]){Vector4Copy(v->edge,color);color[3]*=a;CG_DrawRect(x,y,v->w*fx,panelHeight*fy,1,color);}
    for(i=0;i<v->count;i++){
        const olNode_t *e=&v->node[i];
        px=x+e->x*fx;py=y+e->y*fy;w=e->w*fx;h=e->h*fy;
        Vector4Copy(e->color,color);color[3]*=a;
        if(e->field==OL_BOX){
            if(!e->y && e->h==v->h)h=panelHeight*fy;
            CG_FillRect(px,py,w,h,color);continue;
        }
        if(e->field==OL_ICON){
            if(cg_weapons[e->font].weaponIcon){
                trap_R_SetColor(color);CG_DrawPic(px,py,w,h,cg_weapons[e->font].weaponIcon);trap_R_SetColor(NULL);
            }
            continue;
        }
        for(j=0;j<(e->field>=OL_NAME?c->count:1);j++,k++,py+=v->step*fy){
            int width=c->cell[k].width;
            if(!width || !color[3])continue;
            cell=MIN(e->h*.52f*fx,w/width);
            if(c->cell[k].name){
                CG_DrawPreparedName(px+e->align*(w-cell*width)*.5f,py,c->cell[k].name,color,cell,h,0);
                continue;
            }
            if(e->font==1 && CG_OVADisplayString(px+e->align*w*.5f,py,c->cell[k].text,color,h,w,e->align))continue;
            CG_DrawUnicodeStringExtFloat(px+e->align*(w-cell*width)*.5f,py,c->cell[k].text,color,qtrue,
                e->font==2,cell,h,0);
        }
    }
}
static int OL_Draw(int event,int start){
    int i,best=-1,priority=-1,subject=event==OL_ACC?CG_AccuracySubject():-1;
    olCache_t *c;
    olOriginal=NULL;
    if(!(olMask&(1<<event)) || cg.time<start)return 0;
    for(i=0;i<OL_COUNT;i++){
        olView_t *v=&olViews[i].view;
        int age;
        if(!v->count || v->event!=event || v->priority<=priority || !OL_Allowed(v))continue;
        age=cg.time-start-v->delay;
        if(age<0 || (v->duration && age>=v->duration) || (olViews[i].skip && olViews[i].start==start))continue;
        best=i;priority=v->priority;
    }
    /* Delays and skips suppress only automatic presentations. Always
     * preserve the local scoreboard and accuracy fallback. */
    if(best<0)return event==OL_ROUND || event==OL_MATCH || event==OL_RANK ||
        event==OL_POTM || event==OL_SERIES;
    c=&olViews[best];
    if(c->start!=start)c->skip=0;
    if(c->view.original){olLast=best;olOriginal=&c->view;c->start=start;return 0;}
    if(!c->valid || c->start!=start ||
       (c->sequence!=cgs.serverCommandSequence && (event==OL_BOARD || event==OL_FINAL ||
        event==OL_ACC || event==OL_RACE || event==OL_RECORD || event==OL_RANK)) ||
       c->roster!=cgs.ovaScoreFooterRevision || c->subject!=subject)OL_Prepare(c,start,subject);
    if(event==OL_SUMMARY && !c->count)return 0;
    OL_Paint(c,cg.time-start-c->view.delay);
    olLast=best;
    return 1;
}
static void OL_BeginFrame(void){
    olLast=-1;olOriginal=NULL;
    if(!olMask)return;
    if(!cg.showScores && cg.predictedPlayerState.pm_type!=PM_INTERMISSION)olBoardTime=0;
    if(!cg.showAcc)olAccTime=0;
    if(!olMessageTime)olMessageTime=cg.time;
}
static void OL_Extras(void){
    if(!olMask || !cg.snap || cgs.ovaShowChatHistory || cg.showScores || cg.showAcc || cg.scoreBoardShowing ||
       CG_OVAPresentationActive() || OVA_EndShotPending())return;
    if(olBalanceTime && cg.time-olBalanceTime<8000 && OL_Draw(OL_BALANCE,olBalanceTime))return;
    if(ovaRoundStatsTime && cg.time-ovaRoundStatsTime<8000 && !cg.warmup && !ovaHudTimerPhase && ovaHudStateTime && cg.time-ovaHudStateTime<2000 && cg.snap->ps.pm_type!=PM_INTERMISSION &&
       OVA_ENABLED(OVA_MOD_STATS_UI) && OL_Draw(OL_SUMMARY,ovaRoundStatsTime))return;
    if(cg.warmup && olMessageTime && cg.time-olMessageTime<10000)OL_Draw(OL_MESSAGE,olMessageTime);
}
