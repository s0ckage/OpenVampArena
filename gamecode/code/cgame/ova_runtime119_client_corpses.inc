/* Local death poses reuse the physical pool, its free/sleep lists and round
 * lifetime. Only MAX_CLIENTS already-rendered three-part poses are cached. */
typedef struct {
    localEntity_t *physical;
    refEntity_t parts[3];
    vec3_t velocity;
    int client, capturedAt, ground;
} ovaCorpsePose_t;
static ovaCorpsePose_t ovaCorpsePoses[MAX_CLIENTS];
static int ovaCorpseOwners[MAX_CLIENTS],ovaNextCorpsePose;
static qboolean ovaCorpseHidden[MAX_CLIENTS];

static void OVA_InitCorpses(void) {
    int i;
    memset(ovaCorpsePoses,0,sizeof(ovaCorpsePoses));
    memset(ovaCorpseHidden,0,sizeof(ovaCorpseHidden));
    for(i=0;i<MAX_CLIENTS;i++)ovaCorpseOwners[i]=-1;
    ovaNextCorpsePose=0;
}
static void OVA_FreeCorpseSlot(localEntity_t *le) {
    int slot=le->ovaCorpseSlot,client;
    ovaCorpsePose_t *pose;
    if(!(le->leFlags&LEF_OVA_CORPSE) || slot<0 || slot>=MAX_CLIENTS)return;
    pose=&ovaCorpsePoses[slot];
    if(pose->physical!=le)return;
    client=pose->client;
    if(client>=0 && client<MAX_CLIENTS && ovaCorpseOwners[client]==slot) {
        /* Expired live death snapshots must not recreate the same corpse. */
        if(cg.time>=le->endTime)ovaCorpseHidden[client]=qtrue;
        ovaCorpseOwners[client]=-1;
    }
    memset(pose,0,sizeof(*pose));
}
void OVA_StartLocalDeath(int client) {
    if(client>=0 && client<MAX_CLIENTS) {ovaCorpseOwners[client]=-1;ovaCorpseHidden[client]=qfalse;}
}
void OVA_DetachCorpseOwner(int client) {
    int slot;
    ovaCorpsePose_t *pose;
    localEntity_t *le;
    if(client<0 || client>=MAX_CLIENTS)return;
    ovaCorpseHidden[client]=qfalse;
    slot=ovaCorpseOwners[client];
    if(slot<0 || slot>=MAX_CLIENTS)return;
    ovaCorpseOwners[client]=-1;
    pose=&ovaCorpsePoses[slot];le=pose->physical;
    if(!le)return;
    /* Ordinary dead-player snapshots animated the pose until respawn. Only an
     * airborne detached pose needs the existing local fragment gravity path. */
    if(pose->ground==ENTITYNUM_NONE) {
        OVA_WakePhysical(le);
        le->pos.trType=TR_GRAVITY;le->pos.trTime=cg.time;
        VectorCopy(le->refEntity.origin,le->pos.trBase);
        VectorCopy(pose->velocity,le->pos.trDelta);
    }
}
qboolean OVA_CorpseGrounded(localEntity_t *le) {
    int slot=le->ovaCorpseSlot;
    if(!(le->leFlags&LEF_OVA_CORPSE) || slot<0 || slot>=MAX_CLIENTS ||
       ovaCorpsePoses[slot].physical!=le)return qfalse;
    return le->pos.trType==TR_STATIONARY && ovaCorpsePoses[slot].ground!=ENTITYNUM_NONE;
}
qboolean OVA_OwnedCorpseFading(int client) {
    int slot;localEntity_t *le;
    if(client<0 || client>=MAX_CLIENTS)return qfalse;
    slot=ovaCorpseOwners[client];
    if(slot<0 || slot>=MAX_CLIENTS || !(le=ovaCorpsePoses[slot].physical))return qfalse;
    /* Stop re-capturing the ordinary snapshot during local retirement. */
    return cg.time>=le->endTime || OVA_WarmupSinkOffset(le)>0;
}
qboolean OVA_LocalCorpseHidden(int client) {
    return client>=0 && client<MAX_CLIENTS && ovaCorpseHidden[client];
}
void OVA_GibLocalCorpse(localEntity_t *le) {
    int slot=le->ovaCorpseSlot,client;
    if(!(le->leFlags&LEF_OVA_CORPSE) || slot<0 || slot>=MAX_CLIENTS ||
       ovaCorpsePoses[slot].physical!=le)return;
    client=ovaCorpsePoses[slot].client;
    if(ovaCorpseOwners[client]==slot)ovaCorpseHidden[client]=qtrue;
}
void OVA_HideLocalCorpse(int client) {
    int slot;
    if(client<0 || client>=MAX_CLIENTS)return;
    ovaCorpseHidden[client]=qtrue;
    slot=ovaCorpseOwners[client];
    if(slot>=0 && slot<MAX_CLIENTS && ovaCorpsePoses[slot].physical)
        CG_FreeLocalEntity(ovaCorpsePoses[slot].physical);
    ovaCorpseOwners[client]=-1;
}
void OVA_CaptureLocalCorpse(centity_t *cent,const refEntity_t *legs,
                          const refEntity_t *torso,const refEntity_t *head) {
    int client=cent->currentState.clientNum,slot,part,candidate;
    ovaCorpsePose_t *pose;
    localEntity_t *le;
    vec3_t delta;
    if(!cg_gore.integer || !cg_goreCorpses.integer ||
       !(cent->currentState.eFlags&EF_DEAD) || (cent->currentState.eFlags&EF_NODRAW) ||
       client<0 || client>=MAX_CLIENTS || cent->currentState.number!=client ||
       ovaCorpseHidden[client])return;
    slot=ovaCorpseOwners[client];
    if(slot<0 || slot>=MAX_CLIENTS || !ovaCorpsePoses[slot].physical) {
        /* Bounded spawn-time search: free slots first, then warmup only.
         * Active-round corpses survive until destruction or actual round end. */
        slot=-1;
        for(part=0;part<MAX_CLIENTS;part++) {
            candidate=(ovaNextCorpsePose+part)%MAX_CLIENTS;
            if(!ovaCorpsePoses[candidate].physical){slot=candidate;break;}
        }
        if(slot<0)for(part=0;part<MAX_CLIENTS;part++) {
            candidate=(ovaNextCorpsePose+part)%MAX_CLIENTS;
            if(ovaCorpsePoses[candidate].physical->ovaScope==OVA_SCOPE_WARMUP){slot=candidate;break;}
        }
        if(slot<0)return;
        ovaNextCorpsePose=(slot+1)%MAX_CLIENTS;
        pose=&ovaCorpsePoses[slot];
        if(pose->physical)CG_FreeLocalEntity(pose->physical);
        le=OVA_AllocPhysicalNoRecycle();
        if(!le)return;
        pose->physical=le;pose->client=client;
        le->leType=LE_FRAGMENT;le->leFlags=LEF_OVA_GIB|LEF_OVA_CORPSE;
        le->ovaCorpseSlot=slot;le->startTime=cg.time;OVA_SetPhysicalLifetime(le);
        /* User target:25 cosmetic HP, independent of heavy corpse mass. */
        le->ovaGibRadius=32;le->ovaGibHealth=-(GIB_HEALTH);le->bounceFactor=0;
        le->leMarkType=LEMT_BLOOD;le->leBounceSoundType=LEBS_BLOOD;
        OVA_RegisterPhysicalGib(le);
        ovaCorpseOwners[client]=slot;
    }
    pose=&ovaCorpsePoses[slot];le=pose->physical;
    if(pose->capturedAt>0 && cg.time>pose->capturedAt) {
        VectorSubtract(legs->origin,pose->parts[0].origin,delta);
        VectorScale(delta,1000.0f/(cg.time-pose->capturedAt),pose->velocity);
    }
    OVA_WakePhysical(le);
    pose->parts[0]=*legs;pose->parts[1]=*torso;pose->parts[2]=*head;
    for(part=0;part<3;part++)pose->parts[part].renderfx&=~RF_THIRD_PERSON;
    pose->capturedAt=cg.time;pose->ground=cent->currentState.groundEntityNum;
    le->refEntity=pose->parts[0];
    le->pos.trType=TR_STATIONARY;le->pos.trTime=cg.time;
    VectorCopy(legs->origin,le->pos.trBase);
}
static qboolean OVA_CorpseCapturedThisScene(localEntity_t *le) {
    int slot=le->ovaCorpseSlot;
    return slot>=0 && slot<MAX_CLIENTS && ovaCorpsePoses[slot].physical==le &&
           ovaCorpsePoses[slot].capturedAt==cg.time;
}
static void OVA_DrawCorpse(localEntity_t *le) {
    int slot=le->ovaCorpseSlot,part;
    vec3_t delta;
    refEntity_t rendered;
    ovaCorpsePose_t *pose;
    if(!cg_gore.integer || !cg_goreCorpses.integer || slot<0 || slot>=MAX_CLIENTS ||
       OVA_CorpseCapturedThisScene(le))return;
    pose=&ovaCorpsePoses[slot];if(pose->physical!=le)return;
    VectorSubtract(le->refEntity.origin,pose->parts[0].origin,delta);
    delta[2]-=OVA_WarmupSinkOffset(le);
    for(part=0;part<3;part++) {
        rendered=pose->parts[part];
        VectorAdd(rendered.origin,delta,rendered.origin);
        VectorAdd(rendered.oldorigin,delta,rendered.oldorigin);
        VectorAdd(rendered.lightingOrigin,delta,rendered.lightingOrigin);
        CG_DrawCorpsePart(&rendered);
    }
}
