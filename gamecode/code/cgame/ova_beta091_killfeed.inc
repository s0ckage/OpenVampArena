/* Existing EV_OBITUARY delivery has already passed CG_CheckEvents deduplication.
 * Fixed ring, cached weapon icons and existing text renderer; no allocations,
 * asset registration, model rendering or network messages on a kill. */
#define OVA_KILLFEED_CAPACITY 8
typedef struct {
    int at,weapon,teamKill,selfKill;
    ovaPreparedName_t killer,victim;
} ovaKillFeedEntry_t;
static ovaKillFeedEntry_t ovaKillFeed[OVA_KILLFEED_CAPACITY];
static int ovaKillFeedCount,ovaKillFeedClock,ovaKillFeedNext;
void OVA_ResetKillFeed(void) {
    ovaKillFeedCount=0;
    ovaKillFeedNext=0;
    ovaKillFeedClock=cg.time;
}
static int OVA_KillFeedWeapon(int mod) {
    switch(mod) {
    case MOD_GAUNTLET:return WP_GAUNTLET;
    case MOD_MACHINEGUN:return WP_MACHINEGUN;
    case MOD_SHOTGUN:return WP_SHOTGUN;
    case MOD_GRENADE:case MOD_GRENADE_SPLASH:return WP_GRENADE_LAUNCHER;
    case MOD_ROCKET:case MOD_ROCKET_SPLASH:return WP_ROCKET_LAUNCHER;
    case MOD_LIGHTNING:return WP_LIGHTNING;
    case MOD_RAILGUN:return WP_RAILGUN;
    case MOD_PLASMA:case MOD_PLASMA_SPLASH:return WP_PLASMAGUN;
    case MOD_BFG:case MOD_BFG_SPLASH:return WP_BFG;
    case MOD_GRAPPLE:return WP_GRAPPLING_HOOK;
    case MOD_NAIL:return WP_NAILGUN;
    case MOD_CHAINGUN:return WP_CHAINGUN;
    case MOD_PROXIMITY_MINE:return WP_PROX_LAUNCHER;
    default:return WP_NONE;
    }
}
void OVA_AddKillFeed(const entityState_t *event) {
    int victim=event->otherEntityNum,killer=event->otherEntityNum2;
    ovaKillFeedEntry_t *entry;
    if(victim<0 || victim>=MAX_CLIENTS)return;
    if(cg.time<ovaKillFeedClock)OVA_ResetKillFeed();ovaKillFeedClock=cg.time;
    entry=&ovaKillFeed[ovaKillFeedNext];
    ovaKillFeedNext=(ovaKillFeedNext+1)%OVA_KILLFEED_CAPACITY;
    entry->teamKill=entry->selfKill=0;
    entry->killer.width=0;
    entry->at=cg.time;entry->weapon=OVA_KillFeedWeapon(event->eventParm);
    CG_FreezePreparedName(&entry->victim,&cgs.clientinfo[victim].ovaPreparedName);
    if(killer>=0 && killer<MAX_CLIENTS) {
        entry->selfKill=killer==victim;
        entry->teamKill=!entry->selfKill && event->generic1;
        if(!entry->selfKill) CG_FreezePreparedName(&entry->killer,&cgs.clientinfo[killer].ovaPreparedName);
    }
    if(ovaKillFeedCount<OVA_KILLFEED_CAPACITY)ovaKillFeedCount++;
}
static void OVA_DrawKillFeed(void) {
    int i,age,rows=MAX(1,MIN(8,cg_killFeedLines.integer));
    int duration=MAX(1000,MIN(10000,cg_killFeedTime.integer));
    float scale=.9f*Com_Clamp(.75f,1.25f,cg_killFeedScale.value),x,y,alpha;
    vec4_t ink;ovaKillFeedEntry_t *entry;
    if(!cg_killFeed.integer || !cg.snap || cg.showScores || cg.scoreBoardShowing ||
       CG_OVAPresentationActive() || cgs.ovaShowChatHistory ||
       (trap_Key_GetCatcher()&(KEYCATCH_UI|KEYCATCH_CONSOLE)) ||
       cg.snap->ps.pm_type==PM_INTERMISSION)return;
    if(cg.time<ovaKillFeedClock)OVA_ResetKillFeed();ovaKillFeedClock=cg.time;
    /* Existing top-left margin and slots; names/icons have no background panel. */
    x=11;
    for(i=0;i<MIN(rows,ovaKillFeedCount);i++) {
        entry=&ovaKillFeed[(ovaKillFeedNext+OVA_KILLFEED_CAPACITY-1-i)%OVA_KILLFEED_CAPACITY];age=cg.time-entry->at;
        if(age<0 || age>=duration)continue;
        alpha=age>duration-1000?(duration-age)/1000.0f:1.0f;y=10+i*17*scale;
        ink[0]=ink[1]=ink[2]=1;ink[3]=alpha;
        if(entry->killer.width)
            CG_DrawFrozenName(x,y,&entry->killer,ink,5.5f*scale,12*scale,15);
        else
            CG_DrawUnicodeStringExtFloat(x,y,entry->selfKill?"SELF":"WORLD",ink,qtrue,qfalse,5.5f*scale,12*scale,15);
        if(entry->weapon>WP_NONE && entry->weapon<WP_NUM_WEAPONS && cg_weapons[entry->weapon].weaponIcon) {
            trap_R_SetColor(ink);CG_DrawPic(x+87*scale,y-1,14*scale,14*scale,cg_weapons[entry->weapon].weaponIcon);trap_R_SetColor(NULL);
        } else CG_DrawUnicodeStringExtFloat(x+89*scale,y,"X",ink,qtrue,qfalse,6*scale,12*scale,1);
        CG_DrawFrozenName(x+106*scale,y,&entry->victim,ink,5.5f*scale,12*scale,15);
        if(entry->teamKill)CG_DrawUnicodeStringExtFloat(x+192*scale,y,"TK",ink,qtrue,qfalse,5*scale,12*scale,2);
    }
}
