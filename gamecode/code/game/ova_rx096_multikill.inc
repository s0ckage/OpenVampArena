#include "ova_rx096_multikill.h"
int OVA_MultikillWindowMS(int tier) {
    if(tier<2)tier=2;
    if(tier>6)tier=6;
    return OVA_MULTI_BASE_MS+(tier-2)*OVA_MULTI_STEP_MS;
}
