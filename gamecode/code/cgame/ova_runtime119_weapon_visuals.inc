/* Material selection is shared by predicted and authoritative wall impacts.
 * Provider construction supplies these isolated qpaths; no per-frame lookup. */
static qhandle_t OVA_SelectedWeaponMark(int weapon,qhandle_t fallback) {
    if ((weapon==WP_MACHINEGUN || weapon==WP_SHOTGUN) && cgs.media.qlBulletMarkShader) return cgs.media.qlBulletMarkShader;
    if(weapon==WP_PLASMAGUN)return cgs.media.ovaPlasmaMarkShader;
    if(weapon==WP_LIGHTNING || weapon==WP_RAILGUN)
        return cgs.media.bulletMarkShader;
    return fallback;
}
/* One visual recharge curve. No damage, firing interval or weapon state changes. */
static float OVA_RailRecharge(float remaining,float reload) {
    float value=1.0f-remaining/reload;
    if(value<0.0f)value=0.0f;
    if(value>1.0f)value=1.0f;
    return value*value*(3.0f-2.0f*value);
}
static void OVA_RailWeaponColor(refEntity_t *gun,centity_t *cent,playerState_t *ps,int weapon) {
    float remaining=0.0f,reload,charge;
    int i;
    memset(gun->shaderRGBA,255,sizeof(gun->shaderRGBA));
    if(weapon!=WP_RAILGUN)return;
    /* The OVA side strip already contains the green emitter colour.
     * Only the colour-neutral QL rail skin needs the owner tint. */
    if(!cg_weapons[weapon].ovaWeaponModel)
        OVA_OwnerColor(cent->currentState.clientNum,gun->shaderRGBA);
    reload=(float)((cgs.ratFlags&RAT_FASTWEAPONS)?RAIL_RELOAD_FAST:RAIL_RELOAD_REGULAR);
    if(ps || cent->currentState.clientNum==cg.predictedPlayerState.clientNum) {
        int persist=cg.predictedPlayerState.stats[STAT_PERSISTANT_POWERUP];
        if(persist>0 && persist<bg_numItems && bg_itemlist[persist].giTag==PW_SCOUT)
            reload=(int)(reload/1.5f);
        else if((persist>0 && persist<bg_numItems && bg_itemlist[persist].giTag==PW_AMMOREGEN) ||
                cg.predictedPlayerState.powerups[PW_HASTE]>cg.time)
            reload=(int)(reload/1.3f);
        if(cg.predictedPlayerState.weapon==WP_RAILGUN &&
            cg.predictedPlayerState.weaponstate==WEAPON_FIRING)
            remaining=(float)cg.predictedPlayerState.weaponTime;
    } else if(cent->muzzleFlashTime>0) {
        remaining=reload-(float)(cg.time-cent->muzzleFlashTime);
    }
    charge=OVA_RailRecharge(remaining,reload);
    for(i=0;i<3;i++)gun->shaderRGBA[i]=(byte)(gun->shaderRGBA[i]*charge);
}
