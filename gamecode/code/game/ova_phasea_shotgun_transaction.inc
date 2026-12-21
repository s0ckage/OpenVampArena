/* One synchronous shotgun transaction. Every pellet keeps the existing
 * G_Damage protection, armor rounding, knockback and scoring path. Only death
 * finalization waits until all pellets of this shot have been evaluated. */
typedef struct {
    int take,lastEntity,lastTime,lastMod;
    int cosmeticDamage;
    int highlightHealth, highlightPellets;
    vec3_t highlightVelocity;
    qboolean pending;
    gentity_t *target,*inflictor,*attacker;
    vec3_t direction,point,cosmeticVelocity;
} ovaShotgunTarget_t;
static ovaShotgunTarget_t ovaShotgunTargets[MAX_CLIENTS];
static qboolean ovaShotgunActive;
static gentity_t *ovaShotgunAttacker;
void OVA_ShotgunBegin(gentity_t *attacker) {
    memset(ovaShotgunTargets,0,sizeof(ovaShotgunTargets));
    ovaShotgunActive=qtrue;ovaShotgunAttacker=attacker;
}
static ovaShotgunTarget_t *OVA_ShotgunTarget(gentity_t *t,gentity_t *a,int mod) {
    int id;
    if(mod!=MOD_SHOTGUN || !ovaShotgunActive || a!=ovaShotgunAttacker || !t->client)return NULL;
    id=t-g_entities;
    if(id<0 || id>=MAX_CLIENTS)return NULL;
    return &ovaShotgunTargets[id];
}
static qboolean OVA_ShotgunDefer(ovaShotgunTarget_t *hit,gentity_t *t,gentity_t *inflictor,gentity_t *a,
    vec3_t dir,vec3_t point,int take,int lastEntity,int lastTime,int lastMod) {
    if(!hit)return qfalse;
    if(!hit->pending) {
        hit->pending=qtrue;hit->target=t;hit->inflictor=inflictor;hit->attacker=a;
        hit->take=take;hit->lastEntity=lastEntity;hit->lastTime=lastTime;hit->lastMod=lastMod;
        if(dir)VectorCopy(dir,hit->direction);
        if(point)VectorCopy(point,hit->point);else VectorCopy(t->r.currentOrigin,hit->point);
        t->flags|=FL_NO_KNOCKBACK; /* same first lethal pellet as before */
    }
    return qtrue;
}
