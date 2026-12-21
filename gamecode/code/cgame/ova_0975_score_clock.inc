/* Open-scoreboard-only local clock. One cheap monotonic read; wall-time query
 * at most once/second, formatting only when its minute actually changes. */
static void OVA975_DrawScoreClock(const float *ink){
    static unsigned int sampled;
    static int initialized,hour=-1,minute=-1;
    static char text[6]="--:--";
    unsigned int now=(unsigned int)trap_Milliseconds();
    if(!initialized || now-sampled>=1000u){
        qtime_t wall;memset(&wall,0,sizeof(wall));trap_RealTime(&wall);
        if(wall.tm_hour>=0 && wall.tm_hour<24 && wall.tm_min>=0 && wall.tm_min<60 &&
           (wall.tm_hour!=hour || wall.tm_min!=minute)){
            hour=wall.tm_hour;minute=wall.tm_min;Com_sprintf(text,sizeof(text),"%02i:%02i",hour,minute);
        }
        sampled=now;initialized=1;
    }
    OVA097_RowText(624,394,text,ink,10,34,qtrue);
}
