# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise production draw ordering, snapshot wrap and live wait policy."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


def extract(source, signature):
    start = source.index(signature)
    return source[start:source.index("\n}", start) + 2]


class Competitive(unittest.TestCase):
    def test_hotpaths(self):
        draw = (ROOT / "code/renderervk/tr_main.c").read_text()
        client = (ROOT / "code/client/cl_cgame.c").read_text()
        sample = extract(client, "void CL_CopyCgameSnapshot(")
        sample = sample[sample.index("count = clSnap->numEntities;"):]
        program = r"""
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#define MAX_DRAWSURFS 65536
#define MAX_PARSE_ENTITIES 1024
#define MAX_ENTITIES_IN_SNAPSHOT 256
#define Com_DPrintf(...) ((void)0)
#define MIN(a,b) ((a)<(b)?(a):(b))
#define Com_Memcpy memcpy
typedef struct { unsigned sort, id; void *surface; } drawSurf_t;
typedef struct { int data[52]; } entityState_t;
typedef struct { int numEntities, parseEntitiesNum; } clSnapshot_t;
typedef struct { int numEntities; entityState_t entities[257]; } snapshot_t;
static struct { entityState_t parseEntities[MAX_PARSE_ENTITIES]; } cl;
static drawSurf_t items[MAX_DRAWSURFS], ref[MAX_DRAWSURFS];
static int cmp(const void *pa,const void *pb) {
    const drawSurf_t *a=pa,*b=pb;
    if (a->sort!=b->sort) return a->sort<b->sort?-1:1;
    return (int)a->id-(int)b->id;
}
""" + extract(draw, "static void R_RadixSort(") + r"""
static int copy(const clSnapshot_t *clSnap, snapshot_t *snapshot) {
    int count;
    const entityState_t *entities=cl.parseEntities;
""" + sample.replace("return qtrue;", "return 1;").rstrip()[:-1] + r"""
    return 1;
}
int main(void) {
    const unsigned masks[]={0,255,0xff00,0xffffff,0xff0000ff,~0u};
    const int sizes[]={0,1,2,8,16,17,31,257,1100,MAX_DRAWSURFS};
    unsigned seed=1;
    for(int k=0;k<6;k++) for(int t=0;t<10;t++) {
        int n=sizes[t];
        for(int j=0;j<n;j++) {
            seed=1664525u*seed+1013904223u;
            items[j].sort=seed&masks[k];
            items[j].id=j;
            items[j].surface=&items[j];
        }
        memcpy(ref,items,n*sizeof(*items));
        qsort(ref,n,sizeof(*ref),cmp);
        R_RadixSort(items,n);
        assert(!memcmp(items,ref,n*sizeof(*items)));
        R_RadixSort(items,n);
        assert(!memcmp(items,ref,n*sizeof(*items)));
    }
    static snapshot_t snap;
    for(int i=0;i<1024;i++) for(int j=0;j<52;j++) cl.parseEntities[i].data[j]=i+j;
    for(int start=0;start<2048;start+=3) for(int n=0;n<=288;n+=16) {
        clSnapshot_t src={n,start};
        snap.entities[MIN(n,256)].data[0]=-1;
        copy(&src,&snap);
        assert(snap.numEntities==MIN(n,256));
        assert(snap.entities[snap.numEntities].data[0]==-1);
        for(int j=0;j<snap.numEntities;j++)
            assert(!memcmp(&snap.entities[j], &cl.parseEntities[(start+j)&1023], sizeof(entityState_t)));
    }
    return 0;
}
"""
        self.compile_and_run(program)

    @staticmethod
    def compile_and_run(program):
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            (work / "hot.c").write_text(program)
            compiler = (["cl", "/nologo", "/std:c11", "hot.c"] if shutil.which("cl")
                        else ["cc", "-std=c11", "hot.c", "-o", "hot"])
            subprocess.run(compiler, cwd=work, check=True)
            subprocess.run([work / ("hot.exe" if (work / "hot.exe").exists() else "hot")],
                           cwd=work, check=True)

    def test_live_wait(self):
        client = (ROOT / "code/client/cl_main.c").read_text()
        prepare = extract(client, "void CL_PrepareInput(")
        program = r"""
#include <assert.h>
#include <stdint.h>
typedef int qboolean;
enum { CA_ACTIVE=4, NA_LOOPBACK=1, qfalse=0, qtrue=1, OVA_LATENCY_OFF=0, OVA_LATENCY_NATIVE=2 };
static struct {int state, rendererStarted;} cls={CA_ACTIVE,1};
static struct {int demoplaying; struct {struct {int type;} remoteAddress;} netchan;} clc;
typedef struct {int integer;} option;
static option timer,server,mode,active;
static option *com_timedemo=&timer,*com_sv_running=&server,
 *cl_lowLatencyMode=&mode,*cl_lowLatencyActive=&active;
static int inputServiceOnly,nextOnlineDrawUs,gw_active=1,gw_minimized;
static int now,delay,prepares,polls,capture;
static int Sys_Microseconds(void){return now;}
static int Com_UseInputDeadline(void){return 1;}
static int Com_ClientFpsLimit(void){return 250;}
static int CL_ServiceRate(int rate){return 2000;}
static int CL_VideoRecording(void){return capture;}
static void Cvar_SetValue(const char *name,int v){assert(0);}
static void driver(int enabled){now+=delay;prepares++;}
static struct {void (*PrepareInput)(int);} re={driver};
static void NET_Sleep(int n){assert(n==0 && now>=250);polls++;}
""" + prepare + r"""
int main(void){
    delay=249;CL_PrepareInput();assert(!polls);
    delay=250;CL_PrepareInput();assert(polls==1);
    server.integer=1;CL_PrepareInput();server.integer=0;
    capture=1;CL_PrepareInput();capture=0;
    clc.demoplaying=1;CL_PrepareInput();clc.demoplaying=0;
    clc.netchan.remoteAddress.type=NA_LOOPBACK;CL_PrepareInput();clc.netchan.remoteAddress.type=0;
    gw_active=0;CL_PrepareInput();gw_active=1;
    timer.integer=1;CL_PrepareInput();timer.integer=0;
    nextOnlineDrawUs=now+1;CL_PrepareInput();
    assert(inputServiceOnly && prepares==8 && polls==1);
    return 0;
}
"""
        self.compile_and_run(program)

    def test_slot_retry(self):
        latency = (ROOT / "code/renderervk/vk_low_latency.inc").read_text()
        self.compile_and_run(r"""
#include <assert.h>
typedef int VkResult;
enum { VK_SUCCESS, VK_TIMEOUT, VK_FALSE=0, qfalse=0 };
typedef struct { int integer; } flag;
typedef struct { int waitForFence, rendering_finished_fence; } vk_tess_t;
static struct { int device, frame_count, cmd_index; vk_tess_t tess[2]; } vk;
static flag fps, swap, finish, *r_finish=&finish;
static struct { int slotBusy; flag *maxFps, *swapInterval; } vkLatency={0,&fps,&swap};
static struct { int screenshotMask; } backEnd;
static struct { int (*CL_IsMinimized)(void); } ri;
static int calls, result, minimized, errors;
static int is_minimized(void){return minimized;}
static void vk_check_result(const char *s,int error){errors++;}
static int qvkWaitForFences(int device,int count,const int *fence,int all,unsigned long long ns){
    assert(count==1 && fence==&vk.tess[1].rendering_finished_fence && ns==150000);
    calls++;
    return result;
}
""" + extract(latency, "static void vk_retry_slot(") + r"""
int main(void){
    ri.CL_IsMinimized=is_minimized;
    vk.cmd_index=1;
    vk.tess[1].waitForFence=1;
    vk_retry_slot();
    int *skip[]={&fps.integer,&swap.integer,&finish.integer,&minimized,&vk.frame_count,&backEnd.screenshotMask};
    for(int i=0;i<6;i++){
        *skip[i]=1; vkLatency.slotBusy=1; vk_retry_slot(); *skip[i]=0;
        assert(!vkLatency.slotBusy);
    }
    assert(!calls);
    for(result=0;result<3;result++) {
        vkLatency.slotBusy=1;
        vk_retry_slot(); vk_retry_slot();
        assert(calls==result+1 && vk.tess[1].waitForFence);
    }
    assert(errors==1);
    return 0;
}
""")

    def test_counter_scale(self):
        source = (ROOT / "code/qcommon/common.c").read_text()
        self.compile_and_run(r"""
#include <assert.h>
#include <stdint.h>
static struct {int64_t QuadPart;} microsecondsBase={90}, microsecondsFrequency;
""" + extract(source, "static int64_t Sys_QpcMicroseconds(") + r"""
int main(void) {
    microsecondsFrequency.QuadPart=10000000;
    for(int64_t i=-53;i<10001;i++) assert(Sys_QpcMicroseconds(i+90)==i/10);
    assert(Sys_QpcMicroseconds(9000000000000099LL)==900000000000000LL);
    microsecondsFrequency.QuadPart=3579545;
    assert(Sys_QpcMicroseconds(90+3579545LL*4000000+1)==4000000000000LL);
    return 0;
}
""")

    def test_final_packet_poll(self):
        source = (ROOT / "code/qcommon/common.c").read_text()
        self.compile_and_run(r"""
#include <stdint.h>
#include <assert.h>
#ifndef _WIN32
#define _WIN32
#endif
#define HIWORD(x) queued
enum { qfalse=0,FRAME_WAIT_HYBRID,FRAME_WAIT_ACTIVE,FRAME_WAIT_PASSIVE };
typedef int netWaitTrace_t, qboolean;
typedef struct {int fps,phase;int64_t deadline;int spinMargin;} clientDeadline_t;
static clientDeadline_t clientDeadline;
static struct {int integer;} server,*com_sv_running=&server;
static int gw_active=1,gw_minimized,now,queued,wake,last,polls,slept,late;
static int64_t Sys_Microseconds(void){return now++;}
static int Com_UseInputDeadline(void){return 1;}
static int Com_ClientFpsLimit(void){return 250;}
static int64_t CL_ServiceDeadline(int64_t t){return 100;}
static int svCalls,received;
static int SV_SendQueuedPackets(void){svCalls++;return 1000;}
static void Com_EventLoop(void){assert(0);}
static int NET_SleepTrace(int us,netWaitTrace_t *p){
    assert(!us);polls++;last=now;
    if (received) { received=0;return 0; }
    return 1;
}
static int NET_WaitClientFrame(int us,netWaitTrace_t *p,int *input){
    if(!input){slept=us;now+=us+late;return 1;}
    *input=1;now=wake;return 0;
}
""" + extract(source, "static int64_t Com_WaitClientFrame(") + r"""
int main(void){
    assert(Com_WaitClientFrame(2000,FRAME_WAIT_ACTIVE,0)==100);
    assert(last>=100 && polls==2);
    now=20;queued=1;polls=0;
    assert(Com_WaitClientFrame(2000,FRAME_WAIT_ACTIVE,0)==20 && !polls);
    now=100;
    assert(Com_WaitClientFrame(2000,FRAME_WAIT_ACTIVE,0)==100 && polls==1);
    now=0;wake=99;polls=0;
    assert(Com_WaitClientFrame(2000,FRAME_WAIT_PASSIVE,0)==99 && !polls);
    now=0;wake=100;
    assert(Com_WaitClientFrame(2000,FRAME_WAIT_PASSIVE,0)==100 && polls==1);
    queued=0;
    const int caps[]={125,250,360,500};
    for (int i=0;i<4;i++) {
        const int fps=caps[i],period=1000000/fps;
        now=0;
        assert(Com_WaitClientFrame(fps,FRAME_WAIT_HYBRID,0)==0);
        int start=now;
        assert(Com_WaitClientFrame(fps,FRAME_WAIT_HYBRID,0)==period);
        assert(slept==period-start-(fps<=250 ? 800 : 600) && now>=period && last>=period);
        for(int n=2;n<=fps;n++)
            assert(Com_WaitClientFrame(fps,FRAME_WAIT_HYBRID,0)==n*1000000/fps);
        late=900;
        Com_WaitClientFrame(fps,FRAME_WAIT_HYBRID,0);
        assert(clientDeadline.spinMargin>=930);
        late=0;
    }
    server.integer=1;
    Com_WaitClientFrame(250,FRAME_WAIT_HYBRID,0);
    received=1;svCalls=0;
    Com_WaitClientFrame(250,FRAME_WAIT_HYBRID,0);
    assert(svCalls==2 && !received);
    return 0;
}
""")


    def test_fragment_deadlines(self):
        server = (ROOT / "code/server/sv_client.c").read_text()
        self.compile_and_run(r"""
#include <assert.h>
typedef struct {int state;struct {int unsentFragments;} netchan;int netchan_start_queue;} client_t;
static struct {client_t clients[4];} svs;
static struct {int integer;} slots={4},*sv_maxclients=&slots;
static struct {int maxclients;} sv={4};
static int rated,sent,delay;
static int SV_RateMsec(client_t *c){rated++;return delay;}
static int SV_Netchan_TransmitNextFragment(client_t *c){sent++;return 2;}
""" + extract(server, "int SV_SendQueuedMessages(") + r"""
int main(void){
    svs.clients[0].state=1;
    svs.clients[1].netchan.unsentFragments=1;
    assert(SV_SendQueuedMessages()==-1 && !rated && !sent);
    svs.clients[0].netchan.unsentFragments=1;
    assert(SV_SendQueuedMessages()==2 && rated==1 && sent==1);
    svs.clients[0].netchan.unsentFragments=0;
    svs.clients[2].state=1;
    svs.clients[2].netchan_start_queue=1;
    delay=4;
    assert(SV_SendQueuedMessages()==4 && rated==2 && sent==1);
    delay=0;
    assert(SV_SendQueuedMessages()==2 && rated==3 && sent==2);
    return 0;
}
""")


if __name__ == "__main__":
    unittest.main()
