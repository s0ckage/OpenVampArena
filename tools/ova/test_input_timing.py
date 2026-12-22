# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the actual input implementation with a controlled millisecond clock."""
import tempfile
from pathlib import Path
import subprocess,shutil,os

src=Path(__file__).resolve().parents[2]/'code/client'
inp=(src/'cl_input.c').read_text()
start=inp.index('static float CL_KeyState(')
stub='''
#include <math.h>
#include <assert.h>
#include <float.h>
typedef struct {int active,msec,downtime;} kbutton_t;
static kbutton_t in_down,in_forward,in_back,in_moveleft,in_moveright,turn;
int inputSameTick,com_frameTime,frame_msec;
'''
case='''
int main(void){
 int keyIndex,t,fps,i;
 kbutton_t *buttons[]={&in_down,&in_forward,&in_back,&in_moveleft,&in_moveright};
 for(fps=250;fps<=4000;fps*=2){
  int before=99;
  for(keyIndex=0;keyIndex<5;keyIndex++){
   buttons[keyIndex]->active=1;
   buttons[keyIndex]->downtime=99;
  }
  for(i=0;i<fps*10;i++){
   int now=100+i*1000/fps;
   inputSameTick=now==before;
   frame_msec=inputSameTick?1:now-before;
   com_frameTime=now;
   for(keyIndex=0;keyIndex<5;keyIndex++)assert(CL_KeyState(buttons[keyIndex])==1);
   before=now;
  }
  in_down.active=0;assert(CL_KeyState(&in_down)==0);
  turn.active=1;turn.downtime=com_frameTime;inputSameTick=1;assert(CL_KeyState(&turn)==0);
 }
 assert(OVA_AccelSensitivity(3,1,0,0,2,0)==3);
 assert(OVA_AccelSensitivity(3,1,1,2,2,0)==3);
 assert(OVA_AccelSensitivity(3,5,.5,1,3,0)==7);
 assert(OVA_AccelSensitivity(3,5,.5,1,3,4)==4);
 assert(OVA_AccelSensitivity(3,5,-.5,1,2,0)==1);
 assert(OVA_AccelSensitivity(2,3,1,3,2,0)==2);
 assert(OVA_AccelSensitivity(2,6,.25,2,1,0)==3);
 assert(OVA_AccelSensitivity(5,1,1,3,2,4)==4);
 /* One inch in 100ms, same physical speed at two different DPIs. */
 for(i=400;i<=1600;i*=4){
    float rate=(float)i/(i/2.54f)*10.0f;
    assert(fabs(OVA_AccelSensitivity(2,rate,.5f,1.4f,2,0)-14)<.001);
 }
 return 0;
}
'''
with tempfile.TemporaryDirectory() as work:
    home=Path(work)
    (home/'input.c').write_text(stub+(src/'ql_mouse_curve.h').read_text()+inp[start:inp.index('\n}',start)+2]+case)
    cmd=['cl','/nologo','input.c'] if shutil.which('cl') else ['cc','-o','input','input.c','-lm']
    subprocess.run(cmd,cwd=work,check=True)
    subprocess.run([home/('input.exe' if os.name=='nt' else 'input')],cwd=work,check=True)
print('PASS movement 250-4000 fps and mouse acceleration')
