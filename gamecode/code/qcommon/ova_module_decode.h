/* Strict bounded parsing. Reject the whole record on error, including on seek
 * from a new demo into a legacy recording with no policy. */
#include "ova_module_policy.h"
static int OVA_ReadPolicy(ovaModulePolicy_t *out, const char *wire) {
    static const ovaModulePolicy_t defaults = OVA_POLICY_DEFAULT;
    static const int limit[8] = {OVA_MOD_ALL,10000,10000,10000,5000,10000,OVA_BOARD_ALL,OVA_ACC_ALL};
    int field[8], i, n, digits;
    *out = defaults;
    if (!wire || wire[0] != '1' || wire[1] != ' ') return 0;
    wire += 2;
    for (i=0;i<8;i++) {
        n = digits = 0;
        while (*wire>='0' && *wire<='9') {
            if (++digits>5) return 0;
            n = n*10 + (*wire++-'0');
        }
        if (!digits || n>limit[i] || *wire != (i==7 ? 0 : ' ')) return 0;
        field[i] = n;
        ++wire;
    }
    out->flags=field[0]; out->roundMvpMs=field[1]; out->matchMvpMs=field[2];
    out->rankMs=field[3]; out->introMs=field[4]; out->scoreMs=field[5];
    out->board=field[6]; out->accuracy=field[7];
    return 1;
}
