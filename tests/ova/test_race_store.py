# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise Race ghost publication and first-map record policy."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SERVER = ROOT / "code/server"


class RaceStore(unittest.TestCase):
    def test_first_map_policy(self):
        init = (SERVER / "sv_init.c").read_text()
        spawn = init[init.index("qboolean SV_SpawnServer("):]
        capture = spawn.index("SV_InitGameProgs();")
        policy = spawn.index('Cvar_Set( "sv_cheats", cheats ? "1" : "0" );')
        self.assertLess(spawn.index("SV_ShutdownGameProgs();"), policy)
        self.assertLess(policy, capture)
        commands = (SERVER / "sv_ccmds.c").read_text()
        self.assertIn("SV_SpawnServer( mapname, killBots, qfalse, qfalse, cheat );", commands)
        self.assertIn('qtrue, qfalse, Cvar_VariableIntegerValue( "sv_cheats" ) != 0', commands)
        self.assertIn("!*sv_generatedProfile,qfalse,qfalse)", (SERVER / "ova_mapgen.inc").read_text())

    def test_top8_read_after_finish(self):
        text = (ROOT / "gamecode/code/game/ova_beta090_race_top8.inc").read_text()
        harness = r"""
#include <assert.h>
#include <string.h>
#include <stdio.h>
#define OVA_RECORD_ROUTES 128
#define OVA_TOP8_BYTES 1224
#define Com_sprintf snprintf
#define G_LogPrintf printf
#define Q_strncpyz(d,s,n) snprintf(d,n,"%s",s)
typedef unsigned char byte;
typedef struct {int time;} ovaRaceTop_t;
static struct {int time;} level;
static int reads, ready, notices;
static const char *ovaRecordDir="race-records";
static int trap_Cvar_VariableIntegerValue(const char *s){return 1;}
static void trap_OVA_RaceBoard(const char *dir,const char *key){notices++;}
static int trap_OVA_RecordRead(const char *path,byte *bytes,int size){
    reads++;return ready?size:-2;
}
static int OVA_Top8Decode(byte *bytes,int n,const char *key,ovaRaceTop_t *rows){
    assert(n==OVA_TOP8_BYTES);rows[0].time=ready;return 1;
}
static const char *OVA_RaceTopKey(int route){return "route";}
""" + text[text.index("static struct"):text.index("static const char *OVA_RaceTopKey")] + (
            text[text.index("static void OVA_RaceTopLoad"):text.index("void OVA_RaceScores")]) + r"""
int main(void) {
    int i;
    OVA_RaceTopInvalidate();OVA_RaceBoardFrame();
    assert(reads==1 && notices==1 && ovaTopCount==1);
    for(i=0;i<100;i++)OVA_RaceTopRefresh(0);
    level.time=49;OVA_RaceBoardFrame();assert(reads==1 && ovaTopCount==1);
    ready=2000;level.time=50;OVA_RaceBoardFrame();
    assert(ovaRaceTop[0].rows[0].time==2000 && reads==2 && !ovaTopCount);
    level.time+=500;OVA_RaceBoardFrame();assert(reads==2 && notices==1);
    OVA_RaceTopRefresh(0);ready=1800;OVA_RaceBoardFrame();
    assert(ovaRaceTop[0].rows[0].time==1800 && !ovaTopCount);
    for(i=0;i<128;i++)OVA_RaceTopRefresh(i);
    assert(ovaTopCount==128);
    for(i=0;i<128;i++){level.time+=50;OVA_RaceBoardFrame();}
    assert(!ovaTopCount);
    OVA_RaceTopInvalidate();ready=0;
    for(i=0;i<42;i++){level.time+=50;OVA_RaceBoardFrame();}
    assert(!ovaTopCount && !ovaRaceTop[0].loaded && !ovaRaceTop[0].rows[0].time);
    return 0;
}
"""
        self.compile_and_run(harness)

    def test_pending_and_backpressure(self):
        source = (SERVER / "sv_matcharchive.c").read_text()
        queue = source[source.index("static qboolean Race_ValidKey("):
                       source.index("static qboolean Race_ValidFinish(")]
        harness = r"""
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <limits.h>
typedef unsigned char byte;
typedef unsigned archiveAtomic_t;
typedef int qboolean;
enum { qfalse, qtrue };
#define PATH_SEP '/'
#define MAX_OSPATH 256
static struct { int records; unsigned stopped, stopping; const char *raceRoot; }
    archiveQueue = {1,0,0,"sandbox"};
static int wake, writes, injectFailure;
static void Archive_Wake(void) { ++wake; }
static unsigned Archive_Load(unsigned *p) { return *p; }
static void Archive_Store(unsigned *p, unsigned n) { *p=n; }
static int Rank_Directory(const char *path) { return !strcmp(path, "sandbox/race-ghosts"); }
static int Archive_Publish(const char *path, const byte *data, int bytes, int replace) {
    assert(strstr(path,"-1.dat") && replace && bytes==48);
    assert(data[16]==writes);
    if(injectFailure)return 0;
    ++writes;
    return 1;
}
""" + (ROOT / "code/qcommon/ova_race_ghost.h").read_text() + queue + r"""
int main(void) {
    char key[65];
    raceGhostHeader_t h={OVA_RACE_GHOST_MAGIC,2,50,280}, read={0};
    byte data[32]={0}, copy[32]={0};
    memset(key,'a',64);
    key[64]=0;
    ghostQueue.head=ghostQueue.tail=UINT_MAX-2;
    assert(!SV_RaceGhostIO("../",1,&h,data,32,0));
    assert(!SV_RaceGhostIO(key,2,&h,data,32,0));
    assert(!SV_RaceGhostIO(key,1,&h,data,31,0));
    for(int i=0;i<RACE_GHOST_SLOTS;i++) {
        data[0]=(byte)i;
        h.finish=280-i;
        assert(SV_RaceGhostIO(key,1,&h,data,32,0));
    }
    assert(!writes && wake==RACE_GHOST_SLOTS);
    assert(!SV_RaceGhostIO(key,1,&h,data,32,0));
    memset(data,0,32);
    assert(!SV_RaceGhostIO(key,0,&read,copy,32,1));
    assert(SV_RaceGhostIO(key,1,&read,copy,32,1)==1);
    assert(copy[0]==RACE_GHOST_SLOTS-1 && read.finish==h.finish);
    read.finish=1;
    assert(SV_RaceGhostIO(key,1,&read,copy,32,1)==-1 && read.finish==1);
    injectFailure=1;
    assert(!Race_GhostProcess() && ghostQueue.ioError && !writes);
    injectFailure=0;
    archiveQueue.stopping=1;
    while(Race_GhostProcess()){}
    assert(!ghostQueue.ioError && writes==RACE_GHOST_SLOTS);
    assert(!SV_RaceGhostIO(key,1,&h,data,32,0));
    return 0;
}
"""
        self.compile_and_run(harness)

    @staticmethod
    def compile_and_run(harness):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "queue.c").write_text(harness)
            compiler = (["cl", "/nologo", "/std:c11", "queue.c"] if shutil.which("cl")
                        else ["cc", "-std=c11", "queue.c", "-o", "queue"])
            subprocess.run(compiler, cwd=root, check=True)
            subprocess.run([root / ("queue.exe" if (root / "queue.exe").exists() else "queue")],
                           cwd=root, check=True)


if __name__ == "__main__":
    unittest.main()
