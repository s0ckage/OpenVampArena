/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_GIB_MOBILE_CONTACT_H
#define OVA_GIB_MOBILE_CONTACT_H

/* A flatter silhouette slips more readily. Spin and surface traction adjust
 * that tendency without changing the collision shape or support tests. */
static float OVA_GibRollingContact(float up, float along, float spin, float drag, float normalZ) {
    const float longer = up > along ? up : along;
    const float shorter = up < along ? up : along;
    const float circularity = longer > .001f ? shorter / longer : 0.0f;
    const float motion = spin < -1.0f ? -1.0f : spin > 1.0f ? 1.0f : spin;
    const float drive = .62f + .28f * motion;
    return .08f + .91f * circularity * circularity * drive * (.25f + .75f * drag) * normalZ;
}

/* A fast, inward impact can tear a sliding body even if it has almost no
 * angular velocity. Keep grazing impacts and shallow ramps out of this path. */
static int OVA_GibSlidingWallHit(float speed, float inward, float normalZ, float radius) {
    return normalZ > -.45f && normalZ < .45f && speed >= 245.0f + 7.0f * radius &&
           inward >= 165.0f && inward >= .55f * speed;
}

#endif
