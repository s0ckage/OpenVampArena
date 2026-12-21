/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_LAUNCHER_MASTER_BROWSER_H
#define OVA_LAUNCHER_MASTER_BROWSER_H

#include "server_browser.h"

#define OVA_MASTER_SERVER_COUNT 16

typedef struct {
    char address[16];
    char provider[3], mode[8];
    OvaServerStatus status;
} OvaMasterServer;

typedef struct {
    unsigned count;
    int received_directory;
    OvaMasterServer servers[OVA_MASTER_SERVER_COUNT];
} OvaMasterResult;

typedef struct OvaMasterBrowser OvaMasterBrowser;

/* NULL/0/0 select the engine's default IPv4 master, port and protocol. */
OvaMasterBrowser *OVA_MasterBrowserStart(const char *master, unsigned short port, int protocol);
/* Returns one once finished, including a miss or empty response. */
int OVA_MasterBrowserSnapshot(OvaMasterBrowser *browser, OvaMasterResult *out);
/* Returns immediately, including while the system resolver is outstanding. */
void OVA_MasterBrowserStop(OvaMasterBrowser *browser);

#endif
