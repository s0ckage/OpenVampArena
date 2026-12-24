# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the actual server selector and the native and offline replay parsers."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/ova"))
import inspect_replay


class Podium(unittest.TestCase):
    def test_reserve_requires_visible_finish_metadata(self):
        field = b"19 2 3 500 3400 5100 52 1 2"
        self.assertEqual(inspect_replay.read_highlight(field)["finish_mod"], 2)
        for bad in (field.replace(b"2 3 ", b"2 2 "), field[:-2], field[:-1]+b"12",
                    field.replace(b"52", b"100"), field.replace(b"52", b"0"),
                    field.replace(b" 1 2", b" 2 2"), field.replace(b"5100", b"3300")):
            with self.assertRaises(inspect_replay.ReplayError):
                inspect_replay.read_highlight(bad)

    def test_guide_separates_displays_and_exports(self):
        launcher = ROOT / "tools/ova/launcher"
        guide = json.loads((launcher / "cvars.json").read_text("utf8"))
        for key in ("cl_ovaLiveHighlights", "cg_ovaArenaDisplays", "cg_ovaArenaHighlights",
                    "cl_ovaFilmStyle", "cl_ovaReplayCaptureHUD", "sv_replayTransferPort"):
            self.assertIn("\nDE  ", guide[key][1])
        self.assertIn("Save MP4", guide["cl_ovaLiveHighlights"][1])
        self.assertNotIn("cg_oqArenaDisplays", guide)

    def test_server_ranking(self):
        cc = shutil.which("cl") if sys.platform=="win32" else shutil.which("cc")
        if not cc:
            self.skipTest("Requires a native C compiler")
        source = (ROOT / "code/server/sv_replay.c").read_text("utf8")
        ranking = source[source.index("static qboolean Replay_BoardOverlap("):
                         source.index("static void Replay_CheckHighlights(")]
        with tempfile.TemporaryDirectory() as name:
            path = Path(name)
            (path / "rank.c").write_text(HEADER+ranking+CASES, encoding="utf8")
            inc = str(ROOT / "code/qcommon")
            if sys.platform=="win32":
                build = [cc, "/nologo", "/std:c11", "/I"+inc, "rank.c", "/Fe:rank.exe"]
            else:
                build = [cc, "-std=c11", "-I"+inc, "rank.c", "-o", "rank.exe"]
            subprocess.run(build, cwd=path, check=True)
            subprocess.run([str(path / "rank.exe")], cwd=path, check=True)


HEADER = r"""
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>
#define OVA_REPLAY_H
#define ID_INLINE inline
#define MAX_CLIENTS 64
#define OVA_PODIUM_SIZE 3
#define OVA_HIGHLIGHT_MAX_MSEC 18000
#define MIN(a,b) ((a)<(b)?(a):(b))
#define REPLAY_BOARD_CANDIDATES 8
#define ARRAY_LEN(a) (sizeof(a)/sizeof(a[0]))
#define MAX(a,b) ((a)>(b)?(a):(b))
#define Com_sprintf snprintf
#define Q_strcat(dst,n,txt) snprintf(dst+strlen(dst),n-strlen(dst),"%s",txt)
#define SV_ReplayConfigChanged(i) ((void)0)
typedef enum {qfalse,qtrue} qboolean;
#include "ova_highlight.h"
static struct {
    ovaHighlight_t bestHighlight, boardCandidates[8], boardOrder[3];
    int boardCount;
    char highlightQueue[240];
} replay;
"""
CASES = r"""
static ovaHighlight_t parse(const char *text) {
    ovaHighlight_t value;
    assert(OVA_HighlightParse(text,strlen(text),&value));
    return value;
}
int main(void) {
    ovaHighlight_t packets[3];
    ovaHighlight_t single = parse("1 1 3 10500 12000 13400 260");
    ovaHighlight_t pair = parse("8 1 3 8000 12000 13400 260 2");
    OVA_HighlightWindow(&single,0);
    assert(single.start==4000 && single.end==16000);
    OVA_HighlightWindow(&pair,0);
    assert(pair.start==2000 && pair.end==16000);
    OVA_HighlightWindow(&pair,7100);
    assert(pair.start==7100 && pair.end==16000);
    const char *bad = "19 1 3 500 1400 3000 100 1 6";
    assert(!OVA_HighlightParse(bad,strlen(bad),packets));
    replay.bestHighlight = parse("1 1 3 500 3400 4800 260");
    Replay_RememberBoardCut(&replay.bestHighlight);
    Replay_FinalizeBoardQueue();
    assert(replay.boardCount==0);
    /* Same exchange from the other player never takes a second seat. */
    Replay_RememberBoardCut(&(ovaHighlight_t){2,3,1,500,3450,5000,230});
    Replay_RememberBoardCut(&(ovaHighlight_t){19,1,4,8000,11300,13000,81,1,2});
    /* Unrelated fights on the same server tick remain distinct. */
    Replay_RememberBoardCut(&(ovaHighlight_t){3,7,9,8000,11300,13000,104});
    Replay_FinalizeBoardQueue();
    assert(replay.boardCount==2);
    assert(OVA_HighlightParseList(replay.highlightQueue,strlen(replay.highlightQueue),packets)==2);
    assert(packets[0].score==104 && packets[1].score==81 && packets[1].finishMod==2);
    memset(&replay,0,sizeof replay);
    replay.bestHighlight=parse("2 2 1 500 1800 3100 290");
    for (int i=0;i<25;++i)
        Replay_RememberBoardCut(&(ovaHighlight_t){1,2,3,5000+i*6000,7000+i*6000,9000+i*6000,200-i});
    Replay_FinalizeBoardQueue();
    assert(replay.boardCount==2 && replay.boardOrder[0].score==200 && replay.boardOrder[1].score==199);
    /* A tempting middle clip overlaps both ends. Keep the two distinct fights. */
    memset(&replay,0,sizeof replay);
    replay.bestHighlight=parse("2 2 1 500 1800 3100 290");
    Replay_RememberBoardCut(&(ovaHighlight_t){1,4,5,5000,8000,8500,140});
    Replay_RememberBoardCut(&(ovaHighlight_t){1,4,6,7000,10000,10500,210});
    Replay_RememberBoardCut(&(ovaHighlight_t){1,4,7,9000,12000,12500,190});
    Replay_FinalizeBoardQueue();
    assert(replay.boardCount==2 && replay.boardOrder[0].score==190 && replay.boardOrder[1].score==140);
    return 0;
}
"""

if __name__ == "__main__":
    unittest.main()
