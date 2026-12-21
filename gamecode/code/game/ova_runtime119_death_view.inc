/* Eliminated team members: first-person own-team follow, then stationary
 * last-death view. Genuine spectators retain the native spectator controls. */
static qboolean OVA_TeamDead(gentity_t *ent) {
    return g_gametype.integer==GT_ELIMINATION &&
        (ent->client->sess.sessionTeam==TEAM_RED || ent->client->sess.sessionTeam==TEAM_BLUE) &&
        (ent->client->isEliminated || ent->health<=0);
}
static qboolean OVA_FollowTarget(gentity_t *ent,int id);
static void OVA_LeaveFollowView(gentity_t *ent) {
    gclient_t *cl=ent->client;vec3_t start,end,angles={0,0,0},forward,right;
    trace_t best,candidate;int side,id=cl->sess.spectatorClient;
    gentity_t *body=id>=0 && id<level.maxclients?&g_entities[id]:ent;
    /* Reuse the observed player's actual standing/crouched bounds. The native
     * spectator PMove retains height/duck transitions; this is one view detach. */
    VectorCopy(cl->ps.origin,start);angles[YAW]=cl->ps.viewangles[YAW];AngleVectors(angles,forward,right,NULL);
    VectorMA(start,-40,forward,end);
    trap_Trace(&best,start,body->r.mins,body->r.maxs,end,ent-g_entities,MASK_SOLID);
    if(best.fraction<.65f || best.startsolid || best.allsolid)for(side=-1;side<=1;side+=2) {
        VectorMA(start,side*40,right,end);
        trap_Trace(&candidate,start,body->r.mins,body->r.maxs,end,ent-g_entities,MASK_SOLID);
        if(!candidate.startsolid && !candidate.allsolid &&
           (best.startsolid || best.allsolid || candidate.fraction>best.fraction))best=candidate;
        if(!best.startsolid && !best.allsolid && best.fraction>=.99f)break;
    }
    SetClientViewAngle(ent,cl->ps.viewangles);
    StopFollowing(ent);
    if(!best.startsolid && !best.allsolid)VectorCopy(best.endpos,cl->ps.origin);
    VectorClear(cl->ps.velocity);
}
qboolean OVA_TrueSpecControls(gentity_t *ent,usercmd_t *cmd) {
    gclient_t *cl=ent->client;qboolean pressed;int edges;
    if((g_gametype.integer!=GT_ELIMINATION && g_gametype.integer!=GT_RACE) || cl->sess.sessionTeam!=TEAM_SPECTATOR)return qfalse;
    pressed=cmd->upmove>0 && !cl->pers.ovaSpecSpace;cl->pers.ovaSpecSpace=cmd->upmove>0;
    edges=cmd->buttons&~cl->buttons;
    if(edges&BUTTON_ATTACK)OVA_FollowCycle(ent,1);
    else if(edges&BUTTON_USE_HOLDABLE)OVA_FollowCycle(ent,-1);
    else if(pressed && cl->sess.spectatorState==SPECTATOR_FOLLOW) {
        OVA_LeaveFollowView(ent);
        cmd->upmove=0; /* Detach first. Held jump flies on subsequent commands. */
    }
    cl->oldbuttons=cl->buttons;cl->buttons=cmd->buttons;
    return qtrue; /* Native flight continues; its second button handler skips. */
}
static qboolean OVA_FollowTarget(gentity_t *ent,int id) {
    return id>=0 && id<level.maxclients && id!=ent-g_entities &&
        level.clients[id].pers.connected==CON_CONNECTED &&
        (level.clients[id].sess.sessionTeam==ent->client->sess.sessionTeam ||
         (ent->client->sess.sessionTeam==TEAM_SPECTATOR && level.clients[id].sess.sessionTeam!=TEAM_SPECTATOR)) &&
        !level.clients[id].isEliminated && g_entities[id].health>0;
}
void OVA_RecordDeathCamera(gentity_t *dead) {
    int i,id=dead-g_entities;
    if(g_gametype.integer!=GT_ELIMINATION)return;
    for(i=0;i<level.maxclients;i++) {
        gclient_t *cl=&level.clients[i];
        if(cl->pers.connected!=CON_CONNECTED || cl->sess.sessionTeam!=dead->client->sess.sessionTeam)continue;
        if(i!=id && (!OVA_TeamDead(&g_entities[i]) || cl->sess.spectatorClient!=id))continue;
        VectorCopy(dead->client->ps.origin,cl->pers.ovaDeathOrigin);
        cl->pers.ovaDeathHeight=dead->client->ps.viewheight;cl->pers.ovaDeathViewValid=qtrue;
    }
}
static void OVA_StationaryDeathView(gentity_t *ent,const usercmd_t *cmd) {
    gclient_t *cl=ent->client;
    if(!cl->pers.ovaDeathViewValid){VectorCopy(cl->ps.origin,cl->pers.ovaDeathOrigin);cl->pers.ovaDeathHeight=cl->ps.viewheight;cl->pers.ovaDeathViewValid=qtrue;}
    if(cl->ps.pm_flags&PMF_FOLLOW)SetClientViewAngle(ent,cl->ps.viewangles);
    cl->sess.spectatorState=SPECTATOR_FREE;cl->ps.pm_flags&=~(PMF_FOLLOW|PMF_SCOREBOARD);
    cl->ps.pm_type=PM_SPECTATOR;cl->ps.clientNum=ent-g_entities;cl->ps.stats[STAT_HEALTH]=0;
    cl->ps.viewheight=cl->pers.ovaDeathHeight;
    VectorCopy(cl->pers.ovaDeathOrigin,cl->ps.origin);VectorCopy(cl->ps.origin,ent->s.origin);VectorClear(cl->ps.velocity);
    if(cmd){PM_UpdateViewAngles(&cl->ps,cmd);cl->ps.commandTime=cmd->serverTime;}
    trap_UnlinkEntity(ent);
}
qboolean OVA_DeadFollowCycle(gentity_t *ent,int direction) {
    int i,start,id;
    if(g_gametype.integer==GT_ELIMINATION && (ent->client->sess.sessionTeam==TEAM_RED || ent->client->sess.sessionTeam==TEAM_BLUE) && !OVA_TeamDead(ent)) {
        return qtrue;
    }
    if(!OVA_TeamDead(ent))return qfalse;
    start=ent->client->sess.spectatorClient;
    if(start<0 || start>=level.maxclients)start=ent-g_entities;
    for(i=1;i<=level.maxclients;i++) {
        id=(start+i*(direction<0?-1:1)+level.maxclients)%level.maxclients;
        if(OVA_FollowTarget(ent,id)){ent->client->sess.spectatorClient=id;ent->client->sess.spectatorState=SPECTATOR_FOLLOW;return qtrue;}
    }
    OVA_StationaryDeathView(ent,NULL);return qtrue;
}
qboolean OVA_DeadFollowRequest(gentity_t *ent,int target) {
    if(g_gametype.integer==GT_ELIMINATION && (ent->client->sess.sessionTeam==TEAM_RED || ent->client->sess.sessionTeam==TEAM_BLUE) && !OVA_TeamDead(ent)) {
        return qtrue;
    }
    if(!OVA_TeamDead(ent))return qfalse;
    if(OVA_FollowTarget(ent,target)){ent->client->sess.spectatorClient=target;ent->client->sess.spectatorState=SPECTATOR_FOLLOW;}
    return qtrue;
}
qboolean OVA_DeadViewThink(gentity_t *ent,usercmd_t *cmd) {
    gclient_t *cl=ent->client;
    if(!OVA_TeamDead(ent))return qfalse;
    cl->pers.ovaSpecSpace=cmd->upmove>0;
    if(((cmd->buttons&BUTTON_ATTACK) && !(cl->buttons&BUTTON_ATTACK)) ||
       !OVA_FollowTarget(ent,cl->sess.spectatorClient) || cl->sess.spectatorState!=SPECTATOR_FOLLOW)OVA_DeadFollowCycle(ent,1);
    cl->oldbuttons=cl->buttons;cl->buttons=cmd->buttons;
    if(cl->sess.spectatorState!=SPECTATOR_FOLLOW)OVA_StationaryDeathView(ent,cmd);
    return qtrue;
}
qboolean OVA_DeadViewEndFrame(gentity_t *ent) {
    if(!OVA_TeamDead(ent))return qfalse;
    if(ent->client->sess.spectatorState!=SPECTATOR_FOLLOW || !OVA_FollowTarget(ent,ent->client->sess.spectatorClient))OVA_DeadFollowCycle(ent,1);
    if(ent->client->sess.spectatorState==SPECTATOR_FOLLOW)return qfalse;
    OVA_StationaryDeathView(ent,NULL);return qtrue;
}
