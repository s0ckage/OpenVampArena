/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_LAUNCHER_SERVER_BROWSER_H
#define OVA_LAUNCHER_SERVER_BROWSER_H


typedef enum {
    OVA_SERVER_PENDING, OVA_SERVER_ONLINE, OVA_SERVER_NO_ANSWER
} OvaServerState;

typedef struct {
    const char *provider;
    const char *mode;
    unsigned short port;
    OvaServerState state;
    int ping_ms, clients, max_clients, pure;
    char map[64], hostname[96];
} OvaServerStatus;


#define OVA_ROSTER_CAPACITY 64
typedef struct {
    char name[96];
    int team,score,frags,deaths,seconds;
} OvaServerPlayer;

typedef struct {
    int phase, seconds, count; /* phase -1 unavailable, 0 live, 1 warmup, 2 intermission */
    OvaServerPlayer players[OVA_ROSTER_CAPACITY];
} OvaServerRoster;

typedef struct OvaRosterQuery OvaRosterQuery;
OvaRosterQuery *OVA_RosterStart(const char *address,unsigned short port);
/* 0 pending, 1 received, -1 no usable reply. */
int OVA_RosterSnapshot(OvaRosterQuery *query,OvaServerRoster *out);
void OVA_RosterStop(OvaRosterQuery *query);
void OVA_ServerDisplayName(char *out,unsigned capacity,const char *value);

#endif
