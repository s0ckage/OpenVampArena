/* Cosmetic identity only: a newly allocated event may reuse a recent teleport
 * slot before the normal EVENT_VALID_MSEC timeout. Preserve legacy handling for
 * every unmarked event, but identify OVA pulses by their actual server timestamp. */
static qboolean OVA_NewGoreEvent(centity_t *cent) {
    const entityState_t *es=&cent->currentState;
    if(!((es->eType==ET_EVENTS+EV_GIB_PLAYER && es->time2==0x4f564731) ||
         (es->eType==ET_EVENTS+EV_BULLET_HIT_FLESH && es->time2==0x4f564732)))return qfalse;
    if(cent->ovaGoreEventTime==es->time && cent->ovaGoreEventKind==es->time2)return qfalse;
    cent->ovaGoreEventTime=es->time;cent->ovaGoreEventKind=es->time2;
    return qtrue;
}
