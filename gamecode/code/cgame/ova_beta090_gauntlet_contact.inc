/* Cosmetic contact state uses the existing weapon motor loop/source.
 * No server event, damage, file access or new sound registration.
 * Existing particle pool and bounded100ms probe, independent of viewmodel mode. */
static struct {int seen,traceAt,active;vec3_t point;} ovaGauntletContact[MAX_CLIENTS];
static int ovaGauntletClock;
void CG_ResetGauntletContacts(void) {
    memset(ovaGauntletContact,0,sizeof(ovaGauntletContact));ovaGauntletClock=cg.time;
}
void CG_GauntletWallContact(centity_t *cent) {
    int owner,i,anim,count;vec3_t start,end,forward,point,velocity,delta;trace_t trace;
    if(!cent || cent->currentState.eType!=ET_PLAYER || cent->currentState.weapon!=WP_GAUNTLET ||
       !(cent->currentState.eFlags&EF_FIRING) || (cent->currentState.eFlags&EF_DEAD)) {
        if(cent && cent->currentState.number>=0 && cent->currentState.number<MAX_CLIENTS)
            ovaGauntletContact[cent->currentState.number].active=0;
        return;
    }
    owner=cent->currentState.number;if(owner<0 || owner>=MAX_CLIENTS)return;
    if(cg.time<ovaGauntletClock)CG_ResetGauntletContacts();ovaGauntletClock=cg.time;
    if(ovaGauntletContact[owner].seen && cg.time-ovaGauntletContact[owner].traceAt<100)return;
    VectorSubtract(cent->lerpOrigin,cg.refdef.vieworg,delta);
    if(VectorLengthSquared(delta)>512.0f*512.0f)return;
    ovaGauntletContact[owner].seen=1;ovaGauntletContact[owner].traceAt=cg.time;
    ovaGauntletContact[owner].active=0;
    if(owner==cg.predictedPlayerState.clientNum) {
        VectorCopy(cg.predictedPlayerState.origin,start);start[2]+=cg.predictedPlayerState.viewheight;
        AngleVectors(cg.predictedPlayerState.viewangles,forward,NULL,NULL);
    } else {
        VectorCopy(cent->lerpOrigin,start);anim=cent->currentState.legsAnim&~ANIM_TOGGLEBIT;
        start[2]+=(anim==LEGS_WALKCR || anim==LEGS_IDLECR)?CROUCH_VIEWHEIGHT:DEFAULT_VIEWHEIGHT;
        AngleVectors(cent->lerpAngles,forward,NULL,NULL);
    }
    /* Existing melee reach is14-unit muzzle plus32-unit contact. Start at the
     * eye so a wall closer than the cosmetic muzzle cannot start behind it. */
    VectorMA(start,46,forward,end);
    CG_Trace(&trace,start,vec3_origin,vec3_origin,end,owner,MASK_SHOT);
    if(trace.fraction>=1 || trace.startsolid || trace.allsolid || (trace.contents&CONTENTS_BODY) ||
       (trace.surfaceFlags&(SURF_NOIMPACT|SURF_SKY|SURF_NODRAW)))return;
    VectorMA(trace.endpos,.75f,trace.plane.normal,point);
    count = CG_WeaponSparkCount(WP_GAUNTLET, 2);
    for(i=0;i<count;i++) {
        VectorScale(trace.plane.normal,70,velocity);
        velocity[0]+=crandom()*20;velocity[1]+=crandom()*20;velocity[2]+=crandom()*20;
        CG_ParticleSparks(point,velocity,180,0,0,0);
    }
    ovaGauntletContact[owner].active=1;VectorCopy(point,ovaGauntletContact[owner].point);
    if(cg_debugEvents.integer)CG_Printf("OVA_GAUNTLET_CONTACT owner=%i time=%i origin=%.2f,%.2f,%.2f\n",owner,cg.time,point[0],point[1],point[2]);
}
qboolean CG_GauntletContactPoint(centity_t *cent,vec3_t point) {
    int owner;if(!cent || cent->currentState.eType!=ET_PLAYER ||
       cent->currentState.weapon!=WP_GAUNTLET || !(cent->currentState.eFlags&EF_FIRING) ||
       (cent->currentState.eFlags&EF_DEAD))return qfalse;
    owner=cent->currentState.number;if(owner<0 || owner>=MAX_CLIENTS)return qfalse;
    if(!ovaGauntletContact[owner].active || cg.time<ovaGauntletContact[owner].traceAt ||
       cg.time-ovaGauntletContact[owner].traceAt>=100)return qfalse;
    VectorCopy(ovaGauntletContact[owner].point,point);return qtrue;
}
