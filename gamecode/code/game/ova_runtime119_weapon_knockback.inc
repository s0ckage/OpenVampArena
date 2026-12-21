/* Values read from the real local QL ca/vpql factory captures. These are
 * damage-to-impulse coefficients, not player-physics multipliers. The self
 * coefficients remain separate from the opponent coefficients. */
/* The owned QL stand-shot demo records ~550u/s with no jump event at
 * RL self1.10/g_knockback1000, despite84 HP splash. A later airborne
 * explosion falls off with bbox distance. Keep health damage separate.
 * Only this measured self-RL case changes; other weapons retain their basis. */
static float OVA_RocketSelfImpulseDamage(int damage,gentity_t *target,gentity_t *missile,
                                       gentity_t *attacker,const vec3_t point,int mod) {
    vec3_t separation;
    float distance;
    volatile float points;
    int i;
    if(target!=attacker || !target || !missile || !point || mod!=MOD_ROCKET_SPLASH ||
       missile->s.weapon!=WP_ROCKET_LAUNCHER || missile->splashRadius<=0 ||
       (Q_stricmp(g_gameplayProfile.string,"OVA_COMPETITIVE") &&
        Q_stricmp(g_gameplayProfile.string,"QL_VANILLA") &&
        Q_stricmp(g_gameplayProfile.string,"RACE")))return (float)damage;
    for(i=0;i<3;i++) {
        if(point[i]<target->r.absmin[i])separation[i]=target->r.absmin[i]-point[i];
        else if(point[i]>target->r.absmax[i])separation[i]=point[i]-target->r.absmax[i];
        else separation[i]=0;
    }
    distance=VectorLength(separation);
    if(distance>=missile->splashRadius)return 0;
    /* Direct same-command CA/vpql controls discriminate this conversion:
     * bbox distance2 ->535UPS, distance4 ->525UPS, not540/530. QL truncates
     * the100-point radial basis before the self knockback multiplier.
     * Store binary32 before conversion on native and VM targets; no epsilon.
     * Collision geometry and health-damage points remain unchanged. */
    points=100.0f*(1.0f-distance/(float)missile->splashRadius);
    return (float)(int)points;
}
static int OVA_WeaponKnockbackPercent(int mod) {
    int percent;
    switch (mod) {
    case MOD_LIGHTNING:
        percent = g_lgKnockback.integer ? g_lgKnockbackPercent.integer : 0;
        break;
    case MOD_ROCKET:
    case MOD_ROCKET_SPLASH:
        percent = g_rocketKnockbackPercent.integer;
        break;
    case MOD_GRENADE:
    case MOD_GRENADE_SPLASH:
        percent = g_grenadeKnockbackPercent.integer;
        break;
    default:
        return 100;
    }
    return (int)Com_Clamp(0, 200, percent);
}

static int OVA_WeaponKnockback(float damage,int mod,qboolean self) {
    qboolean classic=!Q_stricmp(g_gameplayProfile.string,"QL_VANILLA");
    float scale=1.0f;
    int limit=classic?120:160,knockback;
    switch(mod) {
    case MOD_ROCKET:case MOD_ROCKET_SPLASH:
        scale=self?1.10f:classic?0.90f:1.10f;break;
    case MOD_PLASMA:case MOD_PLASMA_SPLASH:
        scale=self?1.30f:classic?1.10f:1.25f;break;
    case MOD_LIGHTNING:scale=classic?1.75f:1.50f;break;
    case MOD_RAILGUN:scale=0.85f;break;
    case MOD_GRENADE:case MOD_GRENADE_SPLASH:scale=1.10f;break;
    default:break;
    }
    /* Actual QL CA direct hits at50/90/100 damage yield44/80/89
     * knockback units (220/400/445UPS), including matching88/160/178ms
     * timers. Native x87 multiplies the exact binary32 .90f coefficient
     * before truncation; the QVM first rounds the product to binary32.
     * .90f is exactly7549747/8388608. For the integer opponent-damage
     * domain below the cap, integer arithmetic preserves that measured
     * truncation identically in native and VM builds, without epsilon
     * tuning. The largest product here fits a signed32-bit integer.
     * Self/splash falloff with fractional damage and other weapons retain
     * their existing path. Damage itself is never modified here. */
    if(classic && !self && (mod==MOD_ROCKET || mod==MOD_ROCKET_SPLASH) &&
       damage>0.0f && damage<134.0f && damage==(float)(int)damage)
        knockback=((int)damage*7549747)/8388608;
    else
        knockback=(int)((float)damage*scale);
    return knockback>limit?limit:knockback;
}

/* A steep floor shot can lose lift while the player moves past the impact
 * point. Derive the lift from the launch geometry. Keep the existing live
 * blast range, visibility, damage, timer and horizontal impulse. */
static float OVA_RocketFloorLift(gentity_t *target, const gentity_t *missile,
                                const vec3_t point, const vec3_t direction) {
    vec3_t drift, offset, separation;
    float width, distance;
    int axis;
    if (!missile || !missile->rocketLiftFloor || !point || missile->splashRadius<=0 ||
        (Q_stricmp(g_gameplayProfile.string,"OVA_COMPETITIVE") &&
         Q_stricmp(g_gameplayProfile.string,"QL_VANILLA") &&
         Q_stricmp(g_gameplayProfile.string,"RACE"))) return 0;
    VectorSubtract(target->r.currentOrigin,missile->rocketLiftLaunchOrigin,drift);
    width=target->r.maxs[0]-target->r.mins[0];
    if (drift[0]*drift[0]+drift[1]*drift[1]<=width*width ||
        drift[0]*direction[0]+drift[1]*direction[1]<=0) return 0;
    VectorSubtract(missile->rocketLiftLaunchOrigin,point,offset);
    if (fabs(offset[2]+target->r.mins[2])>20) return 0;
    for (axis=0;axis<3;axis++)
        separation[axis]=MAX(0,MAX(offset[axis]+target->r.mins[axis],-offset[axis]-target->r.maxs[axis]));
    distance=VectorLength(separation);
    if (distance>=missile->splashRadius) return 0;
    offset[2]+=24;
    VectorNormalize(offset);
    return OVA_WeaponKnockback((float)(int)(100.0f*(1.0f-distance/missile->splashRadius)),
                               MOD_ROCKET_SPLASH,qtrue)*offset[2];
}
