/* Race only: additional 500 ms between actual arrival and its single cue.
 * Never changes movement, spawn time, trigger time or a record. One pending
 * slot per client; a newer reset replaces the obsolete cue, no growing queue. */
#define OVA_RACE_ARRIVAL_SOUND_DELAY 500
static struct {int pending,due;vec3_t origin;} ovaRaceAudio[MAX_CLIENTS];
static int ovaRaceAudioTime,ovaRaceAudioNext;
static void OVA_CancelRaceArrival(int client) {
    if(client>=0 && client<MAX_CLIENTS)ovaRaceAudio[client].pending=0;
}
static void OVA_QueueRaceArrival(int client,const vec3_t origin) {
    if(client<0 || client>=MAX_CLIENTS)return;
    ovaRaceAudio[client].pending=1;ovaRaceAudio[client].due=cg.time+OVA_RACE_ARRIVAL_SOUND_DELAY;
    VectorCopy(origin,ovaRaceAudio[client].origin);
    if(!ovaRaceAudioNext || ovaRaceAudio[client].due<ovaRaceAudioNext)ovaRaceAudioNext=ovaRaceAudio[client].due;
}
void OVA_UpdateRaceArrivalAudio(void) {
    int i;
    if(cgs.gametype!=GT_RACE || cg.time<ovaRaceAudioTime) {
        memset(ovaRaceAudio,0,sizeof(ovaRaceAudio));ovaRaceAudioNext=0;
    }
    ovaRaceAudioTime=cg.time;
    /* Empty/not-yet-due queue does constant work; never scan64 clients on
     * every Race render frame merely to wait for a500ms audio deadline. */
    if(cgs.gametype!=GT_RACE || !ovaRaceAudioNext || cg.time<ovaRaceAudioNext)return;
    ovaRaceAudioNext=0;
    for(i=0;i<MAX_CLIENTS;i++)if(ovaRaceAudio[i].pending) {
        if(cg.time>=ovaRaceAudio[i].due) {
            ovaRaceAudio[i].pending=0;
            trap_S_StartSound(ovaRaceAudio[i].origin,ENTITYNUM_WORLD,CHAN_AUTO,cgs.media.teleInSound);
            if(cg_debugEvents.integer)CG_Printf("OVA_RACE_ARRIVAL_AUDIO client=%i time=%i delay=%i\n",i,cg.time,OVA_RACE_ARRIVAL_SOUND_DELAY);
        }else if(!ovaRaceAudioNext || ovaRaceAudio[i].due<ovaRaceAudioNext)ovaRaceAudioNext=ovaRaceAudio[i].due;
    }
}
