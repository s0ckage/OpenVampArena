/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_USERCMD_HISTORY_H
#define OVA_USERCMD_HISTORY_H

/* Retain generated commands for prediction at 500 FPS. This changes
 * past-history capacity only, with no change to the packet format. */
#define CMD_BACKUP 256
#define CMD_MASK (CMD_BACKUP - 1)

#endif
