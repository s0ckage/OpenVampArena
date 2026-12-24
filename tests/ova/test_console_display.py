# SPDX-License-Identifier: GPL-2.0-or-later
"""Compile production console routines against an isolated text ring."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
SOURCE = (ROOT / 'code/client/cl_console.c').read_text(encoding='latin1')


def function(signature):
    start = SOURCE.index(signature)
    return SOURCE[start:SOURCE.index('\n}', start) + 2] + '\n'


class Console(unittest.TestCase):
    def test_display(self):
        program = r"""
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#define ColorIndex(c) 7
#define Com_Memcpy memcpy
#define Com_Memset memset
#define CON_TEXTSIZE 1024
#define KEYCATCH_UI 1
#define KEYCATCH_CGAME 2
#define KEYCATCH_MESSAGE 4
#define NUM_CON_TIMES 4
typedef int qboolean;
typedef struct {int modified;float value;int integer;} cvar_t;
static cvar_t scaleVar={1,1,0},*con_scale=&scaleVar;
enum {qfalse,qtrue};
static int calls,fail,clears,catcher;
static void *allocate(size_t n) {
    assert(n>0 && n<=CON_TEXTSIZE*sizeof(uint32_t));
    calls++;
    return fail?NULL:malloc(n);
}
#define malloc allocate
static struct {int realtime;struct {int vidWidth,vidHeight;} glconfig;float con_factor;} cls;
static void Con_ClearNotify(void){clears++;}
static int Key_GetCatcher(void){return catcher;}
#define CON_COLOR_SHIFT 16
#define CON_CHAR_MASK 65535
#define PM_INTERMISSION 3
#define MAX_CONSOLE_WIDTH 120
#define DEFAULT_CONSOLE_WIDTH 78
#define SMALLCHAR_WIDTH 8
#define SMALLCHAR_HEIGHT 16
#define BIGCHAR_WIDTH 16
#define BIGCHAR_HEIGHT 32
static struct {int viswidth,visheight,vispage,linewidth,totallines,x,current,display,newline,xadjust;
    uint32_t text[CON_TEXTSIZE];int times[4];} con;
static struct {int widthInChars;} g_consoleField;
static struct {struct {struct {int pm_type;} ps;} snap;} cl;
static int g_console_field_width,bigchar_width,bigchar_height,smallchar_width,smallchar_height;
static cvar_t height={0,.5f,0},*con_height=&height,offset,*cl_conXOffset=&offset,
    notify={0,3,0},*con_notifytime=&notify;
static int colors,drawn,advances,chat;
static void Con_Clear_f(void){con.x=0;}
static float SCR_SansAdvance(int ch){advances++;return 10.0f;}
static void SCR_DrawTextCell(float x,int y,float step,int ch){assert(step>0);drawn++;}
static void setColor(void *value){colors++;}
static struct {void(*SetColor)(void*);} re={setColor};
static void *g_color_table[64];
static void OVA_DrawChatInput(void){chat++;}
""" + function("void Con_CheckResize(") + function("static void Con_DrawHistoryRow(") + function("static void Con_DrawNotify(") + r"""
int main(void) {
    cls.con_factor=1;cls.glconfig.vidWidth=640;cls.glconfig.vidHeight=480;
    Con_CheckResize();assert(con.linewidth==78 && !calls && con.vispage==13);
    con.current=con.totallines+1;con.x=60;
    con.text[con.linewidth]=0x10041;con.text[0]=0x20042;
    cls.glconfig.vidHeight=960;Con_CheckResize();assert(!calls && con.vispage==28);
    con_height->value=.25f;con_height->modified=1;
    Con_CheckResize();assert(!calls && con.vispage==13 && !con_height->modified);
    cls.glconfig.vidWidth=320;fail=1;Con_CheckResize();assert(con.linewidth==78);
    fail=0;Con_CheckResize();assert(calls==2 && con.linewidth==38 && !con.x && con.newline);
    assert(con.text[con.current*38]==0x10041 && con.text[(con.current-1)*38]==0x20042);
    for(int i=0;i<500;i++)Con_CheckResize();
    assert(calls==2);
    cls.realtime=5000;Con_DrawNotify();assert(!colors && !drawn);
    con.times[con.current%4]=4900;catcher=KEYCATCH_UI;
    Con_DrawNotify();assert(!colors);
    catcher=KEYCATCH_MESSAGE;Con_DrawNotify();
    assert(colors==2 && drawn==1 && advances==1 && chat==1);
    cls.realtime=9000;Con_DrawNotify();assert(colors==2 && drawn==1 && chat==2);
    return 0;
}
"""
        self.run_display(program)

    def test_chat_avoids_status_hud(self):
        self.run_display(r"""
#include <assert.h>
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
""" + function("static int OVA_ChatBarWidth(") + r"""
int main(void) {
    int w[] = {640,1024,1280,1680,2560,3840};
    int h[] = {480,768,720,720,1440,2160};
    for (int i = 0; i < 6; ++i) {
        float scale = MIN(w[i]/640.f, h[i]/480.f);
        int left = w[i]/80, padding = (int)(2 * scale), minimum = (int)(80 * scale);
        int bar = OVA_ChatBarWidth(w[i], left, padding, scale, minimum);
        assert(bar >= minimum && left + bar <= w[i]/2 - (int)(130 * scale));
        assert(OVA_ChatBarWidth(w[i], left, padding, scale, w[i]) == w[i]-left-padding);
    }
    return 0;
}
""")

    def test_score_and_accuracy_visibility(self):
        source = (ROOT / 'gamecode/code/cgame/cg_draw.c').read_text(encoding='latin1')

        def draw(signature):
            begin = source.index(signature)
            return source[begin:source.index('\n}', begin) + 2] + '\n'

        windows = draw('static qboolean CG_DrawAccuracyWindows(')
        accuracy = windows[windows.index('    if (!preview && cg.showAcc'):windows.index('    for (weapon =')]

        program = r"""
#include <assert.h>
#include <string.h>
typedef int qboolean;
enum {qtrue=1,qfalse=0,PM_INTERMISSION=2,GT_RACE=3};
typedef struct {struct {int pm_type;} ps;} snapshot_t;
static snapshot_t snapshot;
static struct {int showScores,replayPlayback,showAcc,ovaAccuracyWindows,demoPlayback;
    int time,accRequestTime,scoreBoardShowing;snapshot_t* snap;} state;
#define cg state
static struct {int gametype;} cgs;
static struct {int integer;} cg_ratScoreboard;
static int refreshes,requests;
#define CG_ReplayScoreboard() (refreshes++)
#define CG_DrawThawing() ((void)0)
#define OVA_DrawRaceScoreboard() 3
#define BG_IsElimTeamGT(g) ((g)==1)
#define OVA_DrawScoreboard() 4
#define CG_DrawRatScoreboard() 5
#define CG_DrawOldScoreboard() 6
static void trap_SendClientCommand(const char *s){assert(!strcmp(s,"accsubscribe"));requests++;}
""" + draw("static qboolean CG_DrawScoreboard(") + draw("static qboolean OVA_ScoreboardChat(") + r"""
static int olAccTime, views;
#define OL_ACC 6
#define OL_Draw(kind,time) (++views!=0)
static int acc(int preview,int current) {
""" + accuracy + r"""
return 0;
}
int main(void){
    cg.snap=&snapshot;cg.replayPlayback=1;
    assert(CG_DrawScoreboard()==6 && !refreshes && !OVA_ScoreboardChat());
    cg_ratScoreboard.integer=1;cg.showScores=1;
    assert(CG_DrawScoreboard()==5 && refreshes==1 && !OVA_ScoreboardChat());
    cg.scoreBoardShowing=1;cgs.gametype=1;
    assert(CG_DrawScoreboard()==4 && OVA_ScoreboardChat());
    cg.showScores=0;cgs.gametype=GT_RACE;snapshot.ps.pm_type=PM_INTERMISSION;
    assert(CG_DrawScoreboard()==3 && refreshes==3);
    cg.ovaAccuracyWindows=2;cg.time=42;acc(0,0);assert(!requests);
    cg.showAcc=1;views=0;assert(!acc(1,0) && !views && !requests);assert(acc(0,0) && views==1 && requests==1);
    cg.time=2041;acc(0,0);assert(requests==1);
    cg.time=2042;acc(0,0);assert(requests==2);
    cg.time=7041;acc(0,1);assert(requests==2);
    cg.time=7042;acc(0,1);assert(requests==3);
    cg.time=15;acc(0,1);assert(requests==4);
    cg.demoPlayback=1;cg.time=12000;acc(0,1);assert(requests==4);
    return 0;
}
"""
        self.run_display(program)

    def run_display(self, program):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / 'display.c'
            src.write_text(program)
            msvc = bool(shutil.which('cl'))
            exe = src.with_suffix('.exe' if msvc else '')
            cmd = (['cl', '/nologo', '/std:c11', src.name] if msvc else
                   ['cc', '-std=c11', src.name, '-o', str(exe)])
            subprocess.run(cmd, cwd=tmp, check=True)
            subprocess.run([exe], cwd=tmp, check=True)


if __name__ == '__main__':
    unittest.main()
