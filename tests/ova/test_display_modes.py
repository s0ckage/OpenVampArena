# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the production fullscreen code against a fake display, without opening windows."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
COMPILER = shutil.which("cl") or shutil.which("cc") or shutil.which("clang")

FAKE = r"""
#include <assert.h>
#include <stddef.h>
#include <string.h>
typedef int qboolean;
enum { qfalse, qtrue };
typedef struct {int dmSize, dmPelsWidth, dmPelsHeight, dmBitsPerPel, dmDisplayFrequency;} DEVMODE;
typedef int LONG, BOOL;
static DEVMODE desktop = {0,2560,1440,32,240}, current, dm_current, dm_desktop;
static qboolean displayModeChanged;
static int changes, resets, fail;
static struct {char displayName[8];} glw_state = {"monitor"};
#define Com_Memset memset
#define Com_Printf(...)
#define PrintCDSError(x)
#define DISP_CHANGE_SUCCESSFUL 0
#define DISP_CHANGE_FAILED -1
#define EnumDisplaySettings(name,flag,out) (*(out) = current, 1)
#define ChangeDisplaySettingsEx(name,mode,hwnd,flag,data) change(mode)
#define ChangeDisplaySettings(mode,flag) change(mode)
static int change(DEVMODE *mode) {
    if (mode) ++changes; else ++resets;
    if (fail) return -1;
    current = mode ? *mode : desktop;
    return 0;
}
"""

CHECKS = r"""
int main(void) {
    DEVMODE game = {0,2560,1440,0,0};
    current = desktop;
    assert(ApplyDisplaySettings(&game) == 0);
    ResetDisplaySettings(1);
    SetGameDisplaySettings();
    assert(changes == 0 && resets == 0);
    game.dmDisplayFrequency = 240;
    assert(ApplyDisplaySettings(&game) == 0 && changes == 0);
    game.dmDisplayFrequency = 144;
    assert(ApplyDisplaySettings(&game) == 0 && changes == 1 && current.dmDisplayFrequency == 144);
    ResetDisplaySettings(0);
    ResetDisplaySettings(0);
    assert(current.dmDisplayFrequency == 240 && resets == 1);
    SetGameDisplaySettings();
    assert(current.dmDisplayFrequency == 144 && changes == 2);
    ResetDisplaySettings(1);
    fail = 1;
    game.dmPelsWidth = 1234;
    assert(ApplyDisplaySettings(&game) != 0);
    ResetDisplaySettings(1);
    assert(changes == 3 && resets == 2 && current.dmDisplayFrequency == 240);
    return 0;
}
"""


class DisplayModes(unittest.TestCase):
    @unittest.skipUnless(COMPILER, "needs a C compiler")
    def test_native_mode_switches(self):
        code = (ROOT / "code/win32/win_glimp.c").read_text()
        start = code.index("static void ResetDisplaySettings(")
        end = code.index("\n}", code.index("void SetGameDisplaySettings(", start)) + 2
        with tempfile.TemporaryDirectory() as work:
            Path(work, "test.c").write_text(FAKE + code[start:end] + CHECKS, encoding="utf-8")
            if Path(COMPILER).stem.lower() == "cl":
                args = ["/nologo", "/std:c11", "test.c", "/Fe:test.exe"]
            else:
                args = ["-std=c11", "test.c", "-o", "test.exe"]
            subprocess.run([COMPILER, *args], cwd=work, check=True)
            subprocess.run([str(Path(work, "test.exe"))], cwd=work, check=True, timeout=5)


if __name__ == "__main__":
    unittest.main()
