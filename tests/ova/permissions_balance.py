# SPDX-License-Identifier: GPL-2.0-or-later
"""Compile the actual game decision functions in a deterministic test fixture."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

game=Path(__file__).resolve().parents[2]/"gamecode/code/game"
rank=(game/"ova_runtime119_rank_live.inc").read_text()
balance=(game/"ova_runtime119_balance_window.inc").read_text()
admin=(game/"g_admin.c").read_text()
def function(source,name):
    start=source.index(name)
    return source[start:source.index("\n}",start)+2]

src=r"""
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <assert.h>
typedef int qboolean;
enum {qfalse, qtrue, TEAM_RED, TEAM_BLUE, CON_CONNECTED, GT_ELIMINATION};
#define CON_DISCONNECTED 0
#define SVF_BOT 1
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#ifdef _WIN32
#define Q_stricmp _stricmp
#else
#include <strings.h>
#define Q_stricmp strcasecmp
#endif
typedef struct {struct {int sessionTeam;} sess; struct {int connected;char guid[33];} pers;} gclient_t;
static struct {struct {int svFlags;} r;} g_entities[18];
static struct {int maxclients,intermissiontime,intermissionQueued,RedTeamLocked,BlueTeamLocked;gclient_t clients[18];} level;
static struct {int integer;double value;} g_gametype,g_ovaBalanceEnable,g_balanceSkillThres;
static struct {double live,liveSigma;int loading,blocked,lastSwap;} ovaRank[18];
static int ovaRankUsed=6;
static int ovaSwapCooldown=2,ovaSwapDelta=50;
static double ovaSwapImprovement=.10;
static void OVA_RankPoolReady(void){}
static int OVA_RankAttach(int id){return id;}
static int OVA_MaxTeamSize(void){return 8;}
static int OVA_RankCurrentRound(void){return 10;}
static int OVA_AutomaticTeamsLocked(void){return 0;}
"""
src+="\n".join(line for line in (balance+rank).splitlines() if line.startswith(("#define OVA_RANK_","#define OVA_BALANCE_")))+"\n"
src+=function(rank,"qboolean OVA_RankLiveSkill(")+"\n"
src+=function(balance,"static qboolean OVA_BalancePair(")+"\n"
src+=function(admin,"static qboolean AdminGameplayAction(")+"\n"
src+=r"""
int main(void){
    int i,a,b;
    const double skills[6]={1900,1800,1600,1600,1400,1200};
    const char *sensitive[]={"permission","rankinfo","rankreset","custom","setting","getsetting","ban","bans","unban","slap","frag","passvote","unknown",NULL};
    for(i=0;sensitive[i];i++)assert(!AdminGameplayAction(sensitive[i]));
    assert(AdminGameplayAction("lock") && AdminGameplayAction("pause") && AdminGameplayAction("move"));
    level.maxclients=6; g_ovaBalanceEnable.integer=1;g_gametype.integer=GT_ELIMINATION;
    for(i=0;i<6;i++){
        level.clients[i].pers.connected=CON_CONNECTED;
        level.clients[i].sess.sessionTeam=i<3?TEAM_RED:TEAM_BLUE;
        snprintf(level.clients[i].pers.guid,33,"%032d",i+1);
        ovaRank[i].live=skills[i];ovaRank[i].liveSigma=90;
    }
    assert(OVA_BalancePair(&a,&b) && a<3 && b>=3);
    assert(fabs(1100-2*(skills[a]-skills[b]))<=300);
    /* With both configurable thresholds zero, exchanging equals or
     * reversing the same gap must still leave the roster intact. */
    ovaSwapDelta=0;ovaSwapImprovement=0;
    for(i=0;i<6;i++)ovaRank[i].live=i==0?2000:1200;
    assert(!OVA_BalancePair(&a,&b));
    for(i=0;i<6;i++)ovaRank[i].live=skills[i];
    ovaSwapImprovement=.10;ovaSwapDelta=3000;
    assert(!OVA_BalancePair(&a,&b));
    ovaSwapDelta=50;
    level.RedTeamLocked=1;assert(!OVA_BalancePair(&a,&b));level.RedTeamLocked=0;
    strcpy(level.clients[1].pers.guid,level.clients[3].pers.guid);
    assert(!OVA_BalancePair(&a,&b));level.clients[1].pers.guid[31]='2';
    ovaRank[0].loading=1;assert(!OVA_BalancePair(&a,&b));ovaRank[0].loading=0;
    ovaRank[0].blocked=1;assert(!OVA_BalancePair(&a,&b));ovaRank[0].blocked=0;
    ovaRank[0].live=NAN;assert(!OVA_BalancePair(&a,&b));ovaRank[0].live=skills[0];
    g_entities[1].r.svFlags=SVF_BOT;assert(!OVA_BalancePair(&a,&b));g_entities[1].r.svFlags=0;
    level.clients[2].pers.connected=0;assert(!OVA_BalancePair(&a,&b));level.clients[2].pers.connected=CON_CONNECTED;
    assert(OVA_BalancePair(&a,&b));
    for(i=0;i<6;i++)ovaRank[i].lastSwap=9;
    assert(!OVA_BalancePair(&a,&b));
    for(i=0;i<6;i++){ovaRank[i].lastSwap=0;ovaRank[i].live=i<3?1250:1000;ovaRank[i].liveSigma=500;}
    assert(!OVA_BalancePair(&a,&b));
    for(i=0;i<6;i++){ovaRank[i].live=1200;ovaRank[i].liveSigma=90;}
    assert(!OVA_BalancePair(&a,&b));
    puts("PASS balance, duplicate identities, rank integrity, role allowlist");
    return 0;
}
"""
with tempfile.TemporaryDirectory() as work:
    file=Path(work)/"logic.c"
    exe=file.with_suffix(".exe" if os.name=="nt" else ".test")
    file.write_text(src)
    compiler = sys.argv[1:] or (["cl"] if os.name=="nt" and shutil.which("cl") else ["cc"])
    if Path(compiler[0]).stem.lower() in ("cl", "clang-cl"):
        command = [*compiler, "/nologo", "/std:c11", "/D_CRT_SECURE_NO_WARNINGS",
                   str(file), "/Fo:" + str(file.with_suffix(".obj")), "/Fe:" + str(exe)]
    else:
        command = [*compiler, str(file), "-o", str(exe), "-lm"]
    subprocess.run(command, check=True)
    subprocess.run([str(exe)], cwd=work, check=True)

