# SPDX-License-Identifier: GPL-2.0-or-later
"""Check production launcher routing, tab hitboxes and browser policy offline."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


COMPILER = shutil.which("cl") or shutil.which("cc") or shutil.which("clang")


@unittest.skipUnless(COMPILER, "needs a native C compiler")
class Browser(unittest.TestCase):
    def test_controls_and_routing(self):
        folder = Path(__file__).resolve().parent
        source = (folder / "launcher.c").read_text(encoding="utf-8")

        def section(start, end):
            first = source.index(start)
            return source[first:source.index(end, first)]

        test = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "master_browser.h"
#include "../../../gamecode/code/qcommon/ova_name_limits.h"
#include "../../../code/qcommon/ova_launcher_address.inc"
#ifdef _WIN32
#define SDL_strcasecmp _stricmp
#else
#include <strings.h>
#define SDL_strcasecmp strcasecmp
#endif
#define MAX_OSPATH 1024
#define SDL_arraysize(x) (sizeof(x)/sizeof((x)[0]))
typedef struct {int x,y,w,h;} SDL_Rect;
#define CHECK(cond) do { if(!(cond)) { fprintf(stderr,"Failed: %s\n", #cond); return 1; } } while(0)
"""
        test += section("static const char *Q_stristr(", "static FILE *Sys_QLFileOpen(")
        test += section("enum { OA, QL };", "static void finishString(")
        test += section("#define LAUNCHER_WIDTH ", "#define ROSTER_VISIBLE ")
        test += section("enum { SELECT_OA,", "static const char *nameEffects")
        test += section("static int validEndpoint(const char *endpoint) {", "static void folderButton(")
        test += section("typedef enum { SETUP_DONE,", "static void qualityButtons(")
        test += r"""
int main(void) {
    OvaServerStatus list[]={
        {"oa","race",27960,OVA_SERVER_ONLINE,10,1,10,0,"ova_gen_12345678","Alpha QL"},
        {"ql","vamp",27961,OVA_SERVER_ONLINE,11,2,10,1,"test","Zeta OA"},
        {0}
    };
    const char *addresses[]={"127.0.0.1","127.0.0.2"};
    char result[128],longHost[126];
    memset(longHost,'a',sizeof(longHost)-1);
    longHost[sizeof(longHost)-1]=0;
    CHECK(!validEndpoint("localhost"));
    CHECK(directEndpoint("localhost",result,sizeof(result)) && !strcmp(result,"localhost:27960"));
    CHECK(directEndpoint("[::1]",result,sizeof(result)) && !strcmp(result,"[::1]:27960"));
    CHECK(directEndpoint("[::1]:28000",result,sizeof(result)) && !strcmp(result,"[::1]:28000"));
    CHECK(!directEndpoint(longHost,result,sizeof(result)) && !result[0]);
    const char *bad[]={"",":1","localhost:","[::1","host:65536","example.com:0","a b","x;y","::1","a:1:2"};
    for(size_t i=0;i<SDL_arraysize(bad);i++)CHECK(!directEndpoint(bad[i],result,sizeof(result)) && !result[0]);
    CHECK(joinTarget(-1,"127.0.0.1",2,list,addresses,result)==list && !strcmp(result,"127.0.0.1:27960"));
    CHECK(joinTarget(-1,"127.0.0.2:27961",2,list,addresses,result)==list+1);
    CHECK(!joinTarget(-1,"localhost",2,list,addresses,result) && !strcmp(result,"localhost:27960"));
    CHECK(joinTarget(0,"bad",2,list,addresses,result)==list && !result[0]);
    CHECK(!joinTarget(2,"localhost",2,list,addresses,result) && !result[0]);
    CHECK(joinPolicy(QL,list)==USE_INCLUDED_OA && joinPolicy(OA,list+1)==NEED_QL);
    CHECK(joinPolicy(QL,list+1)==MATCH_ASSETS && joinPolicy(OA,list)==MATCH_ASSETS);
    CHECK(joinPolicy(QL,NULL)==MATCH_ASSETS);
    CHECK(matchesServer(list,"#oa RACE, alpha",addresses[0]) && !matchesServer(list,"ql",addresses[0]));
    CHECK(matchesServer(list+1,"#QuakeLive 127.0.0.2 test",addresses[1]) && !matchesServer(list+1,"oa",addresses[1]));
    CHECK(!strcmp(serverMapLabel(list->map,result,sizeof(result)),"Race #345678"));
    for(int head=HEAD_NAME;head<=HEAD_PING;head++) {
        CHECK(orderServers(list,list+1,head,0)<0 && orderServers(list,list+1,head,1)>0);
        if(head!=HEAD_NAME)CHECK(orderServers(list,list+2,head,0)<0 && orderServers(list,list+2,head,1)<0);
    }
    settings_t prefs={0};
    for(unsigned i=0;i<SDL_arraysize(prefs.favoriteAddress);i++) {
        CHECK(toggleFavorite(&prefs,0,addresses[0],27960+i));
        CHECK(isFavorite(&prefs,1,addresses[0],27960+i));
    }
    CHECK(!toggleFavorite(&prefs,0,addresses[1],27960));
    CHECK(toggleFavorite(&prefs,1,addresses[0],27960));
    CHECK(!isFavorite(&prefs,0,addresses[0],27960));
    CHECK(toggleFavorite(&prefs,0,addresses[1],27960));
    CHECK(!visibleControl(SELECT_QL,TAB_HOME,1,SETUP_DONE,0));
    CHECK(!visibleControl(IMPORT_PROFILE,TAB_NAME,0,SETUP_DONE,1));
    CHECK(!visibleControl(UPDATE_CLIENT,TAB_HOME,1,SETUP_NAME,1));
    CHECK(!visibleControl(EDIT_GUIDE,TAB_HOME,1,SETUP_ASSETS,1));
    int seen[CONTROL_COUNT]={0};
    for(int tab=TAB_HOME;tab<=TAB_NAME;tab++) {
        for(int i=0;i<CONTROL_COUNT;i++) {
            if(!visibleControl(i,tab,1,SETUP_DONE,1))continue;
            SDL_Rect a=boxes[i];
            seen[i]++;
            CHECK(a.w>0 && a.h>0 && a.x>=0 && a.y>=0);
            CHECK(a.x+a.w<=LAUNCHER_WIDTH && a.y+a.h<=LAUNCHER_HEIGHT);
            for(int j=0;j<i;j++) {
                if(!visibleControl(j,tab,1,SETUP_DONE,1))continue;
                SDL_Rect b=boxes[j];
                CHECK(a.x+a.w<=b.x || b.x+b.w<=a.x || a.y+a.h<=b.y || b.y+b.h<=a.y);
            }
        }
    }
    for(int i=0;i<CONTROL_COUNT;i++)CHECK(seen[i]);
    const int profile[]={1,4,3,5,6,2,0};
    CHECK(sizeof(profile)==sizeof(qualityId) && !memcmp(profile,qualityId,sizeof(profile)));
    for(int i=QUALITY;i<=QUALITY_CUSTOM;i++)CHECK(qualityControl(i));
    printf("%d controls, 4 tabs, 5 columns, %d favorites\n",CONTROL_COUNT,OVA_MASTER_SERVER_COUNT);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            (work / "browser.c").write_text(test, encoding="utf-8")
            if shutil.which("cl"):
                args = ["/nologo", "/std:c11", "/I"+str(folder), "browser.c"]
            else:
                args = ["-std=c11", "-I", str(folder), "browser.c", "-o", "browser"]
            subprocess.run([COMPILER, *args], cwd=work, check=True)
            binary = "browser.exe" if (work / "browser.exe").exists() else "browser"
            subprocess.run([str(work / binary)], cwd=work, check=True)


if __name__ == "__main__":
    unittest.main()
