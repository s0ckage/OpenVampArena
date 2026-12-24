#!/usr/bin/env python3
"""Exercise the production arithmetic without game data. Pass a C compiler as arguments."""
from pathlib import Path
import subprocess
import sys
import tempfile


def body(source, signature):
    text = (root / source).read_text(encoding="latin1")
    start = text.index(signature)
    return text[start:text.index("\n}", start) + 2]


root = Path(__file__).resolve().parents[2]
src = '''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
typedef int qboolean;
struct {
    float viewangles[3];
    struct { double remainder; float last; } mouseAngle[2];
} cl;
''' + body("code/client/cl_input.c", "static void CL_AddMouseAngle(") + '''
static void angles(void) {
    const int fps[] = {125,144,165,240,250,360,500,1000,1753};
    const float yaw = .022f;
    for (int j = 0; j < 9; ++j) {
        for (int axis = 0; axis < 2; ++axis) {
            const float start = axis ? 7373.0f : 17.0f;
            cl.viewangles[axis] = start;
            int prev = 0;
            for (int i = 1; i <= 2*fps[j]; ++i) {
                int counts = i * 2000 / fps[j];
                CL_AddMouseAngle(axis, -(double)yaw * (counts - prev));
                prev = counts;
            }
            assert(cl.viewangles[axis] == (float)(start - 4000.0 * yaw));
            cl.viewangles[axis] = 10;
            CL_AddMouseAngle(axis, -(double)yaw);
            assert(cl.viewangles[axis] == (float)(10.0 - yaw));
        }
    }
}
'''
src += '''
enum { qfalse, qtrue, CA_CINEMATIC, CA_ACTIVE, CA_PRIMED, NA_LOOPBACK };
enum { RETRANSMIT_TIMEOUT = 1000, PACKET_MASK = 31, OVA_NET_CLIENT_PACKETS = 125 };
struct { int integer; } lan, *cl_lanForcePackets = &lan;
struct { int realtime, state; } cls = { 0, CA_ACTIVE };
struct {
    int demoplaying, lastPacketSentTime;
    char downloadTempName[2];
    struct { int outgoingSequence, isLANAddress; struct { int type; } remoteAddress; } netchan;
} clc;
struct { int64_t nextCommandPacket; struct { int p_realtime; } outPackets[32]; } linkState;
#define cl linkState
#ifdef _WIN32
/* Baseline clock without platform phase correction. */
#define Com_UseInputDeadline() 0
#define Com_ClientFpsLimit() 250
#define Sys_ClockPhaseUs(t) (-1)
#define CL_ServiceRate(r) (r)
#endif
''' + body("code/client/cl_input.c", "int64_t CL_FirstSendSlot(") + '''
''' + body("code/client/cl_input.c", "static qboolean CL_PacketSlotDue(") + '''
''' + body("code/client/cl_input.c", "static qboolean CL_ReadyToSendPacket(") + '''
static void deadlines(void) {
    const int64_t start = 1000000;
    int sent = 0;
    for (int i = 0; i < 250 * 60; ++i) {
        int64_t jitter = (i * 143) % 201 - 100;
        if (CL_ReadyToSendPacket(start + 4000LL * i + jitter)) {
            assert(i % 2 == 0);
            ++sent;
        }
    }
    assert(sent == 125 * 60);
    assert(CL_ReadyToSendPacket(62000000));
    assert(!CL_ReadyToSendPacket(62001000));
    assert(CL_ReadyToSendPacket(62008000));
    clc.demoplaying = 1;
    assert(!CL_ReadyToSendPacket(63000000));
    const int rates[] = {125,144,165,200,240,250,360,500,1000};
    clc.demoplaying = 0;
    for (int j = 0; j < 9; ++j) {
        int fps = rates[j], count = 0;
        cl.nextCommandPacket = 0;
        for (int i = 0; i < 20*fps; ++i) {
            int64_t stamp = start + 1000000LL*i/fps + (i*143)%201 - 100;
            if (CL_ReadyToSendPacket(stamp)) ++count;
        }
        assert(count == 20*OVA_NET_CLIENT_PACKETS);
        assert(CL_ReadyToSendPacket(22000000));
        assert(!CL_ReadyToSendPacket(22000001));
    }
}
'''
src += 'int main(void) { angles(); deadlines(); puts("PASS"); return 0; }'
with tempfile.TemporaryDirectory() as directory:
    path = Path(directory) / "check.c"
    exe = path.with_suffix(".exe")
    path.write_text(src, encoding="latin1")
    cc = sys.argv[1:] or ["cc"]
    subprocess.run([*cc, "-std=c11", "-O2", "-UNDEBUG", str(path), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
