/* SPDX-License-Identifier: GPL-2.0-or-later
 * Same grammar in both VMs. All tokens are data, never console input. */
#ifndef OVA_LAYOUT_H
#define OVA_LAYOUT_H
#define OL_BYTES 640
#define OL_TOTAL 4096
#define OL_NODES 16
#define OL_CELLS 160
#define OL_ROWS 24
enum { OL_ROUND,OL_SUMMARY,OL_MATCH,OL_RANK,OL_BOARD,OL_FINAL,OL_ACC,
       OL_RACE,OL_RECORD,OL_BALANCE,OL_MESSAGE,OL_POTM,OL_SERIES,OL_ARENA,OL_LIVE,OL_CHAT,OL_COUNT };
static const char *olNames[OL_COUNT]={"round","summary","match","rank","board","final",
    "accuracy","race","records","balance","message","potm","series","arena","live","chat"};
enum { OL_BOX,OL_ICON,OL_TITLE,OL_RED,OL_BLUE,OL_ROUNDNO,OL_NOTICE,OL_SELF,
       OL_NAME,OL_TEAM,OL_KILLS,OL_DEATHS,OL_DAMAGE,OL_SCORE,OL_PING,OL_MVPS,OL_PLACE,
       OL_ELO,OL_DELTA,OL_CHANGE,OL_WEAPON,OL_CURRENT,OL_LAST,OL_OVERALL,OL_TIME,
       OL_RACER,OL_BEST,OL_PERCENT,OL_FIELD_COUNT };
static const char *olFields[OL_FIELD_COUNT]={"box","icon","title","red","blue","roundno","notice","self",
    "name","team","kills","deaths","damage","score","ping","mvps","place",
    "elo","delta","change","weapon","current","last","overall","time","racer","best","percent"};
typedef struct {
    int field,x,y,w,h,align,font;
    float color[4];
    char literal[56];
} olNode_t;
typedef struct {
    int event,mode,audience,state,anchor,x,y,w,h,delay,duration,inMs,outMs,slide,priority,skip;
    int rows,step,sort,count,effects,original;
    int enabled,refresh,cycle,manual,portrait,pages,highlights,heights[3];
    float palette[5][4];
    int placement[7][3];
    float bg[4],edge[4];
    olNode_t node[OL_NODES];
} olView_t;

static int OL_Token(const char **p,char *dst) {
    int n=0,c;
    while(**p==' ')(*p)++;
    while(**p && **p!=' ') {
        c=**p;
        if(n>=55 || !((c>='a' && c<='z') || (c>='A' && c<='Z') ||
            (c>='0' && c<='9') || c=='_' || c=='-' || c=='+' || c=='.'))return 0;
        dst[n++]=c;(*p)++;
    }
    dst[n]=0;
    return n;
}
static int OL_Int(const char **p,int lo,int hi,int *out) {
    char word[56];int n=OL_Token(p,word),i,v=0,sign;
    if(!n || n>6)return 0;
    sign=word[0]=='-';
    if(n==sign)return 0;
    for(i=sign;i<n;i++){
        if(word[i]<'0' || word[i]>'9')return 0;
        v=v*10+word[i]-'0';
    }
    if(sign)v=-v;
    if(v<lo || v>hi)return 0;
    *out=v;return 1;
}
static int OL_Enum(const char **p,const char **names,int count,int *out) {
    char word[56];int i;
    if(!OL_Token(p,word))return 0;
    for(i=0;i<count;i++)if(!strcmp(word,names[i])){*out=i;return 1;}
    return 0;
}
static int OL_Color(const char **p,float *rgba) {
    char word[56];int i,c;
    if(OL_Token(p,word)!=4)return 0;
    for(i=0;i<4;i++){
        c=word[i];
        if(c>='0' && c<='9')c-='0';
        else if(c>='a' && c<='f')c=c-'a'+10;
        else return 0;
        rgba[i]=c/15.0f;
    }
    return 1;
}
/* Reject a column that cannot be bound in this event. Keep this list
 * shared by the map compiler and the client packet reader. */
static int OL_FieldAllowed(int event,int field) {
    if(field<=OL_ROUNDNO || field==OL_SELF)return 1;
    switch(event){
    case OL_BOARD:case OL_FINAL:
        return (field>=OL_NAME && field<=OL_PLACE) || field==OL_PERCENT;
    case OL_MATCH:case OL_ROUND:
        return field==OL_NAME || field==OL_DAMAGE || field==OL_KILLS ||
            field==(event==OL_ROUND?OL_TEAM:OL_MVPS);
    case OL_SUMMARY:return field==OL_NAME || field==OL_DAMAGE || field==OL_PERCENT;
    case OL_RANK:return field==OL_NAME || (field>=OL_PLACE && field<=OL_CHANGE);
    case OL_ACC:return field>=OL_WEAPON && field<=OL_OVERALL;
    case OL_RACE:case OL_RECORD:
        return field==OL_PLACE || field==OL_NAME || (field>=OL_TIME && field<=OL_BEST);
    case OL_POTM:case OL_SERIES:return field==OL_NAME;
    case OL_BALANCE:return field==OL_NOTICE;
    default:return 0;
    }
}
static int OL_Parse(olView_t *out,const char *s) {
    static const char *styles[]={"plain","effects"};
    static const char *anchors[]={"tl","tc","tr","cl","cc","cr","bl","bc","br"};
    static const char *modes[]={"any","vamp","classic","race"};
    static const char *states[]={"any","warmup","play","end"};
    static const char *order[]={"server","score","damage","kills","ping"};
    static const char *fonts[]={"mono","display","shadow"};
    static const char *align[]={"left","center","right"};
    olView_t t;olNode_t *e;char word[56];int cells=0,i,repeat,visible=0;
    if(!s || !*s || strlen(s)>=OL_BYTES)return 0;
    memset(&t,0,sizeof(t));
#define OL_NUM(k,a,b) if(!OL_Int(&s,a,b,&t.k))return 0
    if(!OL_Token(&s,word))return 0;
    if(!strcmp(word,"chat1")){
        t.event=OL_CHAT;
        if(!OL_Color(&s,t.bg) || !OL_Color(&s,t.edge) || !OL_Color(&s,t.palette[0]) ||
            !OL_Int(&s,75,120,&t.placement[0][2]) || !OL_Int(&s,-20,20,&t.placement[0][1]) ||
            !OL_Int(&s,0,70,&t.placement[0][0]) || *s)return 0;
        t.count=1;*out=t;return 1;
    }
    if(!strcmp(word,"arena1") || !strcmp(word,"live1")){
        t.event=!strcmp(word,"arena1")?OL_ARENA:OL_LIVE;
        if(t.event==OL_ARENA){
            OL_NUM(enabled,0,1);OL_NUM(refresh,500,5000);OL_NUM(cycle,0,60000);
            if(t.cycle && t.cycle<2000)return 0;
            OL_NUM(manual,0,1);OL_NUM(portrait,0,1);OL_NUM(pages,0,15);OL_NUM(highlights,0,1);
            for(i=0;i<3;i++){OL_NUM(heights[i],150,300);}
        }
        for(i=0;i<(t.event==OL_ARENA?5:3);i++){
            if(!OL_Color(&s,t.palette[i]) || t.palette[i][3]<.7f)return 0;
        }
        if(t.event==OL_LIVE){
            static const char *items[]={"scores","timer","alive","red","blue","race","accuracy"};
            int slot;
            while(*s){
                if(!OL_Enum(&s,items,7,&slot) || t.placement[slot][2] ||
                   !OL_Int(&s,-60,slot==6?0:60,&t.placement[slot][0]) ||
                   !OL_Int(&s,slot==6?-50:0,50,&t.placement[slot][1]) ||
                   !OL_Int(&s,75,120,&t.placement[slot][2]))return 0;
            }
        }
        if(*s)return 0;
        t.count=1;*out=t;return 1;
    }
    if(strcmp(word,"v1") ||
       !OL_Enum(&s,olNames,OL_ARENA,&t.event) || !OL_Enum(&s,modes,4,&t.mode))return 0;
    OL_NUM(audience,0,4+MAX_CLIENTS);
    if(!OL_Enum(&s,states,4,&t.state) || !OL_Enum(&s,anchors,9,&t.anchor))return 0;
    OL_NUM(x,-640,640);OL_NUM(y,-480,480);OL_NUM(w,16,640);OL_NUM(h,8,480);
    t.x+=(t.anchor%3)*(640-t.w)/2;t.y+=(t.anchor/3)*(480-t.h)/2;
    if(t.x<0 || t.y<0 || t.x+t.w>640 || t.y+t.h>480 ||
       !OL_Color(&s,t.bg) || !OL_Color(&s,t.edge))return 0;
    OL_NUM(delay,0,10000);OL_NUM(duration,0,10000);OL_NUM(inMs,0,2000);OL_NUM(outMs,0,2000);
    OL_NUM(slide,-80,80);OL_NUM(priority,0,99);OL_NUM(skip,0,1);
    OL_NUM(rows,1,OL_ROWS);OL_NUM(step,0,64);
    if((t.rows>1 && !t.step) || (t.duration && t.inMs+t.outMs>t.duration) ||
       !OL_Enum(&s,order,5,&t.sort))return 0;
#undef OL_NUM
    if(t.sort && t.event!=OL_BOARD && t.event!=OL_FINAL)return 0;
    t.effects=t.event==OL_BOARD || t.event==OL_FINAL;
    if(!Q_strncmp(s," names.",7)){
        s+=7;
        if(!OL_Enum(&s,styles,2,&t.effects))return 0;
    }
    if(!Q_strncmp(s," original",9)){
        s+=9;
        if(t.event==OL_BOARD || t.event==OL_FINAL){
            if(t.w<480 || t.h<300 || !OL_Color(&s,t.palette[0]) || !OL_Color(&s,t.palette[1]))return 0;
        }else if(t.event==OL_SUMMARY || t.event==OL_MESSAGE || t.event==OL_BALANCE)return 0;
        if(*s)return 0;
        t.count=t.original=1;*out=t;return 1;
    }
    while(*s) {
        if(t.count>=OL_NODES)return 0;
        e=&t.node[t.count++];
        if(!OL_Enum(&s,olFields,OL_FIELD_COUNT,&e->field) ||
           !OL_FieldAllowed(t.event,e->field) ||
           !OL_Int(&s,0,t.w,&e->x) || !OL_Int(&s,0,t.h,&e->y) ||
           !OL_Int(&s,1,t.w,&e->w) || !OL_Int(&s,1,t.h,&e->h) ||
           !OL_Color(&s,e->color))return 0;
        repeat=e->field>=OL_NAME?t.rows:1;
        cells+=repeat;
        if(cells>OL_CELLS || e->x+e->w>t.w || e->y+e->h+(repeat-1)*t.step>t.h)return 0;
        if(e->field==OL_BOX)continue;
        if(e->field==OL_ICON) {
            if(!OL_Int(&s,1,WP_NUM_WEAPONS-1,&e->font))return 0;
        }else{
            if(e->h<6 || e->h>48 || !OL_Enum(&s,align,3,&e->align) ||
               !OL_Enum(&s,fonts,3,&e->font))return 0;
            if(e->field==OL_TITLE){
                if(!OL_Token(&s,e->literal))return 0;
                for(i=0;e->literal[i];i++)if(e->literal[i]=='_')e->literal[i]=' ';
            }
            if(e->color[3]>0)visible=1;
        }
    }
    /* Only compact edge notices may appear during play. */
    if((t.event==OL_MESSAGE || t.event==OL_BALANCE) &&
       (t.h>66 || t.w>500 || (t.y+t.h+(t.slide<0?-t.slide:t.slide)>146 && t.y-(t.slide<0?-t.slide:t.slide)<320)))return 0;
    if(!visible)return 0;
    *out=t;return 1;
}
#endif
