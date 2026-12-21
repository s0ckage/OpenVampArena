/* OpenVampArena, GPL-2.0-or-later. Confirmed Rocket sound only.
 * Keep projectile/player visibility and damage untouched. Ordinary PVS delivery
 * stays primary; a nearby listener outside it gets one private snapshot event.
 * No reliable command, hidden player state, trajectory or extra game damage. */
#define OVA_ROCKET_AUDIO_TAG 0x52 /* generic1 is an existing 8-bit wire field. */
#define OVA_ROCKET_AUDIO_RADIUS 2048.0f
static void OVA_RocketImpactAudibility(gentity_t *missile,const vec3_t point,
    const vec3_t normal,int worldContact) {
    int i,directionByte;
    vec3_t direction,soundPoint;
    if(missile->s.weapon!=WP_ROCKET_LAUNCHER)return;
    VectorCopy(normal,direction);directionByte=DirToByte(direction);
    /* Collision endpos can lie on/in a solid BSP leaf, whose missing PVS means
     * all-visible to trap_InPVS. Probe on the air side of the genuine contact. */
    VectorMA(point,2.0f,normal,soundPoint);
    missile->s.time=missile->s.pos.trTime;
    missile->s.time2=level.time;
    for(i=0;i<level.maxclients;i++) {
        gentity_t *listener=&g_entities[i],*event;
        vec3_t ear,origin;
        if(!listener->client || listener->client->pers.connected!=CON_CONNECTED)continue;
        VectorCopy(listener->client->ps.origin,ear);
        ear[2]+=listener->client->ps.viewheight;
        if(DistanceSquared(ear,soundPoint)>OVA_ROCKET_AUDIO_RADIUS*OVA_ROCKET_AUDIO_RADIUS ||
            trap_InPVS(ear,soundPoint))continue;
        VectorCopy(soundPoint,origin);
        event=G_TempEntity(origin,EV_GENERAL_SOUND);
        event->r.svFlags=SVF_SINGLECLIENT|SVF_BROADCAST;
        event->r.singleClient=i;
        event->s.generic1=OVA_ROCKET_AUDIO_TAG;
        event->s.weapon=WP_ROCKET_LAUNCHER;
        event->s.otherEntityNum=missile->s.number;
        event->s.time=missile->s.time;
        event->s.time2=level.time;
        event->s.frame=worldContact!=0;
        event->s.eventParm=directionByte;
    }
}
