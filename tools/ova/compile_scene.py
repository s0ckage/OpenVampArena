from pathlib import Path
import re,subprocess,sys,tempfile
s=Path('code/renderervk/shaders')
c=s/'spirv/shader_data.c'
t=c.read_text()
def compile(name,src,defs=[]):
 with tempfile.TemporaryDirectory() as tmp:
    out=Path(tmp)/'shader.spv'
    subprocess.run([sys.argv[1],'-V','-S',src.split('.')[-1],*['-D'+x for x in defs],str(s/src),'-o',out],check=True)
    data=out.read_bytes()
    return f'const unsigned char {name}[{len(data)}] = {{\n\t'+',\n\t'.join(', '.join(f'0x{x:02X}' for x in data[i:i+16]) for i in range(0,len(data),16))+'\n};'
def variant(m):
 name=m[1]
 defs=[]
 if 'wet' in name or 'material' in name: defs.append('OVA_WET_REFLECTIONS')
 for key,flag in [('material','SSR_MATERIAL'),('velocity','PLAYER_VELOCITY'),('half_dof_gather','HALF_DOF_GATHER'),('half_dof_composite','HALF_DOF_COMPOSITE')]:
    if key in name:
        defs.append('OVA_'+flag)
        if 'msaa' in name: defs.append('OVA_'+flag+'_MSAA')
 return compile(name,'scene_effects.'+name.split('_')[-2],defs)
if __name__=='__main__':
 t,n=re.subn(r'const unsigned char (scene_effects_\w+_spv)\[\d+\] = \{.*?\n\};',variant,t,flags=re.S)
 assert n==13,n
 c.write_text(t,newline='\n')
