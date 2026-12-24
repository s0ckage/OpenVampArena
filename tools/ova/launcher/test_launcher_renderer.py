# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the launcher's production renderer readback with an artificial profile."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

COMPILER = shutil.which("cl") or shutil.which("cc") or shutil.which("clang")


@unittest.skipUnless(COMPILER, "needs a native C compiler")
class RendererSync(unittest.TestCase):
    def test_readback_and_pending_choice(self):
        src = Path(__file__).with_name("launcher.c").read_text(encoding="utf-8")
        def function(signature):
            start = src.index(signature)
            return src[start:src.index("\n}", start)+2] + "\n"
        # Read a genuine config file. Stub only SDL file access and unrelated name parsing.
        test = r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define SDL_strncasecmp _strnicmp
#else
#include <strings.h>
#define SDL_strncasecmp strncasecmp
#endif
#define MAX_OSPATH 1024
#define Sys_QLFileOpen(path) fopen(path,"rb")
#define gameProfileName(dir) "test.cfg"
#define finishString(...) ((void)0)
typedef struct {
    int renderer, rendererChanged, quality, qualityChanged, provider, prepareQL;
} settings_t;
""" + src[src.index("enum { OA, QL };"):src.index("static const char *providerNames")] + function(
            "static int readRenderer(") + function("static void loadGameProfile(") + r"""
int main(void) {
    settings_t state={0};
    FILE *fp=fopen("test.cfg","wb");
    assert(fp);
    fputs("seta cl_renderer \"vulkan\"\r\nseta cl_renderer \"opengl2\"\r\n"
          "seta cl_renderer \"opengl_bad\"\r\nseta ova_graphicsPreset \"5\"\r\n",fp);
    fclose(fp);
    state.renderer=GL1;
    state.rendererChanged=1;
    loadGameProfile(".",&state,1);
    assert(state.renderer==GL1 && state.quality==5);
    state.rendererChanged=0;
    state.qualityChanged=1;
    state.quality=2;
    loadGameProfile(".",&state,1);
    assert(state.renderer==GL2 && state.quality==2);
    assert(readRenderer("opengl\"",VULKAN)==GL1);
    assert(readRenderer("VULKAN\"",GL2)==VULKAN);
    assert(readRenderer("opengl3\"",VULKAN)==VULKAN);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as folder:
            work = Path(folder)
            (work/"renderer.c").write_text(test,encoding="utf-8")
            args = ["/nologo","/std:c11","renderer.c"] if shutil.which("cl") else ["-std=c11","renderer.c","-o","renderer"]
            subprocess.run([COMPILER,*args],cwd=work,check=True)
            subprocess.run([str(work/("renderer.exe" if (work/"renderer.exe").exists() else "renderer"))],cwd=work,check=True)

    def test_modal_work_and_completion_frame(self):
        source = Path(__file__).with_name("launcher.c").read_text(encoding="utf-8")
        start = source.index("static const char *launcherActivity(")
        function = source[start:source.index("\n}", start)+2]
        loop = source.split("while(wake||SDL_PollEvent(&ev))",1)[1]
        self.assertLess(loop.index("if(ev.type==SDL_QUIT)"), loop.index("discardInput"))
        self.assertLess(loop.index("discardInput"), loop.index("SDL_KEYDOWN"))
        self.assertNotIn("Opening editor...",source)
        self.assertIn("now-since>=4350",source)
        self.assertIn("discardInput=wasBusy || activity!=NULL", source)
        self.assertEqual(source.count("drawActivity(activity,progress,now)"),2)
        test = "#include <assert.h>\n#include <string.h>\n" + function + r"""
int main(void) {
    for(int n=0;n<32;n++) {
        const char *state=launcherActivity(n&2,0,n&4,n&8,"asset",n&16);
        assert((state!=NULL)==((n&30)!=0));
        if ((n&15)==8) assert(!strcmp(state,"asset"));
    }
    assert(!strcmp(launcherActivity(1,1,0,0,"",0),"Importing config..."));
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as folder:
            work = Path(folder)
            (work/"busy.c").write_text(test,encoding="utf-8")
            args = ["/nologo","/std:c11","busy.c"] if shutil.which("cl") else ["-std=c11","busy.c","-o","busy"]
            subprocess.run([COMPILER,*args],cwd=work,check=True)
            subprocess.run([str(work/("busy.exe" if (work/"busy.exe").exists() else "busy"))],cwd=work,check=True)

if __name__=="__main__":
    unittest.main()
