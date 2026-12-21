/* Cosmetic gauntlet pulses follow ordinary held-attack snapshots, not hit events.
 * Existing reach/cadence/profile damage are referenced, never server-modified. */
#define OVA_GAUNTLET_GORE_INTERVAL 400
static int ovaGauntletGoreTime[MAX_CLIENTS];
static qboolean ovaGauntletGoreActive[MAX_CLIENTS];
static void OVA_ResetGauntletGore(void) {
    memset(ovaGauntletGoreTime,0,sizeof(ovaGauntletGoreTime));
    memset(ovaGauntletGoreActive,0,sizeof(ovaGauntletGoreActive));
}
/* A swing can contact a player and a local fragment on the same tick.
 * Keep the first pattern and build density without rerolling old stains. */
void OVA_StainGauntlet(int owner,unsigned int seed) {
    int previous;
    if(!cg_weaponBlood.integer || !cg_blood.integer || owner<0 || owner>=MAX_CLIENTS)return;
    previous=cg.ovaGauntletStain[owner];
    if(previous && cg.time>=cg.ovaGauntletContact[owner] &&
       cg.time-cg.ovaGauntletContact[owner]<100)return;
    cg.ovaGauntletContact[owner]=cg.time;
    cg.ovaGauntletStain[owner]=previous ? MIN(previous+3,10+(previous-1)%3) : 4+(seed%3u);
    cg.muzzleBlood[owner][WP_GAUNTLET]=1+(cg.ovaGauntletStain[owner]-4)/3;
    if(cg_debugEvents.integer)
        CG_Printf("OVA GAUNTLET STAIN owner=%i variant=%i\n",owner,cg.ovaGauntletStain[owner]);
}
void OVA_GauntletCosmetic(centity_t *cent) {
    int client=cent->currentState.clientNum,anim,damage;
    qboolean crouched;
    vec3_t start,end,forward,angles;
    trace_t world;
    if(client<0 || client>=MAX_CLIENTS || cent->currentState.number!=client || !cg.snap)return;
    if(client==cg.predictedPlayerState.clientNum && cent!=&cg.predictedPlayerEntity)return;
    if(!cg_gore.integer || !cg_gibs.integer || cgs.gametype!=GT_ELIMINATION ||
       cent->currentState.weapon!=WP_GAUNTLET || !(cent->currentState.eFlags&EF_FIRING) ||
       (cent->currentState.eFlags&(EF_DEAD|EF_NODRAW)) ||
       cgs.clientinfo[client].team==TEAM_SPECTATOR) {
        ovaGauntletGoreActive[client]=qfalse;return;
    }
    if(ovaGauntletGoreActive[client] && cg.time>=ovaGauntletGoreTime[client] &&
       cg.time-ovaGauntletGoreTime[client]<OVA_GAUNTLET_GORE_INTERVAL)return;
    if(client==cg.predictedPlayerState.clientNum) {
        if(cg.predictedPlayerState.pm_flags&(PMF_ELIMWARMUP|PMF_RESPAWNED))return;
        crouched=(cg.predictedPlayerState.pm_flags&PMF_DUCKED)!=0;
        VectorCopy(cg.predictedPlayerState.origin,start);
        start[2]+=cg.predictedPlayerState.viewheight;
        VectorCopy(cg.predictedPlayerState.viewangles,angles);
    } else {
        anim=cent->currentState.legsAnim&~ANIM_TOGGLEBIT;
        crouched=anim==LEGS_WALKCR || anim==LEGS_IDLECR;
        VectorCopy(cent->lerpOrigin,start);
        start[2]+=crouched?CROUCH_VIEWHEIGHT:DEFAULT_VIEWHEIGHT;
        VectorCopy(cent->lerpAngles,angles);
    }
    AngleVectors(angles,forward,NULL,NULL);
    /* Same14-unit muzzle advance and32-unit reach as current CalcMuzzlePoint /
     * CheckGauntletAttack. Cosmetic world clipping never changes gameplay. */
    VectorMA(start,14,forward,start);VectorMA(start,32,forward,end);
    ovaGauntletGoreTime[client]=cg.time;ovaGauntletGoreActive[client]=qtrue;
    CG_Trace(&world,start,NULL,NULL,end,-1,CONTENTS_SOLID);
    if(world.startsolid || world.allsolid)return;
    if(world.fraction<1)VectorCopy(world.endpos,end);
    damage=OVA_GoreWeaponDamage(WP_GAUNTLET); /* Current authored presets. */
    if(OVA_HitGibMelee(start,end,damage,crouched))
        OVA_StainGauntlet(client,(unsigned int)cg.time*2654435761u+(unsigned int)client);
}
