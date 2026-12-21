from pathlib import Path
import re,subprocess,sys
root=Path(__file__).parent
files=[]
for n in re.findall(r'/rendv/(\w+)\.o',Path('Makefile').read_text()):
 files.append(next(str(f) for p in ['renderervk','renderercommon','qcommon'] if (f:=Path('code',p,n+'.c')).exists()))
subprocess.run(['zig','cc','-target','x86_64-linux-gnu.2.28','-O3','-fno-strict-aliasing','-fPIC','-fvisibility=hidden','-DUSE_VULKAN_API','-DUSE_OPENGL_API','-DUSE_RENDERER_DLOPEN','-DRENDERER_DEFAULT=vulkan','-DNDEBUG','-DUSE_ICON','-shared','-s',*files,'-lm','-o',sys.argv[1]],check=True)


