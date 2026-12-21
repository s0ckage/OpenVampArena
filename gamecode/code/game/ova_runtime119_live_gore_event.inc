/* Cosmetic telemetry only. No damage/velocity/flags are written by this module.
 * The stack-scoped context is saved across nested die callbacks. One temporary
 * EV_GIB_PLAYER replaces the old self event; no per-fragment network entities.
 * BetterGibs protocol bits 2|4|8|16 payload plus the documented OVA v1 extension. */
typedef struct {
    gentity_t *target;
    int time,damage,mod;
    float impulse;
    vec3_t direction,point,explosion;
    qboolean radial;
} ovaGoreDamage_t;
static ovaGoreDamage_t ovaGoreDamage;
static int ovaWoundAt[MAX_CLIENTS];
static void OVA_EmitWound(gentity_t *target,const vec3_t point,const vec3_t direction,int damage,int flags) {
    gentity_t *event;vec3_t origin;int axis,id=target->s.number;
    if(g_debugDamage.integer)G_Printf("OVA WOUND SOURCE victim=%i damage=%i health=%i time=%i previous=%i\n",id,damage,target->health,level.time,(id>=0 && id<MAX_CLIENTS)?ovaWoundAt[id]:-1);
    if(!target->client || id<0 || id>=MAX_CLIENTS || damage<40 || target->health<=0)return;
    if(level.time>=ovaWoundAt[id] && level.time-ovaWoundAt[id]<100)return;
    if(level.num_entities>=MAX_GENTITIES-2 && !G_EntitiesFree())return;
    ovaWoundAt[id]=level.time;
    if(point)VectorCopy(point,origin);else VectorCopy(target->r.currentOrigin,origin);
    /* Radius damage supplies the explosion origin, often on/in a floor or wall,
     * not a wound position. Keep emission inside the already valid player hull.
     * Direct-hit positions retain their location except for a small inset.
     * This changes only the cosmetic event origin, never the damage point. */
    for(axis=0;axis<3;axis++) {
        float low=target->r.absmin[axis]+2,high=target->r.absmax[axis]-2;
        origin[axis]=low<=high?MAX(low,MIN(high,origin[axis])):target->r.currentOrigin[axis];
    }
    if(flags&DAMAGE_RADIUS)VectorCopy(target->r.currentOrigin,origin);
    event=G_TempEntity(origin,EV_BULLET_HIT_FLESH);
    if(g_debugDamage.integer)G_Printf("OVA WOUND SPAWN entity=%i origin=%.2f,%.2f,%.2f boundsZ=%.2f,%.2f\n",event->s.number,origin[0],origin[1],origin[2],target->r.absmin[2],target->r.absmax[2]);
    event->s.eventParm=id;event->s.otherEntityNum=id;
    event->s.time2=0x4f564732;event->s.time=level.time;event->s.frame=MIN(damage,32767);
    if(direction)VectorCopy(direction,event->s.angles);
    VectorCopy(target->client->ps.velocity,event->s.pos.trDelta);
}
static void OVA_EmitGibEvent(gentity_t *self,int killer) {
    gentity_t *event;
    if((level.num_entities>=MAX_GENTITIES-2 && !G_EntitiesFree()) || !self->client || ovaGoreDamage.target!=self || ovaGoreDamage.time!=level.time) {
        if(g_gametype.integer==GT_RACE && self->client &&
           (level.num_entities<MAX_GENTITIES-2 || G_EntitiesFree())) {
            /* Manual kill has no damage context. Move its existing legacy
             * player event to the standard temporary-player-event transport
             * so the immediate spawn cannot erase it. No second emission. */
            event=G_TempEntity(self->r.currentOrigin,EV_GIB_PLAYER);
            event->s.eventParm=killer;
            event->s.otherEntityNum=self->s.number;
            event->s.eFlags=self->s.eFlags | EF_PLAYER_EVENT;
            event->s.pos=self->s.pos;
            return;
        }
        G_AddEvent(self,EV_GIB_PLAYER,killer);return;
    }
    event=G_TempEntity(self->r.currentOrigin,EV_GIB_PLAYER);
    event->s.eventParm=killer;
    VectorCopy(self->client->ps.viewangles,event->s.apos.trBase);
    event->s.otherEntityNum=self->s.number;
    event->s.generic1=MIN(255,(int)(ovaGoreDamage.impulse/8));
    event->s.legsAnim=DirToByte(ovaGoreDamage.direction);
    VectorCopy(self->client->ps.velocity,event->s.pos.trDelta);
    event->s.time2=0x4f564731;event->s.time=level.time;
    event->s.frame=MIN(32767,MAX(0,ovaGoreDamage.damage));
    event->s.torsoAnim=ovaGoreDamage.mod;
    event->s.constantLight=self->health;
    event->s.angles2[0]=ovaGoreDamage.impulse;
    event->s.angles2[1]=ovaGoreDamage.radial;
    event->s.angles2[2]=VectorLengthSquared(ovaGoreDamage.direction)>0;
    VectorCopy(ovaGoreDamage.point,event->s.origin2);
    VectorCopy(ovaGoreDamage.explosion,event->s.angles);
    event->s.eFlags=self->s.eFlags & EF_KAMIKAZE;
}
