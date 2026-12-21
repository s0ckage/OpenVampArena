/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_GIB_REST_SUPPORT_H
#define OVA_GIB_REST_SUPPORT_H

/* For an upward unit support normal, compare downhill gravity with the
 * friction limit. Gravity's absolute magnitude cancels on both sides. */
static int OVA_GibSupportCanRest(float normalZ, float friction) {
    const float support = friction * normalZ;
    return normalZ > 0.0f && 1.0f - normalZ * normalZ <= support * support;
}

#endif
