/* Bounds on server game time. Command timestamps do not measure RTT. */
#define OVA_NETWORK_REWIND_MSEC 200
#define OVA_NETWORK_COMMAND_HISTORY_MSEC 1000
#ifdef OVA_NETWORK_IMPLEMENTATION
int OVA_ClampNetworkTime(int supplied,int now,int history,int future) {
    if(supplied < now-history)return now-history;
    if(supplied > now+future)return now+future;
    return supplied;
}
#else
int OVA_ClampNetworkTime(int supplied,int now,int history,int future);
#endif
