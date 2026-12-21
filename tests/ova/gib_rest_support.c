#include <assert.h>
#include "../../gamecode/code/cgame/ova_gib_rest_support.h"

int main(void) {
    /* A low-speed first impact on the steep ramp still needs to slide. */
    assert(!OVA_GibSupportCanRest(0.8f, 0.4f));
    assert(OVA_GibSupportCanRest(1.0f, 0.0f));
    assert(OVA_GibSupportCanRest(0.98f, 0.4f));
    /* The same moderate ramp may support an ordinary fragment but not one
     * on a slick surface. A vertical side does not support sleeping. */
    assert(!OVA_GibSupportCanRest(0.98f, 0.4f * 0.39f));
    assert(!OVA_GibSupportCanRest(0.0f, 1.0f));
    return 0;
}
