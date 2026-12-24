# SPDX-License-Identifier: GPL-2.0-or-later
"""Run HUD geometry, glyph, chat and in-world panel fixtures against CGAME."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
CODE = HERE.parents[1] / "gamecode/code"
CG = CODE / "cgame"
QC = CODE / "qcommon"


def function(file, start):
    text = (CG / file).read_text(encoding="utf-8")
    pos = text.index(start)
    return text[pos:text.index("\n}", pos) + 2] + "\n"


CHAT = r"""
#include <assert.h>
#include "cg_local.h"
#include "ova_sans.h"
cg_t cg;
cgs_t cgs;
void QDECL Com_Error(int code,const char *msg,...){abort();}
void QDECL Com_Printf(const char *msg,...){abort();}
void CG_InvalidateConsoleRow(const console_t *p,int row){assert(row>=0 && row<CONSOLE_MAXHEIGHT);}
#include "ova_rx097_console.inc"
"""
CHECK = r"""
int main(void){
    int i;
    float n=0;
    const char *s="Player: ";
    console_t *h=&cgs.ovaChatHistory;
    for(i=0;s[i];i++)n+=OVA_SansWidth(s[i]);
    CG_AddToGenericConsole("^7Player: ^2pqgyjpqgyjpqgyjpqgyjpqgyjpqgyjpqgyjpqgyjpqgyjpqgyjpqgyjpqgyjpqgyjpqgyjpqgyjpqgyjEND\n",&cgs.chat);
    assert(h->insertIdx==2 && h->indent[0]==0 && fabs(h->indent[1]-n)<.001);
    assert(h->span[0]==h->span[1] && strstr(h->msgs[1],"END"));
    assert(!strncmp(h->msgs[1],"^2",2));
    for(i=0;i<38;i++)CG_AddToGenericConsole("team: gjyp\n",&cgs.teamChat);
    assert(h->insertIdx==40 && strstr(h->msgs[1],"END"));
    CG_AddToGenericConsole("Player: abc\n",&cgs.chat);
    assert(h->insertIdx==41 && h->indent[0]==0 && strstr(h->msgs[1],"END"));
    for(i=2;i<=24;i++){
        cgs.screenYScale=i/8.f;
        assert(OVA_ChatPitch(9)*cgs.screenYScale>=ceil(9*cgs.screenYScale)+1.99f);
    }
    return 0;
}
"""


class HudRuntime(unittest.TestCase):
    def run_fixture(self, name, *extra):
        with tempfile.TemporaryDirectory() as tmp:
            src = HERE / (name + ".c")
            if name == "chat":
                src = Path(tmp) / "chat.c"
                src.write_text(CHAT + function("ova_0975_cgame_text.inc", "void OVA_MeasureChat(")
                               + function("cg_draw.c", "static float OVA_ChatPitch(") + CHECK)
            inputs = [src, QC / "q_math.c", *extra]
            includes = [CG, QC, CODE / "game"]
            if shutil.which("cl"):
                # MSVC resolves imports even for discarded renderer functions.
                # Abort if a fixture unexpectedly calls any of these engine traps.
                stubs = {
                    "arena_score_pages": """trap_CM_BoxTrace trap_FS_FOpenFile trap_R_RemapShader
                        trap_FS_Seek trap_OVA_GetEngineValue CG_ArenaDisplayGlyph trap_R_ModelBounds
                        trap_FS_Read CG_ArenaDisplayAdvance trap_SendClientCommand trap_GetEntityToken
                        trap_R_RegisterShader trap_R_AddRefEntityToScene trap_R_AddPolyToScene CG_Trace
                        trap_R_AddPolysToScene trap_FS_FCloseFile""",
                    "hud_layout": """trap_R_DrawStretchPic trap_R_RegisterShaderNoMip trap_R_RenderScene
                        CG_DrawStringExtFloat trap_OVA_HudBounds CG_FillRect CG_AdjustFrom640 Q_strncpyz
                        CG_DrawHudSample trap_R_ClearScene CG_DrawRect CG_OVADisplayControlLabel""",
                }
                if name in stubs:
                    traps = Path(tmp) / "traps.c"
                    traps.write_text("#include <stdlib.h>\n" + "".join(
                        f"void {trap}(void){{abort();}}\n" for trap in stubs[name].split()))
                    inputs.append(traps)
                cmd = ["cl", "/nologo", "/std:c11", "/DVSTUDIO", "/O2", "/Gy",
                       "/D_CRT_SECURE_NO_WARNINGS", *("/I"+str(h) for h in includes),
                       *inputs, "/Fetest.exe", "/link", "/OPT:REF"]
            else:
                cmd = ["cc", "-std=gnu11", "-O2", "-ffunction-sections", "-fdata-sections",
                       *("-I"+str(h) for h in includes), *inputs, "-lm", "-Wl,--gc-sections", "-o", "test"]
            subprocess.run(cmd, cwd=tmp, check=True)
            subprocess.run([Path(tmp) / "test"], cwd=tmp, check=True, timeout=10)

    def test_poi(self):
        self.run_fixture("team_poi_layout")

    def test_arena(self):
        self.run_fixture("arena_score_pages", QC / "q_shared.c")

    def test_names(self):
        self.run_fixture("name_style", QC / "q_shared.c")

    def test_hud(self):
        self.run_fixture("hud_layout", CG / "cg_hud.c")

    def test_chat(self):
        self.run_fixture("chat", QC / "q_shared.c")


if __name__ == "__main__":
    unittest.main()
