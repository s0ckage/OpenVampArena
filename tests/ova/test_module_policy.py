# SPDX-License-Identifier: GPL-2.0-or-later
"""Compile the server policy and client decoder together, no network or user profiles."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
GAME = ROOT / "gamecode/code/game"
TOOLS = ROOT / "tools/ova"

FIXTURE = r"""
#include <assert.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include "ova_module_decode.h"
#define CS_OVA_MODULES 1
static const char *key[48], *value[48];
static int used;
static char record[128];
static int indexOf(const char *k){
    int i;
    for(i=0;i<used;i++)if(!strcmp(k,key[i]))return i;
    return -1;
}
static void set(const char *k,const char *v){
    int i=indexOf(k);
    if(i<0){assert(used<48);i=used++;key[i]=k;}
    value[i]=v;
}
static void trap_Cvar_Register(void *p,const char *k,const char *s,int flags){
    if(indexOf(k)<0)set(k,s);
}
static void trap_Cvar_VariableStringBuffer(const char *k,char *out,int size){
    snprintf(out,size,"%s",value[indexOf(k)]);
}
#define G_Printf(...) ((void)0)
static char *va(const char *fmt,...){
    va_list ap;
    va_start(ap,fmt);
    vsnprintf(record,sizeof(record),fmt,ap);
    va_end(ap);
    return record;
}
static void trap_SetConfigstring(int k,const char *s){assert(k==1 && s==record);}
#include "ova_module_config.inc"
static void OVA_Dispatch(ovaModuleEvent_t e){(void)e;}
int main(void){
    int i,mask;
    ovaModulePolicy_t policy;
    const ovaModulePolicy_t legacy=OVA_POLICY_DEFAULT;
    const char *bad[]={"","2 1","1 2047 1","1 2048 0 0 0 0 0 0 0",
        "1 1 1 1 10001 1 1 1 1","1 0 0 0 0 -1 0 0 0","1 1 0 0 0 0 0 1 1!",
        "1 123456789012345678901234567890 0 0 0 0 0 0 0","1 1 0 0 0 0 0 1 8"};
    OVA_LoadModules();
    assert(!strcmp(record,"1 2047 2500 3200 4000 1000 5500 63 7"));
    for(mask=0;mask<=OVA_MOD_ALL;mask++){
        for(i=0;i<11;i++)value[i]=(mask & (1<<i))?"1":"0";
        OVA_LoadModules();
        assert(OVA_ReadPolicy(&policy,record));
        assert(!memcmp(&policy,&ovaPolicy,sizeof(policy)));
        if(!(mask & OVA_MOD_RANKING))assert(!policy.rankMs && !(policy.flags & (OVA_MOD_RANK_UI|OVA_MOD_ELO_UI)));
        if(!(mask & OVA_MOD_HIGHLIGHT))assert(!(policy.flags & (OVA_MOD_SERIES|OVA_MOD_POTM)));
        if(!(mask & OVA_MOD_STATS_UI))assert(!policy.accuracy && policy.board==33);
        if(!(mask & OVA_MOD_MATCH_MVP))assert(!policy.matchMvpMs);
        if(!(mask & OVA_MOD_ROUND_MVP))assert(!policy.roundMvpMs && !(policy.board & OVA_BOARD_MVP));
    }
    set("g_ovaRanking","false");set("g_ovaScoreColumns","13px");
    set("g_ovaMatchMvpMs","00000000000000000000001");
    set("g_ovaRankMs","");set("g_ovaBalanceGainPct","1.5");
    OVA_LoadModules();
    assert(OVA_ENABLED(OVA_MOD_RANKING) && ovaPolicy.board==63 && ovaPolicy.rankMs==4000);
    assert(ovaPolicy.matchMvpMs==3200 && ovaSwapImprovement>.099 && ovaSwapImprovement<.101);
    set("g_ovaIntroMs","5001");set("g_ovaFinalScoreMs","-100");
    set("g_ovaScoreColumns","41");set("g_ovaAccuracyColumns","4");
    set("g_ovaRoundMvpMs","0");set("g_ovaMatchMvpMs","1750");
    OVA_LoadModules();
    assert(OVA_ReadPolicy(&policy,record));
    assert(policy.scoreMs==5500 && policy.introMs==1000 && policy.matchMvpMs==1750);
    assert(policy.accuracy==4 && policy.board==41 && !OVA_ENABLED(OVA_MOD_ROUND_MVP));
    for(i=0;i<(int)(sizeof(bad)/sizeof(bad[0]));i++){
        assert(!OVA_ReadPolicy(&policy,bad[i]));
        assert(!memcmp(&policy,&legacy,sizeof(legacy)));
    }
    return 0;
}
"""


class Policy(unittest.TestCase):
    def test_binary_contract(self):
        cl = shutil.which("cl")
        cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
        if not cl and not cc:
            self.skipTest("C compiler needed")
        with tempfile.TemporaryDirectory() as temp:
            work = Path(temp)
            (work / "test.c").write_text(FIXTURE)
            includes = [str(GAME), str(GAME.parent / "qcommon")]
            if cl:
                cmd = [cl, "/nologo", "/std:c11", *("/I"+name for name in includes), "test.c"]
            else:
                cmd = [cc, "-std=c11", *("-I"+name for name in includes), "test.c", "-o", "test"]
            subprocess.run(cmd, cwd=work, check=True)
            subprocess.run([work / ("test.exe" if (work / "test.exe").exists() else "test")], check=True)

    def test_cfg_inventory(self):
        root = TOOLS / "server/modules"
        names = re.findall(r"^exec modules/([a-z]+\.cfg)$", (root/"server.cfg").read_text(), re.M)
        self.assertEqual(len(names),10)
        self.assertEqual(set(names),{x.name for x in root.glob("*.cfg")} - {"server.cfg"})
        text = "\n".join((root/name).read_text() for name in names)
        options = set(re.findall(r'"(g_ova\w+)"', (GAME/"ova_module_config.inc").read_text()))
        self.assertEqual(len(options),22)
        for option in options:
            self.assertRegex(text, r"(?m)^// set "+option+r" \d+$")
        for runner in ("run_windows_dedicated.cmd","run_linux_dedicated.sh","mapgen/src/start_server.py"):
            self.assertIn("modules/server.cfg",(TOOLS/runner).read_text())

    def test_replay_policy(self):
        import importlib.util
        spec = importlib.util.spec_from_file_location("inspect_replay", TOOLS/"inspect_replay.py")
        reader = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(reader)
        def apply(value, key=True):
            frame = reader.FrameReader(bytes(reader.FRAME.size) +
                                       reader.CONFIG.pack(reader.MODULE_POLICY, len(value)) + value)
            cfg = {}
            frame.read_config(1,cfg,key)
            return cfg[reader.MODULE_POLICY]
        record = b"1 2047 1250 3200 4000 1000 5500 63 7"
        self.assertEqual(apply(record),record)
        for value in (b"", record+b" ", record[:-1]+b"8", record.replace(b"1250",b"10001")):
            with self.assertRaises(reader.ReplayError):
                apply(value)
        with self.assertRaises(reader.ReplayError):
            apply(record,False)

    def test_order(self):
        handlers = (GAME/"ova_module_events.inc").read_text()
        for calls in [["UpdateMatchScore", "RankRoundFinished", "AutomaticBalanceAnalysis", "BalanceAftermathMillis"],
                      ["FinishMatchMvp", "RankMatchFinished", "SendRankSummary"]]:
            offsets = [handlers.index("OVA_"+call+"(") for call in calls]
            self.assertEqual(offsets,sorted(offsets))


if __name__=="__main__":
    unittest.main()
