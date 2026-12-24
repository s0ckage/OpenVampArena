# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the real game VM voting paths with local engine callbacks."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


GAME = Path(__file__).resolve().parents[2] / "gamecode/code/game"


def routine(file, signature):
    source = (GAME / file).read_text(encoding="latin1")
    start = source.index(signature)
    return source[start:source.index("\n}", start) + 2] + "\n"


def program():
    votes = (GAME / "g_vote.c").read_text(encoding="latin1")
    return (
        FIXTURE
        + votes[votes.index("#define MAX_VOTENAME_LENGTH"):votes.index("\n}", votes.index("int allowedVote(")) + 2]
        + "\n" + votes[votes.index("void G_SetVoteExecTime(void)"):]
        + routine("g_admin.c", "qboolean G_ActionAllowed(")
        + routine("g_admin.c", "static qboolean AdminLegacyAllowed(")
        + routine("g_cmds.c", "char\t*ConcatArgs(")
        + routine("g_cmds.c", "void Cmd_CallTeamVote_f(")
        + routine("g_cmds.c", "void Cmd_TeamVote_f(")
        + routine("g_main.c", "void CheckTeamVote( int team ) {")
        + routine("g_admin.c", "static int AdminPermissionNumber(")
        + routine("g_admin.c", "static qboolean AdminGameplayAction(")
        + CASES
    )


FIXTURE = r"""
#include "g_local.h"
#include "g_admin.h"
#include "ova_admin_sanctions.h"
#include "ova_client_identity.h"
#include "ova_runtime119_round_vote.inc"
#include <stdio.h>

level_locals_t level;
gentity_t g_entities[MAX_GENTITIES];
static gclient_t players[MAX_CLIENTS];
vmCvar_t g_allowVote, g_gametype, g_dmflags, g_maxvotes, g_voteRepeatLimit;
vmCvar_t g_usesRatVM, g_elimination_activewarmup;
vmCvar_t g_readyPercent, g_warmup, g_startWhenReady, g_ranked;
ovaModulePolicy_t ovaPolicy=OVA_POLICY_DEFAULT;
int g_serverFps = 60;
static int argc, leader, moved, warmup, dismissed, commands;
static const char *args[4], *allowed, *actions, *teamVotes;
static int role;
static int AdminPanelAccess(gentity_t *ent) { return role; }
static char setting[64], value[8];
static int exits, weapons;

void QDECL Com_Error(int code, const char *fmt, ...) { exit(2); }
void QDECL Com_Printf(const char *fmt, ...) {}
void QDECL G_Printf(const char *fmt, ...) {}
void QDECL G_LogPrintf(const char *fmt, ...) {}
void trap_SendServerCommand(int who, const char *text) {}
void trap_SetConfigstring(int cs, const char *text) {}
void trap_SendConsoleCommand(int when, const char *text) { commands++; }
int trap_Cvar_VariableIntegerValue(const char *name) { return 0; }
void trap_Cvar_VariableStringBuffer(const char *name, char *out, int cap) {
    const char *s = !strcmp(name,"g_voteNames") ? allowed :
        !strcmp(name,"g_teamVoteNames") ? teamVotes :
        !strcmp(name,"g_adminActions") ? actions :
        !strcmp(name,"g_votePreRoundValues") ? "4 6 10" :
        !strcmp(name,"g_playerCylinders") ? "1" : "0";
    Q_strncpyz(out, s, cap);
}
void trap_Cvar_Set(const char *name, const char *s) {
    Q_strncpyz(setting, name, sizeof(setting));
    Q_strncpyz(value, s, sizeof(value));
}
int trap_Argc(void) { return argc; }
void trap_Argv(int n, char *buffer, int cap) { Q_strncpyz(buffer, n<argc ? args[n] : "", cap); }
void EnableWeapons(void) { weapons=1; }
void DisableWeapons(void) { weapons=0; }
void ExitLevel(void) { exits++; }
void OVA_FinalizeRoundRoster(void) {}
void OVA_QueueRoundBoundary(void) {}
static qboolean OVA_WarmupDuel(void) { return level.ovaDuel.phase!=0; }
qboolean CheckNextmapVote(void) { return qfalse; }
#include "ova_runtime119_match_warmup.inc"
qboolean G_IsElimGT(void) { return g_gametype.integer == GT_ELIMINATION; }
qboolean G_InUse(gentity_t *e) { return e->inuse; }
void SetLeader(int team, int slot) { leader=slot; }
void OVA_NormalWarmupVote(void) { warmup++; }
void OVA_DismissPracticeBot(int target) { dismissed++; }
qboolean G_CanVoteMovePlayer(const gentity_t *p,int from,int team) {
    return p->client->sess.sessionTeam == from;
}
qboolean G_MovePlayer(gentity_t *p,int team,gentity_t *admin,qboolean force) {
    moved++;
    return qtrue;
}
"""

CASES = r"""
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "%s:%d: %s\n", __func__,__LINE__,#test); return 1; } } while(0)

static void setup(void) {
    int i;
    memset(&level,0,sizeof(level));
    memset(players,0,sizeof(players));
    level.clients=players;
    level.maxclients=6;
    level.time=level.realtime=1000;
    level.voteClient=level.voteKickClient=-1;
    level.numVotingClients=level.numteamVotingClients[0]=3;
    for (i=0; i<level.maxclients; i++) {
        g_entities[i].client=&players[i];
        g_entities[i].inuse=qtrue;
        g_entities[i].r.svFlags=0;
        players[i].ps.clientNum=i;
        players[i].pers.connected=CON_CONNECTED;
        players[i].pers.ovaClientInstanceSerial=10+i;
        players[i].sess.sessionTeam=i<3 ? TEAM_RED : TEAM_BLUE;
    }
    g_allowVote.integer=1;
    g_gametype.integer=GT_ELIMINATION;
    g_dmflags.integer=0;
    g_maxvotes.integer=5;
    actions="*";
    teamVotes="/leader/";
    allowed="/hitbox/moveplayer/clientkick/normalwarmup/";
    argc=3;
    args[1]="leader";
    args[2]="1";
    setting[0]=value[0]=0;
    moved=warmup=dismissed=commands=0;
    leader=-1;
    exits=0;
}

static int majority(int team) {
    int n,y,no,off=team==TEAM_BLUE;
    setup();
    players[0].sess.sessionTeam=team;
    strcpy(level.teamVoteString[off],"leader 0");
    for (n=1; n<=MAX_CLIENTS; ++n) {
        for (y=0; y<=n; ++y) {
            for (no=0; no<=n-y; ++no) {
                int win=2*y>n, undecided=!win && 2*(n-no)>n;
                if (team==TEAM_FREE) {
                    level.voteTime=100;
                    level.voteExecuteTime=0;
                    level.numVotingClients=n;
                    level.voteYes=y;
                    level.voteNo=no;
                    CheckVote();
                    CHECK(!!level.voteExecuteTime==win);
                    CHECK(!!level.voteTime==undecided);
                } else {
                    leader=-1;
                    level.teamVoteTime[off]=100;
                    level.numteamVotingClients[off]=n;
                    level.teamVoteYes[off]=y;
                    level.teamVoteNo[off]=no;
                    CheckTeamVote(team);
                    CHECK((leader==0)==win);
                    CHECK(!!level.teamVoteTime[off]==undecided);
                }
            }
        }
    }
    return 0;
}

static int team_command(void) {
    setup();
    args[1]="LEADER";
    Cmd_CallTeamVote_f(g_entities);
    CHECK(level.teamVoteTime[0] && level.teamVoteYes[0]==1);
    args[1]="yes";
    Cmd_TeamVote_f(g_entities);
    CHECK(level.teamVoteYes[0]==1);
    Cmd_TeamVote_f(&g_entities[2]);
    CheckTeamVote(TEAM_RED);
    CHECK(leader==1 && commands==0 && !level.teamVoteTime[0]);
    return 0;
}

static int team_target(void) {
    setup();
    args[2]="4";
    Cmd_CallTeamVote_f(g_entities);
    CHECK(!level.teamVoteTime[0]);
    args[2]="1";
    players[1].pers.connected=CON_CONNECTING;
    Cmd_CallTeamVote_f(g_entities);
    CHECK(!level.teamVoteTime[0]);
    players[1].pers.connected=CON_CONNECTED;
    strcpy(players[1].pers.ovaPlainName,"First Last");
    argc=4;
    args[2]="First";
    args[3]="Last";
    Cmd_CallTeamVote_f(g_entities);
    CHECK(level.teamVoteTime[0]);
    ClientLeaving(1);
    CHECK(!level.teamVoteTime[0]);
    return 0;
}

static int policy(void) {
    setup();
    role=OVA_ADMIN_ACCESS_STANDARD;
    CHECK(AdminLegacyAllowed(g_entities,"help",qfalse));
    CHECK(!AdminLegacyAllowed(g_entities,"kick",qfalse));
    role=OVA_ADMIN_ACCESS_PERMANENT;
    CHECK(AdminLegacyAllowed(g_entities,"kick",qfalse));
    actions="none";
    CHECK(!AdminLegacyAllowed(g_entities,"kick",qfalse));
    CHECK(!G_ActionAllowed("g_adminActions","","move"));
    CHECK(AdminLegacyAllowed(NULL,"kick",qfalse));
    actions="/move/legacy:kick/custom:demo/";
    CHECK(G_ActionAllowed("g_adminActions","","MOVE"));
    CHECK(!G_ActionAllowed("g_adminActions","","mov"));
    CHECK(!G_ActionAllowed("g_adminActions","","move/legacy:kick"));
    CHECK(!G_ActionAllowed("g_adminActions","","kick"));
    CHECK(AdminLegacyAllowed(g_entities,"kick",qfalse));
    CHECK(!AdminLegacyAllowed(g_entities,"kick",qtrue));
    CHECK(AdminLegacyAllowed(g_entities,"demo",qtrue));
    actions="";
    CHECK(!G_ActionAllowed("g_adminActions","","move"));
    teamVotes="none";
    Cmd_CallTeamVote_f(g_entities);
    CHECK(!level.teamVoteTime[0]);
    teamVotes="*";
    players[0].sess.muted=CLMUTE_VOTEMUTED;
    Cmd_CallTeamVote_f(g_entities);
    CHECK(!level.teamVoteTime[0]);
    players[0].sess.muted=0;
    Cmd_CallTeamVote_f(g_entities);
    CHECK(level.teamVoteTime[0]);
    players[1].sess.sessionTeam=TEAM_BLUE;
    CheckTeamVote(TEAM_RED);
    CHECK(!level.teamVoteTime[0] && leader==-1);
    return 0;
}

static int global_vote(void) {
    setup();
    players[0].vote=1;
    players[1].vote=-1;
    players[2].vote=1;
    players[2].sess.muted=CLMUTE_VOTEMUTED;
    players[3].sess.sessionTeam=TEAM_SPECTATOR;
    players[4].pers.adminMuteExpiry=2000;
    g_entities[5].r.svFlags=SVF_BOT;
    CountVotes();
    CHECK(level.numVotingClients==2 && level.voteYes==1 && level.voteNo==1);
    level.voteTime=100;
    CheckVote();
    CHECK(!level.voteTime && !level.voteExecuteTime);
    level.votePassRatio=0.75f;
    level.numVotingClients=4;
    level.voteYes=3;
    level.voteNo=0;
    level.voteTime=100;
    CheckVote();
    CHECK(level.voteTime);
    level.voteYes=4;
    CheckVote();
    CHECK(level.voteExecuteTime && !level.voteTime);
    CHECK(G_CancelVote());
    level.voteTime=100;
    level.numVotingClients=level.voteYes=0;
    CheckVote();
    CHECK(!level.voteTime && !level.voteExecuteTime);
    return 0;
}

static int review_and_admin(void) {
    setup();
    strcpy(level.voteString,"map arena");
    level.voteTime=100;
    level.voteYes=2;
    level.ovaFinalRound=qtrue;
    CheckVote();
    level.time=level.realtime=5000;
    CheckVote();
    CHECK(!commands && !level.ovaMapNoticeAt);
    level.ovaFinalRound=qfalse;
    CheckVote();
    CHECK(!commands && level.ovaMapNoticeAt==8000);
    level.teamVoteTime[0]=level.teamVoteTime[1]=100;
    CHECK(G_CancelVote() && !G_CancelVote());
    CHECK(!level.teamVoteTime[0] && !level.teamVoteTime[1] && !level.ovaMapNoticeAt);
    level.time=level.realtime=9000;
    CheckVote();
    CHECK(!commands);
    strcpy(level.voteString,"map arena");
    level.voteExecuteTime=8500;
    CheckVote();
    CHECK(!commands && level.ovaMapNoticeAt==12000);
    level.time=level.realtime=12001;
    CheckVote();
    CheckVote();
    CHECK(commands==1);
    CHECK(AdminPermissionNumber(OVA_ADMIN_ACCESS_DENIED)==0);
    CHECK(AdminPermissionNumber(OVA_ADMIN_ACCESS_STANDARD)==2);
    CHECK(AdminPermissionNumber(OVA_ADMIN_ACCESS_PERMANENT)==1);
    CHECK(AdminGameplayAction("cancelvote") && AdminGameplayAction("move"));
    CHECK(!AdminGameplayAction("ban") && !AdminGameplayAction("permission") && !AdminGameplayAction("rankinfo"));
    return 0;
}

static int rules(void) {
    setup();
    CHECK(OVA_ValidateRoundVote(g_entities,"hitbox","0"));
    CHECK(!OVA_ValidateRoundVote(g_entities,"hitbox","1"));
    CHECK(!OVA_ValidateRoundVote(g_entities,"hitbox","2"));
    CHECK(OVA_ValidateRoundVote(g_entities,"g_maxTeamSize","8"));
    CHECK(!OVA_ValidateRoundVote(g_entities,"g_maxTeamSize","9"));
    CHECK(!OVA_ValidateRoundVote(g_entities,"nextmap",""));
    CHECK(OVA_ValidateRoundVote(g_entities,"elimination_activewarmup","6"));
    CHECK(!OVA_ValidateRoundVote(g_entities,"elimination_activewarmup","11"));
    strcpy(level.voteString,"hitbox 0");
    G_ExecutePendingVote();
    CHECK(!strcmp(setting,"g_playerCylinders") && !strcmp(value,"0"));
    level.ovaRulesLocked=qtrue;
    CHECK(!OVA_ValidateRoundVote(g_entities,"g_maxTeamSize","4"));
    strcpy(level.voteString,"hitbox 1");
    G_ExecutePendingVote();
    CHECK(!strcmp(setting,"g_nextHitbox") && !strcmp(value,"1"));
    allowed="/map/";
    strcpy(level.voteString,"hitbox 0");
    G_ExecutePendingVote();
    CHECK(!strcmp(value,"1") && !commands);
    return 0;
}

static int target_identity(void) {
    setup();
    level.voteMoveTeam=TEAM_BLUE;
    level.voteMoveFromTeam=TEAM_RED;
    level.voteMoveSerial=10;
    level.voteKickClient=1;
    G_ExecutePendingVote();
    CHECK(!moved);
    level.voteMoveTeam=TEAM_BLUE;
    level.voteMoveSerial=11;
    level.voteKickClient=1;
    G_ExecutePendingVote();
    CHECK(moved==1);
    strcpy(level.voteString,"dismissbot");
    g_entities[1].r.svFlags=SVF_BOT;
    level.voteKickClient=1;
    level.voteMoveSerial=10;
    G_ExecutePendingVote();
    CHECK(!dismissed);
    level.voteMoveSerial=11;
    G_ExecutePendingVote();
    CHECK(dismissed==1);
    level.voteExecuteTime=2000;
    ClientLeaving(1);
    CHECK(!level.voteExecuteTime);
    return 0;
}

static int match_boundaries(void) {
    setup();
    level.warmupTime=-1;
    g_startWhenReady.integer=1;
    g_readyPercent.integer=100;
    g_warmup.integer=3;
    players[1].sess.sessionTeam=TEAM_SPECTATOR;
    players[2].pers.connected=CON_CONNECTING;
    players[4].pers.connected=CON_DISCONNECTED;
    g_entities[5].r.svFlags=SVF_BOT;
    players[0].ready=qtrue;
    CHECK(OVA_CheckMatchWarmup() && level.warmupTime==-1);
    players[3].ready=qtrue;
    CHECK(OVA_CheckMatchWarmup() && level.warmupTime==4000 && !weapons);
    players[0].ready=qfalse;
    CHECK(OVA_CheckMatchWarmup() && level.warmupTime==-1 && weapons);
    players[0].ready=qtrue;
    CHECK(OVA_CheckMatchWarmup());
    level.time=4000;
    CHECK(OVA_CheckMatchWarmup() && level.restarted && commands==1);
    CHECK(OVA_CheckMatchWarmup() && commands==1);
    setup();
    level.warmupTime=-1;
    g_ranked.integer=1;
    CHECK(!G_AdminEliminationRestart(qfalse));
    level.ovaRulesMatchStarted=qtrue;
    CHECK(!G_AdminEliminationRestart(qtrue));
    g_ranked.integer=0;
    level.ovaRulesMatchStarted=qfalse;
    CHECK(G_AdminEliminationRestart(qfalse) && commands==1);
    CHECK(!G_AdminEliminationRestart(qfalse) && commands==1);
    setup();
    level.intermissiontime=1000;
    level.ovaReplayReviewDelay=3200;
    CHECK(OVA_MATCH_REVIEW_MS==13700 && OVA_MVP_RECORD_MS==2500);
    ovaPolicy.flags&=~(OVA_MOD_ROUND_MVP|OVA_MOD_RANK_UI);
    ovaPolicy.introMs=800;
    ovaPolicy.matchMvpMs=5000;
    ovaPolicy.scoreMs=1500;
    CHECK(OVA_ROUND_MVP_MS==0 && OVA_MVP_RECORD_MS==2500 && OVA_MATCH_REVIEW_MS==7300);
    level.time=11499;
    CHECK(OVA_CheckMatchIntermission() && !exits);
    level.time=11500;
    level.voteExecuteTime=1;
    CHECK(OVA_CheckMatchIntermission() && !exits);
    level.voteExecuteTime=0;
    level.nextMapVoteManual=qtrue;
    CHECK(OVA_CheckMatchIntermission() && !exits);
    level.nextMapVoteManual=qfalse;
    CHECK(OVA_CheckMatchIntermission() && exits==1);

    level.intermissiontime=level.time=12000;
    level.ovaReplayReviewDelay=0;
    ovaPolicy.flags=OVA_MOD_HIGHLIGHT;
    ovaPolicy.introMs=ovaPolicy.scoreMs=0;
    CHECK(OVA_MATCH_REVIEW_MS==0 && OVA_REVIEW_HOLD_MS==250);
    CHECK(OVA_FinalReviewPending());
    level.time+=249;
    CHECK(OVA_FinalReviewPending());
    level.time++;
    CHECK(!OVA_FinalReviewPending());
    ovaPolicy.flags=0;
    CHECK(OVA_REVIEW_HOLD_MS==0);
    ovaPolicy.flags=OVA_MOD_RANK_UI;
    ovaPolicy.introMs=600;
    ovaPolicy.rankMs=2000;
    CHECK(OVA_REVIEW_HOLD_MS==2600);
    level.time=14599;
    CHECK(OVA_FinalReviewPending());
    level.time++;
    CHECK(!OVA_FinalReviewPending());
    return 0;
}

int main(void) {
    int failed=0;
    failed+=majority(TEAM_FREE);
    failed+=majority(TEAM_RED);
    failed+=majority(TEAM_BLUE);
    failed+=team_command();
    failed+=team_target();
    failed+=policy();
    failed+=global_vote();
    failed+=review_and_admin();
    failed+=rules();
    failed+=target_identity();
    failed+=match_boundaries();
    return failed;
}
"""


class Ballots(unittest.TestCase):
    def test_game_votes(self):
        self.compile_and_run(program())

    def test_match_presentation(self):
        scoreboard = "../cgame/ova_runtime119_scoreboard.inc"
        rank = "../cgame/ova_runtime119_round_mvp_ui.inc"
        routines = (
            routine(scoreboard, "static float OVA_PanelEntrance(")
            + routine(scoreboard, "static void OVA_PanelEnterCue(")
            + routine(rank, "static void OVA_DrawTopSnapshot(")
            + routine(rank, "static void OVA_DrawFilmRank(")
            + routine(rank, "static qboolean OVA_DrawRankEnd(")
            + routine("../cgame/cg_servercmds.c", "sfxHandle_t CG_ReplayCueSound(")
        )
        source = Path(__file__).with_name("match_presentation.c").read_text(encoding="ascii")
        self.compile_and_run(source.replace('#include "draw_review.inc"', routines))

    def compile_and_run(self, text):
        msvc = shutil.which("cl")
        cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
        if not (msvc or cc):
            self.skipTest("C compiler required")
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / "ballots.c"
            source.write_text(text, encoding="latin1")
            exe = Path(folder) / "ballots.exe"
            common = GAME.parent / "qcommon"
            sources = [source, common / "q_shared.c", common / "q_math.c"]
            if msvc:
                cmd = [msvc, "/nologo", "/std:c11", "/O2", "/Gy", "/DVSTUDIO", "/D_CRT_SECURE_NO_WARNINGS",
                       f"/I{GAME}", f"/Fe:{exe}", *sources, "/link", "/OPT:REF"]
            else:
                cmd = [cc, "-std=gnu11", "-O2", "-I", GAME, *sources, "-lm", "-o", exe]
            subprocess.run(cmd, cwd=folder, check=True)
            subprocess.run([exe], cwd=folder, check=True)


if __name__ == "__main__":
    unittest.main()
