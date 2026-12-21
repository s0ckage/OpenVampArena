"""Actual world geometry, map-specific radar contracts and PCM assets. The test PK3
contains a synthetic IBSP46 fixture solely to exercise the real archive packer."""
import io,json,math,sys,tempfile,unittest,wave,zipfile,struct
from collections import Counter
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'src'))
import main,race,map_atmosphere as env
from geometry import Spatial
from race_signage import add_turn_guides,_at,_visible
from race_scenery import add_scenery
from race_graphics import write_graphics
from materials import write_assets,PALETTES
from bspcheck import Bsp
from test_race_bsp import fixture,scene as base_scene

class RaceEnvironment(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp=tempfile.TemporaryDirectory();cls.addClassCleanup(cls.tmp.cleanup)
        p=Path(cls.tmp.name);s=race.generate(dict(main.RACE_DEFAULTS,seed=648462812,open_percent=35,start_pad='on'),'radar_test','testenv',json.loads((ROOT/'config/race_entities.json').read_text()))
        add_scenery(s);from race_architecture import close_unframed_sky_windows;close_unframed_sky_windows(s);add_turn_guides(s);env.mark_radar(s);env.race_audio(s,True);env.room_lighting(s)
        base=p/'baseq3';(base/'maps').mkdir(parents=True)
        write_assets(base,s.prefix,next(iter(PALETTES)),True);write_graphics(s,base);env.write_environment(s,base,ROOT,p)
        from levelshot import write_levelshot
        write_levelshot(s,base,p)
        fixture(base/'maps'/f'{s.name}.bsp');cls.pk3=p/'test.pk3';main.package_assets(base,s.name,cls.pk3,s);cls.s=s
    def test_packer_rejects_missing_in_use_pad_shader(self):
        import shutil
        with tempfile.TemporaryDirectory() as td:
            root=Path(td);base=root/'baseq3';shutil.copytree(Path(self.tmp.name)/'baseq3',base)
            file=base/'scripts'/(self.s.prefix+'.shader');source=file.read_text();names=[d['visual']['material'] for d in self.s.metadata['race_devices'] if d.get('visual')]
            self.assertTrue(names)
            victim='/' + names[0]
            self.assertIn(victim,source)
            file.write_text(source.replace(victim,'/unused_pad_definition'))
            with self.assertRaisesRegex(RuntimeError,'fehlende Materialdefinitionen'):main.package_assets(base,self.s.name,root/'broken.pk3',self.s)
            self.assertFalse((root/'broken.pk3').exists())
    def test_real_sound_files_in_pk3(self):
        s=self.s;speakers=[e for e,_ in s.entities if e['classname']=='target_speaker'];wanted={e['noise'] for e in speakers}
        self.assertTrue(any(e.get('spawnflags')=='1' and e['noise'].endswith('/vent.wav') for e in speakers))
        with zipfile.ZipFile(self.pk3) as z:
            self.assertEqual(wanted,{n for n in z.namelist() if n.startswith('sound/')});self.assertFalse(any(n.lower().endswith('.mp3') for n in z.namelist()))
            for n in wanted:
                with wave.open(io.BytesIO(z.read(n)),'rb') as wav:
                    self.assertEqual((wav.getframerate(),wav.getnchannels(),wav.getsampwidth(),wav.getcomptype()),(22050,1,2,'NONE'))
                    data=wav.readframes(wav.getnframes());samples=[int.from_bytes(data[j:j+2],'little',signed=True) for j in range(0,len(data),2)]
                    self.assertGreater(max(samples),100);self.assertLess(min(samples),-100)
        self.assertFalse(any(e.get('targetname') in ('ova_start','ova_finish') for e in speakers))
    def test_sidecar_is_aligned_with_real_panel_and_gate(self):
        s=self.s;rad=s.metadata['radar'];self.assertGreaterEqual(len(rad),2)
        with zipfile.ZipFile(self.pk3) as z:
            rows=z.read('maps/'+s.name+'.radar').decode('ascii').splitlines()
            self.assertEqual(rows[0],'OVA_RADAR 1');self.assertEqual(len(rows),1+len(rad))
            self.assertIn(b'depthFunc lequal',z.read('scripts/ova_radar.shader'))
        sp=Spatial(s.brushes);ns=s.metadata['centerline'];skip=set(s.metadata['discontinuity_after'])
        for row,d in zip(rows[1:],rad):
            tokens=row.split();self.assertEqual(tokens[:2],['RADAR',d['id']]);n=list(map(float,tokens[2:]));self.assertEqual(len(n),14)
            origin,w,f,_=_at(ns,d['gate_station'],skip);self.assertLess(math.dist(n[:3],origin),1);self.assertLess(math.dist(n[3:5],f),.001)
            self.assertAlmostEqual(n[5],w/2,delta=.1);self.assertLess(n[6],origin[2]+24);self.assertGreater(n[7],origin[2]+24)
            b=n[8:11];r=n[11:13];self.assertLess(math.dist(b,d['board']),.001);self.assertAlmostEqual(math.hypot(*r),1,places=5)
            self.assertTrue(_visible(sp,(origin[0],origin[1],origin[2]+50),b))
            # The four actual glass corners must surround the entire four-digit field.
            def coverage(glass):
                face=next(k for k in glass.faces if k.material=='radar_panel')
                vertices=[glass.vertices[i] for i in face.ids];nrm=(r[1],-r[0]);coords=[(sum((q[j]-b[j])*r[j] for j in range(2)),q[2]-b[2],sum((b[j]-q[j])*nrm[j] for j in range(2))) for q in vertices]
                return min(x for x,_,_ in coords)<=-1.35*n[13] and max(x for x,_,_ in coords)>=1.35*n[13] and min(y for _,y,_ in coords)<=-.5*n[13] and max(y for _,y,_ in coords)>=.5*n[13] and all(.2<z<5.5 for _,_,z in coords)
            self.assertTrue(any(coverage(br) for br in s.brushes if br.tag=='speed radar glass'))
    def test_real_spotlights_and_safe_clip(self):
        s=self.s;sp=Spatial(s.brushes);spots=s.metadata['spotlights'];self.assertGreaterEqual(len(spots),3)
        for rec in spots:
            lamps=[e for e,_ in s.entities if e['classname']=='light' and e.get('target')==rec['key']]
            targets=[e for e,_ in s.entities if e['classname']=='info_null' and e.get('targetname')==rec['key']]
            self.assertEqual((len(lamps),len(targets)),(1,1));src=list(map(float,lamps[0]['origin'].split()));dst=list(map(float,targets[0]['origin'].split()))
            self.assertLess(math.dist(src,rec['source']),.01);self.assertLess(math.dist(dst,rec['target']),.01);self.assertFalse(sp.blocked(src,(1,1,1)));self.assertGreater(src[2],dst[2]);self.assertGreater(float(lamps[0]['light']),0)
        bays=s.metadata['scenery_bays'];self.assertTrue(bays)
        for bay in bays:
            self.assertTrue(bay['clip_centres'])
            for p in bay['clip_centres']:
                pieces=sp.near((p,p));clips=[b for b in pieces if b.intersects_box(p,(.1,.1,.1))]
                self.assertTrue(clips);self.assertTrue(all(all(f.material=='race_playerclip' for f in b.faces) for b in clips))
    def test_compiler_can_consume_spots_but_must_keep_audio_noise(self):
        with tempfile.TemporaryDirectory() as td:
            b=Bsp(fixture(Path(td)/'fixture.bsp'));s=base_scene()
            s.entity('light',(40,40,80),target='ova12_lamp_000');s.entity('info_null',(40,40,3),targetname='ova12_lamp_000')
            s.metadata['spotlights']=[dict(key='ova12_lamp_000')];s.entity('target_speaker',(40,40,40),noise='sound/a.wav',spawnflags=1)
            b.entities=b.entities.rstrip('\0')+'{"classname" "target_speaker" "origin" "40 40 40" "noise" "sound/a.wav" "spawnflags" "1"}'
            self.assertTrue(b.verify(s)['compiled_collision_samples_pass'])
            b.entities=b.entities.replace('sound/a.wav','sound/b.wav')
            self.assertFalse(b.verify(s)['compiled_collision_samples_pass'])
    def test_wrong_compiled_radar_panel_is_detected(self):
        with tempfile.TemporaryDirectory() as td:
            b=Bsp(fixture(Path(td)/'fixture.bsp'));s=base_scene();s.prefix='qa';s.metadata['radar']=[dict(id='r',gate=[40,30,0],board=[60,32,110],right=[1,0],digit_height=12)]
            # real IBSP surface layout: front of vertical glass at y=35,
            # digits at y=32. Six indexed points triangulate the full glass.
            b.shaders.append(('textures/qa/radar_panel',0,0));mesh=list(struct.unpack('<12i12f2i',b.lumps[13]));mesh[:7]=[2,0,1,0,4,0,6];b.lumps[13]=struct.pack('<12i12f2i',*mesh)
            b.lumps[10]=b''.join(struct.pack('<3f',*pt)+bytes(32) for pt in [(36,35,94),(84,35,94),(84,35,126),(36,35,126)])
            b.lumps[11]=struct.pack('<6i',0,1,2,0,2,3);bad=[];out=Counter();b.radar_panel_checks(s,bad,out);self.assertFalse(bad)
            s.metadata['radar'][0]['board'][0]+=70;b.radar_panel_checks(s,bad,out);self.assertEqual(bad[0]['type'],'compiled_radar_digits_have_no_glass')

if __name__=='__main__':unittest.main()
