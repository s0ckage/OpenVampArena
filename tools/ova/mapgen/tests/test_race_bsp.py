"""Synthetic IBSP46 safety mutations. No q3map2 execution, no OVA runtime."""
import sys,struct,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'src'))
from bspcheck import Bsp
from geometry import Scene,box
P=struct.pack

def fixture(path,flags=0,trig=0x40000000,lm=0,target='out'):
    l=[b'']*17
    l[0]=('{"classname" "worldspawn"}\n{"classname" "trigger_teleport" "model" "*1" "target" "'+target+'"}\n{"classname" "misc_teleporter_dest" "targetname" "out" "origin" "32 32 24"}\0').encode()
    l[1]=P('<64sii',b'solid',flags,1)+P('<64sii',b'trigger',0,trig)
    planes=[(1.,0.,0.,128.),(-1.,0.,0.,0.),(0.,1.,0.,128.),(0.,-1.,0.,0.),(0.,0.,1.,0.),(0.,0.,-1.,64.),(0.,0.,1.,64.),(0.,0.,-1.,0.)]
    l[2]=b''.join(P('<4f',*v) for v in planes)
    l[7]=P('<6f4i',0,0,-64,128,128,0,0,1,0,6)+P('<6f4i',0,0,0,128,128,64,0,0,6,1)
    l[8]=P('<iii',0,6,0)*6+P('<iii',6,6,1);l[9]=b''.join(P('<ii',i,0) for i in range(6))+b''.join(P('<ii',i,1) for i in [0,1,2,3,6,7]);s=[0]*12;s[7]=lm;l[13]=P('<12i12f2i',*s,*([0]*14));l[14]=bytes(49152);l[16]=P('<iiB',1,1,1)
    offset=144;offs=[];body=b''
    for piece in l:
        offs.append(P('<ii',offset,len(piece)));padding=(-len(piece))%4;offset+=len(piece)+padding;body+=piece+bytes(padding)
    path.write_bytes(b'IBSP'+P('<i',46)+b''.join(offs)+body);return path

def scene():
    s=Scene('race','test','test');s.brush_entity('trigger_teleport',box(0,128,0,128,0,64,'trigger'),target='out');s.entity('misc_teleporter_dest',(32,32,24),targetname='out');return s

class RaceBspSafety(unittest.TestCase):
    def setUp(self):self.tmp=tempfile.TemporaryDirectory();self.addCleanup(self.tmp.cleanup);self.path=Path(self.tmp.name)/'synthetic.bsp'
    def test_control_fixture(self):self.assertTrue(Bsp(fixture(self.path)).verify(scene())['compiled_collision_samples_pass'])
    def test_missing_target(self):self.assertFalse(Bsp(fixture(self.path,target='wrong')).verify(scene())['compiled_collision_samples_pass'])
    def test_missing_trigger_contents(self):self.assertFalse(Bsp(fixture(self.path,trig=0)).verify(scene())['compiled_collision_samples_pass'])
    def test_real_rocket_impact_flags(self):
        for flags,want in [(0,True),(4,False),(16,False)]:self.assertEqual(Bsp(fixture(self.path,flags=flags)).rocket_contact((40,40,0),(0,0,1)),want)
    def test_gap_phantom_floor(self):
        sc=scene();sc.metadata['challenge_checks']=[dict(kind='void',point=(64,64,5),depth=50)];r=Bsp(fixture(self.path)).verify(sc)
        self.assertIn('compiled_challenge_void',[f['type'] for f in r['collision_failures']])
    def test_void_column_clear(self):
        sc=scene();sc.metadata['challenge_checks']=[dict(kind='void',point=(64,64,80),depth=75)]
        self.assertTrue(Bsp(fixture(self.path)).verify(sc)['compiled_collision_samples_pass'])
    def test_unobstructed_and_blocked_continuous_parabola(self):
        bsp=Bsp(fixture(self.path));self.assertIsNone(bsp.arc_obstruction((32,32,0),(0,0,100),800,.25))
        self.assertIsNotNone(bsp.arc_obstruction((32,32,3),(100,0,-200),800,.08))
    def test_real_first_shot_impact(self):
        bsp=Bsp(fixture(self.path));bsp.shaders[0]=('textures/test/impact',0,1)
        sc=scene();sc.metadata['challenge_checks']=[dict(kind='shot',point=(64,64,0),origin=(64,64,64),end=(64,64,-8),material='impact')]
        self.assertTrue(bsp.verify(sc)['compiled_collision_samples_pass']);bsp.shaders[0]=('textures/test/impact',16,1)
        self.assertFalse(bsp.verify(sc)['compiled_collision_samples_pass'])
    def test_pad_target_and_landing(self):
        from race_devices import add_pad
        bsp=Bsp(fixture(self.path));sc=Scene('race','test','test');tr=box(0,128,0,128,0,64,'trigger',solid=False)
        d=add_pad(sc,'lift','lift',tr,(64,64,0),(64,64,0),96);d['launch_variants']=[] # control nominal only
        bsp.entities='{"classname" "worldspawn"}'+''.join('{'+''.join('"'+k+'" "'+v+'" ' for k,v in dict(e,**({'model':'*1'} if bs else {})).items())+'}' for e,bs in sc.entities)
        self.assertTrue(bsp.verify(sc)['compiled_collision_samples_pass']);d['landing_foot']=(70,64,0)
        self.assertIn('compiled_pad_misses_landing',[f['type'] for f in bsp.verify(sc)['collision_failures']])
    def test_missing_landing(self):
        sc=scene();sc.metadata['challenge_checks']=[dict(kind='floor',point=(64,64,5))];r=Bsp(fixture(self.path)).verify(sc)
        self.assertIn('compiled_challenge_floor',[f['type'] for f in r['collision_failures']])
    def test_missing_liquid_contents(self):
        sc=scene();sc.add(box(0,128,0,128,-32,-2,'lava',solid=False));r=Bsp(fixture(self.path)).verify(sc)
        self.assertIn('missing_compiled_lava_contents',[f['type'] for f in r['collision_failures']])
    def test_solid_trigger(self):self.assertFalse(Bsp(fixture(self.path,trig=0x40000001)).verify(scene())['compiled_collision_samples_pass'])
    def test_rocket_face_gate(self):
        sc=scene();sc.add(box(0,128,0,128,-64,0,'wall',top='impact'));r=Bsp(fixture(self.path,flags=16)).verify(sc)
        self.assertIn('compiled_rocket_face_noimpact_or_missing',[f['type'] for f in r['collision_failures']])
    def test_invalid_lightmap(self):
        with self.assertRaisesRegex(ValueError,'nonexistent lightmap'):Bsp(fixture(self.path,lm=9))
    def test_overlapping_lumps(self):
        data=bytearray(fixture(self.path).read_bytes());data[16:20]=data[8:12];self.path.write_bytes(data)
        with self.assertRaisesRegex(ValueError,'Overlapping'):Bsp(self.path)

if __name__=='__main__':unittest.main()
