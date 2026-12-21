/* Trigger-timer state, independent of the race_point path walker.
 * Legacy DeFRaG checkpoints report optional splits. Selected generated
 * courses require their checkpoint targets in authored order.
 * The GAME adapter supplies the actual activating player's command time.
 */
#define OVA_RACE_TIMER_START 1
#define OVA_RACE_TIMER_CHECKPOINT 2
#define OVA_RACE_TIMER_FINISH 3
typedef struct {
    int active,start,elapsed,best,checkpoints;
    unsigned int visited[4];
} ovaRaceTimerRun_t;

static void OVA_RaceTimerReset(ovaRaceTimerRun_t *run,int keepBest) {
    int best=keepBest?run->best:0;
    memset(run,0,sizeof(*run));run->best=best;
}
/* Return actual event, or zero for an inert duplicate/invalid activation. */
static int OVA_RaceTimerAdvance(ovaRaceTimerRun_t *run,int kind,int checkpoint,int time,int requiredCheckpoints) {
    unsigned int bit;
    if(time<0)return 0;
    if(kind==OVA_RACE_TIMER_START) {
        OVA_RaceTimerReset(run,1);run->active=1;run->start=time;return kind;
    }
    if(!run->active || time<=run->start)return 0;
    if(kind==OVA_RACE_TIMER_CHECKPOINT) {
        if(checkpoint<0 || checkpoint>=128)return 0;
        if(requiredCheckpoints && checkpoint!=run->checkpoints)return 0;
        bit=1u<<(checkpoint&31);
        if(run->visited[checkpoint>>5]&bit)return 0;
        run->visited[checkpoint>>5]|=bit;run->checkpoints++;
        return kind;
    }
    if(kind==OVA_RACE_TIMER_FINISH) {
        if(requiredCheckpoints && run->checkpoints!=requiredCheckpoints)return 0;
        run->elapsed=time-run->start;run->active=0;
        if(!run->best || run->elapsed<run->best)run->best=run->elapsed;
        return kind;
    }
    return 0;
}
