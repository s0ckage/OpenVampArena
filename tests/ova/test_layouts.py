# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the actual layout compiler with both map and packet fixtures."""
from pathlib import Path
import json
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SOURCE = r"""
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#define MAX_CLIENTS 64
#define WP_NUM_WEAPONS 14
#define CS_OVA_LAYOUTS 750
#define MAX_CONFIGSTRINGS 1024
#define MAX_GAMESTATE_CHARS 16000
#define GT_RACE 16
#define GT_ELIMINATION 8
#define FS_READ 0
#define OVA_ROUND_MVP_MS 2500
#define OVA_MATCH_MVP_MS 3200
#define OVA_RANKED_MS 4000
#define Q_stricmp strcmp
#define Q_strncmp strncmp
#define G_Printf printf
typedef FILE *fileHandle_t;
#include "ova_module_policy.h"
ovaModulePolicy_t ovaPolicy=OVA_POLICY_DEFAULT;
static struct {int integer;} g_gametype;
static struct {char string[40];} g_gameplayProfile;
static int on=1,opens=0,full=0;
static char wire[16][640];
static int OVA_Option(const char *k,const char *d,int high){return on;}
static char *va(const char *fmt,const char *s){
    static char path[96];snprintf(path,sizeof(path),fmt,s);return path;
}
static int trap_FS_FOpenFile(const char *p,FILE **f,int mode){
    int n;opens++;*f=fopen(p,"rb");assert(*f);
    fseek(*f,0,SEEK_END);n=ftell(*f);rewind(*f);return n;
}
static void trap_FS_Read(char *p,int n,FILE *f){assert(fread(p,1,n,f)==n);}
static void trap_FS_FCloseFile(FILE *f){fclose(f);}
static void trap_GetConfigstring(int i,char *s,int n){memset(s,'x',full?24:0);s[full?24:0]=0;}
static void trap_SetConfigstring(int i,const char *p){
    assert(i>=750 && i<766 && strlen(p)<640);strcpy(wire[i-750],p);
}
#include "ova_layout_server.inc"
int main(void){
    int i,j,n;olView_t t;char buf[OL_BYTES+2];
    g_gametype.integer=GT_ELIMINATION;OVA_LoadLayouts();
    assert(OL_COUNT==16);
    for(i=0;i<OL_COUNT;i++){
        if(i==OL_RACE || i==OL_RECORD){assert(!wire[i][0]);continue;}
        assert(OL_Parse(&t,wire[i]) && t.event==i);
        n=strlen(wire[i]);
        for(j=0;j<n;j++){
            strcpy(buf,wire[i]);buf[j]=';';assert(!OL_Parse(&t,buf));assert(t.event==i);
        }
        strcpy(buf,wire[i]);buf[n-1]=0;assert(!OL_Parse(&t,buf));
    }
    memset(buf,'1',OL_BYTES);buf[OL_BYTES]=0;assert(!OL_Parse(&t,buf));
    assert(!OL_Parse(&t,"v1 board any 0 any cc 0 0 641 480 ffff ffff"));
    assert(!OL_Parse(&t,"v1 board any 0 any cc 0 0 640 480 ffff ffff 0 10 6 5 0 1 0 1 0 server title 0 0 10 10 ffff left mono T"));
    assert(!OL_Parse(&t,"v1 board any 0 any cc 0 0 640 480 ffff ffff 0 0 0 0 0 1 0 20 30 server name 0 0 10 10 ffff left mono"));
    assert(!OL_Parse(&t,"v1 board any 0 any cc 0 0 640 480 ffff ffff 0 0 0 0 0 1 0 1 0 server title 0 0 10 10 ffff left mono ../../bad"));
    assert(OL_Parse(&t,wire[OL_BOARD]) && t.original && t.effects);
    assert(OL_Parse(&t,wire[OL_FINAL]) && t.original && t.effects);
    assert(OL_Parse(&t,wire[OL_ROUND]) && t.original && !t.effects);
    assert(OL_Parse(&t,wire[OL_SUMMARY]) && t.rows==16 && !t.effects);
    assert(OL_Parse(&t,"chat1 1118 712e 111d 75 -20 70") && t.event==OL_CHAT);
    assert(!OL_Parse(&t,"chat1 1118 712e 111d 120 21 70"));
    assert(!OL_Parse(&t,"chat1 1118 712e 111d 74 0 0"));
    assert(!OL_Parse(&t,"chat1 1118 712e 111d 100 0 0 names.effects"));
    assert(OL_Parse(&t,"live1 f78f 8bff ffff timer 0 2 85") && t.placement[1][2]==85);
    assert(!OL_Parse(&t,"live1 f78f 8bff ffff timer 0 2 85 timer 0 3 90"));
    assert(!OL_Parse(&t,"live1 f78f 8bf0 ffff"));
    assert(!OL_Parse(&t,"live1 f78f 8bff ffff accuracy 1 0 100"));
    assert(!OL_Parse(&t,"arena1 1 499 0 1 1 15 1 235 265 255 f9af 9bdf cccf ffff dddf"));
    assert(!OL_Parse(&t,"arena1 1 500 1999 1 1 15 1 235 265 255 f9af 9bdf cccf ffff dddf"));
    assert(OL_Parse(&t,"arena1 1 500 2000 1 1 15 1 235 265 255 f9af 9bdf cccf ffff dddf"));
    assert(!OL_Parse(&t,"v1 board any 0 any cc 0 0 640 480 ffff ffff 0 0 0 0 0 1 0 1 0 server names.bad original 234f 511f"));
    assert(!OL_Parse(&t,"v1 board any 0 any cc 0 0 640 480 ffff ffff 0 0 0 0 0 1 0 1 0 server elo 0 0 10 10 ffff left mono"));
    assert(OL_Parse(&t,"v1 round any 0 any cc 0 0 200 90 111e 0000 0 0 0 0 0 1 1 1 0 server names.effects name 0 0 120 16 ffff left mono") && t.effects);
    g_gametype.integer=GT_RACE;OVA_LoadLayouts();
    assert(!wire[OL_BOARD][0] && OL_Parse(&t,wire[OL_RACE]) && t.event==OL_RACE);
    assert(OL_Parse(&t,wire[OL_RECORD]) && t.event==OL_RECORD);
    full=1;OVA_LoadLayouts();for(i=0;i<OL_COUNT;i++)assert(!wire[i][0]);
    on=opens=0;OVA_LoadLayouts();assert(!opens);
    return 0;
}
"""


class LayoutTests(unittest.TestCase):
    def test_layouts(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            cases = []
            server = ROOT / "tools/ova/server"
            for file in sorted((server / "layouts").glob("*.layout")):
                lines = file.read_text(encoding="utf-8").splitlines()
                if "original" not in lines:
                    continue
                original = lines.index("original")
                tokens = [line for line in lines[:original] if not line.startswith("#")]
                tokens.extend(line[2:] for line in lines[original + 1:]
                              if line.startswith("# ") and not line.startswith("# Replace"))
                wire = " ".join(" ".join(tokens).split())
                cases.append(f"assert(OL_Parse(&t,{json.dumps(wire)}) && !t.original);")
            self.assertEqual(len(cases), 6)
            example = (server / "LAYOUTS.md").read_text(encoding="utf-8").split("```text")[1].split("```")[0]
            wire = " ".join(line.strip() for line in example.splitlines() if line and not line.startswith("#"))
            cases.append(f"assert(OL_Parse(&t,{json.dumps(wire)}) && t.event==OL_MESSAGE);")
            code = SOURCE.replace("    full=1;", "\n".join(cases) + "\n    full=1;")
            (path / "test.c").write_text(code)
            headers = [ROOT / "gamecode/code" / name for name in ("qcommon", "game")]
            if shutil.which("cl"):
                cmd = ["cl", "/nologo", "/std:c11", *("/I"+str(h) for h in headers), "test.c"]
            else:
                cmd = ["cc", "-std=c11", *("-I"+str(h) for h in headers), "test.c", "-o", "test"]
            subprocess.run(cmd, cwd=path, check=True)
            subprocess.run([path / "test"], cwd=ROOT / "tools/ova/server", check=True)


if __name__ == "__main__":
    unittest.main()
