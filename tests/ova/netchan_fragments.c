#include <assert.h>
#include "q_shared.h"
#include "qcommon.h"

extern cvar_t *showpackets, *showdrop;
enum { TEST_FRAG_SIZE = MAX_PACKETLEN - 100 };

void QDECL Com_Printf(const char *text, ...) { (void)text; }
void QDECL Com_Error(errorParm_t code, const char *text, ...) {
    (void)code; (void)text;
    abort();
}
const char *NET_AdrToString(const netadr_t *address) { (void)address; return "local fixture"; }

static qboolean Receive(netchan_t *channel, int sequence, int start, int count, msg_t *msg) {
    byte payload[TEST_FRAG_SIZE];
    int index;
    for (index = 0; index < count; ++index) payload[index] = (start + index) % 251;
    MSG_Clear(msg);
    MSG_WriteLong(msg, sequence | 0x80000000u);
    if (!channel->compat)
        MSG_WriteLong(msg, NETCHAN_GENCHECKSUM(channel->challenge, sequence));
    MSG_WriteShort(msg, start);
    MSG_WriteShort(msg, count);
    MSG_WriteData(msg, payload, count);
    return Netchan_Process(channel, msg);
}

static void CheckMessage(const msg_t *msg, int length) {
    int index;
    assert(msg->cursize == length + 4 && msg->readcount == 4);
    for (index = 0; index < length; ++index)
        assert(msg->data[index + 4] == index % 251);
}

static void CheckChannel(qboolean compat) {
    netchan_t channel = {0};
    byte buffer[MAX_MSGLEN_BUF];
    msg_t msg;
    channel.sock = NS_CLIENT;
    channel.compat = compat;
    channel.challenge = 518;
    MSG_InitOOB(&msg, buffer, sizeof(buffer));

    // Final fragment first, then a middle fragment and its duplicate.
    assert(!Receive(&channel, 1, 2 * TEST_FRAG_SIZE, 31, &msg));
    assert(!Receive(&channel, 1, TEST_FRAG_SIZE, TEST_FRAG_SIZE, &msg));
    assert(!Receive(&channel, 1, TEST_FRAG_SIZE, TEST_FRAG_SIZE, &msg));
    assert(Receive(&channel, 1, 0, TEST_FRAG_SIZE, &msg));
    CheckMessage(&msg, 2 * TEST_FRAG_SIZE + 31);

    // A missing middle fragment leaves the message incomplete.
    assert(!Receive(&channel, 2, 0, TEST_FRAG_SIZE, &msg));
    assert(!Receive(&channel, 2, 2 * TEST_FRAG_SIZE, 5, &msg));
    // Exactly two full fragments require the engine's empty terminator.
    assert(!Receive(&channel, 3, 2 * TEST_FRAG_SIZE, 0, &msg));
    assert(!Receive(&channel, 2, TEST_FRAG_SIZE, TEST_FRAG_SIZE, &msg));
    assert(!Receive(&channel, 3, 0, TEST_FRAG_SIZE, &msg));
    assert(Receive(&channel, 3, TEST_FRAG_SIZE, TEST_FRAG_SIZE, &msg));
    CheckMessage(&msg, 2 * TEST_FRAG_SIZE);
}

int main(void) {
    static cvar_t diagnostic;
    showpackets = showdrop = &diagnostic;
    CheckChannel(qfalse);
    CheckChannel(qtrue);
    return 0;
}
