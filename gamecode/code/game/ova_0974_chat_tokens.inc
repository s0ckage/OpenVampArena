/* OSP 1.03 chat tokens, evaluated only after accepted team-chat rate limits.
 * Original unmodified OSP1.03a QVM is the runtime oracle: uppercase H/A
 * are colored (contrary to its old README), lowercase h/a are plain.
 * #L is the nearest significant spawn, not target_location; #C keeps the
 * saved death location. At most six substitutions, exactly as original OSP.
 * No recursion, files, allocation, extra packets or normal-frame work. */
#define OVA_CHAT_TOKEN_COUNT 16
#define OVA_CHAT_TOKEN_BYTES 192
typedef struct {int id,visible;float distance;} ovaChatItem_t;
/* GAME dispatch is single-threaded. Scratch is reused, never persisted/serialized. */
static ovaChatItem_t ovaChatItems[MAX_GENTITIES];
static int ovaChatItemCount,ovaChatTraceCount;
#define OVA_CHAT_TRACE_BUDGET 32
static vec3_t ovaChatEye,ovaChatForward;
static const char ovaChatTokenCodes[]="AaHCDFIKLMPRTUWh";
static const char *OVA_ChatWeapon(int weapon) {
    static const char *names[]={"none","GAUNTLET","MG","SG","GL","RL","LG","RG","PG","BFG","GR","NG","PL","CG"};
    return weapon>0 && weapon<(int)(sizeof(names)/sizeof(names[0]))?names[weapon]:"";
}
static int QDECL OVA_ChatItemCompare(const void *a,const void *b) {
    const ovaChatItem_t *x=a,*y=b;
    if(x->distance<y->distance)return -1;if(x->distance>y->distance)return 1;
    return x->id-y->id;
}
static qboolean OVA_ChatSignificant(const gitem_t *item) {
    return item && (item->giType==IT_WEAPON || item->giType==IT_ARMOR || item->giType==IT_POWERUP ||
        (item->giType==IT_HEALTH && item->quantity>=100));
}
static void OVA_ChatPrepareItems(gentity_t *ent) {
    int i;vec3_t delta;gentity_t *item;
    if(ovaChatItemCount>=0)return;ovaChatItemCount=0;
    VectorCopy(ent->client->ps.origin,ovaChatEye);ovaChatEye[2]+=ent->client->ps.viewheight;
    AngleVectors(ent->client->ps.viewangles,ovaChatForward,NULL,NULL);
    for(i=level.maxclients;i<level.num_entities && i<MAX_GENTITIES;i++) {
        item=&g_entities[i];if(!item->inuse || !item->item || item->s.eType!=ET_ITEM)continue;
        VectorSubtract(item->r.currentOrigin,ent->client->ps.origin,delta);
        ovaChatItems[ovaChatItemCount].id=i;ovaChatItems[ovaChatItemCount].visible=0;
        ovaChatItems[ovaChatItemCount++].distance=DotProduct(delta,delta);
    }
    qsort(ovaChatItems,ovaChatItemCount,sizeof(ovaChatItems[0]),OVA_ChatItemCompare);
}
static qboolean OVA_ChatItemVisible(gentity_t *ent,ovaChatItem_t *entry) {
    trace_t trace;vec3_t delta;float dot;
    if(entry->visible)return entry->visible>0;
    VectorSubtract(g_entities[entry->id].r.currentOrigin,ovaChatEye,delta);dot=DotProduct(delta,ovaChatForward);
    entry->visible=-1;
    /* General facing cone, then exact center LOS; cheap rejection before trace. */
    if(dot<0 || dot*dot<0.25f*DotProduct(delta,delta))return qfalse;
    if(!trap_InPVS(ovaChatEye,g_entities[entry->id].r.currentOrigin))return qfalse;
    if(ovaChatTraceCount>=OVA_CHAT_TRACE_BUDGET){entry->visible=0;return qfalse;}
    ovaChatTraceCount++;
    trap_Trace(&trace,ovaChatEye,NULL,NULL,g_entities[entry->id].r.currentOrigin,ent-g_entities,MASK_SOLID);
    if(trace.fraction==1.0f && !trace.startsolid && !trace.allsolid)entry->visible=1;
    return entry->visible>0;
}
static const char *OVA_ChatNearestItem(gentity_t *ent,char token) {
    int i;gentity_t *item;
    OVA_ChatPrepareItems(ent);
    for(i=0;i<ovaChatItemCount;i++) {
        item=&g_entities[ovaChatItems[i].id];
        if(token=='K'){if(item->item->giType!=IT_AMMO)continue;}
        else if(token=='R'){if(item->item->giType!=IT_HEALTH && item->item->giType!=IT_ARMOR)continue;}
        else if(!OVA_ChatSignificant(item->item))continue;
        if(token=='L') {if(item->flags&FL_DROPPED_ITEM)continue;}
        else {
            if((item->s.eFlags&EF_NODRAW) || !(item->r.contents&CONTENTS_TRIGGER))continue;
            if(!OVA_ChatItemVisible(ent,&ovaChatItems[i])) {
                /* Do not report false absence if the bounded LOS budget ended. */
                if(!ovaChatItems[i].visible)return "unknown";
                continue;
            }
        }
        return item->item->pickup_name;
    }
    return "";
}
static void OVA_ChatTokenName(char *out,int size,int id,int when) {
    if(id<0 || id>=level.maxclients || id>=MAX_CLIENTS || when<=0 ||
       level.clients[id].pers.connected!=CON_CONNECTED || level.clients[id].pers.enterTime>=when) {
        out[0]=0;return;
    }
    Q_strncpyz(out,level.clients[id].pers.ovaPlainName,size);
    if(!out[0])Q_strncpyz(out,"unnamed",size);
}
static void OVA_ChatTokenValue(gentity_t *ent,char token,char *out,int size) {
    gclient_t *cl=ent->client;int i,nearest=-1,value;float best=0,d;vec3_t delta;
    gitem_t *item;char location[64];
    out[0]=0;
    switch(token) {
    case 'h':case 'a':
        Com_sprintf(out,size,"%i^5",token=='h'?ent->health:cl->ps.stats[STAT_ARMOR]);break;
    case 'H':case 'A':
        value=token=='H'?ent->health:cl->ps.stats[STAT_ARMOR];
        /* Measured original boundaries: <50 red, <100 yellow, >=100 white. */
        Com_sprintf(out,size,"^%c%i^5",value<50?'1':value<100?'3':'7',value);break;
    case 'D':OVA_ChatTokenName(out,size,cl->ovaChatHurtClient,cl->ovaChatHurtTime);break;
    case 'T':OVA_ChatTokenName(out,size,cl->lastDmgGivenEntityNum,cl->lastDmgGivenTime);break;
    case 'F':
        if(cl->sess.sessionTeam!=TEAM_RED && cl->sess.sessionTeam!=TEAM_BLUE){out[0]=0;break;}
        for(i=0;i<level.maxclients && i<MAX_CLIENTS;i++) {
            if(i==ent-g_entities || level.clients[i].pers.connected!=CON_CONNECTED ||
               level.clients[i].sess.sessionTeam!=cl->sess.sessionTeam || g_entities[i].health<=0 ||
               level.clients[i].ps.pm_type==PM_DEAD || level.clients[i].isEliminated)continue;
            VectorSubtract(cl->ps.origin,level.clients[i].ps.origin,delta);d=DotProduct(delta,delta);
            if(nearest<0 || d<best){nearest=i;best=d;}
        }
        if(nearest>=0)Q_strncpyz(out,level.clients[nearest].pers.ovaPlainName,size);
        else out[0]=0;break;
    case 'L':
        Q_strncpyz(out,OVA_ChatNearestItem(ent,'L'),size);if(out[0])Q_strcat(out,size,"^5");break;
    case 'C':
        if(!cl->pers.lastDeathTime){out[0]=0;break;}
        /* Resolve the saved death point only on send; use existing map locations. */
        {gentity_t point;memset(&point,0,sizeof(point));point.client=cl;
         VectorCopy(cl->pers.ovaChatDeathOrigin,point.r.currentOrigin);
         if(Team_GetLocationMsg(&point,location,sizeof(location))){Q_strncpyz(out,location,size);Q_strcat(out,size,"^5");}
         else out[0]=0;}break;
    case 'I':case 'K':case 'R':Q_strncpyz(out,OVA_ChatNearestItem(ent,token),size);if(out[0])Q_strcat(out,size,"^5");break;
    case 'P':
        i=cl->pers.ovaChatPickupItem;
        Q_strncpyz(out,i>0 && i<bg_numItems?bg_itemlist[i].pickup_name:"",size);if(out[0])Q_strcat(out,size,"^5");break;
    case 'M':
        Q_strncpyz(out,"^5 ",size);
        for(i=1;i<bg_numItems;i++) {
            item=&bg_itemlist[i];value=item->giTag;
            if(item->giType==IT_AMMO && value>WP_NONE && value<WP_NUM_WEAPONS &&
               (cl->ps.stats[STAT_WEAPONS]&(1<<value)) && cl->ps.ammo[value]>=0 && cl->ps.ammo[value]<=5)
                {Q_strcat(out,size," ");Q_strcat(out,size,OVA_ChatWeapon(value));}
        }
        break;
    case 'U':
        for(i=1;i<MAX_POWERUPS;i++)if(cl->ps.powerups[i]>level.time) {
            const char *name=i==PW_QUAD?"Quad":i==PW_BATTLESUIT?"BS":i==PW_HASTE?"Haste":
                i==PW_INVIS?"Invis":i==PW_REGEN?"Regen":i==PW_FLIGHT?"Flight":NULL;
            item=BG_FindItemForPowerup(i);if(!name && item)name=item->pickup_name;
            if(!name)continue;
            Q_strcat(out,size,out[0]?" ^3":"[^3");Q_strcat(out,size,name);
        }
        if(out[0])Q_strcat(out,size,"^5]");else Q_strncpyz(out,"^5 ",size);break;
    case 'W':Q_strncpyz(out,OVA_ChatWeapon(cl->ps.weapon),size);break;
    }
}
/* Atom boundaries only. The existing OVA097_Utf8ChatCopy remains the sole strict
 * protocol validator and normalizes quotes after expansion. */
static int OVA_ChatAppendAtom(char *out,int capacity,int *used,const char *p) {
    int n=OVA_TextSpan(p);
    if(*used+n>=capacity)return 0;
    memcpy(out+*used,p,n);*used+=n;out[*used]=0;return n;
}
static const char *G_TeamSayTokens(gentity_t *ent,const char *message) {
    static char output[MAX_RAT_SAY_TEXT];
    char values[OVA_CHAT_TOKEN_COUNT][OVA_CHAT_TOKEN_BYTES];
    const char *p=message,*index,*value;unsigned int seen=0;int n,used=0,expanded=0,capacity=MAX_RAT_SAY_TEXT;
    if(!ent || !ent->client || !message || !strchr(message,'#'))return message;
    if(!g_usesRatVM.integer && capacity>MAX_SAY_TEXT)capacity=MAX_SAY_TEXT;
    output[0]=0;ovaChatItemCount=-1;ovaChatTraceCount=0;
    while(*p) {
        index=(expanded<6 && *p=='#' && p[1])?strchr(ovaChatTokenCodes,p[1]):NULL;
        if(index) {
            n=index-ovaChatTokenCodes;
            if(!(seen&(1u<<n))){OVA_ChatTokenValue(ent,p[1],values[n],sizeof(values[n]));seen|=1u<<n;}
            value=values[n];p+=2;expanded++;
            while(*value){n=OVA_ChatAppendAtom(output,capacity,&used,value);if(!n)return output;value+=n;}
        } else {
            n=OVA_ChatAppendAtom(output,capacity,&used,p);if(!n)break;p+=n;
        }
    }
    return output;
}
