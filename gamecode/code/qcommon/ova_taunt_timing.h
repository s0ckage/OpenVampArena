/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_TAUNT_TIMING_H
#define OVA_TAUNT_TIMING_H

#define OVA_TAUNT_COOLDOWN 2294
/* Longest approved offensive clip is Bones V24: 98 frames at 50 ms. */
#define OVA_OFFENSIVE_MAX_MSEC 4900
#define OVA_GAMEPLAY_TAUNT_COOLDOWN 4000
#define OVA_TAUNT_CHOICE_ACTIVE(choice) ((choice)==1 || (choice)==3)
#define OVA_TAUNT_MENU_COUNT 3
#define OVA_TAUNT_DANCE_PERIOD 2000
#define OVA_TAUNT_DANCE_DURATION (2 * OVA_TAUNT_DANCE_PERIOD)

/* The renderer's existing gesture argument uses 0 to 3 for one-shot atlas
 * clips. This extra value requests the Dance phase for a looping session. */
#define OVA_TAUNT_ATLAS_DANCE 2
#define OVA_TAUNT_ATLAS_LOOP_DANCE 4

#define OVA_DanceSampleTime(elapsed, authoredMsec) (((elapsed) % OVA_TAUNT_DANCE_PERIOD) * (authoredMsec) / OVA_TAUNT_DANCE_PERIOD)

#endif
