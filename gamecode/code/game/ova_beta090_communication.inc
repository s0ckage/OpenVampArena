/* Per-server communication preferences. The archive worker owns both banks. */
#define OVA_COMM_STORE_CODEC
#include "../qcommon/ova_comm_store.h"

typedef struct {
    qboolean loaded, loading, blocked;
    char key[65];
    ovaCommSettings_t settings;
    int sentValid, sentAt, sentReceive;
    char sentMask[MAX_CLIENTS + 1];
} ovaCommunication_t;

static ovaCommunication_t ovaCommunication[MAX_CLIENTS];
static int ovaCommPendingLoads, ovaCommPollAt;
static void OVA_FunReset(int id);
static void G_MuteIndividual(gentity_t *ent, qboolean mute, int clientNumToMute);

static int OVA_CommPort(void) {
    const int port = trap_Cvar_VariableIntegerValue("net_port");
    return port >= 1 && port <= 65535 ? port : 27960;
}

static void OVA_CommEndLoad(ovaCommunication_t *profile) {
    if (!profile->loading) return;
    profile->loading = qfalse;
    --ovaCommPendingLoads;
}

static ovaCommunication_t *OVA_CommEnsure(int id) {
    ovaCommunication_t *profile = &ovaCommunication[id];
    char key[65] = "";
    OVA_CommunicationKey(id, key);
    if (profile->loaded && !strcmp(profile->key, key)) return profile;
    OVA_CommEndLoad(profile);
    memset(profile, 0, sizeof(*profile));
    Q_strncpyz(profile->key, key, sizeof(profile->key));
    profile->loaded = qtrue;
    profile->loading = key[0] != 0;
    /* Suppress optional sounds until we know whether the user turned them off. */
    profile->settings.receive = !profile->loading;
    if (profile->loading) ++ovaCommPendingLoads;
    return profile;
}

static int OVA_CommRead(int port, const char *key, int bank, ovaCommSettings_t *settings) {
    byte data[OVA_COMM_BYTES];
    char hash[65];
    int bytes = trap_OVA_CommunicationStoreRead(port, key, bank, data, sizeof(data));
    if (bytes <= 0) return bytes;
    if (bytes != sizeof(data)) return -1;
    OVA_CommunicationHash(data, sizeof(data) - 64, hash);
    if (!OVA_CommunicationEqual(hash, data + sizeof(data) - 64, 64)) return -1;
    return OVA_CommDecode(data, settings);
}

static qboolean OVA_CommMuted(const ovaCommSettings_t *profile, const char *key) {
    int i;
    for (i = 0; i < profile->count; ++i)
        if (!strcmp(profile->muted[i], key)) return !profile->muteAll;
    return profile->muteAll;
}

static void OVA_CommApplyMutes(int receiver) {
    const ovaCommunication_t *profile = &ovaCommunication[receiver];
    int other;

    if (profile->loading) return;
    for (other = 0; other < level.maxclients; ++other) {
        const char *key = ovaCommunication[other].key;
        if (level.clients[other].pers.connected != CON_CONNECTED) continue;
        if (key[0]) {
            G_MuteIndividual(&g_entities[receiver], OVA_CommMuted(&profile->settings, key), other);
        } else if (profile->settings.muteAll) {
            G_MuteIndividual(&g_entities[receiver], qtrue, other);
        }
    }
}

static void OVA_SendCommunicationState(gentity_t *ent) {
    char bits[MAX_CLIENTS+1];int i;unsigned int mask;
    ovaCommunication_t *p;
    if(ent->r.svFlags&SVF_BOT)return; /* No CGAME settings consumer on bots. */
    p=OVA_CommEnsure(ent-g_entities);
    for(i=0;i<MAX_CLIENTS;i++) {
        mask=i<32?(unsigned int)ent->client->sess.mutemask1:(unsigned int)ent->client->sess.mutemask2;
        bits[i]=(mask&(1u<<(i%32)))?'1':'0';
    }
    bits[MAX_CLIENTS]=0;
    if(p->sentValid && p->sentAt==level.time && p->sentReceive==p->settings.receive &&
       !strcmp(p->sentMask,bits))return;
    trap_SendServerCommand(ent-g_entities,va("ova_communication %i %s",p->settings.receive,bits));
    p->sentValid=1;p->sentAt=level.time;p->sentReceive=p->settings.receive;
    Q_strncpyz(p->sentMask,bits,sizeof(p->sentMask));
}
void OVA_PollCommunication(void) {
    int id, port;
    if (!ovaCommPendingLoads || level.time < ovaCommPollAt) return;
    ovaCommPollAt = level.time + 100;
    port = OVA_CommPort();
    for (id = 0; id < level.maxclients; ++id) {
        ovaCommunication_t *profile = &ovaCommunication[id];
        ovaCommSettings_t left, right;
        int a, b;

        if (!profile->loading || level.clients[id].pers.connected != CON_CONNECTED) continue;
        profile = OVA_CommEnsure(id);
        if (!profile->loading) continue;
        a = OVA_CommRead(port, profile->key, 0, &left);
        b = OVA_CommRead(port, profile->key, 1, &right);
        if (a == -2 || b == -2 || a == -4 || b == -4) continue;
        if (a > 0 && a >= b) profile->settings = left;
        else if (b > 0) profile->settings = right;
        else {
            profile->settings.receive = 1;
            profile->blocked = a < 0 || b < 0;
        }
        OVA_CommEndLoad(profile);
        OVA_CommApplyMutes(id);
        OVA_SendCommunicationState(&g_entities[id]);
    }
}

void OVA_CommunicationClient(gentity_t *ent) {
    int i,id;char ownKey[65];
    if(!ent || !ent->client)return;
    id=ent-g_entities;if(id<0 || id>=level.maxclients)return;
    OVA_CommunicationKey(id,ownKey);
    /* Native ClientBegin also runs for team changes. That is not a new player
     * query: preserve masks and avoid another roster scan/state broadcast. */
    if(ovaCommunication[id].loaded && !strcmp(ovaCommunication[id].key,ownKey))return;
    OVA_FunReset(id);
    OVA_ChatFloodReset(id);
    if(ent->r.svFlags&SVF_BOT) {
        OVA_CommEndLoad(&ovaCommunication[id]);
        memset(&ovaCommunication[id],0,sizeof(ovaCommunication[id]));
        ovaCommunication[id].loaded=1;
    }
    for(i=0;i<level.maxclients;i++)if(level.clients[i].pers.connected==CON_CONNECTED &&
        !(g_entities[i].r.svFlags&SVF_BOT))OVA_CommEnsure(i);
    /* Reapply to current identities after native slot-reuse unmute. Existing
     * session-only mutes remain valid for bots/clients without stable GUIDs. */
    for(i=0;i<level.maxclients;i++)if(level.clients[i].pers.connected==CON_CONNECTED &&
        !(g_entities[i].r.svFlags&SVF_BOT)) {
        OVA_CommApplyMutes(i);
        OVA_SendCommunicationState(&g_entities[i]);
    }
}
void OVA_CommunicationLeave(int id) {
    int i;
    if (id < 0 || id >= MAX_CLIENTS) return;
    OVA_CommEndLoad(&ovaCommunication[id]);
    memset(&ovaCommunication[id], 0, sizeof(ovaCommunication[id]));
    OVA_FunReset(id);
    OVA_ChatFloodReset(id);
    for(i=0;i<level.maxclients;i++)if(level.clients[i].pers.connected==CON_CONNECTED)OVA_SendCommunicationState(&g_entities[i]);
}
static void OVA_CommEdit(gentity_t *ent, ovaCommunication_t *profile,
                         int operation, int value, const char *target) {
    if (!OVA_CommApply(&profile->settings, operation, value, target)) {
        OVA_CommEndLoad(profile);
        trap_SendServerCommand(ent - g_entities, "printChat \"Durable mute list full; this additional mute is session-only.\n\"");
        return;
    }
    if (profile->key[0] && !profile->blocked &&
        trap_OVA_CommunicationStoreEdit(OVA_CommPort(), profile->key, operation, value, target)) return;
    OVA_CommEndLoad(profile);
    trap_SendServerCommand(ent - g_entities, "printChat \"Communication preference works for this session; durable save unavailable.\n\"");
}

static void OVA_CommMute(gentity_t *ent, int id, qboolean mute) {
    ovaCommunication_t *profile = OVA_CommEnsure(ent - g_entities);
    char key[65];

    if (!OVA_CommunicationKey(id, key)) {
        trap_SendServerCommand(ent - g_entities, "printChat \"Player has no stable identity; mute is session-only.\n\"");
        return;
    }
    OVA_CommEdit(ent, profile, OVA_COMM_OP_MUTE_PLAYER, mute, key);
}

static void OVA_CommMuteAll(gentity_t *ent, qboolean mute) {
    ovaCommunication_t *profile = OVA_CommEnsure(ent - g_entities);
    OVA_CommEdit(ent, profile, OVA_COMM_OP_MUTE_ALL, mute, "");
}

static void OVA_CommToggleSounds(gentity_t *ent) {
    ovaCommunication_t *profile = OVA_CommEnsure(ent - g_entities);
    OVA_CommEdit(ent, profile, OVA_COMM_OP_RECEIVE, !profile->settings.receive, "");
    OVA_SendCommunicationState(ent);
    trap_SendServerCommand(ent - g_entities, va("printChat \"Funsound reception: %s (this server).\n\"",
        profile->settings.receive ? "ON" : "OFF"));
}
