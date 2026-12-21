#include <assert.h>
#include "../../gamecode/code/cgame/ova_gib_mobile_contact.h"

int main(void) {
    /* Frame 31 of the shipped head and arm models, in world units at
     * unit model scale. Their dimensions differ along and across travel. */
    const float head = OVA_GibRollingContact(7.3672f, 7.3750f, .35f, 1.0f, 1.0f);
    const float armLengthwise = OVA_GibRollingContact(6.0625f, 12.3281f, .35f, 1.0f, 1.0f);
    const float armCrosswise = OVA_GibRollingContact(6.0625f, 4.6563f, .35f, 1.0f, 1.0f);
    assert(armLengthwise < armCrosswise && armCrosswise < head);
    assert(OVA_GibRollingContact(7.3672f, 7.3750f, .35f, .39f, 1.0f) < head);
    assert(OVA_GibRollingContact(7.3672f, 7.3750f, -.35f, 1.0f, 1.0f) < head);

    assert(OVA_GibSlidingWallHit(400.0f, 290.0f, .10f, 8.0f));
    assert(!OVA_GibSlidingWallHit(400.0f, 120.0f, .10f, 8.0f));
    assert(!OVA_GibSlidingWallHit(400.0f, 290.0f, .77f, 8.0f));
    assert(!OVA_GibSlidingWallHit(400.0f, 290.0f, -.77f, 8.0f));
    assert(!OVA_GibSlidingWallHit(290.0f, 260.0f, .10f, 8.0f));
    return 0;
}
